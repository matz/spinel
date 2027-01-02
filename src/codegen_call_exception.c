/* codegen_call_exception.c -- emit_call_body's arms of raise and of exception objects.
   Moved from emit_call_body (codegen_call.c) unchanged: each function holds
   a run of its arms, in their order, and answers 1 when one emitted the call
   (codegen_call_arms.h). */

#include "codegen_internal.h"
#include <limits.h>   /* PATH_MAX: a required file's full path */
#include <stdlib.h>   /* realpath */
#include "repr.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "codegen_call_arms.h"

/* The TypeError of a raise whose operand is no exception: the answer of the
   `exception` call a raise of a class or an object made (a program's
   `def self.exception` that answers nil) is "exception object expected",
   any other operand "exception class/object expected", as CRuby words them */
static const char *raise_operand_bad_msg(const NodeTable *nt, int v) {
  v = nt_paren_single(nt, v);
  return v >= 0 && nt_pass_flag(nt, v, NT_PF_RAISE_EXC_CALL) ? "exception object expected" : "exception class/object expected";
}
static void emit_exc_own_render_raw(Compiler *c, int id, int recv, int xcm, const CallPlan *plan, Buf *b) {
  int own = plan->mi;
  /* NilClass#to_s answers its one frozen empty String before a nullable
     exception's own renderer. The call plan already proves the written nil
     arm and its builtin target. */
  if (is_to_s_name(c->scopes[own].name) && cplan_nil(c, id) == CN_ANSWER &&
      (TyKind)c->scopes[own].ret == TY_STRING) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_%s *_t%d = ", c->classes[xcm].c_name, t);
    emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); _t%d ? ", t, t);
    int mark = view_bind_temp(recv, t);
    int tested = view_push_nil_tested(c, recv, 1);
    emit_exc_own_render_raw(c, id, recv, xcm, plan, b);
    view_pop(c, tested); view_unbind(mark);
    buf_puts(b, " : sp_box_str_new(sp_str_frozen_empty); })");
    return;
  }
  int defc = plan->owner_ci;
  int cv = plan->delegate ? view_push_conversion(c, id, plan) : -1;
  if (g_plan_check) ucall_observe(c, id, own, defc, 0);
  if (cv >= 0) view_pop(c, cv);
  int t = ++g_tmp;
  char self[48]; snprintf(self, sizeof self, "_t%d", t);
  buf_printf(b, "({ sp_%s *%s = (sp_%s *)(", c->classes[defc].c_name, self, c->classes[defc].c_name);
  emit_expr(c, recv, b);
  buf_printf(b, "); SP_GC_ROOT(%s); ", self);
  emit_zero_arg_boxed_call(c, own, self, b);
  buf_puts(b, "; })");
}

static void emit_exc_own_render(Compiler *c, int id, int recv, int xcm, const CallPlan *plan, Buf *b) {
  Buf call = {0};
  emit_exc_own_render_raw(c, id, recv, xcm, plan, &call);
  Repr r = repr_of(c, id);
  if (r.kind == RK_BOXED) buf_puts(b, call.p);
  else emit_unbox_repr(c, repr_rendered(c, r.as_ty, native_handle_wanted(c, id) || call_lifted_reads_bytes(c, id)), call.p, b);
  free(call.p);
}

/* Read the Ruby result in the representation selected for this call. */
static void emit_exc_answer(Compiler *c, int id, const char *box, Buf *b) {
  Repr r = repr_of(c, id);
  int h = native_handle_wanted(c, id) || call_lifted_reads_bytes(c, id);
  TyKind t = r.as_ty;
  if (r.kind == RK_BOXED) buf_puts(b, box);
  else if (oint_kind(t) && repr_opt_producer(c, id)) buf_printf(b, "%s(%s)", oint_unbox(t), box);
  else emit_unbox_repr(c, repr_rendered(c, t, h), box, b);
}

/* A text the runtime made (its bytes), in the representation selected for this call. */
static void emit_exc_text_answer(Compiler *c, int id, const char *text, Buf *b) {
  if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "sp_box_str_new(%s)", text);
  else if (native_handle_wanted(c, id) || call_lifted_reads_bytes(c, id)) buf_printf(b, "sp_strface_h_bytes(%s)", text);
  else buf_puts(b, text);
}

/* A written send can pass arguments and a block to a Ruby override.
   The ordinary dispatch binds them to the selected exception class.
   Its setup follows the receiver, inside the call's evaluation site. */
static int emit_exc_bound_send(Compiler *c, int id, int recv, Buf *b) {
  int tv = ++g_tmp;
  Buf call = {0}, pre = {0};
  Buf *saved = g_pre;
  g_pre = &pre;
  ViewMark mark = view_bind_typed_temp(c, recv, tv, TY_POLY);
  view_push(c, id, TY_POLY);
  int ok = emit_poly_method_dispatch(c, id, &call);
  view_unwind(mark);
  g_pre = saved;
  if (ok) {
    buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tv, " ", b);
    buf_puts(b, pre.p ? pre.p : "");
    emit_exc_answer(c, id, call.p, b);
    buf_puts(b, "; })");
  }
  free(call.p); free(pre.p);
  return ok;
}

/* Ruby accessors return the override's box, its original String handle, or
   a bytes view at a reader. Report formatting has a separate adapter. */
static void emit_exc_result(Compiler *c, int id, const char *name, const char *e, Buf *b) {
  const char *fn = !exc_has_user_msg_override(c) ? "sp_exc_message_idbox"
                 : is_message_name(name) ? "sp_user_exc_message_v" : "sp_user_exc_to_s_v";
  Buf call = {0};
  buf_printf(&call, "%s((sp_Exception *)(%s))", fn, e);
  emit_exc_answer(c, id, call.p, b);
  free(call.p);
}

static int emit_exception_object_accessor(Compiler *c, int id, int recv, const char *name,
                                           int argc, Buf *b) {
  const NodeTable *nt = c->nt;
  /* A class-gated accessor's name that the program also gave Object
     (`class Object; def tag`): the classes owning the accessor answer it,
     every other exception the Object method, as CRuby's lookup reaches
     Object for them. Both answers ride boxed. The accessor alone raised
     NoMethodError for a RuntimeError. */
  int xom = argc == 0 && nt_ref(nt, id, "block") < 0 ? cplan_exc_object_method(c, id, name) : -1;
  if (xom >= 0) {
    int xt = ++g_tmp;
    const BuiltinOp *op = bop_find(TY_EXCEPTION, name, argc, 0);
    if (is_symbol_exception_accessor(name)) g_cgp.uses_symbols = 1;
    char xv[32]; snprintf(xv, sizeof xv, "_t%d", xt);
    Buf ab; memset(&ab, 0, sizeof ab);
    emit_builtin_op_text(c, id, recv, TY_EXCEPTION, name, xv, &ab);
    Buf ob; memset(&ob, 0, sizeof ob);
    buf_printf(&ob, "%s(", mc_method(c, &c->scopes[xom]));
    emit_boxed_text(c, TY_EXCEPTION, xv, &ob);
    buf_puts(&ob, ")");
    Repr rp = repr_of(c, id);
    TyKind slot = rp.kind == RK_BOXED ? TY_POLY : rp.as_ty;
    TyKind omr = repr_method_ret_ty(&c->scopes[xom]);
    int omr_h = repr_method_ret_is_handle(&c->scopes[xom]);
    buf_printf(b, "({ sp_Exception *_t%d = ", xt);
    emit_coerce(c, recv, TY_EXCEPTION, CO_HOLD, "an exception accessor receiver", b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_exc_has_acc(_t%d, \"%s\") ? ", xt, xt, name);
    emit_coerce_text(c, id, bop_native_result(op, TY_EXCEPTION), slot, CO_HOLD, ab.p,
                     "an exception accessor result", b);
    buf_puts(b, " : ");
    if (method_is_void(&c->scopes[xom])) buf_printf(b, "(%s, sp_box_nil())", ob.p);
    else emit_text_conversion(c, id, repr_rendered(c, omr, omr_h), repr_rendered(c, slot, 0), CO_HOLD, ob.p, "an Object method result", b);
    buf_puts(b, "; })");
    free(ab.p); free(ob.p);
    return 1;
  }
  return 0;
}

/* Whether the call `id` can reach a user detailed_message: an exception
   class among the name's candidates for this receiver (comp_poly_candidates_at,
   less the classes its facts rule out) answers the name with a method, a
   reader or a native binding, at or below `base` when base >= 0 -- a
   receiver statically typed as the parent can hold that subclass at run
   time. `nocase` asks only for a reader or a native binding, the answers a
   boxed dispatch has no case of its own for. */
static int exc_detailed_user_below(Compiler *c, int id, int base, int nocase) {
  int n = 0;
  const PolyCand *cs = comp_poly_candidates_at(c, id, "detailed_message", &n);
  for (int i = 0; i < n; i++) {
    int k = cs[i].cls;
    if (!class_is_exc_subclass(c, k) || (nocase && cs[i].rdcls < 0 && !cs[i].native)) continue;
    if (base < 0 || k == base || is_descendant(c, k, base)) return 1;
  }
  return 0;
}

/* Keep receiver/keyword evaluation ahead of the builtin rendering. Wherever
   a user detailed_message could answer, the arm steps aside and the call
   keeps the existing route. None answers a super into Exception's own
   (cplan_builtin_call). */
static int emit_exc_detailed_options(Compiler *c, int id, int recv, int argc, const int *argv, Buf *b) {
  if (recv < 0 || argc != 1 || nt_kind(c->nt, argv[0]) != NK_KeywordHashNode) return 0;
  TyKind rt = repr_as_ty(c, recv);
  int own = cplan_builtin_call(c, id), reopened = !own && cplan_exc_reopened(c, "detailed_message", -1);
  if (rt == TY_POLY) {
    if (!own && !g_arm.builtin_arm && user_defines_or_reads(c, "detailed_message")) return 0;
    /* a reader's class (the keyword is an argument the reader does not
       take) or a native binding's has no case of its own in the dispatch,
       whose default arm would answer for it */
    if (!own && exc_detailed_user_below(c, id, -1, 1)) return 0;
  }
  else if (ty_is_object(rt) && class_is_exc_subclass(c, ty_object_class(rt))) {
    if (reopened || (!own && exc_detailed_user_below(c, id, ty_object_class(rt), 0))) return 0;
  }
  else if (rt != TY_EXCEPTION || reopened || (!own && exc_detailed_user_below(c, id, -1, 0))) return 0;
  int tr = ++g_tmp;
  Buf rb = {0}; emit_boxed(c, recv, &rb);
  emit_indent(g_pre, g_indent);
  emit_root_rbval(g_pre, tr, rb.p, "\n");
  free(rb.p);
  int kh = emit_merged_keyword_hash(c, argv[0]);
  int te = ++g_tmp, th = ++g_tmp;
  g_cgp.uses_symbols = 1;
  int sym = comp_sym_intern(c, "highlight");
  Buf call = {0};
  Buf *out = b;
  b = &call;
  buf_printf(b, "({ sp_Exception *_e%d = sp_exc_detailed_receiver(_t%d); ", te, tr);
  buf_printf(b, "sp_bool _found%d; sp_bool _h%d = sp_exc_highlight_check("
                "sp_poly_hash_get_pair_val(_t%d, sp_box_sym(%d), &_found%d)); ",
             th, th, kh, sym, th);
  buf_printf(b, "const char *_msg%d = %s(_e%d); ", te,
             exc_has_user_msg_override(c) ? "sp_user_exc_message" : "sp_exc_message", te);
  int boxed = repr_of(c, id).kind == RK_BOXED || native_handle_wanted(c, id);
  if (boxed) buf_puts(b, "sp_box_str_new(");
  buf_printf(b, "_h%d ? sp_exc_detailed_highlight(_e%d, _msg%d) : "
                "sp_exc_detailed_text(_e%d, _msg%d)", th, te, te, te, te);
  buf_puts(b, boxed ? "); })" : "; })");
  if (boxed) emit_exc_answer(c, id, call.p, out);
  else buf_puts(out, call.p);
  free(call.p);
  return 1;
}

/* the methods of an exception object: message, full_message, backtrace, set_backtrace, cause, ==, and the rest of TY_EXCEPTION */
/* Exception class names are registered fully qualified ("PG::Error"), so a
   nested-path argument compares with the whole path (#3260). When two
   modules each hold a class of the same leaf name, the colliding one is
   carried in the AST already flattened (`A::Error` arrives as `A__Error`),
   and prefixing its module again produced "A::A__Error" -- a name no
   exception answers to, so is_a? was silently false while `rescue` and
   #ancestors stayed right (#4133). The class table's own qualified name is
   the one the raise site uses, so it answers whenever the argument names a
   class we know. COPIED into buf, not pointed at: class_ruby_name hands back
   a shared static buffer, which the receiver's emit_expr overwrites. */
const char *isa_exc_class_name(Compiler *c, int arg, char *buf, size_t bufsz) {
  const char *qn = isa_const_qualname(c->nt, arg, buf, bufsz);
  if (!qn) return NULL;
  int qi = const_node_class_index(c, arg);
  const char *rn = qi >= 0 ? class_ruby_name(c, qi) : const_node_builtin_name(c, arg);
  if (!rn) return qn;
  snprintf(buf, bufsz, "%s", rn);
  return buf;
}

typedef enum {
  EXCM_NONE = 0,
  EXCM_DETAILED_MESSAGE,
  EXCM_FULL_MESSAGE,
  EXCM_MESSAGE,
  EXCM_TO_S,
  EXCM_INSPECT,
  EXCM_EXCEPTION,
  EXCM_BACKTRACE,
  EXCM_SET_BACKTRACE,
  EXCM_CLASS,
  EXCM_EQUAL_P
} ExcMethod;

static ExcMethod exc_method_kind(const char *m) {
  static const struct { const char *name; ExcMethod kind; } T[] = {
    {"detailed_message", EXCM_DETAILED_MESSAGE},
    {"full_message",     EXCM_FULL_MESSAGE},
    {"message",          EXCM_MESSAGE},
    {"to_s",             EXCM_TO_S},
    {"inspect",          EXCM_INSPECT},
    {"exception",        EXCM_EXCEPTION},
    {"backtrace",        EXCM_BACKTRACE},
    {"set_backtrace",    EXCM_SET_BACKTRACE},
    {"class",            EXCM_CLASS},
    {"equal?",           EXCM_EQUAL_P},
  };
  if (!m) return EXCM_NONE;
  for (size_t i = 0; i < sizeof T / sizeof T[0]; i++)
    if (sp_streq(T[i].name, m)) return T[i].kind;
  return EXCM_NONE;
}

enum { EXC_ACC_BASE = 1, EXC_ACC_SUB = 2, EXC_ACC_ANY_ARGC = 4 };
typedef struct {
  const char *name;
  const char *pre;
  const char *post;
  unsigned char flags;
} ExcAccRow;

static int emit_exc_acc_row(Compiler *c, int id, int recv, const char *m,
                            int argc, unsigned char scope, int xc, Buf *b) {
  static const ExcAccRow T[] = {
    {"nil?",    "((",                                      ") == NULL)", EXC_ACC_BASE},
    {"frozen?", "sp_gc_is_frozen((void *)(",               "))",         EXC_ACC_BASE},
    {"freeze",  "((sp_Exception *)sp_gc_freeze((void *)(", ")))",        EXC_ACC_BASE},
    {"dup",     "sp_exc_dup((sp_Exception *)(",            "))",         EXC_ACC_BASE},
    {"clone",   "sp_exc_clone((sp_Exception *)(",          "))",         EXC_ACC_BASE},
    {"cause",   "((sp_Exception *)(",                      "))->cause",  EXC_ACC_SUB},
    {"cause",   "sp_exc_cause(",                           ")",          EXC_ACC_BASE | EXC_ACC_ANY_ARGC},
  };
  if (!m) return 0;
  for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
    if (!(T[i].flags & scope) || !sp_streq(T[i].name, m)) continue;
    if (argc != 0 && !(T[i].flags & EXC_ACC_ANY_ARGC)) continue;
    if (xc >= 0 && cplan_has_method(c, id, xc, m, 0)) return 0;
    if (exc_state_reader(c, id, m, argc) && cplan_user(c, id).mi >= 0 && cplan_user(c, id).via == UC_REOPEN) return 0;
    buf_puts(b, T[i].pre);
    emit_expr(c, recv, b);
    buf_puts(b, T[i].post);
    return 1;
  }
  return 0;
}

static void emit_exc_inspect_call(Compiler *c, int id, int recv, Buf *b) {
  int t = ++g_tmp;
  Buf rb = expr_buf(c, recv);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_Exception *_t%d = (sp_Exception *)(%s);\n", t, rb.p ? rb.p : "NULL");
  free(rb.p);
  char call[64];
  if (cplan_builtin_call(c, id) || !exc_has_user_inspect(c)) {
    snprintf(call, sizeof call, "sp_exc_inspect((void *)_t%d)", t);
    emit_exc_text_answer(c, id, call, b);
    return;
  }
  snprintf(call, sizeof call, "sp_user_exc_inspect_v(_t%d)", t);
  emit_exc_answer(c, id, call, b);
}

static void emit_exc_gated_acc(Compiler *c, int recv, const char *m, const char *accfn, Buf *b) {
  if (is_symbol_exception_accessor(m)) g_cgp.uses_symbols = 1;  /* staged names intern back to symbols */
  buf_printf(b, "%s((sp_Exception *)(", accfn);
  emit_expr(c, recv, b);
  buf_puts(b, "))");
}

/* full_message's keywords as a boxed Hash in a rooted temporary; the runtime
   reads highlight: and order: out of it */
static int emit_full_message_keywords(Compiler *c, int kwh) {
  g_cgp.uses_symbols = 1;
  return emit_merged_keyword_hash(c, kwh);
}
/* its last arguments: the place the call stands, and the keywords (kh, 0 for none) */
static void emit_full_message_tail(Compiler *c, int id, int kh, Buf *b) {
  if (!emit_source_site(c, id, "full_message", b)) buf_puts(b, "NULL");
  if (kh) buf_printf(b, ", _t%d)", kh);
  else buf_puts(b, ", sp_box_nil())");
}

static void emit_exc_render_text(Compiler *c, int id, int recv, int is_sub, int full,
                                 int argc, const int *argv, Buf *b) {
  int t;
  Buf text = {0};
  if (is_sub) {
    t = ++g_tmp;
    Buf rbm = expr_buf(c, recv);
    emit_indent(g_pre, g_indent);
    emit_root_ptrf(g_pre, "sp_Exception", t, "\n", "(sp_Exception *)(%s)", rbm.p ? rbm.p : "");
    free(rbm.p);
  } else {
    t = hoist_exc_recv(c, recv);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", t);
  }
  if (!full) {
    const char *mfn = exc_has_user_msg_override(c) ? "sp_user_exc_message" : "sp_exc_message";
    buf_printf(&text, "sp_exc_detailed_text(_t%d, %s(_t%d))", t, mfn, t);
    emit_exc_text_answer(c, id, text.p, b);
    free(text.p);
    return;
  }
  /* full_message: its keywords (evaluated after the receiver) and, for an
     exception never raised, the place the call stands; the runtime asks for
     the text (#message, or the program's own detailed_message) */
  int kh = argc == 1 && nt_kind(c->nt, argv[0]) == NK_KeywordHashNode ? emit_full_message_keywords(c, argv[0]) : 0;
  buf_printf(&text, "sp_exc_full_message_kw((sp_Exception *)_t%d, ", t);
  emit_full_message_tail(c, id, kh, &text);
  emit_exc_text_answer(c, id, text.p, b);
  free(text.p);
}

static int exc_poly_acc_known(Compiler *c, const char *m) {
  static const char *const T[] = {
    "message", "result", "errno", "error_code", "line", "column",
    "source_encoding_name", "destination_encoding_name", "source_encoding", "destination_encoding",
    "error_char", "error_bytes", "readagain_bytes", "incomplete_input?",
    "key", "receiver", "matchee", "args", "private_call?", "signo", "signm",
    "backtrace", "cause", "full_message", "detailed_message", NULL
  };
  if (!m) return 0;
  if (exc_own_acc(c, m)) return 1;
  for (int i = 0; T[i]; i++) if (sp_streq(T[i], m)) return 1;
  return 0;
}

/* exc_um_reentered, exc_um_state_reader, and exc_um_skip_swap are defined in call_plan.c. */
static int hold_poly_rooted(Compiler *c, int node, int boxed, Buf *b) {
  int orig = ++g_tmp;
  int t = hold_operand(c, node, TY_POLY, boxed, orig, 1, " ", b);
  if (t != orig && !view_held(node)) { emit_gc_root_tmp(c, TY_POLY, t, b); buf_puts(b, " "); }
  return t;
}

static void emit_expr_effect_isolated(Compiler *c, int node, Buf *b) {
  Buf pre = {0}, val = {0};
  Buf *sv = cg_pre_capture(&pre);
  emit_expr_for_effect(c, node, &val);
  cg_pre_restore(sv);
  buf_drain_to(&pre, b);
  buf_printf(b, "(void)(%s); ", val.p ? val.p : "0");
  free(val.p);
}

static void emit_poly_is_exc_test(int t, Buf *b) {
  buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (_t%d.cls_id == SP_BUILTIN_EXCEPTION"
                " || sp_is_exc_subclass_cls(_t%d.cls_id)))", t, t, t, t);
}

/* recv.clone(freeze: fval) of an exception, a value only the run gives */
static void emit_exc_clone_freeze_kw(Compiler *c, int recv, int fval, Buf *b) {
  int t = ++g_tmp;
  Buf rb = expr_buf(c, recv);
  buf_puts(b, "({ ");
  emit_root_ptrf(b, "sp_Exception", t, " ", "(sp_Exception *)(%s)", rb.p ? rb.p : "NULL");
  free(rb.p);
  buf_printf(b, "sp_exc_clone_freeze(_t%d, sp_clone_freeze_kw(", t);
  emit_boxed(c, fval, b);
  buf_puts(b, ")); })");
}
static int emit_exc_subclass_arms(Compiler *c, int id, const NodeTable *nt, const char *name,
                                  ExcMethod mk, int recv, int argc, const int *argv, TyKind rt, Buf *b) {
  int xc = ty_object_class(rt);
  int freeze = -1;
  if (is_object_copy(name) && (argc == 0 || (is_clone_name(name) && clone_freeze_literal(nt, id, &freeze))) &&
      (cplan_builtin_call(c, id) || !cplan_has_method(c, id, xc, name, 0))) {
    if (emit_exc_copy_with_hooks(c, id, recv, is_clone_name(name), freeze, b)) return 1;
    if (freeze >= 0) {
      buf_printf(b, "((sp_%s *)sp_exc_clone_freeze((sp_Exception *)(", c->classes[xc].c_name);
      emit_expr(c, recv, b);
      buf_printf(b, "), %d))", freeze);
      return 1;
    }
    buf_printf(b, "((sp_%s *)sp_exc_%s((sp_Exception *)(", c->classes[xc].c_name,
               is_clone_name(name) ? "clone" : "dup");
    emit_expr(c, recv, b);
    buf_puts(b, ")))");
    return 1;
  }
  int fval = argc == 1 && is_clone_name(name) && nt_kind(nt, argv[0]) == NK_KeywordHashNode ? kwh_lookup(nt, argv[0], "freeze") : -1;
  int hc;
  if (fval >= 0 && !cplan_has_method(c, id, xc, name, 0) && cplan_copy_hook_fn(c, id, xc, "initialize_clone", &hc) < 0) {
    buf_printf(b, "((sp_%s *)", c->classes[xc].c_name);
    emit_exc_clone_freeze_kw(c, recv, fval, b);
    buf_puts(b, ")");
    return 1;
  }
  if (emit_exc_acc_row(c, id, recv, name, argc, EXC_ACC_SUB, xc, b)) return 1;
  if (mk == EXCM_INSPECT && argc == 0 && nt_ref(nt, id, "block") < 0 && !cplan_has_method(c, id, xc, name, 0)) {
    emit_exc_inspect_call(c, id, recv, b);
    return 1;
  }
  const char *accfn = argc == 0 && nt_ref(nt, id, "block") < 0 ? exc_gated_acc_fn(name) : NULL;
  if (accfn && !call_answers(c, id, xc, name, 0, NULL)) {
    emit_exc_gated_acc(c, recv, name, accfn, b);
    return 1;
  }
  /* (an == whose answer is boxed, or that a class below has one of its own for, is the boxed compare's) */
  if (argc == 1 && (mk == EXCM_EXCEPTION || (is_eq_or_eql(name) && repr_of(c, argv[0]).exc)) &&
      !cplan_has_method(c, id, xc, name, 0) &&
      !(is_eqeq_name(name) && cplan_object_equality(c, id, rt, name, 0, repr_of(c, id).kind == RK_BOXED).boxed) &&
      /* (a class that includes Comparable and defines <=> answers == by it, xc or one below: that module comes
         before Exception) */
      !(mk != EXCM_EXCEPTION && is_eqeq_name(name) &&
        ((class_is_comparable(c, xc) && cplan_has_method(c, id, xc, "<=>", CT_METHODS)) ||
         cplan_eq_by_comparable_below(c, id, xc)))) {
    if (mk == EXCM_EXCEPTION) { emit_exc_exception(c, recv, argv[0], b); return 1; }
    int t = ++g_tmp;
    Buf pr = {0}, vr = {0}, pa = {0}, va = {0};
    Buf *sv = cg_pre_capture(&pr); emit_expr(c, recv, &vr); cg_pre_restore(sv);
    sv = cg_pre_capture(&pa); emit_expr(c, argv[0], &va); cg_pre_restore(sv);
    buf_puts(b, "({ ");
    buf_drain_to(&pr, b);
    buf_printf(b, "sp_Exception *_t%d = (sp_Exception *)(%s); ", t, vr.p ? vr.p : "NULL");
    emit_gc_root_tmp(c, TY_EXCEPTION, t, b); buf_puts(b, " ");
    buf_drain_to(&pa, b);
    buf_printf(b, "sp_exc_eq(_t%d, (sp_Exception *)(%s)); })", t, va.p ? va.p : "NULL");
    free(vr.p); free(va.p);
    return 1;
  }
  if (mk == EXCM_EXCEPTION && argc == 0 && !cplan_has_method(c, id, xc, name, 0)) {
    emit_expr(c, recv, b);
    return 1;
  }
  if ((mk == EXCM_FULL_MESSAGE || mk == EXCM_DETAILED_MESSAGE) &&
      (argc == 0 || (argc == 1 && nt_kind(nt, argv[0]) == NK_KeywordHashNode)) &&
      !cplan_has_method(c, id, xc, name, 0)) {
    emit_exc_render_text(c, id, recv, 1, mk == EXCM_FULL_MESSAGE, argc, argv, b);
    return 1;
  }
  if (mk == EXCM_MESSAGE || mk == EXCM_TO_S) {
    CallPlan render = cplan_exception_render(c, id, xc);
    if (render.mi >= 0) {
      emit_exc_own_render(c, id, recv, xc, &render, b);
      return 1;
    }
    Buf e = {0}; emit_expr(c, recv, &e);
    emit_exc_result(c, id, name, e.p, b);
    free(e.p);
    return 1;
  }
  return 0;
}

static int exc_any_class_owns(Compiler *c, int id, const char *name, int check_attr) {
  for (int k = 0; k < c->nclasses; k++)
    if (cplan_has_method(c, id, k, name, CT_OWN) ||
        (check_attr && call_attr_target(c, id, k, name, CT_ATTR, NULL)))
      return 1;
  return 0;
}

static int emit_exc_poly_arms(Compiler *c, int id, const NodeTable *nt, const char *name,
                              ExcMethod mk, int recv, int argc, const int *argv, Buf *b) {
  if (nt_ref(nt, id, "block") >= 0) return 0;
  if (mk == EXCM_SET_BACKTRACE && argc == 1 &&
      (g_arm.builtin_arm || !exc_any_class_owns(c, id, name, 0))) {
    buf_puts(b, "({ ");
    int t = hold_poly_rooted(c, recv, 0, b);
    int ta = hold_poly_rooted(c, argv[0], 1, b);
    buf_puts(b, "if (!"); emit_poly_is_exc_test(t, b);
    buf_printf(b, ") sp_raise_poly_nomethod(\"set_backtrace\", _t%d); "
                  "sp_Exception_set_backtrace((sp_Exception *)_t%d.v.p, sp_exc_backtrace_arg(_t%d)); })",
               t, t, ta);
    return 1;
  }
  if (mk == EXCM_EXCEPTION && argc <= 1 &&
      (g_arm.builtin_arm || !exc_any_class_owns(c, id, name, 1))) {
    buf_puts(b, "({ ");
    int t = hold_poly_rooted(c, recv, 0, b);
    int sm = argc == 1 && repr_as_ty(c, argv[0]) == TY_STRING;
    int ta = (argc == 1 && !sm) ? hold_poly_rooted(c, argv[0], 1, b) : -1;
    buf_puts(b, "if (!"); emit_poly_is_exc_test(t, b);
    buf_printf(b, ") sp_raise_poly_nomethod(\"exception\", _t%d); ", t);
    if (argc == 0) { buf_printf(b, "_t%d; })", t); return 1; }
    if (!sm) buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.v.p == _t%d.v.p) ? _t%d : ", ta, ta, t, t);
    Buf mh = {0};
    int hmk = -1, hm = sm && exc_msg_hold(c, argv[0], b, &mh, &hmk);
    buf_puts(b, "sp_box_obj(");
    if (hm) buf_puts(b, "sp_exc_attach_msg(");
    if (sm) {
      buf_printf(b, "sp_exc_exception((sp_Exception *)_t%d.v.p, sp_exc_msg_given(", t);
      emit_expr(c, argv[0], b); buf_puts(b, ")");
    } else {
      buf_printf(b, "sp_exc_exception_poly((sp_Exception *)_t%d.v.p, _t%d", t, ta);
    }
    buf_puts(b, ")");
    if (hm) buf_printf(b, ", %s)", mh.p);
    buf_printf(b, ", _t%d.cls_id)", t);
    if (hm) exc_msg_release(b, hmk);
    buf_puts(b, "; })");
    free(mh.p);
    return 1;
  }
  if (mk == EXCM_FULL_MESSAGE && argc == 1 && nt_kind(nt, argv[0]) == NK_KeywordHashNode &&
      (g_arm.builtin_arm || !(user_defines_or_reads(c, name) || cls_value_owns_name(c, id, name)))) {
    int tr = ++g_tmp;
    Buf rb = expr_buf(c, recv);
    emit_indent(g_pre, g_indent);
    emit_root_rbval(g_pre, tr, rb.p, "\n");
    free(rb.p);
    int kh = emit_full_message_keywords(c, argv[0]);
    int unwrap = repr_of(c, id).as_ty == TY_STRING;
    Buf call = {0};
    buf_printf(&call, "%ssp_poly_exc_full_message(_t%d, ", unwrap ? "sp_poly_to_s(" : "", tr);
    emit_full_message_tail(c, id, kh, &call);
    if (unwrap) { buf_puts(&call, ")"); emit_exc_text_answer(c, id, call.p, b); }
    else buf_puts(b, call.p);
    free(call.p);
    return 1;
  }
  if (argc == 0 && (exc_poly_acc_known(c, name) || (exc_um_reentered(id) && exc_um_only_acc(name))) &&
      (g_arm.builtin_arm || !(user_defines_or_reads(c, name) || cls_value_owns_name(c, id, name)))) {
    if (is_class_name_name(name)) g_cgp.uses_symbols = 1;
    if (mk == EXCM_MESSAGE && (exc_has_user_msg_override(c) || exc_has_nonstring_msg_override(c))) {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_expr(c, recv, b); buf_puts(b, "; ");
      emit_gc_root_tmp(c, TY_POLY, t, b);
      buf_puts(b, " if (!"); emit_poly_is_exc_test(t, b);
      buf_printf(b, ") (void)sp_poly_exc_acc_m(_t%d, \"message\"); ", t);
      char ep[64]; snprintf(ep, sizeof ep, "_t%d.v.p", t);
      emit_exc_result(c, id, name, ep, b);
      buf_puts(b, "; })");
      return 1;
    }
    if (mk == EXCM_DETAILED_MESSAGE && exc_has_user_msg_override(c)) {
      int t = ++g_tmp;
      Buf text = {0};
      buf_printf(&text, "({ sp_RbVal _t%d = ", t); emit_expr(c, recv, &text); buf_puts(&text, "; ");
      emit_gc_root_tmp(c, TY_POLY, t, &text);
      buf_printf(&text, " sp_Exception *_e%d = ", t); emit_poly_is_exc_test(t, &text);
      buf_printf(&text, " ? (sp_Exception *)_t%d.v.p : NULL; "
                    "_e%d ? sp_exc_detailed_text(_e%d, sp_user_exc_message(_e%d))"
                    " : sp_poly_to_s(sp_poly_exc_acc_m(_t%d, \"%s\")); })",
                 t, t, t, t, t, name);
      emit_exc_text_answer(c, id, text.p, b);
      free(text.p);
      return 1;
    }
    int unwrap_s = repr_of(c, id).as_ty == TY_STRING;
    Buf text = {0};
    if (unwrap_s) buf_puts(&text, "sp_poly_to_s(");
    if (mk == EXCM_FULL_MESSAGE) {
      /* the place the call stands, for an exception never raised */
      buf_puts(&text, "sp_poly_exc_full_message("); emit_expr(c, recv, &text);
      buf_puts(&text, ", "); emit_full_message_tail(c, id, 0, &text);
    } else {
      buf_puts(&text, "sp_poly_exc_acc_m("); emit_expr(c, recv, &text); buf_printf(&text, ", \"%s\")", name);
    }
    if (unwrap_s) { buf_puts(&text, ")"); emit_exc_text_answer(c, id, text.p, b); }
    else buf_puts(b, text.p);
    free(text.p);
    return 1;
  }
  return 0;
}

static int emit_exc_user_method_reenter(Compiler *c, int id, const char *name, int recv,
                                        int argc, const int *argv, Buf *b) {
  int tv = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _t%d = sp_box_nullable_obj((void *)(", tv);
  emit_expr(c, recv, b);
  buf_puts(b, "), SP_BUILTIN_EXCEPTION); ");
  emit_gc_root_tmp(c, TY_POLY, tv, b);
  buf_puts(b, " ");
  if (argc == 1 && is_case_eq(name) && !nt_safe_nav(c->nt, id)) {
    Buf eq = {0};
    buf_printf(&eq, "sp_poly_case_eq_val(_t%d, ", tv);
    emit_boxed(c, argv[0], &eq);
    buf_puts(&eq, ")");
    emit_unbox_text(c, repr_as_ty(c, id), eq.p, b);
    free(eq.p);
    buf_puts(b, "; })");
    return 1;
  }
  int opt = exc_attr_written(c, name, argc) && repr_opt_producer(c, id);
  ViewMark vm = view_bind_typed_temp(c, recv, tv, TY_POLY);
  int sv_skip = exc_um_skip_swap(id);
  int sn = comp_safe_nav(c, id);
  int sv_sn = g_cg.arm.sn_skip;
  TyKind at = repr_as_ty(c, id);
  int so = oint_kind(at) && (sn ? repr_opt_producer(c, id) : opt);
  int sn_tok = -1;
  if (sn) {
    const char *nv = nil_value(at);
    buf_printf(b, "_t%d.tag == SP_TAG_NIL ? %s : ", tv,
               so ? oint_nil(at) : nv ? nv : default_value_from_compiler(c, at));
    g_cg.arm.sn_skip = id;
    sn_tok = view_push_sn_hide(c, id);
  }
  /* (what the call hoists may read the boxed receiver, as its arguments' and its keywords' setup do: it runs after
     that is held, and past the nil test) */
  Buf call = {0}, pre = {0}, *saved = g_pre;
  g_pre = &pre;
  if (so) emit_oint_expr(c, id, at, &call);
  else emit_expr(c, id, &call);
  g_pre = saved;
  if (pre.len) { buf_puts(b, "({ "); buf_puts(b, pre.p); }
  buf_puts(b, call.p ? call.p : "");
  if (pre.len) buf_puts(b, "; })");
  free(call.p); free(pre.p);
  if (sn_tok >= 0) view_pop(c, sn_tok);
  g_cg.arm.sn_skip = sv_sn;
  (void)exc_um_skip_swap(sv_skip);
  view_unwind(vm);
  buf_puts(b, "; })");
  return 1;
}

static void emit_exc_reopen_render_fallback(Compiler *c, int id, ExcMethod mk, int xt,
                                            int has_kw, int kwnode, Buf *b) {
  Buf pre = {0}, text = {0};
  if (mk == EXCM_DETAILED_MESSAGE) {
    const char *mfn = exc_has_user_msg_override(c) ? "sp_user_exc_message" : "sp_exc_message";
    if (!has_kw) {
      buf_printf(&text, "sp_exc_detailed_text(_t%d, %s(_t%d))", xt, mfn, xt);
    } else {
      CgPre sv = cg_pre_enter(&pre, 0);
      int kh = emit_merged_keyword_hash(c, kwnode);
      cg_pre_leave(sv);
      int th = ++g_tmp, tm = ++g_tmp;
      g_cgp.uses_symbols = 1;
      int sym = comp_sym_intern(c, "highlight");
      buf_printf(&pre, "sp_bool _found%d; sp_bool _h%d = sp_exc_highlight_check("
                       "sp_poly_hash_get_pair_val(_t%d, sp_box_sym(%d), &_found%d)); ",
                 th, th, kh, sym, th);
      buf_printf(&pre, "const char *_msg%d = %s(_t%d); ", tm, mfn, xt);
      buf_printf(&text, "(_h%d ? sp_exc_detailed_highlight(_t%d, _msg%d) : sp_exc_detailed_text(_t%d, _msg%d))",
                 th, xt, tm, xt, tm);
    }
  } else {
    int kh = 0;
    if (has_kw) {
      CgPre sv = cg_pre_enter(&pre, 0);
      kh = emit_full_message_keywords(c, kwnode);
      cg_pre_leave(sv);
    }
    buf_printf(&text, "sp_exc_full_message_kw(_t%d, ", xt);
    emit_full_message_tail(c, id, kh, &text);
  }
  if (pre.len) { buf_puts(b, "({ "); buf_puts(b, pre.p); }
  Repr r = repr_of(c, id);
  if (r.kind == RK_BOXED || r.as_ty == TY_STRING)
    emit_exc_text_answer(c, id, text.p, b);
  else {
    Buf bx = {0};
    buf_printf(&bx, "sp_box_str_new(%s)", text.p);
    emit_exc_answer(c, id, bx.p, b);
    free(bx.p);
  }
  if (pre.len) buf_puts(b, "; })");
  free(pre.p);
  free(text.p);
}

static int emit_exc_reopened_arms(Compiler *c, int id, const char *name, ExcMethod mk,
                                  int recv, int argc, TyKind rt, Buf *b) {
  if (!cplan_exc_recv_reopened(c, id, rt, name)) return 0;
  int xn;
  CplanExcArm *xr = cplan_exc_arms(c, id, name, EXC_CALL, -1, &xn);
  if (xn <= 0) { free(xr); return 0; }
  int an = 0; const int *av = nt_call_args(c->nt, id, &an);
  int has_kw = an > 0 && nt_kind(c->nt, av[an - 1]) == NK_KeywordHashNode;
  int pos = has_kw ? an - 1 : an;
  int has_sb = nt_argv_has(c->nt, av, an, NT_ARG_SPLAT | NT_ARG_BLOCK);
  int xstate = exc_state_reader(c, id, name, argc);
  int xrender = !xstate && !has_sb && pos == 0 &&
                (mk == EXCM_DETAILED_MESSAGE || mk == EXCM_FULL_MESSAGE);
  int xt = ++g_tmp;
  buf_printf(b, "({ sp_Exception *_t%d = (sp_Exception *)(", xt);
  emit_expr(c, recv, b);
  buf_puts(b, "); ");
  if (operand_may_allocate(c, recv) || xrender) { emit_gc_root_tmp(c, TY_EXCEPTION, xt, b); buf_puts(b, " "); }
  buf_printf(b, "if (!_t%d) sp_raise_nomethod(sp_nomethod_msg(\"%s\", sp_box_nil())); ", xt, name);
  char xcls[48]; snprintf(xcls, sizeof xcls, "_t%d->cls_name", xt);
  int pk = emit_exc_reopen_pick_head(c, xr, xn, xcls, b);
  char xv[32]; snprintf(xv, sizeof xv, "_t%d", xt);
  if (!xstate && !xrender) {
    char exp[32] = "";
    if (!has_sb &&
        builtin_arity_spec_row("Exception", name, 0, nt_ref(c->nt, id, "block") >= 0, pos, exp, sizeof exp) && exp[0]) {
      buf_printf(b, "if (_xi%d < 0) sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected %s)\"); ",
                 pk, pos, exp);
    } else {
      buf_printf(b, "if (_xi%d < 0) sp_raise_nomethod(sp_nomethod_msg(\"%s\", ", pk, name);
      emit_boxed_text(c, TY_EXCEPTION, xv, b);
      buf_puts(b, ")); ");
    }
  }
  int xpoly = repr_of(c, id).kind == RK_BOXED;
  int xread = !xpoly && !native_handle_wanted(c, id) && !call_lifted_reads_bytes(c, id);
  if (xstate) {
    char rd[64]; snprintf(rd, sizeof rd, "%s(_t%d)", mk == EXCM_BACKTRACE ? "sp_exc_backtrace" : "sp_exc_cause", xt);
    buf_printf(b, "_xi%d < 0 ? ", pk);
    if (!xpoly) buf_puts(b, rd);
    else if (mk == EXCM_BACKTRACE) buf_printf(b, "sp_box_nullable_obj((void *)%s, SP_BUILTIN_STR_ARRAY)", rd);
    else buf_printf(b, "sp_box_nullable_obj((void *)%s, SP_BUILTIN_EXCEPTION)", rd);
    buf_puts(b, " : ");
  } else if (xrender) {
    buf_printf(b, "_xi%d < 0 ? ", pk);
    emit_exc_reopen_render_fallback(c, id, mk, xt, has_kw, has_kw ? av[an - 1] : -1, b);
    buf_puts(b, " : ");
  }
  for (int q = 0; q < xn; q++) {
    int mi = xr[q].mi, pf = is_tap_alias(name) ? -1 : scope_proc_form_of(c, mi);
    if (g_plan_check) ucall_observe(c, id, mi, xr[q].cls, 1);
    if (pf >= 0) mi = pf;
    if (q != xn - 1) buf_printf(b, "_xi%d == %d ? ", pk, q);
    emit_exc_reopen_arm(c, id, mi, xv, NULL, xpoly && c->scopes[mi].ret != TY_POLY,
                        xread && repr_method_ret_is_handle(&c->scopes[mi]), b);
    if (q != xn - 1) buf_puts(b, " : ");
  }
  free(xr);
  buf_puts(b, "; })");
  return 1;
}

static int emit_exc_base_arms(Compiler *c, int id, const char *name, ExcMethod mk,
                              int recv, int argc, const int *argv, Buf *b) {
  if (emit_exception_object_accessor(c, id, recv, name, argc, b)) return 1;
  if (argc == 1 && is_eq_or_eqq_name(name) && emit_native_object_protocol(c, id, b)) return 1;
  if (emit_exc_acc_row(c, id, recv, name, argc, EXC_ACC_BASE, -1, b)) return 1;
  int fval = argc == 1 && is_clone_name(name) && nt_kind(c->nt, argv[0]) == NK_KeywordHashNode ? kwh_lookup(c->nt, argv[0], "freeze") : -1;
  if (fval >= 0) {
    emit_exc_clone_freeze_kw(c, recv, fval, b);
    return 1;
  }
  if (argc == 0) {
    const char *accfn = exc_gated_acc_fn(name);
    if (accfn) { emit_exc_gated_acc(c, recv, name, accfn, b); return 1; }
  }
  switch (mk) {
  case EXCM_EXCEPTION:
    if (argc == 0) { emit_expr(c, recv, b); return 1; }
    if (argc == 1) { emit_exc_exception(c, recv, argv[0], b); return 1; }
    break;
  case EXCM_MESSAGE:
  case EXCM_TO_S: {
    int t = hoist_exc_recv(c, recv);
    char e[48]; snprintf(e, sizeof e, "_t%d", t);
    buf_printf(b, "(_t%d ? ", t);
    emit_exc_result(c, id, name, e, b);
    Repr r = repr_of(c, id);
    TyKind rty = r.as_ty;
    if (r.kind == RK_BOXED) buf_puts(b, " : sp_box_str_new(sp_str_frozen_empty))");
    else if (native_handle_wanted(c, id) || call_lifted_reads_bytes(c, id))
      buf_puts(b, " : sp_strface_h_bytes(sp_str_frozen_empty))");
    else if (rty == TY_STRING) buf_puts(b, " : sp_str_frozen_empty)");
    else buf_printf(b, " : %s)", oint_kind(rty) && repr_opt_producer(c, id)
                                  ? oint_nil(rty) : default_value_from_compiler(c, rty));
    return 1;
  }
  case EXCM_FULL_MESSAGE:
  case EXCM_DETAILED_MESSAGE:
    emit_exc_render_text(c, id, recv, 0, mk == EXCM_FULL_MESSAGE, argc, argv, b);
    return 1;
  case EXCM_INSPECT:
    emit_exc_inspect_call(c, id, recv, b);
    return 1;
  case EXCM_CLASS: {
    int t = hoist_exc_recv(c, recv);
    if (g_cgp.needs_class_machinery)
      buf_printf(b, "(_t%d ? sp_user_exc_class(sp_exc_class_name(_t%d)) : ", t, t);
    else
      buf_printf(b, "(_t%d ? ((sp_Class){(sp_int)-1, sp_exc_class_name(_t%d)}) : ", t, t);
    emit_builtin_class_value(c, "NilClass", b); buf_puts(b, ")");
    return 1;
  }
  case EXCM_EQUAL_P:
    if (argc == 1) {
      TyKind at = repr_as_ty(c, argv[0]);
      if (at == TY_EXCEPTION) {
        Buf rb = expr_buf(c, recv), ab = expr_buf(c, argv[0]);
        buf_printf(b, "((void *)(%s) == (void *)(%s))", rb.p ? rb.p : "0", ab.p ? ab.p : "0");
        free(rb.p); free(ab.p);
      } else if (at == TY_NIL) {
        Buf rb = expr_buf(c, recv);
        buf_printf(b, "((void *)(%s) == NULL)", rb.p ? rb.p : "0");
        free(rb.p);
      } else {
        buf_puts(b, "({ ");
        emit_expr_effect_isolated(c, recv, b);
        emit_expr_effect_isolated(c, argv[0], b);
        buf_puts(b, "0; })");
      }
      return 1;
    }
    break;
  case EXCM_BACKTRACE:
    buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), sp_backtrace_captured())");
    return 1;
  default:
    break;
  }
  if (argc == 1 && is_kind_query(name)) {
    char qbuf[192];
    const char *cn = isa_exc_class_name(c, argv[0], qbuf, sizeof qbuf);
    TyKind kt = repr_as_ty(c, argv[0]);
    if (cn || kt == TY_CLASS || kt == TY_POLY) {
      Buf rb = {0}, kb = {0};
      if (cn) {
        rb = expr_buf(c, recv);
        buf_printf(&kb, "\"%s\"", cn);
      } else {
        buf_printf(&rb, "_t%d", hoist_exc_recv(c, recv));
        buf_puts(&kb, kt == TY_CLASS ? "sp_class_to_s(sp_isa_class_arg(sp_box_class(" : "sp_class_to_s(");
        if (kt == TY_CLASS) emit_expr(c, argv[0], &kb); else emit_isa_class_arg(c, argv[0], &kb);
        buf_puts(&kb, kt == TY_CLASS ? ")))" : ")");
      }
      if (is_instance_of_query(name))
        buf_printf(b, "(strcmp(sp_exc_class_name(%s), %s) == 0)", rb.p ? rb.p : "", kb.p ? kb.p : "");
      else
        buf_printf(b, "sp_exc_is_a(%s, %s)", rb.p ? rb.p : "", kb.p ? kb.p : "");
      free(rb.p); free(kb.p);
      return 1;
    }
  }
  return 0;
}

int emit_call_exception_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  if (recv < 0) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  if (sp_streq(name, EXC_HOOKED_CALL)) {
    const char *rd = nt_str(nt, id, "exc_reader");
    buf_printf(b, "%s%s(%s", rr.exc ? "sp_exc_hooked" : "sp_exc_hooked_val", rd ? "_for" : "",
               rr.exc ? "(sp_Exception *)(" : "");
    if (rr.exc) { emit_expr(c, recv, b); buf_puts(b, ")"); }
    else emit_boxed(c, recv, b);
    if (rd) buf_printf(b, ", \"%s\"", rd);
    buf_puts(b, ")");
    return 1;
  }
  ExcMethod mk = exc_method_kind(name);
  /* (one the class has undefined where the call runs: no method) */
  if (rr.exc && rt != TY_EXCEPTION && !cplan_builtin_call(c, id) && cplan_undef_proved(c, id, ty_object_class(rt), name)) return 0;
  if (is_exception_message(name) && (argc || nt_ref(nt, id, "block") >= 0) &&
      rr.exc && exc_has_user_msg_override(c) && emit_exc_bound_send(c, id, recv, b)) return 1;
  if (mk == EXCM_DETAILED_MESSAGE && emit_exc_detailed_options(c, id, recv, argc, argv, b)) return 1;
  if (rr.exc && rt != TY_EXCEPTION &&
      emit_exc_subclass_arms(c, id, nt, name, mk, recv, argc, argv, rt, b)) return 1;
  if (mk == EXCM_BACKTRACE && argc == 0 && rr.exc &&
      !cplan_has_method(c, id, ty_object_class(rt), name, 0) &&
      !(rt == TY_EXCEPTION && !exc_um_reentered(id) && exc_user_method_name(c, id, name, argc)) &&
      !(cplan_user(c, id).mi >= 0 && cplan_user(c, id).via == UC_REOPEN)) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_Exception *_t%d = (sp_Exception *)(", t); emit_expr(c, recv, b);
    buf_printf(b, "); sp_exc_backtrace(_t%d); })", t);
    return 1;
  }
  if (mk == EXCM_SET_BACKTRACE && argc == 1 && rr.exc &&
      !cplan_has_method(c, id, ty_object_class(rt), name, 0)) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_Exception *_t%d = (sp_Exception *)((void*)(", t); emit_expr(c, recv, b);
    buf_puts(b, ")); "); emit_gc_root_tmp(c, TY_EXCEPTION, t, b);
    buf_printf(b, " sp_Exception_set_backtrace(_t%d, ", t);
    if (repr_of(c, argv[0]).elem == TY_STRING) {
      buf_puts(b, "sp_exc_backtrace_strs("); emit_expr(c, argv[0], b); buf_puts(b, ")");
    } else {
      buf_puts(b, "sp_exc_backtrace_arg("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
    }
    buf_puts(b, "); })");
    return 1;
  }
  if (rt == TY_POLY && emit_exc_poly_arms(c, id, nt, name, mk, recv, argc, argv, b)) return 1;
  if (rt == TY_EXCEPTION && !exc_um_reentered(id) && exc_user_method_name(c, id, name, argc) &&
      emit_exc_user_method_reenter(c, id, name, recv, argc, argv, b)) return 1;
  if (mk != EXCM_MESSAGE && mk != EXCM_TO_S &&
      !(mk == EXCM_INSPECT && argc == 0 && nt_ref(nt, id, "block") < 0) &&
      emit_exc_reopened_arms(c, id, name, mk, recv, argc, rt, b)) return 1;
  if (rt == TY_EXCEPTION && emit_exc_base_arms(c, id, name, mk, recv, argc, argv, b)) return 1;
  return 0;
}

/* raise / fail as an expression */
/* The name `raise K, ...` raises a constant K by: the class it names
   (const_node_match_class_name), so an alias raises the class it holds;
   else the name written */
/* Is `raise K`'s constant one a read can reach before its assignment
   (LocalVar.const_early)? It is no class's name there: the operand is
   evaluated as a value is, and that read raises CRuby's NameError where K
   is not yet assigned. */
static int raise_const_read_early(Compiler *c, int node) {
  NodeKind k = nt_kind(c->nt, node);
  if (!nt_is_const_ref_kind(k)) return 0;
  HolderRef ch;
  if (holder_const_slot(c, node, const_key_at(c, node), &ch)) return ch.lv->const_early;
  /* (a name the program defines nowhere, and no builtin's, `raise Ex, "m"`: the read raises its NameError first) */
  const char *nm = k == NK_ConstantReadNode ? nt_str(c->nt, node, "name") : NULL;
  return nm && const_node_class_index(c, node) < 0 && !holder_const(c, -1, nm, NULL) && !is_builtin_class_name(nm) &&
         !is_exc_name(nm) && !const_node_match_class_name(c, node);
}
static const char *exc_const_class_name(Compiler *c, int node) {
  const char *n = const_node_match_class_name(c, node);
  return n ? n : nt_str(c->nt, node, "name");
}
/* The temp holding the explicit `cause:` of the raise being emitted, 0
   when it has none. The raise's own call takes it (raise_fn); a raise
   inside one of its operands sets its own (emit_call_raise_arms). */
/* The opening of a call to the runtime raise entry fn ("sp_raise_exc"):
   "fn(", or, under a raise with an explicit cause, "fn_cz(_tN, ", which
   stages the cause once the call's arguments ran. */
const char *raise_fn(const char *fn) {
  static char bufs[4][96];
  static int k;
  char *o = bufs[k++ & 3];
  /* a program with a reopened builtin exception initialize (sp_user_exc_reinit)
     raises what it writes by the variants that leave the runtime's hook out */
  if (g_cgp.exc_reinit_hook && (sp_streq(fn, "sp_raise_cls") || sp_streq(fn, "sp_raise"))) fn = sp_streq(fn, "sp_raise") ? "sp_raise_u" : "sp_raise_cls_u";
  if (g_cg.fn.raise_cz) snprintf(o, sizeof bufs[0], "%s_cz(_t%d, ", fn, g_cg.fn.raise_cz);
  else snprintf(o, sizeof bufs[0], "%s(", fn);
  return o;
}
/* ---- The raise point's frame (a release build's backtrace) ----
   CRuby's first backtrace line names the raise point: its file and line,
   and the frame's label, which is the method it is written in (`Object#foo`
   for a top-level def, `Foo#bar`, `Foo.baz` for a singleton method), the
   body of a class or module (`<class:Foo>`), the top level (`<main>`, or
   `<top (required)>` in a required file), each with `block in ` (or `block
   (N levels) in `) before it inside blocks. A release build keeps no frames,
   so the raise point stores its frame as static data (SP_RS) just before it
   raises; a --debug build formats its own native frames instead. */

/* The class or module path that encloses node n lexically (`A::B`), into out */
static void raise_site_owner(Compiler *c, int n, char *out, size_t cap) {
  const NodeTable *nt = c->nt;
  const int *par = codegen_node_parents(c, n);
  char acc[256] = "";
  for (int p = par ? par[n] : -1, hops = 0; p >= 0 && hops < 100000; p = par[p], hops++) {
    NodeKind k = nt_kind(nt, p);
    if (k != NK_ClassNode && k != NK_ModuleNode) continue;
    char nm[192];
    int cp = nt_ref(nt, p, "constant_path");
    nm[0] = 0;
    if (cp >= 0) const_path_written(nt, cp, nm, sizeof nm);
    if (!nm[0]) continue;
    char t[256];
    snprintf(t, sizeof t, "%s%s%s", nm, acc[0] ? "::" : "", acc);
    snprintf(acc, sizeof acc, "%s", t);
  }
  snprintf(out, cap, "%s", acc[0] ? acc : "Object");
}
/* The label of the frame the code at node id runs in, into out */
static void raise_site_label(Compiler *c, int id, char *out, size_t cap) {
  const NodeTable *nt = c->nt;
  const int *par = codegen_node_parents(c, id);
  int blocks = 0, owner = -1;
  for (int p = par ? par[id] : -1, hops = 0; p >= 0 && hops < 100000; p = par[p], hops++) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_scope_owner_kind(k)) { owner = p; break; }
    if (nt_is_block_kind(k)) blocks++;
  }
  char frame[320];
  NodeKind ok = owner >= 0 ? nt_kind(nt, owner) : NK_NONE;
  if (ok == NK_DefNode && nt_str(nt, owner, "bt_frame")) { snprintf(frame, sizeof frame, "%s", nt_str(nt, owner, "bt_frame")); blocks += !blocks; }
  else if (ok == NK_DefNode) {
    const char *mn = nt_str(nt, owner, "bt_name");   /* (the method it is a copy of: desugar_block_to_class_eval) */
    if (!mn) mn = nt_str(nt, owner, "name");
    if (!mn) mn = "";
    int copied = strncmp(mn, "__main ", 7) == 0;   /* (a copy of a top-level def, main's or a class's: tpo_copies) */
    if (copied) mn += 7;
    int rv = nt_ref(nt, owner, "receiver");
    NodeKind rk = rv >= 0 ? nt_kind(nt, rv) : NK_NONE;
    /* a singleton method: `def self.m`, or a def in `class << self` */
    int single = rk == NK_SelfNode;
    int at = owner;
    if (rv < 0 && par) {
      int p = par[owner];
      while (p >= 0 && !nt_is_scope_owner_kind(nt_kind(nt, p))) p = par[p];
      if (p >= 0 && nt_kind(nt, p) == NK_SingletonClassNode) { single = 1; at = p; }
    }
    char own[256];
    raise_site_owner(c, at, own, sizeof own);
    /* a def no class body encloses (in `Struct.new do`, `Class.new do`) is
       the class's its method scope names */
    if (sp_streq(own, "Object") && at == owner) {
      Scope *sc = comp_scope_of(c, id);
      if (sc && sc->class_id >= 0 && sc->class_id < c->nclasses && c->classes[sc->class_id].name)
        snprintf(own, sizeof own, "%s", c->classes[sc->class_id].name);
    }
    if (copied) snprintf(own, sizeof own, "Object"), rk = NK_NONE, rv = -1, single = 0;
    if (rk == NK_ConstantReadNode || rk == NK_ConstantPathNode) {
      /* `def Foo.m`: the class the constant names */
      char nb[256];
      snprintf(frame, sizeof frame, "%s.%s", isa_match_class_name(c, rv, nb, sizeof nb), mn);
    }
    /* a singleton method of an object that is no class or module (`def
       o.m`, and `def self.m` at the top level, main's) is named alone */
    else if ((rv >= 0 && rk != NK_SelfNode) || (single && sp_streq(own, "Object") && at == owner))
      snprintf(frame, sizeof frame, "%s", mn);
    else snprintf(frame, sizeof frame, "%s%s%s", own, single ? "." : "#", mn);
  }
  else if (ok == NK_ClassNode || ok == NK_ModuleNode) {
    char nm[192] = "";
    int cp = nt_ref(nt, owner, "constant_path");
    const char *leaf = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
    snprintf(nm, sizeof nm, "%s", leaf ? leaf : "");
    snprintf(frame, sizeof frame, "<%s:%s>", ok == NK_ClassNode ? "class" : "module", nm);
  }
  else if (ok == NK_SingletonClassNode) snprintf(frame, sizeof frame, "singleton class");
  else snprintf(frame, sizeof frame, "%s", nt_int(nt, id, "node_file", 0) > 0 ? "<top (required)>" : "<main>");
  if (blocks == 1) snprintf(out, cap, "block in %s", frame);
  else if (blocks > 1) snprintf(out, cap, "block (%d levels) in %s", blocks, frame);
  else snprintf(out, cap, "%s", frame);
}
/* The raise point's frame for node id, as `SP_RS(file, line, label)`: label
   is the builtin method's that raises (`Integer#/`), or NULL for the frame the
   code runs in. Answers 0, writing nothing, where none is kept: a --debug
   build (its native frames name the raise), --exceptions=abort's report
   (`Class: message` alone), and a node with no line. */
int emit_raise_site(Compiler *c, int id, const char *label, Buf *b) {
  if (g_debug || g_exc_abort) return 0;
  return emit_source_site(c, id, label, b);
}
/* The frame of node id as `SP_RS(file, line, label)`, in every build: the
   place a call stands, as CRuby's error printer names it for an exception
   that has no backtrace. Answers 0, writing nothing, for a node with no line
   of the program. */
int emit_source_site(Compiler *c, int id, const char *label, Buf *b) {
  if (id < 0) return 0;
  const NodeTable *nt = c->nt;
  int ln = (int)nt_int(nt, id, "node_line", 0);
  if (ln <= 0) return 0;
  /* a builtins/ method's own code is the runtime's, not a line of the program */
  if (nt_int(nt, id, "node_bi", 0) > 0) return 0;
  int fi = (int)nt_int(nt, id, "node_file", 0);
  const char *path = nt_file_path(nt, fi);
  if (!path || !*path) path = nt->source_file;
  if (!path || !*path) return 0;
  /* a required file is named by its full path, as CRuby's loaded feature */
  char full[PATH_MAX];
  if (fi > 0 && path[0] != '/' && realpath(path, full)) path = full;
  char mapped[SP_OUT_PATH_MAX];
  path = codegen_out_path(path, mapped, sizeof mapped);
  char lab[512];
  if (label) snprintf(lab, sizeof lab, "%s", label);
  else raise_site_label(c, id, lab, sizeof lab);
  buf_printf(b, "SP_RS(\"%s\", %d, \"%s\")", c_lit_text(path), ln, c_lit_text(lab));
  return 1;
}
/* The opening of Hash#fetch's KeyError raise for the fetch at node id:
   `sp_raise_key_not_found_at(<its frame>, `, or the frameless one */
void emit_key_not_found_open(Compiler *c, int id, Buf *b) {
  Buf s = {0};
  if (emit_raise_site(c, id, "Hash#fetch", &s)) {
    buf_puts(b, "sp_raise_key_not_found_at(");
    buf_puts(b, s.p);
    buf_puts(b, ", ");
  }
  else buf_puts(b, "sp_raise_key_not_found(");
  free(s.p);
}
/* The frame the Integer method op (`/`, `%`, `div`, `modulo`, `divmod`) at
   node id raises ZeroDivisionError in, as emit_raise_site writes it. Answers
   0, writing nothing, where none is kept, as for a divisor that is a constant
   other than 0, which raises nothing. */
int emit_int_div_site(Compiler *c, int id, const char *op, int divisor, Buf *b) {
  char lab[64];
  snprintf(lab, sizeof lab, "Integer#%s", op);
  return !(divisor >= 0 && int_divisor_nonzero_const(c, divisor)) && emit_raise_site(c, id, lab, b);
}
/* The opening of such a method, whose C helper fn is sp_idiv or sp_imod:
   `sp_idiv_at(<its frame>, `, or plain `fn(` where none is kept */
void emit_int_divmod_open(Compiler *c, int id, const char *op, const char *fn, int divisor, Buf *b) {
  Buf s = {0};
  int q = sp_streq(fn, "sp_idiv"), m = sp_streq(fn, "sp_imod");
  if ((q || m) && emit_int_div_site(c, id, op, divisor, &s)) {
    buf_printf(b, "%s(", q ? "sp_idiv_at" : "sp_imod_at");
    buf_puts(b, s.p);
    buf_puts(b, ", ");
  }
  else buf_printf(b, "%s(", fn);
  free(s.p);
}
int emit_call_raise_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv) {
  int sv = g_cg.fn.raise_cz;
  g_cg.fn.raise_cz = 0;
  int r = emit_kernel_fn(c, id, recv, name, 2, b);
  g_cg.fn.raise_cz = sv;
  return r;
}
static int emit_op_kernel_raise_call(Compiler *c, const BopCtx *x, Buf *b);
/* Kernel#raise and #fail (BOPE_KERNEL_RAISE, stage 2): the raise, after its
   point stores its frame (emit_raise_site). A bare `raise` stores one too:
   the RuntimeError it raises where no exception is being handled has it,
   and one it raises again keeps its own (sp_raise_cls takes no frame for a
   re-raise). */
static int emit_op_kernel_raise_at(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_raise(Compiler *c, const BopCtx *x, Buf *b) {
  /* (the LocalJumpError of a call that needs a block, ast_kernel_raise: its reason, as a yield with none has) */
  if (!nt_int(c->nt, x->id, "raise_noreason", 0)) return emit_op_kernel_raise_at(c, x, b);
  Buf call = {0};
  int r = emit_op_kernel_raise_at(c, x, &call);
  if (r) buf_printf(b, "(sp_exc_stage_key(sp_box_sym(sp_sym_intern(\"noreason\"))), %s)", call.p ? call.p : "");
  free(call.p);
  return r;
}
static int emit_op_kernel_raise_at(Compiler *c, const BopCtx *x, Buf *b) {
  Buf site = {0};
  if (x->recv >= 0 || !emit_raise_site(c, x->id, NULL, &site)) {
    free(site.p);
    return emit_op_kernel_raise_call(c, x, b);
  }
  Buf call = {0};
  int r = emit_op_kernel_raise_call(c, x, &call);
  if (r) {
    buf_puts(b, "(sp_raise_site = ");
    buf_puts(b, site.p);
    buf_puts(b, ", ");
    buf_puts(b, call.p ? call.p : "");
    buf_puts(b, ")");
  }
  free(site.p); free(call.p);
  return r;
}
static int emit_op_kernel_raise_call(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv;
  /* (a method hosted on Object, run on a value of another class: the runtime's error, which names the value) */
  if (nt_str(nt, id, "miss_name")) {
    buf_printf(b, "sp_raise_poly_nomethod(\"%s\", ", c_lit_text(nt_str(nt, id, "miss_name")));
    emit_boxed(c, nt_ref(nt, id, "miss_self"), b);
    buf_puts(b, ")");
    return 1;
  }
  /* `fail` is an exact alias of `Kernel#raise`. */
  if (recv < 0) {
    int args = nt_ref(nt, id, "arguments");
    int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
    /* Resolve a raise target's runtime class name: a ConstantPathNode naming a
       known builtin namespaced exception (Math::DomainError) raises under its
       qualified name, so the same-named rescue arm catches it (#2570). */
    char qexc_buf[160];
    #define RAISE_EXC_NAME(nd, leaf) ({ \
        const char *_ln = (leaf); \
        if (nt_kind(nt, nd) == NK_ConstantPathNode) { \
          int _par = nt_ref(nt, nd, "parent"); \
          const char *_pnm = (_par >= 0 && (nt_kind(nt, _par) == NK_ConstantReadNode || \
                              (nt_kind(nt, _par) == NK_ConstantPathNode && nt_ref(nt, _par, "parent") < 0))) \
                             ? nt_str(nt, _par, "name") : NULL; \
          if (_pnm && _ln) { \
            snprintf(qexc_buf, sizeof qexc_buf, "%s::%s", _pnm, _ln); \
            if (is_exc_name(qexc_buf)) _ln = qexc_buf; \
          } \
        } \
        _ln; })
    /* trailing `cause: exc` kwarg: strip it from the arg list and stage the
       explicit cause the raise machinery consumes for this one raise */
    int cause_node = -1;
    if (ac >= 2 && nt_argv_kwh(nt, av, ac) >= 0) {
      int kn = 0;
      const int *kel = nt_arr(nt, av[ac - 1], "elements", &kn);
      if (kn == 1 && nt_kind(nt, kel[0]) == NK_AssocNode) {
        int kk = nt_ref(nt, kel[0], "key");
        if (kk >= 0 && nt_kind(nt, kk) == NK_SymbolNode &&
            nt_str(nt, kk, "value") && sp_streq(nt_str(nt, kk, "value"), "cause")) {
          cause_node = nt_ref(nt, kel[0], "value");
          ac--;
        }
      }
    }
    if (cause_node >= 0) {
      /* record that cause: was given (so cause: nil suppresses the implicit
         cause), then evaluate it -- a nil literal / value carries as NULL (#2990) */
      int cause_is_nil = nt_kind(nt, cause_node) == NK_NilNode;
      /* The cause must be an exception or nil: one the program can be known
         to hold as anything else is CRuby's TypeError, raised once the first
         argument is known to be raisable (a wrong first argument is the
         first error) and before the exception. Its value is not staged. A
         cause that is a literal, or of a type that has no nil, raises after
         the message operands ran, in place of the exception; one that may
         hold nil at run time (a String or an object read from a container)
         raises only when it is not nil, and before the operands. */
      TyKind ckt = repr_as_ty(c, cause_node);
      NodeKind cty0_k = nt_kind(nt, cause_node);
      int cause_lit = (cty0_k == NK_StringNode || cty0_k == NK_InterpolatedStringNode ||
                               cty0_k == NK_IntegerNode || cty0_k == NK_FloatNode ||
                               cty0_k == NK_SymbolNode || cty0_k == NK_TrueNode ||
                               cty0_k == NK_FalseNode || cty0_k == NK_ArrayNode ||
                               cty0_k == NK_HashNode || cty0_k == NK_RangeNode ||
                               cty0_k == NK_RationalNode || cty0_k == NK_ImaginaryNode);
      /* a Float that may be nil (a parameter some caller leaves out) is not
         known to be never nil: it is judged at run time with the rest */
      int cause_never_nil = cause_lit ||
                            (ckt == TY_FLOAT && !repr_has_opt(c, cause_node)) ||
                            ckt == TY_BOOL || ckt == TY_SYMBOL ||
                            ckt == TY_CLASS || ckt == TY_RANGE;
      int cause_exc = cause_is_nil || (!cause_lit && (ckt == TY_NIL || ckt == TY_POLY || ckt == TY_UNKNOWN ||
                      repr_of(c, cause_node).exc));
      int first_const = ac > 0 && nt_type(nt, av[0]) &&
                        repr_as_ty(c, av[0]) != TY_STRING &&
                        (nt_is_const_ref_kind(nt_kind(nt, av[0]))) &&
                        !raise_const_read_early(c, av[0]) && !cplan_raise_const_value(c, av[0]);
      const char *first_cn = first_const ? exc_const_class_name(c, av[0]) : NULL;
      int first_xc = first_cn ? const_node_match_class_or_named(c, av[0]) : -1;
      TyKind first_ty = ac > 0 && !first_const ? repr_as_ty(c, av[0]) : TY_UNKNOWN;
      /* a class of the program with its own initialize is built before the
         cause is judged, which this path does not do: it keeps the old one.
         A first argument typed as an exception may hold nil at run time
         (`raise $!`), and nil is the first error: it is tested here, after
         the operands ran, and only for a cause that cannot hold nil. */
      int first_exc_val = !first_const && ac > 0 && repr_of(c, av[0]).exc;
      int first_ok = first_const ? (first_xc >= 0 ? (class_is_exc_subclass(c, first_xc) &&
                                                       cplan_hook_target(c, id, first_xc, "initialize", NULL) < 0)
                                                  : (first_cn && is_exc_name(first_cn)))
                   : (ac == 1 && first_ty == TY_STRING) || (first_exc_val && cause_never_nil);
      int cause_bad = !cause_exc && first_ok;
      if (cause_bad && cause_never_nil) {
        /* the operands run once, here, and the TypeError is the whole answer */
        if (first_exc_val) {
          int tf = ++g_tmp;
          buf_printf(b, "({ void *_t%d = (void *)(", tf); emit_expr(c, av[0], b); buf_puts(b, ");");
          if (ac > 1) { buf_puts(b, " (void)("); emit_boxed(c, av[1], b); buf_puts(b, ");"); }
          buf_puts(b, " (void)("); emit_boxed(c, cause_node, b); buf_puts(b, ");");
          buf_printf(b, " if (!_t%d) sp_raise_cls(\"TypeError\", \"exception class/object expected\");", tf);
          buf_puts(b, " sp_raise_cls(\"TypeError\", \"exception object expected\"); })");
          return 1;
        }
        buf_puts(b, "(");
        if (ac > 0 && !first_const) { buf_puts(b, "(void)("); emit_expr_for_effect(c, av[0], b); buf_puts(b, "), "); }
        if (ac > 1) { buf_puts(b, "(void)("); emit_boxed(c, av[1], b); buf_puts(b, "), "); }
        buf_puts(b, "(void)("); emit_boxed(c, cause_node, b); buf_puts(b, "), ");
        buf_puts(b, "sp_raise_cls(\"TypeError\", \"exception object expected\"))");
        return 1;
      }
      /* The cause is held in a rooted temp and staged by the raise's own
         call (sp_raise_cls_cz and its kin, raise_fn) once the operands
         ran: staged here, a raise inside an operand took it as its own
         cause, an operand's rescued raise cleared it, and the TypeError
         raise makes for a wrong operand carried it too. */
      buf_puts(b, "({ ");
      if (cause_bad) {
        int tc = ++g_tmp;
        buf_printf(b, "sp_RbVal _t%d = ", tc); emit_boxed(c, cause_node, b);
        buf_printf(b, "; if (_t%d.tag != SP_TAG_NIL) sp_raise_cls(\"TypeError\", \"exception object expected\"); ", tc);
      }
      else if (!cause_exc) {
        buf_puts(b, "(void)("); emit_boxed(c, cause_node, b); buf_puts(b, "); ");
      }
      int tcz = ++g_tmp;
      buf_printf(b, "void *_t%d = (void *)(", tcz);
      if (cause_is_nil || !cause_exc) buf_puts(b, "0");
      /* a boxed cause is the exception it holds, nil no cause, and
         anything else CRuby's TypeError */
      else if (repr_of(c, cause_node).kind == RK_BOXED) {
        int tc = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = ", tc); emit_expr(c, cause_node, b);
        buf_printf(b, "; if (_t%d.tag != SP_TAG_NIL && _t%d.tag != SP_TAG_OBJ)"
                      " sp_raise_cls(\"TypeError\", \"exception object expected\");"
                      " _t%d.tag == SP_TAG_NIL ? (void *)0 : _t%d.v.p; })", tc, tc, tc, tc);
      }
      else emit_expr(c, cause_node, b);
      buf_printf(b, "); SP_GC_ROOT(_t%d); ", tcz);
      g_cg.fn.raise_cz = tcz;
    }
    if (ac == 0) buf_puts(b, "sp_raise_bare()");
    else if (ac == 1 && nt_type(nt, av[0]) &&
             (nt_is_const_ref_kind(nt_kind(nt, av[0]))) &&
             !raise_const_read_early(c, av[0]) && !cplan_raise_const_value(c, av[0]) &&
             /* A String constant is the message, as a String variable is. */
             repr_as_ty(c, av[0]) != TY_STRING &&
             /* a constant holding an exception INSTANCE (`ERR = RuntimeError.new(..)`;
                `raise ERR`) is a value, not a class name: it takes the object
                path below, or it raised a class called "ERR" */
             !(const_node_class_index(c, av[0]) < 0 &&
               repr_of(c, av[0]).exc)) {
      /* `raise E` with a user-defined E#initialize is `raise E.new`: construct
         the object (filling initialize's defaults) so its custom initialize and
         any `super`/message run. Without a custom initialize the message
         defaults to the class name, so the (cls, "") fast path is correct. */
      const char *cn = exc_const_class_name(c, av[0]);
      int xc = cn ? const_node_match_class_or_named(c, av[0]) : -1;
      /* a reopened builtin exception is still the builtin: raised by name,
         through the reopening's own initialize when it has one */
      if (cn && is_exc_name(cn) && (xc < 0 || class_is_builtin_reopen(c, xc))) {
        int rim = exc_builtin_reopen_initialize(c, id, cn, 0, NULL);
        if (rim >= 0) {
          buf_puts(b, raise_fn("sp_raise_exc"));
          emit_exc_reopen_construct_as(c, cn, rim, -1, -1, -1, b);
          buf_puts(b, ")");
          if (cause_node >= 0) buf_puts(b, "; })");
          return 1;
        }
        xc = -1;
      }
      int ic = (xc >= 0 && class_is_exc_subclass(c, xc)) ? cplan_hook_target(c, id, xc, "initialize", NULL) : -1;
      if (xc >= 0 && ic >= 0 && c->scopes[ic].reachable && (ctor_site_allocates(c, id, xc, ic) || ctor_needs_self_defaults(c, ic, 0))) {
        /* a default reading the instance runs on the allocated object, as
           the same `.new` does (emit_ctor_alloc_init), and a version the
           constructor does not run on it too */
        buf_puts(b, raise_fn("sp_raise_exc")); buf_puts(b, "(sp_Exception *)");
        emit_ctor_alloc_init(c, xc, ic, -1, -1, NULL, b);
        buf_puts(b, ")");
      }
      else if (xc >= 0 && ic >= 0 && c->scopes[ic].reachable) {
        buf_printf(b, "%s(sp_Exception *)sp_%s_new(", raise_fn("sp_raise_exc"), c->classes[xc].c_name);
        emit_args_filled(c, ic, -1, "", b);
        if (ctor_init_takes_block(c, ic)) buf_puts(b, c->scopes[ic].nparams > 0 ? ", NULL" : "NULL");
        buf_puts(b, "))");
      }
      else if ((xc >= 0 && !class_is_exc_subclass(c, xc)) ||
               (xc < 0 && cn && is_builtin_class_name(cn) && !is_exc_name(cn) &&
                !is_exc_name(RAISE_EXC_NAME(av[0], cn)))) {
        /* raising a non-Exception class is CRuby's TypeError (#2771) */
        buf_puts(b, "sp_raise_cls(\"TypeError\", \"exception class/object expected\")");
      }
      else {
        /* a known user class raises under its qualified Ruby name (matching
           the constructor emission and the rescue-arm canonicalization) */
        const char *rn = (xc >= 0) ? class_ruby_name(c, xc) : NULL;
        const char *effn = rn ? rn : (cn ? RAISE_EXC_NAME(av[0], cn) : "");
        /* `raise E` is `raise E.new`: in the SystemCallError family its
           initialize builds the errno text (SystemCallError.new itself
           wants a message and raises ArgumentError) */
        if ((xc >= 0 && class_is_syserr(c, xc)) || (xc < 0 && is_syserr_family_name(effn))) {
          int sri = xc < 0 ? syserr_reinit_initialize(c, id, effn) : -1, srt = 0;
          if (sri >= 0) {
            /* a reopening above SystemCallError runs on the built message */
            buf_puts(b, raise_fn("sp_raise_exc"));
            syserr_reinit_open(&srt, b);
            if (sp_streq(effn, "SystemCallError")) buf_puts(b, "sp_syserr_new_v(0, NULL)");
            else buf_printf(b, "sp_exc_new(\"%s\", sp_syserr_msg_a(\"%s\", 0, NULL))", effn, effn);
            syserr_reinit_close(c, sri, srt, b);
            buf_puts(b, ")");
          }
          else if (sp_streq(effn, "SystemCallError"))
            buf_printf(b, "%ssp_syserr_new_v(0, NULL))", raise_fn("sp_raise_exc"));
          else
            buf_printf(b, "%s\"%s\", sp_syserr_msg_a(\"%s\", 0, NULL))", raise_fn("sp_raise_cls"), effn, effn);
        }
        else buf_printf(b, "%s\"%s\", (&(\"\\xff\")[1]))", raise_fn("sp_raise_cls_u"), effn);   /* (the program's raise: sp_raise_cls_u records no key or receiver on a KeyError or NameError) */
      }
    }
    else if (ac >= 2 && nt_type(nt, av[0]) &&
             repr_as_ty(c, av[0]) != TY_STRING &&
             (nt_is_const_ref_kind(nt_kind(nt, av[0]))) &&
             !raise_const_read_early(c, av[0]) && !cplan_raise_const_value(c, av[0])) {
      /* `raise Cls, arg` on a user exception subclass with an initialize is
         `raise Cls.new(arg)`: construct the object so its ivars are set and
         the message comes from the class's initialize/super, then carry it.
         A bare-string/builtin exception keeps the (cls, msg) fast path. */
      const char *cn = exc_const_class_name(c, av[0]);
      int xc = cn ? const_node_match_class_or_named(c, av[0]) : -1;
      /* a reopened builtin exception is still the builtin: raised by name,
         through the reopening's own initialize when it has one */
      if (cn && is_exc_name(cn) && (xc < 0 || class_is_builtin_reopen(c, xc))) {
        int rim = exc_builtin_reopen_initialize(c, id, cn, 1, &av[1]);
        if (rim >= 0) {
          buf_puts(b, raise_fn("sp_raise_exc"));
          emit_exc_reopen_construct_as(c, cn, rim, -1, av[1], -1, b);
          buf_puts(b, ")");
          if (cause_node >= 0) buf_puts(b, "; })");
          return 1;
        }
        xc = -1;
      }
      int ic = -1;
      if (xc >= 0 && class_is_exc_subclass(c, xc))
        ic = cplan_hook_target(c, id, xc, "initialize", NULL);
      if (xc >= 0 && ic >= 0 && c->scopes[ic].reachable && (ctor_site_allocates(c, id, xc, ic) || ctor_needs_self_defaults(c, ic, 1))) {
        /* a default the message leaves reading the instance runs on the
           allocated object, as for `Cls.new(msg)`, and a version the
           constructor does not run on it too */
        buf_puts(b, raise_fn("sp_raise_exc")); buf_puts(b, "(sp_Exception *)");
        emit_ctor_alloc_init_argv(c, xc, ic, &av[1], 1, args, NULL, b);
        buf_puts(b, ")");
      }
      else if (xc >= 0 && ic >= 0 && c->scopes[ic].reachable) {
        buf_printf(b, "%s(sp_Exception *)sp_%s_new(", raise_fn("sp_raise_exc"), c->classes[xc].c_name);
        /* `raise Cls, msg` is `raise Cls.new(msg)`: the message binds as the
           one argument of that call does (a rest takes it as its element, a
           **kwrest is empty, a default reads an earlier parameter), and an
           initialize taking none refuses it with the wrong count. Each other
           parameter took its default and the message went to the parameter
           the layout named, so `initialize()` answered the message, `(*r)`
           the bare element and a **kwrest nil. */
        emit_args_filled_argv(c, ic, &av[1], 1, args, "", b);
        if (ctor_init_takes_block(c, ic)) buf_puts(b, c->scopes[ic].nparams > 0 ? ", NULL" : "NULL");
        buf_puts(b, "))");
      }
      else if ((xc >= 0 && !class_is_exc_subclass(c, xc)) ||
               (xc < 0 && cn && is_builtin_class_name(cn) && !is_exc_name(cn) &&
                !is_exc_name(RAISE_EXC_NAME(av[0], cn)))) {
        /* raising a non-Exception class is CRuby's TypeError (#2771) */
        buf_puts(b, "((void)(");
        emit_boxed(c, av[1], b);
        buf_puts(b, "), sp_raise_cls(\"TypeError\", \"exception class/object expected\"))");
      }
      else {
        /* a known user class raises under its qualified Ruby name (matching
           the constructor emission and the rescue-arm canonicalization);
           any object can be the message -- non-String coerces via to_s (#2741) */
        const char *rn = (xc >= 0) ? class_ruby_name(c, xc) : NULL;
        const char *effn = rn ? rn : RAISE_EXC_NAME(av[0], cn);
        /* `raise SignalException, "INT"` resolves the signal name so #signo and
           the "SIG<name>" message are carried, matching SignalException.new (#3074) */
        if (effn && sp_streq(effn, "SignalException")) {
          buf_puts(b, raise_fn("sp_raise_exc")); buf_puts(b, "sp_signal_exc_new(");
          emit_boxed(c, av[1], b);
          buf_puts(b, "))");
        }
        /* `raise SystemExit, 3` is SystemExit.new(3): a number is the status */
        else if (xc >= 0 ? class_is_sysexit(c, xc) : (effn && sp_streq(effn, "SystemExit"))) {
          buf_puts(b, raise_fn("sp_raise_exc")); buf_puts(b, "(sp_Exception *)");
          emit_sysexit_new(c, id, xc, 1, &av[1], b);
          buf_puts(b, ")");
        }
        /* `raise Errno::ENOENT, "x"` is Errno::ENOENT.new("x"): the errno
           text, " - x" (SystemCallError.new("x") an unknown error) */
        else if ((xc >= 0 && class_is_syserr(c, xc)) || (xc < 0 && is_syserr_family_name(effn))) {
          int sri = xc < 0 ? syserr_reinit_initialize(c, id, effn) : -1, srt = 0;
          if (sp_streq(effn, "SystemCallError")) {
            buf_puts(b, raise_fn("sp_raise_exc"));
            if (sri >= 0) syserr_reinit_open(&srt, b);
            emit_syserr_call(c, id, "sp_syserr_new_v", "", 1, &av[1], b);
            if (sri >= 0) syserr_reinit_close(c, sri, srt, b);
            buf_puts(b, ")");
          }
          else {
            char lead[192]; snprintf(lead, sizeof lead, "\"%s\", ", effn);
            if (sri >= 0) {
              buf_puts(b, raise_fn("sp_raise_exc"));
              syserr_reinit_open(&srt, b);
              buf_printf(b, "sp_exc_new(\"%s\", ", effn);
              emit_syserr_call(c, id, "sp_syserr_msg_a", lead, 1, &av[1], b);
              buf_puts(b, ")");
              syserr_reinit_close(c, sri, srt, b);
            }
            else {
              buf_printf(b, "%s\"%s\", ", raise_fn("sp_raise_cls"), effn);
              emit_syserr_call(c, id, "sp_syserr_msg_a", lead, 1, &av[1], b);
            }
            buf_puts(b, ")");
          }
        }
        else {
          /* an explicitly given message is kept even when empty, unlike the
             class-only form, which falls back to the class name (#3711) */
          if (repr_as_ty(c, av[1]) == TY_STRING && exc_msg_holds(c, av[1])) {
            buf_printf(b, "%s\"%s\", ", raise_fn("sp_raise_cls_handle"), effn);
            emit_str_form_handle(c, av[1], b);
            buf_puts(b, ")");
          }
          else if (repr_as_ty(c, av[1]) == TY_STRING) {
            buf_printf(b, "%s\"%s\", sp_exc_msg_given(", raise_fn("sp_raise_cls_u"), effn);
            emit_expr(c, av[1], b);
            buf_puts(b, "))");
          }
          else {
            /* nil is not a message, so the class name answers (#3812) */
            int rt2 = ++g_tmp;
            buf_printf(b, "({ sp_RbVal _t%d = ", rt2); emit_boxed(c, av[1], b);
            buf_printf(b, "; %s\"%s\", _t%d.tag == SP_TAG_NIL ? (&(\"\\xff\")[1])"
                          " : sp_exc_msg_of(_t%d)); })", raise_fn("sp_raise_cls_u"), effn, rt2, rt2);
          }
        }
      }
    }
    else {
      Repr ar = repr_of(c, ac > 0 ? av[0] : -1);
      TyKind at = ar.as_ty;
      if (ac == 1 && emit_raise_nomethod_new(c, av[0], b)) { }
      else if (ac >= 2 && (at == TY_POLY || at == TY_CLASS))
        emit_raise_class_value(c, id, av[0], av[1], b);
      else if (ac >= 2 && ar.exc) {
        /* `raise e, msg` with an exception object in a variable: the message
           was dropped and the class name answered */
        int rk = ++g_tmp, rm = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = ", rk); emit_boxed(c, av[0], b);
        /* (the exception is held by nothing else once the expression that made it
           ends, and building the message's box and the raised copy allocate) */
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", rk, rm); emit_boxed(c, av[1], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); %s_t%d, _t%d); })",
                   rm, raise_fn("sp_raise_poly_msg_h"), rk, rm);
      }
      else if (at == TY_EXCEPTION)
        { buf_puts(b, raise_fn("sp_raise_exc")); buf_puts(b, "(sp_Exception *)("); emit_expr(c, av[0], b); buf_puts(b, "))"); }
      else if (ar.exc)
        /* an exception-subclass INSTANCE in a variable raises as itself */
        { buf_puts(b, raise_fn("sp_raise_exc")); buf_puts(b, "(sp_Exception *)("); emit_expr(c, av[0], b); buf_puts(b, "))"); }
      else if (ty_is_object(at) && !(ac == 1 && comp_ary_is_str(c, ty_object_class(at)))) {
        /* CRuby: raising a non-exception object is TypeError, not a
           pointer smuggled into the message slot (which emitted a C
           warning and raised garbage). Evaluate the operand for effect. */
        buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b);
        buf_printf(b, "), sp_raise_cls(\"TypeError\", \"%s\"))", raise_operand_bad_msg(nt, av[0]));
      }
      else if (at == TY_STRING && ac >= 2 && raise_plain_arg(nt, av[1])) {
        /* a String and then anything is not an exception class and message:
           both operands run, then CRuby's TypeError. A splat or keywords may
           be empty, so they keep the path below */
        buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b);
        buf_puts(b, "), (void)("); emit_boxed(c, av[1], b);
        buf_puts(b, "), sp_raise_cls(\"TypeError\", \"exception class/object expected\"))");
      }
      else if (at == TY_STRING || (ac == 1 && ty_is_object(at) && comp_ary_is_str(c, ty_object_class(at)))) {
        /* `raise "msg"` raises RuntimeError with the message, holding a
           shared String's handle (exc_msg_handle) */
        /* `raise "msg"` is `raise RuntimeError, "msg"`: a RuntimeError
           reopening's own initialize runs on it, as that form's does
           (emit_exc_reopen_construct_as). Raised by name, it skipped the
           initialize, so its ivars and side effects were missing. */
        int rim = exc_builtin_reopen_initialize(c, id, "RuntimeError", 1, &av[0]);
        if (rim >= 0) {
          buf_puts(b, raise_fn("sp_raise_exc"));
          emit_exc_reopen_construct_as(c, "RuntimeError", rim, -1, av[0], -1, b);
          buf_puts(b, ")");
        }
        else if (exc_msg_holds(c, av[0])) {
          buf_printf(b, "%s\"RuntimeError\", ", raise_fn("sp_raise_cls_handle"));
          emit_str_form_handle(c, av[0], b);
          buf_puts(b, ")");
        }
        else {
          buf_puts(b, raise_fn("sp_raise")); buf_puts(b, "sp_exc_msg_given(");
          if (at == TY_STRING) emit_expr(c, av[0], b); else emit_str_expr(c, av[0], b);
          buf_puts(b, "))");
        }
      }
      else if (at == TY_POLY || at == TY_CLASS) {
        /* the runtime value may be a string, an exception object, an exception
           CLASS reached through a variable, or a non-exception (TypeError) --
           dispatch on the tag. Only the base Exception (SP_BUILTIN_EXCEPTION)
           is handled by the runtime; user exception subclasses are re-raised
           by the codegen when their static type is known (see the
           ty_is_object branch above). Reading parent_cls_name on an
           arbitrary poly-tagged object is a wrong-offset read (segfault). */
        emit_raise_class_value(c, id, av[0], -1, b);
      }
      else {
        /* Integer/nil/Array/Symbol/Float/...: valid Ruby, TypeError at
           runtime. The old path smuggled the value into the const char*
           message slot -- a C type error for scalars, garbage for the rest. */
        buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b);
        buf_printf(b, "), sp_raise_cls(\"TypeError\", \"%s\"))", raise_operand_bad_msg(nt, av[0]));
      }
    }
    if (cause_node >= 0) buf_puts(b, "; })");
    #undef RAISE_EXC_NAME
    return 1;
  }
  return 0;
}

/* an exception built with message `arg` that reads a
   variable whose slot holds the shared handle (strbuf_var_handle) holds
   that handle as its message (sp_Exception.msg_h, through
   sp_exc_attach_msg around its construction), so #message answers the
   String itself, as CRuby's does. 1 with the handle's text appended to b. */
int exc_msg_handle(Compiler *c, int arg, Buf *b) {
  return arg >= 0 && strbuf_var_handle(c, arg, b);
}
/* A String message uses its object. Keep the value rooted until the
   constructor records it, and bind its bytes only where they are read. */
int exc_msg_holds(Compiler *c, int arg) {
  if (arg < 0) return 0;
  Repr r = repr_of(c, arg);
  return r.as_ty == TY_STRING || repr_is_strbuf(r);
}
int exc_msg_hold(Compiler *c, int arg, Buf *b, Buf *mh, int *mark) {
  *mark = -1;
  if (exc_msg_handle(c, arg, mh)) return 1;
  if (!exc_msg_holds(c, arg)) return 0;
  int t = ++g_tmp;
  buf_printf(b, "({ sp_String *_t%d = ", t);
  emit_str_form_handle(c, arg, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); ", t);
  *mark = view_substitute_str_read(arg, t);
  buf_printf(mh, "_t%d", t);
  return 1;
}
void exc_msg_release(Buf *b, int mark) {
  if (mark < 0) return;
  view_unbind(mark);
  buf_puts(b, "; })");
}

/* The call arguments of a NoMethodError.new that a dispatcher's no-method
   arm builds, when every one is a variable of the dispatcher's own (held by
   its frame, so nothing allocates ahead of the error): n locals, or `*r,
   **k` of two. 1 with *rest and *kw the two locals (-1 for n locals, whose
   nodes are el[0..*n)); 0 for any other array. */
static int nomethod_var_args(const NodeTable *nt, int arr, const int **el, int *n, int *rest, int *kw) {
  if (nt_kind(nt, arr) != NK_ArrayNode) return 0;
  *el = nt_arr(nt, arr, "elements", n);
  *rest = *kw = -1;
  if (*n == 2 && nt_kind(nt, (*el)[0]) == NK_SplatNode && nt_kind(nt, (*el)[1]) == NK_KeywordHashNode) {
    int sp = nt_ref(nt, (*el)[0], "expression"), kn = 0;
    const int *ke = nt_arr(nt, (*el)[1], "elements", &kn);
    if (sp < 0 || nt_kind(nt, sp) != NK_LocalVariableReadNode || kn != 1 || nt_kind(nt, ke[0]) != NK_AssocSplatNode) return 0;
    int kv = nt_ref(nt, ke[0], "value");
    if (kv < 0 || nt_kind(nt, kv) != NK_LocalVariableReadNode) return 0;
    *rest = sp; *kw = kv;
    return 1;
  }
  for (int e = 0; e < *n; e++) if (nt_kind(nt, (*el)[e]) != NK_LocalVariableReadNode) return 0;
  return 1;
}

/* The raise a dispatcher's no-method arm makes (disp_raise_with marks its
   `NoMethodError.new(msg, :name, [<args>], receiver: self)` disp_nomethod):
   built and raised out of line (sp_raise_nomethod_call), so the call that
   does not raise holds no root, array or exception temp for it. The
   operands are the dispatcher's own variables and self, and its message;
   they are C arguments, so none may allocate (a Range, which a box copies;
   a String whose byte view needs a new handle) or the callee would find
   an earlier one collected; any other raise, and a dispatcher with such an
   operand, builds the error where it stands (emit_exc_new_kw). The
   constant is the builtin's whether or not the program reopens it: the
   error is not built by a program's initialize. 1 when emitted. */
/* The operands of a marked raise that is built out of line: 1 when it is
   (the conditions above), with the receiver node in *self and the arguments
   as nomethod_var_args leaves them. One answer for the emitter and for
   the scans that count the values a program has (a raise lowered out of
   line makes none of its array and keyword hash). */
static int nomethod_out_of_line(Compiler *c, int call, int *self, const int **el, int *n, int *rest, int *kw) {
  const NodeTable *nt = c->nt;
  if (call < 0 || !nt_int(nt, call, "disp_nomethod", 0)) return 0;
  int argc = 0;
  const int *argv = call_args(nt, call, &argc);
  if (argc >= 1 && nt_pass_flag(nt, argv[0], NT_PF_DISP_RECV_DESC)) return 0;
  int kn = 0;
  const int *ke = nt_arr(nt, argv[3], "elements", &kn);
  *self = nt_ref(nt, ke[0], "value");
  if (!nomethod_var_args(nt, argv[2], el, n, rest, kw) || boxed_arg_wants_root(c, *self)) return 0;
  for (int e = 0; e < *n; e++) if (boxed_arg_wants_root(c, (*el)[e])) return 0;
  return !(*rest >= 0 && (boxed_arg_wants_root(c, *rest) || boxed_arg_wants_root(c, *kw)));
}
int disp_nomethod_out_of_line(Compiler *c, int call) {
  const int *el; int self, n, rest, kw;
  return nomethod_out_of_line(c, call, &self, &el, &n, &rest, &kw);
}
int emit_raise_nomethod_new(Compiler *c, int call, Buf *b) {
  const NodeTable *nt = c->nt;
  const int *el = NULL;
  int self, n = 0, rest = -1, kw = -1, argc = 0;
  if (!nomethod_out_of_line(c, call, &self, &el, &n, &rest, &kw)) return 0;
  const int *argv = call_args(nt, call, &argc);
  buf_puts(b, raise_fn(rest >= 0 ? "sp_raise_nomethod_call_rest" : "sp_raise_nomethod_call"));
  emit_exc_msg_arg(c, argv[0], b); buf_puts(b, ", ");
  emit_boxed(c, argv[1], b); buf_puts(b, ", ");
  emit_boxed(c, self, b);
  if (rest >= 0) {
    buf_puts(b, ", "); emit_boxed(c, rest, b);
    buf_puts(b, ", "); emit_boxed(c, kw, b);
  }
  else {
    buf_printf(b, ", %d", n);
    for (int e = 0; e < n; e++) { buf_puts(b, ", "); emit_boxed(c, el[e], b); }
  }
  buf_puts(b, ")");
  return 1;
}

/* Literal exception keywords (#2753, #2754). Evaluate the arguments in
   source order and hold them across sp_exc_new. Allocating a keyword after
   the exception could promote it before its fresh key or receiver was
   stored. Only non-allocating field stores follow construction. */
int emit_exc_new_kw(Compiler *c, const char *cn, int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  int kw = nt_argv_kwh(nt, argv, argc);
  if (kw < 0) return 0;
  int pattern = sp_streq(cn, "NoMatchingPatternKeyError");
  int n = 0, key = -1, recv = -1;
  const int *pairs = nt_arr(nt, kw, "elements", &n);
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, pairs[i]) != NK_AssocNode) return 0;
    int k = nt_ref(nt, pairs[i], "key");
    if (k < 0 || nt_kind(nt, k) != NK_SymbolNode) return 0;
    const char *name = nt_str(nt, k, "value");
    if (name && sp_streq(name, "key")) key = i;
    else if (name && sp_streq(name, pattern ? "matchee" : "receiver")) recv = i;
    else return 0;
  }
  if (key < 0 && recv < 0) return 0;
  /* NameError carries the name. NoMethodError keeps #args in xkey and
     takes #private_call? as the fourth positional argument. */
  int named = key < 0 && is_name_error_class(cn);
  int nomethod = named && is_no_method_error_class(cn);
  int recv_desc = named && argc >= 2 && nt_pass_flag(nt, argv[0], NT_PF_DISP_RECV_DESC);
  int te = ++g_tmp, tm = argc >= 2 ? ++g_tmp : -1;
  int tn = -1, ta = -1, tp = -1, tr = -1;
  buf_puts(b, "({ ");
  if (tm >= 0 && !recv_desc) {
    buf_printf(b, "const char *_t%d = ", tm);
    emit_exc_msg_arg(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT_STR(_t%d); ", tm);
  }
  if (named && argc >= 3)
    tn = hold_operand(c, argv[1], TY_POLY, 1, ++g_tmp, boxed_arg_wants_root(c, argv[1]), " ", b);
  if (nomethod && argc >= 4)
    ta = hold_operand(c, argv[2], TY_POLY, 1, ++g_tmp, 1, " ", b);
  if (nomethod && argc >= 5) {
    tp = ++g_tmp;
    buf_printf(b, "int _t%d = ", tp);
    emit_cond(c, argv[3], b);
    buf_puts(b, "; ");
  }
  for (int i = 0; i < n; i++) {
    int v = nt_ref(nt, pairs[i], "value");
    int t = hold_operand(c, v, TY_POLY, 1, ++g_tmp, recv_desc || boxed_arg_wants_root(c, v), " ", b);
    if (i == key) ta = t;
    if (i == recv) tr = t;
  }
  if (tm >= 0 && recv_desc) {
    int td = ++g_tmp;
    buf_printf(b, "const char *_t%d = sp_nomethod_recv_desc(_t%d); SP_GC_ROOT_STR(_t%d); const char *_t%d = sp_sprintf(\"%%s%%s\", ", td, tr, td, tm);
    emit_exc_msg_arg(c, argv[0], b);
    buf_printf(b, ", _t%d); SP_GC_ROOT_STR(_t%d); ", td, tm);
  }
  buf_printf(b, "sp_Exception *_t%d = sp_exc_new(\"%s\", ", te, cn);
  if (tm >= 0) buf_printf(b, "_t%d", tm);
  else emit_exc_msg_arg(c, -1, b);
  buf_puts(b, ");");
  if (tn >= 0) buf_printf(b, " _t%d->xname = _t%d;", te, tn);
  if (ta >= 0) buf_printf(b, " _t%d->xkey = _t%d;", te, ta);
  else if (sp_streq(cn, "KeyError") || pattern) buf_printf(b, " _t%d->has_key = 0;", te);
  if (tp >= 0) buf_printf(b, " _t%d->priv_call = _t%d;", te, tp);
  if (tr >= 0) buf_printf(b, " _t%d->xrecv = _t%d; _t%d->has_recv = 1;", te, tr, te);
  else buf_printf(b, " _t%d->has_recv = 0;", te);
  buf_printf(b, " _t%d; })", te);
  return 1;
}
