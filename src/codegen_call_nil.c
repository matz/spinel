/* codegen_call_nil.c -- a call on a receiver that may be nil: the ivar
   guard of the release build's policy (ivar_nil_recv_guard), a builtin
   call's nil target (cplan_nil, #7444: emit_nil_target_*), and nil's own
   answer (CN_ANSWER: emit_nil_answer_call, emit_nil_program_call).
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

/* A user method called on an object-typed parameter some caller passes nil
   (obj_nilable): nil has no such method, so the call raises NoMethodError
   where the typed emission would run the method with a NULL self -- and
   answer, when the method reads no ivar (#5088). The names nil answers
   itself keep their own emission. 0 when the call needs no guard. */
static int nil_answers_call(const char *nm) {
  static const char *const nil_answers[] = {
    "nil?", "to_s", "to_a", "to_h", "to_i", "to_f", "inspect", "==", "!=", "!",
    "===", "=~", "&", "|", "^", "class", "is_a?", "kind_of?", "instance_of?",
    "respond_to?", "frozen?", "freeze", "object_id", "equal?", "eql?", "hash",
    "dup", "clone", "itself", "send", "public_send", "__send__", "tap", "then",
    "instance_variables", "method", "methods", "display", "singleton_class", NULL };
  for (int i = 0; nil_answers[i]; i++) if (sp_streq(nm, nil_answers[i])) return 1;
  return 0;
}

/* Whether ivar `ivn` is only ever filled by memoization: the program writes
   it with `@x ||= v` and in no other way, so it is nil until the first
   memoizing read. One walk of the node table answers every name. */
static int ivar_only_memo_written(Compiler *c, const char *ivn) {
  static ANameHash memo, other;
  static const NodeTable *built_nt = NULL;
  static int built_for = -1, any_ivset = 0;
  static unsigned built_base_ver = 0;
  const NodeTable *nt = c->nt;
  unsigned cur_base = nt->version - nt->str_swap_ver;
  int start = 0;
  if (built_nt == nt && built_for >= 0 && nt->count >= built_for && built_base_ver == cur_base) {
    start = built_for;
  }
  else {
    anh_free(&memo); memset(&memo, 0, sizeof memo);
    anh_free(&other); memset(&other, 0, sizeof other);
    any_ivset = 0;
    built_nt = nt;
    built_base_ver = cur_base;
    start = 0;
  }
  if (start < nt->count) {
    for (int id = start; id < nt->count; id++) {
      NodeKind k = nt_kind(nt, id);
      if (k == NK_CallNode) {
        const char *cn = nt_str(nt, id, "name");
        if (cn && sp_streq(cn, "instance_variable_set")) any_ivset = 1;
        continue;
      }
      if (k == NK_InstanceVariableOrWriteNode) {
        const char *n = nt_str(nt, id, "name");
        if (n && !anh_has(&memo, n)) anh_add(&memo, n);
      }
      else if (k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableOperatorWriteNode ||
               k == NK_InstanceVariableAndWriteNode || k == NK_InstanceVariableTargetNode) {
        const char *n = nt_str(nt, id, "name");
        if (n && !anh_has(&other, n)) anh_add(&other, n);
      }
    }
    built_for = nt->count;
  }
  if (any_ivset) return 0;
  for (int i = 0; i < nt->nstr_swaps; i++) {
    const NtStrSwap *s = &nt->str_swaps[i];
    if (nt_kind(nt, s->id) == NK_CallNode && sp_streq(s->key, "name") &&
        s->new_val && sp_streq(s->new_val, "instance_variable_set"))
      return 0;
  }
  if (anh_has(&other, ivn)) return 0;
  return anh_has(&memo, ivn);
}

/* May a write of the program leave ivar ivn of class cid nil (a write in
   its class, a superclass or a subclass, or an instance_variable_set,
   whose receiver may be any object): a plain write of nil or of a value that may be nil by its nil fact
   (a parameter a caller passes nil, a boxed value), an &&= or ||= of one,
   a multiple assignment's target, an attribute writer, or an
   instance_variable_set naming ivn or computing its name? A slot every
   write of which stores a handle (`@q = Queue.new`) is never nil. Asked
   per name, once for each version of the tree. */
static int ivar_value_may_nil(Compiler *c, int v) {
  return v < 0 || nt_kind(c->nt, v) == NK_NilNode || nil_fact_why(c, v) != NFW_NONE ||
         repr_of(c, v).kind == RK_BOXED;
}
/* Are classes a and b one hierarchy: one of them, or one below the other? */
static int ivar_same_hierarchy(Compiler *c, int a, int b) {
  if (a == b) return 1;
  if (a < 0 || b < 0) return 0;
  int n; const int *d = comp_descendants(c, a, &n);
  for (int i = 0; i < n; i++) if (d[i] == b) return 1;
  d = comp_descendants(c, b, &n);
  for (int i = 0; i < n; i++) if (d[i] == a) return 1;
  return 0;
}
static int ivar_any_write_may_nil_scan(Compiler *c, int cid, const char *ivn) {
  const NodeTable *nt = c->nt;
  static const NodeKind wk[] = { NK_InstanceVariableWriteNode, NK_InstanceVariableAndWriteNode,
                                 NK_InstanceVariableOrWriteNode, NK_InstanceVariableTargetNode };
  for (int i = 0; i < 4; i++)
    for (int w = comp_kind_first(c, wk[i]); w >= 0; w = comp_kind_next(c, w)) {
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, ivn)) continue;
      /* (a write in another class's hierarchy is another slot) */
      Scope *ws = comp_scope_of(c, w);
      if (!ws || !ivar_same_hierarchy(c, ws->class_id, cid)) continue;
      if (wk[i] == NK_InstanceVariableTargetNode || ivar_value_may_nil(c, nt_ref(nt, w, "value"))) return 1;
    }
  for (int k = 0; k < c->nclasses; k++)
    if (ivar_same_hierarchy(c, k, cid) && call_attr_target(c, -1, k, ivn + 1, CT_WRITER, NULL)) return 1;
  for (int id = comp_kind_first(c, NK_CallNode); id >= 0; id = comp_kind_next(c, id)) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "instance_variable_set")) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an < 1) continue;
    NodeKind ak = nt_kind(nt, av[0]);
    const char *lit = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") :
                      ak == NK_StringNode ? nt_str(nt, av[0], "unescaped") : NULL;
    if (!lit || sp_streq(lit, ivn)) return 1;
  }
  return 0;
}
static struct { const NodeTable *nt; unsigned version; int count; int n; const char *name[64]; int cid[64]; char ans[64]; } ivar_wmn_memo;
int ivar_any_write_may_nil(Compiler *c, int cid, const char *ivn) {
  const NodeTable *nt = c->nt;
  if (ivar_wmn_memo.nt != nt || ivar_wmn_memo.version != nt->version || ivar_wmn_memo.count != nt->count) {
    ivar_wmn_memo.nt = nt; ivar_wmn_memo.version = nt->version; ivar_wmn_memo.count = nt->count; ivar_wmn_memo.n = 0;
  }
  for (int i = 0; i < ivar_wmn_memo.n; i++)
    if (ivar_wmn_memo.cid[i] == cid && sp_streq(ivar_wmn_memo.name[i], ivn)) return ivar_wmn_memo.ans[i];
  int r = ivar_any_write_may_nil_scan(c, cid, ivn);
  if (ivar_wmn_memo.n < 64) {
    ivar_wmn_memo.name[ivar_wmn_memo.n] = ivn; ivar_wmn_memo.cid[ivar_wmn_memo.n] = cid;
    ivar_wmn_memo.ans[ivar_wmn_memo.n++] = (char)r;
  }
  return r;
}
/* Is call id the right side of `@x.nil? || @x.m` or `@x && @x.m` on its
   own receiver ivar: tested just before, with no call between? */
static int ivar_call_just_tested(Compiler *c, int id, const char *ivn) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int p = par && id < nt->count ? par[id] : -1;
  /* (up the chain the call is the receiver of, `@f.resume == :done`: nothing
     runs between the test and the call) */
  while (p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id) { id = p; p = par[p]; }
  if (p < 0) return 0;
  NodeKind pk = nt_kind(nt, p);
  if ((pk != NK_OrNode && pk != NK_AndNode) || nt_ref(nt, p, "right") != id) return 0;
  int l = nt_paren_single(nt, nt_ref(nt, p, "left"));
  if (pk == NK_AndNode)
    return nt_kind(nt, l) == NK_InstanceVariableReadNode && sp_streq(nt_str(nt, l, "name"), ivn);
  if (nt_kind(nt, l) != NK_CallNode || !nt_name_is(nt, l, SYM_NIL_P)) return 0;
  int lr = nt_ref(nt, l, "receiver");
  return lr >= 0 && nt_kind(nt, lr) == NK_InstanceVariableReadNode && sp_streq(nt_str(nt, lr, "name"), ivn);
}

/* A call on an Array, Hash or String ivar that the program only ever fills by
   memoization (`def c = (@c ||= {})`): the slot is nil (NULL) until the
   memoizing read runs, and the typed emission stores through or reads the
   NULL pointer -- `@c[k] = v` ahead of the first `c` crashed where CRuby
   raises NoMethodError -- and one a write of the program's own leaves nil.
   An ivar only other writes fill is left unguarded in a release build: the
   test would sit in front of every hot call through it. A debug build
   guards them all. 0 when the call needs no guard. */
int ivar_nil_recv_guard(Compiler *c, int id, int *recv_out) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_InstanceVariableReadNode) return 0;
  if (nt_safe_nav(nt, id)) return 0;
  /* (one the plan tests, once its arguments have run: an Array no
     initialize sets first, or a String there a mutator changes,
     cplan_nil, which reads as tested inside) */
  if (cplan_nil(c, id) == CN_RAISE || view_nil_tested(c, recv)) return 0;
  return ivar_nil_guard_policy(c, id, recv_out);
}
/* The release build's policy for ivar call id, whoever tests it */
static int ivar_nil_guard_policy_of(Compiler *c, int id, int recv, int *recv_out);
int ivar_nil_guard_policy(Compiler *c, int id, int *recv_out) {
  return ivar_nil_guard_policy_of(c, id, nt_ref(c->nt, id, "receiver"), recv_out);
}
/* (recv: the ivar read the call's receiver ends in, the receiver itself or the
   last statement of a parenthesized one, `(f; @c)[k] = v`) */
static int ivar_nil_guard_policy_of(Compiler *c, int id, int recv, int *recv_out) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) != NK_InstanceVariableReadNode || nt_safe_nav(nt, id)) return 0;
  const char *nm = nt_str(nt, id, "name");
  /* (a method nil answers itself, CRuby's nil.public_methods: `__id__`
     and `equal?` on a nil slot are nil's) */
  if (!nm || nil_answers_call(nm) || is_nil_method(nm)) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  if (ty_is_object(rt)) {
    /* a user object slot: only a method of its class, as for a param */
    if (rr.kind == RK_VOBJ) return 0;
    int ocid = ty_object_class(rt);
    /* (an attribute writer, `@o.v = x`, is found by its base name: the
       store through a nil slot faulted in a debug build too) */
    char local[256];
    char *wb = setter_base_of(nm, local, sizeof local);
    int ans = call_answers(c, id, ocid, nm, 0, NULL) ||
              (wb && call_attr_target(c, id, ocid, wb, CT_ATTR | CT_WRITER, NULL));
    if (wb && wb != local) free(wb);
    if (!ans) return 0;
  }
  /* (and a Queue, a Mutex, a ConditionVariable, a Thread, a Fiber or a
     Random, whose runtime calls read the handle untested: `@q = nil` ahead
     of `@q = Queue.new` crashed on `@q.size` where CRuby raises
     NoMethodError; and an IO, whose nil read as a closed stream) */
  else if (!ty_is_array(rt) && !ty_is_hash(rt) && rt != TY_STRING && rt != TY_IO && !cplan_nil_thread_kind(rt)) return 0;
  /* a method the program adds to NilClass answers for the nil slot */
  int ncid = comp_core_class(c, CORE_NILCLASS);
  if (ncid >= 0 && cplan_has_method(c, id, ncid, nm, 0)) return 0;
  Scope *s = comp_scope_of(c, recv);
  int cid = s ? s->class_id : -1;
  const char *ivn = nt_str(nt, recv, "name");
  /* A debug build (-g, --debug) guards every such slot, whatever fills it
     (#5960): a `reset` or `setup` method that has not run yet leaves it
     NULL too, and the release build cannot afford the test in front of
     every hot call through one (optcarrot lost 10-20%), so it keeps the
     memoized slots alone. */
  if (cid < 0 || !ivn) return 0;
  /* ...and the slots a write of the program's own leaves nil (the nil fact
     of the read, as a local's call is tested, #9347): the call on one of
     those is CRuby's NoMethodError, where it answered a default or crashed.
     optcarrot gains 17 tests, each a compare after a load it makes anyway */
  /* (a handle kind's slot that a write of the program may leave nil is
     tested, ivar_any_write_may_nil: its call is a runtime one that reads
     the handle, beside which the test costs nothing. One whose every write
     stores a handle keeps the policy above, and so does a call just after
     its slot's own nil test, `@f.nil? || @f.resume`) */
  int handle_nil = (rt == TY_IO || cplan_nil_thread_kind(rt)) && cid >= 0 && ivn &&
                   ivar_any_write_may_nil(c, cid, ivn) && !ivar_call_just_tested(c, id, ivn);
  if (!g_debug && !handle_nil && !(rr.may_nil && cplan_nil_written(nil_fact_why(c, recv)))) {
    if (!ivar_only_memo_written(c, ivn)) return 0;
    /* an attribute writer fills it from outside */
    if (call_attr_target(c, -1, cid, ivn + 1, CT_WRITER, NULL)) return 0;
  }
  *recv_out = recv;
  return 1;
}

/* What a nil receiver of call `id` raises: NoMethodError naming the method,
   or for the to_ary that converts an Array operator's operand
   (desugar_array_op_to_ary marks it) CRuby's TypeError for the operand. */
void nil_recv_raise_text(Compiler *c, int id, char *out, size_t n) {
  if (nt_str(c->nt, id, "ary_conv")) {
    snprintf(out, n, "sp_raise_cls(\"TypeError\", \"no implicit conversion of nil into Array\")");
    return;
  }
  /* (with the call's plain arguments, NoMethodError#args, when the text fits) */
  Buf ab; memset(&ab, 0, sizeof ab);
  if (emit_nil_recv_args_raise(c, id, cplan_call_name(c->nt, id), &ab) && ab.p && strlen(ab.p) < n) {
    snprintf(out, n, "%s", ab.p);
    free(ab.p);
    return;
  }
  free(ab.p);
  snprintf(out, n, "sp_nil_recv_raise(\"%s\")", cplan_call_name(c->nt, id));
}
/* An Array call that always raises for its operand (the operand is no Array:
   emit_array_operand_type_error, emit_array_operand_misfit) still dispatches
   on its receiver first, and a nil one is CRuby's NoMethodError, not the
   operand's TypeError. A local, a parameter or a call's value is tested by
   the call's nil arm (cplan_nil); an ivar no write of the program sets to nil
   is nil until a method fills it, and ivar_nil_recv_guard leaves it
   untested. Its call holds the receiver in a temp as the operands run
   (emit_fold_recv_hold; 0 when there is nothing to test) and tests it once
   they have (emit_fold_recv_test), in code that only ever raises. The names
   nil answers (`&`, `|`, `<=>`) are no NoMethodError and keep their text. */
int emit_fold_recv_tested(Compiler *c, int id, int recv) {
  TyKind rt = repr_as_ty(c, recv);
  const char *nm = nt_str(c->nt, id, "name");
  /* (nor one the plan's head has tested, cplan_nil_ivar_tested) */
  return nt_kind(c->nt, nt_paren_single(c->nt, recv)) == NK_InstanceVariableReadNode && ty_is_array(rt) &&
         nm && !is_nil_method(nm) && !view_nil_tested(c, recv);
}
int emit_fold_recv_hold(Compiler *c, int id, int recv, Buf *b) {
  TyKind rt = repr_as_ty(c, recv);
  if (!emit_fold_recv_tested(c, id, recv)) {
    buf_puts(b, "(void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "); ");
    return 0;
  }
  int t = ++g_tmp;
  emit_ctype(c, rt, b); buf_printf(b, " _t%d = (", t); emit_expr(c, recv, b); buf_puts(b, "); ");
  return t;
}
/* A logic operator (`&`, `|`, `^`) on a variable an Array, a Hash or nil is in, which call id's emission answers
   for the Array or Hash alone (a TypeError for its operand, a NoMethodError for `^`): where the variable holds nil,
   NilClass's method answers by the operand's truth (`n & true` is false, `n | 1` true). Opens
   `((<recv>) == NULL ? <nil's answer> : ` ahead of that emission, which the caller then closes with `)`; 0, writing
   nothing, for any other call. The operand is emitted in both arms, so only one with no effect is taken. */
int emit_nil_logic_open(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), argc;
  const int *argv = call_args(nt, id, &argc);
  if (!nm || (!sp_streq(nm, "&") && !sp_streq(nm, "|") && !sp_streq(nm, "^")) || recv < 0 || argc != 1 ||
      nt_ref(nt, id, "block") >= 0 || nt_kind(nt, argv[0]) == NK_SplatNode || subtree_has_side_effect(c, argv[0]))
    return 0;
  NodeKind rk = nt_kind(nt, nt_paren_single(nt, recv));
  TyKind rt = repr_as_ty(c, recv), arty = repr_as_ty(c, id);
  if ((rk != NK_LocalVariableReadNode && rk != NK_InstanceVariableReadNode) || repr_of(c, recv).kind == RK_BOXED ||
      !(ty_is_array(rt) || ty_is_hash(rt)) || (arty != TY_POLY && arty != TY_BOOL) ||
      (arty == TY_POLY && repr_of(c, id).kind != RK_BOXED))
    return 0;
  int tv = ++g_tmp;
  buf_puts(b, "(("); emit_expr(c, recv, b);
  buf_printf(b, ") == NULL ? ({ sp_RbVal _t%d = ", tv); emit_boxed(c, argv[0], b); buf_puts(b, "; ");
  char ans[64];
  if (sp_streq(nm, "&")) snprintf(ans, sizeof ans, "((void)_t%d, 0)", tv);
  else snprintf(ans, sizeof ans, "sp_poly_truthy(_t%d)", tv);
  if (arty == TY_POLY) buf_printf(b, "sp_box_bool(%s); }) : ", ans);
  else buf_printf(b, "(sp_bool)%s; }) : ", ans);
  return 1;
}
void emit_fold_recv_test(Compiler *c, int id, int t, Buf *b) {
  if (t) buf_printf(b, "if (_t%d == NULL) sp_nil_recv_raise(\"%s\"); ",
                    t, nt_str(c->nt, id, "name"));
}
/* The guard as a statement ahead of a statement-form emission of call `id`,
   which runs with g_ivar_nil_guarded_id naming it so it is not guarded twice */
void emit_ivar_nil_guard(Compiler *c, int id, int recv, Buf *b, int indent) {
  emit_indent(b, indent);
  char nr[512]; nil_recv_raise_text(c, id, nr, sizeof nr);
  buf_puts(b, "if (("); emit_expr(c, recv, b);
  buf_printf(b, ") == NULL) %s;\n", nr);
}

/* The nil test of call id's receiver, written where the receiver is held in
   `_t<th>` (a bang's slot hold: emit_bang_self_handle_1), when the call
   would take one (nil_recv_guard). Answers 1 when it wrote it: the caller
   then emits the call under g_ivar_nil_guarded_id, whose own guard would
   go ahead of the hold and read the temp undeclared (#10017). */
int emit_held_nil_guard(Compiler *c, int id, int th, Buf *b) {
  int grecv = -1;
  if (id == g_cg.fn.ivar_nil_guarded_id || !nil_recv_guard(c, id, &grecv)) return 0;
  char nr[512]; nil_recv_raise_text(c, id, nr, sizeof nr);
  buf_printf(b, " if (SP_UNLIKELY(!_t%d)) %s;", th, nr);
  return 1;
}
/* Run statement emitter `fn` for call `id` behind the ivar nil guard: the
   guard goes in front only when `fn` handles the call, since a caller that
   falls back to another emission guards it there. */
int emit_ivar_nil_guarded(Compiler *c, int id, Buf *b, int indent,
                          int (*fn)(Compiler *, int, Buf *, int)) {
  int grecv = -1;
  if (id == g_cg.fn.ivar_nil_guarded_id || !ivar_nil_recv_guard(c, id, &grecv))
    return fn(c, id, b, indent);
  Buf mb; memset(&mb, 0, sizeof mb);
  int sv = g_cg.fn.ivar_nil_guarded_id; g_cg.fn.ivar_nil_guarded_id = id;
  int r = fn(c, id, &mb, indent);
  g_cg.fn.ivar_nil_guarded_id = sv;
  if (r) emit_ivar_nil_guard(c, id, grecv, b, indent);
  buf_drain_to(&mb, b);
  return r;
}

/* ---- a builtin call's nil target (#7444) ----
   A builtin called on a receiver that may be nil (cplan_nil: CN_RAISE)
   raises CRuby's NoMethodError -- "undefined method 'count' for nil",
   "private method 'puts' called for nil" -- after the receiver and the
   arguments have run, in Ruby's order. The typed emission alone treated the
   NULL pointer as the builtin: an empty Array counted 0, a String mutator
   raised FrozenError, a File raised IOError for a closed stream, and others
   crashed; and its own arity check, an argument's conversion or a frozen
   check raised ahead of the NoMethodError. The test goes in front of the
   whole emission, so it comes first. The arguments that run code are bound
   into temps ahead of it (view_bind, as emit_operands_in_order binds them),
   and the call reads the temps. A receiver that is a local's or a global's
   read is tested in its slot (a mutator writes back into it), and one the
   loop being emitted caches (hc_recv_cached) where it is read: a temp would
   take its array out of the cache, and nothing between the test and the
   call can change it. Any other is read once into a rooted temp, as
   nil_recv_guard's call result is. The
   call's own emission runs with its receiver viewed as tested
   (VR_NIL_TESTED), so a re-entry of the same call is not armed twice. */

/* The operands nil_target_operand binds: a call, a value a branch or a
   yield answers, and a local's, an ivar's or a global's write, each of
   which answers its value. For a boxed receiver (poly_target_call) also an
   interpolation, a `||`, a `&&` and a `begin`: its arms read a String
   argument from a `const char *` slot, where the typed String arms take a
   fresh String of their own. */
static int nil_target_bindable(NodeKind k, int boxed) {
  uint32_t t = nt_kind_traits(k);
  if (k == NK_InterpolatedStringNode || (t & NTK_LOGICAL) || k == NK_BeginNode) return boxed;
  if ((t & (NTK_CALL | NTK_COND)) || k == NK_ParenthesesNode) return 1;
  return (t & (NTK_LOCAL | NTK_IVAR | NTK_GVAR)) != 0 && (t & NTK_ASSIGN_W) != 0;
}

/* Does an argument of the call (its `arguments` node a) reassign the
   variable read v reads (read_rebound_by)? */
static int nil_target_read_rebound(Compiler *c, int v, int a) {
  v = nt_paren_single(c->nt, v);
  NodeKind k = nt_kind(c->nt, v);
  if (a < 0 || (!nt_is_lvar_or_ivar_read_kind(k) &&
                k != NK_GlobalVariableReadNode && k != NK_ClassVariableReadNode))
    return 0;
  int an = 0;
  const int *av = nt_arr(c->nt, a, "arguments", &an);
  for (int i = 0; i < an; i++) if (read_rebound_by(c, v, av[i])) return 1;
  return 0;
}

/* One argument of nil_target_operands (whose `arguments` node is a), or a
   part of one: bound when it runs code, else walked into when it is a
   container literal, a splat or a keyword pair, whose parts run in order
   and whose own construction runs none. A variable's read that an argument
   reassigns is bound in its turn too (`s.center(@z, gz("*"))` for a gz
   that writes @z), as emit_operands_in_order binds it: the operands after
   it run ahead of the call. A nil-valued part (`(log << 1; nil)`) has no
   C slot: it runs for its effect ahead of the test, as CRuby runs it
   before the call raises. 0 when it meets a part that runs code and
   cannot be bound -- a value with no C type, a block argument, a shared
   String slot's read, which binds as a copy: the parts after it run in the
   call as before. */
typedef struct { int *node; TyKind *ty; int n, cap; } NilOperands;
static void nil_operands_free(NilOperands *o) {
  free(o->node); free(o->ty);
  o->node = NULL; o->ty = NULL; o->n = o->cap = 0;
}
static void nil_operands_add(NilOperands *o, int v, TyKind t) {
  if (o->n == o->cap) {
    o->cap = o->cap ? o->cap * 2 : 8;
    o->node = sp_xrealloc(o->node, sizeof(int) * (size_t)o->cap);
    o->ty = sp_xrealloc(o->ty, sizeof(TyKind) * (size_t)o->cap);
  }
  o->node[o->n] = v; o->ty[o->n] = t; o->n++;
}
static int nil_target_operand(Compiler *c, int v, int a, int boxed, NilOperands *o) {
  const NodeTable *nt = c->nt;
  /* a `*` or `**` operand is expanded where it stands, into a copy of what
     its Array or Hash holds then: not bound ahead (bound as the Hash it
     reads, a later operand's change to that Hash, `**h, y: (h[:x] = 9)`,
     would be in the copy) and not left behind operands bound ahead of it
     (its expansion would come after them, `*a, (a << 7; 2)`). It and the
     operands after it run in the call, in order. */
  if (v >= 0 && (nt_kind(nt, v) == NK_AssocSplatNode || nt_kind(nt, v) == NK_SplatNode)) return 0;
  int read = v >= 0 && nil_target_read_rebound(c, v, a);
  if (read && strbuf_slot_has(c, v)) return 0;
  if (v < 0 || (!read && !subtree_has_side_effect(c, v))) return 1;
  NodeKind k = nt_kind(nt, v);
  if (k == NK_ArrayNode || k == NK_HashNode || k == NK_KeywordHashNode) {
    int en = 0;
    const int *ev = nt_arr(nt, v, "elements", &en);
    for (int i = 0; i < en; i++)
      if (!nil_target_operand(c, ev[i], a, boxed, o)) return 0;
    return 1;
  }
  if (k == NK_AssocNode)
    return nil_target_operand(c, nt_ref(nt, v, "key"), a, boxed, o) &&
           nil_target_operand(c, nt_ref(nt, v, "value"), a, boxed, o);
  if (k == NK_AssocSplatNode) return nil_target_operand(c, nt_ref(nt, v, "value"), a, boxed, o);
  if (k == NK_SplatNode) return nil_target_operand(c, nt_ref(nt, v, "expression"), a, boxed, o);
  Repr tr = repr_of(c, v);
  TyKind t = tr.as_ty;
  /* A fresh byte result that the store wraps in a handle runs in
     the call, where its destination can consume it. */
  if ((!read && !nil_target_bindable(k, boxed)) || tr.untyped || t == TY_VOID || comp_ty_value_obj(c, t))
    return 0;
  nil_operands_add(o, v, t);
  return 1;
}

/* The operands the nil arm runs ahead of its test, into node[]/ty[]: the
   receiver unless it is a local's or a global's read or one the loop
   caches (an object it reads through a reader is held: tested once the
   temp is rooted, the test costs a hot loop one branch) (or, for a boxed receiver, an ivar's or a class variable's: a
   mutator's arm writes back into the slot), then each argument that runs
   code, in Ruby's order (nil_target_operand), into o, which the caller
   initializes and frees. */
static void nil_target_operands(Compiler *c, int id, int boxed, NilOperands *o) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, id, "receiver");
  NodeKind rk = nt_kind(nt, r);
  int a = nt_ref(nt, id, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  /* a user object, Array, Hash, IO, String or thread handle
     (cplan_nil_thread_kind) in a local (or a parameter) an argument or the
     block reassigns (`l.m((l = nil; x))`): the receiver Ruby read first is
     held, where the slot would be tested and read after the write. */
  int rebound = 0;
  TyKind rty = rk == NK_LocalVariableReadNode ? repr_as_ty(c, r) : TY_UNKNOWN;
  /* (a boxed local too, where a boxed String is a
     handle: the held box sees an in-place change as the slot does; without
     it a boxed String is a copy written back to the slot, and the held one
     would be stale) */
  if (rk == NK_LocalVariableReadNode &&
      (ty_is_object(rty) || ty_is_array(rty) || ty_is_obj_array(rty) || ty_is_hash(rty) ||
       rty == TY_IO || rty == TY_STRING || cplan_nil_thread_kind(rty) || (rty == TY_POLY))) {
    const char *ln = nt_str(nt, r, "name");
    int blk = nt_ref(nt, id, "block");
    for (int i = 0; ln && i < an && !rebound; i++) rebound = subtree_writes_var(c, av[i], ln, VW_LOCAL);
    if (ln && blk >= 0 && !rebound) rebound = subtree_writes_var(c, blk, ln, VW_LOCAL);
    /* (an argument that may run a closure assigning the local rebinds it
       too, read_rebound_by: `v.to_s(la.call)` for `la = -> { v = 0; 5 }`.
       The head bound the call alone, and the arm read the local after it,
       as 0; a boxed local's call takes this path only under the share
       rule, where poly_target_call keeps such a receiver) */
    if (!rebound) rebound = nil_target_read_rebound(c, r, a);
  }
  /* (nor an ivar's, when no argument runs code: nothing can write the slot
     between the test and the call, which reads it again, and an element
     read in a hot loop pays for no temp or root; nor a String ivar a
     mutator changes, which it writes back into the slot as a local's) */
  int ivar_slot = rk == NK_InstanceVariableReadNode &&
                  (a < 0 || !subtree_has_side_effect(c, a) ||
                   (repr_as_ty(c, r) == TY_STRING && an_str_mutator_name(nt_str(nt, id, "name"))));
  if ((rk != NK_LocalVariableReadNode || rebound) && rk != NK_GlobalVariableReadNode &&
      (!hc_recv_cached(c, r) || (rk == NK_CallNode && ty_is_object(repr_as_ty(c, r)))) &&
      !(boxed && (rk == NK_InstanceVariableReadNode || rk == NK_ClassVariableReadNode)) && !ivar_slot) {
    nil_operands_add(o, r, repr_as_ty(c, r));
  }
  for (int i = 0; i < an; i++)
    if (!nil_target_operand(c, av[i], a, boxed, o)) break;
}

/* Receiver r of a nil-tested call when it is a String: its handle held in a
   rooted temp after `lead`, and r bound to the handle's read with that handle
   beside it (ran_first_bind), which a mutator changes (strbuf_recv_handle). */
static int emit_nil_target_route(Compiler *c, int id, int r, Buf *b, const char *lead) {
  Buf hb, op;
  memset(&hb, 0, sizeof hb);
  memset(&op, 0, sizeof op);
  Buf *sv = g_pre;
  g_pre = &op;
  emit_strbuf_handle_of(c, r, &hb);
  g_pre = sv;
  int th = ++g_tmp;
  if (op.p) buf_puts(b, op.p);
  buf_puts(b, lead);
  buf_printf(b, "sp_String * _t%d = %s; SP_GC_ROOT(_t%d);", th, hb.p, th);
  buf_puts(b, *lead ? "\n" : " ");
  if (nt_ref(c->nt, id, "block") < 0) ran_first_bind_read(r, th);
  free(hb.p); free(op.p);
  return th;
}

/* The parts of argument v that nil_target_operands left to the call --
   from the first one it could not bind on -- run for their effect, in
   order, into b: on the nil path the call that runs them never runs.
   node[0..n) are the bound ones. */
static void emit_nil_target_rest(Compiler *c, int v, const int *node, int n, Buf *b) {
  const NodeTable *nt = c->nt;
  /* (a splat of a boxed value converts it, `x.push(*s)`: a to_a of the program's runs ahead of the raise) */
  if (v >= 0 && nt_kind(nt, v) == NK_SplatNode) {
    int e = nt_ref(nt, v, "expression");
    if (e >= 0 && repr_of(c, e).kind == RK_BOXED) {
      Buf sb; memset(&sb, 0, sizeof sb);
      emit_boxed(c, e, &sb);
      buf_printf(b, "(void)sp_splat_to_array(%s); ", sb.p ? sb.p : "sp_box_nil()");
      free(sb.p);
      return;
    }
  }
  if (v < 0 || !subtree_has_side_effect(c, v)) return;
  for (int i = 0; i < n; i++) if (node[i] == v) return;
  NodeKind k = nt_kind(nt, v);
  if (k == NK_ArrayNode || k == NK_HashNode || k == NK_KeywordHashNode) {
    int en = 0;
    const int *ev = nt_arr(nt, v, "elements", &en);
    for (int i = 0; i < en; i++) emit_nil_target_rest(c, ev[i], node, n, b);
    return;
  }
  if (k == NK_AssocNode) {
    emit_nil_target_rest(c, nt_ref(nt, v, "key"), node, n, b);
    emit_nil_target_rest(c, nt_ref(nt, v, "value"), node, n, b);
    return;
  }
  if (k == NK_AssocSplatNode) { emit_nil_target_rest(c, nt_ref(nt, v, "value"), node, n, b); return; }
  if (k == NK_SplatNode) { emit_nil_target_rest(c, nt_ref(nt, v, "expression"), node, n, b); return; }
  Buf ob, op;
  /* (a String the store wraps in a handle of its own runs as the String it
     is: nothing here keeps its handle) */
  render_operand(c, v, 0, 0, &ob, &op);
  buf_drain_to(&op, b);
  buf_printf(b, "(void)(%s); ", ob.p ? ob.p : "0");
  free(ob.p);
}

/* A builtin on a boxed receiver dispatches on its tag, and an arm reads
   its arguments only in the branch of the class that takes them: for a
   boxed nil, or any value without the method, the NoMethodError branch
   raised with them never run (`n.split((log << 1; nil))`). CRuby runs
   them first. They are bound ahead of the dispatch as the nil arm binds
   them, with no test of its own, as the dispatch raises; a `&.` call
   only in its guard's non-nil arm (sn_guard_pending), as CRuby runs none
   for nil. A name a program class answers, as an instance's or as the
   class's own method, goes to the class dispatch, which binds its
   arguments ahead of its switch; a receiver read in its slot that an
   argument rebinds keeps the order emit_operands_in_order gives it. 1
   when an argument is bound. */
static int poly_target_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, id, "receiver"), a = nt_ref(nt, id, "arguments");
  const char *nm = nt_str(nt, id, "name");
  if (r < 0 || a < 0 || !nm || sn_guard_pending(c, id) || comp_ntype_settled(c, r) != TY_POLY ||
      repr_as_ty(c, r) != TY_POLY || !subtree_has_side_effect(c, a) ||
      cplan_has_method(c, id, -1, nm, CT_TOP) || any_class_defines(c, nm) ||
      (nil_target_read_rebound(c, r, a) && nt_kind(nt, r) != NK_LocalVariableReadNode))
    return 0;
  if (cplan_any_cmethod_at(c, id, nm)) return 0;
  NilOperands o = { NULL, NULL, 0, 0 };
  nil_target_operands(c, id, 1, &o);
  int ok = o.n > 0 && o.node[o.n - 1] != r;
  for (int i = 0; i < o.n && ok; i++) if (o.node[i] != r && arg_ran_first(o.node[i], 0)) ok = 0;
  nil_operands_free(&o);
  return ok;
}

/* The temps' declarations and the test, into b, each statement after
   `lead` (a statement prefix: an indent, or nothing inside an expression);
   a boxed receiver's (poly_target_call, `test` 0) has no test. The
   operands are bound to the temps, each seen as held (VR_HEAD_HELD, a
   view from *held on, for an arm's hold_operand); the caller drops both
   through nil_target_release. */
static void emit_nil_target_head_r(Compiler *c, int id, Buf *b, const char *lead, int test, int boxed,
                                   int *mark, int *held, char *rout, size_t rcap);
static void emit_nil_target_head(Compiler *c, int id, Buf *b, const char *lead, int test, int *mark,
                                 int *held) {
  emit_nil_target_head_r(c, id, b, lead, test, !test, mark, held, NULL, 0);
}
/* (with `boxed` for nil_target_operands, and the held receiver's text, or
   "" for one read in its slot, in rout: a caller that emits its own test or
   answer reads it) */
static void emit_nil_target_head_r(Compiler *c, int id, Buf *b, const char *lead, int test, int boxed,
                                   int *mark, int *held, char *rout, size_t rcap) {
  const NodeTable *nt = c->nt;
  NilOperands ops = { NULL, NULL, 0, 0 };
  nil_target_operands(c, id, boxed, &ops);
  int *node = ops.node, n = ops.n;
  TyKind *ty = ops.ty;
  int r = nt_ref(nt, id, "receiver");
  char rtext[32] = "";
  *mark = g_argov.n;
  /* A temp is rooted when something that runs after it may allocate: an
     argument, or a block the call runs. The test does not allocate, and a
     runtime method roots the receiver it is handed (as the String arms'
     own nil guard leaves an unrooted receiver alone). A program method
     roots its parameters but not its self: a receiver it is handed is
     rooted here, or the method's allocations collected it under the body
     still reading it (`parent.coerce(s)`, with `parent` a fresh object). */
  int later_alloc = nt_ref(nt, id, "block") >= 0;
  int la_an; const int *la_av = nt_call_args(nt, id, &la_an);
  for (int i = 0; i < la_an && !later_alloc; i++) later_alloc = operand_may_allocate(c, la_av[i]);
  int recv_alloc = later_alloc || (r >= 0 && call_reaches_program_method(c, id));
  /* an argument that runs code and is not one of the operands held here
     (one past where they stop, or one held in parts) runs after all of them */
  int rest_runs = 0;
  for (int i = 0; i < la_an && !rest_runs; i++) {
    int held_whole = 0;
    for (int j = 0; j < n; j++) if (node[j] == la_av[i]) held_whole = 1;
    rest_runs = !held_whole && subtree_has_side_effect(c, la_av[i]);
  }
  *held = -1;
  int recv_route_th = -1;
  for (int i = 0; i < n; i++) {
    Buf ob, op;
    /* a receiver that is a route over a shared String is held as the handle it hands on, which the
       mutator then changes (strbuf_recv_handle reads it) */
    if (node[i] == r && (ty_is_string(ty[i]))) {
      int t = emit_nil_target_route(c, id, r, b, lead);
      if (t >= 0) { recv_route_th = t; snprintf(rtext, sizeof rtext, "_t%d", t); continue; }
    }
    /* An argument that is a shared String's handle (a slot's, a reader's)
       is held as the handle, and read from it: held as its value form, a
       copy of its bytes, the arm that boxes the handle for a boxed
       parameter boxed the copy as one (sp_box_nullable_obj of a
       const char *), and the method read its first bytes as the data
       pointer (#9602). */
    if (node[i] != r && (ty_is_string(ty[i]))) {
      Buf hb; memset(&hb, 0, sizeof hb);
      int got = strbuf_slot_text(c, node[i], &hb);
      /* (a reader whose box is the handle, repr_boxed_reader_handle, is read
         with the handle demanded) */
      if (!got && nt_kind(nt, node[i]) == NK_CallNode && repr_boxed_reader_handle(c, node[i])) {
        emit_strbuf_handle_of(c, node[i], &hb);
        got = hb.p != NULL;
      }
      if (got) {
        int t = ++g_tmp;
        buf_puts(b, lead);
        buf_printf(b, "sp_String *_t%d = %s;", t, hb.p);
        if (later_alloc) buf_printf(b, " SP_GC_ROOT(_t%d);", t);
        buf_puts(b, *lead ? "\n" : " ");
        free(hb.p);
        ran_first_bind_read(node[i], t);
        int tok = view_push_head_held(c, node[i]);
        if (*held < 0) *held = tok;
        continue;
      }
      free(hb.p);
    }
    /* not fresh: ty[i] declares the temp, and a fresh String (#7580) renders as the String
       where its stored type is the handle */
    /* a boxed index's key that can be nil is held with its nil
       (poly_int_key_boxed), and so is an argument that can be nil ahead of
       the test, or of a boxed receiver's dispatch: the method converts it,
       a TypeError for nil, where CRuby has found the receiver has no such
       method first */
    int ko = oint_kind(ty[i]) && (poly_index_key_oint(c, id, node[i]) || ((test || boxed) && node[i] != r && repr_opt_producer(c, node[i])));
    int want_hstr = !ko && ty[i] == TY_STRING &&
                    (rest_runs || later_operand_runs(c, node, n, -1, i) ||
                     nt_kind(c->nt, node[i]) == NK_CallNode);
    OperandResult result;
    int capture = view_capture_result(&result, &op, &ob);
    render_operand(c, node[i], want_hstr, ko, &ob, &op);
    int t = view_finish_result(c, capture);
    if (op.p) buf_puts(b, op.p);
    buf_puts(b, lead);
    /* Reusing the prelude's slot keeps its root. A fresh declaration
       below records whether it establishes a root of its own. */
    int rooted = 1;
    if (ty[i] == TY_NIL) {
      /* nil has no C slot: the operand runs for its effect, and reads as
         nil's C value */
      buf_printf(b, "(void)(%s);", ob.p ? ob.p : "0");
      buf_puts(b, *lead ? "\n" : " ");
      free(ob.p); free(op.p);
      view_bind(node[i], "0");
      int tok = view_push_head_held(c, node[i]);
      if (*held < 0) *held = tok;
      if (node[i] == r) snprintf(rtext, sizeof rtext, "0");
      continue;
    }
    int hstr = want_hstr && ob.p;
    if (t >= 0 && !ko) buf_puts(b, *lead ? "" : " ");
    else {
      t = ++g_tmp;
      if (!hstr) one_face_clear(t);
      /* (one representation: a String operand beside a later argument that
         runs is rendered and held as its handle, and read from it where the
         arms use it: its bytes held as they came were a view of the payload
         that argument can move by growing the String, or change in place.
         The receiver too, whose NULL handle is nil to the test below. One
         nothing runs after keeps its bytes.) */
      if (hstr) buf_puts(b, "sp_String *");
      else if (ko) buf_puts(b, oint_ctype(ty[i])); else emit_ctype(c, ty[i], b);
      if (hstr)
        buf_printf(b, " _t%d = %s;", t, ob.p);
      else
      buf_printf(b, " _t%d = %s;", t, ob.p ? ob.p : ko ? oint_nil(ty[i]) : default_value_from_compiler(c, ty[i]));
      int la = node[i] == r ? recv_alloc : later_alloc;
      rooted = la && emit_operand_root(c, ty[i], hstr, t, b);
      buf_puts(b, *lead ? "\n" : " ");
    }
    free(ob.p); free(op.p);
    if (hstr) ran_first_bind_read(node[i], t);
    else if (ko) view_bind_temp_form(node[i], t, 1);
    else {
      int slot = view_bind_temp(node[i], t);
      if (rooted) view_hold(slot);
    }
    int tok = view_push_head_held(c, node[i]);
    if (*held < 0) *held = tok;
    if (node[i] == r) snprintf(rtext, sizeof rtext, "_t%d", t);
  }
  /* For a call with a block of its own, snapshot the receiver's bytes AFTER
     the call's arguments have run so argument side effects on the receiver
     are visible, while the block cannot mutate the bytes read by the call.
     When an argument was left unbound (rest_runs), keep the live handle
     binding so the call reads the receiver after that argument runs. */
  if (recv_route_th >= 0 && nt_ref(nt, id, "block") >= 0) {
    if (rest_runs) {
      ran_first_bind_read(r, recv_route_th);
    }
    else {
      int t = ++g_tmp;
      buf_puts(b, lead);
      buf_printf(b, "const char * _t%d = sp_strbuf_read_own(_t%d); SP_GC_ROOT(_t%d);", t, recv_route_th, t);
      buf_puts(b, *lead ? "\n" : " ");
      ran_first_bind(r, t, recv_route_th);
    }
  }
  if (rout) snprintf(rout, rcap, "%s", rtext);
  if (!test) { nil_operands_free(&ops); return; }
  buf_puts(b, lead);
  /* an array the loop being emitted caches (hc_array) has a cached length
     of 0 while it is nil: that register spares the receiver's read on every
     other pass */
  char hd[48], hl[48], hw[48];
  TyKind rt = repr_as_ty(c, r);
  if (!rtext[0] && (ty_is_num_array(rt)) &&
      hc_array(c, r, rt == TY_FLOAT_ARRAY, hd, hl, hw, sizeof hd))
    buf_printf(b, "if (SP_UNLIKELY(%s == 0 && (", hl);
  else buf_puts(b, "if (SP_UNLIKELY((");
  /* a slot read is its slot: a shared String's handle, not the copy its
     value form makes */
  Buf sref; memset(&sref, 0, sizeof sref);
  if (rtext[0]) buf_puts(b, rtext);
  else if (strbuf_slot_text(c, r, &sref)) buf_puts(b, sref.p);
  else emit_expr(c, r, b);
  free(sref.p);
  buf_puts(b, ") == NULL)) ");
  Buf rb; memset(&rb, 0, sizeof rb);
  int a = nt_ref(nt, id, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  for (int i = 0; i < an; i++) emit_nil_target_rest(c, av[i], node, n, &rb);
  /* (and a `&` block argument that runs code, `x.first(&make)`, after them) */
  int blk = nt_ref(nt, id, "block");
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) emit_nil_target_rest(c, nt_ref(nt, blk, "expression"), node, n, &rb);
  if (rb.p) buf_printf(b, "{ %s", rb.p);
  /* inside a Ruby-defined builtin (`r.count { }` is `__enum_count(r)`), the
     walk of its own receiver is reported under that method's name */
  /* the to_ary that converts an Array operator's operand raises CRuby's
     TypeError for the operand (nil_recv_raise_text) */
  if (nt_str(nt, id, "ary_conv")) {
    char nr[512]; nil_recv_raise_text(c, id, nr, sizeof nr);
    buf_printf(b, "%s;%s", nr, rb.p ? " }" : "");
  }
  /* an ivar tested in its slot raises through sp_nil_recv, which does not
     return: the C compiler drops the NULL test of the runtime call after it
     (an element read's), which reads the slot again */
  /* (but a name Kernel defines private takes sp_nil_recv_raise, whose
     message is "private method 'puts' called for nil") */
  /* (a call with plain arguments names them, NoMethodError#args: the raise
     does not return either) */
  else if (emit_nil_recv_args_raise(c, id, enum_walk_name(c, id, r, cplan_call_name(nt, id)), b))
    buf_printf(b, ";%s", rb.p ? " }" : "");
  else if (!rtext[0] && nt_kind(nt, r) == NK_InstanceVariableReadNode &&
           !kernel_private_method(enum_walk_name(c, id, r, cplan_call_name(nt, id))))
    buf_printf(b, "sp_nil_recv(\"%s\");%s", c_lit_text(enum_walk_name(c, id, r, cplan_call_name(nt, id))), rb.p ? " }" : "");
  else
    buf_printf(b, "sp_nil_recv_raise(\"%s\");%s",
               c_lit_text(enum_walk_name(c, id, r, cplan_call_name(nt, id))), rb.p ? " }" : "");
  free(rb.p);
  buf_puts(b, *lead ? "\n" : " ");
  nil_operands_free(&ops);
}

/* Does the parenthesis at p close at the end of the text, so that the text
   ending there is one call? String and character literals are skipped. */
static int whole_call_text(const char *p) {
  int depth = 0;
  for (; *p; p++) {
    if (*p == '"' || *p == '\'') {
      char q = *p;
      for (p++; *p && *p != q; p++) if (*p == '\\' && p[1]) p++;
      if (!*p) return 0;
    }
    else if (*p == '(') depth++;
    else if (*p == ')' && --depth == 0) return p[1] == 0;
  }
  return 0;
}

/* The nil test of call id's receiver r that a cached array read writes in
   its out-of-range branch (emit_nil_target_cold): CRuby's NoMethodError,
   under the name the call is reported by (enum_walk_name). */
void emit_nil_cold_test(Compiler *c, int id, int r, Buf *b) {
  buf_puts(b, "if (SP_UNLIKELY((");
  emit_expr(c, r, b);
  if (nt_str(c->nt, id, "ary_conv")) {
    char nr[512]; nil_recv_raise_text(c, id, nr, sizeof nr);
    buf_printf(b, ") == NULL)) %s;", nr);
  }
  else {
    buf_puts(b, ") == NULL)) ");
    if (emit_nil_recv_args_raise(c, id, enum_walk_name(c, id, r, cplan_call_name(c->nt, id)), b)) buf_puts(b, ";");
    else
      buf_printf(b, "sp_nil_recv_raise(\"%s\");",
                 c_lit_text(enum_walk_name(c, id, r, cplan_call_name(c->nt, id))));
  }
}

/* The NoMethodError of call id on a nil receiver as CRuby raises it, with the
   call's arguments (NoMethodError#args), when each is a literal or a
   variable's read, which reading again runs nothing: written to b and
   answered 1. Otherwise 0, and the caller's plain raise names none. */
int emit_nil_recv_args_raise(Compiler *c, int id, const char *name, Buf *b) {
  const NodeTable *nt = c->nt;
  if (!name || nt_kind(nt, id) != NK_CallNode) return 0;
  int blk = nt_ref(nt, id, "block");
  if (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode) return 0;
  int argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (argc <= 0 || argc > 4) return 0;
  for (int i = 0; i < argc; i++) if (!face_arg_plain(c, argv[i])) return 0;
  Buf ab; memset(&ab, 0, sizeof ab);
  Buf *sv = g_pre, side; memset(&side, 0, sizeof side);
  g_pre = &side;
  for (int i = 0; i < argc; i++) {
    if (i) buf_puts(&ab, ", ");
    emit_boxed(c, argv[i], &ab);
  }
  g_pre = sv;
  /* (an argument whose box needs a line of its own ahead is left out: the plain raise) */
  int ok = !side.p || !side.p[0];
  if (ok)
    buf_printf(b, "sp_nil_recv_raise_args(\"%s\", %d, (sp_RbVal[]){%s})",
               c_lit_text(name), argc, ab.p);
  free(ab.p); free(side.p);
  return ok;
}

/* A read of an array the loop being emitted caches (hc_array) takes its
   nil test in the read's out-of-range branch: a nil array's cached length
   is 0, so it always gets there, and an in-range read pays nothing. The
   receiver is seen as tested there (VR_NIL_TESTED 2, Repr.nil_cold) for
   the read's emission, and emit_kind_array_call writes the test. A read
   that took another form has none: its text is dropped and the head goes
   ahead as for any call. */
static int emit_nil_target_cold(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, id, "receiver");
  const char *nm = nt_str(nt, id, "name");
  int an; const int *av = nt_call_args(nt, id, &an);
  TyKind rt = repr_as_ty(c, r);
  if (!nm || !is_element_at_alias(nm) || an != 1 || nt_ref(nt, id, "block") >= 0 ||
      (!ty_is_num_array(rt)) || repr_as_ty(c, av[0]) != TY_INT ||
      !hc_recv_cached(c, r))
    return 0;
  size_t pre0 = g_pre ? g_pre->len : 0;
  int sv_tmp = g_tmp;
  int vt = view_push_nil_tested(c, r, 2);
  Buf tb; memset(&tb, 0, sizeof tb);
  emit_nil_cold_test(c, id, r, &tb);
  Buf cb; memset(&cb, 0, sizeof cb);
  emit_call_held(c, id, &cb);
  view_pop(c, vt);
  int ok = cb.p && tb.p && strstr(cb.p, tb.p) && !(g_pre && g_pre->len != pre0);
  if (ok) buf_puts(b, cb.p);
  else {
    if (g_pre) { g_pre->len = pre0; if (g_pre->p) g_pre->p[pre0] = 0; }
    g_tmp = sv_tmp;
  }
  free(tb.p); free(cb.p);
  return ok;
}

/* String#% checks its receiver after building the format arguments.
   Let it do that for any String receiver, including a nullable local.
   A String element read that can miss is tested by the String arms
   themselves (recv_may_be_sentinel, emit_scalar_recv_arms), with the same
   NoMethodError, when the call goes through them. The call is emitted
   with its receiver seen as one its own guard may test (VR_NIL_TESTED 3);
   the guard marks it taken (4) as it writes the test, and that text
   stands for the arm. A call that took another path (an enumerator,
   another emitter) has none: its text is dropped and the head goes ahead
   as for any call. `stmt` emits it as a statement at `indent`. */
static int emit_nil_target_own(Compiler *c, int id, Buf *b, int stmt, int indent) {
  int r = nt_ref(c->nt, id, "receiver");
  if (repr_as_ty(c, r) != TY_STRING ||
      (!recv_may_be_sentinel(c, r) && !is_mod_operator(nt_str(c->nt, id, "name")))) return 0;
  size_t pre0 = g_pre ? g_pre->len : 0;
  int sv_tmp = g_tmp;
  int vt = view_push_nil_tested(c, r, 3);
  Buf cb; memset(&cb, 0, sizeof cb);
  if (stmt) emit_stmt_inner(c, id, &cb, indent);
  else emit_call_held(c, id, &cb);
  int ok = view_nil_tested_mode(c, r) == 4;
  view_pop(c, vt);
  if (ok) buf_puts(b, cb.p ? cb.p : "");
  else {
    if (g_pre) { g_pre->len = pre0; if (g_pre->p) g_pre->p[pre0] = 0; }
    g_tmp = sv_tmp;
  }
  free(cb.p);
  return ok;
}

/* A boxed receiver's call whose arm hands every operand to one runtime call
   as a C argument (an operator's sp_poly_add, sp_poly_shl, a comparison:
   args_in_call) runs them all before that call raises, so the head is not
   needed: master's C, whose arm already holds a receiver ahead of an
   argument that runs code (poly_binop_recv_temp). A variable read the head
   binds because an argument reassigns it keeps the head. The arm is known
   only once it has emitted, so the call is emitted once on trial and that
   emission taken back (a call nested in the trial skips its own). 1 when
   the head can stay out. */
static int nil_target_runs_in_call(Compiler *c, int id) {
  NilOperands o = { NULL, NULL, 0, 0 };
  nil_target_operands(c, id, 1, &o);
  int n = o.n, vars = 0;
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(c->nt, o.node[i]);
    if (nt_is_lvar_or_ivar_read_kind(k) ||
        k == NK_GlobalVariableReadNode || k == NK_ClassVariableReadNode) vars = 1;
  }
  nil_operands_free(&o);
  if (vars || n < 1 || c->args_in_call_trial) return 0;
  size_t pre0 = g_pre ? g_pre->len : 0;
  int tmp0 = g_tmp, ov0 = g_argov.n;
  Buf tb; memset(&tb, 0, sizeof tb);
  c->args_in_call = -1;
  c->args_in_call_trial++;
  emit_call_held(c, id, &tb);
  c->args_in_call_trial--;
  int in_call = c->args_in_call == nt_ref(c->nt, id, "receiver");
  free(tb.p);
  if (g_pre && g_pre->len > pre0) { g_pre->len = pre0; g_pre->p[pre0] = '\0'; }
  g_tmp = tmp0;
  view_unbind(ov0);
  return in_call;
}

/* The head's bindings from *mark and its held views from `held` (-1 for
   none), the views popped innermost first. */
static void nil_target_release(Compiler *c, int mark, int held) {
  if (held >= 0)
    for (int tok = view_mark().depth - 1; tok >= held; tok--) view_pop(c, tok);
  view_unbind(mark);
}

/* Is call id the walk of an object's #each into an Array, or of a File's into an Enumerator, put ahead of the
   Enumerable call the program wrote? */
static int nil_enum_walk(const NodeTable *nt, int id) {
  const char *nm = nt_str(nt, id, "name");
  return nm && (strncmp(nm, "__enum_to_a", 11) == 0 || nt_str(nt, id, "io_enum_of"));
}
/* The name nil answers call id by. An Enumerable to_h reads that walk's elements, none for nil. */
static const char *nil_answer_name(const NodeTable *nt, int id) {
  const char *nm = cplan_call_name(nt, id);
  return nm && sp_streq(nm, "to_h") && nil_enum_walk(nt, id) ? "to_a" : nm;
}
/* ---- nil's answer (CN_ANSWER, #7444) ----
   A method nil has of its own, called on a receiver that may be nil: the
   call runs on a non-nil receiver, and nil's answer stands for a nil one,
   where NilClass answers with a value of the type the call has. The names
   and their answers, as the call's type: to_s and inspect (a String),
   to_i and hash (an Integer), to_f (a Float), to_a and to_h (an empty Array
   and Hash), nil?, !, ==, !=, ===, eql?,
   equal?, frozen?, is_a?, kind_of? and instance_of? (a bool). The ones
   whose answer depends on the argument read it from the operand the head
   held. Answers a static text, or NULL for a name or a type not served. */
static const char *nil_answer_text(Compiler *c, int id, char *buf, size_t cap) {
  const NodeTable *nt = c->nt;
  const char *nm = nil_answer_name(nt, id);
  Repr tr = repr_of(c, id);
  TyKind t = tr.as_ty;
  int a = nt_ref(nt, id, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  if (!nm) return NULL;
  /* nil.to_s is its one frozen empty String (equal? across calls) */
  if ((is_to_s_name(nm) || is_inspect_name(nm)) && t == TY_STRING && an == 0) {
    if (native_handle_wanted(c, id) || repr_native_call_handle(c, id))
      return is_to_s_name(nm) ? "sp_strface_h_bytes(sp_str_frozen_empty)" : "sp_poly_as_strbuf(sp_poly_inspect_box(sp_box_nil()))";
    return is_to_s_name(nm) ? "sp_str_frozen_empty" : "(&(\"\\xff\" \"nil\")[1])";
  }
  if (sp_streq(nm, "to_i") && t == TY_INT && an == 0) return "0LL";
  if (sp_streq(nm, "hash") && t == TY_INT && an == 0) return "sp_rbval_hash_key(sp_box_nil())";
  if (sp_streq(nm, "to_f") && t == TY_FLOAT && an == 0) return "SP_FLT(0.0)";
  /* a number the call holds boxed (promote's Integer-or-Bignum): boxed here */
  if (is_to_i_name(nm) && tr.kind == RK_BOXED && an == 0) return "sp_box_int(0LL)";
  if (is_hash_name(nm) && tr.kind == RK_BOXED && an == 0) return "sp_box_int(sp_rbval_hash_key(sp_box_nil()))";
  if (is_to_f_name(nm) && tr.kind == RK_BOXED && an == 0) return "sp_box_float(SP_FLT(0.0))";
  /* nil.to_a is a fresh empty Array, of the call's kind */
  if (sp_streq(nm, "to_a") && an == 0) {
    if (t == TY_ENUMERATOR && nil_enum_walk(nt, id)) return "sp_Enumerator_new_from_items(sp_PolyArray_new())";
    if (t == TY_POLY_ARRAY) return "sp_PolyArray_new()";
    if (tr.kind == RK_BOXED) return "sp_box_poly_array(sp_PolyArray_new())";
    if (!ty_is_array(t) || !array_kind(t)) return NULL;
    snprintf(buf, cap, "sp_%sArray_new()", array_kind(t));
    return buf;
  }
  /* and nil.to_h a fresh empty Hash */
  if (sp_streq(nm, "to_h") && an == 0 && nt_ref(nt, id, "block") < 0) {
    if (tr.kind == RK_BOXED) return "sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH)";
    if (!ty_is_hash(t) || !ty_hash_cname(t)) return NULL;
    snprintf(buf, cap, "sp_%sHash_new()", ty_hash_cname(t));
    return buf;
  }
  /* Object's respond_to_missing?, which nil reaches where the call ignores visibility (cplan_nil): false */
  if (is_respond_to_missing_method(nm) && an == 2) return tr.kind == RK_BOXED ? "sp_box_bool(0)" : t == TY_BOOL ? "0" : NULL;
  /* NilClass#=~ answers nil, whatever the pattern */
  if (sp_streq(nm, "=~") && an == 1) return tr.kind == RK_BOXED ? "sp_box_nil()" : NULL;
  if (t != TY_BOOL) return NULL;
  if ((sp_streq(nm, "nil?") || sp_streq(nm, "!") || sp_streq(nm, "frozen?")) && an == 0) return "1";
  if ((is_kind_query(nm)) && an == 1) {
    /* nil is an instance of NilClass, Object and BasicObject, and of the
       Kernel module; of nothing else */
    NodeKind ak = nt_kind(nt, av[0]);
    const char *k = ak == NK_ConstantReadNode ? nt_str(nt, av[0], "name") : NULL;
    if (!k) return NULL;
    if (sp_streq(k, "NilClass")) return "1";
    if (sp_streq(nm, "instance_of?")) return "0";
    return sp_streq(k, "Object") || sp_streq(k, "BasicObject") || sp_streq(k, "Kernel") ? "1" : "0";
  }
  if ((is_eq_or_eqq_name(nm)) && an == 1) {
    Buf ab; memset(&ab, 0, sizeof ab);
    emit_boxed(c, av[0], &ab);
    snprintf(buf, cap, "(%ssp_poly_nil_p(%s))", sp_streq(nm, "!=") ? "!" : "", ab.p ? ab.p : "sp_box_nil()");
    free(ab.p);
    return buf;
  }
  return NULL;
}
/* can nil's answer for call id be emitted (nil_answer_text, with no
   operand text)? The plan's refusal asks before the emission does. */
int cplan_nil_answer_served(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nil_answer_name(nt, id);
  Repr tr = repr_of(c, id);
  TyKind t = tr.as_ty;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (!nm) return 0;
  if ((is_to_s_name(nm) || is_inspect_name(nm)) && an == 0) return t == TY_STRING;
  if ((is_to_i_name(nm) || is_hash_name(nm)) && an == 0) return t == TY_INT || tr.kind == RK_BOXED;
  if (is_to_f_name(nm) && an == 0) return t == TY_FLOAT || tr.kind == RK_BOXED;
  if (sp_streq(nm, "to_a") && an == 0)
    return t == TY_POLY_ARRAY || tr.kind == RK_BOXED || (ty_is_array(t) && array_kind(t) != NULL) ||
           (t == TY_ENUMERATOR && nil_enum_walk(nt, id));
  if (sp_streq(nm, "to_h") && an == 0 && nt_ref(nt, id, "block") < 0)
    return tr.kind == RK_BOXED || (ty_is_hash(t) && ty_hash_cname(t) != NULL);
  if (is_respond_to_missing_method(nm) && an == 2) return tr.kind == RK_BOXED || t == TY_BOOL;
  if (sp_streq(nm, "=~") && an == 1) return tr.kind == RK_BOXED;
  if (t != TY_BOOL) return 0;
  if ((sp_streq(nm, "nil?") || sp_streq(nm, "!") || sp_streq(nm, "frozen?")) && an == 0) return 1;
  if ((is_kind_query(nm)) && an == 1)
    return nt_kind(nt, av[0]) == NK_ConstantReadNode && key_name(c, av[0]) != NULL;
  return (is_eq_or_eqq_name(nm)) && an == 1;
}
/* the receiver's text for the test or the answer: the temp the head held,
   or its slot */
static void nil_target_recv_text(Compiler *c, int r, const char *rtext, Buf *b) {
  Buf sref; memset(&sref, 0, sizeof sref);
  if (rtext[0]) buf_puts(b, rtext);
  else if (strbuf_slot_text(c, r, &sref)) buf_puts(b, sref.p);
  else emit_expr(c, r, b);
  free(sref.p);
}
/* Call id in value position with nil's answer beside it: the receiver and
   the arguments held in Ruby's order, then the answer for a NULL receiver
   and the call for any other. 1 when it emitted. */
static int emit_nil_answer_call(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, id, "receiver");
  /* a user object's call: a builtin's (a String's ==, an Array's to_s) has
     its emitter's own way with a NULL receiver, kept as it is, and so has an
     exception's (emit_exc_own_render) */
  TyKind rt = repr_as_ty(c, r);
  /* (and a String's call of a method a reopening of String defines, `class String; def to_a`: the program's
     method, called with a NULL self, answered for nil) */
  int sk = rt == TY_STRING ? comp_core_class(c, CORE_STRING) : -1;
  /* (and a String's, an Array's or a Hash's call of a name its class does not answer and nil does, `n =~ /x/`
     with n an Array or nil: NoMethodError for the value, nil's answer for nil) */
  char own[160];
  int nil_too = 0;
  if ((rt == TY_STRING || ty_is_array(rt) || ty_is_hash(rt)) &&
      cplan_unrouted(c, id, own, sizeof own, &nil_too) == CU_RAISES && nil_too) {
    if (!cplan_nil_answer_served(c, id)) return 0;
  }
  else if (sk >= 0) {
    if (!cplan_has_method(c, id, sk, cplan_call_name(nt, id), 0) || !cplan_nil_answer_served(c, id)) return 0;
  }
  else {
  int walk = nil_enum_walk(nt, id);
  if (!(ty_is_object(rt) || (walk && rt == TY_IO)) || class_is_exc_subclass(c, ty_object_class(rt)) ||
      !cplan_nil_answer_served(c, id)) return 0;
  /* only where the class answers the name itself: Object's own == (an
     identity), nil? and to_s take a NULL receiver as nil in their emitters
     already (`cur != nil` is the pointer test) */
  if (!walk && !cplan_class_answers_name(c, id, ty_object_class(rt), cplan_call_name(nt, id))) return 0;
  }
  Buf hb; memset(&hb, 0, sizeof hb);
  int mark, held;
  char rtext[32] = "";
  emit_nil_target_head_r(c, id, &hb, "", 0, 0, &mark, &held, rtext, sizeof rtext);
  char ab[256];
  const char *ans = nil_answer_text(c, id, ab, sizeof ab);
  size_t pre0 = g_pre ? g_pre->len : 0;
  Buf cb; memset(&cb, 0, sizeof cb);
  int vt = view_push_nil_tested(c, r, 1);
  emit_call_held(c, id, &cb);
  view_pop(c, vt);
  nil_target_release(c, mark, held);
  if (g_plan_check) cplan_served("nil-answer");
  Repr rp = repr_of(c, id);
  Buf rb; memset(&rb, 0, sizeof rb);
  nil_target_recv_text(c, r, rtext, &rb);
  Buf vb; memset(&vb, 0, sizeof vb);
  buf_printf(&vb, "(%s) == NULL ? ", rb.p ? rb.p : "0");
  if (rp.kind == RK_BOXED && repr_of(c, id).kind != RK_BOXED) emit_boxed_text(c, repr_as_ty(c, id), ans ? ans : "0", &vb);
  else buf_puts(&vb, ans ? ans : "0");
  buf_printf(&vb, " : %s", cb.p ? cb.p : "");
  if (g_pre && g_pre->len > pre0) {
    /* the call hoisted work (an argument's prelude): the head goes ahead of
       it, and the value is the choice alone */
    Buf rest; memset(&rest, 0, sizeof rest);
    buf_puts(&rest, g_pre->p + pre0);
    g_pre->len = pre0; g_pre->p[pre0] = 0;
    size_t hn = hb.p ? strlen(hb.p) : 0;
    while (hn > 0 && hb.p[hn - 1] == ' ') hb.p[--hn] = 0;
    if (hn) { emit_indent(g_pre, g_indent); buf_puts(g_pre, hb.p); buf_puts(g_pre, "\n"); }
    buf_puts(g_pre, rest.p);
    free(rest.p);
    buf_printf(b, "(%s)", vb.p);
  }
  else buf_printf(b, "({ %s%s; })", hb.p ? hb.p : "", vb.p);
  free(hb.p); free(cb.p); free(rb.p); free(vb.p);
  return 1;
}

/* NilClass and the receiver's class meet at the same result slot. A
   String method can fill either a handle or a read of its bytes. */
static int nil_method_result_fits(Scope *s, Repr want) {
  if (method_is_void(s) || s->ret == TY_NIL)
    return want.kind == RK_PTR || want.as_ty == TY_NIL;
  return repr_method_ret_ty(s) == want.as_ty;
}

/* See call_plan.h. */
int cplan_nil_object_answer_fits(Compiler *c, int id, int mi) {
  Scope *s = &c->scopes[mi];
  Repr want = repr_of(c, id);
  if (want.kind == RK_BOXED) return !s->yields;
  /* (an Integer or a Float is held one way where it may be nil and another where not) */
  return !s->yields && nil_method_result_fits(s, want) &&
         (!oint_kind(want.as_ty) || !method_ret_is_oint(s) == !repr_opt_producer(c, id));
}

/* Has the answer of nil's method for call id (cplan_nil_lookup)
   the call's type: its own, or a boxed slot's, or nil where the call's
   slot holds a nil (a pointer, or a nil)? An Object method's arm converts
   its answer itself (emit_call_reopen_arms). */
int cplan_nil_program_served(Compiler *c, int id) {
  /* (a method closed to the call raises NoMethodError, with the call's
     type's placeholder) */
  if (cplan_nil_closed_method(c, id, cplan_call_name(c->nt, id), NULL) >= 0) {
    /* (a pointer's NULL, a scalar's 0 or a box's nil: not a by-value struct
       or an Integer that may be nil, whose placeholder is not written here) */
    Repr w = repr_of(c, id);
    if (w.kind == RK_BOXED || w.kind == RK_PTR || w.as_ty == TY_UNKNOWN ||
        (w.kind == RK_SCALAR && !(oint_kind(w.as_ty) && repr_opt_producer(c, id))))
      return 1;
  }
  CplanNilLookup nl = cplan_nil_lookup(c, id, cplan_call_name(c->nt, id));
  if (nl.owner != CNL_NILCLASS && nl.owner != CNL_OBJECT) return 0;
  int mi = nl.mi;
  if (nl.owner != CNL_NILCLASS) return 1;
  Repr want = repr_of(c, id);
  if (want.kind == RK_BOXED) return 1;
  /* a call whose other arm raises (the receiver's class has no method of
     the name) has no type of its own, and is rendered boxed as the raise
     is: nil's answer goes boxed beside it */
  if (want.as_ty == TY_UNKNOWN) return 1;
  /* (an Integer method of the program's is held boxed under
     --int-overflow=promote, its Integer-or-Bignum: unboxed into the call's
     Integer, as a Queue's size beside NilClass#size) */
  if (g_promote_mode && want.kind == RK_SCALAR && want.as_ty == TY_INT &&
      repr_method_ret_ty(&c->scopes[mi]) == TY_POLY) return 1;
  return nil_method_result_fits(&c->scopes[mi], want);
}

/* A nil arm ending in a comma expression still needs the pointer type of
   the String arm. A void pointer would erase its handle before boxing. */
static const char *nil_method_zero(Compiler *c, int id, Repr want) {
  if (want.kind == RK_BOXED || want.as_ty == TY_UNKNOWN) return "sp_box_nil()";
  if (native_handle_wanted(c, id) || repr_native_call_handle(c, id)) return "(sp_String *)NULL";
  return default_value_from_compiler(c, want.as_ty);
}

/* Call id where the program gives nil a method of its name, other than
   the one the receiver's class runs (CN_PROGRAM): the receiver and the
   arguments held in Ruby's order, then nil's method (NilClass's, or
   Object's) for a NULL receiver and the call for any other. A statement
   (stmt) drops both answers. 1 when it emitted. */
static int emit_nil_program_call(Compiler *c, int id, Buf *b, int stmt) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, id, "receiver");
  int nilcls = 0;
  /* (the non-nil arm of a nil split: no choice on the receiver, whose two == may differ in type) */
  if (nt_int(nt, id, "nil_split_kept", 0) && sp_streq(cplan_call_name(nt, id), "==")) return 0;
  /* a private or protected method of nil's that is closed to the call (one
     at the top level, on Kernel or on BasicObject too) is no answer for a
     call with an explicit receiver (this one has a variable's): CRuby's
     NoMethodError, as for `nil.m` written out */
  int cvis = SP_VIS_PUBLIC;
  int cmi = cplan_nil_closed_method(c, id, cplan_call_name(nt, id), &cvis);
  int mi = cmi;
  if (mi < 0) {
    CplanNilLookup nl = cplan_nil_lookup(c, id, cplan_call_name(nt, id));
    nilcls = nl.owner == CNL_NILCLASS;
    if (nilcls || nl.owner == CNL_OBJECT) mi = nl.mi;
  }
  if (mi < 0) return 0;
  int nil_private = cmi >= 0;
  Buf hb; memset(&hb, 0, sizeof hb);
  int mark, held;
  char rtext[32] = "";
  emit_nil_target_head_r(c, id, &hb, "", 0, 0, &mark, &held, rtext, sizeof rtext);
  size_t pre0 = g_pre ? g_pre->len : 0;
  Buf cb = {0}, nb = {0}, nops = {0}, nstage = {0};
  /* (the arguments, held ahead of the test, for the raise's #args) */
  if (nil_private) emit_call_args_stage(c, id, &nops, &nstage);
  int vt = view_push_nil_tested(c, r, 1);
  /* the two are the arms of a choice on the receiver, as a dispatch
     switch's are: --plan-check stamps each as an arm (ucall_arm_push) */
  ucall_arm_push();
  /* (a user's == beside a NilClass#== of another type gives its own type: cplan_nil_object_eq_boxed) */
  TyKind ort = repr_as_ty(c, r);
  int umi = ty_is_object(ort) ? call_target(c, id, ty_object_class(ort), nt_str(nt, id, "name"), 0, NULL) : -1;
  if (!stmt && repr_of(c, id).kind == RK_BOXED &&
      cplan_nil_object_eq_boxed(c, id, nt_str(nt, id, "name"), ort)) {
    Buf ub = {0};
    /* (in the method's own type, which an argument that is boxed left boxed; Object's gives a bool) */
    TyKind ut = umi < 0 ? TY_BOOL : (TyKind)c->scopes[umi].ret;
    int bt = !ty_is_unknown_or_void(ut) && ut != TY_NIL ? view_push(c, id, ut) : -1;
    emit_call_held(c, id, &ub);
    if (bt >= 0) view_pop(c, bt);
    if (umi < 0) buf_printf(&cb, "sp_box_bool(%s)", ub.p ? ub.p : "0");
    else emit_boxed_ret_call(c, &c->scopes[umi], ub.p ? ub.p : "0", &cb);
    free(ub.p);
  }
  else emit_call_held(c, id, &cb);
  /* (nil's: as on a receiver that is nil. What it runs ahead of itself stays in nil's arm: the ArgumentError of a count nil's method does not take, raised
     ahead of the choice, was every receiver's) */
  if (!nil_private) {
    Buf np = {0}, nx = {0};
    CgPre sv_pre = cg_pre_enter(&np, 0);
    emit_call_reopen_arms(c, id, &nx, nt, nt_str(nt, id, "name"), r, TY_NIL);
    cg_pre_leave(sv_pre);
    if (np.p && *np.p) buf_printf(&nb, "({ %s%s; })", np.p, nx.p ? nx.p : "0");
    else buf_puts(&nb, nx.p ? nx.p : "0");
    free(np.p); free(nx.p);
  }
  ucall_arm_pop();
  view_pop(c, vt);
  nil_target_release(c, mark, held);
  if (g_plan_check) cplan_served("nil-program");
  Repr want = repr_of(c, id);
  Scope *s = &c->scopes[mi];
  int nil_pf = (!nil_private && nilcls && s->yields) ? scope_proc_form_of(c, mi) : -1;
  Buf nv; memset(&nv, 0, sizeof nv);
  /* (a call with no type of its own, whose other arm raises, is boxed) */
  int boxed = want.kind == RK_BOXED || want.as_ty == TY_UNKNOWN;
  if (nil_private) {
    free(nb.p); nb.p = NULL; nb.len = nb.cap = 0;
    /* (a pointer's NULL is cast to the call's C type: after a comma it is
       no null pointer constant, and the choice would read as void *) */
    Buf pv; memset(&pv, 0, sizeof pv);
    if (boxed) buf_puts(&pv, "sp_box_nil()");
    else if (want.kind == RK_PTR && c_type_name(want.as_ty) == NULL && !ty_is_object(want.as_ty)) buf_puts(&pv, default_value_from_compiler(c, want.as_ty));
    else if (want.kind == RK_PTR) { buf_puts(&pv, "(("); emit_ctype(c, want.as_ty, &pv); buf_puts(&pv, ")NULL)"); }
    else buf_puts(&pv, default_value_from_compiler(c, want.as_ty));
    /* (the list, in a statement expression of its own where the arguments are statements) */
    buf_puts(&nb, "(");
    if (nops.len) buf_printf(&nb, "({ %s%s; }), ", nops.p, nstage.p);
    else if (nstage.len) buf_printf(&nb, "%s, ", nstage.p);
    buf_printf(&nb, "sp_exc_stage_recv(sp_box_nil()), sp_raise_cls(\"NoMethodError\", \"%s method '%s' called for nil\"), %s)",
               cvis == SP_VIS_PROTECTED ? "protected" : "private", nt_str(nt, id, "name"), pv.p);
    free(pv.p);
  }
  if (stmt) buf_printf(&nv, "(void)(%s)", nb.p ? nb.p : "0");
  else if (nil_private) buf_puts(&nv, nb.p);
  else if (nil_pf >= 0) {
    /* emit_reopen_pf_call already boxed the proc-form result for RK_BOXED
       (and handled void proc forms); only a TY_UNKNOWN call whose other arm
       raises still needs boxing here. */
    Scope *pfs = &c->scopes[nil_pf];
    if (want.kind == RK_BOXED) buf_puts(&nv, nb.p ? nb.p : "sp_box_nil()");
    else if (method_is_void(pfs) || (TyKind)pfs->ret == TY_NIL)
      buf_printf(&nv, "((void)(%s), %s)", nb.p ? nb.p : "0", nil_method_zero(c, id, want));
    else if (boxed) emit_boxed_ret_call(c, pfs, nb.p ? nb.p : "0", &nv);
    else buf_puts(&nv, nb.p ? nb.p : "0");
  }
  else if (nilcls && boxed && !(method_is_void(s) || (TyKind)s->ret == TY_NIL)) emit_boxed_ret_call(c, s, nb.p ? nb.p : "0", &nv);
  else if (nilcls && (method_is_void(s) || (TyKind)s->ret == TY_NIL))
    buf_printf(&nv, "((void)(%s), %s)", nb.p ? nb.p : "0",
               nil_method_zero(c, id, want));
  else if (nilcls && want.kind == RK_BOXED) emit_boxed_ret_call(c, s, nb.p ? nb.p : "0", &nv);
  /* (promote's boxed Integer, unboxed into the call's: cplan_nil_program_served) */
  else if (nilcls && want.kind == RK_SCALAR && want.as_ty == TY_INT && repr_method_ret_ty(s) == TY_POLY)
    buf_printf(&nv, "sp_poly_arg_int_chk(%s)", nb.p ? nb.p : "sp_box_nil()");
  else buf_puts(&nv, nb.p ? nb.p : "0");
  Buf rb; memset(&rb, 0, sizeof rb);
  nil_target_recv_text(c, r, rtext, &rb);
  Buf vb; memset(&vb, 0, sizeof vb);
  buf_printf(&vb, "(%s) == NULL ? %s : ", rb.p ? rb.p : "0", nv.p);
  if (stmt) buf_printf(&vb, "(void)(%s)", cb.p ? cb.p : "0");
  else buf_puts(&vb, cb.p ? cb.p : "");
  if (g_pre && g_pre->len > pre0) {
    /* the call hoisted work (an argument's prelude): the head goes ahead of
       it, and the value is the choice alone */
    Buf rest; memset(&rest, 0, sizeof rest);
    buf_puts(&rest, g_pre->p + pre0);
    g_pre->len = pre0; g_pre->p[pre0] = 0;
    size_t hn = hb.p ? strlen(hb.p) : 0;
    while (hn > 0 && hb.p[hn - 1] == ' ') hb.p[--hn] = 0;
    if (hn) { emit_indent(g_pre, g_indent); buf_puts(g_pre, hb.p); buf_puts(g_pre, "\n"); }
    buf_puts(g_pre, rest.p);
    free(rest.p);
    buf_printf(b, "(%s)", vb.p);
  }
  else buf_printf(b, "({ %s%s; })", hb.p ? hb.p : "", vb.p);
  free(hb.p); free(cb.p); free(nb.p); free(nv.p); free(rb.p); free(vb.p); free(nops.p); free(nstage.p);
  return 1;
}

/* Call id on an Integer or Float local that can be nil (an sp_oint or
   sp_ofloat slot), with no arguments and no block, where the program gives
   nil a method of its name other than the one the number runs: NilClass's
   own, or Object's where the number's class has its own. The number's
   call unwrapped the slot (sp_oint_val's NoMethodError, sp_ofloat_arg's
   TypeError), or ran Object's method with the slot boxed, for nil too.
   The call is also the one desugar_builtin_scalar_calls rewrote onto an
   Integer or Float copy (`__int_blank_p__0(x)`), with the receiver as its
   first argument, which --int-overflow=promote holds boxed (the copy's
   own test raised NoMethodError for its nil, emit_arg_or_default_fill).
   The slot is read twice: a local's read has no effect. *rn, *nm and
   *boxed say the receiver, the name and whether it is boxed; the nil
   method's index, or -1. */
static int g_onum_nil_skip = -1;
static int onum_nil_program_method(Compiler *c, int id, int *rn, const char **nm, int *nilcls, int *boxed) {
  const NodeTable *nt = c->nt;
  if (id < 0 || id == g_onum_nil_skip || nt_kind(nt, id) != NK_CallNode) return -1;
  if (nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) return -1;
  int r = nt_ref(nt, id, "receiver"), a = nt_ref(nt, id, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  const char *name = NULL;
  int bx = (int)nt_int(nt, id, "bx_container", -1);
  if (r >= 0 && an == 0) name = cplan_call_name(nt, id);
  else if (r < 0 && nt_pass_flag(nt, id, NT_PF_BX_DONE) && (bx == 0 || bx == 1) && an == 1 &&
           (int)nt_int(nt, id, "bx_args", -1) < 0) {
    r = av[0];
    name = nt_str(nt, id, "bx_name");
  }
  if (r < 0 || !name || nt_kind(nt, r) != NK_LocalVariableReadNode) return -1;
  /* (the non-nil arm of a nil split, desugar_nilable_object_nil_methods: its receiver is not nil) */
  if (nt_int(nt, id, "nil_split_kept", 0)) return -1;
  TyKind rt = repr_as_ty(c, r);
  /* (a rewritten call's boxed receiver can have widened past the number
     the copy serves: the copy's container says which it is) */
  *boxed = nt_ref(nt, id, "receiver") < 0 && repr_of(c, r).kind == RK_BOXED;
  if (*boxed) rt = bx == 1 ? TY_FLOAT : TY_INT;
  else if ((!ty_is_int_or_float(rt)) || !repr_opt_producer(c, r)) return -1;
  /* (a call read in its own oint form, an Integer or Float that can be
     nil, is left as it is: both arms here are plain values) */
  if (repr_has_opt(c, id)) return -1;
  int nmi = cplan_onum_nil_program_target(c, id, rt, name, nilcls);
  if (nmi < 0) return -1;
  /* nil's answer has a place in the call's slot (as cplan_nil_program_served) */
  if (*nilcls) {
    Repr want = repr_of(c, id);
    if (want.kind != RK_BOXED && !nil_method_result_fits(&c->scopes[nmi], want)) return -1;
  }
  *rn = r; *nm = name;
  return nmi;
}

/* (emits it: nil's method for a nil slot, the call for any other; a
   statement drops both answers. 1 when it emitted) */
static int emit_onum_nil_program_call(Compiler *c, int id, Buf *b, int stmt) {
  int r = -1, nilcls = 0, boxed = 0;
  const char *nm = NULL;
  int mi = onum_nil_program_method(c, id, &r, &nm, &nilcls, &boxed);
  if (mi < 0) return 0;
  Scope *s = &c->scopes[mi];
  Repr want = repr_of(c, id);
  Buf nb; memset(&nb, 0, sizeof nb);
  if (nilcls) buf_printf(&nb, "%s(0)", mc_method(c, s));
  else buf_printf(&nb, "%s(sp_box_nil())", mc_method(c, s));
  Buf nv; memset(&nv, 0, sizeof nv);
  if (stmt) buf_printf(&nv, "(void)(%s)", nb.p);
  else if (method_is_void(s) || (nilcls && (TyKind)s->ret == TY_NIL))
    buf_printf(&nv, "((void)(%s), %s)", nb.p,
               nil_method_zero(c, id, want));
  else if (want.kind == RK_BOXED) emit_boxed_ret_call(c, s, nb.p, &nv);
  else emit_text_conversion(c, id, repr_of_ret(c, s), repr_rendered(c, want.as_ty, native_handle_wanted(c, id)), CO_HOLD, nb.p, "an Object method result", &nv);
  Buf rb; memset(&rb, 0, sizeof rb);
  if (boxed) emit_expr(c, r, &rb);
  else emit_oint_expr(c, r, repr_as_ty(c, r), &rb);
  Buf cb; memset(&cb, 0, sizeof cb);
  int sv = g_onum_nil_skip;
  g_onum_nil_skip = id;
  emit_expr(c, id, &cb);
  g_onum_nil_skip = sv;
  if (g_plan_check) cplan_served("nil-program");
  const char *isnil = boxed ? ".tag == SP_TAG_NIL" : ".nil";
  if (stmt) buf_printf(b, "((%s)%s ? %s : (void)(%s))", rb.p, isnil, nv.p, cb.p ? cb.p : "0");
  else buf_printf(b, "((%s)%s ? %s : %s)", rb.p, isnil, nv.p, cb.p ? cb.p : "0");
  free(nb.p); free(nv.p); free(rb.p); free(cb.p);
  return 1;
}

/* `x == y` that desugar_builtin_scalar_calls rewrote onto a program's Integer#== or Float#== copy
   (`__int_==(x, y)`), where x, a read with no effect, is an Integer or Float that can be nil: a nil x
   answers nil's own ==, where the copy's receiver unwrapped it (sp_oint_val's NoMethodError). The read
   is read again. 1 when it emitted. */
static int g_onum_nil_eq_skip = -1;
static int emit_onum_nil_eq_call(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  if (id < 0 || id == g_onum_nil_eq_skip || nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "receiver") >= 0 ||
      nt_ref(nt, id, "block") >= 0 || !nt_pass_flag(nt, id, NT_PF_BX_DONE)) return 0;
  int bx = (int)nt_int(nt, id, "bx_container", -1);
  const char *name = nt_str(nt, id, "bx_name");
  int a = nt_ref(nt, id, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  if ((bx != 0 && bx != 1) || !name || !sp_streq(name, "==") || an != 2) return 0;
  int r = av[0];
  TyKind rt = repr_as_ty(c, r);
  Repr want = repr_of(c, id);
  /* (--int-overflow=promote holds the receiver boxed, which may be nil) */
  int boxed = repr_of(c, r).kind == RK_BOXED;
  if ((!boxed && ((rt != TY_INT && rt != TY_FLOAT) || !repr_has_opt(c, r))) ||
      subtree_has_side_effect(c, r) || nt_kind(nt, av[1]) == NK_SplatNode ||
      (want.kind != RK_BOXED && want.as_ty != TY_BOOL) || repr_has_opt(c, id))
    return 0;
  CplanNilLookup nl = cplan_nil_lookup(c, id, "==");
  if (nl.owner == CNL_NILCLASS || nl.owner == CNL_OBJECT) return 0;
  Buf rb; memset(&rb, 0, sizeof rb);
  if (boxed) emit_expr(c, r, &rb);
  else emit_oint_expr(c, r, rt, &rb);
  Buf cb; memset(&cb, 0, sizeof cb);
  int sv = g_onum_nil_eq_skip;
  g_onum_nil_eq_skip = id;
  emit_expr(c, id, &cb);
  g_onum_nil_eq_skip = sv;
  buf_printf(b, "((%s)%s ? %s(sp_poly_nil_p(", rb.p ? rb.p : "", boxed ? ".tag == SP_TAG_NIL" : ".nil", want.kind == RK_BOXED ? "sp_box_bool" : "");
  emit_boxed(c, av[1], b);
  buf_printf(b, ")) : %s)", cb.p ? cb.p : "0");
  free(rb.p); free(cb.p);
  return 1;
}

/* Call id in value position, behind its nil arm. 1 when it emitted. */
int emit_nil_target_call(Compiler *c, int id, Buf *b) {
  if (emit_onum_nil_program_call(c, id, b, 0)) return 1;
  if (emit_onum_nil_eq_call(c, id, b)) return 1;
  int cn = cplan_nil(c, id);
  if (cn == CN_ANSWER && emit_nil_answer_call(c, id, b)) return 1;
  if (cn == CN_PROGRAM) return emit_nil_program_call(c, id, b, 0);
  int test = cn == CN_RAISE;
  if (!test && (!poly_target_call(c, id) || nil_target_runs_in_call(c, id))) return 0;
  if (test && g_plan_check) cplan_served("nil-target");
  if (test && emit_nil_target_cold(c, id, b)) return 1;
  if (test && emit_nil_target_own(c, id, b, 0, 0)) return 1;
  Buf hb; memset(&hb, 0, sizeof hb);
  int mark, held;
  emit_nil_target_head(c, id, &hb, "", test, &mark, &held);
  size_t pre0 = g_pre ? g_pre->len : 0;
  Buf cb; memset(&cb, 0, sizeof cb);
  int vt = test ? view_push_nil_tested(c, nt_ref(c->nt, id, "receiver"), 1) : -1;
  emit_call_held(c, id, &cb);
  if (test) view_pop(c, vt);
  nil_target_release(c, mark, held);
  if (g_pre && g_pre->len > pre0) {
    /* the call hoisted its work (an iterator's loop): the head goes ahead
       of that work */
    Buf rest; memset(&rest, 0, sizeof rest);
    buf_puts(&rest, g_pre->p + pre0);
    g_pre->len = pre0; g_pre->p[pre0] = 0;
    size_t hn = hb.p ? strlen(hb.p) : 0;
    while (hn > 0 && hb.p[hn - 1] == ' ') hb.p[--hn] = 0;
    emit_indent(g_pre, g_indent); buf_puts(g_pre, hb.p ? hb.p : ""); buf_puts(g_pre, "\n");
    buf_puts(g_pre, rest.p);
    free(rest.p);
    buf_puts(b, cb.p ? cb.p : "");
  }
  else if (cb.p && emitted_nomethod_token(cb.p) &&
           whole_call_text(cb.p + 17)) {
    /* The call raises NoMethodError whatever the receiver holds (a method
       its class lacks). The raise stays outermost, with the nil test ahead
       of its message, so the text still diverges (text_diverges) and a
       value-position arm or a chain on it is coerced as the bare raise is:
       `({ test; raise; })` kept its sp_RbVal beside a String or a bool arm,
       and the C ternary did not build. */
    buf_printf(b, "sp_raise_nomethod(({ %s%.*s; }))", hb.p ? hb.p : "",
               (int)(strlen(cb.p) - 19), cb.p + 18);
  }
  else buf_printf(b, "({ %s%s; })", hb.p ? hb.p : "", cb.p ? cb.p : "");
  free(hb.p); free(cb.p);
  return 1;
}

/* Call id as a statement, behind its nil arm: the head goes where the
   statement's own prelude goes, ahead of what it hoists. 1 when it
   emitted. */
int emit_nil_target_stmt(Compiler *c, int id, Buf *b, int indent) {
  {
    Buf ob; memset(&ob, 0, sizeof ob);
    int done = emit_onum_nil_program_call(c, id, &ob, 1);
    if (done) { emit_indent(b, indent); buf_printf(b, "%s;\n", ob.p); }
    free(ob.p);
    if (done) return 1;
  }
  int cn = cplan_nil(c, id);
  TyKind srt = repr_as_ty(c, nt_ref(c->nt, id, "receiver"));
  if (cn == CN_ANSWER && ty_is_object(srt) && !class_is_exc_subclass(c, ty_object_class(srt)) &&
      cplan_has_method(c, id, ty_object_class(srt), nt_str(c->nt, id, "name"), 0) &&
      cplan_nil_answer_served(c, id)) {
    /* nil's answer is dropped here: the call runs for a non-nil receiver */
    Buf vb; memset(&vb, 0, sizeof vb);
    if (emit_nil_answer_call(c, id, &vb)) {
      emit_indent(b, indent);
      buf_printf(b, "(void)%s;\n", vb.p);
      free(vb.p);
      return 1;
    }
    free(vb.p);
  }
  if (cn == CN_PROGRAM) {
    Buf vb; memset(&vb, 0, sizeof vb);
    int done = emit_nil_program_call(c, id, &vb, 1);
    if (done) { emit_indent(b, indent); buf_printf(b, "%s;\n", vb.p); }
    free(vb.p);
    return done;
  }
  int test = cn == CN_RAISE;
  if (!test && (!poly_target_call(c, id) || nil_target_runs_in_call(c, id))) return 0;
  if (test && g_plan_check) cplan_served("nil-target");
  if (test && emit_nil_target_own(c, id, b, 1, indent)) return 1;
  Buf *db = g_pre ? g_pre : b;
  Buf lb; memset(&lb, 0, sizeof lb);
  emit_indent(&lb, g_pre ? g_indent : indent);
  int mark, held;
  emit_nil_target_head(c, id, db, lb.p ? lb.p : " ", test, &mark, &held);
  free(lb.p);
  int vt = test ? view_push_nil_tested(c, nt_ref(c->nt, id, "receiver"), 1) : -1;
  emit_stmt_inner(c, id, b, indent);
  if (test) view_pop(c, vt);
  nil_target_release(c, mark, held);
  return 1;
}

/* A call on a receiver that may be nil: an ivar's test under the release
   build's policy (ivar_nil_recv_guard). A local, a parameter, a global or a
   call's value is the plan's nil target (cplan_nil, #7444), which tests it
   from the nil fact, ahead of the call. */
int nil_recv_guard(Compiler *c, int id, int *recv_out) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || id == g_cg.fn.ivar_nil_guarded_id) return 0;
  if (nt_safe_nav(nt, id)) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || nil_answers_call(nm)) return 0;
  if (nt_kind(nt, recv) == NK_InstanceVariableReadNode) return ivar_nil_recv_guard(c, id, recv_out);
  /* (a receiver of statements in parentheses that ends in such an ivar read, `(f; @c)[k] = v`: the whole
     receiver, which the guard reads once into a temp, nil_guard_reads_once) */
  if (nt_kind(nt, recv) == NK_ParenthesesNode && nt_paren_single(nt, recv) == recv) {
    int pb = nt_ref(nt, recv, "body"), pn = 0;
    const int *ps = pb >= 0 && nt_kind(nt, pb) == NK_StatementsNode ? nt_arr(nt, pb, "body", &pn) : NULL;
    int last = pn > 0 ? ps[pn - 1] : -1;
    if (last < 0 || nt_kind(nt, last) != NK_InstanceVariableReadNode) return 0;
    if (cplan_nil(c, id) == CN_RAISE || view_nil_tested(c, last)) return 0;
    int iv = -1;
    if (!ivar_nil_guard_policy_of(c, id, last, &iv)) return 0;
    *recv_out = recv;
    return 1;
  }
  return 0;
}
/* Is receiver grecv a guard reads once into a temp (a call's result, or statements in parentheses), not again */
int nil_guard_reads_once(const NodeTable *nt, int grecv) {
  int r = nt_paren_single(nt, grecv);
  return nt_kind(nt, r) == NK_CallNode || nt_kind(nt, r) == NK_ParenthesesNode;
}
