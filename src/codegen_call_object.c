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

/* between?, object_id / __id__, hash, nil? and === on a receiver whose kind decides them */
int emit_call_identity_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  enum { IDOP_NONE = 0, IDOP_BETWEEN, IDOP_NIL_P };
  static const ObjNameOp id_ops[] = {
    {"between?", IDOP_BETWEEN},
    {"nil?",     IDOP_NIL_P},
  };
  uint8_t idop = OBJ_NAME_OP(id_ops, name);
  /* between?(lo, hi): lo <= self <= hi */
  if (idop == IDOP_BETWEEN && argc == 2) {
    if (emit_delegate_undef_arm(c, id, recv, argc, argv, b)) return 1;
    /* a boxed bound (TY_POLY) takes this arm too: it may hold a String or
       anything else, which the conversion below tells apart at run time;
       the plain arm after it would hand the box to the byte compare */
    if (rt == TY_STRING && (str_cmp_bound_foreign(c, argv[0]) || str_cmp_bound_foreign(c, argv[1]) ||
                            repr_as_ty(c, argv[0]) == TY_POLY || repr_as_ty(c, argv[1]) == TY_POLY)) {
      /* Comparable#between? is two <=>s and it STOPS at the first: when
         `self >= lo` is false CRuby never asks hi for anything, so
         `"abc".between?(W.new("abd"), Plain.new)` is false rather than the
         second bound's comparison error. The bounds are still evaluated, once
         each, in order -- Ruby evaluates the arguments before between? runs
         -- so each is spilled to a temp up front, and only the CONVERSIONS
         and the refusals are left inside the `&&`, where the compare that
         reads them is. That is also why the conversions are not put in the
         call's conversion hold, which would hoist both in front of the `&&`.

         A String bound spills to a rooted `const char *` and compares as it
         always did -- rooted because the OTHER bound's #to_str allocates
         before this one is read; every other bound spills boxed, which is
         both what the conversion reads and what sp_cmperr_desc names in the
         message. A bound whose class answers no usable #to_str converts to
         NULL, so its half of the `&&` IS the comparison error #4265 gives; a
         BOXED bound asks the runtime's rb_check_string_type instead, so one
         holding a String or a converting object compares here exactly as it
         would as a boxed operand anywhere else. */
      int tv = ++g_tmp, tb[2], tc[2], isstr[2];
      for (int i = 0; i < 2; i++) { tb[i] = ++g_tmp; tc[i] = ++g_tmp; }
      buf_printf(b, "({ const char *_t%d = ", tv); emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT_STR(_t%d); ", tv);
      for (int i = 0; i < 2; i++) {
        isstr[i] = repr_as_ty(c, argv[i]) == TY_STRING;
        if (isstr[i]) {
          buf_printf(b, "const char *_t%d = ", tb[i]); emit_expr(c, argv[i], b);
          buf_printf(b, "; SP_GC_ROOT_STR(_t%d); ", tb[i]);
        }
        else {
          emit_root_boxed_node(c, argv[i], tb[i], " ", b);
        }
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
                      " : (sp_raise_cls(\"ArgumentError\", sp_sprintf("
                      "\"comparison of String with %%s failed\","
                      " sp_cmperr_desc(_t%d))), FALSE); })",
                   tc[i], tv, tc[i], op, tb[i]);
      }
      buf_puts(b, "); })");
      return 1;
    }
    /* The bounds are evaluated up front, in order, as the arm above does:
       Ruby evaluates the arguments before between? runs, and only the
       compares stop at the first false. A value is rooted while a later
       operand can allocate, a shared String's read among them (a copy). */
    if (rt == TY_STRING) {
      int tv = ++g_tmp, tlo = ++g_tmp, thi = ++g_tmp;
      int alo = operand_may_allocate(c, argv[0]), ahi = operand_may_allocate(c, argv[1]);
      buf_printf(b, "({ const char *_t%d = ", tv); emit_expr(c, recv, b);
      buf_puts(b, "; ");
      if (alo || ahi) buf_printf(b, "SP_GC_ROOT_STR(_t%d); ", tv);
      buf_printf(b, "const char *_t%d = ", tlo); emit_expr(c, argv[0], b);
      buf_puts(b, "; ");
      if (ahi) buf_printf(b, "SP_GC_ROOT_STR(_t%d); ", tlo);
      buf_printf(b, "const char *_t%d = ", thi); emit_expr(c, argv[1], b);
      buf_puts(b, "; ");
      /* a receiver that can be nil is CRuby's NoMethodError once the bounds
         have run: the byte compare took it for "" */
      if (!recv_never_nil(c, recv)) { nil_recv_check("between?", tv, b); buf_puts(b, " "); }
      buf_puts(b, "(");
      emit_str_between_cmp(tv, tlo, ">=", b);
      buf_puts(b, " && ");
      emit_str_between_cmp(tv, thi, "<=", b);
      buf_puts(b, "); })");
      return 1;
    }
    /* A Bignum receiver: sp_Bigint* can't be compared with >=/<= (that is a
       pointer comparison); route through sp_bigint_cmp, coercing an int bound
       to a Bignum first (#2863). */
    if (rt == TY_BIGINT) {
      int tv = ++g_tmp;
      /* the receiver is held across the bounds' evaluation, which can
         allocate (#4049) */
      buf_printf(b, "({ sp_Bigint *_t%d = ", tv); emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); (sp_bigint_cmp(_t%d, ", tv, tv);
      if (repr_of(c, argv[0]).big) emit_expr(c, argv[0], b);
      else { buf_puts(b, "sp_bigint_new_int("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); }
      buf_printf(b, ") >= 0 && sp_bigint_cmp(_t%d, ", tv);
      if (repr_of(c, argv[1]).big) emit_expr(c, argv[1], b);
      else { buf_puts(b, "sp_bigint_new_int("); emit_int_expr(c, argv[1], b); buf_puts(b, ")"); }
      buf_puts(b, ") <= 0); })");
      return 1;
    }
    /* An Integer receiver with a Bignum bound (`50.between?(1, 2 ** 100)`):
       comparing sp_int against sp_Bigint* with >=/<= is a pointer comparison.
       Coerce the receiver and each bound to Bignum and route through
       sp_bigint_cmp. (#2893) */
    if (rt == TY_INT &&
        (repr_of(c, argv[0]).big || repr_of(c, argv[1]).big)) {
      int tv = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = sp_bigint_new_int(", tv); emit_int_expr(c, recv, b);
      buf_printf(b, "); (sp_bigint_cmp(_t%d, ", tv);
      if (repr_of(c, argv[0]).big) emit_expr(c, argv[0], b);
      else { buf_puts(b, "sp_bigint_new_int("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); }
      buf_printf(b, ") >= 0 && sp_bigint_cmp(_t%d, ", tv);
      if (repr_of(c, argv[1]).big) emit_expr(c, argv[1], b);
      else { buf_puts(b, "sp_bigint_new_int("); emit_int_expr(c, argv[1], b); buf_puts(b, ")"); }
      buf_puts(b, ") <= 0); })");
      return 1;
    }
    /* An Integer/Float receiver with a Rational bound: `>=`/`<=` against an
       sp_Rational struct will not compile. Box both sides and compare through
       sp_poly_cmp_ck, which orders Rational against Integer/Float exactly (#3232). */
    /* So does a boxed bound that reaches here: the bounds a Symbol's proc
       hands on (`s.to_sym.to_proc.call(1)`, whose dispatch has an arm for
       between?) are boxed values, and the plain compare below was written
       against the box. */
    /* A Symbol receiver whose bounds are not both Symbols (a boxed one read
       out of a mixed Array): desugar_symbol_string_methods left the call on
       the Symbol, and the boxed compare orders Symbols by name and raises
       the incomparable ArgumentError for anything else, as CRuby does. */
    if (((ty_is_int_or_float(rt)) &&
         (repr_as_ty(c, argv[0]) == TY_RATIONAL || repr_as_ty(c, argv[1]) == TY_RATIONAL ||
          repr_as_ty(c, argv[0]) == TY_POLY || repr_as_ty(c, argv[1]) == TY_POLY)) ||
        (rt == TY_SYMBOL && (repr_as_ty(c, argv[0]) != TY_SYMBOL || repr_as_ty(c, argv[1]) != TY_SYMBOL))) {
      int ts = hoist_boxed_rooted(c, recv);
      int tlo = hoist_boxed_rooted(c, argv[0]), thi = hoist_boxed_rooted(c, argv[1]);
      buf_printf(b, "(sp_poly_cmp_ck(_t%d, _t%d) >= 0 && sp_poly_cmp_ck(_t%d, _t%d) <= 0)",
                 ts, tlo, ts, thi);
      return 1;
    }
    if (ty_is_numeric(rt)) {
      int tv = ++g_tmp;
      buf_puts(b, "({ "); emit_ctype(c, rt, b); buf_printf(b, " _t%d = ", tv);
      /* a nullable receiver has no between? when it is nil (#4567) */
      if (oint_kind(rt)) emit_scalar_operand_op(c, recv, "between?", b); else emit_expr(c, recv, b);
      buf_printf(b, "; (_t%d >= ", tv); emit_expr(c, argv[0], b);
      buf_printf(b, " && _t%d <= ", tv); emit_expr(c, argv[1], b); buf_puts(b, "); })");
      return 1;
    }
    /* Comparable#between? on a poly receiver (a user object read from a
       container / block param): compare through the boxed <=> hook, which
       raises the incomparable ArgumentError like CRuby. clamp already takes
       this path; between? was missing it (#3170). A class of the program
       that defines between? itself takes the call's dispatch instead, whose
       builtin arm comes back here. */
    if ((rt == TY_POLY || (ty_is_hash(rt) && cplan_hash_comparable(c))) && !user_defines_or_reads(c, name)) {
      int ts = hoist_boxed_rooted(c, recv);
      int tlo = hoist_boxed_rooted(c, argv[0]), thi = hoist_boxed_rooted(c, argv[1]);
      /* nil has no #between?, and the checked comparison below would call it
         an incomparable pair instead -- the Comparable ArgumentError, which
         belongs to the BOUND being incomparable, not to a missing method.
         Only this site knows the method's name. */
      buf_printf(b, "(sp_poly_recv_ck(_t%d, \"%s\"), "
                    "sp_poly_cmp_ck(_t%d, _t%d) >= 0 && sp_poly_cmp_ck(_t%d, _t%d) <= 0)",
                 ts, name, ts, tlo, ts, thi);
      c->args_in_call = recv;
      return 1;
    }
    /* Comparable: user type with <=> method, the module included
       (class_is_comparable); skip when the class defines or undefs between?, or
       a strict subclass answers it (subclass dispatch runs instead). */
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
      /* a String subclass's bounds are the String's own representation, not the class's:
         the boxed comparison reaches its <=> with each argument converted */
      /* (a Comparable class with no `<=>` of its own asks Object's, its
         default or one the program writes on Object, at run time as well) */
      int obj_cmp_b = mi_b < 0 && !between_undef && !between_sub && class_is_comparable(c, cid_b);
      /* (a `<=>` that takes more than the other operand, `def <=>(o, k = 0)`, is
         called by the checked comparison's hook, which fills what it omits; the
         direct call below passes the operand alone) */
      /* (and so is a bound a boxed slot holds, `Box.new(o).v`, which the direct call's typed operand cannot take) */
      int boxed_bound = repr_of(c, argv[0]).kind == RK_BOXED || repr_of(c, argv[0]).untyped ||
                        repr_of(c, argv[1]).kind == RK_BOXED || repr_of(c, argv[1]).untyped;
      if ((mi_b >= 0 && (user_cmp_needs_check(c, id, recv, cid_b) || c->classes[cid_b].ary_str ||
                         c->scopes[mi_b].nparams != 1 || boxed_bound)) || obj_cmp_b) {
        /* nil-capable `<=>`: checked comparisons (incomparable raises) */
        int ts = hoist_boxed_rooted(c, recv);
        int tlo = hoist_boxed_rooted(c, argv[0]), thi = hoist_boxed_rooted(c, argv[1]);
        buf_printf(b, "(sp_poly_cmp_ck(_t%d, _t%d) >= 0 && sp_poly_cmp_ck(_t%d, _t%d) <= 0)",
                   ts, tlo, ts, thi);
        return 1;
      }
      if (mi_b >= 0) {
        int ts = ++g_tmp, tlo = ++g_tmp, thi = ++g_tmp;
        const char *cname = c->classes[defcls_b].c_name;
        /* the `<=>` param may have widened to poly (sp_obj_clamp and the
           checked-comparison helpers call it through the boxed ABI): match
           the signature by boxing the bound temps when it did */
        Scope *cmp_sc = &c->scopes[mi_b];
        LocalVar *cp0 = cmp_sc->nparams > 0 && cmp_sc->pnames[0]
                        ? scope_local(cmp_sc, cmp_sc->pnames[0]) : NULL;
        int arg_poly = cp0 && cp0->type == TY_POLY;
        /* Compute each RHS into a local buffer first: emit_expr may itself
           hoist temps into g_pre (e.g. an arg `Temp.new(5)` roots its boxed
           int there). Doing that before writing our own `T _tN = ` prefix
           keeps the nested hoist from splitting our declaration line.
           Each temp is rooted as it is bound: the bounds are evaluated after
           the receiver and the second after the first, and any of the three
           may be a fresh object whose only reference is its temp. */
        Buf rb = expr_buf(c, recv);
        emit_indent(g_pre, g_indent);
        emit_ctype(c, rt, g_pre); buf_printf(g_pre, " _t%d = ", ts);
        buf_puts(g_pre, rb.p ? rb.p : ""); buf_puts(g_pre, ";\n"); free(rb.p);
        emit_pre_root(c, rt, ts);
        Buf lb; memset(&lb, 0, sizeof lb);
        if (arg_poly) emit_boxed(c, argv[0], &lb); else { Buf t = expr_buf(c, argv[0]); lb = t; }
        emit_indent(g_pre, g_indent);
        if (arg_poly) buf_puts(g_pre, "sp_RbVal"); else emit_ctype(c, rt, g_pre);
        buf_printf(g_pre, " _t%d = ", tlo);
        buf_puts(g_pre, lb.p ? lb.p : ""); buf_puts(g_pre, ";\n"); free(lb.p);
        emit_pre_root(c, arg_poly ? TY_POLY : rt, tlo);
        Buf hb; memset(&hb, 0, sizeof hb);
        if (arg_poly) emit_boxed(c, argv[1], &hb); else { Buf t = expr_buf(c, argv[1]); hb = t; }
        emit_indent(g_pre, g_indent);
        if (arg_poly) buf_puts(g_pre, "sp_RbVal"); else emit_ctype(c, rt, g_pre);
        buf_printf(g_pre, " _t%d = ", thi);
        buf_puts(g_pre, hb.p ? hb.p : ""); buf_puts(g_pre, ";\n"); free(hb.p);
        emit_pre_root(c, arg_poly ? TY_POLY : rt, thi);
        const char *cmp_fn = mc_method(c, cmp_sc);
        buf_printf(b, "(%s((sp_%s *)_t%d, _t%d) >= 0 && %s((sp_%s *)_t%d, _t%d) <= 0)",
                   cmp_fn, cname, ts, tlo,
                   cmp_fn, cname, ts, thi);
        return 1;
      }
    }
  }

  /* object_id: a stable integer id. Int uses MRI's 2n+1; pointer-backed
     values use the pointer bit pattern; a symbol's is SP_SYM_OBJECT_ID of
     its interned id, apart from every other kind's. The immediates have
     fixed ids: nil is 4, false is 0, true is 20. */
  if (is_object_id_name(name) && recv >= 0 && argc == 0 &&
      /* a method or a generated READER of this name owns it on a concrete
         object, as in CRuby (which warns and defines it): fall through to
         its call or the member read, which the inference already typed
         (#4190); not for the builtin's own call (builtin_only: a super's) */
      !(ty_is_object(rt) && call_answers(c, id, ty_object_class(rt), name, 0, NULL)) &&
      /* nor on a boxed receiver a class of the program answers it for: the
         dispatch runs that class's method, and the builtin's id the rest */
      !cplan_boxed_own_call(c, id)) {
    /* a nullable Integer or Float whose nil flag is set is nil, whose id
       is nil's */
    if ((ty_is_int_or_float(rt)) && repr_has_opt(c, recv)) {
      char ref[24];
      buf_puts(b, "({ "); emit_sentinel_bind(c, rt, recv, ref, sizeof ref, b);
      emit_slot_truthy(rt, ref, b);
      if (rt == TY_INT) buf_printf(b, " ? (sp_int)(2*(uintptr_t)%s.v+1) : SP_NIL_OBJECT_ID; })", ref);
      else buf_printf(b, " ? sp_rbval_hash_key(sp_box_float(%s.v)) : SP_NIL_OBJECT_ID; })", ref);
    }
    /* (2n+1 in unsigned arithmetic: an Integer past half the range would
       overflow the signed product) */
    else if (rt == TY_INT) { buf_puts(b, "((sp_int)(2*(uintptr_t)("); emit_expr(c, recv, b); buf_puts(b, ")+1))"); }
    else if (rt == TY_SYMBOL) { buf_puts(b, "SP_SYM_OBJECT_ID("); emit_expr(c, recv, b); buf_puts(b, ")"); }
    else if (rt == TY_NIL) { buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), SP_NIL_OBJECT_ID)"); }
    else if (rt == TY_BOOL) { buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") ? SP_TRUE_OBJECT_ID : SP_FALSE_OBJECT_ID)"); }
    /* a class value: the identity its box carries (its id, or the name a
       name-backed class boxes by), so a boxed copy of it answers the same */
    else if (rt == TY_CLASS) {
      buf_puts(b, "sp_poly_object_id(sp_box_class(");
      emit_expr(c, recv, b);
      buf_puts(b, "))");
    }
    /* a boxed value: an immediate's id is the one the typed arms above
       answer for it, any other value's its identity (sp_poly_object_id) */
    else if (rt == TY_POLY) {
      /* the call typed as a box (a program class aliasing `object_id` to a
         method the compiler cannot read types a poly receiver's call so):
         the id boxed for it, where the C stored an sp_int into the sp_RbVal */
      int boxed_ans = repr_of(c, id).kind == RK_BOXED;
      buf_puts(b, boxed_ans ? "sp_box_int(sp_poly_object_id(" : "sp_poly_object_id(");
      emit_expr(c, recv, b);
      buf_puts(b, boxed_ans ? "))" : ")");
    }
    else if (ty_is_string(rt) ||
             (comp_recv_type(c, recv) == TY_STRING && repr_of(c, recv).may_nil)) {
      buf_puts(b, "sp_poly_object_id(");
      emit_boxed(c, recv, b);
      buf_puts(b, ")");
    }
    /* unboxed value structs have no identity: derive a stable Integer from
       the value hash (see the identity note in docs/limitations.md) */
    else if (rt == TY_COMPLEX || rt == TY_RATIONAL || rt == TY_RANGE || rt == TY_FLOAT_RANGE ||
             rt == TY_STR_RANGE || rt == TY_TIME || rt == TY_FLOAT) {
      buf_puts(b, "sp_rbval_hash_key("); emit_boxed(c, recv, b); buf_puts(b, ")");
    }
    else { buf_puts(b, "sp_identity_object_id("); emit_expr(c, recv, b); buf_puts(b, ")"); }
    return 1;
  }

  /* #hash: box the receiver and run it through sp_rbval_hash_key -- the same
     hashing the Hash container uses to bucket keys, so `h[k]` and `k.hash`
     agree. A boxed user object routes through sp_obj_hash_hook, which dispatches
     to a user-defined #hash (or pointer identity as Object#hash's default). */
  /* the builtin's own Object#hash of a program object (builtin_only: the call a super is lowered to) is its
     identity, the address the runtime's key takes for an object without a hash of its own; never through
     sp_obj_hash_hook, which comes back into the program's hash, the method holding the super */
  if (is_hash_name(name) && recv >= 0 && argc == 0 && ty_is_object(rt) && cplan_builtin_call(c, id) &&
      !c->classes[ty_object_class(rt)].is_struct) {
    buf_puts(b, repr_opt_producer(c, id) ? "sp_oint_of((sp_int)(uintptr_t)(" : "((sp_int)(uintptr_t)(");
    emit_expr(c, recv, b);
    buf_puts(b, "))");
    return 1;
  }
  /* a boxed receiver that may be an object whose class answers hash with a
     method or reader is left to the dispatch, so non-Integer returns,
     optional parameters, and visibility checks match CRuby */
  if (is_hash_name(name) && recv >= 0 && argc == 0 && rt == TY_POLY && cplan_boxed_own_call(c, id)) return 0;
  if (is_hash_name(name) && recv >= 0 && argc == 0 &&
      rt != TY_MATCHDATA &&   /* MatchData has a dedicated content hash (#3014) */
      (!ty_is_object(rt) ||
       /* (nor a def or a reader named hash, `attr_reader :hash`, that answers the call) */
       (!call_answers(c, id, ty_object_class(rt), name, 0, NULL) &&
        /* structs keep their dedicated value-based hash arm below */
        !c->classes[ty_object_class(rt)].is_struct))) {
    /* The key is never nil, but a user #hash that may answer nil types every
       boxed receiver's #hash as a nullable Integer, and the consumer of such
       a call reads an oint: lift the key into one there. */
    if (repr_opt_producer(c, id)) buf_puts(b, "sp_oint_of(");
    buf_puts(b, "sp_rbval_hash_key("); emit_boxed(c, recv, b); buf_puts(b, ")");
    if (repr_opt_producer(c, id)) buf_puts(b, ")");
    return 1;
  }

  /* nil? on a string: a nullable string carries NULL (e.g. a scan miss);
     a stage-2 builtin-op row (builtin_ops.c) */
  if (recv >= 0 && rt == TY_STRING && emit_builtin_op_stage(c, id, recv, rt, name, 2, b)) return 1;
  /* nil? on concrete receivers: nullable oint flag, NULL pointer, symbol sentinel,
     or constant false for non-nullable value types. */
  if (recv >= 0 && argc == 0 && idop == IDOP_NIL_P) {
    if (oint_kind(rt)) {
      if (repr_has_opt(c, recv)) { buf_puts(b, "(("); emit_oint_expr(c, recv, rt, b); buf_puts(b, ").nil)"); }
      else { buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 0)"); }
      return 1;
    }
    if (ty_is_array(rt) || ty_is_hash(rt) ||
        rt == TY_FIBER || rt == TY_PROC || rt == TY_CURRY || rt == TY_RANDOM ||
        rt == TY_METHOD || rt == TY_IO || rt == TY_TIME ||   /* an sp_Time pointer, NULL for nil (#11343) */
        rt == TY_MATCHDATA || rt == TY_REGEX || rt == TY_EXCEPTION || rt == TY_BIGINT) {
      buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") == NULL)");
      return 1;
    }
    /* nil? on a symbol: a nilable symbol slot -- an ivar no write has reached,
       a symbol-valued miss -- carries the (sp_sym)-1 sentinel, which a real
       symbol never is. */
    if (rt == TY_SYMBOL) {
      buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") == (sp_sym)-1)");
      return 1;
    }
    if (rt == TY_RANGE || rt == TY_COMPLEX || rt == TY_RATIONAL ||
        rt == TY_BOOL || rt == TY_CLASS) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 0)");
      return 1;
    }
  }
  /* predicates and counts on an empty array literal fold to constants (the block,
     if any, never runs; `[]` has no side effects). */
  if (recv >= 0 && nt_kind(nt, recv) == NK_ArrayNode &&
      ({ int _n = 0; nt_arr(nt, recv, "elements", &_n); _n == 0; })) {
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
  /* nil?/frozen?/empty?/to_h/sum/min/max/minmax/is_a?(Hash) on an empty hash
     literal fold to constants (a Hash is never nil; a bare {} is unfrozen and empty). */
  if (recv >= 0 && nt_type(nt, recv) &&
      (nt_is_hash_kind(nt_kind(nt, recv))) &&
      ({ int _n = 0; nt_arr(nt, recv, "elements", &_n); _n == 0; })) {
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
          /* {}.sum == the init (or 0) (#2416). A nil or Boolean init has no scalar
             slot to be answered in and the call is typed poly for it, so the init
             has to be boxed there -- emitted raw, `{}.sum(nil)` answered 0. */
          int hst_boxed = repr_of(c, id).kind == RK_BOXED;
          if (argc == 0) buf_puts(b, hst_boxed ? "sp_box_int(0)" : "0");
          else if (hst_boxed) emit_boxed(c, argv[0], b);
          else emit_expr(c, argv[0], b);
          return 1;
        }
        break;
      case EH_MINMAX: {
        int t2 = ++g_tmp;
        buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                      " sp_PolyArray_push(_t%d, sp_box_nil()); sp_PolyArray_push(_t%d, sp_box_nil()); _t%d; })",
                   t2, t2, t2, t2, t2);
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

  /* Class.===(obj): equivalent to obj.is_a?(Class). Receiver is a class
     constant, either a bare `Integer` or a top-level `::Integer` (a
     ConstantPathNode with no parent), both naming the class in "name". (#2889) */
  if (recv >= 0 && argc == 1 && is_case_eq(name) && nt_type(nt, recv) &&
      /* a constant holding a value (`M = Object.new; def M.===`, `R = 1..3`)
         is that value's #===, not a class test */
      (repr_as_ty(c, recv) == TY_CLASS || repr_as_ty(c, recv) == TY_UNKNOWN) &&
      (nt_kind(nt, recv) == NK_ConstantReadNode ||
       (nt_kind(nt, recv) == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0) ||
       /* a parented path is this same static dispatch only when its FULL
          qualified name is a known builtin (exception) class -- Errno::ENOENT
          === e. Typing alone is not enough: the leaf fallback types
          Math::String as a class by its leaf, and claiming it here would
          answer String === instead of the NameError the qualified constant
          deserves. */
       (nt_kind(nt, recv) == NK_ConstantPathNode && ({
          char _prq[192];
          const char *_prn = const_node_builtin_name(c, recv);
          if (!_prn) _prn = isa_const_qualname(nt, recv, _prq, sizeof _prq);
          _prn && (builtin_class_id(_prn) != 0 || is_builtin_exception_name(_prn)); })))) {
    char rq[192];
    int rci = -1;
    const char *cn = isa_match_class(c, recv, rq, sizeof rq, &rci);
    if (cn) {
      Repr at2r = repr_of(c, argv[0]);
      TyKind at2 = at2r.as_ty;
      /* An Integer, Float or String argument is nil where its nil flag is
         set (a String's NULL), which the scalar type cannot say:
         `Integer === x` answered
         true and `NilClass === x` false for a nil x (emit_scalar_class_test). */
      if (emit_scalar_class_test(c, argv[0], at2, cn, rci, 0, b)) return 1;
      /* TrueClass/FalseClass/NilClass === <literal/typed value>: decide
         statically from the arg's node kind or scalar type. */
      NodeKind ak = nt_kind(nt, argv[0]);
      if (is_immediate_class_name(cn) && (rci < 0 || class_is_builtin_class_reopen(c, rci))) {
        int yn = -1, cslot = builtin_core_class_slot(cn);
        if (cslot == CORE_NILCLASS && at2 == TY_CLASS && !nt_is_const_ref_kind(ak)) {
          buf_puts(b, "sp_class_nil_p("); emit_expr(c, argv[0], b); buf_puts(b, ")");
          return 1;
        }
        /* an object slot holds nil as NULL: asked at run time below */
        if (cslot == CORE_NILCLASS)
          yn = (at2 == TY_NIL || (ak == NK_NilNode)) ? 1 :
               (at2 != TY_POLY && at2 != TY_EXCEPTION && !ty_is_object(at2) ? 0 : -1);
        else if (cslot == CORE_TRUECLASS)
          yn = (ak == NK_TrueNode) ? 1 : (ak == NK_FalseNode) ? 0 : (at2 != TY_BOOL && at2 != TY_POLY ? 0 : -1);
        else
          yn = (ak == NK_FalseNode) ? 1 : (ak == NK_TrueNode) ? 0 : (at2 != TY_BOOL && at2 != TY_POLY ? 0 : -1);
        if (yn >= 0) { buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_printf(b, "), %d)", yn); return 1; }
      }
      /* an exception instance matches by name up its class chain (#2759) */
      if (at2 == TY_EXCEPTION && (is_exc_name(cn) || is_builtin_class_name(cn))) {
        const char *en = (rci >= 0 && !class_is_builtin_reopen(c, rci)) ? class_ruby_name(c, rci) : cn;
        buf_puts(b, "sp_exc_is_a("); emit_expr(c, argv[0], b);
        buf_printf(b, ", \"%s\")", en ? en : cn);
        return 1;
      }
      if (at2 == TY_METHOD && at2r.kind != RK_BOXED &&
          (rci < 0 || class_is_builtin_class_reopen(c, rci)) &&
          (sp_streq(cn, "Method") || sp_streq(cn, "UnboundMethod"))) {
        int tm = ++g_tmp;
        buf_printf(b, "({ sp_BoundMethod *_t%d = ", tm); emit_expr(c, argv[0], b);
        buf_printf(b, "; (sp_bool)(_t%d && %s_t%d->unbound); })",
                   tm, sp_streq(cn, "UnboundMethod") ? "" : "!", tm);
        return 1;
      }
      /* a Monitor and a Thread::Mutex share TY_MUTEX, a SizedQueue and a
         Thread::Queue TY_QUEUE: the object's flag (its reentrancy, its
         bound) tells them apart, as is_a? reads it */
      if ((at2 == TY_MUTEX || at2 == TY_QUEUE) && at2r.kind != RK_BOXED && (rci < 0 || class_is_builtin_class_reopen(c, rci))) {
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
      int yes = ty_matches_class(c, at2, cn, rci, 0);
      if (yes >= 0) {
        buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_printf(b, "), %d)", yes);
        return 1;
      }
      /* a user object, or a builtin value whose class conditionally mixes in
         this module: only the runtime class chain knows */
      if (ty_is_object(at2) || (rci >= 0 && at2r.kind != RK_BOXED && builtin_reopen_includes_module(c, rci))) {
        g_cgp.needs_class_machinery = 1;
        buf_puts(b, "sp_poly_is_a("); emit_boxed(c, argv[0], b); buf_puts(b, ", ");
        emit_expr(c, recv, b); buf_puts(b, ")");
        return 1;
      }
      /* arg type is poly or unknown: runtime tag check */
      if (at2r.kind == RK_BOXED) {
        int tv = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, argv[0], b); buf_printf(b, "; ");
        char v[32]; snprintf(v, sizeof v, "_t%d", tv);
        emit_poly_isa_test(c, cn, rci, v, 0, b);
        buf_puts(b, "; })");
        return 1;
      }
    }
  }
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
  Buf cond = {0};
  int n = 0;
  int nk = 0;
  const int *ks = cplan_ie_own_cands(c, nt_str(c->nt, id, "name"), &nk);
  for (int q = 0; q < nk; q++) {
    int k = ks[q];
    if (!c->classes[k].instantiated || !cplan_ie_own_class(c, id, k)) continue;
    buf_printf(&cond, "%s_t%d.cls_id == %d", n++ ? " || " : "", tv, k);
  }
  int sv_node = g_ie_split_node, sv_side = g_ie_split_side;
  int vs = view_bind_temp(recv, tv);
  for (int side = n ? 1 : 2; side <= 2; side++) {
    Buf ab = {0}, vb = {0};
    CgPre sv_pre = cg_pre_enter(&ab, g_indent + 1);
    g_ie_split_node = id; g_ie_split_side = side;
    emit_call(c, id, &vb);
    cg_pre_leave(sv_pre);
    emit_indent(g_pre, g_indent);
    if (side == 1) buf_printf(g_pre, "if (_t%d.tag == SP_TAG_OBJ && (%s)) {\n", tv, cond.p);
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
  g_ie_split_node = sv_node; g_ie_split_side = sv_side;
  free(cond.p);
  buf_printf(b, "_t%d", tr);
  return 1;
}

/* instance_eval / instance_exec with a block, run with the receiver as self (direct, or through a trampoline) */
int emit_call_instance_eval_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc) {
  enum { IEOP_NONE = 0, IEOP_EVAL, IEOP_EXEC };
  static const ObjNameOp ie_ops[] = {
    {"instance_eval", IEOP_EVAL},
    {"instance_exec", IEOP_EXEC},
  };
  uint8_t ieop = OBJ_NAME_OP(ie_ops, name);
  int ie_direct = recv >= 0 && ieop != IEOP_NONE;
  /* (the class-id dispatch side of a split: the call is the program's method) */
  if (ie_direct && g_ie_split_node == id && g_ie_split_side == 1) return 0;
  if (ie_direct && g_ie_split_node != id && nt_ref(nt, id, "block") >= 0 &&
      repr_of(c, recv).kind == RK_BOXED && cplan_ie_poly_own(c, id))
    return emit_ie_own_split(c, id, recv, b);
  /* a nested block's ivars are its own receiver's */
  if (ie_direct && g_cg.self.ie_nil_ivars && g_cg.self.ie_nil_ivars != id + 1) {
    int sv_nil = g_cg.self.ie_nil_ivars; g_cg.self.ie_nil_ivars = 0;
    emit_call(c, id, b);
    g_cg.self.ie_nil_ivars = sv_nil;
    return 1;
  }
  if (ie_direct && g_cg.arm.ie_poly_node != id && repr_of(c, recv).kind == RK_BOXED && emit_ie_poly(c, id, b))
    return 1;
  /* instance_eval/exec on a non-object receiver (nil, a scalar): the block runs
     with self = the receiver. The object splice below needs a cls_id/ivar
     layout, so handle the non-object case directly here -- bind the params
     (exec: the call args; eval: the receiver) and emit the body, self boxed
     (a self-using body dispatches through the poly runtime). (#2956) */
  if (ie_direct && recv >= 0) {
    int orig_blk = nt_ref(nt, id, "block");
    int nblk = orig_blk;
    Repr nrr = repr_of(c, recv);
    TyKind nrt = nrr.as_ty;
    int own_cm = 0;
    if (nrt == TY_CLASS) {
      int rci = class_recv_static_ci(c, recv);
      if (rci < 0) rci = self_class_static_ci(c, recv);
      if (rci >= 0 && cplan_has_method(c, id, rci, name, CT_CMETHOD)) own_cm = 1;
    }
    if (!own_cm && !ty_is_object(nrt)) nblk = resolve_forwarded_block(c, nblk);
    int nblk_fwd = (nblk != orig_blk);
    int nexec = (ieop == IEOP_EXEC);
    if (!own_cm && !ty_is_object(nrt) && nblk >= 0 &&
        nt_kind(nt, nblk) == NK_BlockNode) {
      int nbp = nt_ref(nt, nblk, "parameters");
      int ninner = nbp >= 0 ? nt_ref(nt, nbp, "parameters") : -1;
      int npnode = ninner >= 0 ? ninner : nbp;
      int nnp = 0; const int *nreqs = npnode >= 0 ? nt_arr(nt, npnode, "requireds", &nnp) : NULL;
      int niac; const int *niav = nt_call_args(nt, id, &niac);
      int nbody = nt_ref(nt, nblk, "body");
      int nbn = 0; const int *nbb = nbody >= 0 ? nt_arr(nt, nbody, "body", &nbn) : NULL;
      /* The block's ivars are the receiver's, and this one has none spinel
         lays out: they read nil, as on a fresh object (emit_ie_poly's
         non-object arm), where the caller's own were read and written. A
         write has nowhere to go, and is refused. A class method's own self
         keeps its ivars: they are the ones the method reads. */
      int own_self = nrt == TY_CLASS && nt_kind(nt, recv) == NK_SelfNode &&
                     !g_cg.self.ie_nil_ivars && g_cg.self.ie_class_id < 0;
      { int w = own_self ? -1 : ie_body_ivar_write(nt, nbody);
        /* an omitted optional parameter's default runs under the receiver too */
        if (w < 0 && !own_self) w = ie_body_ivar_write(nt, nt_ref(nt, nblk, "parameters"));
        if (w >= 0)
          unsupported_feature(c, w, "an instance variable written in a block that instance_exec or instance_eval runs "
                                    "on a value with no instance variable layout (nil, a builtin value, Object.new): "
                                    "the value has no slot to hold it at run time"); }
      int tself = ++g_tmp;
      /* The result belongs to the caller. A forwarded block's view can
         change the inferred representation while its body is in scope. */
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
        /* a fresh boxed receiver is rooted while a body that reads self
           and can allocate runs, as the object splice's receiver is; the
           dispatch over several classes roots the value it switches on */
        if (!is_cls_ie && g_cg.arm.ie_poly_node != id && ie_value_box_fresh(c, recv, nrt) &&
            ie_value_body_reads_self(nt, nblk) && operand_may_allocate(c, nblk)) {
          emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", tself);
        }
      }
      /* instance_exec binds its arguments as a yield binds them
         (emit_block_binds); instance_eval hands each parameter the receiver */
      int sv_nargov = g_argov.n;
      /* the arguments are the caller's: they run first, reading its ivars,
         into temps the binds read (as the object splice does); the block's
         defaults and body run under the receiver */
      CgSelfState ie_outer = g_cg.self;   /* (the self a lazy chain built outside the block reads: ie_self_outside) */
      int sv_nil_ie = g_cg.self.ie_nil_ivars; g_cg.self.ie_nil_ivars = 0;
      if (nexec) emit_args_off_self(c, niav, niac, g_pre);
      g_cg.self.ie_nil_ivars = own_self ? 0 : id + 1;
      BiRen nbi = { .cs_nren = g_ren.n, .ie_exec = nexec };
      nbi.bi_nren = nblk_fwd && g_cg.yield.block_nren < nbi.cs_nren ? g_cg.yield.block_nren : nbi.cs_nren;
      nbi.cnt = nbi.cs_nren - nbi.bi_nren;
      if (nexec) {
        /* into a side buffer: a value's own prelude drains into g_pre first */
        Buf bb; memset(&bb, 0, sizeof bb);
        /* (a default that reads self reads the receiver, as the body does) */
        char dselfb[32]; snprintf(dselfb, sizeof dselfb, "_t%d", tself);
        CgSelfBind sv_dsb = cg_self_bind(dselfb, is_cls_ie ? NULL : ".", g_cg.self.emitting_class_id);
        int dsnap = view_push_ie_body(c, nbody, -2 - id, -1, 0);
        emit_block_binds(c, nblk, niav, niac, &bb, g_indent, 0, nblk_fwd ? &nbi : NULL);
        view_pop(c, dsnap);
        cg_self_unbind(sv_dsb);
        buf_drain_to(&bb, g_pre);
      }
      else {
        if (nblk_fwd) bi_block_side(&nbi);
        char tself_b[32]; snprintf(tself_b, sizeof tself_b, "_t%d", tself);
        for (int p = 0; p < nnp; p++) {
          const char *pn = nreqs ? nt_str(nt, nreqs[p], "name") : NULL;
          if (!pn) continue;
          LocalVar *plv = scope_local(comp_scope_of(c, nreqs[p]), pn);
          if (!plv || plv->type == TY_UNKNOWN) continue;   /* unused param */
          emit_indent(g_pre, g_indent);
          if (plv->type == TY_POLY) buf_printf(g_pre, is_cls_ie ? "lv_%s = sp_box_class(_t%d);\n" : "lv_%s = _t%d;\n", rename_local(pn), tself);
          else if (plv->type == TY_CLASS) buf_printf(g_pre, is_cls_ie ? "lv_%s = _t%d;\n" : "lv_%s = sp_poly_to_class(_t%d);\n", rename_local(pn), tself);
          else { buf_printf(g_pre, "lv_%s = ", rename_local(pn)); emit_ie_param_default(c, plv->type, g_pre); buf_puts(g_pre, ";\n"); }
        }
        if (nblk_fwd) bi_method_side(&nbi);
        (void)tself_b;
      }
      if (!nexec && (block_keyword_name(c, nblk, 0) || block_kwrest_name(c, nblk)))
        emit_block_kw_binds(c, nblk, -1, comp_scope_of(c, nblk), g_pre, g_indent, 0, nblk_fwd ? &nbi : NULL);
      view_unbind(sv_nargov);
      Repr nbtr = repr_of(c, nbn > 0 ? nbb[nbn - 1] : -1);
      TyKind nbt = nbn > 0 ? nbtr.as_ty : TY_NIL;
      char selfb[32]; snprintf(selfb, sizeof selfb, "_t%d", tself);
      CgSelfBind sv_sb = cg_self_bind(selfb, is_cls_ie ? NULL : ".", g_cg.self.emitting_class_id);
      /* (a lazy chain held in a local built outside the block, forced in
         it, reads the self it was built under, as in the object splice) */
      int nie_frame = ie_nframes < 32 ? ie_nframes++ : -1;
      if (nie_frame >= 0) { ie_frames[nie_frame].outer = ie_outer; ie_frames[nie_frame].blk = nblk; ie_frames[nie_frame].own = comp_scope_of(c, id)->idx; ie_frames[nie_frame].sc = -1; }
      CgYieldState sv_nyield = g_cg.yield;
      if (nblk_fwd) {
        bi_block_side(&nbi);
        g_cg.yield.block_id = g_cg.yield.fallback; g_cg.yield.fallback = -1;
        g_cg.yield.block_param_name = g_cg.yield.block_owner_param_name;
        g_cg.yield.block_owner_param_name = g_cg.yield.fallback_param_name;
      }
      int nsnap = view_push_ie_body(c, nbody, -2 - id, -1, 0);
      /* a `next` in the body ends the block with its value: the body runs in
         the do {} while (0) its `continue` leaves, its value into a box */
      if (nbn > 0 && vp_first_jump(nt, nbody, VJ_NEXT) >= 0) {
        int tr = ++g_tmp;
        char trb[24]; snprintf(trb, sizeof trb, "_t%d", tr);
        emit_indent(g_pre, g_indent); emit_root_rbval(g_pre, tr, "sp_box_nil()", "\n");
        emit_block_value_into(c, nblk, trb, 1, BV_DEST_DEFAULT, g_indent);
        view_pop(c, nsnap);
        g_cg.yield = sv_nyield;
        if (nblk_fwd) { bi_method_side(&nbi); ren_copy_free(&nbi.k); }
        cg_self_unbind(sv_sb);
        g_cg.self.ie_nil_ivars = sv_nil_ie;
        if (nie_frame >= 0) ie_nframes = nie_frame;
        if (call_result.kind == RK_BOXED || ty_is_untyped(call_result.as_ty)) buf_puts(b, trb);
        else if (call_result.opt_producer) emit_unbox_nilable_repr(c, call_result, trb, b);
        else emit_unbox_repr(c, call_result, trb, b);
        return 1;
      }
      emit_block_lead(c, nbody, nbn - 1, g_pre, g_indent);
      if (nbn == 0) {
        view_pop(c, nsnap);
        g_cg.yield = sv_nyield;
        if (nblk_fwd) { bi_method_side(&nbi); ren_copy_free(&nbi.k); }
        cg_self_unbind(sv_sb);
        g_cg.self.ie_nil_ivars = sv_nil_ie;
        if (nie_frame >= 0) ie_nframes = nie_frame;
        buf_puts(b, "sp_box_nil()"); return 1;
      }
      int nscalar = is_scalar_ret(nbt) && !ty_is_nil_void_or_unknown(nbt);
      int cls_fwd_tail = 0;
      if (is_cls_ie && nblk_fwd && call_forwards_own_block(c, id)) {
        Scope *fsc = comp_scope_of(c, id);
        int fmi = fsc ? (int)(fsc - c->scopes) : -1;
        cls_fwd_tail = fmi >= 0 && node_is_scope_tail(c, fmi, id);
      }
      int nbox = (cls_fwd_tail ? g_cg.fn.res.poly : call_result.kind == RK_BOXED) && nbtr.kind != RK_BOXED;
      /* an Integer or Float tail the consumer takes with its nil (a
         receiver without the ivar reads it nil): held as the oint */
      if (nscalar && oint_kind(nbt) && (call_result.opt_producer || (cls_fwd_tail && g_cg.fn.res.oint) || nbox)) {
        int tr = ++g_tmp;
        Buf vb; memset(&vb, 0, sizeof vb);
        emit_oint_expr(c, nbb[nbn - 1], nbt, &vb);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(nbt), tr, vb.p ? vb.p : oint_nil(nbt)); free(vb.p);
        view_pop(c, nsnap);
        g_cg.yield = sv_nyield;
        if (nblk_fwd) { bi_method_side(&nbi); ren_copy_free(&nbi.k); }
        cg_self_unbind(sv_sb);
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
        if (nres_h) buf_printf(g_pre, " _t%d = %s; SP_GC_ROOT(_t%d);\n", tr, vb.p ? vb.p : "NULL", tr);
        else buf_printf(g_pre, " _t%d = %s;\n", tr, vb.p ? vb.p : "0");
        free(vb.p);
        view_pop(c, nsnap);
        g_cg.yield = sv_nyield;
        if (nblk_fwd) { bi_method_side(&nbi); ren_copy_free(&nbi.k); }
        cg_self_unbind(sv_sb);
        char trb[24]; snprintf(trb, sizeof trb, "_t%d", tr);
        if (nbox) emit_boxed_text(c, nbt, trb, b);
        else buf_puts(b, trb);
      }
      else {
        Buf vb = expr_buf(c, nbb[nbn - 1]);
        view_pop(c, nsnap);
        g_cg.yield = sv_nyield;
        if (nblk_fwd) { bi_method_side(&nbi); ren_copy_free(&nbi.k); }
        cg_self_unbind(sv_sb);
        if (nbox && vb.p) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "%s;\n", vb.p); }
        buf_printf(b, "%s", vb.p && !nbox ? vb.p : "sp_box_nil()"); free(vb.p);
      }
      g_cg.self.ie_nil_ivars = sv_nil_ie;
      if (nie_frame >= 0) ie_nframes = nie_frame;
      return 1;
    }
    /* Non-object receiver (e.g. TY_CLASS) forwarding &block when caller passed
       no block (nblk < 0) or a runtime proc (g_yield_proc_ref) or a stored proc. */
    if (!own_cm && !ty_is_object(nrt) && orig_blk >= 0 && nt_kind(nt, orig_blk) == NK_BlockArgumentNode) {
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
        buf_printf(g_pre, "if (!_t%d) sp_raise_cls(\"%s\", \"%s\");\n", tp, nexec ? "LocalJumpError" : "ArgumentError",
                   nexec ? "no block given" : "wrong number of arguments (given 0, expected 1..3)");
        char ref[64]; snprintf(ref, sizeof ref, "sp_ie_bind(_t%d, _t%d)", tp, tr);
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
          emit_args_off_self(c, av, an, g_pre);
        }
        view_unbind(sv_nargov);
        buf_printf(b, "(sp_raise_cls(\"%s\", \"%s\"), ", nexec ? "LocalJumpError" : "ArgumentError",
                   nexec ? "no block given" : "wrong number of arguments (given 0, expected 1..3)");
        emit_ie_param_default(c, repr_as_ty(c, id), b);
        buf_puts(b, ")");
        return 1;
      }
      if (nblk >= 0 && nt_kind(nt, nblk) == NK_BlockArgumentNode && nrt == TY_CLASS &&
          emit_ie_untraced(c, id, recv, nblk, b))
        return 1;
    }
  }
  int ie_tramp = 0;
  /* receiverless instance_eval/exec inside an instance method: self is the
     receiver. Lower it like a direct call with self aliased into the temp. */
  int ie_self_cls = -1;
  if (!ie_direct && recv < 0) {
    ie_self_cls = ie_implicit_self_class(c, id);
    if (ie_self_cls >= 0) ie_direct = 1;
    if (ie_self_cls >= 0 && g_cg.self.emitting_class_id >= 0 && g_cg.self.emitting_class_id != ie_self_cls &&
        is_descendant(c, g_cg.self.emitting_class_id, ie_self_cls))
      ie_self_cls = g_cg.self.emitting_class_id;
  }
  if (!ie_direct)
    ie_tramp = cplan_ie_trampoline(c, id, recv, name, &ie_self_cls);
  if (ie_direct || ie_tramp) {
    int blk = nt_ref(nt, id, "block");
    /* the block forwarded is the enclosing method's own, whose sites' blocks
       answer different kinds or one of which has a boxed receiver, on a
       receiver not dispatched by class: the
       call is boxed (infer_call's instance_exec arm), so is this site's value */
    int ie_fwd_boxed = 0;
    /* the block spliced is the one the enclosing splice was given, so its
       body is that block's definition-site code (as a yield splices it) */
    int ie_blk_fwd = 0;
    if (nt_call_has_block_arg(nt, id) && call_forwards_own_block(c, id) &&
        g_cg.arm.ie_poly_node != id && (recv < 0 || repr_as_ty(c, recv) != TY_POLY)) {
      Scope *fsc = comp_scope_of(c, id);
      int fmi = fsc ? (int)(fsc - c->scopes) : -1;
      ie_fwd_boxed = fmi >= 0 && !node_is_scope_tail(c, fmi, id) && (yield_value_diverges(c, fmi) || yield_boxed_site(c, fmi));
    }
    /* `instance_exec(args, &b)` forwarding the enclosing (now-inlined) method's
       block param: the real block is the literal active at the inline splice,
       so resolve the BlockArgumentNode to it (as `inner(&block)` does). */
    if (nt_call_has_block_arg(nt, id)) {
      if (emit_ie_proc(c, id, recv, ie_self_cls, blk, ie_direct ? 0 : ie_tramp, b)) return 1;
      if (ie_direct && recv >= 0 && nt_int(nt, id, "ie_usite", 0) && emit_ie_untraced(c, id, recv, blk, b)) return 1;
      if (ie_direct && recv >= 0 && emit_ie_non_proc_block(c, id, recv, blk, b)) return 1;
      int is_exec = (ieop == IEOP_EXEC);
      if (g_cg.yield.block_id < 0 && ie_direct && recv < 0 && (is_exec || argc == 0) &&
          resolve_forwarded_block(c, blk) < 0 && !g_cg.yield.proc_ref && !g_cg.fn.current_scope_is_lowered) {
        buf_printf(b, "(sp_raise_cls(\"%s\", \"%s\"), ", is_exec ? "LocalJumpError" : "ArgumentError",
                   is_exec ? "no block given" : "wrong number of arguments (given 0, expected 1..3)");
        emit_ie_param_default(c, repr_as_ty(c, id), b);
        buf_puts(b, ")");
        return 1;
      }
      blk = g_cg.yield.block_id;
      ie_blk_fwd = blk >= 0;
    }
    TyKind rtype = ie_self_cls >= 0 ? ty_object(ie_self_cls) : repr_as_ty(c, recv);
    if (blk >= 0 && ty_is_object(rtype) &&
        (ie_tramp || !cplan_has_method(c, id, ty_object_class(rtype), name, 0))) {
      int blk_body = nt_ref(nt, blk, "body");
      int ie_bn = 0; const int *ie_bb = blk_body >= 0 ? nt_arr(nt, blk_body, "body", &ie_bn) : NULL;
      int cls_id = ty_object_class(rtype);
      TyKind body_ty = ie_bn > 0 ? repr_as_ty(c, ie_bb[ie_bn - 1]) : TY_NIL;
      /* A value-carrying `next`/`break` bound to the splice can widen the
         result past the last expression's type (e.g. `next val + 1` is poly
         while the trailing `999` is int); size the temp to their union. */
      TyKind bn_ty = ie_splice_value_ty(c, blk_body);
      if (bn_ty != TY_UNKNOWN)
        body_ty = (body_ty == TY_NIL || body_ty == TY_UNKNOWN) ? bn_ty : ty_unify(body_ty, bn_ty);
      int scalar_res = is_scalar_ret(body_ty) && !ty_is_nil_void_or_unknown(body_ty);
      /* a number result that can be nil (the tail's own form: a nil-bit
         ivar write, a nullable read) is held as its oint, which the call
         answers (node_is_oint follows the tail) */
      int res_oint = scalar_res && oint_kind(body_ty) &&
                     ((ie_bn > 0 && repr_opt_producer(c, ie_bb[ie_bn - 1])) || repr_opt_producer(c, id));
      int tr = ++g_tmp, tres = ++g_tmp;
      int self_is_val = c->classes[cls_id].is_value_type;
      Buf rb; memset(&rb, 0, sizeof rb);
      if (ie_self_cls >= 0) buf_puts(&rb, g_cg.self.self);  /* implicit self */
      else emit_expr(c, recv, &rb);
      emit_indent(g_pre, g_indent);
      /* A value-type receiver is a stack struct, not a pointer: bind the
         rebound self by value and dereference its ivars with `.` in the
         splice. Value types are immutable, so the copy is transparent. */
      buf_printf(g_pre, "sp_%s %s_t%d = %s;\n", c->classes[cls_id].c_name,
                 self_is_val ? "" : "*", tr,
                 rb.p ? rb.p : (self_is_val ? "{0}" : "NULL"));
      free(rb.p);
      /* A fresh receiver no variable holds is rooted while a body that
         reads self and can allocate runs: a nested splice's `J.new`
         collected a fresh `K.new` receiver whose `@name` the body read
         after it (the dispatch over several classes roots the value it
         switches on) */
      if (!self_is_val && ie_self_cls < 0 && g_cg.arm.ie_poly_node != id &&
          operand_may_allocate(c, recv) && !expr_is_held_ref(c, recv) &&
          fiber_body_uses_self(c, blk) && operand_may_allocate(c, blk)) {
        emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tr);
      }
      int res_h = scalar_res && body_ty == TY_STRING && native_handle_wanted(c, id);
      if (res_oint) {
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(body_ty), tres, oint_nil(body_ty));
      }
      else if (scalar_res) {
        emit_indent(g_pre, g_indent); emit_repr_ctype(c, repr_rendered(c, body_ty, res_h), g_pre);
        if (res_h) buf_printf(g_pre, " _t%d = NULL; SP_GC_ROOT(_t%d);\n", tres, tres);
        else buf_printf(g_pre, " _t%d;\n", tres);
      }
      /* The arguments are the caller's, so a value that reads self runs
         here, before self switches, into a temp the binds below read:
         `O.new.instance_exec(@x) { |a| }` read O's @x, and the C did not
         build where O had none. The block's defaults, and a trampoline's
         own arguments, still run under the receiver, as its body does. */
      int ie_sv_argov = g_argov.n;
      { int iargs0 = nt_ref(nt, id, "arguments");
        int iac0 = 0; const int *iav0 = iargs0 >= 0 ? nt_arr(nt, iargs0, "arguments", &iac0) : NULL;
        emit_args_off_self(c, iav0, iac0, g_pre); }
      char selfbuf[320];   /* a class name plus a cast: 64 truncated the longest of them */ snprintf(selfbuf, sizeof selfbuf, "_t%d", tr);
      int ie_frame = ie_nframes < 32 ? ie_nframes++ : -1;
      if (ie_frame >= 0) { ie_frames[ie_frame].outer = g_cg.self; ie_frames[ie_frame].blk = blk; ie_frames[ie_frame].own = comp_scope_of(c, id)->idx; ie_frames[ie_frame].sc = -1; }
      CgIeGuard sv_ie = cg_ie_enter(selfbuf, self_is_val ? "." : "->", cls_id, g_cg.self.ie_nil_ivars);
      /* In a class method the block's self is still the receiver object, so
         its `@x` is that object's ivar, not the class-level one the method's
         own `@x` names: Phlex's `object.instance_exec { @_content_block =
         block }` in `self.new` wrote the class and the object never saw it.
         The splice runs as an instance method of the receiver's class. */
      Scope *ie_sc = comp_scope_of(c, id);
      int ie_flip = ie_sc && ie_sc->is_cmethod;
      int ie_sv_cm = ie_flip ? ie_sc->is_cmethod : 0, ie_sv_cls = ie_flip ? ie_sc->class_id : -1;
      if (ie_flip && ie_frame >= 0) { ie_frames[ie_frame].sc = (int)(ie_sc - c->scopes); ie_frames[ie_frame].flip_cm = ie_sv_cm; ie_frames[ie_frame].flip_cls = ie_sv_cls; ie_frames[ie_frame].cls = cls_id; }
      if (ie_flip) { comp_scope_move_begin(c, (int)(ie_sc - c->scopes)); { ie_sc->is_cmethod = 0; comp_touch_scope_shape(c, ie_sc->idx); } { ie_sc->class_id = cls_id; comp_touch_scope_shape(c, ie_sc->idx); } }
      /* Bind the block params (interned in the enclosing scope, declared
         there): instance_exec assigns the call-site args; instance_eval
         yields the receiver to each param. */
      {
        int is_exec = ie_tramp ? (ie_tramp == 2) : (ieop == IEOP_EXEC);
        int bp_node = nt_ref(nt, blk, "parameters");
        NodeKind bpk = nt_kind(nt, bp_node);
        int iac; const int *iav = nt_call_args(nt, id, &iac);
        /* a trailing `k: v` call-site hash binds keyword params, not positionals */
        int ie_kwhash = ie_call_kwhash(c, id);
        if (ie_kwhash >= 0) iac -= 1;
        if (is_exec && (ie_tramp ? ie_tramp_effective_argc(c, id) : -1) < 0) {
          /* instance_exec binds its arguments as a yield binds them
             (emit_block_binds): the proc distribution, a splat gathered, a
             lone Array auto-splatted, the keywords last. Its own copy bound
             requireds and optionals by index and never took a post, so
             `instance_exec(1) { |*r, a| }` bound r = [1]; and numbered
             parameters by index, `instance_exec(*args) { _1 }` the Array. */
          int sv_nargov = g_argov.n;
          Buf bb; memset(&bb, 0, sizeof bb);   /* see the non-object receiver's */
          emit_block_binds(c, blk, iav, iac + (ie_kwhash >= 0), &bb, g_indent, 0, NULL);
          buf_drain_to(&bb, g_pre);
          view_unbind(sv_nargov);
        }
        else if (bpk == NK_NumberedParametersNode) {
          /* `{ _1.method }`: _1.._N bind like positional block params. */
          int maxn = (int)nt_int(nt, bp_node, "maximum", 0);
          for (int p = 0; p < maxn; p++) {
            const char *pn = numbered_param_name(c, bp_node, p);
            if (!pn) continue;
            LocalVar *plv = scope_local(comp_scope_of(c, id), pn);
            int ppoly = plv && plv->type == TY_POLY;
            int pdecl = plv && plv->type != TY_UNKNOWN;   /* see the requireds loop (#2734) */
            emit_indent(g_pre, g_indent);
            if (!pdecl) buf_puts(g_pre, "(void)(");
            else buf_printf(g_pre, "lv_%s = ", rename_local(pn));
            if (is_exec) {
              if (p < iac) {
                int ve = !pdecl ? effect_view_open(c, iav[p]) : -1;
                if (ppoly) emit_boxed(c, iav[p], g_pre);
                else if (pdecl && repr_of_slot(c, plv).handle) emit_strbuf_handle_of(c, iav[p], g_pre);
                else emit_expr(c, iav[p], g_pre);
                effect_view_close(c, ve);
              }
              else emit_ie_param_default(c, plv ? plv->type : TY_POLY, g_pre);
            }
            else buf_printf(g_pre, "_t%d", tr);
            buf_puts(g_pre, pdecl ? ";\n" : ");\n");
          }
        }
        else {
        int inner = bp_node >= 0 ? nt_ref(nt, bp_node, "parameters") : -1;
        int pnode = inner >= 0 ? inner : bp_node;
        int npar = 0; const int *reqs = pnode >= 0 ? nt_arr(nt, pnode, "requireds", &npar) : NULL;
        /* mixed-args trampoline: bind params to the trampoline body's args. */
        int tramp_argc = ie_tramp ? ie_tramp_effective_argc(c, id) : -1;
        for (int p = 0; p < npar; p++) {
          const char *pn = nt_str(nt, reqs[p], "name");
          if (!pn) continue;
          /* Resolve the param against its own block's scope (where block params
             are interned), not the call site's: for a forwarded block (`&b`
             resolved to the literal at a different site) the call scope holds a
             different `a`, mis-reading its slot type. */
          LocalVar *plv = scope_local(comp_scope_of(c, reqs[p]), pn);
          int ppoly = plv && plv->type == TY_POLY;  /* widened slot needs a boxed rvalue */
          /* a scalar slot (e.g. an int block param, which is NOT widened) fed a
             poly arg needs the reverse: unbox the poly down to the slot type. */
          int pscalar = plv && !ty_is_untyped(plv->type);
          /* an unused param stays TY_UNKNOWN and gets no C declaration:
             evaluate its rvalue for effect only (#2734) */
          int pdecl = plv && plv->type != TY_UNKNOWN;
          emit_indent(g_pre, g_indent);
          if (!pdecl) buf_puts(g_pre, "(void)(");
          else buf_printf(g_pre, "lv_%s = ", rename_local(pn));
          if (tramp_argc >= 0) {
            int an = ie_tramp_effective_arg(c, id, p);
            Buf eb; memset(&eb, 0, sizeof eb);
            Repr plvr = plv ? repr_of_slot(c, plv) : (Repr){ .kind = RK_NONE, .as_ty = TY_UNKNOWN };
            int str_an = an >= 0 && pdecl && !ppoly && ty_is_string(plvr.as_ty) && repr_of(c, an).kind != RK_BOXED;
            /* (a slot that holds its nil, one the block may set to nil, takes the value in its oint form) */
            int oint_p = pdecl && !ppoly && oint_kind(plv->type) && slot_is_oint(plv);
            if (an >= 0) {
              int ve = !pdecl ? effect_view_open(c, an) : -1;
              if (ppoly) emit_boxed(c, an, &eb);
              else if (oint_p) emit_oint_expr(c, an, plv->type, &eb);
              else if (str_an) { if (plvr.handle) emit_strbuf_handle_of(c, an, &eb); else emit_str_expr(c, an, &eb); }
              else emit_expr(c, an, &eb);
              effect_view_close(c, ve);
            }
            /* a parameter the trampoline passes nothing for is nil in its
               slot's own form: the `0` assigned an int to a boxed one */
            else if (oint_p) buf_puts(&eb, oint_nil(plv->type));
            else if (pdecl) emit_ie_param_default(c, plv->type, &eb);
            else buf_puts(&eb, "0");
            if (an >= 0 && pscalar && !oint_p && repr_of(c, an).kind == RK_BOXED)
              emit_unbox_repr(c, plvr, eb.p ? eb.p : "", g_pre);
            else buf_puts(g_pre, eb.p ? eb.p : "0");
            free(eb.p);
          }
          else {
            /* instance_eval yields self. A poly slot takes it boxed: the
               parameter's slot exists whether or not the body reads it, and
               the receiver is an object (a pointer, or a struct for a value
               type), which is not an sp_RbVal. */
            if (ppoly) {
              char selfsrc[32];
              snprintf(selfsrc, sizeof selfsrc, "_t%d", tr);
              emit_boxed_text(c, ty_object(cls_id), selfsrc, g_pre);
            }
            else buf_printf(g_pre, "_t%d", tr);
          }
          buf_puts(g_pre, pdecl ? ";\n" : ");\n");
        }
        if (block_keyword_name(c, blk, 0) || block_kwrest_name(c, blk))
          emit_block_kw_binds(c, blk, ie_kwhash, comp_scope_of(c, id), g_pre, g_indent, 0, NULL);
        }
      }
      view_unbind(ie_sv_argov);   /* the binds were the arguments' last readers */
      if (ie_bn > 0) {
        /* In statement position the value is discarded, so emit the whole body
           as statements -- the last node may not be expressible (e.g. puts). */
        int last_as_stmt = g_cg.self.ie_discard_value && !scalar_res;
        /* a `next` or `break` tail is a statement too: its own lowering stores
           the slot (g_ie_next_var / g_loop_break_var) and leaves the wrapper
           (not a passed-on block's `break`, which leaves the method it was
           given to: the method's value does not hold it) */
        NodeKind ie_tk = ie_bn > 0 ? nt_kind(nt, ie_bb[ie_bn - 1]) : NK_NilNode;
        if (ie_tk == NK_NextNode || (ie_tk == NK_BreakNode && !nt_call_has_block_arg(nt, id)) ||
            (ie_tk == NK_CallNode && elab_body_mixin_guarded(c, ie_bb[ie_bn - 1]))) last_as_stmt = 1;
        int upto = last_as_stmt ? ie_bn : ie_bn - 1;
        int saved_discard = g_cg.self.ie_discard_value; g_cg.self.ie_discard_value = 0;
        /* A break/next that binds to the splice (not a nested loop) needs a C
           loop to target: wrap the body in do{}while(0). `break <v>` captures
           into the result temp via g_loop_break_var; `next <v>` via
           g_ie_next_var. A `return` still returns from the enclosing function. */
        int ie_bn_wrap = vp_first_jump(c->nt, blk_body, VJ_BREAK | VJ_NEXT) >= 0;
        CgLoopState sv_loop = ie_bn_wrap ? cg_loop_enter() : g_cg.loop;
        /* the splice body's break binds to the do/while(0) below, never to an
           enclosing valued-break scope */
        g_cg.loop.brk_ser_var = NULL;
        g_cg.loop.res_poly = (scalar_res && body_ty == TY_POLY);
        g_cg.loop.next_oint = res_oint;   /* a `next v` stores the slot's form */
        /* (`next nil` too, which it reads to spell its nil; a splice nested
           in one whose slot is an oint does not take that slot's type) */
        g_cg.loop.next_ty = res_oint ? body_ty : res_h ? TY_STRING : TY_UNKNOWN;
        g_cg.loop.next_handle = res_h;
        char bvbuf[32];
        if (ie_bn_wrap) {
          emit_indent(g_pre, g_indent); buf_puts(g_pre, "do {\n"); g_indent++;
          if (scalar_res) { snprintf(bvbuf, sizeof bvbuf, "_t%d", tres); g_cg.loop.break_var = bvbuf; g_cg.loop.next_var = bvbuf; g_cg.loop.break_ty = body_ty; }
          else { g_cg.loop.break_var = NULL; g_cg.loop.next_var = NULL; }
        }
        /* A forwarded block's body runs in its definition site's block
           context, as a yield splices it: its own `&block` names the block
           one level out, not the one being spliced, which re-spliced the
           same body until the compiler ran out of stack (#11649) */
        CgYieldState sv_yield = g_cg.yield;
        if (ie_blk_fwd) {
          g_cg.yield.block_id = g_cg.yield.fallback; g_cg.yield.fallback = -1;
          g_cg.yield.block_param_name = g_cg.yield.block_owner_param_name;
          g_cg.yield.block_owner_param_name = g_cg.yield.fallback_param_name;
        }
        emit_block_lead(c, blk_body, upto, g_pre, g_indent);
        if (!last_as_stmt) {
          Buf vb; memset(&vb, 0, sizeof vb);
          /* The last expression feeds the (possibly poly-widened) result slot;
             box it when the slot is poly but this expression is scalar. */
          if (scalar_res && body_ty == TY_POLY) emit_boxed(c, ie_bb[ie_bn - 1], &vb);
          else if (res_oint) emit_oint_expr(c, ie_bb[ie_bn - 1], body_ty, &vb);
          else if (res_h) emit_strbuf_handle_of(c, ie_bb[ie_bn - 1], &vb);
          else emit_expr(c, ie_bb[ie_bn - 1], &vb);
          emit_indent(g_pre, g_indent);
          if (!scalar_res) {
            if (vb.p) buf_printf(g_pre, "%s;\n", vb.p);
          }
          else {
            buf_printf(g_pre, "_t%d = %s;\n", tres, vb.p ? vb.p : "0");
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
      if (ie_flip) { { ie_sc->is_cmethod = ie_sv_cm; comp_touch_scope_shape(c, ie_sc->idx); } { ie_sc->class_id = ie_sv_cls; comp_touch_scope_shape(c, ie_sc->idx); } comp_scope_move_end(); }
      cg_ie_leave(sv_ie);
      if (ie_frame >= 0) ie_nframes = ie_frame;
      /* The call boxed for a forwarded block whose sites answer different
         kinds (ie_fwd_boxed) takes this site's value boxed, a nil block's as
         nil */
      Repr ie_call_repr = repr_of(c, ie_fwd_boxed ? id : -1);
      if (scalar_res && ie_call_repr.kind == RK_BOXED && body_ty != TY_POLY) {
        char tv[32]; snprintf(tv, sizeof tv, "_t%d", tres);
        /* (an oint result slot boxes as its oint: its nil is the block's) */
        if (res_oint) buf_printf(b, "%s(%s)", oint_box(body_ty), tv);
        else emit_boxed_text(c, body_ty, tv, b);
      }
      else if (scalar_res) buf_printf(b, "_t%d", tres);
      else if (ie_call_repr.kind == RK_BOXED && (ty_is_nil_or_void(body_ty))) buf_puts(b, "sp_box_nil()");
      /* a block whose last statement returns never answers here: the call
         ends the method, and the value the C still wants after it is the
         call's own type's (the receiver did not build where the method
         answers another kind: `def m(b) = b.instance_exec { return 7 }`) */
      else if (ie_bn > 0 && nt_kind(nt, ie_bb[ie_bn - 1]) == NK_ReturnNode) {
        TyKind ct = repr_as_ty(c, id);
        if (ct == rtype) buf_printf(b, "_t%d", tr);
        else if (ty_is_nil_or_void(ct) || ct == TY_UNKNOWN) buf_puts(b, "0");
        else emit_ie_param_default(c, ct, b);
      }
      else buf_printf(b, "_t%d", tr);  /* statement use: value is the receiver */
      return 1;
    }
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

/* Why a dup or clone of a StringIO subclass (cid) cannot run its copy hooks as
   CRuby does, or NULL where it can: the hooks run only where the program's
   code is all of the shape above and the class they are chosen by is the
   object's, or the copy would skip a hook or run one on a copy CRuby leaves
   uninitialized. */
static const char *stringio_sub_copy_refusal(Compiler *c, int id, int cid, const char *name, int argc) {
  int root = c->classes[cid].nsub_root - 1;
  if (root < 0 || root == cid || !sp_streq(c->classes[root].name, "StringIO")) return NULL;
  const char *hooks[2] = { sp_streq(name, "clone") ? "initialize_clone" : "initialize_dup", "initialize_copy" };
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
      for (int s = 1; s < c->nscopes; s++) {
        const Scope *sc = &c->scopes[s];
        if (sc->name && !sc->is_cmethod && sc->class_id >= 0 &&
            (sc->class_id == k || (comp_class_is_module(c, &c->classes[sc->class_id]) && class_includes_module(c, k, sc->class_id))) &&
            (sp_streq(sc->name, hooks[0]) || sp_streq(sc->name, hooks[1]))) { cls = k; break; }
      }
    if (cls < 0) return NULL;
  }
  if (argc > 0) return "clone with arguments of a StringIO subclass that has a copy hook";
  int ok = 1;
  for (int k = cid; k >= 0 && k != root; k = c->classes[k].parent) {
    for (int h = 0; h < 2; h++) {
      int m = stringio_copy_hook_fn(c, id, k, hooks[h], NULL);
      if (m >= 0) ok = ok && stringio_copy_hook_shape(c, m);
    }
    /* (a hook of the class or of a module it includes, which a super may reach) */
    for (int s = 1; s < c->nscopes; s++) {
      const Scope *sc = &c->scopes[s];
      if (sc->name && !sc->is_cmethod && sc->class_id >= 0 &&
          (sc->class_id == k || (comp_class_is_module(c, &c->classes[sc->class_id]) && class_includes_module(c, k, sc->class_id))) &&
          (sp_streq(sc->name, hooks[0]) || sp_streq(sc->name, hooks[1])))
        ok = ok && stringio_copy_hook_shape(c, s);
    }
  }
  if (!ok) return "dup or clone of a StringIO subclass whose copy hook is not a plain parameter and a super as its first statement";
  /* (a module's super was rewritten for the module, not for the class that includes it: with another hook def
     beside it, one of the two is skipped) */
  int ndefs = 0, def0 = -1, in_module = 0;
  for (int k = cid; k >= 0 && k != root && ndefs < 2; k = c->classes[k].parent)
    for (int s = 1; s < c->nscopes; s++) {
      const Scope *sc = &c->scopes[s];
      if (sc->name && !sc->is_cmethod && sc->class_id >= 0 &&
          (sc->class_id == k || (comp_class_is_module(c, &c->classes[sc->class_id]) && class_includes_module(c, k, sc->class_id))) &&
          (sp_streq(sc->name, hooks[0]) || sp_streq(sc->name, hooks[1]))) {
        if (sc->def_node == def0) continue;
        if (ndefs++ == 0) def0 = sc->def_node;
        in_module |= copy_hook_module(c, s) >= 0;
      }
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
  int ic = cplan_copy_hook_fn(c, id, cid, sp_streq(name, "clone") ? "initialize_clone" : "initialize_dup", &defcls);
  if (ic < 0) return;
  Scope *m = &c->scopes[ic];
  LocalVar *original = arm_arg_local(c, m, &pi);
  TyKind ictp = original ? original->type : TY_UNKNOWN;
  if (!ty_is_object(ictp) && ictp != TY_POLY) {
    if (sp_streq(c->classes[c->classes[cid].nsub_root - 1].name, "StringIO"))
      unsupported_feature(c, id, "dup or clone of a StringIO subclass whose copy hook takes no object");
    return;
  }
  char copyself[64], a0[96];
  snprintf(copyself, sizeof copyself, "((sp_%s *)_t%d)", c->classes[defcls].c_name, td);
  if (ictp == TY_POLY) snprintf(a0, sizeof a0, "sp_box_obj(_t%d, _t%d->cls_id)", ts, ts);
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

/* A copy hook that takes `*` alone gets the original in an Array. */
int init_copy_takes_star(const Scope *m) { return m && m->nparams == 1 && m->rest_idx == 0; }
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
  if (star) init_copy_star_arg(boxed, a0, sizeof a0);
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

/* A dup (clone 0) or clone of an exception on a receiver typed as a subclass with a copy hook: the exception's
   copy, then the hook on it. Only an object of exactly that class runs it: one of a subclass, held there (self
   in a parent's method), is copied without, since the hook would see it as the parent. 0 for no hook. */
int emit_exc_copy_with_hooks(Compiler *c, int id, int recv, int clone, Buf *b) {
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
  emit_copy_hook_on(c, id, ic, defcls, cid, to, td, -1, b);
  buf_puts(b, "} ");
  /* (clone keeps the frozen state, set once the hook has written the copy) */
  if (clone) buf_printf(b, "if (_t%d && sp_gc_is_frozen(_t%d)) sp_gc_freeze(_t%d); ", td, to, td);
  buf_printf(b, "_t%d; })", td);
  return 1;
}

/* Does the clone mi call super? A bare super to the builtin copy stands as
   self.clone here. */
static int clone_calls_super(Compiler *c, int mi) {
  if (scope_calls_super(c, mi)) return 1;
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) {
    int r = nt_ref(c->nt, id, "receiver");
    if (r >= 0 && nt_kind(c->nt, r) == NK_SelfNode && nt_name_is(c->nt, id, SYM_CLONE) &&
        comp_scope_of(c, id) == &c->scopes[mi]) return 1;
  }
  return 0;
}
/* Is class k one of the program's whose objects run a clone it defines?
   With a literal freeze: (lit), a clone which calls super is left to the
   runtime's copy: the super of a clone takes no keyword here. */
static int class_has_own_clone(Compiler *c, int id, int k, int lit) {
  if (class_is_builtin_reopen(c, k)) return 0;
  MethodLookup ml = { .def_class = -1 };
  int mi = cplan_method_target(c, id, k, "clone", 0, &ml);
  return mi >= 0 && !(lit && clone_calls_super(c, mi));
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

int emit_call_freeze_dup_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc) {
  enum {
    FDM_NONE = 0,
    FDM_FREEZE,
    FDM_FROZEN_P,
    FDM_DUP,
    FDM_CLONE,
    FDM_TO_H,
    FDM_NIL_P,
  };
  static const ObjNameOp fd_ops[] = {
    {"freeze",  FDM_FREEZE},
    {"frozen?", FDM_FROZEN_P},
    {"dup",     FDM_DUP},
    {"clone",   FDM_CLONE},
    {"to_h",    FDM_TO_H},
    {"nil?",    FDM_NIL_P},
  };
  uint8_t fdm = OBJ_NAME_OP(fd_ops, name);
  MethodLookup ml = { .def_class = -1 };
  /* an Integer or Float receiver that may be nil, where the plan binds no
     method of the program's: freeze / dup / clone answer it, nil included
     (the call's oint, node_is_oint), and frozen? is true of both */
  if (recv >= 0 && argc == 0 && nt_ref(nt, id, "block") < 0 && oint_kind(repr_as_ty(c, recv)) &&
      repr_opt_producer(c, recv) && (is_self_copy(name) || fdm == FDM_FROZEN_P)) {
    CallPlan kp = cplan_user(c, id);
    if (kp.mi < 0 && kp.dispatch == CP_NONE) {
      if (fdm == FDM_FROZEN_P) {
        buf_puts(b, "((void)("); emit_oint_expr(c, recv, repr_as_ty(c, recv), b); buf_puts(b, "), 1)");
      }
      else emit_oint_expr(c, recv, repr_as_ty(c, recv), b);
      return 1;
    }
  }
  if (recv >= 0 && (repr_as_ty(c, recv) == TY_RANGE || repr_as_ty(c, recv) == TY_FLOAT_RANGE ||
                   repr_as_ty(c, recv) == TY_STR_RANGE || repr_as_ty(c, recv) == TY_REGEX) &&
      emit_builtin_op_stage(c, id, recv, repr_as_ty(c, recv), name, 1, b)) return 1;
  /* freeze / frozen? on an array set/read the struct's frozen flag: builtin-op
     rows of the same stage (builtin_ops.c) */
  if (recv >= 0 && repr_of(c, recv).kind != RK_BOXED) {
    Repr cr = repr_of(c, recv);
    TyKind crt = cr.as_ty;
    TyKind ak = (cr.elem == TY_POLY || array_kind(crt)) ? crt : TY_UNKNOWN;
    /* An empty array literal infers TY_UNKNOWN and emits as sp_IntArray_new(),
       so it reads them as an Integer array; without this `[].freeze` dropped
       the call and `[].freeze.frozen?` answered false (#3828). */
    if (ak == TY_UNKNOWN && is_empty_array_lit(nt, recv)) ak = TY_INT_ARRAY;
    if (ak != TY_UNKNOWN && emit_builtin_op_stage(c, id, recv, ak, name, 1, b)) return 1;
    /* An empty hash literal is typed by context too, and its freeze fell
       through every arm the same way (#3828). Its frozen bit lives in the GC
       header, so the emitted pointer keeps its own type. */
    if (ak == TY_UNKNOWN && argc == 0 && is_freeze_name(name)) {
      NodeKind hvk = nt_kind(nt, recv);
      int hen = 0;
      if ((nt_is_hash_kind(hvk)) &&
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
  if (recv >= 0 && fdm == FDM_TO_H && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      nt_pass_flag(nt, id, NT_PF_HASH_BRACKETS) && ty_is_hash(repr_as_ty(c, recv)) &&
      ty_hash_cname(repr_as_ty(c, recv)) && repr_as_ty(c, id) == repr_as_ty(c, recv)) {
    const char *hn = ty_hash_cname(repr_as_ty(c, recv));
    int t = ++g_tmp;
    buf_printf(b, "({ sp_%sHash *_t%d = sp_%sHash_new(); SP_GC_ROOT(_t%d); sp_%sHash_replace(_t%d, ",
               hn, t, hn, t, hn, t);
    emit_expr(c, recv, b); buf_puts(b, "); })");
    return 1;
  }
  /* freeze / frozen? on hashes use the GC-header frozen bit, and to_h is the
     hash itself: builtin-op rows of the same stage */
  if (recv >= 0 && ty_is_hash(repr_as_ty(c, recv)) &&
      emit_builtin_op_stage(c, id, recv, repr_as_ty(c, recv), name, 1, b)) return 1;

  /* frozen? on numeric/symbol scalars: always frozen in Ruby semantics.
     TY_STRING uses a runtime check because dup/String.new produce unfrozen strings. */
  if (recv >= 0 && argc == 0 && fdm == FDM_FROZEN_P) {
    Repr frr = repr_of(c, recv);
    TyKind frt = frr.as_ty;
    if (frt == TY_INT || frt == TY_FLOAT || frt == TY_SYMBOL || frt == TY_BOOL || frt == TY_NIL) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 1)");
      return 1;
    }
    if (ty_is_string(frt)) {
      buf_puts(b, "sp_String_is_frozen(");
      emit_str_form_handle(c, recv, b);
      buf_puts(b, ")");
      return 1;
    }
    /* a class of the program's own `frozen?` answers for its objects: the
       boxed dispatch reaches it, and the builtin's for the rest */
    if (frr.kind == RK_BOXED && !an_user_defines_method(c, "frozen?")) {
      buf_puts(b, "sp_poly_frozen("); emit_expr(c, recv, b); buf_puts(b, ")");
      return 1;
    }
  }

  if (recv >= 0 && argc == 0 && is_freeze_name(name)) {
    TyKind ty = repr_as_ty(c, recv);
    if (ty_is_string(ty)) {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_String *_t%d = ", t);
      emit_str_form_handle(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_String_freeze(_t%d); sp_str_freeze_val(sp_strbuf_read(_t%d)); })",
                 t, t, t);
      return 1;
    }
  }

  /* dup/clone of a user (pointer) object: allocate a fresh instance, shallow-copy
     the struct (cls_id + all ivars), then -- if the class defines initialize_copy
     -- run it with the original so deep-copy hooks fire. Without this, dup/clone
     fell through to the identity shortcut below and aliased the original.
     Value-type objects copy by value already; exception subclasses use distinct
     allocation, so both stay on the identity path. */
  if (recv >= 0 && is_object_copy(name) &&
      /* a generated READER of the name owns it, as in CRuby (#4190), and so
         does a method the class defines itself: Nokogiri's Node#dup is a deep
         copy, and the built-in shallow copy took its place (#5450). Not for
         a call an alias captured the builtin for (builtin_only). */
      !(!cplan_builtin_call(c, id) && ty_is_object(repr_as_ty(c, recv)) &&
        (call_answers(c, -1, ty_object_class(repr_as_ty(c, recv)), name, 0, &ml))) &&
      !(repr_as_ty(c, recv) == TY_POLY && an_user_defines_method(c, name))) {
    int dargc; const int *dargv = nt_call_args(nt, id, &dargc);
    Repr drr = repr_of(c, recv);
    TyKind drt = drr.as_ty;
    /* a StringIO that carries singleton methods: the binding's copy has the native part only */
    if (ty_is_object(drt) && drr.kind != RK_VOBJ && c->classes[ty_object_class(drt)].is_singleton_of &&
        c->classes[ty_object_class(drt)].nsub_root > 0 &&
        sp_streq(c->classes[c->classes[ty_object_class(drt)].nsub_root - 1].name, "StringIO"))
      unsupported_feature(c, id, "dup or clone of an instance of a native class that has singleton methods");
    /* clone(freeze: true/false): -1 = not given (copy the receiver's state),
       0 = false, 1 = true. Only a single `freeze:` keyword arg is accepted. */
    int freeze_mode = -1, dkw_ok = (dargc == 0);
    if (dargc == 1 && dargv && fdm == FDM_CLONE &&
        nt_kind(nt, dargv[0]) == NK_KeywordHashNode) {
      int kn = 0; const int *kel = nt_arr(nt, dargv[0], "elements", &kn);
      if (kn == 1 && nt_kind(nt, kel[0]) == NK_AssocNode) {
        int kk = nt_ref(nt, kel[0], "key"), kv = nt_ref(nt, kel[0], "value");
        if (kk >= 0 && nt_kind(nt, kk) == NK_SymbolNode &&
            nt_str(nt, kk, "value") && sp_streq(nt_str(nt, kk, "value"), "freeze") && kv >= 0) {
          NodeKind kvk = nt_kind(nt, kv);
          if (kvk == NK_TrueNode)  { freeze_mode = 1; dkw_ok = 1; }
          else if (kvk == NK_FalseNode) { freeze_mode = 0; dkw_ok = 1; }
        }
      }
    }
    if (dkw_ok && comp_ty_ary_root(c, drt) >= 0) {
      /* an Array subclass instance: its class's own copy (sp_X__dup), by the
         class it carries when a subclass's instance can be behind it (#7449) */
      int cid = ty_object_class(drt), t = ++g_tmp, d = ++g_tmp;
      const char *cn = c->classes[cid].c_name;
      int defcls = -1;
      const char *hook = fdm == FDM_DUP ? "initialize_dup" : "initialize_clone";
      int ic = cplan_copy_hook_fn(c, id, cid, hook, &defcls);
      int staged = ic >= 0 && (comp_ary_is_array_proper(c, cid) || comp_ary_is_hash(c, cid));
      int mode = staged ? -1 : fdm == FDM_DUP ? 0 : freeze_mode < 0 ? 1 : freeze_mode ? 3 : 2;
      buf_printf(b, "({ sp_%s *_t%d = ", cn, t);
      emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_%s *_t%d = !_t%d ? NULL : ", t, cn, d, t);
      for (int k = 0; k < c->nclasses; k++)
        if (k != cid && is_descendant(c, k, cid) && c->classes[k].instantiated)
          buf_printf(b, "_t%d->cls_id == %d ? (sp_%s *)sp_%s__dup(_t%d, %d) : ",
                     t, k, cn, c->classes[k].c_name, t, mode);
      buf_printf(b, "(sp_%s *)sp_%s__dup(_t%d, %d); SP_GC_ROOT(_t%d); ", cn, cn, t, mode, d);
      /* the original handed as the parameter's class, or boxed -- as its
         Array or Hash, its class read back off its scan -- to a parameter
         the program also hands other values; the other parameters take
         their defaults (emit_init_copy_call) */
      Scope *m = ic >= 0 ? &c->scopes[ic] : NULL;
      int pi;
      LocalVar *original = arm_arg_local(c, m, &pi);
      TyKind ictp = original ? original->type : TY_UNKNOWN;
      if (ic >= 0 && !ty_is_object(ictp) && ictp != TY_POLY)
        unsupported_feature(c, id, "an initialize_copy of an Array or Hash subclass whose parameter "
                                   "is not typed as the class is not supported yet");
      else if (ic >= 0) {
        char copyself[64];
        snprintf(copyself, sizeof copyself, "((sp_%s *)_t%d)", c->classes[defcls].c_name, d);
        Buf a0; memset(&a0, 0, sizeof a0);
        if (ictp == TY_POLY) {
          buf_printf(&a0, "sp_box_obj(_t%d, ", t);
          arysub_box_id(c, drt, &a0);
          buf_puts(&a0, ")");
        }
        else buf_printf(&a0, "(sp_%s *)_t%d", c->classes[ty_object_class(ictp)].c_name, t);
        buf_printf(b, "if (_t%d) ", d);
        emit_init_copy_call(c, id, m, copyself, pi, a0.p, fdm == FDM_CLONE ? freeze_mode : -1, NULL, b);
        free(a0.p);
      }
      if (staged && fdm == FDM_CLONE && freeze_mode != 0) {
        int hash = comp_ary_is_hash(c, cid);
        buf_printf(b, "if (_t%d", d);
        if (freeze_mode < 0) buf_printf(b, hash ? " && sp_gc_is_frozen(_t%d)" : " && _t%d->ary.frozen", t);
        buf_printf(b, hash ? ") sp_gc_freeze(_t%d); " : ") _t%d->ary.frozen = 1; ", d);
      }
      buf_printf(b, "_t%d; })", d);
      return 1;
    }
    /* clone of a native-bound object: the copy its binding makes, frozen as
       the receiver is or as `freeze:` says, as CRuby's clone */
    if (dkw_ok && fdm == FDM_CLONE && ty_is_object(drt) && drr.kind != RK_VOBJ &&
        c->classes[ty_object_class(drt)].is_native_class && c->classes[ty_object_class(drt)].nsub_root <= 0) {
      int ncid = ty_object_class(drt);
      int nm = comp_native_method_find(c, ncid, name, 0, 0);
      if (nm >= 0 && sp_streq(c->native_methods[nm].ret, "self")) {
        int to = ++g_tmp, td = ++g_tmp;
        buf_puts(b, "({ "); emit_ctype(c, drt, b); buf_printf(b, " _t%d = ", to);
        emit_expr(c, recv, b);
        buf_printf(b, "; SP_GC_ROOT(_t%d); ", to);
        /* (nil's clone is nil, and clone(freeze: false) of it CRuby's ArgumentError) */
        int nil_arm = drr.may_nil && !view_nil_tested(c, recv);
        if (nil_arm && freeze_mode == 0)
          buf_printf(b, "if (SP_UNLIKELY(_t%d == NULL)) sp_raise_cls(\"ArgumentError\", \"can't unfreeze NilClass\"); ", to);
        emit_ctype(c, drt, b);
        if (nil_arm) buf_printf(b, " _t%d = _t%d ? %s(_t%d) : NULL; ", td, to, c->native_methods[nm].csym, to);
        else buf_printf(b, " _t%d = %s(_t%d); ", td, c->native_methods[nm].csym, to);
        if (freeze_mode == 1) buf_printf(b, "sp_gc_freeze(_t%d); ", td);
        else if (freeze_mode < 0) buf_printf(b, "if (sp_gc_is_frozen(_t%d)) sp_gc_freeze(_t%d); ", to, td);
        buf_printf(b, "_t%d; })", td);
        return 1;
      }
    }
    if (dkw_ok && ty_is_object(drt) && drr.kind != RK_VOBJ) {
      int cid = ty_object_class(drt);
      /* native-bound classes have no generated pool/struct copy; their dup
         dispatches to a declared native_method instead */
      if (!class_is_exc_subclass(c, cid) && !c->classes[cid].is_native_class && c->classes[cid].nsub_root <= 0) {
        /* #dup drops the singleton methods, so the copy is an instance of the
           class Ruby sees (#3739). It keeps the singleton struct, whose
           layout is a superset of that class's: an instance variable only
           the singleton's methods (or instance_variable_set) wrote is the
           object's too. The copy carries the visible class's id, as the
           object did before its `def obj.m` ran, and the singleton's methods
           check for it on entry. */
        if (c->classes[cid].cext_extension) return emit_cext_copy(c, recv, cid, freeze_mode, name, drr, "sp_cext_duplicate", b);
        /* self in a module's method (the module included into Object): the
           copy below allocated the module's own struct, which has no pool
           (`sp_M_pool_recycle` undeclared) and whose layout drops the
           includer's instance variables */
        if (comp_class_is_module(c, &c->classes[cid])) return emit_cext_copy(c, recv, cid, freeze_mode, name, drr, "sp_poly_dup", b);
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
           cannot be unfrozen. The copy and its hook run only for an
           object. */
        int nil_arm = drr.may_nil && !view_nil_tested(c, recv);
        emit_pool_fwd(c, cid);
        buf_printf(b, "({ sp_%s *_t%d = ", cn, to);
        emit_expr(c, recv, b);
        buf_printf(b, "; SP_GC_ROOT(_t%d); ", to);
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
          buf_printf(b, "SP_GC_ROOT(_t%d); ", td);
        }
        /* The struct copy carries the ORIGINAL's cls_id, which for a singleton
           receiver is the synthesized subclass: the copy then answered that
           class's methods at run time (#4043). #dup drops them, so the copy
           is an instance of the class Ruby sees. */
        if (dup_desingleton) buf_printf(b, "_t%d->cls_id = %d; ", td, dup_cls);
        /* the names a computed instance_variable_set put in the original's
           table come along, as its declared ivars do (#8219) */
        if (dci->computed_ivar_set || c->classes[ty_object_class(drt)].computed_ivar_set)
          buf_printf(b, "sp_bivar_copy_obj((const void *)_t%d, (const void *)_t%d); ", to, td);
        emit_copy_hooks(c, id, hook, dup_cls, ic, defcls, to, td, fdm == FDM_CLONE ? freeze_mode : -1, b);
        /* clone copies the receiver's frozen state (dup never does); an
           explicit `freeze:` overrides (#2625, #2626). A Data instance is
           frozen by construction and stays so through EVERY copy -- CRuby's
           Data#dup and clone(freeze: false) both return a frozen value
           (#2716). */
        if (dci->is_data) buf_printf(b, "sp_gc_freeze(_t%d); ", td);
        else if (fdm == FDM_CLONE) {
          if (freeze_mode == 1) buf_printf(b, "sp_gc_freeze(_t%d); ", td);
          else if (freeze_mode < 0) buf_printf(b, "if (sp_gc_is_frozen(_t%d)) sp_gc_freeze(_t%d); ", to, td);
        }
        if (nil_arm) buf_puts(b, "} ");
        buf_printf(b, "_t%d; })", td);
        return 1;
      }
    }
  }

  /* nil? on a pointer-backed Enumerator: NULL encodes nil, as elsewhere */
  if (recv >= 0 && argc == 0 && fdm == FDM_NIL_P &&
      repr_as_ty(c, recv) == TY_ENUMERATOR) {
    buf_puts(b, "("); emit_expr(c, recv, b); buf_puts(b, " == NULL)");
    return 1;
  }

  /* frozen? on an immutable value type is constantly true (CRuby freezes
     Integer/Float/Symbol/booleans/nil/Complex/Rational values) */
  if (recv >= 0 && argc == 0 && fdm == FDM_FROZEN_P) {
    TyKind fvt = repr_as_ty(c, recv);
    if (fvt == TY_NIL) { buf_puts(b, "1"); return 1; }
    if (fvt == TY_INT || fvt == TY_FLOAT || fvt == TY_SYMBOL || fvt == TY_BOOL ||
        fvt == TY_COMPLEX || fvt == TY_RATIONAL ||
        fvt == TY_BIGINT) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 1)");
      return 1;
    }
  }

  /* identity methods -> the receiver itself */
  if (recv >= 0 &&
      is_self_copy(name) &&
      /* a generated READER of the name owns it, as in CRuby (#4190), and so
         does a method the class defines itself: Nokogiri's Node#dup is a deep
         copy, and the built-in shallow copy took its place (#5450). Not for
         a call an alias captured the builtin for (builtin_only). A boxed
         receiver of a name the program defines (`class Integer; def itself
         = :ii`) takes the per-class dispatch: itself too, which answered
         the value itself for every element of `[1, "s"].map(&:itself)`.
         Not while a method of the name calls super (user_defines_calls_super):
         a reopened builtin's super does not reach the builtin method yet. */
      !(!cplan_builtin_call(c, id) && ty_is_object(repr_as_ty(c, recv)) &&
        (call_answers(c, -1, ty_object_class(repr_as_ty(c, recv)), name, 0, &ml))) &&
      /* (a class known where the call is -- a constant, or self for freeze, dup and clone -- whose own class
         method of the name answers; a class body's `itself` is still taken for the class) */
      !(!cplan_builtin_call(c, id) && repr_as_ty(c, recv) == TY_CLASS &&
        (!is_itself_name(name) || nt_is_const_ref_kind(nt_kind(nt, recv))) &&
        class_recv_user_cmethod(c, id, recv, name) >= 0) &&
      !(!cplan_builtin_call(c, id) && argc == 0 && repr_of(c, recv).kind == RK_BOXED && user_defines_or_reads(c, name) &&
        (!is_itself_name(name) || !user_defines_calls_super(c, name))) &&
      /* (a boxed receiver that may hold a class with a class method of the name, `def self.dup`, beside a class
         whose instance method of it is never made: the class-method dispatch's) */
      !(!cplan_builtin_call(c, id) && recv >= 0 && nt_kind(nt, recv) != NK_SelfNode && repr_of(c, recv).kind == RK_BOXED && !g_arm.builtin_arm &&
        g_cg.fn.cls_tag_skip != id && cplan_boxed_cmethod(c, id, name)) &&
      /* main is an Object: a method Object's chain holds (a module
         `Object.include` gave it, `Mine#clone`) answers ahead of Kernel's */
      !(!cplan_builtin_call(c, id) && nt_kind(nt, recv) == NK_SelfNode && self_is_main_raw(c, recv) &&
        cplan_core_method(c, id, CORE_OBJECT, name) >= 0)) {
    int args = nt_ref(nt, id, "arguments");
    int argc0 = 0; if (args >= 0) nt_arr(nt, args, "arguments", &argc0);
    /* hash, string, array, and native-bound object dup/clone require real
       copies (mutable reference types; a native class declares its own dup) --
       skip the identity shortcut for them so the dedicated copy paths run.
       freeze/itself on any value stay identity. */
    Repr recv_tr = repr_of(c, recv >= 0 ? recv : -1);
    TyKind recv_t = recv >= 0 ? recv_tr.as_ty : TY_UNKNOWN;
    int is_dup_clone = is_object_copy(name);
    int recv_native = ty_is_object(recv_t) &&
                      (c->classes[ty_object_class(recv_t)].is_native_class ||
                       c->classes[ty_object_class(recv_t)].nsub_root > 0);   /* #9269 */
    /* freeze on a user instance or a boxed value has real state (the GC
       header bit / string marker) -- served by the receiver arms, not the
       identity shortcut. A concurrency handle is a heap instance too, so its
       freeze is equally stateful; taking the shortcut here made `freeze` a
       no-op and left `frozen?` answering false right after it (#3483). The
       same holds for every other GC-allocated handle -- Random, Dir, Addrinfo,
       IO, Enumerator, Method, OpenStruct, a curried Proc -- whose frozen?
       reads the header bit (emit_native_object_protocol). */
    int freeze_stateful = fdm == FDM_FREEZE &&
                          (ty_is_object(recv_t) || recv_t == TY_POLY ||
                           recv_t == TY_MUTEX || recv_t == TY_QUEUE ||
                           recv_t == TY_CONDVAR || recv_t == TY_FIBER ||
                           recv_t == TY_THREAD || recv_t == TY_RANDOM ||
                           recv_t == TY_DIR || recv_t == TY_ADDRINFO ||
                           recv_t == TY_IO || recv_t == TY_ENUMERATOR ||
                           recv_t == TY_METHOD || recv_t == TY_OPENSTRUCT ||
                           recv_t == TY_CURRY || recv_t == TY_MATCHDATA ||
                           recv_t == TY_EXCEPTION || recv_t == TY_TIME);
    /* itself is pure identity for every receiver, hashes included; the
       hash exclusion below is for freeze/dup/clone, which need real
       handling on the reference types */
    if (argc0 == 0 && is_itself_name(name)) { emit_expr_as_value_of(c, recv, id, b); return 1; }
    /* a Class or Module's dup and clone are a new anonymous class or module
       with the receiver's methods, which a compiled program cannot make */
    if (is_dup_clone && recv_t == TY_CLASS && recv_tr.kind != RK_BOXED)
      unsupported_feature(c, id, "dup or clone of a Class or Module (a new anonymous copy of it)");
    /* a Time is a reference: dup and clone answer a new Time, which a later
       localtime / utc changes apart from the receiver */
    if (is_dup_clone && recv_t == TY_TIME && recv_tr.kind != RK_BOXED) {
      int kn = 0, kv = -1; const int *kav = nt_call_args(nt, id, &kn);
      if (kn == 1 && fdm == FDM_CLONE && nt_kind(nt, kav[0]) == NK_KeywordHashNode) {
        int en = 0; (void)nt_arr(nt, kav[0], "elements", &en);
        if (en == 1) kv = kwh_lookup(nt, kav[0], "freeze");
      }
      if (kv >= 0) {
        int t = ++g_tmp;
        buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", t); emit_expr(c, recv, b);
        buf_printf(b, "; sp_time_clone_freeze(_t%d, ", t); emit_boxed(c, kv, b); buf_puts(b, "); })");
        return 1;
      }
      if (kn == 1 && fdm == FDM_CLONE && nt_kind(nt, kav[0]) == NK_KeywordHashNode) {
        int t = ++g_tmp;
        buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", t); emit_expr(c, recv, b);
        buf_printf(b, "; sp_time_clone_kw(_t%d, ", t); emit_boxed(c, kav[0], b);
        buf_puts(b, "); })");
        return 1;
      }
      buf_puts(b, fdm == FDM_CLONE ? "sp_time_clone(" : "sp_time_dup(");
      emit_expr(c, recv, b); buf_puts(b, ")");
      return 1;
    }
    /* clone(freeze: _) on an immutable value is the value itself; the
       keyword can't unfreeze what has no mutable state (#2379) */
    if (argc0 == 1 && fdm == FDM_CLONE &&
        (recv_t == TY_INT || recv_t == TY_FLOAT || recv_t == TY_BOOL ||
         recv_t == TY_NIL || recv_t == TY_SYMBOL ||
         recv_t == TY_RATIONAL || recv_t == TY_COMPLEX || recv_t == TY_BIGINT)) {
      int dn2; const int *dv2 = nt_call_args(nt, id, &dn2);
      if (dn2 == 1 && nt_kind(nt, dv2[0]) == NK_KeywordHashNode) {
        /* clone(freeze: false) on an always-frozen immediate can't produce an
           unfrozen copy: CRuby raises ArgumentError. freeze: true / nil (and a
           non-immediate like Range) return the value. (#2597) */
        int fval = kwh_lookup(nt, dv2[0], "freeze");
        NodeKind fk = fval >= 0 ? nt_kind(nt, fval) : NK_NONE;
        const char *icn = recv_t == TY_FLOAT ? "Float" : recv_t == TY_SYMBOL ? "Symbol"
                        : recv_t == TY_NIL ? "NilClass"
                        : (recv_t == TY_INT || recv_t == TY_BIGINT) ? "Integer" : NULL;
        if (fk == NK_FalseNode && icn) {
          buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
          buf_printf(b, "), (sp_raise_cls(\"ArgumentError\", \"can't unfreeze %s\"), %s))",
                     icn, default_value_from_compiler(c, recv_t));
          return 1;
        }
        emit_expr_as_value_of(c, recv, id, b); return 1;
      }
    }
    /* dup/clone of a boxed plain object copies (Object.new included); the
       identity shortcut would alias the original and o.dup == o would
       misreport true */
    if (argc0 == 0 && is_dup_clone && recv_tr.kind == RK_BOXED) {
      /* (a Data's copy is frozen, as CRuby's: the program's Data classes by
         their class ids) */
      int nd = 0;
      for (int k = 0; k < c->nclasses; k++) nd += c->classes[k].is_data;
      /* (a class whose copy hook the call has not met yet, a reopening further down defining it: its copy here runs
         none, the run's hook set aside across it) */
      int noff = 0;
      for (int k = 0; k < c->nclasses; k++) noff += user_init_copy_off_at(c, id, k, fdm == FDM_CLONE);
      int td = nd ? ++g_tmp : -1;
      if (nd) buf_printf(b, "({ sp_RbVal _t%d = ", td);
      if (noff) {
        int tv = ++g_tmp, th = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = ", tv);
        emit_expr(c, recv, b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); void (*_t%d)(sp_RbVal, sp_RbVal, int) = sp_user_init_copy_hook_lib; "
                      "if (_t%d.tag == SP_TAG_OBJ && (0", tv, th, tv);
        for (int k = 0; k < c->nclasses; k++)
          if (user_init_copy_off_at(c, id, k, fdm == FDM_CLONE)) buf_printf(b, " || _t%d.cls_id == %d", tv, k);
        buf_printf(b, ")) sp_user_init_copy_hook_lib = NULL; sp_RbVal _t%d_r = sp_poly_dup(_t%d, %d); "
                      "SP_GC_ROOT_RBVAL(_t%d_r); sp_user_init_copy_hook_lib = _t%d; ", tv, tv, fdm == FDM_CLONE ? 1 : 0, tv, th);
        /* (and the hook the call has in its place: the entry over the versions, which reads the cells) */
        char cp[32], ob[24], op[32];
        snprintf(cp, sizeof cp, "_t%d_r.v.p", tv); snprintf(ob, sizeof ob, "_t%d", tv); snprintf(op, sizeof op, "_t%d.v.p", tv);
        for (int k = 0; k < c->nclasses; k++) {
          if (!user_init_copy_off_at(c, id, k, fdm == FDM_CLONE)) continue;
          Buf call; memset(&call, 0, sizeof call);
          if (emit_user_init_copy_at(c, id, k, fdm == FDM_CLONE, cp, ob, op, &call))
            buf_printf(b, "if (_t%d_r.tag == SP_TAG_OBJ && _t%d_r.cls_id == %d) { %s } ", tv, tv, k, call.p);
          free(call.p);
        }
        buf_printf(b, "_t%d_r; })", tv);
      }
      else {
        buf_printf(b, "sp_poly_dup(");
        emit_expr(c, recv, b);
        buf_printf(b, ", %d)", fdm == FDM_CLONE ? 1 : 0);
      }
      if (nd) {
        buf_printf(b, "; if (_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (0", td, td);
        for (int k = 0; k < c->nclasses; k++) if (c->classes[k].is_data) buf_printf(b, " || _t%d.cls_id == %d", td, k);
        buf_printf(b, ")) sp_gc_freeze(_t%d.v.p); _t%d; })", td, td);
      }
      return 1;
    }
    /* clone(freeze: <literal>) on a poly receiver: the immutability of the
       runtime value decides whether `freeze: false` raises, so dispatch on the
       tag at runtime (#3033) */
    if (argc0 == 1 && fdm == FDM_CLONE && recv_tr.kind == RK_BOXED && g_clone_dispatch_id != id) {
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
    /* IO#dup/#clone: a new handle on its own dup(2) of the descriptor, not
       the identity shortcut below, which handed back the same handle -- a
       `$stdout.dup` kept to put stdout back after a #reopen followed it, and
       closing it closed stdout */
    if (argc0 == 0 && is_dup_clone && recv_t == TY_IO) {
      buf_printf(b, "sp_File_dup(");
      emit_expr(c, recv, b);
      buf_printf(b, ", %d)", fdm == FDM_CLONE ? 1 : 0);
      return 1;
    }
    /* an Array of a class's instances, kept as pointers
       (narrow_object_arrays): dup is a new array of the same elements */
    if (argc0 == 0 && sp_streq(name, "dup") && ty_is_obj_array(recv_t) && recv_tr.kind != RK_BOXED) {
      buf_puts(b, "sp_PtrArray_dup(");
      emit_expr(c, recv, b);
      buf_puts(b, ")");
      return 1;
    }
    /* Dir#dup allocates a distinct, closed object with no path. */
    if (argc0 == 0 && fdm == FDM_DUP && recv_t == TY_DIR) {
      buf_puts(b, "sp_dir_dup_handle(");
      emit_expr(c, recv, b);
      buf_puts(b, ")");
      return 1;
    }
    /* Proc#dup/#clone: a distinct shallow copy, not the identity shortcut
       below (d.equal?(pr) must be false) (#3048) */
    if (argc0 == 0 && is_dup_clone && recv_t == TY_PROC) {
      buf_printf(b, "sp_proc_dup(");
      emit_expr(c, recv, b);
      buf_printf(b, ", %d)", fdm == FDM_CLONE ? 1 : 0);
      return 1;
    }
    if (argc0 == 0 && !freeze_stateful && !ty_is_hash(recv_t) &&
        !(is_dup_clone && (recv_t == TY_STRING || ty_is_array(recv_t) || recv_native))) {
      emit_expr_as_value_of(c, recv, id, b); return 1;
    }
    if (argc0 == 0 && recv_t == TY_STRING && is_dup_clone) {
      /* clone preserves the frozen state; dup always returns an unfrozen copy. */
      /* sp_str_dup, not dup_external: byte_len-aware, carries embedded NULs. */
      /* A shared String handle keeps its frozen flag on the handle, and reads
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
      buf_printf(b, "%s(", fdm == FDM_CLONE ? "sp_str_clone_val" : "sp_str_dup");
      emit_expr(c, recv, b);
      buf_puts(b, ")");
      return 1;
    }
  }

  /* then / yield_self: pass receiver to block, return block result -- but
     an object whose class writes its own is called, and a boxed receiver
     that may be one goes through the dispatch, whose builtin arm comes back
     here */
  if (recv >= 0 && (is_then_alias(name)) &&
      !(ty_is_object(repr_as_ty(c, recv)) &&
        cplan_has_method(c, id, ty_object_class(repr_as_ty(c, recv)), name, 0)) &&
      !(repr_as_ty(c, recv) == TY_POLY && !g_arm.builtin_arm && user_defines_or_reads(c, name))) {
    int blk = nt_ref(nt, id, "block");
    /* with NO block, an enumerator of one element -- the receiver (#4028),
       named `then` for either name, as CRuby's yield_self is then's alias */
    if (blk < 0 && nt_ref(nt, id, "arguments") < 0) {
      buf_puts(b, "sp_enum_of_one(");
      emit_boxed(c, recv, b);
      buf_puts(b, ", SPL(\"then\"))");
      return 1;
    }
    if (blk >= 0) {
      TyKind rtype = repr_as_ty(c, recv);
      const char *bp0 = block_param_name(c, blk, 0); if (bp0) bp0 = rename_local(bp0);
      int blk_body = nt_ref(nt, blk, "body");
      int then_bn = 0; const int *then_bb = blk_body >= 0 ? nt_arr(nt, blk_body, "body", &then_bn) : NULL;
      if (then_bn >= 1) {
        Scope *tsc = bp0 ? comp_scope_of(c, blk) : NULL;
        LocalVar *tlv0 = (tsc && bp0) ? scope_local(tsc, bp0) : NULL;
        Repr tlvr = tlv0 ? repr_of_slot(c, tlv0) : (Repr){ .kind = RK_NONE, .as_ty = TY_UNKNOWN };
        int recv_h = (rtype == TY_STRING);
        int use_shadow_th = tlv0 && (tlvr.as_ty != rtype || tlvr.handle != recv_h) && rtype != TY_UNKNOWN;
        int then_view = use_shadow_th ? view_push_iteration(c, blk, rtype, -1) : -1;
        /* the tail's type as the arm typed it (the fact just applied), or
           as the analysis settled it */
        TyKind body_ty = repr_as_ty(c, then_bb[then_bn - 1]);
        int tr = ++g_tmp, tres = ++g_tmp;
        Buf rb; memset(&rb, 0, sizeof rb);
        /* (a receiver with no type, one that raises before it has a value (`(p x.missing).then { }`),
           is held boxed: its C type is no slot's) */
        int recv_untyped = rtype == TY_UNKNOWN;
        if (recv_h) emit_strbuf_handle_of(c, recv, &rb);
        else if (recv_untyped) emit_boxed(c, recv, &rb);
        else rb = expr_buf(c, recv);
        emit_indent(g_pre, g_indent); emit_repr_ctype(c, repr_rendered(c, recv_untyped ? TY_POLY : rtype, recv_h), g_pre);
        buf_printf(g_pre, " _t%d = %s;", tr, rb.p ? rb.p : ""); free(rb.p);
        if (recv_h) buf_printf(g_pre, " SP_GC_ROOT(_t%d);", tr);
        buf_puts(g_pre, "\n");
        /* Declare tres at outer scope so it is visible after any shadow block */
        emit_indent(g_pre, g_indent); emit_ctype(c, body_ty, g_pre);
        buf_printf(g_pre, " _t%d;\n", tres);
        int bodyIndent = g_indent;
        if (use_shadow_th) {
          emit_indent(g_pre, g_indent); buf_puts(g_pre, "{\n");
          bodyIndent = g_indent + 1;
          emit_indent(g_pre, bodyIndent); emit_repr_ctype(c, repr_rendered(c, rtype, recv_h), g_pre);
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
    }
  }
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
/* safe navigation (&.): a nil receiver answers nil, any other the call, guarded by a nil test */
int emit_call_safe_nav_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv) {
  /* Safe navigation &. : nil receiver -> return nil/0; non-nil -> emit conditional */
  {
    if (recv >= 0 && nt_safe_nav(nt, id)) {
      int lzsrc = an_lazy_sn_guard_src(c, id);
      if (lzsrc >= 0) recv = lzsrc;
      Repr rrr = repr_of(c, recv);
      TyKind rrt = rrr.as_ty;
      /* (a boxed local that only ever holds nil, where infer_call typed the call nil: the call never runs, and a
         dispatch written for it had a result of no C type. With a block alone: an assignment's value, `x&.a = s`,
         is read as the box the dispatch makes of it) */
      int only_nil = 0;
      if (rrr.kind == RK_BOXED && nt_ref(nt, id, "block") >= 0 && nt_kind(nt, recv) == NK_LocalVariableReadNode && repr_as_ty(c, id) == TY_NIL) {
        LocalVar *lv = scope_local(comp_scope_of(c, recv), nt_str(nt, recv, "name"));
        only_nil = lv && lv->nil_only;
      }
      if (rrt == TY_NIL || only_nil) {
        /* nil&.foo always returns nil, once the receiver has run (`f&.foo` with a method f that always answers
           nil still calls f) */
        TyKind ret = repr_as_ty(c, id);
        const char *dv = default_value_from_compiler(c, ret);
        if (lzsrc < 0 && subtree_has_side_effect(c, recv)) {
          buf_puts(b, "((void)(");
          emit_expr(c, recv, b);
          buf_printf(b, "), %s)", dv ? dv : "0");
        }
        else buf_puts(b, dv ? dv : "0");
        return 1;
      }
      if (emit_safe_nav_freeze_handle(c, id, name, recv, b)) return 1;
      /* The poly builtins that answer an UNBOXED scalar: the safe-nav result is
         poly (it may be nil), so the value arm has to be boxed to agree with
         the nil arm -- otherwise the two ternary arms have different C types
         and the program does not build (#3899). */
      if (rrr.kind == RK_BOXED && repr_of(c, id).kind == RK_BOXED &&
          g_cg.arm.sn_skip != id && nt_ref(nt, id, "block") < 0) {
        /* The call's natural type: infer_call states what the poly runtime
           answers as a raw C scalar, so this arm needs no table of its own --
           it boxes whatever the type names. A hand-kept list stood here and
           went stale within a day of being written. */
        TyKind nat = cg_natural_type(c, id);
        int boxit = (nat != TY_POLY && nat != TY_UNKNOWN && nat != TY_VOID &&
                     !ty_is_array(nat) && nat != TY_STRING);
        if (boxit && !user_defines_or_reads(c, name)) {
          int tsn = ++g_tmp;
          size_t b0 = b->len;
          int hoisted = 0;
          buf_printf(b, "({ sp_RbVal _sn_%d = ", tsn); emit_expr(c, recv, b);
          buf_printf(b, "; _sn_%d.tag == SP_TAG_NIL ? sp_box_nil() : ", tsn);
          if (g_argov.n < MAX_ARG_OVERRIDE) {
            view_bind(recv, "_sn_%d", tsn);
            int sv_skip3 = g_cg.arm.sn_skip; g_cg.arm.sn_skip = id;
            /* Re-enter with the call's NATURAL type in place of the widened
               poly one: a dispatch that reads it (`poly.include?` declares its
               accumulator from it) then renders the unboxed answer the box
               below expects, instead of an sp_RbVal the arms assign bools to. */
            int vw = view_push(c, id, nat);
            /* the receiver is read through `_sn_`, its box: seen boxed, so
               the call's emitter unboxes it (a String-or-nil one kept its
               String node type, and `x&.pre_match&.match?(re)` handed the box
               to sp_re_match_p as the String's bytes) */
            int vr = repr_as_ty(c, recv) != TY_POLY ? view_push(c, recv, TY_POLY) : -1;
            Buf vb; memset(&vb, 0, sizeof vb);
            /* A value arm that hoists statements names `_sn_` ahead of the
               expression declaring it: the statement guard below serves it. */
            Buf *sv_pre3 = g_pre; Buf pb; memset(&pb, 0, sizeof pb); g_pre = &pb;
            emit_expr(c, id, &vb);
            g_pre = sv_pre3;
            hoisted = pb.len > 0;
            free(pb.p);
            if (vr >= 0) view_pop(c, vr);
            view_pop(c, vw);
            g_cg.arm.sn_skip = sv_skip3;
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
        }
      }
      if (rrr.kind == RK_BOXED && g_cg.arm.sn_skip != id) {
        /* poly &. method: nil-guard, then re-enter the normal call emission
           on the guarded temp so the method dispatches through the regular
           poly runtime-class switch (a hardcoded whitelist used to drop every
           other method, returning the receiver unchanged -- #3269). The temp
           lives in g_pre so the re-entered dispatch's own hoists can still
           see it, exactly like the object/string arm below.
           The non-nil arm's C type must match the nil arm: when the safe-nav
           result is inferred poly, force the call boxed; for a concretely-typed
           result, emit the natural form and default the nil arm to match. */
        int tsn = ++g_tmp;
        /* (an attribute assignment marked to hand out its handle answers it) */
        int ret2_h = native_handle_wanted(c, id);
        TyKind ret2 = ret2_h ? TY_STRING : repr_as_ty(c, id);
        Buf rsn = expr_buf(c, recv);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_RbVal _sn%d = %s; SP_GC_ROOT_RBVAL(_sn%d);\n",
                   tsn, rsn.p ? rsn.p : "sp_box_nil()", tsn);
        free(rsn.p);
        /* The value arm is emitted into its own buffer with g_pre redirected:
           a lowering that hoists STATEMENTS (the comprehension family --
           select, reject, reduce, chunk_while -- builds a loop) would
           otherwise put them in front of the guard, where they run on the very
           nil the guard exists to stop. When that happens the guard becomes a
           statement `if` instead of a ternary. */
        Buf nb = {0}, vb2 = {0};
        Buf preb; memset(&preb, 0, sizeof preb);
        Buf *sv_pre = g_pre;
        Buf *b_sv = b;
        b = &nb;
        /* an array-typed result lowers to a C pointer, whose NULL is nil */
        /* Whether the answer can hold a nil in its own C slot, in which case
           both arms share that slot unboxed. Integer and Float have their
           nil flag, String and the arrays have NULL -- and so does every
           other GC pointer (an Enumerator, a Hash, a user object), which the
           list had stopped short of, so `v&.chunk_while { }` declared an
           sp_RbVal slot while its consumers read an sp_Enumerator *. */
        int sn_gcptr = (ret2_h || needs_root(ret2)) && ret2 != TY_POLY && (ret2 != TY_STRING || ret2_h) &&
                       !ty_is_array(ret2) && !ty_is_struct_valued(ret2);
        int sn_ptr = (ret2 == TY_INT || ret2 == TY_FLOAT || ret2 == TY_STRING ||
                      ty_is_array(ret2) || sn_gcptr);
        if (oint_kind(ret2)) buf_puts(b, oint_nil(ret2));
        else if (ret2 == TY_STRING && !ret2_h) buf_puts(b, "((const char *)NULL)");
        else if (ty_is_array(ret2)) {
          const char *ak = (ret2 == TY_POLY_ARRAY) ? "Poly" : array_kind(ret2);
          buf_printf(b, "((sp_%sArray *)NULL)", ak ? ak : "Poly");
        }
        else if (sn_gcptr) { buf_puts(b, "(("); emit_repr_ctype(c, repr_rendered(c, ret2, ret2_h), b); buf_puts(b, ")NULL)"); }
        else buf_puts(b, "sp_box_nil()");
        b = &vb2;
        g_pre = &preb;
        if (g_argov.n < MAX_ARG_OVERRIDE) {
          view_bind(recv, "_sn%d", tsn);
          int sv_skip = g_cg.arm.sn_skip; g_cg.arm.sn_skip = id;
          /* The call is typed poly but its natural answer may render as a C
             pointer (a poly-hash face answering an array): box the text under
             that type, or the guard's two arms disagree (#4070 follow-up). */
          TyKind natg = ret2 == TY_POLY ? cg_natural_type(c, id) : ret2;
          /* A Hash/Enumerable face name answers what it would under the face
             the arm below installs -- ask with the same pin, or the answer
             comes back poly while the value arm renders that face's C type. */
          if (ret2 == TY_POLY && natg == TY_POLY &&
              !user_defines_or_reads(c, nt_str(nt, id, "name")) &&
              ty_poly_hash_face_name(nt_str(nt, id, "name"))) {
            int fv = view_push_face(recv, TY_POLY_POLY_HASH);
            TyKind fac = cg_natural_type(c, id);
            view_pop(c, fv);
            /* a face that answers another hash boxes
               through a different entry point than emit_boxed_text picks */
            /* (not beside a class's own method of the name that answers
               something else: the dispatch's one slot holds both answers) */
            if ((ty_is_array(fac) || fac == TY_ENUMERATOR) &&
                an_poly_concrete(c, id, nt_str(nt, id, "name"), fac) == fac) natg = fac;
          }
          /* a blockless map there makes the Enumerator a plain call does */
          if (ret2 == TY_POLY && natg == TY_POLY && nt_ref(nt, id, "block") < 0 && nt_ref(nt, id, "arguments") < 0 &&
              poly_blockless_enum_name(nt_str(nt, id, "name")) &&
              cplan_targets(c, id, NULL, 0) == 0 && !cplan_boxed_own_call(c, id)) natg = TY_ENUMERATOR;
          int gbox = (!sn_ptr && ret2 == TY_POLY && natg != TY_POLY &&
                      !ty_is_unknown_or_void(natg));
          /* an Integer / Float answer: the call's own oint, or its plain
             value wrapped (the re-entry sees the inner call's form) */
          /* the receiver is read through `_sn`, its box: seen boxed, as the
             arm above sees it (a program defining the method comes here) */
          int vr = repr_as_ty(c, recv) != TY_POLY ? view_push(c, recv, TY_POLY) : -1;
          if (oint_kind(ret2)) emit_oint_expr(c, id, ret2, b);
          else if (sn_ptr) emit_expr(c, id, b);
          else if (gbox) {
            Buf gvb; memset(&gvb, 0, sizeof gvb);
            int vw = view_push(c, id, natg);
            emit_expr(c, id, &gvb);
            view_pop(c, vw);
            emit_boxed_text(c, natg, gvb.p ? gvb.p : "", b);
            free(gvb.p);
          }
          else emit_boxed(c, id, b);
          if (vr >= 0) view_pop(c, vr);
          g_cg.arm.sn_skip = sv_skip;
          view_unbind(g_argov.n - 1);
        }
        else emit_expr(c, recv, b);  /* override table full: degrade to unguarded */
        g_pre = sv_pre;
        b = b_sv;
        if (!preb.p || !preb.p[0]) {
          buf_printf(b, "(_sn%d.tag == SP_TAG_NIL ? %s : (%s))",
                     tsn, nb.p ? nb.p : "sp_box_nil()", vb2.p ? vb2.p : "");
        }
        else {
          int rsv = ++g_tmp;
          emit_indent(g_pre, g_indent);
          /* Both arms are BOXED unless the answer has a C nil of its own, so
             the holding slot is sp_RbVal then -- not ret2, which names what the
             value would be before boxing (a poly-hash answer declared its slot
             sp_PolyPolyHash * and took sp_box_nil()). */
          if (oint_kind(ret2)) buf_puts(g_pre, oint_ctype(ret2));
          else if (sn_ptr) emit_repr_ctype(c, repr_rendered(c, ret2, ret2_h), g_pre);
          else buf_puts(g_pre, "sp_RbVal");
          buf_printf(g_pre, " _snr%d = %s;\n", rsv, nb.p ? nb.p : "sp_box_nil()");
          emit_indent(g_pre, g_indent);
          if (!sn_ptr) buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_snr%d);\n", rsv);
          else if (ret2 == TY_STRING || ty_is_array(ret2) || sn_gcptr) buf_printf(g_pre, "SP_GC_ROOT(_snr%d);\n", rsv);
          else buf_printf(g_pre, "(void)_snr%d;\n", rsv);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "if (_sn%d.tag != SP_TAG_NIL) {\n", tsn);
          buf_puts(g_pre, preb.p);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "  _snr%d = (%s);\n", rsv, vb2.p ? vb2.p : "");
          emit_indent(g_pre, g_indent);
          buf_puts(g_pre, "}\n");
          buf_printf(b, "_snr%d", rsv);
        }
        free(nb.p); free(vb2.p); free(preb.p);
        return 1;
      }
      /* A concretely-typed OBJECT receiver is still a nullable C pointer
         (a nil-able ivar like doom's `@combat&.sprites` after death):
         dropping the `&.` deref'd NULL. The same holds for a concrete
         STRING receiver (NULL is the string nil, e.g. the nil arm of a
         chained `obj&.field&.length`). Emit a guard, then re-enter the
         normal call emission with the receiver substituted by the guarded
         temp (via the arg-override table); g_sn_skip suppresses this block
         on re-entry. */
      int sn_obj = ty_is_object(rrt) && rrr.kind != RK_VOBJ;
      /* A specialized container answers a miss with the ELEMENT type's own C
         nil -- a NULL string, an sp_oint's flag -- so `h["zz"]&.empty?` reaches
         the guard with a concrete receiver, not a poly one. Guard those too, or
         the miss takes the result type's zero and `&.` answers false (#4070).
         An Integer / Float receiver with no oint form is never nil. */
      int sn_scalar = oint_kind(rrt) && repr_has_opt(c, recv);
      /* a typed array or hash is a pointer too, and a slice past the end
         (`a[4..]&.size`) or a container miss hands it NULL (#4524) */
      int sn_cont = needs_root(rrt) && rrt != TY_POLY && rrt != TY_STRING && !ty_is_object(rrt);
      /* any other pointer whose NULL is nil (a Regexp, a Proc, an Exception
         a nil-defaulted parameter holds): the guard was dropped and the
         call ran on the nil (#11851) */
      int sn_ptr = ty_null_is_nil(rrt) && rrt != TY_POLY && rrt != TY_STRING &&
                   rrr.kind != RK_VOBJ && node_may_be_null_nil(c, recv);
      /* a Class value is a by-value sp_Class whose nil is the sentinel
         (a nil-defaulted Class parameter, `def f(x = nil) = x&.name`):
         the guard asks sp_class_nil_p (not a class writer, `k&.x = v`,
         whose value the writer's arm answers past the guard) */
      int sn_cls = rrt == TY_CLASS && rrr.kind != RK_BOXED && node_may_be_null_nil(c, recv) &&
                   !call_is_setter_assign(nt, id);
      if ((sn_obj || rrt == TY_STRING || sn_scalar || sn_cont || sn_ptr || sn_cls) && g_cg.arm.sn_skip != id) {
        int tsn2 = ++g_tmp;
        /* (an attribute assignment marked to hand out its handle answers it,
           and so does a String Array's element read written as the handle
           the Array holds: the nil arm and the slot of a hoisted guard are
           that handle's) */
        int ret2_h = native_handle_wanted(c, id) || typed_elem_read_raw(rrt, id);
        TyKind ret2 = ret2_h ? TY_STRING : repr_as_ty(c, id);
        /* The temp lives in g_pre (statement scope), not an inline ({ }):
           the re-entered dispatch hoists its (substituted) receiver into
           g_pre too, which lands before the statement and must still see
           the temp. Rooted: the guarded call's args may allocate. */
        /* a scalar receiver is read as its oint: the guard asks the flag, and
           the re-entered call reads the receiver through the override text --
           the oint temp where the receiver node is an oint (the dispatcher
           unwraps it), its plain value otherwise */
        /* Keep the call's String result in the guard's own handle slot,
           including NULL when the call returns nil. */
        int sn_hold = rrt == TY_STRING && !sn_obj && !sn_scalar && !sn_cont &&
                      repr_call_returns_handle(c, recv);
        /* Evaluate effectful arguments inside the guard before reading the
           selected String's current bytes, including for native results. */
        int sn_late = rrt == TY_STRING && !sn_obj && !sn_scalar && !sn_cont
                      ? sn_args_run_late(c, id, recv) : 0;
        int tsh = -1;
        Buf rsn; memset(&rsn, 0, sizeof rsn);
        if (sn_late == 2 && !sn_hold) {
          /* the handle the receiver publishes, run once here and read
             after the arguments */
          Buf hb; memset(&hb, 0, sizeof hb);
          emit_strbuf_handle_of(c, nt_paren_single(c->nt, recv), &hb);
          tsh = ++g_tmp;
          emit_indent(g_pre, g_indent);
          emit_root_ptr(g_pre, "sp_String", tsh, hb.p, "\n");
          buf_printf(&rsn, "_t%d ? sp_strbuf_read(_t%d) : (const char *)NULL", tsh, tsh);
          free(hb.p);
        }
        if (sn_hold) {
          tsh = ++g_tmp;
          /* (the handle first: what it hoists runs ahead of the declaration) */
          Buf hb; memset(&hb, 0, sizeof hb);
          emit_strbuf_handle_of(c, nt_paren_single(c->nt, recv), &hb);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "sp_String *_t%d = %s; SP_GC_ROOT(_t%d);\n", tsh, hb.p ? hb.p : "NULL", tsh);
          free(hb.p);
          buf_printf(&rsn, "_t%d ? sp_String_cstr(_t%d) : (const char *)NULL", tsh, tsh);
        }
        else if (sn_late != 2) {
          if (sn_scalar) emit_oint_expr(c, recv, rrt, &rsn);
          else rsn = expr_buf(c, recv);
        }
        emit_indent(g_pre, g_indent);
        if (sn_obj)
          buf_printf(g_pre, "sp_%s *_sn%d = %s; SP_GC_ROOT(_sn%d);\n",
                     c->classes[ty_object_class(rrt)].c_name, tsn2,
                     rsn.p ? rsn.p : "NULL", tsn2);
        else if (sn_scalar)
          buf_printf(g_pre, "%s _sn%d = %s; %s _snv%d = _sn%d.v;\n", oint_ctype(rrt), tsn2,
                     rsn.p ? rsn.p : oint_nil(rrt), c_type_name(rrt), tsn2, tsn2);
        else if (sn_cls)
          buf_printf(g_pre, "sp_Class _sn%d = %s;\n", tsn2, rsn.p ? rsn.p : "SP_CLASS_NIL");
        else if (sn_cont || sn_ptr) {
          emit_ctype(c, rrt, g_pre);
          buf_printf(g_pre, " _sn%d = %s;", tsn2, rsn.p ? rsn.p : "NULL");
          if (needs_root(rrt)) buf_printf(g_pre, " SP_GC_ROOT(_sn%d);", tsn2);
          buf_puts(g_pre, "\n");
        }
        else
          buf_printf(g_pre, "const char *_sn%d = %s; SP_GC_ROOT_STR(_sn%d);\n",
                     tsn2, rsn.p ? rsn.p : "NULL", tsn2);
        free(rsn.p);
        /* (the bytes the guard read, by the temp name ran_first_bind takes) */
        int tsb = -1;
        if (sn_hold && !sn_late) {
          tsb = ++g_tmp;
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "const char *_t%d = _sn%d; (void)_t%d;\n", tsb, tsn2, tsb);
        }
        char nilt[64];
        if (sn_scalar) snprintf(nilt, sizeof nilt, "_sn%d.nil", tsn2);
        else if (sn_cls) snprintf(nilt, sizeof nilt, "sp_class_nil_p(_sn%d)", tsn2);
        else           snprintf(nilt, sizeof nilt, "_sn%d == NULL", tsn2);
        const char *nilv;
        if (ret2 == TY_POLY) nilv = "sp_box_nil()";
        else if (oint_kind(ret2)) nilv = oint_nil(ret2);
        else if (ret2_h) nilv = "((sp_String *)NULL)";
        else if (ret2 == TY_STRING) nilv = "((const char *)NULL)";  /* string nil, not "" */
        else nilv = default_value_from_compiler(c, ret2) ? default_value_from_compiler(c, ret2) : "0";
        /* The value arm is emitted with g_pre redirected, as the boxed arm
           above does: a lowering that hoists statements (`v&.then { }`
           inlines its block) would otherwise run them ahead of the guard, on
           the very nil it stops. When it hoists, the guard becomes an `if`. */
        Buf vbs = {0}, preb2 = {0};
        Buf *sv_pre2 = g_pre;
        g_pre = &preb2;
        if (g_argov.n < MAX_ARG_OVERRIDE) {
          /* the guard proved the scalar non-nil: the re-entry reads its plain
             value (a view-bound node takes no oint wrapper either way) */
          /* the arguments that run code run first, into their temps, and
             the receiver is read after them: a variable again, a held
             handle as its String */
          int sn_base = g_argov.n, sn_argc = 0;
          const int *sn_argv = call_args(nt, id, &sn_argc);
          if (sn_late == 1 || sn_late == 2) emit_args_before_range_ends(c, sn_argv, sn_argc, &preb2);
          if (sn_late == 2) ran_first_bind_read(recv, tsh);
          else if (sn_late) {}
          else if (sn_hold) ran_first_bind(recv, tsb, tsh);
          else (void)(sn_scalar ? view_bind(recv, "_snv%d", tsn2) : view_bind(recv, "_sn%d", tsn2));
          int sv_skip = g_cg.arm.sn_skip; g_cg.arm.sn_skip = id;
          /* infer_type widened a C bool answer to poly so the nil arm has
             somewhere to live; the value arm still renders the bool. Emit it
             under its natural type and box the text. */
          TyKind nat2 = ret2 == TY_POLY ? cg_natural_type(c, id) : ret2;
          int sn_box = (ret2 == TY_POLY && nat2 != TY_POLY &&
                        !ty_is_unknown_or_void(nat2));
          int vw = sn_box ? view_push(c, id, nat2) : -1;
          Buf vb; memset(&vb, 0, sizeof vb);
          /* an Integer / Float answer is the `&.`'s oint: the inner call's own
             form, or its plain value wrapped (the re-entry sees which) */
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
        else if (ret2_h) emit_strbuf_handle_of(c, recv, &vbs);
        else emit_expr(c, recv, &vbs);  /* override table full: degrade to unguarded */
        g_pre = sv_pre2;
        /* a method answering nothing has no C value to hold (a spliced one
           holds its body's value boxed): the guarded call runs for its
           effect, and the `&.` answers its nil arm */
        int no_value = !ty_is_object(ret2) && !oint_kind(ret2) && !c_type_name(ret2);
        if ((!preb2.p || !preb2.p[0]) && no_value)
          buf_printf(b, "(%s ? %s : ((void)(%s), %s))", nilt, nilv, vbs.p ? vbs.p : "0", nilv);
        else if (!preb2.p || !preb2.p[0])
          buf_printf(b, "(%s ? %s : (%s))",
                     nilt, nilv, vbs.p ? vbs.p : "");
        else if (no_value) {
          /* (the guarded call runs as a statement here) */
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "if (!(%s)) {\n", nilt);
          buf_puts(g_pre, preb2.p);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "  (void)(%s);\n", vbs.p ? vbs.p : "");
          emit_indent(g_pre, g_indent);
          buf_puts(g_pre, "}\n");
          buf_puts(b, nilv);
        }
        else {
          int rsv = ++g_tmp;
          emit_indent(g_pre, g_indent);
          if (oint_kind(ret2)) buf_puts(g_pre, oint_ctype(ret2)); else emit_repr_ctype(c, repr_rendered(c, ret2, ret2_h), g_pre);
          buf_printf(g_pre, " _snr%d = %s;\n", rsv, nilv);
          emit_indent(g_pre, g_indent);
          if (ret2 == TY_POLY) buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_snr%d);\n", rsv);
          else if (ret2_h || needs_root(ret2)) buf_printf(g_pre, "SP_GC_ROOT(_snr%d);\n", rsv);
          else buf_printf(g_pre, "(void)_snr%d;\n", rsv);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "if (!(%s)) {\n", nilt);
          buf_puts(g_pre, preb2.p);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "  _snr%d = (%s);\n",
                     rsv, vbs.p ? vbs.p : "");
          emit_indent(g_pre, g_indent);
          buf_puts(g_pre, "}\n");
          buf_printf(b, "_snr%d", rsv);
        }
        free(vbs.p); free(preb2.p);
        return 1;
      }
      /* Other concrete receivers -- a by-value struct, a Symbol, an array --
         are never the C nil the guards above test, so the call dispatches as
         normal. It is still typed poly (infer_type widens a `&.` whose answer
         is a C bool, and the receiver's type does not narrow that), and the
         value arm still renders that bool: box it under its natural type or
         the slot it lands in disagrees (#4070). */
      {
        Repr ret3r = repr_of(c, id);
        TyKind ret3 = ret3r.as_ty;
        TyKind nat3 = ret3r.kind == RK_BOXED ? cg_natural_type(c, id) : ret3;
        if (ret3r.kind == RK_BOXED && g_cg.arm.sn_skip != id &&
            nat3 != TY_POLY && nat3 != TY_UNKNOWN && nat3 != TY_VOID) {
          int sv_skip3 = g_cg.arm.sn_skip; g_cg.arm.sn_skip = id;
          int vw = view_push(c, id, nat3);
          Buf vb3; memset(&vb3, 0, sizeof vb3);
          emit_expr(c, id, &vb3);
          view_pop(c, vw);
          g_cg.arm.sn_skip = sv_skip3;
          emit_boxed_text(c, nat3, vb3.p ? vb3.p : "", b);
          free(vb3.p);
          return 1;
        }
      }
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
  int ret = view_push(c, id, dispatch_ret_over(c, ty_object_class(rt), "==", 0,
                                              mi, c->scopes[mi].ret, -1));
  emit_as_equality(c, id, 1, b);
  view_pop(c, ret);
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




/* the Object protocol ahead of the builtin arms: Proc#===, initialize_copy, a class's own ! and !=, Float#equal?, each_slice / each_cons over a user Enumerable, Kernel#===, define_singleton_method on a local, the documented limits, a BasicObject instance, itself, and the immediate receivers' CRuby-exact arms */
int emit_call_object_override_arms(Compiler *c, int id, Buf *b, const NodeTable *nt) {
  /* Proc#=== calls the proc; a Proc read out of a container arrives boxed,
     where a value comparison would just answer false (#3683). */
  {
    int pr = nt_ref(nt, id, "receiver");
    const char *pn = nt_str(nt, id, "name");
    int pc; const int *pv = nt_call_args(nt, id, &pc);
    /* (a `&.` receiver that can be nil waits for its guard: taken here, a nil
       ran the argument and answered false) */
    if (pr >= 0 && is_case_eq(pn) && pc == 1 && !sn_guard_pending(c, id) &&
        (repr_of(c, pr).kind == RK_BOXED || repr_as_ty(c, pr) == TY_PROC) &&
        !user_defines_or_reads(c, "===")) {
      /* The ANSWER is the proc's return value, not whether it was truthy:
         `->(x){ x * 2 } === 5` is 10 in Ruby, and a case/when only cares
         about the truthiness of that value (#3818). */
      int tp3 = ++g_tmp;
      Buf pb3; memset(&pb3, 0, sizeof pb3);
      buf_printf(&pb3, "({ sp_RbVal _t%d = ", tp3);
      { Buf rb3; memset(&rb3, 0, sizeof rb3); emit_boxed(c, pr, &rb3);
        buf_puts(&pb3, rb3.p ? rb3.p : "sp_box_nil()"); free(rb3.p); }
      buf_printf(&pb3, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROC ? ", tp3, tp3);
      { Buf ab3; memset(&ab3, 0, sizeof ab3);
        emit_boxed(c, pv[0], &ab3);
        /* A by-value struct's box is held for the Proc it is handed to. The
           holder is declared in the Proc's arm: a Method and a pattern that
           is no callable take the arms below as they did. */
        Buf hb3; memset(&hb3, 0, sizeof hb3);
        int th3 = proc_arg_box_hold(c, repr_as_ty(c, pv[0]), &hb3, 0);
        if (th3 >= 0) {
          buf_puts(&pb3, "({ "); buf_puts(&pb3, hb3.p);
          buf_printf(&pb3, "_t%d = ", th3); buf_puts(&pb3, ab3.p ? ab3.p : "sp_box_nil()");
          buf_printf(&pb3, "; sp_penum_call1((sp_Proc *)_t%d.v.p, _t%d); }", tp3, th3);
        }
        else {
          buf_printf(&pb3, "sp_penum_call1((sp_Proc *)_t%d.v.p, ", tp3);
          buf_puts(&pb3, ab3.p ? ab3.p : "sp_box_nil()");
        }
        free(hb3.p);
        /* Method#=== calls the method too, as its `[]` does: compared, a
           Method read out of a container answered false (#6179) */
        if (repr_of(c, pr).kind == RK_BOXED) {
          buf_printf(&pb3, ") : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD && _t%d.v.p"
                           " ? sp_poly_call_aref(_t%d, ", tp3, tp3, tp3, tp3);
          buf_puts(&pb3, ab3.p ? ab3.p : "sp_box_nil()");
        }
        /* Everything else dispatches case-equality on the receiver's runtime
           class the way CRuby does -- a Regexp matches, a Range covers, a
           Class tests membership. Plain equality answered false for all of
           them (#3963). */
        /* (a Regexp's sets $~ where the program wrote the ===, not in a builtin's own body but a
           quantifier's) */
        buf_printf(&pb3, ") : sp_poly_case_eq_val%s(_t%d, ", nt_int(c->nt, id, "node_bi", 0) && !scope_is_quantifier_body(c, comp_scope_of(c, id)) ? "" : "_match", tp3);
        buf_puts(&pb3, ab3.p ? ab3.p : "sp_box_nil()"); free(ab3.p); }
      buf_puts(&pb3, "); })");
      emit_unbox_text(c, repr_as_ty(c, id), pb3.p ? pb3.p : "sp_box_nil()", b);
      free(pb3.p);
      return 1;
    }
  }
  /* Object#initialize_copy: every object inherits it, and the default just
     answers self. A class that defines its own keeps its dispatch (#3753). */
  {
    int ic_r = nt_ref(nt, id, "receiver");
    const char *ic_n = nt_str(nt, id, "name");
    int ic_c; const int *ic_v = nt_call_args(nt, id, &ic_c);
    if (ic_r >= 0 && ic_n && is_initialize_copy_name(ic_n) && ic_c == 1 &&
        ty_is_object(repr_as_ty(c, ic_r)) &&
        !cplan_has_method(c, id, ty_object_class(repr_as_ty(c, ic_r)), "initialize_copy", CT_METHODS)) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, ic_v[0], b); buf_puts(b, "), ");
      emit_expr(c, ic_r, b); buf_puts(b, ")");
      return 1;
    }
  }
  /* `!` and `!=` are ordinary methods a class may override, so dispatch to the
     definition before the default negation takes over (#3740). */
  {
    int nr2 = nt_ref(nt, id, "receiver");
    const char *nn2 = view_call_name(c, id);
    int na2 = nt_ref(nt, id, "arguments");
    int nc2 = 0; const int *nv2 = na2 >= 0 ? nt_arr(nt, na2, "arguments", &nc2) : NULL;
    static const ObjNameOp neg_ops[] = { {"!", 1}, {"!=", 1} };
    if (nr2 >= 0 && OBJ_NAME_OP(neg_ops, nn2) &&
        ty_is_object(repr_as_ty(c, nr2))) {
      int nd = ty_object_class(repr_as_ty(c, nr2));
      MethodLookup ml = { .def_class = nd };
      int nmi2 = cplan_method_target(c, id, nd, nn2, 0, &ml);
      /* The arguments go straight into the parameters only when there is
         one plain parameter per argument; any other layout (a rest, an
         optional, a keyword) or count binds them as every call does
         (emit_args_filled): `def !=(*a)` took `w != [1, 2]`'s Array as its
         rest array, and `def !(*a)` was called without one. */
      Scope *nm2 = nmi2 >= 0 ? &c->scopes[nmi2] : NULL;
      int plain = nm2 && nm2->nparams == nc2 && nc2 <= 1 && nm2->rest_idx < 0 && nm2->kwrest_idx < 0 &&
                  (nc2 == 0 || (nm2->pdefault[0] < 0 && !callee_has_kwarg(c, nm2, nm2->pnames[0])));
      /* (a yielding one has no function: the general call path inlines it) */
      if (nmi2 >= 0 && !nm2->yields) {
        /* A value-type object is passed BY VALUE (sp_X, not sp_X *): casting
           it to a pointer is not a conversion the C compiler accepts, so a
           class with ivars that defines #! did not build (#3819). */
        int nval = repr_of(c, nr2).kind == RK_VOBJ;
        /* bound the general way, the arguments can allocate (a rest array)
           while a fresh receiver (`Box.new(a) != b`) is held by nothing:
           root it first; so is a fresh one the method or its argument may
           collect (`!(x; Neg.new(false))` whose #! allocates) */
        int nht = (!plain || operand_may_allocate(c, nr2)) && !nval && !expr_is_held_ref(c, nr2) ? ++g_tmp : 0;
        if (nht) {
          buf_printf(b, "({ sp_%s *_t%d = (sp_%s *)(", c->classes[ml.def_class].c_name, nht, c->classes[ml.def_class].c_name);
          emit_expr(c, nr2, b);
          buf_printf(b, "); SP_GC_ROOT(_t%d); ", nht);
        }
        buf_printf(b, "%s(", mc_method(c, nm2));
        Buf nself = {0}, nbox = {0};
        if (nht) buf_printf(&nself, "_t%d", nht); else emit_expr(c, nr2, &nself);
        if (emit_arm_self_boxed(c, ty_object_class(repr_of(c, nr2).as_ty), ml.def_class, nself.p, 0, &nbox)) buf_puts(b, nbox.p);
        else {
          if (!nval) buf_printf(b, "(sp_%s *)", c->classes[ml.def_class].c_name);
          buf_printf(b, "(%s)", nself.p);
        }
        free(nself.p); free(nbox.p);
        if (!plain) emit_args_filled(c, nmi2, na2, ", ", b);
        else if (nc2 == 1) {
          buf_puts(b, ", ");
          /* The callee's parameter decides the argument's form, as the
             general call path decides it: a parameter widened to poly (a
             `!=` also called with a String, every int slot under
             --int-overflow=promote) takes the boxed value, where this site
             handed it the raw int (#4733). */
          if (c->scopes[nmi2].nparams >= 1) emit_arg_or_default(c, &c->scopes[nmi2], 0, nv2[0], b);
          else emit_expr(c, nv2[0], b);
        }
        buf_puts(b, nht ? "); })" : ")");
        return 1;
      }
    }
  }
  /* Float#equal? is identity, and a NaN is not == to itself, so compare the
     bit patterns rather than the values (#3650). */
  {
    int eqr = nt_ref(nt, id, "receiver");
    const char *eqn = nt_str(nt, id, "name");
    int eqc; const int *eqv = nt_call_args(nt, id, &eqc);
    if (eqr >= 0 && eqn && is_equal_name(eqn) && eqc == 1 && eqv &&
        repr_as_ty(c, eqr) == TY_FLOAT && repr_as_ty(c, eqv[0]) == TY_FLOAT) {
      int t1 = ++g_tmp, t2 = ++g_tmp;
      /* (a Float that may be nil, `q = nil` before a later `q ||= 1.5`: nil is the same object only as nil) */
      if (repr_of(c, eqr).kind == RK_OPT || repr_of(c, eqv[0]).kind == RK_OPT) {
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
  }
  /* each_slice/each_cons over a user Enumerable: the redirect made this read
     the flat element array, so run it for its side effects and yield the
     original receiver, which is what Ruby returns (#2981). */
  {
    static int self_res_active = -1;
    int sr = nt_int(nt, id, "enum_self_result", -1);
    /* (a block that breaks answers its value: emit_brk_wrapped_call holds
       the receiver as the no-break answer) */
    if (sr >= 0 && self_res_active != id && !(id != g_cg.loop.brk_skip_id && call_breaks(c, id))) {
      int prev = self_res_active;
      self_res_active = id;
      /* a receiver that acts is read twice here, under the call and as the
         answer: bind it once (emit_iter_value_expr does the same) */
      int bound = iter_recv_bind_once(c, sr);
      buf_puts(b, "((void)(");
      emit_call(c, id, b);
      buf_puts(b, "), ");
      emit_expr(c, sr, b);
      buf_puts(b, ")");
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
  {
    const char *enm = view_call_name(c, id);
    int erecv = nt_ref(nt, id, "receiver");
    if (is_case_eq(enm) && erecv >= 0) {
      int eac = 0; call_args(nt, id, &eac);
      TyKind ert = repr_as_ty(c, erecv);
      if (eac == 1 && ty_is_object(ert) &&
          !cplan_has_method(c, id, ty_object_class(ert), enm, CT_METHODS) &&
          (cplan_builtin_call(c, id) || !comp_subclass_answers(c, ty_object_class(ert), "==="))) {
        if (emit_case_eq_identity(c, id, erecv, b)) return 1;
        if (emit_delegated_equality(c, id, 0, b)) return 1;
        emit_as_equality(c, id, 1, b);
        return 1;
      }
    }
  }
  /* `obj.extend(Mod)` / `obj.define_singleton_method(:m) { }` on a
     statically-traceable object (its type is a synthesized singleton subclass)
     is done at compile time: the module's methods were transplanted into the
     subclass, and the block was compiled as a method on it. The runtime call
     is a no-op; evaluate the receiver for effect.

     define_singleton_method reached here only through a CONSTANT receiver,
     where the call happens not to be emitted at all. A LOCAL one -- the same
     object, the same synthesized subclass, and `def obj.m` on it works --
     arrived at the unsupported-feature diagnostic and stopped the build. */
  {
    int crecv = nt_ref(nt, id, "receiver");
    if (cplan_singleton_edit_resolved(c, id)) {
      TyKind crt = repr_as_ty(c, crecv);
      {
        /* The transplant happened at compile time, but WHEN it takes effect is
           a runtime fact: the object carries its parent's cls_id from
           construction and this statement is where Ruby says the override
           starts (#4084). Flip it here; the subclass's methods and is_a? read
           it. A value-type receiver has no identity to flip, so it keeps the
           old no-op. */
        /* the node analyze stamped, not the receiver's type: a local that
           also carries a `def obj.m` widens to poly (the reason sg_resolved
           exists), and then the type says nothing about which subclass */
        int sgci = sg_activates_ci(c, id);
        if (sgci < 0 && ty_is_object(crt) && c->classes[ty_object_class(crt)].is_singleton_of &&
            !c->classes[ty_object_class(crt)].is_value_type)
          sgci = ty_object_class(crt);
        if (sgci >= 0) {
          int dsm_sym = repr_as_ty(c, id) == TY_SYMBOL;   /* its name, as the analysis typed it */
          if (dsm_sym) buf_puts(b, "(");
          buf_puts(b, "((void)"); emit_sg_frozen_check(c, sgci, id, crecv, b);
          buf_puts(b, ", (void)(("); emit_sg_recv(c, id, crecv, b);
          buf_printf(b, ")->cls_id = %d))", sgci);
          if (dsm_sym) {
            /* a String name answers as its Symbol */
            int na = 0; const int *av = call_args(nt, id, &na);
            const char *sn = nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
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
    }
  }
  /* A documented limit is reported before anything else looks at the call:
     otherwise an earlier arm reports it as a generic gap (or, for a bare
     `binding`, as a NameError) and the specific message never runs. */
  /* (the arm a value's `v.new` takes for Class or Module, desugar_class_value_record_builders: the value may be neither) */
  if (nt_int(nt, id, "cvr_arm", 0)) {
    const CallPlan lim = cplan_refuse(c, id);
    int cnew = cplan_class_new(c, id, NULL);
    if ((lim.dispatch == CP_REFUSE && lim.rfrom == CRF_LIMIT) || cnew == CNEW_MIXED || cnew == CNEW_REFUSED) {
      TyKind lt = repr_as_ty(c, id);
      buf_puts(b, "({ sp_raise_cls(\"NotImplementedError\", \"spinel: "); emit_c_escaped(b, lim.dispatch == CP_REFUSE && lim.rfrom == CRF_LIMIT ? lim.msg
                                          : "Class.new or Module.new on a held class is not supported here (see docs/limitations.md)");
      buf_printf(b, "\"); %s; })", repr_of(c, id).kind == RK_BOXED || lt == TY_POLY || ty_is_unknown_or_void(lt) ? "sp_box_nil()"
                                                                                       : default_value_from_compiler(c, lt));
      return 1;
    }
  }
  if (diagnose_unsupported_call(c, id)) return 1;
  /* A blank-slate instance (class X < BasicObject) answers only BasicObject's
     own methods and the user's: everything else is CRuby's NoMethodError, and
     must not fall through to the Object/Kernel default arms (#2703). A call
     the compiler wrote for its own use binds the builtin (cplan_builtin_call:
     the class test of a blank slate's Kernel guard, ver_kernel_guard). */
  {
    int bsrecv = nt_ref(nt, id, "receiver");
    TyKind bsrt = bsrecv >= 0 ? repr_as_ty(c, bsrecv) : TY_UNKNOWN;   /* (the receiver's layout: the class its object is) */
    const char *bsnm = nt_str(nt, id, "name");
    if (bsnm && ty_is_object(bsrt) && !cplan_builtin_call(c, id)) {
      int bsci = ty_object_class(bsrt);
      /* (an include of Kernel on the chain that surely runs brings Kernel's methods back: the Object arms serve
         them, as for any class) */
      /* (an object's singleton class has the includes of the object's class) */
      if (bsci >= 0 && class_is_blank_slate(c, bsci) &&
          elab_class_includes_kernel(c, singleton_visible_ci(c, bsci))) bsci = -1;
      if (bsci >= 0 && class_is_blank_slate(c, bsci) && nt_int(nt, id, "defined_ask", 0) &&
          !cplan_has_method(c, id, bsci, bsnm, 0))
        return emit_blank_slate_defined_ask(c, id, bsrecv, bsci, b);
      if (bsci >= 0 && class_is_blank_slate(c, bsci) &&
          !basicobject_own_method(bsnm) &&
          !cplan_has_method(c, id, bsci, bsnm, 0) &&
          /* (nor an accessor of the name that has run where the call runs) */
          !call_attr_target(c, id, bsci, bsnm, CT_ATTR, NULL) &&
          !call_attr_target(c, id, bsci, bsnm, CT_ATTR | CT_WRITER, NULL)) {
        const char *bscn = class_ruby_name(c, bsci) ? class_ruby_name(c, bsci) : c->classes[bsci].name;
        /* (a bare identifier the walk gave self as its receiver is still
           CRuby's variable-like call: its NameError and wording) */
        int bsac = 0; call_args(nt, id, &bsac);
        int bsv = nt_kind(nt, bsrecv) == NK_SelfNode && bsac == 0 && nt_ref(nt, id, "block") < 0 && nt_vcall(nt, id);
        /* (the receiver, then the arguments and the `&expr`, run in order
           before the raise, as CRuby's run before the dispatch, each after
           its own prelude) */
        buf_puts(b, "({ ");
        emit_missing_operand(c, bsrecv, 0, b);
        emit_raise_operands(c, id, 0, 0, b);
        {
          char head[200]; snprintf(head, sizeof head, "%s '%s' for an instance of ", bsv ? "undefined local variable or method" : "undefined method", bsnm);
          buf_printf(b, "sp_raise_cls(\"%s\", ", bsv ? "NameError" : "NoMethodError");
          if (!anon_class_text(c, bsci, NULL, head, b)) buf_printf(b, "(&(\"\\xff\" \"%s%s\")[1])", head, bscn);
          /* (the value of a call with no type of its own is read as a box: `r = yield` over this block) */
          Repr bsr = repr_of(c, id);
          buf_printf(b, "); %s; })", bsr.kind == RK_BOXED || ty_is_unknown_or_void(bsr.as_ty)
                                       ? "sp_box_nil()" : default_value_from_compiler(c, bsr.as_ty));
        }
        return 1;
      }
    }
  }
  /* Object#itself is the receiver for every type (mirrors the general infer
     arm); a user-defined #itself still dispatches normally. */
  {
    const char *nm0 = nt_str(nt, id, "name");
    if (nm0 && is_itself_name(nm0) && nt_ref(nt, id, "receiver") >= 0 &&
        nt_ref(nt, id, "block") < 0) {
      int ac0 = 0; call_args(nt, id, &ac0);
      TyKind irt0 = repr_as_ty(c, nt_ref(nt, id, "receiver"));
      /* an Integer or Float receiver that may be nil, where the plan binds
         no method of the program's to the call (another class's `itself`
         is no target): the call answers its oint (node_is_oint), which the
         caller unwraps as it needs */
      if (ac0 == 0 && oint_kind(irt0) && repr_opt_producer(c, id)) {
        CallPlan kp = cplan_user(c, id);
        if (kp.mi < 0 && kp.dispatch == CP_NONE) { emit_oint_expr(c, nt_ref(nt, id, "receiver"), irt0, b); return 1; }
      }
      if (ac0 == 0 && (cplan_builtin_call(c, id) ||
          (!diag_user_defines(c, id, "itself") &&
           /* a generated READER of the name owns it, as in CRuby (#4190) */
           !(ty_is_object(irt0) &&
             call_attr_target(c, -1, ty_object_class(irt0), "itself", 0, NULL))))) {
        emit_expr_as_value_of(c, nt_ref(nt, id, "receiver"), id, b);
        return 1;
      }
    }
  }
  /* Small CRuby-exact arms for immediate receivers (#2732, #2733, #2751,
     #2764), placed ahead of the generic paths that mis-emit them. */
  {
    enum { IMM_NONE = 0, IMM_CMP, IMM_MATCH, IMM_NEW, IMM_CLONE };
    static const ObjNameOp imm_ops[] = {
      {"<=>",   IMM_CMP},
      {"=~",    IMM_MATCH},
      {"!~",    IMM_MATCH},
      {"new",   IMM_NEW},
      {"clone", IMM_CLONE},
    };
    const char *nm0 = nt_str(nt, id, "name");
    int rv0 = nt_ref(nt, id, "receiver");
    TyKind rt0 = rv0 >= 0 ? repr_as_ty(c, rv0) : TY_UNKNOWN;
    int ac0 = 0; const int *av0 = call_args(nt, id, &ac0);
    switch (OBJ_NAME_OP(imm_ops, nm0)) {
    case IMM_CMP:
      /* true <=> true is 0; nil <=> nil is 0; any other bool/nil pairing is nil (a NilClass#<=> of the program's
         answers for nil) */
      if (ac0 == 1 && (rt0 == TY_BOOL || (rt0 == TY_NIL && cplan_core_method(c, id, CORE_NILCLASS, nm0) < 0))) {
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
        /* a boxed operand can hold the same singleton: `false <=> key`, the
           key a boxed false, is 0. A NULL String or Array operand is nil too. */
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
      /* a boolean has no #=~ (so #!~ fails the same way): CRuby's NoMethodError.
         A program that REOPENS TrueClass/FalseClass with its own #=~ keeps it. */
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
      /* TrueClass.new / FalseClass.new / NilClass.new: no allocator */
      if (rv0 >= 0 && nt_kind(nt, rv0) == NK_ConstantReadNode) {
        const char *cn0 = key_name(c, rv0);
        if (cn0 && (is_immediate_class_name(cn0))) {
          buf_printf(b, "(sp_raise_cls(\"NoMethodError\","
                        " (&(\"\\xff\" \"undefined method 'new' for class %s\")[1])), 0)", cn0);
          return 1;
        }
      }
      break;
    case IMM_CLONE:
      /* clone(freeze: false) on an immediate: CRuby's ArgumentError */
      if (ac0 == 1 &&
          (rt0 == TY_BOOL || rt0 == TY_NIL || rt0 == TY_INT || rt0 == TY_SYMBOL || rt0 == TY_FLOAT) &&
          nt_kind(nt, av0[0]) == NK_KeywordHashNode) {
        int fv = struct_kwarg_value(c, av0[0], "freeze");
        if (fv >= 0 && nt_kind(nt, fv) == NK_FalseNode) {
          const char *icn = rt0 == TY_NIL ? "NilClass" : rt0 == TY_INT ? "Integer"
                          : rt0 == TY_SYMBOL ? "Symbol" : rt0 == TY_FLOAT ? "Float" : NULL;
          if (icn) {
            buf_printf(b, "({ (void)("); emit_expr_for_effect(c, rv0, b);
            buf_printf(b, "); sp_raise_cls(\"ArgumentError\","
                          " (&(\"\\xff\" \"can't unfreeze %s\")[1])); %s; })",
                       icn, default_value_from_compiler(c, repr_as_ty(c, id)));
            return 1;
          }
          int t1 = ++g_tmp;
          buf_printf(b, "({ sp_int _t%d = ", t1); emit_expr(c, rv0, b);
          buf_printf(b, "; sp_raise_cls(\"ArgumentError\", _t%d ?"
                        " (&(\"\\xff\" \"can't unfreeze TrueClass\")[1])"
                        " : (&(\"\\xff\" \"can't unfreeze FalseClass\")[1])); %s; })",
                     t1, default_value_from_compiler(c, repr_as_ty(c, id)));
          return 1;
        }
      }
      break;
    default:
      break;
    }
  }
  return 0;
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
static void emit_bivar_name(Compiler *c, int arg, Buf *b) {
  if (nt_kind(c->nt, arg) == NK_SymbolNode && bivar_plain_name(nt_str(c->nt, arg, "value"))) {
    emit_expr(c, arg, b);
    return;
  }
  int tn = ++g_tmp;
  buf_puts(b, "({ "); tn = hold_operand(c, arg, TY_POLY, 1, tn, 1, " ", b);
  buf_printf(b, "sp_sym_intern(sp_ivar_name_check(_t%d)); })", tn);
}

/* Both arguments have run. Validate the held name once and publish its
   ID before either the map store or the frozen receiver's exception. */
static void emit_bivar_set_name(Compiler *c, int id, int arg, int tn, const char *key, Buf *b) {
  buf_printf(b, "sp_sym %s = sp_sym_intern(sp_ivar_name_check(_t%d)); ", key, tn);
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
    emit_bivar_set_name(c, id, argv[0], tn, key, b);
    buf_printf(b, "sp_bivar_set(_t%d, %s, _t%d); ", tv, key, val);
    snprintf(res, sizeof res, "_t%d", val);
  }
  else {
    buf_printf(b, "sp_sym _k%d = ", tv); emit_bivar_name(c, argv[0], b); buf_puts(b, "; ");
    if (op == 'd') { buf_printf(b, "sp_bivar_defined(_t%d, _k%d); })", tv, tv); return 1; }
    snprintf(res, sizeof res, "sp_bivar_get(_t%d, _k%d)", tv, tv);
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
void emit_ivar_name_error(Compiler *c, Buf *b, const char *sym, int arg) {
  size_t n = strlen(sym ? sym : "") + 64;
  char *msg = sp_xmalloc(n);
  snprintf(msg, n, "'%s' is not allowed as an instance variable name", sym ? sym : "");
  /* NameError#name is the name as passed, a Symbol or a String */
  NodeKind ak = arg >= 0 ? nt_kind(c->nt, arg) : NK_NONE;
  const char *stage = ak == NK_SymbolNode ? "(sp_exc_stage_name(" : ak == NK_StringNode ? "(sp_exc_stage_name_str(" : NULL;
  buf_puts(b, "sp_raise_cls(\"NameError\", ");
  if (stage) { buf_puts(b, stage); emit_str_literal(b, sym ? sym : ""); buf_puts(b, "), "); }
  emit_str_literal(b, msg);
  if (stage) buf_puts(b, ")");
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
  if (c->bivar_table && ty_bivar_keyed(rt)) return emit_bivar_table_op(c, x, x->op->arg[0], b);
  /* A set raises on a frozen kind, or is refused where no ivar slot exists.
     The receiver and arguments run first, including before a bad name. */
  int is_set = x->op->arg[0] == 's';
  int frozen_kind = rt == TY_INT || rt == TY_FLOAT || rt == TY_BOOL || rt == TY_NIL || rt == TY_SYMBOL ||
                    rt == TY_BIGINT || rt == TY_RANGE;
  if (is_set && !frozen_kind)
    unsupported_feature(c, id, "instance_variable_set on a String, an Array or a Hash: Spinel lays out no "
                               "instance variables for a builtin value, so the variable has no slot to live in");
  NodeKind a0k = argc >= 1 ? nt_kind(nt, argv[0]) : NK_NONE;
  const char *sym = a0k == NK_SymbolNode ? nt_str(nt, argv[0], "value")
                  : a0k == NK_StringNode ? nt_str(nt, argv[0], "content") : NULL;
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
    emit_bivar_set_name(c, id, argv[0], tn, syv, b);
  }
  else if (tn >= 0) buf_printf(b, "sp_ivar_name_check(_t%d); ", tn);
  /* a literal name that is no ivar name is NameError before anything else */
  if (argc >= 1 && sym && !ivar_name_ok(sym)) { emit_ivar_name_error(c, b, sym, argv[0]); buf_puts(b, "; "); }
  if (is_set && sym) emit_ivar_set_id(c, id, b);
  /* the prefix is rooted: the receiver's inspect allocates before the
     message is built, and a collection there freed it */
  if (is_set)
    buf_printf(b, "const char *_w%d = sp_str_concat((&(\"\\xff\" \"can't modify frozen \")[1]), "
                  "sp_poly_class_name(_t%d)); SP_GC_ROOT_STR(_w%d); sp_raise_frozen_obj(_t%d, _w%d); ",
               tv, tv, tv, tv, tv);
  if (x->op->arg[0] == 'l') buf_puts(b, "sp_PolyArray_new(); })");
  else if (x->op->arg[0] == 'd') buf_puts(b, "(sp_bool)0; })");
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
    buf_puts(b, "((void)fputs(sp_poly_to_s(");
    emit_boxed(c, recv, b);
    buf_puts(b, "), stdout))");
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
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), ");
      emit_ivar_name_error(c, b, ivn, argv[0]); buf_puts(b, ", (sp_bool)0)");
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
      buf_printf(b, "), sp_sym_intern(\"%s\"))", ivn);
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
    buf_printf(b, " sp_PolyArray_push(%s, sp_box_sym(sp_sym_intern(\"%s\")));", arr, ivc->ivars[ji]);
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

/* A presence flag is read after allocating the result Array, so its receiver
   must stay live across that allocation. */
int emit_object_ivar_list(Compiler *c, int recv, int ivcid, Buf *b) {
  ClassInfo *ivc = &c->classes[ivcid];
  int tia = ++g_tmp;
  /* an ivar nothing has set yet is not listed (ivar_set_kind): its
     slot is read off the receiver, held once */
  int any1 = 0, tracked = 0;
  for (int ji = ivc->is_struct ? ivc->nmembers : 0; ji < ivc->nivars; ji++) {
    if (!comp_ivar_on(ivc, ji, IVS_INST)) continue;
    int kind = ivar_set_kind(c, ivcid, ivc->ivars[ji]);
    any1 |= kind & 1;
    tracked |= kind == 3;
  }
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
        if (comp_ivar_on(&c->classes[d], j, IVS_INST)) reads |= ivar_set_kind(c, d, c->classes[d].ivars[j]) & 1;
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
    tracked = 0;
  }
  else if (any1 || tbl) { buf_printf(b, "({ sp_%s *_t%d = ", ivc->c_name, tro); emit_expr(c, recv, b); buf_puts(b, ";"); }
  else { buf_printf(b, "({ (void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, ");"); }
  if (tracked || tbl) buf_printf(b, " SP_GC_ROOT(_t%d);", tro);
  buf_puts(b, " "); emit_root_new(b, "sp_PolyArray", tia, " ");
  /* a ranked class lists them in the order they were first assigned */
  int ranked = (ivar_order(c, ivcid) == IVAR_ORD_RANKS);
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
    buf_printf(b, "sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(\"%s\"))); ", tia, ivc->ivars[ji]);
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
  buf_printf(b, "if (!%s) sp_raise_cls(\"NameError\", \"instance variable %s not defined\"); ",
             ivar_set_test(c, cid, sym, ex, tb, sizeof tb), sym);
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
      buf_puts(b, "(");
      if (recv >= 0) { buf_puts(b, "(void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), "); }
      if (is_set && argc >= 2) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[1], b); buf_puts(b, "), "); }
      emit_ivar_name_error(c, b, sym, argv[0]);
      /* (a set keeps its value's type: `@1` reads as a slot to the analysis) */
      buf_printf(b, ", %s)", ivar_raise_tail(c, id));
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
        buf_printf(b, "sp_bivar_set(_t%d, sp_sym_intern(\"%s\"), %s); ", tr, sym, val);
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
      buf_printf(b, ", sp_sym_intern(\"%s\")); ", sym);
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
