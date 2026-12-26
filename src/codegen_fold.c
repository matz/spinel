#include "codegen_internal.h"
#include "implicit_calls.h"
#include "implied_calls.h"
#include "repr.h"
#include "call_plan.h"
#include "codegen_call_arms.h"
#include "value_pos.h"
#include <ctype.h>

/* Is a Method's wrapper (`__bam_N`) one of an operator's (`__bam_r <op>
   __bam_a`): its body's call is named by punctuation */
static int bam_wrapper_is_operator(Compiler *c, const Scope *m) {
  const NodeTable *nt = c->nt;
  int d = m->def_node, body = d >= 0 ? nt_ref(nt, d, "body") : -1;
  if (body >= 0 && nt_kind(nt, body) == NK_StatementsNode) {
    int n = 0; const int *st = nt_arr(nt, body, "body", &n);
    body = n ? st[n - 1] : -1;
  }
  /* the body branches on `&__bam_b` (desugar_builtin_method_obj): the call
     sits in each lane, the no-block lane's naming the operator as before */
  if (body >= 0 && nt_kind(nt, body) == NK_IfNode) {
    int sub = nt_ref(nt, body, "subsequent");
    int st2 = sub >= 0 ? nt_ref(nt, sub, "statements") : -1;
    if (st2 < 0) st2 = nt_ref(nt, body, "statements");
    if (st2 >= 0) {
      int n = 0; const int *st = nt_arr(nt, st2, "body", &n);
      body = n ? st[n - 1] : -1;
    }
  }
  const char *op = body >= 0 && nt_kind(nt, body) == NK_CallNode ? nt_str(nt, body, "name") : NULL;
  return op && op[0] && !(op[0] == '_' || (op[0] >= 'a' && op[0] <= 'z') || (op[0] >= 'A' && op[0] <= 'Z'));
}

/* An sp_oint / sp_ofloat expression where the dispatcher wants the node
   plain is unwrapped here (TypeError for nil); an oint consumer takes it
   as it is. */
/* The call a boxed receiver's arm re-enters (emit_face_arm) takes the
   answer as it is too: the arm boxes a nil as nil. */
CgFaceOint g_face_oint = { -1, 0 };   /* got: the oint's kind */
static int oint_kept(Compiler *c, int id, TyKind t) {
  if (id == g_face_oint.id) { if (t != TY_UNKNOWN) g_face_oint.got = t; return 1; }
  return repr_opt_producer(c, id);
}
static void oint_kept_open(Compiler *c, int id, TyKind t, Buf *b) { if (!oint_kept(c, id, t)) buf_printf(b, "%s(", oint_arg(t)); }
static void oint_kept_close(Compiler *c, int id, Buf *b) { if (!oint_kept(c, id, TY_UNKNOWN)) buf_puts(b, ")"); }
static void emit_seedless_fold_answer(Compiler *c, int id, TyKind et, int tn, int tacc, Buf *b);
/* The block's value, of kind t, can be nil: a `next` that answers nil, a
   tail with an oint form, or a tail whose value is nil (a call to a method
   that answers nil: `{ next e * 2 if c; done }`, where the value types as
   t from the `next`) */
static int bv_value_may_be_nil(Compiler *c, int block, TyKind t) {
  if (!oint_kind(t) || block < 0) return 0;
  int body = nt_ref(c->nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(c->nt, body, "body", &bn) : NULL;
  if (body >= 0 && block_jump_may_be_nil(c, body, VJ_NEXT)) return 1;
  return bn > 0 && (repr_opt_producer(c, bb[bn - 1]) || repr_as_ty(c, bb[bn - 1]) == TY_NIL);
}
/* Does an `ensure` run inside block body n (not inside a method, class or
   lambda written there)? A value the block answers through one sits in its
   temp while the ensure runs. */
static int bv_body_has_ensure(const NodeTable *nt, int n, int depth) {
  if (n < 0 || depth > 512) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_LambdaNode) return 0;
  if (k == NK_BeginNode && nt_ref(nt, n, "ensure_clause") >= 0) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (bv_body_has_ensure(nt, _ch, depth + 1)) return 1; }
  return 0;
}

/* The temp `_t<tmp>` of kind t that holds a block's value (its body is
   `body`) until the caller takes it is a GC root where the block has an
   `ensure`: the value can leave through it (a `next`, or the tail inside a
   begin), and the ensure runs, and can allocate, before the caller stores
   or uses it (emit_transform_hash_expr's next slot is rooted alike).
   Without one nothing runs in between, and a hot loop keeps its temp out
   of the root stack. Emits the root statement, or nothing; answers whether
   it emitted one. */
int emit_bv_root_h(Compiler *c, int body, TyKind t, int handle, int tmp, Buf *b) {
  if (!ty_gc_holds_refs(c, t) || !bv_body_has_ensure(c->nt, body, 0)) return 0;
  if (handle) emit_gc_root_tmp_h(c, t, 1, tmp, b);
  else emit_gc_root_tmp_refs(c, t, tmp, b);
  return 1;
}
int emit_bv_root(Compiler *c, int body, TyKind t, int tmp, Buf *b) {
  return emit_bv_root_h(c, body, t, 0, tmp, b);
}
/* emit_bv_root for block's temp, ending the declaration's line */
static void bv_root_tmp_h(Compiler *c, int block, TyKind t, int handle, int tmp, Buf *b) {
  int body = block >= 0 ? nt_ref(c->nt, block, "body") : -1;
  Buf r = {0};
  if (emit_bv_root_h(c, body, t, handle, tmp, &r)) { buf_puts(b, " "); buf_puts(b, r.p); }
  free(r.p);
  buf_puts(b, "\n");
}
static void bv_root_tmp(Compiler *c, int block, TyKind t, int tmp, Buf *b) {
  bv_root_tmp_h(c, block, t, 0, tmp, b);
}

/* Does a `next v` of the block (not one of a block nested in it) answer a
   boxed value, while its tail is a typed t? The block's value slot is then
   the box (#9300). */
static int bv_next_boxed_walk(Compiler *c, int n, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || depth > 64) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_callable_kind(k)) return 0;
  if (k == NK_NextNode) {
    int args = nt_ref(nt, n, "arguments"), an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an == 1 && repr_of(c, av[0]).kind == RK_BOXED) return 1;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (bv_next_boxed_walk(c, _ch, depth + 1)) return 1; }
  return 0;
}
static int bv_next_boxed(Compiler *c, int block, TyKind t) {
  if (block < 0 || t == TY_POLY) return 0;
  return bv_next_boxed_walk(c, nt_ref(c->nt, block, "body"), 0);
}
/* the step slots emit_iter_step_open declared as an oint (a ring: a slot
   is read back by its tail right after the step opened) */
static int g_oint_slots[32], g_oint_slot_n = 0;
static void oint_slot_mark(int slot) { g_oint_slots[g_oint_slot_n++ % 32] = slot; }
static int oint_slot_is(int slot) { for (int i = 0; i < 32; i++) if (g_oint_slots[i] == slot && slot) return 1; return 0; }
static TyKind iter_step_tail_ty(Compiler *c, const IterStep *st);
/* The value a collecting fold pushes is a plain C value (a temp, or a tail
   rendered plain): where nil_store_sfx chose the _nilable store (the tail
   can be nil), that store takes the value as its oint, never nil here (a
   nil raised where the tail was rendered). */
/* `text`, the value a collecting fold pushes, as the push entry `sfx` takes it: the String Array's `_e` entry
   its handle (the container row's hold, of either face), a nilable number its oint, any other as it is. */
static void emit_lifted(Compiler *c, Buf *b, const char *rk, const char *sfx, const char *text) {
  TyKind kt = array_kind_ty(rk);
  if (!sfx[0]) buf_puts(b, text);
  else if (typed_elem_is_handle(kt)) emit_typed_elem_hold(c, -1, kt, text, b);
  else buf_printf(b, "%s%s)", kt == TY_FLOAT_ARRAY ? "sp_ofloat_of(" : "sp_oint_of(", text);
}

int resolve_forwarded_block(Compiler *c, int block) {
  const NodeTable *nt = c->nt;
  if (block < 0) return block;
  NodeKind kind = nt_kind(nt, block);
  if (kind != NK_BlockArgumentNode) return block;
  int fwd_expr = nt_ref(nt, block, "expression");
  int forwards_param = 0;
  if (fwd_expr < 0) {
    forwards_param = 1;  /* anonymous `&` */
  }
  else if (g_cg.yield.block_param_name) {
    NodeKind fwd_type_k = nt_kind(nt, fwd_expr);
    if (fwd_type_k == NK_LocalVariableReadNode) {
      const char *en = nt_str(nt, fwd_expr, "name");
      forwards_param = en && sp_streq(en, g_cg.yield.block_param_name);
    }
  }
  /* g_block_id is -1 when the caller passed no block, so a forwarded nil block
     falls through to a NULL argument (the callee's own nil-check handles it). */
  return forwards_param ? g_cg.yield.block_id : block;
}

/* The value of a `&expr` block argument as the sp_Proc * a `&blk`
   parameter takes: a Proc as itself, a boxed value through
   sp_poly_to_block (nil is no block), a Method through its trampoline
   proc, and a native Curry through its Proc wrapper. Writes nothing and
   returns 0 for any other type. Each site that
   hands a block argument to a real `&blk` parameter goes through here;
   they each had the Proc arm alone and passed NULL for the rest, so the
   method ran without its block and the expression was never evaluated. */
int emit_block_arg_proc(Compiler *c, int fe, Buf *b) {
  Repr fr = repr_of(c, fe);
  TyKind t = fr.as_ty;
  /* A nil result means no block, as does a call that never returns (typed void). The expression producing it
     still runs. */
  if (ty_is_nil_or_void(t) && nt_kind(c->nt, fe) != NK_NilNode) {
    buf_puts(b, "((void)(");
    emit_expr_for_effect(c, fe, b);
    buf_puts(b, "), (sp_Proc *)NULL)");
    return 1;
  }
  if (t == TY_PROC) { emit_expr(c, fe, b); return 1; }
  if (fr.kind == RK_BOXED) {
    buf_puts(b, "sp_poly_to_block("); emit_boxed(c, fe, b); buf_puts(b, ")");
    return 1;
  }
  if (t == TY_CURRY) {
    buf_puts(b, "sp_curry_to_proc("); emit_expr(c, fe, b); buf_puts(b, ")");
    return 1;
  }
  if (t == TY_METHOD) {
    /* rooted across the proc's allocation, as Method#to_proc roots it */
    int tp = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_BoundMethod", fe, tp, " ", b);
    buf_printf(b, "sp_method_to_proc(_t%d); })", tp);
    return 1;
  }
  return 0;
}

/* A BlockArgumentNode that survives resolve_forwarded_block has no inline
   block to splice: it forwards a REAL proc -- a proc-valued expression
   (`&block` from a real-function body, e.g. a self-recursive block method;
   see emit_block_arg_proc), or the caller's own proc param via anonymous
   `&`. Write that proc expression (or NULL) into b and return 1; return 0
   when blk_node isn't that shape (a literal block, for emit_proc_literal).
   Mirrors the same branch in emit_cmethod_block_arg. */
/* A `&blk` or an anonymous `&` forwards the block of the body it is
   written in, which once that body is inlined is its caller's: the literal
   block or `&expr` the caller passed (resolve_forwarded_block), or the
   real proc the inline was handed in their place (`fw(&pr)`, a proc form's
   parameter, g_yield_proc_ref), which this answers when the node resolves
   to none (blk < 0 for a written blk0). */
const char *forwarded_real_proc(int blk0, int blk) {
  return blk0 >= 0 && blk < 0 ? g_cg.yield.proc_ref : NULL;
}

int emit_forwarded_proc_arg(Compiler *c, int blk_node, Buf *b) {
  const NodeTable *nt = c->nt;
  if (blk_node < 0) return 0;
  NodeKind k = nt_kind(nt, blk_node);
  if (k != NK_BlockArgumentNode) return 0;
  int fe = nt_ref(nt, blk_node, "expression");
  if (fe >= 0 && emit_block_arg_proc(c, fe, b)) return 1;
  if (fe < 0) {
    /* anonymous `&`: the BlockArgumentNode sits in the caller's body, so its
       scope is the caller -- forward that method's own proc param */
    Scope *caller = comp_scope_of(c, blk_node);
    if (caller && caller->blk_param && caller->blk_param[0] && !caller->yields) {
      buf_printf(b, "lv_%s", caller->blk_param);
      return 1;
    }
  }
  buf_puts(b, "NULL");
  return 1;
}

/* `, <proc>` after a call's receiver and arguments, when its callee `m`
   takes its block as a proc parameter: the block the call site gives, or
   NULL. A callee that yields takes none. */
void emit_callee_block_arg(Compiler *c, int id, const Scope *m, Buf *b) {
  if (m) emit_trailing_blk_arg(c, m, id, -1, b);
}

static void emit_method_call_plain(Compiler *c, int id, Buf *b, const CallPlan *plp) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  const CallPlan pl = *plp;
  int mi = -1;
  if (pl.send_fallback >= 0 || (pl.mi >= 0 && (pl.via == UC_TOP || pl.via == UC_SEND_BLIND || (cplan_root_reopen_owner(c, &pl) && c->scopes[pl.mi].class_id < 0)))) {
    mi = pl.send_fallback >= 0 ? pl.send_fallback : pl.mi;
    if (g_plan_check) cplan_served("emit_method_call");
  }
  /* a yielding method the call did not splice (its `&b` is a cell, a block of the body capturing it): the
     proc-form clone, which takes the block as its last parameter, is the function there is */
  int pfi = mi >= 0 && c->scopes[mi].yields ? scope_unspliced_fn(c, mi) : -1;
  if (pfi >= 0 && pfi != mi) {
    Buf cb = {0};
    mi = pfi;
    Scope *ks = &c->scopes[mi];
    nd_callee(c, id, mi, -1, 0);
    buf_printf(&cb, "%s(", mc_method(c, ks));
    emit_args_filled(c, mi, nt_ref(nt, id, "arguments"), "", &cb);
    if (ks->nparams > 0) buf_puts(&cb, ", ");
    int blk_node = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
    const char *fwd = forwarded_real_proc(nt_ref(nt, id, "block"), blk_node);
    if (blk_node >= 0) buf_printf(&cb, "_t%d", hoist_block_proc(c, blk_node));
    else buf_puts(&cb, fwd ? fwd : "NULL");
    buf_puts(&cb, ")");
    emit_pf_call_value(c, id, ks, cb.p, b);
    free(cb.p);
    return;
  }
  Scope *m = mi >= 0 ? &c->scopes[mi] : NULL;
  /* a top-level alias reaches the target's one function: hand it the spelled
     name for __callee__ (#3729) */
  if (m && m->name && !sp_streq(m->name, name) && scope_reads_callee(c, mi)) {
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, "sp_callee_name = ");
    emit_str_literal(g_pre, name);
    buf_puts(g_pre, ";\n");
  }
  /* a top-level alias resolves to the target's scope: emit ITS symbol, since
     the alias has no function of its own (#3730) */
  if (m) {
    nd_callee(c, id, mi, -1, 0);
    buf_printf(b, "%s(", mc_method(c, m));
    emit_args_filled(c, mi, nt_ref(nt, id, "arguments"), "", b);
  }
  else {
    if (g_plan_check)
      fprintf(stderr, "plan-check: cplan-fallback: emit_method_call node %d %s\n", id, name ? name : "?");
    buf_printf(b, "sp_%s(", mc_top(c, name));
    int argsNode = nt_ref(nt, id, "arguments");
    int argc = 0;
    const int *argv = argsNode >= 0 ? nt_arr(nt, argsNode, "arguments", &argc) : NULL;
    for (int i = 0; i < argc; i++) {
      if (i > 0) buf_puts(b, ", ");
      emit_expr(c, argv[i], b);
    }
  }
  /* pass &block as sp_Proc * when the callee has a blk_param and isn't inlined */
  if (m && m->blk_param && m->blk_param[0] && !m->yields) {
    /* A forwarded `&blk` can't be materialized directly by emit_proc_literal;
       resolve it to the caller's inlined block. Without this, forwarding `&blk`
       into a callee that keeps a real proc param (e.g. one that nil-checks the
       block) is rejected as "proc literal without a block". */
    int blk0 = nt_ref(nt, id, "block");
    int blk_node = resolve_forwarded_block(c, blk0);
    /* ...or, inside a body inlined for a caller that handed it a real
       proc (`fw(&pr)`), to that proc: it passed NULL */
    const char *fwd = forwarded_real_proc(blk0, blk_node);
    int wrote_args = m->nparams > 0;
    if (wrote_args) buf_puts(b, ", ");
    if (blk_node >= 0) {
      buf_printf(b, "_t%d", hoist_block_proc(c, blk_node));
    }
    else if (fwd) buf_puts(b, fwd);
    else {
      buf_puts(b, "NULL");
    }
  }
  buf_puts(b, ")");
}

void emit_method_call(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  if (nt_str(nt, id, "vis_enforce") && emit_vis_refusal(c, id, b)) return;
  /* the target is the call's plan (call_plan.c): a top-level def, reached
     bare, through a retargeted send, or on an explicit receiver it is open to.
     A plan of another kind does not serve this site; the fallback path emits
     the by-name symbol with raw positional arguments and reports
     cplan-fallback under --plan-check. */
  const CallPlan pl = cplan_user(c, id);
  Buf ref_priv = {0}, ref_prot = {0};
  const LocalVar *g = emit_vis_cell_guard_pair(c, id, &pl, &ref_priv, &ref_prot);
  if (g) {
    Buf call = {0};
    emit_method_call_plain(c, id, &call, &pl);
    int is_void = pl.mi >= 0 && method_is_void(&c->scopes[pl.mi]);
    buf_puts(b, "("); emit_vis_cell_eq(c, g, SP_VIS_PRIVATE, b);
    buf_printf(b, is_void ? " ? (void)(%s) : " : " ? %s : ", ref_priv.p);
    emit_vis_cell_eq(c, g, SP_VIS_PROTECTED, b);
    buf_printf(b, is_void ? " ? (void)(%s) : (void)(%s))" : " ? %s : %s)", ref_prot.p, call.p);
    free(call.p); free(ref_priv.p); free(ref_prot.p);
    return;
  }
  emit_method_call_plain(c, id, b, &pl);
}

/* The walk being bound reads a typed Integer-valued hash whose values may
   be nil (hash_vals_nullable of its receiver, DESIGN.md D3b-ii): its values
   are read with their nil (_vget) and handed on as the slot takes them.
   Set by each walk's entry point before it binds. */
static int g_hash_vnil = 0;
#define HASH_VNIL_OF(c, id) (g_hash_vnil = hash_vals_nullable((c), nt_ref((c)->nt, (id), "receiver")))
/* entry `ti`'s value of `_t<tr>` read with its nil, handed to a slot that
   is an oint as is, boxed as boxed, else unwrapped (a param the analysis
   did not mark fails loudly) */
static void hash_vnil_val(Buf *o, const char *hn, int tr, int ti, int slot_o, int boxed) {
  buf_printf(o, "%ssp_%sHash_vget(_t%d, _t%d->order[_t%d])%s",
             slot_o ? "" : boxed ? "sp_box_oint(" : "sp_oint_arg(", hn, tr, tr, ti, slot_o ? "" : ")");
}
/* Emit, into g_pre after the caller's `<lhs> = `, the rest of the statement
   binding a hash block's first parameter to entry `ti` of `_t<trecv>`: the
   boxed [k, v] pair when `pair`, else the key or the value per `is_key`. */
static void emit_hash_p0_rhs(Compiler *c, Repr hr, const char *hn,
                             int trecv, int ti, int pair, int is_key, int slot_o) {
  TyKind kt = hr.key, vt = hr.val;
  if (pair) {
    int tpp = ++g_tmp;
    buf_puts(g_pre, "({ "); emit_root_new(g_pre, "sp_PolyArray", tpp, " ");
    if (repr_hash_is(hr, TY_POLY, TY_POLY)) {
      buf_printf(g_pre, "sp_PolyArray_push(_t%d, _t%d->keys[_t%d->order[_t%d]]); ", tpp, trecv, trecv, ti);
      buf_printf(g_pre, "sp_PolyArray_push(_t%d, _t%d->vals[_t%d->order[_t%d]]); ", tpp, trecv, trecv, ti);
    }
    else {
      char kx[96], vx[128];
      snprintf(kx, sizeof kx, "_t%d->order[_t%d]", trecv, ti);
      snprintf(vx, sizeof vx, "sp_%sHash_get%s(_t%d, _t%d->order[_t%d])", hn, typed_elem_store_sfx(hr.as_ty),
               trecv, trecv, ti);
      Buf bk; memset(&bk, 0, sizeof bk); emit_boxed_text(c, kt, kx, &bk);
      Buf bv; memset(&bv, 0, sizeof bv);
      if (g_hash_vnil && oint_kind(vt)) hash_vnil_val(&bv, hn, trecv, ti, 0, 1);
      /* (a Hash that holds the handle boxes the handle, elem_held) */
      else emit_held_boxed_text(c, typed_elem_held(hr.as_ty), vx, &bv);
      buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s); sp_PolyArray_push(_t%d, %s); ",
                 tpp, bk.p ? bk.p : "sp_box_nil()", tpp, bv.p ? bv.p : "sp_box_nil()");
      free(bk.p); free(bv.p);
    }
    buf_printf(g_pre, "sp_box_poly_array(_t%d); });\n", tpp);
  }
  else if (is_key) {
    if (repr_hash_is(hr, TY_POLY, TY_POLY))
      buf_printf(g_pre, "_t%d->keys[_t%d->order[_t%d]];\n", trecv, trecv, ti);
    /* (a key parameter that holds its nil beside the value, one the block writes nil: the key lifted) */
    else if (slot_o && oint_kind(kt))
      buf_printf(g_pre, "%s(_t%d->order[_t%d]);\n", oint_of(kt), trecv, ti);
    else
      buf_printf(g_pre, "_t%d->order[_t%d];\n", trecv, ti);
  }
  else {
    if (repr_hash_is(hr, TY_POLY, TY_POLY))
      buf_printf(g_pre, "_t%d->vals[_t%d->order[_t%d]];\n", trecv, trecv, ti);
    else if (g_hash_vnil && oint_kind(vt)) { hash_vnil_val(g_pre, hn, trecv, ti, slot_o, 0); buf_puts(g_pre, ";\n"); }
    else
      buf_printf(g_pre, "sp_%sHash_get(_t%d, _t%d->order[_t%d]);\n", hn, trecv, trecv, ti);
  }
}

/* Does a hash block's parameter slot lv hold a String handle where the
   Hash hands it a String (`actual`)? the rule's
   handle; without it a mutable String (one a caller appends to after a
   `[]=` it feeds stores it). Either way the plain String is wrapped, not
   bound as it is. */
static int hash_param_handle(Compiler *c, LocalVar *lv, TyKind actual) {
  return lv && actual == TY_STRING && repr_of_slot(c, lv).handle;
}
/* Bind a hash-iteration block's parameters to C locals for entry `ti` of the
   materialized hash temp `_t<trecv>` (held as hr, runtime cname hn), emit the
   block's leading statements into g_pre at g_indent+1, evaluate its final
   expression, then restore every temporary shadow-type and rename change.
   Returns the final expression's text (caller frees) and its inferred type via
   *out_bret. `p0_solo_is_value` selects map-style single-parameter binding (the
   lone parameter receives the value) over select-style (it receives the key).
   The caller emits the loop header and consumes the returned text; this routine
   owns the intricate |k, v| binding shared by every hash block walk. */
/* a caller of emit_hash_block_eval that tests the value's nil asks for an
   Integer or Float value that can be nil to be held as its oint; the eval
   answers whether it did */
static int g_hbe_want_oint = 0, g_hbe_oint = 0;
static char *emit_hash_block_eval(Compiler *c, int block, Repr hr, const char *hn,
                                  int trecv, int ti, int p0_solo_is_value, TyKind *out_bret) {
  const NodeTable *nt = c->nt;
  TyKind kt = hr.key, vt = hr.val;
  const char *p0_orig = block_param_name(c, block, 0);
  const char *p1_orig = block_param_name(c, block, 1);
  const char *p0 = p0_orig ? rename_local(p0_orig) : NULL;
  const char *p1 = p1_orig ? rename_local(p1_orig) : NULL;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;

  Scope *pscope = comp_scope_of(c, block);
  /* p0 is the key if 2 params; solo it binds by mode: 0 = key (Hash-specific
     methods yield k, v), 1 = value, 2 = the boxed [k, v] pair (Enumerable
     methods yield the pair as ONE argument). */
  TyKind p0_actual = p1_orig ? kt
                   : p0_solo_is_value == 2 ? TY_POLY
                   : p0_solo_is_value ? vt : kt;   /* mode 0 solo READS the key: type it so */
  TyKind p1_actual = vt;
  LocalVar *p0_lv = p0_orig ? scope_local(pscope, p0_orig) : NULL;
  LocalVar *p1_lv = p1_orig ? scope_local(pscope, p1_orig) : NULL;
  Repr p0_r = p0_lv ? repr_of_slot(c, p0_lv) : (Repr){ .as_ty = TY_UNKNOWN };
  Repr p1_r = p1_lv ? repr_of_slot(c, p1_lv) : (Repr){ .as_ty = TY_UNKNOWN };
  TyKind p0_decl = p0_r.as_ty;
  TyKind p1_decl = p1_r.as_ty;
  /* a parameter whose slot is a String handle binds a fresh handle over the
     key or value it is handed (each key is the Hash's own frozen copy), not
     a String shadow the handle's reads cannot take */
  int hb0 = hash_param_handle(c, p0_lv, p0_actual) && !(!p1_orig && p0_solo_is_value == 2);
  int hb1 = hash_param_handle(c, p1_lv, p1_actual);
  int ns0 = !hb0 && p0_orig && p0_actual != TY_UNKNOWN && p0_decl != TY_UNKNOWN && (p0_decl != p0_actual || p0_r.handle);
  int ns1 = !hb1 && p1_orig && p1_actual != TY_UNKNOWN && p1_decl != TY_UNKNOWN && (p1_decl != p1_actual || p1_r.handle);
  /* (not a boxed value parameter the body writes, `|k, v| v = 1 if c`: the
     write lands in its slot, which takes the value boxed, bx1) */
  int bx1 = ns1 && p1_decl == TY_POLY && !repr_hash_is(hr, TY_POLY, TY_POLY) &&
            subtree_writes_var(c, block, p1_orig, VW_LOCAL);
  if (bx1) ns1 = 0;
  int st0 = -1, sri0 = -1, srn0 = 0; char *sro0 = NULL;
  int st1 = -1, sri1 = -1, srn1 = 0; char *sro1 = NULL;
  /* p0 reads the key for a 2-param block, or for select-style solo binding. */
  int p0_is_key = p1_orig || !p0_solo_is_value;

  if (p0_orig) {
    emit_indent(g_pre, g_indent + 1);
    if (ns0) {
      int h0 = (p0_actual == TY_STRING);
      st0 = ++g_tmp; emit_repr_ctype(c, repr_rendered(c, p0_actual, h0), g_pre);
      buf_printf(g_pre, " lv__bp%d = ", st0);
      if (h0 && p0_is_key)
        buf_printf(g_pre, "sp_String_key_handle(_t%d->order[_t%d]);\n", trecv, ti);
      else if (h0)
        buf_printf(g_pre, "%ssp_%sHash_get%s(_t%d, _t%d->order[_t%d])%s;\n",
                   typed_elem_is_handle(hr.as_ty) ? "" : "sp_strface_h_bytes(",
                   hn, typed_elem_store_sfx(hr.as_ty), trecv, trecv, ti,
                   typed_elem_is_handle(hr.as_ty) ? "" : ")");
      else
        emit_hash_p0_rhs(c, hr, hn, trecv, ti, !p1_orig && p0_solo_is_value == 2, p0_is_key, 0);
      for (int ri = 0; ri < g_ren.n; ri++) {
        if (sp_streq(g_ren.from[ri].p, p0_orig)) {
          sri0 = ri; sro0 = sp_xstrdup(g_ren.to[ri].p);
          buf_setf(&g_ren.to[ri], "_bp%d", st0); break;
        }
      }
      if (sri0 < 0) { sri0 = g_ren.n; srn0 = 1;
        ren_push(p0_orig, "_bp%d", st0);
      }
    }
    else if (hb0) {
      char src[160];
      /* (a value of a Hash that holds the handle is the handle) */
      int w0_h = !p0_is_key && typed_elem_is_handle(hr.as_ty);
      if (p0_is_key) snprintf(src, sizeof src, "_t%d->order[_t%d]", trecv, ti);
      else snprintf(src, sizeof src, "sp_%sHash_get%s(_t%d, _t%d->order[_t%d])", hn, typed_elem_store_sfx(hr.as_ty),
                    trecv, trecv, ti);
      buf_printf(g_pre, "lv_%s = ", p0);
      emit_strbuf_param_bind_h(c, p0_lv, TY_STRING, w0_h, src, g_pre);
      buf_puts(g_pre, ";\n");
    }
    else {
      buf_printf(g_pre, "lv_%s = ", p0);
      emit_hash_p0_rhs(c, hr, hn, trecv, ti, !p1_orig && p0_solo_is_value == 2, p0_is_key, p0_lv && slot_is_oint(p0_lv));
    }
  }
  if (p1_orig) {
    emit_indent(g_pre, g_indent + 1);
    if (ns1) {
      int h1 = (p1_actual == TY_STRING);
      st1 = ++g_tmp; emit_repr_ctype(c, repr_rendered(c, p1_actual, h1), g_pre);
      if (repr_hash_is(hr, TY_POLY, TY_POLY))
        buf_printf(g_pre, " lv__bp%d = _t%d->vals[_t%d->order[_t%d]];\n", st1, trecv, trecv, ti);
      else if (h1)
        buf_printf(g_pre, " lv__bp%d = %ssp_%sHash_get%s(_t%d, _t%d->order[_t%d])%s;\n",
                   st1, typed_elem_is_handle(hr.as_ty) ? "" : "sp_strface_h_bytes(",
                   hn, typed_elem_store_sfx(hr.as_ty), trecv, trecv, ti,
                   typed_elem_is_handle(hr.as_ty) ? "" : ")");
      else
        buf_printf(g_pre, " lv__bp%d = sp_%sHash_get(_t%d, _t%d->order[_t%d]);\n", st1, hn, trecv, trecv, ti);
      for (int ri = 0; ri < g_ren.n; ri++) {
        if (sp_streq(g_ren.from[ri].p, p1_orig)) {
          sri1 = ri; sro1 = sp_xstrdup(g_ren.to[ri].p);
          buf_setf(&g_ren.to[ri], "_bp%d", st1); break;
        }
      }
      if (sri1 < 0) { sri1 = g_ren.n; srn1 = 1;
        ren_push(p1_orig, "_bp%d", st1);
      }
    }
    else if (hb1) {
      char src[160];
      snprintf(src, sizeof src, "sp_%sHash_get%s(_t%d, _t%d->order[_t%d])", hn, typed_elem_store_sfx(hr.as_ty),
               trecv, trecv, ti);
      buf_printf(g_pre, "lv_%s = ", p1);
      /* (a value of a Hash that holds the handle is the handle) */
      emit_strbuf_param_bind_h(c, p1_lv, TY_STRING, typed_elem_is_handle(hr.as_ty), src, g_pre);
      buf_puts(g_pre, ";\n");
    }
    else if (bx1) {
      Buf vb = {0};
      buf_printf(&vb, "sp_%sHash_get%s(_t%d, _t%d->order[_t%d])", hn, typed_elem_store_sfx(hr.as_ty), trecv, trecv, ti);
      buf_printf(g_pre, "lv_%s = ", p1);
      emit_boxed_repr(c, repr_rendered(c, p1_actual, typed_elem_is_handle(hr.as_ty)), vb.p, g_pre);
      buf_puts(g_pre, ";\n");
      free(vb.p);
    }
    else {
      if (repr_hash_is(hr, TY_POLY, TY_POLY))
        buf_printf(g_pre, "lv_%s = _t%d->vals[_t%d->order[_t%d]];\n", p1, trecv, trecv, ti);
      /* a value param whose slot holds its nil (another site binds it a
         nil) takes the value lifted */
      else if (g_hash_vnil && oint_kind(vt)) {
        buf_printf(g_pre, "lv_%s = ", p1);
        hash_vnil_val(g_pre, hn, trecv, ti, p1_lv && slot_is_oint(p1_lv), 0);
        buf_puts(g_pre, ";\n");
      }
      else if (p1_lv && slot_is_oint(p1_lv) && oint_kind(vt))
        buf_printf(g_pre, "lv_%s = %s(sp_%sHash_get(_t%d, _t%d->order[_t%d]));\n", p1, oint_of(vt), hn, trecv, trecv, ti);
      else
        buf_printf(g_pre, "lv_%s = sp_%sHash_get(_t%d, _t%d->order[_t%d]);\n", p1, hn, trecv, trecv, ti);
    }
  }
  ArmBinding binding = hash_block_binding(c, block, hr.as_ty, p0_solo_is_value);
  int view = view_push_binding(c, block, &binding, bb, bn);
  TyKind bret = (bb && bn > 0) ? repr_as_ty(c, bb[bn - 1]) : TY_UNKNOWN;
  /* A value-carrying next widens the block value past the tail, so the temp is
     boxed when a next yields a different type than the tail expression. */
  TyKind bnt = ie_block_break_next_ty(c, body);
  if (bnt != TY_UNKNOWN) bret = (bret == TY_UNKNOWN) ? bnt : ty_unify(bret, bnt);
  /* (a tail call no type answers, a method its receiver lacks, is the boxed nil its NoMethodError's raise
     stands in, emit_missing_value: not the parameter's type) */
  if (bret == TY_UNKNOWN && bnt == TY_UNKNOWN && bb && bn > 0 && nt_kind(nt, bb[bn - 1]) == NK_CallNode) bret = TY_POLY;
  if (bret == TY_UNKNOWN) bret = (ns1 ? p1_actual : p0_actual);
  /* Collect the block's value next-aware into a temp: a tail or interior
     `next <v>` assigns the temp and falls through to the caller's collection
     rather than dropping the entry as a bare continue would. */
  int tvv = ++g_tmp; char tvvb[24]; snprintf(tvvb, sizeof tvvb, "_t%d", tvv);
  /* a block that always yields nil has TY_NIL/TY_VOID element type, which has
     no C storage (emit_ctype -> void); collect it as a boxed poly nil (#2343). */
  int want_poly = (bret == TY_POLY || bret == TY_NIL || bret == TY_VOID);
  /* an Integer or Float value that can be nil, where the caller asked (the
     request is this call's: a Hash iterator in the body makes its own) */
  int vo = g_hbe_want_oint && oint_kind(bret) && bb && bn > 0 &&
           (repr_has_opt(c, bb[bn - 1]) || bv_value_may_be_nil(c, block, bret));
  g_hbe_want_oint = 0;
  emit_indent(g_pre, g_indent + 1);
  /* rooted where an `ensure` can run before the store (bv_root_tmp) */
  if (want_poly) { buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();", tvv); bv_root_tmp(c, block, TY_POLY, tvv, g_pre); }
  else if (vo) buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(bret), tvv, oint_nil(bret));
  else { emit_ctype(c, bret, g_pre); buf_printf(g_pre, " _t%d = %s;", tvv, default_value_from_compiler(c, bret)); bv_root_tmp(c, block, bret, tvv, g_pre); }
  /* (one representation: the slot is the bytes face, bret above; a `next` or
     a tail that reads as the handle is stored as its bytes) */
  BvDest bv = vo ? (BvDest){ .ty = bret, .oint = 1 }
            : (!want_poly && bret == TY_STRING) ? (BvDest){ .ty = TY_STRING }
            : BV_DEST_DEFAULT;
  emit_block_value_into(c, block, tvvb, want_poly, bv, g_indent + 1);
  /* (answered after the body: a Hash map or select in it read and cleared
     the flag, and the caller took this oint slot for a plain number) */
  g_hbe_oint = vo;
  if (view >= 0) view_pop(c, view);
  if (sri1 >= 0) { if (srn1) g_ren.n = sri1; else buf_setf(&g_ren.to[sri1], "%s", sro1); }
  free(sro1);
  if (sri0 >= 0) { if (srn0) g_ren.n = sri0; else buf_setf(&g_ren.to[sri0], "%s", sro0); }
  free(sro0);
  if (out_bret) *out_bret = bret;
  Buf rv; memset(&rv, 0, sizeof rv); buf_puts(&rv, tvvb); return rv.p;
}

static void emit_pre_rooted_recv(Compiler *c, int recv, TyKind rt, int t) {
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
  buf_printf(g_pre, " _t%d = ", t); buf_puts(g_pre, rb.p ? rb.p : ""); buf_puts(g_pre, ";\n"); free(rb.p);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", t);
}

/* These methods yield the original pairs even when a block changes the source. */
static int emit_hash_snapshot_walk(Compiler *c, TyKind rt, int th, int ti, int block, int needs_snapshot) {
  const NodeTable *nt = c->nt;
  if (needs_snapshot || rt == TY_POLY_POLY_HASH || g_cgp.uses_threads || g_cgp.uses_traps || g_cgp.uses_finalizers ||
      !subtree_code_is_pure_read(c, nt_ref(nt, block, "body")) ||
      subtree_has_side_effect(c, nt_ref(nt, block, "parameters"))) {
    const char *hn = ty_hash_cname(rt);
    int copy = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_%sHash *_t%d = sp_%sHash_dup(_t%d); SP_GC_ROOT(_t%d);\n", hn, copy, hn, th, copy);
    th = copy;
  }
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < SP_HLEN(_t%d); _t%d++) {\n", ti, ti, th, ti);
  return th;
}

/* Save a yielded entry across a block that may delete or change it. */
static int emit_hash_yield_key(Compiler *c, Repr hr, int th, int ti) {
  int tk = ++g_tmp;
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "__auto_type _t%d = %s;", tk, hash_order_key(hr.as_ty, th, ti));
  emit_operand_root(c, hr.key, 0, tk, g_pre);
  buf_puts(g_pre, "\n");
  return tk;
}

static int emit_hash_yield_value(Compiler *c, Repr hr, int th, int ti, int vn) {
  int tv = ++g_tmp;
  const char *src = vn ? hash_order_oval(hr.as_ty, th, ti) : hash_order_val(hr.as_ty, th, ti);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "__auto_type _t%d = %s;", tv, src);
  emit_operand_root(c, typed_elem_held(hr.as_ty), typed_elem_is_handle(hr.as_ty), tv, g_pre);
  buf_puts(g_pre, "\n");
  return tv;
}

/* hash.map / collect { |k, v| ... } as an expression -> an array of the block
   values, built via a loop over the hash entries in the statement prelude. */
int emit_hash_collect_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  /* A `&b` that forwards the enclosing method's block parameter resolves to
     the caller's literal block, exactly as the array collect path resolves
     it: without that these arms saw a BlockArgumentNode with no body, all
     declined, and every Hash iterator reached through a forwarding method
     raised NoMethodError at run time. */
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  TyIterShape shp = ty_iter_shape(name);
  int is_sel = shp == TY_ITER_SELECT;
  int is_rej = shp == TY_ITER_REJECT;
  int is_map = shp == TY_ITER_MAP;
  if (!is_map && !is_sel && !is_rej) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  const char *hn = ty_hash_cname(rt);
  if (!hn) return 0;
  int body = nt_ref(nt, block, "body");
  int bn = 0; if (body >= 0) nt_arr(nt, body, "body", &bn);
  if (bn < 1) return 0;

  int trecv = ++g_tmp, tres = ++g_tmp, ti = ++g_tmp;
  /* The loop below reads this temp's `len` as its bound on every turn and
     takes the entry out of it on every yield, and the block between two
     turns allocates. A receiver with no other holder -- the hash a method
     call returned -- is rooted here, as the Hash sort_by, sum and group_by
     hoists in this file already were. */
  emit_pre_rooted_recv(c, recv, rt, trecv);

  if (is_sel || is_rej) {
    /* select/reject: produce a same-type hash with matching pairs */
    emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
    buf_printf(g_pre, " _t%d = sp_%sHash_new();\n", tres, hn);
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tres);
    int source = emit_hash_snapshot_walk(c, rt, trecv, ti, block, 0);
    int vn = oint_kind(rr.val) && hash_vals_nullable(c, recv);
    int tk = emit_hash_yield_key(c, rr, source, ti);
    int tv = emit_hash_yield_value(c, rr, source, ti, vn);
    /* the type of the temp the block's value is collected into: the tail's,
       or boxed when a `next` or `break` in the block widens it */
    TyKind bvt2 = TY_UNKNOWN;
    g_hbe_want_oint = 1;
    HASH_VNIL_OF(c, id);
    char *vb = emit_hash_block_eval(c, block, rr, hn, source, ti, 0, &bvt2);
    g_hbe_want_oint = 0;
    int vb_o = g_hbe_oint; g_hbe_oint = 0;
    emit_indent(g_pre, g_indent + 1);
    /* Ruby truthiness on the block's value. A boxed one -- the block calls a
       Proc held as the hash value, so its result is only known at run time --
       is a struct, and `!(struct)` does not compile at all (#3426). Read from
       the tail alone, a breaking block's boxed temp was tested raw. */
    {
      /* A body whose value IS nil types VOID/NIL, which is neither a boxed
         value to ask sp_poly_truthy about nor a scalar to test -- `select
         { nil }` did not compile. It is statically FALSY, so the pair is
         dropped (kept, for reject); the body still runs, for its effects. */
      if (ty_is_nil_or_void(bvt2))
        buf_printf(g_pre, "if (((void)(%s), %d)) { ", vb ? vb : "0", is_rej ? 1 : 0);
      else if (ty_is_untyped(bvt2))
        buf_printf(g_pre, "if (%ssp_poly_truthy(%s)) { ", is_rej ? "!" : "", vb ? vb : "sp_box_nil()");
      /* a plain Integer or Float holds no nil (it is out of band) and 0
         is truthy: Ruby's truthiness, not C's */
      else if ((ty_is_int_or_float(bvt2)) && vb_o)
        buf_printf(g_pre, "if (%s(%s).nil) { ", is_rej ? "" : "!", vb);
      else if (ty_is_int_or_float(bvt2))
        buf_printf(g_pre, "if (((void)(%s), %d)) { ", vb ? vb : "0", is_rej ? 0 : 1);
      else {
        buf_printf(g_pre, "if (%s", is_rej ? "!" : "");
        emit_slot_truthy(bvt2, vb ? vb : "0", g_pre);
        buf_puts(g_pre, ") { ");
      }
    }
    free(vb);
    emit_elem_entry(g_pre, 1, rt, hn, vn ? "oset" : "set", "");
    buf_printf(g_pre, "(_t%d, _t%d, _t%d); }\n", tres, tk, tv);
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  }
  else {
    /* map: produce a result array */
    Repr resr = repr_of(c, id);
    int res_poly = resr.elem == TY_POLY;
    const char *rk = res_poly ? "Poly" : array_kind(resr.as_ty);
    if (!rk) return 0;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new();\n", rk, tres, rk);
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tres);
    int mark = emit_hash_walk_begin(rt, trecv, ti, g_pre, g_indent);
    TyKind bret;
    HASH_VNIL_OF(c, id);
    const char *sfx = nil_store_sfx(c, rk, NIL_STORE_BOXED);
    /* a value that can be nil, read from a hash whose values may be (D3b-ii),
       or a block's own nil (a nil tail beside a `next v`), is collected as
       its oint into an array that takes nils: held as a plain number, the
       nil went in as 0 */
    g_hbe_want_oint = sfx[0] != 0;
    char *vb = emit_hash_block_eval(c, block, rr, hn, trecv, ti, block_param_name(c, block, 1) ? 1 : 2, &bret);
    g_hbe_want_oint = 0;
    int vb_o = g_hbe_oint; g_hbe_oint = 0;
    emit_indent(g_pre, g_indent + 1);
    const char *psfx = array_push_sfx(rk, sfx);
    emit_elem_entry(g_pre, 0, array_kind_ty(rk), rk, "push", sfx); buf_printf(g_pre, "(_t%d, ", tres);
    if (vb_o) buf_puts(g_pre, vb);
    else if (res_poly && bret != TY_POLY) {
      Buf bx; memset(&bx, 0, sizeof bx);
      emit_boxed_text(c, bret, vb ? vb : "", &bx);
      buf_puts(g_pre, bx.p ? bx.p : ""); free(bx.p);
    }
    /* a number array takes a boxed block value with its nil, a plain one as never nil */
    else if (sfx[0] && bret == TY_POLY) buf_printf(g_pre, "%s(%s)", sp_streq(rk, "Float") ? "sp_unbox_ofloat" : "sp_unbox_oint", vb ? vb : "sp_box_nil()");
    else emit_lifted(c, g_pre, rk, psfx, vb ? vb : "");
    buf_puts(g_pre, ");\n"); free(vb);
    emit_hash_walk_end(mark, g_pre, g_indent);
  }
  buf_printf(b, "_t%d", tres);
  return 1;
}

/* Root both boxed fields of an entry through the block. */
static void emit_hash_boxed_pair(Compiler *c, Repr hr, int th, int ti, int vn, int tk, int tv) {
  Buf key = {0}, value = {0};
  emit_hash_key_boxed(c, hr.key, hash_order_key(hr.as_ty, th, ti), &key);
  if (vn) buf_printf(&value, "sp_box_oint(%s)", hash_order_oval(hr.as_ty, th, ti));
  else emit_held_boxed_text(c, typed_elem_held(hr.as_ty), hash_order_val(hr.as_ty, th, ti), &value);
  emit_indent(g_pre, g_indent + 1);
  emit_root_rbval(g_pre, tk, key.p, "\n");
  emit_indent(g_pre, g_indent + 1);
  emit_root_rbval(g_pre, tv, value.p, "\n");
  free(key.p);
  free(value.p);
}

/* hash.min_by / max_by / find / detect { |k, v| ... } -> the winning [k, v]
   pair, or nil when no entry qualifies. Emitted as prelude statements that
   produce a result temp, like the collect walk. */
static int emit_hash_reduce_search_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  int argc = 0; { int ar = nt_ref(nt, id, "arguments"); if (ar >= 0) nt_arr(nt, ar, "arguments", &argc); }
  int is_min = sp_streq(name, "min_by"), is_max = sp_streq(name, "max_by");
  int is_find = is_find_alias(name);
  if ((!is_min && !is_max && !is_find) || argc != 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  const char *hn = ty_hash_cname(rt);
  if (!hn) return 0;
  int body = nt_ref(nt, block, "body");
  int bn = 0; if (body >= 0) nt_arr(nt, body, "body", &bn);
  if (bn < 1) return 0;

  int trecv = ++g_tmp, tres = ++g_tmp, ti = ++g_tmp, tbest = ++g_tmp, twin = ++g_tmp;
  emit_pre_rooted_recv(c, recv, rt, trecv);
  emit_indent(g_pre, g_indent); emit_root_ptr(g_pre, "sp_PolyArray", tres, NULL, "\n");
  int tk = ++g_tmp, tv = ++g_tmp, twk = ++g_tmp, twv = ++g_tmp;
  /* Keep the winning pair through later yields, which may delete it. */
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_bool _t%d = FALSE;\n", twin);
  emit_indent(g_pre, g_indent); emit_root_rbval(g_pre, twk, NULL, "\n");
  emit_indent(g_pre, g_indent); emit_root_rbval(g_pre, twv, NULL, "\n");
  if (is_min || is_max) {
    emit_indent(g_pre, g_indent);
    /* The best-so-far block value is held across allocating iterations, so it
       must be rooted; SP_GC_ROOT_RBVAL roots by address, so the later
       reassignment is tracked without a re-root. Seed it nil so the root scan
       sees a valid value before the first assignment. */
    buf_printf(g_pre, "sp_RbVal _bk%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_bk%d);\n", tbest, tbest);
  }
  int mark = emit_hash_walk_begin(rt, trecv, ti, g_pre, g_indent);
  emit_hash_boxed_pair(c, rr, trecv, ti, oint_kind(rr.val) && hash_vals_nullable(c, recv), tk, tv);
  TyKind bret;
  HASH_VNIL_OF(c, id);
  char *vb = emit_hash_block_eval(c, block, rr, hn, trecv, ti, block_param_name(c, block, 1) ? 0 : 2, &bret);
  if (is_find) {
    emit_indent(g_pre, g_indent + 1);
    /* a nil block value types VOID/NIL: statically falsy, so no entry ever
       wins -- but the body still runs, for its effects (see select above) */
    if (ty_is_nil_or_void(bret))
      buf_printf(g_pre, "if (((void)(%s), 0)) {\n", vb ? vb : "0");
    else if (bret == TY_POLY)
      buf_printf(g_pre, "if (sp_poly_truthy(%s)) {\n", vb ? vb : "sp_box_nil()");
    else
      buf_printf(g_pre, "if (%s) {\n", vb ? vb : "0");
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "_t%d = TRUE; _t%d = _t%d; _t%d = _t%d; break;\n", twin, twk, tk, twv, tv);
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
  }
  else {
    /* box the block's value so any comparable type sorts uniformly */
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_RbVal _kv%d = ", ti);
    if (bret == TY_POLY) buf_puts(g_pre, vb ? vb : "sp_box_nil()");
    else { Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, bret, vb ? vb : "", &bx);
           buf_puts(g_pre, bx.p ? bx.p : "sp_box_nil()"); free(bx.p); }
    buf_puts(g_pre, ";\n");
    emit_indent(g_pre, g_indent + 1);
    /* the ORDERING entry, not the Comparable operator: a key that is always
       nil ties everywhere, so every entry keeps the first (#4006) */
    buf_printf(g_pre, "if (!_t%d || sp_poly_order_%s(_kv%d, _bk%d)) {\n",
               twin, is_min ? "lt" : "gt", ti, tbest);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "_t%d = TRUE; _t%d = _t%d; _t%d = _t%d; _bk%d = _kv%d;\n", twin, twk, tk, twv, tv, tbest, ti);
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
  }
  free(vb);
  emit_hash_walk_end(mark, g_pre, g_indent);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "if (_t%d) {\n", twin);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "_t%d = sp_PolyArray_new(); sp_PolyArray_push(_t%d, _t%d); sp_PolyArray_push(_t%d, _t%d);\n",
             tres, tres, twk, tres, twv);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  buf_printf(b, "_t%d", tres);
  return 1;
}

/* Can two sort_by keys of kind `kt` (the block's tail `tail`) fail to
   compare? Keys of one kind that always do -- Strings, Symbols, Rationals,
   Bignums, Integers that are never nil -- sort unchecked; any other kind
   can meet a key its `<=>` answers nil for (a mixed or boxed key, nil, a
   Float NaN, true against false, an Array holding such), and takes the
   checked sort, which raises CRuby's ArgumentError for the pair. */
static int sort_key_may_fail(Compiler *c, TyKind kt, int tail) {
  if (kt == TY_STRING || kt == TY_SYMBOL || kt == TY_RATIONAL || kt == TY_BIGINT) return 0;
  if (kt == TY_INT) return tail >= 0 && repr_nil_scalar(c, tail, TY_INT);
  return 1;
}

/* hash.sort_by { |k, v| ... } -> the [k, v] pairs ordered by the block's value.
   Builds [sort_key, pair] tuples in the prelude, then sorts and projects them. */
static int emit_hash_sort_by_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!sp_streq(name, "sort_by")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  const char *hn = ty_hash_cname(rt);
  if (!hn) return 0;
  int body = nt_ref(nt, block, "body");
  int bn = 0; if (body >= 0) nt_arr(nt, body, "body", &bn);
  if (bn < 1) return 0;

  int trecv = ++g_tmp, ttmp = ++g_tmp, ti = ++g_tmp, tup = ++g_tmp, tpair = ++g_tmp;
  emit_pre_rooted_recv(c, recv, rt, trecv);
  emit_indent(g_pre, g_indent);
  emit_root_new(g_pre, "sp_PolyArray", ttmp, "\n");
  int mark = emit_hash_walk_begin(rt, trecv, ti, g_pre, g_indent);
  int tk = ++g_tmp, tv = ++g_tmp;
  emit_hash_boxed_pair(c, rr, trecv, ti, oint_kind(rr.val) && hash_vals_nullable(c, recv), tk, tv);
  TyKind bret;
  /* The tuple is made before the block runs: the block's value is a temp
     whose own root ends with the block (a new Array, a String), and the
     tuple's allocation after it freed it before the push took it. */
  emit_indent(g_pre, g_indent + 1);
  emit_root_new(g_pre, "sp_PolyArray", tup, "\n");
  HASH_VNIL_OF(c, id);
  char *vb = emit_hash_block_eval(c, block, rr, hn, trecv, ti, block_param_name(c, block, 1) ? 0 : 2, &bret);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, ", tup);
  if (bret == TY_POLY) buf_puts(g_pre, vb ? vb : "sp_box_nil()");
  else { Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, bret, vb ? vb : "", &bx);
         buf_puts(g_pre, bx.p ? bx.p : "sp_box_nil()"); free(bx.p); }
  buf_puts(g_pre, ");\n");
  free(vb);
  emit_indent(g_pre, g_indent + 1);
  emit_root_new(g_pre, "sp_PolyArray", tpair, "\n");
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, _t%d); sp_PolyArray_push(_t%d, _t%d);\n", tpair, tk, tpair, tv);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d));\n", tup, tpair);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d));\n", ttmp, tup);
  emit_hash_walk_end(mark, g_pre, g_indent);
  int bl = 0; const int *bbody = nt_arr(nt, body, "body", &bl);
  buf_printf(b, "sp_PolyArray_sort_by_first%s(_t%d)", sort_key_may_fail(c, bret, bbody[bl - 1]) ? "_ck" : "", ttmp);
  return 1;
}

/* hash.sum(init) / count / all? / any? { |k, v| ... } -> a scalar reduction.
   sum folds the block values as Enumerable#sum does (sp_sum_step); count tallies truthy
   results; all?/any? short-circuit to a boolean. */
static int emit_hash_reduce_scalar_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  int is_sum = sp_streq(name, "sum"), is_count = sp_streq(name, "count");
  int is_all = sp_streq(name, "all?"), is_any = sp_streq(name, "any?");
  int is_none = sp_streq(name, "none?"), is_one = sp_streq(name, "one?");
  if (!is_sum && !is_count && !is_all && !is_any && !is_none && !is_one) return 0;
  int argc = 0; { int ar = nt_ref(nt, id, "arguments"); if (ar >= 0) nt_arr(nt, ar, "arguments", &argc); }
  if (is_sum ? argc > 1 : argc != 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  const char *hn = ty_hash_cname(rt);
  if (!hn) return 0;
  /* a Hash reopen's own method of the name is the call's target, as the
     inference takes it (an_reopen_owner): its call takes the block */
  if (an_reopen_owner(c, id, CORE_HASH) >= 0) return 0;
  int body = nt_ref(nt, block, "body");
  int bn = 0; if (body >= 0) nt_arr(nt, body, "body", &bn);
  if (bn < 1) return 0;

  int sum_init = -1;
  if (is_sum && argc == 1) {
    int ar = nt_ref(nt, id, "arguments"); int an = 0;
    const int *aa = ar >= 0 ? nt_arr(nt, ar, "arguments", &an) : NULL;
    if (aa && an >= 1) sum_init = aa[0];
  }

  int trecv = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp;
  emit_pre_rooted_recv(c, recv, rt, trecv);
  /* The initial value is rendered into a side buffer FIRST, the way the
     receiver above is. Written straight into g_pre it landed in the middle of
     the line being built there: an empty array literal needs construction
     statements, and those hoist into g_pre too, so `sum([]) { }` emitted
     `sp_RbVal _t2 = sp_box_nullable_obj((void *)(  sp_PolyArray *_t7 = ...;`
     and the program did not compile (#4289). Rendering first puts the hoists
     ahead of the line instead of inside it. */
  Buf sib; memset(&sib, 0, sizeof sib);
  if (is_sum && sum_init >= 0) emit_boxed(c, sum_init, &sib);
  emit_indent(g_pre, g_indent);
  if (is_sum) {
    buf_printf(g_pre, "sp_RbVal _t%d = ", tacc);
    if (sum_init >= 0) buf_puts(g_pre, sib.p ? sib.p : "sp_box_nil()");
    else buf_puts(g_pre, "sp_box_int(0)");
    buf_puts(g_pre, ";\n");
    /* the block's values folded as Enumerable#sum folds them (sp_sum_step) */
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_SumState _t%dS; sp_sum_init(&_t%dS, _t%d); SP_GC_ROOT_RBVAL(_t%dS.acc);\n", tacc, tacc, tacc, tacc);
  }
  else if (is_count || is_one)
    buf_printf(g_pre, "sp_int _t%d = 0;\n", tacc);   /* one? tallies, checks == 1 */
  else
    buf_printf(g_pre, "sp_bool _t%d = %s;\n", tacc, (is_all || is_none) ? "TRUE" : "FALSE");
  free(sib.p);

  int mark = emit_hash_walk_begin(rt, trecv, ti, g_pre, g_indent);
  TyKind bret;
  HASH_VNIL_OF(c, id);
  char *vb = emit_hash_block_eval(c, block, rr, hn, trecv, ti, block_param_name(c, block, 1) ? 0 : 2, &bret);
  if (is_sum) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_sum_step(&_t%dS, ", tacc);
    if (bret == TY_POLY) buf_puts(g_pre, vb ? vb : "sp_box_nil()");
    else { Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, bret, vb ? vb : "", &bx);
           buf_puts(g_pre, bx.p ? bx.p : "sp_box_nil()"); free(bx.p); }
    buf_puts(g_pre, ");\n");
  }
  else {
    /* truthiness of the block result, formatted into a dynamic Buf so a long
       boxed expression can never be silently truncated */
    Buf cond; memset(&cond, 0, sizeof cond);
    if (bret == TY_BOOL) buf_printf(&cond, "(%s)", vb ? vb : "0");
    else if (bret == TY_POLY) buf_printf(&cond, "sp_poly_truthy(%s)", vb ? vb : "sp_box_nil()");
    else { Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, bret, vb ? vb : "", &bx);
           buf_printf(&cond, "sp_poly_truthy(%s)", bx.p ? bx.p : "sp_box_nil()"); free(bx.p); }
    const char *cs = cond.p ? cond.p : "0";
    emit_indent(g_pre, g_indent + 1);
    if (is_count || is_one) buf_printf(g_pre, "if (%s) _t%d++;\n", cs, tacc);  /* one?: tally, break >1 below */
    else if (is_all) buf_printf(g_pre, "if (!(%s)) { _t%d = FALSE; break; }\n", cs, tacc);
    else if (is_none) buf_printf(g_pre, "if (%s) { _t%d = FALSE; break; }\n", cs, tacc);
    else buf_printf(g_pre, "if (%s) { _t%d = TRUE; break; }\n", cs, tacc);
    if (is_one) { emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "if (_t%d > 1) break;\n", tacc); }
    free(cond.p);
  }
  free(vb);
  emit_hash_walk_end(mark, g_pre, g_indent);
  if (is_one) buf_printf(b, "(_t%d == 1)", tacc);
  else if (is_sum) buf_printf(b, "sp_sum_result(&_t%dS)", tacc);
  else buf_printf(b, "_t%d", tacc);
  return 1;
}


/* hash.transform_keys { |k| nk } / transform_values { |v| nv }: rebuild the
   hash applying the block to every key (or value), keeping the other half.
   Returns 1 if handled. */
int emit_transform_hash_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!name || (!sp_streq(name, "transform_keys") && !sp_streq(name, "transform_values"))) return 0;
  int keys = sp_streq(name, "transform_keys");
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  const char *shn = ty_hash_cname(rt);
  if (!shn) return 0;
  /* desugar_reduce_proc_arg gives a Proc, lambda or Method block argument a
     block that calls it; any other `&expr` has no body to inline, and read
     as an empty block every value became nil */
  /* A proc handed on that no literal stands for -- a method's own `&block`
     whose caller is not known here (super into Hash#transform_keys from a
     Hash subclass's override) -- is called per pair at run time, into a Hash
     of any keys and values; nil, it is the enumerator form, which the call's
     type does not take, so it raises as a missing block does */
  if (nt_kind(nt, block) == NK_BlockArgumentNode && nt_ref(nt, block, "expression") >= 0 &&
      repr_as_ty(c, nt_ref(nt, block, "expression")) == TY_PROC) {
    Repr pdr = repr_of(c, id);
    if (pdr.as_ty == TY_POLY_POLY_HASH || pdr.kind == RK_BOXED) {
      int th = ++g_tmp, tp = ++g_tmp, tr = ++g_tmp, tn = ++g_tmp, ti = ++g_tmp, tk = ++g_tmp, tv = ++g_tmp;
      buf_puts(b, "({ "); emit_root_boxed_node(c, recv, th, " ", b);
      emit_root_boxed_node(c, nt_ref(nt, block, "expression"), tp, "", b);
      buf_printf(b, " if (_t%d.tag == SP_TAG_NIL) sp_raise_cls(\"LocalJumpError\", \"no block given (yield)\");", tp);
      buf_puts(b, " "); emit_root_new(b, "sp_PolyPolyHash", tr, "");
      if (!keys) {
        int src = ++g_tmp;
        buf_puts(b, " ");
        emit_root_rbvalf(b, src, "", "sp_box_obj(sp_%sHash_dup(_t%d.v.p), %s)", shn, th, hash_box_cls(rt));
        th = src;
      }
      buf_printf(b, " sp_int _t%d = sp_poly_length(_t%d);", tn, th);
      buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) {", ti, ti, tn, ti);
      buf_printf(b, " sp_RbVal _t%d, _t%d; sp_poly_hash_pair(_t%d, _t%d, &_t%d, &_t%d);", tk, tv, th, ti, tk, tv);
      buf_printf(b, " _sp_proc_poly_args[0] = _t%d; sp_int _sl[1] = { sp_poly_slot_i(_t%d) };", keys ? tk : tv, keys ? tk : tv);
      buf_printf(b, " sp_RbVal _nx = sp_poly_callable_call(_t%d, 1, _sl);", tp);
      if (keys) buf_printf(b, " sp_PolyPolyHash_set(_t%d, _nx, _t%d); }", tr, tv);
      else buf_printf(b, " sp_PolyPolyHash_set(_t%d, _t%d, _nx); }", tr, tk);
      if (pdr.as_ty == TY_POLY_POLY_HASH) buf_printf(b, " _t%d; })", tr);
      else buf_printf(b, " sp_box_obj(_t%d, SP_BUILTIN_POLY_POLY_HASH); })", tr);
      return 1;
    }
  }
  if (nt_kind(nt, block) == NK_BlockArgumentNode) {
    char msg[256];
    snprintf(msg, sizeof msg, "%s with this block argument (pass a block, or a Proc, lambda or Method held in a variable)",
             name);
    unsupported(c, id, msg);
    buf_puts(b, "NULL");
    return 1;
  }
  Repr dr = repr_of(c, id);
  TyKind dt = dr.as_ty;
  const char *dhn = ty_hash_cname(dt);
  /* a call typed boxed (a dispatch's builtin arm asks this way): build the
     Hash of any keys and values, and box it */
  if (!dhn && dr.kind == RK_BOXED) {
    Buf hb; memset(&hb, 0, sizeof hb);
    int v = view_push(c, id, TY_POLY_POLY_HASH);
    int ok = emit_transform_hash_expr(c, id, &hb);
    view_pop(c, v);
    if (ok) emit_boxed_text(c, TY_POLY_POLY_HASH, hb.p ? hb.p : "NULL", b);
    free(hb.p);
    return ok;
  }
  if (!dhn) return 0;
  const char *p0_orig = block_param_name(c, block, 0);
  const char *p0 = p0_orig ? rename_local(p0_orig) : NULL;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  /* Empty block: transform_values { } → all values become nil (keep key set) */
  if (bn < 1) {
    if (keys) return 0;
    int ts2 = ++g_tmp, td2 = ++g_tmp, ti2 = ++g_tmp, tk2 = ++g_tmp;
    Buf rb2; memset(&rb2, 0, sizeof rb2); emit_expr(c, recv, &rb2);
    emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
    buf_printf(g_pre, " _t%d = ", ts2); buf_puts(g_pre, rb2.p ? rb2.p : ""); buf_puts(g_pre, ";\n"); free(rb2.p);
    /* rooted for the walk: the entry count below is re-read from this temp
       on every turn and the block can allocate */
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", ts2);
    emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
    buf_printf(g_pre, " _t%d = sp_%sHash_new(); SP_GC_ROOT(_t%d);\n", td2, shn, td2);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < SP_HLEN(_t%d); _t%d++) {\n", ti2, ti2, ts2, ti2);
    emit_indent(g_pre, g_indent + 1); emit_ctype(c, rr.key, g_pre);
    if (repr_hash_is(rr, TY_POLY, TY_POLY))
      buf_printf(g_pre, " _t%d = _t%d->keys[_t%d->order[_t%d]];\n", tk2, ts2, ts2, ti2);
    else
      buf_printf(g_pre, " _t%d = _t%d->order[_t%d];\n", tk2, ts2, ti2);
    emit_indent(g_pre, g_indent + 1);
    { TyKind vt2 = rr.val;
      const char *nil_v = (vt2 == TY_INT) ? "sp_oint_arg(sp_oint_nil())" :
                          (vt2 == TY_POLY) ? "sp_box_nil()" : "NULL";
      /* a result whose values may be nil keeps them (DESIGN.md D3b-ii) */
      if (vt2 == TY_INT && hash_vals_nullable(c, id)) buf_printf(g_pre, "sp_%sHash_set_nil(_t%d, _t%d);\n", shn, td2, tk2);
      else { emit_elem_entry(g_pre, 1, rr.as_ty, shn, "set", ""); buf_printf(g_pre, "(_t%d, _t%d, %s);\n", td2, tk2, nil_v); } }
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
    buf_printf(b, "_t%d", td2);
    return 1;
  }
  TyKind skt = rr.key, svt = rr.val;
  TyKind dvt = dr.val;
  /* When the scope declares v as TY_POLY but the hash has typed (non-poly) values,
     box the value on assignment so the poly variable receives sp_RbVal. */
  Scope *pscope_tv = comp_scope_of(c, block);
  LocalVar *p0_lv_tv = p0_orig ? scope_local(pscope_tv, p0_orig) : NULL;
  TyKind p0_scope_ty = p0_lv_tv ? p0_lv_tv->type : TY_UNKNOWN;
  int needs_box_assign = (p0_scope_ty == TY_POLY && (!keys ? svt != TY_POLY : skt != TY_POLY));
  int ts = ++g_tmp, td = ++g_tmp, ti = ++g_tmp;
  /* DESIGN.md D3b-ii: the source's values may be nil (svn), the result's may
     be nil (dvn): the values are read and stored with their nil */
  int svn = oint_kind(svt) && hash_vals_nullable(c, recv);
  int dvn = oint_kind(dr.val) && hash_vals_nullable(c, id);
  emit_pre_rooted_recv(c, recv, rt, ts);  /* recv preludes flush to g_pre first */
  emit_indent(g_pre, g_indent); emit_ctype(c, dt, g_pre); buf_printf(g_pre, " _t%d = sp_%sHash_new(); SP_GC_ROOT(_t%d);\n", td, dhn, td);
  int mark = 0;
  if (keys) mark = emit_hash_walk_begin(rt, ts, ti, g_pre, g_indent);
  else ts = emit_hash_snapshot_walk(c, rt, ts, ti, block, dt == TY_POLY_POLY_HASH || block_param_name(c, block, 1));
  int tk = emit_hash_yield_key(c, rr, ts, ti);
  int tv = keys ? emit_hash_yield_value(c, rr, ts, ti, svn) : 0;
  if (p0) {
    emit_indent(g_pre, g_indent + 1);
    if (repr_of_slot(c, p0_lv_tv).handle) {
      /* A shared parameter takes the key or value through its handle
         representation, as the other hash block walks bind it. */
      char src[128];
      if (keys) snprintf(src, sizeof src, "_t%d", tk);
      else snprintf(src, sizeof src, "sp_%sHash_get%s(_t%d, _t%d)", shn, typed_elem_store_sfx(rr.as_ty), ts, tk);
      buf_printf(g_pre, "lv_%s = ", p0);
      /* (a value of a Hash that holds the handle is the handle) */
      emit_strbuf_param_bind_h(c, p0_lv_tv, keys ? skt : typed_elem_held(rr.as_ty),
                               !keys && typed_elem_is_handle(rr.as_ty),
                               src, g_pre);
      buf_puts(g_pre, ";\n");
    }
    else if (keys) {
      if (needs_box_assign) {
        Buf bx; memset(&bx, 0, sizeof bx); char gk[64]; snprintf(gk, sizeof gk, "_t%d", tk);
        emit_boxed_text(c, skt, gk, &bx);
        buf_printf(g_pre, "lv_%s = %s;\n", p0, bx.p ? bx.p : ""); free(bx.p);
      }
      else buf_printf(g_pre, "lv_%s = _t%d;\n", p0, tk);
    }
    else {
      if (svn) {
        /* the value with its nil, as the param's slot takes it */
        int so = p0_lv_tv && slot_is_oint(p0_lv_tv);
        buf_printf(g_pre, "lv_%s = %ssp_%sHash_vget(_t%d, _t%d)%s;\n", p0,
                   so ? "" : needs_box_assign ? "sp_box_oint(" : "sp_oint_arg(", shn, ts, tk, so ? "" : ")");
      }
      else if (needs_box_assign) {
        char gv[128]; snprintf(gv, sizeof gv, "sp_%sHash_get%s(_t%d, _t%d)", shn, typed_elem_store_sfx(rr.as_ty), ts, tk);
        Buf bx; memset(&bx, 0, sizeof bx);
        /* (a Hash that holds the handle boxes the handle, elem_held) */
        emit_held_boxed_text(c, typed_elem_held(rr.as_ty), gv, &bx);
        buf_printf(g_pre, "lv_%s = %s;\n", p0, bx.p ? bx.p : ""); free(bx.p);
      }
      else buf_printf(g_pre, "lv_%s = sp_%sHash_get(_t%d, _t%d);\n", p0, shn, ts, tk);
    }
  }
  /* A block of two or more parameters takes the one key or value apart, as
     CRuby's yield of one value does: an Array spreads, and an object of the
     program's through its to_ary (emit_autosplat_params) */
  {
    int nps = 0; while (block_param_name(c, block, nps)) nps++;
    if (nps >= 2 && !block_param_is_multi(c, block, 0)) {
      char gv[160];
      Buf bx = {0};
      if (keys) {
        snprintf(gv, sizeof gv, "_t%d", tk);
        emit_boxed_text(c, skt, gv, &bx);
      }
      else if (svn) {
        snprintf(gv, sizeof gv, "sp_box_oint(sp_%sHash_vget(_t%d, _t%d))", shn, ts, tk);
        buf_puts(&bx, gv);
      }
      else {
        snprintf(gv, sizeof gv, "sp_%sHash_get%s(_t%d, _t%d)", shn, typed_elem_store_sfx(rr.as_ty), ts, tk);
        emit_held_boxed_text(c, typed_elem_held(rr.as_ty), gv, &bx);
      }
      int te = ++g_tmp;
      emit_indent(g_pre, g_indent + 1);
      emit_root_rbval(g_pre, te, bx.p, "\n");
      free(bx.p);
      emit_autosplat_params(c, block, nps, te, g_indent + 1);
    }
  }
  TyKind bret = block_value_join_ty(c, body, repr_as_ty(c, bb[bn - 1]));
  Buf vb; memset(&vb, 0, sizeof vb);
  /* the block's value carries its nil into a result whose values may be nil:
     an oint-formed value is emitted as its oint, a boxed one unboxed with it */
  int lastv = bb[bn - 1];
  int has_next = vp_first_jump(c->nt, body, VJ_NEXT) >= 0;
  /* A boxed destination takes a String handle or an optional numeric
     result through ordinary boxing, including a value supplied by next. */
  TyKind result_slot = keys ? dr.key : dr.val;
  int box_result = result_slot == TY_POLY &&
                   (ty_is_string(bret) ||
                    (oint_kind(bret) && (has_next || repr_has_opt(c, lastv))));
  int oset_v = !keys && dvn && dr.val == TY_INT &&
               (has_next || bret != TY_INT || repr_has_opt(c, lastv));
  int hold_v = !keys && !oset_v && dvt == TY_STRING && typed_elem_is_handle(dt);
  int value_oint = oset_v && (bret == TY_INT || bret == TY_NIL);
  /* a `next <v>` answers for this pair: the body writes a slot and the
     set below reads it, where the bare `continue` of a tail read skipped
     the set and dropped the pair */
  if (has_next) {
    int tv = ++g_tmp;
    char dst[32]; snprintf(dst, sizeof dst, "_t%d", tv);
    if (box_result || (oset_v && !value_oint)) bret = TY_POLY;
    emit_indent(g_pre, g_indent + 1);
    BvDest bv = BV_DEST_DEFAULT;
    if (value_oint) {
      bret = TY_INT;
      buf_printf(g_pre, "sp_oint %s = sp_oint_nil();", dst);
      bv = (BvDest){ .ty = TY_INT, .oint = 1 };
    }
    else if (hold_v && !ty_is_untyped(bret)) {
      buf_printf(g_pre, "sp_String *%s = NULL;", dst);
      bv = (BvDest){ .ty = TY_STRING, .handle = 1 };
    }
    else {
      emit_ctype(c, bret, g_pre);
      buf_printf(g_pre, " %s = %s;", dst, bret == TY_POLY ? "sp_box_nil()" : default_value_from_compiler(c, bret));
    }
    /* A valued next keeps this slot live while its ensure clauses run. */
    if (hold_v && !ty_is_untyped(bret)) {
      buf_puts(g_pre, " ");
      emit_gc_root_tmp_h(c, TY_STRING, 1, tv, g_pre);
    }
    else if (ty_gc_holds_refs(c, bret)) {
      buf_puts(g_pre, " ");
      emit_gc_root_tmp_refs(c, bret, tv, g_pre);
    }
    buf_puts(g_pre, "\n");
    emit_block_value_into(c, block, dst, bret == TY_POLY, bv, g_indent + 1);
    buf_puts(&vb, dst);
  }
  else {
    emit_iter_step_lead(c, body, bn - 1, g_pre, g_indent + 1);
    int save = g_indent; g_indent++;
    if (value_oint) { emit_oint_expr(c, lastv, TY_INT, &vb); bret = TY_INT; }
    else if (box_result || oset_v) { emit_boxed(c, lastv, &vb); bret = TY_POLY; }
    else if (hold_v && !ty_is_untyped(bret)) emit_strbuf_handle_of(c, bb[bn - 1], &vb);
    else emit_expr(c, bb[bn - 1], &vb);
    g_indent = save;
  }
  TyKind dkt = dr.key;
  /* the value stored carries its nil: the source's (transform_keys) or the
     block's (an oint-formed or boxed result, transform_values) */
  int oset_k = keys && svn && dvn && dr.val == svt;
  /* the value a transform_keys copies, or a transform_values stores, is the destination's: its row's entry */
  emit_indent(g_pre, g_indent + 1);
  emit_elem_entry(g_pre, 1, dt, dhn, oset_k || oset_v ? "oset" : "set", "");
  buf_printf(g_pre, "(_t%d, ", td);
  if (keys) {
    /* new key = block result; unbox if block returned poly but key type is typed */
    const char *vbp = vb.p ? vb.p : "0";
    if (dkt == TY_POLY && !ty_is_untyped(bret)) {
      /* PolyPoly destination: box the typed new key */
      Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, bret, vbp, &bx);
      buf_puts(g_pre, bx.p ? bx.p : ""); free(bx.p);
    }
    else if (dkt == TY_STRING && (ty_is_untyped(bret)))
      buf_printf(g_pre, "sp_poly_to_s(%s)", vbp);
    else if (dkt == TY_INT && (ty_is_untyped(bret)))
      buf_printf(g_pre, "sp_poly_to_i(%s)", vbp);
    else
      buf_puts(g_pre, vbp);
    buf_puts(g_pre, ", ");
    if (dvt == TY_POLY && svt != TY_POLY) {
      if (svn) buf_printf(g_pre, "sp_box_oint(_t%d)", tv);
      else {
        char src[32]; snprintf(src, sizeof src, "_t%d", tv);
        emit_held_boxed_text(c, typed_elem_held(rt), src, g_pre);
      }
    }
    else if (svn && !oset_k) buf_printf(g_pre, "sp_oint_arg(_t%d)", tv);
    else buf_printf(g_pre, "_t%d", tv);
  }
  else {
    /* key carried over; new value = block result (box/unbox to match dest type) */
    /* When the block result forced a poly-valued dest hash (no concrete
       (key, result) variant, e.g. Int-key + Float value -> PolyPoly), the
       carried-over concrete key must be boxed for the poly-keyed set (#3173). */
    if (dkt == TY_POLY && skt != TY_POLY) {
      Buf bx; memset(&bx, 0, sizeof bx); char gk[64]; snprintf(gk, sizeof gk, "_t%d", tk);
      emit_boxed_text(c, skt, gk, &bx);
      buf_printf(g_pre, "%s, ", bx.p ? bx.p : ""); free(bx.p);
    }
    else buf_printf(g_pre, "_t%d, ", tk);
    if (hold_v) {   /* the block's String, held as the handle the Hash stores */
      if (ty_is_untyped(bret)) buf_printf(g_pre, "sp_poly_hval_e(%s)", vb.p ? vb.p : "sp_box_nil()");
      else buf_puts(g_pre, vb.p ? vb.p : "(sp_String *)NULL");
    }
    else if (dvt == TY_POLY && bret != TY_POLY) {
      Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, bret, vb.p ? vb.p : "", &bx);
      buf_puts(g_pre, bx.p ? bx.p : ""); free(bx.p);
    }
    else if (dvt == TY_INT && (ty_is_untyped(bret))) {
      buf_printf(g_pre, "%s(%s)", oset_v ? "sp_poly_hval_oi" : "sp_poly_hval_i", vb.p ? vb.p : "sp_box_nil()");
    }
    else buf_puts(g_pre, vb.p ? vb.p : "0");
  }
  buf_puts(g_pre, ");\n"); free(vb.p);
  if (keys) emit_hash_walk_end(mark, g_pre, g_indent);
  else { emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n"); }
  buf_printf(b, "_t%d", td);
  return 1;
}

/* (lo..hi).bsearch { |x| cond } in find-minimum mode: binary search for the
   smallest member where the block is truthy, or nil (an sp_oint / sp_ofloat)
   when none qualifies. Loop in the statement prelude; value is the result.
   Returns 1 if handled. */
int emit_bsearch_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!name || !sp_streq(name, "bsearch")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  /* the parameter is bound through emit_iter_param_assign: it is poly when
     the block is shared with other arms (a boxed receiver's face switch),
     and the probe is boxed into it */
  const char *p0_orig = block_param_name(c, block, 0);
  const char *p0 = p0_orig ? rename_local(p0_orig) : NULL;
  char pv[24];
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return 0;
  /* Float-range bsearch: a range literal with a float bound cannot ride the
     sp_int sp_Range, so bisect the float interval directly (CRuby find-minimum
     over the reals, a fixed ~100-iteration halving to double precision). The
     block is truthy at/after the answer, falsy before. */
  /* an Integer begin with a Float end, (1..2.5), is bisected over the
     doubles as well: CRuby treats a Range with either bound a Float so */
  if (recv >= 0 && ((repr_as_ty(c, recv) == TY_RANGE &&
                     (range_float_begin(c, recv) || range_lit_float_end(c, recv) >= 0)) ||
                    repr_as_ty(c, recv) == TY_FLOAT_RANGE)) {
    int rn9 = range_lit_node(c, recv);
    int rleft = rn9 >= 0 ? nt_ref(nt, rn9, "left") : -1;
    int rright = rn9 >= 0 ? nt_ref(nt, rn9, "right") : -1;
    TyKind blt9 = rleft >= 0 ? repr_as_ty(c, rleft) : TY_NIL;
    TyKind brt9 = rright >= 0 ? repr_as_ty(c, rright) : TY_NIL;
    /* a Float range held where no literal can be seen (a captured or
       re-assigned variable, a call's answer) bisects its run-time bounds;
       so does one whose literal's bounds are boxed (a boxed range's Float
       arm, which reads the range the box holds) */
    int bnum9 = (blt9 == TY_NIL || blt9 == TY_INT || blt9 == TY_FLOAT) &&
                (brt9 == TY_NIL || brt9 == TY_INT || brt9 == TY_FLOAT);
    int fvar = (rn9 < 0 || !bnum9) && repr_as_ty(c, recv) == TY_FLOAT_RANGE;
    if (rn9 < 0 && !fvar) return 0;
    /* A half-open Float range (..2.5), (1.5..): CRuby bisects the doubles
       themselves, in the order of their bit patterns (sp_f2key), so an
       infinite bound is a bound like any other. Its answer is the least
       double the block accepts (find-minimum), or one the block answers 0
       for (find-any), else nil. */
    /* CRuby bisects the doubles themselves, in the order of their bit
       patterns (sp_f2key), with range.c's BSEARCH: strictly between the key
       below the first and the key past the last (the last itself when the
       end is excluded), a true answer kept and searching down, a number
       find-any (zero is the answer), nil or false searching up. A missing
       bound is an infinity. */
    if (!fvar && !((blt9 == TY_NIL || blt9 == TY_INT || blt9 == TY_FLOAT) &&
                   (brt9 == TY_NIL || brt9 == TY_INT || brt9 == TY_FLOAT)))
      return 0;
    int klo = ++g_tmp, khi = ++g_tmp, fres = ++g_tmp, fsat = ++g_tmp, kmid = ++g_tmp;
    int fx = ++g_tmp, ffound = ++g_tmp, fsm = ++g_tmp;
    if (fvar) {
      int tfr = ++g_tmp;
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_FloatRange _t%d = ", tfr); emit_expr(c, recv, g_pre); buf_puts(g_pre, ";\n");
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "int64_t _t%d = sp_f2key(_t%d.first) - 1;\n", klo, tfr);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "int64_t _t%d = sp_f2key(_t%d.last) + (_t%d.excl ? 0 : 1);\n", khi, tfr, tfr);
    }
    else {
      int excl = nt_range_excl(nt, rn9);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "int64_t _t%d = sp_f2key(", klo);
      if (blt9 == TY_NIL) { if (rleft >= 0) { buf_puts(g_pre, "((void)("); emit_expr_for_effect(c, rleft, g_pre); buf_puts(g_pre, "), -HUGE_VAL)"); } else buf_puts(g_pre, "-HUGE_VAL"); }
      else emit_float_expr(c, rleft, g_pre);
      buf_puts(g_pre, ") - 1;\n");
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "int64_t _t%d = sp_f2key(", khi);
      if (brt9 == TY_NIL) { if (rright >= 0) { buf_puts(g_pre, "((void)("); emit_expr_for_effect(c, rright, g_pre); buf_puts(g_pre, "), HUGE_VAL)"); } else buf_puts(g_pre, "HUGE_VAL"); }
      else emit_float_expr(c, rright, g_pre);
      buf_printf(g_pre, ")%s;\n", excl ? "" : " + 1");
    }
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_ofloat _t%d = sp_ofloat_nil(), _t%d = sp_ofloat_nil(); int _t%d = 0, _t%d = 0;\n",
               fres, fsat, ffound, fsm);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "while (_t%d + 1 < _t%d) {\n", klo, khi);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "int64_t _t%d = sp_bsearch_key_mid(_t%d, _t%d);\n", kmid, klo, khi);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_float _t%d = sp_key2f(_t%d);\n", fx, kmid);
    if (p0) { snprintf(pv, sizeof pv, "_t%d", fx); emit_iter_param_assign(c, block, p0_orig, p0, TY_FLOAT, pv, g_pre, g_indent + 1); }
    IterStep st; emit_iter_step_open(c, block, 1, g_indent + 1, &st);
    int save = g_indent; g_indent++;
    Buf cb; memset(&cb, 0, sizeof cb);
    emit_iter_step_tail(c, &st, &cb); g_indent = save;
    int fv = ++g_tmp, fsa = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_RbVal _t%d = %s; int _t%d;\n", fv, cb.p ? cb.p : "sp_box_nil()", fsa);
    free(cb.p);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (sp_bsearch_answer(_t%d, &_t%d, &_t%d)) { _t%d = sp_ofloat_of(_t%d); _t%d = 1; break; }\n",
               fv, fsm, fsa, fres, fx, ffound);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d) _t%d = sp_ofloat_of(_t%d);\n", fsa, fsat, fx);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d) _t%d = _t%d; else _t%d = _t%d;\n", fsm, khi, kmid, klo, kmid);
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (!_t%d) _t%d = _t%d;\n", ffound, fres, fsat);
    oint_kept_open(c, id, TY_FLOAT, b); buf_printf(b, "_t%d", fres); oint_kept_close(c, id, b);
    return 1;
  }
  if (recv < 0 || repr_as_ty(c, recv) != TY_RANGE) return 0;
  int tr = ++g_tmp, tws = ++g_tmp, tres = ++g_tmp, tmid = ++g_tmp;
  /* an Integer-typed block is CRuby's find-any mode (0 found, positive means
     the target sorts after the probe, negative before); a truthy block is
     find-minimum mode */
  /* a Float answer is find-any as well (Float::INFINITY searches right) */
  TyKind fa_t = repr_as_ty(c, bb[bn - 1]);
  int find_any = ty_is_int_or_float(fa_t);
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_Range _t%d = ", tr); buf_puts(g_pre, rb.p ? rb.p : ""); buf_puts(g_pre, ";\n"); free(rb.p);
  /* a Float end makes CRuby bisect the Floats (2.0, not 2) */
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_range_int_only(_t%d, \"Range#bsearch\");\n", tr);
  /* the members CRuby's range_bsearch probes, in its order (sp_IntBsearch) */
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_IntBsearch _t%d = sp_int_bsearch_new(_t%d);\n", tws, tr);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_oint _t%d = sp_oint_nil();\n", tres);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "while (sp_int_bsearch_more(&_t%d)) {\n", tws);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_int _t%d = sp_int_bsearch_mid(&_t%d);\n", tmid, tws);
  char right[128], left[128];
  snprintf(right, sizeof right, "{ if (!sp_int_bsearch_up(&_t%d, _t%d)) break; }", tws, tmid);
  snprintf(left, sizeof left, "{ if (!sp_int_bsearch_down(&_t%d, _t%d)) break; }", tws, tmid);
  if (p0) { snprintf(pv, sizeof pv, "_t%d", tmid); emit_iter_param_assign(c, block, p0_orig, p0, TY_INT, pv, g_pre, g_indent + 1); }
  IterStep st; emit_iter_step_open(c, block, 0, g_indent + 1, &st);
  int save = g_indent; g_indent++;
  Buf cb; memset(&cb, 0, sizeof cb);
  /* an Integer answer that can be nil: nil searches right, as false does */
  int fa_o = find_any && fa_t == TY_INT && emit_iter_step_tail_o(c, &st, TY_INT, &cb);
  TyKind step_t = fa_o ? TY_INT : emit_iter_step_tail(c, &st, &cb);
  /* a `next` of another kind (`next "s" if c`) leaves the step's value
     boxed whatever the tail: it takes the boxed answer's check below */
  int step_boxed = !fa_o && step_t == TY_POLY;
  if (step_boxed) find_any = 0;
  g_indent = save;
  if (fa_o) {
    int tcmp = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_oint _t%d = %s;\n", tcmp, cb.p ? cb.p : "sp_oint_nil()");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d.nil) %s\n", tcmp, right);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "else if (_t%d.v == 0) { _t%d = sp_oint_of(_t%d); break; }\n", tcmp, tres, tmid);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "else if (_t%d.v > 0) %s\n", tcmp, right);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "else %s\n", left);
  }
  else if (find_any) {
    int tcmp = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "%s _t%d = %s;\n", fa_t == TY_FLOAT ? "sp_float" : "sp_int", tcmp, cb.p ? cb.p : "0");
    /* NaN <=> 0 is nil, which CRuby's rb_cmpint refuses */
    if (fa_t == TY_FLOAT) {
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "if (isnan(_t%d)) sp_raise_cls(\"ArgumentError\", SPL(\"comparison of Float with 0 failed\"));\n", tcmp);
    }
    /* an Integer block whose answer can be nil arrives plain: the nil
       raised at its coercion (a boxed block is the combined dispatch) */
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d == 0) { _t%d = sp_oint_of(_t%d); break; }\n", tcmp, tres, tmid);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "else if (_t%d > 0) %s\n", tcmp, right);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "else %s\n", left);
  }
  else if (step_boxed || repr_of(c, bb[bn - 1]).kind == RK_BOXED || (fa_t != TY_BOOL && fa_t != TY_NIL && fa_t != TY_UNKNOWN)) {
    /* (a Rational or a Bignum answer is a number: boxed, it takes the same
       check; so does an answer of a kind the search does not take, which
       may still be nil, `"a" if c`: the check raises CRuby's TypeError for
       what is not nil) */
    if (!step_boxed && repr_of(c, bb[bn - 1]).kind != RK_BOXED) {
      Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, fa_t, cb.p ? cb.p : "sp_box_nil()", &bx);
      free(cb.p); cb = bx;
    }
    /* a boxed answer takes CRuby's BSEARCH_CHECK (sp_bsearch_answer): a
       zero is the answer, true is kept and searches down, a number by its
       sign, nil or false up, anything else a TypeError */
    int tv = ++g_tmp, tsm = ++g_tmp, tsa = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_RbVal _t%d = %s; int _t%d, _t%d;\n", tv, cb.p ? cb.p : "sp_box_nil()", tsm, tsa);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (sp_bsearch_answer(_t%d, &_t%d, &_t%d)) { _t%d = sp_oint_of(_t%d); break; }\n",
               tv, tsm, tsa, tres, tmid);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d) _t%d = sp_oint_of(_t%d);\n", tsa, tres, tmid);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d) %s else %s\n", tsm, left, right);
  }
  else {
    emit_indent(g_pre, g_indent + 1);
    int leaves = fa_t == TY_UNKNOWN && block_tail_leaves(c, bb[bn - 1]);   /* (its C value may be a boxed nil) */
    buf_printf(g_pre, "if (%s%s%s) { _t%d = sp_oint_of(_t%d); %s }\n", leaves ? "((void)(" : "", cb.p ? cb.p : "0",
               leaves ? "), 0)" : "", tres, tmid, left);
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "else %s\n", right);
  }
  free(cb.p);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  oint_kept_open(c, id, TY_INT, b); buf_printf(b, "_t%d", tres); oint_kept_close(c, id, b);
  return 1;
}

/* array.max_by / min_by { |x| key } -> the element with the largest/smallest
   (int/float) key. Loop in the statement prelude; value is the best element. */
/* Emit `src` (a poly sp_RbVal C-expression) coerced to scalar type `dst`. */
static void flatmap_coerce_from_poly(TyKind dst, int dst_h, int oint, const char *src, Buf *out) {
  switch (dst) {
  /* a slot that holds its nil beside the value takes it; a plain one raises
     the operand TypeError for a nil */
  case TY_INT: buf_printf(out, "%s(%s)", oint ? "sp_unbox_oint" : "sp_poly_opnd_i", src); break;
  case TY_BOOL: buf_printf(out, "sp_poly_to_i(%s)", src); break;
  case TY_FLOAT: buf_printf(out, "%s(%s)", oint ? "sp_unbox_ofloat" : "sp_poly_opnd_f", src); break;
  /* a String / Symbol param unboxes the field directly (matching emit_unbox_text);
     without this a `const char *`/`sp_sym` slot took a raw sp_RbVal (#2929) */
  case TY_STRING: buf_printf(out, "%s(%s)", dst_h ? "sp_poly_as_strbuf" : "sp_poly_unbox_s", src); break;
  case TY_SYMBOL: buf_printf(out, "(sp_sym)(%s).v.i", src); break;
  case TY_POLY: case TY_UNKNOWN: buf_puts(out, src); break;  /* poly: pass through */
  default: {
    /* a builtin kind's own unbox (an Array's, a Hash's: a block's second parameter typed by another arm's
       use); another kind passes through */
    const TyTraits *tr = ty_traits_of(dst);
    if (tr) ty_traits_render(tr->unbox, src, out);
    else buf_puts(out, src);
    break;
  }
  }
}

/* The binding the auto-splats share: each leading parameter j of `block`
   (j < np, or every one for np < 0) takes the element `elem` writes for it.
   An unused parameter has no C declaration, and the element read is pure,
   so it is skipped (#2734). A negative indent writes the bindings on one
   line, each led by a space. */
typedef void (*SplatElemFn)(Compiler *c, const LocalVar *lvp, int j, const void *src, Buf *out);
static void emit_splat_params(Compiler *c, int block, int np, SplatElemFn elem, const void *src,
                              Buf *out, int indent) {
  Scope *asc = comp_scope_of(c, block);
  if (np < 0) { np = 0; while (block_param_name(c, block, np)) np++; }
  for (int pj = 0; pj < np; pj++) {
    const char *pn = block_param_name(c, block, pj); if (!pn) continue;
    LocalVar *lvp = asc ? scope_local(asc, pn) : NULL;
    if (!lvp || lvp->type == TY_UNKNOWN) continue;
    if (indent >= 0) emit_indent(out, indent);
    buf_printf(out, "%slv_%s = ", indent >= 0 ? "" : " ", rename_local(pn));
    elem(c, lvp, pj, src, out);
    buf_puts(out, indent >= 0 ? ";\n" : ";");
  }
}

/* Element j of the boxed Array `src` (C text), coerced to the parameter's
   pinned type. */
static void splat_poly_elem(Compiler *c, const LocalVar *lvp, int j, const void *src, Buf *out) {
  char rd[200]; snprintf(rd, sizeof rd, "sp_poly_massign_get(%s, %d)", (const char *)src, j);
  Repr r = repr_of_slot(c, lvp);
  Buf cv; memset(&cv, 0, sizeof cv); flatmap_coerce_from_poly(r.as_ty, r.handle, slot_is_oint(lvp), rd, &cv);
  buf_puts(out, cv.p ? cv.p : rd); free(cv.p);
}

/* CRuby proc auto-splat: bind each of the block's params to a positional element
   of the poly sub-array held in temp `_t<elem_temp>` (an sp_RbVal), coerced to
   each param's pinned type. Used where a multi-param block iterates a poly array
   whose elements are themselves arrays (map/select/reject/sort_by). */
void emit_autosplat_params(Compiler *c, int block, int np, int elem_temp, int indent) {
  /* (the parameters' implied to_ary of the element: its row) */
  if (indent >= 0) elem_temp = emit_boxed_to_ary(c, nt_ref(c->nt, block, "parameters"), NTI_YIELDED, elem_temp, g_pre, indent);
  char src[24]; snprintf(src, sizeof src, "_t%d", elem_temp);
  emit_splat_params(c, block, np, splat_poly_elem, src, g_pre, indent);
}

/* A row of a table of Integer or Float rows, held in `_t<tr>`, of element kind et */
typedef struct { TyKind et; int tr; } TableRow;
/* Element j of that row, nil past the row's end or for a nil row. A parameter
   of another kind takes the element boxed, as the poly auto-splat hands it. */
static void splat_table_elem(Compiler *c, const LocalVar *lvp, int j, const void *src, Buf *out) {
  const TableRow *row = src;
  const char *k = row->et == TY_INT ? "Int" : "Float";
  int oint = slot_is_oint(lvp);
  Repr r = repr_of_slot(c, lvp);
  /* (a parameter of the row's kind whose slot is boxed, `|x, i| i << 2.5`, takes the element boxed) */
  int same = lvp->type == row->et && r.kind != RK_BOXED;
  char rd[96];
  snprintf(rd, sizeof rd, "sp_%sArray_%s(_t%d, %d)", k, same && !oint ? "get" : "oget", row->tr, j);
  if (same) { buf_puts(out, rd); return; }
  char boxed[128]; snprintf(boxed, sizeof boxed, "%s(%s)", oint_box(row->et), rd);
  Buf cv; memset(&cv, 0, sizeof cv); flatmap_coerce_from_poly(r.as_ty, r.handle, oint, boxed, &cv);
  buf_puts(out, cv.p ? cv.p : boxed); free(cv.p);
}

/* A table of Integer or Float rows walked by a block that takes each row
   apart (`cells.each { |x, y| }`): parameter j takes element j of the row
   `row` (C text of the sp_IntArray * / sp_FloatArray *), as CRuby's
   auto-splat binds it. Answers 0, having emitted nothing, for another
   receiver or another kind of block: one parameter takes the row itself. */
int emit_table_row_params(Compiler *c, int block, TyKind rt, const char *row, Buf *out, int indent) {
  if (rt != TY_INT_ARRAY_ARRAY && rt != TY_FLOAT_ARRAY_ARRAY) return 0;
  if (!block_lead_only(c, block) || block_rest_marker(c, block) || block_keyword_name(c, block, 0) ||
      !block_param_name(c, block, 1)) return 0;
  for (int pj = 0; block_param_name(c, block, pj); pj++)
    if (block_param_is_multi(c, block, pj)) return 0;
  TableRow tr = { ty_array_elem(ty_array_elem(rt)), ++g_tmp };
  const char *k = tr.et == TY_INT ? "Int" : "Float";
  emit_indent(out, indent);
  buf_printf(out, "sp_%sArray *_t%d = (sp_%sArray *)(%s);\n", k, tr.tr, k, row);
  emit_splat_params(c, block, -1, splat_table_elem, &tr, out, indent);
  return 1;
}

/* The block of an emitter that yields one Array per step (product's tuple)
   auto-splats it across a block taking only leading requireds (`|q, r|`,
   `|q, |`), as CRuby's does. Binds those params from the boxed Array
   `tuple_src` (a pure, rooted expression) into `out` and answers 1. Answers 0
   for a block the caller binds whole (one plain parameter, a destructuring
   one, or none). A rest, an optional or a post-required parameter takes
   CRuby's full proc distribution, which desugar_builtin_iter_block_shapes
   binds before this runs; one that reaches here is refused. */
int emit_tuple_block_params(Compiler *c, int id, int block, const char *tuple_src, Buf *out) {
  if (block_opt_name(c, block, 0) || block_post_name(c, block, 0) ||
      (block_rest_marker(c, block) && !block_lead_only(c, block)))
    unsupported_feature(c, id, "a block with a rest, optional or post parameter on this Array iterator");
  if (!block_lead_only(c, block)) return 0;
  emit_splat_params(c, block, -1, splat_poly_elem, tuple_src, out, -1);
  return 1;
}

/* Shared entry for element-loop emitters: when a flat multi-param block runs
   over a poly array, its element (itself an array) auto-splats across the
   params; bind them from `elem_src` and return the param count. Returns 0 when
   the ordinary single-param bind applies (any other receiver/param shape). */
int emit_iter_autosplat(Compiler *c, int block, TyKind rt, const char *elem_src, int indent) {
  if (rt != TY_POLY_ARRAY) return 0;
  if (block_param_is_multi(c, block, 0)) return 0;
  int np = 0; while (block_param_name(c, block, np)) np++;
  if (np < 2) return 0;
  int te = ++g_tmp;
  emit_indent(g_pre, indent);
  emit_root_rbval(g_pre, te, elem_src, "\n");
  emit_autosplat_params(c, block, np, te, indent);
  return np;
}

/* Whether `node` is a call the resolution gate will lower to its raising
   token: a settled receiver type, and no user class owns the name. Used to
   tell "the block names a method that does not exist" (compile it, let it
   raise) apart from "codegen has no shape for this" (decline). */
int block_tail_is_unresolved(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, node, "name");
  int r = nt_ref(nt, node, "receiver");
  if (!nm || r < 0) return 0;
  Repr rr2 = repr_of(c, r);
  TyKind rt2 = rr2.as_ty;
  /* (the builtin tap or itself of one answers that one: `a.nope.tap { }`) */
  if (rt2 == TY_UNKNOWN && rr2.kind != RK_BOXED && (sp_streq(nm, "tap") || sp_streq(nm, "itself")) &&
      !diag_user_defines(c, node, nm))
    return block_tail_is_unresolved(c, r);
  if (rt2 == TY_UNKNOWN || rr2.kind == RK_BOXED) return 0;
  /* a settled builtin receiver is answered by a reopening of its class,
     not by a user class that happens to own the name (`a.nope` on an
     Integer key, with a class P0 defining nope) */
  if (!ty_is_object(rt2) && core_of_type(rt2) >= 0 && !comp_name_is_shadow_copy(c, nm, SHADOW_PREP))
    return !an_builtin_reopen_answers(c, node, nm, r, rt2, 0);
  return !diag_user_defines(c, node, nm);
}

/* poly `uniq`/`uniq!` with a block, as an expression: the receiver boxes an
   array; keep the first element for each distinct block-key value (compared by
   hash/eql? via sp_EqlSet), and for the bang form write the survivors back in
   place. Yields the (boxed) array. Returns 1 if handled. */
/* A block parameter (by its source name) whose slot holds its nil, over
   an Integer or Float array: its binder reads the element with the nil
   (oget) and a shadow declares the oint. */
static int bp_slot_oint(Compiler *c, int block, const char *orig, const char *k) {
  if (!orig || !k || (!sp_streq(k, "Int") && !sp_streq(k, "Float"))) return 0;
  Scope *sc = comp_scope_of(c, block);
  LocalVar *lv = sc ? scope_local(sc, orig) : NULL;
  return lv && slot_is_oint(lv);
}
/* The read of element `idx` (printf-formatted) of sp_<k>Array _t<ta>, of
   kind rt, for a comparator fold, which holds the elements as values: an
   Integer or Float read with its nil when `ono`, a String Array's as its
   bytes (typed_elem_getf). */
static void fold_elem_getf(char *out, size_t n, int ono, int held, TyKind rt, const char *k, int ta, const char *idxfmt, ...)
  __attribute__((format(printf, 8, 9)));
static void fold_elem_getf(char *out, size_t n, int ono, int held, TyKind rt, const char *k, int ta, const char *idxfmt, ...) {
  char idx[96];
  va_list ap; va_start(ap, idxfmt); vsnprintf(idx, sizeof idx, idxfmt, ap); va_end(ap);
  if (ono) snprintf(out, n, "sp_%sArray_oget(_t%d, %s)", k, ta, idx);
  else if (held) snprintf(out, n, "sp_%sArray_get%s(_t%d, %s)", k, typed_elem_store_sfx(rt), ta, idx);
  else typed_elem_getf(out, n, rt, k, "_t%d, %s", ta, idx);
}
/* The read of element _t<ti> of sp_<k>Array _t<ta> that binds block
   parameter `orig`: with its nil (oget) into a slot that holds it, and
   boxed through the element's oint into a poly slot, so a nil element
   stays nil. */
void bp_elem_read(Compiler *c, int block, const char *orig, const char *k, int ta, int ti, Buf *b) {
  int num = k && (sp_streq(k, "Int") || sp_streq(k, "Float"));
  int str = k && sp_streq(k, "Str");
  Scope *sc = (num || str) && orig ? comp_scope_of(c, block) : NULL;
  LocalVar *lv = sc ? scope_local(sc, orig) : NULL;
  /* a parameter the scope holds as the shared handle takes the element
     itself, as each and each_char bind it */
  if (str && elem_param_is_handle(c, lv, TY_STRING))
    buf_printf(b, "sp_StrArray_get%s(_t%d, _t%d)", typed_elem_store_sfx(TY_STR_ARRAY), ta, ti);
  else if (!str && lv && lv->type == TY_POLY)
    buf_printf(b, "%s(sp_%sArray_oget(_t%d, _t%d))", oint_box(sp_streq(k, "Int") ? TY_INT : TY_FLOAT), k, ta, ti);
  /* any other its bytes: boxed for a parameter held boxed (another block
     widened it) */
  else if (str) {
    char rd[96]; typed_elem_getf(rd, sizeof rd, TY_STR_ARRAY, k, "_t%d, _t%d", ta, ti);
    if (lv && lv->type == TY_POLY) emit_boxed_text(c, TY_STRING, rd, b); else buf_puts(b, rd);
  }
  else buf_printf(b, "sp_%sArray_%s(_t%d, _t%d)", k, bp_slot_oint(c, block, orig, k) ? "oget" : "get", ta, ti);
}
#define BP0(c, block) block_param_name((c), (block), 0)

/* Both selection and writeback push the stored form of the element.
   It retains the numeric nil bit or the String handle. */
static void emit_uniq_push(Buf *b, TyKind rt, const char *kind, int numeric, int to, const char *value) {
  emit_elem_entry(b, 0, rt, kind, "push", numeric ? "_o" : "");
  buf_printf(b, "(_t%d, %s);\n", to, value);
}

int emit_poly_uniq_block(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || !is_uniq_family(name)) return 0;
  int recv = nt_ref(nt, id, "receiver");
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (recv < 0 || block < 0) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  int args = nt_ref(nt, id, "arguments");
  int argc = 0; if (args >= 0) nt_arr(nt, args, "arguments", &argc);
  if (argc != 0) return 0;
  const char *p0 = block_param_name(c, block, 0); if (p0) p0 = rename_local(p0);
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  /* a block of any other shape than plain requireds, over elements known
     only at run time, binds each by the proc distribution */
  int gather = (rr.elem == TY_POLY || rr.kind == RK_BOXED) && block_binds_gathered(c, block);
  /* a block that binds nothing (`uniq { 1 }`) keys every element the same */
  int bare = !p0 && !gather;
  if (bn < 1) return 0;
  int bang = sp_streq(name, "uniq!");

  /* Typed or poly array receiver (sp_<K>Array): dedup keeping the same element
     type, using the block's return value as the uniqueness key. */
  const char *rk = array_kind(rt);
  if (!rk && rr.elem == TY_POLY) rk = "Poly";
  if (rk) {
    TyKind et = rr.elem;
    /* If the block param was widened to a wider type than the receiver's
       element type (e.g. the same name is poly in another block in this scope),
       its lv_ is declared at the wider C type. Shadow it with an et-typed local
       inside a fresh C block. The binding uses the Ruby name even
       when the inliner has renamed the C local. */
    ArmBinding binding = element_binding(c, block, recv);
    LocalVar *clv0 = binding.slot[0];
    int trecv = ++g_tmp, tseen = ++g_tmp, tres = ++g_tmp, ti = ++g_tmp;
    /* a multi-param block over a poly array (a Hash's pairs) splats each
       element across its params; the survivor pushed is the element */
    int np = 0;
    if (rt == TY_POLY_ARRAY && !gather && !block_param_is_multi(c, block, 0))
      while (block_param_name(c, block, np)) np++;
    int numeric = rt == TY_INT_ARRAY || rt == TY_FLOAT_ARRAY;
    int handle = typed_elem_is_handle(rt);
    int kept_box = (numeric || handle) && arm_param_kept_boxed(c, block, &binding);
    int use_shadow = !bare && !gather && np < 2 && binding.changed && et != TY_UNKNOWN && !kept_box;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    emit_indent(g_pre, g_indent);
    emit_ctype(c, rt, g_pre);
    buf_printf(g_pre, " _t%d = %s;\n", trecv, rb.p ? rb.p : "NULL"); free(rb.p);
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", trecv);
    const char *fcls = array_frozen_cls(rt);
    if (!fcls) fcls = "SP_BUILTIN_POLY_ARRAY";
    if (bang) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, %s);\n", trecv, trecv, trecv, fcls);
    }
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_EqlSet _t%d = { NULL }; SP_GC_ROOT(_t%d.vals); SP_GC_ROOT(_t%d.tbl); sp_eqlset_init(&_t%d);\n", tseen, tseen, tseen, tseen);
    emit_indent(g_pre, g_indent); emit_root_new_kind(g_pre, rk, "Array", tres, "\n");
    /* The block can replace the Array entry as well as rebind its
       parameter. Keep the yielded value apart from both. Root the slot
       once outside the loop, including for blocks without parameters. */
    int tel = ++g_tmp;
    char sel[24], rd[96];
    snprintf(sel, sizeof sel, "_t%d", tel);
    emit_indent(g_pre, g_indent);
    if (numeric) buf_puts(g_pre, oint_ctype(et));
    else emit_repr_ctype(c, repr_rendered(c, et, handle), g_pre);
    buf_printf(g_pre, " %s = {0};", sel);
    emit_operand_root(c, et, handle, tel, g_pre);
    buf_puts(g_pre, "\n");
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) {\n", ti, ti, trecv, ti);
    int din = g_indent + 1;
    fold_elem_getf(rd, sizeof rd, numeric, handle, rt, rk, trecv, "_t%d", ti);
    emit_indent(g_pre, din); buf_printf(g_pre, "%s = %s;\n", sel, rd);
    int view = use_shadow ? view_push_binding(c, block, &binding, bb, bn) : -1;
    if (gather) {
      char vals[64]; snprintf(vals, sizeof vals, "sp_yielded_args(0, %s)", sel);
      emit_boxed_step_binds(c, block, vals, g_pre, din, 0);
    }
    else if (np >= 2) emit_autosplat_params(c, block, np, tel, din);
    else if (!bare) {
      int opt = numeric && slot_is_oint(clv0);
      if (use_shadow) {
        emit_indent(g_pre, din); buf_puts(g_pre, "{\n"); din++;
      }
      emit_indent(g_pre, din);
      if (use_shadow) {
        if (opt) buf_puts(g_pre, oint_ctype(et));
        else emit_repr_ctype(c, repr_rendered(c, et, handle), g_pre);
        buf_puts(g_pre, " ");
      }
      buf_printf(g_pre, "lv_%s = ", p0);
      if (!use_shadow && clv0 && clv0->type == TY_POLY && numeric)
        buf_printf(g_pre, "%s(%s)", oint_box(et), sel);
      else if (numeric && !opt) buf_printf(g_pre, "%s.v", sel);
      else if (handle && !use_shadow && clv0 && clv0->type == TY_POLY)
        emit_held_boxed_text(c, et, sel, g_pre);
      else if (handle && !use_shadow) emit_strbuf_param_bind_h(c, clv0, et, handle, sel, g_pre);
      else buf_puts(g_pre, sel);
      buf_puts(g_pre, ";\n");
    }
    IterStep st; emit_iter_step_open(c, block, 1, din, &st);
    int tkey = ++g_tmp;
    int save = g_indent; g_indent = din;
    Buf kb; memset(&kb, 0, sizeof kb); emit_iter_step_tail(c, &st, &kb); g_indent = save;
    emit_indent(g_pre, din); buf_printf(g_pre, "sp_RbVal _t%d = %s;\n", tkey, kb.p ? kb.p : "sp_box_nil()"); free(kb.p);
    emit_indent(g_pre, din);
    buf_printf(g_pre, "if (sp_eqlset_insert(&_t%d, _t%d)) ", tseen, tkey);
    /* (an Enumerator's step read as the Array of its values, for a `|*r|` or `&:m` block: the element kept is
       the step, its one value or the values packed, as CRuby's uniq keeps it) */
    const char *hv = nt_kind(nt, recv) == NK_CallNode ? nt_str(nt, recv, "enum_yield_view") : NULL;
    char unargs[96];
    if (hv && sp_streq(hv, "args") && sp_streq(rk, "Poly") && !numeric) {
      snprintf(unargs, sizeof unargs, "(sp_poly_length(%s) == 1 ? sp_poly_arr_get(%s, 0) : %s)", sel, sel, sel);
      emit_uniq_push(g_pre, rt, rk, numeric, tres, unargs);
    }
    else emit_uniq_push(g_pre, rt, rk, numeric, tres, sel);
    if (use_shadow) { din--; emit_indent(g_pre, din); buf_puts(g_pre, "}\n"); }
    if (view >= 0) view_pop(c, view);
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
    if (bang) {
      int tm = ++g_tmp, tn = ++g_tmp, to = ++g_tmp;
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_int _t%d = _t%d->len, _t%d = _t%d->len;\n", tn, tres, to, trecv);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "if (_t%d != _t%d) {\n", tn, to);
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "if (_t%d->frozen) sp_raise_frozen_array_at(_t%d, %s);\n", trecv, trecv, fcls);
      emit_indent(g_pre, g_indent + 1);
      /* an Integer or Float receiver's nil bits are cut with its length */
      if (numeric) buf_printf(g_pre, "sp_%sArray_cut(_t%d, 0);", rk, trecv);
      else buf_printf(g_pre, "_t%d->len = 0;", trecv);
      /* (a String Array copies the handles it holds: its `_e` entries) */
      buf_printf(g_pre, " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) ", tm, tm, tn, tm);
      fold_elem_getf(rd, sizeof rd, numeric, handle, rt, rk, tres, "_t%d", tm);
      emit_uniq_push(g_pre, rt, rk, numeric, trecv, rd);
      emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
      /* the receiver, or nil when nothing was removed */
      char self[16]; snprintf(self, sizeof self, "_t%d", trecv);
      buf_printf(b, "(_t%d != _t%d ? ", tn, to); emit_boxed_text(c, rt, self, b); buf_puts(b, " : sp_box_nil())");
    }
    else {
      buf_printf(b, "_t%d", tres);
    }
    return 1;
  }

  if (rr.kind != RK_BOXED) return 0;
  int trecv = ++g_tmp, tarr = ++g_tmp, tseen = ++g_tmp, tres = ++g_tmp, ti = ++g_tmp;
  trecv = hold_operand_pre(c, recv, TY_POLY, 0, trecv, 1);
  /* uniq hands its block every value one step of an Enumerator yielded,
     which the walk below reads packed as one item: a lone `|x|` takes the
     first of them, any other shape but plain requireds all of them */
  int lone = !gather && p0 && !block_param_name(c, block, 1) && !block_rest_marker(c, block) &&
             !block_param_is_multi(c, block, 0);
  int tpair = 0;
  if (gather || lone) {
    tpair = ++g_tmp;
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "int _t%d = sp_poly_yields_pair(_t%d);\n", tpair, trecv);
  }
  emit_indent(g_pre, g_indent);
  if (bang) emit_root_ptrf(g_pre, "sp_PolyArray", tarr, "\n", "sp_poly_array_recv(_t%d, \"uniq!\", 1)", trecv);
  else emit_root_ptrf(g_pre, "sp_PolyArray", tarr, "\n", "sp_poly_arr_recv(_t%d, \"uniq\")", trecv);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_EqlSet _t%d = { NULL }; SP_GC_ROOT(_t%d.vals); SP_GC_ROOT(_t%d.tbl); sp_eqlset_init(&_t%d);\n", tseen, tseen, tseen, tseen);
  emit_indent(g_pre, g_indent); emit_root_new(g_pre, "sp_PolyArray", tres, "\n");
  emit_indent(g_pre, g_indent);
  if (bang) buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_poly_arr_len(_t%d); _t%d++) {\n", ti, ti, trecv, ti);
  else buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) {\n", ti, ti, tarr, ti);
  int tel = ++g_tmp;
  emit_indent(g_pre, g_indent + 1);
  if (bang) emit_root_rbvalf(g_pre, tel, "\n", "sp_poly_arr_get(_t%d, _t%d)", trecv, ti);
  else emit_root_rbvalf(g_pre, tel, "\n", "_t%d->data[_t%d]", tarr, ti);
  char es[64]; snprintf(es, sizeof es, "_t%d", tel);
  char vals[96]; snprintf(vals, sizeof vals, "sp_yielded_args(_t%d, %s)", tpair, es);
  if (gather) emit_boxed_step_binds(c, block, vals, g_pre, g_indent + 1, 0);
  else if (lone) {
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "lv_%s = sp_yielded_first(_t%d, %s);\n", p0, tpair, es);
  }
  else if (p0 && !emit_iter_autosplat(c, block, TY_POLY_ARRAY, es, g_indent + 1)) {
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "lv_%s = %s;\n", p0, es);
  }
  int save = g_indent; g_indent++;
  IterStep st; emit_iter_step_open(c, block, 1, g_indent, &st);
  int tkey = ++g_tmp;
  Buf kb; memset(&kb, 0, sizeof kb); emit_iter_step_tail(c, &st, &kb); g_indent = save;
  emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_RbVal _t%d = %s;\n", tkey, kb.p ? kb.p : "sp_box_nil()"); free(kb.p);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "if (sp_eqlset_insert(&_t%d, _t%d)) sp_PolyArray_push(_t%d, %s);\n", tseen, tkey, tres, es);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  if (bang) {
    int tm = ++g_tmp, tn = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = sp_poly_arr_len(_t%d);\n", tn, trecv);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (_t%d->len != _t%d) {\n", tres, tn);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (sp_poly_array_frozen(_t%d)) sp_raise_frozen_array_at(_t%d.v.p, _t%d.cls_id);\n", trecv, trecv, trecv);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "_t%d->len = 0; for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) sp_PolyArray_push(_t%d, _t%d->data[_t%d]);\n",
               tarr, tm, tm, tres, tm, tarr, tres, tm);
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_poly_arr_writeback(_t%d, _t%d);\n", trecv, tarr);
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
    buf_printf(b, "(_t%d->len == _t%d ? sp_box_nil() : _t%d)", tres, tn, trecv);
  }
  else buf_printf(b, "sp_box_poly_array(_t%d)", tres);
  return 1;
}

/* A block-form sub / gsub on a box that holds a String or an object of a
   class with its own method of the name: the box is held once, and its tag
   picks the String scan (emit_gsub_block_expr, its prelude kept inside the
   branch) or the call's dispatch (the same call with the scan stepped
   aside). Both answers are boxed into one slot, the node's value read out
   of it. */
static int g_gsub_split_id = -1, g_gsub_dispatch_id = -1;
static int emit_gsub_block_split(Compiler *c, int id, int recv, Buf *b) {
  int tr = ++g_tmp, tres = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  emit_boxed(c, recv, &rb);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_t%d);\n",
             tr, rb.p ? rb.p : "sp_box_nil()", tr, tres, tres);
  free(rb.p);
  int slot = view_bind_temp(recv, tr);
  Buf *sv_pre = g_pre;
  int sv_split = g_gsub_split_id, sv_disp = g_gsub_dispatch_id;
  /* the String's scan */
  Buf spre = {0}, sval = {0};
  g_pre = &spre; g_indent++;
  g_gsub_split_id = id;
  int ok = emit_gsub_block_expr(c, id, &sval);
  g_gsub_split_id = sv_split;
  /* the dispatch, which reaches every class's own method */
  Buf dpre = {0}, dval = {0};
  g_pre = &dpre;
  g_gsub_dispatch_id = id;
  if (ok) emit_boxed(c, id, &dval);
  g_gsub_dispatch_id = sv_disp;
  g_indent--; g_pre = sv_pre;
  view_unbind(slot);
  if (ok) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (sp_rbval_is_string(_t%d)) {\n", tr);
    if (spre.p) buf_puts(g_pre, spre.p);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "_t%d = sp_box_str_new(%s);\n", tres, sval.p ? sval.p : "sp_str_empty");
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "} else {\n");
    if (dpre.p) buf_puts(g_pre, dpre.p);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "_t%d = %s;\n", tres, dval.p ? dval.p : "sp_box_nil()");
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
    char rt[32]; snprintf(rt, sizeof rt, "_t%d", tres);
    emit_unbox_text(c, repr_as_ty(c, id), rt, b);
  }
  free(spre.p); free(sval.p); free(dpre.p); free(dval.p);
  return ok;
}

/* "str".gsub(/re/) { |m| repl } / sub as an expression: iterate the matches
   of a regex literal, binding the block param to each matched substring and
   appending its return value as the replacement. sub replaces only the first
   match. Anchored patterns (^/$) are matched per-remainder, so this targets
   the unanchored block forms. Returns 1 if handled. */
int emit_gsub_block_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = view_call_name(c, id);
  if (!name || (!sp_streq(name, "gsub") && !sp_streq(name, "sub"))) return 0;
  int once = sp_streq(name, "sub");
  int recv = nt_ref(nt, id, "receiver");
  Repr recv_r = repr_of(c, recv);
  TyKind recv_ty = recv_r.as_ty;
  if (recv < 0 || (recv_ty != TY_STRING && recv_r.kind != RK_BOXED)) return 0;
  /* a box can hold an object of a class of the program with its own sub
     or gsub, which answers for it: the scan below where the box holds a
     String, the poly dispatch otherwise (emit_gsub_block_split) */
  if (recv_r.kind == RK_BOXED && g_gsub_split_id != id) {
    int npc = 0;
    comp_poly_candidates_at(c, id, name, &npc);
    if (npc > 0) return g_gsub_dispatch_id == id ? 0 : emit_gsub_block_split(c, id, recv, b);
  }
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (argc != 1) return 0;
  int reidx = re_lit_index(c, argv[0]);
  int strpat = 0, dynre = 0, polypat = 0;
  if (reidx < 0) {
    /* a Regexp VALUE (a parameter, a reader, a local): the compiled pattern
       itself at C level, hoisted once and scanned with like a literal's.
       Only a literal was admitted before, so activesupport's
       `word.gsub!(inflections.acronyms_underscore_regex) { ... }` fell to
       a static NoMethodError. */
    if (repr_as_ty(c, argv[0]) == TY_REGEX) dynre = 1;
    /* a plain-String pattern: the same scan loop, matching by strstr (an
       empty needle degenerates to the zero-width branch, like CRuby) */
    else if (repr_as_ty(c, argv[0]) == TY_STRING) strpat = 1;
    /* a pattern that is a Regexp or a String only at run time (an element
       of a mixed array, a splat read back out of one): both scans, the tag
       picking one, as sp_poly_pat_gsub does for the replacement form */
    else if (repr_of(c, argv[0]).kind == RK_BOXED || pattern_is_str_obj(c, argv[0])) polypat = 1;
    else return 0;
  }
  const char *p0 = block_param_name(c, block, 0); if (p0) p0 = rename_local(p0);
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return 0;
  int ts = ++g_tmp, tpos = ++g_tmp, tslen = ++g_tmp, tout = ++g_tmp,
      tm = ++g_tmp, tms = ++g_tmp, tme = ++g_tmp;
  /* sub! / gsub! asks whether a match was found. The runtime flag cannot say
     it for a block form whose block runs a sub! or gsub! of its own: that
     one clears the flag between this match and the answer. A C local does. */
  StrTransform *transform = view_str_transform(c, id);
  int tsm = transform && transform->own_match ? ++g_tmp : 0;
  /* a poly value is unboxed through sp_poly_recv_s to the same `const char *`
     the typed String receiver emits directly; one that is no String is
     CRuby's NoMethodError, where its #to_s rendering was substituted */
  Buf rb; memset(&rb, 0, sizeof rb);
  int trv = (polypat || dynre || strpat) ? ++g_tmp : 0;
  if (trv) {
    if (recv_r.kind == RK_BOXED) {
      buf_puts(&rb, "sp_poly_recv_strbuf(");
      emit_expr(c, recv, &rb);
      buf_printf(&rb, ", \"%s\")", name);
    }
    else emit_strbuf_handle_of(c, recv, &rb);
    emit_indent(g_pre, g_indent);
    emit_root_ptr(g_pre, "sp_String", trv, rb.p ? rb.p : "sp_strface_h_bytes(sp_str_empty)", "\n");
    free(rb.p); rb.p = NULL;
  }
  else {
    if (recv_r.kind == RK_BOXED) buf_puts(&rb, "sp_poly_recv_s(");
    emit_expr(c, recv, &rb);
    if (recv_r.kind == RK_BOXED) buf_printf(&rb, ", \"%s\")", name);
  }
  int tnd = 0, tnl = 0, tre = 0;
  if (polypat) {
    int tp = ++g_tmp;
    tre = ++g_tmp; tnd = ++g_tmp; tnl = ++g_tmp;
    Buf pb; memset(&pb, 0, sizeof pb); emit_boxed(c, argv[0], &pb);
    emit_indent(g_pre, g_indent);
    /* (an object of the program is the String its #to_str answers) */
    buf_printf(g_pre, "sp_RbVal _t%d = sp_poly_pattern_conv(%s);\n", tp, pb.p ? pb.p : "sp_box_nil()");
    free(pb.p);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "mrb_regexp_pattern *_t%d = _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_REGEX ? (mrb_regexp_pattern *)_t%d.v.p : NULL;\n",
               tre, tp, tp, tp);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "const char *_t%d = _t%d || !sp_rbval_is_string(_t%d) ? NULL : sp_strface_bc_bytes(sp_poly_recv_s(_t%d, \"%s\"));\n",
               tnd, tre, tp, tp, name);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (!_t%d && !_t%d) sp_scan_bad_pattern(_t%d);\n",
               tre, tnd, tp);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT_STR(_t%d);\n", tnd);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = _t%d ? (sp_int)sp_str_byte_len(_t%d) : 0;\n", tnl, tnd, tnd);
  }
  else if (dynre) {
    tre = ++g_tmp;
    Buf pb; memset(&pb, 0, sizeof pb); emit_expr(c, argv[0], &pb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "mrb_regexp_pattern *_t%d = %s;\n", tre, pb.p ? pb.p : "NULL");
    free(pb.p);
  }
  if (strpat) {
    tnd = ++g_tmp; tnl = ++g_tmp;
    Buf ab; memset(&ab, 0, sizeof ab); emit_str_expr(c, argv[0], &ab);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "const char *_t%d = sp_strface_bc_bytes(%s);\n", tnd, ab.p ? ab.p : "sp_str_empty");
    free(ab.p);
    /* (a nil in a String slot is no pattern) */
    if (nt_kind(nt, argv[0]) != NK_StringNode) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "if (!_t%d) sp_raise_cls(\"TypeError\", \"wrong argument type nil (expected Regexp)\");\n", tnd);
    }
    /* the needle is read by every strstr below, for the same reason */
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT_STR(_t%d);\n", tnd);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = (sp_int)sp_str_byte_len(_t%d);\n", tnl, tnd);
  }
  if (trv && transform && transform->handle) {
    /* Refresh the bang wrapper's modification baseline after pattern evaluation
       (including implicit #to_str conversion in polypat) so pattern-induced
       receiver mutations are part of the pre-loop baseline while mutations
       inside the block still raise RuntimeError("string modified"). */
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "_t%d = sp_String_cstr(_t%d); _t%d = sp_str_byte_len(_t%d);\n",
               transform->bytes, transform->handle, transform->length, transform->bytes);
  }
  /* sub! and gsub! refuse a frozen receiver before the block runs (a boxed one was judged by the bang) */
  if (transform && transform->handle) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (sp_String_is_immutable(_t%d)) sp_raise_frozen_str(_t%d->data);\n", transform->handle, transform->handle);
  }
  else if (transform && recv_r.kind != RK_BOXED) {
    int tf = ++g_tmp;
    Buf fb = {0}; emit_expr(c, recv, &fb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "const char *_t%d = %s; if (_t%d && sp_str_is_frozen_val(_t%d)) sp_raise_frozen_str(_t%d);\n",
               tf, fb.p ? fb.p : "NULL", tf, tf, tf);
    free(fb.p);
  }
  /* gsub raises when its block changes the receiver, as the bang forms do: a variable's handle is watched */
  int twh = 0, twl = 0;
  if (!transform && !once && nt_is_lvar_or_ivar_read_kind(nt_kind(c->nt, recv))) {
    Buf hb = {0};
    twh = trv;
    if (!twh && recv_r.kind == RK_BOXED) {
      buf_puts(&hb, "sp_poly_recv_strbuf("); emit_expr(c, recv, &hb); buf_printf(&hb, ", \"%s\")", name);
      twh = ++g_tmp;
    }
    else if (!twh && strbuf_recv_handle(c, id, recv, &hb)) twh = ++g_tmp;
    if (twh && twh != trv) {
      emit_indent(g_pre, g_indent);
      emit_root_ptr(g_pre, "sp_String", twh, hb.p, "\n");
    }
    free(hb.p);
    if (twh) {
      twl = ++g_tmp;
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "size_t _t%d = sp_str_byte_len(sp_String_cstr(_t%d));\n", twl, twh);
    }
  }
  emit_indent(g_pre, g_indent);
  if (trv) {
    if (tsm)
      buf_printf(g_pre, "const char *_t%d = sp_strbuf_read(_t%d);\n", ts, trv);
    else
      buf_printf(g_pre, "const char *_t%d = sp_strbuf_read_own(_t%d);\n", ts, trv);
  }
  else {
    if (tsm)
      buf_printf(g_pre, "const char *_t%d = %s;\n", ts, rb.p ? rb.p : "sp_str_empty");
    else
      buf_printf(g_pre, "const char *_t%d = sp_strface_bc_bytes(%s);\n", ts, rb.p ? rb.p : "sp_str_empty");
    free(rb.p);
  }
  /* The SUBJECT is walked across every turn of the loop below, and every turn
     allocates: the substring before the match, the block's own value, the
     append into the accumulator. A receiver built by this same statement --
     `text.gsub(re) { ... }` hoists a fresh concat -- has nothing else holding
     it, so a collection landing in one of those freed it mid-walk and
     sp_re_match_at read the freed bytes. The accumulator below has been rooted
     since it was written; the subject never was (#4369's rule, at the one site
     that walks a STRING rather than an array). */
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT_STR(_t%d);\n", ts);
  /* (one representation: when the program reads the match registers, every
     turn's match keeps its target, sp_re_set_captures, and a live payload
     is kept as a copy; the subject is kept once here, not copied per match,
     as the scan loop does. 80,000 matches over a 600 KB subject copied 33 GB.) */
  if (g_cgp.reads_match_regs) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "_t%d = sp_str_keep(_t%d);\n", ts, ts); }
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_int _t%d = 0;\n", tpos);
  /* the SUBJECT's length bounds the scan, and strlen stops at an embedded
     NUL: `"a\0b".gsub(/./m) { }` walked one character and stopped. */
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_int _t%d = (sp_int)sp_str_byte_len(_t%d);\n", tslen, ts);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_String *_t%d = sp_String_new(\"\"); _t%d->binary = sp_str_is_binary(_t%d); SP_GC_ROOT(_t%d);\n", tout, tout, ts, tout);
  /* `$~` is each turn's match inside the block and the last one after the
     call, or nil when nothing matched: the registers start cleared, every
     match sets them, and the miss that ends the loop leaves them alone
     (sp_re_match_next). Only a program that reads them pays for it. */
  const char *re_next = g_cgp.reads_match_regs ? "sp_re_match_next" : "sp_re_match_at";
  if (g_cgp.reads_match_regs) { emit_indent(g_pre, g_indent); buf_puts(g_pre, "sp_re_clear_last_match();\n"); }
  /* (a gsub's: a sub leaves what its block matched) */
  int tkm = !once && block_may_set_match(c, block) ? ++g_tmp : 0;
  if (tkm) { emit_indent(g_pre, g_indent); emit_kept_match(tkm, g_pre); buf_puts(g_pre, "\n"); }
  if (tsm) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "int _t%d = 0;\n", tsm); }
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "while (_t%d <= _t%d) {\n", tpos, tslen);
  if (polypat) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_int _t%d = _t%d ? %s(_t%d, _t%d, _t%d) : ({ const char *_h = strstr(_t%d + _t%d, _t%d); _h ? (sp_int)(_h - (_t%d + _t%d)) : (sp_int)-1; });\n",
               tm, tre, re_next, tre, ts, tpos, ts, tpos, tnd, ts, tpos);
  }
  else if (strpat) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_int _t%d = ({ const char *_h = strstr(_t%d + _t%d, _t%d); _h ? (sp_int)(_h - (_t%d + _t%d)) : (sp_int)-1; });\n",
               tm, ts, tpos, tnd, ts, tpos);
  }
  else if (dynre) {
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_int _t%d = %s(_t%d, _t%d, _t%d);\n", tm, re_next, tre, ts, tpos);
  }
  else {
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_int _t%d = %s(%s, _t%d, _t%d);\n", tm, re_next, re_pat_name(reidx), ts, tpos);
  }
  /* the tail after the last match by its byte count: a NUL in it ends a C
     string, and the tail was cut there */
  emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "if (_t%d < 0) { sp_String_append_n(_t%d, _t%d + _t%d, (size_t)(_t%d - _t%d)); break; }\n", tm, tout, ts, tpos, tslen, tpos);
  emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "sp_re_sub_matched = 1;\n");   /* the bang forms' nil contract */
  if (tsm) { emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "_t%d = 1;\n", tsm); }
  if (polypat) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_int _t%d = _t%d ? sp_re_caps[0] - _t%d : _t%d;\n", tms, tre, tpos, tm);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_int _t%d = _t%d ? sp_re_caps[1] - _t%d : _t%d + _t%d;\n", tme, tre, tpos, tm, tnl);
    if (g_cgp.reads_match_regs) {
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "if (!_t%d) sp_re_set_lit_match(_t%d, _t%d + _t%d, _t%d + _t%d);\n", tre, ts, tpos, tms, tpos, tme);
    }
  }
  else if (strpat) {
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_int _t%d = _t%d;\n", tms, tm);
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_int _t%d = _t%d + _t%d;\n", tme, tm, tnl);
    if (g_cgp.reads_match_regs) {
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "sp_re_set_lit_match(_t%d, _t%d + _t%d, _t%d + _t%d);\n", ts, tpos, tms, tpos, tme);
    }
  }
  else {
    /* sp_re_match_at leaves sp_re_caps full-string-relative; the scan loop works
       in offsets from `str + pos`, so rebase both onto pos (#2910). */
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_int _t%d = sp_re_caps[0] - _t%d;\n", tms, tpos);
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_int _t%d = sp_re_caps[1] - _t%d;\n", tme, tpos);
  }
  if (tkm) { emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_re_keep_match(&_t%d);\n", tkm); }
  emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_String_append_bin(_t%d, sp_str_substr(_t%d, _t%d, _t%d));\n", tout, ts, tpos, tms);
  if (p0) {
    Scope *ps = comp_scope_of(c, block);
    LocalVar *plv = ps ? scope_local(ps, block_param_name(c, block, 0)) : NULL;
    int box = plv && plv->type == TY_POLY;
    /* a parameter held as a shared handle takes a fresh
       String of the match */
    int hnd = !box && plv && repr_of_slot(c, plv).handle;
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "lv_%s = %ssp_str_substr(_t%d, _t%d + _t%d, _t%d - _t%d)%s;\n",
               p0, box ? "sp_box_str_new(" : hnd ? "sp_strface_h_bytes(" : "", ts, tpos, tms, tme, tms,
               (box || hnd) ? ")" : "");
  }
  /* a `*rest` parameter: [match] alone, [] beside a required, optional or
     post parameter, which takes the match */
  {
    char ms[160];
    /* (by count: a destructured `(x, y)` has no name and takes the match as a named one does) */
    int bpn = nt_ref(c->nt, block, "parameters");
    int bpl = bpn >= 0 && nt_kind(c->nt, bpn) == NK_BlockParametersNode ? nt_ref(c->nt, bpn, "parameters") : -1;
    int rn = 0, sn = 0;
    if (bpl >= 0) { nt_arr(c->nt, bpl, "requireds", &rn); nt_arr(c->nt, bpl, "posts", &sn); }
    int named = p0 || block_opt_name(c, block, 0) || rn > 0 || sn > 0;
    snprintf(ms, sizeof ms, "sp_str_substr(_t%d, _t%d + _t%d, _t%d - _t%d)", ts, tpos, tms, tme, tms);
    emit_iter_bind_rest(c, block, named ? 1 : 0, TY_STRING, ms, g_pre, g_indent + 1);
  }
  /* keyword parameters take their defaults, a **kwrest an empty Hash */
  if (block_keyword_name(c, block, 0) || block_kwrest_name(c, block))
    emit_block_kw_binds(c, block, -1, comp_scope_of(c, block), g_pre, g_indent + 1, 0, NULL);
  IterStep st; emit_iter_step_open(c, block, 0, g_indent + 1, &st);
  int save = g_indent; g_indent++;
  /* CRuby stringifies a non-string block value (gsub { 2 } -> "2"): box a
     concretely non-string result and render it through sp_poly_to_s. */
  TyKind gvt = st.slot ? st.slot_ty : repr_as_ty(c, bb[bn - 1]);
  Buf vb; memset(&vb, 0, sizeof vb);
  if (gvt == TY_POLY) { buf_puts(&vb, "sp_poly_to_s("); emit_iter_step_tail(c, &st, &vb); buf_puts(&vb, ")"); }
  else if (gvt != TY_STRING && gvt != TY_UNKNOWN && st.slot) {
    Buf sb; memset(&sb, 0, sizeof sb); emit_iter_step_tail(c, &st, &sb);
    buf_puts(&vb, "sp_poly_to_s("); emit_boxed_text(c, gvt, sb.p, &vb); buf_puts(&vb, ")"); free(sb.p);
  }
  else if (gvt != TY_STRING && !st.slot) {
    buf_puts(&vb, "sp_poly_to_s("); emit_boxed(c, bb[bn - 1], &vb); buf_puts(&vb, ")");
  }
  else emit_iter_step_tail(c, &st, &vb);
  g_indent = save;
  emit_indent(g_pre, g_indent + 1);
  { char rf[24]; snprintf(rf, sizeof rf, "_t%d", tout); emit_str_append_text(c, !st.slot && gvt == TY_STRING ? bb[bn - 1] : -1, g_pre, rf, vb.p ? vb.p : "\"\""); }
  buf_puts(g_pre, ";\n"); free(vb.p);
  if (!once && transform && transform->handle) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (SP_UNLIKELY(sp_String_cstr(_t%d) != _t%d || sp_str_byte_len(sp_String_cstr(_t%d)) != _t%d)) sp_raise_cls(\"RuntimeError\", \"string modified\");\n",
               transform->handle, transform->bytes, transform->handle, transform->length);
  }
  if (twh) {
    emit_indent(g_pre, g_indent + 1);
    /* (by the length alone: CRuby lets an edit that keeps the buffer and the length pass) */
    buf_printf(g_pre, "if (SP_UNLIKELY(sp_str_byte_len(sp_String_cstr(_t%d)) != _t%d)) sp_raise_cls(\"RuntimeError\", \"string modified\");\n",
               twh, twl);
  }
  if (once) {
    /* (the tail by its byte count too: a NUL in it ended the C string) */
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_String_append_n(_t%d, _t%d + _t%d + _t%d, (size_t)(_t%d - _t%d - _t%d)); break;\n", tout, ts, tpos, tme, tslen, tpos, tme);
  }
  else {
    /* an empty match keeps the character after it and steps past the
       whole of it: one byte at a time split a multibyte character */
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "if (_t%d == _t%d) { sp_int _cl = _t%d + _t%d < _t%d && !sp_str_is_binary(_t%d) ? sp_utf8_advance(_t%d + _t%d + _t%d) : 1; if (_t%d + _t%d < _t%d) sp_String_append_bin(_t%d, sp_str_substr(_t%d, _t%d + _t%d, _cl)); _t%d += _t%d + _cl; }\n",
               tme, tms, tpos, tme, tslen, ts, ts, tpos, tme, tpos, tme, tslen, tout, ts, tpos, tme, tpos, tme);
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "else { _t%d += _t%d; }\n", tpos, tme);
  }
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  if (tkm) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_re_put_back_match(&_t%d);\n", tkm); }
  /* the result of a binary subject is binary, as CRuby's gsub and the
     non-block form's (sp_re_gsub) */
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (sp_str_is_binary(_t%d) && !_t%d->binary) { _t%d->binary = 1; sp_fd_publish(_t%d); }\n", ts, tout, tout, tout);
  buf_printf(b, "_t%d->data", tout);
  if (tsm) transform->matched = tsm;
  return 1;
}

/* poly_recv.sum([init]) { |x| f(x) } as an expression: the receiver is a value
   only known to be an Array at runtime (a group_by bucket, a `case`-merged
   local), so coerce it to a poly array and fold the (boxed) block result with
   sp_poly_add, starting from the initial value or Integer 0. The block param is
   pinned to poly so a user-method call on the element dispatches dynamically
   (`bucket.sum(&:value)`). (#2872) */

/* A sum block's one parameter bound to element ti of array _t<ta> (kind
   k). A boxed element into a typed parameter is unboxed to its type, as
   the two-parameter binding does: bound as it was, a String parameter took
   the sp_RbVal and the C did not build. Both sum loops bind through this,
   the plain one and promote's (sp_SumState). */
static void emit_sum_elem_bind(Compiler *c, int block, const char *p0, const char *k, int ta, int ti, Buf *b) {
  buf_printf(b, "lv_%s = ", p0);
  Scope *psc = sp_streq(k, "Poly") ? comp_scope_of(c, block) : NULL;
  LocalVar *plv = psc ? scope_local(psc, BP0(c, block)) : NULL;
  if (plv && !ty_is_untyped(plv->type)) {
    char src[64];
    snprintf(src, sizeof src, "sp_PolyArray_get(_t%d, _t%d)", ta, ti);
    Repr pr = repr_of_slot(c, plv);
    emit_unbox_repr(c, pr, src, b);
  }
  else bp_elem_read(c, block, BP0(c, block), k, ta, ti, b);
  buf_puts(b, "; ");
}

int emit_sum_block_poly_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!name || !sp_streq(name, "sum")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  /* concrete typed arrays keep the tuned integer/float/string path below */
  if (repr_of(c, recv).kind != RK_BOXED) return 0;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return 0;
  if (block_param_is_multi(c, block, 0)) return 0;
  const char *p0 = block_param_name(c, block, 0);
  const char *p0r = p0 ? rename_local(p0) : NULL;
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (argc > 1) return 0;
  int ta = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp, tr = ++g_tmp;
  /* the receiver, then the initial value, then the receiver's check: nil, a
     number, a boolean or a Symbol has no sum (it answered the initial
     value), raised as CRuby does once the operands ran */
  buf_puts(b, "({ "); tr = hold_operand(c, recv, TY_POLY, 0, tr, 1, " ", b);
  buf_printf(b, "sp_RbVal _t%d = ", tacc);
  if (argc == 1) emit_boxed(c, argv[0], b);
  else buf_puts(b, "sp_box_int(0)");
  /* a String's sum is its checksum, the argument its bit width, and the
     block is not called: no elements, the checksum as the starting value */
  char bits[40];
  if (argc == 1) snprintf(bits, sizeof bits, "sp_poly_to_i(_t%d)", tacc);
  else snprintf(bits, sizeof bits, "16");
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); if (sp_poly_no_enum(_t%d))"
                " sp_raise_nomethod(sp_nomethod_msg_args(\"sum\", _t%d, %d, &_t%d));"
                " int _s%d = sp_rbval_is_string(_t%d);"
                " if (_s%d) _t%d = sp_box_int(sp_str_sum_bits(sp_rbval_string_bytes(_t%d), %s));"
                " sp_RbVal _t%d = _s%d ? sp_box_poly_array(sp_PolyArray_new())"
                " : _t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id) ? _t%d"
                " : sp_box_poly_array(sp_poly_to_a_arr(_t%d)); SP_GC_ROOT_RBVAL(_t%d)",
             tacc, tr, tr, argc, tacc, tr, tr, tr, tacc, tr,
             bits, ta, tr, tr, tr, tr, tr, ta);
  /* folded a value at a time (sp_sum_step) over the receiver itself when it
     is an Array of any kind (to_a would copy a typed one), its length and
     elements read at each step as the typed walks read them: a block that
     pushes onto it or pops it changes what is summed */
  buf_printf(b, "; sp_SumState _t%dS; sp_sum_init(&_t%dS, _t%d); SP_GC_ROOT_RBVAL(_t%dS.acc); "
                "for (sp_int _t%d = 0; _t%d < sp_poly_arr_len(_t%d); _t%d++) { ",
             tacc, tacc, tacc, tacc, ti, ti, ta, ti);
  int sum_view = view_push_iteration(c, block, TY_POLY, -1);
  /* a block of any other shape than plain requireds binds the element by
     the proc distribution */
  if (block_binds_gathered(c, block)) {
    if (p0r) buf_printf(b, "sp_RbVal lv_%s; ", p0r);
    char vals[96]; snprintf(vals, sizeof vals, "sp_yielded_args(0, sp_poly_arr_get(_t%d, _t%d))", ta, ti);
    emit_boxed_step_binds(c, block, vals, b, 0, 1);
  }
  else if (p0r) buf_printf(b, "sp_RbVal lv_%s = sp_poly_arr_get(_t%d, _t%d); ", p0r, ta, ti);
  /* A two-param block over a boxed HASH walks [key, value] pairs, so the
     element auto-splats across the params -- binding only the first left the
     second nil, and `h.sum { |k, v| v }` added nil to the accumulator. */
  /* (and each parameter past the second its element of the Array: `|a, b, w|`
     took w nil) */
  { const char *p1 = block_param_name(c, block, 1);
    if (p0r && p1 && !block_binds_gathered(c, block)) {
      for (int k = 1; k < 64; k++) {
        const char *pk = block_param_name(c, block, k);
        if (!pk) break;
        buf_printf(b, "sp_RbVal lv_%s = sp_poly_massign_get(lv_%s, %dLL); ", rename_local(pk), p0r, k);
      }
      buf_printf(b, "lv_%s = sp_poly_massign_get(lv_%s, 0LL); ", p0r, p0r);
    } }
  {
    Buf inner = {0}, valb = {0};
    Buf *saved_pre = g_pre; g_pre = &inner;
    /* the whole body: its leading statements ran nowhere */
    { int svlm = g_line_map; g_line_map = 0;
      IterStep st; emit_iter_step_open(c, block, 1, 0, &st);
      emit_iter_step_tail(c, &st, &valb);
      g_line_map = svlm; }
    g_pre = saved_pre;
    buf_drain_to(&inner, b);
    buf_printf(b, "sp_sum_step(&_t%dS, %s); }", tacc, valb.p ? valb.p : "sp_box_nil()");
    free(valb.p);
  }
  buf_printf(b, " sp_sum_result(&_t%dS); })", tacc);
  view_pop(c, sum_view);
  return 1;
}
static int emit_sum_block_over(Compiler *c, int id, int recv, int block, Buf *b);
/* array.sum([init]) { |x| f(x) } as an expression: sum the block's result
   over every element. Returns 1 if handled. */
int emit_sum_block_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!name || !sp_streq(name, "sum")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  return emit_sum_block_over(c, id, recv, block, b);
}
/* `recv.map { blk }.sum`, the map the analysis wrote for a boxed array's
   `sum { blk }` (sum_map, which types and narrows as a map does): one walk
   over recv that adds each block value as it comes, as CRuby's sum does,
   rather than the mapped array built first. */
int emit_sum_of_map_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int map = nt_ref(nt, id, "receiver"), args = nt_ref(nt, id, "arguments");
  if (!name || !sp_streq(name, "sum") || nt_ref(nt, id, "block") >= 0 || args >= 0 ||
      map < 0 || nt_kind(nt, map) != NK_CallNode || !nt_int(nt, map, "sum_map", 0)) return 0;
  int recv = nt_ref(nt, map, "receiver");
  int block = resolve_forwarded_block(c, nt_ref(nt, map, "block"));
  if (recv < 0 || block < 0) return 0;
  return emit_sum_block_over(c, id, recv, block, b);
}
/* The sum of `block`'s values over the elements of `recv`, the call `id`
   answering it (its arguments the seed). */
static int emit_sum_block_over(Compiler *c, int id, int recv, int block, Buf *b) {
  const NodeTable *nt = c->nt;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  /* an Array of objects, or a table's rows: each element is an sp_X *,
     bound as the walks bind it, into a block of one plain parameter whose
     slot holds that pointer. A row a block takes apart, or a parameter
     held as anything else, keeps its own emitter. */
  if (!ty_is_array(rt) && !ty_is_ptr_array(rt)) return 0;
  const char *k = rr.elem == TY_POLY ? "Poly" : array_iter_kind(rt);
  if (!k) return 0;
  if (sp_streq(k, "Ptr")) {
    const char *bp = block_param_name(c, block, 0);
    if (block_param_name(c, block, 1) || block_param_is_multi(c, block, 0) || block_rest_name(c, block))
      return 0;
    Scope *bsc = bp ? comp_scope_of(c, block) : NULL;
    LocalVar *blv = bsc ? scope_local(bsc, bp) : NULL;
    if (bp && (!blv || blv->type != ty_array_elem(rt))) return 0;
  }
  const char *p0 = block_param_name(c, block, 0); if (p0) p0 = rename_local(p0);
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  /* An empty block body (`sum {}`) answers nil for every element, which the
     boxed accumulation adds: an empty receiver never runs it and keeps the 0
     it starts from, and a non-empty one raises on the first nil, as CRuby's
     "nil can't be coerced" does (#3991). */
  TyKind acct = bn > 0 ? repr_as_ty(c, bb[bn - 1]) : TY_POLY;
  if (bn > 0 && acct == TY_NIL) acct = TY_POLY;
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (argc > 1) return 0;
  /* A String accumulator needs a String seed -- without one the sum starts at
     the Integer 0 and CRuby raises "String can't be coerced into Integer". */
  /* Every other block value accumulates BOXED rather than bailing out. The
     answer CRuby gives for `[1, 2].sum { true }` is a TypeError from `0 + true`,
     and only sp_poly_add can raise it: declining the fold left the call to the
     generic dispatch, which answered NoMethodError instead (#4327). TY_NIL was
     already routed this way for exactly that reason. */
  /* So does a block with a `next` or a `redo` of its own, whose step answers
     through a slot (emit_iter_step_value): a bare `next` answers nil, which
     only the boxed add refuses as CRuby does. */
  /* And so does a seed of another class than the block's values, other
     than a number: CRuby's accumulator is the seed, so `sum({}) { |x| x }`
     raises from the Hash's missing `+` (fold_seed_typed, as the blockless
     sum decides it), where the typed accumulator took the Hash as an sp_int
     and did not build. */
  /* A boxed seed keeps its run-time class even with a typed block. */
  /* A String seed keeps its handle until the first addition. */
  TyKind seedt = argc == 1 ? fold_seed_ntype(c, argv[0]) : TY_INT;
  int float_int_seed = acct == TY_FLOAT && seedt == TY_INT && !iter_step_needs_frame(c, block);
  acct = float_int_seed ? TY_FLOAT : fold_sum_type(seedt, acct, g_promote_mode);
  if (iter_step_needs_frame(c, block)) acct = TY_POLY;
  /* A poly block value (e.g. a product of values read out of poly containers,
     as in a range sum redispatched over an int array) accumulates into a boxed
     sp_RbVal via sp_poly_add, like the poly-receiver sum path. An empty range
     leaves the boxed init (0), so `(1...1).sum { ... }` is a well-typed 0. */
  if (acct == TY_POLY) {
    int ta = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp, tn = ++g_tmp;
    buf_printf(b, "({ sp_%sArray *_t%d = ", k, ta); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", ta, tacc);
    if (argc == 1) emit_boxed(c, argv[0], b); else buf_puts(b, "sp_box_int(0)");
    /* the length the walk starts at, read after the seed ran (it may push
       onto the receiver), says whether the block ran; folded a value at a
       time (sp_sum_step) */
    buf_printf(b, "; sp_int _t%d = sp_%sArray_length(_t%d)", tn, k, ta);
    buf_printf(b, "; sp_SumState _t%dS; sp_sum_init(&_t%dS, _t%d); SP_GC_ROOT_RBVAL(_t%dS.acc); "
                  "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++) { ",
               tacc, tacc, tacc, tacc, ti, ti, k, ta, ti);
    /* A 2+-param block over an array of sub-arrays auto-splats each element
       into the params (`sum { |v, i| v }` over [v, i] pairs); a single param
       binds the whole element. Each param is gated on liveness. */
    {
      int nps = 0; while (block_param_name(c, block, nps)) nps++;
      if (nps >= 2 && !block_param_is_multi(c, block, 0)) {
        int te = ++g_tmp;
        buf_printf(b, "sp_RbVal _t%d = sp_%sArray_get(_t%d, _t%d); ", te, k, ta, ti);
        /* (the parameters' implied to_ary of the element: its row) */
        te = emit_boxed_to_ary(c, nt_ref(c->nt, block, "parameters"), NTI_YIELDED, te, b, 0);
        Scope *bsc = comp_scope_of(c, block);
        for (int pj = 0; pj < nps; pj++) {
          const char *pn = block_param_name(c, block, pj);
          LocalVar *plv = (pn && bsc) ? scope_local(bsc, pn) : NULL;
          if (!plv) continue;
          /* a typed parameter takes its part unboxed, as the one-parameter
             binding does (emit_sum_elem_bind): a String handle's slot took
             the sp_RbVal and the C did not build */
          char src[64];
          snprintf(src, sizeof src, "sp_poly_massign_get(_t%d, %d)", te, pj);
          buf_printf(b, "lv_%s = ", rename_local(pn));
          if (!ty_is_untyped(plv->type)) { Repr pr = repr_of_slot(c, plv); emit_unbox_repr(c, pr, src, b); }
          else buf_puts(b, src);
          buf_puts(b, "; ");
        }
      }
      else if (p0) emit_sum_elem_bind(c, block, p0, k, ta, ti, b);
    }
    {
      Buf inner = {0}, valb = {0};
      Buf *saved_pre = g_pre; g_pre = &inner;
      { int svlm = g_line_map; g_line_map = 0;  /* a #line directive mid stmt-expr is a stray '#' */
        if (bn > 0) {
          IterStep st; emit_iter_step_open(c, block, 1, 0, &st);
          emit_iter_step_tail(c, &st, &valb);
        }
        else buf_puts(&valb, "sp_box_nil()");
        g_line_map = svlm; }
      g_pre = saved_pre;
      buf_drain_to(&inner, b);
      buf_printf(b, "sp_sum_step(&_t%dS, %s); }", tacc, valb.p ? valb.p : "sp_box_nil()");
      free(valb.p);
    }
    buf_printf(b, " _t%d = _t%d ? sp_sum_result(&_t%dS) : _t%d;", tacc, tn, tacc, tacc);
    /* The call's own type may be a scalar the inference settled on (an int
       array's `sum {}` is an Integer where it answers at all), so hand back
       what the caller's slot holds; a nil term raises inside the loop before
       this is reached. */
    TyKind sret = repr_as_ty(c, id);
    if (sret == TY_INT || sret == TY_FLOAT || sret == TY_STRING) {
      char accsrc[32]; snprintf(accsrc, sizeof accsrc, "_t%d", tacc);
      buf_puts(b, " ");
      emit_unbox_text(c, sret, accsrc, b);
      buf_puts(b, "; })");
    }
    else buf_printf(b, " _t%d; })", tacc);
    return 1;
  }
  /* a float initial value promotes the whole sum to Float, even when the block
     yields integers (matches analyze and CRuby): accumulate in floating point
     rather than truncating the init into an integer accumulator. */
  if (argc == 1 && argv && repr_as_ty(c, argv[0]) == TY_FLOAT) acct = TY_FLOAT;
  int ta = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp, tn = ++g_tmp;
  /* Float accumulation uses Kahan-Babuska-Neumaier compensation (matches
     CRuby's Array#sum), so it needs a running compensation temp plus
     per-iteration x/t temps. Integer sums use none of them. The shared step
     now owns the per-iteration temporaries and the non-finite branches. */
  int tc = -1;
  if (acct == TY_FLOAT) tc = ++g_tmp;
  buf_printf(b, "({ sp_%sArray *_t%d = ", k, ta); emit_expr(c, recv, b);
  /* rooted the way the poly-accumulator arm above roots its receiver: the
     element is taken out of this temp on every turn and the block allocates
     in between */
  buf_printf(b, "; SP_GC_ROOT(_t%d); ", ta);
  int tseed = -1;
  if (float_int_seed && argc == 1) {
    tseed = ++g_tmp;
    buf_printf(b, "sp_int _t%d = ", tseed); emit_expr(c, argv[0], b); buf_puts(b, "; ");
  }
  emit_ctype(c, acct, b); buf_printf(b, " _t%d = ", tacc);
  if (argc == 1) {
    Repr init_r = repr_of(c, argv[0]);
    TyKind init_t = init_r.as_ty;
    if (acct == TY_FLOAT && init_t == TY_INT) {
      if (tseed >= 0) buf_printf(b, "(sp_float)_t%d", tseed);
      else { buf_puts(b, "(sp_float)("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
    }
    else if (acct == TY_FLOAT && init_r.kind == RK_BOXED) {
      buf_puts(b, "sp_poly_opnd_f("); emit_expr(c, argv[0], b); buf_puts(b, ")");
    }
    else if (acct == TY_INT && init_r.kind == RK_BOXED) {
      buf_puts(b, "sp_poly_opnd_i("); emit_expr(c, argv[0], b); buf_puts(b, ")");
    }
    else {
      emit_expr(c, argv[0], b);
    }
  }
  else {
    buf_puts(b, acct == TY_FLOAT ? "SP_FLT(0.0)" : "0");
  }
  if (acct == TY_FLOAT) buf_printf(b, "; sp_float _t%d = SP_FLT(0.0)", tc);
  if (acct == TY_STRING) buf_printf(b, "; SP_GC_ROOT(_t%d)", tacc);
  /* the length read at each step, as CRuby's each reads it: a block that
     pushes onto the receiver is summed over what it added, one that pops
     stops sooner. _t<tn>, the length it started at, says whether the block
     ran at all: read after the seed ran, as the arm above reads it */
  buf_printf(b, "; sp_int _t%d = sp_%sArray_length(_t%d)", tn, k, ta);
  buf_printf(b, "; for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++) { ", ti, ti, k, ta, ti);
  /* A 2+-param block over an array of sub-arrays auto-splats each element into
     the params -- `sum { |v, i| a[i] }` over the [value, index] pairs an
     each_with_index enumerator answers. The poly-accumulator branch above does
     the same; without it here only the first param was bound and the rest
     stayed nil, so `a[i]` read index nil on every iteration (#3989). Only a
     poly element can BE a sub-array, so a typed array keeps the plain bind. */
  {
    int nps = 0; while (block_param_name(c, block, nps)) nps++;
    if (nps >= 2 && sp_streq(k, "Poly") && !block_param_is_multi(c, block, 0)) {
      int te = ++g_tmp;
      buf_printf(b, "sp_RbVal _t%d = sp_PolyArray_get(_t%d, _t%d); ", te, ta, ti);
      /* (the parameters' implied to_ary of the element: its row) */
      te = emit_boxed_to_ary(c, nt_ref(c->nt, block, "parameters"), NTI_YIELDED, te, b, 0);
      Scope *bsc = comp_scope_of(c, block);
      for (int pj = 0; pj < nps; pj++) {
        const char *pn = block_param_name(c, block, pj);
        LocalVar *plv = (pn && bsc) ? scope_local(bsc, pn) : NULL;
        if (!plv) continue;
        char src[96];
        snprintf(src, sizeof src, "sp_poly_massign_get(_t%d, %d)", te, pj);
        buf_printf(b, "lv_%s = ", rename_local(pn));
        if (ty_is_untyped(plv->type)) buf_puts(b, src);
        else { Repr pr = repr_of_slot(c, plv); emit_unbox_repr(c, pr, src, b); }
        buf_puts(b, "; ");
      }
    }
    else if (p0) {
      emit_sum_elem_bind(c, block, p0, k, ta, ti, b);
    }
  }
  /* The block's value expression may spill setup statements to g_pre (e.g.
     a nested count loop). Those must run per iteration: redirect g_pre into
     a local buffer while emitting the value, then splice it into the loop
     body ahead of the accumulation. */
  {
    Buf inner = {0}, valb = {0};
    Buf *saved_pre = g_pre; g_pre = &inner;
    { int svlm = g_line_map; g_line_map = 0;  /* a #line directive mid stmt-expr is a stray '#' */
      IterStep st; emit_iter_step_open(c, block, 0, 0, &st);
      /* a block value that can be nil is the accumulator's operand: CRuby's
         "nil can't be coerced into <the accumulator's class>", which is
         Integer until a Float term arrives when the sum starts at an
         Integer (the first term), Float after it */
      TyKind vk = iter_step_tail_ty(c, &st);
      Buf ob; memset(&ob, 0, sizeof ob);
      if ((ty_is_int_or_float(acct)) && oint_kind(vk) && emit_iter_step_tail_o(c, &st, vk, &ob)) {
        char lc[48];
        if (acct == TY_INT) snprintf(lc, sizeof lc, "\"Integer\"");
        else if (argc == 1 && repr_as_ty(c, argv[0]) == TY_FLOAT) snprintf(lc, sizeof lc, "\"Float\"");
        else snprintf(lc, sizeof lc, "(_t%d == 0 ? \"Integer\" : \"Float\")", ti);
        if (vk == TY_FLOAT) buf_printf(&valb, "sp_ofloat_opnd_in(%s, %s)", ob.p, lc);
        else buf_printf(&valb, "%ssp_oint_opnd_in(%s, %s)", acct == TY_FLOAT ? "(sp_float)" : "", ob.p, lc);
      }
      else emit_iter_step_tail(c, &st, &valb);
      free(ob.p);
      g_line_map = svlm; }
    g_pre = saved_pre;
    if (inner.p) buf_puts(b, inner.p);
    if (acct == TY_INT) {
      buf_printf(b, "_t%d = sp_int_add%s(_t%d, %s)", tacc, bn > 0 && nullable_int_value(c, bb[bn - 1]) ? "" : "_nn", tacc, valb.p ? valb.p : "0");
    }
    else if (acct == TY_STRING) {
      buf_printf(b, "_t%d = sp_str_concat(_t%d, %s)", tacc, tacc, valb.p ? valb.p : "\"\"");
    }
    else {
      /* a block value that can be nil arrives plain: the nil raised at its
         coercion (the accumulator's TypeError), before it could ride through
         the sum */
      /* Compensate finite additions and preserve Infinity and NaN. */
      buf_printf(b, "sp_float_sum_step(&_t%d, &_t%d, %s)",
                 tacc, tc, valb.p ? valb.p : "SP_FLT(0.0)");
    }
    free(inner.p); free(valb.p);
  }
  /* The expression has to carry the type the CALL was inferred at, the way the
     general fold does. A block-forwarding method is inlined per call site, so
     the site handed a real Proc accumulates boxed while the site handed a
     literal block accumulates concretely -- one node, one inferred type, and
     the concrete accumulator went into the boxed slot the method's return
     type declared (#3916). */
  {
    char accn[96];
    if (acct == TY_FLOAT) snprintf(accn, sizeof accn, "(_t%d ? _t%d + _t%d : _t%d)", tn, tacc, tc, tacc);
    else snprintf(accn, sizeof accn, "_t%d", tacc);
    buf_puts(b, "; } ");
    if (float_int_seed && repr_of(c, id).kind == RK_BOXED) {
      buf_printf(b, "_t%d == 0 ? sp_box_int(", tn);
      if (tseed >= 0) buf_printf(b, "_t%d", tseed); else buf_puts(b, "0");
      buf_puts(b, ") : "); emit_boxed_text(c, acct, accn, b);
    }
    else if (repr_of(c, id).kind == RK_BOXED) emit_boxed_text(c, acct, accn, b);
    else buf_puts(b, accn);
    buf_puts(b, "; })");
  }
  return 1;
}

/* Whether the chunk folds below take `block`, whose last statement `key`
   gives the key: an Integer, a boxed key (a nilable Integer among them)
   where the fold keeps it boxed (keeps_boxed), or true/false where the fold
   boxes the key back (keeps_bool), and no `next` that gives another. Any
   other key takes the general chunk walk. */
static int chunk_key_int_fold(Compiler *c, int block, int key, int keeps_boxed, int keeps_bool) {
  Repr r = repr_of(c, key);
  int int_key = r.kind == RK_SCALAR && r.as_ty == TY_INT;
  int boxed_key = keeps_boxed && (r.kind == RK_BOXED || (r.kind == RK_OPT && r.as_ty == TY_INT));
  int bool_key = keeps_bool && r.kind == RK_SCALAR && r.as_ty == TY_BOOL;
  if (!int_key && !boxed_key && !bool_key) return 0;
  return vp_first_jump(c->nt, nt_ref(c->nt, block, "body"), VJ_NEXT) < 0;
}

/* int_array.slice_when { |a, b| cond }.inspect  or
   int_array.chunk { |x| key }[.to_a].inspect  ->  inspect string.
   Emits setup to g_pre and the result variable to b. Returns 1 if handled. */
int emit_slice_when_chunk_inspect_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || !sp_streq(name, "inspect")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  int materialized = nt_kind(nt, recv) == NK_CallNode && nt_name_is(nt, recv, SYM_TO_A);
  if (materialized) recv = nt_ref(nt, recv, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode) return 0;
  const char *m = nt_str(nt, recv, "name");
  if (!m) return 0;
  if (an_adjacent_predicate_mode(c, recv)) return 0;
  int is_sw = sp_streq(m, "slice_when");
  int is_ck = sp_streq(m, "chunk");
  /* The ordinary Array inspection reads the materialized slice runs. */
  if (is_sw && materialized) return 0;
  if (!is_sw && !is_ck) return 0;
  int block = nt_ref(nt, recv, "block");
  if (block < 0) return 0;
  int pr = nt_ref(nt, recv, "receiver");
  if (pr < 0) return 0;
  /* an empty array literal has nothing to slice/chunk: the whole chain is
     statically "[]" (the literal has no side effects to preserve) */
  if (repr_as_ty(c, pr) == TY_UNKNOWN &&
      nt_kind(nt, pr) == NK_ArrayNode) {
    int en = 0; nt_arr(nt, pr, "elements", &en);
    if (en == 0) { buf_puts(b, "\"[]\""); return 1; }
  }
  if (repr_of(c, pr).elem != TY_INT) return 0;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return 0;
  const char *p0n = block_param_name(c, block, 0);
  if (!p0n) return 0;
  const char *p0 = rename_local(p0n);

  if (is_sw) {
    /* slice_when { |a, b| cond } */
    const char *p1n = block_param_name(c, block, 1);
    if (!p1n) return 0;
    const char *p1 = rename_local(p1n);
    int ta = ++g_tmp, tout = ++g_tmp, tcur = ++g_tmp, ti = ++g_tmp, tres = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, pr, &rb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_IntArray *_t%d = %s;\n", ta, rb.p ? rb.p : ""); free(rb.p);
    /* rooted like the two arrays built below it: the length is the loop
       bound, re-read every turn, and the block runs between two reads */
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", ta);
    emit_indent(g_pre, g_indent);
    emit_root_new(g_pre, "sp_PtrArray", tout, "\n");
    emit_indent(g_pre, g_indent);
    emit_root_new(g_pre, "sp_IntArray", tcur, "\n");
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_IntArray_length(_t%d); _t%d++) {\n", ti, ti, ta, ti);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "lv_%s = ", p0);
    bp_elem_read(c, block, BP0(c, block), "Int", ta, ti, g_pre);
    buf_puts(g_pre, ";\n");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_IntArray_push_o(_t%d, sp_IntArray_oget(_t%d, _t%d));\n", tcur, ta, ti);   /* the element with its nil */
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d + 1 < sp_IntArray_length(_t%d)) {\n", ti, ta);
    emit_indent(g_pre, g_indent + 2);
    { int tnx = ++g_tmp; buf_printf(g_pre, "sp_int _t%d = _t%d + 1; lv_%s = ", tnx, ti, p1);
      bp_elem_read(c, block, block_param_name(c, block, 1), "Int", ta, tnx, g_pre); buf_puts(g_pre, ";\n"); }
    /* emit block body condition */
    ArmBinding binding = int_elem_binding(c, block, 2);
    int view = view_push_binding(c, block, &binding, bb, bn);
    emit_iter_step_lead(c, body, bn - 1, g_pre, g_indent + 2);
    int save = g_indent; g_indent += 2;
    Buf cb; memset(&cb, 0, sizeof cb); emit_expr(c, bb[bn - 1], &cb); g_indent = save;
    if (view >= 0) view_pop(c, view);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "if (%s) {\n", cb.p ? cb.p : "0"); free(cb.p);
    emit_indent(g_pre, g_indent + 3);
    buf_printf(g_pre, "sp_PtrArray_push(_t%d, _t%d);\n", tout, tcur);
    emit_indent(g_pre, g_indent + 3);
    buf_printf(g_pre, "_t%d = sp_IntArray_new(); SP_GC_ROOT(_t%d);\n", tcur, tcur);
    emit_indent(g_pre, g_indent + 2); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (sp_IntArray_length(_t%d) > 0) sp_PtrArray_push(_t%d, _t%d);\n", tcur, tout, tcur);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "const char *_t%d = sp_IntArrayPtrArray_inspect(_t%d);\n", tres, tout);
    buf_printf(b, "_t%d", tres);
    return 1;
  }

  /* chunk { |x| key_expr } -- group consecutive elements by key */
  if (!chunk_key_int_fold(c, block, bb[bn - 1], 1, 0)) return 0;
  /* A boxed key keeps chunk's key protocol (sp_chunk_key_role): nil and
     :_separator drop the element and end the run, :_alone makes a run of
     the one element. */
  int boxed_key = repr_of(c, bb[bn - 1]).kind != RK_SCALAR;
  int ta = ++g_tmp, tkeys = ++g_tmp, tgrps = ++g_tmp, tcur = ++g_tmp;
  int tpk = ++g_tmp, ti = ++g_tmp, tstr = ++g_tmp, tj = ++g_tmp, tres = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, pr, &rb);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_IntArray *_t%d = %s;\n", ta, rb.p ? rb.p : ""); free(rb.p);
  /* rooted for the walk, as the slice_when arm above roots its receiver */
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", ta);
  emit_indent(g_pre, g_indent);
  emit_root_new(g_pre, boxed_key ? "sp_PolyArray" : "sp_IntArray", tkeys, "\n");
  emit_indent(g_pre, g_indent);
  emit_root_new(g_pre, "sp_PtrArray", tgrps, "\n");
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_IntArray *_t%d = NULL;\n", tcur);
  emit_indent(g_pre, g_indent);
  if (boxed_key) emit_root_rbval(g_pre, tpk, NULL, "\n");
  else buf_printf(g_pre, "sp_int _t%d = 0;\n", tpk);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_IntArray_length(_t%d); _t%d++) {\n", ti, ti, ta, ti);
  /* the element as yielded, with its nil, before the block can replace it */
  int tel = ++g_tmp;
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_oint _t%d = sp_IntArray_oget(_t%d, _t%d);\n", tel, ta, ti);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "lv_%s = ", p0);
  bp_elem_read(c, block, BP0(c, block), "Int", ta, ti, g_pre);
  buf_puts(g_pre, ";\n");
  /* emit key expression */
  ArmBinding binding = int_elem_binding(c, block, 1);
  int view = view_push_binding(c, block, &binding, bb, bn);
  emit_iter_step_lead(c, body, bn - 1, g_pre, g_indent + 1);
  int save = g_indent; g_indent++;
  Buf kb; memset(&kb, 0, sizeof kb);
  if (boxed_key) emit_boxed(c, bb[bn - 1], &kb); else emit_expr(c, bb[bn - 1], &kb);
  g_indent = save;
  if (view >= 0) view_pop(c, view);
  int trole = -1;
  char tkey[32];
  emit_indent(g_pre, g_indent + 1);
  if (boxed_key) {
    int tk = ++g_tmp; trole = ++g_tmp;
    snprintf(tkey, sizeof tkey, "_t%d", tk);
    emit_root_rbval(g_pre, tk, kb.p, "\n");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_ChunkKeyRole _t%d = sp_chunk_key_role(%s);\n", trole, tkey);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d == SP_CHUNK_DROP) { _t%d = NULL; continue; }\n", trole, tcur);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (!_t%d || _t%d == SP_CHUNK_ALONE || !sp_poly_rb_equal(_t%d, %s)) {\n", tcur, trole, tpk, tkey);
  }
  else {
    snprintf(tkey, sizeof tkey, "_tkey_%d", ta);
    buf_printf(g_pre, "sp_int %s = %s;\n", tkey, kb.p ? kb.p : "0");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d == 0 || %s != _t%d) {\n", ti, tkey, tpk);
  }
  free(kb.p);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "_t%d = sp_IntArray_new(); SP_GC_ROOT(_t%d);\n", tcur, tcur);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, boxed_key ? "sp_PolyArray_push(_t%d, %s);\n" : "sp_IntArray_push(_t%d, %s);\n", tkeys, tkey);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "sp_PtrArray_push(_t%d, _t%d);\n", tgrps, tcur);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "_t%d = %s;\n", tpk, tkey);
  emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_IntArray_push_o(_t%d, _t%d);\n", tcur, tel);
  if (boxed_key) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d == SP_CHUNK_ALONE) _t%d = NULL;\n", trole, tcur);
  }
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  /* build inspect string */
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_String", tstr, "sp_String_new(\"[\")", "\n");
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) {\n", tj, tj, tkeys, tj);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "if (_t%d > 0) sp_String_append(_t%d, \", \");\n", tj, tstr);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_String_append(_t%d, \"[\");\n", tstr);
  emit_indent(g_pre, g_indent + 1);
  if (boxed_key) buf_printf(g_pre, "sp_String_append(_t%d, sp_poly_inspect(sp_PolyArray_get(_t%d, _t%d)));\n", tstr, tkeys, tj);
  else buf_printf(g_pre, "sp_String_append(_t%d, sp_int_to_s(sp_IntArray_get(_t%d, _t%d)));\n", tstr, tkeys, tj);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_String_append(_t%d, \", \");\n", tstr);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_String_append(_t%d, sp_IntArray_inspect((sp_IntArray*)_t%d->data[_t%d]));\n", tstr, tgrps, tj);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_String_append(_t%d, \"]\");\n", tstr);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_String_append(_t%d, \"]\");\n", tstr);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "const char *_t%d = _t%d->data;\n", tres, tstr);
  buf_printf(b, "_t%d", tres);
  return 1;
}

/* hash.chunk { |k, v| key }.to_a -> a poly array of [key, [[k, v], ...]] pairs
   grouping consecutive entries by the block key. The key is boxed, so any key
   type works, and CRuby's separator protocol applies (sp_chunk_key_role): a
   nil or :_separator key drops the entry and breaks the current run; :_alone
   chunks one entry per group; another `_` Symbol raises. Emits setup to g_pre
   and the result variable to b. */
static int emit_hash_chunk_first_class(Compiler *c, int pr, Repr hr, int block, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *hn = ty_hash_cname(hr.as_ty);
  if (!hn) return 0;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return 0;
  const char *p0n = block_param_name(c, block, 0);
  const char *p1n = block_param_name(c, block, 1);
  if (!p0n || !p1n) return 0;
  const char *p0 = rename_local(p0n);
  const char *p1 = rename_local(p1n);
  TyKind kt = hr.key, vt = hr.val;
  int th = ++g_tmp, tout = ++g_tmp, tcur = ++g_tmp, tpair = ++g_tmp, tkv = ++g_tmp;
  int tkey = ++g_tmp, tpk = ++g_tmp, thas = ++g_tmp, tnew = ++g_tmp, ti = ++g_tmp, trole = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, pr, &rb);
  emit_indent(g_pre, g_indent);
  emit_root_ptr_kind(g_pre, hn, "Hash", th, rb.p ? rb.p : "", "\n");
  free(rb.p);
  emit_indent(g_pre, g_indent);
  emit_root_new(g_pre, "sp_PolyArray", tout, "\n");
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_PolyArray", tcur, NULL, "\n");
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_PolyArray", tpair, NULL, "\n");
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_PolyArray", tkv, NULL, "\n");
  emit_indent(g_pre, g_indent);
  emit_root_rbval(g_pre, tkey, NULL, "\n");
  emit_indent(g_pre, g_indent);
  emit_root_rbval(g_pre, tpk, NULL, "\n");
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "int _t%d = 0, _t%d = 0;\n", thas, tnew);
  int mark = emit_hash_walk_begin(hr.as_ty, th, ti, g_pre, g_indent);
  int pair_key = emit_hash_yield_key(c, hr, th, ti);
  int pair_value = emit_hash_yield_value(c, hr, th, ti, 0);
  char ksrc[32], vsrc[32];
  snprintf(ksrc, sizeof ksrc, "_t%d", pair_key);
  snprintf(vsrc, sizeof vsrc, "_t%d", pair_value);
  /* (a Hash that holds the handle: its value is the handle) */
  int vh = typed_elem_is_handle(hr.as_ty);
  Scope *bsc = comp_scope_of(c, block);
  LocalVar *lv0 = bsc ? scope_local(bsc, p0n) : NULL;
  LocalVar *lv1 = bsc ? scope_local(bsc, p1n) : NULL;
  int box0 = lv0 && lv0->type == TY_POLY && kt != TY_POLY;
  int box1 = lv1 && lv1->type == TY_POLY && vt != TY_POLY;
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "lv_%s = ", p0);
  if (box0) emit_boxed_text(c, kt, ksrc, g_pre);
  /* (one representation: a String key or value into the parameter's face) */
  else if (lv0 && ty_is_string(repr_of_slot(c, lv0).as_ty)) {
    int dh0 = repr_of_slot(c, lv0).handle;
    buf_printf(g_pre, "%s%s%s", str_bytes_face_open(dh0), ksrc, str_bytes_face_close(dh0));
  }
  else buf_puts(g_pre, ksrc);
  buf_puts(g_pre, ";\n");
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "lv_%s = ", p1);
  if (box1) emit_held_boxed_text(c, typed_elem_held(hr.as_ty), vsrc, g_pre);
  else if (vh) emit_strbuf_param_bind_h(c, lv1, TY_STRING, 1, vsrc, g_pre);
  else if (lv1 && ty_is_string(repr_of_slot(c, lv1).as_ty)) {
    int dh1 = repr_of_slot(c, lv1).handle;
    buf_printf(g_pre, "%s%s%s", str_bytes_face_open(dh1), vsrc, str_bytes_face_close(dh1));
  }
  else buf_puts(g_pre, vsrc);
  buf_puts(g_pre, ";\n");

  /* a `next <key>` writes the key slot itself */
  if (vp_first_jump(c->nt, nt_ref(nt, block, "body"), VJ_NEXT) >= 0) {
    char dst[24]; snprintf(dst, sizeof dst, "_t%d", tkey);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "%s = sp_box_nil();\n", dst);
    int save = g_indent; g_indent++;
    emit_block_value_into(c, block, dst, 1, BV_DEST_DEFAULT, g_indent);
    g_indent = save;
  }
  else {
    emit_iter_step_lead(c, body, bn - 1, g_pre, g_indent + 1);
    int save = g_indent; g_indent++;
    Buf kb; memset(&kb, 0, sizeof kb); emit_boxed(c, bb[bn - 1], &kb); g_indent = save;
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "_t%d = %s;\n", tkey, kb.p ? kb.p : "sp_box_nil()"); free(kb.p);
  }

  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_ChunkKeyRole _t%d = sp_chunk_key_role(_t%d);\n", trole, tkey);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "if (_t%d == SP_CHUNK_DROP) { _t%d = 0; continue; }\n", trole, thas);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "if (_t%d == SP_CHUNK_ALONE) { _t%d = 1; _t%d = 0; }\n", trole, tnew, thas);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "else if (!_t%d || !sp_poly_rb_equal(_t%d, _t%d)) { _t%d = 1; _t%d = 1; _t%d = _t%d; }\n",
             thas, tpk, tkey, tnew, thas, tpk, tkey);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "else _t%d = 0;\n", tnew);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "if (_t%d) {\n", tnew);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "_t%d = sp_PolyArray_new();\n", tcur);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "_t%d = sp_PolyArray_new();\n", tpair);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, _t%d);\n", tpair, tkey);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d));\n", tpair, tcur);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d));\n", tout, tpair);
  emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "_t%d = sp_PolyArray_new();\n", tkv);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, ", tkv);
  if (kt == TY_POLY) buf_puts(g_pre, ksrc); else emit_boxed_text(c, kt, ksrc, g_pre);
  buf_puts(g_pre, ");\n");
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, ", tkv);
  if (vt == TY_POLY) buf_puts(g_pre, vsrc); else emit_held_boxed_text(c, typed_elem_held(hr.as_ty), vsrc, g_pre);
  buf_puts(g_pre, ");\n");
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d));\n", tcur, tkv);
  emit_hash_walk_end(mark, g_pre, g_indent);
  buf_printf(b, "_t%d", tout);
  return 1;
}

/* int_array.chunk { |x| int_key }.to_a -> a poly array of [key, [members]] pairs
   (each a 2-element poly array), first-class so p/indexing/iteration work.
   Integer keys only, matching the chunk inspect path. Returns 1 if handled. */
int emit_chunk_first_class_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || !sp_streq(name, "to_a")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode) return 0;
  const char *m = nt_str(nt, recv, "name");
  if (!m || !sp_streq(m, "chunk")) return 0;
  int block = nt_ref(nt, recv, "block");
  if (block < 0) return 0;
  int pr = nt_ref(nt, recv, "receiver");
  if (pr < 0) return 0;
  Repr prr = repr_of(c, pr);
  if (ty_is_hash(prr.as_ty)) return emit_hash_chunk_first_class(c, pr, prr, block, b);
  if (prr.elem != TY_INT) return 0;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return 0;
  if (!chunk_key_int_fold(c, block, bb[bn - 1], 0, 1)) return 0;
  const char *p0n = block_param_name(c, block, 0);
  if (!p0n) return 0;
  const char *p0 = rename_local(p0n);

  int ta = ++g_tmp, tout = ++g_tmp, tcur = ++g_tmp, tpk = ++g_tmp, ti = ++g_tmp, thas = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, pr, &rb);
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_IntArray", ta, rb.p ? rb.p : "", "\n"); free(rb.p);
  emit_indent(g_pre, g_indent);
  emit_root_new(g_pre, "sp_PolyArray", tout, "\n");
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_IntArray", tcur, NULL, "\n");
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_PolyArray *_tpair_%d = NULL; SP_GC_ROOT(_tpair_%d);\n", ta, ta);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = 0; int _t%d = 0;\n", tpk, thas);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_IntArray_length(_t%d); _t%d++) {\n", ti, ti, ta, ti);
  /* the element as yielded, with its nil, before the block can replace it */
  int tel = ++g_tmp;
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_oint _t%d = sp_IntArray_oget(_t%d, _t%d);\n", tel, ta, ti);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "lv_%s = ", p0);
  bp_elem_read(c, block, BP0(c, block), "Int", ta, ti, g_pre);
  buf_puts(g_pre, ";\n");
  ArmBinding binding = int_elem_binding(c, block, 1);
  int view = view_push_binding(c, block, &binding, bb, bn);
  emit_iter_step_lead(c, body, bn - 1, g_pre, g_indent + 1);
  int save = g_indent; g_indent++;
  Buf kb; memset(&kb, 0, sizeof kb); emit_expr(c, bb[bn - 1], &kb); g_indent = save;
  Repr kr = repr_of(c, bb[bn - 1]);
  if (view >= 0) view_pop(c, view);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_int _tkey_%d = %s;\n", ta, kb.p ? kb.p : "0");
  free(kb.p);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "if (!_t%d || _tkey_%d != _t%d) {\n", thas, ta, tpk);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "_t%d = sp_IntArray_new();\n", tcur);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "_tpair_%d = sp_PolyArray_new();\n", ta);
  emit_indent(g_pre, g_indent + 2);
  /* a boolean group key boxes as true/false, not its 0/1 bits */
  buf_printf(g_pre, "sp_PolyArray_push(_tpair_%d, %s(_tkey_%d));\n", ta,
             kr.as_ty == TY_BOOL ? "sp_box_bool" : "sp_box_int", ta);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "sp_PolyArray_push(_tpair_%d, sp_box_int_array(_t%d));\n", ta, tcur);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_box_poly_array(_tpair_%d));\n", tout, ta);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "_t%d = _tkey_%d; _t%d = 1;\n", tpk, ta, thas);
  emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_IntArray_push_o(_t%d, _t%d);\n", tcur, tel);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  buf_printf(b, "_t%d", tout);
  return 1;
}

/* <array>.cycle.first(n) / .cycle.take(n) -> the first n elements of the infinite
   cycle: arr[i % len] for i in [0, n). Only the bounded consumers are handled; an
   unbounded cycle (bare, .to_a, .each, .map) is left to the loud reject so it can
   never hang. Returns 1 if handled. */
int emit_cycle_bounded_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || (!sp_streq(name, "first") && !sp_streq(name, "take"))) return 0;
  /* a program's own Enumerator#first / #take runs instead of the bounded fold */
  if (comp_builtin_kind_reopen_mi(c, id, TY_ENUMERATOR, name) >= 0) return 0;
  int ac; const int *av = nt_call_args(nt, id, &ac);
  if (ac != 1) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode) return 0;
  const char *rn = nt_str(nt, recv, "name");
  if (!rn || !sp_streq(rn, "cycle") || nt_ref(nt, recv, "block") >= 0) return 0;
  int cargs = nt_ref(nt, recv, "arguments");
  int cac = 0; if (cargs >= 0) nt_arr(nt, cargs, "arguments", &cac);
  if (cac != 0) return 0;  /* only the argless (infinite) cycle */
  int pr = nt_ref(nt, recv, "receiver");
  /* an Enumerator's cycle (through its to_a hop) is cycled as it is pulled
     (sp_poly_cycle): a generator runs only as far as first reads it */
  if (enum_hop_enumerator(c, pr) >= 0 || comp_cycle_object(c, pr) >= 0) return 0;
  Repr rr = repr_of(c, pr);
  TyKind rt = rr.as_ty;
  if (!ty_is_array(rt)) return 0;
  /* a poly array has no array_kind; name it like every other Poly emit (#3604) */
  const char *k = rr.elem == TY_POLY ? "Poly" : array_kind(rt);
  if (!k) return 0;
  /* first(n) answered poly beside another site's kind (the analyzer's per-site
     answer for cycle.first): the elements are boxed into a poly array as the
     bounded result, so the call's value has the kind its type names (T4) */
  int boxed_out = repr_as_ty(c, id) == TY_POLY_ARRAY && !sp_streq(k, "Poly");
  int ta = ++g_tmp, tn = ++g_tmp, tr = ++g_tmp, tlen = ++g_tmp, ti = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, pr, &rb);
  Buf nb = {0}, npre = {0};
  Buf *sv = g_pre; g_pre = &npre; emit_int_expr(c, av[0], &nb); g_pre = sv;
  buf_drain_to(&npre, g_pre);
  emit_indent(g_pre, g_indent);
  emit_root_ptr_kind(g_pre, k, "Array", ta, rb.p ? rb.p : "", "\n"); free(rb.p);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = %s;\n", tn, nb.p ? nb.p : "0"); free(nb.p);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (_t%d < 0) sp_raise_cls(\"ArgumentError\", \"attempt to take negative size\");\n", tn);
  /* (the Enumerator's first(n) makes its Array of n before the walk, enum_first) */
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (_t%d > SP_ARY_MAX_SIZE) sp_ary_size_too_big();\n", tn);
  emit_indent(g_pre, g_indent);
  if (boxed_out) emit_root_new(g_pre, "sp_PolyArray", tr, "\n");
  else emit_root_new_kind(g_pre, k, "Array", tr, "\n");
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = sp_%sArray_length(_t%d);\n", tlen, k, ta);
  emit_indent(g_pre, g_indent);
  /* the receiver's nils, repeated: each element copied with its nil */
  int onum_c = is_numeric_literal_tag(k);
  if (boxed_out) {
    Buf eb; memset(&eb, 0, sizeof eb);
    char src[ARGOV_TEXT_LEN];
    typed_elem_getf(src, sizeof src, rt, k, "_t%d, _t%d %% _t%d", ta, ti, tlen);
    emit_boxed_elem_read(c, ty_array_elem(rt), src, &eb);
    buf_printf(g_pre, "if (_t%d > 0) for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) sp_PolyArray_push(_t%d, %s);\n",
               tlen, ti, ti, tn, ti, tr, eb.p ? eb.p : "sp_box_nil()");
    free(eb.p);
  }
  else {
    buf_printf(g_pre, "if (_t%d > 0) for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) ", tlen, ti, ti, tn, ti);
    emit_elem_entry(g_pre, 0, rt, k, "push", onum_c ? "_o" : "");
    buf_printf(g_pre, "(_t%d, sp_%sArray_%s%s(_t%d, _t%d %% _t%d));\n", tr, k, onum_c ? "oget" : "get",
               onum_c ? "" : typed_elem_store_sfx(rt), ta, ti, tlen);
  }
  buf_printf(b, "_t%d", tr);
  return 1;
}

/* Bind a chunk / slice_before / slice_after block's params to element ti of
   the snapshot ta, on the line the caller has indented. A block of two or
   more params over a poly snapshot splats an element that is an Array across
   the first two, as CRuby's yield of one value does (a Hash's [key, value]
   pairs); any other element binds the first, with the second nil. The second
   is written only where it has a C declaration (`_2` beside `_1` and `_3`
   has none) and is not the first's own name (`|_, _|`). */
/* A boxed element bound to block parameter lv of type at: as is into a poly
   slot, with its nil into a slot that holds one */
static void chunk_param_unbox(Compiler *c, LocalVar *lv, TyKind at, const char *v, Buf *b) {
  if (at == TY_POLY) buf_puts(b, v);
  else if (oint_kind(at) && lv && slot_is_oint(lv)) buf_printf(b, "%s(%s)", oint_unbox(at), v);
  else emit_unbox_repr(c, repr_rendered(c, at, lv && repr_of_slot(c, lv).handle), v, b);
}
static void emit_chunk_elem_bind(Compiler *c, int ta, int ti, const char *p0, const char *p1, int p1_declared,
                                 LocalVar *lva, LocalVar *lvb, TyKind at0, TyKind at1, int pin_poly) {
  char gv[48]; snprintf(gv, sizeof gv, "sp_PolyArray_get(_t%d, _t%d)", ta, ti);
  if (pin_poly && p1) {
    int te = ++g_tmp;
    emit_root_rbval(g_pre, te, gv, "\n");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "int _fs%d = (_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id));\n", te, te, te);
    emit_indent(g_pre, g_indent + 1);
    /* a param the pass typed (not pinned) takes the value unboxed */
    char v0[160], v1[160];
    snprintf(v0, sizeof v0, "(_fs%d ? sp_poly_index_poly(_t%d, sp_box_int(0)) : _t%d)", te, te, te);
    snprintf(v1, sizeof v1, "(_fs%d ? sp_poly_index_poly(_t%d, sp_box_int(1)) : sp_box_nil())", te, te);
    buf_printf(g_pre, "lv_%s = ", p0);
    chunk_param_unbox(c, lva, at0, v0, g_pre);
    buf_puts(g_pre, ";\n");
    if (p1_declared && !sp_streq(p0, p1)) {
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "lv_%s = ", p1);
      chunk_param_unbox(c, lvb, at1, v1, g_pre);
      buf_puts(g_pre, ";\n");
    }
    return;
  }
  buf_printf(g_pre, "lv_%s = ", p0);
  chunk_param_unbox(c, lva, at0, gv, g_pre);
  buf_puts(g_pre, ";\n");
}

/* Core of the chunk-family emissions: emit the runs poly-array (or [key,
   run] pairs for chunk) for the chunk-family call node `ck` into g_pre and
   return its temp id (-1 when the shape is not servable). Direct adjacent
   materialization walks the live Array. The Enumerator constructor keeps
   its existing source conversion until it can defer the walk. array_result
   reports the call's inferred layout; NULL means an explicit .to_a. */
static int emit_chunk_family_runs(Compiler *c, int ck, int *array_result) {
  const NodeTable *nt = c->nt;
  const char *m = nt_str(nt, ck, "name");
  if (!m) return -1;
  int is_sw = sp_streq(m, "slice_when");
  int adjacent = is_sw || sp_streq(m, "chunk_while");
  int is_ck = sp_streq(m, "chunk");
  int is_sb = sp_streq(m, "slice_before");
  int is_sa = sp_streq(m, "slice_after");
  if (!adjacent && !is_ck && !is_sb && !is_sa) return -1;
  /* the block forms only; the value-pattern forms are served elsewhere */
  if ((is_sb || is_sa) && nt_ref(nt, ck, "arguments") >= 0) return -1;
  int block = nt_ref(nt, ck, "block");
  if (block < 0) return -1;
  /* Inference gives the call inside a guarded .to_a the type of the runs. */
  int materialized = !array_result || ty_is_array(repr_as_ty(c, ck));
  if (array_result) *array_result = materialized;
  int live_array = adjacent && materialized;
  int pr = nt_ref(nt, ck, "receiver");
  Repr prr = repr_of(c, pr);
  TyKind prt = prr.as_ty;
  int int_range = live_array && prt == TY_RANGE && range_enum_redispatch(c, ck);
  /* an empty [] literal never narrowed; serve it as an (empty) poly array */
  int pr_empty_lit = pr >= 0 && prt == TY_UNKNOWN &&
                     nt_kind(nt, pr) == NK_ArrayNode;
  if (pr_empty_lit) {
    int pen = 0; nt_arr(nt, pr, "elements", &pen);
    if (pen != 0) pr_empty_lit = 0;
  }
  if (pr < 0 || (prr.elem != TY_POLY && prr.elem != TY_INT && prr.kind != RK_BOXED &&
                 prr.elem != TY_STRING && prr.elem != TY_FLOAT && !pr_empty_lit && !int_range))
    return -1;
  /* A `&.` call has to reach the safe-nav guard first: this lowering walks the
     receiver and never looks at the operator, so `v&.chunk_while { }` walked a
     nil receiver and raised where CRuby answers nil. Stand down only BEFORE
     the guard runs -- it re-enters this emission on the guarded temp with
     g_sn_skip set, and that pass has to lower normally. */
  if (nt_safe_nav(nt, ck) && g_cg.arm.sn_skip != ck && prr.kind == RK_BOXED) return -1;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return -1;
  const char *p0n = block_param_name(c, block, 0);
  if (!p0n && !adjacent) return -1;
  const char *p1n = p0n ? block_param_name(c, block, 1) : NULL;
  const char *p0 = p0n ? rename_local(p0n) : NULL;
  const char *p1 = p1n ? rename_local(p1n) : NULL;

  Scope *bsc = comp_scope_of(c, block);
  LocalVar *lva = (bsc && p0n) ? scope_local(bsc, p0n) : NULL;
  LocalVar *lvb = (bsc && p1n) ? scope_local(bsc, p1n) : NULL;
  TyKind pta = lva ? lva->type : TY_UNKNOWN, ptb = lvb ? lvb->type : TY_UNKNOWN;
  /* Boxed/poly receivers destructure pairs as boxed values in
     emit_chunk_elem_bind; typed receivers unbox into the pass-assigned
     parameter slots. */
  int pin_poly = prr.elem == TY_POLY || prr.kind == RK_BOXED;
  /* promote boxes a Struct's int members but not the block params, which
     keep their sp_int declaration: unbox into them as a typed receiver does */
  if (g_promote_mode && pin_poly && pta == TY_INT && (!p1n || ptb == TY_INT)) pin_poly = 0;
  TyKind at0 = (lva && lva->type != TY_UNKNOWN) ? repr_of_slot(c, lva).as_ty : TY_POLY;
  TyKind at1 = (lvb && lvb->type != TY_UNKNOWN) ? repr_of_slot(c, lvb).as_ty : TY_POLY;

  int ta = ++g_tmp, tout = ++g_tmp, tcur = ++g_tmp, ti = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  if (live_array) {
    if (int_range) {
      buf_puts(&rb, "sp_box_int_array(sp_range_to_ia(");
      emit_expr(c, pr, &rb);
      buf_puts(&rb, "))");
    }
    else if (pr_empty_lit) buf_puts(&rb, "sp_box_poly_array(sp_PolyArray_new())");
    else emit_boxed(c, pr, &rb);
  }
  else if (!pr_empty_lit) emit_expr(c, pr, &rb);
  emit_indent(g_pre, g_indent);
  if (live_array) {
    emit_root_rbval(g_pre, ta, rb.p, "\n");
    if (prr.kind == RK_BOXED) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "if (!sp_poly_face_array_ok(_t%d)) _t%d = sp_box_poly_array(sp_poly_arr_recv(_t%d, \"%s\"));\n",
                 ta, ta, ta, m);
    }
  }
  else if (pr_empty_lit)
    emit_root_new(g_pre, "sp_PolyArray", ta, "\n");
  else if (prr.elem == TY_POLY)
    emit_root_ptr(g_pre, "sp_PolyArray", ta, rb.p ? rb.p : "", "\n");
  /* A boxed receiver (a container-read row, a boxed Hash) walks the elements
     sp_poly_arr_recv renders -- a hash's [key, value] pairs (#3451). */
  else if (prr.kind == RK_BOXED)
    emit_root_ptrf(g_pre, "sp_PolyArray", ta, "\n", "sp_poly_arr_recv(%s, \"%s\")", rb.p ? rb.p : "sp_box_nil()", m);
  else
    emit_root_ptrf(g_pre, "sp_PolyArray", ta, "\n", "sp_enum_items_from(sp_box_%s_array(%s))", prr.elem == TY_INT ? "int" : prr.elem == TY_STRING ? "str" : "float", rb.p ? rb.p : "");
  free(rb.p);
  emit_indent(g_pre, g_indent);
  emit_root_new(g_pre, "sp_PolyArray", tout, "\n");
  emit_indent(g_pre, g_indent);
  int int_runs = live_array && (prr.elem == TY_INT || int_range);
  const char *group = int_runs ? "Int" : "Poly";
  const char *box_group = int_runs ? "sp_box_int_array" : "sp_box_poly_array";
  emit_root_new_kind(g_pre, group, "Array", tcur, "\n");
  int previous = -1, current = -1;
  if (live_array) {
    previous = ++g_tmp; current = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_rbval(g_pre, previous, NULL, "\n");
  }
  int tpk = -1, thas = -1;
  if (is_ck) {
    tpk = ++g_tmp; thas = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_rbval(g_pre, tpk, NULL, "\n");
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "int _t%d = 0;\n", thas);
  }
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < %s(_t%d); _t%d++) {\n",
             ti, ti, live_array ? "sp_poly_arr_len" : "sp_PolyArray_length", ta, ti);
  if (is_ck) {
    int tk = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    emit_chunk_elem_bind(c, ta, ti, p0, p1, ptb != TY_UNKNOWN, lva, lvb, at0, at1, pin_poly);
    Buf kb; memset(&kb, 0, sizeof kb);
    /* a `next <key>` answers the key through a slot the body writes */
    if (vp_first_jump(c->nt, body, VJ_NEXT) >= 0) {
      int tnk = ++g_tmp;
      char dst[24]; snprintf(dst, sizeof dst, "_t%d", tnk);
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "sp_RbVal %s = sp_box_nil(); SP_GC_ROOT_RBVAL(%s);\n", dst, dst);
      int save = g_indent; g_indent += 1;
      emit_block_value_into(c, block, dst, 1, BV_DEST_DEFAULT, g_indent);
      g_indent = save;
      buf_puts(&kb, dst);
    }
    else {
      emit_iter_step_lead(c, body, bn - 1, g_pre, g_indent + 1);
      int save = g_indent; g_indent += 1;
      int arm = step_arm_begin();
      emit_boxed(c, bb[bn - 1], &kb); g_indent = save;
      step_arm_end(c, arm);
    }
    emit_indent(g_pre, g_indent + 1);
    emit_root_rbval(g_pre, tk, kb.p, "\n"); free(kb.p);
    int trole = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_ChunkKeyRole _t%d = sp_chunk_key_role(_t%d);\n", trole, tk);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d == SP_CHUNK_DROP) {\n", trole);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "if (_t%d) { sp_PolyArray *_pr = sp_PolyArray_new(); SP_GC_ROOT(_pr); sp_PolyArray_push(_pr, _t%d); sp_PolyArray_push(_pr, sp_box_poly_array(_t%d)); sp_PolyArray_push(_t%d, sp_box_poly_array(_pr)); _t%d = 0; }\n",
               thas, tpk, tcur, tout, thas);
    emit_indent(g_pre, g_indent + 2);
    buf_puts(g_pre, "continue;\n");
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d == SP_CHUNK_ALONE) {\n", trole);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "if (_t%d) { sp_PolyArray *_pr = sp_PolyArray_new(); SP_GC_ROOT(_pr); sp_PolyArray_push(_pr, _t%d); sp_PolyArray_push(_pr, sp_box_poly_array(_t%d)); sp_PolyArray_push(_t%d, sp_box_poly_array(_pr)); _t%d = 0; }\n",
               thas, tpk, tcur, tout, thas);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "sp_PolyArray *_al = sp_PolyArray_new(); SP_GC_ROOT(_al); sp_PolyArray_push(_al, sp_PolyArray_get(_t%d, _t%d)); sp_PolyArray *_pr = sp_PolyArray_new(); SP_GC_ROOT(_pr); sp_PolyArray_push(_pr, _t%d); sp_PolyArray_push(_pr, sp_box_poly_array(_al)); sp_PolyArray_push(_t%d, sp_box_poly_array(_pr));\n",
               ta, ti, tk, tout);
    emit_indent(g_pre, g_indent + 2);
    buf_puts(g_pre, "continue;\n");
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (!_t%d || !sp_poly_rb_equal(_t%d, _t%d)) {\n", thas, tpk, tk);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "if (_t%d) {\n", thas);
    emit_indent(g_pre, g_indent + 3);
    buf_printf(g_pre, "sp_PolyArray *_pr = sp_PolyArray_new(); SP_GC_ROOT(_pr); sp_PolyArray_push(_pr, _t%d); sp_PolyArray_push(_pr, sp_box_poly_array(_t%d)); sp_PolyArray_push(_t%d, sp_box_poly_array(_pr));\n", tpk, tcur, tout);
    emit_indent(g_pre, g_indent + 2); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "_t%d = sp_PolyArray_new(); _t%d = _t%d; _t%d = 1;\n", tcur, tpk, tk, thas);
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _t%d));\n", tcur, ta, ti);
  }
  else if (is_sb || is_sa) {
    /* single-element predicate: slice_before opens a new run at a true
       element (flushing the current run first); slice_after closes the run
       after a true element */
    int tc = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    emit_chunk_elem_bind(c, ta, ti, p0, p1, ptb != TY_UNKNOWN, lva, lvb, at0, at1, pin_poly);
    Buf cb; memset(&cb, 0, sizeof cb);
    if (!emit_block_cond_next(c, block, g_indent + 1, &cb)) {
      emit_iter_step_lead(c, body, bn - 1, g_pre, g_indent + 1);
      int save = g_indent; g_indent += 1;
      int arm = step_arm_begin();
      emit_cond(c, bb[bn - 1], &cb); g_indent = save;
      step_arm_end(c, arm);
    }
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "int _t%d = (%s) ? 1 : 0;\n", tc, cb.p ? cb.p : "0"); free(cb.p);
    if (is_sb) {
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "if (_t%d && sp_PolyArray_length(_t%d) > 0) {\n", tc, tcur);
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d));\n", tout, tcur);
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "_t%d = sp_PolyArray_new();\n", tcur);
      emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _t%d));\n", tcur, ta, ti);
    }
    else {
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _t%d));\n", tcur, ta, ti);
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "if (_t%d) {\n", tc);
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d));\n", tout, tcur);
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "_t%d = sp_PolyArray_new();\n", tcur);
      emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
    }
  }
  else {
    char prev_value[64], curr_value[64];
    if (live_array) {
      /* Hold the value that each delivered for the run and the next pair,
         even if the predicate replaces or removes it. */
      emit_indent(g_pre, g_indent + 1);
      emit_root_rbvalf(g_pre, current, "\n", "sp_poly_arr_get(_t%d, _t%d)", ta, ti);
      snprintf(prev_value, sizeof prev_value, "_t%d", previous);
      snprintf(curr_value, sizeof curr_value, "_t%d", current);
    }
    else {
      snprintf(prev_value, sizeof prev_value, "sp_PolyArray_get(_t%d, _t%d - 1)", ta, ti);
      snprintf(curr_value, sizeof curr_value, "sp_PolyArray_get(_t%d, _t%d)", ta, ti);
    }
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d > 0) {\n", ti);
    if (p0) {
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "lv_%s = ", p0);
      chunk_param_unbox(c, lva, at0, prev_value, g_pre);
      buf_puts(g_pre, ";\n");
    }
    if (p1) {
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "lv_%s = ", p1);
      chunk_param_unbox(c, lvb, at1, curr_value, g_pre);
      buf_puts(g_pre, ";\n");
    }
    Buf cb; memset(&cb, 0, sizeof cb);
    if (!emit_block_cond_next(c, block, g_indent + 2, &cb)) {
      emit_iter_step_lead(c, body, bn - 1, g_pre, g_indent + 2);
      int save = g_indent; g_indent += 2;
      int arm = step_arm_begin();
      emit_cond(c, bb[bn - 1], &cb); g_indent = save;
      step_arm_end(c, arm);
    }
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, is_sw ? "if (%s) {\n" : "if (!(%s)) {\n", cb.p ? cb.p : "0"); free(cb.p);
    emit_indent(g_pre, g_indent + 3);
    buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s(_t%d));\n", tout, box_group, tcur);
    emit_indent(g_pre, g_indent + 3);
    buf_printf(g_pre, "_t%d = sp_%sArray_new();\n", tcur, group);
    emit_indent(g_pre, g_indent + 2); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent + 1);
    if (int_runs)
      buf_printf(g_pre, "sp_IntArray_push_o(_t%d, sp_unbox_oint(%s));\n", tcur, curr_value);
    else
      buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s);\n", tcur, curr_value);
    if (live_array) {
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "_t%d = _t%d;\n", previous, current);
    }
  }
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  emit_indent(g_pre, g_indent);
  if (is_ck)
    buf_printf(g_pre, "if (_t%d) { sp_PolyArray *_pr = sp_PolyArray_new(); SP_GC_ROOT(_pr); sp_PolyArray_push(_pr, _t%d); sp_PolyArray_push(_pr, sp_box_poly_array(_t%d)); sp_PolyArray_push(_t%d, sp_box_poly_array(_pr)); }\n", thas, tpk, tcur, tout);
  else
    buf_printf(g_pre, "if (sp_%sArray_length(_t%d) > 0) sp_PolyArray_push(_t%d, %s(_t%d));\n",
               group, tcur, tout, box_group, tcur);
  return tout;
}

/* array.{chunk_while|slice_when|chunk} { }.to_a -> a poly array of runs
   (or [key, run] pairs for chunk). Returns 1 if handled. */
int emit_chunk_family_poly_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!is_to_a_name(name)) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode) return 0;
  /* A receiver held by safe navigation is already materialized. */
  if (arg_ran_first(recv, 0)) return 0;
  int tout = emit_chunk_family_runs(c, recv, NULL);
  if (tout < 0) return 0;
  buf_printf(b, "_t%d", tout);
  return 1;
}

/* A first-class run Enumerator. Adjacent Array predicates walk the live
   source at consumption. Other sources use the materialized runs below.
   Direct .to_a chains have their own emitter at the terminal. */
int emit_chunk_family_enum_expr(Compiler *c, int id, Buf *b) {
  if (an_adjacent_predicate_mode(c, id)) {
    if (nt_safe_nav(c->nt, id) && g_cg.arm.sn_skip != id) return 0;
    int recv = nt_ref(c->nt, id, "receiver");
    int source = hold_operand_pre(c, recv, TY_POLY, 1, ++g_tmp, 1);
    int proc = hoist_block_proc(c, nt_ref(c->nt, id, "block"));
    buf_printf(b, "sp_adjacent_enumerator(_t%d, _t%d, \"%s\")", source, proc, nt_str(c->nt, id, "name"));
    return 1;
  }
  int materialized;
  int tout = emit_chunk_family_runs(c, id, &materialized);
  if (tout < 0) return 0;
  if (materialized) buf_printf(b, "_t%d", tout);
  else buf_printf(b, "sp_enum_as_gen(sp_Enumerator_new_from_items(_t%d))", tout);
  return 1;
}

/* int_array.product(int_array)[.to_a].inspect -> the Cartesian product
   rendered as a nested-array string. The product result has no first-class
   type, so only this inline inspect chain is supported. Returns 1 if handled. */
int emit_product_inspect_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || !sp_streq(name, "inspect")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  /* allow an intervening .to_a */
  if (nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is(nt, recv, SYM_TO_A))
    recv = nt_ref(nt, recv, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode) return 0;
  const char *m = nt_str(nt, recv, "name");
  if (!m) return 0;
  int is_product = sp_streq(m, "product");
  int is_slice = sp_streq(m, "slice_before") || sp_streq(m, "slice_after");
  if (!is_product && !is_slice) return 0;
  int pr = nt_ref(nt, recv, "receiver");
  int pac; const int *pav = nt_call_args(nt, recv, &pac);
  if (pr < 0 || pac != 1) return 0;
  if (repr_of(c, pr).elem != TY_INT) return 0;
  if (is_product) {
    /* the other operand is an int_array or an empty array literal */
    Repr ar = repr_of(c, pav[0]);
    int empty_lit = nt_kind(nt, pav[0]) == NK_ArrayNode &&
                    ({ int en = 0; nt_arr(nt, pav[0], "elements", &en); en == 0; });
    if (ar.elem != TY_INT && !empty_lit) return 0;
    buf_puts(b, "sp_IntArrayPtrArray_inspect(sp_IntArray_product(");
    emit_expr(c, pr, b); buf_puts(b, ", ");
    if (empty_lit) buf_puts(b, "sp_IntArray_new()"); else emit_expr(c, pav[0], b);
    buf_puts(b, "))");
    return 1;
  }
  /* slice_before / slice_after with an int delimiter */
  if (repr_as_ty(c, pav[0]) != TY_INT) return 0;
  buf_printf(b, "sp_IntArrayPtrArray_inspect(sp_IntArray_%s(", m);
  emit_expr(c, pr, b); buf_puts(b, ", "); emit_expr(c, pav[0], b); buf_puts(b, "))");
  return 1;
}

/* Validate a dynamic stride before converting it. block_call is the
   call id, or -1 for a sequence. Only a block compares a Complex
   stride up front or rejects a positional nil. by: nil defaults to 1. */
int emit_num_step_poly(Compiler *c, int node, TyKind want, int block_call, Buf *b) {
  if (node < 0) return 0;
  Repr repr = repr_of(c, node);
  if (repr.as_ty != TY_NIL && !(block_call >= 0 && (repr.as_ty == TY_COMPLEX || repr.as_ty == TY_VOID)) &&
      !(repr.as_ty == TY_POLY && repr.kind == RK_BOXED)) return 0;
  buf_puts(b, want == TY_FLOAT ? "sp_poly_to_f(" : want == TY_INT ? "sp_poly_arg_int_chk(" : "");
  int block = block_call >= 0;
  buf_puts(b, "sp_num_step_chk("); emit_boxed(c, node, b);
  buf_printf(b, ", %d, %d)", block, block && !nt_int(c->nt, block_call, "step_by", 0));
  if (want == TY_FLOAT || want == TY_INT) buf_puts(b, ")");
  return 1;
}

/* An Integer's step(limit[, step]) without a block, with a boxed limit: a
   nil one is the endless walk. A Float one, or a boxed step that holds a
   Float, is CRuby's Float walk (every value a Float, where
   sp_poly_arg_int_chk cut 2.5 to 2); an infinite limit with an Integer
   step stays an Integer walk, as CRuby's does. */
static int emit_step_boxed_limit(Compiler *c, int recv, const int *sv, int sc, Buf *b) {
  int t = ++g_tmp;
  buf_printf(b, "({ sp_int _er%d = ", t); emit_int_expr(c, recv, b);
  buf_printf(b, "; sp_RbVal _el%d = ", t); emit_boxed(c, sv[0], b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_el%d); sp_RbVal _es%d = ", t, t);
  if (sc >= 2) { if (!emit_num_step_poly(c, sv[1], TY_POLY, -1, b)) emit_boxed(c, sv[1], b); } else buf_puts(b, "sp_box_int(1)");
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_es%d);"
                " if (sp_poly_cmp_ck(_es%d, sp_box_int(0)) == 0) sp_raise_cls(\"ArgumentError\", \"step can't be 0\");"
                " _el%d.tag == SP_TAG_NIL ? sp_range_endless_step(sp_box_int(_er%d), _es%d)"
                " : (sp_poly_cmp_ck(sp_box_int(_er%d), _el%d), sp_Enumerator_new_from("
                "(_el%d.tag == SP_TAG_FLT && (isfinite(_el%d.v.f) || isnan(_el%d.v.f))) || _es%d.tag == SP_TAG_FLT"
                " ? sp_box_float_array(sp_FloatArray_from_step((sp_float)_er%d, sp_num_to_f(_el%d), sp_num_to_f(_es%d), 0))"
                " : sp_box_int_array(sp_IntArray_from_range_step(_er%d, _el%d.tag == SP_TAG_FLT"
                " ? (_el%d.v.f > 0 ? (sp_int)INTPTR_MAX : (sp_int)INTPTR_MIN) : sp_poly_arg_int_chk(_el%d), sp_poly_arg_int_chk(_es%d), 0)))); })",
             t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t, t);
  return 1;
}

/* The head of a boxed numeric walk, as one line: the current value _t<tc>
   advances by the step _t<ts> through the poly numeric tower (sp_poly_add
   keeps a Rational exact) while it stays within the limit _t<tl>. Only a
   nil limit is open. An excluded limit uses a strict comparison.
   A zero step raises and a negative one walks down. The optional
   materialization guard runs after the zero check. */
void emit_boxed_step_head(Buf *b, int tc, int tl, int ts, const char *excl, const char *guard, int numeric_block) {
  char open[48]; snprintf(open, sizeof open, "_t%d.tag == SP_TAG_NIL", tl);
  int td = ++g_tmp, tf = ++g_tmp, fb = ++g_tmp, fl = ++g_tmp, fs = ++g_tmp, fn = ++g_tmp, fi = ++g_tmp;
  if (numeric_block) buf_printf(b, "sp_bool _t%d = sp_numeric_step_up(_t%d);", td, ts);
  else {
    buf_printf(b, "if (sp_poly_cmp_ck(_t%d, sp_box_int(0)) == 0) sp_raise_cls(\"ArgumentError\", \"step can't be 0\");", ts);
    if (guard) buf_printf(b, " %s", guard);
    buf_printf(b, " sp_bool _t%d = sp_poly_cmp_ck(_t%d, sp_box_int(0)) > 0;", td, ts);
  }
  /* a Float among the begin, the limit and the step (known only at run
     time: a boxed step) makes it CRuby's Float walk: every value a Float,
     the i-th computed as begin + i * step and the count fixed first, as
     the typed Float loop does, rather than adding the step up. An open
     limit (no end) is the infinity on the step's side. An infinite Float
     limit alone leaves an Integer walk, as in CRuby. */
  buf_printf(b, " sp_bool _t%d = _t%d.tag == SP_TAG_FLT || (_t%d.tag == SP_TAG_FLT && !isinf(_t%d.v.f)) || _t%d.tag == SP_TAG_FLT",
             tf, tc, tl, tl, ts);
  /* Numeric#step with a block supplies an infinite Float limit when
     omitted. Only the small Integer fast path bypasses that conversion.
     Range#step and the blockless sequence keep their own open-end rules. */
  if (numeric_block)
    buf_printf(b, " || ((_t%d.tag == SP_TAG_NIL || _t%d.tag == SP_TAG_FLT) && (_t%d.tag != SP_TAG_INT || _t%d.tag != SP_TAG_INT))",
               tl, tl, tc, ts);
  const char *convert = numeric_block ? "sp_implicit_float" : "sp_num_to_f";
  buf_printf(b, ";"
                " sp_float _t%d = 0, _t%d = 0, _t%d = 0, _t%d = 0; sp_int _t%d = 0;"
                " if (_t%d) { _t%d = %s(_t%d); _t%d = (%s) ? (_t%d ? INFINITY : -INFINITY) : %s(_t%d); _t%d = %s(_t%d);"
                " _t%d = sp_float_step_size(_t%d, _t%d, _t%d, (%s) ? 1 : 0); _t%d = sp_box_float(_t%d); }",
             fb, fl, fs, fn, fi,
             tf, fb, convert, tc, fl, open, td, convert, tl, fs, convert, ts,
             fn, fb, fl, fs, excl, tc, fb);
  buf_printf(b, " for (; _t%d ? (sp_float)_t%d < _t%d : ((%s) || (_t%d ? ((%s) ? sp_poly_lt(_t%d, _t%d) : sp_poly_le(_t%d, _t%d))"
                " : ((%s) ? sp_poly_gt(_t%d, _t%d) : sp_poly_ge(_t%d, _t%d))));"
                " _t%d = _t%d ? sp_box_float(sp_float_step_at(_t%d, _t%d, _t%d, ++_t%d)) : sp_poly_add(_t%d, _t%d))",
             tf, fi, fn, open, td, excl, tc, tl, tc, tl, excl, tc, tl, tc, tl,
             tc, tf, fb, fl, fs, fi, tc, ts);
}

/* The boxed walk of an Integer Range by a Rational step (an_range_step_rat),
   as one line: the declarations and the `for (...)` head, the current value
   in the returned temp. `materialize`: the walk fills an Array, so an
   endless Range or a span past 2**30 steps raises, as the Integer step's
   array does, rather than pushing until memory runs out. */
int emit_range_rat_step_for(Compiler *c, int recv, int step, int materialize, Buf *b) {
  int tr = ++g_tmp, tc = ++g_tmp, tl = ++g_tmp, ts = ++g_tmp;
  /* (a Range that may keep a Float end walks to it as a Float walk: the
     begin a Float, the limit the end as written) */
  int fe = an_range_may_fend(c, recv);
  buf_printf(b, "sp_Range _t%d = ", tr); emit_expr(c, recv, b);
  if (fe) buf_puts(b, ";");
  else buf_printf(b, "; sp_range_int_only(_t%d, \"Range#step\");", tr);
  buf_printf(b, " sp_RbVal _t%d = ", ts);
  if (step >= 0) emit_boxed(c, step, b);
  else buf_puts(b, "sp_box_int(1)");
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);", ts);
  /* a beginless Range: the block form is CRuby's "#step iteration for
     beginless ranges is meaningless"; the array an ArithmeticSequence
     fills (to_a) starts from its nil begin, CRuby's TypeError. The step
     is an operand of the call, read before either */
  if (materialize)
    buf_printf(b, " sp_range_step_beg_chk(_t%d.nobeg, _t%d.fe || _t%d.tag == SP_TAG_FLT);", tr, tr, ts);
  else
    buf_printf(b, " if (_t%d.nobeg) sp_raise_cls(\"ArgumentError\","
                  " \"#step iteration for beginless ranges is meaningless\");", tr);
  /* a step of no known kind may hold no number at all */
  if (step >= 0 && repr_as_ty(c, step) == TY_POLY && !an_rat_value(c, step))
    buf_printf(b, " sp_range_step_num_chk(_t%d);", ts);
  /* Read the written endpoint. The Integer walk also sets noend for
     +Infinity, which is a real upper bound when stepping down. */
  buf_printf(b, " sp_RbVal _t%d = sp_range_end_box(_t%d);", tl, tr);
  buf_puts(b, " "); emit_root_rbvalf(b, tc, " ", "_t%d.tag == SP_TAG_FLT ? sp_box_float((sp_float)_t%d.first) : sp_box_int(_t%d.first)", tl, tr, tr);
  char excl[40], guard[320];
  snprintf(excl, sizeof excl, "sp_range_excl_end(_t%d)", tr);
  snprintf(guard, sizeof guard,
           "if (_t%d.tag == SP_TAG_NIL || sp_poly_cmp_ck(sp_poly_div(sp_poly_sub(_t%d, _t%d), _t%d), sp_box_int(1LL << 30)) >= 0)"
           " sp_raise_cls(\"RangeError\", \"range too large to materialize\");", tl, tl, tc, ts);
  emit_boxed_step_head(b, tc, tl, ts, excl, materialize ? guard : NULL, 0);
  return tc;
}

/* numeric.step(limit[, step]) without a block, materialized as an int or
   float array (so a following .to_a / .inspect works). Returns 1 if handled. */
int emit_step_array_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  if (nt_ref(nt, id, "block") >= 0) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!name || !sp_streq(name, "step")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  TyKind rt = repr_as_ty(c, recv);
  if (rt != TY_INT && rt != TY_FLOAT && rt != TY_RATIONAL && !(rt == TY_POLY && an_rat_value(c, recv))) return 0;
  int sc; const int *sv = nt_call_args(nt, id, &sc);
  /* no limit, or a nil one, is no end: an Enumerator, decided from the
     receiver and the limit as analyze_infer types it, not from the call's
     own type -- an arm of a boxed receiver's dispatch reads the receiver
     as an Integer or Float while the call itself is boxed, and built the
     eager Array, converting the nil limit */
  if ((ty_is_int_or_float(rt)) && (sc == 0 || nt_kind(nt, sv[0]) == NK_NilNode)) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _er%d = ", t); emit_boxed(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_er%d); sp_RbVal _es%d = ", t, t);
    if (sc >= 2) { if (!emit_num_step_poly(c, sv[1], TY_POLY, -1, b)) emit_boxed(c, sv[1], b); } else buf_puts(b, "sp_box_int(1)");
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_es%d); sp_range_endless_step(_er%d, _es%d); })", t, t, t);
    return 1;
  }
  if (sc < 1) return 0;
  /* Rational receiver: walk the exact sequence through the poly numeric tower
     and collect the boxed Rational/Integer values into a PolyArray (#2566). */
  /* A Bignum limit or step does not fit the sp_int loop below; walk the
     sequence boxed, exactly as a Rational receiver does (#3006). */
  int bn_bound = 0;
  for (int sk = 0; sk < sc; sk++) if (repr_of(c, sv[sk]).big) bn_bound = 1;
  /* (and a Rational --int-overflow=promote holds boxed, and an Integer's
     Rational limit or step) */
  if (rt == TY_RATIONAL || bn_bound || (rt == TY_POLY && an_rat_value(c, recv)) ||
      (rt == TY_INT && an_int_step_boxed(c, id, 0))) {
    int trr = ++g_tmp, tcc = ++g_tmp, tll = ++g_tmp, tss = ++g_tmp;
    buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", trr, "");
    buf_printf(b, " sp_RbVal _t%d = ", tcc);
    if (rt == TY_RATIONAL) { buf_puts(b, "sp_box_rational("); emit_expr(c, recv, b); buf_puts(b, ")"); }
    else emit_boxed(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);", tcc);
    buf_puts(b, " "); emit_root_boxed_node(c, sv[0], tll, "", b);
    buf_printf(b, " sp_RbVal _t%d = ", tss);
    if (sc >= 2) { if (!emit_num_step_poly(c, sv[1], TY_POLY, -1, b)) emit_boxed(c, sv[1], b); } else buf_puts(b, "sp_box_int(1)");
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);", tss);
    /* a span past 2**30 steps raises as the sp_int form below does, rather
       than pushing until memory runs out */
    char guard[320];
    /* (a boxed limit that holds nil has no end to stop at) */
    snprintf(guard, sizeof guard,
             "if (_t%d.tag == SP_TAG_NIL || (sp_poly_cmp_ck(_t%d, _t%d), sp_poly_cmp_ck(sp_poly_div(sp_poly_sub(_t%d, _t%d), _t%d), sp_box_int(1LL << 30)) >= 0))"
             " sp_raise_cls(\"RangeError\", \"range too large to materialize\");", tll, tcc, tll, tll, tcc, tss);
    buf_puts(b, " ");
    emit_boxed_step_head(b, tcc, tll, tss, "0", guard, 0);
    buf_printf(b, " sp_PolyArray_push(_t%d, _t%d);", trr, tcc);
    buf_printf(b, " _t%d; })", trr);
    return 1;
  }
  int is_float = (rt == TY_FLOAT) || repr_as_ty(c, sv[0]) == TY_FLOAT ||
                 (sc >= 2 && repr_as_ty(c, sv[1]) == TY_FLOAT);
  /* (a limit that is an object of the program's is compared, as CRuby's
     step compares it, not converted by its to_int: the boxed form) */
  if (rt == TY_INT && !is_float && (repr_of(c, sv[0]).kind == RK_BOXED || ty_is_object(repr_as_ty(c, sv[0]))))
    return emit_step_boxed_limit(c, recv, sv, sc, b);
  int tr = ++g_tmp, tl = ++g_tmp, ts = ++g_tmp, ti = ++g_tmp;
  if (!is_float) {
    buf_printf(b, "({ sp_int _t%d = ", tl);
    emit_int_expr(c, sv[0], b); buf_printf(b, "; sp_int _t%d = ", ts);
    if (sc >= 2) { if (!emit_num_step_poly(c, sv[1], TY_INT, -1, b)) emit_int_expr(c, sv[1], b); } else buf_puts(b, "1");
    /* a zero step never advances, so CRuby rejects it outright (#3648) */
    buf_printf(b, "; if (_t%d == 0) sp_raise_cls(\"ArgumentError\", \"step can't be 0\");", ts);
    /* built as Range#step builds its array: the limit is the last value,
       and a span past 2**30 elements is CRuby's lazy sequence, which
       raises rather than pushing until memory runs out */
    buf_puts(b, " sp_IntArray_from_range_step("); emit_expr(c, recv, b);
    buf_printf(b, ", _t%d, _t%d, 0); })", tl, ts);
    return 1;
  }
  int tb = ++g_tmp, tn = ++g_tmp;
  buf_printf(b, "({ sp_FloatArray *_t%d = sp_FloatArray_new(); SP_GC_ROOT(_t%d); sp_float _t%d = ", tr, tr, tb);
  /* the operands through the Float slot's conversion, as the block form
     takes them: a boxed limit or step (an Integer local under
     --int-overflow=promote) unboxes rather than landing in the slot as a
     box (#4779) */
  emit_float_expr(c, recv, b); buf_printf(b, "; sp_float _t%d = ", tl); emit_float_expr(c, sv[0], b);
  buf_printf(b, "; sp_float _t%d = ", ts);
  if (sc >= 2) { if (!emit_num_step_poly(c, sv[1], TY_FLOAT, -1, b)) emit_float_expr(c, sv[1], b); } else buf_puts(b, "SP_FLT(1.0)");
  buf_printf(b, "; if (_t%d == 0) sp_raise_cls(\"ArgumentError\", \"step can't be 0\");", ts);
  /* an infinite or huge count cannot be materialised (CRuby's blockless
     form is lazy): raise as sp_FloatArray_from_step does rather than push
     until memory runs out */
  buf_printf(b, " sp_float _t%d = sp_float_step_size(_t%d, _t%d, _t%d, 0);"
                " if (_t%d >= (sp_float)(1LL << 30)) sp_raise_cls(\"RangeError\", \"range too large to materialize\");"
                " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) sp_FloatArray_push(_t%d, sp_float_step_at(_t%d, _t%d, _t%d, _t%d)); _t%d; })",
             tn, tb, tl, ts, tn, ti, ti, tn, ti, tr, tb, tl, ts, ti, tr);
  return 1;
}

/* inject(:op) / reduce(:op) / inject(&:op) / inject(init, :op) as an
   expression: fold the array with a symbol-named arithmetic operator. The
   block-fold form (inject { |a, e| ... }) is not handled here. Returns 1 if
   handled. */
int emit_inject_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || (!is_reduce_alias(name))) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  /* empty array literal `[]` has TY_UNKNOWN; treat as TY_INT_ARRAY */
  if (rt == TY_UNKNOWN && nt_kind(nt, recv) == NK_ArrayNode) {
    int en = 0; nt_arr(nt, recv, "elements", &en);
    if (en == 0) { rt = TY_INT_ARRAY; rr.elem = TY_INT; }
  }
  /* `[[ints],...].inject(&:&|:||:-)`: fold the inner int arrays with a set op.
     Handled before the typed-array path since poly arrays have no array_kind. */
  if (rr.elem == TY_POLY && comp_is_nested_int_array_literal(c, recv)) {
    int sblk = nt_call_block_arg(nt, id);
    const char *sop = NULL;
    if (sblk >= 0) {
      int ex = nt_ref(nt, sblk, "expression");
      if (ex >= 0 && nt_kind(nt, ex) == NK_SymbolNode) sop = sym_static_value(c, ex);
    }
    if (sop && (is_bit_set_operator(sop))) {
      const char *sfn = sp_streq(sop, "&") ? "sp_IntArray_intersect"
                      : sp_streq(sop, "|") ? "sp_IntArray_union" : "sp_IntArray_difference";
      int ta = ++g_tmp, tn = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp;
      buf_printf(b, "({ sp_PolyArray *_t%d = ", ta); emit_expr(c, recv, b);
      buf_printf(b, "; sp_int _t%d = sp_PolyArray_length(_t%d); ", tn, ta);
      buf_printf(b, "sp_IntArray *_t%d = _t%d > 0 ? (sp_IntArray *)sp_PolyArray_get(_t%d, 0).v.p : sp_IntArray_new(); ", tacc, tn, ta);
      buf_printf(b, "for (sp_int _t%d = 1; _t%d < _t%d; _t%d++) _t%d = %s(_t%d, (sp_IntArray *)sp_PolyArray_get(_t%d, _t%d).v.p); ",
                 ti, ti, tn, ti, tacc, sfn, tacc, ta, ti);
      buf_printf(b, "_t%d; })", tacc);
      return 1;
    }
  }
  /* generic poly array with a :sym operator (or an initial value + :sym):
     fold via the tag-dispatching sp_poly_<op> over boxed elements. Covers
     Hash#values / #map results, whose elements are boxed. */
  if (rr.elem == TY_POLY) {
    int pblk = nt_call_block_arg(nt, id);
    const char *pop = NULL;
    if (pblk >= 0) {
      int ex = nt_ref(nt, pblk, "expression");
      if (ex >= 0 && nt_kind(nt, ex) == NK_SymbolNode) pop = sym_static_value(c, ex);
    }
    int pac; const int *pav = nt_call_args(nt, id, &pac);
    int init_node = -1;
    if (pblk < 0 && pac >= 1 && pav) {
      /* a symbol literal, or a local statically holding one (s = :+) */
      const char *psv = sym_static_value(c, pav[pac - 1]);
      if (psv) {
        pop = psv;
        if (pac == 2) init_node = pav[0];
      }
    }
    else if (pop && pac == 1 && pav) init_node = pav[0];
    const char *pfn = pop ? (sp_streq(pop, "+") ? "sp_poly_add"
                           : sp_streq(pop, "-") ? "sp_poly_sub"
                           : sp_streq(pop, "*") ? "sp_poly_mul"
                           : sp_streq(pop, "/") ? "sp_poly_div"
                           : sp_streq(pop, "&") ? "sp_poly_band"
                           : sp_streq(pop, "|") ? "sp_poly_bor"
                           : sp_streq(pop, "^") ? "sp_poly_bxor" : NULL) : NULL;
    if (pfn) {
      int ta = ++g_tmp, tn = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp;
      buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, ta, " ", b);
      buf_printf(b, "sp_int _t%d = sp_PolyArray_length(_t%d); sp_RbVal _t%d = ", tn, ta, tacc);
      int start;
      if (init_node >= 0) { emit_boxed(c, init_node, b); start = 0; }
      else { buf_printf(b, "_t%d > 0 ? sp_PolyArray_get(_t%d, 0) : sp_box_nil()", tn, ta); start = 1; }
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);"
                    " for (sp_int _t%d = %d; _t%d < _t%d; _t%d++)"
                    " _t%d = %s(_t%d, sp_PolyArray_get(_t%d, _t%d)); ",
                 tacc, ti, start, ti, tn, ti, tacc, pfn, tacc, ta, ti);
      /* the fold accumulates boxed; unbox to the call's inferred scalar type
         so `c = [].reduce(5, :+)` lands in an sp_int slot (#2365) */
      {
        Repr wr = repr_of(c, id);
        TyKind want = wr.as_ty;
        char accs[24]; snprintf(accs, sizeof accs, "_t%d", tacc);
        /* no initial value and an empty receiver: nil, as the oint's nil */
        if (init_node < 0 && want == TY_INT) {
          oint_kept_open(c, id, TY_INT, b); buf_printf(b, "sp_poly_as_int_or_nil(%s)", accs); oint_kept_close(c, id, b);
        }
        else if (init_node < 0 && want == TY_FLOAT) {
          oint_kept_open(c, id, TY_FLOAT, b); buf_printf(b, "sp_poly_as_float_or_nil(%s)", accs); oint_kept_close(c, id, b);
        }
        else if (wr.kind != RK_BOXED && want != TY_UNKNOWN && is_scalar_ret(want))
          emit_unbox_text(c, want, accs, b);
        else
          buf_puts(b, accs);
      }
      buf_puts(b, "; })");
      return 1;
    }
  }
  if (!ty_is_array(rt)) return 0;
  /* A poly array folds through the boxed sp_poly_binop_sym path below; the
     concretely-typed arms bail on it via their own et checks (#2880). */
  const char *k = rr.elem == TY_POLY ? "Poly" : array_kind(rt);
  if (!k) return 0;
  TyKind et = rr.elem;

  /* Find the operator symbol (from a &:op block or a trailing :op arg), its
     NODE, and any explicit initial value. The two spellings put the seed in
     different places: `reduce(seed, :op)` in front of the symbol argument,
     `reduce(seed, &:op)` as the only argument, the symbol being in the block.
     Only the first was read for a seed, so the &:op spelling folded from the
     first ELEMENT and dropped the seed entirely. */
  const char *op = NULL; int init = -1, sym_node = -1;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block >= 0 && nt_kind(nt, block) == NK_BlockArgumentNode) {
    int ex = nt_ref(nt, block, "expression");
    if (ex >= 0 && nt_kind(nt, ex) == NK_SymbolNode)
      { op = sym_static_value(c, ex); sym_node = ex; }
  }
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (sym_node >= 0 && argc == 1) init = argv[0];
  else if (block < 0 && !op && argc >= 1) {
    int last = argv[argc - 1];
    /* a symbol literal, or a local that statically holds one (s = :+) */
    const char *sv = sym_static_value(c, last);
    if (sv) {
      op = sv;
      sym_node = last;
      if (argc == 2) init = argv[0];
    }
  }
  /* A runtime symbol operator (`arr.reduce(sym)` where sym is not statically
     known, e.g. a `|sym|` block param): fold with sp_poly_binop_sym over boxed
     operands, accumulating a boxed poly. */
  /* A poly array's elements are already boxed, so even a STATICALLY known
     operator folds through sp_poly_binop_sym -- the static arms below only
     serve the concretely-typed element kinds. This is what lets an array of
     lambdas fold with reduce(:>>) (#2880). */
  /* --int-overflow=promote typed an Integer sum / product poly: the boxed
     fold carries a total past the word as the Bignum (sp_IntArray_fold_v) */
  if (g_promote_mode && op && et == TY_INT && k && sp_streq(k, "Int") &&
      (sp_streq(op, "+") || sp_streq(op, "*")) && repr_of(c, id).kind == RK_BOXED &&
      (init < 0 || repr_as_ty(c, init) == TY_INT)) {
    int mul = sp_streq(op, "*");
    if (init >= 0) {
      int tf = ++g_tmp;
      buf_puts(b, "({ "); emit_root_boxed_node(c, init, tf, " ", b);
      buf_puts(b, "sp_IntArray_fold_v("); emit_expr(c, recv, b);
      buf_printf(b, ", _t%d, %d); })", tf, mul);
    }
    else { buf_puts(b, "sp_IntArray_fold1_v("); emit_expr(c, recv, b); buf_printf(b, ", %d)", mul); }
    return 1;
  }
  /* ...or any other operand not known to be a Symbol: a String names the
     operator, and anything else raises CRuby's TypeError (sp_poly_inject_op) */
  int runtime_sym = !op && (sym_node >= 0 || (block < 0 && argc >= 1 &&
                                             repr_of(c, argv[argc - 1]).as_ty != TY_UNKNOWN));
  int poly_sym_fold = (k && sp_streq(k, "Poly") && block < 0 && argc >= 1 &&
                       repr_as_ty(c, argv[argc - 1]) == TY_SYMBOL);
  /* A seed of a class other than the elements' folds boxed as well. Ruby's
     accumulator IS the seed object and every step is the seed's own operator,
     so `[1, 2, 3].reduce(0.5, :+)` accumulates Float (6.5) where the typed arm
     below truncated 0.5 into its sp_int accumulator and answered 6.0 -- and a
     Rational, Bignum or String seed has no sp_int spelling at all, so the
     generated C did not compile. Either spelling of the operator gets here:
     the symbol node is the one found above, not always a trailing argument. */
  int seed_boxed_fold = (op && init >= 0 && sym_node >= 0 &&
                         (repr_as_ty(c, sym_node) == TY_SYMBOL ||
                          repr_of(c, sym_node).kind == RK_BOXED) &&
                         !fold_seed_typed(fold_seed_ntype(c, init), et));
  if (runtime_sym || poly_sym_fold || seed_boxed_fold) {
    int symarg = (sym_node >= 0) ? sym_node : argv[argc - 1];
    int rinit = (init >= 0) ? init : ((block < 0 && argc == 2) ? argv[0] : -1);
    int ta = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp, tn = ++g_tmp, tsy = ++g_tmp;
    const char *boxfn = et == TY_INT ? "sp_box_int" : et == TY_FLOAT ? "sp_box_float"
                      : et == TY_STRING ? "sp_box_str_new" : NULL;
    buf_printf(b, "({ sp_%sArray *_t%d = ", k, ta); emit_expr(c, recv, b);
    /* The receiver temp has to be a GC root for the whole fold: the boxed seed
       allocates before the loop and every sp_poly_binop_sym allocates inside
       it, so a receiver built by this same statement was collected out from
       under the walk. The poly-array arm above roots its own for this reason;
       this one never did, which the seeded fold now makes reachable from
       `arr.reduce(Rational(1, 2), :+)`. */
    /* The seed precedes the operator. Its to_str can allocate and mutate
       the receiver before the first element is read. */
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", ta, tacc);
    if (rinit >= 0) emit_boxed(c, rinit, b);
    else buf_puts(b, "sp_box_nil()");
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_sym _t%d = ", tacc, tsy);
    if (repr_as_ty(c, symarg) == TY_SYMBOL) emit_expr(c, symarg, b);
    else { buf_puts(b, "sp_poly_inject_op("); emit_boxed(c, symarg, b); buf_puts(b, ")"); }
    buf_printf(b, "; sp_int _t%d = sp_%sArray_length(_t%d); ", tn, k, ta);
    if (rinit < 0) {
      buf_printf(b, "if (_t%d > 0) _t%d = ", tn, tacc);
      char rd[96]; typed_elem_getf(rd, sizeof rd, rt, k, "_t%d, 0", ta);
      if (boxfn) buf_printf(b, "%s(%s)", boxfn, rd); else buf_puts(b, rd);
      buf_puts(b, "; ");
    }
    buf_printf(b, "for (sp_int _t%d = %d; _t%d < _t%d; _t%d++) _t%d = sp_poly_binop_sym(_t%d, _t%d, ",
               ti, rinit < 0, ti, tn, ti, tacc, tacc, tsy);
    { char rd[96]; typed_elem_getf(rd, sizeof rd, rt, k, "_t%d, _t%d", ta, ti);
      if (boxfn) buf_printf(b, "%s(%s)", boxfn, rd); else buf_puts(b, rd); }
    buf_printf(b, "); _t%d; })", tacc);
    return 1;
  }
  if (!op) return 0;

  const char *ifn = (et == TY_INT) ? int_arith_fn(op) : NULL;
  /* bitwise ops on integers: &, |, ^, <<, >> -- use operator directly */
  int int_bitop = (et == TY_INT) && !ifn &&
                  is_int_bit_op(op);
  int float_op = (et == TY_FLOAT) && is_basic_arith(op);
  int str_op = (et == TY_STRING) && sp_streq(op, "+");
  if (!ifn && !int_bitop && !float_op && !str_op) return 0;

  int ta = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp, tn = ++g_tmp;
  buf_printf(b, "({ sp_%sArray *_t%d = ", k, ta); emit_expr(c, recv, b);
  /* The String arm is the one of the three that allocates between turns:
     every sp_str_concat below builds a fresh String, and the loop takes the
     next element out of this temp after it. An array a method call returned
     has no other holder, so a collection landing in the concat freed it
     mid-walk. Nothing the Integer and Float arms' walk continues past
     allocates, so they keep the bare hoist. The accumulator needs no root of
     its own: sp_str_concat roots its arguments on entry, and nothing runs
     between one turn's answer and the next turn's call. */
  if (str_op) buf_printf(b, "; SP_GC_ROOT(_t%d)", ta);
  buf_printf(b, "; sp_int _t%d = sp_%sArray_length(_t%d); ", tn, k, ta);
  emit_ctype(c, et, b); buf_printf(b, " _t%d = ", tacc);
  int start;
  if (init >= 0) { emit_expr(c, init, b); start = 0; }
  else {
    /* CRuby: a seedless fold over an empty collection is nil */
    const char *mt = (et == TY_INT) ? "0"
                   : (et == TY_FLOAT) ? "SP_FLT(0.0)"
                   : (et == TY_STRING) ? "NULL" : default_value_from_compiler(c, et);
    { char first[96]; typed_elem_getf(first, sizeof first, rt, k, "_t%d, 0", ta); buf_printf(b, "_t%d > 0 ? %s : %s", tn, first, mt); }
    start = 1;
  }
  buf_printf(b, "; for (sp_int _t%d = %d; _t%d < _t%d; _t%d++) _t%d = ", ti, start, ti, tn, ti, tacc);
  if (ifn) {
    if (is_add_sub_mul(op) &&
        (init < 0 || int_value_plain(c, init)))
      buf_printf(b, "(SP_MAY_NIL(_t%d) ? %s(_t%d, sp_%sArray_get(_t%d, _t%d)) : %s_nn(_t%d, sp_%sArray_get(_t%d, _t%d)))",
                 ta, ifn, tacc, k, ta, ti, ifn, tacc, k, ta, ti);
    else buf_printf(b, "%s(_t%d, sp_%sArray_get(_t%d, _t%d))", ifn, tacc, k, ta, ti);
  }
  /* String#+'s nil checks, inline: a nil accumulator raises NoMethodError
     and a nil element TypeError, as CRuby's do, where sp_str_concat reads a
     nil as "" */
  else if (str_op) {
    int te = ++g_tmp;
    char rd[96]; typed_elem_getf(rd, sizeof rd, rt, k, "_t%d, _t%d", ta, ti);
    buf_printf(b, "({ const char *_t%d = %s; if (!_t%d) sp_nil_recv(\"+\");"
                  " if (!_t%d) sp_raise_cls(\"TypeError\", \"no implicit conversion of nil into String\");"
                  " sp_str_concat(_t%d, _t%d); })", te, rd, tacc, te, tacc, te);
  }
  else /* int_bitop or float direct-op */
    buf_printf(b, "_t%d %s sp_%sArray_get(_t%d, _t%d)", tacc, op, k, ta, ti);
  buf_puts(b, "; ");
  emit_seedless_fold_answer(c, id, start == 1 && oint_kind(et) ? et : TY_UNKNOWN, tn, tacc, b);
  buf_puts(b, "; })");
  return 1;
}

/* The answer of a seedless fold whose accumulator `tacc` (plain, of kind
   `et` when it is an Integer or Float) was seeded from the first element:
   an empty receiver (`tn` elements) answers nil, which an oint consumer
   takes beside the value and a plain one raises on. Any other kind, or a
   seeded fold (`et` TY_UNKNOWN), answers the accumulator. */
static void emit_seedless_fold_answer(Compiler *c, int id, TyKind et, int tn, int tacc, Buf *b) {
  if (!oint_kind(et)) { buf_printf(b, "_t%d", tacc); return; }
  if (repr_opt_producer(c, id))
    buf_printf(b, "(_t%d > 0 ? %s(_t%d) : %s)", tn, oint_of(et), tacc, oint_nil(et));
  else
    buf_printf(b, "(_t%d > 0 ? _t%d : %s(%s))", tn, tacc, oint_arg(et), oint_nil(et));
}

/* reduce/inject with a block { |acc, elem| body } as an expression.
   Handles typed (non-poly) arrays where both params are scalar. */
int emit_reduce_block_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || (!is_reduce_alias(name))) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  /* a literally-empty receiver never runs the block: the whole call IS the
     init argument, or nil without one -- rendered in the call's own type
     (an sp_oint / sp_ofloat for a number-typed slot, boxed nil for poly) */
  if (nt_kind(nt, recv) == NK_ArrayNode) {
    int ren = 0; nt_arr(nt, recv, "elements", &ren);
    if (ren == 0) {
      int rac; const int *rav = nt_call_args(nt, id, &rac);
      Repr selftyr = repr_of(c, id);
      TyKind selfty = selftyr.as_ty;
      int has_init = rac >= 1 && rav &&
                     (nt_kind(nt, rav[0]) != NK_SymbolNode || nt_ref(nt, id, "block") >= 0);
      if (has_init) {
        /* an empty {} / [] seed defaults to StrPolyHash / a poly array, but the
           reduce RESULT may have inferred a different concrete variant (e.g.
           PolyPolyHash). On an empty receiver the seed IS the result, so emit
           it in the result's variant or it is read back through the wrong
           struct (#3100 follow-up). */
        NodeKind ik = nt_kind(nt, rav[0]);
        int seed_empty = 0;
        if (ik == NK_HashNode || ik == NK_ArrayNode) {
          int en = 0; nt_arr(nt, rav[0], "elements", &en);
          seed_empty = (en == 0);
        }
        if (seed_empty && ty_is_hash(selfty) && ty_hash_cname(selfty))
          buf_printf(b, "sp_%sHash_new()", ty_hash_cname(selfty));
        else if (seed_empty && selfty == TY_POLY_ARRAY)
          buf_puts(b, "sp_PolyArray_new()");
        else if (seed_empty && ty_is_array(selfty) && array_kind(selfty))
          buf_printf(b, "sp_%sArray_new()", array_kind(selfty));
        else if (selftyr.kind == RK_BOXED) emit_boxed(c, rav[0], b);
        else emit_expr(c, rav[0], b);
      }
      else if (oint_kind(selfty)) { oint_kept_open(c, id, selfty, b); buf_puts(b, oint_nil(selfty)); oint_kept_close(c, id, b); }
      else buf_puts(b, "sp_box_nil()");
      return 1;
    }
  }
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  /* A handle-typed String memo uses the Array fold's handle accumulator.
     Range elements come from a counter; the memo never needs an Array. */
  int range = rt == TY_RANGE && native_handle_wanted(c, id);
  /* an Array of one class (narrow_object_arrays) binds each element as its
     sp_X *, read from the pointer array as a walk's is */
  int objs = ty_is_ptr_array(rt) && ty_is_object(rr.elem);
  if (!ty_is_array(rt) && !range && !objs) return 0;
  /* `[[ints],...].inject { |a, b| a & b }`: the inner int arrays are boxed in a
     poly array; fold them as int arrays (unboxing each element). The poly array
     itself has no array_kind, so detect this before the typed-array bail. */
  int nested = (rr.elem == TY_POLY && comp_is_nested_int_array_literal(c, recv));
  const char *k = range ? "Int" : (rr.elem == TY_POLY && !nested) ? "Poly" : array_iter_kind(rt);
  if (!k && !nested) return 0;
  if (nested) k = "Poly";  /* length via sp_PolyArray_length; elements unboxed below */
  TyKind et = range ? TY_INT : nested ? TY_INT_ARRAY : rr.elem;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  NodeKind bk = nt_kind(nt, block);
  if (bk != NK_BlockNode) return 0;
  const char *p0_orig = block_param_name(c, block, 0);
  const char *p1_orig = block_param_name(c, block, 1);
  /* |acc, (a, b)|: the element (an array, e.g. a hash's [k, v] pair)
     destructures across the second param's leaves */
  int p1_multi = !p1_orig && rr.elem == TY_POLY && block_param_is_multi(c, block, 1);
  /* A block of fewer parameters (`{ 5 }`, `|s|`, `|*|`, `|s, *|`) takes
     what it names of the (accumulator, element) pair and drops the rest,
     as a proc does. A named rest or an optional parameter would collect
     or default the missing ones, which this binding does not do. */
  int short_ok = !block_rest_name(c, block) && !block_opt_name(c, block, 0);
  if ((!p0_orig && !short_ok) || (!p1_orig && !p1_multi && !short_ok)) return 0;
  if (!p0_orig && p1_orig) return 0;
  const char *p0 = p0_orig ? rename_local(p0_orig) : NULL;
  const char *p1 = p1_orig ? rename_local(p1_orig) : NULL;
  int bbody = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = bbody >= 0 ? nt_arr(nt, bbody, "body", &bn) : NULL;
  if (bn == 0) return 0;
  int args = nt_ref(nt, id, "arguments");
  int argc = 0; const int *argv = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
  int init = (argc > 0 && argv) ? argv[0] : -1;
  if (range && init < 0) return 0;

  FoldSeed seed = fold_seed(c, id, block, init, bb[bn - 1], et, 0);
  int init_empty_arr = seed.empty_array, init_empty_hash = seed.empty_hash, bacc = seed.boxed_string;
  TyKind acc_ty = seed.acc;
  if (init >= 0 && ty_is_array(acc_ty) && acc_ty != TY_POLY_ARRAY)
    acc_ty = fold_probe(c, block, acc_ty, et, 0, bb, bn);
  int acc_h = (acc_ty == TY_STRING);
  int ta = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp;
  buf_puts(b, "({ ");
  emit_ctype(c, rt, b); buf_printf(b, " _t%d = ", ta); emit_expr(c, recv, b); buf_puts(b, "; ");
  /* The loop below re-reads this temp's length as its bound on every turn and
     takes the element out of it on every turn, with the block running in
     between. The array a method call returned has no other holder at all, and
     one held in a named local loses that holder the moment the block rebinds
     the local -- the walk still belongs to the array the fold started on. So
     the hoist is rooted itself, whatever the receiver expression was. No
     needs_root test here, unlike the accumulator below: this emitter has
     already returned 0 unless rt is an array kind, and every array kind needs
     a root and none of them is a value-type object, so the root and its
     separator are always wanted. The Range arm holds only scalar bounds. */
  if (!range) { emit_gc_root_tmp(c, rt, ta, b); buf_puts(b, " "); }
  if (g_promote_mode && ty_is_numeric(acc_ty) && acc_ty != TY_BIGINT)
    acc_ty = fold_probe(c, block, acc_ty, et, 0, bb, bn);
  emit_repr_ctype(c, repr_rendered(c, acc_ty, acc_h), b); buf_printf(b, " _t%d = ", tacc);
  int start;
  if (init_empty_arr) {
    /* the empty [] would emit as an IntArray without the poly context; the
       heap accumulator is rooted below, since block-body pushes may collect.
       A slot that widened to poly (the block hands the accumulator to a
       callable, whose result is boxed) takes the boxed form (#3657). */
    if (acc_ty == TY_POLY) buf_puts(b, "sp_box_poly_array(sp_PolyArray_new()); ");
    else if (ty_is_num_array(acc_ty)) buf_printf(b, "sp_%sArray_new(); ", array_kind(acc_ty));
    else buf_puts(b, "sp_PolyArray_new(); ");
    start = 0;
  }
  else if (init_empty_hash) {
    /* the empty {} would emit as its default variant; force the general
       boxed-key/value hash so any key type fits (#2958) */
    if (acc_ty == TY_POLY)
      buf_puts(b, "sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH); ");
    else buf_puts(b, "sp_PolyPolyHash_new(); ");
    start = 0;
  }
  else if (init >= 0) {
    /* a boxed accumulator wants a boxed seed */
    if (acc_h) emit_strbuf_handle_of(c, init, b);
    else if (bacc) {
      /* The box keeps the memo's handle, so appends reuse its capacity. */
      Buf seed = {0};
      emit_strbuf_handle_of(c, init, &seed);
      emit_boxed_repr(c, repr_rendered(c, TY_STRING, 1), seed.p, b);
      free(seed.p);
    }
    else if (acc_ty == TY_POLY && repr_of(c, init).kind != RK_BOXED) emit_boxed(c, init, b);
    /* a seed of a narrower array kind than the widened accumulator converts */
    else if (acc_ty == TY_POLY_ARRAY && repr_of(c, init).elem != TY_POLY) {
      buf_puts(b, "sp_poly_to_poly_array("); emit_boxed(c, init, b); buf_puts(b, ")");
    }
    /* an Integer seed of an accumulator a Bignum write widened (even one
       that never runs) starts as that Bignum */
    else if (acc_ty == TY_BIGINT && repr_as_ty(c, init) != TY_BIGINT)
      emit_coerce(c, init, acc_ty, CO_CONVERT, "the reduce seed", b);
    else emit_expr(c, init, b);
    buf_puts(b, "; "); start = 0;
  }
  else if (nested) { buf_printf(b, "sp_PolyArray_length(_t%d) > 0 ? (sp_IntArray *)sp_PolyArray_get(_t%d, 0).v.p : sp_IntArray_new(); ", ta, ta); start = 1; }
  else if (acc_ty == TY_POLY && et != TY_POLY) {
    /* a boxed accumulator over a typed element array: box the first element,
       or the two ternary arms disagree about their C type */
    char first[96]; typed_elem_getf(first, sizeof first, rt, k, "_t%d, 0", ta);
    buf_printf(b, "sp_%sArray_length(_t%d) > 0 ? ", k, ta);
    emit_boxed_text(c, et, first, b);
    buf_puts(b, " : sp_box_nil(); ");
    start = 1;
  }
  else { buf_printf(b, "sp_%sArray_length(_t%d) > 0 ? sp_%sArray_get%s(_t%d, 0) : %s; ", k, ta, k,
                    acc_h ? typed_elem_store_sfx(rt) : "", ta,
                    acc_ty == TY_INT ? "0" : acc_ty == TY_FLOAT ? "SP_FLT(0.0)"
                    : acc_ty == TY_STRING ? "NULL"
                    : acc_ty == TY_POLY ? "sp_box_nil()"
                    : (ty_is_array(acc_ty) || ty_is_object(acc_ty)) ? "NULL" : "0"); start = 1; }
  /* The loop reassigns this slot from a freshly allocated value on every turn,
     and the next turn's block reads it back, so it is a root for the whole
     walk -- as the empty-[] and empty-{} seeds above already were. The root
     records the slot's address, so one push covers every reassignment. The
     test is here rather than left to emit_gc_root_tmp because the separator
     goes with the root: a scalar accumulator gets neither, and neither does a
     value-type object, which lives in the temp itself. */
  if (needs_root(acc_ty) && !comp_ty_value_obj(c, acc_ty)) {
    emit_gc_root_tmp_h(c, acc_ty, acc_h, tacc, b); buf_puts(b, " ");
  }
  ArmBinding binding = fold_binding(c, block, acc_ty, et, 0);
  LocalVar *rlv0 = binding.slot[0], *rlv1 = binding.slot[1];
  int fold_view = view_push_binding(c, block, &binding, bb, bn);
  /* The element a step binds is a shadow of its own, not the function's
     rooted local, and the block may take it out of the array (`a.clear`)
     and then allocate, or a poll at the step's head (emit_step_polls) run
     a trap that does: each element passes through one temp rooted for the
     whole fold, so a step pays a store, not a root of its own. */
  TyKind eroot = TY_UNKNOWN;
  int eroot_h = 0;
  if (p1_multi) eroot = TY_POLY;
  else if (!p1 || range || (rlv1 && oint_kind(et) && slot_is_oint(rlv1))) { }
  else { eroot = et; eroot_h = !nested && et == TY_STRING; }
  int tel = -1;
  if (eroot != TY_UNKNOWN && ty_gc_rootable(c, eroot)) {
    tel = ++g_tmp;
    emit_repr_ctype(c, repr_rendered(c, eroot, eroot_h), b);
    buf_printf(b, " _t%d = %s; ", tel, eroot == TY_POLY ? "sp_box_nil()" : "NULL");
    emit_gc_root_tmp_h(c, eroot, eroot_h, tel, b); buf_puts(b, " ");
  }
  char elh[24] = "";
  if (tel >= 0) snprintf(elh, sizeof elh, "_t%d = ", tel);
  if (range) {
    int ts = ++g_tmp, te = ++g_tmp;
    buf_printf(b, "sp_int _t%d = sp_range_step(_t%d); ", ts, ta);
    buf_printf(b, "if (_t%d.nobeg && _t%d > 0) sp_range_nil_begin_raise(); ", ta, ts);
    buf_printf(b, "sp_int _t%d = sp_range_walk_lim(_t%d, _t%d); ", te, ta, ts);
    buf_printf(b, "if (!sp_range_none(_t%d, _t%d)) for (sp_int _t%d = _t%d.first; _t%d > 0 ? _t%d <= _t%d : _t%d >= _t%d; _t%d += _t%d) { ",
               ta, ts, ti, ta, ts, ti, te, ti, te, ti, ts);
  }
  else buf_printf(b, "for (sp_int _t%d = %d; _t%d < sp_%sArray_length(_t%d); _t%d++) { ",
                  ti, start, ti, k, ta, ti);
  buf_puts(b, "{ ");
  /* a parameter whose slot holds its nil (a desugared block splat's
     `__bsN`) shadows in that form */
  if (p0 && rlv0 && oint_kind(acc_ty) && slot_is_oint(rlv0))
    buf_printf(b, "%s lv_%s = %s(_t%d); ", oint_ctype(acc_ty), p0, oint_of(acc_ty), tacc);
  else if (p0) { emit_repr_ctype(c, repr_rendered(c, acc_ty, acc_h), b); buf_printf(b, " lv_%s = _t%d; ", p0, tacc); }
  if (p1_multi) {
    int te2 = ++g_tmp;
    buf_printf(b, "sp_RbVal _t%d = (%ssp_PolyArray_get(_t%d, _t%d)); ", te2, elh, ta, ti);
    int lc2 = block_param_multi_count(c, block, 1);
    for (int li = 0; li < lc2; li++) {
      const char *ln = block_param_multi_leaf(c, block, 1, li);
      if (!ln) continue;
      buf_printf(b, "sp_RbVal lv_%s = sp_poly_massign_get(_t%d, %d); (void)lv_%s; ",
                 rename_local(ln), te2, li, rename_local(ln));
    }
  }
  else if (!p1) { }
  else if (range) buf_printf(b, "sp_int lv_%s = _t%d; ", p1, ti);
  else if (nested) { emit_ctype(c, et, b); buf_printf(b, " lv_%s = (%s(sp_IntArray *)sp_PolyArray_get(_t%d, _t%d).v.p); ", p1, elh, ta, ti); }
  else if (rlv1 && oint_kind(et) && slot_is_oint(rlv1))
    buf_printf(b, "%s lv_%s = sp_%sArray_oget(_t%d, _t%d); ", oint_ctype(et), p1, k, ta, ti);
  else { emit_storage_ctype(c, et, b); buf_printf(b, " lv_%s = (%ssp_%sArray_get%s(_t%d, _t%d)); ", p1, elh, k, typed_elem_store_sfx(rt), ta, ti); }
  /* `next v` inside a fold block sets the accumulator and moves on, so point
     the next-value channel at the accumulator temp for this body (#3356). The
     for above is a real C loop, so the depth must say so or a `next` at the
     top level of a proc body would take the proc-return path instead. */
  char nx_acc[24]; snprintf(nx_acc, sizeof nx_acc, "_t%d", tacc);
  CgLoopState sv_loop = cg_loop_enter();
  g_cg.loop.next_var = nx_acc; g_cg.loop.res_poly = (acc_ty == TY_POLY);
  g_cg.loop.next_ty = acc_ty; g_cg.loop.next_handle = acc_h;
  /* block locals are fresh for every step, and a redo re-runs the step
     after the parameters' setup; a long pass polls first (emit_step_polls) */
  emit_step_polls(c, nt_ref(nt, block, "body"), b, 0);
  emit_block_locals_reset(c, block, b, 0);
  int rd_lbl = emit_iter_step_stmts(c, nt_ref(nt, block, "body"), b, 0, " ");
  /* The tail's own prelude (a proc call publishing its args to the boxed
     side-channel, a rooted temp) must land INSIDE the loop, before this
     iteration's accumulator assignment: with the enclosing statement's g_pre
     it would run once, ahead of the whole fold, and every iteration would
     reuse the first publication (#2684). Statements are legal here -- we are
     inside the loop body of a statement expression. */
  {
    Buf tail; memset(&tail, 0, sizeof tail);
    Buf *saved_pre = g_pre;
    g_pre = b;
    Repr rbr = repr_of(c, bb[bn - 1]);
    TyKind rbt = rbr.as_ty;
    int rb_boxed = rbr.kind == RK_BOXED;
    if (acc_h) emit_strbuf_handle_of(c, bb[bn - 1], &tail);
    else if (rb_boxed && acc_ty == TY_INT) { buf_puts(&tail, "sp_poly_opnd_i("); emit_expr(c, bb[bn - 1], &tail); buf_puts(&tail, ")"); }
    else if (rb_boxed && acc_ty == TY_FLOAT) { buf_puts(&tail, "sp_poly_opnd_f("); emit_expr(c, bb[bn - 1], &tail); buf_puts(&tail, ")"); }
    else if (rb_boxed && acc_ty == TY_SYMBOL) { buf_puts(&tail, "(sp_sym)("); emit_expr(c, bb[bn - 1], &tail); buf_puts(&tail, ").v.i"); }
    /* `acc + elem` on an array accumulator answers a BOXED array (the concat
       runs through the poly adder), which cannot be assigned to the array
       pointer the accumulator slot holds (#3609) */
    else if (rb_boxed && acc_ty == TY_POLY_ARRAY) {
      buf_puts(&tail, "sp_poly_to_poly_array("); emit_expr(c, bb[bn - 1], &tail); buf_puts(&tail, ")");
    }
    else if (acc_ty == TY_POLY && !rb_boxed && ty_is_string(rbt))
      emit_boxed(c, bb[bn - 1], &tail);
    /* an Integer or Float value that can be nil boxes its nil as nil */
    else if (acc_ty == TY_POLY && !rb_boxed && oint_kind(rbt) && repr_opt_producer(c, bb[bn - 1]))
      emit_boxed(c, bb[bn - 1], &tail);
    /* The mirror: a concretely typed block value going back into a boxed
       accumulator has to be boxed. Without this a fold with no init over
       Hashes assigned a hash pointer into the sp_RbVal seed slot. */
    else if (acc_ty == TY_POLY && !rb_boxed && !ty_is_unknown_or_void(rbt)) {
      Buf raw; memset(&raw, 0, sizeof raw); emit_expr(c, bb[bn - 1], &raw);
      emit_boxed_text(c, rbt, raw.p ? raw.p : "0", &tail);
      free(raw.p);
    }
    /* a value typed nil (a method answering nil) into a pointer slot is
       its NULL, after the value has run */
    else if (rbt == TY_NIL && acc_ty != TY_POLY && !fold_seed_slot_has_no_nil(acc_ty) &&
             !comp_ty_value_obj(c, acc_ty)) {
      buf_puts(&tail, "((void)("); emit_expr(c, bb[bn - 1], &tail); buf_puts(&tail, "), NULL)");
    }
    else emit_expr(c, bb[bn - 1], &tail);
    g_pre = saved_pre;
    buf_printf(b, "_t%d = %s; } } ", tacc, tail.p ? tail.p : "0");
    free(tail.p);
  }
  if (rd_lbl) g_cg.fn.redo_depth--;
  cg_loop_leave(sv_loop);
  /* the expression must carry the INFERRED type: a poly-typed reduce
     (e.g. a dyn-send body) boxes its scalar accumulator */
  int seedless_num = start == 1 && oint_kind(acc_ty);   /* an empty receiver answers nil */
  if (bacc) {
    if (native_handle_wanted(c, id)) buf_printf(b, "sp_poly_as_strbuf(_t%d); })", tacc);
    else if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "_t%d; })", tacc);
    else buf_printf(b, "sp_poly_unbox_s(_t%d); })", tacc);
  }
  else if (acc_h && !native_handle_wanted(c, id) && repr_as_ty(c, id) == TY_STRING)
    buf_printf(b, "sp_strbuf_read(_t%d); })", tacc);
  else if (repr_of(c, id).kind == RK_BOXED && acc_ty != TY_POLY) {
    char accn[24]; snprintf(accn, sizeof accn, "_t%d", tacc);
    Buf bx; memset(&bx, 0, sizeof bx);
    emit_boxed_repr(c, repr_rendered(c, acc_ty, acc_h), accn, &bx);
    if (seedless_num)
      buf_printf(b, "(sp_%sArray_length(_t%d) > 0 ? %s : sp_box_nil()); })", k, ta, bx.p ? bx.p : accn);
    else buf_printf(b, "%s; })", bx.p ? bx.p : accn);
    free(bx.p);
  }
  else if (seedless_num) {
    if (repr_opt_producer(c, id))
      buf_printf(b, "(sp_%sArray_length(_t%d) > 0 ? %s(_t%d) : %s); })", k, ta, oint_of(acc_ty), tacc, oint_nil(acc_ty));
    else
      buf_printf(b, "(sp_%sArray_length(_t%d) > 0 ? _t%d : %s(%s)); })", k, ta, tacc, oint_arg(acc_ty), oint_nil(acc_ty));
  }
  /* a seeded Integer or Float fold never answers nil: lifted where the
     call's slot holds its nil (a block value that is a Proc call's) */
  else if (oint_kind(acc_ty) && repr_opt_producer(c, id)) buf_printf(b, "%s(_t%d); })", oint_of(acc_ty), tacc);
  /* ...and a boxed accumulator (a seedless fold whose block answers another kind) into the call's own slot */
  /* (into a slot that holds its nil, an Integer or Float that may be nil: its oint, a nil kept) */
  else if (acc_ty == TY_POLY && repr_of(c, id).kind == RK_OPT && oint_kind(repr_as_ty(c, id)))
    buf_printf(b, "%s(_t%d); })", oint_unbox(repr_as_ty(c, id)), tacc);
  else if (acc_ty == TY_POLY && repr_of(c, id).kind != RK_BOXED && repr_as_ty(c, id) != TY_UNKNOWN) {
    char accn[24]; snprintf(accn, sizeof accn, "_t%d", tacc);
    emit_unbox_text(c, repr_as_ty(c, id), accn, b);
    buf_puts(b, "; })");
  }
  else buf_printf(b, "_t%d; })", tacc);
  /* A program method beside the builtin can emit this block again with
     boxed parameters (#10931). Restore the body's types with the slots. */
  if (fold_view >= 0) view_pop(c, fold_view);
  return 1;
}

/* arr.each.with_index(off).<terminal> { ... } : `each.with_index` is a blockless
   enumerator yielding [element, index] pairs, and the chained terminal folds or
   consumes them. The block binds the pair either as two params |v, i| (auto-split),
   a destructured |(v, i)|, or a single |pair| (a 2-element array). inject also
   takes the accumulator as its first param: |acc, (v, i)| / |acc, pair|.
   (matz/spinel#1481 inject/reduce; #1483 map/to_a/select/count/any?/...)

   Returns 0 unless the exact each.with_index chain shape matches, so no other
   call path is affected. */

/* Recognise the chain; fill *out_arr (the source array node) and *out_off (the
   with_index offset arg node, or -1). Returns 1 on match. */

/* A fold that reads a block body as "leading statements, then the tail as the
   answer" drops a `next <value>`: the next leaves the block WITH that value and
   never reaches the tail. Read that way it became a bare `continue` and the
   fold tested the tail instead, so `count { next true if i == 1; false }`
   answered 0 where CRuby answers 1, and find / find_index / take_while lost
   their element the same way (#4324; #4301 is this bug in the any? / all?
   folds).

   When the body carries such a next, emit the whole body here and hand back
   the C truthiness test for its answer -- emit_block_value_into wraps it in
   do{}while(0), so an interior next assigns a slot and falls through to the
   test rather than skipping it. Returns 0 for a body with no next of its own,
   leaving the caller's own emission untouched; a nested block owns its next,
   which is where the walk stops. */
int emit_block_cond_next(Compiler *c, int block, int indent, Buf *out) {
  int body = block >= 0 ? nt_ref(c->nt, block, "body") : -1;
  if (body < 0 || vp_first_jump(c->nt, body, VJ_NEXT) < 0) return 0;
  int t = ++g_tmp;
  emit_indent(g_pre, indent);
  buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();\n", t);
  emit_indent(g_pre, indent);
  buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", t);
  char dest[24]; snprintf(dest, sizeof dest, "_t%d", t);
  int sv = g_indent; g_indent = indent;
  emit_block_value_into(c, block, dest, 1, BV_DEST_DEFAULT, indent);
  g_indent = sv;
  buf_printf(out, "sp_poly_truthy(_t%d)", t);
  return 1;
}

/* The statements of block body `body` but its tail, into `b` at `indent`
   (one line each, or, with `sep`, inline, each followed by it), with the
   body's own `redo` label: a redo re-runs the step without the locals'
   reset or the parameter rebindings (block_param_rebind_len), so the label
   goes after them. With no label of its own a redo fell back to
   `continue`, which left the block as `next` does (or jumped to an
   enclosing loop's label). Returns the label, pushed on the redo stack,
   which the caller pops (g_redo_depth--) once the tail is out; 0 when the
   body has no redo of its own. */
int emit_iter_step_stmts(Compiler *c, int body, Buf *b, int indent, const char *sep) {
  const NodeTable *nt = c->nt;
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  int rd_lbl = (body >= 0 && vp_first_jump(nt, body, VJ_REDO) >= 0) ? redo_label_push(body) : 0;
  int rd_head = rd_lbl ? block_param_rebind_len(nt, body) : 0;
  /* (the body's own calls, as emit_iter_loop_stmts reads them: inside a
     dispatch's builtin arm a program class still owns their names -- an
     `inject` block's `x.to_str` took String's row and wrote its C string
     into a boxed local beside an alias_method :to_str) */
  int arm = step_arm_begin();
  for (int j = 0; j <= bn - 1; j++) {
    if (rd_lbl && j == (rd_head < bn - 1 ? rd_head : bn - 1)) {
      if (sep) buf_printf(b, "_redo_%d: ; ", rd_lbl);
      else { emit_indent(b, indent); buf_printf(b, "_redo_%d: ;\n", rd_lbl); }
    }
    if (j == bn - 1) break;
    emit_stmt(c, bb[j], b, indent);
    if (sep) buf_puts(b, sep);
  }
  step_arm_end(c, arm);
  return rd_lbl;
}

/* The first `n` statements of a step's body (all but the tail its caller
   reads as the answer, or all of them), after the polls a long pass takes
   (emit_step_polls): for the emitters that write a builtin iterator's step
   in their own C loop. */
static void emit_lead_stmts(Compiler *c, int body, int n, Buf *b, int indent) {
  int bn = 0; const int *bb = body >= 0 ? nt_arr(c->nt, body, "body", &bn) : NULL;
  for (int j = 0; j < n && j < bn; j++) emit_stmt(c, bb[j], b, indent);
}
static void emit_step_stmts(Compiler *c, int body, int n, Buf *b, int indent) {
  emit_step_polls(c, body, b, indent);
  emit_lead_stmts(c, body, n, b, indent);
}
void emit_iter_step_lead(Compiler *c, int body, int n, Buf *b, int indent) {
  emit_block_fresh_locals(c, block_of_body(c, body), b, indent);
  emit_step_stmts(c, body, n, b, indent);
}
void emit_block_lead(Compiler *c, int body, int n, Buf *b, int indent) {
  emit_block_fresh_locals(c, block_of_body(c, body), b, indent);
  emit_lead_stmts(c, body, n, b, indent);
}

/* A step's whole body as statements, its answer dropped, inside the
   iterator's own C loop (a `next` is its `continue`): the block's locals
   reset, then the body, with its own redo label after that setup. */
void emit_iter_step_body(Compiler *c, int block, Buf *b, int indent) {
  const NodeTable *nt = c->nt;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  emit_step_polls(c, body, b, indent);
  emit_block_locals_reset(c, block, b, indent);
  int rd_lbl = emit_iter_step_stmts(c, body, b, indent, NULL);
  if (bn > 0) emit_stmt(c, bb[bn - 1], b, indent);
  if (rd_lbl) g_cg.fn.redo_depth--;
}

/* A dispatch's builtin arm reads its RECEIVER as no object of the
   program's (g_poly_builtin_arm); a block body's own calls are not that
   receiver's, and a user class owns their names there as anywhere. The
   step helpers below drop the reading for the body they emit, as does the
   in-place filter loop (emit_filter_body), which reads the step itself. */
int step_arm_begin(void) {
  return g_arm.builtin_arm ? view_push_arm(g_arm.pd_skip, g_arm.prbd_skip, 0) : -1;
}
void step_arm_end(Compiler *c, int tok) {
  if (tok >= 0) view_pop(c, tok);
}

/* A step's body inside the iterator's own C loop, through emit_stmts (the
   locals' reset, the statements), with the body's own redo label after
   that setup (g_redo_pending), where it had none. */
void emit_iter_loop_stmts(Compiler *c, int body, Buf *b, int indent) {
  emit_step_polls(c, body, b, indent);
  int lbl = (body >= 0 && vp_first_jump(c->nt, body, VJ_REDO) >= 0) ? redo_label_push(body) : 0;
  if (lbl) g_redo.pending = lbl;
  int arm = step_arm_begin();
  emit_stmts(c, body, b, indent);
  step_arm_end(c, arm);
  if (lbl) g_cg.fn.redo_depth--;
}

/* Does block `block` need the step's frame: a `next` or a `redo` of its
   own (emit_iter_step_value)? */
int iter_step_needs_frame(Compiler *c, int block) {
  int body = block >= 0 ? nt_ref(c->nt, block, "body") : -1;
  return body >= 0 && (vp_first_jump(c->nt, body, VJ_NEXT | VJ_REDO) >= 0);
}

/* One step of a builtin iterator's block, as a value, in two parts that
   stand where an emitter read the body as "leading statements, then the
   tail as the answer": emit_iter_step_open emits the statements into g_pre
   at `indent`, and emit_iter_step_tail hands back the C expression of the
   answer, boxed when `want_poly`, with its type.

   A body with a `next` or a `redo` of its own runs whole inside the step's
   frame (emit_block_value_into), its answer landing in a slot: the next
   leaves this step with its value, and the redo re-runs it after the
   parameters' setup. Read the other way, the next was a `continue` that
   skipped the iterator's own work for the step (a sum dropped the value, a
   sort or a gsub never advanced) and the redo had no label. Any other body
   resets the block's locals, which are fresh for every step, then emits its
   leading statements, and its tail is the answer; g_indent, which the
   tail's own setup indents by, is the caller's. */
static void emit_iter_step_open_body(Compiler *c, int block, int want_poly, int indent, IterStep *st);
void emit_iter_step_open(Compiler *c, int block, int want_poly, int indent, IterStep *st) {
  int arm = step_arm_begin();
  emit_iter_step_open_body(c, block, want_poly, indent, st);
  step_arm_end(c, arm);
}
static void emit_iter_step_open_body(Compiler *c, int block, int want_poly, int indent, IterStep *st) {
  const NodeTable *nt = c->nt;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  TyKind tt = bn > 0 ? repr_as_ty(c, bb[bn - 1]) : TY_NIL;
  st->block = block; st->want_poly = want_poly; st->slot = 0; st->slot_ty = TY_UNKNOWN;
  if (iter_step_needs_frame(c, block)) {
    /* the slot holds every answer the step can give, a `next`'s too */
    TyKind vt = want_poly || ty_is_nil_void_or_unknown(tt) ? TY_POLY : tt;
    /* (a `next` of another kind than the tail, `next "s" if c; [n]`, is
       held boxed beside it) */
    if (vt != TY_POLY && block_value_join_ty(c, body, tt) != tt) vt = TY_POLY;
    st->slot = ++g_tmp; st->slot_ty = vt;
    char dst[32]; snprintf(dst, sizeof dst, "_t%d", st->slot);
    /* a number the step can answer as nil (a `next nil`) is held as its
       oint; the tail reads it back unwrapped (emit_iter_step_tail) */
    if (vt != TY_POLY && bv_value_may_be_nil(c, block, vt)) {
      emit_indent(g_pre, indent);
      buf_printf(g_pre, "%s %s = %s;\n", oint_ctype(vt), dst, oint_nil(vt));
      oint_slot_mark(st->slot);
      emit_block_value_into(c, block, dst, 0, (BvDest){ .ty = vt, .oint = 1 }, indent);
      return;
    }
    emit_indent(g_pre, indent); emit_ctype(c, vt, g_pre);
    buf_printf(g_pre, " %s = %s;\n", dst, vt == TY_POLY ? "sp_box_nil()" : default_value_from_compiler(c, vt));
    if (vt == TY_POLY) { emit_indent(g_pre, indent); buf_printf(g_pre, "SP_GC_ROOT_RBVAL(%s);\n", dst); }
    /* a typed slot that holds a reference (an Array key, a String) is
       rooted where an `ensure` runs before the step's caller reads it */
    else {
      Buf r = {0};
      if (emit_bv_root(c, body, vt, st->slot, &r)) { emit_indent(g_pre, indent); buf_printf(g_pre, "%s\n", r.p); }
      free(r.p);
    }
    emit_block_value_into(c, block, dst, vt == TY_POLY, BV_DEST_DEFAULT, indent);
    return;
  }
  emit_block_locals_reset(c, block, g_pre, indent);
  emit_step_stmts(c, body, bn - 1, g_pre, indent);
}

static TyKind emit_iter_step_tail_body(Compiler *c, const IterStep *st, Buf *vb);
TyKind emit_iter_step_tail(Compiler *c, const IterStep *st, Buf *vb) {
  int arm = step_arm_begin();
  TyKind t = emit_iter_step_tail_body(c, st, vb);
  step_arm_end(c, arm);
  return t;
}
void emit_iter_step_tail_handle(Compiler *c, const IterStep *st, Buf *vb) {
  int arm = step_arm_begin();
  if (st->slot) {
    buf_printf(vb, st->slot_ty == TY_POLY ? "sp_strface_h_box(_t%d)" : "sp_strface_h_bytes(_t%d)", st->slot);
  }
  else {
    const NodeTable *nt = c->nt;
    int body = nt_ref(nt, st->block, "body");
    int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    if (bn == 0) buf_puts(vb, "(sp_String *)NULL");
    else emit_strbuf_handle_of(c, bb[bn - 1], vb);
  }
  step_arm_end(c, arm);
}
static TyKind emit_iter_step_tail_body(Compiler *c, const IterStep *st, Buf *vb) {
  const NodeTable *nt = c->nt;
  if (st->slot) {
    /* an oint slot is read by a plain consumer: a nil raises there */
    if (oint_slot_is(st->slot)) buf_printf(vb, "%s(_t%d)", oint_arg(st->slot_ty), st->slot);
    else buf_printf(vb, "_t%d", st->slot);
    return st->slot_ty;
  }
  int body = nt_ref(nt, st->block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn == 0) { buf_puts(vb, "sp_box_nil()"); return TY_POLY; }
  TyKind tt = repr_as_ty(c, bb[bn - 1]);
  if (st->want_poly) { emit_boxed(c, bb[bn - 1], vb); return TY_POLY; }
  emit_expr(c, bb[bn - 1], vb);
  return tt;
}

/* The kind of the step's answer, as emit_iter_step_tail would give it */
static TyKind iter_step_tail_ty(Compiler *c, const IterStep *st) {
  if (st->slot) return st->slot_ty;
  int body = nt_ref(c->nt, st->block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(c->nt, body, "body", &bn) : NULL;
  if (bn == 0 || st->want_poly) return TY_POLY;
  return repr_as_ty(c, bb[bn - 1]);
}

/* The tail in its oint form when it can be nil (an oint slot, or a tail
   with an oint form): answers 1 and writes it, else 0 and writes nothing.
   For the emitters that read a nil answer as a value of its own
   (bsearch's nil: search right). */
int emit_iter_step_tail_o(Compiler *c, const IterStep *st, TyKind t, Buf *vb) {
  if (st->slot) {
    if (!oint_slot_is(st->slot)) return 0;
    buf_printf(vb, "_t%d", st->slot);
    return 1;
  }
  int body = nt_ref(c->nt, st->block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(c->nt, body, "body", &bn) : NULL;
  if (bn == 0 || st->want_poly || !repr_has_opt(c, bb[bn - 1])) return 0;
  int arm = step_arm_begin();
  emit_oint_expr(c, bb[bn - 1], t, vb);
  step_arm_end(c, arm);
  return 1;
}

/* The answer of a step opened for a condition (want_poly), as a C truth
   test by Ruby's rules (emit_cond), or, with `raw`, the tail as it is, for
   the emitters that read a typed tail as the test themselves. */
void emit_iter_step_cond(Compiler *c, const IterStep *st, int raw, Buf *cb) {
  if (st->slot) { buf_printf(cb, "sp_poly_truthy(_t%d)", st->slot); return; }
  int body = nt_ref(c->nt, st->block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(c->nt, body, "body", &bn) : NULL;
  if (bn == 0) { buf_puts(cb, "0"); return; }
  int arm = step_arm_begin();
  TyKind tt = repr_as_ty(c, bb[bn - 1]);
  /* (a tail of no value, nil, or a call that always raises and so has no type, `v.sum` on an Integer: false, after
     it runs) */
  if (ty_is_nil_or_void(tt) || tt == TY_UNKNOWN) {
    buf_puts(cb, "((void)(");
    emit_expr(c, bb[bn - 1], cb);
    buf_puts(cb, "), 0)");
  }
  /* (a boxed value is tested by Ruby's truth rules even where the caller would read it raw) */
  else if (raw && repr_of(c, bb[bn - 1]).kind != RK_BOXED) emit_expr(c, bb[bn - 1], cb);
  else emit_cond(c, bb[bn - 1], cb);
  step_arm_end(c, arm);
}

/* Does a class of the program write its own each_with_index (a def of its
   source, not a Struct's or Enumerable's from the builtins)? The items of a
   builtin answer for those; a written one has to be called. */
static int program_defines_ewi(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].is_struct || c->classes[k].is_data) continue;
    int mi = comp_name_responder(c, k, "each_with_index", 0);
    int dn = mi >= 0 ? c->scopes[mi].def_node : -1;
    if (dn >= 0 && nt_kind(nt, dn) == NK_DefNode && nt_int(nt, dn, "node_bi", 0) == 0) return 1;
  }
  return 0;
}

static int ewi_chain(Compiler *c, int id, int *out_arr, int *out_off) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode) return 0;
  if (nt_ref(nt, recv, "block") >= 0) return 0;
  const char *rn = nt_str(nt, recv, "name");
  if (!rn) return 0;
  /* `arr.each_with_index` is the same [elem, index] pair enumerator (offset 0). */
  if (sp_streq(rn, "each_with_index")) {
    int arr = nt_ref(nt, recv, "receiver");
    if (arr < 0) return 0;
    *out_arr = arr; *out_off = -1;
    return 1;
  }
  /* `arr.each.with_index(off)` */
  if (!sp_streq(rn, "with_index")) return 0;
  int wir = nt_ref(nt, recv, "receiver");
  if (wir < 0 || nt_kind(nt, wir) != NK_CallNode) return 0;
  const char *en = nt_str(nt, wir, "name");
  if (!en || !sp_streq(en, "each") || nt_ref(nt, wir, "block") >= 0) return 0;
  int arr = nt_ref(nt, wir, "receiver");
  if (arr < 0) return 0;
  int wargc; const int *wargv = nt_call_args(nt, recv, &wargc);
  *out_arr = arr;
  *out_off = (wargc > 0 && wargv) ? wargv[0] : -1;
  return 1;
}

/* with_index's offset as the Integer it seeds the running index with: a
   boxed one converted, and nil (written, or a value that may be nil) the
   0 CRuby takes it for */
static void emit_with_index_offset(Compiler *c, int node, Buf *b) {
  if (b == g_pre) { emit_into_pre_line(c, emit_with_index_offset, node); return; }
  emit_int_expr_bound(c, node, "0", b);
}
int emit_each_with_index_chain(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  int is_inject = is_reduce_alias(name);
  if (!is_inject) return 0;  /* other terminals handled in a later pass */

  int arr = -1, off = -1;
  if (!ewi_chain(c, id, &arr, &off)) return 0;
  Repr rr = repr_of(c, arr);
  TyKind rt = rr.as_ty;
  if (!ty_is_array(rt)) return 0;
  const char *k = rr.elem == TY_POLY ? "Poly" : array_kind(rt);
  if (!k) return 0;
  TyKind elem_t = rr.elem;

  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *p0o = block_param_name(c, block, 0);   /* accumulator */
  if (!p0o) return 0;
  /* pair binding lives in param 1: either a |(v,i)| multi-target or a |pair| name */
  int multi = block_param_is_multi(c, block, 1);
  const char *vo = NULL, *io = NULL, *pairo = NULL;
  if (multi) {
    if (block_param_multi_count(c, block, 1) < 2) return 0;
    vo = block_param_multi_leaf(c, block, 1, 0);
    io = block_param_multi_leaf(c, block, 1, 1);
    if (!vo || !io) return 0;
  }
  else {
    pairo = block_param_name(c, block, 1);
    if (!pairo) return 0;
  }
  int bbody = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = bbody >= 0 ? nt_arr(nt, bbody, "body", &bn) : NULL;
  if (bn == 0) return 0;

  int argc; const int *argv = nt_call_args(nt, id, &argc);
  int init = (argc > 0 && argv) ? argv[0] : -1;
  TyKind acc_ty = fold_seed(c, id, block, init, bb[bn - 1], elem_t, 1).acc;
  const char *p0 = rename_local(p0o);
  if (g_promote_mode && ty_is_numeric(acc_ty) && acc_ty != TY_BIGINT)
    acc_ty = fold_probe(c, block, acc_ty, elem_t, 1, bb, bn);
  const char *pk = (elem_t == TY_INT) ? "Int" : "Poly";

  int acc_h = (acc_ty == TY_STRING);
  int ta = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp, tidx = ++g_tmp;
  buf_puts(b, "({ ");
  emit_ctype(c, rt, b); buf_printf(b, " _t%d = ", ta); emit_expr(c, arr, b); buf_puts(b, "; ");
  /* rooted the way emit_reduce_block_expr roots its own hoist: the loop below
     re-reads this temp's length as its bound and takes the element out of it
     every turn, with the block running in between */
  emit_gc_root_tmp(c, rt, ta, b); buf_puts(b, " ");
  emit_repr_ctype(c, repr_rendered(c, acc_ty, acc_h), b); buf_printf(b, " _t%d = ", tacc);
  if (init >= 0 && acc_h) emit_strbuf_handle_of(c, init, b);
  else if (init >= 0 && acc_ty == TY_POLY && repr_of(c, init).kind != RK_BOXED) emit_boxed(c, init, b);
  else if (init >= 0 && acc_ty == TY_BIGINT) emit_bigint_operand(c, init, b);   /* an Integer seed, past the word */
  else if (init >= 0) emit_expr(c, init, b);
  else buf_puts(b, acc_ty == TY_POLY ? "sp_box_nil()" : acc_h ? "NULL" : "0");
  buf_puts(b, "; ");
  /* and the accumulator, for the reason emit_reduce_block_expr gives: it is
     rebound to the block's fresh answer every turn, and the next block body
     allocates before it reads it. With only the receiver rooted, a String seed
     came back 3 characters of 112 under GC stress. Same guard as there. */
  if (needs_root(acc_ty) && !comp_ty_value_obj(c, acc_ty)) {
    emit_gc_root_tmp_h(c, acc_ty, acc_h, tacc, b); buf_puts(b, " ");
  }
  buf_printf(b, "sp_int _t%d = ", tidx);
  if (off >= 0) emit_with_index_offset(c, off, b); else buf_puts(b, "0");
  buf_puts(b, "; ");

  ArmBinding binding = fold_binding(c, block, acc_ty, elem_t, 1);
  int fold_view = view_push_binding(c, block, &binding, bb, bn);
  buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++, _t%d++) { ",
             ti, ti, k, ta, ti, tidx);
  buf_puts(b, "{ ");
  emit_repr_ctype(c, repr_rendered(c, acc_ty, acc_h), b); buf_printf(b, " lv_%s = _t%d; ", p0, tacc);
  if (multi) {
    if (bp_slot_oint(c, block, vo, k)) buf_printf(b, "%s lv_%s = sp_%sArray_oget(_t%d, _t%d); ", oint_ctype(elem_t), rename_local(vo), k, ta, ti);
    else { emit_storage_ctype(c, elem_t, b); buf_printf(b, " lv_%s = sp_%sArray_get%s(_t%d, _t%d); ", rename_local(vo), k, typed_elem_store_sfx(rt), ta, ti); }
    buf_printf(b, "sp_int lv_%s = _t%d; ", rename_local(io), tidx);
  }
  else {
    /* (the pair is the step's own, held by nothing else while the step's
       head poll, the block's allocations and its pushes may collect) */
    buf_printf(b, "sp_%sArray *lv_%s = sp_%sArray_new(); SP_GC_ROOT(lv_%s); ",
               pk, rename_local(pairo), pk, rename_local(pairo));
    if (elem_t == TY_INT) {
      buf_printf(b, "sp_IntArray_push_nilable(lv_%s, sp_%sArray_oget(_t%d, _t%d)); sp_IntArray_push(lv_%s, _t%d); ",
                 rename_local(pairo), k, ta, ti, rename_local(pairo), tidx);
    }
    else {
      buf_printf(b, "sp_PolyArray_push(lv_%s, ", rename_local(pairo));
      char src[96]; typed_elem_getf(src, sizeof src, rt, k, "_t%d, _t%d", ta, ti);
      Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_elem_read(c, elem_t, src, &bx); buf_puts(b, bx.p ? bx.p : ""); free(bx.p);
      buf_printf(b, "); sp_PolyArray_push(lv_%s, sp_box_int(_t%d)); ", rename_local(pairo), tidx);
    }
  }
  emit_iter_step_lead(c, bbody, bn - 1, b, 0);
  /* The tail is rendered with the prelude pointed INSIDE the loop. Left at
     the caller's g_pre, a tail that hoists -- `acc + [pair]` builds the
     one-element array as statements -- put that construction ahead of the
     loop, where it read the pair local before any iteration had set it. So
     every element folded the same stale value: [[9,9],[0,0],[0,0]] (#4297).
     The loop body is a statement expression, so statements are valid here. */
  { Buf tb; memset(&tb, 0, sizeof tb);
    Buf inner; memset(&inner, 0, sizeof inner);
    Buf *sv_pre = g_pre; g_pre = &inner;
    /* a boxed accumulator takes a concrete tail (`1r`) boxed */
    if (acc_h) emit_strbuf_handle_of(c, bb[bn - 1], &tb);
    else if (acc_ty == TY_POLY) emit_boxed(c, bb[bn - 1], &tb);
    else emit_expr(c, bb[bn - 1], &tb);
    g_pre = sv_pre;
    buf_drain_to(&inner, b);
    buf_printf(b, "_t%d = ", tacc);
    buf_puts(b, tb.p ? tb.p : "0");
    buf_puts(b, "; } } ");
    free(tb.p); }
  if (acc_h && repr_of(c, id).kind == RK_BOXED) buf_printf(b, "sp_strface_box_h(_t%d); })", tacc);
  else if (acc_h && !native_handle_wanted(c, id) && repr_as_ty(c, id) == TY_STRING) buf_printf(b, "sp_strbuf_read(_t%d); })", tacc);
  else buf_printf(b, "_t%d; })", tacc);

  if (fold_view >= 0) view_pop(c, fold_view);
  return 1;
}

/* Does a map whose result is an Array of kind rk take each block value
   through the plain store of its kind -- an Integer or a Float the block's
   tail `tail` (-1 for none) cannot leave nil -- so the result is made at the
   receiver's length and each value stored into its slot, as a while loop's
   `r[i] = v` stores (sp_<rk>Array_new_fresh, _put_fresh, and _end_fresh
   where the block shrank the receiver)? A push wrote the length per
   element and grew the result from 16 by doubling. */
static int map_fills_fresh(Compiler *c, int block, const char *rk, TyKind elem, int tail) {
  return rk && is_numeric_literal_tag(rk) && !bv_value_may_be_nil(c, block, elem) && !*nil_store_sfx(c, rk, tail);
}

/* The type of an each_with_index terminal's block value (its body bb, bn
   statements, read with the block's parameters typed), and in *boxed
   whether it is carried boxed. res_elem is the element of the Array a map
   collects the values into (TY_UNKNOWN for the other terminals). */
static TyKind ewi_block_value_ty(Compiler *c, int block, const int *bb, int bn, TyKind res_elem, int *boxed) {
  TyKind bt = bn > 0 ? repr_as_ty(c, bb[bn - 1]) : TY_NIL;
  /* A body whose value IS nil types VOID here, and `void _tN` is not a
     declaration -- `select { nil }` never compiled, and `select {}` reaches
     the same place now that an empty body carries the nil it means (#4006).
     nil is a value in this slot, not the absence of one. */
  if (bt == TY_VOID) bt = TY_NIL;
  /* A tail inference could not type is a call nothing resolves (`x.first`
     on a String), which lowers to the nomethod gate's sp_RbVal token: a
     boxed value, so it is carried boxed. Read as an Integer it was an
     sp_RbVal assigned to an sp_int and the C did not build. */
  if (bt == TY_UNKNOWN) bt = TY_POLY;
  /* a number that can be nil is carried boxed, so its nil reads falsy */
  *boxed = (bt == TY_POLY || bt == TY_NIL || (oint_kind(bt) && bn > 0 && repr_has_opt(c, bb[bn - 1])) ||
            bv_value_may_be_nil(c, block, bt) ||   /* a `next nil` too */
            bv_next_boxed(c, block, bt) ||         /* and a boxed `next v` */
            /* and a value of another kind than the tail's (`next 0.5` in an
               Integer-tailed map): a map collecting boxed values, as a plain
               map's does, so a Float next is not cut to an Integer */
            (res_elem == TY_POLY && bt != TY_POLY));
  return bt;
}

/* Enumerable#find_all collects matching elements, including the pairs
   materialized for a Hash. A direct Hash#select has a Hash result. */
static TyIterShape enumerable_iter_shape(const char *name) {
  return is_find_all_name(name) ? TY_ITER_SELECT : ty_iter_shape(name);
}

/* The non-fold terminals over arr.each.with_index / arr.each_with_index:
   map/collect (collect block value), select/filter & reject & to_a/entries
   (collect the [v,i] pair), count, any?/all?/none? (scalar), each (side effect,
   returns the receiver). Emits the loop into g_pre; the result tmp lands in `b`.
   Returns 1 if handled. (matz/spinel#1483) */
int emit_each_with_index_terminal(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  TyIterShape shape = enumerable_iter_shape(name);
  int is_map = shape == TY_ITER_MAP;
  int is_sel = shape == TY_ITER_SELECT;
  int is_rej = shape == TY_ITER_REJECT;
  int is_toa = is_to_array_alias(name);
  int is_cnt = sp_streq(name, "count");
  int is_any = sp_streq(name, "any?"), is_all = sp_streq(name, "all?"), is_none = sp_streq(name, "none?");
  int is_each = sp_streq(name, "each");
  int is_toh = sp_streq(name, "to_h");
  if (!(is_map || is_sel || is_rej || is_toa || is_cnt || is_any || is_all || is_none || is_each || is_toh)) return 0;

  int arr = -1, off = -1;
  if (!ewi_chain(c, id, &arr, &off)) return 0;
  Repr rr = repr_of(c, arr);
  TyKind rt = rr.as_ty;
  /* A union-typed source (e.g. a `= []`-defaulted param, inferred poly) is
     materialized to a poly array, so the [elem, index] pair enumerator drains
     it the same as a typed array with poly elements; a Hash, a Range or an
     Enumerator there gives its items (sp_poly_ewi_items). */
  int poly_src = rr.kind == RK_BOXED;
  /* ...but not a value that may be an object of a class with its own
     each_with_index: that one is called, and the call dispatches (the items
     of a builtin there raised NoMethodError on the object) */
  if (poly_src && nt_name_is(nt, nt_ref(nt, id, "receiver"), SYM_EACH_WITH_INDEX) &&
      program_defines_ewi(c)) return 0;
  if (poly_src) { rt = TY_POLY_ARRAY; rr.elem = TY_POLY; }
  if (!ty_is_array(rt)) return 0;
  const char *k = rr.elem == TY_POLY ? "Poly" : array_kind(rt);
  if (!k) return 0;
  TyKind elem_t = rr.elem;

  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  /* to_a and entries take no block: one given is never called, and the
     answer is the pairs all the same (it collected nothing) */
  if (is_toa) block = -1;
  if (is_toh && block >= 0) return 0;   /* block-form to_h maps each pair; not this {elem => index} lowering */
  if (!is_toa && !is_toh && block < 0) return 0;   /* only to_a/entries/to_h work without a block */

  /* each.with_index yields (element, index) as multiple values, so block-arg
     semantics are ordinary: |v, i| binds both; a single |x| binds the element
     (index discarded); a single destructure |(v,i)| would destructure the
     element (an MRI corner, v=elem/i=nil) -- not worth it, so bail on it. */
  /* Only the unambiguous |v, i| two-param form is handled; a single |x| param
     has method-dependent yield semantics in MRI (map binds the element,
     select binds the pair), so leave those to other rules. */
  const char *vo = NULL, *io = NULL;
  if (block >= 0) {
    if (block_param_is_multi(c, block, 0)) return 0;
    vo = block_param_name(c, block, 0);
    io = block_param_name(c, block, 1);
    if (!vo || !io) return 0;
  }

  int collect_pair = is_sel || is_rej || is_toa;   /* select/reject/to_a collect the [elem,index] pair */
  int need_pair = collect_pair;
  const char *pk = (elem_t == TY_INT) ? "Int" : "Poly";
  TyKind pair_ty = (elem_t == TY_INT) ? TY_INT_ARRAY : TY_POLY_ARRAY;

  int ta = ++g_tmp, ti = ++g_tmp, tidx = ++g_tmp;
  int tres = 0, tcnt = 0, tflag = 0;
  TyKind toh_ht = TY_UNKNOWN, toh_kt = TY_UNKNOWN, toh_vt = TY_UNKNOWN; const char *toh_hcn = NULL;
  /* Build the receiver expression first: it may push prelude decls (for a
     literal source) that must precede this statement. */
  Buf rb; memset(&rb, 0, sizeof rb);
  if (poly_src) {
    Buf bx; memset(&bx, 0, sizeof bx); emit_boxed(c, arr, &bx);
    buf_printf(&rb, "sp_poly_ewi_items(%s)", bx.p ? bx.p : "sp_box_nil()"); free(bx.p);
  }
  else emit_expr(c, arr, &rb);
  emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre); buf_printf(g_pre, " _t%d = %s;\n", ta, rb.p ? rb.p : ""); free(rb.p);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", ta);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_int _t%d = ", tidx);
  if (off >= 0) emit_with_index_offset(c, off, g_pre); else buf_puts(g_pre, "0");
  buf_puts(g_pre, ";\n");

  const char *rk = NULL;
  if (is_map) {
    Repr resr = repr_of(c, id);
    rk = resr.elem == TY_POLY ? "Poly" : array_kind(resr.as_ty);
    if (!rk) rk = "Poly";
    tres = ++g_tmp;   /* made below, once the block's value is typed */
  }
  else if (collect_pair) {
    tres = ++g_tmp;
    emit_indent(g_pre, g_indent); emit_root_new(g_pre, "sp_PolyArray", tres, "\n");
  }
  else if (is_toh) {
    /* each_with_index.to_h builds {element => index}; the key type is the
       element type, the value type is the index (int). */
    Repr thr = repr_of(c, id);
    toh_ht = thr.as_ty;
    toh_kt = thr.key;
    toh_vt = thr.val;
    if (!ty_is_hash(toh_ht)) { toh_ht = TY_POLY_POLY_HASH; toh_kt = toh_vt = TY_POLY; }
    toh_hcn = ty_hash_cname(toh_ht);
    tres = ++g_tmp;
    emit_indent(g_pre, g_indent); emit_root_new_kind(g_pre, toh_hcn, "Hash", tres, "\n");
  }
  else if (is_cnt) {
    tcnt = ++g_tmp; emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_int _t%d = 0;\n", tcnt);
  }
  else if (is_any || is_all || is_none) {
    tflag = ++g_tmp; emit_indent(g_pre, g_indent); buf_printf(g_pre, "int _t%d = %d;\n", tflag, (is_all || is_none) ? 1 : 0);
  }

  int block_body = block >= 0 ? nt_ref(nt, block, "body") : -1;
  int block_n = 0;
  const int *block_stmts = block_body >= 0 ? nt_arr(nt, block_body, "body", &block_n) : NULL;
  ArmBinding binding = {0};
  int fold_view = -1;
  /* (a boxed element parameter a nested block writes keeps its slot, and takes the element boxed) */
  int vo_box = 0;
  if (block >= 0) {
    binding = indexed_terminal_binding(c, block, elem_t);
    if (elem_t != TY_POLY && arm_param_kept_boxed(c, block, &binding)) {
      vo_box = 1;
      binding.type[0] = TY_POLY;
      binding.changed = binding.slot[1] && binding.saved[1] != binding.type[1];
    }
    fold_view = view_push_binding(c, block, &binding, block_stmts, block_n);
  }
  LocalVar *li = binding.slot[1];
  /* a map's result, made at the receiver's length and filled slot by slot
     where each value goes in through the plain store of its kind
     (map_fills_fresh), as map.with_index's is */
  int fresh = 0, tfill = -1;
  if (is_map) {
    int mboxed = 0;
    ewi_block_value_ty(c, block, block_stmts, block_n, repr_of(c, id).elem, &mboxed);
    fresh = !mboxed && block_n > 0 && array_kind_ty(rk) != TY_UNKNOWN && array_kind_ty(rk) != TY_STR_ARRAY &&
            map_fills_fresh(c, block, rk, repr_of(c, id).elem, block_stmts[block_n - 1]);
    emit_indent(g_pre, g_indent);
    if (fresh) {
      tfill = ++g_tmp;
      buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new_fresh(sp_%sArray_length(_t%d)); SP_GC_ROOT(_t%d); sp_int _t%d = 0;\n",
                 rk, tres, rk, k, ta, tres, tfill);
    }
    else emit_root_new_kind(g_pre, rk, "Array", tres, "\n");
  }

  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++, _t%d++) {\n", ti, ti, k, ta, ti, tidx);
  int din = g_indent + 1;

  int tpair = 0;
  if (need_pair) {
    tpair = ++g_tmp;
    emit_indent(g_pre, din); emit_root_new_kind(g_pre, pk, "Array", tpair, "\n");
    if (elem_t == TY_INT) {
      emit_indent(g_pre, din);
      buf_printf(g_pre, "sp_IntArray_push_nilable(_t%d, sp_%sArray_oget(_t%d, _t%d)); sp_IntArray_push(_t%d, _t%d);\n", tpair, k, ta, ti, tpair, tidx);
    }
    else {
      emit_indent(g_pre, din); buf_printf(g_pre, "sp_PolyArray_push(_t%d, ", tpair);
      char src[96]; typed_elem_getf(src, sizeof src, rt, k, "_t%d, _t%d", ta, ti);
      Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_elem_read(c, elem_t, src, &bx); buf_puts(g_pre, bx.p ? bx.p : ""); free(bx.p);
      buf_printf(g_pre, "); sp_PolyArray_push(_t%d, sp_box_int(_t%d));\n", tpair, tidx);
    }
  }
  if (block >= 0) {
    emit_indent(g_pre, din);
    if (vo_box) {
      char src[96]; typed_elem_getf(src, sizeof src, rt, k, "_t%d, _t%d", ta, ti);
      buf_printf(g_pre, "lv_%s = ", rename_local(vo));
      Buf bx = {0}; emit_boxed_elem_read(c, elem_t, src, &bx); buf_puts(g_pre, bx.p ? bx.p : src); free(bx.p);
      buf_puts(g_pre, ";\n");
    }
    else if (bp_slot_oint(c, block, vo, k)) buf_printf(g_pre, "%s lv_%s = sp_%sArray_oget(_t%d, _t%d);\n", oint_ctype(elem_t), rename_local(vo), k, ta, ti);
    else { emit_storage_ctype(c, elem_t, g_pre); buf_printf(g_pre, " lv_%s = sp_%sArray_get%s(_t%d, _t%d);\n", rename_local(vo), k, typed_elem_store_sfx(rt), ta, ti); }
    emit_indent(g_pre, din);
    emit_int_block_local(g_pre, li, rename_local(io), tidx);
    buf_puts(g_pre, "\n");
  }

  int body = block >= 0 ? nt_ref(nt, block, "body") : -1;
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  /* fresh block-locals per iteration (this emitter walks the body itself
     instead of going through emit_stmts, so reset explicitly) */
  if (block >= 0) emit_block_locals_reset(c, block, g_pre, din);
  if (is_each) {
    emit_step_stmts(c, body, bn, g_pre, din);
  }
  else if (collect_pair && block < 0) {   /* to_a / entries */
    emit_indent(g_pre, din); buf_printf(g_pre, "sp_PolyArray_push(_t%d, ", tres);
    Buf bx; memset(&bx, 0, sizeof bx); char pe[32]; snprintf(pe, sizeof pe, "_t%d", tpair); emit_boxed_text(c, pair_ty, pe, &bx); buf_puts(g_pre, bx.p ? bx.p : ""); free(bx.p);
    buf_puts(g_pre, ");\n");
  }
  else if (is_toh) {   /* to_h: set {element => index} directly into the hash */
    emit_indent(g_pre, din);
    TyKind kty = toh_kt, vty = toh_vt;
    char keyexpr[96]; typed_elem_getf(keyexpr, sizeof keyexpr, rt, k, "_t%d, _t%d", ta, ti);
    buf_printf(g_pre, "sp_%sHash_set(_t%d, ", toh_hcn, tres);
    if (kty == TY_POLY) { Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, elem_t, keyexpr, &bx); buf_puts(g_pre, bx.p ? bx.p : ""); free(bx.p); }
    else buf_puts(g_pre, keyexpr);
    if (vty == TY_POLY) buf_printf(g_pre, ", sp_box_int(_t%d));\n", tidx);
    else buf_printf(g_pre, ", _t%d);\n", tidx);
  }
  else {   /* map / select / reject / count / any? / all? / none? -- need the block value */
    /* collect the block's value (next-aware) into a temp so an interior or tail
       `next <v>` contributes <v> rather than being dropped as a skip. */
    /* An empty block body (e.g. `map { |x, i| }`) has bn == 0, so guard the
       bb[bn - 1] read and treat the absent tail value as nil -- a poly value so
       the temp initializes to sp_box_nil() rather than an integer 0. */
    int vpoly = 0;
    TyKind bt = ewi_block_value_ty(c, block, bb, bn, is_map ? repr_of(c, id).elem : TY_UNKNOWN, &vpoly);
    int tv = ++g_tmp; char tvb[24]; snprintf(tvb, sizeof tvb, "_t%d", tv);
    int vh = !vpoly && is_map && bt == TY_STRING && array_kind_ty(rk) == TY_STR_ARRAY;
    emit_indent(g_pre, din);
    /* rooted where an `ensure` can run before the push (bv_root_tmp) */
    BvDest bv = BV_DEST_DEFAULT;
    if (vpoly) { buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();", tv); bv_root_tmp(c, block, TY_POLY, tv, g_pre); }
    else if (vh) { buf_printf(g_pre, "sp_String *_t%d = NULL;", tv); bv_root_tmp_h(c, block, TY_STRING, 1, tv, g_pre); bv = (BvDest){ .ty = TY_STRING, .handle = 1 }; }
    else { emit_ctype(c, bt, g_pre); buf_printf(g_pre, " _t%d = %s;", tv, default_value_from_compiler(c, bt)); bv_root_tmp(c, block, bt, tv, g_pre); }
    emit_block_value_into(c, block, tvb, vpoly, bv, din);
    /* Ruby truthiness of the block value: only nil/false are falsy. C
       zero-falsiness ("(_tN)") would wrongly drop a numeric 0 / 0.0 (or an
       empty string), which Ruby keeps -- so mirror emit_cond's per-type test
       on the temp: a boxed poly goes through sp_poly_truthy, and every
       concrete value (a plain number is never nil) is always truthy. */
    char truth[48];
    if (vpoly)                        snprintf(truth, sizeof truth, "sp_poly_truthy(_t%d)", tv);
    else if (bt == TY_BOOL)           snprintf(truth, sizeof truth, "(_t%d)", tv);
    else if (bt == TY_SYMBOL)         snprintf(truth, sizeof truth, "(_t%d != (sp_sym)-1)", tv);
    else if (comp_ty_value_obj(c, bt)) snprintf(truth, sizeof truth, "1");
    else if (bt == TY_STRING || ty_is_array(bt) || ty_is_hash(bt) || ty_is_object(bt) ||
             bt == TY_PROC || bt == TY_MATCHDATA ||
             bt == TY_EXCEPTION || bt == TY_BIGINT || bt == TY_REGEX)
                                      snprintf(truth, sizeof truth, "(_t%d != 0)", tv);
    else                              snprintf(truth, sizeof truth, "1");  /* concrete value: always truthy */
    if (is_map && vpoly && (sp_streq(rk, "Int") || sp_streq(rk, "Float"))) {
      /* a number collected boxed (it can be nil) goes into the typed array
         with its nil */
      emit_indent(g_pre, din);
      buf_printf(g_pre, "sp_%sArray_push_nilable(_t%d, %s(%s));\n", rk, tres,
                 sp_streq(rk, "Float") ? "sp_unbox_ofloat" : "sp_unbox_oint", tvb);
    }
    else if (is_map) {
      emit_indent(g_pre, din);
      if (array_kind_ty(rk) == TY_UNKNOWN && !vpoly) {
        Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, bt, tvb, &bx);
        buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s);\n", tres, bx.p ? bx.p : ""); free(bx.p);
      }
      else if (vh) buf_printf(g_pre, "sp_StrArray_push_e(_t%d, _t%d);\n", tres, tv);
      else if (fresh) buf_printf(g_pre, "sp_%sArray_put_fresh(_t%d, _t%d++, %s);\n", rk, tres, tfill, tvb);
      else { emit_kind_push(c, g_pre, rk, tres, tvb); buf_puts(g_pre, ";\n"); }
    }
    else if (is_sel || is_rej) {
      emit_indent(g_pre, din); buf_printf(g_pre, "if (%s%s) sp_PolyArray_push(_t%d, ", is_rej ? "!" : "", truth, tres);
      Buf bx; memset(&bx, 0, sizeof bx); char pe[32]; snprintf(pe, sizeof pe, "_t%d", tpair); emit_boxed_text(c, pair_ty, pe, &bx); buf_puts(g_pre, bx.p ? bx.p : ""); free(bx.p);
      buf_puts(g_pre, ");\n");
    }
    else if (is_cnt) {
      emit_indent(g_pre, din); buf_printf(g_pre, "if (%s) _t%d++;\n", truth, tcnt);
    }
    else if (is_any) {
      emit_indent(g_pre, din); buf_printf(g_pre, "if (%s) { _t%d = 1; break; }\n", truth, tflag);
    }
    else if (is_none) {
      emit_indent(g_pre, din); buf_printf(g_pre, "if (%s) { _t%d = 0; break; }\n", truth, tflag);
    }
    else if (is_all) {
      emit_indent(g_pre, din); buf_printf(g_pre, "if (!%s) { _t%d = 0; break; }\n", truth, tflag);
    }
  }

  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  if (fresh) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_%sArray_end_fresh(_t%d, _t%d);\n", rk, tres, tfill); }

  if (fold_view >= 0) view_pop(c, fold_view);

  char res[32]; TyKind res_t;
  if (is_map || collect_pair || is_toh) {
    snprintf(res, sizeof res, "_t%d", tres);
    res_t = is_toh ? toh_ht : collect_pair || array_kind_ty(rk) == TY_UNKNOWN ? TY_POLY_ARRAY : repr_as_ty(c, id);
  }
  else if (is_cnt) { snprintf(res, sizeof res, "_t%d", tcnt); res_t = TY_INT; }
  else if (is_any || is_all || is_none) { snprintf(res, sizeof res, "_t%d", tflag); res_t = TY_BOOL; }
  else { snprintf(res, sizeof res, "_t%d", ta); res_t = rt; }   /* each -> receiver */
  /* A call the node types boxed -- a user class that also defines map,
     select, count... makes the name poly (#6293) -- answers the result
     boxed; left raw, a typed array went out through an sp_RbVal return. */
  if (repr_of(c, id).kind == RK_BOXED && res_t != TY_POLY) emit_boxed_text(c, res_t, res, b);
  else buf_puts(b, res);
  return 1;
}

/* each_slice(n).map / each_cons(n).map with one block parameter that the
   analysis made a box: the parameter takes the slice boxed. Bound as the
   typed slice, the C did not build. Answers whether the parameter is such a
   box. */
static int slice_param_boxed(Compiler *c, int block) {
  const char *p0 = block_param_name(c, block, 0);
  Scope *bsc = p0 ? comp_scope_of(c, block) : NULL;
  LocalVar *plv = bsc ? scope_local(bsc, p0) : NULL;
  return plv && plv->type == TY_POLY && !block_param_is_multi(c, block, 0) && !block_param_name(c, block, 1);
}
/* sort_by { |x| key } as an expression: a stable bubble sort of a copy of
   the receiver, ordering by the block's computed (scalar) key. Returns 1 if
   handled. */
int emit_sortby_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  int is_bang = sp_streq(name, "sort_by!");
  if (!sp_streq(name, "sort_by") && !is_bang) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  if (!ty_is_array(rt) && !ty_is_obj_array(rt)) return 0;
  /* an Array of one class (narrow_object_arrays) is an sp_PtrArray: its
     elements are read, gathered and written back as the pointers they are */
  const char *k = (rr.elem == TY_POLY) ? "Poly" : ty_is_obj_array(rt) ? "Ptr" : array_kind(rt);
  if (!k) return 0;
  const char *p0_orig = block_param_name(c, block, 0);
  const char *p0 = p0_orig ? rename_local(p0_orig) : NULL;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return 0;
  TyKind kt = repr_as_ty(c, bb[bn - 1]);
  /* an unresolved key (a symbol-proc naming a method the element does not
     have) is the raising token: sort as poly so the call compiles and raises */
  if (kt == TY_UNKNOWN && block_tail_is_unresolved(c, bb[bn - 1])) kt = TY_POLY;
  /* A tail that leaves the block (`break v`, `return v`) answers no key:
     the first element's block runs it, and the key is a nil never read */
  if (kt == TY_UNKNOWN && block_tail_leaves(c, bb[bn - 1])) kt = TY_VOID;
  /* scalar, poly, symbol, or ARRAY key (the multi-key sort idiom
     `sort_by { [a, b] }` -- sp_poly_cmp orders boxed arrays element-wise) */
  /* A key whose value IS nil types VOID/NIL. It still boxes (emit_boxed_text
     evaluates the expression and yields nil), and nil ties with nil, so the
     sort is the stable identity -- which is what CRuby answers (#4006). */
  /* A Rational or a Bignum key is a comparable number carried as a pointer.
     The keys are boxed here regardless, and sp_poly_cmp orders both, so the
     only thing refusing them did was drop the call to the unresolved-call
     raise: NoMethodError for `sort_by` on an Array (#4061). */
  /* An object key is the same case: boxed, sp_poly_cmp orders it by its
     class's `<=>` (sp_obj_cmp_hook), and a pair it does not order raises
     the comparison failure (the _ck sort), as CRuby does. */
  if (kt != TY_INT && kt != TY_FLOAT && kt != TY_STRING && kt != TY_POLY &&
      kt != TY_SYMBOL && kt != TY_VOID && kt != TY_NIL && kt != TY_BOOL &&
      kt != TY_RATIONAL && kt != TY_BIGINT && kt != TY_TIME && !ty_is_array(kt) &&
      !ty_is_object(kt)) return 0;

  /* Schwartzian transform: compute each element's sort key exactly once (CRuby
     semantics -- the old bubble sort re-ran the block per comparison), stable-sort
     the indices by key, then gather the elements in sorted order. Non-mutating:
     the receiver is read by sorted index into a fresh result, never reordered. */
  int trv = ++g_tmp, tn = ++g_tmp, tkeys = ++g_tmp, tidx = ++g_tmp, ti = ++g_tmp, tres = ++g_tmp, tg = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
  buf_printf(g_pre, " _t%d = %s;\n", trv, rb.p ? rb.p : ""); free(rb.p);
  /* root the receiver: the key loop allocates (boxing keys, growing the key/index
     arrays), so a freshly-built receiver held only here must survive a mid-build GC */
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", trv);
  /* sort_by!: a frozen receiver raises before the block runs, an empty one
     too, as CRuby's modify check does */
  const char *sb_fcls = sp_streq(k, "Poly") ? "SP_BUILTIN_POLY_ARRAY" : array_frozen_cls(rt);
  if (is_bang && sb_fcls) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, %s);\n", trv, trv, trv, sb_fcls);
  }
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_int _t%d = sp_%sArray_length(_t%d);\n", tn, k, trv);
  /* boxed keys (rooted so they survive later iterations' allocations) + indices */
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_PolyArray *_t%d = sp_PolyArray_new_cap(_t%d); SP_GC_ROOT(_t%d);\n", tkeys, tn, tkeys);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_IntArray *_t%d = sp_IntArray_new_cap(_t%d); SP_GC_ROOT(_t%d);\n", tidx, tn, tidx);
  /* a block that may change the receiver (`a << x` in it) sees what CRuby's
     each does: the elements pushed in the walk are walked too, and the
     answer is made of the values yielded, held as they are yielded */
  int tvals = (!is_bang && subtree_may_change_object(c, body)) ? ++g_tmp : 0;
  if (tvals) {
    emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
    if (sp_streq(k, "Poly") || sp_streq(k, "Int") || sp_streq(k, "Float"))
      buf_printf(g_pre, " _t%d = sp_%sArray_new_cap(_t%d); SP_GC_ROOT(_t%d);\n", tvals, k, tn, tvals);
    else
      buf_printf(g_pre, " _t%d = sp_%sArray_new(); SP_GC_ROOT(_t%d);\n", tvals, k, tvals);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++) {\n", ti, ti, k, trv, ti);
  }
  else {
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) {\n", ti, ti, tn, ti);
  }
  int onum_v = is_numeric_literal_tag(k);
  if (tvals) {
    emit_indent(g_pre, g_indent + 1);
    emit_elem_entry(g_pre, 0, rt, k, "push", onum_v ? "_o" : "");
    buf_printf(g_pre, "(_t%d, sp_%sArray_%s%s(_t%d, _t%d));\n", tvals, k, onum_v ? "oget" : "get",
               onum_v ? "" : typed_elem_store_sfx(rt), trv, ti);
  }
  int np_sb = 0; while (block_param_name(c, block, np_sb)) np_sb++;
  /* a block of any other shape than plain requireds, over elements known
     only at run time, binds the element by the proc distribution */
  if (rr.elem == TY_POLY && block_binds_gathered(c, block)) {
    char vals[128];
    snprintf(vals, sizeof vals, "sp_yielded_args(0, sp_PolyArray_get(_t%d, _t%d))", trv, ti);
    emit_boxed_step_binds(c, block, vals, g_pre, g_indent + 1, 0);
  }
  else if (np_sb >= 2 && rr.elem == TY_POLY && !block_param_is_multi(c, block, 0)) {
    /* 2-param auto-splat: |name, age| over a poly array of sub-arrays. */
    int te = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_RbVal _t%d = sp_PolyArray_get(_t%d, _t%d);\n", te, trv, ti);
    emit_autosplat_params(c, block, np_sb, te, g_indent + 1);
  }
  else if (p0) {
    /* a boxed element into a parameter the analysis typed (the receiver a
       poly array only here, read back from a box) is unboxed */
    Scope *sbs = comp_scope_of(c, block);
    LocalVar *plv = sbs ? scope_local(sbs, p0_orig) : NULL;
    TyKind pt = plv ? plv->type : TY_UNKNOWN;
    Buf src; memset(&src, 0, sizeof src);
    bp_elem_read(c, block, p0_orig, k, trv, ti, &src);
    emit_indent(g_pre, g_indent + 1);
    if (rr.elem == TY_POLY && !ty_is_untyped(pt)) emit_block_param_from_boxed(c, p0, pt, src.p, plv, g_pre);
    /* an object of the narrowed array into a parameter the block's own
       writes left boxed (`i = nil if ...`) is boxed as its class */
    else if (ty_is_obj_array(rt) && pt == TY_POLY) {
      Buf bx; memset(&bx, 0, sizeof bx);
      emit_boxed_text(c, ty_object(ty_obj_array_class(rt)), src.p, &bx);
      buf_printf(g_pre, "lv_%s = %s;\n", p0, bx.p ? bx.p : "sp_box_nil()");
      free(bx.p);
    }
    else buf_printf(g_pre, "lv_%s = %s;\n", p0, src.p);
    free(src.p);
  }
  IterStep st; emit_iter_step_open(c, block, 0, g_indent + 1, &st);
  int save = g_indent; g_indent += 1;
  Buf kb; memset(&kb, 0, sizeof kb);
  /* an Integer or Float key that can be nil is boxed with its nil: the
     comparison then raises CRuby's ArgumentError for it */
  TyKind kot = iter_step_tail_ty(c, &st);
  int ko = oint_kind(kot) && emit_iter_step_tail_o(c, &st, kot, &kb);
  if (!ko && emit_iter_step_tail(c, &st, &kb) == TY_POLY) kt = TY_POLY;
  g_indent = save;
  emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_PolyArray_push(_t%d, ", tkeys);
  if (ko) buf_printf(g_pre, "%s(%s)", oint_box(kot), kb.p ? kb.p : oint_nil(kot));
  else if (kt == TY_POLY) buf_puts(g_pre, kb.p ? kb.p : "sp_box_nil()");
  else { Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, kt, kb.p ? kb.p : "0", &bx); buf_puts(g_pre, bx.p ? bx.p : ""); free(bx.p); }
  buf_puts(g_pre, ");\n"); free(kb.p);
  emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_IntArray_push(_t%d, _t%d);\n", tidx, ti);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  if (tvals) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "_t%d = sp_IntArray_length(_t%d);\n", tn, tidx); }
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_sort_idx_by_poly_run(_t%d->data + _t%d->start, _t%d->data, _t%d, %d);\n",
             tidx, tidx, tkeys, tn, sort_key_may_fail(c, kt, bb[bn - 1]) ? 1 : 0);
  emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
  if (sp_streq(k, "Poly") || sp_streq(k, "Int") || sp_streq(k, "Float"))
    buf_printf(g_pre, " _t%d = sp_%sArray_new_cap(_t%d); SP_GC_ROOT(_t%d);\n", tres, k, tn, tres);
  else
    buf_printf(g_pre, " _t%d = sp_%sArray_new(); SP_GC_ROOT(_t%d);\n", tres, k, tres);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d; _t%d++)\n", tg, tg, tn, tg);
  emit_indent(g_pre, g_indent + 1);
  /* the same elements, reordered: the receiver's nils come along */
  int onum_s = is_numeric_literal_tag(k);
  const char *esfx = onum_s ? "" : typed_elem_store_sfx(rt);   /* (a String Array copies the handles it holds) */
  emit_elem_entry(g_pre, 0, rt, k, "push", onum_s ? "_o" : "");
  buf_printf(g_pre, "(_t%d, sp_%sArray_%s%s(_t%d, sp_IntArray_get(_t%d, _t%d)));\n", tres, k, onum_s ? "oget" : "get", esfx, tvals ? tvals : trv, tidx, tg);
  if (is_bang) {
    /* sort_by!: write the gathered order back through the receiver pointer
       (aliases observe it) and yield the receiver -- CRuby returns self.
       The gather copy is needed anyway: writing in place while reading by
       sorted index would clobber the source. */
    int tw = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d; _t%d++)\n", tw, tw, tn, tw);
    emit_indent(g_pre, g_indent + 1);
    emit_elem_entry(g_pre, 0, rt, k, "set", "");
    buf_printf(g_pre, "(_t%d, _t%d, sp_%sArray_get%s(_t%d, _t%d));\n", trv, tw, k, typed_elem_store_sfx(rt), tres, tw);
    buf_printf(b, "_t%d", trv);
    return 1;
  }
  buf_printf(b, "_t%d", tres);
  return 1;
}

/* Can a program definition answer the `>` or `<` that CRuby's rb_cmpint
   asks a Float or a Rational comparator answer? A Float owns both, so only
   a reopened Float or a module the program puts ahead of its methods can.
   A Rational takes them from Comparable (or a Numeric reopened with them),
   and Comparable calls Rational's own <=>. So a `>` or `<` of Rational,
   Numeric, Comparable or of any module (it may be mixed into Numeric), or
   a `<=>` of Rational itself, can. A `>` of an unrelated class (a
   vector's) cannot. */
static int cmp_sign_ops_overridden(Compiler *c, TyKind t) {
  static const char *const ops[] = { ">", "<" };
  static const char *const rat_holders[] = { "Rational", "Numeric", "Comparable" };
  if (t == TY_RATIONAL && cplan_builtin_overridden(c, "Rational", "<=>")) return 1;
  for (int o = 0; o < 2; o++) {
    if (t == TY_FLOAT) {
      if (cplan_builtin_overridden(c, "Float", ops[o])) return 1;
      continue;
    }
    for (int h = 0; h < 3; h++)
      if (cplan_builtin_overridden(c, rat_holders[h], ops[o])) return 1;
    int n = 0;
    const PolyCand *p = comp_poly_candidates(c, ops[o], &n);
    for (int i = 0; i < n; i++)
      if ((p[i].mi >= 0 || p[i].rdcls >= 0) && comp_class_is_module(c, &c->classes[p[i].cls])) return 1;
  }
  return 0;
}
/* A comparator block's typed answer that is not an Integer but still has
   a sign: CRuby's rb_cmpint reads a Bignum by it, and asks a Float or a
   Rational `> 0` and `< 0`. When a program method may answer those calls,
   the sign is not read for a Float or a Rational. */
static int cmp_ans_by_sign(Compiler *c, TyKind t) {
  if (t == TY_BIGINT) return 1;
  if (t != TY_FLOAT && t != TY_RATIONAL) return 0;
  return !cmp_sign_ops_overridden(c, t);
}

/* Is the comparator block's tail `tail` a call with no value of its own
   (cmp_ty TY_UNKNOWN or TY_VOID): a `raise`, a `throw`, a call of a method
   the element lacks (`&:nope` becomes `{ |a, b| a.nope(b) }`)? It is taken
   as a boxed answer, so the block runs and raises for the first pair.
   Standing down let the blockless sort, min or max run, and the block and
   its exception vanished. A `break` or `return` tail leaves the block
   with no answer either (`xs.min { |a, b| break 9 }` answers 9), and is
   taken the same way. */
static int cmp_tail_answers_nothing(Compiler *c, int tail, TyKind cmp_ty, int cmp_boxed) {
  const NodeTable *nt = c->nt;
  if (cmp_boxed || (!ty_is_unknown_or_void(cmp_ty))) return 0;
  if (tail < 0) return 0;
  /* `x.tap { }` answers x: the call it is on decides (`a.nope(b).tap { }`) */
  for (int n = 0; n < 8 && nt_kind(nt, tail) == NK_CallNode && nt_ref(nt, tail, "receiver") >= 0 &&
                  sp_streq(nt_str(nt, tail, "name"), "tap"); n++)
    tail = nt_ref(nt, tail, "receiver");
  NodeKind tk = nt_kind(nt, tail);
  /* (a call with a block too: `a.nope(b).tap { }` has no value of its own either) */
  return tk == NK_CallNode || tk == NK_BreakNode || tk == NK_ReturnNode;
}

/* The sign a sort, min or max comparator block answers for elements `ea`
   and `eb` (C texts of type `et`), from the C answer `ans` of type `cmp_ty`, `boxed` when it is a boxed value.
   A nil answer says the two do not compare, which CRuby reports as
   "comparison of A with b failed" (rb_cmpint): a boxed answer is tested by
   sp_poly_cmp_ans; an Integer answer arrives plain (a nil it could be was
   raised at its coercion), and is the sign as it is. */
static void emit_cmp_block_sign(Compiler *c, int tail, TyKind cmp_ty, int boxed, const char *ans,
                                TyKind et, const char *ea, const char *eb, Buf *out) {
  (void)tail;
  if (!boxed && cmp_ty == TY_INT) { buf_printf(out, "(%s)", ans); return; }
  /* a Float, Rational or Bignum answer counts by its sign: it is boxed
     and read as a boxed answer is */
  Buf bans; memset(&bans, 0, sizeof bans);
  if (!boxed) { emit_boxed_text(c, cmp_ty, ans, &bans); ans = bans.p ? bans.p : "sp_box_nil()"; }
  Buf ba; memset(&ba, 0, sizeof ba); emit_boxed_text(c, et, ea, &ba);
  Buf bb; memset(&bb, 0, sizeof bb); emit_boxed_text(c, et, eb, &bb);
  /* an Integer answer that can be nil arrives as its oint (cmp_ty
     TY_INT, `boxed` 2): the sign as it is, and the failure only on nil,
     where the two elements are boxed for its message */
  if (boxed == 2 && cmp_ty == TY_INT) {
    int tr = ++g_tmp;
    buf_printf(out, "({ sp_oint _t%d = %s; SP_UNLIKELY(_t%d.nil) ? sp_poly_cmp_ans(sp_box_nil(), %s, %s) : _t%d.v; })",
               tr, ans, tr, ba.p ? ba.p : "sp_box_nil()", bb.p ? bb.p : "sp_box_nil()", tr);
  }
  else buf_printf(out, "sp_poly_cmp_ans(%s, %s, %s)", ans, ba.p ? ba.p : "sp_box_nil()", bb.p ? bb.p : "sp_box_nil()");
  free(ba.p); free(bb.p); free(bans.p);
}

/* Resolve a two-arg comparator block's return shape (`sort`, `sort!`, `min`,
   `max`, `minmax`): boxed when the answer may be nil, raises at the tail, or
   uses `next` with a non-int sign type. Returns 0 if the block cannot lower
   inline. */
static int cmp_block_shape(Compiler *c, int block, int bn, const int *bb,
                           TyKind *out_ty, int *out_boxed, int *out_nil) {
  if (bn < 1 && nt_kind(c->nt, block) != NK_BlockNode) return 0;
  TyKind cmp_ty = TY_NIL;
  int cmp_boxed = 0;
  if (bn > 0) { Repr cmp_r = repr_of(c, bb[bn - 1]); cmp_ty = cmp_r.as_ty; cmp_boxed = cmp_r.kind == RK_BOXED; }
  int nil_cmp = !cmp_boxed && (cmp_ty == TY_NIL || bv_value_may_be_nil(c, block, cmp_ty));
  /* a Float, Rational or Bignum answer counts by its sign; one whose
     block has a `next` is boxed, as the next's value can be of another
     kind than the tail's */
  if (!nil_cmp && !cmp_boxed && cmp_ans_by_sign(c, cmp_ty) && iter_step_needs_frame(c, block)) nil_cmp = 1;
  if (cmp_tail_answers_nothing(c, bn > 0 ? bb[bn - 1] : -1, cmp_ty, cmp_boxed)) nil_cmp = 1;
  if (nil_cmp) cmp_boxed = 1;
  /* any other answer, a String, a Symbol, an Array, true, is asked `> 0`
     and `< 0` as rb_cmpint asks it (sp_poly_cmp_ans), which raises for
     those: boxed, as a Float answer is. Standing down let the blockless
     sort, min or max answer the natural order. */
  else if (cmp_ty != TY_INT && !cmp_boxed && !cmp_ans_by_sign(c, cmp_ty) && ty_is_unknown_or_void(cmp_ty)) return 0;
  *out_ty = cmp_ty;
  *out_boxed = cmp_boxed;
  *out_nil = nil_cmp;
  return 1;
}

/* sort { |a, b| a <=> b } as an expression: stable bubble sort of a copy,
   ordered by the comparator block (which yields the <=> sign). Returns 1 if
   handled. */
int emit_sort_cmp_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  int is_bang = sp_streq(name, "sort!");
  if (!sp_streq(name, "sort") && !is_bang) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  /* Hash#sort { |x, y| ... }: sort the [key, value] pair list (a poly array).
     sort! is not valid on a Hash, so only the non-bang form applies. */
  int hash_sort = ty_is_hash(rt) && !is_bang;
  /* an Array of one class (narrow_object_arrays) is an sp_PtrArray whose
     elements the comparator takes as the class's pointers */
  int objs = ty_is_obj_array(rt);
  if (!ty_is_array(rt) && !hash_sort && !objs) return 0;
  const char *k = hash_sort ? "Poly" : objs ? "Ptr" : (rr.elem == TY_POLY) ? "Poly" : array_kind(rt);
  if (!k) return 0;
  TyKind et = hash_sort ? TY_POLY : objs ? ty_object(ty_obj_array_class(rt)) : rr.elem;
  const char *hn = hash_sort ? ty_hash_cname(rt) : NULL;
  TyKind eff_rt = hash_sort ? TY_POLY_ARRAY : rt;
  /* A comparator block of fewer than two parameters still runs: CRuby hands
     it the first of the two values, or none. Standing down here let the
     blockless arm run without it, and the block vanished from the C. */
  const char *p0 = block_param_name(c, block, 0);
  const char *p1 = block_param_name(c, block, 1);
  if (p0) p0 = rename_local(p0);
  if (p1) p1 = rename_local(p1);
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  /* the comparator answers the <=> sign; a boxed answer -- a poly element, or
     a user <=> anywhere in the program -- is unwrapped (#3622). One that is
     always nil (`{ nil }`, an empty block) is taken boxed, and raises for the
     first pair; a block argument (`&:<=>`) has no body here, and a later arm
     takes it. */
  TyKind cmp_ty = TY_NIL;
  int cmp_boxed = 0, nil_cmp = 0;
  if (!cmp_block_shape(c, block, bn, bb, &cmp_ty, &cmp_boxed, &nil_cmp)) return 0;
  /* an element parameter holding its nil (an Integer array with nils):
     the elements move as oints, and their nil bits with them */
  /* The loop declares renamed C locals, but the parameter slots belong
     to the original names even in a spliced yielding method. */
  ArmBinding binding = comparator_binding(c, block, et);
  LocalVar *slv0 = binding.slot[0], *slv1 = binding.slot[1];
  int ono = !hash_sort && (repr_slot_kind_as(c, slv0, et) == RK_OPT || repr_slot_kind_as(c, slv1, et) == RK_OPT);
  const char *sf = ono ? "oset" : "set";
  int trv = ++g_tmp, tr = ++g_tmp, tn = ++g_tmp, ti = ++g_tmp, tj = ++g_tmp, ta = ++g_tmp, tb = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  if (hash_sort) emit_hash_pairs_expr(c, recv, rt, hn, &rb);
  else emit_expr(c, recv, &rb);
  rt = eff_rt;
  emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre); buf_printf(g_pre, " _t%d = ", trv); buf_puts(g_pre, rb.p ? rb.p : ""); buf_puts(g_pre, ";\n"); free(rb.p);
  if (!is_bang) {
    emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
    buf_printf(g_pre, " _t%d = sp_%sArray_slice(_t%d, 0, sp_%sArray_length(_t%d));\n", tr, k, trv, k, trv);
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tr);
  }
else {
    emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
    buf_printf(g_pre, " _t%d = _t%d;\n", tr, trv);  /* sort! operates on self */
    /* rooted like the copy the non-bang arm sorts: the comparator below is
       user code, and the array it sorts in place has no other holder when
       the receiver was a temporary */
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tr);
  }
  /* Bottom-up merge sort: stable, and O(n log n) comparisons. (A bubble sort
     with the comparator inlined was quadratic -- a 40K-element sort took five
     seconds.) The scratch buffer only ever holds elements the array still
     holds too, so a collection during the comparator cannot lose one. */
  int tw = ++g_tmp, tlo = ++g_tmp, tmid = ++g_tmp, thi = ++g_tmp, to = ++g_tmp, tbuf = ++g_tmp, tc = ++g_tmp;
  Buf ect; memset(&ect, 0, sizeof ect);
  /* a String Array's elements go through the merge as the handles it holds (the scratch buffer and
     the write-back), the bytes only where the comparator compares them */
  int hold = !ono && typed_elem_is_handle(rt);
  if (ono) buf_puts(&ect, oint_ctype(et)); else if (hold) buf_puts(&ect, "sp_strelem"); else emit_ctype(c, et, &ect);
  const char *ecs = ect.p ? ect.p : "sp_int";
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_int _t%d = sp_%sArray_length(_t%d);\n", tn, k, tr);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "%s *_t%d = _t%d > 1 ? (%s *)malloc(sizeof(%s) * (size_t)_t%d) : NULL;\n", ecs, tbuf, tn, ecs, ecs, tn);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 1; _t%d && _t%d < _t%d; _t%d *= 2)\n", tw, tbuf, tw, tn, tw);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d; _t%d += 2 * _t%d) {\n", tlo, tlo, tn, tlo, tw);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "sp_int _t%d = _t%d + _t%d; if (_t%d > _t%d) _t%d = _t%d;\n", tmid, tlo, tw, tmid, tn, tmid, tn);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "sp_int _t%d = _t%d + 2 * _t%d; if (_t%d > _t%d) _t%d = _t%d;\n", thi, tlo, tw, thi, tn, thi, tn);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "if (_t%d >= _t%d) continue;\n", tmid, thi);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "sp_int _t%d = _t%d, _t%d = _t%d, _t%d = _t%d;\n", ti, tlo, tj, tmid, to, tlo);
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "while (_t%d < _t%d && _t%d < _t%d) {\n", ti, tmid, tj, thi);
  { char rd[96];
    fold_elem_getf(rd, sizeof rd, ono, hold, rt, k, tr, "_t%d", ti);
    emit_indent(g_pre, g_indent + 3); buf_printf(g_pre, "%s _t%d = %s;\n", ecs, ta, rd);
    fold_elem_getf(rd, sizeof rd, ono, hold, rt, k, tr, "_t%d", tj);
    emit_indent(g_pre, g_indent + 3); buf_printf(g_pre, "%s _t%d = %s;\n", ecs, tb, rd); }
  /* (one representation: a String element's parameter is its handle, so
     a change through it, `a << "!"`, reaches the element) */
  int pet_h = (et == TY_STRING);
  int fold_view = view_push_binding(c, block, &binding, bb, bn);
  int save = g_indent; g_indent += 3;
  /* Shadow the outer (possibly poly) block params with et-typed locals */
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "{\n"); g_indent++;
  emit_indent(g_pre, g_indent);
  for (int pi = 0; pi < 2; pi++) {
    const char *pn = pi ? p1 : p0;
    LocalVar *plv = pi ? slv1 : slv0;
    if (!pn) continue;
    /* a parameter whose slot holds its nil (one an inlined frame declares
       ahead of its binding) is shadowed as that slot, the body reading it
       so: a plain element is lifted into it */
    int pto = slot_is_oint(plv);
    if (pto) buf_puts(g_pre, oint_ctype(et)); else emit_repr_ctype(c, repr_rendered(c, et, pet_h), g_pre);
    if (ono && !pto) buf_printf(g_pre, " lv_%s = %s(_t%d); ", pn, oint_arg(et), pi ? tb : ta);
    else if (!ono && pto) buf_printf(g_pre, " lv_%s = %s(_t%d); ", pn, oint_of(et), pi ? tb : ta);
    else if (hold) buf_printf(g_pre, " lv_%s = _t%d; ", pn, pi ? tb : ta);
    else if (pet_h) buf_printf(g_pre, " lv_%s = sp_strface_h_bytes(_t%d); ", pn, pi ? tb : ta);
    else buf_printf(g_pre, " lv_%s = _t%d; ", pn, pi ? tb : ta);
  }
  buf_puts(g_pre, "\n");
  /* an Integer answer that can be nil stays unboxed, as its oint */
  int ans_o = nil_cmp && cmp_ty == TY_INT;
  IterStep st; emit_iter_step_open(c, block, nil_cmp && !ans_o, g_indent, &st);
  Buf cb; memset(&cb, 0, sizeof cb);
  if (ans_o && !emit_iter_step_tail_o(c, &st, TY_INT, &cb)) { ans_o = 0; cmp_boxed = emit_iter_step_tail(c, &st, &cb) == TY_POLY; }
  else if (!ans_o) {
    /* the tail as emitted, with the parameters pinned to the element type:
       a tail read boxed before the pin can come out as a plain value, and
       a plain one comes out boxed where a `next` of another kind shares
       the step's slot with it */
    TyKind at = emit_iter_step_tail(c, &st, &cb);
    if (cmp_boxed && !ty_is_untyped(at)) { cmp_boxed = 0; cmp_ty = at; }
    else if (!cmp_boxed && at == TY_POLY) cmp_boxed = 1;
  }
  emit_indent(g_pre, g_indent);
  /* take from the left on a tie, so equal elements keep their order */
  char ea[48], eb[48];
  if (ono) {
    snprintf(ea, sizeof ea, "%s(_t%d)", et == TY_FLOAT ? "sp_box_ofloat" : "sp_box_oint", ta);
    snprintf(eb, sizeof eb, "%s(_t%d)", et == TY_FLOAT ? "sp_box_ofloat" : "sp_box_oint", tb);
  }
  else if (hold) { snprintf(ea, sizeof ea, "SP_SEB(_t%d)", ta); snprintf(eb, sizeof eb, "SP_SEB(_t%d)", tb); }
  else { snprintf(ea, sizeof ea, "_t%d", ta); snprintf(eb, sizeof eb, "_t%d", tb); }
  Buf sg; memset(&sg, 0, sizeof sg);
  emit_cmp_block_sign(c, bn > 0 ? bb[bn - 1] : -1, cmp_ty, ans_o ? 2 : cmp_boxed, cb.p ? cb.p : "sp_box_nil()", ono ? TY_POLY : et, ea, eb, &sg);
  buf_printf(g_pre, "sp_int _t%d = %s;\n", tc, sg.p);
  free(sg.p);
  free(cb.p);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (_t%d > 0) { _t%d[_t%d++] = _t%d; _t%d++; }\nelse { _t%d[_t%d++] = _t%d; _t%d++; }\n",
             tc, tbuf, to, tb, tj, tbuf, to, ta, ti);
  g_indent--; g_indent = save;
  emit_indent(g_pre, g_indent + 3); buf_puts(g_pre, "}\n");
  /* A forwarded block can also be emitted for another iteration (#12853). */
  if (fold_view >= 0) view_pop(c, fold_view);
  emit_indent(g_pre, g_indent + 2); buf_puts(g_pre, "}\n");   /* while merge */
  emit_indent(g_pre, g_indent + 2);
  { char rd[96];
    fold_elem_getf(rd, sizeof rd, ono, hold, rt, k, tr, "_t%d++", ti);
    buf_printf(g_pre, "while (_t%d < _t%d) _t%d[_t%d++] = %s;\n", ti, tmid, tbuf, to, rd);
    emit_indent(g_pre, g_indent + 2);
    fold_elem_getf(rd, sizeof rd, ono, hold, rt, k, tr, "_t%d++", tj);
    buf_printf(g_pre, "while (_t%d < _t%d) _t%d[_t%d++] = %s;\n", tj, thi, tbuf, to, rd); }
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "for (sp_int _q = _t%d; _q < _t%d; _q++) ", tlo, thi);
  emit_elem_entry(g_pre, 0, hold ? rt : TY_UNKNOWN, k, sf, "");
  buf_printf(g_pre, "(_t%d, _q, _t%d[_q]);\n", tr, tbuf);
  emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");   /* for lo */
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "free(_t%d);\n", tbuf);
  free(ect.p);
  buf_printf(b, "_t%d", tr);
  return 1;
}

/* min / max { |a, b| a <=> b } as an expression: a single scan tracking the
   extreme under the comparator block. minmax's own block form is written in
   Ruby (builtins/enumerable.rb): every receiver desugar_builtin_enum_calls
   accepts (Array, Hash, an Enumerable includer, and a Range even though its
   BLOCKLESS form stays here, since a custom comparator forces an each-walk
   CRuby's own Range#minmax cannot avoid either) is rewritten to a generic
   clone before codegen ever sees a "minmax" node. Returns 1 if handled. */
int emit_minmax_cmp_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  int is_min = sp_streq(name, "min"), is_max = sp_streq(name, "max");
  if (!is_min && !is_max) return 0;
  /* This lowers only the no-argument comparator form (one extreme element).
     `min(n)`/`max(n)` with a block takes the n extremes by the comparator and
     is not lowered; let it fall through to a clean reject rather than emitting
     a single-element scalar that silently ignores n. */
  int mm_args = nt_ref(nt, id, "arguments");
  if (mm_args >= 0) { int mm_argc = 0; nt_arr(nt, mm_args, "arguments", &mm_argc); if (mm_argc > 0) return 0; }
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  Repr rr = repr_of(c, recv);   /* cache read: the mirror override below must stick */
  TyKind rt = rr.as_ty;
  /* a hash receiver rides the pair-array redispatch: materialize the [k, v]
     pairs and re-enter with the receiver overridden (same mirror pattern as
     the emit_range_call tail) */
  if (ty_is_hash(rt) && hash_enum_redispatch(c, id) && g_argov.n < MAX_ARG_OVERRIDE) {
    int ta = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_boxed(c, recv, &rb);
    emit_indent(g_pre, g_indent);
    emit_root_ptrf(g_pre, "sp_PolyArray", ta, "\n", "sp_enum_items_from(%s)", rb.p ? rb.p : "sp_box_nil()");
    free(rb.p);
    ViewMark v = view_bind_typed_temp(c, recv, ta, TY_POLY_ARRAY);
    int handled = emit_minmax_cmp_expr(c, id, b);
    view_unwind(v);
    return handled;
  }
  /* a range receiver materializes to its int array once and re-enters with
     the receiver overridden, so the comparator loop below serves it */
  if (rt == TY_RANGE && g_argov.n < MAX_ARG_OVERRIDE) {
    int ta = ++g_tmp, tr = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    emit_indent(g_pre, g_indent);
    /* (an open Range is CRuby's RangeError before the array is made) */
    buf_printf(g_pre, "sp_IntArray *_t%d = ({ sp_Range _t%d = %s; sp_range_minmax_blk_check(_t%d, %d); sp_range_to_ia(_t%d); }); SP_GC_ROOT(_t%d);\n",
               ta, tr, rb.p ? rb.p : "", tr, is_max ? 1 : 0, tr, ta);
    free(rb.p);
    ViewMark v = view_bind_typed_temp(c, recv, ta, TY_INT_ARRAY);
    int handled = emit_minmax_cmp_expr(c, id, b);
    view_unwind(v);
    return handled;
  }
  /* an Array of one class (narrow_object_arrays) is an sp_PtrArray whose
     elements the comparator takes as the class's pointers, as sort's does */
  int objs = ty_is_obj_array(rt);
  if (!ty_is_array(rt) && !objs) return 0;
  const char *k = objs ? "Ptr" : (rr.elem == TY_POLY) ? "Poly" : array_kind(rt);
  if (!k) return 0;
  TyKind et = objs ? ty_object(ty_obj_array_class(rt)) : rr.elem;
  /* A comparator block of fewer than two parameters still runs: CRuby hands
     it the first of the two values, or none. Standing down here let the
     blockless arm run without it, and the block vanished from the C. */
  const char *p0 = block_param_name(c, block, 0);
  const char *p1 = block_param_name(c, block, 1);
  if (p0) p0 = rename_local(p0);
  if (p1) p1 = rename_local(p1);
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  /* the comparator answers the <=> sign; a boxed answer -- a poly element, or
     a user <=> anywhere in the program -- is unwrapped (#3622). One that is
     always nil is taken boxed, and raises for the first pair; a block
     argument has no body here, and a later arm takes it. */
  TyKind cmp_ty = TY_NIL;
  int cmp_boxed = 0, nil_cmp = 0;
  if (!cmp_block_shape(c, block, bn, bb, &cmp_ty, &cmp_boxed, &nil_cmp)) return 0;
  int trv = ++g_tmp, tn = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp, te = ++g_tmp;
  ArmBinding binding = comparator_binding(c, block, et);
  LocalVar *lv_p0 = binding.slot[0], *lv_p1 = binding.slot[1];
  /* an element parameter holding its nil (an Integer array with nils):
     the elements move as oints, and their nil bits with them */
  int ono = repr_slot_kind_as(c, lv_p0, et) == RK_OPT || repr_slot_kind_as(c, lv_p1, et) == RK_OPT;
  int hold = !ono && typed_elem_is_handle(rt);
  Buf ect; memset(&ect, 0, sizeof ect);
  if (ono) buf_puts(&ect, oint_ctype(et)); else emit_repr_ctype(c, repr_rendered(c, et, hold), &ect);
  const char *ecs = ect.p ? ect.p : "sp_int";
  /* Evaluate the receiver once. The initial length decides only whether
     there is a first element and hence a result. */
  emit_pre_rooted_recv(c, recv, rt, trv);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_int _t%d = sp_%sArray_length(_t%d);\n", tn, k, trv);
  /* An empty comparator reduction returns nil: a number's answer below
     carries that case beside the value. */
  emit_indent(g_pre, g_indent);
  char first_rd[96]; fold_elem_getf(first_rd, sizeof first_rd, ono, hold, rt, k, trv, "0");
  buf_printf(g_pre, "%s _t%d = _t%d > 0 ? %s : %s;", ecs, tacc, tn, first_rd,
             ono ? oint_nil(et) : et == TY_INT ? "0" : et == TY_FLOAT ? "SP_FLT(0.0)" :
             et == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, et));
  /* The comparator can remove either operand before allocating.
     Root both in the enclosing frame, once for the whole walk. */
  int rooted = emit_operand_root(c, et, hold, tacc, g_pre);
  if (rooted) {
    buf_printf(g_pre, " %s _t%d = _t%d;", ecs, te, tacc);
    emit_operand_root(c, et, hold, te, g_pre);
  }
  buf_puts(g_pre, "\n");
  /* As in Array#each, the next index is tested against the live length. */
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 1; _t%d < sp_%sArray_length(_t%d); _t%d++) {\n", ti, ti, k, trv, ti);
  char rd[96]; fold_elem_getf(rd, sizeof rd, ono, hold, rt, k, trv, "_t%d", ti);
  emit_indent(g_pre, g_indent + 1);
  if (!rooted) buf_printf(g_pre, "%s ", ecs);
  buf_printf(g_pre, "_t%d = %s;\n", te, rd);
  int fold_view = view_push_binding(c, block, &binding, bb, bn);
  int save = g_indent; g_indent++;
  /* Open C shadow scope with et-typed block param vars */
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "{\n"); g_indent++;
  emit_indent(g_pre, g_indent);
  for (int pi = 0; pi < 2; pi++) {
    const char *pn = pi ? p1 : p0;
    if (!pn) continue;
    int pto = ono && slot_is_oint(pi ? lv_p1 : lv_p0);
    if (pto) buf_puts(g_pre, oint_ctype(et)); else emit_repr_ctype(c, repr_rendered(c, et, hold), g_pre);
    if (ono && !pto) buf_printf(g_pre, " lv_%s = %s(_t%d);%s", pn, oint_arg(et), pi ? tacc : te, pi ? "" : " ");
    else buf_printf(g_pre, " lv_%s = _t%d;%s", pn, pi ? tacc : te, pi ? "" : " ");
  }
  buf_puts(g_pre, "\n");
  /* an Integer answer that can be nil stays unboxed, as its oint */
  int ans_o = nil_cmp && cmp_ty == TY_INT;
  IterStep st; emit_iter_step_open(c, block, nil_cmp && !ans_o, g_indent, &st);
  Buf cm; memset(&cm, 0, sizeof cm);
  if (ans_o && !emit_iter_step_tail_o(c, &st, TY_INT, &cm)) { ans_o = 0; cmp_boxed = emit_iter_step_tail(c, &st, &cm) == TY_POLY; }
  else if (!ans_o) {
    /* the tail as emitted, with the parameters pinned to the element type:
       a tail read boxed before the pin can come out as a plain value, and
       a plain one comes out boxed where a `next` of another kind shares
       the step's slot with it */
    TyKind at = emit_iter_step_tail(c, &st, &cm);
    if (cmp_boxed && !ty_is_untyped(at)) { cmp_boxed = 0; cmp_ty = at; }
    else if (!cmp_boxed && at == TY_POLY) cmp_boxed = 1;
  }
  g_indent--;
  emit_indent(g_pre, g_indent);
  char ea[48], eb[48];
  if (ono) {
    snprintf(ea, sizeof ea, "%s(_t%d)", oint_box(et), te);
    snprintf(eb, sizeof eb, "%s(_t%d)", oint_box(et), tacc);
  }
  else if (hold) {
    snprintf(ea, sizeof ea, "SP_SEB(_t%d)", te);
    snprintf(eb, sizeof eb, "SP_SEB(_t%d)", tacc);
  }
  else {
    snprintf(ea, sizeof ea, "_t%d", te);
    snprintf(eb, sizeof eb, "_t%d", tacc);
  }
  Buf sg; memset(&sg, 0, sizeof sg);
  emit_cmp_block_sign(c, bn > 0 ? bb[bn - 1] : -1, cmp_ty, ans_o ? 2 : cmp_boxed, cm.p ? cm.p : "sp_box_nil()", ono ? TY_POLY : et, ea, eb, &sg);
  buf_printf(g_pre, "if (%s %c 0) _t%d = _t%d;\n", sg.p, is_min ? '<' : '>', tacc, te);
  free(sg.p);
  free(cm.p);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  if (fold_view >= 0) view_pop(c, fold_view);
  g_indent = save;
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  free(ect.p);
  if (ono) buf_printf(b, repr_opt_producer(c, id) ? "%s_t%d" : "%s(_t%d)", repr_opt_producer(c, id) ? "" : oint_arg(et), tacc);
  else if (hold && !native_handle_wanted(c, id)) buf_printf(b, "sp_strbuf_read(_t%d)", tacc);
  else if (rooted) emit_rooted_pre_result(b, tacc);
  else emit_seedless_fold_answer(c, id, oint_kind(et) ? et : TY_UNKNOWN, tn, tacc, b);
  return 1;
}


/* Emit a block body so its Ruby value lands in the already-declared C lvalue
   `dest`. Interior or tail `next <v>` assign `dest` (boxing when want_poly)
   then `continue`; a plain tail expression assigns `dest`. The caller declares
   `dest`, owns the surrounding loop, and consumes `dest` afterwards (push it for
   map, test its truthiness for select). Emits into g_pre at `indent`. This is
   the shared substrate that makes `next <value>` work inside a collecting
   block instead of dropping the value. */
static void emit_block_value_into_inner(Compiler *c, int block, const char *dest, int want_poly, BvDest bv, int indent);
void emit_block_value_into(Compiler *c, int block, const char *dest,
                           int want_poly, BvDest bv, int indent) {
  /* (a builtin iterator's step, whose pass may be long, polls first:
     emit_step_polls; as does a block run once, `tap`'s, where one poll is
     harmless) */
  emit_step_polls(c, block >= 0 ? nt_ref(c->nt, block, "body") : -1, g_pre, indent);
  emit_block_value_into_inner(c, block, dest, want_poly, bv, indent);
}
static void emit_block_value_into_inner(Compiler *c, int block, const char *dest,
                                        int want_poly, BvDest bv, int indent) {
  const NodeTable *nt = c->nt;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  CgLoopState sv_loop = g_cg.loop;
  g_cg.loop.exc_base = g_cg.fn.exc_frame_depth; g_cg.loop.rescue_base = g_cg.fn.rescue_save_depth;
  g_cg.loop.ensure_base = g_cg.fn.ensure_depth;
  g_cg.loop.next_var = dest; g_cg.loop.res_poly = want_poly;
  TyKind dest_ty = bv.ty;
  int dest_h = bv.handle;
  int dest_oint = bv.oint;
  g_cg.loop.next_oint = 0;
  g_cg.loop.next_ty = TY_UNKNOWN; g_cg.loop.next_handle = 0;
  if (!want_poly && bn > 0) {
    TyKind dt = dest_ty != TY_UNKNOWN ? dest_ty : repr_as_ty(c, bb[bn - 1]);
    if (ty_is_array(dt) || ty_is_hash(dt) || dt == TY_BOOL ||
        ((dt == TY_SYMBOL || dt == TY_NIL) && next_value_emitted_boxed(c, body))) g_cg.loop.next_ty = dt;
    /* (one representation: a `next` into a handle slot adopts its value, and
       one into a slot its caller declared as the bytes face stores the bytes) */
    else if (ty_is_string(dt)) { g_cg.loop.next_ty = dt; g_cg.loop.next_handle = dest_h; }
    /* an Integer or Float slot: a `next v` stores its plain value, or its
       oint where the caller declared the slot as one (dest_oint) */
    else if (ty_is_int_or_float(dt)) { g_cg.loop.next_ty = dt; g_cg.loop.next_oint = dest_oint; }
  }
  g_cg.loop.c_depth++;   /* the do{}while(0) wrapper makes `continue` valid */
  int sd = g_indent;
  /* Wrap the body in do{}while(0): an interior or tail `next <v>` assigns
     `dest` (via g_ie_next_var) then emits `continue`, which against while(0)
     exits this wrapper and falls through to the caller's collection rather
     than skipping it (a bare `continue` of the host loop would drop the
     value). Bodies without a next still run once -- the wrapper is free. */
  emit_indent(g_pre, indent); buf_puts(g_pre, "do {\n");
  int bi = indent + 1; g_indent = bi;
  /* fresh block-locals on every invocation (this path bypasses emit_stmts) */
  emit_block_locals_reset(c, block, g_pre, bi);
  int rd_lbl = emit_iter_step_stmts(c, body, g_pre, bi, NULL);
  if (bn > 0) {
    int tail = bb[bn - 1];
    NodeKind tk = nt_kind(nt, tail);
    /* a control-flow tail (next/break/return/redo) is emitted as a statement;
       its own lowering writes `dest` where it carries a value. So is one
       whose value never comes (`(c and next 9; throw :t)`): a throw's C value
       is a boxed nil, which a typed `dest` does not take. */
    int is_cf = nt_is_jump(nt, tail) || (tk == NK_BeginNode && begin_diverges(c, tail)) ||
                (repr_as_ty(c, tail) == TY_UNKNOWN && block_tail_leaves(c, tail)) ||
                cplan_diverges(c, tail, g_cg.self.ie_class_id, g_cg.self.emitting_class_id);
    if (is_cf) emit_stmt(c, tail, g_pre, bi);
    else {
      /* Emit the value into its own buffer so the tail's own preludes (e.g. a
         nested map's loop) flow to g_pre ahead of the assignment line rather
         than splicing into it. */
      if (g_debug) emit_line_directive(c, tail, g_pre);
      Repr tr = repr_of(c, tail);
      TyKind tt = tr.as_ty;
      Buf vb; memset(&vb, 0, sizeof vb);
      /* a typed-array tail into the poly-array slot a `next` arm widened */
      const char *apf = (g_cg.loop.next_ty == TY_POLY_ARRAY && tr.elem != TY_POLY) ? array_to_poly_fn(tt) : NULL;
      if (want_poly && tr.kind != RK_BOXED) emit_boxed(c, tail, &vb);
      /* a `then` read as the shared handle (emit_tap_then_expr): the tail's */
      else if (dest_h) {
        emit_strbuf_handle_of(c, tail, &vb);
      }
      else if (g_cg.loop.next_ty == TY_STRING && tr.kind == RK_BOXED) { buf_puts(&vb, "sp_strface_b_box("); emit_expr(c, tail, &vb); buf_puts(&vb, ")"); }
      else if (apf) { buf_printf(&vb, "%s(", apf); emit_expr(c, tail, &vb); buf_puts(&vb, ")"); }
      else if (dest_oint && oint_kind(g_cg.loop.next_ty)) emit_oint_expr(c, tail, g_cg.loop.next_ty, &vb);
      else emit_expr(c, tail, &vb);
      emit_indent(g_pre, bi);
      buf_printf(g_pre, "%s = %s;\n", dest, vb.p ? vb.p : "");
      free(vb.p);
    }
  }
  if (rd_lbl) g_cg.fn.redo_depth--;
  g_indent = sd;
  emit_indent(g_pre, indent); buf_puts(g_pre, "} while (0);\n");
  g_cg.loop = sv_loop;
}

/* Element off of the row at _t<ti> of a fused each_slice / each_cons
   chain's array _t<ta> of kind k, as block parameter pn takes it. A boxed
   row into a scalar parameter is unboxed, an oint parameter keeping its nil:
   under --int-overflow=promote the row is boxed while the parameter keeps
   its element type, and the plain assignment did not build (as
   emit_row_param_bind). An Integer or Float row's element keeps its nil
   into an oint parameter or a box. */
static void row_elem_for_param(Compiler *c, int block, const char *pn, const char *k,
                               int ta, int ti, int off, Buf *out) {
  Scope *sc = comp_scope_of(c, block);
  LocalVar *lv = sc ? scope_local(sc, pn) : NULL;
  int num = sp_streq(k, "Int") || sp_streq(k, "Float");
  int oget = num && lv && (lv->type == TY_POLY || (oint_kind(lv->type) && slot_is_oint(lv)));
  char acc[96]; snprintf(acc, sizeof acc, "sp_%sArray_%s(_t%d, _t%d + %d)", k, oget ? "oget" : "get", ta, ti, off);
  if (lv && sp_streq(k, "Poly") && (ty_is_int_or_float(lv->type)))
    flatmap_coerce_from_poly(lv->type, 0, slot_is_oint(lv), acc, out);
  else if (oget && lv->type == TY_POLY) buf_printf(out, "%s(%s)", oint_box(sp_streq(k, "Int") ? TY_INT : TY_FLOAT), acc);
  /* (one representation: a String element into the parameter's face) */
  else if (lv && sp_streq(k, "Str") && ty_is_string(repr_of_slot(c, lv).as_ty)) {
    int dh = repr_of_slot(c, lv).handle;
    buf_printf(out, "%ssp_StrArray_get_e(_t%d, _t%d + %d)%s", str_handle_face_open(dh), ta, ti, off, str_handle_face_close(dh));
  }
  else buf_puts(out, acc);
}

/* map/select/reject/filter as an expression: build a result array via a
   loop emitted into the statement prelude; the expression value is the
   temp array. Returns 1 if handled. */
int emit_collect_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = nt_ref(nt, id, "block");
  if (block < 0) return 0;
  /* `arr.map(&blk)` inside `def m(&blk)`: a BlockArgumentNode that forwards
     the current method's block param maps over the caller's (already-inlined)
     literal block rather than treating it as an empty (nil-producing) block.
     Only a forward of the active block param is redirected -- `&:sym` and
     `&proc_value` are left to their own handlers. */
  if (nt_kind(nt, block) == NK_BlockArgumentNode) {
    int fwd_expr = nt_ref(nt, block, "expression");
    int forwards_param = 0;
    if (fwd_expr < 0) forwards_param = 1;  /* anonymous `&` */
    else if (g_cg.yield.block_param_name &&
             nt_kind(nt, fwd_expr) == NK_LocalVariableReadNode) {
      const char *en = nt_str(nt, fwd_expr, "name");
      forwards_param = en && sp_streq(en, g_cg.yield.block_param_name);
    }
    if (!forwards_param || g_cg.yield.block_id < 0) return 0;
    block = g_cg.yield.block_id;
  }
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!name || recv < 0) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  /* (range).each_slice/each_cons(n).map chain: materialize the range once
     into an int array and re-enter with the range node's emission and type
     overridden, so the array chain unrolls below serve it (the expression
     mirror of the block-form redispatch in emit_iteration_stmt). */
  if (ty_iter_shape(name) == TY_ITER_MAP &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is2(nt, recv, SYM_EACH_SLICE, SYM_EACH_CONS) &&
      nt_ref(nt, recv, "block") < 0) {
    int es_recv = nt_ref(nt, recv, "receiver");
    if (es_recv >= 0 && repr_as_ty(c, es_recv) == TY_RANGE &&
        range_enum_redispatch(c, recv) && g_argov.n < MAX_ARG_OVERRIDE) {
      int ta = ++g_tmp, tr = ++g_tmp;
      Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, es_recv, &rb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_IntArray *_t%d = ({ sp_Range _t%d = %s; sp_range_to_ia(_t%d); }); SP_GC_ROOT(_t%d);\n",
                 ta, tr, rb.p ? rb.p : "", tr, ta);
      free(rb.p);
      ViewMark v = view_bind_typed_temp(c, es_recv, ta, TY_INT_ARRAY);
      int done = emit_collect_expr(c, id, b);
      view_unwind(v);
      return done;
    }
  }
  /* array.each_slice(n).map { |x, y, ...| } chain: unroll into a direct slice loop */
  if (ty_iter_shape(name) == TY_ITER_MAP &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is(nt, recv, SYM_EACH_SLICE) &&
      nt_ref(nt, recv, "block") < 0) {
    int es_recv = nt_ref(nt, recv, "receiver");
    int es_argc; const int *es_argv = nt_call_args(nt, recv, &es_argc);
    if (es_argc == 1 && es_recv >= 0) {
      Repr arr_r = repr_of(c, es_recv);
      TyKind arr_rt = arr_r.as_ty;
      int es_boxed = ty_is_array(arr_rt) && slice_param_boxed(c, block);
      if (ty_is_array(arr_rt)) {
        const char *k = (arr_r.elem == TY_POLY) ? "Poly" : array_kind(arr_rt);
        if (k) {
          Repr res_r_es = repr_of(c, id);
          TyKind restype_es = res_r_es.as_ty;
          int res_poly_es = (res_r_es.elem == TY_POLY);
          const char *rk_es = res_poly_es ? "Poly" : array_kind(restype_es);
          if (!rk_es) rk_es = "Int";
          int np_es = 0; while (block_param_name(c, block, np_es)) np_es++;
          int body_es = nt_ref(nt, block, "body");
          int bn_es = 0; const int *bb_es = body_es >= 0 ? nt_arr(nt, body_es, "body", &bn_es) : NULL;
          if (bn_es >= 1) {
            int ta_es = ++g_tmp, ts_es = ++g_tmp, tres_es = ++g_tmp, ti_es = ++g_tmp;
            Buf rb_es; memset(&rb_es, 0, sizeof rb_es);
            emit_expr(c, es_recv, &rb_es);
            emit_indent(g_pre, g_indent); emit_ctype(c, arr_rt, g_pre);
            buf_printf(g_pre, " _t%d = %s;\n", ta_es, rb_es.p ? rb_es.p : ""); free(rb_es.p);
            /* rooted like the result array below: the length is the loop
               bound and the block runs between two reads of it */
            emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", ta_es);
            emit_indent(g_pre, g_indent);
            { Buf ib_; memset(&ib_, 0, sizeof ib_); emit_int_expr(c, es_argv[0], &ib_); buf_printf(g_pre, "sp_int _t%d = %s;\n", ts_es, ib_.p ? ib_.p : "0"); free(ib_.p); }
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "if (_t%d <= 0) sp_raise_cls(\"ArgumentError\", \"invalid slice size\");\n", ts_es);
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new();\n", rk_es, tres_es, rk_es);
            emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tres_es);
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d += _t%d) {\n",
                       ti_es, ti_es, k, ta_es, ti_es, ts_es);
            if (block_param_is_multi(c, block, 0)) {
              /* |(a, b)| destructuring: assign each leaf from the slice */
              int lc_es = block_param_multi_count(c, block, 0);
              for (int li = 0; li < lc_es; li++) {
                const char *ln = block_param_multi_leaf(c, block, 0, li);
                if (!ln) continue;
                emit_indent(g_pre, g_indent + 1);
                buf_printf(g_pre, "lv_%s = ", rename_local(ln));
                row_elem_for_param(c, block, ln, k, ta_es, ti_es, li, g_pre); buf_puts(g_pre, ";\n");
              }
            }
            else if (np_es > 1) {
              for (int pj = 0; pj < np_es; pj++) {
                const char *pn = block_param_name(c, block, pj); if (!pn) break;
                emit_indent(g_pre, g_indent + 1);
                buf_printf(g_pre, "lv_%s = ", rename_local(pn));
                row_elem_for_param(c, block, pn, k, ta_es, ti_es, pj, g_pre); buf_puts(g_pre, ";\n");
              }
            }
            else {
              const char *p0_es = block_param_name(c, block, 0); if (p0_es) p0_es = rename_local(p0_es);
              if (p0_es) {
                char sl[96]; snprintf(sl, sizeof sl, "sp_%sArray_slice(_t%d, _t%d, _t%d)", k, ta_es, ti_es, ts_es);
                emit_indent(g_pre, g_indent + 1);
                buf_printf(g_pre, "lv_%s = ", p0_es);
                if (es_boxed) emit_boxed_text(c, arr_rt, sl, g_pre); else buf_puts(g_pre, sl);
                buf_puts(g_pre, ";\n");
              }
            }
            /* collect the block's value (next-aware) into a result temp, push it */
            TyKind melem_es = res_poly_es ? TY_POLY : res_r_es.elem;
            int tv_es = ++g_tmp; char tvb_es[24]; snprintf(tvb_es, sizeof tvb_es, "_t%d", tv_es);
            emit_indent(g_pre, g_indent + 1);
            int vo_es = !res_poly_es && bv_value_may_be_nil(c, block, melem_es);
            /* rooted where an `ensure` can run before the push (bv_root_tmp) */
            if (res_poly_es) { buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();", tv_es); bv_root_tmp(c, block, TY_POLY, tv_es, g_pre); }
            else if (vo_es) buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(melem_es), tv_es, oint_nil(melem_es));
            else { emit_ctype(c, melem_es, g_pre); buf_printf(g_pre, " _t%d = %s;", tv_es, default_value_from_compiler(c, melem_es)); bv_root_tmp(c, block, melem_es, tv_es, g_pre); }
            BvDest bv = vo_es ? (BvDest){ .ty = melem_es, .oint = 1 } : BV_DEST_DEFAULT;
            emit_block_value_into(c, block, tvb_es, res_poly_es, bv, g_indent + 1);
            emit_indent(g_pre, g_indent + 1);
            if (vo_es) buf_printf(g_pre, "sp_%sArray_push_nilable(_t%d, _t%d);\n", rk_es, tres_es, tv_es);
            else { const char *sfx = nil_store_sfx(c, rk_es, bb_es[bn_es - 1]);
              const char *psfx = array_push_sfx(rk_es, sfx);
              char tvt[24]; snprintf(tvt, sizeof tvt, "_t%d", tv_es);
              emit_elem_entry(g_pre, 0, array_kind_ty(rk_es), rk_es, "push", sfx); buf_printf(g_pre, "(_t%d, ", tres_es);
              emit_lifted(c, g_pre, rk_es, psfx, tvt); buf_puts(g_pre, ");\n"); }
            emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
            buf_printf(b, "_t%d", tres_es);
            return 1;
          }
        }
      }
    }
  }
  /* array.each_cons(n).map { |pair| } or { |a,b| } or { |(a,b)| } chain */
  if (ty_iter_shape(name) == TY_ITER_MAP &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is(nt, recv, SYM_EACH_CONS) &&
      nt_ref(nt, recv, "block") < 0) {
    int ec_recv = nt_ref(nt, recv, "receiver");
    int ec_argc; const int *ec_argv = nt_call_args(nt, recv, &ec_argc);
    if (ec_argc == 1 && ec_recv >= 0) {
      Repr arr_r_ec = repr_of(c, ec_recv);
      TyKind arr_ec = arr_r_ec.as_ty;
      int ec_boxed = ty_is_array(arr_ec) && slice_param_boxed(c, block);
      if (ty_is_array(arr_ec)) {
        const char *kec = (arr_r_ec.elem == TY_POLY) ? "Poly" : array_kind(arr_ec);
        if (kec) {
          Repr res_r_ec = repr_of(c, id);
          TyKind restype_ec = res_r_ec.as_ty;
          int res_poly_ec = (res_r_ec.elem == TY_POLY);
          const char *rk_ec = res_poly_ec ? "Poly" : array_kind(restype_ec);
          if (!rk_ec) rk_ec = "Int";
          int body_ec = nt_ref(nt, block, "body");
          int bn_ec = 0; const int *bb_ec = body_ec >= 0 ? nt_arr(nt, body_ec, "body", &bn_ec) : NULL;
          if (bn_ec >= 1) {
            int ta_ec = ++g_tmp, tn_ec = ++g_tmp, tres_ec = ++g_tmp, ti_ec = ++g_tmp;
            Buf rb_ec; memset(&rb_ec, 0, sizeof rb_ec);
            emit_expr(c, ec_recv, &rb_ec);
            emit_indent(g_pre, g_indent); emit_ctype(c, arr_ec, g_pre);
            buf_printf(g_pre, " _t%d = %s;\n", ta_ec, rb_ec.p ? rb_ec.p : ""); free(rb_ec.p);
            /* rooted like the result array below, for the same reason as the
               each_slice chain above */
            emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", ta_ec);
            Buf nb_ec; memset(&nb_ec, 0, sizeof nb_ec); emit_int_expr(c, ec_argv[0], &nb_ec);
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "sp_int _t%d = %s;\n", tn_ec, nb_ec.p ? nb_ec.p : "0"); free(nb_ec.p);
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "if (_t%d <= 0) sp_raise_cls(\"ArgumentError\", \"invalid size\");\n", tn_ec);
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new();\n", rk_ec, tres_ec, rk_ec);
            emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tres_ec);
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d + _t%d - 1 < sp_%sArray_length(_t%d); _t%d++) {\n",
                       ti_ec, ti_ec, tn_ec, kec, ta_ec, ti_ec);
            int np_ec = 0; while (block_param_name(c, block, np_ec)) np_ec++;
            int is_multi_ec = block_param_is_multi(c, block, 0);
            if (is_multi_ec) {
              /* |(a, b)| destructuring: assign each leaf from window */
              int lc_ec = block_param_multi_count(c, block, 0);
              for (int li = 0; li < lc_ec; li++) {
                const char *ln = block_param_multi_leaf(c, block, 0, li);
                if (!ln) continue;
                Buf eb; memset(&eb, 0, sizeof eb); row_elem_for_param(c, block, ln, kec, ta_ec, ti_ec, li, &eb);
                emit_indent(g_pre, g_indent + 1);
                buf_printf(g_pre, "lv_%s = %s;\n", rename_local(ln), eb.p);
                free(eb.p);
              }
            }
            else if (np_ec > 1) {
              /* |a, b| flat multi-param: each element. A poly-typed param over a
                 scalar-kind window (an int/float/str array) boxes the element,
                 else a raw scalar would land in an sp_RbVal slot (#2915). */
              TyKind et_ec = arr_r_ec.elem;
              Scope *bsc_ec = comp_scope_of(c, block);
              for (int pj = 0; pj < np_ec; pj++) {
                const char *pn = block_param_name(c, block, pj); if (!pn) break;
                LocalVar *plv = bsc_ec ? scope_local(bsc_ec, pn) : NULL;
                Repr ppr = plv ? repr_of_slot(c, plv) : (Repr){ .as_ty = TY_POLY };
                TyKind ppt = ppr.as_ty; int pph = ppr.handle;
                emit_indent(g_pre, g_indent + 1);
                buf_printf(g_pre, "lv_%s = ", rename_local(pn));
                char acc[80]; typed_elem_getf(acc, sizeof acc, arr_ec, kec, "_t%d, _t%d + %d", ta_ec, ti_ec, pj);
                if (ppt == TY_POLY && et_ec == TY_STRING)
                  buf_printf(g_pre, "sp_strface_box_h(sp_%sArray_get%s(_t%d, _t%d + %d))", kec, typed_elem_store_sfx(arr_ec), ta_ec, ti_ec, pj);
                /* a boxed window into a typed parameter (promote's boxed
                   Integers): unboxed, with its nil where the slot holds one */
                else if (et_ec == TY_POLY && !ty_is_untyped(ppt)) {
                  if (oint_kind(ppt) && slot_is_oint(plv)) buf_printf(g_pre, "%s(%s)", oint_unbox(ppt), acc);
                  else emit_unbox_repr(c, ppr, acc, g_pre);
                }
                else row_elem_for_param(c, block, pn, kec, ta_ec, ti_ec, pj, g_pre);
                buf_puts(g_pre, ";\n");
              }
            }
            else if (np_ec == 1) {
              /* |pair| single param: slice of the window */
              const char *p0_ec = block_param_name(c, block, 0);
              const char *p0_ec_r = p0_ec ? rename_local(p0_ec) : NULL;
              if (p0_ec_r) {
                char sl[96]; snprintf(sl, sizeof sl, "sp_%sArray_slice(_t%d, _t%d, _t%d)", kec, ta_ec, ti_ec, tn_ec);
                emit_indent(g_pre, g_indent + 1);
                buf_printf(g_pre, "lv_%s = ", p0_ec_r);
                if (ec_boxed) emit_boxed_text(c, arr_ec, sl, g_pre); else buf_puts(g_pre, sl);
                buf_puts(g_pre, ";\n");
              }
            }
            IterStep st_ec; emit_iter_step_open(c, block, res_poly_ec, g_indent + 1, &st_ec);
            int saveInd_ec = g_indent; g_indent = g_indent + 1;
            Buf vb_ec; memset(&vb_ec, 0, sizeof vb_ec);
            emit_iter_step_tail(c, &st_ec, &vb_ec);
            g_indent = saveInd_ec;
            emit_indent(g_pre, g_indent + 1);
            { const char *sfx = nil_store_sfx(c, rk_ec, bb_ec[bn_ec - 1]);
              const char *psfx = array_push_sfx(rk_ec, sfx);
              emit_elem_entry(g_pre, 0, array_kind_ty(rk_ec), rk_ec, "push", sfx); buf_printf(g_pre, "(_t%d, ", tres_ec);
              emit_lifted(c, g_pre, rk_ec, psfx, vb_ec.p ? vb_ec.p : ""); buf_puts(g_pre, ");\n"); }
            free(vb_ec.p);
            emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
            buf_printf(b, "_t%d", tres_ec);
            return 1;
          }
        }
      }
    }
  }

  /* array.each_cons(n).with_index(off).map { |pair, i| } or { |(a,b), i| } chain */
  if (ty_iter_shape(name) == TY_ITER_MAP &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is(nt, recv, SYM_WITH_INDEX) &&
      nt_ref(nt, recv, "block") < 0) {
    int wi_recv = nt_ref(nt, recv, "receiver");
    if (wi_recv >= 0 && nt_kind(nt, wi_recv) == NK_CallNode &&
        nt_name_is(nt, wi_recv, SYM_EACH_CONS) &&
        nt_ref(nt, wi_recv, "block") < 0) {
      int ec_recv2 = nt_ref(nt, wi_recv, "receiver");
      int ec_argc2; const int *ec_argv2 = nt_call_args(nt, wi_recv, &ec_argc2);
      int wi_argc; const int *wi_argv = nt_call_args(nt, recv, &wi_argc);
      if (ec_argc2 == 1 && ec_recv2 >= 0) {
        Repr arr_r_wi = repr_of(c, ec_recv2);
        TyKind arr_wi = arr_r_wi.as_ty;
        if (ty_is_array(arr_wi)) {
          const char *kwi = (arr_r_wi.elem == TY_POLY) ? "Poly" : array_kind(arr_wi);
          if (kwi) {
            Repr res_r_wi = repr_of(c, id);
            TyKind restype_wi = res_r_wi.as_ty;
            int res_poly_wi = (res_r_wi.elem == TY_POLY);
            const char *rk_wi = res_poly_wi ? "Poly" : array_kind(restype_wi);
            if (!rk_wi) rk_wi = "Int";
            int body_wi = nt_ref(nt, block, "body");
            int bn_wi = 0; const int *bb_wi = body_wi >= 0 ? nt_arr(nt, body_wi, "body", &bn_wi) : NULL;
            if (bn_wi >= 1) {
              int ta_wi = ++g_tmp, tn_wi = ++g_tmp, tres_wi = ++g_tmp;
              int ti_wi = ++g_tmp, toff_wi = ++g_tmp, tidx_wi = ++g_tmp;
              Buf rb_wi; memset(&rb_wi, 0, sizeof rb_wi); emit_expr(c, ec_recv2, &rb_wi);
              emit_indent(g_pre, g_indent); emit_ctype(c, arr_wi, g_pre);
              buf_printf(g_pre, " _t%d = %s;\n", ta_wi, rb_wi.p ? rb_wi.p : ""); free(rb_wi.p);
              /* rooted like the result array below, as the each_cons chain is */
              emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", ta_wi);
              /* the count and the offset as Integers, whatever slot they
                 arrive in, each rendered whole before its line: what an
                 operand hoists (`with_index(w(1))`) goes ahead of the
                 line, not into the middle of it */
              Buf nb_wi; memset(&nb_wi, 0, sizeof nb_wi); emit_int_expr(c, ec_argv2[0], &nb_wi);
              emit_indent(g_pre, g_indent);
              buf_printf(g_pre, "sp_int _t%d = %s;\n", tn_wi, nb_wi.p ? nb_wi.p : "0"); free(nb_wi.p);
              emit_indent(g_pre, g_indent);
              buf_printf(g_pre, "if (_t%d <= 0) sp_raise_cls(\"ArgumentError\", \"invalid size\");\n", tn_wi);
              Buf ob_wi; memset(&ob_wi, 0, sizeof ob_wi);
              if (wi_argc > 0 && wi_argv) emit_int_expr(c, wi_argv[0], &ob_wi);
              emit_indent(g_pre, g_indent);
              buf_printf(g_pre, "sp_int _t%d = %s;\n", toff_wi, ob_wi.p ? ob_wi.p : "0"); free(ob_wi.p);
              emit_indent(g_pre, g_indent);
              buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new();\n", rk_wi, tres_wi, rk_wi);
              emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tres_wi);
              emit_indent(g_pre, g_indent);
              buf_printf(g_pre, "sp_int _t%d = _t%d;\n", tidx_wi, toff_wi);
              emit_indent(g_pre, g_indent);
              buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d + _t%d - 1 < sp_%sArray_length(_t%d); _t%d++, _t%d++) {\n",
                         ti_wi, ti_wi, tn_wi, kwi, ta_wi, ti_wi, tidx_wi);
              /* assign second param (index) */
              const char *idx_p_wi = block_param_name(c, block, 1);
              if (idx_p_wi) {
                /* a proc's parameter (`map(&proc { |(x, y), i| })`) is a
                   boxed slot: the index is boxed into it */
                Scope *isc_wi = comp_scope_of(c, block);
                LocalVar *ilv_wi = isc_wi ? scope_local(isc_wi, idx_p_wi) : NULL;
                emit_indent(g_pre, g_indent + 1);
                if (ilv_wi && ilv_wi->type == TY_POLY)
                  buf_printf(g_pre, "lv_%s = sp_box_int(_t%d);\n", rename_local(idx_p_wi), tidx_wi);
                else buf_printf(g_pre, "lv_%s = _t%d;\n", rename_local(idx_p_wi), tidx_wi);
              }
              if (block_param_is_multi(c, block, 0)) {
                int lc_wi = block_param_multi_count(c, block, 0);
                Scope *bsc_wi = comp_scope_of(c, block);
                TyKind elem_ty_wi = arr_r_wi.elem;
                for (int li = 0; li < lc_wi; li++) {
                  const char *ln = block_param_multi_leaf(c, block, 0, li);
                  if (!ln) continue;
                  const char *lnr = rename_local(ln);
                  LocalVar *lvw = bsc_wi ? scope_local(bsc_wi, ln) : NULL;
                  TyKind lv_ty_wi = lvw ? lvw->type : TY_UNKNOWN;
                  emit_indent(g_pre, g_indent + 1);
                  if (lv_ty_wi == TY_POLY && !ty_is_untyped(elem_ty_wi)) {
                    char esw[64];
                    typed_elem_getf(esw, sizeof esw, arr_wi, kwi, "_t%d, _t%d + %d", ta_wi, ti_wi, li);
                    Buf bxw; memset(&bxw, 0, sizeof bxw); emit_boxed_elem_read(c, elem_ty_wi, esw, &bxw);
                    buf_printf(g_pre, "lv_%s = %s;\n", lnr, bxw.p ? bxw.p : esw); free(bxw.p);
                  }
                  else {
                    Buf eb; memset(&eb, 0, sizeof eb); row_elem_for_param(c, block, ln, kwi, ta_wi, ti_wi, li, &eb);
                    buf_printf(g_pre, "lv_%s = %s;\n", lnr, eb.p);
                    free(eb.p);
                  }
                }
              }
              else {
                const char *pair_p_wi = block_param_name(c, block, 0);
                if (pair_p_wi) {
                  Scope *bsc_wi = comp_scope_of(c, block);
                  LocalVar *lvp_wi = bsc_wi ? scope_local(bsc_wi, pair_p_wi) : NULL;
                  char slice_wi[80];
                  snprintf(slice_wi, sizeof slice_wi, "sp_%sArray_slice(_t%d, _t%d, _t%d)",
                           kwi, ta_wi, ti_wi, tn_wi);
                  emit_indent(g_pre, g_indent + 1);
                  /* When the window element type didn't resolve at analyze time
                     the pair param is declared poly; box the typed slice so the
                     assignment types match (a desugared |(x,y), i| destructure
                     over a receiver like `n.times.map { ... }`). */
                  /* (a PolyArray window too: under promote every Integer
                     is boxed and the window is one) */
                  if (lvp_wi && lvp_wi->type == TY_POLY) {
                    Buf bxs; memset(&bxs, 0, sizeof bxs);
                    emit_boxed_text(c, sp_streq(kwi, "Poly") ? TY_POLY_ARRAY : arr_wi, slice_wi, &bxs);
                    buf_printf(g_pre, "lv_%s = %s;\n", rename_local(pair_p_wi), bxs.p ? bxs.p : slice_wi);
                    free(bxs.p);
                  }
                  else {
                    buf_printf(g_pre, "lv_%s = %s;\n", rename_local(pair_p_wi), slice_wi);
                  }
                }
              }
              IterStep st_wi; emit_iter_step_open(c, block, res_poly_wi, g_indent + 1, &st_wi);
              int saveInd_wi = g_indent; g_indent = g_indent + 1;
              Buf vb_wi; memset(&vb_wi, 0, sizeof vb_wi);
              emit_iter_step_tail(c, &st_wi, &vb_wi);
              g_indent = saveInd_wi;
              emit_indent(g_pre, g_indent + 1);
              { const char *sfx = nil_store_sfx(c, rk_wi, bb_wi[bn_wi - 1]);
                const char *psfx = array_push_sfx(rk_wi, sfx);
                emit_elem_entry(g_pre, 0, array_kind_ty(rk_wi), rk_wi, "push", sfx); buf_printf(g_pre, "(_t%d, ", tres_wi);
                if (res_poly_wi) buf_puts(g_pre, vb_wi.p ? vb_wi.p : "");
                else {
                  Buf sk = {0};
                  emit_typed_sink_text(c, bb_wi[bn_wi - 1], oint_kind(ty_array_elem(array_kind_ty(rk_wi))) ? ty_array_elem(array_kind_ty(rk_wi)) : TY_UNKNOWN, vb_wi.p ? vb_wi.p : "", &sk);
                  emit_lifted(c, g_pre, rk_wi, psfx, sk.p ? sk.p : ""); free(sk.p);
                }
                buf_puts(g_pre, ");\n"); }
              free(vb_wi.p);
              emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
              buf_printf(b, "_t%d", tres_wi);
              return 1;
            }
          }
        }
      }
    }
  }

  if (ty_is_hash(rt)) {
    if (emit_hash_collect_expr(c, id, b)) return 1;
    if (emit_hash_reduce_search_expr(c, id, b)) return 1;
    if (emit_hash_sort_by_expr(c, id, b)) return 1;
    if (emit_hash_reduce_scalar_expr(c, id, b)) return 1;
    return 0;
  }
  int range_recv = (rt == TY_RANGE);
  if (rr.kind == RK_BOXED) {
    /* poly-typed receiver (e.g. `arr = nil` default): iterate via
       sp_poly_arr_len / sp_poly_arr_get and build a typed result array */
    int is_map2 = ty_iter_shape(name) == TY_ITER_MAP;
    /* flat_map walks as map does, each block value taken into the result
       one level flat (an Array's elements, anything else as it is). Without
       it a boxed receiver took the Hash face's flat_map, and an Array it held
       raised NoMethodError (Active Support's notification fanout flat-maps
       the exceptions its subscribers raised). The general Array result only:
       the block's values are boxed there. */
    int is_flat2 = (sp_streq(name, "flat_map") || sp_streq(name, "collect_concat")) && !user_defines_or_reads(c, name);
    if (!is_map2 && !is_flat2) return 0;
    Repr res_r2 = repr_of(c, id);
    TyKind restype2 = res_r2.as_ty;
    int res_poly2 = (res_r2.elem == TY_POLY);
    if (is_flat2 && (!res_poly2 || restype2 != TY_POLY_ARRAY)) return 0;
    const char *rk2 = res_poly2 ? "Poly" : array_kind(restype2);
    if (!rk2) return 0;
    const char *p0p = block_param_name(c, block, 0); if (p0p) p0p = rename_local(p0p);
    int body2 = nt_ref(nt, block, "body");
    int bn2 = 0;
    const int *bb2 = body2 >= 0 ? nt_arr(nt, body2, "body", &bn2) : NULL;
    /* `map {}` runs an empty block per element, so the result is one nil per
       element -- a poly array. The typed-array path already answers that shape;
       without it here a poly receiver fell through to the dispatch, which has no
       arm for it, and the call raised NoMethodError (#3905). */
    if (bn2 < 1 && !res_poly2) return 0;
    int trecv2 = ++g_tmp, tn2 = ++g_tmp, tres2 = ++g_tmp, ti2 = ++g_tmp, tarr2 = ++g_tmp;
    Buf rb2; memset(&rb2, 0, sizeof rb2); emit_expr(c, recv, &rb2);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_RbVal _t%d = ", trecv2);
    buf_puts(g_pre, rb2.p ? rb2.p : "sp_box_nil()");
    buf_puts(g_pre, ";\n");
    free(rb2.p);
    /* The receiver is what the loop reads from, and the body allocates -- the
       result array, a boxed element, an inspect string. A freshly built
       receiver (`(g - [vertex]).map { ... }`) was held by nothing, so the
       first collection inside the loop freed the array being walked and the
       walk answered nil from its recycled memory (#3801). */
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", trecv2);
    /* nil is no collection: the length read below gave it a zero-trip loop
       and `nil.map { }` answered [] (#4485) */
    emit_indent(g_pre, g_indent);
    emit_poly_iter_obj_reject_as(c, id, trecv2, name, enum_walk_name(c, id, recv, name), g_pre);
    emit_walk_arity_raise(c, id, recv, name, trecv2, g_indent, g_pre);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_poly_iter_check(_t%d, \"%s\");\n", trecv2, enum_walk_name(c, id, recv, name));
    const char *restn2 = block_rest_name(c, block);
    int has_rest2 = restn2 && *restn2;
    int np2 = 0; while (block_param_name(c, block, np2)) np2++;
    /* an Enumerator yielding two values gives a lone `|x|` the first and a
       lone `|*r|` both (sp_Enumerator.yields_pair) */
    int tpair2 = 0;
    /* a block of any other shape than plain requireds or a lone rest binds
       the step's values by the proc distribution (emit_boxed_step_binds) */
    int gather2 = block_binds_gathered(c, block) && !block_lone_rest(c, block);
    if ((np2 == 1 && !has_rest2 && !block_param_is_multi(c, block, 0)) || (np2 == 0 && has_rest2) || gather2) {
      tpair2 = ++g_tmp;
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "int _t%d = sp_poly_yields_pair(_t%d);\n", tpair2, trecv2);
    }
    /* a Range walks as its members (#4837); a generator or endless
       Enumerator one item ahead of the walk, so a block that breaks out
       stops an endless one, as the boxed each's walk does */
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "_t%d = sp_poly_iter_subject_w(_t%d);\n", trecv2, trecv2);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = sp_enum_is_walker(_t%d) ? 0 : sp_poly_length(_t%d);\n", tn2, trecv2, trecv2);
    emit_indent(g_pre, g_indent);
    /* one value per member: the result takes them all at its first size.
       Only an Array's or a Hash's length counts the members (a File's is
       its byte size) */
    if (array_has_new_cap(rk2))
      buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new_cap(_t%d.tag == SP_TAG_OBJ && "
                        "(sp_poly_is_array_kind(_t%d.cls_id) || sp_poly_is_hash_kind(_t%d.cls_id)) ? _t%d : 0);\n",
                 rk2, tres2, rk2, trecv2, trecv2, trecv2, tn2);
    else buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new();\n", rk2, tres2, rk2);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tres2);
    /* an Array of any kind is walked to its length at each step, read
       through where it keeps it (one load), as the typed walks read it: a
       block that pushes onto it or pops it changes what is mapped. Anything
       else keeps the length it started at (a user Enumerable's is its
       to_a's) */
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "const sp_int *_t%d = sp_poly_arr_len_ref(_t%d, &_t%d);\n", tarr2, trecv2, tn2);
    PolyWalkRegion region2 = emit_poly_walk_open(c, g_pre, g_indent);
    emit_indent(g_pre, g_indent);
    /* (a walker's length is read every turn: it is the items its source
       has yielded so far, and one more while it has more) */
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < (sp_enum_is_walker(_t%d) ? sp_poly_arr_len_ex(_t%d) : *_t%d); _t%d++) {\n",
               ti2, ti2, trecv2, trecv2, tarr2, ti2);
    /* pin block param to TY_POLY via shadow declaration */
    int map_view = view_push_iteration(c, block, TY_POLY, -1);
    int spair = tpair2 && np2 == 1 && nt_str(nt, block, "sym_proc_arg") ? nt_ref(nt, block, "sym_proc_pair") : -1;
    int tpacked2 = 0;
    int pair_view = spair >= 0 ? view_push_iteration(c, block, TY_POLY, spair) : -1;
    emit_indent(g_pre, g_indent + 1);
    buf_puts(g_pre, "{\n");
    int celled2 = 0;
    { Scope *csc3 = comp_scope_of(c, block); int ncl = 0;
      const char *const *cls3 = nt_scope_locals(nt, block, &ncl);
      for (int li = 0; csc3 && li < ncl; li++) { LocalVar *cl = scope_local(csc3, cls3[li]); if (cl && cl->is_cell) celled2 = 1; } }
    /* (a parameter is rooted too where the body may allocate: the element a
       Hash's walk hands it is a pair built for the step, held by nothing
       else, which the shadow hides from the outer slot's root) */
    if (!celled2 && body2 >= 0 && subtree_may_allocate(c, body2)) celled2 = 1;
    const char *root2 = celled2 ? " SP_GC_ROOT_RBVAL(lv_%s);" : "";
    if (gather2) {
      char vals[160];
      snprintf(vals, sizeof vals, "sp_yielded_args(_t%d, sp_poly_yield_step(_t%d, _t%d, _t%d, sp_poly_iter_elem))",
               tpair2, trecv2, ti2, tpair2);
      if (p0p) {
        emit_indent(g_pre, g_indent + 2);
        if (celled2) buf_printf(g_pre, "sp_RbVal lv_%s = sp_box_nil(); SP_GC_ROOT_RBVAL(lv_%s);\n", p0p, p0p);
        else buf_printf(g_pre, "sp_RbVal lv_%s;\n", p0p);
      }
      emit_boxed_step_binds(c, block, vals, g_pre, g_indent + 2, 0);
    }
    else if (p0p && np2 >= 2 && !has_rest2 && !block_param_is_multi(c, block, 0)) {
      /* `|k, val|` over a poly hash: each element is a [key, value] pair, so
         auto-splat it across the params (only p0 was bound before, leaving val
         nil and losing every value) (#2873). */
      int te2 = ++g_tmp;
      emit_indent(g_pre, g_indent + 2);
      emit_root_rbvalf(g_pre, te2, "\n", "sp_poly_iter_elem(_t%d, _t%d)", trecv2, ti2);
      emit_autosplat_params(c, block, np2, te2, g_indent + 2);
    }
    else if (p0p && tpair2 && spair >= 0) {
      /* whether this step yielded several values, which picks the call */
      int te3 = ++g_tmp;
      tpacked2 = ++g_tmp;
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "sp_RbVal _t%d = sp_poly_yield_step(_t%d, _t%d, _t%d, sp_poly_iter_elem);",
                 te3, trecv2, ti2, tpair2);
      if (celled2) buf_printf(g_pre, " SP_GC_ROOT_RBVAL(_t%d);", te3);
      buf_puts(g_pre, "\n");
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "int _t%d = sp_yielded_packed(_t%d, _t%d);\n", tpacked2, tpair2, te3);
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "sp_RbVal lv_%s = sp_yielded_first(_t%d, _t%d);", p0p, tpair2, te3);
      buf_printf(g_pre, root2, p0p);
      buf_puts(g_pre, "\n");
      emit_indent(g_pre, g_indent + 2);
      { const char *sp2 = rename_local(nt_str(nt, block, "sym_proc_arg"));
        buf_printf(g_pre, "sp_RbVal lv_%s = _t%d ? sp_poly_arr_get(_t%d, 1) : sp_box_nil();", sp2, tpacked2, te3);
        buf_printf(g_pre, root2, sp2);
        buf_puts(g_pre, "\n"); }
    }
    else if (p0p && tpair2) {
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "sp_RbVal lv_%s = sp_yielded_first(_t%d, sp_poly_yield_step(_t%d, _t%d, _t%d, sp_poly_iter_elem));",
                 p0p, tpair2, trecv2, ti2, tpair2);
      buf_printf(g_pre, root2, p0p);
      buf_puts(g_pre, "\n");
    }
    else if (p0p) {
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "sp_RbVal lv_%s = sp_poly_iter_elem(_t%d, _t%d);",
                 p0p, trecv2, ti2);
      buf_printf(g_pre, root2, p0p);
      buf_puts(g_pre, "\n");
    }
    else if (!has_rest2) {
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "sp_RbVal lv__dummy = sp_poly_iter_elem(_t%d, _t%d); (void)lv__dummy;\n",
                 trecv2, ti2);
    }
    /* a lone rest takes the step's values */
    if (has_rest2 && !gather2) {
      emit_indent(g_pre, g_indent + 2);
      emit_local_ref(c, block, restn2, g_pre);
      buf_printf(g_pre, " = sp_yielded_args(_t%d, sp_poly_yield_step(_t%d, _t%d, _t%d, sp_poly_iter_elem));\n",
                 tpair2, trecv2, ti2, tpair2);
    }
    /* a `next <v>` answers for this element: the body writes a slot and the
       push below reads it, where the bare `continue` of a tail read skipped
       the push and dropped the element */
    int nx2 = spair < 0 && bn2 >= 1 && vp_first_jump(c->nt, body2, VJ_NEXT) >= 0;
    if (!nx2) emit_iter_step_lead(c, body2, bn2 - 1, g_pre, g_indent + 2);
    int saveIndent2 = g_indent; g_indent = g_indent + 2;
    Buf vb2; memset(&vb2, 0, sizeof vb2);
    int tail_o2 = 0, vo2 = 0;
    if (spair >= 0 && bn2 >= 1) {
      /* the call with the second value, when this Enumerator yields two */
      int tv3 = ++g_tmp;
      emit_indent(g_pre, g_indent);
      if (res_poly2) buf_puts(g_pre, "sp_RbVal");
      else emit_ctype(c, res_r2.elem, g_pre);
      buf_printf(g_pre, " _t%d;\n", tv3);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "if (_t%d) {\n", tpacked2 ? tpacked2 : tpair2);
      g_indent++;
      Buf pv; memset(&pv, 0, sizeof pv);
      emit_boxed(c, spair, &pv);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "_t%d = ", tv3);
      if (res_poly2) buf_puts(g_pre, pv.p ? pv.p : "sp_box_nil()");
      else emit_unbox_text(c, res_r2.elem, pv.p ? pv.p : "sp_box_nil()", g_pre);
      buf_puts(g_pre, ";\n");
      free(pv.p);
      g_indent--;
      emit_indent(g_pre, g_indent);
      buf_puts(g_pre, "}\nelse {\n");
      g_indent++;
      Buf ov; memset(&ov, 0, sizeof ov);
      if (res_poly2) emit_boxed(c, bb2[bn2 - 1], &ov);
      else emit_expr(c, bb2[bn2 - 1], &ov);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "_t%d = %s;\n", tv3, ov.p ? ov.p : (!res_poly2 && res_r2.elem == TY_STRING ? "NULL" : ""));
      free(ov.p);
      g_indent--;
      emit_indent(g_pre, g_indent);
      buf_puts(g_pre, "}\n");
      buf_printf(&vb2, "_t%d", tv3);
    }
    else if (nx2) {
      int tv4 = ++g_tmp;
      char tvbuf4[24]; snprintf(tvbuf4, sizeof tvbuf4, "_t%d", tv4);
      /* (a value that can be nil, a bare `next`, is held as its oint and pushed with it, as the typed walk's) */
      vo2 = !res_poly2 && !is_flat2 && bv_value_may_be_nil(c, block, res_r2.elem);
      emit_indent(g_pre, g_indent);
      if (res_poly2) emit_root_rbval(g_pre, tv4, NULL, "\n");
      else if (vo2) buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(res_r2.elem), tv4, oint_nil(res_r2.elem));
      else { emit_ctype(c, res_r2.elem, g_pre); buf_printf(g_pre, " _t%d = %s;\n", tv4, default_value_from_compiler(c, res_r2.elem)); }
      /* (one representation: the slot is the bytes face, as emit_ctype declares a
         String; a `next` or a tail that reads as the handle is stored as its bytes) */
      BvDest bv = vo2 ? (BvDest){ .ty = res_r2.elem, .oint = 1 } :
                  (!res_poly2 && res_r2.elem == TY_STRING) ? (BvDest){ .ty = TY_STRING } : BV_DEST_DEFAULT;
      emit_block_value_into(c, block, tvbuf4, res_poly2, bv, g_indent);
      buf_puts(&vb2, tvbuf4);
    }
    else if (bn2 < 1) buf_puts(&vb2, "sp_box_nil()");
    else if (res_poly2) emit_boxed(c, bb2[bn2 - 1], &vb2);
    /* (a tail that is a break leaves the walk: no element is stored) */
    else if (nt_kind(nt, bb2[bn2 - 1]) == NK_BreakNode) {
      emit_stmt(c, bb2[bn2 - 1], g_pre, g_indent);
      buf_puts(&vb2, res_r2.elem == TY_STRING ? "NULL" : default_value_from_compiler(c, res_r2.elem));
    }
    /* (a tail that can answer nil, `f(k)` of a method whose value may be nil, is read in its oint form and stored
       with its nil: read as a plain number, the nil raised) */
    else if (*nil_store_sfx(c, rk2, bb2[bn2 - 1])) { emit_elem_store_value(c, rk2, bb2[bn2 - 1], &vb2); tail_o2 = 1; }
    else emit_expr(c, bb2[bn2 - 1], &vb2);
    g_indent = saveIndent2;
    emit_indent(g_pre, g_indent + 2);
    if (is_flat2) buf_printf(g_pre, "sp_PolyArray_flatten_into_n(_t%d, %s, 1);\n", tres2, vb2.p ? vb2.p : "sp_box_nil()");
    else if (vo2) buf_printf(g_pre, "sp_%sArray_push_nilable(_t%d, %s);\n", rk2, tres2, vb2.p ? vb2.p : "");
    else { const char *sfx = nil_store_sfx(c, rk2, bn2 >= 1 ? bb2[bn2 - 1] : -1);
      const char *psfx = array_push_sfx(rk2, sfx);   /* (a String value of either face: the String Array holds the handle) */
      emit_elem_entry(g_pre, 0, array_kind_ty(rk2), rk2, "push", sfx); buf_printf(g_pre, "(_t%d, ", tres2);
      if (tail_o2) buf_puts(g_pre, vb2.p ? vb2.p : "");
      else emit_lifted(c, g_pre, rk2, psfx, vb2.p ? vb2.p : "");
      buf_puts(g_pre, ");\n"); }
    free(vb2.p);
    emit_indent(g_pre, g_indent + 1);
    buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, "}\n");
    emit_poly_walk_close(c, &region2, trecv2, g_pre, g_indent);
    if (pair_view >= 0) view_pop(c, pair_view);
    view_pop(c, map_view);
    buf_printf(b, "_t%d", tres2);
    return 1;
  }
  if (!ty_is_array(rt) && !ty_is_ptr_array(rt) && !range_recv) return 0;
  const char *k = range_recv ? "Int" : array_iter_kind(rt);
  if (!k) return 0;

  TyIterShape shp = enumerable_iter_shape(name);
  int is_map = shp == TY_ITER_MAP;
  int is_sel = shp == TY_ITER_SELECT;
  int is_rej = shp == TY_ITER_REJECT;
  if (!is_map && !is_sel && !is_rej) return 0;

  Repr resr = repr_of(c, id);
  TyKind restype = resr.as_ty;
  int res_poly = (resr.elem == TY_POLY);
  /* A nested table result (`idx.map { |k| cols[k] }`) is an sp_PtrArray of
     row pointers. The rest of this arm already generalizes -- ty_array_elem
     gives the row type, emit_ctype declares the temp as that row pointer, and
     emit_block_value_into fills it unboxed -- so naming the container is all
     that was missing. Without it array_kind answered NULL and the whole fold
     bailed, leaving map to build a poly array and box every row on the way
     in, only for each read to unbox it again. */
  const char *rk = res_poly ? "Poly" : ty_is_ptr_array(restype) ? "Ptr" : array_kind(restype);
  if (!rk) return 0;

  const char *p0 = block_param_name(c, block, 0); if (p0) p0 = rename_local(p0);
  int body = nt_ref(nt, block, "body");
  int bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;

  /* map {} with empty block: poly array of nil with same length as receiver */
  if (bn == 0 && is_map) {
    int tlen = ++g_tmp, tres0 = ++g_tmp, ti0 = ++g_tmp;
    Buf rb0; memset(&rb0, 0, sizeof rb0);
    emit_expr(c, recv, &rb0);  /* preludes land in g_pre, value in rb0 */
    emit_indent(g_pre, g_indent);
    if (range_recv) {
      int tr = ++g_tmp;
      buf_printf(g_pre, "sp_Range _t%d = %s;\n", tr, rb0.p ? rb0.p : "");
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_range_to_a_check(_t%d); sp_int _t%d = sp_range_count(_t%d);\n", tr, tlen, tr);
    }
    else {
      buf_printf(g_pre, "sp_int _t%d = sp_%sArray_length(%s);\n", tlen, k, rb0.p ? rb0.p : "NULL");
    }
    free(rb0.p);
    emit_indent(g_pre, g_indent);
    emit_root_new(g_pre, "sp_PolyArray", tres0, "\n");
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) sp_PolyArray_push(_t%d, sp_box_nil());\n",
               ti0, ti0, tlen, ti0, tres0);
    buf_printf(b, "_t%d", tres0);
    return 1;
  }

  if (bn < 1) return 0;

  int trecv = ++g_tmp, tres = ++g_tmp, ti = ++g_tmp;

  /* eval receiver once (its own preludes must land before the decl line);
     a range receiver is materialized to an int array first */
  Buf rb; memset(&rb, 0, sizeof rb);
  if (range_recv) {
    int tr = ++g_tmp;
    emit_indent(g_pre, g_indent);
    /* rendered first: see the note at the poly-callable temp in codegen_call.c
       -- emit_expr may want g_pre lines of its own (#4065) */
    { Buf rgb; memset(&rgb, 0, sizeof rgb); emit_expr(c, recv, &rgb);
      buf_printf(g_pre, "sp_Range _t%d = %s;\n", tr, rgb.p ? rgb.p : "(sp_Range){0}");
      free(rgb.p); }
    buf_printf(&rb, "sp_range_to_ia(_t%d)", tr);
    rt = TY_INT_ARRAY;
    rr.elem = TY_INT;
  }
  else emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent);
  emit_ctype(c, rt, g_pre);
  buf_printf(g_pre, " _t%d = ", trecv);
  buf_puts(g_pre, rb.p ? rb.p : "");
  buf_puts(g_pre, ";\n");
  free(rb.p);
  /* root the iteration source: the loop body may allocate and collect it */
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", trecv);
  emit_indent(g_pre, g_indent);
  /* a map answers one value per element: its result takes them all at its
     first size (map_fills_fresh) */
  int fresh = is_map && map_fills_fresh(c, block, rk, resr.elem, bn > 0 ? bb[bn - 1] : -1);
  int tfill = fresh ? ++g_tmp : -1;
  if (fresh) {
    buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new_fresh(sp_%sArray_length(_t%d));\n", rk, tres, rk, k, trecv);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = 0;\n", tfill);
  }
  else if (is_map && array_has_new_cap(rk))
    buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new_cap(sp_%sArray_length(_t%d));\n", rk, tres, rk, k, trecv);
  else buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new();\n", rk, tres, rk);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tres);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++) {\n", ti, ti, k, trecv, ti);

  TyKind et_elem = rr.elem;
  /* 2-param auto-splat: |a, b| over a poly array whose elements are sub-arrays
     binds each param to a positional element of the sub-array, matching CRuby's
     proc auto-splat. The per-param types were pinned by infer_block_params, so
     bind directly (no shadow). select/reject still push the whole element.
     The handles of a fresh String Array are Strings, not sub-arrays: the
     first parameter binds one and the others stay nil. */
  int np_cl = 0; while (block_param_name(c, block, np_cl)) np_cl++;
  /* ... and over a table of Integer or Float rows, each param takes its
     element of the row (emit_table_row_params). Either way the params are
     bound here, and none of the one-param bindings below applies. */
  int te_split = -1, splat_bound = 0;
  if (np_cl >= 2 && rr.elem == TY_POLY && !block_param_is_multi(c, block, 0)) {
    te_split = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_RbVal _t%d = sp_PolyArray_get(_t%d, _t%d);\n", te_split, trecv, ti);
    emit_autosplat_params(c, block, np_cl, te_split, g_indent + 1);
    splat_bound = 1;
  }
  else if (!range_recv && np_cl >= 2) {
    char row[96]; snprintf(row, sizeof row, "sp_PtrArray_get(_t%d, _t%d)", trecv, ti);
    splat_bound = emit_table_row_params(c, block, rt, row, g_pre, g_indent + 1);
  }

  /* If the block param's scope type was widened (e.g. TY_POLY), pin it to
     the element type and use a C shadow declaration so body emission sees the
     right type. */
  ArmBinding binding = element_binding(c, block, recv);
  LocalVar *clv0 = splat_bound ? NULL : binding.slot[0];
  /* a parameter the scope holds as the shared handle binds each String
     element through it (elem_param_is_handle) rather than shadowing it */
  int as_handle = elem_param_is_handle(c, clv0, et_elem);
  /* a lone parameter over an Enumerator that yields several values holds the
     packed arguments (desugar's enum_hop_yield_view "args"): each element of
     the hop's array is that Array, and the parameter keeps the Array type
     inference gave it rather than a shadow of the boxed element (#9643) */
  const char *yv = recv >= 0 ? nt_str(nt, recv, "enum_yield_view") : NULL;
  int args_view = !as_handle && yv && sp_streq(yv, "args") && et_elem == TY_POLY &&
                  clv0 && clv0->type == TY_POLY_ARRAY;
  /* a boxed parameter that a nested block captures lives in a cell, which
     the frame declares boxed. A shadow cannot retype that cell, so an
     element (an object, an Integer) binds boxed into the parameter, as each binds it
     (box_to_poly). select and reject then keep the element itself. */
  /* (so a boxed parameter a nested block writes: arm_param_kept_boxed) */
  int boxed_cell = !as_handle && !args_view && clv0 && clv0->type == TY_POLY && et_elem != TY_POLY &&
                   ((clv0->is_cell && et_elem != TY_UNKNOWN) || arm_param_kept_boxed(c, block, &binding));
  int use_shadow = !boxed_cell && !as_handle && !args_view && clv0 && binding.changed && et_elem != TY_UNKNOWN;
  int sh_h = (et_elem == TY_STRING);
  int view = use_shadow ? view_push_binding(c, block, &binding, bb, bn) : -1;

  int bodyIndent = g_indent + 1;
  int innerIndent = use_shadow ? bodyIndent + 1 : bodyIndent;
  /* reject keeps the element it yielded (CRuby's ary_reject; select reads
     it again): a block that may change the receiver (`a.replace(...)`,
     `a[0] = v`) changed what reading it after the block found, so it is
     held as it is yielded */
  int tsnap = 0;
  if (!is_map && is_rej && !range_recv && k && rk && sp_streq(rk, k) && is_numeric_literal_tag(k)) {
    for (int i = 0; i < bn && !tsnap; i++) if (subtree_has_side_effect(c, bb[i])) tsnap = ++g_tmp;
    if (tsnap) {
      emit_indent(g_pre, bodyIndent);
      buf_printf(g_pre, "%s _t%d = sp_%sArray_oget(_t%d, _t%d);\n", oint_ctype(et_elem), tsnap, k, trecv, ti);
    }
  }
  if (use_shadow) {
    emit_indent(g_pre, bodyIndent); buf_puts(g_pre, "{\n");
    emit_indent(g_pre, innerIndent);
    if (bp_slot_oint(c, block, BP0(c, block), k)) buf_printf(g_pre, "%s lv_%s = sp_%sArray_oget(_t%d, _t%d);\n", oint_ctype(et_elem), p0, k, trecv, ti);
    else { emit_repr_ctype(c, repr_rendered(c, et_elem, sh_h), g_pre); buf_printf(g_pre, " lv_%s = sp_%sArray_get%s(_t%d, _t%d);\n", p0, k, typed_elem_store_sfx(rt), trecv, ti); }
    /* an element of a pointer array is held by the shadow alone once the
       block takes it out of the array, and the block can allocate */
    if (sp_streq(k, "Ptr") && ty_gc_rootable(c, et_elem)) {
      char sn[SP_NAMES_BUF]; snprintf(sn, sizeof sn, "lv_%s", p0);
      emit_indent(g_pre, innerIndent); emit_gc_root_var(c, et_elem, sn, g_pre); buf_puts(g_pre, "\n");
    }
  }
  else if (boxed_cell) {
    char es_b[64]; typed_elem_getf(es_b, sizeof es_b, rt, k, "_t%d, _t%d", trecv, ti);
    emit_iter_param_assign(c, block, p0, p0, et_elem, es_b, g_pre, bodyIndent);
  }
  else if (as_handle) {
    emit_indent(g_pre, bodyIndent);
    buf_printf(g_pre, "lv_%s = sp_%sArray_get%s(_t%d, _t%d);\n", p0, k, typed_elem_store_sfx(rt), trecv, ti);
  }
  else if (args_view) {
    emit_indent(g_pre, bodyIndent);
    buf_printf(g_pre, "lv_%s = sp_poly_to_poly_array(sp_%sArray_get(_t%d, _t%d));\n", p0, k, trecv, ti);
  }
  else if (p0 && !splat_bound) {
    emit_indent(g_pre, bodyIndent);
    /* a param that holds its nil takes the element with it */
    int o0 = clv0 && oint_kind(clv0->type) && slot_is_oint(clv0) && !sp_streq(k, "Poly");
    /* an Integer element into a parameter a nested block's write widened to
       Bignum (`x = x.gcd(boxed)`; the cell takes no shadow): lifted, as a
       local's write converts it (CF_INT2BIG) */
    int lift_big = !o0 && clv0 && clv0->type == TY_BIGINT && et_elem == TY_INT;
    buf_printf(g_pre, "lv_%s = %ssp_%sArray_%s%s(_t%d, _t%d)%s;\n", p0, lift_big ? "sp_bigint_new_int(" : "", k,
               o0 ? "oget" : "get", o0 ? "" : typed_elem_store_sfx(rt), trecv, ti, lift_big ? ")" : "");
  }
  /* a `*rest` param: splat-only wraps the whole element; alongside required
     params it binds empty (scalar elements never distribute) */
  if (!splat_bound && block_rest_name(c, block)) {
    char es_r[256];
    typed_elem_getf(es_r, sizeof es_r, rt, k, "_t%d, _t%d", trecv, ti);
    /* the handles of a fresh String Array are Strings, which never spread:
       a rest beside a required parameter binds empty */
    if (emit_iter_bind_rest(c, block, np_cl, et_elem, es_r, g_pre,
                            use_shadow ? innerIndent : bodyIndent) < 0) {
      unsupported(c, id, "block splat parameter alongside required params over a poly element");
      return 1;
    }
  }
  if (is_map) {
    /* map: collect the block's value (next-aware) into a result temp, then
       push it -- so `next <v>` inside the block contributes <v> rather than
       dropping the element. */
    TyKind elem = resr.elem;
    int tv = ++g_tmp;
    char tvbuf[24]; snprintf(tvbuf, sizeof tvbuf, "_t%d", tv);
    emit_indent(g_pre, innerIndent);
    /* a value that can be nil (a `next nil`) is held as its oint and pushed with it */
    int vo = !res_poly && bv_value_may_be_nil(c, block, elem);
    /* rooted where an `ensure` can run before the push (bv_root_tmp) */
    BvDest bv = BV_DEST_DEFAULT;
    if (res_poly) { buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();", tv); bv_root_tmp(c, block, TY_POLY, tv, g_pre); }
    else if (vo) { buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(elem), tv, oint_nil(elem)); bv = (BvDest){ .ty = elem, .oint = 1 }; }
    /* (one representation: a String value of either face is collected as
       the handle, which the String Array holds) */
    else if (elem == TY_STRING) { buf_printf(g_pre, "sp_String *_t%d = NULL;", tv); bv_root_tmp_h(c, block, TY_STRING, 1, tv, g_pre); bv = (BvDest){ .ty = TY_STRING, .handle = 1 }; }
    else { emit_ctype(c, elem, g_pre); buf_printf(g_pre, " _t%d = %s;", tv, default_value_from_compiler(c, elem)); bv_root_tmp(c, block, elem, tv, g_pre); }
    emit_block_value_into(c, block, tvbuf, res_poly, bv, innerIndent);
    emit_indent(g_pre, innerIndent);
    if (vo) buf_printf(g_pre, "sp_%sArray_push_nilable(_t%d, _t%d);\n", rk, tres, tv);
    /* (one representation: the collected value is the handle, the element itself) */
    else if (elem == TY_STRING && !res_poly && rk && sp_streq(rk, "Str"))
      buf_printf(g_pre, "sp_StrArray_push_e(_t%d, _t%d);\n", tres, tv);
    else { const char *nsfx = nil_store_sfx(c, rk, bn > 0 ? bb[bn - 1] : -1), *sfx = array_push_sfx(rk, nsfx);
      char tvt[24]; snprintf(tvt, sizeof tvt, "_t%d", tv);
      if (fresh) buf_printf(g_pre, "sp_%sArray_put_fresh(_t%d, _t%d++, ", rk, tres, tfill);
      else { emit_elem_entry(g_pre, 0, array_kind_ty(rk), rk, "push", nsfx); buf_printf(g_pre, "(_t%d, ", tres); }
      emit_lifted(c, g_pre, rk, sfx, tvt); buf_puts(g_pre, ");\n"); }
  }
  else {
    /* select/reject: collect the block's value (next-aware) into a temp, then
       push the element when that value (negated for reject) is truthy -- so a
       `next <cond>` inside the block decides inclusion instead of being lost. */
    TyKind cty = repr_as_ty(c, bb[bn - 1]);
    /* A body whose value IS nil types VOID, and `void _tN` is not a
       declaration: `select { nil }` never compiled, and `select {}` reaches
       here now that an empty body carries the nil it means (#4006). Carry it
       boxed -- nil is a value in this slot, and a falsy one. */
    if (ty_is_nil_or_void(cty)) cty = TY_POLY;
    /* an untyped tail is the nomethod gate's sp_RbVal token: boxed too */
    if (cty == TY_UNKNOWN) cty = TY_POLY;
    /* A `next v` of another class than the tail shares the slot: `next false`
       into the Integer slot of `x if x > 0` was 0, which reads truthy, and the
       element was kept. Carry both boxed. */
    { TyKind nxv = block_next_value_ntype(c, nt_ref(c->nt, block, "body"));
      if (!ty_is_nil_void_or_unknown(nxv) && nxv != cty) cty = TY_POLY; }
    /* a number that can be nil is carried boxed, so its nil reads falsy */
    if (oint_kind(cty) && repr_has_opt(c, bb[bn - 1])) cty = TY_POLY;
    int cond_poly = (cty == TY_POLY);
    int tv = ++g_tmp;
    char tvbuf[24]; snprintf(tvbuf, sizeof tvbuf, "_t%d", tv);
    emit_indent(g_pre, innerIndent);
    if (cond_poly) buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();\n", tv);
    else { emit_ctype(c, cty, g_pre); buf_printf(g_pre, " _t%d = %s;\n", tv, default_value_from_compiler(c, cty)); }
    emit_block_value_into(c, block, tvbuf, cond_poly, BV_DEST_DEFAULT, innerIndent);
    emit_indent(g_pre, innerIndent);
    /* Ruby truthiness: only nil and false are falsy. A plain int/float is
       never nil, and 0 / 0.0 are truthy -- so a block returning `x % 2` must
       keep the element. A bool keeps C-truthiness (0/1); a pointer value is
       falsy only when NULL (nil). Mirrors emit_cond. */
    if (cond_poly)         buf_printf(g_pre, "if (%ssp_poly_truthy(_t%d)) ", is_rej ? "!" : "", tv);
    else if (ty_is_int_or_float(cty)) buf_printf(g_pre, "if (%s1) ", is_rej ? "!" : "");
    else { buf_printf(g_pre, "if (%s", is_rej ? "!" : ""); emit_slot_truthy(cty, tvbuf, g_pre); buf_puts(g_pre, ") "); }
    if (te_split >= 0) {
      char pv[32]; snprintf(pv, sizeof pv, "_t%d", te_split);
      emit_kind_push(c, g_pre, rk, tres, pv); buf_puts(g_pre, ";\n");
    }
    /* a kept Integer or Float element is the receiver's, with its nil (the
       parameter may have been reassigned, or typed without the nil) */
    else if (tsnap) buf_printf(g_pre, "sp_%sArray_push_o(_t%d, _t%d);\n", rk, tres, tsnap);
    else if (!range_recv && k && rk && sp_streq(rk, k) && is_numeric_literal_tag(k))
      buf_printf(g_pre, "sp_%sArray_push_o(_t%d, sp_%sArray_oget(_t%d, _t%d));\n", rk, tres, k, trecv, ti);
    else if (p0 && !boxed_cell && !splat_bound) {
      if (rk && typed_elem_is_handle(array_kind_ty(rk))) {
        int p0_h = use_shadow ? sh_h : (as_handle || (clv0 && repr_of_slot(c, clv0).handle));
        int p0_poly = !use_shadow && !as_handle && clv0 && clv0->type == TY_POLY;
        buf_printf(g_pre, "sp_StrArray_push_e(_t%d, ", tres);
        if (p0_h) buf_printf(g_pre, "lv_%s", p0);
        else if (p0_poly) buf_printf(g_pre, "sp_strface_h_box(lv_%s)", p0);
        else buf_printf(g_pre, "sp_strface_h_bytes(lv_%s)", p0);
        buf_puts(g_pre, ");\n");
      }
      else { Buf pv = {0}; buf_printf(&pv, "lv_%s", p0); emit_kind_push(c, g_pre, rk, tres, pv.p); buf_puts(g_pre, ";\n"); free(pv.p); }
    }
    else {
      /* splat-only block, or a boxed cell (the block may write the
         parameter): push the element straight from the receiver */
      emit_elem_entry(g_pre, 0, rt, rk, "push", "");
      buf_printf(g_pre, "(_t%d, sp_%sArray_get%s(_t%d, _t%d));\n", tres, k, typed_elem_store_sfx(rt), trecv, ti);
    }
  }
  if (use_shadow) { emit_indent(g_pre, bodyIndent); buf_puts(g_pre, "}\n"); }
  if (view >= 0) view_pop(c, view);
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "}\n");
  if (fresh) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_%sArray_end_fresh(_t%d, _t%d);\n", rk, tres, tfill); }
  /* the kept (or mapped-to-itself) elements carry the receiver's nils: an
     element read out of an Integer or Float array is typed as a number even
     where a gap left a nil, so its nil bits are handed on whole */
  if (!range_recv && k && rk && sp_streq(rk, k) && (is_numeric_literal_tag(k))) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_%sArray_nil_from(_t%d, _t%d);\n", k, tres, trecv);
  }

  buf_printf(b, "_t%d", tres);
  return 1;
}

/* Does a call of the receiver chain ending at `id` (`id` itself, its
   receiver, that one's ...) navigate safely (`&.`)? Such a chain keeps the
   drained-Enumerator path, whose `&.` guard answers nil where the safe
   navigation reaches the with_index (`s&.each_char&.with_index { }` on a nil
   s), and where the walk's NoMethodError for a nil receiver would not. */
static int call_chain_safe_nav(const NodeTable *nt, int id) {
  for (int n = id; n >= 0 && nt_kind(nt, n) == NK_CallNode; n = nt_ref(nt, n, "receiver"))
    if (nt_safe_nav(nt, n)) return 1;
  return 0;
}
/* `X.each.with_index(off) { }`, its each blockless and without arguments
   and no `&.` along the chain: the node X the chain walks, else -1 */
int with_index_each_array(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = id >= 0 && nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  if (!name || !sp_streq(name, "with_index") || call_chain_safe_nav(nt, id)) return -1;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode || nt_ref(nt, recv, "block") >= 0 ||
      nt_ref(nt, recv, "arguments") >= 0 || !nt_name_is(nt, recv, SYM_EACH))
    return -1;
  return nt_ref(nt, recv, "receiver");
}
/* arr.map.with_index(off) { |x, i| } / arr.each.with_index(off) { |x, i| } /
   arr.select.with_index(off) { |x, i| } (and collect/filter/reject): the
   receiver is a blockless enumerator over an array, and with_index binds the
   element plus a running index that starts at `off` (default 0). `map` collects
   the block value; `select`/`reject` collect the element conditionally; `each`
   runs the body for side effect and yields the receiver array. An Integer
   Range source is materialized first. Returns 1 if handled. */
int emit_with_index_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || !sp_streq(name, "with_index")) return 0;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  int recv = nt_ref(nt, id, "receiver");  /* the blockless inner enumerator */
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode) return 0;
  if (nt_ref(nt, recv, "block") >= 0) return 0;
  const char *inner = nt_str(nt, recv, "name");
  if (!inner) return 0;
  int is_each = sp_streq(inner, "each");
  /* map!.with_index: collect like map, then write the result back into the
     receiver in place; the chain evaluates to the receiver */
  int is_mapbang = is_map_bang_alias(inner);
  TyIterShape shp = ty_iter_shape(inner);  /* map/select/reject; NONE for each */
  if (is_mapbang) shp = TY_ITER_MAP;
  if (!is_each && !is_mapbang && shp == TY_ITER_NONE) return 0;
  int arr_recv = nt_ref(nt, recv, "receiver");
  if (arr_recv < 0) return 0;
  Repr rr = repr_of(c, arr_recv);
  TyKind rt = rr.as_ty;
  /* an Integer Range source materializes to an int array once, then the
     array machinery below applies unchanged (#3228) */
  int range_src = (rt == TY_RANGE);
  if (range_src) { rt = TY_INT_ARRAY; rr.elem = TY_INT; }
  if (!ty_is_array(rt)) return 0;
  const char *k = (rr.elem == TY_POLY) ? "Poly" : array_kind(rt);
  if (!k) return 0;
  if (range_src && is_mapbang) return 0;   /* no in-place write-back on a range */

  int is_map = shp == TY_ITER_MAP;
  int is_sel = shp == TY_ITER_SELECT;
  int is_rej = shp == TY_ITER_REJECT;
  int collecting = is_map || is_sel || is_rej;

  int wi_argc; const int *wi_argv = nt_call_args(nt, id, &wi_argc);

  const char *p0 = block_param_name(c, block, 0); if (p0) p0 = rename_local(p0);
  const char *p1 = block_param_name(c, block, 1); if (p1) p1 = rename_local(p1);
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1 && collecting) return 0;  /* map/select need a value */

  Repr resr = is_mapbang ? rr : repr_of(c, id);
  TyKind restype = is_mapbang ? rt : resr.as_ty;
  int res_poly = (resr.elem == TY_POLY);
  const char *rk = collecting ? (res_poly ? "Poly" : array_kind(restype)) : NULL;
  if (collecting && !rk) rk = "Int";

  int trecv = ++g_tmp, ti = ++g_tmp, tidx = ++g_tmp;
  int tres = collecting ? ++g_tmp : 0;

  /* evaluate the source array once (its preludes land in g_pre first);
     a Range source is hoisted whole (each.with_index yields IT back) and
     materializes through sp_range_to_ia (#3228) */
  int trng = 0;
  if (range_src) {
    trng = ++g_tmp;
    Buf rgb; memset(&rgb, 0, sizeof rgb); emit_expr(c, arr_recv, &rgb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_Range _t%d = %s;\n", trng, rgb.p ? rgb.p : "(sp_Range){0}");
    free(rgb.p);
  }
  Buf rb; memset(&rb, 0, sizeof rb);
  if (range_src) buf_printf(&rb, "sp_range_to_ia(_t%d)", trng);
  else emit_expr(c, arr_recv, &rb);
  emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
  buf_printf(g_pre, " _t%d = %s;\n", trecv, rb.p ? rb.p : ""); free(rb.p);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", trecv);
  /* a nil receiver raises as its walk (`each`, `map`) would on nil: a nil
     Array is a NULL whose length reads 0, so the walk ran no pass and
     answered as if empty. Not on a chain with a `&.`
     (call_chain_safe_nav), whose guard decides what a nil answers. */
  if (!range_src && !call_chain_safe_nav(nt, id)) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (SP_UNLIKELY(!_t%d)) sp_nil_recv_raise(\"%s\");\n", trecv, inner);
  }
  /* running index, seeded with the offset */
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_int _t%d = ", tidx);
  /* as an Integer: a boxed offset (`with_index(body.first_line)` on a value
     known only at run time) went into the sp_int raw */
  if (wi_argc > 0 && wi_argv) emit_with_index_offset(c, wi_argv[0], g_pre); else buf_puts(g_pre, "0");
  buf_puts(g_pre, ";\n");
  /* map! on a frozen receiver raises before the block runs, once the offset has run, as CRuby's */
  if (is_mapbang && array_frozen_cls(rt)) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, %s);\n", trecv, trecv, trecv, array_frozen_cls(rt));
  }
  /* an Integer or Float map's values each go in through the plain store of
     their kind (not one that can be nil): the result is made at the
     receiver's length and each value stored into its slot, as the plain
     map's are (emit_collect_expr); map! reads back the value it appended */
  int fresh = is_map && !is_mapbang && bn > 0 && map_fills_fresh(c, block, rk, resr.elem, bb[bn - 1]);
  int tfill = fresh ? ++g_tmp : -1;
  if (collecting) {
    emit_indent(g_pre, g_indent);
    if (fresh) buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new_fresh(sp_%sArray_length(_t%d)); sp_int _t%d = 0;\n", rk, tres, rk, k, trecv, tfill);
    else buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new();\n", rk, tres, rk);
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tres);
  }
  /* an Array's each.with_index keeps the headers of the arrays its block
     reads as `each` does (hc_iter_begin), so the walk's poll reloads none
     of them. Its own receiver is read through the temp it walks: a header
     the cache reloaded after a poll is the variable's, which a trap or
     another thread may have pointed at another array meanwhile. */
  Buf *ew_sv_pre = g_pre, *ew_pb = g_pre;
  void *ew_hc = is_each && !range_src ? hc_iter_begin(c, id, &ew_pb) : NULL;
  g_pre = ew_pb;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++, _t%d++) {\n",
             ti, ti, k, trecv, ti, tidx);

  int innerIndent = g_indent + 1;
  TyKind elem_t = rr.elem;
  Scope *csc = comp_scope_of(c, block);
  LocalVar *clv0 = (csc && p0) ? scope_local(csc, p0) : NULL;
  LocalVar *clv1 = (csc && p1) ? scope_local(csc, p1) : NULL;
  if (p0) {
    emit_indent(g_pre, innerIndent);
    if (clv0 && clv0->type == TY_POLY && !ty_is_untyped(elem_t)) {
      char src[256]; typed_elem_getf(src, sizeof src, rt, k, "_t%d, _t%d", trecv, ti);
      buf_printf(g_pre, "lv_%s = ", p0); emit_boxed_elem_read(c, elem_t, src, g_pre); buf_puts(g_pre, ";\n");
    }
    else { buf_printf(g_pre, "lv_%s = ", p0); bp_elem_read(c, block, BP0(c, block), k, trecv, ti, g_pre); buf_puts(g_pre, ";\n"); }
  }
  if (p1) {
    emit_indent(g_pre, innerIndent);
    if (clv1 && clv1->type == TY_POLY) buf_printf(g_pre, "lv_%s = sp_box_int(_t%d);\n", p1, tidx);
    /* (an index the body may set to nil holds its nil beside the value) */
    else if (clv1 && slot_is_oint(clv1)) buf_printf(g_pre, "lv_%s = sp_oint_of(_t%d);\n", p1, tidx);
    else buf_printf(g_pre, "lv_%s = _t%d;\n", p1, tidx);
  }
  /* each.with_index's body is a loop body, as `each`'s is (emit_loop_body):
     it polls as `each` does (a threaded program's safepoint, a delivered
     signal where no loop of the function encloses the walk); a `next` in
     it, inside a begin / rescue / ensure, unwinds only the frames the body
     opened and runs the ensure's skip (as does a `break` of a loop within
     the block; a block's own `break` is lowered before it gets here); and
     its `next` leaves this walk's pass, never assigning the value slot of a
     collecting block around it. */
  if (is_each) emit_loop_body(c, body, g_pre, innerIndent);
  else {
    /* an Integer or Float Array's kept element is read from the receiver,
       its nil kept (oget) */
    int num_keep = !range_src && k && rk && sp_streq(rk, k) && is_numeric_literal_tag(k);
    /* reject keeps the element it yielded, as it was before the block ran
       (CRuby's ary_reject); select reads it back afterwards, as rb_ary_elt
       does. An Integer or Float Array's is held here with its nil, and so is
       any element where the block names none (`reject.with_index { false }`
       has no parameter to push), boxed and rooted */
    int tkept = 0;
    if (is_rej && num_keep) {
      tkept = ++g_tmp;
      emit_indent(g_pre, innerIndent);
      buf_printf(g_pre, "%s _t%d = sp_%sArray_oget(_t%d, _t%d);\n", oint_ctype(elem_t), tkept, k, trecv, ti);
    }
    else if (is_rej && !p0) {
      tkept = ++g_tmp;
      char src[256]; typed_elem_getf(src, sizeof src, rt, k, "_t%d, _t%d", trecv, ti);
      emit_indent(g_pre, innerIndent); buf_printf(g_pre, "sp_RbVal _t%d = ", tkept);
      if (elem_t == TY_POLY) buf_puts(g_pre, src); else emit_boxed_elem_read(c, elem_t, src, g_pre);
      buf_printf(g_pre, "; SP_GC_ROOT_RBVAL(_t%d);\n", tkept);
    }
    /* a map that collects boxed values carries each one boxed, a `next`'s
       too, as a plain map does: a step slot of the tail's kind cut a `next`
       of another kind to it (a Float to an Integer) */
    IterStep st; emit_iter_step_open(c, block, !is_map || res_poly, innerIndent, &st);
    int saveInd = g_indent; g_indent = innerIndent;
    Buf vb; memset(&vb, 0, sizeof vb);
    TyKind body_ty = TY_UNKNOWN;
    /* select/reject test the block's value by Ruby's truthiness: an Integer
       0 keeps its element, and a boxed value is no C scalar (read raw, 0 was
       dropped and a boxed value did not build) */
    /* a typed map's value that can be nil (a `next nil`) is held in the
       step's oint slot and pushed with its nil, as a plain map's is
       (emit_collect_expr): read as a plain value, the nil raised */
    int vo = is_map && !res_poly && !is_mapbang && st.slot && oint_slot_is(st.slot);
    int want_str_h = is_map && !res_poly && rk && typed_elem_is_handle(array_kind_ty(rk));
    TyKind str_tail_ty = want_str_h ? iter_step_tail_ty(c, &st) : TY_UNKNOWN;
    int bad_str_tail = want_str_h &&
                       !ty_is_string(str_tail_ty) && !ty_is_nil_void_or_unknown(str_tail_ty) &&
                       !(str_tail_ty == TY_POLY && !is_mapbang) &&
                       !(!st.slot && ty_is_object(str_tail_ty) && comp_ary_is_str(c, ty_object_class(str_tail_ty)));
    int map_str_h = want_str_h && !bad_str_tail;
    if (vo) { body_ty = st.slot_ty; buf_printf(&vb, "_t%d", st.slot); }
    /* ... and so is a tail that can answer nil (`x > 1 ? nil : x`), read
       in its oint form */
    else if (is_map && !res_poly && !is_mapbang && !st.slot && *nil_store_sfx(c, rk, bb[bn - 1]) &&
             emit_iter_step_tail_o(c, &st, resr.elem, &vb))
      { vo = 1; body_ty = resr.elem; }
    else if (map_str_h) { body_ty = str_tail_ty; emit_iter_step_tail_handle(c, &st, &vb); }
    else if (is_map) body_ty = emit_iter_step_tail(c, &st, &vb);
    else emit_iter_step_cond(c, &st, 0, &vb);
    g_indent = saveInd;
    if (vo) {
      emit_indent(g_pre, innerIndent);
      emit_elem_entry(g_pre, 0, array_kind_ty(rk), rk, "push", "_nilable");
      buf_printf(g_pre, "(_t%d, %s);\n", tres, vb.p);
    }
    /* a number the step held boxed (a nil tail beside a `next v`) goes into
       the typed array with its nil, as emit_each_with_index_terminal pushes
       it: lifted as a plain number, the box did not build */
    else if (is_map && !res_poly && !is_mapbang && body_ty == TY_POLY &&
             (sp_streq(rk, "Int") || sp_streq(rk, "Float"))) {
      emit_indent(g_pre, innerIndent);
      emit_elem_entry(g_pre, 0, array_kind_ty(rk), rk, "push", "_nilable");
      buf_printf(g_pre, "(_t%d, %s(%s));\n", tres,
                 sp_streq(rk, "Float") ? "sp_unbox_ofloat" : "sp_unbox_oint", vb.p ? vb.p : "sp_box_nil()");
    }
    else if (is_map) {
      const char *sfx = nil_store_sfx(c, rk, bb[bn - 1]);
      const char *psfx = array_push_sfx(rk, sfx);
      emit_indent(g_pre, innerIndent);
      if (fresh) buf_printf(g_pre, "sp_%sArray_put_fresh(_t%d, _t%d++, ", rk, tres, tfill);
      else { emit_elem_entry(g_pre, 0, array_kind_ty(rk), rk, "push", sfx); buf_printf(g_pre, "(_t%d, ", tres); }
      if (res_poly && body_ty != TY_POLY) {
        Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_text(c, body_ty, vb.p ? vb.p : "", &bx);
        buf_puts(g_pre, bx.p ? bx.p : ""); free(bx.p);
      }
      else if (bad_str_tail) {
        /* map! writes back into the receiver's own typed String array; a block
           value of a non-String or untyped class cannot be stored in it */
        unsupported_feature(c, id,
          body_ty == TY_POLY
            ? "map!.with_index with a block whose value is untyped, on a typed Array"
            : is_mapbang
              ? "map!.with_index with a non-String block value on a String Array"
              : "map.with_index with a non-String block value into a String Array");
        buf_puts(g_pre, "(sp_String *)NULL");
      }
      else if (!res_poly && body_ty == TY_POLY && is_mapbang && !sp_streq(rk, "Int") && !sp_streq(rk, "Float")) {
        /* map! writes back into the receiver's own typed array, and a
           boxed block value (a proc's, `map!.with_index(&pr)`) may be any
           class; the typed array cannot take it, and an unchecked store did
           not build */
        unsupported_feature(c, id, "map!.with_index with a block whose value is untyped, on a typed Array");
        buf_puts(g_pre, "0");
      }
      else if (map_str_h) buf_puts(g_pre, vb.p ? vb.p : "(sp_String *)NULL");
      else if (!res_poly) {
        Buf sk = {0};
        emit_typed_sink_text(c, bb[bn - 1], oint_kind(ty_array_elem(array_kind_ty(rk))) ? ty_array_elem(array_kind_ty(rk)) : TY_UNKNOWN, vb.p ? vb.p : "", &sk);
        emit_lifted(c, g_pre, rk, psfx, sk.p ? sk.p : ""); free(sk.p);
      }
      else buf_puts(g_pre, vb.p ? vb.p : "");
      buf_puts(g_pre, ");\n");
      if (is_mapbang) {
        /* map! stores each value into the receiver as the block answers
           it, as CRuby's does: a later run of the block that reads the
           receiver sees the elements written before, and a `break` keeps
           them */
        emit_indent(g_pre, innerIndent);
        if (sp_streq(rk, "Int") || sp_streq(rk, "Float"))
          buf_printf(g_pre, "sp_%sArray_oset(_t%d, _t%d, sp_%sArray_oget(_t%d, sp_%sArray_length(_t%d) - 1));\n", rk, trecv, ti, rk, tres, rk, tres);
        else if (sp_streq(rk, "Str"))
          buf_printf(g_pre, "sp_StrArray_set_e(_t%d, _t%d, sp_StrArray_get_e(_t%d, sp_StrArray_length(_t%d) - 1));\n", trecv, ti, tres, tres);
        else
          buf_printf(g_pre, "sp_%sArray_set(_t%d, _t%d, sp_%sArray_get(_t%d, sp_%sArray_length(_t%d) - 1));\n", rk, trecv, ti, rk, tres, rk, tres);
      }
    }
    else {  /* select / reject: push the element on the (negated) predicate */
      emit_indent(g_pre, innerIndent);
      buf_printf(g_pre, "if (%s(", is_rej ? "!" : "");
      buf_puts(g_pre, vb.p ? vb.p : ""); buf_puts(g_pre, ")) ");
      if (num_keep) {
        /* reject's element was held before the block; select's is read now */
        char kept[96];
        if (tkept) snprintf(kept, sizeof kept, "_t%d", tkept);
        else snprintf(kept, sizeof kept, "sp_%sArray_oget(_t%d, _t%d)", k, trecv, ti);
        buf_printf(g_pre, "sp_%sArray_push_o(_t%d, %s);\n", rk, tres, kept);
      }
      else if (!p0) {
        int rk_h = rk && typed_elem_is_handle(array_kind_ty(rk));
        if (rk_h) {
          buf_printf(g_pre, "sp_StrArray_push_e(_t%d, ", tres);
          if (tkept) buf_printf(g_pre, "sp_strface_h_box(_t%d)", tkept);
          else if (typed_elem_is_handle(rt))
            buf_printf(g_pre, "sp_StrArray_get_e(_t%d, _t%d)", trecv, ti);
          else {
            char src[256]; typed_elem_getf(src, sizeof src, rt, k, "_t%d, _t%d", trecv, ti);
            buf_printf(g_pre, "sp_strface_h_bytes(%s)", src);
          }
          buf_puts(g_pre, ");\n");
        }
        else {
          Buf pv = {0};
          if (tkept) {
            char held[24]; snprintf(held, sizeof held, "_t%d", tkept);
            if (res_poly) buf_puts(&pv, held); else emit_unbox_text(c, resr.elem, held, &pv);
          } else {
            char src[256]; typed_elem_getf(src, sizeof src, rt, k, "_t%d, _t%d", trecv, ti);
            if (res_poly && elem_t != TY_POLY) emit_boxed_elem_read(c, elem_t, src, &pv);
            else buf_puts(&pv, src);
          }
          emit_kind_push(c, g_pre, rk, tres, pv.p); buf_puts(g_pre, ";\n"); free(pv.p);
        }
      }
      else if (rk && typed_elem_is_handle(array_kind_ty(rk))) {
        int p0_h = clv0 && repr_of_slot(c, clv0).handle;
        int p0_poly = clv0 && clv0->type == TY_POLY;
        buf_printf(g_pre, "sp_StrArray_push_e(_t%d, ", tres);
        if (p0_h) buf_printf(g_pre, "lv_%s", p0);
        else if (p0_poly) buf_printf(g_pre, "sp_strface_h_box(lv_%s)", p0);
        else buf_printf(g_pre, "sp_strface_h_bytes(lv_%s)", p0);
        buf_puts(g_pre, ");\n");
      }
      else { Buf pv = {0}; buf_printf(&pv, "lv_%s", p0); emit_kind_push(c, g_pre, rk, tres, pv.p); buf_puts(g_pre, ";\n"); free(pv.p); }
    }
    free(vb.p);
  }
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  g_pre = ew_sv_pre;
  hc_iter_end(ew_hc, &ew_pb, g_indent, 1);
  if (fresh) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_%sArray_end_fresh(_t%d, _t%d);\n", rk, tres, tfill); }
  /* a kept element carries the receiver's nils (the map arm notes its own) */
  if (collecting && !is_map && !range_src && k && rk && sp_streq(rk, k) && (is_numeric_literal_tag(k))) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_%sArray_nil_from(_t%d, _t%d);\n", k, tres, trecv);
  }

  if (is_mapbang) buf_printf(b, "_t%d", trecv);   /* map! returns the mutated receiver */
  else if (collecting) buf_printf(b, "_t%d", tres);
  else if (range_src) {
    /* each yields the Range itself, boxed where the call's value is a boxed
       one (a method's tail typed for any value, a boxed slot) */
    char rv[32]; snprintf(rv, sizeof rv, "_t%d", trng);
    if (repr_as_ty(c, id) == TY_POLY) emit_boxed_text(c, TY_RANGE, rv, b);
    else buf_puts(b, rv);
  }
  else buf_printf(b, "_t%d", trecv);  /* each.with_index yields the receiver */
  return 1;
}

/* <stored enumerator>.with_index(off) { |x, i| } in VALUE position: drain
   the snapshot once, drive the block with the offset index, and yield the
   enumerator's with_index return -- the boxed source for an each-family
   enumerator (the meth-gated runtime helper raises loudly for a stored
   collector enumerator, whose result we cannot rebuild here). The statement
   form is served by the iter emitter; immediate array chains by
   emit_with_index_expr above. Returns 1 if handled. */

/* Is `id` a find, detect or take_while with a block on an Enumerator, whose
   block emit_enum_find_expr runs under the setjmp StopIteration longjmps to?
   The emitter asks it, and so does the volatile analysis
   (is_setjmp_construct): a local the block writes is read after that longjmp. */
int is_enum_pull_walk(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!name || !is_find_or_take_while(name)) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || repr_as_ty(c, recv) != TY_ENUMERATOR) return 0;
  /* find(ifnone) { }: the proc answers when nothing matched, exactly as the
     array form serves it. Any other argument stays a loud reject. (#3814) */
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (argc > 0 && (argc != 1 || !argv || sp_streq(name, "take_while") ||
                   repr_as_ty(c, argv[0]) != TY_PROC)) return 0;
  /* the program's own Enumerator method of the name is the call's target */
  const CallPlan up = cplan_user(c, id);
  return !(up.mi >= 0 && up.via == UC_REOPEN);
}

/* enum.find/detect/take_while { |v| pred } driven lazily via #next inside a
   StopIteration setjmp frame (the Kernel#loop pattern), so an infinite
   generator enum (blockless `loop`, possibly .with_index-chained) works and
   a finite enum without a match yields nil (#3236). A user `break val` in
   the block routes through the enclosing break wrapper as usual. */
int emit_enum_find_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int take = name && sp_streq(name, "take_while");
  int inc = name && (is_membership_alias(name));
  /* any? / all? / none? / one? with no block: each element's truth, or a
     pattern's === of it, pulled until the answer is known */
  int quant = name && is_quantifier(name) && nt_ref(nt, id, "block") < 0;
  if (!inc && !quant && !is_enum_pull_walk(c, id)) return 0;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  int iargc; const int *iargv = nt_call_args(nt, id, &iargc);
  /* `find(&pr)`: a Proc drives the test in place of a literal block, called
     once per pulled element (an Enumerable class's find reached this pull
     loop and was refused for having no BlockNode) */
  int pblk = -1;
  if (inc) {
    /* include?/member? scan for one value: no block, exactly one argument */
    if (block >= 0 || iargc != 1 || !iargv) return 0;
  }
  else if (quant) {
    if (iargc > 1 || (iargc == 1 && !iargv)) return 0;
  }
  else if (block >= 0 && nt_kind(nt, block) == NK_BlockArgumentNode) {
    pblk = nt_ref(nt, block, "expression");
    /* a boxed one (a proc's own &blk) is unwrapped, and a box holding no
       callable raises the TypeError CRuby's `&` conversion does */
    if (pblk < 0 || (repr_as_ty(c, pblk) != TY_PROC && repr_as_ty(c, pblk) != TY_POLY)) return 0;
  }
  else if (block < 0 || nt_kind(nt, block) != NK_BlockNode) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || repr_as_ty(c, recv) != TY_ENUMERATOR) return 0;
  /* the program's own Enumerator method of the name is the call's target */
  { const CallPlan up = cplan_user(c, id);
    if (up.mi >= 0 && up.via == UC_REOPEN) return 0; }
  int f_ifnone = !inc && !quant && iargc == 1;   /* the one argument is_enum_pull_walk takes */
  int noblk = inc || quant || pblk >= 0;
  int body = noblk ? -1 : nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  Scope *bsc = noblk ? NULL : comp_scope_of(c, block);
  /* the receiver first, as CRuby evaluates it before the arguments; its run
     starts after them, which a source they change is read through */
  int trecv = ++g_tmp, te = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_Enumerator", trecv, rb.p ? rb.p : "", "\n");
  free(rb.p);
  /* the sought value is evaluated once, before the pull loop */
  int tneedle = 0;
  if (inc || (quant && iargc == 1)) {
    tneedle = ++g_tmp;
    tneedle = hold_operand_pre(c, iargv[0], TY_POLY, 1, tneedle, 1);
  }
  int q_all = quant && sp_streq(name, "all?"), q_none = quant && sp_streq(name, "none?");
  int q_one = quant && sp_streq(name, "one?");

  int tres = ++g_tmp, tv = ++g_tmp, tg = ++g_tmp;
  int tfn = f_ifnone ? ++g_tmp : -1;
  if (f_ifnone) {
    /* bound up front (CRuby evaluates arguments first); the found flag keeps a
       matched nil element from calling the proc */
    Buf nb; memset(&nb, 0, sizeof nb); emit_expr(c, iargv[0], &nb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_Proc *_t%d = %s; SP_GC_ROOT(_t%d); int _tf%d = 0;\n",
               tfn, nb.p ? nb.p : "NULL", tfn, tfn);
    free(nb.p);
  }
  int tpr = pblk >= 0 ? ++g_tmp : -1;
  if (pblk >= 0) {
    Buf pb; memset(&pb, 0, sizeof pb); emit_expr(c, pblk, &pb);
    int boxed = repr_as_ty(c, pblk) == TY_POLY;
    emit_indent(g_pre, g_indent);
    emit_root_ptrf(g_pre, "sp_Proc", tpr, "\n", "%s%s%s", boxed ? "sp_poly_to_proc(" : "", pb.p ? pb.p : "NULL", boxed ? ")" : "");
    free(pb.p);
    g_cgp.needs_proc_poly_argslot = 1;
  }
  emit_indent(g_pre, g_indent);
  emit_root_ptrf(g_pre, "sp_Enumerator", te, "\n", "sp_enum_fresh_run(_t%d)", trecv);
  emit_indent(g_pre, g_indent);
  /* take_while collects the passing prefix; find/detect keep one element;
     include?/member? answer whether the scan ever hit the sought value */
  if (inc)
    buf_printf(g_pre, "int _t%d = FALSE;\n", tres);
  /* (one? counts the hits; the others hold the answer, flipped by the
     element that decides it. volatile: the count is read after the
     StopIteration's longjmp, where a register copy of it is the one
     setjmp saved, 0) */
  else if (quant)
    buf_printf(g_pre, "volatile int _t%d = %s;\n", tres, (q_all || q_none) ? "TRUE" : "0");
  else if (take)
    emit_root_new(g_pre, "sp_PolyArray", tres, "\n");
  else
    emit_root_rbval(g_pre, tres, NULL, "\n");
  emit_indent(g_pre, g_indent);
  emit_root_rbval(g_pre, tv, NULL, "\n");
  /* However the walk is left, the source's run is closed: its `ensure` runs before the call answers */
  int region = !g_exc_abort && g_cg.fn.ensure_depth < MAX_ENSURE_DEPTH;
  int eid = region ? ++g_tmp : 0;
  if (region) emit_walk_ensure_open(c, eid, g_pre, g_indent);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "int _t%d = sp_gc_nroots; (void)_t%d;\n", tg, tg);
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "sp_exc_check_depth();\n");
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "sp_rescue_mark[sp_exc_top] = sp_rescue_sp; sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;\n");
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "if (setjmp(sp_exc_stack[sp_exc_top-1]) == 0) {\n");
  g_cg.fn.exc_frame_depth++;   /* (a return in the block pops this frame too) */
  /* (an ensure in the block ends its own jumps there, not in the walk's region) */
  CgLoopState sv_loop = g_cg.loop;
  g_cg.loop.exc_base = g_cg.fn.exc_frame_depth; g_cg.loop.rescue_base = g_cg.fn.rescue_save_depth; g_cg.loop.ensure_base = g_cg.fn.ensure_depth;
  emit_indent(g_pre, g_indent + 1);
  buf_puts(g_pre, "for (;;) {\n");
  int din = g_indent + 2;
  emit_indent(g_pre, din);
  buf_printf(g_pre, "_t%d = sp_enum_next_item(_t%d);\n", tv, te);
  if (!take && !inc) {
    emit_indent(g_pre, din);
    buf_printf(g_pre, "_t%d = sp_enum_step_item(_t%d->yields_pair, _t%d);\n", tv, te, tv);
  }
  if (inc) {
    emit_indent(g_pre, din);
    buf_printf(g_pre, "if (sp_poly_rb_equal(_t%d, _t%d)) { _t%d = TRUE; break; }\n", tv, tneedle, tres);
  }
  if (quant) {
    char hit[96];
    if (iargc == 1) snprintf(hit, sizeof hit, "%s(_t%d, _t%d)", pattern_eqq_fn(), tneedle, tv);
    else snprintf(hit, sizeof hit, "sp_poly_truthy(_t%d)", tv);
    emit_indent(g_pre, din);
    if (q_all) buf_printf(g_pre, "if (!%s) { _t%d = FALSE; break; }\n", hit, tres);
    else if (q_none) buf_printf(g_pre, "if (%s) { _t%d = FALSE; break; }\n", hit, tres);
    else if (q_one) buf_printf(g_pre, "if (%s && ++_t%d > 1) break;\n", hit, tres);
    else buf_printf(g_pre, "if (%s) { _t%d = 1; break; }\n", hit, tres);
  }
  /* bind block params: an optional, a rest, a post or a keyword by the proc
     distribution (find yields the step's item as one value, take_while each
     value the step yielded); else two or more params autosplat an array
     element, and one binds it, or for take_while the first of the values a
     step yielded */
  char vals[96];
  if (take) snprintf(vals, sizeof vals, "sp_yielded_args(_t%d->yields_pair, _t%d)", te, tv);
  else snprintf(vals, sizeof vals, "sp_yielded_args(0, _t%d)", tv);
  if (!noblk && !emit_boxed_step_binds(c, block, vals, g_pre, din, 0)) {
    for (int k = 0; block_param_name(c, block, k); k++) {
      const char *pk = block_param_name(c, block, k);
      LocalVar *lvk = bsc ? scope_local(bsc, pk) : NULL;
      if (!lvk) continue;   /* a discard param (`_`) has no declared local: skip */
      Repr pr = repr_of_slot(c, lvk);
      char vx[96];
      if (block_param_name(c, block, 1)) snprintf(vx, sizeof vx, "sp_poly_massign_get(_t%d, %d)", tv, k);
      else if (take) snprintf(vx, sizeof vx, "sp_yielded_first(_t%d->yields_pair, _t%d)", te, tv);
      else snprintf(vx, sizeof vx, "_t%d", tv);
      emit_indent(g_pre, din);
      buf_printf(g_pre, "lv_%s = ", rename_local(pk));
      if (pr.as_ty == TY_POLY) buf_puts(g_pre, vx);
      else if (slot_is_oint(lvk)) emit_unbox_nilable_repr(c, pr, vx, g_pre);
      else emit_unbox_repr(c, pr, vx, g_pre);
      buf_puts(g_pre, ";\n");
    }
  }
  { int sv_in = g_indent; g_indent = din;
    /* a body with a `next` or a `redo` of its own runs in the step's frame,
       its answer (a next's too) in the step's slot: run as the loop's own
       statements, the next was a `continue` that skipped the test */
    IterStep st;
    int framed = !noblk && iter_step_needs_frame(c, block);
    if (framed) emit_iter_step_open(c, block, 1, din, &st);
    else emit_iter_step_lead(c, body, bn - 1, g_pre, din);
    if (bn > 0 || pblk >= 0) {
      int tt = ++g_tmp;
      if (pblk >= 0) {
        emit_indent(g_pre, din);
        /* the element the block would have bound: take_while's first value */
        char vx[96];
        if (take) snprintf(vx, sizeof vx, "sp_yielded_first(_t%d->yields_pair, _t%d)", te, tv);
        else snprintf(vx, sizeof vx, "_t%d", tv);
        buf_printf(g_pre, "_sp_proc_poly_args[0] = %s;\n", vx);
        emit_indent(g_pre, din);
        buf_printf(g_pre, "sp_RbVal _t%d = ((void)sp_proc_call(_t%d, 1, (sp_int[16]){sp_poly_slot_i(_sp_proc_poly_args[0])}), _sp_proc_poly_ret);\n",
                   tt, tpr);
      }
      else {
        Buf tb; memset(&tb, 0, sizeof tb);
        if (framed) emit_iter_step_tail(c, &st, &tb);
        else emit_boxed(c, bb[bn - 1], &tb);
        emit_indent(g_pre, din);
        buf_printf(g_pre, "sp_RbVal _t%d = %s;\n", tt, tb.p ? tb.p : "sp_box_nil()");
        free(tb.p);
      }
      emit_indent(g_pre, din);
      if (take)
        buf_printf(g_pre, "if (!sp_poly_truthy(_t%d)) break;\n"
                          "        sp_PolyArray_push(_t%d, sp_enum_step_item(_t%d->yields_pair, _t%d));\n",
                   tt, tres, te, tv);
      else if (f_ifnone)
        buf_printf(g_pre, "if (sp_poly_truthy(_t%d)) { _t%d = _t%d; _tf%d = 1; break; }\n",
                   tt, tres, tv, tfn);
      else
        buf_printf(g_pre, "if (sp_poly_truthy(_t%d)) { _t%d = _t%d; break; }\n", tt, tres, tv);
    }
    g_indent = sv_in; }
  emit_indent(g_pre, g_indent + 1);
  buf_puts(g_pre, "}\n");
  emit_indent(g_pre, g_indent + 1);
  buf_puts(g_pre, "SP_EXC_POP(1);\n");
  g_cg.loop = sv_loop;
  g_cg.fn.exc_frame_depth--;
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "}\n");
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "else {\n");
  emit_indent(g_pre, g_indent + 1);
  buf_puts(g_pre, "sp_exc_top--;\n");
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_gc_nroots = _t%d; sp_rescue_sp = sp_rescue_mark[sp_exc_top];\n", tg);
  emit_indent(g_pre, g_indent + 1);
  buf_puts(g_pre, "if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();\n");
  emit_indent(g_pre, g_indent + 1);
  buf_puts(g_pre, "if (!sp_exc_cls_matches((const char *)sp_last_exc_cls, \"StopIteration\")) { sp_pending_exc_obj = sp_exc_obj[sp_exc_top]; sp_bt_keep = 1; sp_raise_cls(sp_exc_cls[sp_exc_top], sp_exc_msg[sp_exc_top]); }\n");
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "}\n");
  EnsureCtx completed;
  if (region) completed = emit_walk_ensure_cleanup(eid, g_pre, g_indent);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_enum_run_close(_t%d, _t%d->fib);\n", te, te);
  if (region) emit_walk_ensure_finish(c, &completed, g_pre, g_indent);
  if (f_ifnone) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (!_tf%d) _t%d = ((void)sp_proc_call(_t%d, 0, (sp_int[16]){0}), _sp_proc_poly_ret);\n",
               tfn, tres, tfn);
  }
  if (q_one) buf_printf(b, "(_t%d == 1)", tres);
  else buf_printf(b, "_t%d", tres);
  return 1;
}

int emit_enum_with_index_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || !sp_streq(name, "with_index")) return 0;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || repr_as_ty(c, recv) != TY_ENUMERATOR) return 0;
  int wargc; const int *wargv = nt_call_args(nt, id, &wargc);
  if (wargc > 1) return 0;
  const char *p0_orig = block_param_name(c, block, 0);
  const char *p0 = p0_orig ? rename_local(p0_orig) : NULL;
  const char *p1_orig = block_param_name(c, block, 1);
  const char *p1 = p1_orig ? rename_local(p1_orig) : NULL;
  int body = nt_ref(nt, block, "body");
  /* Collect the block results as we drive it; the return value is then decided by
     the enumerator's method at run time: a map/collect enumerator returns the
     collected array (#2510), each/each_with_index the source receiver. */
  int te = ++g_tmp, ta = ++g_tmp, ti = ++g_tmp, toff = ++g_tmp;
  int tres = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_Enumerator", te, rb.p ? rb.p : "", "\n");
  free(rb.p);
  emit_indent(g_pre, g_indent);
  emit_root_new(g_pre, "sp_PolyArray", tres, "\n");
  /* (the offset is with_index's argument: it is evaluated before the walk starts, so the walk sees a receiver
     the offset expression changed) */
  Buf ob; memset(&ob, 0, sizeof ob);
  if (wargc == 1 && wargv) emit_int_expr_bound(c, wargv[0], "0", &ob);
  else buf_puts(&ob, "0");
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = %s;\n", toff, ob.p ? ob.p : "0");
  free(ob.p);
  /* (a gsub or gsub! Enumerator's substitution is walked match by match: each search runs after the block call
     of the match before it, so it reads the pattern and the receiver as that block left them) */
  int tw = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_GsubWalk _t%d; sp_enum_gsub_walk_init(&_t%d, _t%d); SP_GC_ROOT_RBVAL(_t%d.pat); SP_GC_ROOT_STR(_t%d.s); SP_GC_ROOT(_t%d.out);\n",
             tw, tw, te, tw, tw, tw);
  /* (a generator's elements are pulled as the block asks for them, and its
     value is the answer: sp_enum_with_index_streams) */
  int ts = ++g_tmp, tr = ++g_tmp, tf = ++g_tmp, tc = ++g_tmp, tx = ++g_tmp, tg = ++g_tmp, tfeed = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_bool _t%d = !_t%d.e && sp_enum_with_index_streams(_t%d);"
                    " sp_Enumerator *_t%d = _t%d ? sp_enum_prepare_run(_t%d) : NULL; SP_GC_ROOT(_t%d);"
                    " sp_Fiber *_t%d = _t%d ? sp_enum_run_fiber(_t%d) : NULL; SP_GC_ROOT(_t%d); sp_int _t%d = 0;\n",
             ts, tw, te, tr, ts, te, tr, tf, ts, tr, tf, tc);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil(), _t%d = sp_box_nil(), _t%d = sp_box_nil();"
                    " SP_GC_ROOT_RBVAL(_t%d); SP_GC_ROOT_RBVAL(_t%d); SP_GC_ROOT_RBVAL(_t%d);\n",
             tx, tg, tfeed, tx, tg, tfeed);
  emit_indent(g_pre, g_indent);
  emit_root_ptrf(g_pre, "sp_PolyArray", ta, "\n", "(_t%d.e || _t%d) ? sp_PolyArray_new() : sp_Enumerator_to_a(_t%d)", tw, ts, te);
  /* (whether the answer needs each block value copied, asked once) */
  int tk = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "int _t%d = sp_enum_with_index_copies(_t%d);\n", tk, te);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d.e ? sp_enum_gsub_walk_next(&_t%d, _t%d) :"
                    " _t%d ? sp_enum_with_index_gen_pull(_t%d, &_t%d, &_t%d, _t%d, &_t%d, &_t%d) : _t%d < sp_PolyArray_length(_t%d); _t%d++) {\n",
             ti, tw, tw, ta, ts, tr, tf, tc, tfeed, tx, tg, ti, ta, ti);
  Scope *bs = comp_scope_of(c, block);
  if (p0) {
    LocalVar *b0 = p0_orig ? scope_local(bs, p0_orig) : NULL;
    Repr p0r = (b0 && b0->type != TY_UNKNOWN) ? repr_of_slot(c, b0) : (Repr){ .as_ty = TY_POLY };
    TyKind p0t = p0r.as_ty;
    char vb0[96];
    snprintf(vb0, sizeof vb0, "(_t%d ? _t%d : sp_PolyArray_get(_t%d, _t%d))", ts, tx, ta, ti);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "lv_%s = ", p0);
    if (p0t == TY_POLY) buf_puts(g_pre, vb0);
    else emit_unbox_repr(c, p0r, vb0, g_pre);
    buf_puts(g_pre, ";\n");
  }
  if (p1) {
    LocalVar *b1 = p1_orig ? scope_local(bs, p1_orig) : NULL;
    TyKind p1t = (b1 && b1->type != TY_UNKNOWN) ? b1->type : TY_POLY;
    emit_indent(g_pre, g_indent + 1);
    if (p1t == TY_POLY)
      buf_printf(g_pre, "lv_%s = sp_box_int(_t%d + _t%d);\n", p1, ti, toff);
    else if (b1 && slot_is_oint(b1))
      buf_printf(g_pre, "lv_%s = sp_oint_of(_t%d + _t%d);\n", p1, ti, toff);
    else
      buf_printf(g_pre, "lv_%s = _t%d + _t%d;\n", p1, ti, toff);
  }
  {
    int tv = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    /* nil until the block assigns it, so a bare `next` collects nil;
       rooted where an `ensure` runs before the push (bv_root_tmp) */
    buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();", tv);
    bv_root_tmp(c, block, TY_POLY, tv, g_pre);
    char dv[24]; snprintf(dv, sizeof dv, "_t%d", tv);
    emit_block_value_into(c, block, dv, 1, BV_DEST_DEFAULT, g_indent + 1);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d.e) sp_enum_gsub_walk_put(&_t%d, _t%d);\n", tw, tw, tv);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "else if (_t%d) _t%d = _t%d;\n", ts, tfeed, tv);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "else sp_PolyArray_push(_t%d, _t%d ? sp_enum_with_index_copy(_t%d, _t%d) : _t%d);\n", tres, tk, tk, tv, tv);
    /* (a map! Enumerator's each writes its slot as the block answers, which a later call of the block reads:
       sp_enum_bang_map_put; the kept answer below writes them all again) */
    if (an_calls_named_first(c, "map!") >= 0 || an_calls_named_first(c, "collect!") >= 0) {
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "if (!_t%d.e && !_t%d) sp_enum_bang_map_put(_t%d, _t%d, _t%d);\n", tw, ts, te, ti, tv);
    }
  }
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (_t%d) sp_enum_run_close(_t%d, _t%d);\n", ts, tr, tf);
  /* The kept answer is boxed, whatever the enumerator's method. The
     consumer takes the node's own type: a dispatch arm declares its slot
     by it (an sp_StrArray * for a map over Strings, through a boxed
     receiver whose other arms are user methods) and the box could not be
     assigned to it, so a concrete type is unboxed here. */
  char kept[200];
  snprintf(kept, sizeof kept, "(_t%d.e ? sp_enum_gsub_walk_finish(&_t%d) : _t%d ? _t%d : sp_enum_with_index_kept(_t%d, _t%d, _t%d))",
           tw, tw, ts, tg, te, ta, tres);
  Repr kr = repr_of(c, id);
  TyKind kt = kr.as_ty;
  if (kr.kind == RK_BOXED || kt == TY_POLY || kt == TY_UNKNOWN || kt == TY_NIL || kt == TY_VOID) buf_puts(b, kept);
  else emit_unbox_text(c, kt, kept, b);
  (void)body;
  return 1;
}

enum { PRED_BOOL, PRED_ALWAYS, PRED_NEVER, PRED_POLY };

/* Update the all? flag or count truthy block results, using Ruby truthiness
   even for a concrete non-bool result (#3141). */
static void emit_pred_cond(Buf *b, int pred_kind, const char *cond, int acc, int is_all) {
  if (is_all) {
    /* Record failure directly: the block can change the receiver's length. */
    switch (pred_kind) {
      case PRED_ALWAYS: buf_printf(b, "(void)(%s);\n", cond); break;
      case PRED_NEVER: buf_printf(b, "{ (void)(%s); _t%d = FALSE; break; }\n", cond, acc); break;
      case PRED_POLY: buf_printf(b, "if (!sp_poly_truthy(%s)) { _t%d = FALSE; break; }\n", cond, acc); break;
      default: buf_printf(b, "if (!(%s)) { _t%d = FALSE; break; }\n", cond, acc); break;
    }
    return;
  }
  switch (pred_kind) {
    case PRED_ALWAYS: buf_printf(b, "{ (void)(%s); _t%d++; }\n", cond, acc); break;
    case PRED_NEVER: buf_printf(b, "(void)(%s);\n", cond); break;
    case PRED_POLY: buf_printf(b, "if (sp_poly_truthy(%s)) _t%d++;\n", cond, acc); break;
    default: buf_printf(b, "if (%s) _t%d++;\n", cond, acc); break;
  }
}
/* index / rindex WITH A BLOCK on a poly receiver.
   The typed-array emitter is keyed on the storage kind, so a value only known
   to be an array at run time never reached it and the call fell through to the
   unresolved-call raise -- while every sibling name (find, select, count) had
   a poly loop of its own. Same loop, answering the index or nil (#3409).
   find_index used to be here too: now a Ruby definition (builtins/
   enumerable.rb), it goes through the generic __enum_find_index__ dispatch
   the same way find/detect/count do. Leaving it here raced that dispatch --
   this loop is unconditionally hoisted into g_pre ahead of the runtime
   is_a? guard the dispatch builds when some instantiated class defines its
   own find_index (any Enumerable includer does now that Enumerable#find_index
   is real, `require "set"` among them), corrupting the guarded branch's temps
   even on a receiver no such class ever holds: a poly-typed method answering
   different array types per call site answered nil for every element once
   Set was merely required, nowhere near the call site or the value itself. */
int emit_find_index_poly_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || !(is_string_index(name))) return 0;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  int recv = nt_ref(nt, id, "receiver");
  if (block < 0 || recv < 0) return 0;
  if (repr_of(c, recv).kind != RK_BOXED) return 0;
  /* index(v) { } is the value form: the block is not used */
  { int fac = 0; call_args(nt, id, &fac); if (fac > 0) return 0; }
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return 0;
  int rev = sp_streq(name, "rindex");
  const char *p0raw = block_param_name(c, block, 0);
  const char *p0 = p0raw ? rename_local(p0raw) : NULL;
  int trecv = ++g_tmp, tlen = ++g_tmp, ti = ++g_tmp, tres = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_RbVal _t%d = %s;\n", trecv, rb.p ? rb.p : "sp_box_nil()"); free(rb.p);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", trecv);
  /* (a nil, Hash, Range or Enumerator receiver has no index or rindex, nor has an instance of a class
     (a Struct, a Set) while no class of the program defines the name) */
  char ucls[48] = "";
  if (!an_user_defines_method(c, name)) snprintf(ucls, sizeof ucls, " || _t%d.cls_id >= 0", trecv);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (_t%d.tag == SP_TAG_NIL || (_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (sp_poly_is_hash_kind(_t%d.cls_id) || sp_poly_is_range_kind(_t%d.cls_id) || _t%d.cls_id == SP_BUILTIN_ENUMERATOR%s))) sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));\n",
             trecv, trecv, trecv, trecv, trecv, trecv,
             ucls, name, trecv);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (sp_poly_is_user_obj(_t%d)) sp_raise_poly_nomethod(\"%s\", _t%d);\n", trecv, name, trecv);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = sp_poly_arr_len_ex(_t%d);\n", tlen, trecv);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_oint _t%d = sp_oint_nil();\n", tres);
  emit_indent(g_pre, g_indent);
  if (rev)
    /* (stepping from the length the block leaves, as CRuby's reverse_each does) */
    buf_printf(g_pre, "for (sp_int _t%d = _t%d - 1; _t%d >= 0; _t%d = (_t%d < sp_poly_arr_len_ex(_t%d) ? _t%d : sp_poly_arr_len_ex(_t%d)) - 1) {\n",
               ti, tlen, ti, ti, ti, trecv, ti, trecv);
  else
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) {\n", ti, ti, tlen, ti);
  int bi = g_indent + 1;
  int nparam = 0; while (block_param_name(c, block, nparam)) nparam++;
  if (block_rest_name(c, block) && *block_rest_name(c, block)) {
    /* (a rest, `|*v|` or `|a, *v|`, takes the element as one yielded value: bound to nothing, its reads
       were nil) */
    char vals[96]; snprintf(vals, sizeof vals, "sp_yielded_args(0, sp_poly_each_elem(_t%d, _t%d))", trecv, ti);
    emit_boxed_step_binds(c, block, vals, g_pre, bi, 0);
  }
  else if (nparam >= 2 && !block_param_is_multi(c, block, 0)) {
    /* a Hash receiver renders each entry as a boxed [k, v] pair, which a
       two-parameter block autosplats -- the same binding the spliced loops do */
    int te = ++g_tmp;
    emit_indent(g_pre, bi);
    emit_root_rbvalf(g_pre, te, "\n", "sp_poly_each_elem(_t%d, _t%d)", trecv, ti);
    emit_autosplat_params(c, block, nparam, te, bi);
  }
  else if (p0) {
    Scope *blkv = comp_scope_of(c, block);
    LocalVar *plv = (blkv && p0raw) ? scope_local(blkv, p0raw) : NULL;
    TyKind pt = plv ? plv->type : TY_POLY;
    char src[64]; snprintf(src, sizeof src, "sp_poly_each_elem(_t%d, _t%d)", trecv, ti);
    emit_indent(g_pre, bi);
    emit_block_param_from_boxed(c, p0, pt, src, plv, g_pre);
  }
  emit_iter_step_lead(c, body, bn - 1, g_pre, bi);
  int sv = g_indent; g_indent = bi;
  /* (the tail as the leading statements: the block's own call, not the arm's, step_arm_begin) */
  int arm = step_arm_begin();
  Buf cb; memset(&cb, 0, sizeof cb); emit_expr(c, bb[bn - 1], &cb);
  step_arm_end(c, arm);
  g_indent = sv;
  /* Ruby truthiness: a poly condition consults the tag, a nil/void one is
     constant false, and every other type is truthy even at zero. */
  Repr bvr = repr_of(c, bb[bn - 1]);
  TyKind bvt = bvr.as_ty;
  emit_indent(g_pre, bi);
  if (ty_is_nil_or_void(bvt) || (bvt == TY_UNKNOWN && block_tail_leaves(c, bb[bn - 1])))
    buf_printf(g_pre, "(void)(%s);\n", cb.p ? cb.p : "0");
  else if (bvr.kind == RK_BOXED || bvt == TY_UNKNOWN)
    buf_printf(g_pre, "if (sp_poly_truthy(%s)) { _t%d = sp_oint_of(_t%d); break; }\n", cb.p ? cb.p : "0", tres, ti);
  else if (bvt == TY_BOOL)
    buf_printf(g_pre, "if (%s) { _t%d = sp_oint_of(_t%d); break; }\n", cb.p ? cb.p : "0", tres, ti);
  else
    buf_printf(g_pre, "{ (void)(%s); _t%d = sp_oint_of(_t%d); break; }\n", cb.p ? cb.p : "0", tres, ti);
  free(cb.p);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  if (repr_as_ty(c, id) == TY_INT) { oint_kept_open(c, id, TY_INT, b); buf_printf(b, "_t%d", tres); oint_kept_close(c, id, b); }
  else buf_printf(b, "sp_box_oint(_t%d)", tres);
  return 1;
}

/* The answer of an any?/all?/none?/one? loop: its count test, boxed when
   the call's slot is (a poly receiver whose candidate classes answer the
   name with something other than a Boolean); the raw test assigned into an
   sp_RbVal was a C error (#4961). */
static void pred_fold_answer(Compiler *c, int id, int tacc, int is_all, int is_any, int is_none, Buf *b) {
  int boxed = repr_of(c, id).kind == RK_BOXED;
  if (boxed) buf_puts(b, "sp_box_bool(");
  if (is_all) buf_printf(b, "_t%d", tacc);
  else if (is_any) buf_printf(b, "(_t%d > 0)", tacc);
  else if (is_none) buf_printf(b, "(_t%d == 0)", tacc);
  else buf_printf(b, "(_t%d == 1)", tacc);
  if (boxed) buf_puts(b, ")");
}

int emit_predicate_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  int is_all = sp_streq(name, "all?"), is_any = sp_streq(name, "any?"),
      is_none = sp_streq(name, "none?"), is_one = sp_streq(name, "one?");
  if (!(is_all || is_any || is_none || is_one)) return 0;
  int block = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  if (block < 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  int range_recv = (rt == TY_RANGE);
  int poly_recv = (rr.kind == RK_BOXED);
  if (!ty_is_array(rt) && !range_recv && !poly_recv) return 0;
  /* a pattern argument is the test and the block goes unused, as in CRuby: the loop ran the block and answered
     without the pattern (`h.none?(Array, &b)`, a forwarded block that is none: LocalJumpError) */
  int pargc = 0;
  const int *pargv = nt_call_args(nt, id, &pargc);
  if (pargc > 1 || (pargc == 1 && (!poly_recv || nt_kind(nt, pargv[0]) == NK_SplatNode ||
                                   nt_kind(nt, pargv[0]) == NK_KeywordHashNode))) return 0;
  int pattern = pargc == 1 ? pargv[0] : -1;
  const char *k = range_recv ? "Int" : (rr.elem == TY_POLY ? "Poly" : array_kind(rt));
  if (!k && !poly_recv) return 0;
  int body = nt_ref(nt, block, "body");
  int bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return 0;
  /* The block's last expression is the loop condition. A bool emits as-is; a
     type that is ALWAYS truthy in Ruby (int/float/string/symbol/object -- even
     0 and 0.0 are truthy) emits as constant true after evaluating for effect;
     nil is constant false; a poly value routes through sp_poly_truthy. This is
     the Ruby truthiness a bare `if (value)` would get wrong (#3141). */
  Repr bvr = repr_of(c, bb[bn - 1]);
  TyKind bvt = bvr.as_ty;
  int pred_kind;
  if (bvt == TY_BOOL) pred_kind = PRED_BOOL;
  else if (ty_is_nil_or_void(bvt)) pred_kind = PRED_NEVER;
  else if (bvr.kind == RK_BOXED || bvt == TY_UNKNOWN) pred_kind = PRED_POLY;
  else pred_kind = PRED_ALWAYS;   /* int/float/string/sym/object/... : always truthy */

  const char *p0raw = block_param_name(c, block, 0);
  const char *p0 = p0raw ? rename_local(p0raw) : NULL;
  int trecv = ++g_tmp, tacc = ++g_tmp, ti = ++g_tmp;

  if (poly_recv) {
    /* boxed receiver (a widened array): the same runtime-dispatch loop
       poly `each` uses -- sp_poly_arr_len_ex + sp_poly_each_elem, the block
       param unboxed to its analyzed type. */
    int tlen = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_RbVal _t%d = %s;\n", trecv, rb.p ? rb.p : "sp_box_nil()"); free(rb.p);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", trecv);
    /* (the argument runs before the call does, so ahead of its receiver checks) */
    int tpat = -1;
    if (pattern >= 0) {
      tpat = ++g_tmp;
      Buf pb; memset(&pb, 0, sizeof pb); emit_boxed(c, pattern, &pb);
      emit_indent(g_pre, g_indent);
      emit_root_rbval(g_pre, tpat, pb.p, "\n");
      free(pb.p);
    }
    emit_indent(g_pre, g_indent);
    emit_poly_iter_obj_reject_as(c, id, trecv, name, enum_walk_name(c, id, recv, name), g_pre);
    emit_indent(g_pre, g_indent);
    emit_poly_iter_obj_normalize(c, id, trecv, g_pre);
    emit_walk_arity_raise(c, id, recv, name, trecv, g_indent, g_pre);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = sp_poly_arr_len_ex(_t%d);\n", tlen, trecv);
    emit_indent(g_pre, g_indent);
    if (is_all) buf_printf(g_pre, "sp_bool _t%d = TRUE;\n", tacc);
    else buf_printf(g_pre, "sp_int _t%d = 0;\n", tacc);
    emit_indent(g_pre, g_indent);
    /* A cached Array length visits removed elements or misses appended ones.
       Keep the existing traversal bound for other boxed receivers. */
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < "
               "(sp_rbval_is_array(_t%d) ? sp_poly_arr_len(_t%d) : _t%d); _t%d++) {\n",
               ti, ti, trecv, trecv, tlen, ti);
    int bodyIndentP = g_indent + 1;
    if (tpat >= 0) {
      char cond[96];
      snprintf(cond, sizeof cond, "%s(_t%d, sp_poly_each_elem(_t%d, _t%d))", pattern_eqq_fn(), tpat, trecv, ti);
      emit_indent(g_pre, bodyIndentP);
      emit_pred_cond(g_pre, PRED_BOOL, cond, tacc, is_all);
      if (!is_all) {
        emit_indent(g_pre, bodyIndentP);
        buf_printf(g_pre, "if (_t%d > %d) break;\n", tacc, is_one ? 1 : 0);
      }
      emit_indent(g_pre, g_indent);
      buf_puts(g_pre, "}\n");
      pred_fold_answer(c, id, tacc, is_all, is_any, is_none, b);
      return 1;
    }
    {
      /* A multi-param block over a boxed receiver auto-splats each element,
         exactly as the sibling element loops do: `h.none? { |k, v| ... }` on a
         boxed Hash walks [key, value] pairs, and binding only the first param
         left the second nil (#3448). */
      char src[64]; snprintf(src, sizeof src, "sp_poly_each_elem(_t%d, _t%d)", trecv, ti);
      int splatP = emit_iter_autosplat(c, block, TY_POLY_ARRAY, src, bodyIndentP);
      if (!splatP && p0) {
        Scope *blkv = comp_scope_of(c, block);
        LocalVar *plv = (blkv && p0raw) ? scope_local(blkv, p0raw) : NULL;
        /* A parameter the body never reads was never interned, so it has no
           declaration to assign into: binding it emitted `lv_x = ...` for an
           undeclared name and the C build failed (#3967). */
        if (plv) {
          emit_indent(g_pre, bodyIndentP);
          emit_block_param_from_boxed(c, p0, plv->type, src, NULL, g_pre);
        }
      }
    }
    /* A `next <value>` leaves the block WITH that value, which is the
       predicate's answer. Emitting the leading statements and then the tail
       expression drops it: the next became a bare `continue` and the
       condition read the tail, so `any? { next true; false }` answered false
       (#4301). emit_block_value_into is the machinery for exactly this --
       it wraps the body so a next assigns the slot and falls through. */
    int nx_used = 0;
    Buf vb; memset(&vb, 0, sizeof vb);
    int saveIndentP = g_indent;
    if (vp_first_jump(c->nt, body, VJ_NEXT) >= 0) {
      int tnv = ++g_tmp;
      emit_indent(g_pre, bodyIndentP);
      buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();\n", tnv);
      emit_indent(g_pre, bodyIndentP);
      buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", tnv);
      char dest[24]; snprintf(dest, sizeof dest, "_t%d", tnv);
      g_indent = bodyIndentP;
      emit_block_value_into(c, block, dest, 1, BV_DEST_DEFAULT, bodyIndentP);
      g_indent = saveIndentP;
      buf_printf(&vb, "sp_poly_truthy(_t%d)", tnv);
      nx_used = 1;
    }
    if (!nx_used) {
      emit_iter_step_lead(c, body, bn - 1, g_pre, bodyIndentP);
      g_indent = bodyIndentP;
      emit_expr(c, bb[bn - 1], &vb);
      g_indent = saveIndentP;
    }
    emit_indent(g_pre, bodyIndentP);
    emit_pred_cond(g_pre, nx_used ? PRED_BOOL : pred_kind, vb.p ? vb.p : "0", tacc, is_all);
    free(vb.p);
    if (!is_all) {
      emit_indent(g_pre, bodyIndentP);
      buf_printf(g_pre, "if (_t%d > %d) break;\n", tacc, is_one ? 1 : 0);
    }
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, "}\n");

    pred_fold_answer(c, id, tacc, is_all, is_any, is_none, b);
    return 1;
  }

  Buf rb; memset(&rb, 0, sizeof rb);
  if (range_recv) {
    int tr = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_Range _t%d = ", tr); emit_expr(c, recv, g_pre); buf_puts(g_pre, ";\n");
    buf_printf(&rb, "sp_range_to_ia(_t%d)", tr);
    rt = TY_INT_ARRAY;
    rr.elem = TY_INT;
  }
  else emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent);
  emit_ctype(c, rt, g_pre);
  buf_printf(g_pre, " _t%d = %s;\n", trecv, rb.p ? rb.p : ""); free(rb.p);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", trecv);
  emit_indent(g_pre, g_indent);
  if (is_all) buf_printf(g_pre, "sp_bool _t%d = TRUE;\n", tacc);
  else buf_printf(g_pre, "sp_int _t%d = 0;\n", tacc);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++) {\n", ti, ti, k, trecv, ti);
  int bodyIndent = g_indent + 1;
  char es_pr[64]; typed_elem_getf(es_pr, sizeof es_pr, rt, k, "_t%d, _t%d", trecv, ti);
  if (!emit_iter_autosplat(c, block, rt, es_pr, bodyIndent) && p0) {
    /* the block param's declared type may be wider than the array's element
       type -- a numbered `_1` shared across differently-typed blocks widens
       to poly -- so box the element when the slot is poly (#3141). */
    Scope *pbs = comp_scope_of(c, block);
    LocalVar *pblv = (pbs && p0raw) ? scope_local(pbs, p0raw) : NULL;
    TyKind pbt = pblv ? pblv->type : rr.elem;
    int pbt_h = pblv ? repr_of_slot(c, pblv).handle : (rr.elem == TY_STRING);
    emit_indent(g_pre, bodyIndent);
    /* Declare the block param in the loop body (not a bare assignment) so
       this is self-contained: when the call is a parameter default hoisted
       to the call site, the enclosing function has no top-level declaration
       for the block local (find/detect's own arms already do this).
       Shadows the method-scope slot in the ordinary in-body case, which is
       harmless. */
    if (pbt == TY_POLY && rr.elem != TY_POLY) {
      /* poly slot fed by a concrete element: box it */
      emit_ctype(c, pbt, g_pre);
      buf_printf(g_pre, " lv_%s = ", p0);
      emit_boxed_text(c, rr.elem, es_pr, g_pre);
      buf_puts(g_pre, ";\n");
    }
    else if (pbt == TY_STRING) {
      /* (one representation: the element into the variable's face, a handle or the bytes) */
      emit_repr_ctype(c, repr_rendered(c, pbt, pbt_h), g_pre);
      if (sp_streq(k, "Str"))
        buf_printf(g_pre, " lv_%s = %ssp_StrArray_get_e(_t%d, _t%d)%s;\n",
                   p0, str_handle_face_open(pbt_h), trecv, ti, str_handle_face_close(pbt_h));
      else
        buf_printf(g_pre, " lv_%s = %s%s%s;\n",
                   p0, str_bytes_face_open(pbt_h), es_pr, str_bytes_face_close(pbt_h));
    }
    else if (pblv && oint_kind(pbt) && slot_is_oint(pblv)) {
      /* a param that holds its nil beside the value (a forwarding block
         some other call yields nil to): the element read with its nil bit */
      buf_printf(g_pre, "%s lv_%s = ", oint_ctype(pbt), p0);
      if (rr.elem == pbt) buf_printf(g_pre, "sp_%sArray_oget(_t%d, _t%d);\n", k, trecv, ti);
      else if (rr.elem == TY_POLY) buf_printf(g_pre, "%s(%s);\n", oint_unbox(pbt), es_pr);
      else buf_printf(g_pre, "%s(%s);\n", oint_of(pbt), es_pr);
    }
    else {
      emit_ctype(c, pbt, g_pre);
      buf_printf(g_pre, " lv_%s = %s;\n", p0, es_pr);
    }
  }
  /* see the sibling above: a `next <value>` is the block's answer, and
     emitting the leading statements plus the tail expression drops it */
  int nx2 = 0;
  Buf vb; memset(&vb, 0, sizeof vb);
  int saveIndent = g_indent;
  if (vp_first_jump(c->nt, body, VJ_NEXT) >= 0) {
    int tnv2 = ++g_tmp;
    emit_indent(g_pre, bodyIndent);
    buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();\n", tnv2);
    emit_indent(g_pre, bodyIndent);
    buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", tnv2);
    char dest2[24]; snprintf(dest2, sizeof dest2, "_t%d", tnv2);
    g_indent = bodyIndent;
    emit_block_value_into(c, block, dest2, 1, BV_DEST_DEFAULT, bodyIndent);
    g_indent = saveIndent;
    buf_printf(&vb, "sp_poly_truthy(_t%d)", tnv2);
    nx2 = 1;
  }
  if (!nx2) {
    emit_iter_step_lead(c, body, bn - 1, g_pre, bodyIndent);
    g_indent = bodyIndent;
    emit_expr(c, bb[bn - 1], &vb);
    g_indent = saveIndent;
  }
  emit_indent(g_pre, bodyIndent);
  emit_pred_cond(g_pre, nx2 ? PRED_BOOL : pred_kind, vb.p ? vb.p : "0", tacc, is_all);
  free(vb.p);
  if (!is_all) {
    emit_indent(g_pre, bodyIndent);
    buf_printf(g_pre, "if (_t%d > %d) break;\n", tacc, is_one ? 1 : 0);
  }
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "}\n");

  pred_fold_answer(c, id, tacc, is_all, is_any, is_none, b);
  return 1;
}

/* grep/grep_v are Ruby definitions now (builtins/enumerable.rb); the C
   fold this used to serve (a typed Array receiver, ty_is_array only --
   Hash/Range/Enumerator/object/poly receivers never reached it) is gone
   with it. See desugar_builtin_enum_calls. */


/* Emit the value for callee param `idx`: the provided arg node if any,
   else the param's default (a nil default becomes the type's default). */
/* An object pointer flowing into a slot declared as one of its ANCESTOR
   classes. Each class gets its own C struct, and a subclass replicates its
   parent's fields in order at the same offsets, so the pointer is layout-
   compatible and the conversion is a no-op at run time -- but C still requires
   it spelled out. Clang only warns; GCC 14 made -Wincompatible-pointer-types an
   error by default, so the same emitted C built on one host and not the other
   (#3418). Emits nothing when the two types are unrelated: a cast there would
   paper over a real mismatch. */
void emit_obj_upcast_prefix(Compiler *c, TyKind slot, TyKind val, Buf *b) {
  if (!ty_is_object(slot) || !ty_is_object(val)) return;
  int sc = ty_object_class(slot), vc = ty_object_class(val);
  if (sc < 0 || vc < 0 || sc == vc) return;
  if (c->classes[sc].is_value_type || c->classes[vc].is_value_type) return;
  for (int k = c->classes[vc].parent; k >= 0; k = c->classes[k].parent)
    if (k == sc) { buf_printf(b, "(sp_%s *)", c->classes[sc].c_name); return; }
}

/* Which actual argument fills parameter `idx`, or -1 for its default.

   Ruby funds the required parameters first and spends what is left on the
   optional ones, so with a leading optional (`def f(x = 1, y)`) the single
   argument of `f(8)` goes to `y` and `x` takes its default. Reading argv[idx]
   positionally put it in the wrong slot and left the required parameter at its
   zero value, and the arity check -- walking the list and raising at the first
   undefaulted parameter past the argument count -- rejected the call outright.

   Everything here is gated on opt_before_required, which is false for every
   conventional shape: the rest of the file's reading of a parameter list,
   including Scope's documented "requireds then optionals" order and
   nrequired's index-past-the-last-required meaning, is left exactly as it
   was. Prism files a required parameter after an optional under "posts",
   so an optional with posts beside it is one Ruby funds late. nrequired --
   the index past the LAST required parameter -- could not say it: a required
   KEYWORD counts there too, and `def f(a, b = 0, k:)` read as a leading
   optional. It is still the answer for a scope with no def's parameter list
   to read (a synthesized one, a block's). */
static void scope_param_shape(Compiler *c, Scope *m) {
  const NodeTable *nt = c->nt;
  if (m->ps_nt == (const void *)nt && m->ps_edits == nt->edits && m->ps_def == m->def_node) return;
  m->ps_nt = nt; m->ps_edits = nt->edits; m->ps_def = m->def_node;
  int pn = m->def_node >= 0 ? nt_ref(nt, m->def_node, "parameters") : -1;
  m->ps_pn = pn; m->ps_nkw = 0; m->ps_kws = NULL; m->ps_fwd = 0; m->ps_obr = -1;
  if (pn >= 0) {
    m->ps_kws = nt_arr(nt, pn, "keywords", &m->ps_nkw);
    int kwr = nt_ref(nt, pn, "keyword_rest");
    NodeKind kwr_type_k = nt_kind(nt, kwr);
    m->ps_fwd = kwr_type_k == NK_ForwardingParameterNode;
  }
  if (pn >= 0 && nt_kind(nt, pn) == NK_ParametersNode) {
    int on = 0, postn = 0;
    nt_arr(nt, pn, "optionals", &on);
    nt_arr(nt, pn, "posts", &postn);
    m->ps_obr = on > 0 && postn > 0;
  }
  else if (pn < 0 && m->def_node >= 0 && nt_kind(nt, m->def_node) == NK_DefNode) m->ps_obr = 0;
}
int opt_before_required(Compiler *c, Scope *m) {
  scope_param_shape(c, m);
  if (m->ps_obr >= 0) return m->ps_obr;
  for (int i = 0; i < m->nrequired && i < m->nparams; i++)
    if (m->pdefault && m->pdefault[i] >= 0) return 1;
  return 0;
}
int arg_slot_for_param(Compiler *c, Scope *m, int idx, int argc) {
  if (idx < 0 || idx >= m->nparams) return -1;
  if (!opt_before_required(c, m)) return idx < argc ? idx : -1;
  /* keywords and a **rest sit in pnames too but take no positional
     argument; map over the positional prefix only. A **kw was mapped by
     position once, so `def m(a = 1, b, **kw)` given one argument bound it
     to a and left b nil. */
  int n = m->nparams;
  while (n > 0 && (n - 1 == m->kwrest_idx || callee_param_is_declared_kwarg(c, m, m->pnames[n - 1]))) n--;
  if (idx >= n || idx == m->rest_idx) return -1;
  int pre = 0;
  while (pre < n && (!m->pdefault || m->pdefault[pre] < 0)) pre++;
  int opt_end = pre;
  while (opt_end < n && m->pdefault && m->pdefault[opt_end] >= 0) opt_end++;
  /* a *rest sits between the optionals and the trailing requireds and takes
     only what is left once both are funded: `def r(a = {}, *rest, c)` called
     `r(5)` binds c and leaves a at its default, where mapping it positionally gave a the 5 too */
  int post_from = (m->rest_idx >= 0 && m->rest_idx == opt_end) ? opt_end + 1 : opt_end;
  if (post_from >= n) return idx < argc ? idx : -1;   /* optionals trail after all */
  int post = n - post_from;
  if (idx < pre) return idx < argc ? idx : -1;
  if (idx < opt_end) {
    int avail = argc - pre - post;      /* optionals this call can fund */
    int k = idx - pre;
    return k < avail ? pre + k : -1;
  }
  int at = argc - (n - idx);            /* trailing required: count from the end */
  return at >= pre ? at : -1;
}

/* Does scope mi's body mutate the array held by its local `name` in place: a
   receiver-mutating Array method on a plain read of it, or the name passed
   on, positionally, into a method whose parameter is mutated the same way
   (depth-limited)? Asked about a poly-array parameter a caller wants to
   pass a TYPED array to. */
static int param_rebound_first(Compiler *c, Scope *m, const char *name);
typedef struct { const char *name; const char *alias[8]; int n; } ArrayAliasScan;

static NtWalkAction array_alias_cb(const NodeTable *nt, int id, int depth, void *ud) {
  ArrayAliasScan *u = ud; (void)depth;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode) return NT_WALK_SKIP;
  if (k != NK_LocalVariableWriteNode || u->n >= 8) return NT_WALK_CONTINUE;
  int v = nt_ref(nt, id, "value");
  const char *wn = nt_str(nt, id, "name");
  if (v >= 0 && nt_kind(nt, v) == NK_LocalVariableReadNode && wn && !sp_streq(wn, u->name)) {
    const char *vn = nt_str(nt, v, "name");
    if (vn && sp_streq(vn, u->name)) u->alias[u->n++] = wn;
  }
  return NT_WALK_CONTINUE;
}

static int scope_mutates_array_local(Compiler *c, int mi, const char *name, int depth) {
  const NodeTable *nt = c->nt;
  if (depth > 3 || mi < 0) return 0;
  /* matching the name alone missed `a = name; a << x`, which mutates the same array */
  ArrayAliasScan as = { name, {0}, 0 };
  if (c->scopes[mi].body >= 0) nt_walk_preorder(nt, c->scopes[mi].body, array_alias_cb, &as);
  for (int i = 0; i < as.n; i++)
    if (scope_mutates_array_local(c, mi, as.alias[i], depth + 1)) return 1;
  for (int q = comp_scall_first(c, mi); q >= 0; q = comp_scall_next(c, q)) {
    int r = nt_ref(nt, q, "receiver");
    if (r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode) {
      const char *rn = nt_str(nt, r, "name");
      if (rn && sp_streq(rn, name) && array_mutator_name(nt_str(nt, q, "name"))) return 1;
    }
    /* passed on: only a receiverless (or self) call to a user method resolves
       statically enough to follow */
    const char *cnm = nt_str(nt, q, "name");
    if (!cnm || (r >= 0 && nt_kind(nt, r) != NK_SelfNode)) continue;
    int aa = nt_ref(nt, q, "arguments"); int an = 0;
    const int *av = aa >= 0 ? nt_arr(nt, aa, "arguments", &an) : NULL;
    for (int k = 0; k < an; k++) {
      if (nt_kind(nt, av[k]) != NK_LocalVariableReadNode) continue;
      const char *vn = nt_str(nt, av[k], "name");
      if (!vn || !sp_streq(vn, name)) continue;
      Scope *cs = &c->scopes[mi];
      int tmi = cs->class_id >= 0 ? cplan_method_target(c, q, cs->class_id, cnm, 0, NULL) : -1;
      if (tmi < 0) tmi = cplan_method_target(c, q, -1, cnm, CT_TOP, NULL);
      if (tmi < 0 || k >= c->scopes[tmi].nparams || !c->scopes[tmi].pnames[k]) continue;
      /* (a callee that first binds its parameter to a new Array mutates
         that one, as the method asked about would: param_rebound_first) */
      if (!param_rebound_first(c, &c->scopes[tmi], c->scopes[tmi].pnames[k]) &&
          scope_mutates_array_local(c, tmi, c->scopes[tmi].pnames[k], depth + 1)) return 1;
    }
  }
  return 0;
}

/* Does Array call `call` leave its receiver as it was, answer something
   other than it, and yield it to no block? Its builtin row says: a call
   with no row, one whose name mutates a container, one that answers its
   receiver (`itself`, `each { }`) or yields it (`tap`, `then`), or an
   iterator with no block whose row answers anything that may hold the
   receiver, an Enumerator (`each_slice(1)`, `map`) above all, does not. A block it takes is handed elements, and
   its reads of the name are checked themselves. */
static int param_call_keeps_recv(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  int blk = nt_ref(nt, call, "block"), argc = 0, hb = blk >= 0;
  nt_call_args(nt, call, &argc);
  /* (a row or the name family saying it answers its receiver denies:
     `itself`'s row carries no identity flag; a call the program's own
     method answers, a reopened `Array#size`, is no builtin's) */
  if (!nm || !bop_row_takes(BOP_ANY_ARRAY, nm, argc, hb) || bop_name_mutates(nm, BOP_MUT_CONTAINER) ||
      bop_answers_recv(BOP_ANY_ARRAY, nm, argc, hb) || array_answers_receiver_name(nm) ||
      cplan_user(c, call).mi >= 0) return 0;
  /* (an iterator called with no block may answer an Enumerator over the
     receiver, which hands it back: `x.each_slice(1).each { }`. Its
     blockless row has to say it answers something that cannot hold the
     receiver: a scalar, an element, a sum or an index, or a new container
     of the receiver's kind (`sum`, `count`, `min`, `sort`); any other
     answer, and an iterator with no blockless row (`map`), denies) */
  const IterRow *r = iter_row_of(BOP_ANY_ARRAY, nm, argc);
  if (!hb) {
    if (!r) return 1;
    const BuiltinOp *op = bop_find(BOP_ANY_ARRAY, nm, argc, 0);
    if (!op) return 0;
    switch (op->result) {
    case TY_NIL: case TY_INT: case TY_FLOAT: case TY_STRING: case TY_SYMBOL: case TY_BOOL:
    case BOPR_ELEM: case BOPR_ARRAY_SUM: case BOPR_ARRAY_SUM_SEED: case BOPR_ARRAY_INDEX: case BOPR_SELF:
      return 1;
    default:
      return 0;
    }
  }
  if (!r) return 0;
  for (int q = 0; q < r->nyield && q < 3; q++)
    if (r->yield[q] == YS_RECV) return 0;
  return 1;
}

/* Does node `root` leave the Array local `name` holds as it was, and hand
   it nowhere? Each read of the name has to be the receiver of a call
   param_call_keeps_recv takes; anything else, an alias (`y = x`), an
   argument, an element of a literal, a call that answers it (`x.itself`)
   or hands it to a block (`x.tap { }`), a `yield` or `super`, or a write
   of the name, may let the Array be changed, then or later. */
static int param_reads_safe(Compiler *c, int root, const char *name) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int n = 0, ok = 1;
  int *ids = nt_subtree_ids((NodeTable *)nt, &root, 1, &n);
  for (int i = 0; i < n && ok; i++) {
    int id = ids[i];
    NodeKind k = nt_kind(nt, id);
    if (k == NK_YieldNode || k == NK_SuperNode || k == NK_ForwardingSuperNode) { ok = 0; break; }
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, name)) continue;
    if (k == NK_LocalVariableReadNode) {
      /* (through parentheses: `(x).size`, `(a; x).size`) */
      VpUp up;
      ok = vp_climb(nt, par, id, VPS_NONE | VP_PARENS_ONLY, &up) == VPU_ENDED && up.parent >= 0 &&
           nt_kind(nt, up.parent) == NK_CallNode && nt_ref(nt, up.parent, "receiver") == up.node &&
           param_call_keeps_recv(c, up.parent);
    }
    else if (k == NK_LocalVariableWriteNode || k == NK_LocalVariableOperatorWriteNode ||
             k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode ||
             k == NK_LocalVariableTargetNode)
      ok = 0;
  }
  free(ids);
  return ok;
}

/* Is call `call` a push of plain elements (`x << v`, `push`, `append`,
   `unshift`, `prepend`, `insert`, `concat`), which the method's record of
   what it pushes through a parameter (push_fill_elem) folds in? A block, a
   block argument or keywords, or a push the program's own method answers,
   is not one. It answers its receiver. */
static int param_push_call(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  int argc = 0;
  const int *av = nt_call_args(nt, call, &argc);
  return nm && (is_push_alias(nm) || is_prepend_alias(nm) || sp_streq(nm, "insert") || sp_streq(nm, "concat")) &&
         argc >= 1 && nt_ref(nt, call, "block") < 0 && !nt_argv_has(nt, av, argc, NT_ARG_BLOCK | NT_ARG_KEYWORDS) &&
         cplan_user(c, call).mi < 0;
}


/* The parameter of m that argument `pos` of a call passing `argc`
   positional arguments binds, as the binding maps them (arg_slot_for_param:
   `def add(a = 3, xs)` called with one argument binds it to xs), or -1 */
static int param_for_arg_slot(Compiler *c, Scope *m, int pos, int argc) {
  for (int k = 0; k < m->nparams; k++)
    if (arg_slot_for_param(c, m, k, argc) == pos) return k;
  return -1;
}

/* Is call `call` a walk of the Array that answers it and hands its block
   only elements (`each { }`, `each_with_index { }`, `reverse_each { }`)?
   Its builtin row has to say it answers its receiver as it was and yields
   no receiver, it has to be called with a literal block or lambda, change no
   container, and be no program method's. Its value is the Array again, so
   the fill check climbs through it as through a push. */
/* Does the program define a method `nm` where an Array may find it before
   its builtin: in a reopened Array or Enumerable, or in a module while it
   reopens Array (which may include it)? */
static int array_method_reopened(Compiler *c, const char *nm) {
  int array_open = 0, in_module = 0;
  for (int k = 0; k < c->nclasses; k++) {
    const char *cn = c->classes[k].name;
    if (cn && sp_streq(cn, "Array")) array_open = 1;
  }
  for (int i = 0; i < c->nscopes; i++) {
    const Scope *s = &c->scopes[i];
    if (s->def_node < 0 || !s->name || !sp_streq(s->name, nm) || s->class_id < 0) continue;
    const char *cn = c->classes[s->class_id].name;
    if (cn && (sp_streq(cn, "Array") || sp_streq(cn, "Enumerable"))) return 1;
    if (comp_class_is_module(c, &c->classes[s->class_id])) in_module = 1;
  }
  return array_open && in_module;
}

/* The Array kind the fill being checked would give (fill_check_kind):
   a walk passes only where its elements are scalars. A block may change
   an element in place (`list.each { |a| a << "s" }`), and an element that
   is itself an Array (TY_INT_ARRAY_ARRAY) holds the kind the fill typed,
   where a push into it is no push the fill records. */
static TyKind fill_kind = TY_UNKNOWN;
void fill_check_kind(TyKind k) { fill_kind = k; }

static int param_walk_call(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  if (fill_kind != TY_INT_ARRAY && fill_kind != TY_FLOAT_ARRAY && fill_kind != TY_STR_ARRAY) return 0;
  const char *nm = nt_str(nt, call, "name");
  int blk = nt_ref(nt, call, "block"), argc = 0;
  nt_call_args(nt, call, &argc);
  /* (a literal block, or a literal lambda handed as one: `&->(x) { }`) */
  int lit = blk >= 0 && (nt_kind(nt, blk) == NK_BlockNode ||
                         (nt_kind(nt, blk) == NK_BlockArgumentNode && nt_ref(nt, blk, "expression") >= 0 &&
                          nt_kind(nt, nt_ref(nt, blk, "expression")) == NK_LambdaNode));
  if (!nm || !lit || !bop_row_takes(BOP_ANY_ARRAY, nm, argc, 1) ||
      bop_name_mutates(nm, BOP_MUT_CONTAINER) || !bop_answers_recv(BOP_ANY_ARRAY, nm, argc, 1) ||
      cplan_user(c, call).mi >= 0 || array_method_reopened(c, nm)) return 0;
  /* (its row has to answer the receiver as it was: one that stores the
     block's values in it, `map!`, `fill { }`, IA_BLOCKVALS_INPLACE, denies) */
  const IterRow *r = iter_row_of(BOP_ANY_ARRAY, nm, argc);
  if (!r || r->answer != IA_RECV) return 0;
  /* (and hand the block only elements and indices: a run of them,
     `each_slice(1) { |s| s << "x" }`, is an Array of the receiver's kind
     the block may push into, YS_SUB) */
  for (int q = 0; q < r->nyield && q < 3; q++)
    if (r->yield[q] != YS_ELEM && r->yield[q] != YS_INDEX) return 0;
  return 1;
}

/* Is node x an argument Kernel's p, pp, print or puts writes out, which
   keeps nothing? puts and print answer nil, p and pp the argument, so
   their value has to be thrown away. */
static int fill_print_arg(Compiler *c, int x) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int pc = par[x];
  if (pc >= 0 && nt_kind(nt, pc) == NK_ArgumentsNode) pc = par[pc];
  const char *pn = pc >= 0 && nt_kind(nt, pc) == NK_CallNode ? nt_str(nt, pc, "name") : NULL;
  return pn && is_print_display_name(pn) && nt_ref(nt, pc, "receiver") < 0 && nt_ref(nt, pc, "block") < 0 &&
         cplan_user(c, pc).mi < 0 && (is_text_print(pn) || an_node_dropped(c, pc));
}

/* Is read `r` of parameter `name` of method m one that leaves the Array
   to the method's pushes? Up through the pushes and walks on it, which
   answer it (param_push_call, param_walk_call), the value has to be
   thrown away (an_node_dropped), be the receiver of a call
   param_call_keeps_recv takes, or be a value the method answers (the call
   site decides that one: param_fill_answered). A read passed on in
   the same place to the method itself (`walk(n - 1, out)`) is read by the
   same check. */
static int param_answered(Compiler *c, Scope *m, const char *name, int provided);
static int param_fill_answered(Compiler *c, Scope *m, const char *name, int provided);
/* (set where param_fill_read_ok took a read through a walk: only that
   fill, which master refuses, needs caller_local_answered; master's own
   fills keep master's checks) */
static int fill_walk_seen;
/* (set where a push the check took stores a value no literal scalar spells:
   under --int-overflow=promote that may be a nil, which a filled Integer
   Array's block reads lose) */
static int fill_push_nonliteral;
static int param_fill_read_ok(Compiler *c, Scope *m, const char *name, int r, const int *leaves, int nleaves) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int x = r, walked = 0;
  for (;;) {
    VpUp up;
    if (vp_climb(nt, par, x, VPS_NONE | VP_PARENS_ONLY, &up) == VPU_ENDED && up.parent >= 0 &&
        nt_kind(nt, up.parent) == NK_CallNode && nt_ref(nt, up.parent, "receiver") == up.node) {
      /* (a call chained on a walk's answer: its value is the walked
         Array's again, or one built from it, `each_with_object([])`) */
      if (param_call_keeps_recv(c, up.parent)) return !walked;
      /* (a push on a walk's answer is no push the fill records) */
      if (param_walk_call(c, up.parent)) walked = fill_walk_seen = 1;
      else if (walked || !param_push_call(c, up.parent)) return 0;
      else {
        int pc = 0;
        const int *pv = nt_call_args(nt, up.parent, &pc);
        for (int q = 0; q < pc; q++) {
          NodeKind vk = nt_kind(nt, pv[q]);
          if (vk != NK_IntegerNode && vk != NK_FloatNode && vk != NK_StringNode) fill_push_nonliteral = 1;
        }
      }
      x = up.parent;
      continue;
    }
    break;
  }
  /* (a walk's answer is the Array again, and where it goes, as a value of
     the method or anywhere else, no check here follows: only one thrown
     away is safe) */
  if (walked) return an_node_dropped(c, x);
  if (an_node_dropped(c, x)) return 1;
  for (int i = 0; i < nleaves; i++)
    if (leaves[i] == x) return 1;
  /* (an argument of a receiverless call to m itself, at the parameter's
     own position) */
  if (x != r) return 0;
  int call = par[r];
  if (call >= 0 && nt_kind(nt, call) == NK_ArgumentsNode) call = par[call];
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "receiver") >= 0) return 0;
  int argc = 0;
  const int *av = nt_call_args(nt, call, &argc);
  if (nt_argv_has(nt, av, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS)) return 0;
  int mi = (int)(m - c->scopes), pos = -1;
  for (int k = 0; k < argc; k++)
    if (av[k] == r) pos = k;
  /* (and whose value, the Array again where m answers it, is not used) */
  int pk = pos >= 0 ? param_for_arg_slot(c, m, pos, argc) : -1;
  return pk >= 0 && m->pnames[pk] && sp_streq(m->pnames[pk], name) &&
         cplan_user(c, call).mi == mi && !param_fill_answered(c, m, name, r);
}

/* Does method m hand parameter `name`'s Array back to the call `provided`
   is an argument of, where its value is used (param_answered)? An
   `initialize` a `new` runs does not: `new` answers the object. Nor does
   a call whose value is thrown away by more than a statement list (an
   `each` block's last statement: an_node_dropped). */
static int param_fill_answered(Compiler *c, Scope *m, const char *name, int provided) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int call = provided >= 0 ? par[provided] : -1;
  while (call >= 0 && nt_kind(nt, call) != NK_CallNode && nt_kind(nt, call) != NK_SuperNode) call = par[call];
  if (call >= 0 && nt_kind(nt, call) == NK_CallNode && m->name && sp_streq(m->name, "initialize")) {
    const char *cn = nt_str(nt, call, "name");
    if (cn && sp_streq(cn, "new")) return 0;
  }
  if (call >= 0 && an_node_dropped(c, call)) return 0;
  if (!param_answered(c, m, name, provided)) return 0;
  /* (a call that is an answer of the method it stands in, a def whose
     value nothing reads: `def add(meth) = add_to(@list, meth)`) */
  Scope *os = call >= 0 && nt_kind(nt, call) == NK_CallNode ? comp_scope_of(c, call) : NULL;
  int outer = os ? (int)(os - c->scopes) : -1;
  if (outer < 0 || c->scopes[outer].def_node < 0 || cplan_method_value_read(c, outer)) return 1;
  int leaves[256];
  int nl = method_value_leaves_or_nil(c, outer, leaves, 256);
  for (int i = 0; i < nl; i++)
    if (leaves[i] == call) return 0;
  return 1;
}

/* Is node x the value of a `return` inside a block or a lambda? It goes
   to whatever called that, which neither an_node_dropped, the method's
   leaves nor param_answered's use of the call see:
   `r = lambda { return add(ys, 2) }.call`. */
static int returned_from_block(Compiler *c, int x) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int ret = 0;
  for (int u = par[x]; u >= 0 && nt_kind(nt, u) != NK_DefNode; u = par[u]) {
    NodeKind uk = nt_kind(nt, u);
    if (uk == NK_ReturnNode) ret = 1;
    else if (ret && (uk == NK_BlockNode || uk == NK_LambdaNode)) return 1;
  }
  return 0;
}

/* Does the value of call `call`, the Array a method hands back, stay
   where no push of another kind reaches it? Up through walks of it, it has
   to be thrown away, be the receiver of a call param_call_keeps_recv takes,
   be written out by p or puts (fill_print_arg), or, once (depth 0), be a
   value of the method it stands in whose every call, by name only
   (cplan_method_value_named_only, no Symbol or String spelling it), is
   such a value itself (`def mk; ...; dump(xs); end` read as `mk.sum`). */
static int answered_value_safe(Compiler *c, int call, int depth) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int x = call;
  for (;;) {
    VpUp up;
    if (vp_climb(nt, par, x, VPS_NONE | VP_PARENS_ONLY, &up) == VPU_ENDED && up.parent >= 0 &&
        nt_kind(nt, up.parent) == NK_CallNode && nt_ref(nt, up.parent, "receiver") == up.node) {
      if (param_call_keeps_recv(c, up.parent)) return 1;
      if (!param_walk_call(c, up.parent)) return 0;
      x = up.parent;
      continue;
    }
    break;
  }
  if (returned_from_block(c, x)) return 0;
  if (an_node_dropped(c, x) || fill_print_arg(c, x)) return 1;
  if (depth > 0) return 0;
  /* (a local the value is written to, whose own value is thrown away and
     each of whose reads is such a value itself: `ys = add(xs, 2); p ys.sum`) */
  int w = par[x];
  if (w >= 0 && nt_kind(nt, w) == NK_LocalVariableWriteNode && nt_ref(nt, w, "value") == x) {
    const char *vn = nt_str(nt, w, "name");
    if (!vn || !an_node_dropped(c, w)) return 0;
    int root = w;
    while (par[root] >= 0 && nt_kind(nt, root) != NK_DefNode) root = par[root];
    int n = 0, ok = 1;
    int *ids = nt_subtree_ids((NodeTable *)nt, &root, 1, &n);
    for (int i = 0; i < n && ok; i++) {
      NodeKind k = nt_kind(nt, ids[i]);
      const char *nm = nt_str(nt, ids[i], "name");
      if (!nm || !sp_streq(nm, vn)) continue;
      if (k == NK_LocalVariableReadNode) ok = answered_value_safe(c, ids[i], 1);
      else if (k != NK_LocalVariableWriteNode && k != NK_LocalVariableTargetNode && k != NK_RequiredParameterNode &&
               k != NK_OptionalParameterNode && k != NK_BlockParameterNode)
        ok = 0;
    }
    free(ids);
    return ok;
  }
  Scope *s = comp_scope_of(c, x);
  if (!s || s < c->scopes || s >= c->scopes + c->nscopes || s->def_node < 0 || !s->name) return 0;
  /* (a leaf inside a block or a lambda answers that, not the method:
     `lambda { return add(ys, 2) }.call` hands the Array to the caller of
     the lambda, though method_value_leaves_or_nil lists the return) */
  for (int u = par[x]; u >= 0 && nt_kind(nt, u) != NK_DefNode; u = par[u]) {
    NodeKind uk = nt_kind(nt, u);
    if (uk == NK_BlockNode || uk == NK_LambdaNode) return 0;
  }
  int mi = (int)(s - c->scopes), leaves[64], hit = 0;
  int n = method_value_leaves_or_nil(c, mi, leaves, 64);
  for (int i = 0; i < n && i < 64; i++)
    if (leaves[i] == x) hit = 1;
  if (!hit || !cplan_method_value_named_only(c, mi)) return 0;
  static const NodeKind spells[] = { NK_SymbolNode, NK_StringNode };
  static const char *const fields[] = { "value", "content" };
  for (size_t q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, spells[q], id) {
      const char *v = nt_str(nt, id, fields[q]);
      if (v && sp_streq(v, s->name)) return 0;
    }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && sp_streq(nm, s->name) && !answered_value_safe(c, id, 1)) return 0;
  }
  return 1;
}

/* The local reads under a scope body handed as a call's argument, keyed
   by their name's hash: one index per body, rebuilt when the node table
   grows. */
typedef struct { unsigned h; int id; } ArgRead;
static int argread_cmp(const void *a, const void *b) {
  unsigned x = ((const ArgRead *)a)->h, y = ((const ArgRead *)b)->h;
  return x < y ? -1 : x > y;
}
static ArgRead *argread_of(Compiler *c, int root, int *out_n) {
  static int at_root = -1, at_count = -1, at_n = 0;
  static ArgRead *at = NULL;
  const NodeTable *nt = c->nt;
  if (root != at_root || nt->count != at_count) {
    const int *par = comp_parent_map(c);
    int n = 0;
    int *ids = nt_subtree_ids((NodeTable *)nt, &root, 1, &n);
    free(at);
    at = sp_xmalloc(sizeof *at * (size_t)(n > 0 ? n : 1));
    at_n = 0;
    for (int i = 0; i < n; i++) {
      int id = ids[i];
      NodeKind pk = par[id] >= 0 ? nt_kind(nt, par[id]) : NK_ArgumentsNode;
      if (nt_kind(nt, id) != NK_LocalVariableReadNode || par[id] < 0 ||
          (pk != NK_ArgumentsNode && pk != NK_ArrayNode && pk != NK_AssocNode && pk != NK_SplatNode &&
           pk != NK_KeywordHashNode && pk != NK_HashNode))
        continue;
      const char *vn = nt_str(nt, id, "name");
      if (!vn) continue;
      at[at_n].h = sp_strhash(vn);
      at[at_n].id = id;
      at_n++;
    }
    free(ids);
    qsort(at, (size_t)at_n, sizeof *at, argread_cmp);
    at_root = root;
    at_count = nt->count;
  }
  *out_n = at_n;
  return at;
}

/* Is a call of this name, its method not one the plan names, one that
   runs a Method's or a Proc's code with its arguments? */
static int fill_arg_to_callable(const char *cn) {
  static const char *const names[] = { "call", "()", "===", "yield", "[]", "curry", "send", "public_send",
                                       "__send__", "instance_exec", "class_exec", "module_exec", "to_proc" };
  if (!cn) return 1;
  for (size_t i = 0; i < sizeof names / sizeof *names; i++)
    if (sp_streq(cn, names[i])) return 1;
  return 0;
}

/* Does another read of the caller's local `provided` reads hand its Array
   to a program method that may answer it (param_answered) where that
   call's value is not kept safe (answered_value_safe)? `r = add(xs, 2)`
   or `r = get(xs)` hands the caller the filled Array again, and a push of
   another kind through `r` is no push the fill records. A read passed with
   a splat, a block or keywords, or at a position the method has no
   parameter for, may too. */
static int caller_local_answered(Compiler *c, int provided, int walk) {
  const NodeTable *nt = c->nt;
  if (provided < 0 || nt_kind(nt, provided) != NK_LocalVariableReadNode) return 0;
  const char *name = nt_str(nt, provided, "name");
  if (!name) return 1;
  const int *par = comp_parent_map(c);
  /* (the providing call itself, returned from a block or a lambda) */
  int pcall = par[provided];
  if (pcall >= 0 && nt_kind(nt, pcall) == NK_ArgumentsNode) pcall = par[pcall];
  if (pcall >= 0 && returned_from_block(c, pcall) && !answered_value_safe(c, pcall, 0)) return 1;
  /* (the local lives in the enclosing def, or the program's top level: a
     block or a lambda shares it, so their scopes are not the body to scan) */
  int root = provided;
  while (par[root] >= 0 && nt_kind(nt, root) != NK_DefNode) root = par[root];
  if (nt_kind(nt, root) == NK_DefNode && nt_ref(nt, root, "body") >= 0) root = nt_ref(nt, root, "body");
  int n = 0;
  ArgRead *ar = argread_of(c, root, &n);
  unsigned h = sp_strhash(name);
  int lo = 0, hi = n;
  while (lo < hi) {
    int mid = (lo + hi) / 2;
    if (ar[mid].h < h) lo = mid + 1; else hi = mid;
  }
  for (int i = lo; i < n && ar[i].h == h; i++) {
    int id = ar[i].id;
    const char *vn = nt_str(nt, id, "name");
    if (id == provided || !vn || !sp_streq(vn, name)) continue;
    /* (an element of a literal or a splat: a block parameter or a callee
       may get the Array from there, `[xs].map { |l| add(l, 3) }`) */
    if (nt_kind(nt, par[id]) != NK_ArgumentsNode) {
      if (walk) return 1;
      continue;
    }
    int call = par[par[id]];
    /* (an argument of a `yield` or a `super`, which hands it to code no
       plan names: `yield xs`) */
    if (call < 0 || nt_kind(nt, call) != NK_CallNode) {
      if (walk) return 1;
      continue;
    }
    int mi = cplan_user(c, call).mi;
    /* (a Method's or a Proc's call, which runs code no plan names:
       `method(:get).call(xs)`) */
    if (mi < 0 && walk && fill_arg_to_callable(nt_str(nt, call, "name"))) return 1;
    if (mi < 0) continue;
    int argc = 0, pos = -1;
    const int *av = nt_call_args(nt, call, &argc);
    for (int k = 0; k < argc; k++)
      if (av[k] == id) pos = k;
    if (pos < 0) continue;
    Scope *m = &c->scopes[mi];
    /* (the parameter the call binds, not the one at the argument's position) */
    int pk = param_for_arg_slot(c, m, pos, argc);
    if (nt_argv_has(nt, av, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS) || pk < 0 ||
        !m->pnames[pk] ||
        ((param_answered(c, m, m->pnames[pk], id) || returned_from_block(c, call)) && !answered_value_safe(c, call, 0)))
      return 1;
  }
  return 0;
}

/* May the empty Array argument `provided` of a call into method m take,
   as its element, what the method pushes into parameter `name`
   (push_fill_elem, fill_empty_array_arg), and nothing else reach it there?
   Each read of the name has to be one param_fill_read_ok takes, and the
   defaults' reads ones param_reads_safe takes; no `yield` or `super`,
   which may hand on what the method was given, and no write of the name.
   A read that hands the Array anywhere else (`$g = x`, `h[:k] = x`,
   `g(x)`) or changes it another way (`x.replace(other)`) may store what
   the record never sees. */
/* Does the program rebind self anywhere a top-level def or a block may
   run (`instance_eval`, `send`, `define_method`, a Method's `bind`)? */
static int fill_self_rebound(Compiler *c) {
  static const char *const names[] = { "instance_eval", "instance_exec", "class_eval", "class_exec", "module_eval",
                                       "module_exec", "define_method", "define_singleton_method", "send",
                                       "public_send", "__send__", "method", "instance_method", "bind", "bind_call",
                                       "public_method", "singleton_method", "method_missing", "to_proc" };
  for (size_t i = 0; i < sizeof names / sizeof *names; i++)
    if (an_calls_named_first(c, names[i]) >= 0) return 1;
  return 0;
}

/* Does a method of class k, or of a class k inherits from or that inherits
   from k, call a top-level def with no receiver or with `self` (instance
   methods, or with cm its `def self.x` ones), so that def runs with an
   instance of k (or k itself) as self? */
static int fill_kin_calls_toplevel(Compiler *c, int k, int cm) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int rv = nt_ref(nt, id, "receiver");
    if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    int top = 0;
    for (int i = 0; i < c->nscopes && !top; i++) {
      const Scope *o = &c->scopes[i];
      if (o->def_node >= 0 && o->class_id < 0 && !o->is_cmethod && o->name && sp_streq(o->name, nm)) top = 1;
    }
    if (!top) continue;
    const int *par = comp_parent_map(c);
    int def = -1;
    for (int u = par[id]; u >= 0 && def < 0; u = par[u])
      if (nt_kind(nt, u) == NK_DefNode) def = u;
    int x = -1;
    for (int i = 0; def >= 0 && i < c->nscopes; i++)
      if (c->scopes[i].def_node == def) { x = !c->scopes[i].is_cmethod == !cm ? c->scopes[i].class_id : -1; break; }
    if (x >= 0 && (comp_class_is_module(c, &c->classes[x]) || class_isa_user(c, k, x) || class_isa_user(c, x, k)))
      return 1;
  }
  return 0;
}

/* May a call the plan binds to method m run another method of its name
   that the fill check never reads: a descendant's override
   (cplan_overridden), or one of a module, which an includer or a
   `prepend` may put ahead of it? An instance method of a module may be
   overridden by any includer; a module's own `def self.x` is not
   inherited. A top-level def is a private method of every object, so a
   receiverless call `provided` is an argument of may run the method of
   its name of whatever class self is an instance of (`take(o.items)` in
   Taker#run, a Keeper < Taker defining take): the class of the def the
   call is in and its kin; in a top-level def, any class whose methods
   reach one; in a block where self may be rebound, any. Object's, a
   module's, Kernel's own always may. */
static int fill_callee_may_differ(Compiler *c, Scope *m, int provided) {
  if (!m->name) return 1;
  if (m->class_id < 0 && !m->is_cmethod) {
    const NodeTable *nt = c->nt;
    const int *par = comp_parent_map(c);
    /* (who self is at the call: main, an instance of class `site` or of
       its kin, the class `site` itself, or anyone, in a top-level def) */
    int def = -1;
    for (int u = provided >= 0 ? par[provided] : -1; u >= 0 && def < 0; u = par[u])
      if (nt_kind(nt, u) == NK_DefNode) def = u;
    const Scope *ds = NULL;
    for (int i = 0; def >= 0 && i < c->nscopes && !ds; i++)
      if (c->scopes[i].def_node == def) ds = &c->scopes[i];
    if (def >= 0 && !ds) return 1;
    int rebinds = fill_self_rebound(c), anywhere = 0;
    if (rebinds && provided >= 0) {
      for (int u = par[provided]; u >= 0 && u != def; u = par[u])
        if (nt_kind(nt, u) == NK_BlockNode || nt_kind(nt, u) == NK_LambdaNode) anywhere = 1;
    }
    if (ds && ds->class_id < 0) anywhere = 1;
    /* (a module's method may be bound to any object:
       `M.instance_method(:run).bind(obj)`) */
    if (rebinds && ds && ds->class_id >= 0 && comp_class_is_module(c, &c->classes[ds->class_id])) anywhere = 1;
    for (int i = 0; i < c->nscopes; i++) {
      const Scope *o = &c->scopes[i];
      if (o == m || o->def_node < 0 || !o->name || !sp_streq(o->name, m->name) || o->class_id < 0)
        continue;
      int k = o->class_id;
      /* (a class's own `def self.take` runs where the class itself is self:
         a class method of it or of its kin, or a top-level def one of
         those calls) */
      if (o->is_cmethod) {
        if (ds && ds->is_cmethod && ds->class_id >= 0 &&
            (class_isa_user(c, k, ds->class_id) || class_isa_user(c, ds->class_id, k))) return 1;
        if (anywhere && (rebinds || fill_kin_calls_toplevel(c, k, 1))) return 1;
        continue;
      }
      const ClassInfo *oc = &c->classes[k];
      if (comp_class_is_module(c, oc) || (oc->name && (sp_streq(oc->name, "Object") || sp_streq(oc->name, "Kernel") ||
                                                       sp_streq(oc->name, "BasicObject") || sp_streq(oc->name, "Module") ||
                                                       sp_streq(oc->name, "Class"))))
        return 1;
      if (anywhere) {
        /* (a top-level def runs on whatever object calls it: one of k's
           kin whose methods call a top-level def, or any where self is
           rebound) */
        if (rebinds || fill_kin_calls_toplevel(c, k, 0)) return 1;
        continue;
      }
      if (ds && !ds->is_cmethod && (class_isa_user(c, k, ds->class_id) || class_isa_user(c, ds->class_id, k))) return 1;
    }
  }
  if (m->class_id >= 0 && ((!m->is_cmethod && comp_class_is_module(c, &c->classes[m->class_id])) ||
                           cplan_overridden(c, m->class_id, m->name, m->is_cmethod))) return 1;
  int prepends = an_calls_named_first(c, "prepend") >= 0;
  for (int i = 0; i < c->nscopes; i++) {
    const Scope *o = &c->scopes[i];
    if (o == m || o->def_node < 0 || !o->name || !sp_streq(o->name, m->name) || o->class_id < 0) continue;
    if (prepends && comp_class_is_module(c, &c->classes[o->class_id])) return 1;
  }
  return 0;
}

/* Does m's rest parameter keep parameter `name` from being the argument
   it is bound to? The rest parameter's own Array is not the argument
   (`keep(*xs)` keeping `xs[0]`), and a parameter after it takes an argument
   counted from the end. One ahead of a rest parameter that ends the
   positional ones (`def add(xs, *rest)`) is bound as without it. */
static int rest_param_bars_fill(Compiler *c, Scope *m, const char *name) {
  if (m->rest_idx < 0) return 0;
  int n = m->nparams;
  while (n > 0 && (n - 1 == m->kwrest_idx || callee_param_is_declared_kwarg(c, m, m->pnames[n - 1]))) n--;
  if (m->rest_idx != n - 1) return 1;
  for (int k = 0; k < m->rest_idx; k++)
    if (m->pnames[k] && sp_streq(m->pnames[k], name)) return 0;
  return 1;
}

/* For a fill that took a walk, which master refuses: is every other read
   of the caller's local `provided` reads one that keeps the Array where
   no push of another kind reaches it unseen? Each has to be a value
   answered_value_safe keeps (thrown away, written out, the receiver of a
   call that leaves it alone, a walk, a safe local or method value), or an
   argument, at a parameter's own position, of a program method whose own
   fill check holds for it. Anything else (`keep(xs)` storing it, `h.store(:k,
   xs)`, `arr << xs`, `Thread.new(xs)`, `"#{xs}"`) denies: master's checks
   never saw this fill. (A check of such a callee does not scan the
   caller again: the scan in progress covers its reads.) */
static int walk_fill_scan_depth;
static int walk_fill_caller_uses_safe(Compiler *c, int provided) {
  const NodeTable *nt = c->nt;
  if (provided < 0 || nt_kind(nt, provided) != NK_LocalVariableReadNode) return 1;
  if (walk_fill_scan_depth > 0) return 1;
  const char *name = nt_str(nt, provided, "name");
  if (!name) return 0;
  const int *par = comp_parent_map(c);
  int root = provided;
  while (par[root] >= 0 && nt_kind(nt, root) != NK_DefNode) root = par[root];
  int pdef = nt_kind(nt, root) == NK_DefNode ? root : -1;
  if (pdef >= 0 && nt_ref(nt, root, "body") >= 0) root = nt_ref(nt, root, "body");
  int n = 0, ok = 1;
  int *ids = nt_subtree_ids((NodeTable *)nt, &root, 1, &n);
  walk_fill_scan_depth++;
  int saved = fill_walk_seen, saved_nl = fill_push_nonliteral;
  for (int i = 0; i < n && ok; i++) {
    int id = ids[i];
    NodeKind k = nt_kind(nt, id);
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, name)) continue;
    /* (a write binds another value, which hands this Array nowhere; a
       local of the name in another def is another local) */
    if (k != NK_LocalVariableReadNode || id == provided) continue;
    int d = par[id];
    while (d >= 0 && nt_kind(nt, d) != NK_DefNode) d = par[d];
    if (d != pdef) continue;
    if (answered_value_safe(c, id, 0)) continue;
    int call = par[id] >= 0 && nt_kind(nt, par[id]) == NK_ArgumentsNode ? par[par[id]] : -1;
    int mi = call >= 0 && nt_kind(nt, call) == NK_CallNode ? cplan_user(c, call).mi : -1;
    if (mi < 0) { ok = 0; continue; }
    int argc = 0, pos = -1;
    const int *av = nt_call_args(nt, call, &argc);
    for (int q = 0; q < argc; q++)
      if (av[q] == id) pos = q;
    Scope *m2 = &c->scopes[mi];
    int pk = pos >= 0 ? param_for_arg_slot(c, m2, pos, argc) : -1;
    if (pk < 0 || nt_argv_has(nt, av, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS) ||
        !m2->pnames[pk] || !param_fill_reads_safe(c, m2, m2->pnames[pk], id))
      ok = 0;
  }
  fill_walk_seen = saved;
  fill_push_nonliteral = saved_nl;
  walk_fill_scan_depth--;
  free(ids);
  return ok;
}

int param_fill_reads_safe(Compiler *c, Scope *m, const char *name, int provided) {
  const NodeTable *nt = c->nt;
  if (!m || !name || m->body < 0 || m->def_node < 0) return 0;
  /* (the call may run an override of m, whose reads of its parameter no
     check here sees: `pick(n).take(xs)` reaching a subclass's `take` that
     keeps it; and a rest parameter's Array is not the argument) */
  if (rest_param_bars_fill(c, m, name) || fill_callee_may_differ(c, m, provided)) return 0;
  fill_walk_seen = fill_push_nonliteral = 0;
  for (int k = 0; k < m->nparams; k++) {
    int dv = m->pdefault ? m->pdefault[k] : -1;
    if (dv >= 0 && !param_reads_safe(c, dv, name)) return 0;
  }
  int leaves[256];
  int nl = method_value_leaves_or_nil(c, (int)(m - c->scopes), leaves, 256);
  if (nl < 0) nl = 0;
  int n = 0, ok = 1, body = m->body;
  int *ids = nt_subtree_ids((NodeTable *)nt, &body, 1, &n);
  for (int i = 0; i < n && ok; i++) {
    int id = ids[i];
    NodeKind k = nt_kind(nt, id);
    if (k == NK_YieldNode || k == NK_SuperNode || k == NK_ForwardingSuperNode) { ok = 0; break; }
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, name)) continue;
    if (k == NK_LocalVariableReadNode) ok = param_fill_read_ok(c, m, name, id, leaves, nl);
    else if (k == NK_LocalVariableWriteNode || k == NK_LocalVariableOperatorWriteNode ||
             k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode ||
             k == NK_LocalVariableTargetNode)
      ok = 0;
  }
  free(ids);
  if (!ok || param_fill_answered(c, m, name, provided)) return 0;
  if (!fill_walk_seen) return 1;
  /* (a walk fill, which master refuses: the caller's other uses of what it
     handed have to be checked too. A local's are here; a reader's ivar has
     every read checked (ivar_fill_reads_safe); anything else, a direct
     `@items` whose other reads nothing here walks, denies) */
  int arg = nt_paren_single(c->nt, provided);
  if (arg < 0 || (g_traits_promote && fill_push_nonliteral)) return 0;
  NodeKind ak = nt_kind(nt, arg);
  if (ak == NK_CallNode) return 1;
  if (ak != NK_LocalVariableReadNode) return 0;
  return !caller_local_answered(c, arg, 1) && walk_fill_caller_uses_safe(c, arg);
}

/* Does read `r` of the instance variable a reader answers leave its Array
   to pushes? Up through the pushes and walks on it, the value has to be
   thrown away, be the receiver of a call param_call_keeps_recv takes, be
   a value of the reader `reader` itself (whose calls the alias propagation follows) or
   of a method whose value nothing reads (cplan_method_value_read), or
   be handed, at a parameter's own position, to a program method whose
   fill check holds for it (param_fill_reads_safe). */
static int ivar_fill_read_ok(Compiler *c, int r, const char *reader) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int x = r, walked = 0;
  for (;;) {
    VpUp up;
    if (vp_climb(nt, par, x, VPS_NONE | VP_PARENS_ONLY, &up) == VPU_ENDED && up.parent >= 0 &&
        nt_kind(nt, up.parent) == NK_CallNode && nt_ref(nt, up.parent, "receiver") == up.node) {
      /* (a call chained on a walk's answer: its value is the walked
         Array's again, or one built from it, `each_with_object([])`) */
      if (param_call_keeps_recv(c, up.parent)) return !walked;
      /* (a push on a walk's answer is no push the fill records) */
      if (param_walk_call(c, up.parent)) walked = 1;
      else if (walked || !param_push_call(c, up.parent)) return 0;
      x = up.parent;
      continue;
    }
    break;
  }
  if (an_node_dropped(c, x)) return 1;
  /* (a value of the reader itself, or of a method whose value nothing
     reads: `initialize` ending in `@items = []`, which `new` drops) */
  Scope *s = comp_scope_of(c, x);
  if (s && s->name && s >= c->scopes && s < c->scopes + c->nscopes) {
    int mi = (int)(s - c->scopes), leaves[64];
    if (sp_streq(s->name, reader) || !cplan_method_value_read(c, mi)) {
      int n = method_value_leaves_or_nil(c, mi, leaves, 64);
      for (int i = 0; i < n && i < 64; i++)
        if (leaves[i] == x) return 1;
    }
  }
  /* (an argument Kernel's p, pp, print or puts writes out: fill_print_arg) */
  if (fill_print_arg(c, x)) return 1;
  if (x != r) return 0;
  int call = par[r];
  if (call >= 0 && nt_kind(nt, call) == NK_ArgumentsNode) call = par[call];
  if (call < 0 || nt_kind(nt, call) != NK_CallNode) return 0;
  int argc = 0;
  const int *av = nt_call_args(nt, call, &argc);
  if (nt_argv_has(nt, av, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS)) return 0;
  int mi = cplan_user(c, call).mi, pos = -1;
  for (int k = 0; k < argc; k++)
    if (av[k] == r) pos = k;
  if (mi < 0 || pos < 0) return 0;
  Scope *m = &c->scopes[mi];
  int pk = param_for_arg_slot(c, m, pos, argc);
  return pk >= 0 && m->pnames[pk] && param_fill_reads_safe(c, m, m->pnames[pk], r);
}

/* Does every read of instance variable `ivname` of class `cid` (or of a
   class related to it by inheritance or inclusion, or of an owner the
   compiler cannot name) leave its Array to pushes (ivar_fill_read_ok)?
   A read the program puts in a container, a constant or another object
   (`REG << @items`, `[@items]`), or hands to a call that may keep it
   (`p @items`), denies: a push through that one, of another kind, would
   reach the Array a fill typed. A write of the name whose value is used
   is read the same way. */
int ivar_fill_reads_safe(Compiler *c, int cid, const char *ivname) {
  const NodeTable *nt = c->nt;
  const char *reader = ivname[0] == '@' ? ivname + 1 : ivname;
  /* (a reader of a name CRuby calls by itself, `to_a` for `Array(b)`, is
     read where no call of it is written: ic_core_callback) */
  if (ic_core_callback(reader, 0)) return 0;
  /* (a write answers the Array it leaves in the ivar too: `$g = (@items ||=
     [])`, `$g = (@items = [])`; one whose value is thrown away passes) */
  static const NodeKind kinds[] = { NK_InstanceVariableReadNode, NK_InstanceVariableWriteNode,
    NK_InstanceVariableOrWriteNode, NK_InstanceVariableAndWriteNode, NK_InstanceVariableOperatorWriteNode };
  for (size_t q = 0; q < sizeof kinds / sizeof kinds[0]; q++)
    NT_FOREACH_KIND(nt, kinds[q], id) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || !sp_streq(nm, ivname)) continue;
      int k = comp_ivar_owner(c, id);
      /* (a read owned by a module runs on any includer's object, whose
         ivar may be the reader's: only an unrelated class's is skipped) */
      if (k >= 0 && !comp_class_is_module(c, &c->classes[k]) && !class_isa_user(c, k, cid) &&
          !class_isa_user(c, cid, k)) continue;
      /* (one outside an instance method, a class body's or a class
         method's, is the class object's ivar, which may share the slot
         and is reached by no reader of an instance) */
      Scope *sc = comp_scope_of(c, id);
      if (!sc || sc->def_node < 0 || sc->is_cmethod) return 0;
      if (!ivar_fill_read_ok(c, id, reader)) return 0;
    }
  /* (and so does every call of the reader's name, whatever its receiver:
     its value is the Array too, and `throw :t, o.items`, `Thread.new(o.items)`,
     `Fiber.yield o.items` or `proc { o.items }` hands it where a push of
     another kind reaches it unseen. A Symbol or a String spelling the name
     (`o.method(:items)`), but for the attr_* call defining it, denies) */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, reader)) continue;
    if (!ivar_fill_read_ok(c, id, reader)) return 0;
  }
  const int *par = comp_parent_map(c);
  static const NodeKind spelled[] = { NK_SymbolNode, NK_StringNode };
  static const char *const fields[] = { "value", "content" };
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, spelled[q], id) {
      const char *v = nt_str(nt, id, fields[q]);
      if (!v || !sp_streq(v, reader)) continue;
      int call = par[id];
      if (call >= 0 && nt_kind(nt, call) == NK_ArgumentsNode) call = par[call];
      if (call >= 0 && nt_kind(nt, call) == NK_CallNode && is_attr_name(nt_str(nt, call, "name"))) {
        /* (an attr_* in `class << self` defines the class object's reader) */
        int up = par[call];
        while (up >= 0 && nt_kind(nt, up) != NK_ClassNode && nt_kind(nt, up) != NK_ModuleNode &&
               nt_kind(nt, up) != NK_SingletonClassNode)
          up = par[up];
        if (up >= 0 && nt_kind(nt, up) != NK_SingletonClassNode) continue;
      }
      return 0;
    }
  return 1;
}

/* Does method m's first statement bind parameter `name` to a new Array
   (`a = a.dup`, `a += [x]`), leaving the argument as it was and handing it
   nowhere (param_reads_safe), as do its parameters' defaults, which run
   before? What the method mutates after it is that Array, not the
   argument. */
static int param_rebound_first(Compiler *c, Scope *m, const char *name) {
  const NodeTable *nt = c->nt;
  for (int k = 0; k < m->nparams; k++) {
    int dv = m->pdefault ? m->pdefault[k] : -1;
    if (dv >= 0 && !param_reads_safe(c, dv, name)) return 0;
  }
  int b = m->body;
  while (b >= 0) {
    NodeKind bk = nt_kind(nt, b);
    if (bk == NK_ParenthesesNode) {
      int body = nt_ref(nt, b, "body"), cnt = 0;
      if (body >= 0 && nt_kind(nt, body) == NK_StatementsNode) {
        const int *st = nt_arr(nt, body, "body", &cnt);
        b = cnt > 0 ? st[0] : -1;
      }
      else b = body;
      continue;
    }
    if (bk != NK_StatementsNode) break;
    int cnt = 0;
    const int *st = nt_arr(nt, b, "body", &cnt);
    b = cnt > 0 ? st[0] : -1;
  }
  NodeKind k = b >= 0 ? nt_kind(nt, b) : NK_NilNode;
  if (k != NK_LocalVariableWriteNode && k != NK_LocalVariableOperatorWriteNode) return 0;
  const char *wn = nt_str(nt, b, "name");
  if (!wn || !sp_streq(wn, name)) return 0;
  int v = nt_ref(nt, b, "value");
  if (v < 0) return 0;
  /* (a new Array: `a = a.to_a`, `a.itself`, `a.tap {}` hand back the same
     one; an operator write only for the operators that build one) */
  if (k == NK_LocalVariableWriteNode && !is_fresh_array(c, v)) return 0;
  if (k == NK_LocalVariableOperatorWriteNode) {
    const char *op = nt_str(nt, b, "binary_operator");
    if (!op || !(sp_streq(op, "+") || sp_streq(op, "-") || sp_streq(op, "|") || sp_streq(op, "&"))) return 0;
  }
  return param_reads_safe(c, v, name);
}

/* May method m answer parameter `name`'s own Array (`def same(a) = a`,
   `a.sort!`, `a.tap { }`) to call `provided` is an argument of, where the
   call's value is used? The caller then holds the copy where it held its
   argument. A method whose values cannot all be named may. */
static int param_answered(Compiler *c, Scope *m, const char *name, int provided) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  /* (from above the argument: one that is a call, `sb.items`, is not the
     call it is an argument of) */
  int call = provided >= 0 ? par[provided] : -1;
  while (call >= 0 && nt_kind(nt, call) != NK_CallNode && nt_kind(nt, call) != NK_SuperNode) call = par[call];
  /* (a call whose statement drops the value is not used, in parentheses,
     `(same(a));`, though an_def_value_used counts any parenthesized call as
     used, or at the end of a branch, where a rewrite puts a call on a
     receiver that may be nil) */
  if (call >= 0 && vp_dropped(nt, par, call)) return 0;
  if (call >= 0 && !an_def_value_used(nt, par, call)) return 0;
  int lv[256];
  int n = method_value_leaves_or_nil(c, (int)(m - c->scopes), lv, 256);
  if (n < 0) return 1;
  for (int i = 0; i < n; i++) {
    /* down the receivers of calls that may answer theirs: one whose row
       or name family says so (`sort!`, `each { }`, `itself`), one with no
       Array row, or one the program's own method answers; a builtin row
       answering something else (`dup`, `size`) stops it */
    int x = lv[i];
    for (;;) {
      int one = -1;
      if (x >= 0 && vp_one(nt, x, VPS_NONE, &one) == VP1_NODE) x = one;
      if (x < 0 || nt_kind(nt, x) != NK_CallNode) break;
      const char *cn = nt_str(nt, x, "name");
      int argc = 0, hb = nt_ref(nt, x, "block") >= 0;
      nt_call_args(nt, x, &argc);
      if (cn && bop_row_takes(BOP_ANY_ARRAY, cn, argc, hb) && !bop_answers_recv(BOP_ANY_ARRAY, cn, argc, hb) &&
          !array_answers_receiver_name(cn) && cplan_user(c, x).mi < 0) break;
      x = nt_ref(nt, x, "receiver");
    }
    const char *rn = x >= 0 && nt_kind(nt, x) == NK_LocalVariableReadNode ? nt_str(nt, x, "name") : NULL;
    if (rn && sp_streq(rn, name)) return 1;
  }
  return 0;
}

/* Would parameter `idx` of `m`, taking argument `provided` as a copy of
   another Array kind, mutate storage the caller still holds? 1 where the
   method mutates the parameter itself (*direct 1) or hands it on to where
   it is (push_widened), or answers it (param_answered, *direct 2); 0 for a
   literal or a new Array, whose copy is the only
   one there is, and where the method binds the parameter to another value
   first (param_rebound_first). */
static int copied_array_arg_mutated(Compiler *c, Scope *m, int idx, int provided, int *direct) {
  LocalVar *p = m && idx >= 0 && idx < m->nparams && m->pnames[idx] ? scope_local(m, m->pnames[idx]) : NULL;
  *direct = 0;
  return m && idx >= 0 && idx < m->nparams && m->pnames[idx] &&
         (view_retained(provided) || (nt_kind(c->nt, provided) != NK_ArrayNode && !is_fresh_array(c, provided))) &&
         !param_rebound_first(c, m, m->pnames[idx]) &&
         ((*direct = scope_mutates_array_local(c, (int)(m - c->scopes), m->pnames[idx], 0)) ||
          (p && p->push_widened) ||
          (param_answered(c, m, m->pnames[idx], provided) && (*direct = 2)));
}

/* Refuse an Array[Integer] / [String] / [Float] argument `provided` that
   parameter `idx` of `m`, a general Array, would take as a copy the method
   mutates (see the binding in emit_arg_or_default_fill). */
void refuse_copied_array_arg(Compiler *c, Scope *m, int idx, int provided, TyKind at) {
  int direct = 0;
  if (copied_array_arg_mutated(c, m, idx, provided, &direct)) {
    char msg[512];
    snprintf(msg, sizeof msg,
             "an Array[%s] is passed to `%s`'s parameter `%s`, which the method %s: the "
             "parameter is a general Array and the argument would be copied into it, so the "
             "mutation would not reach the caller's array. Give the parameter the argument's kind "
             "(an rbs seed, or callers that all pass Array[%s]), or build the argument as a general Array.",
             at == TY_INT_ARRAY ? "Integer" : at == TY_STR_ARRAY ? "String" : "Float",
             m->name ? m->name : "?", m->pnames[idx],
             direct == 2 ? "returns, the caller then holding the copy" : direct ? "mutates" : "hands on to where it is mutated",
             at == TY_INT_ARRAY ? "Integer" : at == TY_STR_ARRAY ? "String" : "Float");
    unsupported_feature(c, provided, msg);
  }
}

/* ...and the other way: a general Array argument `provided` that parameter
   `idx` of `m`, an Array[Integer] / [String] / [Float] its RBS seed
   declares, takes as a copy of its kind, which the method mutates: the
   mutation would not reach the caller's array (#825). */
void refuse_copied_poly_array_arg(Compiler *c, Scope *m, int idx, int provided, TyKind pt) {
  int direct = 0;
  LocalVar *p = m && idx >= 0 && idx < m->nparams && m->pnames[idx] ? scope_local(m, m->pnames[idx]) : NULL;
  /* an inferred typed Array parameter took this copy before seeds existed (late_ivar_widen_keeps_global_store) */
  if (!p || !p->rbs_seeded) return;
  if (copied_array_arg_mutated(c, m, idx, provided, &direct)) {
    const char *k = pt == TY_INT_ARRAY ? "Integer" : pt == TY_STR_ARRAY ? "String" : "Float";
    char msg[512];
    snprintf(msg, sizeof msg,
             "a general Array is passed to `%s`'s parameter `%s`, declared Array[%s], which the method %s: "
             "the argument would be copied into an Array[%s], so the mutation would not reach the caller's "
             "array. Build the argument as an Array[%s], or declare the parameter as Array[untyped].",
             m->name ? m->name : "?", m->pnames[idx], k,
             direct == 2 ? "returns, the caller then holding the copy" : direct ? "mutates" : "hands on to where it is mutated", k, k);
    unsupported_feature(c, provided, msg);
  }
}

static void emit_arg_or_default_at(Compiler *c, Scope *m, int idx, int provided, Buf *out);

/* A write to a shared-mutable-string local, `buf = +"abc"`, where the value
   has to be the HANDLE (a shared-string parameter's argument). Its node type
   is String, so the value forms produce the const char * copy; run the write
   as a statement instead and yield the local's sp_String *. So does any
   other write whose slot holds the shared String handle (an ivar's, a
   global's, a class variable's, a `||=` or `&&=`: repr_write_share), as
   that slot's handle. A write already hoisted into a temp
   (emit_args_filled) is that temp. Returns 0 for any other node. */
int emit_strbuf_local_write_handle(Compiler *c, int node, Buf *out) {
  if (node < 0) return 0;
  int local = nt_kind(c->nt, node) == NK_LocalVariableWriteNode;
  const char *nm = local ? nt_str(c->nt, node, "name") : NULL;
  LocalVar *lv = nm ? scope_local(comp_scope_of(c, node), nm) : NULL;
  if (local ? !repr_of_slot(c, lv).handle : !repr_write_share(c, nt_paren_single(c->nt, node))) return 0;
  /* a write that ran first is its temp, or the handle emit_arg_temp took
     of a shared one */
  int slot = view_value_slot(c, node);
  if (slot >= 0) {
    int th = g_argov.temps[slot].handle;
    if (th >= 0) buf_printf(out, "_t%d", th);
    else buf_puts(out, g_argov.text[slot]);
    return 1;
  }
  if (!local) return emit_strbuf_write_handle(c, node, out);
  buf_puts(out, "({ ");
  emit_assign(c, node, out, 0);
  buf_puts(out, " ");
  emit_local_ref(c, node, nm, out);
  buf_puts(out, "; })");
  return 1;
}

/* A parameter a closure in its method captures is a heap cell, and a default
   that builds such a closure (`b: -> { a }`) captures the hoisted alias through
   its cell spelling: give the alias `lv_<uniq>` that cell too. */
void emit_pd_cell_alias_into(Compiler *c, LocalVar *plv, const char *uniq, Buf *b, int indent) {
  if (!plv || !plv->is_cell) return;
  emit_inlined_local_decl(c, plv, uniq, b, indent);
  emit_indent(b, indent);
  if (plv->type == TY_PROC) buf_printf(b, "*_cell_%s = (sp_int)(uintptr_t)lv_%s;\n", uniq, uniq);
  else buf_printf(b, "*_cell_%s = lv_%s;\n", uniq, uniq);
}
static void emit_pd_cell_alias(Compiler *c, LocalVar *plv, const char *uniq) {
  emit_pd_cell_alias_into(c, plv, uniq, g_pre, g_indent);
}

/* A default of a method spliced in place (see g_inl_dflt_scope) is callee
   code: an earlier parameter is the inline's renamed local, and self is the
   receiver. Setup the default hoists would land ahead of the whole call,
   before those parameters are bound, so it stays inside the value. */
/* A callee default can create a closure. Its receiver is the one
   installed for the default, even inside a rebound caller's lambda.
   Supplied arguments retain the caller's entire receiver context. */
typedef struct { CgSelfBind self; int rself; } DefaultSelf;
static DefaultSelf default_self_bind(const char *self, const char *deref, int cls) {
  DefaultSelf saved = { cg_self_bind(self, deref, cls), g_cg.self.ie_rself_on };
  g_cg.self.ie_rself_on = 0;
  return saved;
}
static void default_self_leave(DefaultSelf saved) {
  cg_self_unbind(saved.self);
  g_cg.self.ie_rself_on = saved.rself;
}

static const Scope *g_inl_dflt_on_recv = NULL;
static void emit_inlined_default(Compiler *c, Scope *m, int idx, Buf *out) {
  const Scope *sv_on_recv = g_inl_dflt_on_recv;
  g_inl_dflt_on_recv = g_inl_dflt.self ? m : NULL;
  int sv_nren = g_ren.n;
  DefaultSelf sv_sb = default_self_bind(g_inl_dflt.self ? g_inl_dflt.self : g_cg.self.self,
                                  g_inl_dflt.self ? g_inl_dflt.deref : g_cg.self.self_deref,
                                  g_inl_dflt.cls >= 0 ? g_inl_dflt.cls : g_cg.self.emitting_class_id);
  RenHide dh;
  int hid = g_inl_dflt.nren <= g_ren.n;
  if (hid) ren_hide(&dh, g_inl_dflt.nren);
  else g_ren.n = g_inl_dflt.nren;
  g_inl_dflt.scope = NULL;
  Buf pre = {0}, val = {0};
  CgPre sv_pre = cg_pre_enter(&pre, 0);
  /* a class method inherited by the receiving class builds that class's
     object where the slot is typed with the defining class's */
  LocalVar *pv = m->pnames[idx] ? scope_local(m, m->pnames[idx]) : NULL;
  if (pv && ty_is_object(pv->type) && !comp_ty_value_obj(c, pv->type) &&
      g_cg.self.emitting_class_id != ty_object_class(pv->type))
    buf_printf(&val, "(sp_%s *)", c->classes[ty_object_class(pv->type)].c_name);
  emit_arg_or_default_at(c, m, idx, -1, &val);
  g_inl_dflt_on_recv = sv_on_recv;
  cg_pre_leave(sv_pre);
  g_inl_dflt.scope = m;
  if (hid) ren_unhide(&dh);
  g_ren.n = sv_nren; default_self_leave(sv_sb);
  if (pre.len) buf_printf(out, "({\n%s%s; })", pre.p, val.p ? val.p : "");
  else buf_puts(out, val.p ? val.p : "");
  free(pre.p); free(val.p);
}

/* A default a dispatch arm omits runs on the receiver as the arm's class: the
   caller's self may be another class, or none at all at top level (#4873). */
void emit_arg_or_default(Compiler *c, Scope *m, int idx, int provided, Buf *out) {
  if (provided < 0 && g_inl_dflt.scope == m && g_inl_dflt.depth == g_cg.fn.expr_depth && m->pdefault &&
      m->pdefault[idx] >= 0) {
    emit_inlined_default(c, m, idx, out);
    return;
  }
  if (provided >= 0 || !g_arm_dflt.self || g_arm_dflt.scope != m || g_arm_dflt.depth != g_cg.fn.expr_depth ||
      !m->pdefault || m->pdefault[idx] < 0) {
    emit_arg_or_default_at(c, m, idx, provided, out);
    return;
  }
  const char *sv_arm = g_arm_dflt.self;
  DefaultSelf sv_sb = default_self_bind(g_arm_dflt.self, g_arm_dflt.deref, m->class_id);
  g_arm_dflt.self = NULL;
  /* Only omitted expressions belong to the callee. A yield here uses
     the same proc as the body, even if the caller has its own block. */
  CgYieldState sv_yield = g_cg.yield;
  int sv_lowered = g_cg.fn.current_scope_is_lowered;
  if (g_arm_dflt.proc_ref) {
    g_cg.yield.block_id = -1;
    g_cg.yield.block_param_name = m->blk_param;
    g_cg.yield.proc_ref = g_arm_dflt.proc_ref;
    g_cg.yield.slot_ty = TY_POLY;
    g_cg.yield.slot_handle = 0;
    g_cg.fn.current_scope_is_lowered = 0;
  }
  emit_arg_or_default_at(c, m, idx, provided, out);
  g_cg.fn.current_scope_is_lowered = sv_lowered;
  g_cg.yield = sv_yield;
  g_arm_dflt.self = sv_arm;
  default_self_leave(sv_sb);
}

/* an argument no conversion fits into a parameter its RBS signature
   types (an arm of a run-time dispatch this call may never take:
   `m.classify("gear")` over two modules whose classify take a String
   and an Array): the seed's TypeError where the call runs, as a boxed
   argument's check raises it (emit_rbs_checked_text), not a refusal.
   So does a `bool` one (a class value's `new` reaching a seeded
   initialize's entry with an object of another class), which names
   no class of its own. */
static int rbs_param_misfit(Compiler *c, const LocalVar *p, int provided, TyKind at, TyKind pt) {
  return p && p->rbs_seeded && !ty_is_unknown_or_void(at) &&
         repr_coerce_text_form(c, provided, at, pt, CO_HOLD) == CF_REFUSE &&
         (ty_is_array(pt) || ty_is_hash(pt) || pt == TY_BOOL || conv_cls_name_of(c, pt));
}

/* The raise of such an argument; `tail` is the parameter's C value after it. */
static void emit_rbs_param_misfit(Compiler *c, int provided, TyKind pt, const char *tail, Buf *out) {
  const char *want = ty_is_array(pt) ? "Array" : ty_is_hash(pt) ? "Hash" : pt == TY_BOOL ? "true or false"
                   : conv_cls_name_of(c, pt);
  int tv = ++g_tmp;
  buf_printf(out, "({ sp_RbVal _t%d = ", tv);
  emit_boxed(c, provided, out);
  buf_printf(out, "; sp_raise_cls(\"TypeError\", sp_sprintf(\"wrong argument type %%s (expected %s)\", "
                  "sp_poly_class_name(_t%d))); %s; })", want, tv, tail);
}

static void emit_arg_or_default_fill(Compiler *c, Scope *m, int idx, int provided, Buf *out);

/* A default is emitted in place at the call site, so one whose expression
   omits the same argument of the same method again has no finite emission.
   desugar_recursive_param_defaults moves such a default into a method of its
   own; one it has to leave (it reads the caller's block, or `super`) is
   refused here rather than recursing until the compiler's stack runs out.
   The same default may be entered twice legitimately: the by-reference path
   re-enters for the plain value. A silent probe that unwinds past an open
   default restores g_open_defaults along with its other state. */
enum { OPEN_DEFAULTS_MAX = 256 };
static struct { Scope *m; int idx; } g_open_default[OPEN_DEFAULTS_MAX];
/* the method whose parameter default is being spelled innermost, or NULL */
Scope *open_default_method(void) { return g_cg.fn.open_defaults > 0 ? g_open_default[g_cg.fn.open_defaults - 1].m : NULL; }

static void emit_arg_or_default_at(Compiler *c, Scope *m, int idx, int provided, Buf *out) {
  if (provided >= 0 || !m->pdefault || m->pdefault[idx] < 0) {
    emit_arg_or_default_fill(c, m, idx, provided, out);
    return;
  }
  if (g_cg.fn.open_defaults >= OPEN_DEFAULTS_MAX)
    unsupported(c, m->pdefault[idx], "parameter defaults nested more than 256 deep at one call site");
  int seen = 0;
  for (int i = 0; i < g_cg.fn.open_defaults; i++)
    if (g_open_default[i].m == m && g_open_default[i].idx == idx) seen++;
  if (seen >= 2) {
    char msg[320];
    snprintf(msg, sizeof msg,
             "default of `%s`'s parameter `%s` that calls `%s` again with that argument omitted "
             "(one reading the caller's block or `super` cannot be moved into a method of its own)",
             m->name ? m->name : "?", m->pnames[idx] ? m->pnames[idx] : "?",
             m->name ? m->name : "?");
    unsupported(c, m->pdefault[idx], msg);
  }
  g_open_default[g_cg.fn.open_defaults].m = m;
  g_open_default[g_cg.fn.open_defaults].idx = idx;
  g_cg.fn.open_defaults++;
  int sv_nren = declare_default_locals(c, m, m->pdefault[idx]);
  EnvBind env;
  if (m->env_host) env_bind_begin(c, m, m->pdefault[idx], out, &env);
  emit_arg_or_default_fill(c, m, idx, provided, out);
  if (m->env_host) env_bind_end(out, &env);
  g_ren.n = sv_nren;
  g_cg.fn.open_defaults--;
}


/* A default expression evaluates in the CALLEE's context: a `self` inside
   it (e.g. `def self.f(rel = Wrap.new(self))`) is the callee's class, not
   whatever `self` the caller happens to have (#2443). Only the class-method
   case is representable at the call site (the Class object is a constant);
   an instance-method default referencing self keeps the caller's g_self,
   correct for the common same-class implicit-self call. The caller saves
   g_self, g_self_deref and g_emitting_class_id and puts them back. */
static void dflt_self_enter(Compiler *c, Scope *m, int dv, Buf *selfb) {
  /* an inlined class method's default already runs on the class it was
     called on, which may inherit it (emit_inlined_default) */
  if (dv >= 0 && m->class_id >= 0 && m->is_cmethod && g_inl_dflt_on_recv != m) {
    /* A nested call in the default can replace the last class token. */
    const char *token = cmethod_default_cls_token(c, m);
    if (token) buf_puts(selfb, token);
    else buf_printf(selfb, "((sp_Class){%d})", m->class_id);
    g_cg.self.self = selfb->p;
  }
  /* A constructor's default runs on the object being built, which exists by
     the time this is emitted (the ctor allocates first, then initializes).
     Its receiverless calls are that class's methods too: emitted with the
     caller's class, `N.new` from another class's method could not find the
     helper a recursive default calls, and refused the call or raised
     NoMethodError at run time. */
  else if (dv >= 0 && g_cg.self.ctor_self && scope_is_initialize(m)) {
    g_cg.self.self = g_cg.self.ctor_self;
    g_cg.self.self_deref = g_cg.self.ctor_self_deref ? g_cg.self.ctor_self_deref : "->";
    g_cg.self.emitting_class_id = m->class_id;
  }
}
static void emit_arg_or_default_fill(Compiler *c, Scope *m, int idx, int provided, Buf *out) {
  LocalVar *p = scope_local(m, m->pnames[idx]);
  Repr pr = p ? repr_of_slot(c, p) : (Repr){ .as_ty = TY_INT };
  TyKind pt = pr.as_ty; int pt_h = pr.handle;
  /* The boxed receiver of a builtin written in Ruby (`v.digits` is
     `__int_digits(v, 10)`; promote boxes it): a nil one raises CRuby's
     NoMethodError naming the method ahead of the body, whose first
     operation would name itself. A specialization's `__N` suffix is no
     part of the Ruby name. */
  if (provided >= 0 && idx == 0 && pt == TY_POLY && m->pnames[0] && sp_streq(m->pnames[0], "__self") &&
      m->name && (!strncmp(m->name, "__int_", 6) || !strncmp(m->name, "__flt_", 6) || !strncmp(m->name, "__cmp_", 6)) &&
      repr_of(c, provided).kind == RK_BOXED) {
    const char *rn = m->name + 6;
    size_t rl = strlen(rn);
    while (rl > 0 && rn[rl - 1] >= '0' && rn[rl - 1] <= '9') rl--;
    if (rl >= 2 && rl < strlen(rn) && rn[rl - 1] == '_' && rn[rl - 2] == '_') rl -= 2; else rl = strlen(rn);
    int tn = ++g_tmp;
    buf_printf(out, "({ sp_RbVal _t%d = ", tn); emit_expr(c, provided, out);
    buf_printf(out, "; if (_t%d.tag == SP_TAG_NIL) sp_nil_recv(\"%.*s\"); _t%d; })", tn, (int)rl, rn, tn);
    return;
  }
  /* An omitted `*rest` is an empty Array, not a NULL the body reads as nil:
     a dispatch arm that calls with no arguments (the boxed `call` switch)
     fills every parameter through here. */
  if (provided < 0 && idx == m->rest_idx && ty_is_array(pt) && !ty_is_obj_array(pt)) {
    const char *k = (pt == TY_POLY_ARRAY) ? "Poly" : array_kind(pt);
    if (k) { buf_printf(out, "sp_%sArray_new()", k); return; }
  }
  /* ...and an omitted `**kwrest` an empty Hash: the same arm handed it
     NULL, which `o.class`, `o.is_a?(Hash)` and `o.empty?` read as nil. */
  if (provided < 0 && idx == m->kwrest_idx && (ty_is_hash(pt) || pt == TY_POLY)) {
    const char *hcn = ty_is_hash(pt) ? ty_hash_cname(pt) : NULL;
    if (hcn) { buf_printf(out, "sp_%sHash_new()", hcn); return; }
    if (pt == TY_POLY) { buf_puts(out, "sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH)"); return; }
  }
  /* A nil-typed argument (a void call, an always-nil method) into a pointer
     parameter: evaluated for its effects, it passes the pointer's nil. Raw,
     the void call or its sp_int 0 was a C type error (#4930). */
  if (provided >= 0 && needs_root(pt) && pt != TY_POLY && !comp_ty_value_obj(c, pt) &&
      nt_kind(c->nt, provided) != NK_NilNode && !pt_h) {
    TyKind at = repr_as_ty(c, provided);
    if (ty_is_nil_or_void(at)) {
      buf_puts(out, "({ (void)("); emit_expr_for_effect(c, provided, out); buf_puts(out, "); NULL; })");
      return;
    }
  }
  /* A hash argument of a different KIND than the parameter's slot: the two are
     different C structs, so the assignment is not one C accepts. It is reachable
     through an RBS seed, which pins a parameter to `Hash[Symbol, untyped]` while
     the caller's own inference widens the value to the boxed-key hash (#3994).
     Convert through the runtime, which walks the pairs and raises on a key the
     target kind cannot hold. */
  if (provided >= 0 && ty_is_hash(pt) && hash_box_cls(pt)) {
    Repr ar = repr_of(c, provided);
    TyKind at = ar.as_ty;
    const char *conv = pt == TY_SYM_POLY_HASH ? "sp_seed_sym_hash_arg" : NULL;
    if (conv && ar.key != TY_UNKNOWN && !repr_hash_is(ar, ty_hash_key(pt), ty_hash_val(pt)) && hash_box_cls(at)) {
      buf_printf(out, "%s(sp_box_obj(", conv);
      emit_expr(c, provided, out);
      buf_printf(out, ", %s))", hash_box_cls(at));
      return;
    }
  }
  /* An empty `[]` argument carries no element type of its own and otherwise
     falls back to an IntArray, which mismatches a parameter typed from another
     call site (`P.new(deps: ["d1"])` then `P.new(deps: [])`). Build it at the
     parameter's type instead, the way the ternary arms already do (#3359). A
     bare `Array.new` is as empty, an empty `{}` or `Hash.new` is the same for
     a Hash parameter, and parentheses around any of them do not change it
     (emit_empty_literal_as sees through them). One the call ran ahead of the
     binding is its temp, below. */
  if (provided >= 0 && (ty_is_array(pt) || ty_is_ptr_array(pt) || ty_is_hash(pt)) &&
      !arg_ran_first(provided, 0) && emit_empty_literal_as(c, provided, pt, out))
    return;
  /* A String parameter takes the argument's object. The caller must
     see mutations through every alias (#3227). */
  if (provided >= 0 && repr_of_slot(c, p).handle) {
    emit_str_form_handle(c, provided, out);
    return;
  }
  /* `show(buf = +"abc")`: the write runs, and the argument is the local's
     handle -- the parameter and the local are one object. The analyzer
     types the parameter from the write, which is the local's sp_String *,
     while the write's value form is the const char * copy. */
  if (repr_of_slot(c, p).handle && emit_strbuf_local_write_handle(c, provided, out)) return;
  if (repr_of_slot(c, p).handle) {
    int dvP = m->pdefault[idx];
    /* The default runs on the callee. As for a provided argument, bind
       the selected String itself, including a captured receiver's ivar. */
    DefaultSelf sv_sb = default_self_bind(g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id);
    Buf dself = {0};
    dflt_self_enter(c, m, dvP, &dself);
    if (dvP < 0) buf_puts(out, "sp_strface_h_bytes((&(\"\\xff\")[1]))");
    else if (repr_of(c, dvP).as_ty == TY_NIL) {
      if (!subtree_is_pure_read(c, dvP)) {
        buf_puts(out, "({ (void)("); emit_expr_for_effect(c, dvP, out); buf_puts(out, "); NULL; })");
      }
      else buf_puts(out, "NULL");
    }
    else {
      Repr dr = repr_of(c, dvP);
      if (dr.kind != RK_BOXED && !ty_is_string(dr.as_ty) && dr.as_ty != TY_UNKNOWN &&
          !(ty_is_object(dr.as_ty) && comp_ary_is_str(c, ty_object_class(dr.as_ty)))) {
        buf_puts(out, "({ (void)("); emit_expr_for_effect(c, dvP, out); buf_puts(out, "); (sp_String *)NULL; })");
      }
      else emit_strbuf_handle_of(c, dvP, out);
    }
    default_self_leave(sv_sb);
    free(dself.p);
    return;
  }
  /* An unused/unresolved param is declared poly (sp_RbVal) in the method
     signature (codegen.c maps TY_UNKNOWN params to TY_POLY); box the argument
     to match, so a virtually-dispatched call into such a slot passes a valid
     sp_RbVal rather than a raw value (or `void` temp). */
  if (p && pt == TY_UNKNOWN) pt = TY_POLY;
  if (provided >= 0) {
    /* A typed array into a boxed parameter the method stores an element
       into that the array cannot hold: the store promotes a copy, and the
       caller's array never sees it. The binding widens the arrays it can
       follow back to where they are built (widen_arg_array); a literal or a
       new array is storage nobody else holds, and the rest are refused
       rather than miscompiled. */
    if (pt == TY_POLY && c->store_misfit_arg && provided < c->node_cap && c->store_misfit_arg[provided] &&
        (view_retained(provided) || !is_fresh_array(c, provided))) {
      Repr ar = repr_of(c, provided);
      if (ar.elem == TY_INT || ar.elem == TY_STRING || ar.elem == TY_FLOAT) {
        const char *ek = ar.elem == TY_INT ? "Integer" : ar.elem == TY_STRING ? "String" : "Float";
        char msg[512];
        snprintf(msg, sizeof msg,
                 "an Array[%s] is passed to `%s`'s parameter `%s`, which the method stores elements of "
                 "other kinds into: the caller's array cannot hold them, and the store would go to a "
                 "copy it never sees. Build the argument where the call can follow it (an array literal "
                 "or a new array, through locals and method values), so it is widened with the parameter.",
                 ek, m->name ? m->name : "?", m->pnames[idx]);
        unsupported_feature(c, provided, msg);
      }
    }
    /* the receiver of a builtin written in Ruby, boxed (a promote-widened
       slot): nil has none of these methods, CRuby's NoMethodError naming
       the method */
    if (pt == TY_POLY && idx == 0 && m->pnames[0] && sp_streq(m->pnames[0], "__self") && m->name &&
        (!strncmp(m->name, "__int_", 6) || !strncmp(m->name, "__flt_", 6) || !strncmp(m->name, "__cmp_", 6)) &&
        (repr_of(c, provided).kind == RK_BOXED || node_may_be_nil(c, provided))) {
      const char *rn = m->name + 6;
      size_t rl = strlen(rn);
      while (rl > 0 && rn[rl - 1] >= '0' && rn[rl - 1] <= '9') rl--;
      if (rl >= 2 && rl < strlen(rn) && rn[rl - 1] == '_' && rn[rl - 2] == '_') rl -= 2; else rl = strlen(rn);
      int tn = ++g_tmp;
      buf_printf(out, "({ sp_RbVal _t%d = ", tn); emit_boxed(c, provided, out);
      buf_printf(out, "; if (_t%d.tag == SP_TAG_NIL) sp_raise_poly_nomethod(\"%.*s\", _t%d); _t%d; })", tn, (int)rl, rn, tn, tn);
    }
    else if (pt == TY_POLY) emit_boxed(c, provided, out);   /* box into a poly param */
    else {
      Repr ar = repr_of(c, provided);
      TyKind at = ar.as_ty;
      /* An int argument reaching a bigint parameter is promoted at the
         boundary. That is the whole premise of ty_unify keeping int-and-bigint
         at bigint rather than widening to poly -- but the promotion was only
         wired into the arithmetic operands, so `def f(x) = x.to_s` called with
         both 1 and 2**200 typed its parameter sp_Bigint* and then passed it a
         raw sp_int. */
      if (pt == TY_BIGINT && !ar.big && ar.kind != RK_BOXED && ty_is_numeric(at)) {
        emit_bigint_operand(c, provided, out);
        return;
      }
      if (pt == TY_BIGINT && ar.kind == RK_BOXED) {
        buf_puts(out, "sp_poly_as_bigint_or_nil("); emit_expr(c, provided, out); buf_puts(out, ")");
        return;
      }
      /* a Float held boxed (promote's `x - 0.5`, an Integer local's
         arithmetic) reaching a Float parameter is unboxed at the boundary:
         passed as it is, the sp_RbVal met an sp_float and the C did not
         build (a parameter that keeps nil, an sp_ofloat, converts below) */
      if (pt == TY_FLOAT && ar.kind == RK_BOXED && !(p && slot_is_oint(p))) {
        Buf ab; memset(&ab, 0, sizeof ab);
        emit_expr(c, provided, &ab);
        emit_unbox_text(c, TY_FLOAT, ab.p ? ab.p : "sp_box_nil()", out);
        free(ab.p);
        return;
      }
      /* A parameter a --rbs seed pins to a typed array (`Array[String]`)
         keeps its kind where inference would have widened it, so a poly
         array reaches it as it is: the elements are converted at the
         boundary, the way a seeded store converts them (#1827). Passed
         unconverted, the sp_PolyArray * was bound as the typed array and
         the C did not build (#5147). */
      if ((ty_is_prim_array(pt)) &&
          (ar.elem == TY_POLY || ar.kind == RK_BOXED)) {
        /* (the conversion of a general Array is a copy, which a method
           that mutates the parameter must not be handed in the caller's
           array's place, refuse_copied_poly_array_arg; a parameter only an RBS
           seed types, as one inference typed is the binding's to widen) */
        if (ar.elem == TY_POLY && ar.kind != RK_BOXED && p && p->rbs_seeded)
          refuse_copied_poly_array_arg(c, m, idx, provided, pt);
        Buf ab = {0}, bx = {0};
        emit_expr(c, provided, &ab);
        if (ar.elem == TY_POLY) emit_boxed_text(c, TY_POLY_ARRAY, ab.p ? ab.p : "NULL", &bx);
        /* a box is asserted to be an Array before it is read as one: a
           String through an untyped parameter was read as nil (#10681) */
        else if (p && p->rbs_seeded)
          emit_rbs_checked_text(c, pt, m->pnames[idx], ab.p ? ab.p : "sp_box_nil()", &bx);
        else buf_puts(&bx, ab.p ? ab.p : "sp_box_nil()");
        emit_unbox_text(c, pt, bx.p ? bx.p : "sp_box_nil()", out);
        free(ab.p); free(bx.p);
        return;
      }
      /* A nil literal reaching a parameter a seed pins to a builtin object
         that is no nilable (a Time, a Thread, an IO, a Mutex, ...) takes the
         check a boxed nil takes, as the C handle would be read as NULL */
      if (at == TY_NIL && p && p->rbs_seeded && p->rbs_decl_type != TY_UNKNOWN && !p->rbs_nilable &&
          (pt == TY_TIME || pt == TY_THREAD || pt == TY_FIBER || pt == TY_RANDOM || pt == TY_IO ||
           pt == TY_QUEUE || pt == TY_MUTEX || pt == TY_CONDVAR)) {
        Buf bx = {0};
        emit_rbs_checked_text_nil(c, pt, m->pnames[idx], "sp_box_nil()", 0, &bx);
        emit_unbox_text(c, pt, bx.p ? bx.p : "sp_box_nil()", out);
        free(bx.p);
        return;
      }
      /* Bare call inside a class/module body: analyze may not have resolved the
         type. Look it up now. */
      if (at == TY_UNKNOWN && emit_self_class_body(c, provided) >= 0) {
        if (nt_kind(c->nt, provided) == NK_CallNode && nt_ref(c->nt, provided, "receiver") < 0) {
          const char *bn = nt_str(c->nt, provided, "name");
          int bsmi = bn ? cplan_method_target(c, provided, g_cg.self.class_body_id, bn, CT_CMETHOD, NULL) : -1;
          if (bsmi >= 0) at = (TyKind)c->scopes[bsmi].ret;
        }
      }
      /* empty array literal `[]` defaults to IntArray in emit_expr; if the
         parameter expects a different array type, emit the right constructor */
      int nen = 0;
      NodeKind pty_node_k = nt_kind(c->nt, provided);
      int is_empty_arr = pty_node_k == NK_ArrayNode &&
                         (nt_arr(c->nt, provided, "elements", &nen), nen == 0);
      if (!arg_ran_first(provided, 0) && is_empty_arr && ty_is_array(pt) && pt != TY_INT_ARRAY) {
        if (pt == TY_POLY_ARRAY) buf_puts(out, "sp_PolyArray_new()");
        else { const char *k = array_kind(pt); if (k) buf_printf(out, "sp_%sArray_new()", k); else emit_expr(c, provided, out); }
      }
      /* empty hash literal `{}` with unknown type: emit the param's hash constructor.
         Must be checked before the poly-unbox path below, as at==TY_UNKNOWN for {}.  */
      else {
        int phn = 0;
        int is_empty_hash = (nt_is_hash_kind(pty_node_k)) &&
                             (nt_arr(c->nt, provided, "elements", &phn), phn == 0);
        if (!arg_ran_first(provided, 0) && is_empty_hash && at == TY_UNKNOWN && ty_is_hash(pt)) {
          const char *hn = ty_hash_cname(pt);
          if (hn) { buf_printf(out, "sp_%sHash_new()", hn); return; }
        }
        /* A typed hash into a parameter the method stores foreign keys or
           values into (push_widened): the binding widens the caller's hash
           where it can see how it is built, and a copy would drop the
           stores, so the rest are refused rather than miscompiled. */
        if (pt == TY_POLY_POLY_HASH && ty_is_hash(at) && at != TY_POLY_POLY_HASH &&
            m && idx >= 0 && idx < m->nparams && m->pnames[idx]) {
          LocalVar *hp = scope_local(m, m->pnames[idx]);
          if (hp && hp->push_widened) {
            char msg[512];
            snprintf(msg, sizeof msg,
                     "a typed Hash is passed to `%s`'s parameter `%s`, which the method stores keys or "
                     "values of other types into: the caller's hash cannot hold them, and a converted copy "
                     "would not see the stores. Build the argument where the call can follow it (a hash "
                     "literal or `Hash.new`, through locals and method values), so it is widened with the "
                     "parameter.",
                     m->name ? m->name : "?", m->pnames[idx]);
            unsupported_feature(c, provided, msg);
          }
        }
        /* A concrete str-keyed hash arg (StrStrHash / StrIntHash) into a
           poly-valued hash param (StrPolyHash): the two structs store values
           differently (const char* / sp_int vs sp_RbVal), so a raw pointer
           pass reinterprets the layout and corrupts every read. Rebuild via the
           value-boxing converter, mirroring the local-assignment coercion in
           codegen_stmt.c. */
        if (pt == TY_STR_POLY_HASH && (at == TY_STR_STR_HASH || at == TY_STR_INT_HASH)) {
          buf_printf(out, "sp_StrPolyHash_from_%s(", at == TY_STR_STR_HASH ? "str_str_hash" : "str_int_hash");
          emit_expr(c, provided, out); buf_puts(out, ")");
          return;
        }
        /* A typed hash into a parameter an RBS signature types as the
           boxed-value Hash (`Hash[Integer, untyped]`) that the binding could
           not widen where it is built (bind_args_params): an element of an
           Array, a `select`'s value. A raw pointer of another layout has no
           conversion, and the call raised TypeError; it is rebuilt boxed, as
           the String-keyed case above is. */
        if (pt == TY_POLY_POLY_HASH && p && p->rbs_seeded && ty_is_hash(at) && at != TY_POLY_POLY_HASH) {
          buf_puts(out, "sp_PolyPolyHash_from_poly(");
          emit_boxed(c, provided, out); buf_puts(out, ")");
          return;
        }
        /* When the param is a typed hash pointer but the caller passes a poly
           or nil value (e.g. an uninit ivar), extract .v.p from the RbVal.
           sp_box_nil() stores v.i=0 so .v.p is NULL, which hash getters handle
           safely via their NULL guards. */
        if (ty_is_hash(pt) && (at == TY_POLY || at == TY_NIL || at == TY_UNKNOWN)) {
          const char *hn = ty_hash_cname(pt);
          if (hn) {
            /* The argument is rendered before its temp's declaration is
               written: what it hoists goes to the prelude too, and written
               after `sp_RbVal _tN = ` it took the initializer's place. A call
               whose own argument hoists a rooted box (`upd(perm(input))`)
               left the temp holding that box, the call ran as a statement
               of its own, and its result was dropped. */
            int ht = ++g_tmp;
            Buf ab2; memset(&ab2, 0, sizeof ab2);
            /* a nil one boxes: as an expression a literal nil is the C
               scalar 0, which no sp_RbVal initializer takes (#10677) */
            if (at == TY_NIL) emit_boxed(c, provided, &ab2);
            else emit_expr(c, provided, &ab2);
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "sp_RbVal _t%d = %s;\n", ht, ab2.p ? ab2.p : "sp_box_nil()");
            free(ab2.p);
            /* A poly-VALUED variant takes the converting entry rather than a
               pointer cast: the variants are separate C structs, so a boxed
               hash of another one read through the cast kept its keys and read
               every value as another type's zero -- silently (#3998). The
               entry hands back the pointer itself when the variant already
               matches, so an already-right hash keeps its identity. */
            const char *conv2 = pt == TY_STR_POLY_HASH  ? "sp_poly_as_str_poly_hash"
                              : pt == TY_SYM_POLY_HASH  ? "sp_poly_as_sym_poly_hash"
                              : pt == TY_POLY_POLY_HASH ? "sp_poly_as_poly_poly_hash" : NULL;
            /* ...and so does a scalar-valued one: an empty `{}` a version
               entry boxed as a PolyPolyHash was cast to a StrStrHash, and
               an Integer in the box was read as a Hash pointer. An RBS-seeded
               parameter asserts the box is a Hash first, as the typed-array
               arm does */
            const char *conv3 = pt == TY_STR_STR_HASH ? "sp_poly_as_str_str_hash"
                              : pt == TY_STR_INT_HASH ? "sp_poly_as_str_int_hash"
                              : pt == TY_INT_INT_HASH ? "sp_poly_as_int_int_hash"
                              : pt == TY_INT_STR_HASH ? "sp_poly_as_int_str_hash" : NULL;
            if (conv2) buf_printf(out, "%s(_t%d)", conv2, ht);
            else if (conv3 && p && p->rbs_seeded) {
              char tn[32]; snprintf(tn, sizeof tn, "_t%d", ht);
              Buf ck = {0};
              emit_rbs_checked_text(c, pt, m->pnames[idx], tn, &ck);
              buf_printf(out, "%s(%s)", conv3, ck.p ? ck.p : tn);
              free(ck.p);
            }
            else if (conv3) buf_printf(out, "%s(_t%d)", conv3, ht);
            else       buf_printf(out, "(sp_%sHash *)_t%d.v.p", hn, ht);
            return;
          }
        }
        /* A concrete typed array arg (IntArray/StrArray/FloatArray) into a
           poly-array param: the structs store elements differently (raw
           sp_int / const char ptr / sp_float vs boxed sp_RbVal), a raw pointer
           pass reinterprets the layout and every read is garbage -- pop
           returned a boxed nil built from a char* (#3137). Rebuild through
           the boxing converter, mirroring the local-assignment coercion. */
        if (pt == TY_POLY_ARRAY &&
            (ty_is_prim_array(at))) {
          /* The rebuild is a COPY, which is right for a value and wrong for
             storage the caller still holds: a callee that appends to the
             parameter appended to the copy and the caller's array never
             changed, silently (#4480). The binding widens the caller's
             array instead wherever it can follow it back to where it is
             built (widen_arg_array): a literal, a new array, a local, a
             method's value, an ivar that only ever holds new arrays. What
             it cannot follow is refused here rather than miscompiled. An
             array literal, or a new array a builtin answers, is storage
             nobody else holds, so its copy is the only one there is. A
             parameter the binding widened (push_widened) is mutated all the
             same, perhaps after the method hands it back as its value. */
          refuse_copied_array_arg(c, m, idx, provided, at);
          const char *cv = at == TY_INT_ARRAY ? "sp_PolyArray_from_int_array"
                         : at == TY_STR_ARRAY ? "sp_PolyArray_from_str_array"
                         : "sp_PolyArray_from_float_array";
          buf_printf(out, "%s(", cv); emit_expr(c, provided, out); buf_puts(out, ")");
          return;
        }
        /* poly arg into a concrete param (holds the right type at runtime):
           coerce, else the generated C assigns sp_RbVal to a const char* /
           sp_int / sp_float / sp_<Class>* slot. */
        const char *ptn = c_type_name(pt);
        /* an Integer or Float parameter that holds its nil beside the value
           takes the argument's oint form (nil, boxed, plain, a raise token);
           a nil into a plain slot raises the operand TypeError (a plain emit
           rendered nil as 0 and the callee saw an integer, #2438) */
        int self_rb = idx == 0 && m->pnames[0] && sp_streq(m->pnames[0], "__self") && m->name &&
                      (!strncmp(m->name, "__int_", 6) || !strncmp(m->name, "__flt_", 6) || !strncmp(m->name, "__cmp_", 6));
        /* the Ruby name of a builtin written in Ruby (`v.digits` is
           `__int_digits(v, 10)`; a specialization's `__N` suffix is no part of it) */
        const char *rn = self_rb ? m->name + 6 : "?";
        size_t rl = strlen(rn);
        if (self_rb) {
          while (rl > 0 && rn[rl - 1] >= '0' && rn[rl - 1] <= '9') rl--;
          if (rl >= 2 && rl < strlen(rn) && rn[rl - 1] == '_' && rn[rl - 2] == '_') rl -= 2; else rl = strlen(rn);
        }
        if (oint_kind(pt) && idx == 0 && m->pnames[0] && sp_streq(m->pnames[0], "__self")) {
          /* its receiver: a nil one is CRuby's NoMethodError naming the
             method, raised here where the oint is unwrapped */
          if (node_may_be_nil(c, provided)) {
            if (!self_rb) { rn = m->name ? m->name : "?"; rl = strlen(rn); }
            buf_printf(out, "%s(", oint_val(pt)); emit_oint_expr(c, provided, pt, out); buf_printf(out, ", \"%.*s\")", (int)rl, rn);
          }
          else emit_expr(c, provided, out);
        }

        /* (a boxed or numeric argument is emit_oint_expr's to convert) */
        else if (oint_kind(pt) && slot_is_oint(p) && at != TY_NIL && at != TY_POLY && !ty_is_numeric(at) &&
                 rbs_param_misfit(c, p, provided, at, pt))
          emit_rbs_param_misfit(c, provided, pt, oint_nil(pt), out);
        else if (oint_kind(pt) && slot_is_oint(p))
          emit_oint_expr(c, provided, pt, out);
        /* a Method's wrapper (`10.method(:+)`, `__bam_N`) takes what its
           caller passed, a block's parameter among it: a nil is CRuby's
           TypeError where the builtin reads it -- the coercion one for an
           operator's operand (`10 + nil`), the conversion one for another
           argument -- not a refusal of the program */
        else if (oint_kind(pt) && node_may_be_nil(c, provided) && bam_is_wrapper(c, m->idx) && idx >= 1) {
          int binop_wrap = idx == 1 && m->nparams == 2 && bam_wrapper_is_operator(c, m);
          emit_oint_unwrap_ck(c, provided, pt, binop_wrap ? g_ck_opnd : NULL, out);
        }
        else if (oint_kind(pt) && node_may_be_nil(c, provided)) {
          char pw[300];
          snprintf(pw, sizeof pw, "parameter %s of %s", m->pnames[idx] ? m->pnames[idx] : "?", m->name ? m->name : "?");
          refuse_nil_store(c, provided, pt, pw);
        }
        else if (at == TY_NIL && pt == TY_STRING) { buf_puts(out, "((void)("); emit_expr_for_effect(c, provided, out); buf_puts(out, "), NULL)"); }
        else if (at == TY_POLY && pt == TY_STRING) { buf_puts(out, "sp_poly_to_s_or_nil("); emit_expr(c, provided, out); buf_puts(out, ")"); }
        /* An unresolved call typed TY_UNKNOWN whose emitted value is the gate's
           sp_raise_nomethod(...) poly token, landing in a concretely-typed
           param slot (`raw(rec.created_at.strftime(...))` on a nilable
           receiver): coerce the token to the slot type, keeping the raise,
           instead of passing the sp_RbVal through raw. */
        else if (at == TY_UNKNOWN && !ty_is_untyped(pt)) {
          emit_unresolved_into(c, provided, repr_rendered(c, pt, p && repr_of_slot(c, p).handle), out);
        }
        else if (at == TY_POLY && pt == TY_FLOAT) { buf_puts(out, slot_is_oint(p) ? "sp_unbox_ofloat(" : "sp_poly_opnd_f("); emit_expr(c, provided, out); buf_puts(out, ")"); }
        else if (at == TY_POLY && pt == TY_SYMBOL) { buf_puts(out, "(sp_sym)sp_poly_to_i("); emit_expr(c, provided, out); buf_puts(out, ")"); }
        /* the Range value types are boxed behind a pointer: dereference rather
           than assigning the box to the struct slot (#3619) */
        else if (at == TY_POLY && (pt == TY_RANGE || pt == TY_FLOAT_RANGE || pt == TY_STR_RANGE)) {
          Buf rbx; memset(&rbx, 0, sizeof rbx);
          emit_expr(c, provided, &rbx);
          emit_unbox_text(c, pt, rbx.p ? rbx.p : "sp_box_nil()", out);
          free(rbx.p);
        }
        /* A poly argument narrowing into a declared int/float/String parameter keeps
           nil distinguishable: the plain conversions answer the type's zero, which
           in those slots is a real value. A LITERAL nil already takes the
           slot's nil just above; this is the case where nil-ness is only known
           at run time -- an element of a mixed array, a Hash miss, an untyped
           call (#3465). bool keeps the plain conversion: it has no nil. */
        else if (at == TY_POLY && pt == TY_INT) { buf_puts(out, slot_is_oint(p) ? "sp_unbox_oint(" : "sp_poly_opnd_i("); emit_expr(c, provided, out); buf_puts(out, ")"); }
        else if (at == TY_POLY && pt == TY_BOOL) { buf_puts(out, "sp_poly_to_i("); emit_expr(c, provided, out); buf_puts(out, ")"); }
        /* poly arg into an object or other pointer-backed param (array, proc,
           ...): unbox the pointer via emit_unbox_text (a nil box has v.p ==
           NULL, the pointer-nil representation). The callee's RBS asserts the
           type, mirroring the seed-trusting coercion on the return side. (Typed-
           value hashes are handled by the ty_is_hash block above; by-value types
           have no .v.p form and fall through to a plain emit.) */
        else if (at == TY_POLY && (ty_is_object(pt) || (ptn && ptn[0] && ptn[strlen(ptn) - 1] == '*'))) {
          Buf ub; memset(&ub, 0, sizeof ub);
          emit_expr(c, provided, &ub);
          /* a seeded parameter is asserted where the dynamic value becomes a
             static type -- the same place an ivar seed is (#3412) */
          emit_boxed_param_arg(c, p, pr, m->pnames[idx], ub.p ? ub.p : "sp_box_nil()", out);
          free(ub.p);
        }
        /* A string param whose argument is context-typed TY_STRING but whose
           value is really the unresolved-call gate's sp_raise_nomethod(...)
           token (`html_escape(obj.details)` on an unknown receiver): emit_str_expr
           passes a real string through and coerces the token to the slot. */
        else if (pt == TY_STRING) emit_str_expr(c, provided, out);
        /* a parameter that holds its nil beside the value takes the
           argument's oint form */
        else if (oint_kind(pt) && m && idx >= 0 && idx < m->nparams && m->pnames[idx] &&
                 slot_is_oint(scope_local(m, m->pnames[idx])))
          emit_oint_expr(c, provided, pt, out);
        else if (rbs_param_misfit(c, p, provided, at, pt))
          emit_rbs_param_misfit(c, provided, pt, raise_tail_value_c(c, pt), out);
        else {
          emit_obj_upcast_prefix(c, pt, at, out);
          emit_coerce(c, provided, pt, CO_HOLD, "a method argument", out);
        }
      }
    }
    return;
  }
  int dv = m->pdefault[idx];
  NodeKind dk = nt_kind(c->nt, dv);
  /* (in the callee's context: dflt_self_enter) */
  DefaultSelf sv_sb_dv = default_self_bind(g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id);
  Buf dv_self9 = {0};
  dflt_self_enter(c, m, dv, &dv_self9);
  if (dv < 0) {
    /* A missing required arg pads the slot with a zero-ish compat value so
       codegen completes (a compile-time warning already flagged the call).
       A poly-widened slot must mirror the scalar `0` an int slot emits, not
       sp_box_nil() -- otherwise the padded value renders as blank. */
    if (pt == TY_POLY) buf_puts(out, "sp_box_int(0)");
    else if (oint_kind(pt) && p && slot_is_oint(p)) buf_printf(out, "%s(0)", oint_of(pt));
    else buf_puts(out, pt == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, pt));
  }
else if (dk == NK_NilNode) {
    /* nil default: the slot's own nil beside the value, or a plain slot's
       operand TypeError */
    if (oint_kind(pt) && slot_is_oint(p)) buf_puts(out, oint_nil(pt));
    else if (oint_kind(pt)) buf_printf(out, "%s(%s)", oint_arg(pt), oint_nil(pt));
    else if (pt == TY_STRING) buf_puts(out, "NULL");
    else buf_puts(out, pt == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, pt));
  }
  /* A default that cannot complete (`x: (raise "...")`) runs for its effect
     and never reaches the slot; the comma gives the slot's C type a value */
  else if (pt != TY_POLY && repr_as_ty(c, dv) == TY_VOID) {
    buf_puts(out, "(");
    emit_expr(c, dv, out);
    /* an oint slot's dead value is its nil */
    if (oint_kind(pt) && p && slot_is_oint(p)) buf_printf(out, ", %s)", oint_nil(pt));
    else buf_printf(out, ", %s)", pt == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, pt));
  }
  else if (pt == TY_POLY) emit_boxed(c, dv, out);
  /* A default expression typed poly landing in a concrete parameter slot: it
     was typed in a scope whose class differs from the emitted receiver (a
     module method transplanted into an including class), so its ivar-typed
     arithmetic comes out boxed. Coerce it exactly as a supplied poly argument
     would, rather than assigning the sp_RbVal to the slot's C type. */
  else if (repr_of(c, dv).kind == RK_BOXED) {
    Buf db; memset(&db, 0, sizeof db);
    /* emit_boxed, not emit_expr: a bare `@x` default typed poly in the
       module's scope is emitted by emit_expr as the raw concrete field, so
       wrapping it in the poly converters was invalid C (sp_int to an sp_RbVal
       parameter). emit_boxed boxes that same field first. A genuine poly
       expression passes through unchanged. */
    emit_boxed(c, dv, &db);
    const char *dx = db.p ? db.p : "sp_box_nil()";
    switch (pt) {
    case TY_INT: buf_printf(out, "%s(%s)", slot_is_oint(p) ? "sp_unbox_oint" : "sp_poly_opnd_i", dx); break;
    case TY_FLOAT: buf_printf(out, "%s(%s)", slot_is_oint(p) ? "sp_unbox_ofloat" : "sp_poly_opnd_f", dx); break;
    case TY_STRING: buf_printf(out, "sp_poly_to_s_or_nil(%s)", dx); break;
    case TY_SYMBOL: buf_printf(out, "(sp_sym)sp_poly_to_i(%s)", dx); break;
    case TY_BOOL: buf_printf(out, "sp_poly_to_i(%s)", dx); break;
    case TY_BIGINT: buf_printf(out, "sp_poly_as_bigint_or_nil(%s)", dx); break;
    default: emit_unbox_text(c, pt, dx, out); break;
    }
    free(db.p);
  }
  /* Same boundary promotion the supplied-argument path does: an int DEFAULT
     (`def f(x = 7)`) reaching a bigint parameter is an sp_int in a
     sp_Bigint* slot without it. */
  else if (pt == TY_BIGINT && !repr_of(c, dv).big &&
           ty_is_numeric(repr_as_ty(c, dv))) {
    emit_bigint_operand(c, dv, out);
  }
  /* a number slot that holds its nil beside the value takes the default's
     oint form (a plain default is wrapped as never nil) */
  else if (oint_kind(pt) && slot_is_oint(p)) emit_oint_expr(c, dv, pt, out);
  else if (ty_is_hash(pt) && cplan_plain_hash_new(c, dv, 0) &&
           emit_empty_container_for_slot(c, dv, pt, out)) { /* build at the parameter layout */ }
  else if (pt != TY_UNKNOWN && emit_guarded_builtin_new(c, dv, pt, out)) { }
  /* an empty `[]` / `{}` default is built at the parameter's kind, as the
     same literal passed is (#3359, above): a table parameter's took the
     IntArray its own inference gives the literal */
  else if ((ty_is_array(pt) || ty_is_ptr_array(pt) || ty_is_hash(pt)) && emit_empty_literal_as(c, dv, pt, out)) {}
  else emit_coerce(c, dv, pt, CO_HOLD, "a parameter default", out);
  default_self_leave(sv_sb_dv);
  free(dv_self9.p);
}

/* Emit a comma-separated argument list filling defaults for omitted
   optional params. `lead` is prepended before the first arg. */
/* Find the value node for keyword param named `kname` in a KeywordHashNode
   `kwh`: the last one when the key is written twice, as CRuby binds it. */
int kwh_lookup(const NodeTable *nt, int kwh, const char *kname) {
  if (kwh < 0 || !kname) return -1;
  int en = 0, v = -1;
  const int *elems = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    int key = nt_ref(nt, elems[e], "key");
    if (key < 0) continue;
    NodeKind kk = nt_kind(nt, key);
    const char *kn = (kk == NK_SymbolNode) ? nt_str(nt, key, "value") : NULL;
    if (kn && sp_streq(kn, kname)) v = nt_ref(nt, elems[e], "value");
  }
  return v;
}

/* Does MatchData#named_captures(kwh) ask for String keys? Only when the
   last symbolize_names: written is a literal false or nil (CRuby tests the
   value with RTEST) and no `**` splat follows it in the hash, since a later
   value binds the key again and wins: `(**opts, symbolize_names: false)`
   is String keys, `(symbolize_names: false, **opts)` is read as Symbol keys
   because opts may say true. A non-literal value is read as true, as it was
   before the literal false arm (#3640): the key type is fixed at compile
   time, so the analyzer (infer) and the codegen must agree, and both ask
   here. */
int kwh_named_captures_string_keys(const NodeTable *nt, int kwh) {
  if (kwh < 0) return 0;
  int en = 0, last = -1, splat_after = 0;
  const int *elems = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, elems[e]) == NK_AssocSplatNode) { if (last >= 0) splat_after = 1; continue; }
    int key = nt_ref(nt, elems[e], "key");
    if (key < 0 || nt_kind(nt, key) != NK_SymbolNode) continue;
    const char *kn = nt_str(nt, key, "value");
    if (kn && sp_streq(kn, "symbolize_names")) { last = nt_ref(nt, elems[e], "value"); splat_after = 0; }
  }
  if (last < 0 || splat_after) return 0;
  NodeKind kvk = nt_kind(nt, last);
  return kvk == NK_FalseNode || kvk == NK_NilNode;
}

/* Emit a PolyArray expression that collects call args[from..pos_argc-1].
   SplatNode arguments are expanded element-by-element into the array. */
/* An anonymous `*` at a forwarding call site (`f(a, *)`) is a SplatNode with no
   expression; it forwards the enclosing method's anonymous rest local. Returns
   that local's poly-array C expression into `buf` and 1, or 0 if `splat` is not
   an anonymous forward. */
int emit_anon_rest_ref(Compiler *c, int splat, Buf *buf) {
  if (nt_ref(c->nt, splat, "expression") >= 0) return 0;
  Scope *sc = comp_scope_of(c, splat);
  if (!sc || sc->rest_idx < 0 || sc->rest_idx >= sc->nparams) return 0;
  buf_printf(buf, "lv_%s", rename_local(sc->pnames[sc->rest_idx]));
  return 1;
}

/* An anonymous `**` at a forwarding call site (`f(**)`) is an AssocSplatNode with
   no value; it forwards the enclosing method's anonymous kwrest local. Returns
   that local's name, or NULL if `node` is not inside a scope with an anon kwrest. */
static const char *anon_kwrest_name(Compiler *c, int node) {
  Scope *sc = comp_scope_of(c, node);
  if (!sc || sc->kwrest_idx < 0 || sc->kwrest_idx >= sc->nparams || !sc->pnames) return NULL;
  const char *nm = sc->pnames[sc->kwrest_idx];
  return (nm && sp_streq(nm, "__anon_kwrest")) ? nm : NULL;
}

/* The hash type of the anonymous kwrest such a `**` forwards: Symbol-keyed,
   or of any key where a call brings the enclosing method one (kwrest_any_key). */
static TyKind anon_kwrest_type(Compiler *c, int node) {
  return kwrest_any_key(c, comp_scope_of(c, node)) ? TY_POLY_POLY_HASH : TY_SYM_POLY_HASH;
}

static int kwh_consumed_by_kwparam(Compiler *c, Scope *m, int kwh);

/* Set while inference asks for a layout (arg_layout_untyped): it types the
   parameters from it, so their types are not settled and are not asked. */
static int layout_untyped;

/* The parameter index a collapsed keyword hash fills, or -1 when none does.
   Ruby passes a braceless `f(k: 1)` as one more positional argument when the
   callee declares no keyword parameter that takes a key -- `def f(opts)` and
   `def f(opts = {})` alike -- so it lands where that argument binds: a
   required parameter after the optionals before any optional (#4877). The slot has to be able to hold
   a hash, so a concretely-typed one (an int param bound elsewhere) declines
   and the rest takes it instead. Inference, which gives the slot its type,
   asks without it (arg_layout_untyped).

   The poly dispatch asked none of this: its arms matched keywords by name
   only, so an optional positional silently kept its default and a required one
   made the arm look like an arity mismatch, dropping it from the switch
   entirely (#4030). */
int kwh_positional_slot(Compiler *c, Scope *m, int kwh, int pos_argc) {
  if (kwh < 0 || !m || m->kwrest_idx >= 0) return -1;
  if (kwh_consumed_by_kwparam(c, m, kwh)) return -1;
  int slot = kwh_arg_param(c, m, pos_argc);
  if (slot < 0 || slot == m->rest_idx) return -1;
  const char *pn = m->pnames ? m->pnames[slot] : NULL;
  if (!pn || callee_param_is_declared_kwarg(c, m, pn)) return -1;
  LocalVar *p = scope_local(m, pn);
  TyKind pt = p ? p->type : TY_UNKNOWN;
  if (!layout_untyped && !ty_is_hash(pt) && pt != TY_POLY) return -1;
  return slot;
}

/* The parameter a keyword hash binds as one more positional argument after
   `pos_argc` others, or -1. It is the last of pos_argc + 1 arguments, bound the
   way arg_slot_for_param binds any argument: the required parameters are
   funded first, so with a leading optional `def h(a = {}, c); h(k: 9)` binds
   `c` and leaves `a` at its default. Answering parameter pos_argc gave `a` the
   hash and `c` nothing. Blind to parameter types: kwh_positional_slot adds
   whether the parameter can hold the hash, and inference asks here to type it.
   Past a *rest the last argument is the last post's however many came before
   it: `def f(*r, z); f(1, k: 9)` binds z the hash and r `[1]`, where asking
   arg_slot_for_param -- which leaves the posts to its callers -- gave the hash
   to the rest and z the 1. */
int kwh_arg_param(Compiler *c, Scope *m, int pos_argc) {
  if (m && m->rest_idx >= 0 && m->npost_rest > 0 && pos_argc >= 0)
    return m->rest_idx + m->npost_rest;
  if (!m || pos_argc < 0 || pos_argc >= m->nparams) return -1;
  for (int i = 0; i < m->nparams; i++)
    if (arg_slot_for_param(c, m, i, pos_argc + 1) == pos_argc) return i;
  return -1;
}

/* Ruby packs a keyword hash no parameter consumed into the *rest as one
   positional hash. Returns the hash node to append, or -1: -1 when there is no
   keyword hash, when a **kwrest will take it, or when some declared keyword
   parameter binds one of its keys.

   One function because the rule had to be written three times before it was
   right in all of them -- #3503 was it missing from the dispatch path after
   the direct one had it, and #3528 was it missing from the poly-dispatch arm
   after both. A call path that packs a rest asks here rather than
   reimplementing the test. */
int rest_kwh_tail(Compiler *c, Scope *m, int kwh, int pos_argc) {
  /* A callee taking keywords takes the hash as keywords whatever its keys,
     a `**h` (named or anonymous) included, which has none to find by name;
     a `**nil` one binds it nowhere. */
  if (kwh < 0 || !m || kwh_consumed_by_kwparam(c, m, kwh)) return -1;
  /* a `...` forwarder binds a key by name to the parameter synthesized for it */
  for (int i = 0; i < m->nparams; i++)
    if (m->pnames[i] && callee_has_kwarg(c, m, m->pnames[i]) &&
        kwh_lookup(c->nt, kwh, m->pnames[i]) >= 0) return -1;
  /* Ruby funds POSITIONAL parameters before the rest, so a hash that collapses
     into an unfilled positional slot never reaches the rest as well. Both took
     it: `def f(condition = nil, *args); f(k: 1)` gave args `[{k: 1}]` where
     Ruby leaves it empty (found while fixing #4030). */
  if (kwh_positional_slot(c, m, kwh, pos_argc) >= 0) return -1;
  return kwh;
}

/* Is a parameter's name the compiler's own, `__...`? The program's
   anonymous `*` and `**` are named `__anon_...` (collect_def_params), and
   they are its parameters, judged as the named ones are. */
static int param_synthesized(const char *name) {
  return name[0] == '_' && name[1] == '_' && strncmp(name, "__anon_", 7) != 0;
}
/* Is node id one the parser made, or a copy of one? */
static int node_from_source(Compiler *c, int id) {
  for (int hop = 0; id >= c->parsed_nodes && hop < 64; hop++) id = nt_clone_source(c->nt, id);
  return id >= 0 && id < c->parsed_nodes;
}
int scope_param_synthesized(Compiler *c, const Scope *m, int i) {
  static const char *const lists[] = { "requireds", "optionals", "posts", "keywords" };
  if (!param_synthesized(m->pnames[i])) return 0;
  int pn = scope_params_node(c, (int)(m - c->scopes));
  for (int l = 0; pn >= 0 && l < 4; l++) {
    int n = 0;
    const int *ps = nt_arr(c->nt, pn, lists[l], &n);
    for (int k = 0; k < n; k++) {
      const char *nm = nt_str(c->nt, ps[k], "name");
      if (nm && sp_streq(nm, m->pnames[i])) return !node_from_source(c, ps[k]);
    }
  }
  for (int l = 0; pn >= 0 && l < 2; l++) {
    int r = nt_ref(c->nt, pn, l ? "keyword_rest" : "rest");
    const char *nm = r >= 0 ? nt_str(c->nt, r, "name") : NULL;
    if (nm && sp_streq(nm, m->pnames[i])) return !node_from_source(c, r);
  }
  return 1;
}

/* Is m's parameter list the compiler's plumbing, a parameter other than the rest and the `**` unnamed or named
   `__...`? Not the builtin's parameters the method behind a guard's copies takes (Scope.super_behind), which are its
   callers' arguments (arity_unjudged). */
static int arity_recv_slot(Compiler *c, const Scope *m);
static int params_synthesized(Compiler *c, const Scope *m) {
  /* (a def a run-time condition chooses is called through its dispatcher, whose `__cond0, ...` are the callers'
     positionals, passed on to whichever def the condition picked: disp_def_build) */
  if (m->def_node >= 0 && nt_int(c->nt, m->def_node, "cond_dispatch", 0)) return 0;
  /* (an Enumerable copy's receiver slot is the call's receiver, judged as a
     required positional: arity_recv_slot) */
  int rs = arity_recv_slot(c, m);
  for (int i = rs; i < m->nparams && !m->super_behind; i++)
    if (i != m->rest_idx && i != m->kwrest_idx &&
        (!m->pnames[i] || scope_param_synthesized(c, m, i))) return 1;
  return 0;
}
/* The arguments a *rest and its posts are laid out over: the positionals,
   and the keyword hash too when it binds as the last post, which in argv it
   follows at argv[pos_argc]. The rest stops npost_rest short of this and
   each post counts back from it. */
int rest_bind_argc(Compiler *c, Scope *m, int kwh, int pos_argc) {
  int slot = kwh_positional_slot(c, m, kwh, pos_argc);
  return pos_argc + (m && m->rest_idx >= 0 && slot > m->rest_idx);
}

/* A keyword hash of `**` spreads alone that binds positionally is one
   argument when the run time finds it non-empty and none when it is empty:
   `f(1, **h)` is `f(1)` for an empty h, so `def f(a, b = nil)` keeps b's
   default, `def g(a, b)` is short an argument and `def p(*r, z)` gives z
   the 1. Its parameters bind by a count only the run time knows, from all
   the arguments gathered (emit_splat_gather), for a parameter list with
   none synthesized. `def hh(a = 5, c)` and `def pd(a, b = a)` bind from it
   too: `hh(1, **h)` is `[5, 1]` and `pd(1, **h)` `[1, 1]` for an empty h,
   where they kept the old binding and took the `{}`. So does one no
   parameter is left for, which the gather's count refuses when it holds a
   key (`g(1, 2, **h)` on `def g(a, b)`), and one after a splat, whose count
   is the run time's too (`f(*[], 1, **h)` on `def f(a = nil, b)` binds b
   the hash). The rest alone takes such a hash at its tail (rest_kwh_tail),
   which tests the length itself, unless a splat spreads ahead of it. */
int kwh_gathers(Compiler *c, Scope *m, int kwh, const int *argv, int pos_argc) {
  if (!m || !kwh_only_spreads(c->nt, kwh) || m->cs_synth) return 0;
  if (kwh_positional_slot(c, m, kwh, pos_argc) < 0) {
    int spl = nt_argv_has_splat(c->nt, argv, pos_argc);
    if (kwh_consumed_by_kwparam(c, m, kwh) ||
        !(spl || (m->rest_idx < 0 && kwh_arg_param(c, m, pos_argc) < 0))) return 0;
  }
  if (params_synthesized(c, m)) return 0;
  return 1;
}

/* Positional arity excludes declared keyword parameters, which are stored in
   the same pnames[] array as positional parameters. This matters when an
   anonymous `*` from a forwarding wrapper is expanded into a fixed callee:
   `def f(x, k:)` has one positional slot, not two. */
void positional_arity(Compiler *c, Scope *m, int *required, int *total) {
  int pn = m ? nt_ref(c->nt, m->def_node, "parameters") : -1;
  if (pn >= 0) {
    int rn = 0, on = 0, postn = 0;
    nt_arr(c->nt, pn, "requireds", &rn);
    nt_arr(c->nt, pn, "optionals", &on);
    nt_arr(c->nt, pn, "posts", &postn);
    *required = rn + postn;
    *total = rn + on + postn;
    return;
  }
  *required = m ? m->nrequired : 0;
  *total = m ? m->nparams : 0;
}

/* Did a declared keyword parameter take one of this hash's keys? If so the
   hash was keywords, not a positional argument, and handing it to a poly or
   hash-typed positional binds it a second time (#3525). One function because
   the options-hash collapse is written in two call paths. */
static int kwh_consumed_by_kwparam(Compiler *c, Scope *m, int kwh) {
  if (kwh < 0 || !m) return 0;
  /* What the hash is, is the plan's (kw_plan): keywords for a callee that
     takes any -- a `**kwrest` takes every one, so `def f(a = nil, **kw);
     f(k: 1)` bound the hash to `a` as well (#3808), and a declared keyword
     takes a `**h` with no key to match by name, which bound `f(1, **h)`
     against `def f(a, b = 5, k: 1)` to b as well -- and nothing a `**nil`
     callee binds: holding a key the call is refused. */
  KwPlan P;
  kw_plan(c, m, kwh, &P);
  return P.role == KWH_KEYWORDS || P.role == KWH_REFUSED;
}

/* Pack argv[from..pos_argc) into a rest Array, with `kwh` (an unconsumed
   keyword hash that degrades to one positional hash argument) as the
   trailing element; a negative `kwh` appends none. Returns 1 when the
   array is held by a temp rooted in the enclosing frame (the general case),
   0 when the rendering hands back an allocation nothing roots. */
int emit_rest_pack_kwh(Compiler *c, int from, int pos_argc, const int *argv, int kwh, Buf *b) {
  const NodeTable *nt = c->nt;
  /* Optimize: single pure-splat → direct conversion */
  if (kwh < 0 && pos_argc == from + 1) {
    if (argv && nt_kind(nt, argv[from]) == NK_SplatNode) {
      int inner = nt_ref(nt, argv[from], "expression");
      Repr ar = repr_of(c, inner);
      if (ar.elem == TY_INT) {
        buf_puts(b, "sp_IntArray_to_poly("); emit_expr(c, inner, b); buf_puts(b, ")");
        return 0;
      }
      if (ar.elem == TY_STRING) {
        buf_puts(b, "sp_StrArray_to_poly_fmt("); emit_expr(c, inner, b); buf_puts(b, ")");
        return 0;
      }
      if (ar.elem == TY_FLOAT) {
        buf_puts(b, typed_array_src_held(c, inner) ? "sp_typed_to_poly(" : "sp_typed_to_poly_unheld(");
        emit_expr(c, inner, b); buf_puts(b, ", SP_BUILTIN_FLT_ARRAY)");
        return 0;
      }
      if (ar.elem == TY_POLY) {
        buf_puts(b, "sp_PolyArray_splat("); emit_expr(c, inner, b); buf_puts(b, ")");
        return 0;
      }
    }
  }
  /* Empty rest */
  if (kwh < 0 && (!argv || pos_argc <= from)) {
    buf_puts(b, "sp_PolyArray_new()");
    return 0;
  }
  /* General case: build PolyArray as statement expression. The temp is
     DECLARED and rooted in the enclosing frame rather than inside the
     expression: a cleanup root inside a statement expression pops when that
     expression ends, which is before the call it is an argument to runs, and
     the callee allocates (sp_X_new's SP_POOL_NEW) before it stores the array
     anywhere the collector can see. Only the declaration moves, so the pushes
     still run in their original place in the enclosing expression. */
  int t = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_PolyArray *_t%d = NULL;\n", t);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", t);
  buf_printf(b, "({ _t%d = sp_PolyArray_new();", t);
  for (int i = from; i < pos_argc; i++) {
    if (nt_kind(nt, argv[i]) == NK_SplatNode) {
      int inner = nt_ref(nt, argv[i], "expression");
      Buf arr; memset(&arr, 0, sizeof arr);
      Repr ar = repr_of(c, inner);
      TyKind at = ar.as_ty;
      /* render the operand only for the arms that read this rendering: a
         render writes the operand's setup into the statement prelude, so a
         discarded one still ran there, and a side-effecting operand ran
         twice */
      int reads_arr = ar.elem == TY_INT || ar.elem == TY_STRING ||
                      ar.elem == TY_FLOAT || ar.elem == TY_POLY;
      if (inner >= 0 && reads_arr) emit_expr(c, inner, &arr);
      else if (inner < 0 && emit_anon_rest_ref(c, argv[i], &arr)) { at = TY_POLY_ARRAY; ar.elem = TY_POLY; }  /* anonymous `*` */
      const char *ap = arr.p ? arr.p : "NULL";
      if (ar.elem == TY_INT)
        buf_printf(b, " { sp_IntArray *_sa = %s; for (sp_int _si = 0; _sa && _si < _sa->len; _si++) sp_PolyArray_push(_t%d, sp_IntArray_box_elem(_sa, _si)); }",
                   ap, t);
      else if (ar.elem == TY_STRING)
        buf_printf(b, " { sp_StrArray *_sa = %s; for (sp_int _si = 0; _sa && _si < _sa->len; _si++) sp_PolyArray_push(_t%d, %s); }", ap, t, ONE_SA_BOX);
      else if (ar.elem == TY_FLOAT)
        buf_printf(b, " { sp_FloatArray *_sa = %s; for (sp_int _si = 0; _sa && _si < _sa->len; _si++) sp_PolyArray_push(_t%d, sp_FloatArray_box_elem(_sa, _si)); }",
                   ap, t);
      else if (ar.elem == TY_POLY)
        buf_printf(b, " { sp_PolyArray *_sa = %s; for (sp_int _si = 0; _sa && _si < _sa->len; _si++) sp_PolyArray_push(_t%d, _sa->data[_si]); }", ap, t);
      /* a boxed operand is an array only at run time: the splat's lowering
         normalizes it, and its elements are the rest's, where the operand
         once went in whole as one element */
      else if (inner >= 0 && (ar.kind == RK_BOXED || at == TY_UNKNOWN)) {
        Buf el; memset(&el, 0, sizeof el);
        emit_expr(c, argv[i], &el);
        buf_printf(b, " { sp_PolyArray *_sa = %s; SP_GC_ROOT(_sa); for (sp_int _si = 0; _sa && _si < _sa->len; _si++) sp_PolyArray_push(_t%d, _sa->data[_si]); }", el.p ? el.p : "NULL", t);
        free(el.p);
      }
      else if (at == TY_NIL && inner >= 0) {
        /* `*nil` spreads to nothing: CRuby's `r(*nil)` passes no argument,
           where it went in as one nil. The operand still runs. */
        Buf el; memset(&el, 0, sizeof el);
        emit_expr(c, inner, &el);
        buf_printf(b, " (void)(%s);", el.p ? el.p : "0");
        free(el.p);
      }
      else { /* scalar splat: single element */
        Buf el; memset(&el, 0, sizeof el);
        emit_boxed(c, inner, &el);
        /* ... or none, when the scalar is nil: a String's NULL, or the nil
           an Integer or Float slot holds beside its value. `*x` of such a
           nil went in as one nil element, where CRuby's `*nil` is empty
           (`r(*x)` gave [nil]) */
        int may_nil = at == TY_STRING ||
                      ((ty_is_int_or_float(at)) && repr_has_opt(c, inner));
        if (may_nil)
          buf_printf(b, " { sp_RbVal _sv = %s; if (!sp_poly_nil_p(_sv)) sp_PolyArray_push(_t%d, _sv); }",
                     el.p ? el.p : "sp_box_nil()", t);
        else buf_printf(b, " sp_PolyArray_push(_t%d, %s);", t, el.p ? el.p : "sp_box_nil()");
        free(el.p);
      }
      free(arr.p);
    }
else {
      Buf el; memset(&el, 0, sizeof el);
      emit_boxed(c, argv[i], &el);
      buf_printf(b, " sp_PolyArray_push(_t%d, %s);", t, el.p ? el.p : "sp_box_nil()");
      free(el.p);
    }
  }
  Buf kel; memset(&kel, 0, sizeof kel);
  if (kwh >= 0 && !kwh_only_spreads(nt, kwh)) {
    /* the degraded keyword hash: a literal kw list boxes as a hash */
    emit_boxed(c, kwh, &kel);
    buf_printf(b, " sp_PolyArray_push(_t%d, %s);", t, kel.p ? kel.p : "sp_box_nil()");
  }
  else if (kwh >= 0 && emit_kwh_spread_arg(c, kwh, &kel)) {
    /* `**` spreads alone: a new Hash of their keywords, as CRuby passes, and
       pushed only when it holds one. Its temp is declared and rooted in the
       enclosing frame, as the array's is: the push can grow the array, and the
       hash would be held by nothing but a C local while it collects. */
    int kt = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();\n", kt);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", kt);
    buf_printf(b, " _t%d = %s; if (sp_poly_length(_t%d) > 0) sp_PolyArray_push(_t%d, _t%d);",
               kt, kel.p ? kel.p : "sp_box_nil()", kt, t, kt);
  }
  free(kel.p);
  buf_printf(b, " _t%d; })", t);
  return 1;
}

/* A spliced yielding method's rest typed from its calls (spliced_rest_join):
   argv[from..pos_argc) packed into the typed array `at` the rest is, each
   argument as an Array literal's element is stored. The analysis typed it
   only for calls that lay plain arguments, no splat and no keyword hash. */
void emit_rest_pack_typed(Compiler *c, TyKind at, int from, int pos_argc, const int *argv, Buf *b) {
  const char *k = at == TY_INT_ARRAY ? "Int" : at == TY_FLOAT_ARRAY ? "Float" : "Str";
  int t = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_%sArray *_t%d = NULL;\n", k, t);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", t);
  buf_printf(b, "({ _t%d = sp_%sArray_new();", t, k);
  for (int i = from; argv && i < pos_argc; i++) {
    Buf el; memset(&el, 0, sizeof el);
    int held = 0;
    const char *esfx = nil_store_sfx(c, k, argv[i]);
    if (esfx[0] && at != TY_STR_ARRAY) emit_elem_store_value(c, k, argv[i], &el);
    else if (repr_of(c, argv[i]).untyped) emit_unresolved_coerced(c, argv[i], ty_array_elem(at), &el);
    else held = emit_typed_elem_coerce(c, argv[i], at, "a rest parameter's element", &el);
    buf_printf(b, " sp_%sArray_push%s(_t%d, ", k, esfx[0] ? esfx : typed_elem_store_sfx(at), t);
    if (esfx[0] || held) buf_puts(b, el.p ? el.p : "");
    else emit_typed_elem_hold(c, argv[i], at, el.p ? el.p : "", b);
    buf_puts(b, ");");
    free(el.p);
  }
  buf_printf(b, " _t%d; })", t);
}

/* Emit the element at index `elem_idx` from a typed array temp `tmp`. */
void emit_array_elem_at(TyKind at, int tmp, int elem_idx, Buf *b) {
  if (at == TY_INT_ARRAY)
    buf_printf(b, "(_t%d && %d < _t%d->len ? _t%d->data[_t%d->start+%d] : 0)", tmp, elem_idx, tmp, tmp, tmp, elem_idx);
  else if (at == TY_STR_ARRAY)
    buf_printf(b, "(_t%d && %d < _t%d->len ? _t%d->data[%d] : NULL)", tmp, elem_idx, tmp, tmp, elem_idx);
  else if (at == TY_FLOAT_ARRAY)
    buf_printf(b, "(_t%d && %d < _t%d->len ? _t%d->data[%d] : SP_FLT(0.0))", tmp, elem_idx, tmp, tmp, elem_idx);
  else
    buf_printf(b, "(_t%d && %d < _t%d->len ? _t%d->data[%d] : sp_box_nil())", tmp, elem_idx, tmp, tmp, elem_idx);
}

/* The same element of a typed array temp the caller knows to hold it (a
   splat of a local splat_local_sure_lit vouches for): no length test. */
void emit_array_elem_sure(TyKind at, int tmp, int elem_idx, Buf *b) {
  if (at == TY_INT_ARRAY) buf_printf(b, "_t%d->data[_t%d->start+%d]", tmp, tmp, elem_idx);
  else buf_printf(b, "_t%d->data[%d]", tmp, elem_idx);
}

/* Emit a PolyArray containing elements from array temp `tmp` starting at `from_idx`,
   then the remaining positional args from argv[argv_from..pos_argc-1]. */
void emit_rest_from_splat_and_argv(int tmp, TyKind at, int from_idx,
                                          Compiler *c, int argv_from, int pos_argc,
                                          const int *argv, Buf *b) {
  int t = ++g_tmp;
  buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", t, "");
  /* elements from the splatted array starting at from_idx */
  switch (at) {
  case TY_INT_ARRAY:
    buf_printf(b, " if (_t%d) for (sp_int _si = %d; _si < _t%d->len; _si++) sp_PolyArray_push(_t%d, sp_box_int(_t%d->data[_t%d->start+_si]));", tmp, from_idx, tmp, t, tmp, tmp); break;
  case TY_STR_ARRAY:
    buf_printf(b, " if (_t%d) for (sp_int _si = %d; _si < _t%d->len; _si++) sp_PolyArray_push(_t%d, %s_t%d->data[_si]));", tmp, from_idx, tmp, t, ONE_SA_BOXO, tmp); break;
  case TY_FLOAT_ARRAY:
    buf_printf(b, " if (_t%d) for (sp_int _si = %d; _si < _t%d->len; _si++) sp_PolyArray_push(_t%d, sp_box_float(_t%d->data[_si]));", tmp, from_idx, tmp, t, tmp); break;
  case TY_POLY_ARRAY:
    buf_printf(b, " if (_t%d) for (sp_int _si = %d; _si < _t%d->len; _si++) sp_PolyArray_push(_t%d, _t%d->data[_si]);", tmp, from_idx, tmp, t, tmp); break;
  default: break;
  }
  /* then suffix args after the splat */
  for (int j = argv_from; j < pos_argc; j++) {
    if (argv && nt_kind(c->nt, argv[j]) == NK_SplatNode) {
      int inner2 = nt_ref(c->nt, argv[j], "expression");
      Repr ar2 = repr_of(c, inner2);
      TyKind at2 = ar2.as_ty;
      /* rendered only for the arms that read it: a render writes the
         operand's setup into the prelude, where a discarded one still runs */
      Buf arr2; memset(&arr2, 0, sizeof arr2);
      if (ar2.elem == TY_INT || ar2.elem == TY_POLY) emit_expr(c, inner2, &arr2);
      const char *ap2 = arr2.p ? arr2.p : "NULL";
      if (ar2.elem == TY_INT)
        buf_printf(b, " { sp_IntArray *_sa = %s; for (sp_int _si = 0; _si < _sa->len; _si++) sp_PolyArray_push(_t%d, sp_box_int(_sa->data[_sa->start+_si])); }", ap2, t);
      else if (ar2.elem == TY_POLY)
        buf_printf(b, " { sp_PolyArray *_sa = %s; for (sp_int _si = 0; _si < _sa->len; _si++) sp_PolyArray_push(_t%d, _sa->data[_si]); }", ap2, t);
      /* a boxed operand is an array only at run time, and nil spreads to
         nothing: both go through the splat's own lowering */
      else if (inner2 >= 0 && (ar2.kind == RK_BOXED || at2 == TY_UNKNOWN || at2 == TY_NIL)) {
        Buf el2; memset(&el2, 0, sizeof el2); emit_expr(c, argv[j], &el2);
        buf_printf(b, " { sp_PolyArray *_sa = %s; SP_GC_ROOT(_sa); for (sp_int _si = 0; _si < _sa->len; _si++) sp_PolyArray_push(_t%d, _sa->data[_si]); }", el2.p ? el2.p : "NULL", t);
        free(el2.p);
      }
      else { Buf el2; memset(&el2, 0, sizeof el2); emit_boxed(c, inner2, &el2); buf_printf(b, " sp_PolyArray_push(_t%d, %s);", t, el2.p ? el2.p : "sp_box_nil()"); free(el2.p); }
      free(arr2.p);
    }
else {
      Buf el; memset(&el, 0, sizeof el); emit_boxed(c, argv[j], &el);
      buf_printf(b, " sp_PolyArray_push(_t%d, %s);", t, el.p ? el.p : "sp_box_nil()");
      free(el.p);
    }
  }
  buf_printf(b, " _t%d; })", t);
}

/* True when an argument of type `pt` built by node `provided` has to be hoisted
   into a rooted temp before the call runs. A scalar (int/float/...) holds no
   heap pointer and needs none. A bare read (local/ivar/const/self/nil/string
   literal) is already reachable from a root where it lives, so it needs none
   either -- and hoisting one into g_pre is WRONG when the call sits in a
   sequence-expression that assigns the read variable before the call: the g_pre
   line is flushed at the statement boundary, capturing the value ABOVE that
   in-sequence assignment (`a = {...}; foo(a)` as an operand passed a stale `a`).
   That matches the g_argov skip in emit_args_filled. A param default like `{}`
   (provided < 0) is a fresh allocation and does want the root -- #1445.
   A node an outer emitter bound to a rooted temp (view_held) is no exception
   here: that temp is rooted, but a parameter that converts it (a String Range
   boxed into a poly one) builds a new value from it, which nothing roots.
   emit_arg_rooted asks whether the argument renders as the temp itself.
   A String Range is no pointer, but it carries two String handles by value:
   one made in the list is held by
   nothing once its own expression ends, and a later argument that
   allocates (`T.new(a.to_s..b.to_s, :"k#{i}")`) collected its ends. */
/* Is argument v a read whose box copies a by-value struct (a Rational,
   Complex or Range) into a new cell, before a later argument whose boxing
   or build allocates, or of a constructor (ctor), whose `_new` allocates the
   object first? The variable holds the struct, and nothing holds the cell:
   arg_wants_root leaves a read unrooted. */
static int struct_box_beside_later(Compiler *c, int v, const int *later, int nlater, int ctor) {
  Repr r = repr_of(c, v);
  if (repr_box_form(c, r) != RF_STRUCT || !repr_box_allocates(c, r) || arg_wants_root(c, TY_POLY, v)) return 0;
  if (ctor) return 1;
  for (int j = 0; j < nlater; j++)
    if (repr_box_allocates(c, repr_of(c, later[j])) || subtree_may_allocate(c, later[j])) return 1;
  return 0;
}
int arg_wants_root(Compiler *c, TyKind pt, int provided) {
  if (pt != TY_POLY && pt != TY_STR_RANGE && !needs_root(pt)) return 0;
  if (provided < 0) return 1;
  NodeKind ak = nt_kind(c->nt, provided);
  return !((ak == NK_LocalVariableReadNode ||
                   ak == NK_InstanceVariableReadNode ||
                   ak == NK_ConstantReadNode ||
                   ak == NK_SelfNode || ak == NK_NilNode ||
                   ak == NK_StringNode));
}

/* Evaluate the already-rendered argument text `expr` into a g_pre temp of type
   `pt` and root it, leaving `_tN` in `out`. The root lives in the caller's frame
   and so covers the whole call, which the callee's own entry root cannot: a
   sibling argument evaluated after this one can collect before the call is even
   entered, and C leaves the order between them unspecified. `provided` is the
   argument's node (or < 0 for a synthesised default), used only for the upcast
   a narrower object type needs to reach the parameter's. */
void emit_rooted_operand_h(Compiler *c, TyKind pt, int pt_h, int provided, const char *expr, Buf *out) {
  int t = ++g_tmp;
  emit_indent(g_pre, g_indent);
  emit_repr_ctype(c, repr_rendered(c, pt, pt_h), g_pre);
  buf_printf(g_pre, " _t%d = ", t);
  if (provided >= 0) emit_obj_upcast_prefix(c, pt, repr_as_ty(c, provided), g_pre);
  buf_printf(g_pre, "%s;\n", expr);
  if (ty_gc_holds_refs(c, pt)) {
    emit_indent(g_pre, g_indent);
    emit_gc_root_tmp_refs_h(c, pt, pt_h, t, g_pre);
    buf_puts(g_pre, "\n");
  }
  buf_printf(out, "_t%d", t);
}
void emit_rooted_operand(Compiler *c, TyKind pt, int provided, const char *expr, Buf *out) {
  emit_rooted_operand_h(c, pt, 0, provided, expr, out);
}

/* True when a bare read `provided` (one arg_wants_root leaves unrooted) does
   NOT reach the container parameter of type `pt` as itself: a read of another
   kind -- a boxed value, a PolyArray into an Array[Float] parameter -- goes
   through a converting entry (sp_poly_as_float_array, sp_poly_as_ptr_array,
   ...) that builds a NEW container, rooted only inside the converter. The
   read's own root does not reach the copy, and a callee that allocates before
   it roots the parameter (sp_<C>_new) can collect it: the object then holds
   freed memory. A String read or literal converted to a shared handle also
   allocates: only a read that already supplies the handle needs no root. */
int arg_read_converts_h(Compiler *c, TyKind pt, int pt_h, int provided) {
  if (provided < 0 || pt == TY_POLY) return 0;
  if (pt_h) {
    return repr_as_ty(c, provided) != TY_NIL &&
           !strbuf_slot_has(c, provided);
  }
  if (!(ty_is_array(pt) || ty_is_obj_array(pt) || ty_is_hash(pt))) return 0;
  Repr sr = repr_of(c, provided);
  TyKind st = sr.as_ty;
  int same = ty_is_hash(pt) ? repr_hash_is(sr, ty_hash_key(pt), ty_hash_val(pt)) : sr.elem == ty_array_elem(pt);
  return !same && !ty_is_nil_void_or_unknown(st);
}
int arg_read_converts(Compiler *c, TyKind pt, int provided) {
  return arg_read_converts_h(c, pt, 0, provided);
}

/* True when a bare read `provided` (one arg_wants_root leaves unrooted) of a
   Rational, Complex or Range reaches a poly parameter of type `pt` as a box
   that copies it into a new cell (box_copies_struct): held by nothing until
   the callee roots it, and a sibling argument's box or build can collect it. */
int arg_read_boxes_cell(Compiler *c, TyKind pt, int provided) {
  return pt == TY_POLY && provided >= 0 && box_copies_struct(c, provided);
}

/* Root a converted bare read across the call without moving its evaluation:
   the temp is declared NULL and rooted in g_pre, and assigned where the
   argument stands, so the read sees the value at its own position (the stale
   capture arg_wants_root avoids for a hoisted read cannot happen). A prelude
   of nothing but these lines runs none of its operand's code
   (prelude_is_held_decls). */
void emit_rooted_conversion_h(Compiler *c, TyKind pt, int pt_h, const char *expr, Buf *out) {
  int t = ++g_tmp;
  emit_indent(g_pre, g_indent);
  /* (a box, `sp_RbVal _tN = sp_box_nil(); SP_GC_ROOT_RBVAL(_tN);`) */
  if (pt == TY_POLY) emit_root_rbval(g_pre, t, NULL, "\n");
  else {
    emit_repr_ctype(c, repr_rendered(c, pt, pt_h), g_pre);
    buf_printf(g_pre, " _t%d = NULL; SP_GC_ROOT(_t%d);\n", t, t);
  }
  buf_printf(out, "(_t%d = %s)", t, expr);
}
void emit_rooted_conversion(Compiler *c, TyKind pt, const char *expr, Buf *out) {
  emit_rooted_conversion_h(c, pt, 0, expr, out);
}

/* `_t<digits>` then `tail`, and nothing more. */
static int held_line_tmp(const char *q, size_t n, const char *tail) {
  size_t k = 2, tl = strlen(tail);
  if (n < 3 || q[0] != '_' || q[1] != 't' || !isdigit((unsigned char)q[2])) return 0;
  while (k < n && isdigit((unsigned char)q[k])) k++;
  return n - k == tl && !strncmp(q + k, tail, tl);
}

/* Is the prelude `p` nothing but temps declared NULL and rooted, the line
   emit_rooted_conversion writes (`<type> _tN = NULL; SP_GC_ROOT(_tN);`, or
   a box's `sp_RbVal _tN = sp_box_nil(); SP_GC_ROOT_RBVAL(_tN);`)?
   Read off the text, since an emitter that catches an operand's prelude in
   a buffer of its own passes the lines on as bytes
   (emit_operands_in_order). Such a prelude assigns no variable and calls
   nothing, so it may run ahead of anything. */
int prelude_is_held_decls(const char *p) {
  static const char mid_ptr[] = " = NULL; SP_GC_ROOT(", mid_box[] = " = sp_box_nil(); SP_GC_ROOT_RBVAL(";
  int lines = 0;
  while (p && *p) {
    const char *nl = strchr(p, '\n');
    size_t n = nl ? (size_t)(nl - p) : strlen(p);
    const char *q = p;
    p = nl ? nl + 1 : p + n;
    while (n && *q == ' ') { q++; n--; }
    if (!n) continue;
    const char *mid = mid_ptr, *eq = strstr(q, mid);
    if (!eq || eq >= q + n) { mid = mid_box; eq = strstr(q, mid); }
    if (!eq || eq >= q + n) return 0;
    /* `<type> _tN`: the type is names, spaces and stars */
    size_t e = (size_t)(eq - q), k = e;
    while (k && q[k - 1] != ' ') k--;
    if (k < 2 || !held_line_tmp(q + k, e - k, "")) return 0;
    for (size_t i = 0; i < k; i++)
      if (!(isalnum((unsigned char)q[i]) || q[i] == '_' || q[i] == ' ' || q[i] == '*')) return 0;
    /* `_tN);`, the same temp */
    const char *r = eq + strlen(mid);
    size_t rn = n - (size_t)(r - q);
    if (rn != e - k + 2 || strncmp(r, q + k, e - k) || strncmp(r + rn - 2, ");", 2)) return 0;
    lines++;
  }
  return lines > 0;
}

/* Like emit_arg_or_default, but hoists a pointer-backed / poly argument into a
   g_pre temp and roots it before the call. A fresh allocation passed straight
   into a callee that allocates before it roots the parameter -- the canonical
   case being the `{}` for `def initialize(attrs = {})` into sp_<C>_new, which
   SP_POOL_NEWs (can GC) before sp_<C>_initialize roots lv_attrs (#1445) -- would
   otherwise be collected mid-call (use-after-free / SIGSEGV@0x0). This is the
   #1052-deferred "fresh temp passed straight into a call" shape. emit_args_filled
   (the .new / super arg path) emitted args inline; normal method calls already
   hoist+root via emit_dispatch. Rooting in the caller's frame keeps the value
   alive across the whole call. A scalar (int/float/...) arg needs no root and is
   emitted inline.

   `held` is the temp the call's hoist (emit_args_filled_argv) already
   evaluated the argument into and rooted, or 0. An argument that renders as
   that temp unconverted is passed as it is: copying it into a second rooted
   temp only rooted the same pointer twice, a frame slot and a store on every
   call (`Node.new(make_tree(d), make_tree(d))` held each subtree in two). */
static void emit_arg_rooted(Compiler *c, Scope *m, int idx, int provided, int held, Buf *out) {
  LocalVar *p = scope_local(m, m->pnames[idx]);
  Repr pr = p ? repr_of_slot(c, p) : (Repr){ .as_ty = TY_UNKNOWN };
  TyKind pt = pr.as_ty; int pt_h = pr.handle;
  /* a default is judged by its own node, as a passed argument is: a nil or a
     plain read builds nothing and is held where it lives, and a String read
     or literal a handle parameter takes is converted into a rooted temp
     (arg_read_converts). One with no node (the `**kw` that nothing fills) is
     a fresh allocation. Held where it lives, a read default is spelled in the
     call, so a call that fills another default after it which runs code
     binds them in order instead (call_defaults_ordered). */
  int dn = provided < 0 && m->pdefault ? m->pdefault[idx] : provided;
  if (!arg_wants_root(c, pt, dn)) {
    /* (a read of a Rational, Complex or Range a poly parameter takes is
       boxed into a new cell, which nothing holds while a sibling's box
       allocates: rooted where it is built, as a conversion is) */
    int boxes = arg_read_boxes_cell(c, pt, dn);
    if (!boxes && !arg_read_converts_h(c, pt, pt_h, dn)) { emit_arg_or_default(c, m, idx, provided, out); return; }
    Buf cb; memset(&cb, 0, sizeof cb);
    emit_arg_or_default(c, m, idx, provided, &cb);
    emit_rooted_conversion_h(c, pt, pt_h, cb.p ? cb.p : "NULL", out);
    free(cb.p);
    return;
  }
  Buf ab; memset(&ab, 0, sizeof ab);
  emit_arg_or_default(c, m, idx, provided, &ab);
  /* A String default that is the receiver an arm holds (`b = self`) is that
     temp itself, rooted already: no alias of it is needed. */
  if (provided < 0 && (ty_is_string(pt)) && g_arm_dflt.self && g_arm_dflt.scope == m &&
      g_arm_dflt.depth == g_cg.fn.expr_depth && ab.p && sp_streq(ab.p, g_arm_dflt.self)) {
    buf_puts(out, ab.p);
    free(ab.p);
    return;
  }
  /* the temp the argument was bound to and rooted in, by this call's hoist
     (held) or by an outer emitter (view_held_text): passed on when the
     argument renders as it, rooted anew when the parameter converts it */
  char ht[ARGOV_TEXT_LEN] = "";
  if (held > 0) snprintf(ht, sizeof ht, "_t%d", held);
  else if (provided >= 0 && view_held_text(provided)) snprintf(ht, sizeof ht, "%s", view_held_text(provided));
  /* a held binding that is a handle, passed to a handle parameter, is that
     handle as it is */
  if (ht[0] && provided >= 0 && ab.p && pt_h && view_held_handle(provided))
    buf_puts(out, ab.p);
  else if (ht[0] && provided >= 0 && ab.p && sp_streq(ab.p, ht)) {
    emit_obj_upcast_prefix(c, pt, repr_as_ty(c, provided), out);
    buf_puts(out, ht);
  }
  /* a poly parameter boxing the held value holds nothing new when the box
     only tags it: the held temp is the root */
  else if (ht[0] && provided >= 0 && pt == TY_POLY && ab.p && !repr_box_allocates(c, repr_of(c, provided)))
    buf_puts(out, ab.p);
  else emit_rooted_operand_h(c, pt, pt_h, provided, ab.p ? ab.p : default_value_from_compiler(c, pt), out);
  free(ab.p);
}

/* True if `name` is one of the callee's explicit keyword parameters (`k:` /
   `k: default`). Only keyword params consume a key from a forwarded `**hash`;
   positional params with the same name do not. Read from the callee's AST
   `keywords` array rather than pnames[], which mixes positional and keyword. */
int callee_has_kwarg(Compiler *c, Scope *m, const char *name) {
  if (!m || !name || m->def_node < 0) return 0;
  scope_param_shape(c, m);
  if (m->ps_pn < 0) return 0;
  /* A `def m(...)` forwarding method synthesizes a key-NAMED param for every
     keyword its call sites pass (analyze_scope), so those params are
     keyword-matchable even though the AST declares no keywords. Positional
     synthesized params (__fwd_N) can never collide with a real key name. */
  if (m->ps_fwd) return 1;
  for (int i = 0; i < m->ps_nkw; i++) {
    const char *kpn = nt_str(c->nt, m->ps_kws[i], "name");
    if (kpn && sp_streq(kpn, name)) return 1;
  }
  return 0;
}

/* Like callee_has_kwarg, but for a param that is a REAL declared keyword param
   (present in the def's keywords list). Unlike callee_has_kwarg it does NOT
   treat every param of a `...` forwarding method as keyword-matchable, so it
   answers "can this param be bound by position?" (#3114). */
int callee_param_is_declared_kwarg(Compiler *c, Scope *m, const char *name) {
  if (!m || !name || m->def_node < 0) return 0;
  scope_param_shape(c, m);
  for (int i = 0; i < m->ps_nkw; i++) {
    const char *kpn = nt_str(c->nt, m->ps_kws[i], "name");
    if (kpn && sp_streq(kpn, name)) return 1;
  }
  return 0;
}

/* A *rest method a class-value or boxed dispatch can call by packing the
   arguments no positional parameter takes into its rest: the rest is the
   boxed array a splat parameter starts as, and no keyword rides beside it
   (FFI::Struct.layout, a getter and a DSL in one, read as `klass.layout`). */
int rest_packable_arm(Compiler *c, Scope *s) {
  if (!cls_switch_rest_arm(c, s) || s->kwrest_idx >= 0) return 0;
  for (int a = 0; a < s->nparams; a++)
    if (callee_param_is_declared_kwarg(c, s, s->pnames[a])) return 0;
  return 1;
}
/* ...and one the switch of a class-valued call can call (cplan_cls_value_arms): each arm binds the
   call's held operands by the binder a direct call uses (emit_args_filled), which takes keywords
   beside a rest, so only the rest's own boxed array is asked of it */
int cls_switch_rest_arm(Compiler *c, Scope *s) {
  if (!s || s->rest_idx < 0) return 0;
  LocalVar *rl = scope_local(s, s->pnames[s->rest_idx]);
  return !rl || rl->type == TY_POLY_ARRAY || rl->type == TY_UNKNOWN;
}

/* True when the callee declares a keyword parameter (`k:` / `k: 1`). Ruby
   then takes a braceless `f(a, j: 2)` as keywords whatever its keys, so the
   hash is never one more positional argument and a key no parameter names is
   an unknown keyword -- not the options hash it is for a callee without
   keywords. */
int callee_declares_kwargs(Compiler *c, Scope *m) {
  if (!m || m->def_node < 0) return 0;
  scope_param_shape(c, m);
  return m->ps_nkw > 0;
}

/* Materialize the first `**hash` source inside `kwh` (a KeywordHashNode) into
   a typed temp so per-param extraction / kwrest collection can read it -- or,
   for a call into callee `m` that kwh_merged, every keyword source merged
   into one SymPolyHash. Returns the temp id, or -1 when kwh carries no
   double-splat (or its source is not a known hash). Sets *out_type to the
   materialized hash's type. Shared by emit_args_filled, emit_dispatch and
   emit_inline_call_x. */
static int empty_hash_literal(const NodeTable *nt, int id) {
  int n = 0;
  nt_arr(nt, id, "elements", &n);
  return n == 0;
}

/* The one argument a keyword hash that kwh_gathers is when it holds a key:
   a new Hash of its keywords, boxed, as CRuby passes. Answers 0, emitting
   nothing, when every operand is a literal `nil` or `{}`, which carry no
   keyword, so the hash is no argument at all. */
int emit_kwh_spread_arg(Compiler *c, int kwh, Buf *b) {
  const NodeTable *nt = c->nt;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  int any = 0;
  for (int e = 0; e < en && !any; e++) {
    int v = nt_ref(nt, el[e], "value");
    any = v < 0 || !(nt_kind(nt, v) == NK_NilNode ||
                     (nt_kind(nt, v) == NK_HashNode && empty_hash_literal(nt, v)));
  }
  if (any) emit_boxed(c, kwh, b);
  return any;
}

/* The class a `**` operand of the settled kind `t` names in CRuby's
   TypeError, or NULL when it may convert: a Hash is itself, nil carries no
   keywords, an object that defines #to_hash was already rewritten to call
   it (desugar_to_hash_splat) and one with method_missing may still answer
   it, and a boxed value is only known at run time. true and false raise
   too, but CRuby names the value, which only their boxed check knows
   (kw_splat_checked_boxed). */
static const char *kw_splat_bad_cls(Compiler *c, TyKind t) {
  if (ty_is_hash(t) || t == TY_NIL) return NULL;
  if (t == TY_BOOL) return "true or false";
  /* a Class or Module value has no #to_hash; it may be nil, which its
     boxed check tells apart (kw_splat_operand_nilable) and which names a
     Module as one */
  if (t == TY_CLASS) return "Class";
  /* conv_cls_name_of leaves these to the numeric slots, which convert them */
  if (t == TY_RATIONAL) return "Rational";
  if (t == TY_COMPLEX) return "Complex";
  if (ty_is_object(t) && (ty_object_class(t) < 0 ||
      comp_name_responder(c, ty_object_class(t), "method_missing", 0) >= 0)) return NULL;
  return conv_cls_name_of(c, t);
}

/* May a boxed user object the conversion finds no #to_hash for answer one
   anyway? Only when some class of the program defines method_missing;
   otherwise its conversion is a TypeError as surely as a builtin's. A
   class's own #to_hash is called through the bridge (sp_kw_splat_conv). */
int kw_splat_user_may_convert(Compiler *c) {
  return comp_name_answered(c, "method_missing", 0);
}

/* Either hook in sp_kw_splat_conv can replace even a borrowed operand
   with a fresh Hash. Use the same class hook test as the dispatcher. */
static int kw_splat_user_to_hash(Compiler *c) {
  return comp_name_answered(c, "to_hash", 0) || prog_has_cls_user_display(c, "to_hash");
}

/* Can the `**` operand `node`, of the settled kind `t`, be nil at run time? */
static int kw_splat_operand_nilable(Compiler *c, int node, TyKind t) {
  switch (nt_kind(c->nt, node)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_RationalNode: case NK_ImaginaryNode:
    case NK_StringNode: case NK_InterpolatedStringNode: case NK_XStringNode:
    case NK_SymbolNode: case NK_InterpolatedSymbolNode: case NK_ArrayNode:
    case NK_HashNode: case NK_RangeNode: case NK_RegularExpressionNode: case NK_LambdaNode:
    case NK_TrueNode: case NK_FalseNode:
      return 0;   /* a literal is never nil */
    case NK_CallNode: {
      /* nor is the object `Foo.new` builds, short of a `def self.new` */
      const char *cn = nt_str(c->nt, node, "name");
      int rcv = nt_ref(c->nt, node, "receiver");
      if (cn && sp_streq(cn, "new") && rcv >= 0 &&
          (nt_is_const_ref_kind(nt_kind(c->nt, rcv)))) {
        int ci = const_node_class_index(c, rcv);
        if (ci >= 0 && cplan_user_new(c, node, ci) < 0) return 0;
      }
      break;
    }
    default: break;
  }
  /* the reading emit_boxed boxes a scalar by: its nil beside the value
     where the value is nilable */
  if (t == TY_INT)
    return repr_has_opt(c, node) || box_nullable_arg(c, node) ||
           nt_kind(c->nt, node) == NK_InstanceVariableReadNode;
  if (t == TY_FLOAT) return repr_has_opt(c, node) || box_nullable_arg(c, node);
  /* a Class value holds nil as SP_CLASS_NIL (`BasicObject.superclass`),
     which it boxes as nil (sp_box_class) */
  if (t == TY_CLASS) return 1;
  return needs_root(t);   /* a pointer-backed kind holds nil as NULL */
}

/* See codegen_internal.h. */
int kw_splat_checked_boxed(Compiler *c, int node) {
  TyKind t = repr_as_ty(c, node);
  return t == TY_BOOL || (kw_splat_bad_cls(c, t) && kw_splat_operand_nilable(c, node, t));
}

/* See codegen_internal.h. */
int kw_splat_raises(Compiler *c, int node) {
  TyKind t = repr_as_ty(c, node);
  return t == TY_BOOL || (kw_splat_bad_cls(c, t) && !kw_splat_operand_nilable(c, node, t));
}

/* A `**` operand of a kind kw_splat_bad_cls names, evaluated into g_pre where
   it stands: the TypeError raised outright, or, when the operand may be nil
   or is true or false, decided at run time on its boxed value. */
static void emit_kw_splat_bad_operand(Compiler *c, int node) {
  Buf hb; memset(&hb, 0, sizeof hb);
  if (kw_splat_checked_boxed(c, node)) {
    emit_boxed(c, node, &hb);
    emit_kw_splat_conv_check(c, TY_POLY, hb.p ? hb.p : "sp_box_nil()");
  }
  else {
    emit_expr(c, node, &hb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "(void)(%s);\n", hb.p ? hb.p : "0");
    emit_kw_splat_conv_check(c, repr_as_ty(c, node), NULL);
  }
  free(hb.p);
}

/* See codegen_internal.h. */
void emit_kw_splat_conv_check(Compiler *c, TyKind t, const char *val) {
  if (t == TY_POLY) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "(void)sp_kw_splat_conv(%s, %d);\n", val, kw_splat_user_may_convert(c));
    return;
  }
  const char *cn = kw_splat_bad_cls(c, t);
  if (!cn) return;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_raise_cls(\"TypeError\", \"no implicit conversion of %s into Hash\");\n", cn);
}

/* See codegen_internal.h. */
void emit_kw_splat_conv_temp(Compiler *c, const char *tmp) {
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "%s = sp_kw_splat_conv(%s, %d);\n", tmp, tmp, kw_splat_user_may_convert(c));
}

/* See codegen_internal.h. */
int emit_kw_splat_value(Compiler *c, int el, Buf *b) {
  int v = nt_ref(c->nt, el, "value");
  const char *akw = v < 0 ? anon_kwrest_name(c, el) : NULL;
  if (v < 0 && !akw) return 0;
  buf_puts(b, "sp_kw_splat_conv(");
  if (v >= 0) emit_boxed(c, v, b);
  else buf_printf(b, "sp_box_obj(lv_%s, %s)", rename_local(akw),
                  anon_kwrest_type(c, el) == TY_POLY_POLY_HASH ? "SP_BUILTIN_POLY_POLY_HASH" : "SP_BUILTIN_SYM_POLY_HASH");
  buf_printf(b, ", %d)", kw_splat_user_may_convert(c));
  return 1;
}

/* See codegen_internal.h. */
void emit_kw_splat_operand_inline(Compiler *c, int node, Buf *b) {
  Repr tr = repr_of(c, node);
  TyKind t = tr.as_ty;
  if (tr.kind == RK_BOXED || kw_splat_checked_boxed(c, node)) {
    buf_puts(b, "(void)sp_kw_splat_conv("); emit_boxed(c, node, b);
    buf_printf(b, ", %d); ", kw_splat_user_may_convert(c));
    return;
  }
  buf_puts(b, "(void)("); emit_boxed(c, node, b); buf_puts(b, "); ");
  const char *cn = kw_splat_bad_cls(c, t);
  if (cn) buf_printf(b, "sp_raise_cls(\"TypeError\", \"no implicit conversion of %s into Hash\"); ", cn);
}

/* A keyword key that is an expression (`f(key(1) => v)`), not a literal
   Symbol or String: what it names is known only when it has run. */
static int kw_key_computed(const NodeTable *nt, int key) {
  return nt_kind(nt, key) != NK_SymbolNode && nt_kind(nt, key) != NK_StringNode;
}

/* A quoted keyword can contain a NUL. Compare the same bytes the
   symbol emitter interns, including those after the first NUL. */
static int kw_same_literal(const NodeTable *nt, int a, int b, const char *field) {
  if (!field || nt_kind(nt, a) != nt_kind(nt, b)) return 0;
  const char *x = nt_str(nt, a, field), *y = nt_str(nt, b, field);
  size_t len = nt_str_len(nt, a, field);
  return x && y && nt_str_len(nt, b, field) == len && !memcmp(x, y, len);
}

/* See codegen_internal.h. */
int kwh_sources_overlap(const NodeTable *nt, int kwh) {
  if (kwh < 0) return 0;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  /* a computed key's name is the run time's: it may name any keyword, so
     every source binds from one hash built in order -- wherever it stands,
     a String key ahead of it included */
  for (int e = 0; e < en; e++)
    if (nt_kind(nt, el[e]) == NK_AssocNode && kw_key_computed(nt, nt_ref(nt, el[e], "key"))) return 1;
  int nsplat = 0, lit = 0, merge = 0;
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, el[e]) == NK_AssocSplatNode) {
      if (nsplat++ || lit) merge = 1;
      continue;
    }
    /* a String key is a literal too: ahead of a `**` it lets a Symbol key
       beside it be overridden (`k1: 3, "s" => 4, **{k1: 5}` binds k1 5,
       where giving up on the String bound the 3) */
    int key = nt_ref(nt, el[e], "key");
    if (key < 0) return 0;
    lit = 1;
    /* a String key's text is its "content"; a key of neither kind has no
       text to compare */
    const char *field = nt_kind(nt, key) == NK_SymbolNode ? "value" :
                        nt_kind(nt, key) == NK_StringNode ? "content" : NULL;
    for (int e2 = 0; e2 < e && !merge && field; e2++)
      if (nt_kind(nt, el[e2]) == NK_AssocNode && kw_same_literal(nt, key, nt_ref(nt, el[e2], "key"), field)) merge = 1;
  }
  return merge;
}

/* See codegen_internal.h. */
int kwh_elem_dropped(const NodeTable *nt, int kwh, int e) {
  if (kwh < 0 || nt_kind(nt, kwh) != NK_KeywordHashNode) return 0;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  for (int i = 0; i < en; i++)
    if (nt_kind(nt, el[i]) != NK_AssocNode || nt_kind(nt, nt_ref(nt, el[i], "key")) != NK_SymbolNode) return 0;
  int key = nt_ref(nt, el[e], "key");
  for (int i = e + 1; i < en; i++)
    if (kw_same_literal(nt, key, nt_ref(nt, el[i], "key"), "value")) return 1;
  return 0;
}

/* See codegen_internal.h. */
void emit_dropped_value(Compiler *c, int v, Buf *b) {
  if (v < 0 || !subtree_has_side_effect(c, v)) return;
  Buf vb; memset(&vb, 0, sizeof vb);
  emit_expr(c, v, &vb);
  emit_indent(b, g_indent);
  buf_printf(b, "(void)(%s);\n", vb.p ? vb.p : "0");
  free(vb.p);
}

/* See codegen_internal.h. */
int kwh_merged(Compiler *c, Scope *m, int kwh) {
  return callee_declares_kwargs(c, m) && kwh_sources_overlap(c->nt, kwh);
}

/* See codegen_internal.h. */
int kwh_runs_ahead(Compiler *c, Scope *m, int kwh) {
  const NodeTable *nt = c->nt;
  if (kwh_merged(c, m, kwh)) return 1;
  if (kwh < 0) return 0;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, el[e]) != NK_AssocSplatNode) continue;
    int v = nt_ref(nt, el[e], "value");
    TyKind t = v >= 0 ? repr_as_ty(c, v) : TY_UNKNOWN;
    return v >= 0 && subtree_has_side_effect(c, v) &&
           (ty_is_hash(t) || t == TY_POLY || t == TY_NIL || kw_splat_bad_cls(c, t));
  }
  return 0;
}

/* See codegen_internal.h. */
int kwh_out_of_order(Compiler *c, Scope *m, int kwh) {
  const NodeTable *nt = c->nt;
  if (!m || kwh < 0 || nt_kind(nt, kwh) != NK_KeywordHashNode ||
      (!callee_declares_kwargs(c, m) && m->kwrest_idx < 0)) return 0;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  int last = -1;
  for (int e = 0; e < en; e++) {
    int key = nt_ref(nt, el[e], "key");
    if (nt_kind(nt, el[e]) != NK_AssocNode || nt_kind(nt, key) != NK_SymbolNode) continue;
    const char *kn = nt_str(nt, key, "value");
    /* a key no keyword parameter names goes to the `**kw` rest, bound last */
    int at = m->nparams;
    for (int i = 0; i < m->nparams; i++)
      if (m->pnames[i] && sp_streq(m->pnames[i], kn) && callee_has_kwarg(c, m, kn)) { at = i; break; }
    if (at < last || (at == last && at < m->nparams)) return 1;
    last = at;
  }
  return 0;
}

/* The native String result at the value position of an argument. */
static int arg_native_string_tail(Compiler *c, int v) {
  int tail;
  return vp_one(c->nt, v, VPS_NONE | VP_PARENS_ONLY, &tail) == VP1_NODE &&
         repr_native_call_handle(c, tail) ? tail : -1;
}

/* Does the argument hand on a String's handle when it runs ahead of binding? */
static int arg_temp_conversion(Compiler *c, int v, TyKind at) {
  if (at != TY_STRING) return 0;
  return arg_native_string_tail(c, v) >= 0 || strbuf_poly_to_s(c, v);
}

/* The value `v` evaluated into a rooted temp in g_pre, pushed onto the
   g_argov overrides so its uses read the temp. */
/* See codegen_internal.h. */
static void emit_paren_lead(Compiler *c, int v, int tail, Buf *b, int indent) {
  for (int w = v; w != tail && nt_kind(c->nt, w) == NK_ParenthesesNode;) {
    int n = 0; const int *bd = nt_arr(c->nt, nt_ref(c->nt, w, "body"), "body", &n);
    for (int i = 0; i < n - 1; i++) emit_stmt(c, bd[i], b, indent);
    w = bd[n - 1];
  }
}
static void emit_arg_temp(Compiler *c, int v) {
  Repr r = repr_of(c, v);
  TyKind at = r.as_ty;
  if (ty_is_string(at)) {
    int tail = arg_native_string_tail(c, v);
    if (tail >= 0) {
      /* (an argument a dispatch around this call ran already, into a temp
         of either face, `const char *` where its arms take the bytes: the
         handle is that temp's (emit_argov_handle); emitted again, the call's text
         was the bytes temp, bound to an sp_String *) */
      int ran = arg_ran_first(v, 0) ? v : arg_ran_first(tail, 0) ? tail : -1;
      if (ran < 0) emit_paren_lead(c, v, tail, g_pre, g_indent);
      Buf handle; memset(&handle, 0, sizeof handle);
      if (ran >= 0) emit_strbuf_handle_of(c, ran, &handle);
      else emit_native_string_handle(c, tail, &handle);
      int t = ++g_tmp;
      emit_indent(g_pre, g_indent);
      emit_root_ptr(g_pre, "sp_String", t, handle.p, "\n");
      free(handle.p);
      ran_first_bind_read(v, t);
      return;
    }
    /* a sequence in parentheses that ends in a read of a variable holding
       the shared handle, `(f; @s)`, is that variable's String, as the read
       alone is: the statements before it run, and the handle is held. Its
       value read in place was a copy where the call holds its operands
       across a block (`instance_exec((f; @s)) { |t| t << "x" }` appended
       to the copy). */
    int ptail = -1;
    if (at == TY_STRING && nt_kind(c->nt, v) == NK_ParenthesesNode &&
        vp_one(c->nt, v, VPS_NONE | VP_PARENS_ONLY, &ptail) == VP1_NODE && ptail != v &&
        repr_var_read_kind(nt_kind(c->nt, ptail)) && !arg_ran_first(ptail, 0) &&
        repr_of(c, ptail).strbuf_src == RS_HANDLE && strbuf_slot_has(c, ptail)) {
      emit_paren_lead(c, v, ptail, g_pre, g_indent);
      Buf hh; memset(&hh, 0, sizeof hh);
      strbuf_slot_text(c, ptail, &hh);
      int t = ++g_tmp;
      emit_indent(g_pre, g_indent);
      emit_root_ptr(g_pre, "sp_String", t, hh.p, "\n");
      free(hh.p);
      /* (read where it is used as its bytes, sp_strbuf_read, as a value held as
         its handle is below: the node's own face is the bytes) */
      ran_first_bind_read(v, t);
      return;
    }
  }
  /* A shared String slot's read is the value form, a copy; a shared-handle
     parameter wants the OBJECT read here, not a fresh one of its bytes. So
     a variable's handle is taken too, just ahead, and recorded with the
     override below (ran_first_handle). */
  Buf sref; memset(&sref, 0, sizeof sref);
  NodeKind vk = nt_kind(c->nt, v);
  int th = -1;
  /* So does a write whose slot holds the handle (emit_strbuf_write_handle):
     it runs here, its handle taken, and the value is the slot's read of that
     handle. */
  int wshare = repr_write_share(c, nt_paren_single(c->nt, v));
  /* So does a value whose String's handle it hands on (arg_temp_conversion) */
  int conversion = arg_temp_conversion(c, v, at);
  /* One representation: a String argument that is a handle (a slot's read,
     a container's element) is held AS the handle, one temp, and read where
     it is used (sp_strbuf_read); a bytes temp of it was a view the call's other
     operands could move (`s.concat(s, s)` grew the payload under it). */
  if (!wshare && !conversion && at == TY_STRING &&
      r.strbuf_src == RS_HANDLE) {
    Buf hh; memset(&hh, 0, sizeof hh);
    emit_strbuf_handle_of(c, v, &hh);
    int t = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_ptr(g_pre, "sp_String", t, hh.p, "\n");
    free(hh.p); free(sref.p);
    ran_first_bind_read(v, t);
    return;
  }
  Buf hw; memset(&hw, 0, sizeof hw);
  if (conversion) emit_strbuf_handle_of(c, v, &hw);
  else if (wshare) emit_strbuf_write_handle(c, v, &hw);
  wshare |= conversion;
  if (wshare || (repr_var_read_kind(vk) &&
                 strbuf_slot_text(c, v, &sref))) {
    th = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_ptr(g_pre, "sp_String", th, wshare ? hw.p : sref.p, "\n");
  }
  free(hw.p); free(sref.p);
  int t = ++g_tmp;
  Buf hb; memset(&hb, 0, sizeof hb);
  /* an Integer / Float producer whose nil rides beside the value keeps it
     in the temp (view_bind_o below): `a[i] = xs.max` stores the nil */
  int to = !wshare && oint_kind(at) && repr_opt_producer(c, v);
  int want_one_face = at == TY_STRING && !to && !wshare && !conversion;
  if (wshare) {
    char thr[24]; snprintf(thr, sizeof thr, "_t%d", th);
    emit_strbuf_node_read(c, v, thr, &hb);
  }
  else if (to) emit_oint_expr(c, v, at, &hb);
  else if (want_one_face) emit_strbuf_handle_of(c, v, &hb);
  else emit_expr(c, v, &hb);
  emit_indent(g_pre, g_indent);
  int one_face = want_one_face && hb.p;
  if (one_face) {
    buf_printf(g_pre, "sp_String *_t%d = %s;", t, hb.p);
    emit_operand_root(c, at, 1, t, g_pre);
    ran_first_bind_read(v, t);
  }
  else {
    if (to) buf_puts(g_pre, oint_ctype(at));
    else emit_ctype(c, at, g_pre);
    buf_printf(g_pre, " _t%d = %s;", t, hb.p ? hb.p : to ? oint_nil(at) : default_value_from_compiler(c, at));
    int rooted = emit_operand_root(c, at, 0, t, g_pre);
    int slot = ran_first_bind_o(v, t, th, to);
    if (rooted) view_hold(slot);
  }
  buf_puts(g_pre, "\n");
  free(hb.p);
}

/* See codegen_internal.h. */
int arg_ran_first(int node, int from) {
  for (int i = from; i < g_argov.n; i++) if (g_argov.node[i] == node) return 1;
  return 0;
}

/* See codegen_internal.h. */
int head_held_temp(Compiler *c, int node) {
  if (node < 0 || !view_head_held(c, node)) return -1;
  /* A head can omit a root when no later operand allocates. Only reuse
     an aggregate with embedded references if its binding owns them. */
  Repr tr = repr_of(c, node);
  TyKind t = tr.as_ty;
  if (tr.kind != RK_BOXED && !needs_root(t) && ty_gc_holds_refs(c, t) && !view_held(node)) return -1;
  return ran_first_temp_of(node);
}

/* See codegen_internal.h. */
int head_held_read(Compiler *c, int node, const char *text) {
  int h = head_held_temp(c, node);
  char ht[24];
  if (h < 0 || !text) return -1;
  snprintf(ht, sizeof ht, "_t%d", h);
  return sp_streq(text, ht) ? h : -1;
}

/* A box that only wraps what its operand holds (an immediate, or a pointer
   the operand's own temp roots), built from the head's temp, needs no root of
   its own (repr_box_allocates). See codegen_internal.h. */
int head_held_box(Compiler *c, int node) {
  return head_held_temp(c, node) >= 0 && !repr_box_allocates(c, repr_of(c, node));
}

/* See codegen_internal.h. */
void hold_string_handle_decl(Compiler *c, int node, int t, int root, Buf *b) {
  Buf hh, pre, *sv_pre = g_pre;
  memset(&hh, 0, sizeof hh);
  memset(&pre, 0, sizeof pre);
  g_pre = &pre;
  emit_strbuf_handle_of(c, node, &hh);
  g_pre = sv_pre;
  if (pre.p) { buf_puts(b, pre.p); free(pre.p); }
  buf_printf(b, "sp_String *_t%d = %s;", t, hh.p ? hh.p : "NULL");
  if (root) buf_printf(b, " SP_GC_ROOT(_t%d);", t);
  free(hh.p);
}

/* See codegen_internal.h. */
int hold_string_handle(Compiler *c, int node, Buf *b) {
  if (g_argov.n >= MAX_ARG_OVERRIDE) return -1;
  int t = ++g_tmp;
  hold_string_handle_decl(c, node, t, 1, b);
  buf_puts(b, " ");
  ran_first_bind_read(node, t);
  return g_argov.n - 1;
}

/* See codegen_internal.h. */
int hold_operand(Compiler *c, int node, TyKind ty, int boxed, int t, int root, const char *sep, Buf *b) {
  /* a value with no C slot of its own (nil) is held boxed */
  if (!boxed && (ty_is_nil_void_or_unknown(ty))) { boxed = 1; ty = TY_POLY; }
  /* One representation: a String is held as its handle (emit_strbuf_handle_of)
     and read where it is used (sp_strbuf_read); a handle so held stays alive and
     keeps its identity, and a head-held handle temp is reused without a
     second hold or re-evaluation. */
  if (!boxed && ty_is_string(ty)) {
    int rh = ran_first_read_handle(node);
    if (rh >= 0) {
      if (ty == TY_STRING) one_face_mark(rh, node);
      return rh;
    }
    int hh = ran_first_handle(node);
    if (hh >= 0 && head_held_temp(c, node) == hh) {
      if (ty == TY_STRING) one_face_mark(hh, node);
      return hh;
    }
    hold_string_handle_decl(c, node, t, root, b);
    if (ty == TY_STRING) one_face_mark(t, node);
    buf_puts(b, sep);
    return t;
  }
  Buf vb, pre, *sv_pre = g_pre;
  memset(&vb, 0, sizeof vb);
  memset(&pre, 0, sizeof pre);
  g_pre = &pre;
  if (boxed) emit_boxed(c, node, &vb); else emit_expr(c, node, &vb);
  g_pre = sv_pre;
  /* the head's temp, read unconverted: no copy, no second root */
  int h = head_held_read(c, node, vb.p);
  if (h >= 0) {
    if (pre.p) { buf_puts(b, pre.p); free(pre.p); }
    free(vb.p);
    return h;
  }
  if (pre.p) { buf_puts(b, pre.p); free(pre.p); }
  /* boxed from the head's temp, which roots what the box wraps */
  int wrap = !root || (boxed && head_held_box(c, node));
  TyKind storage = boxed ? TY_POLY : ty;
  one_face_clear(t);
  emit_ctype(c, storage, b);
  buf_printf(b, " _t%d = %s;", t, vb.p ? vb.p : boxed ? "sp_box_nil()" : default_value_from_compiler(c, ty));
  if (!wrap) emit_operand_root(c, storage, 0, t, b);
  buf_puts(b, sep);
  free(vb.p);
  return t;
}

/* See codegen_internal.h. */
int hold_operand_pre(Compiler *c, int node, TyKind ty, int boxed, int t, int root) {
  Buf hb; memset(&hb, 0, sizeof hb);
  t = hold_operand(c, node, ty, boxed, t, root, "\n", &hb);
  if (hb.p) { emit_indent(g_pre, g_indent); buf_puts(g_pre, hb.p); }
  free(hb.p);
  return t;
}

/* See codegen_internal.h. */
int hold_operand_pre_repr(Compiler *c, int node, Repr r, int t, int root) {
  if (r.kind == RK_OPT && oint_kind(r.as_ty)) {
    Buf ob; memset(&ob, 0, sizeof ob); emit_oint_expr(c, node, r.as_ty, &ob);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(r.as_ty), t, ob.p ? ob.p : oint_nil(r.as_ty));
    free(ob.p);
    return t;
  }
  return hold_operand_pre(c, node, r.as_ty, r.kind == RK_BOXED, t, root);
}

/* See codegen_internal.h. */
int hold_and_bind_pre(Compiler *c, int node, int root) {
  Repr r = repr_of(c, node);
  int t = hold_operand_pre_repr(c, node, r, ++g_tmp, root);
  TyKind ty = r.as_ty;
  ran_first_bind_o(node, t, repr_storage_is_handle(ty) ? t : -1, r.kind == RK_OPT && oint_kind(ty));
  return t;
}

/* The walk of read_rebound_by and read_code_rebound_by. `bound`: a node
   bound to a temp the binder marked as run first (view_ran_first) reads
   that temp, which nothing after it rebinds. */
static int rebound_walk(Compiler *c, int x, int after, int bound) {
  const NodeTable *nt = c->nt;
  if (after < 0 || (bound && view_ran_first(x))) return 0;
  switch (nt_kind(nt, x)) {
    case NK_LocalVariableReadNode: {
      const char *nm = nt_str(nt, x, "name");
      if (!nm) return 0;
      if (subtree_writes_var(c, after, nm, VW_LOCAL)) return 1;
      /* A proc that assigns the local through its cell rebinds it wherever
         it is called from: `m2(v, la.call)` for `la = -> { v = 0; 5 }` read
         v beside the call, in C's order, and bound the 0. Anything that
         may run code of the program's may call such a proc
         (subtree_may_run_proc); a builtin over plain values cannot, and a
         local no proc assigns keeps its read in place. */
      LocalVar *lv = scope_local(comp_scope_of(c, x), nm);
      return lv && lv->is_cell && lv->proc_rebinds && subtree_may_run_proc(c, after);
    }
    case NK_InstanceVariableReadNode: {
      /* nothing that runs no code and stores nothing can: arithmetic, typed-
         array reads and plain field reads (`Ctx.new(@buf, @opts.threads)`) */
      if (!subtree_may_reassign_state(c, after)) return 0;
      /* a later argument written in the same method, where self is the
         method's own (not a block run under another self), that calls no
         method of self's that assigns it cannot change it: `m(@head,
         tick)` reads @head in place when tick only counts */
      const char *iv = nt_str(nt, x, "name");
      Scope *xs = comp_scope_of(c, x);
      if (iv && xs && !xs->is_cmethod && xs->class_id >= 0 && xs == comp_scope_of(c, after) &&
          g_cg.self.self && sp_streq(g_cg.self.self, "self"))
        return subtree_may_write_ivar(c, after, iv, xs->class_id, 0);
      return subtree_has_side_effect(c, after);
    }
    case NK_GlobalVariableReadNode: case NK_ClassVariableReadNode:
      return subtree_may_reassign_state(c, after) && subtree_has_side_effect(c, after);
    /* a constant an argument assigns (`C.m(C = 2)`) is read before it, as
       CRuby evaluates the receiver first. The walk reads the whole argument,
       a proc body written in it included (`C.m(proc { C = 2 }.call)`); a
       proc defined elsewhere and a method called from it are not followed,
       and a method's body may assign one (`Object.const_set(:C, v)` with a
       literal name is a constant write there) */
    case NK_ConstantReadNode: {
      const char *nm = nt_str(nt, x, "name");
      return nm && subtree_writes_var(c, after, nm, VW_CONST);
    }
    /* a block's body reads when it runs, not where it is written */
    case NK_BlockNode: case NK_LambdaNode: return 0;
    default: {
      /* a value built of reads reads each where it is written: `m(*[x, 2],
         k: (x = 3))` spread the Array built after the keyword ran */
      if (x < 0) return 0;
      int ch;
      for (NtChildIter ci = nt_children(nt, x); nt_child_next(nt, &ci, &ch); )
        if (rebound_walk(c, ch, after, bound)) return 1;
      return 0;
    }
  }
}
int read_rebound_by(Compiler *c, int x, int after) { return rebound_walk(c, x, after, 1); }
int read_code_rebound_by(Compiler *c, int x, int after) { return rebound_walk(c, x, after, 0); }

/* The argument `v` of a call binding in parameter order, evaluated ahead of
   the binding into a rooted temp its uses read (emit_arg_temp). A value with no C type -- nil -- is evaluated for its effect
   alone, and its uses read a 0 the binding takes as nil. A read with no
   effect of its own is taken too when `rebound` says a later value can
   change what it reads (read_rebound_by): `m(b: x, a: (x = 2))` bound b the
   2. */
static int g_arg_range_ends;
static const char *splat_copy_fn(TyKind at) {
  return at == TY_POLY ? "sp_splat_snapshot" :
         at == TY_INT_ARRAY ? "sp_IntArray_dup" : at == TY_FLOAT_ARRAY ? "sp_FloatArray_dup" :
         at == TY_STR_ARRAY ? "sp_StrArray_dup" : at == TY_POLY_ARRAY ? "sp_PolyArray_dup" : NULL;
}
/* The temp the copy of spread operand x goes to. One bound here (from
   `start` on) is rooted here and takes it in place. One from outside may
   be a parameter of a shared arm, which its caller roots with the value
   it passed: the copy gets a rooted temp of its own. */
static int spread_copy_temp(Compiler *c, int x, int start, const char *name) {
  int t = ran_first_temp_of(x);
  if (view_slot_for(x) >= start) return t;
  TyKind at = repr_as_ty(c, x);
  argov_reserve();
  int nt = ++g_tmp;
  emit_indent(g_pre, g_indent);
  emit_ctype(c, at, g_pre);
  buf_printf(g_pre, " _t%d = %s;", nt, name);
  emit_operand_root(c, at, 1, nt, g_pre);
  buf_puts(g_pre, "\n");
  view_hold(view_bind_temp(x, nt));
  return nt;
}
/* Hold a copy of the Array splat operand x ran into. */
static void emit_splat_copy(Compiler *c, int x, int start) {
  const char *dup = splat_copy_fn(repr_as_ty(c, x));
  int from = ran_first_temp_of(x);
  if (!dup || from < 0 || view_copied(x)) return;
  char name[24]; snprintf(name, sizeof name, "_t%d", from);
  int t = spread_copy_temp(c, x, start, name);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "_t%d = %s(_t%d);\n", t, dup, t);
  view_mark_copied(x, start);
}
/* rebound: 1 where a later argument may change what v reads, 2 where v may raise */
static void emit_arg_first(Compiler *c, int v, int rebound, Buf *b) {
  const NodeTable *nt = c->nt;
  int x = nt_kind(nt, v) == NK_SplatNode ? nt_ref(nt, v, "expression") : v;
  if (x < 0 || nt_kind(nt, v) == NK_BlockArgumentNode) return;
  /* one a hoist around the call ran already reads its temp: a class
     value's arms bind what the dispatch hoisted */
  if (arg_ran_first(x, 0)) return;
  /* under emit_args_before_range_ends a Range literal runs its ends first
     and stays a literal over their temps: the arms that index by a literal
     read its ends, not the Range, and ran them again after the Range's
     temp. Its left end reads before the right runs: `s&.slice(i..(i = 3))`
     is 1..3. */
  int rn = g_arg_range_ends ? nt_paren_single(nt, x) : -1;
  if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode) {
    int l = nt_ref(nt, rn, "left"), r = nt_ref(nt, rn, "right");
    if (l >= 0) emit_arg_first(c, l, rebound || read_rebound_by(c, l, r), b);
    if (r >= 0) emit_arg_first(c, r, rebound, b);
    return;
  }
  int effect = subtree_has_side_effect(c, x);
  if (!effect && !rebound) return;
  TyKind at = repr_as_ty(c, x);
  if (ty_is_object(at) || c_type_name(at)) {
    int na = g_argov.n;
    emit_arg_temp(c, x);
    /* A splat spreads its Array where it stands: CRuby takes the elements
       before a later argument runs, so `f(*@a, (@a << 9; 2))` passes the
       three, not the four. Held as the Array itself, the spread read it
       after the push; a splat a later argument may change is held as a
       copy (#11506). */
    /* A boxed source may run to_a. Hold its converted elements at the
       splat position, before a later operand can observe or mutate them. */
    if (nt_kind(nt, v) == NK_SplatNode && rebound && g_argov.n > na && g_argov.node[g_argov.n - 1] == x)
      emit_splat_copy(c, x, na);
    return;
  }
  if (!effect && rebound != 2) return;   /* a nil read reads nil whenever it runs, but one that may raise (2) */
  Buf vb; memset(&vb, 0, sizeof vb);
  emit_expr(c, x, &vb);
  emit_indent(b, g_indent);
  buf_printf(b, "(void)(%s);\n", vb.p ? vb.p : "0");
  /* A value that raises (`h.id`, a NoMethodError the compiler knows) never
     answers one, so the call after it is dead, but its slot still has to
     build. A bare 0 is no sp_RbVal for a slot that boxes it (#6024); a
     raise's own shape is what every slot already coerces. */
  int raises = vb.p && strncmp(past_open_parens(vb.p), "sp_raise_", 9) == 0;
  free(vb.p);
  argov_reserve();
  view_bind(x, "%s", raises ? "sp_raise_nomethod(\"\")" : "0");
}

/* The values of a call's arguments in the order CRuby runs them: each
   positional, and each keyword's value, a key that is an expression
   (`f(*xs, key(1) => v)`) ahead of it; a literal Symbol or String key has
   nothing to run. `dsplat[i]` is 1 for a `**` operand, 2 for a keyword's
   key or value, 0 for a positional. The caller frees both. */
static int *source_values(const NodeTable *nt, const int *argv, int argc, int *n, char **dsplat) {
  int nv = 0, cap = 8;
  int *vals = sp_xmalloc(sizeof(int) * (size_t)cap);
  char *ds = sp_xmalloc((size_t)cap);
  for (int k = 0; argv && k < argc; k++) {
    int kn = 1; const int *kv = &argv[k];
    if (nt_kind(nt, argv[k]) == NK_KeywordHashNode) kv = nt_arr(nt, argv[k], "elements", &kn);
    for (int e = 0; kv && e < kn; e++) {
      int pair[2] = { -1, kv[e] };
      if (kv != &argv[k]) {
        int key = nt_kind(nt, kv[e]) == NK_AssocNode ? nt_ref(nt, kv[e], "key") : -1;
        if (key >= 0 && nt_kind(nt, key) != NK_SymbolNode && nt_kind(nt, key) != NK_StringNode) pair[0] = key;
        pair[1] = nt_ref(nt, kv[e], "value");
      }
      for (int p = 0; p < 2; p++) {
        if (pair[p] < 0) continue;
        if (nv == cap) { cap *= 2; vals = sp_xrealloc(vals, sizeof(int) * (size_t)cap); ds = sp_xrealloc(ds, (size_t)cap); }
        ds[nv] = kv == &argv[k] ? 0 : p == 1 && nt_kind(nt, kv[e]) == NK_AssocSplatNode ? 1 : 2;
        vals[nv++] = pair[p];
      }
    }
  }
  *n = nv;
  *dsplat = ds;
  return vals;
}

/* Can a value after the i-th of `vals`, or a node of `after`, change what
   the i-th reads? */
static int value_rebound(Compiler *c, const int *vals, const char *ds, int nv, int i, const int *after, int nafter) {
  const NodeTable *nt = c->nt;
  int spl = nt_kind(nt, vals[i]) == NK_SplatNode;
  int x = spl ? nt_ref(nt, vals[i], "expression") : vals[i];
  for (int j = i + 1; j < nv; j++) if (read_rebound_by(c, x, vals[j])) return 1;
  /* In a call with keywords and two splats or more, a splat's elements
     are taken where it stands, so a later value that runs code may change
     the Array it spreads without assigning the variable: `m(*a, a.pop, *a,
     **kw)` passes the elements a held before the pop, and the spread is
     held as a copy. CRuby 4.0 reads the one splat of a call with keywords
     after the positionals that follow it (`m(*a, a.pop, **kw)` passes a's
     elements after the pop), and so does the call here. */
  if (spl && x >= 0) {
    int nspl = 0, kw = 0;
    for (int j = 0; j < nv; j++) {
      if (ds[j]) kw = 1;
      else if (nt_kind(nt, vals[j]) == NK_SplatNode) nspl++;
    }
    for (int j = i + 1; nspl > 1 && kw && j < nv; j++) if (subtree_has_side_effect(c, vals[j])) return 1;
  }
  /* The argument list is complete before a block operand or a default
     runs. Either can mutate a spread in place without rebinding its name. */
  for (int j = 0; j < nafter; j++)
    if (read_rebound_by(c, x, after[j]) || (spl && subtree_has_side_effect(c, after[j]))) return 1;
  return 0;
}

/* See codegen_internal.h. */
int args_order_matters(Compiler *c, const int *argv, int argc, const int *after, int nafter) {
  int nv = 0, eff = 0, matters = 0; char *ds = NULL;
  int *vals = source_values(c->nt, argv, argc, &nv, &ds);
  for (int i = 0; i < nv && !matters; i++) {
    eff += subtree_has_side_effect(c, vals[i]);
    matters = eff > 1 || value_rebound(c, vals, ds, nv, i, after, nafter);
  }
  free(vals); free(ds);
  return matters;
}

/* The defaults a call into `m` may fill at its site, where the binding
   renders them in their parameters' slots: each optional's, and each
   keyword's no literal key of `kwh` names. Leave one extra slot for a
   block operand. The caller frees the array. */
static int *call_site_defaults(Compiler *c, Scope *m, int kwh, int *n) {
  int *d = sp_xmalloc(sizeof(int) * (size_t)((m ? m->nparams : 0) + 1)), nd = 0;
  for (int i = 0; m && m->pdefault && i < m->nparams; i++) {
    if (m->pdefault[i] < 0) continue;
    if (kwh >= 0 && m->pnames[i] && callee_has_kwarg(c, m, m->pnames[i]) &&
        kwh_lookup(c->nt, kwh, m->pnames[i]) >= 0) continue;
    d[nd++] = m->pdefault[i];
  }
  *n = nd;
  return d;
}

/* A nil &expression runs after supplied arguments and before parameter
   binding. Reads may be changed by either the block operand or a default.
   Keep the same keyword snapshots as the constructor and inline binders. */
int emit_args_before_nil_block(Compiler *c, int id, Scope *m, const int *argv, int argc) {
  if (!block_arg_typed_nil(c, id)) return 0;
  int block = nt_ref(c->nt, id, "block");
  int fe = nt_ref(c->nt, block, "expression");
  if (order_operand_inert(c, id, fe, 0)) return 0;
  if (nt_argv_kwh(c->nt, argv, argc) >= 0) emit_args_run_before(c, argv, argc, block);
  else {
    int nd;
    int *after = call_site_defaults(c, m, -1, &nd);
    after[nd++] = fe;
    emit_args_before(c, argv, argc, after, nd, g_pre);
    free(after);
  }
  emit_block_arg_check_staged(c, id, g_pre);
  return 1;
}

/* Can the argument `after` change what the default `d`, filled at the call
   site, reads? The binding renders the default at its parameter's slot,
   ahead of the arguments bound after it: `def g(a = @y, b)` read @y before
   `g(@y = 2)` assigned it. An instance, global or class variable it reads
   is asked of read_rebound_by; its locals are the callee's parameters,
   which no argument of the caller's assigns. */
static int default_rebound_by(Compiler *c, int d, int after) {
  const NodeTable *nt = c->nt;
  if (d < 0) return 0;
  switch (nt_kind(nt, d)) {
    case NK_LocalVariableReadNode: case NK_BlockNode: case NK_LambdaNode: return 0;
    case NK_InstanceVariableReadNode: case NK_GlobalVariableReadNode:
    case NK_ClassVariableReadNode:
      return read_rebound_by(c, d, after);
    default: {
      int ch;
      for (NtChildIter ci = nt_children(nt, d); nt_child_next(nt, &ci, &ch); )
        if (default_rebound_by(c, ch, after)) return 1;
      return 0;
    }
  }
}

/* See codegen_internal.h. */
int emit_args_before_binding(Compiler *c, Scope *m, const int *argv, int argc, Buf *b) {
  const NodeTable *nt = c->nt;
  int kwh = nt_argv_kwh(nt, argv, argc);
  int nd = 0, *dfl = call_site_defaults(c, m, kwh, &nd);
  int nv = 0, ev = 0, ed = 0, run = 0; char *ds = NULL;
  int *vals = source_values(nt, argv, argc, &nv, &ds);
  for (int i = 0; i < nv; i++) {
    ev += subtree_has_side_effect(c, vals[i]);
    if (value_rebound(c, vals, ds, nv, i, dfl, nd)) run = 1;
    for (int j = 0; j < nd && !run; j++) run = default_rebound_by(c, dfl[j], vals[i]);
  }
  for (int i = 0; i < nd; i++) ed += subtree_has_side_effect(c, dfl[i]);
  if ((ev && ed) || (kwh >= 0 && ev > 1) || kwh_out_of_order(c, m, kwh)) run = 1;
  if (run) emit_args_before(c, argv, argc, dfl, nd, b);
  free(vals); free(ds); free(dfl);
  return run;
}

/* See codegen_internal.h. */
void emit_args_before(Compiler *c, const int *argv, int argc, const int *after, int nafter, Buf *b) {
  int nv = 0; char *ds = NULL;
  int *vals = source_values(c->nt, argv, argc, &nv, &ds);
  Buf *sv_pre = g_pre; g_pre = b;
  for (int i = 0; i < nv; i++) {
    int rb = value_rebound(c, vals, ds, nv, i, after, nafter);
    emit_arg_first(c, vals[i], rb, b);
  }
  g_pre = sv_pre;
  free(vals); free(ds);
}

/* See codegen_internal.h. */
void emit_args_before_match_regs(Compiler *c, const int *argv, int argc, Buf *b) {
  const NodeTable *nt = c->nt;
  int nv = 0; char *ds = NULL;
  int *vals = source_values(nt, argv, argc, &nv, &ds);
  /* none matches or reads them: the values run where the binds read them, in the block's frame */
  int touches = 0, last_effect = -1;
  for (int i = 0; i < nv; i++) {
    touches |= subtree_touches_match_regs(c, vals[i]);
    if (subtree_has_side_effect(c, vals[i])) last_effect = i;
  }
  Buf *sv_pre = g_pre; g_pre = b;
  for (int i = 0; touches && i < nv; i++) {
    /* a value ahead of one that does something is taken where it stands: a splat's elements and a `**`'s
       pairs as copies */
    int held = i < last_effect || value_rebound(c, vals, ds, nv, i, NULL, 0) ||
               subtree_reads_match_regs(c, vals[i]);
    emit_arg_first(c, vals[i], held, b);
    int t = ds[i] == 1 && i < last_effect ? ran_first_temp_of(vals[i]) : -1;
    if (t >= 0) {
      TyKind ht = repr_as_ty(c, vals[i]);
      const char *dup = ht == TY_POLY ? "sp_poly_dup" : ht == TY_SYM_POLY_HASH ? "sp_SymPolyHash_dup" :
                        ht == TY_STR_POLY_HASH ? "sp_StrPolyHash_dup" : ht == TY_POLY_POLY_HASH ? "sp_PolyPolyHash_dup" :
                        ht == TY_STR_INT_HASH ? "sp_StrIntHash_dup" : ht == TY_STR_STR_HASH ? "sp_StrStrHash_dup" :
                        ht == TY_INT_STR_HASH ? "sp_IntStrHash_dup" : ht == TY_INT_INT_HASH ? "sp_IntIntHash_dup" : NULL;
      if (dup) {
          emit_indent(g_pre, g_indent);
          /* (a boxed one is copied where it is a Hash: another value keeps the bind's TypeError) */
          if (ht == TY_POLY)
            buf_printf(g_pre, "if (_t%d.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(_t%d.cls_id)) _t%d = sp_poly_dup(_t%d, 0);\n", t, t, t, t);
          else buf_printf(g_pre, "_t%d = %s(_t%d);\n", t, dup, t);
        }
    }
  }
  g_pre = sv_pre;
  free(vals); free(ds);
}

/* See codegen_internal.h. */
void emit_args_before_range_ends(Compiler *c, const int *argv, int argc, Buf *b) {
  int sv = g_arg_range_ends;
  g_arg_range_ends = argc == 1;
  emit_args_before(c, argv, argc, NULL, 0, b);
  g_arg_range_ends = sv;
}

/* See codegen_internal.h. */
void emit_args_in_source_order(Compiler *c, const int *argv, int argc, Buf *b) {
  emit_args_before(c, argv, argc, NULL, 0, b);
}

/* See codegen_internal.h. */
void emit_args_off_self(Compiler *c, const int *argv, int argc, Buf *b) {
  int nv = 0; char *ds = NULL;
  int *vals = source_values(c->nt, argv, argc, &nv, &ds);
  Buf *sv_pre = g_pre; g_pre = b;
  for (int i = 0; i < nv; i++) {
    int x = nt_kind(c->nt, vals[i]) == NK_SplatNode ? nt_ref(c->nt, vals[i], "expression") : vals[i];
    emit_arg_first(c, vals[i], value_rebound(c, vals, ds, nv, i, NULL, 0) || fiber_body_uses_self(c, x), b);
  }
  g_pre = sv_pre;
  free(vals); free(ds);
}

/* Box the merged keyword arguments into a rooted temporary. */
int emit_merged_keyword_hash(Compiler *c, int kwh) {
  TyKind mty; int mh = emit_ds_hash_merge(c, kwh, 1, &mty);
  char mhn[32]; snprintf(mhn, sizeof mhn, "_t%d", mh);
  int ht = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_RbVal _t%d = ", ht);
  emit_boxed_text(c, mty, mhn, g_pre);
  buf_printf(g_pre, "; SP_GC_ROOT_RBVAL(_t%d);\n", ht);
  return ht;
}

/* See codegen_internal.h. */
int emit_ds_hash_merge(Compiler *c, int kwh, int any_key, TyKind *out_type) {
  const NodeTable *nt = c->nt;
  int mh = ++g_tmp;
  const char *hk = any_key ? "PolyPoly" : "SymPoly";
  *out_type = any_key ? TY_POLY_POLY_HASH : TY_SYM_POLY_HASH;
  emit_indent(g_pre, g_indent);
  emit_root_new_kind(g_pre, hk, "Hash", mh, "\n");
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  Buf deferred = {0};
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, el[e]) == NK_AssocSplatNode) emit_flush_hash_pairs(&deferred);
    else if (any_key && emit_deferred_hash_pair(c, kwh, el, en, e, repr_storage(c, *out_type), mh, &deferred)) continue;
    int v = nt_ref(nt, el[e], "value");
    /* each source renders into a side buffer first: a literal drains its
       own construction into g_pre, which must land before the line using it */
    Buf vb; memset(&vb, 0, sizeof vb);
    int key = nt_ref(nt, el[e], "key");
    if (nt_kind(nt, el[e]) != NK_AssocSplatNode && any_key && nt_kind(nt, key) != NK_SymbolNode) {
      /* a key of another class, into the hash that takes any: a computed
         one runs ahead of its value, into a rooted temp */
      int kt = ++g_tmp;
      kt = hold_operand_pre(c, key, TY_POLY, 1, kt, 1);
      emit_boxed(c, v, &vb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_PolyPolyHash_set(_t%d, _t%d, %s);\n", mh, kt, vb.p ? vb.p : "sp_box_nil()");
    }
    else if (nt_kind(nt, el[e]) != NK_AssocSplatNode && kw_key_computed(nt, key)) {
      /* a computed key into the Symbol-keyed hash a `**kwrest` collects:
         it has to answer a Symbol, as every key there does */
      int kt = ++g_tmp;
      kt = hold_operand_pre(c, key, TY_POLY, 1, kt, 1);
      emit_boxed(c, v, &vb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_SymPolyHash_set(_t%d, sp_poly_hkey_sym(_t%d), %s);\n", mh, kt, vb.p ? vb.p : "sp_box_nil()");
    }
    else if (nt_kind(nt, el[e]) != NK_AssocSplatNode && kwh_elem_dropped(nt, kwh, e))
      emit_dropped_value(c, v, g_pre);
    else if (nt_kind(nt, el[e]) != NK_AssocSplatNode) {
      emit_boxed(c, v, &vb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, any_key ? "sp_PolyPolyHash_set(_t%d, sp_box_sym(" : "sp_SymPolyHash_set(_t%d, ", mh);
      if (nt_kind(nt, key) == NK_SymbolNode) emit_expr(c, key, g_pre);
      else buf_printf(g_pre, "sp_sym_intern(\"%s\")", c_lit_text(nt_str(nt, key, "value")));
      buf_printf(g_pre, "%s, %s);\n", any_key ? ")" : "", vb.p ? vb.p : "sp_box_nil()");
    }
    else if (v < 0) {
      const char *akw = anon_kwrest_name(c, el[e]);
      if (akw) {
        int aany = anon_kwrest_type(c, el[e]) == TY_POLY_POLY_HASH;
        emit_indent(g_pre, g_indent);
        if (any_key && !aany) buf_printf(g_pre, "sp_kw_merge_any(_t%d, sp_box_obj(lv_%s, SP_BUILTIN_SYM_POLY_HASH));\n",
                                         mh, rename_local(akw));
        else buf_printf(g_pre, "sp_%sHash_update(_t%d, lv_%s);\n", hk, mh, rename_local(akw));
      }
    }
    else {
      Repr tr = repr_of(c, v);
      TyKind t = tr.as_ty;
      if (!any_key && repr_hash_is(tr, TY_SYMBOL, TY_POLY)) {
        int src = ++g_tmp;
        emit_expr(c, v, &vb);
        emit_indent(g_pre, g_indent);
        emit_root_ptr(g_pre, "sp_SymPolyHash", src, vb.p ? vb.p : "", "\n");
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_SymPolyHash_update(_t%d, _t%d);\n", mh, src);
      }
      else if (tr.key != TY_UNKNOWN || tr.kind == RK_BOXED) {
        /* another hash kind, or one only known at run time: merged by a
           runtime walk, which takes nil as no keywords and raises CRuby's
           TypeError for anything else that is not a Hash */
        emit_boxed(c, v, &vb);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "%s(_t%d, %s);\n", any_key ? "sp_kw_merge_any" : "sp_kwrest_merge_poly",
                   mh, vb.p ? vb.p : "sp_box_nil()");
      }
      else if (nt_kind(nt, v) != NK_NilNode &&
               !(nt_kind(nt, v) == NK_HashNode && empty_hash_literal(nt, v))) {
        /* no keywords to merge (`**f` answering nil, `**1`): only the operand
           to evaluate and, for another class, CRuby's TypeError to raise */
        if (kw_splat_bad_cls(c, t)) emit_kw_splat_bad_operand(c, v);
        else {
          emit_expr(c, v, &vb);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "(void)(%s);\n", vb.p ? vb.p : "0");
        }
      }
    }
    free(vb.p);
  }
  emit_flush_hash_pairs(&deferred);
  return mh;
}

/* The `**` operand `node`, materialized into temp `tmp`, reads that temp
   wherever the call renders it again: a keyword hash bound to a positional
   or rest parameter builds itself from its operands, which ran the operand
   a second time. A `tmp` of -1 is an operand that brings no keywords, run
   and converted already, which reads as nothing. The caller pops the
   override with its own. */
static void ds_operand_reads_temp(Compiler *c, int node, int tmp) {
  argov_reserve();
  if (tmp < 0) {
    /* A later arity check may box this already-checked operand. Keep its
       representation valid; only nil can get past its conversion check. */
    TyKind ty = repr_as_ty(c, node);
    const char *nil = nil_value(ty);
    /* an Integer / Float's nil is its oint's flag */
    if (oint_kind(ty)) view_bind_o(node, "%s", oint_nil(ty));
    else view_bind(node, "%s", nil ? nil : default_value_from_compiler(c, ty));
  }
  else view_bind_temp(node, tmp);
}

/* `s` as a C string literal: a key a message names (`"q\"z"`) may carry
   what a C literal escapes. */
static void emit_c_str(Buf *b, const char *s) {
  buf_puts(b, "\"");
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if (*p == '"' || *p == '\\') buf_printf(b, "\\%c", *p);
    else if (*p < 0x20 || *p == 0x7f) buf_printf(b, "\\%03o", *p);
    else buf_printf(b, "%c", *p);
  }
  buf_puts(b, "\"");
}

/* Can `kwh` bring a key that is no Symbol: a literal String or computed
   key, or a `**` operand of a hash kind keyed by something else, or only
   known at run time? An anonymous `**` can when the rest it forwards takes
   any key. */
static int kwh_spreads_any_key(Compiler *c, int kwh) {
  const NodeTable *nt = c->nt;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, el[e]) == NK_AssocNode && nt_kind(nt, nt_ref(nt, el[e], "key")) != NK_SymbolNode) return 1;
    if (nt_kind(nt, el[e]) != NK_AssocSplatNode) continue;
    int v = nt_ref(nt, el[e], "value");
    TyKind t = v >= 0 ? repr_as_ty(c, v) : anon_kwrest_name(c, el[e]) ? anon_kwrest_type(c, el[e]) : TY_UNKNOWN;
    if (t == TY_POLY || (ty_is_hash(t) && ty_hash_key(t) != TY_SYMBOL)) return 1;
  }
  return 0;
}

int emit_ds_hash_materialize(Compiler *c, Scope *m, int kwh, TyKind *out_type) {
  const NodeTable *nt = c->nt;
  int ds_hash_tmp = -1;
  *out_type = TY_UNKNOWN;
  if (kwh < 0) return -1;
  /* A `**` that may bring a key other than a Symbol merges into a hash
     taking any key, for a callee without a `**kwrest`, where such a key can
     only be unknown and the check names it: merged into the Symbol-keyed
     one it raised a TypeError instead (`def m(k:)` called `m(k: 1, **{"s"
     => 2})`). A `**kwrest` takes the hash it collects: of any key where a
     call brings it one (kwrest_any_key), Symbol-keyed otherwise. */
  if (kwh_merged(c, m, kwh))
    return emit_ds_hash_merge(c, kwh, m->kwrest_idx < 0 ? kwh_spreads_any_key(c, kwh) : kwrest_any_key(c, m),
                              out_type);
  int en2 = 0; const int *elems2 = nt_arr(nt, kwh, "elements", &en2);
  for (int e = 0; e < en2; e++) {
    NodeKind ety2_k = nt_kind(nt, elems2[e]);
    if (ety2_k != NK_AssocSplatNode) continue;
    int inner2 = nt_ref(nt, elems2[e], "value");
    if (inner2 >= 0) {
      *out_type = repr_as_ty(c, inner2);
      if (ty_is_hash(*out_type)) {
        ds_hash_tmp = ++g_tmp;
        /* Render the source into a side buffer first: a hash LITERAL
           (`**{ ... }`) drains its own construction into g_pre, which must
           land before -- not inside -- this temp's declaration line. A bare
           variable emits with no prelude, so this is a no-op there. */
        Buf hb; memset(&hb, 0, sizeof hb);
        emit_expr(c, inner2, &hb);
        emit_indent(g_pre, g_indent);
        emit_ctype(c, *out_type, g_pre);
        buf_printf(g_pre, " _t%d = %s;\n", ds_hash_tmp, hb.p ? hb.p : "");
        /* A source the call builds (`**opts(i)`) is held by this temp alone,
           and the binding allocates before it reads it -- the new Hash a
           positional or rest parameter takes is a copy of it. */
        if (arg_wants_root(c, *out_type, inner2)) {
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", ds_hash_tmp);
        }
        free(hb.p);
        if (kw_splat_operand_nilable(c, inner2, *out_type)) {
          /* nil (a NULL hash, `**f` where f answers an unset slot) carries
             no keywords: an empty hash stands in for it, so the keyword
             check, extraction and keyword-rest read no NULL */
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "SP_GC_ROOT(_t%d); if (!_t%d) _t%d = sp_%sHash_new();\n",
                     ds_hash_tmp, ds_hash_tmp, ds_hash_tmp, ty_hash_cname(*out_type));
        }
        ds_operand_reads_temp(c, inner2, ds_hash_tmp);
      }
      else if (nt_kind(nt, inner2) == NK_HashNode && empty_hash_literal(nt, inner2)) {
        /* `**{}` types as no hash at all; it carries no keywords */
        *out_type = TY_SYM_POLY_HASH;
        ds_hash_tmp = ++g_tmp;
        emit_indent(g_pre, g_indent);
        emit_root_new(g_pre, "sp_SymPolyHash", ds_hash_tmp, "\n");
      }
      else if (*out_type == TY_POLY) {
        /* The `**` source is a bare poly value that holds a Hash at run time
           (e.g. an element read from a poly array, `arr.map { |c| f(**c) }`).
           Materialize it; per-param values are pulled by a runtime key lookup
           in emit_ds_param_extract. (#2885) */
        ds_hash_tmp = ++g_tmp;
        Buf hb; memset(&hb, 0, sizeof hb);
        emit_expr(c, inner2, &hb);
        emit_indent(g_pre, g_indent);
        if (arg_wants_root(c, TY_POLY, inner2) || kw_splat_user_to_hash(c))
          emit_root_rbval(g_pre, ds_hash_tmp, hb.p, "\n");
        else buf_printf(g_pre, "sp_RbVal _t%d = %s;\n", ds_hash_tmp, hb.p ? hb.p : "sp_box_nil()");
        free(hb.p);
        ds_operand_reads_temp(c, inner2, ds_hash_tmp);
        /* the keywords bound, checked and collected are the converted
           operand's: a user object converts through its #to_hash here, once */
        char tn[32]; snprintf(tn, sizeof tn, "_t%d", ds_hash_tmp);
        emit_kw_splat_conv_temp(c, tn);
      }
      else if (kw_splat_checked_boxed(c, inner2)) {
        /* A slot that is no Hash but may hold nil (`**f` where f answers an
           Integer or nil), or true or false: boxed, it is checked, binds and
           is judged as a boxed operand is, so nil carries no keywords. */
        *out_type = TY_POLY;
        ds_hash_tmp = ++g_tmp;
        Buf hb; memset(&hb, 0, sizeof hb);
        emit_boxed(c, inner2, &hb);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_RbVal _t%d = %s;\n", ds_hash_tmp, hb.p ? hb.p : "sp_box_nil()");
        if (arg_wants_root(c, TY_POLY, inner2)) {   /* as above */
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", ds_hash_tmp);
        }
        free(hb.p);
        char tn[32]; snprintf(tn, sizeof tn, "_t%d", ds_hash_tmp);
        emit_kw_splat_conv_check(c, TY_POLY, tn);
        ds_operand_reads_temp(c, inner2, -1);
      }
      else if (kw_splat_bad_cls(c, *out_type)) {
        /* `**1`: no keywords to bind, only the operand to evaluate and
           CRuby's TypeError to raise before any keyword is checked */
        emit_kw_splat_bad_operand(c, inner2);
        ds_operand_reads_temp(c, inner2, -1);
      }
      else if (*out_type == TY_NIL) {
        /* `**nil`, or `**f` where f answers nil (f still runs, once): no
           keywords to bind, so for a callee with keyword parameters an empty
           hash stands in for it as for `**{}`, and a required keyword it
           leaves unbound is missing */
        if (nt_kind(nt, inner2) != NK_NilNode) {
          Buf hb; memset(&hb, 0, sizeof hb);
          emit_expr(c, inner2, &hb);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "(void)(%s);\n", hb.p ? hb.p : "0");
          free(hb.p);
          ds_operand_reads_temp(c, inner2, -1);
        }
        if (callee_declares_kwargs(c, m)) {
          *out_type = TY_SYM_POLY_HASH;
          ds_hash_tmp = ++g_tmp;
          emit_indent(g_pre, g_indent);
          emit_root_new(g_pre, "sp_SymPolyHash", ds_hash_tmp, "\n");
        }
      }
    }
    else {
      /* Anonymous `**`: materialize the enclosing __anon_kwrest (SymPolyHash)
         so the per-param extraction and kwrest collection can read it. */
      const char *akw = anon_kwrest_name(c, elems2[e]);
      if (akw) {
        *out_type = anon_kwrest_type(c, elems2[e]);
        ds_hash_tmp = ++g_tmp;
        emit_indent(g_pre, g_indent);
        emit_ctype(c, *out_type, g_pre);
        buf_printf(g_pre, " _t%d = lv_%s;\n", ds_hash_tmp, rename_local(akw));
      }
    }
    break;
  }
  return ds_hash_tmp;
}

/* True when a `**hash` of this type can hold no Symbol key, so no keyword
   parameter can take anything from it. */
static int ds_hash_keys_not_symbols(TyKind t) {
  TyKind k = ty_hash_key(t);
  return k == TY_STRING || k == TY_INT;
}

static void kw_param_names(const NodeTable *nt, const int *kws, int kn, int required, Buf *out) {
  for (int ki = 0; ki < kn; ki++) {
    const char *kpn = nt_str(nt, kws[ki], "name");
    NodeKind kk = nt_kind(nt, kws[ki]);
    if (kpn && (!required || (kk == NK_RequiredKeywordParameterNode)))
      buf_printf(out, "\"%s\", ", kpn);
  }
}

/* The keywords of a call carrying a `**hash`, checked at run time against the
   callee's keyword params the way CRuby checks them: a required keyword that
   neither a literal key nor the hash supplies raises `missing keyword`, and
   with no **kwrest a key, literal or from the hash, naming no parameter
   raises `unknown keyword`. The static checks in emit_call_arity_check stand
   aside for a call with a `**`, which left `f(**{})` against `def f(k:)`
   binding nil and `f(z: 2, **h)` dropping the z, and the object-receiver and
   inlined calls ran no check at all. A call kwh_merged has every key, the
   literal ones too, in its merged hash, which is checked alone. */
void emit_ds_kwarg_check(Compiler *c, Scope *m, int kwh, int ds_hash_tmp, TyKind ds_hash_type) {
  const NodeTable *nt = c->nt;
  if (ds_hash_tmp < 0 || kwh < 0 || !m || m->def_node < 0) return;
  if (ds_hash_type != TY_POLY && !ty_is_hash(ds_hash_type)) return;
  int pn = nt_ref(nt, m->def_node, "parameters");
  int kn = 0; const int *kws = pn >= 0 ? nt_arr(nt, pn, "keywords", &kn) : NULL;
  if (kn == 0) return;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  int nsplat = 0, merged = kwh_merged(c, m, kwh);
  for (int e = 0; e < en; e++)
    if (nt_kind(nt, el[e]) == NK_AssocSplatNode) nsplat++;
  if (nsplat != 1 && !merged) return;
  int chk = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "static const char *const _kw%d[] = {", chk);
  kw_param_names(nt, kws, kn, 0, g_pre);
  buf_printf(g_pre, "0}, *const _kr%d[] = {", chk);
  kw_param_names(nt, kws, kn, 1, g_pre);
  buf_printf(g_pre, "0}, *const _kl%d[] = {", chk);
  for (int e = 0; e < en && !merged; e++) {
    int key = nt_ref(nt, el[e], "key");
    NodeKind kk = nt_kind(nt, key);
    const char *kname = (kk == NK_SymbolNode) ? nt_str(nt, key, "value") : NULL;
    if (kname) buf_printf(g_pre, "\"%s\", ", kname);
  }
  buf_puts(g_pre, "0};\n");
  /* A literal key that is no Symbol is unknown to a callee without a
     `**kwrest` as surely as one no keyword names, and CRuby names each in
     the order the hash holds it: the plan's list, inspected here, stands
     for the literal keys (kw_plan). Those written after the `**` come
     after the keys it brings (`f(**{z: 2}, y: 3)` is `unknown keywords:
     :z, :y`), so a call writing one there says how many stand ahead of it
     (sp_kwargs_verify_at). */
  KwPlan P;
  kw_plan(c, m, kwh, &P);
  int strkey = 0, splat_el = -1, nbefore = 0;
  for (int e = 0; e < en && !merged; e++) {
    if (nt_kind(nt, el[e]) == NK_AssocSplatNode && splat_el < 0) splat_el = e;
    if (nt_kind(nt, el[e]) == NK_AssocNode && nt_kind(nt, nt_ref(nt, el[e], "key")) == NK_StringNode) strkey = 1;
  }
  int nunk = P.nunknown < 32 ? P.nunknown : 32;
  while (nbefore < nunk && P.unknown_el[nbefore] < splat_el) nbefore++;
  int after = !merged && nbefore < nunk;
  int listed = (strkey || after) && m->kwrest_idx < 0;
  if (listed) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "static const char *const _ku%d[] = {", chk);
    for (int u = 0; u < nunk; u++) {
      int key = nt_ref(nt, el[P.unknown_el[u]], "key");
      int is_sym = nt_kind(nt, key) == NK_SymbolNode;
      char iv[300];
      kw_key_inspect(nt_str(nt, key, is_sym ? "value" : "content"), is_sym, iv, sizeof iv);
      emit_c_str(g_pre, iv);
      buf_puts(g_pre, ", ");
    }
    buf_puts(g_pre, "0};\n");
  }
  char tn[32]; snprintf(tn, sizeof tn, "_t%d", ds_hash_tmp);
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, !listed ? "sp_kwargs_verify(" : after ? "sp_kwargs_verify_at(" : "sp_kwargs_verify_lit(");
  if (ds_hash_type == TY_POLY) buf_puts(g_pre, tn);
  else emit_boxed_text(c, ds_hash_type, tn, g_pre);
  buf_printf(g_pre, ", _kw%d, _kr%d, _kl%d, ", chk, chk, chk);
  if (listed) buf_printf(g_pre, "_ku%d, ", chk);
  if (listed && after) buf_printf(g_pre, "%d, ", nbefore);
  buf_printf(g_pre, "%d);\n", m->kwrest_idx < 0);
}

void emit_kwhash_verify(Compiler *c, Scope *m, int hash_tmp, TyKind hash_type, Buf *out) {
  const NodeTable *nt = c->nt;
  if (!m || m->def_node < 0) return;
  int pn = nt_ref(nt, m->def_node, "parameters");
  int kn = 0; const int *kws = pn >= 0 ? nt_arr(nt, pn, "keywords", &kn) : NULL;
  if (kn == 0) return;
  char tn[32]; snprintf(tn, sizeof tn, "_t%d", hash_tmp);
  buf_puts(out, "sp_kwargs_verify(");
  emit_boxed_text(c, hash_type, tn, out);
  buf_puts(out, ", (const char *const[]){");
  kw_param_names(nt, kws, kn, 0, out);
  buf_puts(out, "0}, (const char *const[]){");
  kw_param_names(nt, kws, kn, 1, out);
  buf_printf(out, "0}, (const char *const[]){0}, %d); ", m->kwrest_idx < 0);
}

/* Param i's default as one expression: the statements it hoists run inside
   it, so only where the default is taken. */
static void emit_conditional_default(Compiler *c, Scope *m, int i, Buf *out) {
  Buf dp = {0}, dv = {0};
  Buf *sv_pre = g_pre; g_pre = &dp;
  emit_arg_or_default(c, m, i, -1, &dv);
  g_pre = sv_pre;
  if (dp.p && dp.p[0]) buf_printf(out, "({ %s %s; })", dp.p, dv.p ? dv.p : "0");
  else buf_puts(out, dv.p ? dv.p : "");
  free(dp.p); free(dv.p);
}

/* Emit the value for KEYWORD param `i` extracted by name from a materialized
   `**hash` temp, falling back to the param's default when the key is absent.
   Shared by emit_args_filled and emit_dispatch. */
void emit_ds_param_extract(Compiler *c, Scope *m, int i, int ds_hash_tmp,
                                  TyKind ds_hash_type, Buf *out) {
  const char *hn = ty_hash_cname(ds_hash_type);
  LocalVar *plv = scope_local(m, m->pnames[i]);
  Repr pr = plv ? repr_of_slot(c, plv) : (Repr){ .as_ty = TY_INT };
  TyKind pt = pr.as_ty; int pt_h = pr.handle;
  if (ds_hash_type == TY_POLY) {
    /* Bare-poly `**` source (a Hash only known at run time): pull each keyword
       by a runtime key lookup, unboxing to the param type. (#2885) */
    Buf ub; memset(&ub, 0, sizeof ub);
    if (oint_kind(pt) && !slot_is_oint(plv)) buf_printf(&ub, "%s(_v)", pt == TY_INT ? "sp_poly_to_i" : "sp_poly_to_f");   /* a plain slot */
    else emit_unbox_nilable_repr(c, repr_rendered(c, pt, pt_h), "_v", &ub);
    if (m->pdefault && m->pdefault[i] >= 0) {
      Buf db; memset(&db, 0, sizeof db);
      emit_conditional_default(c, m, i, &db);
      buf_printf(out,
                 "({ sp_bool _f=0; sp_RbVal _v = sp_poly_hash_get_pair_val(_t%d, "
                 "sp_box_sym(sp_sym_intern(\"%s\")), &_f); _f ? (%s) : (%s); })",
                 ds_hash_tmp, m->pnames[i], ub.p ? ub.p : "_v",
                 db.p ? db.p : default_value_from_compiler(c, pt));
      free(db.p);
    }
    else {
      buf_printf(out,
                 "({ sp_bool _f=0; sp_RbVal _v = sp_poly_hash_get_pair_val(_t%d, "
                 "sp_box_sym(sp_sym_intern(\"%s\")), &_f); (void)_f; (%s); })",
                 ds_hash_tmp, m->pnames[i], ub.p ? ub.p : "_v");
    }
    free(ub.p);
    return;
  }
  if (hn && !ds_hash_keys_not_symbols(ds_hash_type)) {
    /* SymPoly: get returns sp_RbVal, unbox to param type.
       Other sym/str keyed hashes: get returns the value type directly. */
    TyKind hval = ty_hash_val(ds_hash_type);
    Buf vb; memset(&vb, 0, sizeof vb);
    /* A hash whose keys are of any class (`{ :a => 1, 1 => 2 }`) takes its
       key boxed: a bare sp_sym is no sp_RbVal, and the C compiler refused
       the call. */
    char key[160];
    snprintf(key, sizeof key, ty_hash_key(ds_hash_type) == TY_POLY ?
             "sp_box_sym(sp_sym_intern(\"%s\"))" : "sp_sym_intern(\"%s\")", m->pnames[i]);
    char get_expr[256];
    snprintf(get_expr, sizeof get_expr, "sp_%sHash_get(_t%d, %s)", hn, ds_hash_tmp, key);
    if (hval == TY_POLY && oint_kind(pt) && !slot_is_oint(plv))
      buf_printf(&vb, "%s(%s)", pt == TY_INT ? "sp_poly_to_i" : "sp_poly_to_f", get_expr);   /* a plain slot */
    else if (hval == TY_POLY) emit_unbox_nilable_repr(c, repr_rendered(c, pt, pt_h), get_expr, &vb);
    else buf_puts(&vb, get_expr);
    /* An optional keyword param (one with a default) whose key may be
       absent from the forwarded hash falls back to its default: a bare
       get returns nil and silently drops the callee's default value. */
    if (m->pdefault && m->pdefault[i] >= 0) {
      Buf db; memset(&db, 0, sizeof db);
      emit_conditional_default(c, m, i, &db);
      buf_printf(out, "(sp_%sHash_has_key(_t%d, %s) ? (%s) : (%s))",
                 hn, ds_hash_tmp, key,
                 vb.p ? vb.p : "", db.p ? db.p : default_value_from_compiler(c, pt));
      free(db.p);
    }
    else buf_puts(out, vb.p ? vb.p : "");
    free(vb.p);
  }
  else {
    /* Hash type unknown (no C-name), so the key can't be extracted; bind the
       param's declared default rather than the bare type-default, matching the
       key-absent fallback in the typed branch above. A String- or
       Integer-keyed hash (an empty `{}` types as one) holds no Symbol key to
       extract either: looking one up passed an sp_sym as its key, which the
       C compiler refused. */
    emit_arg_or_default(c, m, i, -1, out);
  }
}

/* See codegen_internal.h. */
int kwrest_any_key(Compiler *c, const Scope *m) {
  if (!m || m->kwrest_idx < 0 || m->kwrest_idx >= m->nparams || !m->pnames[m->kwrest_idx]) return 0;
  LocalVar *lv = scope_local((Scope *)m, m->pnames[m->kwrest_idx]);
  (void)c;
  return lv && lv->type == TY_POLY_POLY_HASH;
}

/* Collect the call's unbound keyword args -- literal pairs not naming an
   explicit keyword param, plus merged `**hash` sources -- into a fresh hash
   for the callee's `**kwrest` param, of the kind the parameter is: a
   SymPolyHash, or a PolyPolyHash keeping a String or other key where some
   call brings one (kwrest_any_key). Returns the hash temp id. Shared by
   emit_args_filled and emit_dispatch. */
int emit_kwrest_collect(Compiler *c, Scope *m, int kwh, int ds_hash_tmp,
                               TyKind ds_hash_type, int argsNode) {
  const NodeTable *nt = c->nt;
  int any = kwrest_any_key(c, m);
  const char *hk = any ? "PolyPoly" : "SymPoly";
  int krhash = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_%sHash *_t%d = sp_%sHash_new();\n", hk, krhash, hk);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", krhash);
  if (kwh >= 0) {
    int en3 = 0; const int *elems3 = nt_arr(nt, kwh, "elements", &en3);
    int splat_seen = 0, nsplat3 = 0, merged = kwh_merged(c, m, kwh);
    if (merged) {
      /* every source is already merged, in order, into the materialized
         hash, which takes any key where the rest does (emit_ds_hash_materialize) */
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_%sHash_update(_t%d, _t%d);\n", hk, krhash, ds_hash_tmp);
      splat_seen = 1;
    }
    for (int e3 = 0; e3 < en3 && !merged; e3++) {
      NodeKind ety3_k = nt_kind(nt, elems3[e3]);
      if (ety3_k == NK_AssocSplatNode) {
        nsplat3++;
        /* Forwarded `**hash`: merge its entries into the keyword-rest
           (later entries win, so order with literals is preserved). Only
           a symbol-keyed hash can flow into a keyword-rest parameter. */
        int inner3 = nt_ref(nt, elems3[e3], "value");
        if (inner3 < 0) {
          /* Anonymous `**`: merge the enclosing __anon_kwrest directly. */
          const char *akw = anon_kwrest_name(c, elems3[e3]);
          if (!akw) continue;
          splat_seen = 1;
          emit_indent(g_pre, g_indent);
          if (any && anon_kwrest_type(c, elems3[e3]) != TY_POLY_POLY_HASH)
            buf_printf(g_pre, "sp_kw_merge_any(_t%d, sp_box_obj(lv_%s, SP_BUILTIN_SYM_POLY_HASH));\n",
                       krhash, rename_local(akw));
          else buf_printf(g_pre, "sp_%sHash_update(_t%d, lv_%s);\n", hk, krhash, rename_local(akw));
          continue;
        }
        TyKind sty = repr_as_ty(c, inner3);
        /* `**{}` carries no keywords */
        { int nsrc = -1;
          if (sty == TY_UNKNOWN && nt_kind(nt, inner3) == NK_HashNode) nt_arr(nt, inner3, "elements", &nsrc);
          if (nsrc == 0) { splat_seen = 1; continue; } }
        /* `**nil` carries no keywords, and a first operand of another
           class already raised where emit_ds_hash_materialize evaluated it */
        const char *bad3 = kw_splat_bad_cls(c, sty);
        if (sty == TY_NIL && nsplat3 > 1 && nt_kind(nt, inner3) != NK_NilNode) {
          /* a later operand answering nil still runs */
          Buf hb; memset(&hb, 0, sizeof hb);
          emit_expr(c, inner3, &hb);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "(void)(%s);\n", hb.p ? hb.p : "0");
          free(hb.p);
        }
        if (bad3 && nsplat3 > 1) {
          /* a later operand of another class raises where it stands */
          emit_kw_splat_bad_operand(c, inner3);
        }
        if (sty == TY_NIL || bad3) continue;
        const char *shn = ty_hash_cname(sty);
        if (sty == TY_POLY || (shn && !sp_streq(shn, any ? "PolyPoly" : "SymPoly"))) {
          /* A Hash only known at run time (a value read out of a poly-valued
             hash), or of another kind: its entries are merged by a runtime
             walk, which into a rest of any key keeps every key. */
          Buf pb; memset(&pb, 0, sizeof pb);
          if (!splat_seen && ds_hash_tmp >= 0 && ds_hash_type == sty) {
            char tn[32]; snprintf(tn, sizeof tn, "_t%d", ds_hash_tmp);
            emit_boxed_text(c, sty, tn, &pb);
          }
          else emit_boxed(c, inner3, &pb);
          splat_seen = 1;
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "%s(_t%d, %s);\n", any ? "sp_kw_merge_any" : "sp_kwrest_merge_poly",
                     krhash, pb.p ? pb.p : "sp_box_nil()");
          free(pb.p);
          continue;
        }
        if (!shn || !sp_streq(shn, any ? "PolyPoly" : "SymPoly")) {
          unsupported(c, argsNode, "double-splat forward of a non-symbol-keyed hash into a keyword-rest parameter");
          continue;
        }
        int src;
        if (nsplat3 == 1 && ds_hash_tmp >= 0) {
          /* Reuse the first splat's materialized temp -- only for the first
             splat itself: a `**nil` ahead of this one materialized an empty
             stand-in there, which is not this operand. It is declared with
             ds_hash_type's C type, so it must be SymPoly to flow into
             sp_SymPolyHash_update (the inner3 check above guarantees this
             for the matching first splat; assert it explicitly so the
             type-punned reuse can't silently emit a mismatched pointer). */
          const char *dshn = ty_hash_cname(ds_hash_type);
          if (!dshn || !sp_streq(dshn, hk)) {
            unsupported(c, argsNode, "double-splat forward of a non-symbol-keyed hash into a keyword-rest parameter");
            continue;
          }
          src = ds_hash_tmp;  /* first splat already materialized above */
        }
        else {
          src = ++g_tmp;
          /* Render into a side buffer first: a hash LITERAL (`**{ ... }`) drains
             its own construction into g_pre, which must land before -- not
             inside -- this temp's declaration line (see emit_ds_hash_materialize). */
          Buf hb; memset(&hb, 0, sizeof hb);
          emit_expr(c, inner3, &hb);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "sp_%sHash *_t%d = %s;\n", hk, src, hb.p ? hb.p : "");
          free(hb.p);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", src);
        }
        splat_seen = 1;
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_%sHash_update(_t%d, _t%d);\n", hk, krhash, src);
        continue;
      }
      int key3 = nt_ref(nt, elems3[e3], "key");
      int val3 = nt_ref(nt, elems3[e3], "value");
      if (key3 < 0 || val3 < 0) continue;
      NodeKind kty3_k = nt_kind(nt, key3);
      const char *kname3 = (kty3_k == NK_SymbolNode) ? nt_str(nt, key3, "value") : NULL;
      if (!kname3 && (any || kw_key_computed(nt, key3))) {
        /* a computed key: its pair joins the rest under the Symbol it
           answers, key first, as it runs; into a rest of any key, under
           whatever it answers, as a String or other literal key does */
        int kt = ++g_tmp;
        Buf kb, vb3c;
        memset(&kb, 0, sizeof kb);
        memset(&vb3c, 0, sizeof vb3c);
        emit_boxed(c, key3, &kb);
        emit_indent(g_pre, g_indent);
        emit_root_rbval(g_pre, kt, kb.p, "\n");
        emit_boxed(c, val3, &vb3c);
        emit_indent(g_pre, g_indent);
        if (any) buf_printf(g_pre, "sp_PolyPolyHash_set(_t%d, _t%d, %s);\n",
                            krhash, kt, vb3c.p ? vb3c.p : "sp_box_nil()");
        else buf_printf(g_pre, "sp_SymPolyHash_set(_t%d, sp_poly_hkey_sym(_t%d), %s);\n",
                        krhash, kt, vb3c.p ? vb3c.p : "sp_box_nil()");
        free(kb.p); free(vb3c.p);
        /* a key it answers that a keyword takes leaves the rest below */
        if (kw_key_computed(nt, key3)) splat_seen = 1;
        continue;
      }
      if (!kname3) continue;
      /* A literal `k: v` whose name is an explicit keyword param is bound
         to that param, not the keyword-rest. A positional param of the
         same name does not consume it. */
      if (callee_has_kwarg(c, m, kname3)) continue;
      if (kwh_elem_dropped(nt, kwh, e3)) { emit_dropped_value(c, val3, g_pre); continue; }
      /* Render the boxed value into a side buffer first: an Array/Hash literal
         value drains its own construction (`_tN = ..._new(); push...`) into
         g_pre, which must land BEFORE -- not inside -- the set line (#3111). */
      Buf vb3; memset(&vb3, 0, sizeof vb3);
      emit_boxed(c, val3, &vb3);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, any ? "sp_PolyPolyHash_set(_t%d, sp_box_sym(sp_sym_intern(\"%s\")), %s);\n"
                            : "sp_SymPolyHash_set(_t%d, sp_sym_intern(\"%s\"), %s);\n",
                 krhash, kname3, vb3.p ? vb3.p : "sp_box_nil()");
      free(vb3.p);
    }
    /* Keys merged from a `**hash` that name an explicit keyword param are
       consumed by that param, so drop them from the keyword-rest. Only
       keyword params consume keys -- a positional param of the same name
       leaves its key in the rest. */
    if (splat_seen && m->def_node >= 0) {
      int dpn = nt_ref(nt, m->def_node, "parameters");
      int kpn = 0; const int *kwps = dpn >= 0 ? nt_arr(nt, dpn, "keywords", &kpn) : NULL;
      for (int kk = 0; kk < kpn; kk++) {
        const char *kpname = nt_str(nt, kwps[kk], "name");
        if (!kpname) continue;
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, any ? "sp_PolyPolyHash_delete(_t%d, sp_box_sym(sp_sym_intern(\"%s\")));\n"
                              : "sp_SymPolyHash_delete(_t%d, sp_sym_intern(\"%s\"));\n",
                   krhash, kpname);
      }
    }
  }
  return krhash;
}


/* True if the subtree at `id` reads a local variable named `name`. */
int subtree_reads_local(const NodeTable *nt, int id, const char *name) {
  if (id < 0 || !name) return 0;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NONE) return 0;
  if (k == NK_LocalVariableReadNode) {
    const char *n = nt_str(nt, id, "name");
    if (n && sp_streq(n, name)) return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, id); nt_child_next(nt, &ci, &ch); )
    if (subtree_reads_local(nt, ch, name)) return 1;
  return 0;
}

/* Parameter i of m bound ahead of the call from `val` (its C text), for a
   method whose default reads an earlier parameter: into `_pd<uid>_<i>`, and
   renamed to it, AFTER the binding, so only a later default reads it. What
   the call passes for it goes to `name`. */
/* Does subtree n set up a rescue (a begin with a rescue or an ensure, a
   modifier rescue), whose setjmp a local written in it has to survive? */
static int pd_subtree_rescues(const NodeTable *nt, int n, int depth) {
  if (n < 0 || depth > 64) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_RescueModifierNode) return 1;
  if (k == NK_BeginNode && (nt_ref(nt, n, "rescue_clause") >= 0 || nt_ref(nt, n, "ensure_clause") >= 0)) return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (pd_subtree_rescues(nt, ch, depth + 1)) return 1;
  return 0;
}
void emit_pd_param_bind(Compiler *c, Scope *m, int i, int uid, const char *val, char *name, size_t cap) {
  LocalVar *plv = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
  Repr pr = plv ? repr_of_slot(c, plv) : (Repr){ .as_ty = TY_POLY };
  TyKind pt = pr.as_ty; int pt_h = pr.handle;
  char uniq[48];
  snprintf(uniq, sizeof uniq, "_pd%d_%d", uid, i);
  emit_indent(g_pre, g_indent);
  /* a later default with a rescue writes this temp under its setjmp
     (`v = begin n += 1; ...; rescue; retry; end`): a plain local reads
     back its value from before the raise, and the retry never ends
     (#8320) */
  int vol = 0;
  for (int j = i + 1; j < m->nparams && !vol; j++)
    vol = m->pdefault && pd_subtree_rescues(c->nt, m->pdefault[j], 0);
  /* the parameter's own slot type (an oint slot included) */
  if (plv && oint_kind(pt) && slot_is_oint(plv)) buf_printf(g_pre, "%s%s", vol ? "volatile " : "", oint_ctype(pt));
  else emit_local_repr_ctype(c, pr, vol, g_pre);
  buf_printf(g_pre, " lv_%s = %s;\n", uniq, val ? val : default_value_from_compiler(c, pt));
  if (needs_root(pt)) {
    char vn[64]; snprintf(vn, sizeof vn, "lv_%s", uniq);
    emit_indent(g_pre, g_indent);
    emit_gc_root_var_h(c, pt, pt_h, vn, g_pre);
    buf_puts(g_pre, "\n");
  }
  /* A String Range is a by-value pair of Strings. A later argument or
     default can collect while this named copy is their only root. */
  else if (pt == TY_STR_RANGE) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT_SRANGE(lv_%s);\n", uniq);
  }
  emit_pd_cell_alias(c, plv, uniq);
  /* Register the rename AFTER emitting temp i so param i+1's default reads
     it (rename_local rewrites the callee param name to the temp). */
  if (m->pnames[i]) {
    ren_push(m->pnames[i], "%s", uniq);
  }
  snprintf(name, cap, "lv_%s", uniq);
}

/* After every parameter of m is bound (emit_pd_param_bind, uid): a
   parameter a closure captures lives in its cell once a default has run,
   which a later default may have written (`b = (-> { a = 7 }.call)`), so
   the call passes the alias, which takes the cell's value. names[i] is
   parameter i's bound name. */
void emit_pd_cell_copyback(Compiler *c, Scope *m, int uid, char names[][64]) {
  for (int i = 0; i < m->nparams && i < 64; i++) {
    LocalVar *cp = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
    if (!cp || !cp->is_cell) continue;
    for (int j = i + 1; j < m->nparams; j++)
      if (m->pdefault && m->pdefault[j] >= 0 && subtree_writes_var(c, m->pdefault[j], m->pnames[i], VW_LOCAL)) {
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "%s = %s*_cell__pd%d_%d;\n", names[i],
                   cp->type == TY_PROC ? "(sp_Proc *)(uintptr_t)" : "", uid, i);
        break;
      }
  }
}

/* True if some parameter's default expression references an EARLIER parameter
   (reads or assigns it: `b = (a = 4)`). Ruby evaluates defaults left-to-right in the callee where earlier params are
   already bound; spinel fills defaults at the call site, where those bindings
   are absent, so such a default needs the sibling-binding path below. */
int default_refs_earlier_param_at(Compiler *c, Scope *m, int i) {
  if (!m->pnames || !m->pdefault || m->pdefault[i] < 0) return 0;
  for (int j = 0; j < i; j++)
    if (m->pnames[j] && (subtree_reads_local(c->nt, m->pdefault[i], m->pnames[j]) ||
                         subtree_writes_var(c, m->pdefault[i], m->pnames[j], VW_LOCAL)))
      return 1;
  return 0;
}

int default_refs_earlier_param(Compiler *c, Scope *m) {
  if (!m->pnames) return 0;
  for (int i = 1; i < m->nparams; i++)
    if (default_refs_earlier_param_at(c, m, i)) return 1;
  return 0;
}

static void emit_argument_error(const char *msg);
/* Convert ** where it stands. Both the keyword Hash and any parameter
   binding that reads the operand must see the same converted value. */
static void emit_arg_spread(Compiler *c, int v) {
  Repr vr = repr_of(c, v);
  TyKind t = vr.as_ty;
  if (vr.kind == RK_BOXED) {
    /* converted into the temp the binding reads, which merges the Hash
       (or nil) it holds: converted apart, the binding converted the
       operand again and a #to_hash ran twice */
    if (!arg_ran_first(v, 0)) emit_arg_temp(c, v);
    for (int o = g_argov.n - 1; o >= 0; o--)
      if (g_argov.node[o] == v) { emit_kw_splat_conv_temp(c, g_argov.text[o]); break; }
  }
  else if (kw_splat_bad_cls(c, t)) emit_kw_splat_bad_operand(c, v);
}

/* A dynamic call can use the whole keyword Hash or bind the individual
   arguments. Keep each operand as the literal encounters it. */
void emit_kw_arg_first(Compiler *c, int elem, int snapshot) {
  const NodeTable *nt = c->nt;
  int v = nt_ref(nt, elem, "value");
  int key = kw_operand_key(nt, elem);
  if (key >= 0) emit_arg_first(c, key, 1, g_pre);
  if (v < 0) return;
  int start = g_argov.n;
  emit_arg_first(c, v, 1, g_pre);
  if (nt_kind(nt, elem) != NK_AssocSplatNode) return;
  if (view_copied(v)) return;
  emit_arg_spread(c, v);
  /* A later expression can mutate the source before an initializer binds
     it. Copy the storage without calling a subclass's initialize_copy. */
  int t = ran_first_temp_of(v);
  if (!snapshot || t < 0) return;
  Repr r = repr_of(c, v);
  if (r.kind != RK_BOXED && !ty_is_hash(r.as_ty)) return;
  char name[24]; snprintf(name, sizeof name, "_t%d", t);
  t = spread_copy_temp(c, v, start, name);
  view_mark_copied(v, start);
  if (r.kind == RK_BOXED)
    buf_printf(g_pre, "if (_t%d.tag != SP_TAG_NIL) _t%d = sp_box_obj(sp_poly_hash_merge(_t%d, sp_box_nil()), SP_BUILTIN_POLY_POLY_HASH);\n",
               t, t, t);
  else
    buf_printf(g_pre, "if (_t%d) _t%d = sp_%sHash_dup(_t%d);\n", t, t, ty_hash_cname(r.as_ty), t);
}

/* A parameter binder can read a keyword's value directly. Hold every
   operand in source order, including a pure read that may raise. */
void emit_keyword_operands(Compiler *c, int kwh, int followed_by_block) {
  int n = 0;
  const int *el = nt_arr(c->nt, kwh, "elements", &n);
  for (int j = 0; j < n; j++) emit_kw_arg_first(c, el[j], j + 1 < n || followed_by_block);
}

void emit_args_run_before(Compiler *c, const int *argv, int argc, int block) {
  for (int i = 0; i < argc - 1; i++) emit_arg_first(c, argv[i], 1, g_pre);
  emit_held_keyword_hash(c, argv[argc - 1], block);
}

/* May the value of argument v raise: it holds a call, a constant that names nothing the program has, or anything
   subtree_may_raise finds? */
static NtWalkAction arg_may_raise_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  Compiler *c = ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_CallNode) return NT_WALK_STOP;
  if (nt_is_const_ref_kind(k) && const_node_class_index(c, id) < 0 && (!comp_const_at(c, id) || comp_const_undefined(c, id))) return NT_WALK_STOP;
  return NT_WALK_CONTINUE;
}
int arg_may_raise(Compiler *c, int v) {
  return nt_walk_preorder(c->nt, v, arg_may_raise_cb, c) || subtree_may_raise(c, v);
}
/* See codegen_internal.h. CRuby evaluates every argument before the callee
   refuses them or judges a keyword, and converts each `**` operand where it
   stands, so its TypeError comes ahead of the values after it and of any
   count: `def m` called `m("s" => 1, **true)` is no implicit conversion of
   true, and `m(**h, **1, **src)` never runs src. Each value runs into the
   temp its uses read (emit_args_in_source_order). */
static void args_run(Compiler *c, const int *argv, int argc, int raising) {
  int nv = 0; char *ds = NULL;
  int *vals = source_values(c->nt, argv, argc, &nv, &ds);
  for (int i = 0; i < nv; i++) {
    emit_arg_first(c, vals[i], raising && arg_may_raise(c, vals[i]) ? 2 : value_rebound(c, vals, ds, nv, i, NULL, 0), g_pre);
    if (ds[i] == 1) emit_arg_spread(c, vals[i]);
  }
  free(vals); free(ds);
}
void emit_args_run(Compiler *c, const int *argv, int argc) { args_run(c, argv, argc, 0); }
/* ...and those that only may raise, ahead of a raise of the call's own */
void emit_args_run_raising(Compiler *c, const int *argv, int argc) { args_run(c, argv, argc, 1); }
/* Inject a runtime ArgumentError ahead of the call statement: the raise
   fires exactly when the bad call would run (dead code stays silent, like
   CRuby), once the call's arguments `argv` have run, and the argument slots
   still fill with their compat pads below, reading what ran. */
static void args_raise(Compiler *c, const int *argv, int argc, const char *fmt, ...) {
  char msg[512];
  va_list ap; va_start(ap, fmt);
  vsnprintf(msg, sizeof msg, fmt, ap);
  va_end(ap);
  emit_args_run(c, argv, argc);
  emit_argument_error(msg);
}
/* The raise of that ArgumentError, its arguments already run. */
static void emit_argument_error(const char *msg) {
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "sp_raise_cls(\"ArgumentError\", ");
  emit_c_str(g_pre, msg);
  buf_puts(g_pre, ");\n");
}

/* The keyword decisions of a call into `m`, taken once: every binder read
   them off the hash on its own, each by a different subset of the rules, so
   a `**` beside the positionals was counted by one and not another, a String
   key was never checked, and a rest or a `**kwrest` beside a required
   keyword stood the missing-keyword check down.

   What the hash is comes first. A callee that declares a keyword or a
   `**kwrest` takes it as keywords, whatever its keys and whatever
   its `**` operands hold: it never counts as a positional, so `def r(a, k:)`
   called `r(**{k: 5})` is short a positional. A `**nil` callee refuses it.
   Any other callee takes it as one more positional Hash, which counts one
   when a literal key is in it and, made of `**` spreads alone, one only when
   the run time finds a key in it (`f(1, **{})` is `f(1)`).

   Then the keywords the call gets wrong in a way known here, for a callee
   declaring keywords: each required keyword no literal key names, when no
   `**` may name it (the run time checks those that may, emit_ds_kwarg_check),
   and, without a `**kwrest`, each literal key no keyword parameter takes --
   a String one as much as a Symbol: `def f(a, k: 0)` called `f(1, "s" => 1)`
   is `unknown keyword: "s"`. A key written twice is named once, where it
   first stands; a computed key is the run time's (`computed`). */
/* An empty plan for keyword hash `kwh`. Its name lists are strings (and
   unknown_el is read up to nunknown), so only their first byte is cleared:
   a layout is asked for every call into every candidate, and clearing the
   whole of both lists every time was most of what a plain call cost. */
static void kw_plan_clear(KwPlan *P, int kwh) {
  P->kwh = kwh; P->role = KWH_NONE; P->count = KWC_NONE;
  P->literal = P->spread = P->computed = 0;
  P->nmissing = P->nunknown = 0;
  P->missing[0] = P->unknown[0] = P->first_sym[0] = '\0';
  P->args_first = 0;
}
void kw_plan(Compiler *c, Scope *m, int kwh, KwPlan *P) {
  const NodeTable *nt = c->nt;
  kw_plan_clear(P, kwh);
  if (!m) return;
  int en = 0; const int *el = kwh >= 0 ? nt_arr(nt, kwh, "elements", &en) : NULL;
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, el[e]) == NK_AssocSplatNode) {
      P->spread = 1;
      /* a `**` whose conversion may refuse it: `**true`, or a value only the
         run time knows */
      int v = nt_ref(nt, el[e], "value");
      Repr vr = repr_of(c, v);
      TyKind t = vr.as_ty;
      if (v >= 0 && (vr.kind == RK_BOXED || kw_splat_bad_cls(c, t))) P->args_first = 1;
      continue;
    }
    P->literal = 1;
    int key = nt_ref(nt, el[e], "key");
    if (key >= 0 && nt_kind(nt, key) != NK_SymbolNode && nt_kind(nt, key) != NK_StringNode) P->computed = 1;
  }
  scope_param_shape(c, m);
  int pn = m->ps_pn;
  int declares = callee_declares_kwargs(c, m);
  /* CRuby runs every argument before it converts a `**` or judges a
     keyword: when the run time does either, the arguments run first, in
     source order, and the check reads what they left (emit_ds_kwarg_check
     ran ahead of the positionals and the literal values after the `**`) */
  if (P->spread && declares) P->args_first = 1;
  if (kwh < 0) P->role = KWH_NONE;
  else if (scope_refuses_keywords(c, m)) P->role = KWH_REFUSED;
  else if (declares || m->kwrest_idx >= 0) P->role = KWH_KEYWORDS;
  else {
    P->role = KWH_POSITIONAL;
    P->count = P->literal ? KWC_ONE : KWC_NONEMPTY;
  }
  if (!declares) return;
  int kn = 0; const int *kws = nt_arr(nt, pn, "keywords", &kn);
  /* a `**` or a computed key may name any keyword: which are missing is
     the run time's (emit_ds_kwarg_check, on the hash they merge into) */
  for (int i = 0; i < kn && !P->spread && !P->computed; i++) {
    NodeKind kk = nt_kind(nt, kws[i]);
    const char *kpn = nt_str(nt, kws[i], "name");
    if (kk != NK_RequiredKeywordParameterNode || !kpn || kwh_lookup(nt, kwh, kpn) >= 0) continue;
    char iv[300];
    kw_key_inspect(kpn, 1, iv, sizeof iv);
    kw_names_add(P->missing, sizeof P->missing, &P->nmissing, iv);
  }
  if (m->kwrest_idx >= 0) return;
  for (int e = 0; e < en; e++) {
    int key = nt_ref(nt, el[e], "key");
    int is_sym = key >= 0 && nt_kind(nt, key) == NK_SymbolNode;
    int is_str = key >= 0 && nt_kind(nt, key) == NK_StringNode;
    const char *kn = is_sym ? nt_str(nt, key, "value") : is_str ? nt_str(nt, key, "content") : NULL;
    if (!kn) continue;
    /* a key names a keyword parameter or nothing: a positional parameter of
       the same name does not take it (`def f(x, k: 1)` called `f(1, x: 2)`
       is "unknown keyword: :x") */
    if (is_sym && callee_param_is_declared_kwarg(c, m, kn)) continue;
    int dup = 0;
    for (int e2 = 0; e2 < e && !dup; e2++) {
      int k2 = nt_ref(nt, el[e2], "key");
      const char *n2 = k2 >= 0 && nt_kind(nt, k2) == nt_kind(nt, key)
                         ? nt_str(nt, k2, is_sym ? "value" : "content") : NULL;
      dup = n2 && sp_streq(n2, kn);
    }
    if (dup) continue;
    char iv[300];
    kw_key_inspect(kn, is_sym, iv, sizeof iv);
    if (is_sym && !P->first_sym[0]) snprintf(P->first_sym, sizeof P->first_sym, "%s", iv);
    if (P->nunknown < 32) P->unknown_el[P->nunknown] = e;
    kw_names_add(P->unknown, sizeof P->unknown, &P->nunknown, iv);
  }
}

/* The keyword error a plan finds here, in CRuby's order -- a missing
   keyword ahead of an unknown one -- into `msg`; 0 when it finds none. A
   literal key no keyword takes beside a `**` is the run time's to name, with
   the keys the `**` brings (emit_ds_kwarg_check). */
int kw_plan_error(const KwPlan *P, char *msg, size_t n) {
  if (P->nmissing) {
    kw_error_message(msg, n, "missing", P->nmissing, P->missing);
    return 1;
  }
  if (!P->nunknown || P->spread) return 0;
  if (!P->computed) kw_error_message(msg, n, "unknown", P->nunknown, P->unknown);
  else if (P->first_sym[0]) kw_error_message(msg, n, "unknown", 1, P->first_sym);
  else return 0;
  return 1;
}

/* The `unknown keyword` raise for a call's keyword hash, the last of its
   arguments `argv`, into `m`, once those have run: the plan's (kw_plan). A
   call that is INLINED walks the parameters looking for keys rather than the
   keys looking for parameters, so a key nobody claimed was never read: the
   DNS-rebinding pin `Net::HTTP.start(..., ipaddr: ip)` carries went out with
   the keyword silently gone (#4419). CRuby names every such key once, in the
   order the hash first holds it; beside a key only the run time knows, the
   first unknown Symbol alone is named here. Returns 1 when it raised. */
int emit_unknown_kwarg_raise(Compiler *c, Scope *m, const int *argv, int argc) {
  const NodeTable *nt = c->nt;
  int kwh = nt_argv_kwh(nt, argv, argc);
  KwPlan P;
  kw_plan(c, m, kwh, &P);
  P.nmissing = 0;
  char msg[600];
  if (!kw_plan_error(&P, msg, sizeof msg)) return 0;
  args_raise(c, argv, argc, "%s", msg);
  return 1;
}

/* 1 when m's first parameter is the receiver slot of an Enumerable copy
   (desugar_builtins' `__enum_<name>__<k>`, enum_bi on its def): the call
   rewritten onto the copy passes its receiver there. It is judged as a
   required positional, and left out of the count CRuby reports, which is
   the method's own: `[5].pick(*[])` against `def pick(i, j = 0)` is
   "given 0, expected 1..2". */
static int arity_recv_slot(Compiler *c, const Scope *m) {
  return m && m->def_node >= 0 && nt_int(c->nt, m->def_node, "enum_bi", -1) >= 0 &&
         m->nparams > 0 && is_reopen_self_name(m->pnames[0]);
}

/* 1 when m is the method `define_method(:m, :sym.to_proc)` (or `&:sym`)
   defines, as a call or the def desugar_define_method_keywords makes of it
   (sym_proc_method): its parameters are the proc's, `|recv, *args|` or
   `|_spx|`, and its call is judged as the proc's, refusing no argument by
   saying no receiver was given (emit_lambda_arity_check's words) */
static int method_is_sym_proc(Compiler *c, const Scope *m) {
  const NodeTable *nt = c->nt;
  int d = m ? m->def_node : -1;
  if (d < 0) return 0;
  int b = nt_kind(nt, d) == NK_CallNode ? nt_ref(nt, d, "block") : -1;
  return nt_int(nt, d, "sym_proc_method", 0) ||
         (nt_kind(nt, b) == NK_BlockNode && nt_int(nt, b, "sym_proc_block", 0));
}

/* The positional count a rest-parameter method requires, when a call that
   supplies fewer is judged: the parameters without a default, the rest and
   any keyword left out. -1 when it is not judged -- no rest, a keyword or
   keyword-rest parameter (those bind by other rules), a synthesized
   parameter (but a Symbol's proc's, method_is_sym_proc) or scope. One rule
   for the raise in emit_args_filled and for a dispatch that lists
   candidates by what the call's count allows, so a candidate the raise
   would refuse is never emitted as an arm (#3520). */
static int rest_shortfall_required(Compiler *c, Scope *m) {
  if (m->rest_idx < 0 || m->kwrest_idx >= 0 || m->cs_synth) return -1;
  int rs = arity_recv_slot(c, m), nreq = rs, sp = method_is_sym_proc(c, m);
  for (int i = rs; i < m->nparams; i++) {
    if (i == m->rest_idx) continue;
    if (!m->pnames[i] || (!sp && scope_param_synthesized(c, m, i)) ||
        callee_has_kwarg(c, m, m->pnames[i])) return -1;
    if (!m->pdefault || m->pdefault[i] < 0) nreq++;
  }
  return nreq;
}

/* The positional count a rest target requires of a call, or -1 when it is
   not judged: rest_shortfall_required, and for a callee taking keywords,
   whose hash is never a positional (kw_plan), its positionals without a
   default -- where the keyword parameters stood the check down. */
static int rest_required_for(Compiler *c, Scope *m) {
  int r = rest_shortfall_required(c, m);
  if (r >= 0 || m->rest_idx < 0 || m->cs_synth) return r;
  if (!callee_declares_kwargs(c, m) && m->kwrest_idx < 0) return -1;
  for (int i = 0; i < m->nparams; i++)
    if (!m->pnames[i] || scope_param_synthesized(c, m, i)) return -1;
  int req = 0, tot = 0;
  positional_arity(c, m, &req, &tot);
  return req;
}

/* Conditional dispatchers forward real arguments, but can still answer
   no method. */
static int arity_conditional_dispatch(Compiler *c, const Scope *m) {
  return m && m->def_node >= 0 && nt_int(c->nt, m->def_node, "cond_lone_disp", 0);
}

/* Does m take its call's arguments one for one, its synthesized parameter
   names notwithstanding: a version entry, which forwards them to versions
   that all take the same count; a conditional dispatcher; the method behind
   a guard's copies (Scope.super_behind), which takes the builtin's
   parameters as CRuby lists them; a Symbol's proc's method. One rule for the
   static count (arity_unjudged) and a dispatch's (dispatch_count_judged). */
static int params_are_call_args(Compiler *c, const Scope *m) {
  return m->entry || m->super_behind || arity_conditional_dispatch(c, m) || method_is_sym_proc(c, m);
}

/* A method only the run time tells is there -- a conditional dispatcher, by
   its selector, or a version entry, by its versions' cells and what its
   else arm finds (emit_count_guard_test) -- raises a count error only where
   the call reaches a method, as CRuby finds the method before it counts
   the arguments; otherwise its missing-method arm runs instead, as a
   private face twin's arm of a private version does. Prefix only the check, after
   argument evaluation: putting the binding inside this guard would leave its
   held argument temps out of scope. Whether it guarded the check: the call
   after it then still runs where no method is live. A check of no program
   method (m NULL: a super into a builtin's) is never guarded. */
static int emit_arity_presence(Compiler *c, const Scope *m) {
  Buf live = {0};
  int guarded = m && emit_count_guard_test(c, (int)(m - c->scopes), &live);
  if (guarded) buf_printf(g_pre, "if (%s) ", live.p);
  free(live.p);
  return guarded;
}

/* The count check of a call whose positional count only the run time knows
   (a splat, a gather), the C expression `given`, against `m`'s positional
   parameters -- keywords apart, and named in the message as CRuby names
   them. */
static int bam_variadic_kernel(const Compiler *c, const Scope *m);
static void emit_positional_count_check(Compiler *c, Scope *m, const char *given) {
  int pos_required = 0, pos_params = 0;
  positional_arity(c, m, &pos_required, &pos_params);
  char kw[256];
  scope_arity_kw_suffix(c, m, kw, sizeof kw);
  emit_indent(g_pre, g_indent);
  /* no upper bound where the static count has none: a rest, or a Kernel
     wrapper whose builtin takes any count (bam_variadic_kernel) */
  int unbounded = m && (m->rest_idx >= 0 || bam_variadic_kernel(c, m));
  emit_arity_presence(c, m);
  /* (an Enumerable copy's receiver slot is in `given` and in the
     parameters, and out of the count CRuby reports) */
  int rs = arity_recv_slot(c, m);
  char gs[SP_NAMES_BUF];
  snprintf(gs, sizeof gs, rs ? "(%s) - 1" : "%s", given);
  if (method_is_sym_proc(c, m))
    buf_printf(g_pre, "if ((%s) == 0) sp_raise_cls(\"ArgumentError\", \"no receiver given\");\n", given);
  emit_arity_check(g_pre, gs, pos_required - rs, unbounded ? -1 : pos_params - rs, kw);
  buf_puts(g_pre, ";\n");
}

/* True when `m` is a synthesized receiverless Kernel wrapper
   (`method(:puts)`) whose builtin takes a variable or optional count. The
   wrapper declares as many parameters as its call sites agree on (one when
   they do not: analyze.c, bam_call_argc), so it cannot express the
   builtin's real arity; a call with more arguments than that is truncated
   rather than raising ArgumentError, matching the behavior before #4395;
   the UB fix (a zero-argument call reads an undefined register) still raises
   on the shortfall. */
static int bam_variadic_kernel(const Compiler *c, const Scope *m) {
  const NodeTable *nt = c->nt;
  if (!bam_kernel_wrapper(c, m->idx) || m->body < 0) return 0;
  int bn = 0;
  const int *bb = nt_arr(nt, m->body, "body", &bn);
  if (bn < 1 || !bb || nt_kind(nt, bb[0]) != NK_CallNode) return 0;
  if (nt_ref(nt, bb[0], "receiver") >= 0) return 0;   /* (Kernel's own call, where the program defines the name) */
  const char *nm = nt_str(nt, bb[0], "name");
  if (!nm) return 0;
  return sp_streq(nm, "puts") || sp_streq(nm, "print") || sp_streq(nm, "p") ||
         sp_streq(nm, "pp") || sp_streq(nm, "Rational") || sp_streq(nm, "Complex");
}

/* Does `m` take parameters that are not the call's arguments one for one,
   so no count of them can be judged: a synthesized scope, a `(...)`
   forwarder (it takes whatever its call passes on, through the parameters
   synthesized for its call sites), or any other synthesized (__-prefixed)
   parameter. A __bam_ wrapper's parameters are real call arguments here: a
   receiverless Kernel wrapper (`method(:String)`) has one, and only it
   reaches the binders that ask -- a receiver-bound wrapper's Method call
   goes through the object-bound path, whose self slot carries param[0], and
   the dispatch stands its own check down for it. Counting a receiverless
   wrapper's parameter as compiler plumbing skipped the arity check, so
   `method(:String).call` invoked it with a filled-in 0 instead of raising
   ArgumentError. One rule for the static count (emit_call_arity_check) and
   the counts a splat leaves to the run time (emit_splat_given_count,
   emit_unreached_splat_count), which judged such a scope's synthesized
   slots as if they were arguments. The synthesized parameters of a method
   that takes its call's arguments one for one (params_are_call_args) are
   judged. */
static int arity_unjudged(Compiler *c, Scope *m) {
  if (params_are_call_args(c, m)) return 0;
  if (m->cs_synth) return 1;
  for (int i = arity_recv_slot(c, m); i < m->nparams; i++)
    if (m->pnames[i] && scope_param_synthesized(c, m, i) && strncmp(m->pnames[i], "__bam_", 6) != 0) return 1;
  int pn = m->def_node >= 0 ? nt_ref(c->nt, m->def_node, "parameters") : -1;
  int kwr = pn >= 0 ? nt_ref(c->nt, pn, "keyword_rest") : -1;
  return kwr >= 0 && nt_kind(c->nt, kwr) == NK_ForwardingParameterNode;
}

/* A splat operand of a type that is no Array: nil, a number, or any object that converts by no to_a of its own (one
   that has one is an Array by now, desugar_splat_to_a). The runtime's splat makes its list, `[v]`, or [] for nil. */
int splat_operand_is_scalar(TyKind t) {
  return !ty_is_untyped(t) && t != TY_VOID && !ty_is_array(t) && !ty_is_hash(t);
}

/* The positional count of a call with a splat among its positionals, as
   the run time measures it, into `b`: each splat's length, one for each
   other positional, and the one a keyword hash adds that is a positional
   Hash with a literal key (kw_plan). */
static void emit_rt_positional_count(Compiler *c, const int *argv, int pos_argc, const KwPlan *P,
                                     Buf *b) {
  const NodeTable *nt = c->nt;
  int fixed = P->count == KWC_ONE;
  buf_puts(b, "(");
  for (int k = 0; argv && k < pos_argc; k++) {
    if (nt_kind(nt, argv[k]) == NK_BlockArgumentNode) continue;
    if (nt_kind(nt, argv[k]) != NK_SplatNode) { fixed++; continue; }
    int op = nt_ref(nt, argv[k], "expression");
    if (op < 0) {
      Buf ab; memset(&ab, 0, sizeof ab);
      if (emit_anon_rest_ref(c, argv[k], &ab)) buf_printf(b, "sp_PolyArray_length(%s) + ", ab.p);
      free(ab.p);
      continue;
    }
    buf_puts(b, "sp_PolyArray_length(");
    emit_splat_operand_array(c, op, b);
    buf_puts(b, ") + ");
  }
  buf_printf(b, "%d)", fixed);
}

/* A splat past every parameter of a callee without a rest binds nowhere,
   and no binder measured it: `def m(a)` called `m(1, *x)` ran with x's
   elements dropped, and `def n` called `n(*[], k: 1)` with the positional
   Hash too. Its count is judged here, the keyword hash counted as the plan
   says, once the arguments have run. */
void emit_unreached_splat_count(Compiler *c, Scope *m, const int *argv, int argc, int pos_argc,
                                const KwPlan *P) {
  if (arity_unjudged(c, m)) return;
  /* arguments the plan already ran first are not run again: a key or value
     that found no override slot free would repeat its effect */
  if (!P->args_first) emit_args_in_source_order(c, argv, argc, g_pre);
  Buf gb; memset(&gb, 0, sizeof gb);
  emit_rt_positional_count(c, argv, pos_argc, P, &gb);
  emit_positional_count_check(c, m, gb.p);
  free(gb.p);
}

/* See codegen_internal.h. */
int arity_count_error(Compiler *c, Scope *m, int given, char *msg, size_t n) {
  if (arity_unjudged(c, m)) return 0;
  int nfixed = 0, nreq = 0;
  for (int i = 0; i < m->nparams; i++) {
    /* Keyword parameters share pnames[] with the positional ones but are
       no positional slot: counting them let `def m(x, k: 1)` take `m(3, 4)`
       and bind the 4 nowhere. The rest is no slot either. */
    if (i == m->kwrest_idx || i == m->rest_idx || callee_param_is_declared_kwarg(c, m, m->pnames[i])) continue;
    nfixed++;
    if (!m->pdefault || m->pdefault[i] < 0) nreq++;
  }
  /* With a rest there is no upper bound: `def f(a, *r)` called bare ran the
     body with a padded a. */
  int over = m->rest_idx < 0 && given > nfixed && !bam_variadic_kernel(c, m);
  if (!over && given >= nreq) return 0;
  /* a Data's `new` hands its positionals to its own initialize as keywords
     (data_new_kw_class), and counts them against the members: more than
     that is Data's own count error */
  int dk = m->name && !m->is_cmethod && m->class_id >= 0 && is_initialize_name(m->name)
           ? data_new_kw_class(c, m->class_id, (int)(m - c->scopes), given) : -1;
  if (dk >= 0 && given > c->classes[dk].nmembers) {
    arity_message(msg, n, given, 0, c->classes[dk].nmembers, NULL);
    return 1;
  }
  if (given == 0 && method_is_sym_proc(c, m)) {
    snprintf(msg, n, "no receiver given");
    return 1;
  }
  /* CRuby names the callee's required keywords in every count error:
     `def h(x, k:)` called `h(k: 3)` is "(given 0, expected 1; required
     keyword: k)" */
  char kwsuf[256];
  scope_arity_kw_suffix(c, m, kwsuf, sizeof kwsuf);
  int rs = arity_recv_slot(c, m);
  arity_message(msg, n, given - rs, nreq - rs, m->rest_idx >= 0 ? -1 : nfixed - rs, kwsuf);
  return 1;
}

/* Arity / keyword validation, in CRuby's words, raised at RUNTIME just
   before the call would run (dead code stays silent, matching CRuby;
   the argument slots keep their compat pads), once every argument has run.
   CRuby's order: a `**nil` callee refuses keywords, then the positional
   count, then a missing keyword, then an unknown one. What the keyword hash
   is, what it adds to the count and which keywords the call gets wrong are
   the plan's (kw_plan). The count is judged here when it is known here: no
   splat among the positionals, and a hash that counts nothing or one; a
   synthesized scope or synthesized (__-prefixed, e.g. forwarding) params
   skip. A rest target has only its shortfall judged. A keyword error the plan finds after a splat is raised
   once the run time has judged the count, which CRuby judges first:
   `def m(k:)` called `m(*[])` is missing k, called `m(*[1])` given 1.
   One rule for the direct call (emit_args_filled), the instance dispatch
   (emit_dispatch) and the inlined yield path (emit_inline_call_x): the
   dispatch kept its own count, which took keyword parameters for positional
   slots and skipped every keyword hash, so `obj.m(3, 4)` against
   `def m(x, k: 1)` bound silently where `m(3, 4)` raised.
   call_arity_may_raise asks the same without emitting. 1 where the call
   surely raises; a count error guarded by the method's presence
   (emit_arity_presence) answers 0, as the call still runs where it is not. */
int emit_call_arity_check(Compiler *c, Scope *m, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  int kwh = -1;
  int pos_argc = argc;
  if (nt_argv_kwh(nt, argv, argc) >= 0) {
    kwh = argv[argc - 1];
    pos_argc = argc - 1;
  }
  int has_splat = nt_argv_has_splat(nt, argv, pos_argc);
  KwPlan P;
  kw_plan(c, m, kwh, &P);
  /* A `**nil` method refuses a keyword before it counts anything: a literal
     key here, `**` spreads when the run time finds a key in them. Either way
     the hash binds nowhere (kwh_consumed_by_kwparam). */
  if (P.role == KWH_REFUSED) {
    if (P.literal) { args_raise(c, argv, argc, "no keywords accepted"); return 1; }
    Buf kb; memset(&kb, 0, sizeof kb);
    emit_args_in_source_order(c, argv, argc, g_pre);
    if (emit_kwh_spread_arg(c, kwh, &kb)) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "if (sp_poly_length(%s) > 0) sp_raise_cls(\"ArgumentError\", \"no keywords accepted\");\n",
                 kb.p);
    }
    free(kb.p);
  }
  char msg[512];
  if (!has_splat && P.count != KWC_NONEMPTY) {
    /* A keyword hash that is keywords is no positional, `**` spreads among
       them too: `def r(a, k:)` called `r(**{k: 5})` is given 0. */
    if (arity_count_error(c, m, pos_argc + P.count, msg, sizeof msg)) {
      emit_args_run(c, argv, argc);
      int guarded = emit_arity_presence(c, m);
      emit_argument_error(msg);
      return !guarded;
    }
  }
  if (arity_unjudged(c, m)) return 0;
  if (!kw_plan_error(&P, msg, sizeof msg)) return 0;
  if (has_splat) {
    /* the count first, as the run time measures it, once the arguments
       have run */
    emit_args_run(c, argv, argc);
    Buf gb; memset(&gb, 0, sizeof gb);
    emit_rt_positional_count(c, argv, pos_argc, &P, &gb);
    emit_positional_count_check(c, m, gb.p);
    free(gb.p);
    emit_argument_error(msg);
    return 1;
  }
  args_raise(c, argv, argc, "%s", msg);
  return 1;
}

/* Does emit_call_arity_check raise for these arguments into `m`? Its
   questions in its order, asked without emitting: a `**nil` method given a
   keyword (a `**` spread's when the run time finds a key in it), a count it
   judges here, or a keyword error (after a splat, once the run time has
   judged the count). A positional count only the run time knows, past a
   splat or a `**` spread that may count, is not asked: emit_call_arity_check
   does not judge it either. A change to one is a change to the other. */
static int call_arity_may_raise(Compiler *c, Scope *m, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  int kwh = nt_argv_kwh(nt, argv, argc) >= 0 ? argv[argc - 1] : -1, pos_argc = kwh >= 0 ? argc - 1 : argc;
  KwPlan P;
  kw_plan(c, m, kwh, &P);
  if (P.role == KWH_REFUSED) return 1;
  char msg[512];
  if (!nt_argv_has_splat(nt, argv, pos_argc) && P.count != KWC_NONEMPTY &&
      arity_count_error(c, m, pos_argc + P.count, msg, sizeof msg)) return 1;
  return !arity_unjudged(c, m) && kw_plan_error(&P, msg, sizeof msg);
}

static int fwd_slot_base(Compiler *c, Scope *encl);

/* True when every non-forwarding call site naming `encl`'s user name passes
   the exact same positional count `fwd_base + nfwd` with no splat, so an
   excess forwarded count cannot come from a wider sibling call site. */
static int fwd_all_calls_exact(Compiler *c, const Scope *encl, int fwd_base, int nfwd) {
  const char *enm = encl ? comp_scope_user_name(encl) : NULL;
  if (!enm || !enm[0]) return 0;
  const NodeTable *nt = c->nt;
  int seen = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !sp_streq(cn, enm)) continue;
    int ac = 0;
    const int *av = call_args(nt, id, &ac);
    if (nt_argv_only_forwarding(nt, av, ac)) continue;
    int pos = nt_argv_kwh(nt, av, ac) >= 0 ? ac - 1 : ac;
    if (nt_argv_has_splat(nt, av, pos)) return 0;
    if (pos - fwd_base != nfwd) return 0;
    seen = 1;
  }
  return seen;
}

/* Arity error for a forwarding-only call `callee(...)` from `encl` into `m`,
   measured against `encl`'s forwarded positional slots. A shortfall
   (`nfwd < required`) can never be satisfied at run time; an excess raises
   only when every call site passes that exact count so a wider sibling call
   cannot reject a valid shorter one. */
static int fwd_arity_count_error(Compiler *c, Scope *m, int fwd_arg, char *msg, size_t n) {
  Scope *encl = comp_scope_of(c, fwd_arg);
  if (!m || !encl) return 0;
  int fwd_base = fwd_slot_base(c, encl);
  int pn = encl->def_node >= 0 ? nt_ref(c->nt, encl->def_node, "parameters") : -1;
  int kwr = pn >= 0 ? nt_ref(c->nt, pn, "keyword_rest") : -1;
  int nfwd = 0;
  if (kwr >= 0 && nt_kind(c->nt, kwr) == NK_ForwardingParameterNode) {
    for (int i = fwd_base; i < encl->nparams; i++)
      if (encl->pnames[i] && strncmp(encl->pnames[i], "__fwd_", 6) == 0) nfwd++;
  }
  else {
    nfwd = encl->nparams - fwd_base;
  }
  int nreq = 0, ntot = 0;
  positional_arity(c, m, &nreq, &ntot);
  int rs = arity_recv_slot(c, m);
  if (nfwd < nreq - rs) return arity_count_error(c, m, nfwd + rs, msg, n);
  if (m->rest_idx < 0 && nfwd > ntot - rs && fwd_all_calls_exact(c, encl, fwd_base, nfwd))
    return arity_count_error(c, m, nfwd + rs, msg, n);
  return 0;
}

/* See codegen_internal.h. Matches emit_call_arity_check's rules and order for
   errors known before run time; splats and `**` spreads that may fail
   conversion, refuse keywords at run time (KWH_REFUSED without a literal key),
   or count conditionally (KWC_NONEMPTY) leave the check to the selected arm's
   runtime path. A forwarding-only `...` call is judged against the enclosing
   scope's forwarded positional slots (fwd_arity_count_error). */
int call_static_arity_error(Compiler *c, Scope *m, int argc, const int *argv, char *msg, size_t n) {
  const NodeTable *nt = c->nt;
  if (!m) return 0;
  if (nt_argv_only_forwarding(nt, argv, argc))
    return fwd_arity_count_error(c, m, argv[0], msg, n);
  int kwh = nt_argv_kwh(nt, argv, argc) >= 0 ? argv[argc - 1] : -1;
  int pos_argc = kwh >= 0 ? argc - 1 : argc;
  int has_splat = nt_argv_has_splat(nt, argv, pos_argc);
  KwPlan P;
  kw_plan(c, m, kwh, &P);
  if (P.role == KWH_REFUSED) {
    if (!P.literal || P.args_first) return 0;
    snprintf(msg, n, "no keywords accepted");
    return 1;
  }
  if (!has_splat && !P.args_first && P.count != KWC_NONEMPTY &&
      arity_count_error(c, m, pos_argc + P.count, msg, n))
    return 1;
  if (!has_splat && !P.args_first && !arity_unjudged(c, m) && kw_plan_error(&P, msg, n))
    return 1;
  return 0;
}

/* The positional layout of one call into one callee: which argument, splat
   element or gathered element each positional parameter takes, decided once
   and read by every binder that walks the parameters (emit_args_filled,
   emit_dispatch, the inlined yielding method and initialize). Each of them
   decided it on its own, and a fix to one left the others binding the old
   way. Keyword parameters bind by name and are the binders' own business;
   the layout only marks them.

   The layout is static when the count ahead of every positional parameter
   is known here: the arguments fund the parameters as arg_slot_for_param
   says, the posts from the end (rest_bind_argc), and a trailing splat
   spreads in place, element by element, over the parameters from its own
   index. It gathers when that count is the run time's (arg_layout_gathers):
   every positional argument goes into one array (emit_splat_gather) and
   each parameter binds from it by the count the array holds. */

/* Can the gather carry the keyword hash as its last positional? A literal
   one into a callee that takes no keywords is always one more argument, and
   after a splat the parameter it lands in is the run time's, so each one it
   may reach (gather_reaches, which inference types by) has to be able to
   hold it: a Hash or a boxed slot. The rest always can. Where one of them
   cannot, the call keeps the static layout it had. Asking every parameter
   from the first splat argument's index on missed a post funded from the
   end: `m(1, 1, *v, k: 3)` on `def m(*r, q)` bound the hash into an Integer
   q. */
static int kwh_rides_gather(Compiler *c, Scope *m, int kwh, const int *argv, int pos_argc) {
  const NodeTable *nt = c->nt;
  if (kwh < 0 || kwh_only_spreads(nt, kwh) || kwh_consumed_by_kwparam(c, m, kwh)) return 0;
  int fk = -1;
  for (int k = 0; k < pos_argc && fk < 0; k++)
    if (nt_kind(nt, argv[k]) == NK_SplatNode) fk = k;
  if (fk < 0) return 0;   /* the static layout places it (kwh_positional_slot) */
  for (int i = 0; i < m->nparams && !layout_untyped; i++) {
    if (i == m->rest_idx || !gather_reaches(c, m, argv, pos_argc, 2, pos_argc, i)) continue;
    LocalVar *p = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
    TyKind pt = p ? p->type : TY_UNKNOWN;
    if (!ty_is_hash(pt) && pt != TY_POLY) return 0;
  }
  return 1;
}

/* Does the call bind by a count only the run time knows? A splat with a
   positional argument after it (`f(*a, 3)`, or `f(*a, k: 1)` whose hash is
   one more positional) ahead of a positional parameter: which parameter the
   3 fills depends on a's length. The static layout assumed the splat filled
   exactly the gap, so `m(*[], 1)` on `def m(a, *r)` bound a nil and r [1],
   and `f(*[1, 2], 3)` on `def f(a, b)` raised nothing. A trailing splat
   gathers too where the layout funds a parameter from the end -- a rest's
   posts, the requireds after a leading optional -- or a default reads an
   earlier parameter, and a `**` hash that may be no argument (kwh_gathers)
   always does. An inlined call has no in-place spread, so any splat gathers
   there. Not for a synthesized parameter list (params_synthesized), nor a keyword hash the gather
   cannot carry (kwh_rides_gather) and no keyword parameter takes. A rest or a
   `**kwrest` beside them no longer keeps the static layout: the gather
   funds a rest (emit_gathered_param), and a `**kwrest` binds by name. */
static int arg_layout_gathers(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh,
                              int inlined) {
  const NodeTable *nt = c->nt;
  if (!m || !argv || m->cs_synth) return 0;
  if (params_synthesized(c, m)) return 0;
  if (kwh_gathers(c, m, kwh, argv, pos_argc)) return 1;
  int rides = kwh_rides_gather(c, m, kwh, argv, pos_argc);
  int lead = m->rest_idx >= 0 ? m->rest_idx : m->nparams;
  int nspl = 0, sk = -1, dyn = 0;
  for (int k = 0; k < pos_argc; k++) {
    if (nt_kind(nt, argv[k]) != NK_SplatNode) continue;
    nspl++; sk = k;
    /* an argument after it: a later positional, or the hash as one */
    int after = rides;
    for (int j = k + 1; j < pos_argc && !after; j++)
      if (nt_kind(nt, argv[j]) != NK_BlockArgumentNode) after = 1;
    if (after && k < lead) dyn = 1;
  }
  if (nspl == 0) return 0;
  if (!dyn && !inlined && !opt_before_required(c, m) && !default_refs_earlier_param(c, m) &&
      !(m->rest_idx >= 0 && m->npost_rest > 0 && sk >= pos_argc - m->npost_rest))
    return 0;
  /* a literal hash is keywords, or the gather carries it */
  if (kwh >= 0 && !rides && !kwh_consumed_by_kwparam(c, m, kwh)) return 0;
  return 1;
}

/* Does a splat have an array form to spread in place: an array, a boxed
   operand the splat's own lowering normalizes, a nil or scalar one, or an
   anonymous `*`? Inference, which types the parameters from the operand's
   elements, takes any. */
static int splat_spreads_in_place(Compiler *c, int splat) {
  int inner = nt_ref(c->nt, splat, "expression");
  if (layout_untyped) return 1;
  if (inner < 0) {
    Buf anon; memset(&anon, 0, sizeof anon);
    int ok = emit_anon_rest_ref(c, splat, &anon);
    free(anon.p);
    return ok;
  }
  TyKind at = repr_as_ty(c, inner);
  return ty_is_untyped(at) || splat_operand_is_scalar(at) || ty_is_array(at) ||
         at == TY_POLY_ARRAY;
}

/* The Data class whose members name a call's positionals, and nothing
   else, as keywords of initialize m (data_new_kw_class), where inference
   asks: a Data's `new` and `[]` hand them on so, and no positional
   parameter of m could take them. The call is not given, so any other
   positional call into such an initialize is paired the same: a `super(1)`
   or a direct `initialize(1)`, for which CRuby raises ArgumentError, and
   a `new` on a receiver that folds to one class, which is Data's `new`
   too. Only the keywords' inferred types follow. NULL for any other
   method or arguments. */
static const ClassInfo *layout_data_members(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh) {
  if (!layout_untyped || !argv || kwh >= 0 || !m->name || m->is_cmethod || m->class_id < 0 ||
      !is_initialize_name(m->name)) return NULL;
  if (nt_argv_has(c->nt, argv, pos_argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING)) return NULL;
  int dk = data_new_kw_class(c, m->class_id, (int)(m - c->scopes), pos_argc);
  return dk >= 0 ? &c->classes[dk] : NULL;
}

/* `argv` may be NULL for `pos_argc` plain arguments that are no nodes (a
   bare `super`'s forwarded parameters): ARG_NODE then names their index. */
void arg_layout(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh, int inlined,
                ArgLayout *L) {
  const NodeTable *nt = c->nt;
  memset(L, 0, offsetof(ArgLayout, kw));
  kw_plan_clear(&L->kw, kwh);   /* as zeroed: kw_plan sets it for a callee */
  L->kwh = kwh; L->pos_argc = pos_argc; L->splat = -1; L->rest_kwh = -1;
  L->n = m ? m->nparams : 0;
  if (L->n == 0) {
    L->from = NULL;
    L->arg = NULL;
  } else if (L->n <= ARG_LAYOUT_INLINE) {
    L->from = L->from_inline;
    L->arg = L->arg_inline;
  } else {
    L->from = sp_xcalloc((size_t)L->n, sizeof *L->from);
    L->arg = sp_xcalloc((size_t)L->n, sizeof *L->arg);
  }
  if (!m) return;
  scope_param_shape(c, m);
  int has_splat = 0;
  for (int k = 0; argv && k < pos_argc; k++)
    if (nt_kind(nt, argv[k]) == NK_SplatNode) { has_splat = 1; break; }
  /* Fast path for plain positional calls: no keyword hash, no *rest / **kwrest,
     no declared keywords, no splat, and no optional before required. */
  if (kwh < 0 && !has_splat && m->rest_idx < 0 && m->kwrest_idx < 0 &&
      m->ps_nkw == 0 && !opt_before_required(c, m)) {
    L->kwh_slot = -1;
    L->bind_argc = pos_argc;
    L->rest_argc = pos_argc;
    for (int i = 0; i < L->n; i++) {
      if (i < pos_argc) { L->from[i] = ARG_NODE; L->arg[i] = i; }
      else { L->from[i] = ARG_DEFAULT; L->arg[i] = -1; }
    }
    return;
  }
  L->kwh_slot = kwh_positional_slot(c, m, kwh, pos_argc);
  L->bind_argc = pos_argc + (L->kwh_slot >= 0 ? 1 : 0);
  L->rest_argc = rest_bind_argc(c, m, kwh, pos_argc);
  L->rest_kwh = rest_kwh_tail(c, m, kwh, pos_argc);
  if (kwh >= 0 || m->ps_nkw > 0) kw_plan(c, m, kwh, &L->kw);
  /* a splat leaves the count to the run time, which judges it before the
     keywords, their values run */
  if (kwh >= 0 && has_splat) L->kw.args_first = 1;
  /* ... which matters only where another argument than a lone `**` operand
     has an effect to run out of place, and not for a hash merged in source
     order (kwh_merged), whose positionals already run first
     (kwh_runs_ahead) and whose sources merge converting each in turn */
  if (L->kw.args_first && kwh_merged(c, m, kwh)) L->kw.args_first = 0;
  if (L->kw.args_first) {
    int neff = 0, spread_eff = 0;
    for (int k = 0; argv && k < pos_argc; k++) {
      int v = nt_kind(nt, argv[k]) == NK_SplatNode ? nt_ref(nt, argv[k], "expression") : argv[k];
      if (v >= 0 && nt_kind(nt, v) != NK_BlockArgumentNode && subtree_has_side_effect(c, v)) neff++;
    }
    int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
    for (int e = 0; e < en; e++) {
      int v = nt_ref(nt, el[e], "value"), key = nt_ref(nt, el[e], "key");
      if (key >= 0 && subtree_has_side_effect(c, key)) neff++;
      if (v < 0 || !subtree_has_side_effect(c, v)) continue;
      neff++;
      if (nt_kind(nt, el[e]) == NK_AssocSplatNode) spread_eff++;
    }
    if (neff == 0 || (neff == 1 && spread_eff == 1)) L->kw.args_first = 0;
  }
  L->gather = (has_splat || kwh >= 0) ? arg_layout_gathers(c, m, argv, pos_argc, kwh, inlined) : 0;
  if (L->gather) {
    if (kwh_gathers(c, m, kwh, argv, pos_argc)) L->gather_kwh = 1;
    else if (kwh_rides_gather(c, m, kwh, argv, pos_argc)) L->gather_kwh = 2;
  }
  /* A plain gather funds the parameters from its front, element i for
     parameter i, as a trailing splat spreads; one that counts from the end
     (a rest's posts, the requireds after a leading optional) or may hold a
     `**` that is nothing binds each through emit_gathered_param. */
  int counted = inlined || L->gather_kwh == 1 || opt_before_required(c, m) || m->rest_idx >= 0;
  /* the splat a static layout spreads in place: the first, when it reaches a
     positional parameter. An inlined call has no in-place spread: a splat it
     cannot gather binds as written. */
  if (has_splat && !L->gather && !inlined)
    for (int k = 0; argv && k < pos_argc; k++) {
      if (nt_kind(nt, argv[k]) != NK_SplatNode) continue;
      int reaches = m->rest_idx >= 0 ? k < m->rest_idx : k < m->nparams;
      if (reaches && splat_spreads_in_place(c, argv[k])) L->splat = k;
      break;
    }
  int ntrail = L->splat >= 0 ? pos_argc - L->splat - 1 : 0;
  int trail_from = m->nparams - ntrail;
  const ClassInfo *dm = m->ps_nkw > 0 ? layout_data_members(c, m, argv, pos_argc, kwh) : NULL;
  int has_declkw = m->ps_nkw > 0;
  int has_anykw = m->ps_nkw > 0 || m->ps_fwd;
  for (int i = 0; i < m->nparams; i++) {
    const char *pn = m->pnames[i];
    int declkw = has_declkw && pn && callee_param_is_declared_kwarg(c, m, pn);
    int kwp = has_anykw && pn && callee_has_kwarg(c, m, pn);
    int is_post = m->rest_idx >= 0 && i > m->rest_idx && i <= m->rest_idx + m->npost_rest;
    L->arg[i] = -1;
    /* (a keyword of a Data's initialize: the positional its member names) */
    int da = dm && declkw ? data_member_arg(dm, pn, pos_argc) : -1;
    if (da >= 0) { L->from[i] = ARG_NODE; L->arg[i] = da; continue; }
    if (i == m->kwrest_idx || declkw) { L->from[i] = ARG_BY_NAME; continue; }
    if (L->gather) {
      L->from[i] = counted ? ARG_GATHERED : ARG_ELEM;
      L->arg[i] = i;
      continue;
    }
    if (i == m->rest_idx) { L->from[i] = ARG_REST; continue; }
    if (is_post) {
      int aidx = L->rest_argc - m->npost_rest + (i - m->rest_idx - 1);
      if (aidx >= 0 && aidx < L->rest_argc) { L->from[i] = ARG_NODE; L->arg[i] = aidx; }
      else L->from[i] = ARG_DEFAULT;
      continue;
    }
    /* anything past the rest that is not a post binds by name */
    if (m->rest_idx >= 0 && i > m->rest_idx) { L->from[i] = ARG_BY_NAME; continue; }
    if (L->splat >= 0 && i >= L->splat && !kwp) {
      /* a positional after a mid-list splat the layout could not gather
         (`g(1, *m, 4)`) takes the tail parameters */
      if (ntrail > 0 && i >= trail_from && trail_from > L->splat) {
        int aidx = L->splat + 1 + (i - trail_from);
        if (aidx < pos_argc) { L->from[i] = ARG_NODE; L->arg[i] = aidx; }
        else L->from[i] = ARG_DEFAULT;
      }
      else { L->from[i] = ARG_ELEM; L->arg[i] = i - L->splat; }
      continue;
    }
    int slot = arg_slot_for_param(c, m, i, L->bind_argc);
    /* ahead of a rest, only the arguments before the posts */
    int lim = m->rest_idx >= 0 ? L->rest_argc - m->npost_rest : pos_argc;
    if (slot >= 0 && slot < lim) { L->from[i] = ARG_NODE; L->arg[i] = slot; }
    else if (i == L->kwh_slot && !kwp) L->from[i] = ARG_KWH;
    else L->from[i] = ARG_DEFAULT;
  }
}

/* The layout inference types a call's parameters from. It is asked before
   they have the types it gives them, so it asks none: a parameter the
   keyword hash may bind as a positional takes it (kwh_positional_slot), the
   gather carries it (kwh_rides_gather), and each splat spreads in place.
   Codegen then finds each such parameter able to hold what reaches it. The
   inlined layout differs only in gathering more, which moves no value to
   another parameter. */
void arg_layout_untyped(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh,
                        ArgLayout *L) {
  layout_untyped = 1;
  arg_layout(c, m, argv, pos_argc, kwh, 0, L);
  layout_untyped = 0;
}

void arg_layout_free(ArgLayout *L) {
  if (L->from != L->from_inline) free(L->from);
  if (L->arg != L->arg_inline) free(L->arg);
  L->from = NULL; L->arg = NULL;
}

static int positional_layout_is_identity(Compiler *c, Scope *m) {
  scope_param_shape(c, m);
  return m->rest_idx < 0 && m->kwrest_idx < 0 && m->ps_nkw == 0 && !opt_before_required(c, m);
}

/* The argument parameter i takes among `pos_argc` plain positional ones, by
   the layout (arg_layout), or -1 when none reaches it: what inference reads
   to type a parameter from a bare `super`'s forwarded positionals. */
int arg_layout_plain_arg(Compiler *c, Scope *m, int pos_argc, int i) {
  if (!m || i < 0 || i >= m->nparams) return -1;
  if (positional_layout_is_identity(c, m)) return i < pos_argc ? i : -1;
  ArgLayout L;
  arg_layout(c, m, NULL, pos_argc, -1, 0, &L);
  int a = i < L.n && L.from[i] == ARG_NODE ? L.arg[i] : -1;
  arg_layout_free(&L);
  return a;
}

/* The inverse query for a call with one positional operand. A post
   parameter may follow many defaults. Build that layout only once. */
int arm_arg_param(Compiler *c, Scope *m) {
  if (!m || m->nparams == 0) return -1;
  if (positional_layout_is_identity(c, m)) return 0;
  ArgLayout L;
  arg_layout(c, m, NULL, 1, -1, 0, &L);
  int pi = -1;
  for (int i = 0; i < L.n; i++)
    if (L.from[i] == ARG_NODE && L.arg[i] == 0) { pi = i; break; }
  arg_layout_free(&L);
  return pi;
}

LocalVar *arm_arg_local(Compiler *c, Scope *m, int *index) {
  int pi = arm_arg_param(c, m);
  if (index) *index = pi;
  return pi >= 0 && m->pnames[pi] ? scope_local(m, m->pnames[pi]) : NULL;
}

/* Does parameter i of m take the argument written at index i, ahead of the
   first splat, however many values the splats hold? A required leading
   positional always does. An optional one does when the arguments written
   outside the splats cover every required positional, leading and after
   the rest, and the optionals up to i: the run time fills the required
   ones first, so with fewer a short splat moves the argument onto a later
   parameter (`def g(a = nil, *r, z)` called `g(s, *e)` binds s to z when e
   is empty). `argv` holds all `argc` arguments, the keyword hash included. */
int gather_lead_placed(Compiler *c, Scope *m, const int *argv, int argc, int i) {
  const NodeTable *nt = c->nt;
  int kwh = nt_argv_kwh(nt, argv, argc);
  int pos_argc = kwh >= 0 ? argc - 1 : argc;
  if (!argv || i < 0 || i >= pos_argc || i >= m->nparams) return 0;
  int nopt = 0;
  for (int k = 0; k <= i; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak == NK_SplatNode || ak == NK_BlockArgumentNode || !m->pnames[k] ||
        k == m->rest_idx || k == m->kwrest_idx || callee_param_is_declared_kwarg(c, m, m->pnames[k])) return 0;
    if (nt_kind(nt, argv[k]) == NK_ForwardingArgumentsNode) return 0;
    if (m->pdefault && m->pdefault[k] >= 0) nopt++;
  }
  if (!nopt) return 1;
  int written = 0, nreq = 0;
  for (int k = 0; k < pos_argc; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak != NK_SplatNode && ak != NK_BlockArgumentNode) written++;
  }
  for (int k = 0; k < m->nparams; k++)
    if (m->pnames[k] && k != m->rest_idx && k != m->kwrest_idx && !(m->pdefault && m->pdefault[k] >= 0) &&
        !callee_param_is_declared_kwarg(c, m, m->pnames[k])) nreq++;
  return written - nreq >= nopt;
}

/* The argument parameter i of m takes out of a gather whatever the splats
   hold, or -1: the gather keeps the arguments in order, and the leading
   positionals take its first elements, so one ahead of the first splat
   that the splats cannot move (gather_lead_placed) is the argument written
   at its index. The binders fund it from the gather all the same; what
   the analysis that follows a String into it (arg_layout_param_node) reads
   it here, and only for an argument
   nothing after it can give another value: the gather ran every argument,
   and the call fills the defaults, before the callee reads what was lent,
   so `grow(s, *xs, (s = +"q"; 9))` would bind the new String where CRuby
   binds the one read first -- lent the slot, or, followed by the analysis,
   the local's shared handle the assignment overwrites. A local changes by
   an assignment written after it (a block's or a branch's too), or, when a
   proc captures it, by any later effect, which may call one; an ivar by
   any later effect (read_rebound_by for the rest). `argv` holds all `argc`
   arguments, the keyword hash included. */
static int gather_lead_arg(Compiler *c, Scope *m, const int *argv, int argc, int i) {
  const NodeTable *nt = c->nt;
  int kwh = nt_argv_kwh(nt, argv, argc);
  if (!gather_lead_placed(c, m, argv, argc, i)) return -1;
  int x = argv[i];
  NodeKind xk = nt_kind(nt, x);
  const char *vn = xk == NK_LocalVariableReadNode ? nt_str(nt, x, "name") : NULL;
  LocalVar *lv = vn ? scope_local(comp_scope_of(c, x), vn) : NULL;
  int nd = 0, *dfl = call_site_defaults(c, m, kwh, &nd), rebound = 0;
  for (int j = i + 1; j < argc + nd && !rebound; j++) {
    int after = j < argc ? argv[j] : dfl[j - argc];
    if (vn) rebound = subtree_writes_var(c, after, vn, VW_LOCAL) ||
                      (lv && lv->is_cell && subtree_has_side_effect(c, after));
    else if (xk == NK_InstanceVariableReadNode) rebound = subtree_has_side_effect(c, after);
    else rebound = read_rebound_by(c, x, after);
  }
  free(dfl);
  return rebound ? -1 : i;
}

/* The argument list of a call as the binders see it, worked out once for
   every parameter of the method it is bound to: the keyword hash and the
   splats it holds, and the layout (arg_layout) a static binding follows.
   `state` is 0 when no parameter has an argument node (a `...` forwarded),
   1 for plain arguments into required positionals alone, whose layout is
   the argument at the parameter's index, and 2 when `L` holds the layout. */
typedef struct {
  const int *argv;
  int argc, kwh, pos_argc, nsplat, splat, state;
  ArgLayout L;
} ArgBind;

static void arg_bind_begin(Compiler *c, Scope *m, const int *argv, int argc, ArgBind *B) {
  const NodeTable *nt = c->nt;
  /* the layout is left as it lies: arg_layout sets every field of it when
     a binding takes it (state 2), and nothing reads it otherwise. Zeroing
     its keyword plan (1.4 KB) per parameter ask was 4% of a sampled window
     of the former String sharing pass on a Rails program. */
  B->argv = argv; B->argc = argc; B->pos_argc = argc; B->kwh = -1; B->splat = -1;
  B->nsplat = 0; B->state = 0;
  if (!m) return;
  if (nt_argv_kwh(nt, argv, argc) >= 0) { B->kwh = argv[argc - 1]; B->pos_argc--; }
  for (int k = 0; k < B->pos_argc; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak == NK_ForwardingArgumentsNode) return;
    if (ak == NK_SplatNode) { B->nsplat++; B->splat = argv[k]; }
  }
  /* plain arguments into required positionals alone: the one layout there is */
  if (B->kwh < 0 && !B->nsplat && m->rest_idx < 0 && m->kwrest_idx < 0) {
    int plain = 1;
    for (int k = 0; k < m->nparams && plain; k++)
      if ((m->pdefault && m->pdefault[k] >= 0) ||
          (m->pnames[k] && callee_param_is_declared_kwarg(c, m, m->pnames[k]))) plain = 0;
    if (plain) { B->state = 1; return; }
  }
  arg_layout(c, m, argv, B->pos_argc, B->kwh, 0, &B->L);
  B->state = 2;
}
static void arg_bind_end(ArgBind *B) {
  if (B->state == 2) arg_layout_free(&B->L);
}

/* The argument node parameter i of m is bound to by `B`, or -1: see
   arg_layout_param_node. */
static int arg_bind_param(Compiler *c, Scope *m, ArgBind *B, int i, int *spread) {
  const NodeTable *nt = c->nt;
  const int *argv = B->argv;
  int argc = B->argc, kwh = B->kwh, pos_argc = B->pos_argc, nsplat = B->nsplat, splat = B->splat;
  if (spread) *spread = -1;
  if (!m || i < 0 || i >= m->nparams || B->state == 0) return -1;
  if (B->state == 1) return i < argc ? argv[i] : -1;
  ArgLayout *L = &B->L;
  int a = -1;
  const char *pn = m->pnames[i];
  int lead = L->gather ? gather_lead_arg(c, m, argv, argc, i) : -1;
  if (L->from[i] == ARG_NODE) a = argv[L->arg[i]];
  /* A braceless Hash bound as a positional is the container itself.
     The sharing source walk must reach its original element stores. */
  else if (L->from[i] == ARG_KWH) a = kwh;
  else if (lead >= 0) a = argv[lead];
  else if (L->from[i] == ARG_ELEM || L->from[i] == ARG_GATHERED) {
    if (nsplat == 1 && spread) *spread = nt_ref(nt, splat, "expression");
    /* Splats of array literals alone (`m(*[], s)`, `m(*[s])`) have a count
       the program states: the arguments they spread are the elements, laid
       out as if written in their place. */
    int flat_n = 0, ok = 1;
    for (int k = 0; k < pos_argc && ok; k++) {
      if (nt_kind(nt, argv[k]) != NK_SplatNode) { flat_n++; continue; }
      int lit = nt_ref(nt, argv[k], "expression");
      int en = 0; const int *el = lit >= 0 && nt_kind(nt, lit) == NK_ArrayNode ? nt_arr(nt, lit, "elements", &en) : NULL;
      if (!el && !(lit >= 0 && nt_kind(nt, lit) == NK_ArrayNode)) { ok = 0; break; }
      for (int e = 0; e < en; e++) if (nt_kind(nt, el[e]) == NK_SplatNode) ok = 0;
      flat_n += en;
    }
    if (ok) {
      int *flat = sp_xmalloc(sizeof(int) * (size_t)(flat_n + 1)), f = 0;
      for (int k = 0; k < pos_argc; k++) {
        if (nt_kind(nt, argv[k]) != NK_SplatNode) { flat[f++] = argv[k]; continue; }
        int en = 0; const int *el = nt_arr(nt, nt_ref(nt, argv[k], "expression"), "elements", &en);
        for (int e = 0; e < en; e++) flat[f++] = el[e];
      }
      if (kwh >= 0) flat[f] = kwh;
      ArgLayout F;
      arg_layout(c, m, flat, flat_n, kwh, 0, &F);
      if (F.from[i] == ARG_NODE) a = flat[F.arg[i]];
      arg_layout_free(&F);
      free(flat);
    }
  }
  else if (L->from[i] == ARG_BY_NAME && i != m->kwrest_idx && pn &&
           callee_has_kwarg(c, m, pn)) {
    int en = 0; const int *el = kwh >= 0 ? nt_arr(nt, kwh, "elements", &en) : NULL;
    int nds = 0, ds = -1;
    for (int e = 0; e < en; e++)
      if (nt_kind(nt, el[e]) == NK_AssocSplatNode) { nds++; ds = el[e]; }
    if (!kwh_merged(c, m, kwh)) {
      a = kwh_lookup(nt, kwh, pn);
    }
    if (a < 0 && nds == 1 && spread) *spread = nt_ref(nt, ds, "value");
  }
  return a;
}

static const int *call_arg_list(Compiler *c, int call, int *argc) {
  int args = nt_ref(c->nt, call, "arguments");
  *argc = 0;
  return args >= 0 ? nt_arr(c->nt, args, "arguments", argc) : NULL;
}

static int arg_bind_one(Compiler *c, Scope *m, const int *argv, int argc, int i, int *spread) {
  if (spread) *spread = -1;
  if (!m || i < 0 || i >= m->nparams) return -1;
  ArgBind B;
  arg_bind_begin(c, m, argv, argc, &B);
  int a = arg_bind_param(c, m, &B, i, spread);
  arg_bind_end(&B);
  return a;
}

/* The argument node call `call` binds parameter i of m to, by the layout the
   binders follow: the positional placed there, or the value of the keyword
   naming it (the last one written). -1 when no one node is the parameter's
   value -- a default, a splat's element, a value out of a `**` or a merged
   hash; `*spread` (when asked) then names the splat's or the `**`'s operand
   the value comes out of, or -1. What the analysis reads to follow a String
   into the parameter that mutates it: indexing the call's arguments by the
   parameter's position read a keyword hash, or the argument beside a rest,
   for a keyword or a post. */
int arg_layout_param_node(Compiler *c, Scope *m, int call, int i, int *spread) {
  int argc = 0;
  const int *argv = call_arg_list(c, call, &argc);
  return arg_bind_one(c, m, argv, argc, i, spread);
}
/* Every parameter of m at once, for an argument list that is not necessarily
   a call's own (`bind_call`'s, after its receiver; `argv` holds all `argc`
   arguments, the keyword hash included): out[j] is arg_layout_param_node's
   answer for parameter j, the layout worked out once for the list instead of
   once per parameter. `out` holds m->nparams entries. */
/* How far from the end of the positionals parameter j of m takes its value,
   whatever their count: a post (behind a rest or an optional) the one as far
   from the last, and any positional of a method that takes a fixed count.
   0 when the count decides. */
static int positional_offset_from_end(Compiler *c, Scope *m, int j) {
  int end = 0, fixed = m->rest_idx < 0;
  while (end < m->nparams && end != m->kwrest_idx &&
         !callee_param_is_declared_kwarg(c, m, m->pnames[end])) {
    if (m->pdefault && m->pdefault[end] >= 0) fixed = 0;
    end++;
  }
  if (j < 0 || j >= end || j == m->rest_idx) return 0;
  return fixed || j >= end - m->npost_rest ? end - j : 0;
}

/* The parameter of s whose value a bare `super` in s hands parameter j of pm,
   or -1: a keyword the like-named keyword, a positional by the layout of s's
   positionals over pm's (as zsuper_begin lays them), and around s's rest,
   where the gather holds them in order, the one at j when pm takes element j
   there, or s's post as far from the gather's end as pm's parameter j takes
   it. What the analysis follows through a bare super. */
int zsuper_param_source(Compiler *c, Scope *s, Scope *pm, int j) {
  if (!s || !pm || j < 0 || j >= pm->nparams || !pm->pnames[j] || j == pm->kwrest_idx) return -1;
  if (callee_param_is_declared_kwarg(c, pm, pm->pnames[j])) {
    if (!callee_param_is_declared_kwarg(c, s, pm->pnames[j])) return -1;
    for (int k = 0; k < s->nparams; k++)
      if (s->pnames[k] && sp_streq(s->pnames[k], pm->pnames[j])) return k;
    return -1;
  }
  int npos = 0;
  while (npos < s->nparams && npos != s->rest_idx && npos != s->kwrest_idx &&
         !callee_param_is_declared_kwarg(c, s, s->pnames[npos])) npos++;
  if (s->rest_idx >= 0) {
    /* A parameter of pm ahead of its first optional takes element j
       whatever the count, also where Ruby funds pm's posts ahead of its
       optionals: `def m(a, b = 1, c)` binds a the first element. */
    int lead = j;
    if (pm->rest_idx < 0 && opt_before_required(c, pm))
      for (int k = 0; k <= j && lead >= 0; k++)
        if (pm->pdefault && pm->pdefault[k] >= 0) lead = -1;
    if (j < npos && j != pm->rest_idx && !(pm->rest_idx >= 0 && j > pm->rest_idx) && lead >= 0)
      return j;
    /* The gather ends with s's posts, and a parameter of pm taking an
       element as far from the end is one of them: `def m(a, *r, last) =
       super` into a parent's `m(a, *r, last)`. Not when s's keywords would
       ride at the gather's end, as the hash of a parent that takes none. */
    int off = positional_offset_from_end(c, pm, j);
    int s_kw = s->kwrest_idx >= 0;
    for (int k = npos; k < s->nparams && !s_kw; k++)
      if (k != s->rest_idx && callee_param_is_declared_kwarg(c, s, s->pnames[k])) s_kw = 1;
    if (off < 1 || off > s->npost_rest || !s->pnames[s->rest_idx] ||
        (s_kw && !callee_declares_kwargs(c, pm) && pm->kwrest_idx < 0)) return -1;
    return s->rest_idx + s->npost_rest + 1 - off;
  }
  return arg_layout_plain_arg(c, pm, npos, j);
}

/* Gather a call's positionals, the splat spread in place, into one rooted
   PolyArray and refuse a count the parameters cannot take. The keyword hash
   is the last of them where the layout says (gather_kwh): one of `**`
   spreads alone when it is not empty, a literal one always. Returns the
   temp. */
int emit_splat_gather(Compiler *c, Scope *m, const int *argv, const ArgLayout *L) {
  const NodeTable *nt = c->nt;
  int pos_argc = L->pos_argc, kwh = L->kwh;
  int ct = ++g_tmp;
  emit_indent(g_pre, g_indent);
  emit_root_new(g_pre, "sp_PolyArray", ct, "\n");
  for (int k = 0; k < pos_argc; k++) {
    Buf ab; memset(&ab, 0, sizeof ab);
    if (nt_kind(nt, argv[k]) == NK_SplatNode) {
      int inner = nt_ref(nt, argv[k], "expression");
      if (inner < 0) {
        if (!emit_anon_rest_ref(c, argv[k], &ab)) buf_puts(&ab, "sp_PolyArray_new()");
      }
      else {
        buf_puts(&ab, "sp_poly_to_poly_array(sp_splat_to_array(");
        emit_boxed(c, inner, &ab);
        buf_puts(&ab, "))");
      }
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_PolyArray_append_all(_t%d, %s);\n", ct, ab.p ? ab.p : "NULL");
    }
    else {
      emit_boxed(c, argv[k], &ab);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s);\n", ct, ab.p ? ab.p : "sp_box_nil()");
    }
    free(ab.p);
  }
  Buf kb; memset(&kb, 0, sizeof kb);
  if (L->gather_kwh == 2) {
    emit_boxed(c, kwh, &kb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s);\n", ct, kb.p ? kb.p : "sp_box_nil()");
  }
  else if (L->gather_kwh == 1 && emit_kwh_spread_arg(c, kwh, &kb)) {
    int kt = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d);"
                      " if (sp_poly_length(_t%d) > 0) sp_PolyArray_push(_t%d, _t%d);\n",
               kt, kb.p ? kb.p : "sp_box_nil()", kt, kt, ct, kt);
  }
  free(kb.p);
  emit_gather_arity_check(c, m, ct);
  return ct;
}

/* Refuse a gathered positional count the parameters cannot take. */
void emit_gather_arity_check(Compiler *c, Scope *m, int ct) {
  char gv[32]; snprintf(gv, sizeof gv, "_t%d->len", ct);
  emit_positional_count_check(c, m, gv);
}

/* Where positional parameter i finds its argument among `len` gathered
   ones (a C expression), by the count they are: the index into `idx`, a
   post from the end. Answers the count the arguments must exceed for it to
   be there -- an optional past the end takes its default -- or -1 for one
   the count check guarantees. A rest's own slice is [rest, len - *npost). */
int gathered_param_index(Compiler *c, Scope *m, int i, const char *len, char *idx, size_t cap,
                         int *npost_out) {
  int rest = m->rest_idx, npost = rest >= 0 ? m->npost_rest : 0;
  /* the first parameter funded from the end: a rest's first post, or with a
     leading optional and no rest the first required after the optionals,
     which Ruby funds ahead of them (arg_slot_for_param) */
  int post_from = rest + 1;
  if (rest < 0 && opt_before_required(c, m)) {
    int n = m->nparams;
    while (n > 0 && (n - 1 == m->kwrest_idx || callee_param_is_declared_kwarg(c, m, m->pnames[n - 1]))) n--;
    post_from = 0;
    while (post_from < n && (!m->pdefault || m->pdefault[post_from] < 0)) post_from++;
    while (post_from < n && m->pdefault && m->pdefault[post_from] >= 0) post_from++;
    npost = n - post_from;
  }
  if (npost_out) *npost_out = npost;
  int is_post = rest >= 0 ? i > rest : npost > 0 && i >= post_from;
  if (is_post) snprintf(idx, cap, "%s - %d", len, post_from + npost - i);
  else snprintf(idx, cap, "%d", i);
  if ((rest < 0 || i < rest) && (i >= m->nrequired || (m->pdefault && m->pdefault[i] >= 0)))
    return i + npost;
  return -1;
}

/* Positional parameter i from the emit_splat_gather temp, by the count it
   holds: a rest's slice, a post from the end, an optional past the end
   taking its default. */
void emit_gathered_param(Compiler *c, Scope *m, int i, int ct, Buf *out) {
  char len[32], idx[64];
  snprintf(len, sizeof len, "_t%d->len", ct);
  int npost = 0;
  int need = gathered_param_index(c, m, i, len, idx, sizeof idx, &npost);
  int rest = m->rest_idx;
  if (i == rest) {
    int t = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb);
    buf_printf(&rb,
               "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
               " for (sp_int _si = (%d < _t%d->len - %d ? %d : _t%d->len - %d); _si < _t%d->len - %d; _si++)"
               " sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _si)); _t%d; })",
               t, t, rest, ct, npost, rest, ct, npost, ct, npost, t, ct, t);
    LocalVar *rp = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
    if (rp && rp->type == TY_POLY) emit_boxed_text(c, TY_POLY_ARRAY, rb.p, out);
    else buf_puts(out, rb.p);
    free(rb.p);
    return;
  }
  LocalVar *sp = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
  Repr sr = sp ? repr_of_slot(c, sp) : (Repr){ .as_ty = TY_POLY };
  TyKind pt = sr.as_ty; int pt_h = sr.handle;
  Buf eb; memset(&eb, 0, sizeof eb);
  char raw[128];
  snprintf(raw, sizeof raw, "sp_PolyArray_get(_t%d, %s)", ct, idx);
  /* an Integer or Float parameter that holds its nil takes the element
     with it; a plain one the checked conversion */
  if (oint_kind(pt) && !(sp && slot_is_oint(sp))) buf_printf(&eb, "%s(%s)", pt == TY_INT ? "sp_poly_to_i" : "sp_poly_to_f", raw);
  /* (a String handle's: a program object by its #to_str, sp_poly_param_strbuf) */
  else if (pt == TY_STRING && pt_h) buf_printf(&eb, "sp_poly_param_strbuf(%s)", raw);
  /* (a parameter a signature types asserts it, as a splat's element passed to it does: emit_boxed_param_arg;
     not an Integer or Float one that holds its nil, whose slot takes the element as it is, nil and all) */
  else if (sp && sp->rbs_seeded && !ty_is_untyped(pt) && !(oint_kind(pt) && slot_is_oint(sp))) emit_boxed_param_arg(c, sp, repr_rendered(c, pt, pt_h), m->pnames[i], raw, &eb);
  else if (!ty_is_untyped(pt)) emit_unbox_nilable_repr(c, repr_rendered(c, pt, pt_h), raw, &eb);
  else buf_puts(&eb, raw);
  /* a handle made around a plain String element (a parameter whose slot
     is an sp_String *) is an object nothing else holds until the callee roots
     it, and the call's other arguments allocate first: it is made ahead
     of the call, in a temp rooted for the statement */
  int hoist = repr_of_slot(c, sp).handle && g_pre;
  Buf *vo = out, hb;
  memset(&hb, 0, sizeof hb);
  if (hoist) vo = &hb;
  if (need >= 0) {
    Buf db; memset(&db, 0, sizeof db);
    emit_conditional_default(c, m, i, &db);
    buf_printf(vo, "(%d < _t%d->len ? %s : %s)", need, ct, eb.p ? eb.p : "",
               db.p ? db.p : default_value_from_compiler(c, pt));
    free(db.p);
  }
  else buf_puts(vo, eb.p ? eb.p : raw);
  free(eb.p);
  if (hoist) {
    int th = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_ptr(g_pre, "sp_String", th, hb.p, "\n");
    buf_printf(out, "_t%d", th);
    free(hb.p);
  }
}

/* The splat a static layout spreads in place (ArgLayout.splat), evaluated
   once into a rooted temp; its array type into `*at`. A boxed operand -- a
   block parameter, a value read out of a container -- is an array only at
   run time: the splat's own lowering normalizes it (nil to [], a scalar to
   [v], an array kept), where it once fell through as one positional
   argument. A statically nil or scalar operand takes the same lowering:
   bound as it was, `f(*nil)` passed [] and `f(*5)` passed [5] as the first
   argument. Returns the temp. */
static int emit_splat_in_place(Compiler *c, int splat, TyKind *at) {
  int inner = nt_ref(c->nt, splat, "expression");
  TyKind t = inner >= 0 ? repr_as_ty(c, inner) : TY_UNKNOWN;
  Buf anon; memset(&anon, 0, sizeof anon);
  int is_anon = inner < 0 && emit_anon_rest_ref(c, splat, &anon);
  int boxed = !is_anon && inner >= 0 && (ty_is_untyped(t) || splat_operand_is_scalar(t));
  if (is_anon || boxed) t = TY_POLY_ARRAY;
  *at = t;
  int tmp = ++g_tmp;
  /* Evaluate the splat operand into a side buffer: a literal array or a
     call result emits its own setup (a fresh `_tN = ..._new()` decl) into
     g_pre, which must land before this temp's declaration line -- a bare
     local read has no setup, which is why those already worked. */
  emit_indent(g_pre, g_indent);
  if (is_anon) buf_printf(g_pre, "sp_PolyArray *_t%d = %s;\n", tmp, anon.p ? anon.p : "sp_PolyArray_new()");
  else {
    Buf sb; memset(&sb, 0, sizeof sb);
    emit_expr(c, boxed ? splat : inner, &sb);
    emit_ctype(c, t, g_pre);
    buf_printf(g_pre, " _t%d = %s;\n", tmp, sb.p ? sb.p : "");
    free(sb.p);
  }
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tmp);
  free(anon.p);
  return tmp;
}

/* The count a trailing splat spread in place supplies, measured into a temp
   where the array is (`splat_tmp`), or -1 when it is not judged here. A
   target without a rest is judged on any count, a positional Hash of
   literal keys one more argument. A rest target has only its shortfall,
   judged by the rule the static check applies (rest_required_for) where the
   hash adds nothing: a hash the callee takes as keywords is no positional
   (kw_plan), so keywords beside the rest do not stand it down, and `def
   m(a, *r, k: 1)` called `m(*[])` is given 0. */
static int emit_splat_given_count(Compiler *c, Scope *m, const ArgLayout *L, int splat_tmp) {
  if (L->splat < 0 || L->splat != L->pos_argc - 1 || arity_unjudged(c, m)) return -1;
  if (m->rest_idx >= 0 && (L->kw.count != KWC_NONE || rest_required_for(c, m) < 0)) return -1;
  int gv = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = %d + (_t%d ? _t%d->len : 0);\n", gv,
             L->splat + (m->rest_idx < 0 && L->kw.count == KWC_ONE), splat_tmp, splat_tmp);
  return gv;
}

/* Parameter i from element `off` of the splat temp `tmp` (of array type
   `at`), boxed from a gather (`gathered`) or typed from a splat spread in
   place (ArgLayout's ARG_ELEM). `hold`: a String element wrapped in a handle
   of its own is rooted where it is made (elems_want_hold). */
static void emit_elem_param(Compiler *c, Scope *m, int i, int off, int tmp, TyKind at, int gathered,
                            int hold, Buf *out) {
  LocalVar *sp = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
  TyKind set = ty_array_elem(at);
  /* a String element into a shared-handle parameter: a handle of its own, as
     any value that is not a caller's variable gets */
  int handle = repr_of_slot(c, sp).handle && set == TY_STRING;
  Buf eb; memset(&eb, 0, sizeof eb);
  /* an element of a kind the typed parameter cannot hold at all (an Integer
     of a send's splat into a String parameter of a method only some name
     the run computes reaches): CRuby's class-naming TypeError, as an
     argument of such a kind is given (emit_nilbool_conv_raise_w). The C
     did not compile before, so nothing working is lost */
  if (sp && !gathered && !ty_is_untyped(set) && set != TY_POLY && !ty_is_untyped(sp->type) &&
      sp->type != TY_POLY && sp->type != TY_BOOL &&
      ((set == TY_STRING && !ty_is_string(sp->type)) || (ty_is_int_or_float(set) && !ty_is_numeric(sp->type)))) {
    const char *cn = conv_wrong_cls_name(set);
    const char *into = ty_is_string(sp->type) ? "String" : ty_is_numeric(sp->type) ? "Integer"
                     : ty_is_array(sp->type) ? "Array" : ty_is_hash(sp->type) ? "Hash" : NULL;
    int oc = ty_is_object(sp->type) ? ty_object_class(sp->type) : -1;
    if (!into && oc >= 0 && oc < c->nclasses) into = c->classes[oc].name;
    if (cn && into) {
      Buf raw; memset(&raw, 0, sizeof raw);
      emit_array_elem_at(at, tmp, off, &raw);
      buf_printf(out, "({ (void)(%s); sp_raise_cls(\"TypeError\", \"no implicit conversion of %s into %s\"); %s; })",
                 raw.p ? raw.p : "0", cn, into, default_value_from_compiler(c, sp->type));
      free(raw.p);
      return;
    }
  }
  if (sp && sp->type == TY_POLY && !ty_is_untyped(set)) {
    /* a scalar splat element into a poly-widened param: box it, an Integer or Float with its nil */
    if (oint_kind(set) && !gathered)
      buf_printf(&eb, "%s(sp_%sArray_oget(_t%d, %d))", set == TY_INT ? "sp_box_oint" : "sp_box_ofloat",
                 set == TY_INT ? "Int" : "Float", tmp, off);
    else {
      Buf raw; memset(&raw, 0, sizeof raw);
      emit_array_elem_at(at, tmp, off, &raw);
      emit_boxed_repr(c, repr_rendered(c, set, typed_elem_is_handle(at)), raw.p ? raw.p : "0", &eb); free(raw.p);
    }
  }
  else if (handle) {
    Buf raw; memset(&raw, 0, sizeof raw);
    emit_array_elem_at(at, tmp, off, &raw);
    buf_puts(&eb, raw.p ? raw.p : "NULL"); free(raw.p);
  }
  /* an Integer or Float element into a parameter that holds its nil: read
     with it (an element past a nil gap is nil) */
  else if (sp && oint_kind(set) && set == sp->type && slot_is_oint(sp) && !gathered)
    buf_printf(&eb, "sp_%sArray_oget(_t%d, %d)", set == TY_INT ? "Int" : "Float", tmp, off);
  else emit_array_elem_at(at, tmp, off, &eb);
  /* The gathered positionals are boxed, and so is an element of a boxed
     splat spread in place (a poly array, or a scalar the splat normalized
     into one): a typed parameter unboxes. Inference widens a parameter a
     boxed splat reaches to poly, unless an --rbs seed pins it, so the pinned
     one is where a boxed element met a typed slot and the C did not compile;
     the seed is asserted there, as for a boxed argument (#3412). */
  if ((gathered || set == TY_POLY) && sp && !ty_is_untyped(sp->type)) {
    Buf ck; memset(&ck, 0, sizeof ck);
    if (sp->rbs_seeded)
      emit_rbs_checked_text_nil(c, sp->type, m->pnames[i], eb.p ? eb.p : "sp_box_nil()",
                                sp->rbs_decl_type == TY_UNKNOWN ? -1 : sp->rbs_nilable, &ck);
    else buf_puts(&ck, eb.p ? eb.p : "sp_box_nil()");
    Buf ub; memset(&ub, 0, sizeof ub);
    /* a plain Integer or Float parameter takes the checked conversion; one
       that holds its nil, the oint */
    if (oint_kind(sp->type) && !slot_is_oint(sp))
      buf_printf(&ub, "%s(%s)", sp->type == TY_INT ? "sp_poly_to_i" : "sp_poly_to_f", ck.p);
    else { Repr sr = repr_of_slot(c, sp); emit_unbox_nilable_repr(c, sr, ck.p, &ub); }
    free(ck.p); free(eb.p); eb = ub;
  }
  /* An optional param may fall past the end of a (runtime-sized) splat
     array; the arity check guarantees the required params are present, so
     guard only the optionals and fall back to their default. An optional
     ahead of a required keyword sits below nrequired, which counts that
     keyword, so its default says it is one. */
  if (i >= m->nrequired || (m->pdefault && m->pdefault[i] >= 0)) {
    Buf db; memset(&db, 0, sizeof db);
    emit_conditional_default(c, m, i, &db);
    TyKind pt = sp ? sp->type : TY_INT;
    Buf cb; memset(&cb, 0, sizeof cb);
    buf_printf(&cb, "(%d < (_t%d ? _t%d->len : 0) ? %s : %s)", off, tmp, tmp,
               eb.p ? eb.p : "", db.p ? db.p : default_value_from_compiler(c, pt));
    free(db.p); free(eb.p); eb = cb;
  }
  /* held as a converted read is (arg_read_converts), with the default it
     may fall back to */
  if (handle && hold && eb.p) emit_rooted_conversion_h(c, TY_STRING, 1, eb.p, out);
  else buf_puts(out, eb.p ? eb.p : "");
  free(eb.p);
}

/* Is the value parameter `i` of `m` takes made in the call's own argument
   list by something that allocates: a splat's element or a gathered value
   wrapped in a handle, the rest Array, a converted read or literal, an
   argument or a default that is neither hoisted into a rooted temp nor a
   plain read? */
static int param_made_in_place(Compiler *c, Scope *m, const ArgLayout *L, int i, const int *argv,
                               TyKind splat_at, int argov_from) {
  LocalVar *sp = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
  Repr sr = sp ? repr_of_slot(c, sp) : (Repr){ .as_ty = TY_UNKNOWN };
  TyKind pt = sr.as_ty;
  int dflt = m->pdefault ? m->pdefault[i] : -1;
  int dflt_made = dflt >= 0 && operand_may_allocate(c, dflt) && !subtree_is_plain_value(c, dflt);
  switch (L->from[i]) {
    case ARG_REST: case ARG_GATHERED: return 1;
    case ARG_ELEM:
      return (sr.handle && ty_array_elem(splat_at) == TY_STRING) || dflt_made;
    case ARG_NODE: {
      int n = argv[L->arg[i]];
      if (arg_ran_first(n, argov_from) || arg_wants_root(c, pt, n)) return 0;
      return arg_read_converts_h(c, pt, sr.handle, n) || arg_read_boxes_cell(c, pt, n) ||
             (operand_may_allocate(c, n) && !subtree_is_plain_value(c, n));
    }
    default: return !arg_wants_root(c, pt, -1) && dflt_made;
  }
}
/* Does a String element this call's splat spreads into a shared-handle
   parameter want its handle rooted where it is made? A callee's frame takes
   its parameters at entry, so one handle made in the list is held by then.
   It is lost only where something allocates between its making and that
   entry: a class's `new`, which pools the object before initialize takes
   the parameters (the list leads with nothing there, or with a site
   class's class, emit_ctor_rt_arg: an initialize of a site's family holds
   them under a super too; a method's or a super's leads with self), or a
   second value of the list made in place. */
static int elems_want_hold(Compiler *c, Scope *m, const ArgLayout *L, const int *argv,
                           const char *lead, TyKind splat_at, int argov_from) {
  if (m->name && is_initialize_name(m->name) && (!lead[0] || cplan_rt_family(c, m->class_id))) return 1;
  int made = 0;
  for (int i = 0; i < m->nparams && made < 2; i++)
    made += param_made_in_place(c, m, L, i, argv, splat_at, argov_from);
  return made >= 2;
}

void emit_args_filled(Compiler *c, int callee_idx, int argsNode, const char *lead, Buf *out) {
  int argc = 0;
  const int *argv = argsNode >= 0 ? nt_arr(c->nt, argsNode, "arguments", &argc) : NULL;
  emit_args_filled_argv(c, callee_idx, argv, argc, argsNode, lead, out);
}

/* The rest array a call binds, held in a temp declared and rooted in the
   enclosing frame and assigned in place, so the arguments still run in the
   call's order. It is a fresh array nothing else holds, and the callee is not
   bound to root it before it allocates: sp_X_new allocates the object before
   initialize roots its parameters, a method that captures its rest in a block
   or a Thread allocates the cell first, and the call's later arguments (a
   keyword value, a block's proc) allocate before either runs. It is held as
   arg_wants_root holds any fresh argument. A root the rendering takes inside
   its own statement expression pops when that expression ends, and a
   converted or empty rest has none; emit_rest_pack_kwh's general case already
   holds its array this way. `boxed` when the rendering boxes the array for a
   poly slot. See codegen_internal.h. */
void emit_rest_held(int boxed, const char *text, Buf *out) {
  int t = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, boxed ? "sp_RbVal _t%d = sp_box_nil();\n" : "sp_PolyArray *_t%d = NULL;\n", t);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, boxed ? "SP_GC_ROOT_RBVAL(_t%d);\n" : "SP_GC_ROOT(_t%d);\n", t);
  buf_printf(out, "(_t%d = %s)", t, text ? text : (boxed ? "sp_box_nil()" : "sp_PolyArray_new()"));
}

/* A strict parameter (param_strict) takes its argument plain: a value
   that can be nil raises at the call the error the callee's first use would
   have raised. Every positional runs first, in source order, into a temp;
   then each strict one is checked in the callee's order (ord); each is bound
   (view_bind) to what the binder below reads. Without a prelude to run them
   in, each strict argument is checked where it is passed. */
static void emit_strict_args(Compiler *c, int mi, const int *argv, int pos_argc, int kwh, const ArgLayout *L) {
  Scope *m = &c->scopes[mi];
  int sj[16], sn = 0;
  for (int j = 0; kwh < 0 && j < m->nparams && j < 16 && j < L->n; j++)
    if (L->from[j] == ARG_NODE && L->arg[j] >= 0 && L->arg[j] < pos_argc &&
        param_strict(c, mi, j, NULL, NULL) &&
        (repr_has_opt(c, argv[L->arg[j]]) || repr_of(c, argv[L->arg[j]]).kind == RK_BOXED)) sj[sn++] = j;
  if (sn == 0) return;
  /* the checks in the callee's order */
  for (int a = 1; a < sn; a++)
    for (int b = a; b > 0; b--) {
      int oa = 0, ob = 0;
      param_strict(c, mi, sj[b - 1], NULL, &oa); param_strict(c, mi, sj[b], NULL, &ob);
      if (oa > ob) { int t = sj[b]; sj[b] = sj[b - 1]; sj[b - 1] = t; }
    }
  Buf *pre = g_pre;
  int held[16];
  for (int i = 0; i < 16; i++) held[i] = -1;
  if (pre && pos_argc <= 16) {
    for (int i = 0; i < pos_argc; i++) {
      int v = argv[i], strict = -1;
      for (int q = 0; q < sn; q++) if (L->arg[sj[q]] == i) strict = sj[q];
      Repr r = repr_of(c, v);
      TyKind vt = r.as_ty;
      /* a boxed argument is held as the parameter's oint: unboxed, its nil kept */
      if (strict >= 0 && r.kind != RK_OPT) { LocalVar *pl = scope_local(m, m->pnames[strict]); vt = pl ? pl->type : TY_INT; }
      int t = ++g_tmp; held[i] = t;
      Buf vb; memset(&vb, 0, sizeof vb);
      Buf *sv = g_pre; g_pre = pre;
      if (strict >= 0) emit_oint_expr(c, v, vt, &vb); else emit_expr(c, v, &vb);
      g_pre = sv;
      emit_indent(pre, g_indent);
      if (strict >= 0) buf_printf(pre, "%s _t%d = %s;\n", oint_ctype(vt), t, vb.p ? vb.p : oint_nil(vt));
      else {
        buf_printf(pre, "__typeof__(%s) _t%d = %s;", vb.p ? vb.p : "0", t, vb.p ? vb.p : "0");
        if (r.kind == RK_BOXED || vt != TY_STR_RANGE)
          emit_operand_root(c, r.kind == RK_BOXED ? TY_POLY : vt, 0, t, pre);
        buf_puts(pre, "\n");
        view_bind_temp(v, t);
      }
      free(vb.p);
    }
  }
  for (int q = 0; q < sn; q++) {
    int i = L->arg[sj[q]], v = argv[i];
    const char *what = NULL;
    int kd = param_strict(c, mi, sj[q], &what, NULL);
    LocalVar *pl = scope_local(m, m->pnames[sj[q]]);
    Repr r = repr_of(c, v);
    TyKind vt = oint_kind(r.as_ty) ? r.as_ty : (pl ? pl->type : TY_INT);
    const char *fn = kd == 1 ? (vt == TY_FLOAT ? "sp_ofloat_val" : "sp_oint_val")
                             : (vt == TY_FLOAT ? "sp_ofloat_opnd_in" : "sp_oint_opnd_in");
    /* a boxed argument the binder still reads as a box (a local that only
       holds nil): the checked value goes back into one, which the binder
       unboxes again */
    const char *bx = r.kind != RK_BOXED || oint_kind(r.as_ty) ? NULL : vt == TY_FLOAT ? "sp_box_float" : "sp_box_int";
    if (held[i] >= 0) {
      int tv = ++g_tmp;
      emit_indent(pre, g_indent);
      buf_printf(pre, "%s _t%d = %s(_t%d, \"%s\");\n", c_type_name(vt), tv, fn, held[i], what ? what : "");
      if (bx) view_bind(v, "%s(_t%d)", bx, tv);
      else view_bind_temp(v, tv);
    }
    else {
      Buf ob; memset(&ob, 0, sizeof ob); emit_oint_expr(c, v, vt, &ob);
      if (bx) view_bind(v, "%s(%s(%s, \"%s\"))", bx, fn, ob.p ? ob.p : oint_nil(vt), what ? what : "");
      else view_bind(v, "%s(%s, \"%s\")", fn, ob.p ? ob.p : oint_nil(vt), what ? what : "");
      free(ob.p);
    }
  }
}

/* The first parameter of the enclosing method a `callee(...)` forwards: a
   leading concrete param before `...` (`def f(a, ...)`) is NOT forwarded,
   the forward carries only the __fwd_ slots (and synthesized keyword
   params), so the forward starts at the first __fwd_ slot. A `def f(a, ...)`
   whose `...` is empty at every call site has no such slot, and forwards
   NOTHING: starting at 0 there handed `a` on -- `method_missing(symbol, ...)`
   calling `public_send(symbol, ...)` bound the name symbol to the arm's rest
   parameter. A scope that is no `(...)` def (a block's, a clone's) keeps
   forwarding all of its parameters. */
static int fwd_slot_base(Compiler *c, Scope *encl) {
  int fwd_base = 0;
  while (fwd_base < encl->nparams &&
         (!encl->pnames[fwd_base] ||
          strncmp(encl->pnames[fwd_base], "__fwd_", 6) != 0)) fwd_base++;
  if (fwd_base < encl->nparams) return fwd_base;
  int pn = encl->def_node >= 0 ? nt_ref(c->nt, encl->def_node, "parameters") : -1;
  int kwr = pn >= 0 ? nt_ref(c->nt, pn, "keyword_rest") : -1;
  if (kwr >= 0 && nt_kind(c->nt, kwr) == NK_ForwardingParameterNode) return encl->nparams;
  return 0;   /* no __fwd_ slot and no `...` of its own: forward all */
}

/* A rest takes the middle arguments, stopping before the posts. The
   ordered binder roots the result itself. A call that takes it directly
   needs a root unless the pack already provided one. */
static void emit_layout_rest(Compiler *c, Scope *m, const ArgLayout *L, const int *argv,
                             int tmp, TyKind at, int ordered, Buf *out) {
  int i = m->rest_idx, end = L->rest_argc - m->npost_rest;
  Buf rest = {0}, box = {0};
  int framed = 0;
  if (tmp >= 0)
    emit_rest_from_splat_and_argv(tmp, at, i - L->splat, c, L->splat + 1, end, argv, &rest);
  else
    framed = emit_rest_pack_kwh(c, i, end, argv, L->rest_kwh, &rest);
  LocalVar *rp = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
  int boxed = rp && rp->type == TY_POLY;
  const char *value = rest.p ? rest.p : "sp_PolyArray_new()";
  if (boxed) {
    emit_boxed_text(c, TY_POLY_ARRAY, value, &box);
    value = box.p;
  }
  if (ordered || framed) buf_puts(out, value);
  else emit_rest_held(boxed, value, out);
  free(box.p);
  free(rest.p);
}

/* Can the call leave parameter i to its default? */
static int call_fills_default(Compiler *c, Scope *m, const ArgLayout *L, int i) {
  if (L->from[i] == ARG_DEFAULT) return 1;
  if (!m->pdefault || m->pdefault[i] < 0) return 0;
  if (L->from[i] == ARG_BY_NAME)
    return i != m->kwrest_idx &&
           !(L->kwh >= 0 && m->pnames[i] && kwh_lookup(c->nt, L->kwh, m->pnames[i]) >= 0);
  return L->from[i] == ARG_ELEM || L->from[i] == ARG_GATHERED;
}

/* Does a call fill two or more defaults, one of which runs code? Then the
   call binds every value in order to a rooted local, as an argument list
   does once two of its arguments can observe each other
   (emit_args_filled_argv, n_se): a default is spelled in the call, or
   hoisted into the prelude when it builds a value (emit_arg_rooted), so
   without the binding the hoist reorders them. A default that logs runs
   after one that allocates, and a read that a later default rebinds sees it
   rebound (`def m(a = X, b = swap)`, `def <=>(o, a = $v, b = bump)`). The
   defaults a call can fill are omitted arguments, slots a splat might
   miss and keywords its keyword hash does not name (a dispatch arm passes
   none, so every keyword with a default is filled); the `**kwrest` is not
   one. Direct calls and dispatch arms share this decision. */
int call_defaults_ordered(Compiler *c, Scope *m, const ArgLayout *L) {
  if (default_refs_earlier_param(c, m)) return 1;
  int filled = 0, effect = 0;
  for (int i = 0; i < m->nparams; i++) {
    if (!call_fills_default(c, m, L, i)) continue;
    int d = m->pdefault ? m->pdefault[i] : -1;
    /* A runtime splat can leave this parameter unfilled. Keep a
       freshly made value alive past the conditional that chose it. */
    if (d >= 0 && L->from[i] != ARG_DEFAULT && L->from[i] != ARG_BY_NAME && operand_may_allocate(c, d)) return 1;
    filled++;
    if (d >= 0 && subtree_has_side_effect(c, d)) effect = 1;
  }
  /* Even one default may mutate the Hash supplying later keywords. */
  return effect && (filled >= 2 || L->kw.spread);
}

/* Is a keyword's key or value one CRuby 4.0 reads without copying the
   call's splat first: a literal or a plain read, or an Array of them? */
static int kw_value_plain(const NodeTable *nt, int x) {
  switch (nt_kind(nt, x)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_RationalNode: case NK_ImaginaryNode:
    case NK_StringNode: case NK_SymbolNode: case NK_RegularExpressionNode: case NK_LambdaNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_SelfNode:
    case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode: case NK_GlobalVariableReadNode:
    case NK_ClassVariableReadNode: case NK_ConstantReadNode: case NK_ConstantPathNode:
    case NK_NumberedReferenceReadNode: case NK_BackReferenceReadNode:
      return 1;
    case NK_ArrayNode: {
      int n = 0; const int *el = nt_arr(nt, x, "elements", &n);
      for (int i = 0; i < n; i++) if (!kw_value_plain(nt, el[i])) return 0;
      return 1;
    }
    default: return 0;
  }
}

/* The operands of a call with keywords, ahead of the defaults it fills. A
   spread is copied only where a later operand or such a default runs code
   that may change its source. CRuby takes the elements of the one splat
   of such a call after the positionals that follow it, unless a keyword
   is more than a plain read: `m(*b, b.pop, k: 5)` spreads what the pop
   left, and `m(*b, b.pop, k: f)` what b held before it. */
static void emit_operands_before_defaults(Compiler *c, Scope *m, const ArgLayout *L, const int *argv, int argc, int kwh) {
  const NodeTable *nt = c->nt;
  int dflt_runs = 0, nsplat = 0, kn = 0, plain = 1;
  for (int i = 0; m->pdefault && i < m->nparams && !dflt_runs; i++)
    dflt_runs = m->pdefault[i] >= 0 && call_fills_default(c, m, L, i) && subtree_may_change_object(c, m->pdefault[i]);
  const int *el = nt_arr(nt, kwh, "elements", &kn);
  for (int j = 0; j < kn && plain; j++) {
    int key = kw_operand_key(nt, el[j]), v = nt_ref(nt, el[j], "value");
    plain = (key < 0 || kw_value_plain(nt, key)) && (v < 0 || kw_value_plain(nt, v));
  }
  for (int i = 0; i < argc; i++) nsplat += nt_kind(nt, argv[i]) == NK_SplatNode;
  int kw_runs = 0, late = -1, start = g_argov.n;
  for (int j = 0; j < kn && !kw_runs; j++) kw_runs = dispatch_operand_runs(c, el[j]);
  for (int i = 0; i < argc; i++) {
    if (nt_kind(nt, argv[i]) != NK_SplatNode) { emit_arg_first(c, argv[i], 1, g_pre); continue; }
    int later = kw_runs;
    for (int j = i + 1; j < argc && !later; j++) later = subtree_may_change_object(c, argv[j]);
    if (later && (nsplat > 1 || !plain)) { emit_arg_first(c, argv[i], 1, g_pre); continue; }
    /* the Array itself, which a later operand may still change */
    int x = nt_ref(nt, argv[i], "expression");
    if (x < 0) continue;
    emit_arg_first(c, x, 1, g_pre);
    if (dflt_runs && nsplat > 1) emit_splat_copy(c, x, start);
    else if (dflt_runs) late = x;
  }
  if (late >= 0) emit_splat_copy(c, late, start);
  for (int j = 0; j < kn; j++) {
    int later = dflt_runs;
    for (int k = j + 1; k < kn && !later; k++) later = dispatch_operand_runs(c, el[k]);
    emit_kw_arg_first(c, el[j], later);
  }
}

/* See codegen_internal.h. */
void emit_args_filled_argv(Compiler *c, int callee_idx, const int *argv, int argc, int argsNode,
                           const char *lead, Buf *out) {
  if (callee_idx < 0 || callee_idx >= c->nscopes) {
    for (int i = 0; i < argc; i++) {
      buf_puts(out, i == 0 ? lead : ", ");
      emit_expr(c, argv[i], out);
    }
    return;
  }
  Scope *m = &c->scopes[callee_idx];
  const NodeTable *nt = c->nt;
  /* `bar(...)`: the ArgumentsNode holds a single ForwardingArgumentsNode.
     Forward the enclosing `def foo(...)` method's synthesized __fwd_* params
     directly to the callee, positionally (#1288). The compiler already knows
     foo's args; no rest array / splat is materialized. */
  if (nt_argv_only_forwarding(nt, argv, argc)) {
    char amsg[512];
    if (fwd_arity_count_error(c, m, argv[0], amsg, sizeof amsg)) {
      emit_arity_presence(c, m);
      emit_argument_error(amsg);
      for (int i = 0; i < m->nparams; i++) {
        buf_puts(out, i == 0 ? lead : ", ");
        int dflt = m->pdefault ? m->pdefault[i] : -1;
        if (m->pdefault) m->pdefault[i] = -1;
        emit_arg_or_default(c, m, i, -1, out);
        if (m->pdefault) m->pdefault[i] = dflt;
      }
      return;
    }
    Scope *encl = comp_scope_of(c, argv[0]);
    /* the enclosing method's leading concrete params are not forwarded
       (fwd_slot_base) */
    int fwd_base = encl ? fwd_slot_base(c, encl) : 0;
    for (int i = 0; i < m->nparams; i++) {
      buf_puts(out, i == 0 ? lead : ", ");
      int ei = fwd_base + i;
      if (encl && ei < encl->nparams) {
        LocalVar *ep = scope_local(encl, encl->pnames[ei]);
        LocalVar *mp = scope_local(m, m->pnames[i]);
        TyKind et = ep ? ep->type : TY_POLY;
        TyKind mt = mp ? mp->type : TY_POLY;
        char txt[80]; snprintf(txt, sizeof txt, "lv_%s", encl->pnames[ei]);
        if (mt == TY_POLY && et != TY_POLY) emit_boxed_repr(c, repr_rendered(c, et, ep && repr_of_slot(c, ep).handle), txt, out);
        else buf_puts(out, txt);
      }
      else emit_arg_rooted(c, m, i, -1, 0, out);
    }
    return;
  }
  /* Separate trailing keyword-hash arg (if any) from positional args. */
  int kwh = -1;
  int pos_argc = argc;
  if (nt_argv_kwh(nt, argv, argc) >= 0) {
    kwh = argv[argc - 1];
    pos_argc = argc - 1;
  }
  /* Which argument each positional parameter takes. A keyword hash that
     binds positionally is one more argument, and with a leading optional it
     moves the others too: `def h(a = {}, c)` called `h(1, k: 9)` gives `a`
     the 1 and `c` the hash. */
  ArgLayout L;
  arg_layout(c, m, argv, pos_argc, kwh, 0, &L);
  int argov_saved = g_argov.n;
  emit_call_arity_check(c, m, argc, argv);
  /* A count the check judged wrong here, or a keyword a `**nil` method
     refuses, raises once the arguments have run (in the prelude, which
     emit_call_arity_check wrote): the call after it never runs. Its
     parameters take what a missing argument takes, not the arguments: a
     String passed to an Integer parameter it can never reach was refused at
     compile time, or written into the Integer slot as C that does not
     compile, in a dispatch arm for a class whose method the call cannot
     bind (`k.m("s", :sym)` where one class's `m` takes one argument). */
  {
    KwPlan P;
    kw_plan(c, m, kwh, &P);
    char amsg[512];
    int surely = (P.role == KWH_REFUSED && P.literal) ||
                 (!nt_argv_has_splat(nt, argv, pos_argc) && P.count != KWC_NONEMPTY &&
                  arity_count_error(c, m, pos_argc + P.count, amsg, sizeof amsg));
    if (surely) {
      /* (a default is not spelled: it may read an earlier parameter, which
         this call binds to nothing) */
      for (int i = 0; i < m->nparams; i++) {
        buf_puts(out, i == 0 ? lead : ", ");
        int dflt = m->pdefault ? m->pdefault[i] : -1;
        if (m->pdefault) m->pdefault[i] = -1;
        emit_arg_or_default(c, m, i, -1, out);
        if (m->pdefault) m->pdefault[i] = dflt;
      }
      view_unbind(argov_saved);
      arg_layout_free(&L);
      return;
    }
  }
  emit_strict_args(c, callee_idx, argv, pos_argc, kwh, &L);

  /* Detect double-splat (**hash) inside kwh: AssocSplatNode wrapping a hash expr.
     Pre-evaluate the hash to a temp so we can do per-param lookups. */
  int kw_merged = kwh_merged(c, m, kwh);
  int ordered = m->nparams <= ORDERED_BIND_MAX && call_defaults_ordered(c, m, &L);
  if (ordered && kwh >= 0) {
    /* Supplied operands precede every default. The first default can
       mutate a ** source before a later keyword or keyword rest binds. */
    emit_operands_before_defaults(c, m, &L, argv, pos_argc, kwh);
  }
  else if (L.kw.args_first || kwh_runs_ahead(c, m, kwh)) emit_args_run(c, argv, argc);
  /* the splat spread in place runs into its temp ahead of the call, so the
     arguments written to its left run first, into theirs: `m(lg(1), *lg(a))`
     ran lg(a) first */
  else if (!emit_args_before_binding(c, m, argv, argc, g_pre) && L.splat > 0)
    emit_args_in_source_order(c, argv, L.splat, g_pre);
  TyKind ds_hash_type = TY_UNKNOWN;
  int ds_hash_tmp = emit_ds_hash_materialize(c, m, kwh, &ds_hash_type);

  /* Find the first SplatNode in positional args. If it comes before rest_idx
     (or before nparams for rest-less methods), pre-evaluate it to a temp so
     we can index into it per fixed param. */
  int splat_idx = -1;  /* index into argv[] of the SplatNode */
  int splat_tmp = -1;  TyKind splat_at = TY_UNKNOWN;
  /* A call whose count is the run time's gathers every positional into one
     array, as CRuby does, then checks the count and binds from it. */
  int splat_all = L.gather;
  if (splat_all) {
    splat_idx = 0; splat_tmp = emit_splat_gather(c, m, argv, &L);
    splat_at = TY_POLY_ARRAY;
  }
  for (int k = 0; k < pos_argc && !splat_all; k++) {
    if (argv && nt_kind(nt, argv[k]) == NK_SplatNode) {
      int need_expand = (m->rest_idx >= 0 && k < m->rest_idx) ||
                        (m->rest_idx < 0 && k < m->nparams);
      if (need_expand) {
        splat_idx = k;
        if (k == L.splat) {
          splat_tmp = emit_splat_in_place(c, argv[k], &splat_at);
          int gv = emit_splat_given_count(c, m, &L, splat_tmp);
          if (gv >= 0) {
            char gvn[32]; snprintf(gvn, sizeof gvn, "_t%d", gv);
            emit_positional_count_check(c, m, gvn);
          }
        }
      }
      else if (m->rest_idx < 0) emit_unreached_splat_count(c, m, argv, argc, pos_argc, &L.kw);
      break;
    }
  }
  /* the keywords a `**` brings, judged once the count has been: CRuby
     counts first, so `def r(a, k:)` called `r(*[], **h)` is given 0 */
  emit_ds_kwarg_check(c, m, kwh, ds_hash_tmp, ds_hash_type);
  /* GC hazard: a freshly-allocated heap argument sits in an unrooted C
     temporary while the rest of the call is evaluated AND while the callee
     runs. Either a later argument or the callee's own body can trigger a
     collection that sweeps it -- and a constructor (sp_X_new) always
     allocates, so even `Ray.new(Vec.new(...), eye)` is exposed. Pre-evaluate
     each allocating heap arg into a rooted temp, left to right; emit_expr
     substitutes the temp via g_argov. Plain positional calls only -- the
     splat/kwarg machinery has its own evaluation order. */
  /* A parameter default that references an earlier parameter (`def f(a, b=a*2)`
     or `def f(a:, b: a*2)`) must be evaluated with that parameter bound. Ruby
     evaluates defaults left-to-right in the callee; spinel fills them at the
     call site, where the sibling's binding is absent, so a naive emit produces
     an undeclared `lv_<sibling>`. Bind each param to a uniquely-named call-site
     temp in order, registering a rename so a later default reads the earlier
     temp, then pass the temps. A *rest, its posts and a **kwrest are hoisted the
     way the path below binds them: leaving them out let
     `def m(n, *r, k: n + r.size)` and `def h(x, z = x * 2, **kw)` emit the
     default against a parameter nothing at the call site declared. A keyword
     a `**h` may supply is read out of h, its default under the same renames.
     A gather binds each positional from the gathered array, its default under
     the renames too. A call that fills two or more defaults, one of which
     runs code, takes the same path for the order alone
     (call_defaults_ordered). */
  if (ordered && (splat_idx < 0 || splat_tmp >= 0)) {
    int uid = ++g_tmp;
    int ren_base = g_ren.n;
    char tmpnames[ORDERED_BIND_MAX][64];
    for (int i = 0; i < m->nparams; i++) {
      LocalVar *plv = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
      TyKind pt = plv ? plv->type : TY_POLY;
      int is_rest = L.from[i] == ARG_REST, is_kwrest = i == m->kwrest_idx;
      int from_gather = L.from[i] == ARG_GATHERED || L.from[i] == ARG_ELEM;
      int provided = L.from[i] == ARG_NODE ? argv[L.arg[i]] : L.from[i] == ARG_KWH ? kwh : -1;
      /* only a keyword parameter binds a key by name; a keyword hash no
         parameter takes is one more positional argument, and fills the
         first unfilled slot -- the rules the path below follows (#4869) */
      if (provided < 0 && kwh >= 0 && !kw_merged && m->pnames[i] && callee_has_kwarg(c, m, m->pnames[i]))
        provided = kwh_lookup(nt, kwh, m->pnames[i]);
      Buf vb; memset(&vb, 0, sizeof vb);
      /* A provided (caller) argument is emitted with the sibling-param renames
         OFF -- only a callee default expression should resolve param references
         to the hoisted temps. */
      RenHide act;
      int hid = !from_gather && (provided >= 0 || is_rest || is_kwrest);
      if (hid) ren_hide(&act, ren_base);
      if (from_gather && !splat_all)
        emit_elem_param(c, m, i, L.arg[i], splat_tmp, splat_at, 0, 0, &vb);
      else if (from_gather)
        emit_gathered_param(c, m, i, splat_tmp, &vb);
      else if (is_rest)
        emit_layout_rest(c, m, &L, argv, splat_tmp, splat_at, 1, &vb);
      else if (is_kwrest) {
        int krhash = emit_kwrest_collect(c, m, kwh, ds_hash_tmp, ds_hash_type, argsNode);
        if (pt == TY_POLY) buf_printf(&vb, "sp_box_obj(_t%d, SP_BUILTIN_SYM_POLY_HASH)", krhash);
        else buf_printf(&vb, "_t%d", krhash);
      }
      else if (provided < 0 && ds_hash_tmp >= 0 && m->pnames[i] && callee_has_kwarg(c, m, m->pnames[i]))
        emit_ds_param_extract(c, m, i, ds_hash_tmp, ds_hash_type, &vb);
      else emit_arg_or_default(c, m, i, provided, &vb);
      if (hid) ren_unhide(&act);
      emit_pd_param_bind(c, m, i, uid, vb.p, tmpnames[i], sizeof tmpnames[0]);
      free(vb.p);
    }
    emit_pd_cell_copyback(c, m, uid, tmpnames);
    g_ren.n = ren_base;  /* pop the renames before emitting the call args */
    for (int i = 0; i < m->nparams; i++) {
      buf_puts(out, i == 0 ? lead : ", ");
      buf_puts(out, tmpnames[i]);
    }
    view_unbind(argov_saved);
    arg_layout_free(&L);
    return;
  }

  /* the rooted temp each positional argument was hoisted into, or 0
     (emit_arg_rooted passes such a temp as it is) */
  int *held = splat_idx < 0 && kwh < 0 && argv && pos_argc > 0 ? sp_xcalloc((size_t)pos_argc, sizeof *held) : NULL;
  if (splat_idx < 0 && kwh < 0 && argv) {
    /* Ruby evaluates arguments left to right; C leaves a call's operand order
       unspecified (gcc walks it right to left). Once two arguments can observe
       each other's side effects, every one of them but the last has to be
       sequenced into a temp -- including scalars, which need no root. */
    int last_se = -1, last_root = -1, hoisted_str = 0;
    for (int k = 0; k < pos_argc && k < m->nparams; k++) {
      if (subtree_has_side_effect(c, argv[k])) last_se = k;
      TyKind atk = repr_as_ty(c, argv[k]);
      NodeKind akk = nt_kind(nt, argv[k]);
      if ((atk == TY_POLY || needs_root(atk) || atk == TY_STR_RANGE) &&
          akk != NK_SplatNode && akk != NK_LocalVariableReadNode &&
          akk != NK_InstanceVariableReadNode && akk != NK_ConstantReadNode &&
          akk != NK_SelfNode && akk != NK_NilNode && akk != NK_StringNode &&
          !arg_ran_first(argv[k], argov_saved) && !view_held(argv[k]) &&
          subtree_allocates(c, argv[k]))
        last_root = k;
    }
    for (int k = 0; k < pos_argc && k < m->nparams; k++) {
      argov_reserve();   /* past MAX_ARG_OVERRIDE arguments too */
      TyKind at = repr_as_ty(c, argv[k]);
      /* An argument emit_ctype would spell `void` has no C storage to
         sequence into -- `void _tN = ...` is not a declaration C accepts.
         Nor is there anything to sequence: a valueless argument is a raise
         fallback (an unresolved call becomes sp_raise_nomethod), which does
         not return, so no sibling can observe it. Leave it to the argument
         slot below, which coerces it to the parameter's type. */
      int has_storage = ty_is_object(at) || c_type_name(at) != NULL;
      NodeKind ak = nt_kind(nt, argv[k]);
      int const_lit = (ak == NK_IntegerNode || ak == NK_FloatNode ||
                       ak == NK_TrueNode || ak == NK_FalseNode ||
                       ak == NK_NilNode || ak == NK_SymbolNode ||
                       ak == NK_StringNode || ak == NK_SelfNode);
      /* Any non-literal argument before a later side-effecting argument can
         observe that later argument's mutation if left inline (either because
         the later argument is hoisted into g_pre or under right-to-left C
         argument evaluation), so sequence it into a temp in left-to-right
         order. */
      int seq = (has_storage &&
                 ((k < last_se && !const_lit) ||
                  (k < last_root && subtree_has_side_effect(c, argv[k])) ||
                  (hoisted_str && k <= last_se)));
      /* a String Range is two Strings by value, each rooted as a local's are */
      int root = (at == TY_POLY || needs_root(at) || at == TY_STR_RANGE);
      if (!root && !seq) continue;
      /* a splat at/after the rest slot (splat_idx only marks splats needing
         ELEMENT expansion) is consumed by the rest collection below, which
         evaluates and roots the operand itself -- hoisting here both
         double-evaluates it and emits an ill-typed sp_RbVal temp (the splat
         lowers to sp_PolyArray*) (#3242) */
      if (ak == NK_SplatNode) continue;
      /* one the call ran first (emit_args_before_binding) reads its temp, and
         so does one an outer emitter bound to a rooted temp */
      if (arg_ran_first(argv[k], argov_saved) || view_held(argv[k])) continue;
      /* a bare read is already rooted where it lives */
      if ((ak == NK_LocalVariableReadNode ||
                       ak == NK_InstanceVariableReadNode ||
                       ak == NK_ConstantReadNode ||
                       ak == NK_SelfNode || ak == NK_NilNode ||
                       ak == NK_StringNode)) root = 0;
      /* only a fresh allocation needs protecting; a non-allocating heap
         expression (e.g. a ternary over two already-live reads) does not.
         Asked without the decision registry: a global or a class variable
         is lent as its slot, and a temp here would be a copy of it. */
      else if (!subtree_allocates(c, argv[k])) root = 0;
      if (!root && !seq) continue;
      int ht = ++g_tmp;
      /* Evaluate into a side buffer first: the expression may push its own
         setup into g_pre, which must be fully flushed before this temp's
         declaration line is written. */
      Buf hb; memset(&hb, 0, sizeof hb);
      /* a write to a shared-string local handed to a mutable-string parameter
         is sequenced as the local's handle, which is what the slot takes */
      LocalVar *hp = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
      if (repr_of_slot(c, hp).handle &&
          emit_strbuf_local_write_handle(c, argv[k], &hb)) {
        emit_indent(g_pre, g_indent);
        emit_root_ptr(g_pre, "sp_String", ht, hb.p, "\n");
        free(hb.p);
        view_hold_handle(view_bind_temp(argv[k], ht));
        if (held) held[k] = ht;
        continue;
      }
      /* any other write whose slot holds the shared String handle runs
         with its handle taken, which a box or a handle slot binds
         (emit_arg_temp, ran_first_handle) */
      if (repr_write_share(c, nt_paren_single(c->nt, argv[k]))) { emit_arg_temp(c, argv[k]); if (ty_is_string(at)) hoisted_str = 1; continue; }
      if ((ty_is_string(at)) && arg_native_string_tail(c, argv[k]) >= 0) {
        emit_arg_temp(c, argv[k]);
        hoisted_str = 1;
        continue;
      }
      /* an Integer / Float argument that can be nil is held with its nil
         (emit_arg_temp's oint): the plain temp unwrapped it here, ahead of
         the callee, with the wrong error */
      if (oint_kind(at) && repr_has_opt(c, argv[k])) {
        emit_oint_expr(c, argv[k], at, &hb);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(at), ht, hb.p ? hb.p : oint_nil(at));
        free(hb.p);
        view_bind_temp_form(argv[k], ht, 1);
        continue;
      }
      if (at == TY_STRING) emit_strbuf_handle_of(c, argv[k], &hb);
      else emit_expr(c, argv[k], &hb);
      emit_indent(g_pre, g_indent);
      if (at == TY_POLY) {
        buf_printf(g_pre, "sp_RbVal _t%d = %s;", ht, hb.p ? hb.p : "sp_box_nil()");
        if (root) buf_printf(g_pre, " SP_GC_ROOT_RBVAL(_t%d);", ht);
        buf_puts(g_pre, "\n");
      }
      else if (at == TY_STRING && hb.p) {
        /* Hold as a rooted handle (matching emit_arg_temp) so later arguments
           that grow or replace the String preserve its identity and content. */
        emit_root_ptr(g_pre, "sp_String", ht, hb.p, "\n");
        free(hb.p);
        ran_first_bind_read(argv[k], ht);
        hoisted_str = 1;
        continue;
      }
      else {
        emit_ctype(c, at, g_pre);
        buf_printf(g_pre, " _t%d = %s;", ht, hb.p ? hb.p : "0");
        if (root && at == TY_STR_RANGE) { buf_puts(g_pre, " "); emit_gc_root_tmp_refs(c, at, ht, g_pre); }
        else if (root) buf_printf(g_pre, " SP_GC_ROOT(_t%d);", ht);
        buf_puts(g_pre, "\n");
      }
      free(hb.p);
      { int hs = view_bind_temp(argv[k], ht); if (root) view_hold(hs); }
      if (held && root) held[k] = ht;
    }
  }
  for (int i = 0; i < m->nparams; i++) {
    buf_puts(out, i == 0 ? lead : ", ");
    if (L.from[i] == ARG_GATHERED && i == m->rest_idx) {
      Buf rb; memset(&rb, 0, sizeof rb);
      emit_gathered_param(c, m, i, splat_tmp, &rb);
      LocalVar *rp = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
      emit_rest_held(rp && rp->type == TY_POLY, rb.p, out);
      free(rb.p);
    }
    else if (L.from[i] == ARG_GATHERED)
      emit_gathered_param(c, m, i, splat_tmp, out);
    else if (L.from[i] == ARG_REST)
      emit_layout_rest(c, m, &L, argv, splat_tmp, splat_at, 0, out);
    else if (L.from[i] == ARG_ELEM)
      emit_elem_param(c, m, i, L.arg[i], splat_tmp, splat_at, splat_all,
                      elems_want_hold(c, m, &L, argv, lead, splat_at, argov_saved), out);
else {
      /* Check if this param has a keyword match (lookup by param name in kwh).
         Only a true KEYWORD param consumes a key -- a positional param whose
         name happens to match (e.g. `def target(a, **info)` called as
         `target(a, **info)`, the forwarding idiom) must take the provided
         positional below, not steal the key from the kwargs. Same rule the
         keyword-rest collection applies via callee_has_kwarg. */
      int is_kwparam = m->pnames[i] && callee_has_kwarg(c, m, m->pnames[i]);
      int kv = (kwh >= 0 && is_kwparam && !kw_merged) ? kwh_lookup(nt, kwh, m->pnames[i]) : -1;
      if (kv >= 0) {
        emit_arg_rooted(c, m, i, kv, 0, out);
      }
      else if (ds_hash_tmp >= 0 && is_kwparam && i != m->kwrest_idx) {
        /* Double-splat: extract param by name from the pre-eval'd hash. */
        emit_ds_param_extract(c, m, i, ds_hash_tmp, ds_hash_type, out);
      }
      else if (m->kwrest_idx >= 0 && i == m->kwrest_idx) {
        /* Collect remaining (unbound) keyword args into a sp_SymPolyHash. When
           the kwrest param is typed poly (sp_RbVal) rather than a concrete
           SymPolyHash* -- as happens forwarding `**kwargs` into a `**extra`
           where the param inference stayed poly -- box the collected hash so it
           matches the C signature (#3176). */
        int krhash = emit_kwrest_collect(c, m, kwh, ds_hash_tmp, ds_hash_type, argsNode);
        LocalVar *krp = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
        if (krp && krp->type == TY_POLY)
          buf_printf(out, "sp_box_obj(_t%d, SP_BUILTIN_SYM_POLY_HASH)", krhash);
        else
          buf_printf(out, "_t%d", krhash);
      }
      else if (L.from[i] == ARG_NODE) {
        /* a declared KEYWORD param is never bound by position: only a
           positional param takes a surplus positional arg here. An unmatched
           keyword param falls through to its default below (#3114). (A `...`
           forwarding method's synthesized positional params are not declared
           keywords, so they still bind here.) A post takes its argument from
           the end of the call's, and a positional after a mid-list splat the
           layout could not gather (`g(1, *m, 4)`) a tail parameter. */
        int av = argv[L.arg[i]];
        LocalVar *pv = scope_local(m, m->pnames[i]);
        if (pv && pv->type == TY_POLY && !(held && held[L.arg[i]]) &&
            struct_box_beside_later(c, av, argv + L.arg[i] + 1, argc - L.arg[i] - 1, scope_is_initialize(m))) {
          /* (a variable's Rational, Complex or Range boxed for a poly
             parameter is a new cell, which a later argument that allocates
             collected, or a constructor's allocation of the object before
             initialize roots its parameters: it goes into a rooted temp) */
          Buf ab; memset(&ab, 0, sizeof ab);
          emit_arg_or_default(c, m, i, av, &ab);
          emit_rooted_operand(c, TY_POLY, av, ab.p ? ab.p : "sp_box_nil()", out);
          free(ab.p);
        }
        else emit_arg_rooted(c, m, i, av, held ? held[L.arg[i]] : 0, out);
      }
      else {
        /* No positional arg and no keyword match. If the param is hash-typed
           (required `def f(attrs)` or optional `def f(opts = {})`) and the
           call site passed a KeywordHashNode (e.g. `f(key: val)`), Ruby packs
           the keywords into that hash parameter -- treat the whole kwh as the
           implicit hash argument rather than using the default. */
        /* a POLY POSITIONAL param (widened over hash + non-hash call sites)
           takes the packed keywords boxed, same as a hash-typed one (#2009).
           A declared KEYWORD param never takes the whole kwh: unmatched
           keyword params fall back to their default. */
        /* ...but only when nothing else consumed those keywords. A declared
           keyword param that took a key means the hash was keywords, not a
           positional argument, and passing it here binds it TWICE:
           `def f(a = nil, k: :default); f(k: 1)` gave `a` the whole `{k: 1}`
           while `k` also bound (#3525). The same call reached the right
           binding as soon as some other call site in the program supplied `a`
           positionally, because then `a` was not poly -- which is why it
           looked environmental and why my own test file, holding both shapes,
           immunised itself. */
        /* ...and only into the FIRST unfilled positional slot. Every later
           one hit this same fallback, so `def f(a = nil, b = nil); f(k: 1)`
           handed the hash to both (found while fixing #4030). */
        emit_arg_rooted(c, m, i, L.from[i] == ARG_KWH ? kwh : -1, 0, out);
      }
    }
  }
  view_unbind(argov_saved);  /* drop this call's hoisted-arg overrides */
  free(held);
  arg_layout_free(&L);
}

/* Number of distinct implementations of call `call`'s `name` across cid's
   subtree (cid + all descendants). >1 means a self/obj call needs runtime
   dispatch. A subclass's alias may name another method of the class that
   defines `name`, so the methods are told apart, not only their classes. */
int dispatch_impl_count(Compiler *c, int call, int cid, const char *name) {
  int impls[256], mis[256], n = 0;
  if (cid < 0 || cid >= c->nclasses) return 0;
  /* cid and its descendants (comp_descendants, less the unreferenced ones
     is_descendant leaves out), not every class with its parent chain: the
     count does not depend on the order */
  int nd = 0;
  const int *ds = comp_descendants(c, cid, &nd);
  for (int di = -1; di < nd; di++) {
    int k = di < 0 ? cid : ds[di];
    if (di >= 0 && c->classes[k].unreferenced) continue;
    MethodLookup ml = { .def_class = -1 };
    int mi = cplan_method_target(c, call, k, name, 0, &ml);
    if (mi < 0) continue;
    int seen = 0;
    for (int j = 0; j < n; j++) if (impls[j] == ml.def_class && mis[j] == mi) seen = 1;
    if (!seen && n < 256) { impls[n] = ml.def_class; mis[n++] = mi; }
  }
  return n;
}

/* Append `, <arg>` for dispatch arm `arm`'s parameter `a`, coercing the shared
   pre-evaluated temp `atmp[a]` (of C type `from`) to that arm's declared param
   type: a concrete value flowing into an sp_RbVal (untyped/poly) param is boxed,
   a poly temp flowing into a concrete param is unboxed, matching types pass raw.
   Different overrides of one method may type the same param differently (#3214). */
/* from_o: the temp is the oint of `from` (the base method's parameter holds
   its nil); an arm's parameter that holds none takes the value, nil
   raising, and one that does takes a plain temp lifted */
static void emit_arm_arg(Compiler *c, Scope *arm, int a, int atmp_id, TyKind from, int from_h, int from_o, Buf *b) {
  char tn[24]; snprintf(tn, sizeof tn, "_t%d", atmp_id);
  TyKind pt = TY_POLY;
  int pt_h = 0, pto = 0;
  if (arm && arm->pnames && a < arm->nparams && arm->pnames[a]) {
    LocalVar *pl = scope_local(arm, arm->pnames[a]);
    if (pl && pl->type != TY_UNKNOWN) {
      Repr pr = repr_of_slot(c, pl);
      pt = pr.as_ty; pt_h = pr.handle;
    }
    pto = pl && oint_kind(pt) && slot_is_oint(pl);
  }
  buf_puts(b, ", ");
  if (from_o && pt == TY_POLY) buf_printf(b, "%s(%s)", from == TY_FLOAT ? "sp_box_ofloat" : "sp_box_oint", tn);
  else if (from_o && pt == from && !pto) buf_printf(b, "%s(%s)", oint_arg(pt), tn);
  else if (!from_o && pt == from && pto) buf_printf(b, "%s(%s)", oint_of(pt), tn);
  else if (pt == TY_POLY && !ty_is_untyped(from)) emit_boxed_repr(c, repr_rendered(c, from, from_h), tn, b);
  /* (a parameter that holds its nil takes the box's oint, nil kept: #9398) */
  else if (from == TY_POLY && !ty_is_untyped(pt) && pto) emit_unbox_nilable_repr(c, repr_rendered(c, pt, pt_h), tn, b);
  else if (from == TY_POLY && !ty_is_untyped(pt)) emit_unbox_repr(c, repr_rendered(c, pt, pt_h), tn, b);
  else if (from == TY_STRING && pt == TY_STRING)
    buf_printf(b, "%s%s%s", str_face_conv_open(from_h, pt_h), tn, str_face_conv_close(from_h, pt_h));
  else buf_puts(b, tn);
}

/* The scope a dispatch arm calls for `kmi`: the method itself when it has a
   symbol, else its proc-form clone -- an inline-only method (a yield, or an
   `&blk` used only by `.call`/`.nil?`) has no function of its own, and its
   arm was dropped, so the ancestor's method ran for that class (#3399 made
   the clone for the poly dispatch). -1 when neither exists. */
static int dispatch_arm_scope(Compiler *c, int kmi) {
  if (kmi < 0) return -1;
  if (scope_has_callable_symbol(c, kmi)) return kmi;
  /* emitted whatever reachability says (codegen.c): nothing names the clone
     until this arm does */
  return scope_proc_form_of(c, kmi);
}

/* Does an arm of a dispatch switch need the call's block as an sp_Proc *? */
static int arm_takes_blk(Scope *s) {
  return s->blk_param && s->blk_param[0] && !s->yields;
}

/* Does an arm's parameter take a String as the shared handle? */
static int arm_param_is_handle(const Compiler *c, const LocalVar *p) {
  return p && repr_of_slot(c, p).handle;
}

/* Do the switch's arms bind call `call`'s arguments differently? The shared path
   evaluates the arguments once, laid out for the base method, and hands every
   arm the same temps. That is only right when every arm takes the same plain
   list: an override with another count, a rest, a keyword or a block slot got
   a C call with the wrong number of arguments, and one with a default got the
   base method's default instead of its own (#4866). */
int dispatch_arms_disagree(Compiler *c, int call, int cid, const char *name) {
  Scope *first = NULL;
  for (int k = 0; k < c->nclasses; k++) {
    if (!is_descendant(c, k, cid)) continue;
    MethodLookup ml = { .def_class = -1 };
    int kmi = dispatch_arm_scope(c, cplan_method_target(c, call, k, name, 0, &ml));
    if (kmi < 0) continue;
    Scope *s = &c->scopes[kmi];
    /* a clone always takes the block, which the shared path never passes; nor
       does it pass one to an arm declaring `&blk` (a bare super's forwarding
       slot included), so `A.new.m(2) { }` with every arm taking it called
       each with one argument short */
    if (s->is_proc_form || arm_takes_blk(s)) return 1;
    if (!first) { first = s; }
    if (s == first) continue;
    if (s->nparams != first->nparams || s->rest_idx != first->rest_idx ||
        s->kwrest_idx != first->kwrest_idx || s->npost_rest != first->npost_rest ||
        arm_takes_blk(s) != arm_takes_blk(first))
      return 1;
    for (int i = 0; i < s->nparams; i++) {
      if ((s->pdefault && s->pdefault[i] >= 0) || (first->pdefault && first->pdefault[i] >= 0))
        return 1;
      if (!s->pnames[i] || !first->pnames[i]) return 1;
      int kw_s = callee_has_kwarg(c, s, s->pnames[i]);
      if (kw_s != callee_has_kwarg(c, first, first->pnames[i])) return 1;
      if (kw_s && !sp_streq(s->pnames[i], first->pnames[i])) return 1;
      /* a String the arms take in different forms -- the shared handle, the
         value -- is one no single temp can be: a Sub whose parameter became
         the handle appended to the base method's copy (#6065) */
      if (arm_param_is_handle(c, scope_local(s, s->pnames[i])) !=
          arm_param_is_handle(c, scope_local(first, first->pnames[i]))) return 1;
    }
  }
  return 0;
}

/* The method the shared temps of a dispatch on cid are laid out for when
   cid's chain has none: the first arm's, which every arm takes alike
   (dispatch_arms_disagree). NULL for none. */
static Scope *dispatch_first_arm(Compiler *c, int call, int cid, const char *name) {
  for (int k = 0; k < c->nclasses; k++) {
    if (!is_descendant(c, k, cid)) continue;
    int kmi = cplan_method_target(c, call, k, name, 0, NULL);
    if (kmi >= 0 && scope_has_callable_symbol(c, kmi)) return &c->scopes[kmi];
  }
  return NULL;
}

/* Is the count of a call's arguments judged ahead of a dispatch's switch,
   against pm? Not when an argument is forwarded or a block argument, nor
   when a parameter is synthesized (every __-prefixed one, a __bam_
   wrapper's too: a receiver-bound wrapper's first one is its receiver, not
   an argument), except where they are the call's (params_are_call_args):
   then the count check is guarded by the method's presence
   (emit_arity_presence). */
static int dispatch_count_judged(Compiler *c, const Scope *pm, const int *argv, int argc) {
  const NodeTable *nt = c->nt;
  if (!pm || (!argv && argc)) return 0;
  for (int k = 0; k < argc; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak == NK_ForwardingArgumentsNode || ak == NK_BlockArgumentNode) return 0;
  }
  if (params_are_call_args(c, pm)) return 1;
  for (int i = 0; i < pm->nparams; i++)
    if (pm->pnames[i] && scope_param_synthesized(c, pm, i)) return 0;
  return 1;
}

/* Does a descendant of cid answer `name` through an attr reader or writer,
   which has no scope to be an arm of its own? */
static int dispatch_accessor_answers(Compiler *c, int call, int cid, const char *name) {
  const char *wbase = NULL;
  int is_wr = (wbase = setter_base(name)) != NULL;
  for (int k = 0; k < c->nclasses; k++) {
    if (!is_descendant(c, k, cid) || dispatch_arm_scope(c, cplan_method_target(c, call, k, name, 0, NULL)) >= 0) continue;
    if (call_attr_target(c, -1, k, name, CT_ATTR, NULL) || (is_wr && call_attr_target(c, -1, k, wbase, CT_ATTR | CT_WRITER, NULL))) return 1;
  }
  return 0;
}

/* See codegen_internal.h. */
int dispatch_count_misfits(Compiler *c, int call, int cid, const char *name) {
  const NodeTable *nt = c->nt;
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || !sp_streq(nt_str(nt, call, "name"), name) ||
      cplan_dispatch_miss(c, call, cid) == CM_NONE || dispatch_accessor_answers(c, call, cid, name))
    return 0;
  Scope *pm = dispatch_first_arm(c, call, cid, name);
  int argc = 0;
  const int *argv = call_args(nt, call, &argc);
  return dispatch_count_judged(c, pm, argv, argc) && call_arity_may_raise(c, pm, argc, argv);
}


/* the temps of arguments an enclosing emission bound that the dispatch
   being emitted passes as they are (emit_dispatch_in), named in g_pre by
   emit_dispatch when the dispatch put anything there */
static int g_disp_outer_t[MAX_ARG_OVERRIDE], g_n_disp_outer = 0;
/* `_t<rtmp> = <arm call>` for an arm whose method is `s`, in the switch's
   form: an arm answering the oint is unwrapped into a plain switch, a plain
   arm lifted into an oint one; a void arm answers nil */
static void emit_disp_arm_assign(Compiler *c, const Scope *s, const char *call,
                                 Repr slot, int rtmp, Buf *b) {
  Repr from = repr_of_ret(c, s);
  TyKind arm_ret = from.as_ty, disp_ret = slot.as_ty;
  /* a void dispatch's int temp is a dummy: an arm answering a value
     (a proc-form clone's box) is run for its effect */
  if (!is_scalar_ret(arm_ret) || !is_scalar_ret(slot.ty)) {
    buf_printf(b, "(void)(%s); _t%d = %s; ", call, rtmp, slot.kind == RK_OPT ? oint_nil(disp_ret) : default_value_from_compiler(c, disp_ret));
    return;
  }
  buf_printf(b, "_t%d = ", rtmp);
  if (slot.kind == RK_BOXED && from.kind != RK_BOXED)
    emit_boxed_ret_call(c, s, call, b);
  /* a proc-form clone answers boxed, whatever slot the switch fills */
  else if (from.kind == RK_BOXED && slot.kind != RK_BOXED) {
    if (slot.kind == RK_OPT) buf_printf(b, "%s(%s)", oint_unbox(disp_ret), call);
    else emit_unbox_repr(c, slot, call, b);
  }
  else if (ty_is_string(disp_ret) && ty_is_object(arm_ret) && comp_ary_is_str(c, ty_object_class(arm_ret)))
    buf_printf(b, "%s(sp_String *)(%s)%s", str_handle_face_open(slot.handle), call, str_handle_face_close(slot.handle));
  else if (ty_is_string(disp_ret) && ty_is_string(arm_ret)) {
    int arm_h = from.handle;
    buf_printf(b, "%s%s%s", str_face_conv_open(arm_h, slot.handle), call, str_face_conv_close(arm_h, slot.handle));
  }
  else if (slot.kind == RK_OPT && from.kind != RK_OPT) buf_printf(b, "%s(%s)", oint_of(disp_ret), call);
  else if (slot.kind != RK_OPT && from.kind == RK_OPT) buf_printf(b, "%s(%s)", oint_arg(arm_ret), call);
  /* ty_unify widens an Integer arm beside a Bignum one: the slot is a pointer */
  else if (disp_ret == TY_BIGINT && arm_ret == TY_INT) buf_printf(b, "sp_bigint_new_int(%s)", call);
  /* an arm answering an object of a class below the switch's: the
     coercion spells the cast C needs */
  else if (slot_takes_subclass(c, disp_ret, arm_ret))
    emit_coerce_text(c, -1, arm_ret, disp_ret, CO_HOLD, call, "a dispatch arm's value", b);
  else buf_puts(b, call);
  buf_puts(b, "; ");
}

/* The call of arm method kmi (of class kd) on selfptr, its argument
   setup into apre and the call itself into call. */
/* The class of the dispatch whose default arm is being written when that
   arm runs a top-level def or Object's method (cplan_self_root_override),
   else -1 (ArmCtx.root_arm): such a method takes no self, or self boxed. */
/* The class an arm's self is cast to for the method kmi that the lookup
   from kd answers: the method's own class where it is an ancestor class of
   kd, whose function takes that class's self (a version entry the lookup
   answers as kd's, `Class.new(Base)` reaching Base's), kd otherwise. */
static int arm_self_class(Compiler *c, int kd, int kmi) {
  int own = c->scopes[kmi].class_id;
  if (own >= 0 && own != kd && is_descendant(c, kd, own) && !comp_class_is_module(c, &c->classes[own])) return own;
  return kd;
}
/* The C struct an arm's self is cast to: a reopened builtin exception's
   methods take the sp_Exception. */
static const char *arm_self_cname(Compiler *c, int k) {
  return class_is_exc_reopen(c, k) ? "Exception" : c->classes[k].c_name;
}
static void emit_dispatch_arm_text(Compiler *c, int kd, int kmi, const char *selfptr,
                                   int argsNode, int blk_tmp, Buf *apre, Buf *call) {
  Scope *s = &c->scopes[kmi];
  if (g_arm.root_arm >= 0) {
    CgPre sv_pre = cg_pre_enter(apre, 0);
    buf_printf(call, "%s(", mc_method(c, s));
    if (s->class_id >= 0) emit_obj_self_box(c, g_arm.root_arm, selfptr, call);
    /* (the arguments are no root arm's: a dispatch inside one writes its own arms on its own self) */
    int va = view_push_root_arm(-1);
    emit_args_filled(c, kmi, argsNode, s->class_id >= 0 ? ", " : "", call);
    view_pop(c, va);
    cg_pre_leave(sv_pre);
    if (arm_takes_blk(s)) {
      if (blk_tmp >= 0) buf_printf(call, "%s_t%d", s->class_id >= 0 || s->nparams ? ", " : "", blk_tmp);
      else buf_puts(call, s->class_id >= 0 || s->nparams ? ", NULL" : "NULL");
    }
    buf_puts(call, ")");
    return;
  }
  const char *cn = arm_self_cname(c, arm_self_class(c, kd, kmi));
  char arm_self[SP_NAMES_BUF];
  snprintf(arm_self, sizeof arm_self, "((sp_%s *)%s)", cn, selfptr);
  CgPre sv_pre = cg_pre_enter(apre, 0);
  ArmDflt sv_arm = arm_dflt_enter(arm_self, s);
  buf_printf(call, "%s((sp_%s *)%s", mc_method(c, s), cn, selfptr);
  emit_args_filled(c, kmi, argsNode, ", ", call);
  cg_pre_leave(sv_pre);
  arm_dflt_leave(sv_arm);
  if (arm_takes_blk(s)) {
    if (blk_tmp >= 0) buf_printf(call, ", _t%d", blk_tmp);
    else buf_puts(call, ", NULL");
  }
  buf_puts(call, ")");
}
static void emit_dispatch_arm_call(Compiler *c, int kd, int kmi, const char *selfptr,
                                   int argsNode, int blk_tmp, Repr slot, int rtmp, Buf *b) {
  Scope *s = &c->scopes[kmi];
  Buf apre = {0}, call = {0};
  emit_dispatch_arm_text(c, kd, kmi, selfptr, argsNode, blk_tmp, &apre, &call);
  buf_puts(b, "{ ");
  if (apre.p) buf_puts(b, apre.p);
  emit_disp_arm_assign(c, s, call.p, slot, rtmp, b);
  buf_puts(b, "break; }");
  free(apre.p); free(call.p);
}

/* See codegen_internal.h. */
static int emit_arm_args_text_r(Compiler *c, int mi, const char *armself, const char *const *argv, int argc,
                                const char *rest_arr, Buf *pre, Buf *out, int *builds, char *raise, size_t rn);
int emit_arm_args_text(Compiler *c, int mi, const char *armself, const char *const *argv, int argc,
                       Buf *pre, Buf *out, int *builds, char *raise, size_t rn) {
  return emit_arm_args_text_r(c, mi, armself, argv, argc, NULL, pre, out, builds, raise, rn);
}
/* (codegen_internal.h) */
int emit_arm_args_text_rest(Compiler *c, int mi, const char *armself, const char *const *argv, int argc,
                            const char *rest_arr, Buf *pre, Buf *out, int *builds, char *raise, size_t rn) {
  return emit_arm_args_text_r(c, mi, armself, argv, argc, rest_arr, pre, out, builds, raise, rn);
}
/* rest_arr: a rooted sp_PolyArray * the rest parameter takes in place of
   the Array of the arguments past the others (none of which argv holds) */
static int emit_arm_args_text_r(Compiler *c, int mi, const char *armself, const char *const *argv, int argc,
                                const char *rest_arr, Buf *pre, Buf *out, int *builds, char *raise, size_t rn) {
  Scope *m = &c->scopes[mi];
  char msg[512];
  /* the count first, then a required keyword the call does not give (the
     direct call's order); the arm's call has no keyword hash */
  KwPlan P;
  kw_plan(c, m, -1, &P);
  if (arity_count_error(c, m, argc, msg, sizeof msg) ||
      (!arity_unjudged(c, m) && kw_plan_error(&P, msg, sizeof msg))) {
    snprintf(raise, rn, "sp_raise_cls(\"ArgumentError\", \"%s\");", msg);
    return 0;
  }
  ArgLayout L;
  arg_layout(c, m, NULL, argc, -1, 0, &L);
  int fits = 1;
  for (int i = 0; i < m->nparams; i++)
    if (!m->pnames || !m->pnames[i] ||
        (L.from[i] != ARG_NODE && L.from[i] != ARG_DEFAULT && L.from[i] != ARG_REST &&
         L.from[i] != ARG_BY_NAME)) fits = 0;
  if (!fits) {
    arg_layout_free(&L);
    char what[256];
    snprintf(what, sizeof what, "a dispatch arm cannot bind its arguments to `%s`", m->name ? m->name : "?");
    unsupported(c, m->def_node, what);
  }
  int pd_uid = call_defaults_ordered(c, m, &L) ? ++g_tmp : 0, pd_base = g_ren.n;
  CgPre sv_pre = cg_pre_enter(pre, 0);
  /* a default that reads an instance variable spells it as a field of armself, a cast
     (`(sp_P *)v.v.p`) or a value object (`*(sp_P *)v.v.p`, `.`) */
  Buf dself = {0};
  if (armself) buf_printf(&dself, "(%s)", armself);
  const char *deref = repr_scope_abi(c, mi).self_deref;
  ArmDflt sv_arm = arm_dflt_enter_with_deref(dself.p, deref ? deref : "->", m);
  /* the arguments a rest takes are boxed in rooted temps, which
     emit_ctor_arm_param packs into the rest's Array */
  int *atmp = sp_xcalloc(argc > 0 ? argc : 1, sizeof *atmp);
  for (int a = m->rest_idx; m->rest_idx >= 0 && a < L.rest_argc - m->npost_rest; a++) {
    atmp[a] = ++g_tmp;
    emit_root_rbval(pre, atmp[a], argv[a], " ");
  }
  int built = 0;
  for (int i = 0; i < m->nparams; i++) {
    Buf vb; memset(&vb, 0, sizeof vb);
    if (L.from[i] != ARG_NODE) built = 1;
    if (L.from[i] == ARG_REST && rest_arr) {
      LocalVar *rp = m->pnames && m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
      if (rp && rp->type == TY_POLY) emit_boxed_text(c, TY_POLY_ARRAY, rest_arr, &vb);
      else buf_puts(&vb, rest_arr);
    }
    else if (L.from[i] == ARG_REST) emit_ctor_arm_param(c, m, i, &L, atmp, pre, &vb);
    else if (L.from[i] == ARG_NODE) buf_puts(&vb, argv[L.arg[i]]);
    /* a default that builds a value is held in a temp rooted in `pre`, as a
       direct call holds it (emit_arg_rooted): spelled inside the call, the
       value is held by nothing while a later default allocates, and C runs
       the arguments in no fixed order (`def <=>(o, x = {}, y = {})`). With
       pd_uid (call_defaults_ordered), ctor_arm_arg binds every value to a
       rooted local already. */
    else if (!pd_uid) emit_arg_rooted(c, m, i, -1, 0, &vb);
    else emit_arg_or_default(c, m, i, -1, &vb);
    buf_puts(out, ", ");
    ctor_arm_arg(c, m, i, vb.p ? vb.p : "", pd_uid, pre, out);
    free(vb.p);
  }
  g_ren.n = pd_base;
  cg_pre_leave(sv_pre);
  arm_dflt_leave(sv_arm);
  free(dself.p);
  free(atmp);
  arg_layout_free(&L);
  if (builds) *builds = built || (pre->p && pre->p[0]);
  if (arm_takes_blk(m)) buf_puts(out, ", NULL");
  return 1;
}

/* See codegen_internal.h. */
void emit_obj_self_box(Compiler *c, int cid, const char *selfptr, Buf *b) {
  if (cid >= 0 && (class_is_exc_subclass(c, cid) || class_is_exc_reopen(c, cid)))
    buf_printf(b, "sp_box_obj((void *)(%s), SP_BUILTIN_EXCEPTION)", selfptr);
  else buf_printf(b, "sp_box_obj((void *)(%s), (%s)->cls_id)", selfptr, selfptr);
}

/* The runtime class a virtual dispatch switches on. A user exception is an
   sp_Exception, whose header carries no cls_id, so it keys by its class
   name through sp_exc_user_cls_id. */
void emit_obj_dispatch_key(Compiler *c, int cid, const char *selfptr, Buf *b) {
  if (cid >= 0 && (class_is_exc_subclass(c, cid) || class_is_exc_reopen(c, cid))) {
    buf_puts(b, "sp_exc_user_cls_id(");
    emit_obj_self_box(c, cid, selfptr, b);
    buf_puts(b, ")");
  }
  else
    buf_printf(b, "(%s)->cls_id", selfptr);
}

/* The default arm's value of a dispatch on self from class cid whose chain
   holds no method of `name` (only descendants do): when the dispatch is
   call miss_id's own (emit_dispatch_in decides it; -1 otherwise), the raise
   the plan says self of another class gets there (cplan_dispatch_miss),
   naming self's class as it runs and staging self as the receiver;
   otherwise, and after the raise, the typed placeholder the result slot
   takes. A per-arm dispatch passes its arguments (argsNode), which no
   arm ran for this self: CRuby runs them before it finds no method. A call
   with a Kernel row (cplan_dispatch_row) takes the row's answer in the
   placeholder's place; a dispatch that ran its arguments ahead passes their
   temps (atmp). */
static void emit_dispatch_miss_default(Compiler *c, int cid, int miss_id, const char *name, const char *selfptr,
                                       int argsNode, const int *atmp, int natmp, int rtmp, Repr slot, Buf *b) {
  TyKind ret = slot.ty, disp_ret = slot.as_ty;
  int miss = miss_id >= 0 ? cplan_dispatch_miss(c, miss_id, cid) : CM_NONE;
  int row = miss_id >= 0 && cplan_dispatch_row(c, miss_id);   /* Kernel's row answers, not a raise */
  Buf rv; memset(&rv, 0, sizeof rv);
  int in_block = 0;   /* the row answer is assigned inside the operands' block */
  if (miss != CM_NONE || (row && argsNode >= 0)) {
    int argc = 0;
    const int *argv = argsNode >= 0 ? nt_arr(c->nt, argsNode, "arguments", &argc) : NULL;
    Buf pb; memset(&pb, 0, sizeof pb);
    if (argc > 0) {
      Buf *sv = g_pre;
      int ov = g_argov.n;
      g_pre = &pb;
      emit_args_run(c, argv, argc);
      g_pre = sv;
      if (row) emit_dispatch_row_answer(c, miss_id, NULL, 0, ret, &rv);   /* (the operands' temps are bound) */
      view_unbind(ov);
    }
    /* in a block of its own: the arguments' temps are declarations */
    if (pb.p) buf_printf(b, "{ %s", pb.p);
    Buf v; memset(&v, 0, sizeof v);
    if (miss != CM_NONE) emit_obj_self_box(c, cid, selfptr, &v);
    if (miss == CM_NAMEERROR || miss == CM_PRIVATE_SELF || miss == CM_PROTECTED_SELF) {
      buf_printf(b, "sp_raise_cls(\"%s\", sp_stage_recv_msg(sp_sprintf(\"%s '%%s' %s %%s\", ", miss == CM_NAMEERROR ? "NameError" : "NoMethodError",
                 miss == CM_NAMEERROR ? "undefined local variable or method" : miss == CM_PRIVATE_SELF ? "private method" : "protected method",
                 miss == CM_NAMEERROR ? "for" : "called for");
      emit_str_literal(b, name);
      buf_printf(b, ", sp_nomethod_recv_desc(%s)), %s)); ", v.p, v.p);
    }
    else if (miss != CM_NONE) {
      buf_puts(b, "sp_raise_poly_nomethod(");
      emit_str_literal(b, name);
      buf_printf(b, ", %s); ", v.p);
    }
    free(v.p);
    /* (the answer reads the operands' temps, declared in this block) */
    if (pb.p && rv.p) {
      buf_printf(b, "_t%d = %s; break; ", rtmp, rv.p);
      in_block = 1;
    }
    if (pb.p) buf_puts(b, "} ");
    free(pb.p);
  }
  /* (a per-arm dispatch ran the arguments ahead, into atmp; with none to run
     there is nothing to bind) */
  if (in_block) { free(rv.p); return; }
  if (row && !rv.p) emit_dispatch_row_answer(c, miss_id, argsNode < 0 ? atmp : NULL, argsNode < 0 ? natmp : 0, ret, &rv);
  buf_printf(b, "_t%d = %s; break;", rtmp,
             rv.p ? rv.p :
             ret == TY_POLY ? "sp_box_nil()" : slot.kind == RK_OPT ? oint_nil(disp_ret) : default_value_from_compiler(c, disp_ret));
  free(rv.p);
}

/* The dispatch switch for arms that disagree on their parameters: each arm
   binds the call's arguments by its own method's list, the way a direct call
   to that method would, defaults and arity check included. The argument
   expressions sit inside the arms, so only the entered one evaluates them;
   the default arm runs them before its miss raise (emit_dispatch_miss_default). */
static int disp_no_self(Compiler *c, int k);
/* The classes the switch of call id's dispatch of name on cid takes its
   hot arms for (cplan_dispatch_held), one flag per class; NULL where every
   class below cid takes its arm in the one switch. The caller frees it. */
static unsigned char *disp_held_new(Compiler *c, int id, int cid, const char *name) {
  if (id < 0) return NULL;
  int *ks = sp_xmalloc(sizeof *ks * (size_t)c->nclasses);
  int nk = cplan_dispatch_held(c, id, cid, name, ks);
  unsigned char *held = NULL;
  if (nk >= 0) {
    held = sp_xmalloc((size_t)c->nclasses);
    memset(held, 0, (size_t)c->nclasses);
    for (int i = 0; i < nk; i++) held[ks[i]] = 1;
  }
  free(ks);
  return held;
}
static void emit_dispatch_per_arm(Compiler *c, int cid, int miss_id, const char *name, const char *selfptr,
                                  int argsNode, int blk_node, int mi, int defcls,
                                  Repr slot, const unsigned char *held, Buf *b) {
  int want_blk = 0;
  for (int k = 0; k < c->nclasses && !want_blk; k++) {
    if (!is_descendant(c, k, cid) || disp_no_self(c, k)) continue;
    MethodLookup ml = { .def_class = -1 };
    int kmi = dispatch_arm_scope(c, cplan_method_target(c, g_nd.call_id, k, name, 0, &ml));
    if (kmi >= 0 && arm_takes_blk(&c->scopes[kmi])) want_blk = 1;
  }
  int blk_tmp = -1;
  if (want_blk) blk_node = resolve_forwarded_block(c, blk_node);
  if (want_blk && blk_node >= 0) blk_tmp = hoist_block_proc(c, blk_node);
  int rtmp = ++g_tmp;
  buf_puts(b, "({ ");
  emit_result_ctype(c, slot, b);
  buf_printf(b, " _t%d; switch (", rtmp);
  emit_obj_dispatch_key(c, cid, selfptr, b);
  buf_puts(b, ") {");
  /* The classes the plan lets in (cplan_dispatch_held) take the switch's
     arms; every other class takes its arm in a switch of its own in the
     default, which only an object the class facts miss reaches. That one
     is cold (sp_cold_path), so the C compiler keeps it off the hot path,
     and an object the facts miss still runs its own method. */
  int cold = 0;
  for (int pass = 0; pass < (held ? 2 : 1); pass++) {
    ArmText *at = NULL;
    int nat = 0, cat = 0;
    for (int k = 0; k < c->nclasses; k++) {
      if (!is_descendant(c, k, cid) || disp_no_self(c, k) || (held && (pass ? held[k] : !held[k]))) continue;
      MethodLookup ml = { .def_class = -1 };
      int kmi0 = cplan_method_target(c, g_nd.call_id, k, name, 0, &ml);
      int kmi = dispatch_arm_scope(c, kmi0);
      if (kmi < 0) continue;
      nd_callee(c, g_nd.call_id, kmi0, ml.def_class, 1);
      at = arm_text_next(at, &nat, &cat, k);
      Buf *ab = &at[nat - 1].t;
      buf_printf(ab, " case %d: ", k);
      emit_dispatch_arm_call(c, ml.def_class, kmi, selfptr, argsNode, blk_tmp, slot, rtmp, ab);
    }
    /* (no cold switch where no class is left for it) */
    if (pass && nat) {
      buf_puts(b, " default: sp_cold_path(); switch (");
      emit_obj_dispatch_key(c, cid, selfptr, b);
      buf_puts(b, ") {");
      cold = 1;
    }
    arm_texts_flush(c, at, nat, b);
    free(at);
  }
  buf_puts(b, " default: ");
  int dmi = mi >= 0 && dispatch_arm_scope(c, mi) >= 0 ? dispatch_arm_scope(c, mi) : mi;
  /* (a base method the C does not write takes the miss: the copy of a bare
     `class X < Struct` base's __enum_to_a, which never runs, calling X's
     each) */
  if (dmi >= 0 && !scope_is_emitted(c, dmi)) dmi = -1;
  int oci = comp_core_class(c, CORE_OBJECT);
  int root = dmi >= 0 && cid != oci && (c->scopes[dmi].class_id < 0 || c->scopes[dmi].class_id == oci);
  if (root) {
    nd_callee(c, g_nd.call_id, dmi, c->scopes[dmi].class_id, 1);
    int vr = view_push_root_arm(cid);
    emit_dispatch_arm_call(c, defcls, dmi, selfptr, argsNode, blk_tmp, slot, rtmp, b);
    view_pop(c, vr);
  }
  else if (dmi >= 0)
    emit_dispatch_arm_call(c, defcls, dmi, selfptr, argsNode, blk_tmp, slot, rtmp, b);
  else
    emit_dispatch_miss_default(c, cid, miss_id, name, selfptr, argsNode, NULL, 0, rtmp, slot, b);
  if (cold) buf_puts(b, " }");
  buf_printf(b, " } _t%d; })", rtmp);
}

/* Will a call `id` of `name` on a `cid` whose chain answers it with an attr
   reader (of type reader_ty) dispatch on the runtime class: some descendant
   overrides the reader with a def, and the arms agree on the call's type? */
static int reader_override_plan(Compiler *c, int id, int cid, const char *name, TyKind reader_ty,
                                CplanAccessorArms *out) {
  const CallPlan p = cplan_user(c, id);
  if (p.mi < 0 || p.dispatch < CP_SWITCH) return 0;
  TyKind ret = native_handle_wanted(c, id) ? TY_STRING : repr_as_ty(c, id);
  if (ty_is_nil_void_or_unknown(ret) || (ret != reader_ty && ret != TY_POLY)) return 0;
  int ro = oint_kind(ret) && repr_opt_producer(c, id);
  CplanAccessorArms a = cplan_reader_overrides(c, id, cid, name);
  for (int i = 0; i < a.n; i++) {
    int arm = dispatch_arm_scope(c, a.arm[i].mi);
    if (arm < 0) { free(a.arm); return 0; }
    /* A yielding override calls its proc form. The switch can unbox that
       result into the reader slot, including an optional number's nil. */
    Repr from = repr_of_ret(c, &c->scopes[arm]);
    if (ret == TY_POLY || from.as_ty == ret || from.kind == RK_BOXED) continue;
    if (ro && ty_is_nil_or_void(from.as_ty)) continue;
    /* (an override answering nil, `def wr = nil`, beside a reader of a pointer: its NULL) */
    if (ty_is_nil_or_void(from.as_ty) && repr_of(c, id).kind == RK_PTR) continue;
    free(a.arm);
    return 0;
  }
  if (out) *out = a; else free(a.arm);
  return 1;
}

int reader_override_arms(Compiler *c, int id, int cid, const char *name, TyKind reader_ty) {
  return reader_override_plan(c, id, cid, name, reader_ty, NULL);
}

/* The type of the field read a reader of `name` on `cid` lowers to, when a
   call `id` of it has to dispatch on the runtime class instead (see
   reader_override_arms); TY_UNKNOWN otherwise, for an alias of a reader, and
   for a shared-mutable String slot, whose read is a copy the dispatch's
   default arm does not make. */
TyKind reader_override_ty(Compiler *c, int id, int cid, const char *name) {
  MethodLookup ml = { .def_class = -1 };
  if (!call_attr_target(c, -1, cid, name, 0, &ml)) return TY_UNKNOWN;
  int rdc = ml.def_class;
  /* an alias of a reader: a def of the ORIGINAL name in a subclass does not
     override the alias, and comp_method_in_chain would follow the alias to it */
  { const char *al = comp_resolve_alias(c, cid, name);
    if (al && !sp_streq(al, name)) return TY_UNKNOWN; }
  SP_NAME(ivnn); const char *ivn = sp_namef(&ivnn, "@%s", comp_resolve_alias(c, cid, name));
  HolderRef h;
  if (!holder_ivar_named(c, rdc >= 0 ? rdc : cid, ivn, IVS_INST | IVS_CLASS, &h) || h.r.as_ty == TY_UNKNOWN)
    return TY_UNKNOWN;
  TyKind ivt = h.r.as_ty;
  /* a shared String slot too, read as its copy or, where the call answers a
     box, as its handle's box; a read under the handle demand keeps the slot's
     route */
  if (h.r.handle && native_handle_wanted(c, id)) return TY_UNKNOWN;
  return reader_override_arms(c, id, cid, name, ivt) ? ivt : TY_UNKNOWN;
}

/* A call of `name` that cid's chain answers with an attr reader, in a class
   some descendant of which overrides the reader with a def: a switch on the
   runtime class, with an arm calling the def for each overriding descendant
   and the reader's text (`reader`, of type reader_ty, the oint where
   reader_oint) for the rest. 0 when no descendant overrides it, or when the
   arms cannot agree on the call's type. */
int emit_reader_override_dispatch(Compiler *c, int id, int cid, const char *name,
                                  const char *selfptr, const char *reader,
                                  TyKind reader_ty, int reader_h, int reader_oint, Buf *b) {
  const NodeTable *nt = c->nt;
  CplanAccessorArms arms;
  if (!reader_override_plan(c, id, cid, name, reader_ty, &arms)) return 0;
  int ret_h = native_handle_wanted(c, id);
  TyKind ret = ret_h ? TY_STRING : repr_as_ty(c, id);
  int argsNode = nt_ref(nt, id, "arguments");
  /* the call's block, built once ahead of the switch for the overrides
     that take it as a parameter */
  int want_blk = 0;
  for (int i = 0; i < arms.n && !want_blk; i++) {
    int am = dispatch_arm_scope(c, arms.arm[i].mi);
    want_blk = arm_takes_blk(&c->scopes[am]);
  }
  int blk_node = want_blk ? resolve_forwarded_block(c, nt_ref(nt, id, "block")) : -1;
  int blk_tmp = blk_node >= 0 ? hoist_block_proc(c, blk_node) : -1;
  int rtmp = ++g_tmp;
  /* a read that can be nil (an override answering nil, a field with a nil
     bit, whose read the caller passes as the oint) holds the oint */
  Repr slot = repr_dispatch_slot(c, id, ret, ret_h);
  buf_puts(b, "({ ");
  emit_result_ctype(c, slot, b);
  buf_printf(b, " _t%d; switch (", rtmp);
  emit_obj_dispatch_key(c, cid, selfptr, b);
  buf_puts(b, ") {");
  for (int i = 0; i < arms.n; i++) {
    CplanAccessorArm arm = arms.arm[i];
    int k = arm.cls, kmi0 = arm.mi, kd = arm.def_class;
    nd_callee(c, g_nd.call_id, kmi0, kd, 1);
    buf_printf(b, " case %d: ", k);
    emit_dispatch_arm_call(c, kd, dispatch_arm_scope(c, kmi0), selfptr, argsNode, blk_tmp,
                           slot, rtmp, b);
  }
  free(arms.arm);
  buf_printf(b, " default: _t%d = ", rtmp);
  if (ret == TY_POLY && reader_oint) buf_printf(b, "%s(%s)", oint_box(reader_ty), reader);
  else if (ret == TY_POLY && reader_ty != TY_POLY) emit_boxed_repr(c, repr_rendered(c, reader_ty, reader_h), reader, b);
  else if (ret == TY_STRING && !ret_h && reader_h) str_read_handle(b, reader);
  else if (slot.kind == RK_OPT && !reader_oint) buf_printf(b, "%s(%s)", oint_of(ret), reader);
  else buf_puts(b, reader);
  buf_printf(b, "; break; } _t%d; })", rtmp);
  return 1;
}

/* Every overriding method must return a String handle, or the universal
   box accepted by a boxed caller. The base reader returns its field. */
static int reader_handle_plan(Compiler *c, int id, int cid, const char *name, int boxed,
                              CplanAccessorArms *out) {
  const NodeTable *nt = c->nt;
  if (nt_ref(nt, id, "block") >= 0 || nt_ref(nt, id, "arguments") >= 0) return 0;
  CplanAccessorArms a = cplan_reader_overrides(c, id, cid, name);
  for (int i = 0; i < a.n; i++) {
    int arm = dispatch_arm_scope(c, a.arm[i].mi);
    if (arm < 0) { free(a.arm); return 0; }
    Repr from = repr_of_ret(c, &c->scopes[arm]);
    if (from.handle || (boxed && from.kind == RK_BOXED)) continue;
    /* (an override answering nil, `def wr = nil`: the handle's NULL, or a boxed nil) */
    if (method_is_void(&c->scopes[arm]) || ty_is_nil_or_void(from.as_ty)) continue;
    free(a.arm);
    return 0;
  }
  if (!a.n) { free(a.arm); return 0; }
  if (out) *out = a; else free(a.arm);
  return 1;
}

int reader_override_handle_arms(Compiler *c, int id, int cid, const char *name, int boxed) {
  return reader_handle_plan(c, id, cid, name, boxed, NULL);
}

/* Select the runtime class's override or read the inherited field. */
int emit_reader_override_handle(Compiler *c, int id, int cid, const char *name, const char *selfptr,
                                const char *reader, int boxed, Buf *b) {
  CplanAccessorArms arms;
  if (!reader_handle_plan(c, id, cid, name, boxed, &arms)) return 0;
  int rtmp = ++g_tmp;
  buf_printf(b, boxed ? "({ sp_RbVal _t%d; switch (" : "({ sp_String *_t%d; switch (", rtmp);
  emit_obj_dispatch_key(c, cid, selfptr, b);
  buf_puts(b, ") {");
  for (int i = 0; i < arms.n; i++) {
    CplanAccessorArm a = arms.arm[i];
    int arm = dispatch_arm_scope(c, a.mi);
    nd_callee(c, g_nd.call_id, a.mi, a.def_class, 1);
    Buf apre = {0}, call = {0};
    emit_dispatch_arm_text(c, a.def_class, arm, selfptr, -1, -1, &apre, &call);
    buf_printf(b, " case %d: { %s_t%d = ", a.cls, apre.p ? apre.p : "", rtmp);
    if (method_is_void(&c->scopes[arm]) || ty_is_nil_or_void(repr_of_ret(c, &c->scopes[arm]).as_ty))
      buf_printf(b, "((void)(%s), %s)", call.p, boxed ? "sp_box_nil()" : "(sp_String *)NULL");
    else if (boxed) emit_boxed_ret_call(c, &c->scopes[arm], call.p, b);
    else buf_puts(b, call.p);
    buf_puts(b, "; break; }");
    free(apre.p); free(call.p);
  }
  free(arms.arm);
  buf_printf(b, " default: _t%d = ", rtmp);
  if (boxed) str_box_handle(b, reader);
  else buf_puts(b, reader);
  buf_printf(b, "; break; } _t%d; })", rtmp);
  return 1;
}

/* Emit a (possibly virtual) method call. `selfptr` is a reusable C
   expression yielding sp_<static>* (e.g. "self", "&lv_x", "&_t3"). Args
   are pre-evaluated into temps so they're emitted once.
   `blk_node` is the BlockNode id of the attached block, or -1 if none. */
/* An Object, Array, Hash or Numeric reopening: its instance methods take
   `sp_RbVal self` (emit_method_signature), any value, with no struct of the
   class's own to cast it to. */
/* The local a LocalVariableReadNode reads, when the local's own slot is
   rooted for as long as it is in scope (emit_scope_decls, declare_local):
   not a captured one (its cell is the slot), a lent String (a slot's
   address), a block parameter (a yielding method's is not rooted) or a poly
   array-or-nil one (gc_roots_take_back may drop its root). NULL otherwise. */
static LocalVar *read_of_rooted_local(Compiler *c, int node, Scope **sp) {
  if (node < 0 || nt_kind(c->nt, node) != NK_LocalVariableReadNode) return NULL;
  const char *nm = nt_str(c->nt, node, "name");
  Scope *s = nm ? comp_scope_of(c, node) : NULL;
  LocalVar *lv = s ? scope_local(s, nm) : NULL;
  if (!lv || lv->is_cell || lv->arr_or_nil ||
      lv->type == TY_PROC || (s->blk_param && sp_streq(s->blk_param, nm)))
    return NULL;
  *sp = s;
  return lv;
}

/* A read of a parameter its method never assigns. The parameter's own slot
   holds that value for the whole call and is rooted on entry
   (emit_scope_decls), so an argument temp copied from it is reachable without
   a root of its own however much the later arguments allocate. */
int read_of_fixed_param(Compiler *c, int node) {
  Scope *s = NULL;
  LocalVar *lv = read_of_rooted_local(c, node, &s);
  return lv && lv->is_param && s->def_node >= 0 &&
         !subtree_writes_var(c, s->def_node, nt_str(c->nt, node, "name"), VW_LOCAL);
}

/* A read of a local nothing in the statement around it can rebind, when the
   argument temp copying it is written into that statement's own prelude:
   everything that runs between the temp's assignment and the callee's
   entry is that statement's code or a callee's, and a callee cannot assign
   a non-captured local of this frame. The local's own root holds the value
   meanwhile. A temp written into any other buffer -- a private one spliced
   elsewhere, or with no statement open -- is not judged. */
int read_unbound_in_stmt(Compiler *c, int node) {
  Scope *s = NULL;
  if (!read_of_rooted_local(c, node, &s)) return 0;
  int st = -1;
  const void *pre = NULL;
  if (!view_stmt_top(&st, &pre) || pre != (const void *)g_pre) return 0;
  return !stmt_may_rebind_local(c, st, node, nt_str(c->nt, node, "name"));
}

/* A read of a local whose own slot is rooted, which the call's own arguments
   and block do not rebind. Read where the call's own expression starts, it
   holds the local's object until the call returns: what runs in between is
   those arguments' code and the callee's, and a callee cannot assign a
   non-captured local of this frame. */
int read_unbound_by_call(Compiler *c, int node, int call) {
  Scope *s = NULL;
  if (!read_of_rooted_local(c, node, &s)) return 0;
  const char *nm = nt_str(c->nt, node, "name");
  int args = nt_ref(c->nt, call, "arguments"), blk = nt_ref(c->nt, call, "block");
  return !(args >= 0 && subtree_writes_var(c, args, nm, VW_LOCAL)) &&
         !(blk >= 0 && subtree_writes_var(c, blk, nm, VW_LOCAL));
}

static int reopen_takes_boxed_self(Compiler *c, int cid) {
  const char *cn = cid >= 0 ? c->classes[cid].c_name : NULL;
  return cn && (sp_streq(cn, "Object") || sp_streq(cn, "Array") ||
                sp_streq(cn, "Hash") || sp_streq(cn, "Numeric"));
}

static void emit_dispatch_in(Compiler *c, int cid, const char *name,
                             const char *selfptr, int argsNode, int blk_node, Buf *b);
/* The enclosing method of the implicit-self call this dispatch emits, when
   only the classes inheriting it can be self there
   (cplan_scope_runs_only_inherited); -1 otherwise */
static int g_disp_prune_scope = -1;
/* Is class k no self of the dispatch being emitted: a descendant whose own
   lookup of the enclosing method is another method? Its arm cannot run,
   and its parameters are not the call's to check (#11613). */
static int disp_no_self(Compiler *c, int k) { return g_disp_prune_scope >= 0 && !cplan_scope_runs_on(c, g_disp_prune_scope, k); }
void emit_dispatch(Compiler *c, int cid, const char *name,
                          const char *selfptr, int argsNode, int blk_node, Buf *b) {
  int sv_prune = g_disp_prune_scope;
  /* a dispatch on self, in a class's own instance method emitted as itself */
  g_disp_prune_scope = -1;
  if (selfptr && g_cg.self.self && sp_streq(selfptr, g_cg.self.self) && g_cg.self.ie_class_id < 0 &&
      g_nd.call_id >= 0 && g_nd.call_id < c->nt->count) {
    Scope *es = comp_scope_of(c, g_nd.call_id);
    int e = es ? (int)(es - c->scopes) : -1;
    if (e >= 0 && (g_cg.self.emitting_class_id < 0 || g_cg.self.emitting_class_id == es->class_id) &&
        cplan_scope_runs_only_inherited(c, e)) g_disp_prune_scope = e;
  }
  int sv_outer = g_n_disp_outer;
  Buf *pre = g_pre;
  size_t pre_at = pre->len;
  emit_dispatch_in(c, cid, name, selfptr, argsNode, blk_node, b);
  /* An argument an enclosing emission bound is passed as its temp, which
     that emission (emit_operands_in_order) declares where the call stands:
     what the dispatch put in g_pre -- a splat's spread, the count judged
     once every argument has run, a later argument -- ran ahead of it, and
     `o.v(lg(7), *[8, 9, 10])` raised before lg ran. Named in g_pre, the
     temp has emit_operands_in_order take the call back, and the arguments
     run in the dispatch's own order, as they did when it held each in a
     temp of its own. */
  if (g_pre == pre && pre->len > pre_at)
    for (int i = sv_outer; i < g_n_disp_outer; i++) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "(void)_t%d;\n", g_disp_outer_t[i]);
    }
  g_n_disp_outer = sv_outer;
  g_disp_prune_scope = sv_prune;
}
/* Dispatch a delegated operator (`!=` -> `==`, comparisons -> `<=>`) for call
   `id`. Lowered builtin `super` sites (`cplan_builtin_call`) carry no user
   operator plan of their own, so supply the delegate as a sited conversion
   plan rather than falling back to a by-name lookup. */
void emit_delegated_dispatch(Compiler *c, int id, int recv, int cid, const char *delegate,
                             const char *selfptr, int argsNode, int blk_node, Buf *b) {
  CallPlan conv;
  int cv = -1;
  if (cplan_builtin_call(c, id)) {
    conv = cplan_conversion(c, id, recv, cid, delegate);
    cv = view_push_conversion(c, id, &conv);
  }
  emit_dispatch(c, cid, delegate, selfptr, argsNode, blk_node, b);
  if (cv >= 0) view_pop(c, cv);
}
/* How a default of pm, an arm's method on an instance of class cid, reaches
   its self's ivars: a value type's method takes the object (`.`), but its
   initialize, a version an entry's arm calls among them, the pointer
   (scope_takes_self_by_value), which the arm passes it */
static const char *arm_default_self_deref(Compiler *c, int cid, const Scope *pm) {
  return comp_ty_value_obj(c, ty_object(cid)) && (!pm || scope_takes_self_by_value(c, pm)) ? "." : "->";
}
/* The arms of a uniform dispatch's switch on cid (emit_dispatch_in), into
   *at: the classes the plan lets in on pass 0, the rest on pass 1, every
   class below cid with all; each calls its class's method on selfptr with
   the argument temps and answers _t<rtmp>. */
static void disp_uniform_arms(Compiler *c, int cid, const char *name, const unsigned char *held, int pass, int all,
                              const char *selfptr, int rtmp, int np, const int *atmp, const TyKind *atmp_ty,
                              const char *atmp_h, const char *atmp_o, Repr slot,
                              ArmText **at, int *nat, int *cat) {
  for (int k = 0; k < c->nclasses; k++) {
    if (!is_descendant(c, k, cid) || disp_no_self(c, k) || (held && !all && (pass ? held[k] : !held[k]))) continue;
    MethodLookup ml = { .def_class = -1 };
    int kmi = cplan_method_target(c, g_nd.call_id, k, name, 0, &ml);
    if (kmi < 0) continue;
    /* A `case` arm calling an override with no standalone definition (DCE-pruned
       or yield-inlined) would reference an absent symbol and dangle at link; the
       class can't be the receiver here anyway. Same guard as the poly-dispatch
       loops in codegen_call.c (issue #1583). */
    if (!scope_has_callable_symbol(c, kmi)) continue;
    nd_callee(c, g_nd.call_id, kmi, ml.def_class, 1);
    Buf _ac; memset(&_ac, 0, sizeof _ac);
    buf_printf(&_ac, "%s((sp_%s *)%s", mc_method(c, &c->scopes[kmi]), arm_self_cname(c, arm_self_class(c, ml.def_class, kmi)), selfptr);
    for (int a = 0; a < np; a++) emit_arm_arg(c, &c->scopes[kmi], a, atmp[a], atmp_ty[a], atmp_h[a], atmp_o[a], &_ac);
    buf_puts(&_ac, ")");
    *at = arm_text_next(*at, nat, cat, k);
    Buf *ab = &(*at)[*nat - 1].t;
    buf_printf(ab, " case %d: { ", k);
    emit_disp_arm_assign(c, &c->scopes[kmi], _ac.p, slot, rtmp, ab);
    buf_puts(ab, "break; }");
    free(_ac.p);
  }
}
/* ...and its default arm: the base class's (defcls) method m, or, when
   only descendants define the method (m == NULL), the base class has no
   implementation: self of a class with none (the base's own instance,
   another descendant, an object a singleton definition did not reach)
   gets the raise the plan says (emit_dispatch_miss_default), not a call
   to a nonexistent sp_<base>_<name>. */
static void disp_uniform_default(Compiler *c, int cid, int miss_id, const char *name, Scope *m, int defcls,
                                 const char *selfptr, int rtmp, int np, const int *atmp,
                                 Repr slot, Buf *b) {
  /* (a base method copied into each class below, a Struct subclass's into
     each member layout, has no function of its own: the base's own
     instance raises) */
  if (m && comp_scope_copied_away(c, (int)(m - c->scopes))) {
    buf_puts(b, " default: sp_raise_cls(\"NotImplementedError\", \"spinel: ");
    emit_c_escaped(b, c->classes[defcls].name);
    buf_puts(b, "#");
    emit_c_escaped(b, name);
    buf_puts(b, " on an instance of the class itself, whose method is compiled for its subclasses, is not supported\"); ");
    emit_dispatch_miss_default(c, cid, -1, name, selfptr, -1, atmp, np, rtmp, slot, b);
    return;
  }
  if (!m) {
    buf_puts(b, " default: ");
    emit_dispatch_miss_default(c, cid, miss_id, name, selfptr, -1, atmp, np, rtmp, slot, b);
    return;
  }
  Buf _dc; memset(&_dc, 0, sizeof _dc);
  buf_printf(&_dc, "%s((sp_%s *)%s", mc_method(c, m), arm_self_cname(c, defcls), selfptr);
  for (int a = 0; a < np; a++) buf_printf(&_dc, ", _t%d", atmp[a]);
  buf_puts(&_dc, ")");
  buf_puts(b, " default: { ");
  emit_disp_arm_assign(c, m, _dc.p, slot, rtmp, b);
  buf_puts(b, "break; }");
  free(_dc.p);
}
static void emit_dispatch_in(Compiler *c, int cid, const char *name,
                             const char *selfptr, int argsNode, int blk_node, Buf *b) {
  const NodeTable *nt = c->nt;
  int defcls = cid;
  /* the target is the plan of the call being emitted (g_nd.call_id):
     conversion helper, the node's own plan or cplan_user_in for cid, or an
     operator delegate (including lowered builtin super `!=` -> `==` and
     Comparable operators -> `<=>`). */
  CallPlan dpc;
  const CallPlan *dpl = NULL;
  int mi = -1, miss_id = -1;
  int conversion_node = g_nd.call_id;
  const CallPlan *conversion = view_conversion(c, &conversion_node);
  if (conversion && sp_streq(conversion->delegate, name)) {
    dpc = *conversion;
    dpl = &dpc;
    mi = dpc.mi;
    if (mi >= 0) defcls = c->scopes[mi].class_id;
    if (g_plan_check) cplan_served("conversion");
  }
  else if (g_nd.call_id >= 0) {
    const char *cnm = nt_str(nt, g_nd.call_id, "name");
    if (cnm && sp_streq(cnm, name)) {
      dpc = cplan_user(c, g_nd.call_id);
      if (!(dpc.chain && dpc.via == UC_INST && dpc.owner_ci == cid))
        dpc = cplan_user_in(c, g_nd.call_id, cid,
                             g_cg.self.ie_class_id == cid ? CPX_IE : g_cg.self.emitting_class_id == cid ? CPX_EMIT : CPX_ARM);
      miss_id = g_nd.call_id;
      if (dpc.chain && dpc.via == UC_INST && dpc.owner_ci == cid) {
        mi = dpc.mi;
        if (mi >= 0) defcls = c->scopes[mi].class_id;
        dpl = &dpc;
      }
      if (g_plan_check) cplan_served("dispatch");
    }
    else if (cnm) {
      /* an operator the plan answers through another of the class's methods
         (`!=` through `==`, the comparisons through `<=>`): the dispatch of
         that method is the plan's */
      dpc = cplan_user(c, g_nd.call_id);
      if (!dpc.chain && dpc.via == UC_INST && dpc.owner_ci == cid && dpc.mi >= 0 &&
          dpc.delegate && sp_streq(dpc.delegate, name)) {
        mi = dpc.mi;
        defcls = c->scopes[mi].class_id;
        dpl = &dpc;
        if (g_plan_check) cplan_served("dispatch");
      }
      /* ...and where no plan delegates to it (the call is pinned to a version
         entry's else arm, the builtin whose answer the condition reads through
         the class's own method: Kernel's `===` through `==`), the base method is
         the class's own, as the arms below find it; with none the dispatch is
         typed void, its int temp discarded into, while the condition reads a
         boxed value */
      else if (mi < 0) {
        MethodLookup bl = { .def_class = -1 };
        mi = cplan_method_target(c, g_nd.call_id, cid, name, 0, &bl);
        if (mi >= 0 && bl.def_class >= 0) defcls = bl.def_class;
      }
    }
  }
  Scope *m = mi >= 0 ? &c->scopes[mi] : NULL;
  /* the default arm's method is a top-level def or Object's, which the
     chain of cid does not hold (cplan_self_root_override) */
  int root_oci = comp_core_class(c, CORE_OBJECT);
  int root_m = m && cid >= 0 && cid != root_oci && (m->class_id < 0 || m->class_id == root_oci) &&
               !(defcls >= 0 && defcls != m->class_id);
  /* Only subclasses define a method that takes a block: it has no function, a
     switch arm reaches it through its proc-form clone, and inference does not
     type the call by the block. Refused; the parent defining it avoids this. */
  if (!m && blk_node >= 0)
    for (int k = 0; k < c->nclasses; k++) {
      if (k == cid || !is_descendant(c, k, cid)) continue;
      int kmi = cplan_method_target(c, g_nd.call_id, k, name, 0, NULL);
      if (kmi >= 0 && c->scopes[kmi].yields) {
        const char *cn = class_ruby_name(c, cid);
        Buf msg;
        memset(&msg, 0, sizeof msg);
        buf_printf(&msg, "`%s` takes a block and is defined only in subclasses of `%s`; "
                   "define it in `%s` too (for example as `raise NotImplementedError`)",
                   name, cn, cn);
        unsupported_feature(c, g_nd.call_id, msg.p);
      }
    }
  /* An alias shares the definition's function, so `__callee__` in the body can
     only learn the spelled name from here (#3729). */
  if (m && m->name && !sp_streq(m->name, name) && scope_reads_callee(c, mi)) {
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, "sp_callee_name = ");
    emit_str_literal(g_pre, name);
    buf_puts(g_pre, ";\n");
  }
  TyKind ret = m ? m->ret : TY_UNKNOWN;
  /* Unify return type across all descendant implementations so that even
     when the base method has TY_VOID/TY_UNKNOWN, a subclass override
     with a real return type makes the dispatch virtual and typed. A
     yielding override answers what this call's block makes it answer, as
     inference typed the call (dispatch_ret_over), when the dispatch is the
     call's own. */
  const char *call_name = g_nd.call_id >= 0 ? nt_str(nt, g_nd.call_id, "name") : NULL;
  int result_id = call_name && sp_streq(call_name, name) ? g_nd.call_id : -1;
  ret = dispatch_ret_over(c, cid, name, 0, mi, ret, result_id);
  /* A yielding method answers what this call's block makes it answer, which
     its scope's return type (the last splice's) does not say: the arms are its
     proc-form clones, whose boxed value the switch unboxes into the call's type */
  if (m && m->yields && blk_node >= 0 && g_nd.call_id >= 0 &&
      nt_ref(nt, g_nd.call_id, "block") == blk_node &&
      scope_proc_form_of(c, mi) >= 0) {
    TyKind ct = repr_as_ty(c, g_nd.call_id);
    if (ct != TY_UNKNOWN) ret = ct;
  }
  /* the call's own dispatch answers the type the call is read as: an arm the
     inference did not reach through (a later class's direct call to the last
     version, beside the version entries the others take) answers boxed, and
     its value is unboxed into the call's slot as each arm's is. An
     assignment `self.w = v` is read as its argument, not as what the
     writers answer: its switch keeps the arms' own joined answer. */
  {
    TyKind ct = result_id >= 0 && !nt_attr_write(nt, result_id) ? repr_as_ty(c, result_id) : TY_UNKNOWN;
    if (ret == TY_POLY && !ty_is_untyped(ct) && is_scalar_ret(ct)) ret = ct;
  }

  int argc = 0;
  const int *argv = argsNode >= 0 ? nt_arr(nt, argsNode, "arguments", &argc) : NULL;
  /* Force a runtime switch when there is no base implementation (m == NULL):
     a template method defined only in subclasses cannot be called directly as
     sp_<base>_<name>, so even a single descendant impl must dispatch virtually. */
  /* the form -- one method, a switch, a switch whose arms lay the arguments
     out each for itself -- is the plan's (cplan_dispatch_form). */
  int form = dpl ? dpl->dispatch : cplan_dispatch_form(c, g_nd.call_id, cid, name, m != NULL && !root_m);
  /* A void/nil-returning method that subclasses override must still dispatch on
     the runtime class -- an implicit-self call to it from a base method (e.g.
     `def run; validate; end` where each subclass overrides `validate`) would
     otherwise bind statically to the base impl and skip the override (#1443).
     The GCC statement-expression wrapper can't declare a `void` result, so a
     void dispatch uses a dummy int temp (its value is discarded). Void is
     what method_is_void calls it: no scalar return, so also a return no
     arm types (`def m = exit`), whose functions are void too. Kept out of
     the switch, it was called on the base's function, the override
     skipped, and with no base method on none: the compiler crashed. */
  int ret_is_void = !is_scalar_ret(ret);
  /* the switch, for the dispatch the plan's form makes one */
  int virtual = form >= CP_SWITCH;
  nd_stamp(g_nd.call_id, virtual ? ND_SWITCH : ND_DIRECT);
  if (!virtual && m) nd_callee(c, g_nd.call_id, mi, defcls, 0);
  Repr slot = repr_dispatch_slot(c, virtual ? result_id : -1, ret, repr_storage_is_handle(ret));
  if (virtual && form == CP_PER_ARM) {
    unsigned char *held = disp_held_new(c, miss_id, cid, name);
    emit_dispatch_per_arm(c, cid, miss_id, name, selfptr, argsNode, blk_node, mi, defcls, slot, held, b);
    free(held);
    return;
  }

  /* The parameters the shared temps are laid out for: the base method's,
     or for a method only subclasses define the first arm's, which every arm
     takes alike (dispatch_arms_disagree). Laid out as the call's positionals
     given, a rest arm got them one by one, and the C call did not build. */
  Scope *pm = m ? m : dispatch_first_arm(c, g_nd.call_id, cid, name);
  /* Arity check, the free-function path's own: an over- or under-supplied
     instance call went through with the extra arguments simply dropped
     (#3677). A count only a splat knows is measured with the splat below. */
  int argov_saved_d = g_argov.n;
  /* the count is judged here, and with the splat below
     (dispatch_count_judged); a count that raises against a method only
     descendants define is judged in their arms instead (the plan's
     CP_PER_ARM, dispatch_count_misfits) */
  int judged_d = dispatch_count_judged(c, pm, argv, argc);
  if (judged_d && emit_call_arity_check(c, pm, argc, argv)) {
    /* The arity check already ran the arguments and raised into g_pre; the
       dead call below would never run and may be void or expect a pointer
       self (e.g. a value-type initialize). Yield the slot's zero value. */
    view_unbind(argov_saved_d);
    const char *dv;
    if (!ret_is_void) {
      if (oint_kind(ret) && (slot.kind == RK_OPT || (!virtual && m && method_ret_is_oint(m)) ||
                             (!virtual && g_nd.call_id >= 0 && repr_opt_producer(c, g_nd.call_id))))
        dv = oint_nil(ret);
      else dv = slot.handle ? "NULL" : default_value_from_compiler(c, slot.as_ty);
    }
    else if (g_nd.call_id >= 0) {
      Repr rp = repr_of(c, g_nd.call_id);
      if (rp.kind == RK_BOXED) dv = "sp_box_nil()";
      else if (oint_kind(rp.as_ty) && (rp.kind == RK_OPT || repr_opt_producer(c, g_nd.call_id))) dv = oint_nil(rp.as_ty);
      else if (rp.as_ty == TY_STRING) dv = "NULL";
      else if (ty_is_nil_void_or_unknown(rp.as_ty)) dv = "0";
      else dv = default_value_from_compiler(c, rp.as_ty);
    }
    else dv = "0";
    buf_puts(b, dv);
    return;
  }
  /* `callee(...)`: forward the enclosing `def foo(...)` method's synthesized
     __fwd_* params positionally (#1288), same as the emit_args_filled path. */
  Scope *fwd_encl = NULL;
  int fwd_base_d = 0;
  if (nt_argv_only_forwarding(nt, argv, argc)) {
    fwd_encl = comp_scope_of(c, argv[0]);
    /* the enclosing method's leading concrete params are not forwarded
       (fwd_slot_base) */
    if (fwd_encl) fwd_base_d = fwd_slot_base(c, fwd_encl);
  }
  /* separate keyword-hash arg */
  int kwh_d = -1, pos_argc_d = argc;
  if (nt_argv_kwh(nt, argv, argc) >= 0) {
    kwh_d = argv[argc - 1]; pos_argc_d = argc - 1;
  }
  /* Which argument, splat element or gathered element each parameter takes
     is the layout's (arg_layout), as it is a direct call's: this path renders
     it into its shared temps and decides nothing itself. It laid the static
     arm out on its own -- a splat spread in place into a rest target only for
     a lone `obj.m(*x)` into a callee whose shortfall rest_shortfall_required
     judges, every post left to its default beside a splat, a post index and a
     cap for the parameters ahead of the rest of its own -- so `o.m(*[])`
     against `def m(p1, *r, k1: 70)` bound the whole array to p1 where `m(*[])`
     raises, and `o.m(lg(1), *a)` against `def m(x, y, *r)` bound a to y. */
  ArgLayout L;
  arg_layout(c, pm, argv, pos_argc_d, kwh_d, 0, &L);
  /* Materialize a forwarded `**hash` inside kwh_d so keyword params extract
     from it and a `**kwrest` callee param collects it -- the same handling
     emit_args_filled applies (previously this path dropped every keyword
     into a NULL kwrest and let positionals steal keys by name). */
  int kw_merged_d = kwh_merged(c, pm, kwh_d);
  if (pm && (L.kw.args_first || kwh_runs_ahead(c, pm, kwh_d))) emit_args_run(c, argv, argc);
  /* the arguments to the left of a splat spread in place run ahead of it */
  else if (!emit_args_before_binding(c, pm, argv, argc, g_pre) && L.splat > 0)
    emit_args_in_source_order(c, argv, L.splat, g_pre);
  TyKind ds_type_d = TY_UNKNOWN;
  int ds_tmp_d = (pm && kwh_d >= 0) ? emit_ds_hash_materialize(c, pm, kwh_d, &ds_type_d) : -1;
  int np = pm ? pm->nparams : pos_argc_d;
  /* evaluate each param value (provided arg or default) into a temp so the
     virtual-dispatch cases reuse them without re-evaluating */
  int *atmp = np ? sp_xmalloc(sizeof(int) * np) : NULL;
  /* C type each atmp[k] temp was declared with (the base method's param type).
     A subclass override may declare the same param differently (e.g. base
     `(Symbol)` vs override `(untyped)` -> sp_RbVal), so each dispatch arm coerces
     the shared temp to ITS param type instead of passing it raw (#3214). */
  TyKind *atmp_ty = np ? sp_xmalloc(sizeof(TyKind) * np) : NULL;
  /* ... whether it holds a String handle (sp_String *), and whether it was declared the param's oint */
  char *atmp_h = np ? sp_xcalloc((size_t)np, 1) : NULL;
  char *atmp_o = np ? sp_xcalloc((size_t)np, 1) : NULL;
  /* The splat the parameters read: every positional gathered, or the one
     spread in place. A trailing one's count is measured where the array is
     and refused once the other arguments have run: CRuby evaluates them all
     before it judges the count. */
  int splat_tmp_d = -1; TyKind splat_at_d = TY_UNKNOWN;
  int given_d = -1;
  if (L.gather) {
    splat_at_d = TY_POLY_ARRAY;
    splat_tmp_d = emit_splat_gather(c, pm, argv, &L);
  }
  else if (L.splat >= 0) {
    splat_tmp_d = emit_splat_in_place(c, argv[L.splat], &splat_at_d);
    if (judged_d) given_d = emit_splat_given_count(c, pm, &L, splat_tmp_d);
  }
  else
    for (int k = 0; judged_d && pm->rest_idx < 0 && argv && k < pos_argc_d; k++) {
      if (nt_kind(nt, argv[k]) != NK_SplatNode) continue;
      if (k >= pm->nparams) emit_unreached_splat_count(c, pm, argv, argc, pos_argc_d, &L.kw);
      break;
    }
  /* the keywords a `**` brings, once the count has been judged: CRuby
     counts first, so with such a hash the count is refused here, where the
     arguments have run ahead of the `**` (kw_plan's args_first) */
  if (given_d >= 0 && ds_tmp_d >= 0) {
    char gvn[32]; snprintf(gvn, sizeof gvn, "_t%d", given_d);
    emit_positional_count_check(c, pm, gvn);
    given_d = -1;
  }
  emit_ds_kwarg_check(c, pm, kwh_d, ds_tmp_d, ds_type_d);
  /* A default that reads an earlier parameter (`def g(u, v = u.upcase)`)
     evaluates in the callee, where that parameter is bound; here it is filled
     at the call site. emit_args_filled hoists every parameter into a named
     temp and renames the callee's parameter to it; this path already has the
     per-parameter temps (_tN), so it aliases each one under the rename's
     spelling and registers the rename. Without it the default emitted the
     callee's `lv_u`, which nothing at the call site declared (#4431). Same
     restriction as the other path: a *rest and a **kwrest are temps like the
     rest, and are aliased too. A gather's parameters are temps as well, and
     so is a keyword read out of a `**`'s hash (emit_ds_param_extract), its
     default under the renames: leaving a call with a `**` out emitted
     `C.new.m(1, **h)` into `def m(p1, p2 = p1, **kw)` against `lv_p1`. */
  int pd_ren_base = g_ren.n, pd_uid = 0;
  int pd_active = pm && (splat_tmp_d < 0 || L.gather) && default_refs_earlier_param(c, pm);
  if (pd_active) pd_uid = ++g_tmp;
  char *pd_alias = np ? sp_xcalloc((size_t)np, 1) : NULL;   /* the parameters that have an alias */
  /* a strict parameter's argument that can be nil (param_strict): held as
     its oint here, checked once every argument has run (below) */
  int pmi = pm ? (int)(pm - c->scopes) : -1;
  char strict_pend[16] = {0};
  /* a call that cannot collect, its arguments with it, runs nothing that
     could take a bound argument while its temp holds it */
  int nc_bound = g_nd.call_id >= 0 && argsNode >= 0 && argsNode == nt_ref(nt, g_nd.call_id, "arguments") &&
                 call_cannot_collect(c, g_nd.call_id);
  for (int k = 0; k < np; k++) {
    atmp[k] = ++g_tmp;
    Buf ab; memset(&ab, 0, sizeof ab);
    LocalVar *p = pm ? scope_local(pm, pm->pnames[k]) : NULL;
    if (pm && pm->rest_idx >= 0 && k == pm->rest_idx) {
      /* rest param: pack the arguments the layout leaves it into a PolyArray,
         an unconsumed keyword hash at its tail (#3503), stopping before the
         posts. */
      int rest_end_d = L.rest_argc - pm->npost_rest;
      /* the packed arguments are the caller's: no parameter renames */
      RenHide rest_h;
      ren_hide(&rest_h, pd_ren_base);
      int framed_d = 0;
      if (L.from[k] == ARG_GATHERED)
        emit_gathered_param(c, pm, k, splat_tmp_d, &ab);
      else if (L.splat >= 0)
        emit_rest_from_splat_and_argv(splat_tmp_d, splat_at_d, k - L.splat,
                                      c, L.splat + 1, rest_end_d, argv, &ab);
      else
        framed_d = emit_rest_pack_kwh(c, k, rest_end_d, argv, L.rest_kwh, &ab);
      ren_unhide(&rest_h);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_PolyArray *_t%d = %s;\n", atmp[k], ab.p ? ab.p : "sp_PolyArray_new()");
      /* The packed rest is a fresh array in a plain C temporary: a splat's
         packing roots its accumulator only while it builds it, and the other
         packing's shortcuts (a lone typed splat converted whole, an empty
         rest) hand back an allocation with no root at all. Root it unless
         the packing holds it in the frame already (emit_rest_pack_kwh's
         general case): a parameter after the rest or a block literal
         allocates, and the callee need not root it before it allocates
         either (a method that captures its rest allocates the cell first),
         as emit_rest_held holds it. */
      if (!framed_d) {
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", atmp[k]);
      }
      atmp_ty[k] = TY_POLY_ARRAY;
      if (pd_active && pm->pnames[k]) {
        /* a later default reading the rest (`k: r.size`) reads this temp */
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_PolyArray *lv__pd%d_%d = _t%d; (void)lv__pd%d_%d;\n",
                   pd_uid, k, atmp[k], pd_uid, k);
        ren_push(pm->pnames[k], "_pd%d_%d", pd_uid, k);
      }
    }
    else if (fwd_encl && fwd_base_d + k < fwd_encl->nparams) {
      LocalVar *ep = scope_local(fwd_encl, fwd_encl->pnames[fwd_base_d + k]);
      Repr er = ep ? repr_of_slot(c, ep) : (Repr){ .as_ty = TY_POLY };
      TyKind et = er.as_ty;
      char txt[80]; snprintf(txt, sizeof txt, "lv_%s", fwd_encl->pnames[fwd_base_d + k]);
      if (p && ty_is_untyped(p->type) && et != TY_POLY) emit_boxed_repr(c, er, txt, &ab);
      else buf_puts(&ab, txt);
      Repr pr = p ? (p->type == TY_UNKNOWN ? (Repr){ .as_ty = TY_POLY } : repr_of_slot(c, p)) : er;
      TyKind att = pr.as_ty; int att_h = pr.handle;
      emit_indent(g_pre, g_indent);
      emit_repr_ctype(c, repr_rendered(c, att, att_h), g_pre);
      buf_printf(g_pre, " _t%d = ", atmp[k]);
      buf_puts(g_pre, ab.p ? ab.p : ""); buf_puts(g_pre, ";\n");
      atmp_ty[k] = att; atmp_h[k] = (char)att_h;
      if (att == TY_POLY) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", atmp[k]); }
      free(ab.p);
      continue;
    }
else {
      ArgFrom from = pm ? L.from[k] : ARG_NODE;
      /* Only a true KEYWORD param consumes a key -- a positional param whose
         name happens to match must take the provided positional instead
         (mirrors emit_args_filled). */
      int is_kwp_d = pm && pm->pnames[k] && callee_has_kwarg(c, pm, pm->pnames[k]);
      int by_splat = from == ARG_GATHERED || from == ARG_ELEM;
      int kv = (pm && kwh_d >= 0 && is_kwp_d && !kw_merged_d && !by_splat)
                 ? kwh_lookup(nt, kwh_d, pm->pnames[k]) : -1;
      /* no implementation to lay out for: the slots are the call's
         positionals as given (#4514) */
      int provided = kv >= 0 ? kv
                   : !pm ? (k < pos_argc_d ? argv[k] : -1)
                   : from == ARG_NODE ? argv[L.arg[k]]
                   : from == ARG_KWH ? kwh_d : -1;
      Buf dself_b = {0};
      const char *dself = selfptr;
      if (pm && pm->class_id >= 0 && pm->class_id != cid && !comp_ty_value_obj(c, ty_object(cid)) &&
          !comp_class_is_module(c, &c->classes[pm->class_id]) &&
          !repr_self_boxed(c, (int)(pm - c->scopes)) && !scope_takes_self_by_value(c, pm)) {
        if (class_is_exc_reopen(c, pm->class_id)) {
          buf_printf(&dself_b, "((sp_Exception *)%s)", selfptr);
          dself = dself_b.p;
        }
        else if (!is_builtin_reopen(c->classes[pm->class_id].name) && c->classes[pm->class_id].c_name) {
          buf_printf(&dself_b, "((sp_%s *)%s)", c->classes[pm->class_id].c_name, selfptr);
          dself = dself_b.p;
        }
      }
      if (pm && pm->kwrest_idx >= 0 && k == pm->kwrest_idx) {
        /* `**kwrest` callee param: collect the call's unbound keywords --
           the caller's expressions, so with no parameter renames */
        RenHide kr_h;
        ren_hide(&kr_h, pd_ren_base);
        int krhash = emit_kwrest_collect(c, pm, kwh_d, ds_tmp_d, ds_type_d, argsNode);
        ren_unhide(&kr_h);
        /* The shared temp is declared the parameter's type below: a kwrest
           held boxed (one the method reassigns a value of another class, as
           `options = merged_options(options)` does) takes the collected hash
           boxed, as emit_args_filled hands it over. Passed as the bare
           pointer, the sp_RbVal temp's store did not compile. */
        if (p && (ty_is_untyped(p->type)))
          buf_printf(&ab, "sp_box_obj(_t%d, %s)", krhash,
                     kwrest_any_key(c, pm) ? "SP_BUILTIN_POLY_POLY_HASH" : "SP_BUILTIN_SYM_POLY_HASH");
        else buf_printf(&ab, "_t%d", krhash);
      }
      else if (!by_splat && kv < 0 && ds_tmp_d >= 0 && is_kwp_d) {
        /* keyword param fed by a forwarded `**hash`: extract by name. The
           default a missing key falls back to reads the callee's self, as
           the defaults below do: `def m(k1: @d)` called `C.new.m(**h)` read
           the caller's @d, and at the top level named no self at all. */
        DefaultSelf sv_sb = default_self_bind(dself, arm_default_self_deref(c, cid, pm), pm->class_id);
        emit_ds_param_extract(c, pm, k, ds_tmp_d, ds_type_d, &ab);
        default_self_leave(sv_sb);
      }
      else if (by_splat) {
        /* from the gather or the splat spread in place; a default past its
           end reads the callee's self, as the defaults below do: `def m(a =
           @x, c)` read the caller's */
        DefaultSelf sv_sb = default_self_bind(dself, arm_default_self_deref(c, cid, pm), pm->class_id);
        if (from == ARG_GATHERED) emit_gathered_param(c, pm, k, splat_tmp_d, &ab);
        /* the dispatch binds each argument to a rooted temp of its own:
           an element's handle is held there, with no second root */
        else emit_elem_param(c, pm, k, L.arg[k], splat_tmp_d, splat_at_d, L.gather, 0, &ab);
        default_self_leave(sv_sb);
      }
      else {
        /* Default expressions (e.g. `@ivar * 10`) reference the callee's self and
           callee's class, not the caller's. Temporarily redirect both. A value-
           type receiver is a by-value struct, so its ivars dereference with `.`,
           not `->` (without this, `def m(r = @r)` emits `selfval->iv_r`). */
        DefaultSelf sv_sb = provided < 0
          ? default_self_bind(dself, arm_default_self_deref(c, cid, pm), pm ? pm->class_id : g_cg.self.emitting_class_id)
          : (DefaultSelf){ { g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id }, g_cg.self.ie_rself_on };
        /* a provided argument is the caller's expression: a caller local that
           happens to share a parameter's name must not resolve to the temp */
        RenHide pd_h;
        if (provided >= 0) ren_hide(&pd_h, pd_ren_base);
        /* no implementation: there is no parameter list to read a default
           or a coercion from, so the argument is the caller's expression as
           written (#4514) */
        if (!pm) { if (provided >= 0) emit_expr(c, provided, &ab); else buf_puts(&ab, "0"); }
        else if (provided >= 0 && k < 16 && p && oint_kind(p->type) && param_strict(c, pmi, k, NULL, NULL) &&
                 (node_may_be_nil(c, provided) || repr_of(c, provided).kind == RK_BOXED)) {
          emit_oint_expr(c, provided, p->type, &ab);
          strict_pend[k] = 1;
        }
        else emit_arg_or_default(c, pm, k, provided, &ab);
        if (provided >= 0) ren_unhide(&pd_h);
        default_self_leave(sv_sb);
      }
      free(dself_b.p);
      Repr pr = p ? repr_of_slot(c, p) : repr_of(c, k < argc ? argv[k] : -1);
      TyKind att = pr.as_ty; int att_h = p ? pr.handle : 0;
      if (p && att == TY_UNKNOWN) { att = TY_POLY; att_h = 0; }  /* poly in the callee signature */
      atmp_ty[k] = att; atmp_h[k] = (char)att_h;
      /* an argument the call ran first (emit_args_before_binding), or an
         enclosing emission bound (emit_operands_in_order), is its rooted
         temp already, when the slot takes it unconverted. Held in a second
         temp in g_pre, an enclosing binding's temp is named ahead of the
         statement that declares it, and emit_operands_in_order takes the
         call back: the argument and its blocks were emitted again with the
         whole call, once per enclosing call (`E.new.child(E.new.on_click
         { })...` gave 2^depth copies of each block). An enclosing binding
         is recorded for emit_dispatch, which names it in g_pre when the
         dispatch put anything there to run ahead of it. */
      int ran_t = provided >= 0 && repr_as_ty(c, provided) == att && !att_h
                    ? view_rendered_temp(provided, argov_saved_d, ab.p, &atmp_o[k]) : -1;
      if (ran_t < 0 && provided >= 0 && repr_as_ty(c, provided) == att && !att_h && g_n_disp_outer < MAX_ARG_OVERRIDE) {
        ran_t = view_rendered_temp(provided, 0, ab.p, &atmp_o[k]);
        if (ran_t >= 0) g_disp_outer_t[g_n_disp_outer++] = ran_t;
      }
      if (ran_t >= 0) atmp[k] = ran_t;
      else {
        emit_indent(g_pre, g_indent);
        /* an Integer / Float parameter holding its nil beside the value is
           bound as its oint, and the temp is declared the same */
        if (p && oint_kind(att) && slot_is_oint(p)) { buf_puts(g_pre, oint_ctype(att)); atmp_o[k] = 1; }
        else if (k < 16 && strict_pend[k]) buf_puts(g_pre, oint_ctype(att));
        else emit_repr_ctype(c, repr_rendered(c, att, att_h), g_pre);
        buf_printf(g_pre, " _t%d = ", atmp[k]);
        buf_puts(g_pre, ab.p ? ab.p : ""); buf_puts(g_pre, ";\n");
        /* Root heap-typed arg temps: evaluating a later argument may allocate
           and collect an earlier one still sitting in its temp. A copy of a
           parameter nothing reassigns, or of a local nothing in this
           statement can rebind, is held by the local's own root: Interp#visit
           passed its env on through a pushed and popped root at every
           recursive call, and ao_render's sampling loop its ray and isect at
           each of four intersect calls. */
        int held = (att == TY_POLY || needs_root(att)) &&
                   provided >= 0 && repr_as_ty(c, provided) == att && !att_h &&
                   (nc_bound || read_of_fixed_param(c, provided) || read_unbound_in_stmt(c, provided));
        if (!held && ty_gc_holds_refs(c, att)) {
          emit_indent(g_pre, g_indent);
          emit_gc_root_tmp_refs_h(c, att, att_h, atmp[k], g_pre);
          buf_puts(g_pre, "\n");
        }
      }
      if (pd_active && pm->pnames[k]) {
        /* alias the temp (already rooted) under the rename's spelling, and
           register the rename AFTER it so only a LATER default reads it */
        emit_indent(g_pre, g_indent);
        if (p && oint_kind(att) && slot_is_oint(p)) buf_puts(g_pre, oint_ctype(att)); else emit_repr_ctype(c, repr_rendered(c, att, att_h), g_pre);
        buf_printf(g_pre, " lv__pd%d_%d = _t%d; (void)lv__pd%d_%d;\n", pd_uid, k, atmp[k], pd_uid, k);
        char pdn[48]; snprintf(pdn, sizeof pdn, "_pd%d_%d", pd_uid, k);
        emit_pd_cell_alias(c, p, pdn);
        ren_push(pm->pnames[k], "_pd%d_%d", pd_uid, k);
        pd_alias[k] = 1;
      }
    }
    free(ab.p);
  }
  /* a default that assigns an earlier parameter (`b = (a = 4)`) wrote its
     alias, or its cell when a closure captures the parameter; the call
     passes the temp, which takes the value */
  for (int k = 0; pd_active && k < np; k++)
    if (pd_alias[k]) {
      LocalVar *cp = scope_local(pm, pm->pnames[k]);
      int cell = cp && cp->is_cell;
      for (int j = k + 1; j < pm->nparams; j++)
        if (pm->pdefault && pm->pdefault[j] >= 0 && subtree_writes_var(c, pm->pdefault[j], pm->pnames[k], VW_LOCAL)) {
          emit_indent(g_pre, g_indent);
          if (!cell) buf_printf(g_pre, "_t%d = lv__pd%d_%d;\n", atmp[k], pd_uid, k);
          else if (cp->type == TY_PROC) buf_printf(g_pre, "_t%d = (sp_Proc *)(uintptr_t)*_cell__pd%d_%d;\n", atmp[k], pd_uid, k);
          else buf_printf(g_pre, "_t%d = *_cell__pd%d_%d;\n", atmp[k], pd_uid, k);
          break;
        }
    }
  free(pd_alias);
  g_ren.n = pd_ren_base;   /* the renames served the defaults only */
  view_unbind(argov_saved_d);
  /* the strict parameters' checks, in the callee's order: each nil raises
     the error the callee's first use would have, and the parameter takes
     the plain value */
  for (int pass = 0; pass < 16; pass++)
    for (int k = 0; k < np && k < 16; k++) {
      int ord = -1;
      if (!strict_pend[k] || !param_strict(c, pmi, k, NULL, &ord) || ord != pass) continue;
      const char *what = NULL;
      int kd = param_strict(c, pmi, k, &what, NULL);
      TyKind pt = atmp_ty[k];
      const char *fn = kd == 1 ? (pt == TY_FLOAT ? "sp_ofloat_val" : "sp_oint_val")
                               : (pt == TY_FLOAT ? "sp_ofloat_opnd_in" : "sp_oint_opnd_in");
      int tv = ++g_tmp;
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "%s _t%d = %s(_t%d, \"%s\");\n", c_type_name(pt), tv, fn, atmp[k], what ? what : "");
      /* the checked temp is the plain value: the arm takes it as such, not
         unwrapped a second time (#8576) */
      atmp[k] = tv; atmp_o[k] = 0;
    }

  /* a trailing splat's count, refused once every argument has run */
  if (given_d >= 0) {
    char gvn[32]; snprintf(gvn, sizeof gvn, "_t%d", given_d);
    emit_positional_count_check(c, pm, gvn);
  }
  /* &block param that escapes: pre-evaluate the block as sp_Proc * temp.
     When the call site has no block, blk_tmp stays -1 and we pass NULL. */
  int blk_tmp = -1;
  int needs_blk_arg = m && m->blk_param && m->blk_param[0] && !m->yields;
  if (needs_blk_arg) {
    int blk0 = blk_node;
    blk_node = resolve_forwarded_block(c, blk0);
    const char *fwd = forwarded_real_proc(blk0, blk_node);
    if (blk_node >= 0) blk_tmp = hoist_block_proc(c, blk_node);
    else if (fwd) {
      blk_tmp = ++g_tmp;
      emit_indent(g_pre, g_indent);
      emit_root_ptr(g_pre, "sp_Proc", blk_tmp, fwd, "\n");
    }
  }

  if (!virtual) {
    /* A yielding method the inliner left to this call (a default that reads
       self keeps it from splicing) has no function of its own: its proc
       form, handed the call's block as a proc, or none, as a switch arm
       calls it. The plain name was never emitted. */
    int pf_d = m && m->yields ? scope_proc_form_of(c, mi) : -1;
    Scope *callee = pf_d >= 0 ? &c->scopes[pf_d] : m;
    /* (the block the call gives, as the switch arms take it: a `&blk`
       naming the inlined method's own block is that method's caller's
       block, or the real proc it was handed, or none; taken as written, it
       read the inlined method's block parameter, which has no C local) */
    if (pf_d >= 0 && blk_node >= 0) {
      int blk0 = blk_node;
      blk_node = resolve_forwarded_block(c, blk0);
      const char *fwd = forwarded_real_proc(blk0, blk_node);
      if (blk_node >= 0) blk_tmp = hoist_block_proc(c, blk_node);
      else if (fwd) {
        blk_tmp = ++g_tmp;
        emit_indent(g_pre, g_indent);
        emit_root_ptr(g_pre, "sp_Proc", blk_tmp, fwd, "\n");
      }
    }
    /* the clone answers boxed, whatever this call's type: its value goes
       through the conversion a switch arm's takes (emit_disp_arm_assign) */
    Buf pf_call; memset(&pf_call, 0, sizeof pf_call);
    Buf *direct_b = b;
    /* a plain Integer or Float answer into a slot that holds the oint (the
       dispatch's result joined a raising override's nil: `prime = succ`
       with Base#succ raising and Gen#succ an Integer) takes the switch
       arm's conversion too; assigned as it was, the C did not build */
    int wrap_o = pf_d < 0 && slot.kind == RK_OPT && m && !method_ret_is_oint(m);
    /* (so does a private def's face twin, which only raises and so answers nothing, where a subclass's public word
       opens the def and its value types the call) */
    int wrap_v = pf_d < 0 && result_id >= 0 && m && method_is_void(m) && cplan_private_face(c, (int)(m - c->scopes));
    if ((pf_d >= 0 || wrap_o || wrap_v) && !ret_is_void) b = &pf_call;
    /* (the same where the call node, not the dispatch, holds the oint: the
       receiver's class is known and the callee answers plain) */
    int lift_o = pf_d < 0 && !wrap_o && !ret_is_void && oint_kind(ret) && m && !method_ret_is_oint(m) &&
                 (TyKind)m->ret == ret &&   /* (a plain answer of the slot's own kind: a boxed one, under promote, has its own conversion) */
                 g_nd.call_id >= 0 && repr_opt_producer(c, g_nd.call_id);
    if (lift_o) buf_printf(b, "%s(", oint_of(ret));
    /* a value-type receiver is passed by value (no pointer cast); so is
       the self of an Object / Array / Hash / Numeric reopening, which its
       methods take boxed (emit_method_signature) and which has no struct */
    if (comp_ty_value_obj(c, ty_object(cid)) || reopen_takes_boxed_self(c, defcls)) {
      /* only a value type's initialize holds self through a pointer
         (g_self_deref "->"): its methods take the object, but an initialize
         (a version entry's arm of one) the pointer (scope_takes_self_by_value) */
      int vptr = comp_ty_value_obj(c, ty_object(cid)) && g_cg.self.self && sp_streq(selfptr, g_cg.self.self) &&
                 g_cg.self.self_deref && sp_streq(g_cg.self.self_deref, "->") && scope_takes_self_by_value(c, callee);
      /* An Array or Hash subclass instance is a typed pointer to its own
         struct, and the reopening's method takes the builtin it starts
         with, boxed: the version entry of a method the subclass and the
         reopening both define arms a bare call to the reopening's
         version, and the pointer passed as it was did not compile. Boxed
         as every boxed use of the instance is (arysub_box_id). */
      /* So is a program class's instance reaching a method a reopened
         Numeric or Object defines (`class Money < Numeric` calling abs). */
      if (!vptr && cid >= 0 && reopen_takes_boxed_self(c, defcls) &&
          (c->classes[cid].ary_root > 0 ||
           (cid != defcls && !reopen_takes_boxed_self(c, cid) && !comp_ty_value_obj(c, ty_object(cid)) &&
            !is_builtin_reopen(c->classes[cid].name)))) {
        buf_printf(b, "%s(", mc_method(c, callee));
        emit_boxed_text(c, ty_object(cid), selfptr, b);
      }
      else buf_printf(b, vptr ? "%s((*%s)" : "%s(%s", mc_method(c, callee), selfptr);
    }
    else
      buf_printf(b, "%s((sp_%s *)%s", mc_method(c, callee), arm_self_cname(c, defcls), selfptr);
    for (int k = 0; k < np; k++) {
      /* a temp the call ran first keeps its own form: the parameter's */
      if (pf_d >= 0) emit_arm_arg(c, callee, k, atmp[k], atmp_ty[k], atmp_h[k], atmp_o[k], b);
      else if (m && atmp_o[k] && atmp_ty[k] != TY_POLY) emit_arm_arg(c, m, k, atmp[k], atmp_ty[k], atmp_h[k], 1, b);
      else buf_printf(b, ", _t%d", atmp[k]);
    }
    if (pf_d >= 0) {
      if (blk_tmp >= 0) buf_printf(b, ", _t%d", blk_tmp);
      else buf_puts(b, ", NULL");
    }
    if (needs_blk_arg) {
      if (blk_tmp >= 0) buf_printf(b, ", _t%d", blk_tmp);
      else buf_puts(b, ", NULL");
    }
    buf_puts(b, ")");
    if (lift_o) buf_puts(b, ")");
    if (b == &pf_call) {
      b = direct_b;
      int rt = ++g_tmp;
      buf_puts(b, "({ ");
      emit_result_ctype(c, slot, b);
      buf_printf(b, " _t%d; ", rt);
      emit_disp_arm_assign(c, callee, pf_call.p ? pf_call.p : "", slot, rt, b);
      buf_printf(b, "_t%d; })", rt);
      free(pf_call.p);
    }
    free(atmp); free(atmp_ty); free(atmp_h); free(atmp_o); arg_layout_free(&L);
    return;
  }

  /* runtime dispatch on cls_id (GCC statement-expression) */
  int rtmp = ++g_tmp;
  Buf rct; memset(&rct, 0, sizeof rct);
  emit_result_ctype(c, slot, &rct);
  buf_printf(b, "({ %s _t%d; switch (", rct.p, rtmp);
  emit_obj_dispatch_key(c, cid, selfptr, b);
  buf_puts(b, ") {");
  /* (the classes the plan lets in take the arms, the rest a cold switch
     of their own in the default, as emit_dispatch_per_arm's) */
  unsigned char *held = disp_held_new(c, miss_id, cid, name);
  int cold = 0;
  for (int pass = 0; pass < (held ? 2 : 1); pass++) {
    ArmText *at = NULL;
    int nat = 0, cat = 0;
    disp_uniform_arms(c, cid, name, held, pass, 0, selfptr, rtmp, np, atmp, atmp_ty, atmp_h, atmp_o,
                      slot, &at, &nat, &cat);
    /* The cold switch lists every class below cid the plan leaves out, and
       every site of the method wrote it again: a program with many classes
       below cid and many sites wrote their product. Written with an arm
       for every class below cid, the held ones too (the hot switch answers
       them first), it is the method's own, not the site's, and reads only
       the receiver, held in a temp of its own, and the argument temps: it
       moves into a dispatch function the sites share (pd_hoist_typed). A
       switch too small to be worth a call, a value object's or an
       exception's (whose receiver is no plain pointer to its class) stays
       in place. */
    if (pass && nat && !comp_ty_value_obj(c, ty_object(cid)) && !class_is_exc_subclass(c, cid) && !class_is_exc_reopen(c, cid)) {
      int sv_tmp = g_tmp;
      int stmp = ++g_tmp, ctmp = ++g_tmp;
      char sname[32]; snprintf(sname, sizeof sname, "_t%d", stmp);
      unsigned long clm = g_lm_moves;
      Buf rb; memset(&rb, 0, sizeof rb);
      buf_printf(&rb, "%s _t%d; switch (", rct.p, ctmp);
      emit_obj_dispatch_key(c, cid, sname, &rb);
      buf_puts(&rb, ") {");
      ArmText *all = NULL;
      int nall = 0, call = 0;
      disp_uniform_arms(c, cid, name, held, pass, 1, sname, ctmp, np, atmp, atmp_ty, atmp_h, atmp_o,
                        slot, &all, &nall, &call);
      arm_texts_flush(c, all, nall, &rb);
      free(all);
      disp_uniform_default(c, cid, miss_id, name, m, defcls, sname, ctmp, np, atmp, slot, &rb);
      int *pid = sp_xmalloc(sizeof(int) * (size_t)(np + 1));
      char **pct = sp_xmalloc(sizeof(char *) * (size_t)(np + 1));
      Buf pb; memset(&pb, 0, sizeof pb);
      buf_printf(&pb, "sp_%s *", c->classes[cid].c_name);
      pid[0] = stmp; pct[0] = pb.p;
      for (int a = 0; a < np; a++) {
        Buf ab; memset(&ab, 0, sizeof ab);
        if (atmp_o[a]) buf_puts(&ab, oint_ctype(atmp_ty[a])); else emit_repr_ctype(c, repr_rendered(c, atmp_ty[a], atmp_h[a]), &ab);
        pid[a + 1] = atmp[a]; pct[a + 1] = ab.p;
      }
      int moved = pd_hoist_typed(c, g_nd.call_id, name, &rb, 0, clm, ctmp, rct.p, pid, (const char *const *)pct, np + 1);
      for (int a = 0; a <= np; a++) free(pct[a]);
      free(pct); free(pid);
      if (moved) {
        buf_printf(b, " default: sp_cold_path(); { sp_%s *%s = (sp_%s *)(%s); %s _t%d = _t%d; break; }",
                   c->classes[cid].c_name, sname, c->classes[cid].c_name, selfptr, rb.p, rtmp, ctmp);
        cold = 2;
      }
      /* (left in place: the temps it took are given back) */
      else g_tmp = sv_tmp;
      free(rb.p);
    }
    if (cold == 2) {
      for (int t = 0; t < nat; t++) free(at[t].t.p);
      free(at);
      break;
    }
    if (pass && nat) {
      buf_puts(b, " default: sp_cold_path(); switch (");
      emit_obj_dispatch_key(c, cid, selfptr, b);
      buf_puts(b, ") {");
      cold = 1;
    }
    arm_texts_flush(c, at, nat, b);
    free(at);
  }
  if (cold != 2) disp_uniform_default(c, cid, miss_id, name, m, defcls, selfptr, rtmp, np, atmp, slot, b);
  if (cold == 1) buf_puts(b, " }");
  free(held); free(rct.p);
  buf_printf(b, " } _t%d; })", rtmp);
  free(atmp); free(atmp_ty); free(atmp_h); free(atmp_o); arg_layout_free(&L);
}



/* True if `recv` names the constant `name` as a bare ConstantReadNode, a
   root-anchored absolute path `::name`, or a constant alias resolving to that
   builtin class/module. */
int recv_is_const(const Compiler *c, const NodeTable *nt, int recv, const char *name) {
  if (recv < 0) return 0;
  NodeKind rk = nt_kind(nt, recv);
  if (rk == NK_NONE) return 0;
  if (nt_is_const_ref_kind(rk)) {
    const char *bn = const_node_builtin_name((Compiler *)c, recv);
    if (bn) return sp_streq(bn, name);
    int rci = const_node_class_index((Compiler *)c, recv);
    if (rci >= 0 && comp_class_in_namespace(c, rci)) return 0;
  }
  if (rk == NK_ConstantReadNode ||
      (rk == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0)) {
    const char *n = key_name(c, recv);
    return n && sp_streq(n, name);
  }
  return 0;
}

int sp_is_fiber_storage_recv(const NodeTable *nt, int recv) {
  if (recv < 0) return 0;
  NodeKind rk = nt_kind(nt, recv);
  if (rk == NK_NONE) return 0;
  if (rk == NK_ConstantReadNode ||
      (rk == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0)) {
    const char *rn = nt_str(nt, recv, "name");
    return rn && sp_streq(rn, "Fiber");
  }
  if (rk == NK_CallNode) {
    const char *rn = nt_str(nt, recv, "name");
    int rr = nt_ref(nt, recv, "receiver");
    if (!rn || !sp_streq(rn, "current") || rr < 0) return 0;
    NodeKind rrk = nt_kind(nt, rr);
    const char *rrn = nt_str(nt, rr, "name");
    return rrk == NK_ConstantReadNode && rrn && sp_streq(rrn, "Fiber");
  }
  return 0;
}

void emit_method_call_mi(Compiler *c, int id, int mi, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  Scope *m = mi >= 0 ? &c->scopes[mi] : NULL;
  if (m && m->name && !sp_streq(m->name, name) && scope_reads_callee(c, mi)) {
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, "sp_callee_name = ");
    emit_str_literal(g_pre, name);
    buf_puts(g_pre, ";\n");
  }
  if (m) nd_callee(c, id, mi, -1, 0);
  if (m) buf_printf(b, "%s(", mc_method(c, m));
  else buf_printf(b, "sp_%s(", mc_top(c, name));
  emit_args_filled(c, mi, nt_ref(nt, id, "arguments"), "", b);
  if (m && m->blk_param && m->blk_param[0] && !m->yields) {
    int blk0 = nt_ref(nt, id, "block");
    int blk_node = resolve_forwarded_block(c, blk0);
    const char *fwd = forwarded_real_proc(blk0, blk_node);
    int wrote_args = m->nparams > 0;
    if (wrote_args) buf_puts(b, ", ");
    if (blk_node >= 0) buf_printf(b, "_t%d", hoist_block_proc(c, blk_node));
    else if (fwd) buf_puts(b, fwd);
    else buf_puts(b, "NULL");
  }
  buf_puts(b, ")");
}

/* `Klass.new(args) { block }` where Klass#initialize yields: the constructor
   only allocates (a yielding initialize is never emitted), so inline the
   initialize body at the call site with self bound to the fresh object and the
   literal block feeding its yields -- the same per-call-site specialization as
   ordinary yield-method inlining. Returns 1 if handled. */
