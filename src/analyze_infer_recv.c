/* analyze_infer_recv.c -- receiver-typed call inference, split out of
   infer_call. Pure code movement, no logic change: each helper holds the arms
   for one receiver kind, in their original order, and infer_call calls it at
   the point those arms occupied.

   The helpers report `1 = handled` with the type through `out` rather than
   returning a TyKind, because TY_UNKNOWN is a real answer here -- a String
   range's whole traversal face deliberately answers UNKNOWN so the element
   array serves it -- and a bare TyKind return could not tell that from
   "declined". */
#include "analyze_internal.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include <stdio.h>
#include <string.h>

/* infer_type through fold_seed_kind, which owns the rule (see types.c). */
static TyKind fold_seed_infer_ty(Compiler *c, int node) {
  return fold_seed_kind(infer_type(c, node), nt_type(c->nt, node));
}

/* The operator a seeded fold applies, whichever spelling was used.
   `reduce(seed, :op)` carries the symbol as the trailing argument, with the
   seed in front of it; `reduce(seed, &:op)` carries it in the block, which
   leaves the seed as the only argument. Both are the same fold and take the
   same accumulator rule -- reading only the argument list typed the &:op
   spelling from the seed and then dropped it. */
static const char *fold_seed_op_sym(Compiler *c, int id, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  if (argc >= 2 && argv) return sym_static_value(c, argv[argc - 1]);
  if (argc != 1) return NULL;
  { int blk = nt_call_block_arg(nt, id);
    if (blk < 0) return NULL;
    { int ex = nt_ref(nt, blk, "expression");
      if (ex >= 0 && nt_kind(nt, ex) == NK_SymbolNode)
        return nt_str(nt, ex, "value"); } }
  return NULL;
}

/* True when `id` is the receiver of an enclosing call that carries a block:
   the chain emitters own that shape (arr.map.with_index { }), so the inner
   blockless call must keep its legacy typing. */
static int call_is_chain_receiver_with_block(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    if (nt_ref(nt, n, "receiver") != id) continue;
    if (nt_ref(nt, n, "block") < 0) return 0;
    /* `<blockless>.each { blk }` is the one chained consumer that does not take
       the block for ITSELF: Enumerator#each runs the method the Enumerator came
       from, which the desugar rewrites back to `<blockless> { blk }` -- and it
       recognises that shape by this call being typed an Enumerator. Left in the
       guard, `arr.map.each { }` typed neither and answered NoMethodError at run
       time (#4331). */
    /* to_a / entries ignore their block: `arr.map.to_a { }` is the
       Enumerator's elements */
    { const char *cn = nt_str(nt, n, "name");
      if (cn && (sp_streq(cn, "each") || is_to_array_alias(cn))) return 0; }
    return 1;
  }
  return 0;
}

/* The Array row a call finds, but for a blockless row that is not the call's
   to state: the receiver of a block chain (arr.select.with_index { }) is
   answered by the rules after the lookup (BOPF_NOT_CHAIN_RECV). */
static const BuiltinOp *array_call_row(Compiler *c, int id, const char *name, int argc,
                                       const int *argv, int has_block) {
  const BuiltinOp *op = bop_find(BOP_ANY_ARRAY, name, argc, has_block);
  if (op && (op->flags & BOPF_NOT_CHAIN_RECV) && call_is_chain_receiver_with_block(c, id)) return NULL;
  return an_bop_find_arg(c, id, BOP_ANY_ARRAY, name, argc, argv, has_block);
}

/* Object's face of a Float or String range (tap / then, instance_variables,
   `!`, object_id, display, ...): the universal rules type it about the range
   itself, as they do for an Integer range. `=~` is no longer Object's, and
   reaches the same rules to raise NoMethodError on the range. The names
   that hand the receiver on keep their routes: to_enum / enum_for walk the
   members through each, instance_eval / instance_exec run their block over
   the member face, and method / public_method bind a wrapper that has no
   slot for a by-value range. */
int range_object_face(const char *name) {
  if (is_object_receiver_handoff(name)) return 0;
  return object_public_method_name(name) || is_match_operator(name);
}

/* Range receivers: the Float and String range faces, and the Integer-range
   arms that answer without materializing. The redispatch that rewrites `rt`
   to the int array stays in infer_call: it changes the receiver kind for
   every arm after it rather than answering. */
int infer_range_call(Compiler *c, int id, TyKind rt, TyKind *out) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int args = nt_ref(nt, id, "arguments");
  int argc = 0;
  const int *argv = NULL;
  if (args >= 0) argv = nt_arr(nt, args, "arguments", &argc);
  (void)argv; (void)recv;
  if (!name) return 0;
  /* A Float range (1.0..3.0) is a distinct type with float endpoints; it is
     not iterable, so its whole method face reduces to endpoint queries,
     membership tests, and the sole materializing method, step. */
  /* String range ("a".."e"): the endpoints answer natively; every traversal
     rides the materialized element array (#3064). */
  if (rt == TY_STR_RANGE) {
    const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    if (range_object_face(name)) return 0;
    /* everything else is served by the element array (see the desugar) */
    { *out = TY_UNKNOWN; return 1; }
  }
  if (rt == TY_FLOAT_RANGE) {
    /* a blockless step over an endless one is walked as it is read */
    if (is_step_call(name) && argc <= 1 && nt_ref(nt, id, "block") < 0 &&
        range_lit_endless(c, nt_ref(nt, id, "receiver"))) { *out = TY_ENUMERATOR; return 1; }
    /* overlap? answers through sp_range_overlap_v, as an Integer Range's does */
    if (sp_streq(name, "overlap?") && argc == 1) { *out = TY_BOOL; return 1; }
    /* #size counts the integers the range enumerates: a Float answer, since an
       unbounded end makes it Infinity (#3670). Only an Integer begin has an
       enumeration at all; the emitter checks that and leaves the rest to the
       TypeError CRuby raises. */
    if ((is_size_or_count(name)) && argc == 0 &&
        nt_ref(nt, id, "block") < 0) {
      int rq3 = nt_paren_single(nt, nt_ref(nt, id, "receiver"));
      int lo3 = (rq3 >= 0 && nt_kind(nt, rq3) == NK_RangeNode) ? nt_ref(nt, rq3, "left") : -1;
      if (lo3 >= 0 && infer_type(c, lo3) == TY_INT) { *out = TY_FLOAT; return 1; }
    }
    if (sp_streq(name, "begin") || sp_streq(name, "end") ||
        sp_streq(name, "first") || sp_streq(name, "last") ||
        sp_streq(name, "min") || sp_streq(name, "max")) {
      /* A range is a Float range when EITHER endpoint is one, and the endpoint
         methods answer the endpoint the caller wrote: `(-Float::INFINITY..5).max`
         is the Integer 5 (#3837). */
      if (argc == 0) {
        int rnode = recv;
        for (int g = 0; g < 8 && rnode >= 0 && nt_kind(nt, rnode) == NK_ParenthesesNode; g++) {
          int pb2 = nt_ref(nt, rnode, "body");
          int pn2 = 0; const int *ps2 = pb2 >= 0 ? nt_arr(nt, pb2, "body", &pn2) : NULL;
          rnode = (pn2 == 1 && ps2) ? ps2[0] : -1;
        }
        if (rnode >= 0 && nt_kind(nt, rnode) == NK_RangeNode) {
          int side = (sp_streq(name, "begin") || sp_streq(name, "first") ||
                      sp_streq(name, "min")) ? nt_ref(nt, rnode, "left") : nt_ref(nt, rnode, "right");
          if (side >= 0 && infer_type(c, side) == TY_INT) { *out = TY_INT; return 1; }
        }
      }
      if (argc == 0) { *out = TY_FLOAT; return 1; }
      /* min(n)/max(n) and first(n)/last(n) enumerate (and raise): their
         rows state the boxed answer; any other name or count, and a block
         form of min and max, has no row and answers boxed as well */
      { const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
        *out = op ? bop_result(op, rt) : TY_POLY; return 1; }
    }
    {
      const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
      if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    }
    if (range_object_face(name)) return 0;
    /* A name with no row is genuinely undefined: leave it UNKNOWN. The
       respond_to? probe reads that as "not dispatchable" (false), matching
       an ordinary int range, and a real call errors like any unknown method. */
    { *out = TY_UNKNOWN; return 1; }
  }
  /* endless literal range: size is the Float infinity; take/first with a
     count materialize just the counted prefix (nothing else can) */
  /* (1..5.5): the end readers answer the Float the caller wrote; the integer
     representation truncated it (#3896). */
  if (rt == TY_RANGE && recv >= 0 && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      (sp_streq(name, "end") || sp_streq(name, "last") || sp_streq(name, "max")) &&
      range_lit_float_end(c, recv) >= 0)
    { *out = TY_FLOAT; return 1; }
  if (rt == TY_RANGE && recv >= 0) {
    int rnA = nt_paren_single(nt, recv);
    /* a local holding only such a literal counts too (sole-assignment) */
    if (rnA >= 0 && nt_type(nt, rnA) && nt_kind(nt, rnA) != NK_RangeNode) {
      int slA = local_sole_range_node(c, rnA);
      if (slA >= 0) rnA = slA;
    }
    /* a beginless one's #count is Infinity too (#size raises, served below) */
    if (rnA >= 0 && nt_kind(nt, rnA) == NK_RangeNode &&
        (nt_ref(nt, rnA, "left") < 0 || nt_kind(nt, nt_ref(nt, rnA, "left")) == NK_NilNode) &&
        sp_streq(name, "count") && argc == 0 && nt_ref(nt, id, "block") < 0)
      { *out = TY_FLOAT; return 1; }
    if (rnA >= 0 && nt_kind(nt, rnA) == NK_RangeNode &&
        (nt_ref(nt, rnA, "right") < 0 ||
         infer_end_is_float_inf(c, nt_ref(nt, rnA, "right"))) &&
        nt_ref(nt, rnA, "left") >= 0) {
      if ((is_size_or_count(name)) && argc == 0 &&
          nt_ref(nt, id, "block") < 0)
        { *out = TY_FLOAT; return 1; }   /* an endless range counts forever: Infinity (#3668) */
      if ((is_first_or_take(name)) && argc == 1)
        { *out = TY_INT_ARRAY; return 1; }
      /* the block forms that walk up from the bounded end rather than
         materializing: the elements are the range's own ints (#3863) */
      if (nt_ref(nt, id, "block") >= 0 && argc == 0) {
        if (is_find_alias(name)) { *out = TY_INT; return 1; }
      }
    }
  }
  /* min(n) / max(n) on an Integer Range answer an Array of its ints, however
     the Range is bounded (#3665) */
  if (rt == TY_RANGE && recv >= 0 && argc == 1 && nt_ref(nt, id, "block") < 0 &&
      (is_minmax_query(name) || sp_streq(name, "take")))
    { *out = TY_INT_ARRAY; return 1; }
  /* Range#sum(seed): CRuby adds the closed form to an INTEGER seed and answers
     a Float for a seed of any other class (it runs the seed through
     Kernel#Float first), so only an Integer or Float seed lands in a scalar
     slot -- a Bignum seed wrapped in one, and a Rational one did not compile
     at all. */
  if (rt == TY_RANGE && is_sum_name(name) && argc <= 1 &&
      nt_ref(nt, id, "block") < 0) {
    TyKind st = argc == 1 ? fold_seed_infer_ty(c, argv[0]) : TY_INT;
    if (st == TY_FLOAT) { *out = TY_FLOAT; return 1; }
    *out = !g_promote_mode && fold_seed_typed(st, TY_INT) ? TY_INT : TY_POLY;
    return 1;
  }
  /* each_slice(n) { } / each_cons(n) { } answer the receiver, which the value
     emitter yields; the materializing redispatch below would otherwise type
     them as the int array it walks, and an assigned result then printed the
     elements instead of the Range (#3920). */
  if (rt == TY_RANGE && nt_ref(nt, id, "block") >= 0 &&
      nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode &&
      ((argc == 1 && (is_each_window(name))) ||
       (argc == 0 && (sp_streq(name, "reverse_each") || sp_streq(name, "each_with_index")))))
    { *out = TY_RANGE; return 1; }
  return 0;
}

/* Numeric receivers: the Complex and Rational faces, the mixed Integer/Float x Complex operators, and the curried-Proc accumulator */
int infer_numeric_call(Compiler *c, int id, TyKind rt, TyKind *out) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int args = nt_ref(nt, id, "arguments");
  int argc = 0;
  const int *argv = NULL;
  if (args >= 0) argv = nt_arr(nt, args, "arguments", &argc);
  (void)argv; (void)recv; (void)nt;
  if (!name) return 0;
  /* A numeric receiver and a coercing user object: the answer is whatever the
     pair #coerce hands back computes, and that is a run-time class -- CRuby's
     own `def coerce(v) = [2.0, v]` turns an Integer receiver's #modulo into a
     Float. Typed from the receiver instead, the named methods reinterpreted
     the boxed result under the wrong tag: 5.modulo(obj) read the bits of 2.0
     as an Integer and printed 4611686018427387904. The comparisons keep their
     bool and `<=>` its int, which the protocol cannot widen. This mirrors
     emit_numeric_coerce_call's guard so the two agree on every shape. */
  if (argc == 1 && recv >= 0 && is_numeric_coerce_op(name) &&
      !is_cmp_op(name) && !sp_streq(name, "<=>") &&
      nt_ref(nt, id, "block") < 0 &&
      (rt == TY_INT || rt == TY_FLOAT || rt == TY_RATIONAL || rt == TY_BIGINT)) {
    TyKind ac = comp_ntype(c, argv[0]);
    if (ty_is_object(ac) && class_has_coerce_shape(c, id, argv[0], ty_object_class(ac))) {
      *out = TY_POLY;
      return 1;
    }
  }
  /* Integer#&, #| and #^ fail to coerce an operand with no integer in it
     (emit_int_operand_fail), so the call answers only where the receiver
     is nil: nil's own boolean (`x & true` of a nil x is false) */
  if (rt == TY_INT && argc == 1 && recv >= 0 &&
      is_bit_op(name)) {
    TyKind at = infer_type(c, argv[0]);
    if (at == TY_FLOAT || at == TY_STRING || at == TY_NIL || at == TY_SYMBOL || at == TY_BOOL ||
        ty_is_array(at) || ty_is_hash(at)) { *out = TY_BOOL; return 1; }
  }
  if ((ty_is_int_or_float(rt)) && argc == 1 && comp_ntype(c, argv[0]) == TY_COMPLEX) {
    if (is_basic_arith(name)) { *out = TY_COMPLEX; return 1; }
    if (is_eq_or_ne(name)) { *out = TY_BOOL; return 1; }
  }
  if (rt == TY_RATIONAL && argc == 1 && comp_ntype(c, argv[0]) == TY_COMPLEX &&
      is_basic_arith(name)) {
    /* record the row of a Complex operand; the answer stays by name, as this
       gate reads the operand's type the node table holds and the row's guard
       the one inference makes of it now */
    (void)an_bop_find_arg(c, id, rt, name, argc, argv, nt_ref(nt, id, "block") >= 0);
    *out = TY_COMPLEX; return 1;
  }
  /* Complex: builtin-op rows (builtin_ops.c) */
  if (rt == TY_COMPLEX) {
    const BuiltinOp *op = an_bop_find_arg(c, id, rt, name, argc, argv, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }
  /* Proc#curry and curry application via []. A curried call stays TY_CURRY until
     it reaches the proc's arity, when it realizes to the proc's return type (the
     runtime accumulates int args, so completion typing covers int-returning
     procs; partial applications and other returns remain TY_CURRY). */
  if (rt == TY_PROC && sp_streq(name, "curry")) { *out = TY_CURRY; return 1; }
  if (rt == TY_CURRY && is_proc_invoke(name)) {
    int complete = 0; TyKind cret = TY_UNKNOWN;
    int traced = curry_apply_info(c, id, &complete, &cret);
    /* an untraceable base saturates (or not) at RUN time, so the call answers
       either the realized value or another curry: poly holds both (#4068) */
    if (!traced) { *out = TY_POLY; return 1; }
    if (complete) { *out = cret == TY_INT ? TY_INT : TY_POLY; return 1; }
    { *out = TY_CURRY; return 1; }
  }
  /* A curried proc reports as a lambda Proc (#2651). */
  if (rt == TY_CURRY && argc == 0 && sp_streq(name, "arity")) { *out = TY_INT; return 1; }
  if (rt == TY_CURRY && argc == 0 && sp_streq(name, "lambda?")) { *out = TY_BOOL; return 1; }
  if (rt == TY_CURRY && argc == 0 && sp_streq(name, "to_proc")) { *out = TY_PROC; return 1; }
  if (rt == TY_CURRY && argc == 0 && sp_streq(name, "parameters")) { *out = TY_POLY_ARRAY; return 1; }

  /* clamp(lo, hi) with a nil (open) bound returns the receiver or the applied
     bound unchanged, boxed to preserve its class (#2588). */
  if ((ty_is_int_or_float(rt)) && sp_streq(name, "clamp") && argc == 2 &&
      (comp_ntype(c, argv[0]) == TY_NIL || comp_ntype(c, argv[1]) == TY_NIL))
    { *out = TY_POLY; return 1; }
  if (rt == TY_INT && sp_streq(name, "clamp") && argc == 1 &&
      nt_kind(nt, argv[0]) == NK_RangeNode &&
      ((nt_ref(nt, argv[0], "left") >= 0 && infer_type(c, nt_ref(nt, argv[0], "left")) == TY_FLOAT) ||
       (nt_ref(nt, argv[0], "right") >= 0 && infer_type(c, nt_ref(nt, argv[0], "right")) == TY_FLOAT)))
    { *out = TY_POLY; return 1; }
  /* a non-float bound can be returned as-is: a float receiver's mixed
     2-arg clamp is boxed (0.5.clamp(1, 3) is the Integer 1) */
  if (rt == TY_FLOAT && sp_streq(name, "clamp") && argc == 2 &&
      !(infer_type(c, argv[0]) == TY_FLOAT && infer_type(c, argv[1]) == TY_FLOAT) &&
      (infer_type(c, argv[0]) == TY_INT || infer_type(c, argv[0]) == TY_FLOAT) &&
      (infer_type(c, argv[1]) == TY_INT || infer_type(c, argv[1]) == TY_FLOAT)) { *out = TY_POLY; return 1; }
  if (rt == TY_INT && sp_streq(name, "divmod") && argc == 1 &&
      comp_ntype(c, argv[0]) == TY_FLOAT) { *out = TY_POLY_ARRAY; return 1; }
  if (rt == TY_INT && sp_streq(name, "modulo") && argc == 1 &&
      comp_ntype(c, argv[0]) == TY_FLOAT) { *out = TY_FLOAT; return 1; }
  /* a Bignum divisor: the modulo of a negative receiver is past the word
     (-7.modulo(2**64)), so it is a Bignum as `%` answers, and divmod's pair
     holds one */
  if (rt == TY_INT && argc == 1 && comp_ntype(c, argv[0]) == TY_BIGINT) {
    if (sp_streq(name, "modulo")) { *out = TY_BIGINT; return 1; }
    if (sp_streq(name, "divmod")) { *out = TY_POLY_ARRAY; return 1; }
  }
  if (rt == TY_INT && sp_streq(name, "remainder") && argc == 1 &&
      comp_ntype(c, argv[0]) == TY_FLOAT) { *out = TY_FLOAT; return 1; }
  if (rt == TY_FLOAT && argc == 1 && comp_ntype(c, argv[0]) == TY_RATIONAL &&
      (is_modulo_alias(name))) { *out = TY_FLOAT; return 1; }
  if (rt == TY_FLOAT && sp_streq(name, "clamp") && argc == 1 &&
      comp_ntype(c, argv[0]) == TY_RANGE) { *out = TY_POLY; return 1; }
  /* clamp(Float range): the clamped-to bound keeps its Float class; the result
     is boxed (Float, or Int for an in-range Int receiver) -> poly. */
  if ((ty_is_int_or_float(rt)) && sp_streq(name, "clamp") && argc == 1 &&
      comp_ntype(c, argv[0]) == TY_FLOAT_RANGE) { *out = TY_POLY; return 1; }
  if (rt == TY_INT && sp_streq(name, "round") && nt_argv_kwh(nt, argv, argc) >= 0) { *out = TY_INT; return 1; }
  if (rt == TY_INT && sp_streq(name, "quo") && argc == 1 && comp_ntype(c, argv[0]) == TY_FLOAT) { *out = TY_FLOAT; return 1; }
  /* by anything but an Integer (a Rational, a Bignum, a value known only at
     run time) quo is the boxed one, which may answer a Float or a big
     Rational */
  if (rt == TY_INT && sp_streq(name, "quo") && argc == 1) {
    TyKind qt = comp_ntype(c, argv[0]);
    *out = (qt == TY_INT || qt == TY_UNKNOWN) ? TY_RATIONAL : TY_POLY;
    return 1;
  }
  if (rt == TY_INT && sp_streq(name, "quo")) { *out = TY_RATIONAL; return 1; }
  /* Float#quo is float division (Numeric#quo via /; no Rational) */
  if (rt == TY_FLOAT && sp_streq(name, "quo")) { *out = TY_FLOAT; return 1; }
  /* Float <op> Rational (either side) coerces to Float; comparisons bool */
  if (argc == 1 &&
      ((rt == TY_FLOAT && comp_ntype(c, argv[0]) == TY_RATIONAL) ||
       (rt == TY_RATIONAL && comp_ntype(c, argv[0]) == TY_FLOAT))) {
    if (is_arith_op(name) || sp_streq(name, "quo") || sp_streq(name, "fdiv"))
      { *out = TY_FLOAT; return 1; }
    if (is_cmp_op(name) || sp_streq(name, "==")) { *out = TY_BOOL; return 1; }
  }
  /* Integer <op> Rational coerces the Integer to Rational (result Rational for
     arithmetic, Bool/Int for comparisons). */
  if (rt == TY_INT && argc == 1 && comp_ntype(c, argv[0]) == TY_RATIONAL) {
    if (is_basic_arith(name)) { *out = TY_RATIONAL; return 1; }
    if (is_remainder_family(name)) { *out = TY_RATIONAL; return 1; }
    if (sp_streq(name, "divmod")) { *out = TY_POLY_ARRAY; return 1; }
    if (sp_streq(name, "<") || sp_streq(name, ">") || sp_streq(name, "<=") || sp_streq(name, ">=") ||
        sp_streq(name, "==") || sp_streq(name, "!=") || sp_streq(name, "===")) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "<=>")) { *out = TY_INT; return 1; }
  }
  /* (a Rational --int-overflow=promote holds boxed walks the same way) */
  if (rt == TY_POLY && recv >= 0 && an_rat_value(c, recv) && sp_streq(name, "step")) {
    if (nt_ref(nt, id, "block") >= 0) { *out = rt; return 1; }
    { *out = TY_POLY_ARRAY; return 1; }
  }
  if (rt == TY_RATIONAL) {
    /* step walks the sequence yielding Rational/Integer values: with a block it
       returns the receiver (self), without one it materializes a poly array of
       the boxed values (#2566). */
    if (sp_streq(name, "step")) {
      if (nt_ref(nt, id, "block") >= 0) { *out = rt; return 1; }
      { *out = TY_POLY_ARRAY; return 1; }
    }
    /* builtin-op rows: the operators and the digitless forms by the
       arguments' kinds (the rows' argument guards) */
    {
      const BuiltinOp *op = an_bop_find_arg(c, id, rt, name, argc, argv, nt_ref(nt, id, "block") >= 0);
      if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    }
    /* round/truncate: no digits (or a literal <= 0) is an Integer, a literal
       positive precision keeps the Rational, and a non-literal precision boxes
       to poly so the class is chosen from the runtime value. */
    if (is_round_family(name)) {
      /* a trailing `half:` keyword only picks the tie-break mode; peel it off
         the positional count for the class choice, as the Float rule does.
         Read as a positional argument it made `r.round(1, half: :even)` an
         Integer, and with no arm answering that shape the call fell through
         to a NoMethodError. */
      int rr_argc = argc;
      if (nt_argv_kwh(nt, argv, rr_argc) >= 0) rr_argc--;
      if (rr_argc == 1) {
        if (nt_kind(nt, argv[0]) == NK_IntegerNode)
          { *out = nt_int(nt, argv[0], "value", 0) > 0 ? TY_RATIONAL : TY_INT; return 1; }
        { *out = TY_POLY; return 1; }
      }
      { *out = TY_INT; return 1; }   /* no digits -> Integer */
    }
    TyKind a0r = argc == 1 ? comp_ntype(c, argv[0]) : TY_UNKNOWN;
    /* a coercing user object on the right: coerce answers a pair of THAT
       class, so the result is its own operator's return -- the rule the
       Integer and Float arms already follow. Typing it Rational handed the
       user object's result to sp_rational_to_s (#3489). */
    if (argc == 1 && is_arith_op(name) && ty_is_object(a0r) &&
        comp_method_in_chain(c, ty_object_class(a0r), "coerce", NULL) >= 0) {
      int op_mi_r = call_target(c, id, ty_object_class(a0r), name, 0, NULL);
      if (op_mi_r >= 0) { *out = (TyKind)c->scopes[op_mi_r].ret; return 1; }
    }
    /* a user object (or an Array of them) as the operand has no bit in a
       row's guard, so the rows after the guarded ones cannot hold it: the
       arithmetic types the Rational, the exponent the Float. A coercing
       one is answered above. */
    if (argc == 1 && (sp_streq(name, "+") || sp_streq(name, "-") || sp_streq(name, "*") ||
                      sp_streq(name, "/") || sp_streq(name, "quo") || is_remainder_family(name)))
      { *out = TY_RATIONAL; return 1; }
    if (argc == 1 && sp_streq(name, "**")) { *out = TY_FLOAT; return 1; }
  }
  return 0;
}

/* A sum adds both the tail and any next value that leaves its block.
   Reachability asks the same fact without erasing Rational or object kinds
   into the poly-array representation of a map result. */
TyKind infer_sum_block_ty(Compiler *c, int block) {
  const NodeTable *nt = c->nt;
  int body = nt_ref(nt, block, "body"), bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  TyKind et = bn > 0 ? infer_type(c, bb[bn - 1]) : TY_POLY;
  TyKind nx = block_next_value_ty(c, body);
  return nx == TY_UNKNOWN ? et : et == TY_UNKNOWN ? nx : ty_unify(et, nx);
}

/* The element a map-shaped call collects from its `block`: the tail value. */
TyKind infer_map_block_elem_ty(Compiler *c, int block) {
  const NodeTable *nt = c->nt;
  int body = nt_ref(nt, block, "body");
  int bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  TyKind bt = bn > 0 ? yield_aware_elem_ty(c, bb[bn - 1]) : TY_UNKNOWN;
  /* A value-carrying next widens the element type past the tail
     (e.g. `next "s"` string vs trailing `x` int -> poly array), so the
     collected value is boxed rather than assigned to a typed temp. */
  TyKind bnt = ie_block_break_next_ty(c, body);
  if (bnt != TY_UNKNOWN) bt = (bt == TY_UNKNOWN) ? bnt : ty_unify(bt, bnt);
  /* (an empty `[]` / `{}` given to `next` beside a value of another kind) */
  if (bt != TY_POLY && block_value_join_ty(c, body, bt) == TY_POLY) bt = TY_POLY;
  return bt;
}

/* The array a map-shaped call `id` answers: the tail value of its `block`
   is the element type. */
TyKind infer_map_block_ty(Compiler *c, int id, int block) {
  TyKind bt = infer_map_block_elem_ty(c, block);
  /* A table of rows: ty_array_of has no kind for "array of int/float
     array" -- those exist only once narrow_object_arrays has decided a
     slot carries one -- so that pass records its decision here and this
     reads it back, the way the empty row literal of an
     `Array.new(n) { [] }` table already does (#4484). Without it a
     mapped table was built as a poly array, boxing every row on the way
     in only to unbox it again on each read. */
  if (c->arr_want && id < c->node_cap && ty_is_ptr_array(c->arr_want[id]))
    return c->arr_want[id];
  return ty_array_of(bt);
}

/* The value a merge / merge! / update call's conflict block answers (its
   tail, joined with any valued `next`), or TY_UNKNOWN without such a block. */
TyKind hash_merge_block_value_ty(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int block = nt_ref(nt, id, "block");
  if (block < 0 || nt_kind(nt, block) != NK_BlockNode) return TY_UNKNOWN;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  TyKind bt = bn > 0 ? infer_type(c, bb[bn - 1]) : TY_NIL;
  TyKind bnt = ie_block_break_next_ty(c, body);
  if (bnt != TY_UNKNOWN) bt = bt == TY_UNKNOWN ? bnt : ty_unify(bt, bnt);
  return bt;
}

/* Hash receivers: the hash face of infer_call */
int infer_hash_call(Compiler *c, int id, TyKind rt, TyKind *out) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int args = nt_ref(nt, id, "arguments");
  int argc = 0;
  const int *argv = NULL;
  if (args >= 0) argv = nt_arr(nt, args, "arguments", &argc);
  (void)argv; (void)recv; (void)nt;
  if (!name) return 0;
  if (recv >= 0 && ty_is_hash(rt)) {
    /* builtin-op rows (builtin_ops.c); default=, replace, []= and store
       state their result by the arguments' kinds */
    {
      const BuiltinOp *op = an_bop_find(c, id, BOP_ANY_HASH, name, argc, nt_ref(nt, id, "block") >= 0);
      if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    }
    if (sp_streq(name, "key") && argc == 1 && rt == TY_SYM_POLY_HASH) { *out = TY_SYMBOL; return 1; }
    if (sp_streq(name, "key") && argc == 1) { *out = TY_POLY; return 1; }  /* the key (boxed) or nil (#2352) */
    /* the row states the two-argument form (BOPR_HASH_STORE); another count raises
       at run time and keeps the answer it had */
    if (is_store_alias(name))
      { *out = argc >= 3 ? ty_unify(infer_type(c, argv[1]), ty_hash_val(rt)) : ty_hash_val(rt); return 1; }
    if (sp_streq(name, "fetch")) {
      TyKind vt = ty_hash_val(rt);
      if (argc == 2) {
        TyKind dt = infer_type(c, argv[1]);
        /* A hash literal default `{}` infers TY_UNKNOWN but is still a hash value
           -- incompatible with a non-hash hash-val type like TY_INT. */
        if (dt == TY_UNKNOWN) {
          NodeKind atn_k = nt_kind(nt, argv[1]);
          if (nt_is_hash_kind(atn_k))
            dt = TY_POLY_POLY_HASH;
        }
        if (ty_unify(vt, dt) == TY_POLY) { *out = TY_POLY; return 1; }
      }
      int blk = nt_ref(nt, id, "block");
      /* a block handed in (`&b`): whatever it answers for a missing key,
         which nothing here can read -- the caller's literal once an inline
         splices it, a proc's value at run time */
      if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) { *out = TY_POLY; return 1; }
      if (blk >= 0) {
        int bbody = nt_ref(nt, blk, "body");
        int bn = 0; const int *bb = bbody >= 0 ? nt_arr(nt, bbody, "body", &bn) : NULL;
        TyKind bvt = bn > 0 ? infer_type(c, bb[bn - 1]) : vt;
        if (bvt != vt) { *out = TY_POLY; return 1; }
      }
      { *out = vt; return 1; }
    }
    if (sp_streq(name, "dig") && argc >= 1) {
      /* dig(*keys) walks a runtime key list: the depth, and so the value's
         type, is not known here */
      if (argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode) { *out = ty_hash_val(rt); return 1; }
      { *out = TY_POLY; return 1; }
    }
    int block = nt_ref(nt, id, "block");
    /* blockless Hash#sum: folds each [k, v] pair into the init, which is only
       well-defined for an empty hash (else `init + [k,v]` raises TypeError).
       The result is the init's type -- int by default. */
    if (nt_ref(nt, id, "block") < 0 && sp_streq(name, "sum") && argc == 1 &&
        (ty_is_array(infer_type(c, argv[0])) ||
         (nt_kind(nt, argv[0]) == NK_ArrayNode)))
      { *out = TY_POLY_ARRAY; return 1; }   /* an Array init concatenates the pairs (#3571) */
    /* Every other blockless seed keeps its own class: Enumerable#sum adds the
       first [k, v] pair to it with Ruby's `+`, so an Integer seed raises and
       a nil / false one raises from nil itself -- neither is an Integer, and
       an EMPTY hash answers the seed unchanged (`{}.sum(nil)` is nil). */
    if (nt_ref(nt, id, "block") < 0 && sp_streq(name, "sum") && argc == 1)
      { *out = fold_seed_typed(fold_seed_infer_ty(c, argv[0]), TY_INT) ? TY_INT : TY_POLY; return 1; }
    if (block >= 0 && (ty_iter_shape(name) == TY_ITER_MAP))
      { *out = infer_map_block_ty(c, id, block); return 1; }
    if (block >= 0 && sp_streq(name, "transform_keys")) {
      /* a PolyPoly receiver boxes any key: the variant is stable */
      if (rt == TY_POLY_POLY_HASH) { *out = rt; return 1; }
      int body = nt_ref(nt, block, "body");
      int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      int tail = bn > 0 ? bb[bn - 1] : -1;
      TyKind nkt = tail >= 0 ? infer_type(c, tail) : TY_UNKNOWN;
      int reopen = comp_builtin_kind_reopen_mi(c, id, rt, name);
      int builtin = reopen < 0 || cplan_builtin_call(c, id) || cplan_reopen_runs_builtin(c, id, reopen);
      if (builtin) {
        TyKind nx = block_next_value_ty(c, body);
        if (nx != TY_UNKNOWN) nkt = nkt == TY_UNKNOWN ? nx : ty_unify(nkt, nx);
        /* A type join can hide a key a typed table cannot hold, such as
           nil beside Integer. Check the actual block answers before
           selecting a typed table. */
        unsigned number_kinds;
        if (block_store_value_ty(c, body, tail, nkt, nkt, &number_kinds) != nkt ||
            (nkt == TY_INT && (nullable_int_value(c, tail) || block_next_value_nullable(c, block)))) {
          *out = TY_POLY_POLY_HASH;
          return 1;
        }
      }
      /* Symbol keys have no scalar-valued hash variant, so keys becoming
         symbols (e.g. transform_keys(&:to_sym)) yield a SymPolyHash regardless
         of the value type. */
      if (nkt == TY_SYMBOL) { *out = TY_SYM_POLY_HASH; return 1; }
      /* a block a parameter hands on (`&block`) has no body here: its keys are of no kind the receiver's gives */
      if (nt_kind(nt, block) == NK_BlockArgumentNode && nkt == TY_UNKNOWN) { *out = TY_POLY_POLY_HASH; return 1; }
      TyKind r = ty_hash_of(nkt, ty_hash_val(rt));
      if (r != TY_UNKNOWN) { *out = r; return 1; }
      /* A known new key may have no layout with the receiver's values.
         Use the general Hash to keep that key and its original value. */
      *out = builtin && nkt != TY_UNKNOWN ? TY_POLY_POLY_HASH : rt;
      return 1;
    }
    if (block >= 0 && sp_streq(name, "transform_values")) {
      if (rt == TY_POLY_POLY_HASH) { *out = rt; return 1; }
      int body = nt_ref(nt, block, "body");
      int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      TyKind nvt = block_value_join_ty(c, body, bn > 0 ? infer_type(c, bb[bn - 1]) : TY_UNKNOWN);
      TyKind kt = ty_hash_key(rt);
      TyKind r = ty_hash_of(kt, nvt);
      if (r != TY_UNKNOWN) { *out = r; return 1; }
      /* No concrete (key, block-result) hash variant exists (e.g. a Float or
         object value: there is no StrFloat hash). Falling back to the input
         type truncated the value (#3173); use a poly-valued hash of the same
         key kind so the block result is stored boxed, not coerced. */
      if (nvt != TY_UNKNOWN && nvt != ty_hash_val(rt)) {
        if (kt == TY_STRING) { *out = TY_STR_POLY_HASH; return 1; }
        if (kt == TY_SYMBOL) { *out = TY_SYM_POLY_HASH; return 1; }
        { *out = TY_POLY_POLY_HASH; return 1; }
      }
      { *out = rt; return 1; }
    }
    /* merge(*hashes) folds through the universal boxed merge (#3561) */
    if (sp_streq(name, "merge") && argc == 1 && nt_ref(nt, id, "block") < 0 &&
        nt_kind(nt, argv[0]) == NK_SplatNode)
      { *out = TY_POLY_POLY_HASH; return 1; }
    if (sp_streq(name, "merge") && argc == 1) {
      TyKind at = argc >= 1 ? infer_type(c, argv[0]) : TY_UNKNOWN;
      if (ty_is_object(at)) {
        int hmi = cplan_implied_target(c, id, argv[0], ty_object_class(at), "to_hash", CIT_TABLE, NULL);
        if (hmi >= 0 && ty_is_hash((TyKind)c->scopes[hmi].ret) && (TyKind)c->scopes[hmi].ret != rt)
          { *out = TY_POLY_POLY_HASH; return 1; }
      }
      /* a conflict block whose value the receiver's variant cannot hold
         builds the general boxed hash, as a boxed receiver's does */
      if (ty_hash_val(rt) != TY_POLY) {
        TyKind bvt = hash_merge_block_value_ty(c, id);
        if (bvt != TY_UNKNOWN && bvt != ty_hash_val(rt)) { *out = TY_POLY_POLY_HASH; return 1; }
      }
      if (at == rt) { *out = rt; return 1; }  /* same type: trivial */
      /* cross-variant str-keyed merge: promote to str_poly_hash */
      if (ty_hash_key(rt) == TY_STRING && ty_is_hash(at) && ty_hash_key(at) == TY_STRING)
        { *out = TY_STR_POLY_HASH; return 1; }
      /* cross-variant sym-keyed merge: both sym → sym_poly (only sym_poly exists) */
      if (ty_hash_key(rt) == TY_SYMBOL && ty_is_hash(at) && ty_hash_key(at) == TY_SYMBOL)
        { *out = TY_SYM_POLY_HASH; return 1; }
      /* any other cross-variant merge (mismatched key or value layout) folds
         into the universal PolyPoly hash -- passing one specialized layout to
         another layout's merge helper read garbage / segfaulted (#3261) */
      if (ty_is_hash(at) && at != rt) { *out = TY_POLY_POLY_HASH; return 1; }
      /* a BOXED argument holds whichever variant the value really is, which the
         receiver's layout cannot be assumed to match: the same fold (#3975) */
      if (at == TY_POLY) { *out = TY_POLY_POLY_HASH; return 1; }
      { *out = rt; return 1; }
    }
    if (sp_streq(name, "merge")) { *out = rt; return 1; }
    /* in-place merge mutates and returns the receiver (its variant is fixed);
       with no argument, unless the program defines a method of that name */
    if ((is_hash_merge_bang(name)) &&
        !an_zero_arg_builtin_shadowed(c, name, argc)) { *out = rt; return 1; }
    if (sp_streq(name, "invert") && argc == 0) {
      /* swap key/value types where we have a typed variant */
      if (rt == TY_STR_STR_HASH) { *out = TY_STR_STR_HASH; return 1; }
      { *out = TY_POLY_POLY_HASH; return 1; }
    }
  }
  return 0;
}
/* Can an array of type `rt` hold what `fill` writes into it: its value
   argument, or the block's value? Only the element type itself fits: an
   Integer in a Float array reads back as a Float, and a Float in an Integer
   array is truncated. */
/* Does this fill take its values from a block? A `&expr` that is not known
   to be a Proc may be nil, which passes none, and then the first argument is
   the value, as in CRuby; the emitter fills from it as the value form. */
static int fill_block(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, call, "block");
  if (blk < 0) return 0;
  if (nt_kind(nt, blk) != NK_BlockArgumentNode) return 1;
  int e = nt_ref(nt, blk, "expression");
  return e >= 0 && infer_type(c, e) == TY_PROC;
}

static int fill_value_fits(Compiler *c, int call, TyKind rt) {
  const NodeTable *nt = c->nt;
  TyKind fe = ty_array_elem(rt), fv;
  int blk = fill_block(c, call) ? nt_ref(nt, call, "block") : -1;
  if (blk >= 0) {
    if (nt_kind(nt, blk) != NK_BlockNode) return 1;
    int body = nt_ref(nt, blk, "body");
    int bn = 0; const int *bs = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    fv = bn > 0 ? infer_type(c, bs[bn - 1]) : TY_NIL;
    TyKind nx = block_next_value_ty(c, body);
    if (nx != TY_UNKNOWN) fv = fv == TY_UNKNOWN ? nx : ty_unify(fv, nx);
  }
  else {
    int an; const int *av = nt_call_args(nt, call, &an);
    if (an < 1) return 1;
    fv = infer_type(c, av[0]);
  }
    /* (one-String mode: the String Array holds the handle) */
  return fe == TY_POLY || fv == TY_UNKNOWN || fv == TY_POLY || fv == TY_VOID || fv == fe;
}


/* A Float consumer accepts either result of a seedless Float Array sum:
   Integer zero when empty, Float otherwise. Ask the builtin row so an
   overridden sum keeps its ordinary boxed-result promotion. */
TyKind infer_op_assign_type(Compiler *c, TyKind lhs, int write) {
  int value = nt_ref(c->nt, write, "value");
  TyKind rhs = infer_type(c, value);
  /* `x **= e` is the power of the local by e: a Rational or boxed value where
     the Integer power is one */
  if (lhs == TY_INT && rhs == TY_INT && is_pow_op(nt_str(c->nt, write, "binary_operator"))) {
    TyKind pt = infer_int_pow_type(c, write, -1, value);
    if (pt != TY_UNKNOWN) return pt;
  }
  if (lhs == TY_FLOAT && rhs == TY_POLY && nt_kind(c->nt, value) == NK_CallNode) {
    int recv = nt_ref(c->nt, value, "receiver");
    if (recv >= 0 && infer_type(c, recv) == TY_FLOAT_ARRAY) {
      int argc = 0;
      int args = nt_ref(c->nt, value, "arguments");
      if (args >= 0) nt_arr(c->nt, args, "arguments", &argc);
      const BuiltinOp *op = bop_find(BOP_ANY_ARRAY,
        nt_str(c->nt, value, "name"), argc, nt_ref(c->nt, value, "block") >= 0);
      if (op && op->result == BOPR_ARRAY_SUM &&
          !an_user_defines_or_reads(c, nt_str(c->nt, value, "name"))) return TY_FLOAT;
    }
  }
  return ty_promote_numeric(lhs, rhs);
}

/* The nodes reduce_empty_seed_kind finds answering the block's value: a
   few, so a short list rather than a mark per node of the table */
typedef struct { int ids[32]; int n; } ResTail;
static int res_tail_has(const ResTail *t, int id) {
  for (int i = 0; i < t->n; i++) if (t->ids[i] == id) return 1;
  return 0;
}
static int res_tail_add(ResTail *t, int id) {
  if (t->n >= (int)(sizeof t->ids / sizeof t->ids[0])) return 0;
  t->ids[t->n++] = id;
  return 1;
}
/* reduce_empty_seed_kind's walk: does n (the block's value, or a
   statement's last expression) answer the accumulator p0 -- p0 itself, a
   push into it, or a branch whose arms all do? The reads of p0 and the
   pushes found there are listed in `tail`. */
static int res_tail_is_acc(Compiler *c, int n, const char *p0, ResTail *tail, int cap) {
  const NodeTable *nt = c->nt;
  if (n < 0 || n >= cap) return 0;
  switch (nt_kind(nt, n)) {
  case NK_LocalVariableReadNode:
    if (!sp_streq(nt_str(nt, n, "name"), p0)) return 0;
    return res_tail_add(tail, n);
  case NK_CallNode: {
    int r = nt_ref(nt, n, "receiver");
    const char *nm = nt_str(nt, n, "name");
    if (!nm || !is_push_alias(nm) || r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode ||
        !sp_streq(nt_str(nt, r, "name"), p0)) return 0;
    return res_tail_add(tail, n);
  }
  case NK_StatementsNode: case NK_ParenthesesNode: {
    int sn = 0;
    int body = nt_kind(nt, n) == NK_ParenthesesNode ? nt_ref(nt, n, "body") : n;
    if (body < 0) return 0;
    if (nt_kind(nt, body) != NK_StatementsNode) return res_tail_is_acc(c, body, p0, tail, cap);
    const int *sv = nt_arr(nt, body, "body", &sn);
    return sn > 0 && res_tail_is_acc(c, sv[sn - 1], p0, tail, cap);
  }
  case NK_IfNode: {
    int st = nt_ref(nt, n, "statements"), el = nt_ref(nt, n, "subsequent");
    return st >= 0 && el >= 0 && res_tail_is_acc(c, st, p0, tail, cap) && res_tail_is_acc(c, el, p0, tail, cap);
  }
  case NK_UnlessNode: {
    int st = nt_ref(nt, n, "statements"), el = nt_ref(nt, n, "else_clause");
    return st >= 0 && el >= 0 && res_tail_is_acc(c, st, p0, tail, cap) && res_tail_is_acc(c, el, p0, tail, cap);
  }
  case NK_ElseNode: {
    int st = nt_ref(nt, n, "statements");
    return st >= 0 && res_tail_is_acc(c, st, p0, tail, cap);
  }
  default:
    return 0;
  }
}
/* Is the value of node n, the last statement of a statement list, thrown
   away: the list sits (through branches and parentheses) in a statement
   before the last of another list, a loop's body, or the block of an
   iterator that ignores its block's value? The top block's own value is
   the tail res_tail_is_acc reads, and anything else hands the value on. */
static int res_value_dropped(Compiler *c, int n, int top) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int cur = n, up = par[n]; up >= 0; cur = up, up = par[up]) {
    NodeKind uk = nt_kind(nt, up);
    if (uk == NK_StatementsNode) {
      int sn = 0; const int *sv = nt_arr(nt, up, "body", &sn);
      if (sn > 0 && sv[sn - 1] != cur) return 1;
      continue;
    }
    if (nt_is_cond_kind(uk)) {
      /* (the predicate's value is a test, read and dropped) */
      if (nt_ref(nt, up, "predicate") == cur) return 1;
      continue;
    }
    if (uk == NK_ElseNode || uk == NK_ParenthesesNode) continue;
    if (nt_is_while_or_until_kind(uk)) return 1;
    if (uk == NK_BlockNode) {
      if (up == top) return 0;
      int call = par[up];
      const char *cn = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
      static const char *const drops[] = { "each", "reverse_each", "each_with_index", "times", "upto",
                                           "downto", "step", "each_char", "each_byte", "each_line", NULL };
      if (!cn) return 0;
      for (int q = 0; drops[q]; q++) if (sp_streq(cn, drops[q])) return 1;
      return 0;
    }
    return 0;
  }
  return 0;
}
/* reduce_empty_seed_kind's walk over the block body: every use of p0 is a
   push into it whose value is thrown away or answered (tail), a read whose
   value the block answers (tail), or the receiver of a read that keeps no
   reference (size, first, sum, ...); nothing assigns p0 and nothing leaves
   the block early. The pushed values' kinds join into *elem (TY_VOID for
   none yet, TY_UNKNOWN once one is not typed). 0 for any other use. */
static int res_body_ok(Compiler *c, int n, int parent, int top, const char *p0, const ResTail *tail, int cap, TyKind *elem) {
  const NodeTable *nt = c->nt;
  if (n < 0 || n >= cap) return 1;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_jump(nt, n)) return 0;
  if ((nt_is_lvar_write_kind(k)) && sp_streq(nt_str(nt, n, "name"), p0))
    return 0;
  /* a nested block or lambda that names its own p0 hides the accumulator:
     left to the boxed fold */
  if ((nt_is_block_kind(k)) && n != parent) {
    for (int j = 0; j < 8; j++) {
      const char *bn = block_param_name(c, n, j);
      if (!bn) break;
      if (sp_streq(bn, p0)) return 0;
    }
  }
  if (k == NK_LocalVariableReadNode && sp_streq(nt_str(nt, n, "name"), p0)) {
    if (res_tail_has(tail, n)) return 1;
    if (parent < 0 || nt_kind(nt, parent) != NK_CallNode || nt_ref(nt, parent, "receiver") != n) return 0;
    const char *pn = nt_str(nt, parent, "name");
    int pac; const int *pav = nt_call_args(nt, parent, &pac);
    if (!pn || nt_ref(nt, parent, "block") >= 0) return 0;
    if (is_push_alias(pn)) return pac == 1 && nt_kind(nt, pav[0]) != NK_SplatNode;
    static const char *const reads[] = { "size", "length", "empty?", "any?", "include?", "first",
                                         "last", "sum", "count", "[]", NULL };
    for (int q = 0; reads[q]; q++) if (sp_streq(pn, reads[q])) return 1;
    return 0;
  }
  if (k == NK_CallNode && is_push_alias(nt_str(nt, n, "name"))) {
    int r = nt_ref(nt, n, "receiver");
    if (r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, r, "name"), p0)) {
      /* the push answers the accumulator: thrown away (a statement before
         the last) or the block's value */
      if (!res_tail_has(tail, n) &&
          (parent < 0 || nt_kind(nt, parent) != NK_StatementsNode || !res_value_dropped(c, n, top))) return 0;
      int a = nt_ref(nt, n, "arguments"), ac = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
      if (ac == 1) {
        TyKind t = infer_type(c, av[0]);
        if (*elem == TY_VOID) *elem = t;
        else if (*elem != t) *elem = *elem == TY_UNKNOWN || t == TY_UNKNOWN ? TY_UNKNOWN : TY_POLY;
      }
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (!res_body_ok(c, _ch, n, top, p0, tail, cap, elem)) return 0; }
  return 1;
}
/* reduce / inject over an empty `[]` seed with a block that only pushes into
   its accumulator, reads it, and answers it (`inject([]) { |acc, i| acc << i
   if i.odd?; acc }`): the Array kind those pushes give the accumulator --
   an Integer or a Float Array when every pushed value is one -- as an
   each_with_object([]) memo takes it. TY_UNKNOWN while a pushed value is
   not typed yet, and TY_POLY_ARRAY (the boxed fold, as before) for any other
   seed or block. */
TyKind reduce_empty_seed_kind(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  /* under promote the pushed Integers are boxed once the fixpoint is done
     (as an Integer Range#sum seed is, infer_range_call), so the accumulator
     stays the boxed Array, and the seed takes no part in the fixpoint */
  if (g_promote_mode) return TY_POLY_ARRAY;
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  int blk = nt_ref(nt, id, "block");
  if (argc != 1 || nt_kind(nt, argv[0]) != NK_ArrayNode || blk < 0 || nt_kind(nt, blk) != NK_BlockNode)
    return TY_POLY_ARRAY;
  int en = 0; nt_arr(nt, argv[0], "elements", &en);
  if (en) return TY_POLY_ARRAY;
  const char *p0 = block_param_name(c, blk, 0);
  if (!p0 || block_param_is_multi(c, blk, 0)) return TY_POLY_ARRAY;
  int body = nt_ref(nt, blk, "body");
  int cap = nt->count;
  ResTail tail = { {0}, 0 };
  TyKind elem = TY_VOID;
  int ok = body >= 0 && res_tail_is_acc(c, body, p0, &tail, cap) && res_body_ok(c, body, blk, blk, p0, &tail, cap, &elem);
  if (!ok || elem == TY_VOID) return TY_POLY_ARRAY;
  if (elem == TY_UNKNOWN) return TY_UNKNOWN;
  return elem == TY_INT ? TY_INT_ARRAY : elem == TY_FLOAT ? TY_FLOAT_ARRAY : TY_POLY_ARRAY;
}

/* A fold accumulator of kind t is a C scalar with no nil of its own */
int fold_seed_slot_has_no_nil(TyKind t) {
  return ty_is_numeric(t) || t == TY_SYMBOL || t == TY_BOOL;
}

/* Can the fold block `blk` answer nil: a tail typed nil (`{ nil }`, a
   method answering nil), an Integer or Float tail that can be nil (an arm
   without a value), or a `next` handing on nil? The accumulator then holds
   that nil (fold_seed_slot_has_no_nil says which slots cannot). */
int fold_block_may_answer_nil(Compiler *c, int blk) {
  const NodeTable *nt = c->nt;
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int body = nt_ref(nt, blk, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn > 0) {
    TyKind bt = infer_type(c, bb[bn - 1]);
    if (bt == TY_NIL || (ty_is_int_or_float(bt) && nullable_int_value(c, bb[bn - 1]))) return 1;
  }
  return block_next_value_nullable(c, blk);
}

/* Array receivers: the array face of infer_call */
/* What a reduce or an inject on Array kind rt answers (infer_array_call's
   arm), its own function so a narrowed Array of one class, whose element
   the fold binds as its sp_X *, takes the same rule (infer_call). */
int infer_array_reduce(Compiler *c, int id, TyKind rt, TyKind *out) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  int args = nt_ref(nt, id, "arguments");
  int argc = 0;
  const int *argv = NULL;
  if (args >= 0) argv = nt_arr(nt, args, "arguments", &argc);
  /* inject(&:&|:||:-) over a literal array of int arrays: set operation
     folding the inner arrays -> an int array. */
  if (rt == TY_POLY_ARRAY && comp_is_nested_int_array_literal(c, recv)) {
    int blk = nt_call_block_arg(nt, id);
    const char *sop = NULL;
    if (blk >= 0) {
      int ex = nt_ref(nt, blk, "expression");
      if (ex >= 0 && nt_kind(nt, ex) == NK_SymbolNode) sop = nt_str(nt, ex, "value");
    }
    if (sop && (is_bit_set_operator(sop))) { *out = TY_INT_ARRAY; return 1; }
  }
  /* When an init argument is provided, the return type matches the init type.
     inject(:op) is the no-init operator form -- the sole symbol arg is the
     operator, NOT an init value, so skip the "return argv[0] type" path. */
  if (argc > 0 && argv) {
    /* A runtime (non-literal) symbol operator -- `reduce(sym)` or
       `reduce(init, sym)` where sym is a `|sym|` block param -- folds
       through sp_poly_binop_sym, yielding a boxed poly regardless of the
       init type. (The block-fold form uses the block, not a sym operator.) */
    if (nt_ref(nt, id, "block") < 0 && !sym_static_value(c, argv[argc - 1])) {
      TyKind opt = infer_type(c, argv[argc - 1]);
      /* any other operand too: a String names the operator, and the rest
         raise TypeError (sp_poly_inject_op) */
      if (opt != TY_UNKNOWN) { *out = TY_POLY; return 1; }
    }
    /* `reduce(id, :>>)` composes callables: the fold runs through the
       generic symbol-operator helper, whose result is boxed, so typing it
       from the Proc seed left `.call` reading a boxed value as an
       sp_Proc * (#3884). */
    if (argc == 2 && nt_ref(nt, id, "block") < 0) {
      const char *sv2 = sym_static_value(c, argv[1]);
      if (sv2 && (is_shift_op(sv2)) &&
          infer_type(c, argv[0]) == TY_PROC) { *out = TY_POLY; return 1; }
    }
    NodeKind a0k = nt_kind(nt, argv[0]);
    /* a symbol literal, or a local statically holding one (s = :+) -- and
       only when there is no block: `inject(:s, &:+)` gives the operator in
       the block, which makes the lone Symbol the SEED, not the operator
       (Enumerable#inject's own rule). Read as an operator it typed the
       call from the elements while the emitter folded from the seed. */
    int is_sym_op = argc == 1 && nt_ref(nt, id, "block") < 0 &&
                    sym_static_value(c, argv[0]) != NULL;
    /* `reduce(nil) { |acc, t| acc.nil? ? t : acc + t }` -- the idiom for a
       fold with no natural identity. The seed says nothing about the
       accumulator except that it starts empty, so the fold is boxed: a
       TY_NIL accumulator has no C representation at all (#3356). So is a
       seed typed nil that is no written one (a method answering nil). */
    if (!is_sym_op && nt_ref(nt, id, "block") >= 0 &&
        (nt_kind(nt, argv[0]) == NK_NilNode || infer_type(c, argv[0]) == TY_NIL))
      { *out = TY_POLY; return 1; }
    if (!is_sym_op) {
      TyKind it = infer_type(c, argv[0]);
      /* An empty array-literal seed accumulates an array: poly, since the
         block decides the element mix (`reduce([]) { |a, x| a << x }`). */
      if (it == TY_UNKNOWN && a0k == NK_ArrayNode) {
        int sen = 0; nt_arr(nt, argv[0], "elements", &sen);
        /* ... unless the block only pushes Integers or Floats into it
           (reduce_empty_seed_kind); not typed yet, the call waits */
        if (sen == 0) {
          it = reduce_empty_seed_kind(c, id);
          if (it == TY_UNKNOWN) { *out = TY_UNKNOWN; return 1; }
        }
      }
      /* An empty `{}` seed accumulates a general boxed-key/value hash, like
         each_with_object({}); the block decides the key/value mix (#2958). */
      else if (it == TY_UNKNOWN && a0k == NK_HashNode) {
        int sen = 0; nt_arr(nt, argv[0], "elements", &sen);
        if (sen == 0) it = TY_POLY_POLY_HASH;
      }
      if (it != TY_UNKNOWN) {
        /* The accumulator is reassigned to the block body each iteration,
           so an int seed folded over floats accumulates float. An array
           seed never numeric-promotes (`a << x` pre-types as an int shift
           before the accumulator's type shadows the block param). */
        int rblk = nt_ref(nt, id, "block");
        int rbody = rblk >= 0 ? nt_ref(nt, rblk, "body") : -1;
        int rbn = 0; const int *rbb = rbody >= 0 ? nt_arr(nt, rbody, "body", &rbn) : NULL;
        if (rbn > 0 && !ty_is_array(it) && !ty_is_hash(it)) {
          TyKind bt = infer_type(c, rbb[rbn - 1]);
          if (ty_is_numeric(bt)) it = ty_promote_numeric(it, bt);
          /* A boxed block result (a poly element mixing into the fold, as
             on a user Enumerable's materialized element array) cannot be
             narrowed back to the seed's type without truncating: an int
             seed folded over floats came out an Integer (#2982). */
          else if (it != TY_POLY && ty_array_elem(rt) == TY_POLY &&
                   (bt == TY_POLY || ty_is_object(bt) || bt == TY_RATIONAL ||
                    bt == TY_COMPLEX || bt == TY_BIGINT)) it = TY_POLY;
          /* a block yielding a boxed value (a Rational/Complex, or poly
             because a fold OPERAND is poly -- a parameter called with
             Integer and Rational call sites), or an object (an element of
             an Array of one class), cannot fold back into a scalar numeric
             seed slot, even over an int/float array (#3220, #3308) */
          else if (it != TY_POLY && ty_is_numeric(it) &&
                   (bt == TY_RATIONAL || bt == TY_COMPLEX ||
                    bt == TY_POLY || bt == TY_BIGINT || ty_is_object(bt))) it = TY_POLY;
          /* a block that may answer nil (`{ nil }`, a method answering
             nil, an arm without a value) leaves nil in the accumulator,
             which the slot of a number, a Symbol or a boolean seed cannot
             hold: the fold is boxed */
          if (it != TY_POLY && fold_seed_slot_has_no_nil(it) && fold_block_may_answer_nil(c, rblk))
            it = TY_POLY;
        }
        /* An ARRAY seed is reassigned to the block's value too. A boxed
           result -- `a + r` over a poly element -- cannot go back into the
           seed's typed array slot, and the C compiler rejected the whole
           program; an empty `[]` seed escaped only because it already types
           poly (#3854). */
        if (rbn > 0 && ty_is_array(it) && it != TY_POLY_ARRAY) {
          TyKind abt = infer_type(c, rbb[rbn - 1]);
          if (abt == TY_POLY) it = TY_POLY;
          else if (ty_is_array(abt) && abt != it) it = TY_POLY_ARRAY;
        }
        /* reduce(init, :op) symbol-operator form has no block, so the block
           promotion above cannot fire: an int seed folded over floats with
           `:+` still came out Integer. Promote a numeric seed by the element
           type when the operator is arithmetic (#3181). */
        else if (rbn == 0 && ty_is_numeric(it)) {
          const char *sop = fold_seed_op_sym(c, id, argc, argv);
          TyKind et = ty_array_elem(rt);
          int arith = sop && is_arith_op(sop);
          /* `&`, `|` and `^` keep a Bignum element's width: an int seed
             folded over one does not fit an sp_int either */
          int boxes = arith || (sop && is_bit_op(sop));
          /* A seed of another class is not an accumulator this element type
             can hold at all: `[1, 2, 3].reduce(0.5, :+)` accumulates Float
             and a Bignum seed does not fit an sp_int. Those fold boxed, and
             the promotion below then only ever widens Integer to Float. An
             ERASED element type says nothing about the seed's class, so it
             is left to the two rules below, which have their own answer. */
          if (sop && et != TY_POLY && !fold_seed_typed(it, et)) it = TY_POLY;
          else if (arith && ty_is_numeric(et))
            it = ty_promote_numeric(it, et);
          /* fold over a literal array of boxed Rationals/Complex with an
             arithmetic operator: the accumulator promotes to the boxed
             element and the result is a boxed poly (#3220). A plain poly
             array's element type is unknown, so gate on the literal. */
          else if (boxes && rt == TY_POLY_ARRAY && recv >= 0 &&
                   nt_kind(nt, recv) == NK_ArrayNode) {
            int ren = 0; const int *rev = nt_arr(nt, recv, "elements", &ren);
            int boxed_num = 0;
            for (int e = 0; rev && e < ren; e++) {
              TyKind eet = infer_type(c, rev[e]);
              /* (a boxed element is any number at all: a Rational read
                 out of a mixed Array folded into 0 as an Integer) */
              if (eet == TY_RATIONAL || eet == TY_COMPLEX || eet == TY_POLY || eet == TY_BIGINT) { boxed_num = 1; break; }
            }
            if (boxed_num) it = TY_POLY;
          }
          /* fold over a poly array whose element type is erased (e.g. from
             a zip.map): the elements may be Float/Rational/etc., so an int
             seed cannot unbox the boxed accumulator without reinterpreting
             the bits. Keep the result boxed (#3238). */
          else if (boxes && et == TY_POLY) it = TY_POLY;
        }
        /* The same rule for a seed that is not a number at all -- a String,
           nil, true/false, a Rational. `[1, 2].reduce("x", :*)` accumulates
           a String ("xx"), and `[1, 2].reduce(nil, :+)` raises from nil's
           own missing `+`; both were read out of an sp_int slot, so nil
           came back as the sum and a String stopped the C build. */
        else if (rbn == 0 && fold_seed_op_sym(c, id, argc, argv) &&
                 ty_array_elem(rt) != TY_POLY &&
                 !fold_seed_typed(it, ty_array_elem(rt)))
          it = TY_POLY;
        /* Over boxed elements the `reduce(seed, :sym)` form folds through
           sp_poly_binop_sym whatever the seed (the fold emitter's
           poly_sym_fold), so its accumulator is boxed: typed as the seed, a
           Hash seed's fold was boxed again as a Hash pointer where a
           dispatch arm (a class of the program defines its own reduce, so
           the call is not rewritten to a block) answered it. */
        if (rbn == 0 && it != TY_POLY && argc == 2 && nt_ref(nt, id, "block") < 0 &&
            ty_array_elem(rt) == TY_POLY && sym_static_value(c, argv[1]))
          it = TY_POLY;
        /* A seed of any other kind (a hash, an array, an object, a String,
           a Symbol, ...) whose block body reassigns the accumulator to a
           boxed poly value (e.g. a method that returns poly because it is
           also used in a poly context elsewhere) widens
           the fold to poly: the concrete seed slot cannot hold the boxed
           block result each iteration (#3240). A body that simply returns
           the accumulator param (`h[x]=...; h`) is the seed's own type --
           it only infers poly because the block param is poly -- so it must
           not trip the widening. */
        if (rbn > 0 && it != TY_POLY) {
          int rblk2 = nt_ref(nt, id, "block");
          const char *accp = rblk2 >= 0 ? block_param_name(c, rblk2, 0) : NULL;
          if (!reduce_tail_from_acc(c, rbb[rbn - 1], accp, it) &&
              infer_type(c, rbb[rbn - 1]) == TY_POLY)
            it = TY_POLY;
        }
        { *out = it; return 1; }
      }
    }
  }
  /* empty array literal `[]` with sym op: codegen treats as int_array → returns int */
  if (recv >= 0 && nt_kind(nt, recv) == NK_ArrayNode) {
    int en = 0; nt_arr(nt, recv, "elements", &en);
    if (en == 0) { *out = TY_INT; return 1; }
  }
  /* Block body last expression determines the return type when available. */
  int blk = nt_ref(nt, id, "block");
  if (blk >= 0) {
    int body = nt_ref(nt, blk, "body");
    int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    if (bn > 0) {
      TyKind bt = infer_type(c, bb[bn - 1]);
      /* With no init the accumulator starts as the first element, so a
         block value shaped differently than that element rides boxed: a
         fold of Hashes through #merge cannot store a hash pointer in the
         boxed slot the first element occupies, nor a String the slot of an
         Array of one class's element. */
      if (!ty_is_untyped(bt) &&
          (ty_array_elem(rt) == TY_POLY || (ty_is_obj_array(rt) && bt != ty_array_elem(rt))))
        { *out = TY_POLY; return 1; }
      if (bt != TY_UNKNOWN) { *out = bt; return 1; }
      /* Settled and still unknown: the body is an unresolved call, whose
         value is the boxed NoMethodError raise (`inject(:nope)` desugars
         to one). The element-typed accumulator cannot take that, and the
         program did not build (#3831). While inference is still
         optimistic this only means "not yet typed". */
      if (!g_infer_optimistic) { *out = TY_POLY; return 1; }
    }
  }
  { *out = ty_array_elem(rt); return 1; }
}

int infer_array_call(Compiler *c, int id, TyKind rt, TyKind *out) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int args = nt_ref(nt, id, "arguments");
  int argc = 0;
  const int *argv = NULL;
  if (args >= 0) argv = nt_arr(nt, args, "arguments", &argc);
  (void)argv; (void)recv; (void)nt;
  if (!name) return 0;
  /* infer_call computes this once for every arm below it; the arms moved here
     read it. infer_type is memoized, so recomputing it is the same answer. */
  TyKind a0 = argc >= 1 ? infer_type(c, argv[0]) : TY_UNKNOWN;
  (void)a0;
  if (recv >= 0 && ty_is_array(rt)) {
    int block = nt_ref(nt, id, "block");
    /* Array#bsearch without a block is enum_for(:bsearch), whose size is
       unknown until the caller supplies a predicate. */
    if (sp_streq(name, "bsearch") && block < 0 && argc == 0) {
      *out = TY_ENUMERATOR;
      return 1;
    }
    /* dig(*keys) walks a runtime key list: the depth, and so the value's
       type, is not known here. A sole splat has the kind of its elements, so
       the dig row's one-key result cannot tell it from a key: answered ahead
       of the lookup. */
    if (sp_streq(name, "dig") && argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode)
      { *out = TY_POLY; return 1; }
    /* builtin-op rows (builtin_ops.c): + & | - and the named set operations
       state their result by the operands' kinds, and so do the rows that
       guard an argument's kind (an index, a count, slice!'s Range) */
    {
      const BuiltinOp *op = array_call_row(c, id, name, argc, argv, block >= 0);
      if (op && (*out = an_bop_result(c, op, rt, id, argc, argv)) != TY_UNKNOWN) return 1;
    }
    /* + - & | with an operand that is no Array and converts to none (a
       builtin scalar or container with no to_ary): CRuby's TypeError when it
       runs (emit_array_operand_type_error). The rows (looked up above, so the
       plan check sees the row the codegen takes) take an Array alone and
       left the call untyped, so a value it flowed into (`(a - 2).then { |z|
       }`) had no C type and the C did not build; the raise answers boxed. */
    if (argc == 1 && block < 0 &&
        (sp_streq(name, "+") || sp_streq(name, "-") || sp_streq(name, "&") || sp_streq(name, "|"))) {
      TyKind at = infer_type(c, argv[0]);
      if (at != TY_UNKNOWN && at != TY_POLY && at != TY_VOID && !ty_is_array(at) && !ty_is_obj_array(at) &&
          !ty_is_ptr_array(at) && !ty_is_object(at)) {
        *out = TY_POLY; return 1;
      }
    }
    if (block >= 0) {
      if (ty_iter_shape(name) == TY_ITER_MAP)
        { *out = infer_map_block_ty(c, id, block); return 1; }
      if (sp_streq(name, "to_h") && argc == 0) {
        /* array.to_h { |x| [k, v] } -> a boxed-value hash, keyed by the
           block's [k, v] tail-pair key type (string/symbol get their own
           hash kind; anything else falls back to a fully boxed hash). */
        int body = nt_ref(nt, block, "body");
        int bn = 0;
        const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
        int tail = bn > 0 ? bb[bn - 1] : -1;
        NodeKind tk = nt_kind(nt, tail);
        if (tk == NK_ArrayNode) {
          int en = 0; const int *el = nt_arr(nt, tail, "elements", &en);
          if (en == 2) {
            TyKind kt = infer_type(c, el[0]);
            if (kt == TY_SYMBOL) { *out = TY_SYM_POLY_HASH; return 1; }
            if (kt == TY_STRING) { *out = TY_STR_POLY_HASH; return 1; }
            /* the key's type hasn't settled yet (mid-fixpoint) -- stay
               unknown rather than locking in poly_poly_hash prematurely,
               which would then never narrow once kt resolves. An empty
               Array literal's element has no type to settle to: its key
               stays unknown, and the Hash is the boxed-key one. */
            int en0 = 0;
            if (recv >= 0 && nt_kind(nt, recv) == NK_ArrayNode) nt_arr(nt, recv, "elements", &en0);
            int empty_lit = recv >= 0 && nt_kind(nt, recv) == NK_ArrayNode && en0 == 0;
            if (kt == TY_UNKNOWN && !empty_lit) { *out = TY_UNKNOWN; return 1; }
          }
        }
        { *out = TY_POLY_POLY_HASH; return 1; }
      }
    }
    /* grep/grep_v without a block filter by `pattern === e`, preserving the
       receiver's array type. */
    if ((sp_streq(name, "grep") || sp_streq(name, "grep_v")) && argc == 1) {
      int gblk = nt_ref(nt, id, "block");
      if (gblk < 0) { *out = rt; return 1; }
      /* block form: an array of the block's results */
      int gbd = nt_ref(nt, gblk, "body");
      int gbn = 0; const int *gbb = gbd >= 0 ? nt_arr(nt, gbd, "body", &gbn) : NULL;
      TyKind gbt = gbn > 0 ? infer_type(c, gbb[gbn - 1]) : TY_UNKNOWN;
      { *out = gbt == TY_INT ? TY_INT_ARRAY : gbt == TY_FLOAT ? TY_FLOAT_ARRAY
           : gbt == TY_STRING ? TY_STR_ARRAY : TY_POLY_ARRAY; return 1; }
    }
    if (sp_streq(name, "[]")) {
      /* arr[start, len] and arr[i] / arr[range] by an Integer or Range index
         are the rows'; a literal RangeNode of another kind of range (a
         Float or String one) is a subarray too. */
      if (argc == 1 && nt_kind(nt, argv[0]) == NK_RangeNode)
        { *out = rt; return 1; }
      /* a boxed index that may be a Range: an element or a subarray, boxed */
      if (argc == 1 && a0 == TY_POLY && index_may_be_range(c, argv[0])) { *out = TY_POLY; return 1; }
      { *out = ty_array_elem(rt); return 1; }
    }
    if (sp_streq(name, "fetch") && (argc == 1 || argc == 2)) {
      TyKind et = ty_array_elem(rt);
      if (argc == 2) {
        TyKind dt = infer_type(c, argv[1]);
        { *out = (dt == TY_UNKNOWN || dt == et) ? et : TY_POLY; return 1; }
      }
      int fblk = nt_ref(nt, id, "block");
      if (fblk >= 0) {
        int fb = nt_ref(nt, fblk, "body");
        int fn = 0; const int *fbb = fb >= 0 ? nt_arr(nt, fb, "body", &fn) : NULL;
        TyKind bt = fn > 0 ? infer_type(c, fbb[fn - 1]) : TY_NIL;
        { *out = (bt == TY_UNKNOWN || bt == et) ? et : TY_POLY; return 1; }
      }
      { *out = et; return 1; }
    }
    /* index returns nil on a miss -> poly (int-or-nil) */
    if (is_index_query(name) &&
        (ty_is_prim_array(rt))) { *out = TY_POLY; return 1; }
    if (sp_streq(name, "index") || sp_streq(name, "find_index")) { *out = TY_INT; return 1; }
    if (sp_streq(name, "sum")) {
      int blk = nt_ref(nt, id, "block");
      /* Strings summed from anything but a String seed only ever raise, and an
         EMPTY receiver answers the seed itself -- so the call is that union,
         boxed. Typing it from the seed put an Integer 0 in a String slot, and
         the codegen arm below emitted a call to an sp_StrArray_sum that does
         not exist (#4327). */
      if (rt == TY_STR_ARRAY && blk < 0 &&
          !(argc == 1 && infer_type(c, argv[0]) == TY_STRING))
        { *out = TY_POLY; return 1; }
      /* A blockless seed keeps its OWN class through the whole fold: CRuby's
         accumulator is the seed object and every step is Ruby's `+` on it. Only
         a seed of the element's own class can live in the element's C slot --
         plus an Integer seed over Floats, and a Float seed over Integers, both
         of which CRuby answers as a Float too. Everything else folds boxed and
         the call IS that boxed value: a Rational total, a Bignum that no longer
         wraps, or the raise the generic `+` produces. Only the three
         concretely-typed kinds are decided here; a poly array keeps the
         sp_PolyArray_sum_* typings its own emitter arms expect. */
      if (argc == 1 && blk < 0 &&
          (ty_is_prim_array(rt))) {
        TyKind st = fold_seed_infer_ty(c, argv[0]);
        TyKind et = ty_array_elem(rt);
        /* the String-seed concatenation; the rule above took every other seed */
        /* The empty fold can keep a shared seed handle, so it stays boxed. */
        if (rt == TY_STR_ARRAY) { *out = TY_POLY; return 1; }
        if (et == TY_INT && st == TY_FLOAT) { *out = TY_FLOAT; return 1; }
        *out = fold_sum_type(st, et, g_promote_mode);
        return 1;
      }
      /* A boxed array summed from a Float seed is a Float unless an element
         is a Complex, which CRuby adds as it is and answers a Complex: the
         call is that union, boxed. Typed Float, the Complex total could not
         live in the slot. */
      if (argc == 1 && blk < 0 && rt == TY_POLY_ARRAY && infer_type(c, argv[0]) == TY_FLOAT)
        { *out = TY_POLY; return 1; }
      /* Concatenation also uses the boxed seeded fold: an empty receiver
         keeps the seed itself, including its Array kind or String handle. */
      if (argc == 1 && blk < 0 && rt == TY_POLY_ARRAY &&
          (a0 == TY_STRING || ty_is_array(fold_seed_infer_ty(c, argv[0]))))
        { *out = TY_POLY; return 1; }
      /* A boxed seed can have a different class from the block's values,
         and an empty receiver returns it without any conversion. */
      /* A String block seed can carry the same shared handle. */
      if (blk >= 0) {
        TyKind et = infer_sum_block_ty(c, blk);
        TyKind st = argc == 1 ? fold_seed_infer_ty(c, argv[0]) : TY_INT;
        /* A block whose value is nil accumulates BOXED: the sum is the init
           (0) for an empty receiver and a TypeError for a non-empty one --
           never nil. Typing it nil let the call constant-fold away, so
           `[].sum {}` printed "nil" instead of 0 (#4006). */
        /* A block value that has no `+` at all -- true, a Symbol -- can only
           raise: CRuby answers TypeError from `0 + true`. The sum still folds,
           boxed, so that the raise happens; typing the CALL as the block's kind
           put the sp_RbVal accumulator in a Boolean slot and the C compiler
           refused it (#4327). */
        *out = fold_sum_type(st, et, g_promote_mode);
        return 1;
      }
      /* a float initial value promotes the whole sum to Float (e.g.
         ints.sum(0.0) or ints.sum(0.0) { |x| x }), regardless of the block. */
      if (argc == 1 && infer_type(c, argv[0]) == TY_FLOAT) { *out = TY_FLOAT; return 1; }
      /* a String / Array initial value folds by concatenation */
      if (argc == 1 && infer_type(c, argv[0]) == TY_STRING) { *out = TY_STRING; return 1; }
      if (argc == 1 && blk < 0) {
        TyKind sit = infer_type(c, argv[0]);
        if (sit == TY_STRING) { *out = TY_STRING; return 1; }
        if (ty_is_array(sit) ||
            (sit == TY_UNKNOWN && nt_kind(nt, argv[0]) == NK_ArrayNode))
          { *out = TY_POLY_ARRAY; return 1; }
      }
      { *out = fold_sum_type(TY_INT, ty_array_elem(rt), g_promote_mode); return 1; }
    }
    if (is_reduce_alias(name)) return infer_array_reduce(c, id, rt, out);
    /* sample(n) takes n elements -> a subarray, an Integer n being the row's.
       sample(random: rng) is the single-element form, not a count -- a sole
       keyword-hash arg selects one element (falls to the element arm) (#2970).
       A positional Hash has the kind of a keyword one and is a TypeError, so
       the syntax decides, not the kind. */
    int sample_kw = sp_streq(name, "sample") && argc == 1 && argv &&
                    nt_kind(nt, argv[0]) == NK_KeywordHashNode;
    if (sp_streq(name, "sample") && argc == 1 && !sample_kw)
      { *out = rt; return 1; }  /* n-arg form -> subarray */
    if (sp_streq(name, "sample") && argc == 2)
      { *out = rt; return 1; }  /* sample(n, random: g) -> subarray */
    if (sp_streq(name, "sample")) { *out = ty_array_elem(rt); return 1; }
    if ((is_map_bang_alias(name)) && block >= 0) {
      /* map! answers its receiver, rewritten in place: the receiver's own
         array type, whatever the block answers. The block param may be
         widened to TY_POLY when shared with other blocks, but the array type
         is determined by the receiver, not the block body. A general Array
         was typed as an Array of the block's kind, so a typed one that
         widened for a foreign tail (widen_arrays_from_map_bang) handed its
         sp_PolyArray to the typed Array's readers, and the C did not
         build. */
      *out = rt; return 1;
    }
    if (sp_streq(name, "rindex")) { *out = TY_INT; return 1; }  /* int or nil */
    if ((is_array_push_family(name)) &&
        argc >= 1 && argv && rt != TY_POLY_ARRAY && ty_array_elem(rt) != TY_UNKNOWN) {
      /* Heterogeneous push/unshift on a typed-array literal: lift to poly. */
      TyKind elem_t = ty_array_elem(rt);
      NodeKind rk = nt_kind(nt, recv);
      if (rk == NK_ArrayNode) {
        for (int ai = 0; ai < argc; ai++) {
          TyKind at = infer_type(c, argv[ai]);
          if (at != TY_UNKNOWN && at != elem_t) { *out = TY_POLY_ARRAY; return 1; }
        }
      }
      { *out = rt; return 1; }
    }
    if (is_array_push_family(name) ||
        /* a fill value (or block value) the element type cannot hold makes
           the result a poly array (see below) */
        (sp_streq(name, "fill") && ((!fill_block(c, id) && argc >= 1 && argc <= 3) ||
                                    (fill_block(c, id) && argc <= 2)) &&
         fill_value_fits(c, id, rt))) { *out = rt; return 1; }
    if (sp_streq(name, "fill") && ((!fill_block(c, id) && argc >= 1 && argc <= 3) ||
                                   (fill_block(c, id) && argc <= 2)))
      { *out = TY_POLY_ARRAY; return 1; }   /* the incompatible-value fill fell through above */
    /* blockless: an Enumerator over the tuples, as CRuby answers. A poly-array
       receiver keeps the materialized Array -- chains reached through a
       container read it directly (#3614). */
    { TyKind cmb = rt == TY_POLY_ARRAY ? TY_POLY_ARRAY : TY_ENUMERATOR;
      if (sp_streq(name, "combination") && argc == 1 && block < 0) { *out = cmb; return 1; }
      if (sp_streq(name, "permutation") && (argc == 1 || argc == 0) && block < 0) { *out = cmb; return 1; }
      if (sp_streq(name, "repeated_permutation") && argc == 1 && block < 0) { *out = cmb; return 1; }
      if (sp_streq(name, "repeated_combination") && argc == 1 && block < 0) { *out = cmb; return 1; } }
    /* slice(range) is a subarray, slice(i) one element (mirrors #[]);
       slice!(range) removes a subarray, slice!(i) one element. A boxed
       index that may be a Range answers either, boxed. The rows state an
       Integer or a Range index (slice's for the blockless call, slice!'s
       Range row); this is the other kinds of index, and the block the
       builtin leaves unused. */
    if ((sp_streq(name, "slice") && argc == 1 && (nt_ref(nt, id, "block") < 0 || call_unused_block(c, id) >= 0)) ||
        (sp_streq(name, "slice!") && argc == 1)) {
      if (a0 == TY_POLY && index_may_be_range(c, argv[0])) { *out = TY_POLY; return 1; }
      { *out = infer_type(c, argv[0]) == TY_RANGE ? rt : ty_array_elem(rt); return 1; }
    }
    /* a[i] = v -> v's type (== element type); a[range] = v / a[s,l] = v is a
       splice and returns the RHS as written. The poly-array splice emitter
       yields the RHS BOXED (its `_t` temp is an sp_RbVal), so a poly receiver
       infers TY_POLY; a typed receiver's emitter yields the raw RHS value. */
    if (sp_streq(name, "[]=") && argc == 2) {
      if (infer_type(c, argv[0]) == TY_RANGE || infer_type(c, argv[0]) == TY_FLOAT_RANGE)
        { *out = rt == TY_POLY_ARRAY ? TY_POLY : infer_type(c, argv[1]); return 1; }
      { *out = ty_array_elem(rt); return 1; }
    }
    if (sp_streq(name, "[]=") && argc == 3)
      { *out = rt == TY_POLY_ARRAY ? TY_POLY : infer_type(c, argv[2]); return 1; }
    /* assoc / rassoc given a number of arguments but one (an ArgumentError)
       on a poly array: the row states the call with one */
    if ((sp_streq(name, "assoc") || sp_streq(name, "rassoc")) && argc != 1 && rt == TY_POLY_ARRAY)
      { *out = TY_POLY_ARRAY; return 1; }
    if (sp_streq(name, "to_h") && argc == 0 && block < 0) {
      /* Infer the hash type from the pairs of an array literal: every pair,
         not the first alone -- `[["a", "b"], ["c", 1]].to_h` (and Hash[...],
         which desugars to it) typed the values from "b" and stored the 1
         raw in a String slot (#8187). A key or value that differs between
         pairs is boxed. */
      if (recv >= 0 && nt_kind(nt, recv) == NK_ArrayNode) {
        int en = 0; const int *els = nt_arr(nt, recv, "elements", &en);
        TyKind kt = TY_UNKNOWN, vt = TY_UNKNOWN;
        int ok = en > 0;
        for (int e = 0; e < en && ok; e++) {
          int en2 = 0;
          const int *els2 = nt_kind(nt, els[e]) == NK_ArrayNode ? nt_arr(nt, els[e], "elements", &en2) : NULL;
          if (en2 != 2) { ok = 0; break; }
          TyKind k2 = infer_type(c, els2[0]), v2 = infer_type(c, els2[1]);
          if (e == 0) { kt = k2; vt = v2; continue; }
          if (k2 != kt) kt = TY_POLY;
          if (v2 != vt) vt = TY_POLY;
        }
        if (ok && kt == TY_POLY) { *out = TY_POLY_POLY_HASH; return 1; }
        if (ok) {
          if (kt == TY_SYMBOL) { *out = TY_SYM_POLY_HASH; return 1; }
          if (kt == TY_STRING) {
            TyKind h = ty_hash_of(TY_STRING, vt);
            { *out = h != TY_UNKNOWN ? h : TY_STR_POLY_HASH; return 1; }
          }
          TyKind h = ty_hash_of(kt, vt);
          if (h != TY_UNKNOWN) { *out = h; return 1; }
        }
      }
      /* Non-literal receiver: the pair element types are not statically known
         (e.g. `a.to_h` for a method param), so a fully boxed hash preserves
         whatever keys/values the pairs hold instead of mis-typing them. */
      { *out = TY_POLY_POLY_HASH; return 1; }
    }
  }
  return 0;
}

/* An Array method given an Array subclass instance as the Array it compares,
   combines or copies (comp_arysub_args_viewed): answered with the argument
   pinned to the instance's Array, as the emitter views it (#7449). The face
   pins one node, so it is the first such argument. */
static int infer_arysub_arg_call(Compiler *c, int id, TyKind rt, TyKind *out) {
  if (!comp_arysub_args_viewed(c, id, rt)) return 0;
  int an; const int *av = nt_call_args(c->nt, id, &an);
  for (int i = 0; i < an; i++) {
    TyKind at = infer_type(c, av[i]);
    if (comp_ty_ary_root(c, at) < 0) continue;
    TyKind k = comp_ary_kind(c, ty_object_class(at));
    /* a String subclass's, read as a copy */
    if (k == TY_UNKNOWN) { *out = TY_UNKNOWN; return 1; }
    an_face_push(av[i], k);
    *out = infer_call(c, id);
    an_face_pop();
    return 1;
  }
  return 0;
}

/* A call on an Array subclass instance that Array answers (#7449): the call
   re-inferred with its receiver pinned to the embedded Array's kind, as a
   boxed receiver's face is, and the emitter re-enters the Array emitters under
   the same pin. A method whose answer is its receiver answers the instance. */
int infer_arysub_call(Compiler *c, int id, TyKind *out) {
  if (!c->has_arysub) return 0;
  int recv = nt_ref(c->nt, id, "receiver");
  /* Kernel#Array hands an Array back as it is, an Array subclass instance
     included; a Hash or String subclass instance is not one */
  int an = comp_arysub_kernel_array(c, id);
  if (an >= 0 && comp_ty_arysub_array(c, infer_type(c, an))) { *out = infer_type(c, an); return 1; }
  /* already re-inferring this receiver as its builtin: face_of reads the
     newest pin and the codegen face, so ask every pin of the inference */
  if (recv < 0 || face_of(recv) != TY_UNKNOWN || an_face_pinned(recv)) return 0;
  TyKind rt = infer_type(c, recv), k = TY_UNKNOWN;
  if (!comp_arysub_call(c, id, rt, &k)) return infer_arysub_arg_call(c, id, rt, out);
  int hash = comp_arysub_emb(c, ty_object_class(rt));
  /* a Hash method answering a copy of its receiver answers one of its class */
  int self = comp_arysub_self_result(c, id, hash) ||
             (hash == 1 && (comp_arysub_answer(c, id, hash) & BOPF_COPY_CLASS)) ||
             (hash == 3 && comp_timesub_copy_name(c, nt_str(c->nt, id, "name")));
  TyKind r = TY_UNKNOWN;
  if (k != TY_UNKNOWN) {
    an_face_push(recv, k);
    r = infer_call(c, id);
    an_face_pop();
  }
  *out = self && (c->an.infer_ignore_brk || !call_breaks(c, id)) ? rt : r;
  return 1;
}

/* Object receivers: the user-object face of infer_call */
/* The type an attr reader `name` answers on class `cid`, when a reader (not an
   explicit `def` at an equal-or-more-derived class, #3909) wins the member
   arbitration: the ivar's type in the class that defines the reader, through
   any alias. */
int attr_reader_ty(Compiler *c, int cid, const char *name, TyKind *out) {
  MethodLookup ml = { .def_class = -1 };
  if (!call_attr_target(c, -1, cid, name, 0, &ml)) return 0;
  int rdcls = ml.def_class;
  const char *rname = comp_resolve_alias(c, cid, name);
  char ivn[256];
  snprintf(ivn, sizeof ivn, "@%s", rname);
  ClassInfo *rci = (rdcls >= 0 && rdcls < c->nclasses) ? &c->classes[rdcls] : &c->classes[cid];
  int iv = comp_ivar_index(rci, ivn);
  if (iv < 0) return 0;
  *out = ivar_value_ty(rci, iv);
  return 1;
}

int infer_object_call(Compiler *c, int id, TyKind rt, TyKind *out) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int args = nt_ref(nt, id, "arguments");
  int argc = 0;
  const int *argv = NULL;
  if (args >= 0) argv = nt_arr(nt, args, "arguments", &argc);
  (void)argv; (void)recv; (void)nt;
  if (!name) return 0;
  if (recv >= 0 && ty_is_object(rt)) {
    int cid = ty_object_class(rt);
    ClassInfo *cls = &c->classes[cid];
    /* The class HAS subclasses and cannot answer this name, while some subclass
       can: a slot typed as that class is only its STATIC type -- an inherited
       method storing `self` types it as the class that DEFINED the method --
       so the call dispatches at run time and its value is that union (#4023).
       The emitter routes the same shape through the poly dispatch. A builtin's own call (builtin_only) answers
       for every class below. */
    if (cplan_subclass_dispatch(c, id, cid, name)) {
      /* Runtime-name send arms on boxed self may include classes the descendant plan excludes. */
      if (g_plan_check && !nt_int(nt, id, "dyn_arm", 0)) {
        const CallPlan p = cplan_user_fresh(c, id);
        if (p.mi >= 0) an_user_call_record(c, id, p.mi, p.via, p.owner_ci);
      }
      *out = TY_POLY; return 1;
    }
    /* a class's own respond_to? -- or is_a?, instance_of?, == and the rest
       below -- is the call's answer, which the emitter dispatches to: typed
       by what it returns, which need not be true or false (an
       `instance_of?` answering :tag, one an --rbs seed declares untyped) */
    int own_rt = call_target(c, id, cid, name, 0, NULL) >= 0;
    if (!own_rt &&
        (is_kind_query(name) ||
         sp_streq(name, "respond_to?") || sp_streq(name, "==") || sp_streq(name, "!=") ||
         sp_streq(name, "nil?") || sp_streq(name, "equal?") || sp_streq(name, "frozen?"))) { *out = TY_BOOL; return 1; }
    /* Object#hash default (no user hash in the chain, or the builtin's own call a super is): value/pointer int.
       Structs keep their dedicated value-based hash arm. */
    if (is_hash_name(name) && argc == 0 && !cls->is_struct &&
        /* (a reader named hash answers its ivar, typed as the ivar is) */
        !call_answers(c, id, cid, name, 0, NULL)) { *out = TY_INT; return 1; }
    /* native class (C-backed): a declared instance method returns its spec
       type, also on a subclass of the class (#9269) */
    int ncid = comp_native_answer_class(c, cid, name);
    if (ncid >= 0) {
      ClassInfo *cls = &c->classes[ncid];
      int cid = ncid;
      /* IO::Buffer#get_value with a LITERAL type symbol lowers to a typed
         accessor (the codegen fold); the site's type follows the symbol:
         floats are Float, u64 stays boxed (a value above 2^63-1 is a
         Bignum), every other integer type is a machine int. The offset may
         be boxed (the fold unboxes it), which is what every int local is
         under --int-overflow=promote. The conditions mirror the fold's
         exactly (a literal the fold declines keeps the generic binding's
         boxed type).

         An offset not typed YET is no answer: it is a parameter no call
         site has bound so far, and answering the generic binding's boxed
         type for that round hands the poly to the callers, where a call
         cycle holds it after the offset settles to Integer (the re-narrow
         does not reset an ordinary return). While inference is optimistic,
         wait for it; the pessimistic stage still falls through to the
         generic binding. */
      if (cls->c_struct && sp_streq(cls->c_struct, "sp_IOBuffer") &&
          sp_streq(name, "get_value") && argc == 2 &&
          nt_kind(c->nt, argv[0]) == NK_SymbolNode) {
        TyKind ot = infer_type(c, argv[1]);
        int it = comp_iob_sym_type(nt_str(c->nt, argv[0], "value"));
        if (it >= 0 && ot == TY_UNKNOWN && g_infer_optimistic) { *out = TY_UNKNOWN; return 1; }
        if (it >= 0 && (ot == TY_INT || ot == TY_POLY)) {
          *out = comp_iob_ty_is_float(it) ? TY_FLOAT
               : comp_iob_ty_is_64(it) ? TY_POLY : TY_INT;
          return 1;
        }
      }
      TyKind natys[8];
      int nta = argc < 8 ? argc : 8;
      for (int a = 0; a < nta; a++) natys[a] = infer_type(c, argv[a]);
      int nm = comp_native_method_find_typed(c, cid, name, argc, 0, nta == argc ? natys : NULL);
      if (nm >= 0) {
        if (sp_streq(c->native_methods[nm].ret, "self")) { *out = rt; return 1; }  /* returns the receiver's class */
        { *out = native_spec_to_ty(c->native_methods[nm].ret); return 1; }
      }
    }
    /* Comparable#clamp returns self or the APPLIED BOUND: the receiver's
       class only when each bound is statically that class or nil (a nil
       bound clamps one-sided and is never returned); a mixed-class or
       Integer-endpoint (range form) bound can be returned as-is, so the
       result is boxed. */
    if (sp_streq(name, "clamp") && argc == 2 &&
        cplan_implied_target(c, id, nt_ref(nt, id, "receiver"), cid, "<=>", CIT_TABLE, NULL) >= 0 && class_is_comparable(c, cid)) {
      TyKind lo = infer_type(c, argv[0]), hi = infer_type(c, argv[1]);
      { *out = ((lo == rt || lo == TY_NIL) && (hi == rt || hi == TY_NIL)) ? rt : TY_POLY; return 1; }
    }
    if (sp_streq(name, "clamp") && argc == 1 && infer_type(c, argv[0]) == TY_RANGE &&
        cplan_implied_target(c, id, nt_ref(nt, id, "receiver"), cid, "<=>", CIT_TABLE, NULL) >= 0 && class_is_comparable(c, cid)) {
      /* a literal range with same-class endpoints unfolds to the object
         clamp, whose result is one of the three same-class values */
      int rn2 = nt_paren_single(nt, argv[0]);
      if (rn2 >= 0 && nt_kind(nt, rn2) == NK_RangeNode) {
        int rlo2 = nt_ref(nt, rn2, "left"), rhi2 = nt_ref(nt, rn2, "right");
        /* two-sided, beginless (`..hi`), and endless (`lo..`) object ranges all
           unfold to sp_obj_clamp, whose result is one of the same-class values;
           the missing side becomes a nil bound. Mirror the codegen guard. */
        int has_lo2 = rlo2 >= 0 && nt_kind(nt, rlo2) != NK_NilNode;
        int has_hi2 = rhi2 >= 0 && nt_kind(nt, rhi2) != NK_NilNode;
        int lo_obj2 = has_lo2 && infer_type(c, rlo2) == rt;
        int hi_obj2 = has_hi2 && infer_type(c, rhi2) == rt;
        if ((lo_obj2 || hi_obj2) && (!has_lo2 || lo_obj2) && (!has_hi2 || hi_obj2)) { *out = rt; return 1; }
      }
      { *out = TY_POLY; return 1; }
    }
    /* Comparable#between?(lo, hi) on an object with `<=>` is a boolean
       (class_is_comparable: without the module there is none). */
    if (sp_streq(name, "between?") && argc == 2 &&
        cplan_implied_target(c, id, nt_ref(nt, id, "receiver"), cid, "<=>", CIT_TABLE, NULL) >= 0 && class_is_comparable(c, cid)) { *out = TY_BOOL; return 1; }
    /* default Object#<=> (no user method): 0 or nil, so poly (#2686). */
    if (sp_streq(name, "<=>") && argc == 1 &&
        call_target(c, id, cid, "<=>", 0, NULL) < 0) { *out = TY_POLY; return 1; }
    /* instance_variable_get(:@x) yields @x's declared type; instance_variable_set
       yields the field type too (C `lvalue = v` evaluates to the lvalue). The
       codegen lowers both to a direct iv_ field access on the known layout. */
    if ((sp_streq(name, "instance_variable_get") || sp_streq(name, "instance_variable_set") ||
         sp_streq(name, "remove_instance_variable")) && argc >= 1 &&
        !comp_call_reaches_own(c, id, cid, name)) {
      NodeKind a0k = nt_kind(nt, argv[0]);
      if (nt_is_str_or_sym_kind(a0k)) {
        const char *sym = a0k == NK_SymbolNode
                            ? nt_str(nt, argv[0], "value") : nt_str(nt, argv[0], "content");
        /* A name in the layout yields its declared type; an undefined-but-valid
           `@`-name reads as nil and a bad name (no `@`) raises NameError -- both poly. */
        /* Data/Struct members are not @-ivars in CRuby: read as nil (#2849).
           The members alone: a Struct's own ivar past them (`@z`, set by
           instance_variable_set) is a field like any class's, which the
           codegen reads unboxed */
        int iv = (sym && sym[0] == '@') ? comp_inst_ivar_index(cls, sym) : -1;
        if (iv >= 0 && cls->is_struct && iv < cls->nmembers) iv = -1;
        if (iv >= 0) { *out = ivar_value_ty(cls, iv); return 1; }
        { *out = TY_POLY; return 1; }
      }
      /* a computed name selects any of the class's fields when it runs: the
         read is boxed (#8219) */
      if (sp_streq(name, "instance_variable_get") && argc == 1) { *out = TY_POLY; return 1; }
      if (sp_streq(name, "instance_variable_set") && argc == 2) { *out = TY_POLY; return 1; }
    }
    /* attr reader (resolve alias so `alias v access_token` returns @access_token type) */
    if (attr_reader_ty(c, cid, name, out)) {
      /* a def in a subclass overrides the reader for that subclass, as on
         self (infer_call): the call answers what either may */
      int base_mi = call_target(c, id, cid, name, 0, NULL);
      /* (the descendants in class order, less those no reached code names,
         as is_descendant answers: #10546) */
      int nd = 0;
      const int *ds = comp_descendants(c, cid, &nd);
      for (int di = 0; di < nd; di++) {
        int k = ds[di];
        if (c->classes[k].unreferenced) continue;
        int kmi = call_target(c, id, k, name, 0, NULL);
        if (kmi < 0 || kmi == base_mi) continue;
        if (g_plan_check) an_user_call_record(c, id, kmi, UC_POLY, k);
        TyKind kr = (TyKind)c->scopes[kmi].ret;
        if (kr != TY_UNKNOWN && kr != *out) *out = ty_unify(*out, kr);
      }
      return 1;
    }
    /* attr writer: obj.x= returns the assigned value */
    char base[256];
    if (setter_base_name(name, base, sizeof base)) {
      int wdefc = -1;
      /* only while the attribute's writer is the one the call reaches: an
         explicit `def x=` at an equal-or-more-derived class wins, as the
         emitter decides (call_target), and its value is the
         argument as written (the rule below). Typed from the attribute's
         boxed slot instead, the expression read as poly while the emitter
         handed back the raw argument (`def x=(v) = super` under
         --int-overflow=promote). */
      MethodLookup wml = { .def_class = -1 };
      if (argc >= 1 && call_attr_target(c, -1, cid, base, CT_WRITER, &wml)) {
        wdefc = wml.def_class;
        TyKind rhsk = infer_type(c, argv[0]);
        /* (a handle local's value is its String face, as an ivar write's is) */
        /* (String handle slot stays TY_STRING) */
        /* codegen boxes a scalar rhs into a poly ivar slot, so the assignment
           expression's C value is that boxed poly -- report poly to match. */
        char wivn[258]; snprintf(wivn, sizeof wivn, "@%s", base);
        int wcid = wdefc < 0 ? cid : wdefc;
        int wivx = comp_ivar_index(&c->classes[wcid], wivn);
        TyKind wivt = wivx >= 0 ? c->classes[wcid].ivar_types[wivx] : TY_UNKNOWN;
        if (wivt == TY_POLY && rhsk != TY_POLY) { *out = TY_POLY; return 1; }
        /* an empty `[]` / `{}` / `Array.new` has no type of its own: the
           store builds it as the slot's container, and the expression's
           value is that container, as `@x = []` answers its slot */
        if (rhsk == TY_UNKNOWN && wivx >= 0 && an_empty_container_kind(c, argv[0])) {
          *out = ivar_value_ty(&c->classes[wcid], wivx);
          return 1;
        }
        { *out = rhsk; return 1; }
      }
      /* A hand-written `def x=(v)` is an assignment expression as well: its
         value is the argument as written, whatever the body returns (codegen
         passes the argument through a temp that is the expression's value).
         An argument not yet typed leaves the call to the method rule below,
         which the next round revisits. */
      int smi = argc == 1 && call_is_setter_assign(c->nt, id)
                ? call_target(c, id, cid, name, 0, NULL) : -1;
      if (smi >= 0) {
        TyKind rhsk = infer_type(c, argv[0]);
        /* (String handle slot stays TY_STRING) */
        if (rhsk != TY_UNKNOWN) {
          an_user_call_record(c, id, smi, UC_INST, cid);
          *out = rhsk; return 1;
        }
      }
    }
    int mi = call_target(c, id, cid, name, 0, NULL);
    if (mi >= 0) {
      TyKind r = an_user_call(c, id, mi, UC_INST, cid);
      /* codegen's dispatch switches over every implementation in the
         subtree, so the result covers them all (a yielding one answers this
         call's block, not its last splice's) */
      *out = dispatch_ret_over(c, cid, name, 0, mi, r, id);
      return 1;
    }
    if (is_text_conversion(name)) { *out = TY_STRING; return 1; }
  }
  return 0;
}

/* The blockless map and selecting calls a boxed Array answers an Enumerator
   for, beside each and its kin. A chained `.each { }` hands them the block
   (desugared back to the block form, #4331); typed, they stayed unresolved,
   and `h[:k].map.each { }` reported "undefined method 'each' for unknown". */
int poly_blockless_enum_name(const char *name) {
  return is_map_alias(name) || sp_streq(name, "select") ||
         sp_streq(name, "filter") || sp_streq(name, "find_all") || sp_streq(name, "reject");
}

/* Boxed (poly) receivers: the run of poly-face arms of infer_call */
static int block_yields_int_too(const NodeTable *nt, int blk) {
  int n = 0;
  const int *calls = nt_nodes_of_kind(nt, NK_CallNode, &n);
  for (int i = 0; i < n; i++)
    if (nt_ref(nt, calls[i], "block") == blk && is_byte_codepoint_each(nt_str(nt, calls[i], "name"))) return 1;
  return 0;
}

/* A return-type query can revisit the call after its block slot is declared. */
static void infer_boxed_string_param(Compiler *c, int block) {
  if (an_read_only_inference()) return;
  const char *param = block_param_name(c, block, 0);
  Scope *scope = param ? comp_scope_of(c, block) : NULL;
  LocalVar *slot = scope ? scope_local(scope, param) : NULL;
  if (!slot || ty_is_string(slot->type)) return;
  TyKind type = slot->type == TY_INT ||
    (slot->type == TY_POLY && block_yields_int_too(c->nt, block)) ? TY_POLY : TY_STRING;
  lv_set_type(slot, type);
}

int poly_lines_args(Compiler *c, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  int kw = nt_argv_kwh(nt, argv, argc) >= 0;
  if (argc == 1) return kw || lines_sep_ty(c, argv[0]);
  if (argc == 2) return kw && lines_sep_ty(c, argv[0]);
  return 0;
}

/* A lone positional splat and a literal keyword hash can be captured
   without general argument packing. Explicit positionals keep their count. */
int string_line_args(Compiler *c, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  int kw = nt_argv_kwh(nt, argv, argc);
  int positional = argc - (kw >= 0);
  return (positional <= 1 || !nt_argv_has_splat(nt, argv, positional)) &&
         !nt_argv_has(nt, argv, argc, NT_ARG_FORWARDING | NT_ARG_BLOCK) &&
         (kw < 0 || !nt_hash_has_splat(nt, kw));
}

int lines_sep_ty(Compiler *c, int a) {
  TyKind t = infer_type(c, a);
  return t == TY_STRING || t == TY_POLY || t == TY_NIL;
}

/* See compiler.h. A bare reader on a boxed value an OpenStruct can reach
   (cls_fact_may_ostruct) reads the member when the value is one, as CRuby
   does for every name the OpenStruct does not answer with a method of its
   own, Object's or Kernel's (ostruct_keeps_method): a predicate, a
   builtin's name (count, uniq, path) or one a class of the program defines
   (#3264), whose methods answer the other values the receiver can hold.
   The member is the name as written (cplan_call_name). Bang names and
   writers are left to their arms, and so is a call in the copy of a
   builtins/ Enumerable definition (enum_in_copy), whose `each` walks the
   receiver the program's call was sent to the copy for. */
int ostruct_member_read(Compiler *c, int id, TyKind rt) {
  const NodeTable *nt = c->nt;
  if (rt != TY_POLY || nt_kind(nt, id) != NK_CallNode || !sp_feature_required("ostruct")) return 0;
  if (nt_int(nt, id, "enum_in_copy", -1) >= 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  const char *name = cplan_call_name(nt, id);   /* the member is the name as written */
  int argc = 0;
  call_args(nt, id, &argc);
  if (recv < 0 || argc != 0 || nt_ref(nt, id, "block") >= 0 || !name || !name[0]) return 0;
  if (ostruct_keeps_method(name)) return 0;
  char last = name[strlen(name) - 1];
  if (last == '!' || last == '=') return 0;
  return cls_fact_may_ostruct(c, recv);
}

/* The rules for a call on a boxed receiver (rt), which infer_call_inner
   asks in their order: the first that knows the call puts its type in
   *out and answers 1; 0 leaves the call to the rules after them. */

int infer_poly_call(Compiler *c, int id, TyKind rt, TyKind *out) {
  { const char *nm0 = nt_str(c->nt, id, "name");
    if (nm0 && (sp_streq(nm0, "__to_h_subject") || sp_streq(nm0, "__to_h_key_subject"))) { *out = TY_POLY; return 1; } }
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int args = nt_ref(nt, id, "arguments");
  int argc = 0;
  const int *argv = NULL;
  if (args >= 0) argv = nt_arr(nt, args, "arguments", &argc);
  (void)argv; (void)recv; (void)nt;
  if (!name) return 0;
  /* The builtin display answers a String. When dispatch can reach an
     override, its native box carries whatever that method answers. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && is_text_conversion(name) &&
      !an_user_recv_defines_method(c, name) &&
      an_bop_find(c, id, BOP_BOXED_FALLBACK, name, argc, nt_ref(nt, id, "block") >= 0)) {
    *out = TY_STRING;
    return 1;
  }
  /* A direct send can select a user-defined hash method or reader whose
     value is not an Integer (or that is private). Keep that result boxed
     across the dispatch. Without a user override the emitter uses the
     integer key hash, including in promote mode (#4728). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && sp_streq(name, "hash")) {
    *out = cplan_boxed_own_arm(c, name, 0) ? TY_POLY : TY_INT;
    return 1;
  }
  if (recv >= 0 && rt == TY_POLY && argc == 0) {
    const BuiltinOp *op = bop_find(BOP_BOXED_FALLBACK, name, argc, nt_ref(nt, id, "block") >= 0);
    if (op && bop_returns_handle(op) && !an_user_defines_or_reads(c, name)) {
      an_bop_find(c, id, BOP_BOXED_FALLBACK, name, argc, nt_ref(nt, id, "block") >= 0);
      *out = bop_result(op, rt);
      return 1;
    }
  }
  /* blockless cycle(n) on a boxed receiver: the Enumerator sp_poly_cycle_n
     builds, and a countless cycle the endless one sp_poly_cycle builds,
     unless a class of the program's own has a method or a class
     method of the name, the test emit_poly_call makes. The builtin-only
     derivation, which shapes the dispatch's default arm, answers either way,
     but for a cycle on Object, whose universal fallback that arm keeps. */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "cycle") && nt_ref(nt, id, "block") < 0 &&
      ((argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode) ||
       argc == 0)) {
    int oci = comp_core_class(c, CORE_OBJECT);
    int own = oci >= 0 && call_target(c, id, oci, name, 0, NULL) >= 0;
    if (!own && !an_builtin_only_p()) {
      own = comp_poly_arm_reader_any(c, name, argc);
      for (int k = 0; k < c->nclasses && !own; k++)
        if (call_target(c, id, k, name, CT_CMETHOD, NULL) >= 0) own = 1;
    }
    if (!own) { *out = TY_ENUMERATOR; return 1; }
  }
  /* #name is a class name (a String) for a boxed Class and the method name (a
     Symbol) for a boxed Method, so where the program builds Method objects at
     all the static result is poly (#3692). (An OpenStruct's member is typed
     ahead of here, ostruct_member_read.) */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && sp_streq(name, "name") &&
      !an_user_defines_or_reads(c, name)) {
    if (an_program_builds_methods(c) || an_program_names_name_error(c)) { *out = TY_POLY; return 1; }
    { *out = an_class_concrete(c, id, name, TY_STRING); return 1; }
  }
  /* The rest of the Method surface on a BOXED receiver: #unbind answers another
     Method-carrying value, #receiver the bound object and #to_proc a Proc --
     each boxed. Without a type the boxed result was dropped and read as nil
     (#3692). Guarded on the program building Method objects at all, since
     these names also belong to exceptions and procs. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      (sp_streq(name, "unbind") || sp_streq(name, "receiver")) &&
      an_program_builds_methods(c) && !an_user_recv_defines_method(c, name))
    { *out = TY_POLY; return 1; }
  /* Numeric#fdiv / Complex#fdiv on a boxed receiver: Complex when the
     receiver may hold one, Float otherwise (#3767). */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && nt_ref(nt, id, "block") < 0 &&
      sp_streq(name, "fdiv") && !an_user_defines_or_reads(c, name))
    { *out = (an_program_makes_complex(c, nt) && cls_fact_may_hold_builtin(c, recv, CORE_COMPLEX)) ? TY_POLY : TY_FLOAT; return 1; }
  /* Complex#real / #imaginary on a poly value (a Complex read out of a
     container): the component is int- or float-classed at runtime, so the
     static result is poly. Without this the call typed nil and the boxed
     result was discarded (#2882). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 &&
      (sp_streq(name, "real") || sp_streq(name, "imaginary") || sp_streq(name, "imag")) &&
      !an_user_recv_defines_method(c, name))
    { *out = TY_POLY; return 1; }
  /* Numeric#i on a poly value: a boxed Complex where the dispatch answers it
     (sp_poly_i), unless a class of the program's own has a method, a
     reader or a class method of the name. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && sp_streq(name, "i")) {
    int own = 0;
    if (!an_builtin_only_p()) {
      own = comp_poly_arm_reader_any(c, name, argc);
      for (int k = 0; k < c->nclasses && !own; k++)
        if (call_target(c, id, k, name, CT_CMETHOD, NULL) >= 0) own = 1;
    }
    if (!own) { *out = TY_POLY; return 1; }
  }
  /* Numeric#arg / #angle / #phase (0, pi or a Complex's angle) and #rect /
     #rectangular and #polar (a pair) on a poly value, where the dispatch answers them
     (sp_poly_arg, sp_poly_rect): unless a class of the program's own has a
     method, a reader or a class method of the name, the test emit_poly_call
     makes. The builtin-only derivation, which shapes the dispatch's default
     arm, answers them either way, as that arm does. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 &&
      (sp_streq(name, "arg") || sp_streq(name, "angle") || sp_streq(name, "phase") ||
       sp_streq(name, "rect") || sp_streq(name, "rectangular") || sp_streq(name, "polar"))) {
    int own = 0;
    if (!an_builtin_only_p()) {
      own = comp_poly_arm_reader_any(c, name, argc);
      for (int k = 0; k < c->nclasses && !own; k++)
        if (call_target(c, id, k, name, CT_CMETHOD, NULL) >= 0) own = 1;
    }
    if (!own) {
      *out = (is_rectangular_alias(name) || sp_streq(name, "polar")) ? TY_POLY_ARRAY : TY_POLY;
      return 1;
    }
  }
  /* poly.delete_prefix / #delete_suffix answer a String, like the zero-arg
     transforms beside them (#3436). */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && nt_ref(nt, id, "block") < 0 &&
      (sp_streq(name, "delete_prefix") || sp_streq(name, "delete_suffix") ||
       sp_streq(name, "squeeze")) &&
      !an_user_defines_or_reads(c, name))
    { *out = TY_STRING; return 1; }
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && argc <= 8 && nt_ref(nt, id, "block") < 0 &&
      (sp_streq(name, "strip") || sp_streq(name, "lstrip") || sp_streq(name, "rstrip")) &&
      !an_user_defines_or_reads(c, name))
    { *out = TY_STRING; return 1; }
  /* poly.pack(fmt): the emitter's sp_poly_pack answers a String whatever array
     kind the box holds. Untyped, the call was nil and the packed string was
     dropped. A user object as the format is left untyped, as the emitter
     leaves it to the user dispatch (#4319). */
  /* A block handed on to it (`to_a.pack(f, &blk)`) goes unused, as in CRuby. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 &&
      (nt_ref(nt, id, "block") < 0 || nt_call_has_block_arg(nt, id)) &&
      sp_streq(name, "pack") && !an_user_defines_or_reads(c, name)) {
    TyKind fmt_t = infer_type(c, argv[0]);
    if (fmt_t == TY_STRING || fmt_t == TY_POLY || fmt_t == TY_UNKNOWN)
      { *out = TY_STRING; return 1; }
  }
  /* casecmp / casecmp? ignore a block, as CRuby does, and the emitter's
     sp_poly_casecmp arm takes the call with one as without: its answer is
     the same boxed value (typed bool under a block, it did not build) */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && nt_ref(nt, id, "block") >= 0 &&
      is_casecmp_family(name) && !an_user_defines_or_reads(c, name)) { *out = TY_POLY; return 1; }
  /* so does slice, the boxed slice emitter taking it as without one */
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && sp_streq(name, "slice") && call_unused_block(c, id) >= 0 &&
      !an_user_defines_or_reads(c, name)) { *out = TY_POLY; return 1; }
  /* The String-only surface on a boxed receiver: the names no other class
     answers, so the result type is the one the typed String path gives. Names
     Array or Enumerable share (index, count, sum) stay untyped here and go
     through their runtime kind dispatch instead. */
  if (recv >= 0 && rt == TY_POLY && nt_ref(nt, id, "block") < 0 &&
      !an_user_defines_or_reads(c, name)) {
    /* The Module reflection a class-tagged boxed value answers. Without a type
       here the call was UNKNOWN and everything chained onto it reported the
       method as undefined for "unknown" (#4018). */
    if (argc == 0 && (sp_streq(name, "ancestors") || sp_streq(name, "included_modules")))
      { *out = TY_POLY_ARRAY; return 1; }
    if (argc == 0 && sp_streq(name, "superclass")) { *out = TY_CLASS; return 1; }
    /* The class-side names the generated sp_cls_* answer: subclasses a class
       array; allocate an instance of a class only known at run time, and
       keyword_init? nil, true or false, boxed values. A class method of the
       name in the program keeps the type the dispatch joins from it. */
    if (argc == 0 && (sp_streq(name, "subclasses") || sp_streq(name, "allocate") ||
                      sp_streq(name, "keyword_init?"))) {
      int ncc = 0;
      comp_cmethod_candidates(c, name, &ncc);
      if (ncc == 0) { *out = sp_streq(name, "subclasses") ? TY_POLY_ARRAY : TY_POLY; return 1; }
    }
    if (argc == 0 && (sp_streq(name, "hex") || sp_streq(name, "oct"))) { *out = TY_INT; return 1; }
    if (argc == 0 && sp_streq(name, "squeeze")) { *out = TY_STRING; return 1; }
    /* casecmp / casecmp? are nil-or-answer, and which one is decided by the
       ARGUMENT: the emitter boxes the result when the argument is poly (a
       string compares, anything else is nil), so typing the call Integer/bool
       there handed the consumer an sp_RbVal to read unboxed and the C compiler
       reported it against generated code (#4004). Mirrors the typed-receiver
       rule in analyze_infer.c. */
    if (argc == 1 && (is_casecmp_family(name))) {
      /* a boxed Symbol compares too, so the answer is boxed (sp_poly_casecmp) */
      if (rt == TY_POLY && !an_user_defines_or_reads(c, name)) { *out = TY_POLY; return 1; }
      TyKind at0 = argv ? infer_type(c, argv[0]) : TY_UNKNOWN;
      if (at0 == TY_POLY) { *out = TY_POLY; return 1; }
      /* an operand that answers #to_str converts and compares, and answers
         nil when its #to_str does -- the boxed result the emitter's arm
         gives. Same shape test, same answer, as the typed-receiver rule. */
      if (ty_is_object(at0) && class_has_to_str_shape(c, id, argv[0], ty_object_class(at0))) {
        *out = TY_POLY;
        return 1;
      }
      if (at0 != TY_STRING && at0 != TY_UNKNOWN) { *out = TY_NIL; return 1; }
      *out = sp_streq(name, "casecmp") ? TY_INT : TY_BOOL;
      return 1;
    }
    if (argc <= 2 && argc >= 1 &&
        (sp_streq(name, "byteindex") || sp_streq(name, "byterindex"))) { *out = TY_INT; return 1; }
    if (argc == 1 && (is_partition_family(name)))
      { *out = TY_STR_ARRAY; return 1; }
    if (argc == 2 && sp_streq(name, "tr_s")) { *out = TY_STRING; return 1; }
    if (argc == 1 && sp_streq(name, "crypt")) { *out = TY_STRING; return 1; }
    /* try_convert on a class-tagged boxed value: the value or nil, as the
       constant receiver's rule in analyze_infer.c types it. */
    if (argc == 1 && sp_streq(name, "try_convert")) { *out = TY_POLY; return 1; }
    /* #slice on a boxed receiver is answered by one emitter for ANY key count:
       it branches at run time between Hash#slice(*keys) and the #[] re-entry,
       and both arms hand back an sp_RbVal. This rule said so only for one or
       two keys, so a three-key `attributes.slice("a", "b", "c")` fell through
       to a typing that named a concrete hash kind, and the comparison site then
       boxed a value that was already boxed:
       `sp_box_nullable_obj((void *)<sp_RbVal>)`, which clang refused (#4429).
       The arity guard matches the emitter's now. */
    if (argc >= 1 && sp_streq(name, "slice")) { *out = TY_POLY; return 1; }
  }
  /* The String value-form mutators on a boxed receiver answer the mutated
     string (NULL for the no-change bang contract), like the typed path. */
  if (recv >= 0 && rt == TY_POLY && !an_user_defines_or_reads(c, name)) {
    if (ty_str_bang_flags(name)) { *out = TY_STRING; return 1; }
  }
  /* The names Regexp alone owns, on a boxed receiver: the emitter unboxes the
     pattern and dispatches through the typed emitter, so the answer is the
     typed one. Untyped, the call boxed nil and `re.source` on a block
     parameter answered nil (#3961). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      (sp_streq(name, "source") || sp_streq(name, "options") || sp_streq(name, "casefold?") ||
       sp_streq(name, "names") || sp_streq(name, "named_captures")) &&
      !an_user_defines_or_reads(c, name) && poly_recv_cls_method_owns(c, id, name)) {
    /* (a class method of the name, and a Regexp the receiver may hold: either
       method's value, boxed) */
    if (cls_fact_may_hold_builtin(c, recv, CORE_REGEXP)) { *out = TY_POLY; return 1; }
  }
  else if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_defines_or_reads(c, name)) {
    if (sp_streq(name, "source")) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "options")) { *out = TY_INT; return 1; }
    if (sp_streq(name, "casefold?")) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "names")) { *out = TY_STR_ARRAY; return 1; }
    if (sp_streq(name, "named_captures")) { *out = TY_STR_POLY_HASH; return 1; }
  }
  /* the match forms with a boxed operand answer what the typed ones do, a
     match or match? from a position too */
  /* A String receiver's own method is a reopened String's, if any: a
     program class's method of the same name (`def =~`) answers only its own
     instances, and counting it left `str =~ pattern` untyped, its value
     thrown away for nil. A boxed receiver may be any class's. */
  int sri = (ty_is_string(rt)) ? comp_core_class(c, CORE_STRING) : -1;
  if (recv >= 0 && (argc == 1 || (argc == 2 && (sp_streq(name, "match") || sp_streq(name, "match?")))) &&
      nt_ref(nt, id, "block") < 0 &&
      (rt == TY_POLY ? !an_user_defines_or_reads(c, name)
                     : !(sri >= 0 && call_answers(c, -1, sri, name, 0, NULL))) &&
      (rt == TY_POLY || ((ty_is_string(rt)) &&
                         infer_type(c, argv[0]) == TY_POLY))) {
    if (sp_streq(name, "match?")) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "match")) {
      *out = (rt == TY_POLY && argc == 1 && cls_fact_may_hold_builtin(c, recv, CORE_MATCHDATA)) ? TY_POLY : TY_MATCHDATA;
      return 1;
    }
    if (sp_streq(name, "=~")) { *out = TY_POLY; return 1; }
  }
  /* The Integer surface on a boxed value that may hold a Bignum (#4665):
     an answer that can itself be a Bignum stays boxed (pred, pow, ceildiv,
     gcd, lcm; gcdlcm is a pair of them), one that fits an Integer is one
     (bit_length; digits is an array of them). The runtime helpers of the
     same names answer by the box's tag; #[] is the boxed index, which
     answers a bit for an Integer receiver. */
  if (recv >= 0 && rt == TY_POLY && nt_ref(nt, id, "block") < 0 &&
      !an_user_defines_or_reads(c, name)) {
    if (sp_streq(name, "digits") && argc <= 1) { *out = TY_INT_ARRAY; return 1; }
    if (sp_streq(name, "gcdlcm") && argc == 1) { *out = TY_POLY_ARRAY; return 1; }
    if (sp_streq(name, "bit_length") && argc == 0) { *out = TY_INT; return 1; }
    if (sp_streq(name, "pred") && argc == 0) { *out = TY_POLY; return 1; }
    if ((sp_streq(name, "ceildiv") || sp_streq(name, "gcd") || sp_streq(name, "lcm")) && argc == 1)
      { *out = TY_POLY; return 1; }
    if (sp_streq(name, "pow") && (argc == 1 || argc == 2)) { *out = TY_POLY; return 1; }
    if (is_bits_query(name) && argc == 1)
      { *out = TY_BOOL; return 1; }
  }
  /* The Enumerable names a boxed receiver shares with Array: the emitter
     materializes the elements and re-dispatches, so the answer is the
     poly-array one. */
  if (recv >= 0 && rt == TY_POLY && !an_user_defines_or_reads(c, name)) {
    int has_blk = nt_ref(nt, id, "block") >= 0;
    if (!has_blk && argc == 0 && sp_streq(name, "minmax")) { *out = TY_POLY_ARRAY; return 1; }
    if (!has_blk && sp_streq(name, "product")) { *out = TY_POLY_ARRAY; return 1; }
    /* the tuples laid out only where the call on them answers alike */
    if (!has_blk && is_combination_family(name))
      { *out = an_blockless_tuples_kept(c, id) ? TY_POLY_ARRAY : TY_ENUMERATOR; return 1; }
    /* the repeated pair's block form answers the receiver, which the
       re-dispatch hands back boxed */
    if (has_blk && argc == 1 &&
        (sp_streq(name, "repeated_combination") || sp_streq(name, "repeated_permutation")))
      { *out = TY_POLY; return 1; }
    /* ...as does product's and the others' of the family: the box itself,
       not the general copy of the elements the walk takes */
    if (has_blk && ((sp_streq(name, "product") && argc >= 1) || is_combination_family(name)))
      { *out = TY_POLY; return 1; }
    /* the runs only when a `.to_a` terminal materializes them; on its own the
       call answers an Enumerator, exactly as it does for a typed receiver.
       Answering the array either way declared the slot sp_PolyArray * and put
       the emitter's sp_Enumerator * in it. */
    if (has_blk && argc == 0 &&
        (sp_streq(name, "chunk_while") || sp_streq(name, "slice_when") ||
         sp_streq(name, "chunk") ||
         sp_streq(name, "slice_before") || sp_streq(name, "slice_after")))
      { *out = an_chunk_family_to_a(c, id) ? TY_POLY_ARRAY : TY_ENUMERATOR; return 1; }
  }
  /* poly.tr / the String-pattern sub / gsub: same shape with two arguments. */
  if (recv >= 0 && rt == TY_POLY && argc == 2 && nt_ref(nt, id, "block") < 0 &&
      (sp_streq(name, "tr") ||
       ((is_substitution(name)) &&
        infer_type(c, argv[0]) == TY_STRING && infer_type(c, argv[1]) == TY_STRING)) &&
      !an_user_defines_or_reads(c, name))
    { *out = TY_STRING; return 1; }
  /* poly.sub / poly.gsub with a block: like the typed String receiver's block
     form, this always answers a String (the rebuilt receiver), whatever the
     boxed value's runtime tag turns out to be. Without a rule here the call
     fell through unresolved, and codegen's own poly gsub/sub arm only covers
     the two-argument (blockless) shape above -- so this stayed unresolved on
     both sides of the same gap. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && nt_ref(nt, id, "block") >= 0 &&
      (is_substitution(name)) &&
      !an_user_defines_or_reads(c, name))
    { *out = TY_STRING; return 1; }
  /* poly.compact / poly.flatten: an Array read out of a container answers a
     generic Array either way (#3423). */
  if (recv >= 0 && rt == TY_POLY && nt_ref(nt, id, "block") < 0 &&
      sp_streq(name, "flatten") &&
      (argc == 0 || (argc == 1 && infer_type(c, argv[0]) == TY_INT)) &&
      !an_user_defines_or_reads(c, name))
    { *out = TY_POLY_ARRAY; return 1; }
  /* #compact answers the receiver's own kind -- Hash#compact is a Hash -- and
     only the runtime value says which, so it rides boxed (#3449). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      sp_streq(name, "compact") && !an_user_defines_or_reads(c, name))
    { *out = TY_POLY; return 1; }
  /* poly.find_index/index/rindex { } : the matching element's index, or nil
     when the block never answers truthy -- so poly, not a bare int. Every
     sibling block name had a poly rule; this family had none, and the call
     fell through untyped to the unresolved-call raise (#3409). */
  /* The two-argument form is String's alone (a start offset for index, a stop
     for rindex); it answered nothing and raised (#4149). A block beside an
     argument is not used: the value form, block or not. */
  if (recv >= 0 && rt == TY_POLY &&
      (argc == 0 ? nt_ref(nt, id, "block") >= 0
                 : (argc == 1 ||
                    (argc == 2 && !sp_streq(name, "find_index")))) &&
      is_index_query(name) &&
      !an_user_defines_or_reads(c, name))
    { *out = TY_POLY; return 1; }
  /* difference / union / intersection on a poly value: the boxed result of
     the - | & fold codegen emits for an Array receiver */
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && is_named_set_operator(name) &&
      !an_user_defines_or_reads(c, name))
    { *out = TY_POLY; return 1; }
  /* String#chars on a poly value (a String read out of a container / pair):
     an array of single-char strings (#2909). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 &&
      (sp_streq(name, "chars") || sp_streq(name, "lines")) &&
      nt_ref(nt, id, "block") < 0) {
    if (an_user_defines_or_reads(c, name)) { *out = TY_POLY; return 1; }
    /* the String row of the name states this Array of Strings: record it */
    (void)an_bop_find(c, id, TY_STRING, name, 0, 0);
    *out = TY_STR_ARRAY; return 1;
  }
  /* lines(sep), lines(chomp: ...) and lines(sep, chomp: ...) on a poly
     value: the same Array of Strings the typed String answers */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "lines") && nt_ref(nt, id, "block") < 0 &&
      poly_lines_args(c, argc, argv))
    { *out = an_user_defines_or_reads(c, name) ? TY_POLY : TY_STR_ARRAY; return 1; }
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "each_line") &&
      nt_ref(nt, id, "block") < 0 && string_line_args(c, argc, argv)) {
    *out = an_user_defines_or_reads(c, name) ? TY_POLY : TY_ENUMERATOR;
    return 1;
  }
  /* A blockless grouping enumerator on a boxed Array -- an Array read out of a
     container -- materializes to the groups themselves, an Array of Arrays. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && nt_ref(nt, id, "block") < 0 &&
      (sp_streq(name, "each_cons") || sp_streq(name, "each_slice") ||
       sp_streq(name, "combination") || sp_streq(name, "permutation")) &&
      !an_user_defines_or_reads(c, name))
    { *out = (is_each_window(name))
             ? TY_ENUMERATOR : TY_POLY_ARRAY; return 1; }   /* as the typed array answers */
  /* A blockless `each` / `each_entry` / `each_with_index` on a boxed receiver
     (an Array read out of a container, a block parameter) is an external
     Enumerator, exactly as it is for a typed receiver. Without a type it
     stayed unresolved and every chained method reported "for unknown" (#3584).
     `reverse_each` is the same Enumerator over the elements reversed, and
     stayed unresolved the same way. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      (is_each_walk(name) ||
       /* `v&.select` keeps the boxed answer, which holds the nil a nil
          receiver gives: an Enumerator slot reads it back as one */
       (poly_blockless_enum_name(name) && !nt_safe_nav(nt, id))) &&
      !an_user_defines_or_reads(c, name))
    { *out = TY_ENUMERATOR; return 1; }
  /* A blockless each_char / each_byte / each_codepoint on the same
     boxed String is CRuby's Enumerator; spinel materializes the elements, so
     it answers exactly what chars / lines / bytes do. Without this the
     enumerator stayed untyped and reduce/to_a/sum on it all failed. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      is_str_each_iter(name) && !sp_streq(name, "each_line") && !an_user_defines_or_reads(c, name)) {
    if (poly_str_iter_enum(c, id)) { *out = TY_ENUMERATOR; return 1; }
    /* an IO's codepoints are an Enumerator over the stream, a String's an Array */
    if (poly_io_codepoint_enum(c, id)) { *out = TY_POLY; return 1; }
    if (is_byte_codepoint_each(name)) { *out = TY_INT_ARRAY; return 1; }
    { *out = TY_STR_ARRAY; return 1; }
  }
  /* A boxed String line call returns the box it traversed. */
  if (recv >= 0 && rt == TY_POLY && is_str_line_method(name) &&
      nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode &&
      (argc == 0 || poly_lines_args(c, argc, argv)) && string_line_args(c, argc, argv) &&
      !an_user_defines_or_reads(c, name)) {
    infer_boxed_string_param(c, nt_ref(nt, id, "block"));
    *out = TY_POLY;
    return 1;
  }
  /* poly.each_char { |c| } / each_line { |l| }: the block param is a String
     (one char, one line) and the call answers the receiver's string, as
     String#each_char answers self (#3402). */
  if (recv >= 0 && rt == TY_POLY &&
      (argc == 0 || (sp_streq(name, "each_line") && poly_lines_args(c, argc, argv))) &&
      (sp_streq(name, "each_char") || sp_streq(name, "each_line")) &&
      nt_ref(nt, id, "block") >= 0 && !an_user_defines_or_reads(c, name) &&
      !an_user_defines_or_reads(c, sp_streq(name, "each_char") ? "chars" : "lines")) {
    infer_boxed_string_param(c, nt_ref(nt, id, "block"));
    /* the receiver, which may be a boxed IO where the program makes one */
    { *out = sp_streq(name, "each_char") && an_program_makes_io(c) ? TY_POLY : TY_STRING; return 1; }
  }
  if (recv >= 0 && rt == TY_POLY && argc == 0 && is_byte_codepoint_each(name) &&
      nt_ref(nt, id, "block") >= 0 && !an_user_defines_or_reads(c, name)) {
    int eb = nt_ref(nt, id, "block");
    const char *ebp = block_param_name(c, eb, 0);
    Scope *ebs = ebp ? comp_scope_of(c, eb) : NULL;
    LocalVar *ebl = (ebs && ebp) ? scope_local(ebs, ebp) : NULL;
    if (!an_read_only_inference() && ebl && ebl->type != TY_INT && ebl->type != TY_POLY)
      lv_set_type(ebl, ebl->type == TY_UNKNOWN ? TY_INT : TY_POLY);
    { *out = an_program_makes_io(c) ? TY_POLY : TY_STRING; return 1; }
  }
  /* `poly.empty?`: the dispatch carries builtin String / Array / Hash arms, so
     the call answers a boolean even when a user class defines the name too --
     without a type the enclosing method came out void and the value was nil.
     What it must NOT do is pin the C temp to a bool when that user arm answers
     something a bool cannot hold: `def empty? = 0` came back as false, and 0
     is truthy in Ruby (#4083). Poly holds both, and the method still has a
     type, which was the point. */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "empty?") && argc == 0 &&
      nt_ref(nt, id, "block") < 0)
    { *out = an_user_ret_disagrees(c, name, TY_BOOL) || cls_fact_may_ostruct(c, recv) ? TY_POLY : TY_BOOL; return 1; }
  /* poly.merge(other) { |k, old, new| } -- a Hash reached through a container.
     The conflict-block form builds the same general boxed-key/value hash the
     blockless one does; without a type it stayed unresolved. */
  /* a user class's merge can only be the target of a boxed receiver: a
     typed Hash takes this whatever the program defines */
  if (recv >= 0 && (rt == TY_POLY || ty_is_hash(rt)) && sp_streq(name, "merge") && argc == 1 &&
      nt_ref(nt, id, "block") >= 0 && (rt != TY_POLY || !an_user_defines_or_reads(c, "merge")))
    { *out = TY_POLY_POLY_HASH; return 1; }   /* the conflict block decides each value */
  /* `x.to_json` -- CRuby's json defines it on every core class. A user class
     that defines its own wins (the dispatch below sees it); everything else
     serializes through the generator, exactly as JSON.generate(x) does. */
  /* A boxed receiver is included: the generator handles whatever it holds, and
     a user class's own #to_json still wins through the runtime hook. Excluding
     it left `JSON.parse(s).to_json` unresolved (#4385). */
  if (recv >= 0 && sp_streq(name, "to_json") && nt_ref(nt, id, "block") < 0 &&
      sp_feature_required("json") && rt != TY_UNKNOWN &&
      (!ty_is_object(rt) ||
       (ty_object_class(rt) >= 0 &&
        call_target(c, id, ty_object_class(rt), "to_json", CT_METHODS, NULL) < 0)))
    { *out = TY_STRING; return 1; }

  /* poly.scan(re): a String read out of a container. Same shape as the
     rt==TY_STRING rule -- captures give an array of arrays (#3368). */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && sp_streq(name, "scan") &&
      nt_ref(nt, id, "block") < 0 && !an_user_defines_or_reads(c, name)) {
    const char *rsrc = an_regex_lit_src(c, argv[0]);
    if (rsrc) { *out = an_re_has_captures(rsrc) ? TY_POLY_ARRAY : TY_STR_ARRAY; return 1; }
    /* A pattern only known at run time takes the shape that answers either
       way, exactly as the String-receiver rule does: the poly arm was narrower
       than the String one for no reason of its own (#3392). */
    if (infer_type(c, argv[0]) == TY_REGEX) { *out = TY_POLY_ARRAY; return 1; }
    if (infer_type(c, argv[0]) == TY_STRING) { *out = TY_STR_ARRAY; return 1; }
    /* a BOXED pattern (a Regexp read out of a table) is as unknowable as a
       run-time Regexp value: same shape */
    if (infer_type(c, argv[0]) == TY_POLY) { *out = TY_POLY_ARRAY; return 1; }
  }
  /* A String scan with a block answers its checked receiver, regardless
     of whether the block binds whole matches or capture rows. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && is_scan_name(name) &&
      nt_ref(nt, id, "block") >= 0 && !an_user_defines_or_reads(c, name))
    { *out = TY_STRING; return 1; }
  /* Array#find / #detect over a poly value that is an array at runtime (an
     inner array read out of a poly container): the matched element (or nil) is
     boxed, so the result is poly (#2904). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 &&
      (is_find_alias(name)) &&
      nt_ref(nt, id, "block") >= 0 && !an_user_recv_defines_method(c, name))
    { *out = TY_POLY; return 1; }
  /* exception accessors on a poly receiver (an exception rescued into a
     union-typed local) delegate at runtime; message and its renderings are
     Strings, the rest carry boxed values (#3120, #3122). */
  int kw_only = sp_streq(name, "detailed_message") && argc == 1 &&
                nt_kind(nt, argv[0]) == NK_KeywordHashNode;
  if (recv >= 0 && rt == TY_POLY && (argc == 0 || kw_only) && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) &&
      (sp_streq(name, "message") || sp_streq(name, "result") ||
       sp_streq(name, "errno") || sp_streq(name, "error_code") ||
       sp_streq(name, "line") || sp_streq(name, "column") ||
       sp_streq(name, "key") || sp_streq(name, "receiver") ||
       sp_streq(name, "backtrace") || sp_streq(name, "cause") ||
       sp_streq(name, "full_message") || sp_streq(name, "detailed_message") ||
       (an_exc_um_reentry(id) && exc_um_only_acc(name))))
    { *out = (sp_streq(name, "message") && !exc_has_nonstring_msg_override(c)) ||
             is_exception_full_message(name) ? TY_STRING : TY_POLY;
      return 1; }
  /* Integer / Time accessors, Proc#arity on a poly value read out of a
     container: an int-returning builtin the poly-builtin dispatch handles at
     runtime; type it int so the result is not boxed to nil (#3162). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) && !an_user_defines_or_reads(c, name) &&
      (sp_streq(name, "arity") || sp_streq(name, "year") || sp_streq(name, "mon") ||
       sp_streq(name, "month") || sp_streq(name, "mday") ||
       sp_streq(name, "hour") || sp_streq(name, "sec") ||
       sp_streq(name, "wday") || sp_streq(name, "yday") ||
       /* tv_sec is the epoch second, the same read #to_i answers (#3866) */
       sp_streq(name, "tv_sec")))
    { *out = TY_INT; return 1; }
  /* The Time methods that answer a TIME rather than a number, on the same
     boxed receiver. Only the scalar half of the surface was here, so
     `value.utc` on a value narrowed by is_a?(Time) typed as nothing and the
     chained read raised NoMethodError at run time with a clean C build
     (#4109). The result stays boxed, so a further `.year` dispatches through
     this same surface. */
  if (recv >= 0 && rt == TY_POLY && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) &&
      ((argc == 0 && (sp_streq(name, "utc") || sp_streq(name, "gmtime") ||
                      sp_streq(name, "getutc") || sp_streq(name, "localtime") ||
                      sp_streq(name, "getlocal") || sp_streq(name, "round"))) ||
       (argc == 1 && (is_local_time(name))) ||
       (argc == 0 && sp_streq(name, "getgm"))))
    { *out = TY_POLY; return 1; }
  /* The rest of the Time surface on a boxed receiver, typed the way the typed
     emitter answers them: the scalar reads, the predicates, and the string
     formatters were all absent, so each was a run-time NoMethodError with a
     clean C build (#4109). subsec answers Integer 0 or a Rational, so it stays
     boxed. Only the names Time alone owns are here -- min / round / floor /
     ceil belong to the collections and the numbers too, and claiming a type
     for them would answer for every boxed receiver, not just a Time. A class
     of the program's own with a method or a reader of the name answers for
     itself (`attr_reader :zone` holding an Integer). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) && !an_user_defines_or_reads(c, name)) {
    if (sp_streq(name, "tv_usec") || sp_streq(name, "usec") ||
        sp_streq(name, "tv_nsec") || sp_streq(name, "nsec") ||
        sp_streq(name, "utc_offset") || sp_streq(name, "gmt_offset") ||
        sp_streq(name, "gmtoff"))
      { *out = TY_INT; return 1; }
    if (sp_streq(name, "utc?") || sp_streq(name, "gmt?") || sp_streq(name, "dst?") ||
        sp_streq(name, "isdst") || sp_streq(name, "sunday?") || sp_streq(name, "monday?") ||
        sp_streq(name, "tuesday?") || sp_streq(name, "wednesday?") ||
        sp_streq(name, "thursday?") || sp_streq(name, "friday?") ||
        sp_streq(name, "saturday?"))
      { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "zone") ||
        (is_time_native_format(name) && sp_feature_enabled("time")))
      { *out = TY_STRING; return 1; }
    if (sp_streq(name, "asctime") || sp_streq(name, "ctime")) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "subsec")) { *out = TY_POLY; return 1; }
  }
  /* iso8601(n) / xmlschema(n) on a boxed Time: the fraction-digits form the
     typed emitter serves, absent here (campfire's
     `message.created_at.utc.iso8601(3)` over a nilable column). */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) &&
      (is_iso8601_alias(name)) &&
      sp_feature_enabled("time"))
    { *out = TY_STRING; return 1; }
  /* merge!/update with a block on a poly value: the receiver, boxed
     (emit_unresolved_call) */
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && nt_ref(nt, id, "block") >= 0 &&
      !an_user_recv_defines_method(c, name) && (is_hash_merge_bang(name)))
    { *out = TY_POLY; return 1; }
  /* to_hash on a poly value: the Hash itself, boxed (emit_unresolved_call) */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) && sp_streq(name, "to_hash"))
    { *out = TY_POLY; return 1; }
  /* Range#to_a on a poly value: its element array. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) && sp_streq(name, "to_a"))
    { *out = TY_POLY_ARRAY; return 1; }
  /* Enumerable#entries on a poly value: its element array (sp_poly_entries).
     entries runs no block, so a literal one or a forwarded `&b` (a local
     read) changes nothing: with `&b` the call was left untyped, and took
     the Hash face, where an Array raised NoMethodError */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && sp_streq(name, "entries") &&
      !an_user_recv_defines_method(c, name) &&
      /* (a send's arm, in a program with a method_missing, keeps its
         dispatch: typed, the arm took an object of that class too, whose
         method_missing the send's other arms reach) */
      !((nt_str(nt, id, "dyn_name") || nt_int(nt, id, "dyn_arm", 0)) && an_user_defines_or_reads(c, "method_missing"))) {
    int eb = nt_ref(nt, id, "block");
    int ee = eb >= 0 && nt_kind(nt, eb) == NK_BlockArgumentNode ? nt_ref(nt, eb, "expression") : -1;
    if (eb < 0 || nt_kind(nt, eb) == NK_BlockNode ||
        (nt_kind(nt, eb) == NK_BlockArgumentNode && (ee < 0 || nt_kind(nt, ee) == NK_LocalVariableReadNode)))
      { *out = TY_POLY_ARRAY; return 1; }
  }
  /* uniq on a poly value that is an array at runtime: a poly array (#3341). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) && sp_streq(name, "uniq"))
    { *out = TY_POLY_ARRAY; return 1; }
  /* String#split on a poly value (a string param widened to poly): a string
     array, so a following `.map` / multiple assignment narrows (#3186/#3164). */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "split") &&
      argc <= 2 && nt_ref(nt, id, "block") < 0 && !an_user_recv_defines_method(c, name))
    { *out = TY_STR_ARRAY; return 1; }
  /* blockless each_index / each_with_index on a poly value (an inner array read
     out of a container): a chained Enumerator, so `.map`/`.to_a` re-dispatch on
     it materializes (#3160). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) &&
      (is_indexed_each(name)))
    { *out = TY_ENUMERATOR; return 1; }
  /* Hash#merge on a poly value: a general PolyPoly hash. */
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) && sp_streq(name, "merge"))
    { *out = TY_POLY_POLY_HASH; return 1; }
  /* The builtins' names an OpenStruct reads as a member (ostruct_member_name:
     size, first, max, ...) answer boxed in the builtin answer too
     (an_builtin_answer), where an OpenStruct can reach the receiver
     (cls_fact_may_ostruct): the dispatch's builtin arms for them answer the
     containers' value boxed, beside the member (the call itself is typed by
     ostruct_member_read, in infer_call_inner). Elsewhere they keep the type
     the others give, and so do strip, chomp and chop, whose boxed row
     answers an unboxed String the arm boxes. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      ostruct_member_name(name) && cls_fact_may_ostruct(c, recv)) {
    const BuiltinOp *op = an_bop_find(c, id, TY_POLY, name, 0, 0);
    if (!(op && op->emit == BOPE_TEMPLATE && op->result != TY_POLY)) { *out = TY_POLY; return 1; }
  }

  /* #clear on a poly value returns the (emptied) receiver, itself poly. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) && sp_streq(name, "clear"))
    { *out = TY_POLY; return 1; }
  /* String#bytesplice on a poly value: the new contents, boxed */
  if (recv >= 0 && rt == TY_POLY && argc == 3 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) && sp_streq(name, "bytesplice"))
    { *out = TY_POLY; return 1; }
  /* String#replace/prepend/concat on a poly value: self, boxed. replace
     ignores a block, as the Array and Hash ones do, and its dispatch emits
     the call the same with one. */
  if (recv >= 0 && rt == TY_POLY && (nt_ref(nt, id, "block") < 0 || is_replace_name(name)) &&
      !an_user_recv_defines_method(c, name) && argc >= 1 &&
      (sp_streq(name, "replace") || sp_streq(name, "prepend") ||
       sp_streq(name, "concat")))
    { *out = TY_POLY; return 1; }
  /* Array#delete_at on a poly value: the removed element, boxed. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) && sp_streq(name, "delete_at"))
    { *out = TY_POLY; return 1; }
  /* Array#pop / #shift on a poly value: the removed element, boxed. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) &&
      (is_pop_shift(name)))
    { *out = TY_POLY; return 1; }
  /* Array#insert on a poly value: in-place, returns the receiver (boxed). */
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) && sp_streq(name, "insert"))
    { *out = TY_POLY; return 1; }
  /* Time accessors on a poly value (a Time read out of a container): the
     codegen dispatch runs sp_time_* on the TIME tag and raises otherwise,
     so the non-raising result is an int (#3311). Declined when any class
     exposes the name as a method OR a reader (a Data/Struct member like
     `day` dispatches to the member, #3239). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) &&
      (sp_streq(name, "year") || sp_streq(name, "mon") || sp_streq(name, "month") ||
       sp_streq(name, "mday") || sp_streq(name, "day") || sp_streq(name, "hour") ||
       sp_streq(name, "sec") || sp_streq(name, "wday") || sp_streq(name, "yday"))) {
    if (!comp_name_reader_any(c, name)) { *out = TY_INT; return 1; }
  }
  /* to_sym on a poly value: the codegen arm interns a STR tag / passes a SYM
     through and raises otherwise, so the non-raising result is a Symbol
     (typing it poly made the raw sp_sym land in an sp_RbVal slot, #3331). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) &&
      (is_symbol_conversion(name)))
    { *out = TY_SYMBOL; return 1; }
  /* reduce/inject on a poly value (an array read out of a container): the
     fold runs over boxed elements, so the result is boxed. */
  if (recv >= 0 && rt == TY_POLY && argc <= 1 && nt_ref(nt, id, "block") >= 0 &&
      !an_user_recv_defines_method(c, name) &&
      (is_reduce_alias(name)))
    { *out = TY_POLY; return 1; }
  /* String#start_with? / #end_with? on a poly value: a bool. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && nt_ref(nt, id, "block") < 0 &&
      !an_user_recv_defines_method(c, name) &&
      (sp_streq(name, "start_with?") || sp_streq(name, "end_with?")))
    { *out = TY_BOOL; return 1; }
  /* sort over a poly value that is an array at runtime (a group_by bucket / an
     inner array): a fresh sorted poly array (#2928). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !an_user_recv_defines_method(c, name) &&
      sp_streq(name, "sort") && nt_ref(nt, id, "block") < 0)
    { *out = TY_POLY_ARRAY; return 1; }
  /* ...and with a COMPARATOR block, which the emitter re-dispatches through
     the array path. Without the type the method emitted as void and answered
     nil, having sorted correctly on the way (#4290). min / max with one pick
     an element, so they answer boxed. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !an_user_recv_defines_method(c, name) &&
      nt_ref(nt, id, "block") >= 0) {
    if (sp_streq(name, "sort")) { *out = TY_POLY_ARRAY; return 1; }
    if (is_minmax_query(name)) { *out = TY_POLY; return 1; }
  }
  /* Data#with on a poly value (a Data read out of a container) returns a new
     Data instance, boxed poly (#2890). */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && sp_streq(name, "with") &&
      nt_kind(nt, argv[0]) == NK_KeywordHashNode &&
      !an_user_recv_defines_method(c, name))
    { *out = TY_POLY; return 1; }
  /* poly.new(args): instantiating a Class value read out of a container yields
     a fresh object, boxed poly (#2888). */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "new") &&
      !an_user_recv_defines_method(c, name)) {
    /* a block goes to each class's `&blk`; a yielding initialize has none,
       and takes a literal spliced into its arm -- this one, or the one a
       yielding method forwarding its own block inlines with (codegen's
       ctor_block_dispatchable) */
    int blk = nt_ref(nt, id, "block");
    int blk_ok = blk < 0 || nt_kind(nt, blk) == NK_BlockNode;
    if (!blk_ok && nt_kind(nt, blk) == NK_BlockArgumentNode) {
      Scope *es = comp_scope_of(c, id);
      int fx = nt_ref(nt, blk, "expression");
      const char *fn = nt_kind(nt, fx) == NK_LocalVariableReadNode ? nt_str(nt, fx, "name") : NULL;
      blk_ok = es && es->yields && es->blk_param && (fx < 0 || (fn && sp_streq(fn, es->blk_param)));
    }
    if (!blk_ok) {
      /* a `&pr` also reaches a yielding initialize's proc form */
      int by_proc = nt_kind(nt, blk) == NK_BlockArgumentNode;
      blk_ok = 1;
      for (int k = 0; k < c->nclasses && blk_ok; k++) {
        int im = cplan_hook_target(c, id, k, "initialize", NULL);
        if (im >= 0 && c->scopes[im].yields && !(by_proc && scope_proc_form_of(c, im) >= 0)) blk_ok = 0;
      }
    }
    if (blk_ok) { *out = TY_POLY; return 1; }
  }
  return 0;
}

/* Does a blockless each_char / each_line / each_byte / each_codepoint on a
   boxed receiver (call id) answer CRuby's Enumerator
   (sp_poly_str_each_enum)? Where the Enumerator outlives the expression it
   is made in (kept, handed on, or the source of a lazy chain), or is asked
   what an Array does not answer (`next`, `with_index`). Walked where it is
   made otherwise, it walks the Array chars, lines or bytes answers, the
   same items read at the same point, and keeps their element types. */
/* Does a blockless, argumentless each_codepoint on a boxed receiver (call
   id) go to the boxed IO arm (sp_poly_io_codepoint_enum), which answers a
   stream Enumerator for an IO and the String forms otherwise? Only where
   the program can hold an IO in a box (an_program_makes_io); inference and
   both emitter tests read this one answer. */
int poly_io_codepoint_enum(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  return name && sp_streq(name, "each_codepoint") && nt_ref(nt, id, "arguments") < 0 &&
         nt_ref(nt, id, "block") < 0 && an_program_makes_io(c);
}
int poly_str_iter_enum(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  /* where a boxed value may be an IO, each_byte and each_char answer the
     Enumerator, which reads an IO as it is walked (sp_poly_str_each_enum):
     an Array would read the whole stream before a bounded consumer runs */
  const char *nm = nt_str(nt, id, "name");
  if (nm && (sp_streq(nm, "each_byte") || sp_streq(nm, "each_char")) && an_program_makes_io(c)) return 1;
  int q = comp_recv_parent(c, id);
  if (q < 0) return 1;
  const char *qn = nt_str(nt, q, "name");
  if (is_lazy_name(qn)) return 1;
  int qac = 0;
  call_args(nt, q, &qac);
  return qn && !bop_find(BOP_ANY_ARRAY, qn, qac, nt_ref(nt, q, "block") >= 0);
}
