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
#include "value_pos.h"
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
        return sym_static_value(c, ex); } }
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
      if (cn && (sp_streq(cn, "each") || is_to_array_alias(cn) || is_with_object_alias(cn))) return 0;
      /* an endless `cycle` is no chain emitter's: its map, select,
         take_while and the rest ask the Enumerator, which they walk a step
         at a time (desugar_enum_walk_calls, the streaming emitters).
         Untyped, the call raised NoMethodError */
      const char *in = nt_str(nt, id, "name");
      if (in && sp_streq(in, "cycle") && nt_ref(nt, id, "arguments") < 0) return 0; }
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
    /* (a Method of it is the capture's, as a Float Range's is below) */
    if (range_object_face(name) || is_method_object_maker(name)) return 0;
    /* everything else is served by the element array (see the desugar) */
    { *out = TY_UNKNOWN; return 1; }
  }
  /* a Method of a Float Range's (`r.method(:min)`) is the capture's, a Method, as any receiver's
     (infer_method_proc_call): no Range row answers it */
  if (rt == TY_FLOAT_RANGE && (sp_streq(name, "method") || sp_streq(name, "public_method"))) return 0;
  if (rt == TY_FLOAT_RANGE) {
    /* a blockless step read as itself: an Enumerator::ArithmeticSequence, as an
       Integer Range's is (desugar_arith_seq_step), ahead of the row that lays its values out */
    if (is_step_call(name) && nt_ref(nt, id, "block") < 0 && !face_active() && an_step_answers_aseq(c, id))
      { *out = TY_ENUMERATOR; return 1; }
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
    /* #minmax of one with an Integer bound pairs the Integer with the
       Float (an_frange_minmax_poly) */
    if (sp_streq(name, "minmax") && argc == 0 && nt_ref(nt, id, "block") < 0 && an_frange_minmax_poly(c, recv))
      { *out = TY_POLY_ARRAY; return 1; }
    if (sp_streq(name, "begin") || sp_streq(name, "end") ||
        sp_streq(name, "first") || sp_streq(name, "last") ||
        sp_streq(name, "min") || sp_streq(name, "max")) {
      /* A range is a Float range when EITHER endpoint is one, and the endpoint
         methods answer the endpoint the caller wrote: `(-Float::INFINITY..5).max`
         is the Integer 5 (#3837). */
      if (argc == 0) {
        int at_end = !(sp_streq(name, "begin") || sp_streq(name, "first") || sp_streq(name, "min"));
        int rnode = nt_paren_single(nt, recv);
        /* ...a local holding only such a literal too: `q = 0.5..3; q.end` is 3,
           when its end is an Integer literal the stored double holds exactly */
        if (at_end && nt_kind(nt, rnode) != NK_RangeNode) {
          int sl = local_sole_range_shape(c, rnode);
          int se = sl >= 0 ? nt_ref(nt, sl, "right") : -1;
          long long v = se >= 0 && nt_kind(nt, se) == NK_IntegerNode ? nt_int(nt, se, "value", 0) : 0;
          if (se >= 0 && nt_kind(nt, se) == NK_IntegerNode && v >= -(1LL << 53) && v <= (1LL << 53)) rnode = sl;
        }
        /* any other may hold an Integer bound only the run time knows:
           the Integer or the Float, boxed */
        if (nt_kind(nt, rnode) != NK_RangeNode && nt_ref(nt, id, "block") < 0 && an_frange_may_int(c, recv)) { *out = TY_POLY; return 1; }
        if (nt_kind(nt, rnode) == NK_RangeNode) {
          int side = nt_ref(nt, rnode, at_end ? "right" : "left");
          if (side >= 0 && infer_type(c, side) == TY_INT) { *out = TY_INT; return 1; }
        }
        *out = TY_FLOAT; return 1;
      }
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
  /* An Integer Range that may keep a Float end (an_range_may_fend), other
     than a literal the arm below reads: its end readers answer an Integer
     or the Float, its size and count an Integer or Infinity, boxed. */
  if (rt == TY_RANGE && recv >= 0 && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      (sp_streq(name, "end") || sp_streq(name, "last") || sp_streq(name, "max") ||
       sp_streq(name, "minmax") || sp_streq(name, "size") || sp_streq(name, "count")) &&
      range_lit_float_end(c, recv) < 0 && an_range_may_fend(c, recv) &&
      /* (an endless literal's size and count are the Infinity read below) */
      !(is_size_or_count(name) && range_lit_endless_each(c, recv)))
    { *out = sp_streq(name, "minmax") ? TY_POLY_ARRAY : TY_POLY; return 1; }
  /* (1..5.5): the end readers answer the Float the caller wrote; the integer
     representation truncated it (#3896). */
  if (rt == TY_RANGE && recv >= 0 && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      is_range_end_value(name) && range_lit_float_end(c, recv) >= 0)
    { *out = TY_FLOAT; return 1; }
  if (rt == TY_RANGE && recv >= 0) {
    int rnA = range_lit_node(c, recv);
    /* a beginless one's #count is Infinity too (#size raises, served below) */
    if (rnA >= 0 &&
        (nt_ref(nt, rnA, "left") < 0 || nt_kind(nt, nt_ref(nt, rnA, "left")) == NK_NilNode) &&
        sp_streq(name, "count") && argc == 0 && nt_ref(nt, id, "block") < 0)
      { *out = TY_FLOAT; return 1; }
    if (rnA >= 0 &&
        (nt_ref(nt, rnA, "right") < 0 || nt_kind(nt, nt_ref(nt, rnA, "right")) == NK_NilNode ||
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
  /* a Range the run time shapes (a parameter, a method's answer, an
     element, a literal with a computed end) may be endless or beginless,
     whose size and count are Infinity, where the program makes one: the
     answer is boxed (sp_range_count_v) */
  if (rt == TY_RANGE && recv >= 0 && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      is_size_or_count(name) && an_program_makes_open_range(c)) {
    int rnB = range_lit_node(c, recv);
    /* (a literal with a side left out or written nil has its own rules above) */
    int lB = rnB >= 0 ? nt_ref(nt, rnB, "left") : -1, hB = rnB >= 0 ? nt_ref(nt, rnB, "right") : -1;
    if (rnB < 0 ||
        (lB >= 0 && hB >= 0 && nt_kind(nt, lB) != NK_NilNode && nt_kind(nt, hB) != NK_NilNode &&
         an_range_lit_may_open(c, rnB))) { *out = TY_POLY; return 1; }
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
  if (argc == 1 && recv >= 0 &&
      (is_numeric_coerce_op(name) || (sp_streq(name, "pow") && (rt == TY_INT || rt == TY_BIGINT))) &&
      !is_cmp_op(name) && !sp_streq(name, "<=>") &&
      nt_ref(nt, id, "block") < 0 &&
      (rt == TY_INT || rt == TY_FLOAT || rt == TY_RATIONAL || rt == TY_BIGINT)) {
    TyKind ac = comp_ntype(c, argv[0]);
    if ((ty_is_object(ac) && class_has_coerce_shape(c, id, argv[0], ty_object_class(ac))) ||
        numeric_coerce_boxed_op(c, name, rt, ac)) {
      *out = TY_POLY;
      return 1;
    }
  }
  /* Integer#&, #| and #^ fail to coerce an operand with no integer in it
     (emit_int_operand_fail), so the call answers only where the receiver
     is nil: nil's own boolean (`x & true` of a nil x is false). A receiver
     that is never nil answers nothing, and the call keeps the Integer the
     raising expression is typed in every other operator (`(5 | "x") + 1`
     was a Boolean operand of `+`, refused). */
  if (rt == TY_INT && argc == 1 && recv >= 0 &&
      is_bit_op(name) && nullable_int_value(c, recv)) {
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
  /* (a curried proc is no block of the program: nil, as CRuby answers) */
  if (rt == TY_CURRY && argc == 0 && sp_streq(name, "source_location")) { *out = TY_POLY; return 1; }
  if (rt == TY_CURRY && argc == 0 && sp_streq(name, "to_proc")) { *out = TY_PROC; return 1; }
  if (rt == TY_CURRY && argc == 0 && sp_streq(name, "parameters")) { *out = TY_POLY_ARRAY; return 1; }

  /* clamp(x) where x is no Range raises, from the boxed clamp */
  if (argc == 1 && sp_streq(name, "clamp") && !ty_is_object(rt) && nt_kind(nt, argv[0]) != NK_SplatNode &&
      cplan_clamp_arg_no_range(rt, comp_ntype(c, argv[0]))) { *out = TY_POLY; return 1; }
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
  /* a held Range whose end may be a Float (an_range_may_fend): the
     answer is the receiver or that Float end, boxed */
  if (rt == TY_INT && sp_streq(name, "clamp") && argc == 1 &&
      ((comp_ntype(c, argv[0]) == TY_RANGE && an_range_may_fend(c, argv[0])) ||
       comp_ntype(c, argv[0]) == TY_POLY))   /* (a boxed Range: its end may be a Float too) */
    { *out = TY_POLY; return 1; }
  /* a non-float bound can be returned as-is: a float receiver's mixed
     2-arg clamp is boxed (0.5.clamp(1, 3) is the Integer 1) */
  if (rt == TY_FLOAT && sp_streq(name, "clamp") && argc == 2 &&
      !(infer_type(c, argv[0]) == TY_FLOAT && infer_type(c, argv[1]) == TY_FLOAT) &&
      (infer_type(c, argv[0]) == TY_INT || infer_type(c, argv[0]) == TY_FLOAT) &&
      (infer_type(c, argv[1]) == TY_INT || infer_type(c, argv[1]) == TY_FLOAT)) { *out = TY_POLY; return 1; }
  /* a String's clamp with a bound that is an object of the program's (not a
     String's subclass) compares by <=> at run time, and may answer that
     bound itself: boxed */
  if (rt == TY_STRING && sp_streq(name, "clamp") && argc == 2) {
    for (int j = 0; j < 2; j++) {
      TyKind bt = infer_type(c, argv[j]);
      if (ty_is_object(bt) && !comp_ary_is_str(c, ty_object_class(bt))) { *out = TY_POLY; return 1; }
    }
  }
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
      (comp_ntype(c, argv[0]) == TY_RANGE || comp_ntype(c, argv[0]) == TY_POLY)) { *out = TY_POLY; return 1; }
  /* clamp(Float range): the clamped-to bound keeps its Float class; the result
     is boxed (Float, or Int for an in-range Int receiver) -> poly. */
  if ((ty_is_int_or_float(rt)) && sp_streq(name, "clamp") && argc == 1 &&
      (comp_ntype(c, argv[0]) == TY_FLOAT_RANGE ||
       comp_ntype(c, argv[0]) == TY_TIME_RANGE || comp_ntype(c, argv[0]) == TY_STR_RANGE)) { *out = TY_POLY; return 1; }
  /* round(n, half:) with a count that may be negative may pass the word, as
     the keyword-less round does: a boxed Integer or Bignum (sp_int_round_half) */
  if (rt == TY_INT && sp_streq(name, "round") && nt_argv_kwh(nt, argv, argc) >= 0)
    { *out = argc == 2 && !(nt_kind(nt, argv[0]) == NK_IntegerNode && nt_int(nt, argv[0], "value", 0) >= 0)
             ? TY_POLY : TY_INT; return 1; }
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
  /* a Bignum with a Rational or a Complex, on either side: boxed, as neither holds a Bignum part */
  if (argc == 1 && (is_basic_arith(name) || sp_streq(name, "%") || sp_streq(name, "**")) &&
      (rt == TY_BIGINT ? comp_ntype(c, argv[0]) == TY_RATIONAL || (comp_ntype(c, argv[0]) == TY_COMPLEX && !sp_streq(name, "**"))
                       : (rt == TY_RATIONAL || rt == TY_COMPLEX) && comp_ntype(c, argv[0]) == TY_BIGINT)) {
    *out = TY_POLY;
    return 1;
  }
  if (rt == TY_INT && argc == 1 && comp_ntype(c, argv[0]) == TY_RATIONAL) {
    if (is_basic_arith(name)) { *out = TY_RATIONAL; return 1; }
    if (is_remainder_family(name)) { *out = TY_RATIONAL; return 1; }
    if (sp_streq(name, "divmod")) { *out = TY_POLY_ARRAY; return 1; }
    if (sp_streq(name, "<") || sp_streq(name, ">") || sp_streq(name, "<=") || sp_streq(name, ">=") ||
        sp_streq(name, "==") || sp_streq(name, "!=") || sp_streq(name, "===")) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "<=>")) { *out = TY_INT; return 1; }
  }
  /* (a Rational --int-overflow=promote holds boxed walks the same way) */
  if (rt == TY_POLY && recv >= 0 && sp_streq(name, "step") && an_rat_value(c, recv)) {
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
  /* A Proc's result is stored even when there is only one source. */
  if (block >= 0 && nt_kind(nt, block) == NK_BlockArgumentNode) return TY_POLY;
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
      const BuiltinOp *op = an_bop_find_arg(c, id, BOP_ANY_HASH, name, argc, argv, nt_ref(nt, id, "block") >= 0);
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
        /* (with every `next`'s value, which the block answers as well) */
        if (bn > 0 && bvt != TY_UNKNOWN) bvt = block_value_join_ty(c, bbody, bvt);
        if (bvt != vt) { *out = TY_POLY; return 1; }
      }
      { *out = vt; return 1; }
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
         Use the general Hash to keep that key and its original value. So
         does a tail call no type answers (a method its receiver lacks),
         whose NoMethodError's raise stands in a boxed value. */
      int unknown_call = nkt == TY_UNKNOWN && tail >= 0 && nt_kind(nt, tail) == NK_CallNode && builtin;
      *out = (builtin && nkt != TY_UNKNOWN) || unknown_call ? TY_POLY_POLY_HASH : rt;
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
    if (sp_streq(name, "merge") && nt_args_has_splat(nt, nt_ref(nt, id, "arguments")))
      { *out = TY_POLY_POLY_HASH; return 1; }
    if (sp_streq(name, "merge") && argc == 1) {
      TyKind at = argc >= 1 ? infer_type(c, argv[0]) : TY_UNKNOWN;
      if (ty_is_object(at)) {
        int hmi = cplan_implied_target(c, id, argv[0], ty_object_class(at), "to_hash", 0, NULL);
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
      if (at == TY_POLY || at == TY_CLASS) { *out = TY_POLY_POLY_HASH; return 1; }
      { *out = rt; return 1; }
    }
    /* merge(h1, h2, ...) with no block (a send's arm for that count): the
       same fold as merge(*hashes) */
    if (sp_streq(name, "merge") && argc >= 2 && nt_ref(nt, id, "block") < 0 && nt_call_args_plain(nt, id))
      { *out = TY_POLY_POLY_HASH; return 1; }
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
    /* (a join of kinds, `next :s if c; i.to_s` or `c ? :s : i.to_s`, is the first value of them
       the slots cannot hold, as the store evidence reads it) */
    if (fv == TY_POLY && fe != TY_POLY) {
      unsigned fnum = 0;
      fv = block_store_value_ty(c, body, bn > 0 ? bs[bn - 1] : -1, fv, fe, &fnum);
    }
  }
  else {
    int an; const int *av = nt_call_args(nt, call, &an);
    if (an < 1) return 1;
    fv = infer_type(c, av[0]);
  }
  return fe == TY_POLY || fv == TY_UNKNOWN || fv == TY_POLY || fv == TY_VOID || fv == fe;
}


/* Is op-write id an arithmetic one whose operand, of kind rhs, takes a number out of its kind (a Rational or a Complex)? */
int op_assign_widens(const NodeTable *nt, int id, TyKind rhs) {
  return (rhs == TY_RATIONAL || rhs == TY_COMPLEX) && is_arith_op(nt_str(nt, id, "binary_operator"));
}
/* ...or, of a Rational variable, one that takes it out of the Rationals of two words: boxed */
int op_assign_boxes_rational(const NodeTable *nt, int id, TyKind lhs, TyKind rhs) {
  return lhs == TY_RATIONAL && (rhs == TY_FLOAT || rhs == TY_BIGINT || rhs == TY_COMPLEX) &&
         is_arith_op(nt_str(nt, id, "binary_operator"));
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
  /* an Integer by a Rational or a Complex, and a Float by a Complex, is
     no longer the variable's kind: boxed */
  if (rhs == TY_RATIONAL || rhs == TY_COMPLEX) return lhs == TY_FLOAT && rhs == TY_RATIONAL ? TY_FLOAT : TY_POLY;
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
/* Both fold queries run during inference and again when choosing the
   accumulator slot. After the seal read the current body (including an
   enclosing arm's binding), as nullable_int_value does. */
static TyKind fold_node_type(Compiler *c, int node) {
  return c->repr_sealed ? comp_ntype(c, node) : infer_type(c, node);
}

/* reduce_empty_seed_kind's walk: does n (the block's value, or a
   statement's last expression) answer the accumulator p0 -- p0 itself, a
   push into it, or a branch whose arms all do? The reads of p0 and the
   pushes found there are listed in `tail`. */
typedef struct { const NodeTable *nt; const char *p0; ResTail *tail; int cap, ok; } ResTailWalk;
static int res_tail_acc_leaf(const VpLeaf *lf, void *ud) {
  ResTailWalk *w = ud;
  if (lf->kind != VPK_EXPR || lf->node < 0 || lf->node >= w->cap) { w->ok = 0; return 1; }
  int n = lf->node;
  NodeKind k = nt_kind(w->nt, n);
  if (k == NK_LocalVariableReadNode) {
    if (!sp_streq(nt_str(w->nt, n, "name"), w->p0) || !res_tail_add(w->tail, n)) { w->ok = 0; return 1; }
    return 0;
  }
  if (k == NK_CallNode) {
    int r = nt_ref(w->nt, n, "receiver");
    const char *nm = nt_str(w->nt, n, "name");
    if (!nm || !is_push_alias(nm) || r < 0 || nt_kind(w->nt, r) != NK_LocalVariableReadNode ||
        !sp_streq(nt_str(w->nt, r, "name"), w->p0) || !res_tail_add(w->tail, n)) { w->ok = 0; return 1; }
    return 0;
  }
  w->ok = 0;
  return 1;
}
static int res_tail_is_acc(Compiler *c, int n, const char *p0, ResTail *tail, int cap) {
  if (n < 0 || n >= cap) return 0;
  ResTailWalk w = { c->nt, p0, tail, cap, 1 };
  for_each_value_position(c->nt, n, VP_AND_LEFT | VPS_ALL, res_tail_acc_leaf, &w);
  return w.ok;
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
  if (k == NK_CallNode && nt_name_has(nt, n, BN_P_IS_PUSH_ALIAS)) {
    int r = nt_ref(nt, n, "receiver");
    if (r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, r, "name"), p0)) {
      /* the push answers the accumulator: thrown away (a statement before
         the last) or the block's value */
      if (!res_tail_has(tail, n) &&
          (parent < 0 || nt_kind(nt, parent) != NK_StatementsNode || !res_value_dropped(c, n, top))) return 0;
      int a = nt_ref(nt, n, "arguments"), ac = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
      if (ac == 1) {
        TyKind t = fold_node_type(c, av[0]);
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
    TyKind bt = fold_node_type(c, bb[bn - 1]);
    if (bt == TY_NIL || (ty_is_int_or_float(bt) && nullable_int_value(c, bb[bn - 1]))) return 1;
  }
  return block_next_value_nullable(c, blk);
}

/* Array receivers: the array face of infer_call */
/* Is receiver node recv another call's too? The arms of a send of a computed name share one, and must
   read it as the send does. */
static int literal_shared_by_calls(const NodeTable *nt, int recv, int id) {
  NT_FOREACH_KIND(nt, NK_CallNode, n)
    if (n != id && nt_ref(nt, n, "receiver") == recv) return 1;
  return 0;
}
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
  int block_arg = nt_call_block_arg(nt, id);
  if (block_arg >= 0) {
    int sym = nt_ref(nt, block_arg, "expression");
    if (sym >= 0 && nt_kind(nt, sym) == NK_SymbolNode && !sym_static_value(c, sym)) {
      *out = TY_POLY;
      return 1;
    }
  }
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
        /* A block observes the seed itself, then its own previous answer.
           Join those values as assignments, not arithmetic operands. An array
           seed never numeric-promotes (`a << x` pre-types as an int shift
           before the accumulator's type shadows the block param). */
        int rblk = nt_ref(nt, id, "block");
        int rbody = rblk >= 0 ? nt_ref(nt, rblk, "body") : -1;
        int rbn = 0; const int *rbb = rbody >= 0 ? nt_arr(nt, rbody, "body", &rbn) : NULL;
        /* (an Array or Hash seed beside a `next` of another kind: `next 1..2 if c; m.push(v)`) */
        if (rbn > 0 && fold_container_next_other_kind(c, rbody, it)) it = TY_POLY;
        if (rbn > 0 && !ty_is_array(it) && !ty_is_hash(it)) {
          /* (with every value a `next` hands back: `next "s" if c; a + 1`) */
          TyKind bt = block_value_join_ty(c, rbody, infer_type(c, rbb[rbn - 1]));
          /* A block can change the accumulator's class even when the
             array itself has a single concrete element type. */
          if (ty_is_numeric(bt) || ty_is_numeric(it) || ty_is_object(it) || bt == TY_BOOL ||
              ty_array_elem(rt) == TY_POLY)
            it = fold_accumulator_type(it, bt);
          /* a block that may answer nil (`{ nil }`, a method answering
             nil, an arm without a value) leaves nil in the accumulator,
             which the slot of a number, a Symbol or a boolean seed cannot
             hold: the fold is boxed */
          if (it != TY_POLY && fold_seed_slot_has_no_nil(it) && fold_block_may_answer_nil(c, rblk))
            it = TY_POLY;
        }
        /* (an Array or Hash seed compared: `inject([1]) { |a, b| a == b }`) */
        else if (rbn > 0 && (ty_is_array(it) || ty_is_hash(it)) &&
                 block_value_join_ty(c, rbody, infer_type(c, rbb[rbn - 1])) == TY_BOOL)
          it = TY_POLY;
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
          /* ...and so does a body answering a Hash of another kind than a
             Hash seed (a method merging into the seed it takes boxed, or
             the seed's own merge of other keys, answers the general Hash):
             the seed's slot cannot hold it */
          else if (ty_is_hash(it)) {
            TyKind tt = infer_type(c, rbb[rbn - 1]);
            if (ty_is_hash(tt) && tt != it) it = TY_POLY;
          }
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
      if (ty_is_numeric(bt) && ty_is_numeric(ty_array_elem(rt)))
        { *out = ty_unify(ty_array_elem(rt), bt); return 1; }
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
      /* insert, unshift, prepend and fill on a literal given a value its typed
         slots cannot hold: the literal is built as the general Array */
      if ((is_prepend_alias(name) || sp_streq(name, "insert") || sp_streq(name, "fill")) && argc && block < 0 &&
          nt_kind(nt, recv) == NK_ArrayNode && recv < c->node_cap && c->arr_want && ty_is_prim_array(rt) &&
          !nt_argv_has_splat(nt, argv, argc)) {
        int from = sp_streq(name, "insert") ? 1 : 0, to = sp_streq(name, "fill") ? 1 : argc;
        for (int i = from; i < to; i++) {
          TyKind at = infer_type(c, argv[i]);
          if (at == TY_UNKNOWN || (at == TY_NIL && rt != TY_STR_ARRAY) || at == ty_array_elem(rt)) continue;
          comp_set_arr_want(c, recv, TY_POLY_ARRAY);
          *out = TY_POLY_ARRAY;
          return 1;
        }
      }
      /* A mutator still returns self when a literal receiver needs
         wider element slots. Record the row before refining its type. */
      if (is_array_push_family(name) && argc && nt_kind(nt, recv) == NK_ArrayNode &&
          rt != TY_POLY_ARRAY && ty_array_elem(rt) != TY_UNKNOWN) {
        TyKind elem = ty_array_elem(rt);
        for (int i = 0; i < argc; i++) {
          TyKind at = infer_type(c, argv[i]);
          if (at != TY_UNKNOWN && at != elem) { *out = TY_POLY_ARRAY; return 1; }
        }
      }
      /* A fill that cannot store its value in the receiver's slots
         widens the result. Locals widen at the write site. */
      if (op && sp_streq(name, "fill") && !fill_value_fits(c, id, rt)) {
        *out = TY_POLY_ARRAY;
        return 1;
      }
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
        /* (with every `next`'s value, which the block answers as well) */
        if (bt != TY_UNKNOWN && fb >= 0) bt = block_value_join_ty(c, fb, bt);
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
    if (is_array_push_family(name)) { *out = rt; return 1; }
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

/* Pin each Array subclass instance among the arguments of call `id` to its
   Array, as the emitter views them, when the call (on a receiver of type rt)
   reads its arguments as Arrays (comp_arysub_args_viewed, #7449). The number
   of pins pushed; -1 when an argument is a String subclass's, read as a
   copy, with nothing pushed. */
static int arysub_arg_pins_push(Compiler *c, int id, TyKind rt) {
  int an; const int *av = nt_call_args(c->nt, id, &an);
  int np = 0;
  /* a Range subclass instance a builtin's call takes is its Range, boxed
     (comp_rangesub_args_viewed) */
  if (!comp_arysub_args_viewed(c, id, rt, nt_str(c->nt, id, "name"))) {
    if (!comp_rangesub_args_viewed(c, id, rt)) return 0;
    for (int i = 0; i < an && np < 8; i++) {
      if (an_face_pinned(av[i]) || !comp_ty_is_rangesub(c, infer_type(c, av[i]))) continue;
      an_retype_push(av[i], TY_POLY);
      np++;
    }
    return np;
  }
  for (int i = 0; i < an && np < 8; i++) {
    TyKind at = infer_type(c, av[i]);
    if (comp_ty_ary_root(c, at) < 0) continue;
    TyKind k = comp_ary_kind(c, ty_object_class(at));
    if (k == TY_UNKNOWN) {
      for (int j = 0; j < np; j++) an_face_pop();
      return -1;
    }
    an_face_push(av[i], k);
    np++;
  }
  return np;
}

/* An Array method given an Array subclass instance as the Array it compares,
   combines or copies: answered with the arguments pinned to the instances'
   Arrays. */
static int infer_arysub_arg_call(Compiler *c, int id, TyKind rt, TyKind *out) {
  int np = arysub_arg_pins_push(c, id, rt);
  if (np < 0) { *out = TY_UNKNOWN; return 1; }
  if (np == 0) return 0;
  *out = infer_call(c, id);
  for (int j = 0; j < np; j++) an_face_pop();
  return 1;
}

/* A call on an Array subclass instance that Array answers (#7449): the call
   re-inferred with its receiver pinned to the embedded Array's kind, as a
   boxed receiver's face is, and the emitter re-enters the Array emitters under
   the same pin. A method whose answer is its receiver answers the instance. */
/* May a String subclass's encode be read as the builtin: no method of the name outside the String subclasses, which
   a reopened String or a module prepended to it could define */
int comp_strsub_encode_builtin(Compiler *c) {
  for (int s = an_scopes_named_first(c, "encode"); s >= 0; s = an_scopes_named_next(c, "encode", s)) {
    const Scope *m = &c->scopes[s];
    if (!m->is_cmethod && (m->class_id < 0 || !comp_ary_is_str(c, m->class_id))) return 0;
  }
  return 1;
}
int infer_arysub_call(Compiler *c, int id, TyKind *out) {
  if (!c->has_arysub) return 0;
  int recv = nt_ref(c->nt, id, "receiver");
  /* Kernel#Array hands an Array back as it is, an Array subclass instance
     included; a Hash or String subclass instance is not one */
  int an = comp_arysub_kernel_array(c, id);
  if (an >= 0 && comp_ty_arysub_array(c, infer_type(c, an))) { *out = infer_type(c, an); return 1; }
  /* already re-inferring this receiver as its builtin: face_of reads the
     newest pin and the codegen face, so ask every pin of the inference */
  /* (Kernel's function taking a Range subclass instance as its Range) */
  if (recv < 0 && comp_rangesub_args_viewed(c, id, TY_UNKNOWN)) return infer_arysub_arg_call(c, id, TY_UNKNOWN, out);
  if (recv < 0 || face_of(recv) != TY_UNKNOWN || an_face_pinned(recv)) return 0;
  TyKind rt = infer_type(c, recv), k = TY_UNKNOWN;
  if (!comp_arysub_call(c, id, rt, &k)) return infer_arysub_arg_call(c, id, rt, out);
  int hash = comp_arysub_emb(c, ty_object_class(rt));
  /* a Hash method answering a copy of its receiver answers one of its class */
  int self = comp_arysub_self_result(c, id, hash) ||
             (hash == 1 && (comp_arysub_answer(c, id, hash) & BOPF_COPY_CLASS)) ||
             /* String#+@, #-@ and #dedup, where no method of the program takes the
                name: the receiver or a copy of its class */
             (hash == 2 && (comp_arysub_answer(c, id, hash) & BOPF_SELF_CLASS) && cplan_user(c, id).mi < 0) ||
             /* String#encode answers a new instance of the receiver's class */
             (hash == 2 && sp_streq(nt_str(c->nt, id, "name"), "encode") && cplan_user(c, id).mi < 0 &&
              comp_strsub_encode_builtin(c)) ||
             (hash == 3 && comp_timesub_copy_name(c, nt_str(c->nt, id, "name")));
  TyKind r = TY_UNKNOWN;
  if (k != TY_UNKNOWN) {
    /* (a Range subclass instance is its Range boxed: no face) */
    if (hash == 4) an_retype_push(recv, k);
    else an_face_push(recv, k);
    /* the arguments it reads as Arrays, as the emitter views them too */
    int np = arysub_arg_pins_push(c, id, k);
    r = np < 0 ? TY_UNKNOWN : infer_call(c, id);
    for (int j = 0; j < np; j++) an_face_pop();
    an_face_pop();
    /* a String method called on the boxed face whose call has no type of
       its own there (slice! and setbyte, whose value is another object
       than the receiver): the dispatch's value, boxed */
    if (r == TY_UNKNOWN && k == TY_POLY && hash == 2 && !self) r = TY_POLY;
  }
  *out = self && (c->an.infer_ignore_brk || !call_breaks(c, id)) ? rt : r;
  return 1;
}

/* Object receivers: the user-object face of infer_call */
/* The type an attr reader `name` answers on class `cid` where call `id` runs, when a reader (not an
   explicit `def` at an equal-or-more-derived class, #3909) wins the member
   arbitration: the ivar's type in the class that defines the reader, through
   any alias. */
int attr_reader_ty(Compiler *c, int id, int cid, const char *name, TyKind *out) {
  MethodLookup ml = { .def_class = -1 };
  if (!call_attr_target(c, id, cid, name, 0, &ml)) return 0;
  int rdcls = ml.def_class;
  const char *rname = comp_resolve_alias(c, cid, name);
  ClassInfo *rci = (rdcls >= 0 && rdcls < c->nclasses) ? &c->classes[rdcls] : &c->classes[cid];
  int iv = comp_attr_ivar_index(rci, rname);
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
      /* a top-level def the chain of cid reaches only at Object, which a
         descendant overrides: the switch on the receiver's class, the def its
         default, answers any of their returns (cplan_recv_root_override).
         Not a writer's: its call answers the argument, as
         an_subclass_dispatch_ret leaves it */
      const CallPlan rp = is_writer_name(name) ? (CallPlan){ .mi = -1 } : cplan_user_fresh(c, id);
      if (cplan_plan_root_switch(c, &rp, cid)) {
        *out = dispatch_ret_over(c, cid, name, 0, rp.mi, an_user_call(c, id, rp.mi, UC_INST, cid), id);
        return 1;
      }
      /* Runtime-name send arms on boxed self may include classes the descendant plan excludes. */
      if (g_plan_check && !nt_int(nt, id, "dyn_arm", 0)) {
        const CallPlan p = cplan_user_fresh(c, id);
        if (p.mi >= 0) an_user_call_record(c, id, p.mi, p.via, p.owner_ci);
      }
      /* (typed by what the dispatch's arms answer: boxed, an Integer every
         subclass's method answered turned the caller's locals poly) */
      *out = an_subclass_dispatch_ret(c, id, name); return 1;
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
               : comp_iob_ty_reads_boxed(it) ? TY_POLY : TY_INT;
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
       result is boxed. Skip when the class undef'd the method itself (the
       undef guard raises NoMethodError) or answers it itself; subclass
       overrides were already handled by cplan_subclass_dispatch above. */
    if (sp_streq(name, "clamp") && argc == 2 && class_is_comparable(c, cid) &&
        !call_answers(c, id, cid, name, 0, NULL)) {
      int und = cplan_undef_at(c, id, cid, name);
      if (!(und > 0 || (und < 0 && cplan_undef_stops(c, id, cid, name)))) {
        TyKind lo = infer_type(c, argv[0]), hi = infer_type(c, argv[1]);
        { *out = ((lo == rt || lo == TY_NIL) && (hi == rt || hi == TY_NIL)) ? rt : TY_POLY; return 1; }
      }
    }
    if (sp_streq(name, "clamp") && argc == 1 &&
        (infer_type(c, argv[0]) == TY_RANGE || (nt_kind(nt, argv[0]) != NK_SplatNode &&
                                                cplan_clamp_arg_no_range(rt, infer_type(c, argv[0])))) &&
        class_is_comparable(c, cid) && !call_answers(c, id, cid, name, 0, NULL)) {
      int und = cplan_undef_at(c, id, cid, name);
      if (!(und > 0 || (und < 0 && cplan_undef_stops(c, id, cid, name)))) {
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
    }
    /* Comparable#between?(lo, hi) on an object with `<=>` is a boolean
       (class_is_comparable: without the module there is none). */
    if (sp_streq(name, "between?") && argc == 2 && class_is_comparable(c, cid) &&
        !call_answers(c, id, cid, name, 0, NULL)) {
      int und = cplan_undef_at(c, id, cid, name);
      if (!(und > 0 || (und < 0 && cplan_undef_stops(c, id, cid, name)))) { *out = TY_BOOL; return 1; }
    }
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
      if (sp_streq(name, "remove_instance_variable") && argc == 1 && a0k != NK_SplatNode) { *out = TY_POLY; return 1; }
    }
    /* attr reader (resolve alias so `alias v access_token` returns @access_token type) */
    if (attr_reader_ty(c, id, cid, name, out)) {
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
    char local[256];
    char *base = setter_base_of(name, local, sizeof local);
    if (base) {
      /* only while the attribute's writer is the one the call reaches: an
         explicit `def x=` at an equal-or-more-derived class wins, as the
         emitter decides (call_target), and its value is the
         argument as written (the rule below). Typed from the attribute's
         boxed slot instead, the expression read as poly while the emitter
         handed back the raw argument (`def x=(v) = super` under
         --int-overflow=promote). */
      MethodLookup wml = { .def_class = -1 };
      int writer = argc >= 1 && call_attr_target(c, id, cid, base, CT_WRITER, &wml);
      int wcid = wml.def_class < 0 ? cid : wml.def_class;
      int wivx = writer ? comp_attr_ivar_index(&c->classes[wcid], base) : -1;
      if (base != local) free(base);
      if (writer) {
        TyKind rhsk = infer_type(c, argv[0]);
        /* (a handle local's value is its String face, as an ivar write's is) */
        /* (String handle slot stays TY_STRING) */
        /* codegen boxes a scalar rhs into a poly ivar slot, so the assignment
           expression's C value is that boxed poly -- report poly to match. */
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
      /* (an exception reopening's method is picked among the reopenings by the runtime class, which the call
         answers: boxed where one answers another type, as infer_exception_call has it) */
      if (cplan_exc_object_reopened(c, id, cid, name)) {
        int n;
        CplanExcArm *arms = cplan_exc_arms(c, id, name, EXC_CALL, -1, &n);
        for (int q = 0; q < n; q++)
          if (method_call_ret(c, arms[q].mi, id) != *out) { *out = TY_POLY; break; }
        free(arms);
      }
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
/* The other block-taking Enumerable calls whose blockless form on a boxed
   collection is an Enumerator over its items, named after the call
   (`h.max_by` in an arm of a send by a run-time name, which reached no
   Enumerable copy and raised NoMethodError) */
int poly_blockless_walk_enum_name(const char *name) {
  return sp_streq(name, "sort_by") || sp_streq(name, "group_by") || sp_streq(name, "min_by") ||
         sp_streq(name, "max_by") || sp_streq(name, "minmax_by") || sp_streq(name, "partition") ||
         sp_streq(name, "flat_map") || sp_streq(name, "collect_concat") || sp_streq(name, "filter_map") ||
         sp_streq(name, "find_index") || sp_streq(name, "bsearch_index") || sp_streq(name, "find") ||
         sp_streq(name, "detect") || sp_streq(name, "take_while") || sp_streq(name, "drop_while");
}

/* Boxed (poly) receivers: the run of poly-face arms of infer_call */
/* Add the value yielded by a boxed String iterator to its block slot.
   A later query must keep a wider slot, including writes by nested blocks. */
static void infer_boxed_iter_param(Compiler *c, int block, TyKind yielded) {
  if (an_read_only_inference()) return;
  const char *param = block_param_name(c, block, 0);
  Scope *scope = param ? comp_scope_of(c, block) : NULL;
  LocalVar *slot = scope ? scope_local(scope, param) : NULL;
  if (!slot || slot->type == TY_POLY || slot->type == yielded ||
      (yielded == TY_STRING && ty_is_string(slot->type))) return;
  lv_set_type(slot, slot->type == TY_UNKNOWN ? yielded : TY_POLY);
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
  if (last == '!' || last == '=' || last == ']') return 0;   /* (`os[]` is a call of its [] with no key) */
  /* (nor a lazy chain: its `force` is fused into an Array, where the member's read typed the call boxed) */
  if (recv_is_lazy_chain(c, recv)) return 0;
  return cls_fact_may_ostruct(c, recv);
}

/* See compiler.h. delete_field (1) or the block form's test
   __ostruct_deletable (2) on a boxed value an OpenStruct can reach, with one
   plain argument and no block, when no class of the program answers
   delete_field: the member leaves when the value is an OpenStruct, and any
   other value raises NoMethodError (emit_call_openstruct_arms). */
int ostruct_boxed_delete_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode || !sp_feature_required("ostruct")) return 0;
  const char *name = nt_str(nt, id, "name");
  int k = name && sp_streq(name, "delete_field") ? 1 : name && sp_streq(name, "__ostruct_deletable") ? 2 : 0;
  int recv = nt_ref(nt, id, "receiver");
  if (!k || recv < 0 || nt_ref(nt, id, "block") >= 0 || nt_call_has_block_arg(nt, id)) return 0;
  int argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (argc != 1 || nt_kind(nt, argv[0]) == NK_SplatNode || nt_kind(nt, argv[0]) == NK_KeywordHashNode) return 0;
  if (infer_type(c, recv) != TY_POLY || an_user_defines_or_reads(c, "delete_field")) return 0;
  return cls_fact_may_ostruct(c, recv) ? k : 0;
}

/* See compiler.h. A member writer `o.k = v` on a boxed value an OpenStruct
   can reach, when no class of the program answers the writer: the member
   takes the value when the value is an OpenStruct, and any other value
   raises NoMethodError (emit_call_openstruct_arms). */
int ostruct_boxed_member_write(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode || !sp_feature_required("ostruct")) return 0;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!name || recv < 0 || !name_is_plain_setter(name) || nt_safe_nav(nt, id) ||
      nt_ref(nt, id, "block") >= 0 || nt_call_has_block_arg(nt, id)) return 0;
  int argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (argc != 1 || nt_kind(nt, argv[0]) == NK_SplatNode || nt_kind(nt, argv[0]) == NK_KeywordHashNode) return 0;
  if (infer_type(c, recv) != TY_POLY || an_user_defines_or_reads(c, name)) return 0;
  return cls_fact_may_ostruct(c, recv);
}

/* The rules for a call on a boxed receiver (rt), which infer_call_inner
   asks in their order: the first that knows the call puts its type in
   *out and answers 1; 0 leaves the call to the rules after them. */

/* Does a program class own a reader, poly-arm method, or class method of
   `name` at `id`? Used to yield to user definitions on boxed receivers
   outside the builtin-only derivation. */
static int poly_boxed_own_or_cmethod(Compiler *c, int id, const char *name, int argc) {
  if (an_builtin_only_p()) return 0;
  return comp_poly_arm_reader_any(c, name, argc) || an_any_class_cmethod_at(c, id, name);
}

/* The one top-level `def self.name` (main's singleton method), none of a
   program class's instance methods of the name beside it: -1 when not so. */
int an_main_singleton_only(Compiler *c, const char *name) {
  if (!name || !c->has_main_sg) return -1;
  int mi = -1;
  for (int s = an_scopes_named_first(c, name); s >= 0; s = an_scopes_named_next(c, name, s)) {
    const Scope *ts = &c->scopes[s];
    if (!ts->name || ts->def_node < 0 || ts->is_proc_form || ts->replaced) continue;
    if (!ts->is_cmethod) return -1;
    if (ts->class_id >= 0) continue;
    if (mi >= 0) return -1;
    mi = s;
  }
  return mi;
}

int infer_poly_call(Compiler *c, int id, TyKind rt, TyKind *out) {
  { const char *nm0 = nt_str(c->nt, id, "name");
    if (nm0 && (sp_streq(nm0, "__to_h_subject") || sp_streq(nm0, "__to_h_key_subject") || sp_streq(nm0, "__to_h_blk"))) { *out = TY_POLY; return 1; } }
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int args = nt_ref(nt, id, "arguments");
  int argc = 0;
  const int *argv = NULL;
  if (args >= 0) argv = nt_arr(nt, args, "arguments", &argc);
  int blk = nt_ref(nt, id, "block");
  int has_blk = blk >= 0;
  (void)argv; (void)recv; (void)nt;
  if (!name) return 0;
  unsigned nh = sp_strhash(name);
  int udr_val = -1, urdm_val = -1;
#define UDR()  (udr_val  >= 0 ? udr_val  : (udr_val  = an_user_defines_or_reads(c, name)))
#define URDM() (urdm_val >= 0 ? urdm_val : (urdm_val = an_user_recv_defines_method(c, name)))
  /* main's singleton method on a value that may be main (`o = self` at the
     top level): main answers it, boxed (emit_main_singleton_on_value) */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !has_blk && nt_kind(nt, recv) != NK_SelfNode &&
      an_main_singleton_only(c, name) >= 0) {
    *out = TY_POLY;
    return 1;
  }
  /* Method#box on a boxed value: a Method's nil, any other value's NoMethodError (emit_call_poly_callable_arms) */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !has_blk && sp_streq(name, "box") && !nt_safe_nav(nt, id) && !URDM()) {
    *out = TY_POLY;
    return 1;
  }
  /* The builtin display answers a String. When dispatch can reach an
     override, its native box carries whatever that method answers. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && is_text_conversion(name) &&
      !URDM() &&
      an_bop_find(c, id, BOP_BOXED_FALLBACK, name, argc, boxed_row_has_block(c, id, name))) {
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
    const BuiltinOp *op = bop_find(BOP_BOXED_FALLBACK, name, argc, has_blk);
    if (op && bop_returns_handle(op) && !UDR()) {
      an_bop_find(c, id, BOP_BOXED_FALLBACK, name, argc, has_blk);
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
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "cycle") && !has_blk &&
      ((argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode) || argc == 0)) {
    int oci = comp_core_class(c, CORE_OBJECT);
    int own = oci >= 0 && call_target(c, id, oci, name, 0, NULL) >= 0;
    if (!own) own = poly_boxed_own_or_cmethod(c, id, name, argc);
    if (!own) { *out = TY_ENUMERATOR; return 1; }
  }
  /* #name is a class name (a String) for a boxed Class and the method name (a
     Symbol) for a boxed Method, so where the program builds Method objects at
     all the static result is poly (#3692). (An OpenStruct's member is typed
     ahead of here, ostruct_member_read.) */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && sp_streq(name, "name") &&
      !UDR()) {
    if (an_program_builds_methods(c) || an_program_names_name_error(c)) { *out = TY_POLY; return 1; }
    { *out = an_class_concrete(c, id, name, TY_STRING); return 1; }
  }
  /* The rest of the Method surface on a BOXED receiver: #unbind answers another
     Method-carrying value (as #super_method does, or nil), #receiver the
     bound object and #to_proc a Proc --
     each boxed. Without a type the boxed result was dropped and read as nil
     (#3692). Guarded on the program building Method objects at all, since
     these names also belong to exceptions and procs. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !has_blk &&
      (sp_streq(name, "unbind") || sp_streq(name, "receiver") || is_super_method_name(name)) &&
      an_program_builds_methods(c) && !URDM())
    { *out = TY_POLY; return 1; }
  /* Numeric#fdiv / Complex#fdiv on a boxed receiver: Complex when the
     receiver may hold one, or the argument may be one (Float#fdiv of a
     Complex is a Complex), Float otherwise. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && !has_blk &&
      sp_streq(name, "fdiv") && !UDR()) {
    TyKind at = infer_type(c, argv[0]);
    int cx_arg = at == TY_COMPLEX || (ty_is_untyped(at) && an_program_makes_complex(c, nt));
    *out = (an_program_makes_complex(c, nt) && (cx_arg || cls_fact_may_hold_builtin(c, recv, CORE_COMPLEX))) ? TY_POLY : TY_FLOAT;
    return 1;
  }
  /* Complex#real / #imaginary on a poly value (a Complex read out of a
     container): the component is int- or float-classed at runtime, so the
     static result is poly. Without this the call typed nil and the boxed
     result was discarded (#2882). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 &&
      (sp_streq(name, "real") || sp_streq(name, "imaginary") || sp_streq(name, "imag")) &&
      !URDM())
    { *out = TY_POLY; return 1; }
  /* Numeric#i, #arg/#angle/#phase, #rect/#rectangular/#polar on a poly value,
     unless a class of the program owns a method, reader or class method. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 &&
      (sp_streq(name, "i") || sp_streq(name, "arg") || sp_streq(name, "angle") ||
       sp_streq(name, "phase") || sp_streq(name, "rect") ||
       sp_streq(name, "rectangular") || sp_streq(name, "polar")) &&
      !poly_boxed_own_or_cmethod(c, id, name, argc)) {
    *out = (is_rectangular_alias(name) || sp_streq(name, "polar")) ? TY_POLY_ARRAY : TY_POLY;
    return 1;
  }
  /* poly.delete_prefix / #delete_suffix answer a String, like the zero-arg
     transforms beside them (#3436). */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && !has_blk &&
      (sp_streq(name, "delete_prefix") || sp_streq(name, "delete_suffix") ||
       sp_streq(name, "squeeze")) &&
      !UDR())
    { *out = TY_STRING; return 1; }
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && argc <= 8 && !has_blk &&
      (sp_streq(name, "strip") || sp_streq(name, "lstrip") || sp_streq(name, "rstrip")) &&
      !UDR())
    { *out = TY_STRING; return 1; }
  /* poly.pack(fmt): the emitter's sp_poly_pack answers a String whatever array
     kind the box holds. Untyped, the call was nil and the packed string was
     dropped. A user object as the format is left untyped, as the emitter
     leaves it to the user dispatch (#4319). */
  /* A block handed on to it (`to_a.pack(f, &blk)`) goes unused, as in CRuby. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 &&
      (!has_blk || nt_call_has_block_arg(nt, id)) &&
      sp_streq(name, "pack") && !UDR()) {
    TyKind fmt_t = infer_type(c, argv[0]);
    /* (a builtin's value of another class as the format, `pack(1)`, takes the String slot's conversion in
       sp_poly_pack, as the emitter writes it: still a String's call, typed so beside a method_missing's arm) */
    if (fmt_t == TY_STRING || fmt_t == TY_POLY || fmt_t == TY_UNKNOWN || !ty_is_object(fmt_t))
      { *out = TY_STRING; return 1; }
  }
  /* casecmp / casecmp? ignore a block, as CRuby does, and the emitter's
     sp_poly_casecmp arm takes the call with one as without: its answer is
     the same boxed value (typed bool under a block, it did not build) */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && has_blk &&
      is_casecmp_family(name) && !UDR()) { *out = TY_POLY; return 1; }
  /* so does slice, the boxed slice emitter taking it as without one */
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && sp_streq(name, "slice") && call_unused_block(c, id) >= 0 &&
      !UDR()) { *out = TY_POLY; return 1; }
  /* The String / Module / Class / Regexp / Integer static surface on a boxed
     receiver, where no user class owns or reads the name. */
  if (recv >= 0 && rt == TY_POLY && !has_blk && !UDR()) {
    if (argc == 0 && (sp_streq(name, "subclasses") || sp_streq(name, "allocate") ||
                      sp_streq(name, "keyword_init?") || sp_streq(name, "singleton_class?"))) {
      int ncc = 0;
      comp_cmethod_candidates(c, name, &ncc);
      if (ncc == 0) {
        *out = sp_streq(name, "subclasses") ? TY_POLY_ARRAY : sp_streq(name, "singleton_class?") ? TY_BOOL : TY_POLY;
        return 1;
      }
    }
    if (argc == 1 && is_casecmp_family(name)) { *out = TY_POLY; return 1; }
    /* promote mode: a String's #to_i, #hex or #oct past sp_int is a Bignum,
       as on a String receiver (infer_string_recv_call) */
    if (g_promote_mode && str_int_promotes(name, argc)) { *out = TY_POLY; return 1; }
    static const AnPolyRule AN_POLY_UDR_RULES[] = {
      { "ancestors",        0, 0,          0, TY_POLY_ARRAY },
      { "included_modules", 0, 0,          0, TY_POLY_ARRAY },
      { "superclass",       0, 0,          0, TY_CLASS      },
      { "hex",              0, 0,          0, TY_INT        },
      { "oct",              0, 0,          0, TY_INT        },
      { "squeeze",          0, 0,          0, TY_STRING     },
      { "byteindex",        1, 2,          0, TY_INT        },
      { "byterindex",       1, 2,          0, TY_INT        },
      { "partition",        1, 1,          0, TY_STR_ARRAY  },
      { "rpartition",       1, 1,          0, TY_STR_ARRAY  },
      { "tr_s",             2, 2,          0, TY_STRING     },
      { "crypt",            1, 1,          0, TY_STRING     },
      { "try_convert",      1, 1,          0, TY_POLY       },
      { "slice",            1, APR_AC_ANY, 0, TY_POLY       },
      { NULL, 0, 0, 0, TY_UNKNOWN }
    };
    static AnPolyRuleTable udr_tbl = { .rules = AN_POLY_UDR_RULES };
    const AnPolyRule *ur = an_poly_rule_find_h(c, &udr_tbl, name, nh, argc, argv, has_blk);
    if (ur) { *out = ur->ret; return 1; }
  }
  /* poly.gsub(pattern) / poly.gsub!(pattern) with no block: an Enumerator of
     the matches, as the typed String receiver's (infer_string_recv_call) */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && !has_blk &&
      (sp_streq(name, "gsub") || sp_streq(name, "gsub!")) &&
      !UDR())
    { *out = TY_ENUMERATOR; return 1; }
  /* The String value-form mutators on a boxed receiver answer the mutated
     string (NULL for the no-change bang contract), like the typed path. */
  if (recv >= 0 && rt == TY_POLY && !UDR()) {
    if (ty_str_bang_flags(name)) { *out = TY_STRING; return 1; }
  }
  /* The names Regexp alone owns, on a boxed receiver (#3961). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !has_blk &&
      !UDR()) {
    static const AnPolyRule AN_POLY_RE_RULES[] = {
      { "source",         0, 0, 0, TY_STRING        },
      { "options",        0, 0, 0, TY_INT           },
      { "casefold?",      0, 0, 0, TY_BOOL          },
      { "names",          0, 0, 0, TY_STR_ARRAY     },
      { "named_captures", 0, 0, 0, TY_STR_POLY_HASH },
      { NULL, 0, 0, 0, TY_UNKNOWN }
    };
    static AnPolyRuleTable re_tbl = { .rules = AN_POLY_RE_RULES };
    const AnPolyRule *rr = an_poly_rule_find_h(c, &re_tbl, name, nh, argc, argv, has_blk);
    if (rr) {
      /* (the emission's twin: a Class value the receiver may hold answers by
         its class method of the name, which the general dispatch arms also
         where a class of the program gives the name an instance arm) */
      if (poly_recv_cls_method_owns(c, id, name) ||
          (cplan_boxed_own_arm(c, name, argc) && cplan_boxed_cmethod(c, id, name))) {
        if (cls_fact_may_hold_builtin(c, recv, CORE_REGEXP)) { *out = TY_POLY; return 1; }
      } else {
        *out = rr->ret; return 1;
      }
    }
  }
  /* the match forms with a boxed operand answer what the typed ones do */
  int sri = (ty_is_string(rt)) ? comp_core_class(c, CORE_STRING) : -1;
  if (recv >= 0 && (argc == 1 || (argc == 2 && (sp_streq(name, "match") || sp_streq(name, "match?")))) &&
      !has_blk &&
      (rt == TY_POLY ? !UDR()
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
  /* The Integer / Bignum surface on a boxed value (#4665). */
  if (recv >= 0 && rt == TY_POLY && !has_blk && !UDR()) {
    static const AnPolyRule AN_POLY_INT_RULES[] = {
      { "digits",     0, 1, 0, TY_INT_ARRAY  },
      { "gcdlcm",     1, 1, 0, TY_POLY_ARRAY },
      { "bit_length", 0, 0, 0, TY_INT        },
      { "pred",       0, 0, 0, TY_POLY       },
      { "ceildiv",    1, 1, 0, TY_POLY       },
      { "gcd",        1, 1, 0, TY_POLY       },
      { "lcm",        1, 1, 0, TY_POLY       },
      { "pow",        1, 2, 0, TY_POLY       },
      { "allbits?",   1, 1, 0, TY_BOOL       },
      { "anybits?",   1, 1, 0, TY_BOOL       },
      { "nobits?",    1, 1, 0, TY_BOOL       },
      { NULL, 0, 0, 0, TY_UNKNOWN }
    };
    static AnPolyRuleTable int_tbl = { .rules = AN_POLY_INT_RULES };
    const AnPolyRule *ir = an_poly_rule_find_h(c, &int_tbl, name, nh, argc, argv, has_blk);
    if (ir) { *out = ir->ret; return 1; }
  }
  /* The Enumerable names a boxed receiver shares with Array: the emitter
     materializes the elements and re-dispatches, so the answer is the
     poly-array one. */
  if (recv >= 0 && rt == TY_POLY && !UDR()) {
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
  if (recv >= 0 && rt == TY_POLY && argc == 2 && !has_blk &&
      (sp_streq(name, "tr") ||
       ((is_substitution(name)) &&
        infer_type(c, argv[0]) == TY_STRING && infer_type(c, argv[1]) == TY_STRING)) &&
      !UDR())
    { *out = TY_STRING; return 1; }
  /* poly.sub / poly.gsub with a block: like the typed String receiver's block
     form, this always answers a String (the rebuilt receiver), whatever the
     boxed value's runtime tag turns out to be. Without a rule here the call
     fell through unresolved, and codegen's own poly gsub/sub arm only covers
     the two-argument (blockless) shape above -- so this stayed unresolved on
     both sides of the same gap. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && has_blk &&
      (is_substitution(name)) &&
      !UDR())
    { *out = TY_STRING; return 1; }
  /* poly.compact / poly.flatten: an Array read out of a container answers a
     generic Array either way (#3423). */
  if (recv >= 0 && rt == TY_POLY && !has_blk &&
      sp_streq(name, "flatten") &&
      (argc == 0 || (argc == 1 && infer_type(c, argv[0]) == TY_INT)) &&
      !UDR())
    { *out = TY_POLY_ARRAY; return 1; }
  /* #compact answers the receiver's own kind -- Hash#compact is a Hash -- and
     only the runtime value says which, so it rides boxed (#3449). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !has_blk &&
      sp_streq(name, "compact") && !UDR())
    { *out = TY_POLY; return 1; }
  /* poly.find_index/index/rindex { } : the matching element's index, or nil
     when the block never answers truthy -- so poly, not a bare int. Every
     sibling block name had a poly rule; this family had none, and the call
     fell through untyped to the unresolved-call raise (#3409). */
  /* The two-argument form is String's alone (a start offset for index, a stop
     for rindex); it answered nothing and raised (#4149). A block beside an
     argument is not used: the value form, block or not. */
  if (recv >= 0 && rt == TY_POLY &&
      (argc == 0 ? has_blk
                 : (argc == 1 ||
                    (argc == 2 && !sp_streq(name, "find_index")))) &&
      is_index_query(name) &&
      !UDR())
    { *out = TY_POLY; return 1; }
  /* difference / union / intersection on a poly value: the boxed result of
     the - | & fold codegen emits for an Array receiver */
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && is_named_set_operator(name) &&
      !UDR())
    { *out = TY_POLY; return 1; }
  /* String#chars on a poly value (a String read out of a container / pair):
     an array of single-char strings (#2909). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 &&
      (sp_streq(name, "chars") || sp_streq(name, "lines")) &&
      !has_blk) {
    if (UDR()) { *out = TY_POLY; return 1; }
    /* the String row of the name states this Array of Strings: record it */
    (void)an_bop_find(c, id, TY_STRING, name, 0, 0);
    *out = TY_STR_ARRAY; return 1;
  }
  /* lines(sep), lines(chomp: ...) and lines(sep, chomp: ...) on a poly
     value: the same Array of Strings the typed String answers */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "lines") && !has_blk &&
      poly_lines_args(c, argc, argv))
    { *out = UDR() ? TY_POLY : TY_STR_ARRAY; return 1; }
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "each_line") &&
      !has_blk && string_line_args(c, argc, argv)) {
    *out = UDR() ? TY_POLY : TY_ENUMERATOR;
    return 1;
  }
  /* A blockless grouping enumerator on a boxed Array -- an Array read out of a
     container -- materializes to the groups themselves, an Array of Arrays. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && !has_blk &&
      (sp_streq(name, "each_cons") || sp_streq(name, "each_slice") ||
       sp_streq(name, "combination") || sp_streq(name, "permutation")) &&
      !UDR())
    { *out = (is_each_window(name))
             ? TY_ENUMERATOR : TY_POLY_ARRAY; return 1; }   /* as the typed array answers */
  /* A blockless `each` / `each_entry` / `each_with_index` on a boxed receiver
     (an Array read out of a container, a block parameter) is an external
     Enumerator, exactly as it is for a typed receiver. Without a type it
     stayed unresolved and every chained method reported "for unknown" (#3584).
     `reverse_each` is the same Enumerator over the elements reversed, and
     stayed unresolved the same way. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !has_blk &&
      (is_each_walk(name) ||
       /* `v&.select` keeps the boxed answer, which holds the nil a nil
          receiver gives: an Enumerator slot reads it back as one. The
          builtin-only ask (an_builtin_answer) still wants the non-nil
          receiver's concrete Enumerator for the poly dispatch's default. */
       ((poly_blockless_enum_name(name) || poly_blockless_walk_enum_name(name) ||
         (an_blockless_bang_enum_name(name) && an_boxed_bang_enum(c, id))) &&
        (!nt_safe_nav(nt, id) || an_builtin_only_p()))) &&
      !UDR())
    { *out = TY_ENUMERATOR; return 1; }
  /* ...and a blockless find or detect, with its ifnone callable or not: the
     Enumerator a chained `.each { }` hands its block back to (`v.find(f).each
     { }` is `v.find(f) { }`); untyped, the chain was not taken, and the inner
     call, left for it, named a method no Array has */
  if (recv >= 0 && rt == TY_POLY && argc <= 1 && !has_blk && (sp_streq(name, "find") || sp_streq(name, "detect")) &&
      !nt_safe_nav(nt, id) && !UDR())
    { *out = TY_ENUMERATOR; return 1; }
  /* A blockless each_char / each_byte / each_codepoint on the same
     boxed String is CRuby's Enumerator; spinel materializes the elements, so
     it answers exactly what chars / lines / bytes do. Without this the
     enumerator stayed untyped and reduce/to_a/sum on it all failed. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !has_blk &&
      is_str_each_iter(name) && !sp_streq(name, "each_line") && !UDR()) {
    if (poly_str_iter_enum(c, id)) { *out = TY_ENUMERATOR; return 1; }
    /* an IO's codepoints are an Enumerator over the stream, a String's an Array */
    if (poly_io_codepoint_enum(c, id)) { *out = TY_POLY; return 1; }
    if (is_byte_codepoint_each(name)) { *out = TY_INT_ARRAY; return 1; }
    { *out = TY_STR_ARRAY; return 1; }
  }
  /* A boxed String line call returns the box it traversed. */
  if (recv >= 0 && rt == TY_POLY && is_str_line_method(name) &&
      has_blk && nt_kind(nt, blk) == NK_BlockNode &&
      (argc == 0 || poly_lines_args(c, argc, argv)) && string_line_args(c, argc, argv) &&
      !UDR()) {
    infer_boxed_iter_param(c, blk, TY_STRING);
    *out = TY_POLY;
    return 1;
  }
  /* A boxed String split call with a block yields each piece and returns the
     box it traversed (iter_boxed_str_block_arm), or the piece array when a
     block argument is nil. */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "split") && argc <= 2 &&
      has_blk && !UDR()) {
    if (nt_kind(nt, blk) == NK_BlockNode) infer_boxed_iter_param(c, blk, TY_STRING);
    *out = TY_POLY;
    return 1;
  }
  /* poly.each_char { |c| } / each_line { |l| }: the block param is a String
     (one char, one line) and the call answers the receiver's string, as
     String#each_char answers self (#3402). */
  if (recv >= 0 && rt == TY_POLY &&
      (argc == 0 || (sp_streq(name, "each_line") && poly_lines_args(c, argc, argv))) &&
      (sp_streq(name, "each_char") || sp_streq(name, "each_line")) &&
      has_blk && !UDR() &&
      !an_user_defines_or_reads(c, sp_streq(name, "each_char") ? "chars" : "lines")) {
    infer_boxed_iter_param(c, blk, TY_STRING);
    /* the receiver, which may be a boxed IO where the program makes one */
    { *out = sp_streq(name, "each_char") && an_program_makes_io(c) ? TY_POLY : TY_STRING; return 1; }
  }
  if (recv >= 0 && rt == TY_POLY && argc == 0 && is_byte_codepoint_each(name) &&
      has_blk && !UDR()) {
    infer_boxed_iter_param(c, blk, TY_INT);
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
      !has_blk)
    { int user = an_user_ret_disagrees(c, id, name, TY_BOOL) ||
                 (!cplan_builtin_call(c, id) && cls_fact_may_ostruct(c, recv));
      *out = user ? TY_POLY : TY_BOOL; return 1; }
  /* poly.merge(other) { |k, old, new| } -- a Hash reached through a container.
     The conflict-block form builds the same general boxed-key/value hash the
     blockless one does; without a type it stayed unresolved. */
  /* a user class's merge can only be the target of a boxed receiver: a
     typed Hash takes this whatever the program defines */
  if (recv >= 0 && sp_streq(name, "merge") && has_blk &&
      ((rt == TY_POLY && argc >= 1 && !an_user_defines_or_reads(c, "merge")) ||
       (ty_is_hash(rt) && argc == 1)))
    { *out = TY_POLY_POLY_HASH; return 1; }   /* the conflict block decides each value */
  /* `x.to_json` -- CRuby's json defines it on every core class. A user class
     that defines its own wins (the dispatch below sees it); everything else
     serializes through the generator, exactly as JSON.generate(x) does. */
  /* A boxed receiver is included: the generator handles whatever it holds, and
     a user class's own #to_json still wins through the runtime hook. Excluding
     it left `JSON.parse(s).to_json` unresolved (#4385). */
  if (recv >= 0 && sp_streq(name, "to_json") && (!has_blk || json_to_json_drops_block(c, id)) &&
      sp_feature_required("json") && rt != TY_UNKNOWN &&
      (!ty_is_object(rt) ||
       (ty_object_class(rt) >= 0 &&
        call_target(c, id, ty_object_class(rt), "to_json", CT_METHODS, NULL) < 0)))
    { *out = TY_STRING; return 1; }

  /* poly.scan(re): a String read out of a container. Same shape as the
     rt==TY_STRING rule -- captures give an array of arrays (#3368). */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && sp_streq(name, "scan") &&
      !has_blk && !UDR()) {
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
      has_blk && !UDR())
    { *out = TY_STRING; return 1; }
  /* Array#find / #detect over a poly value that is an array at runtime (an
     inner array read out of a poly container): the matched element (or nil) is
     boxed, so the result is poly (#2904). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 &&
      (is_find_alias(name)) &&
      has_blk && !URDM())
    { *out = TY_POLY; return 1; }
  /* exception accessors on a poly receiver (an exception rescued into a
     union-typed local) delegate at runtime; message and its renderings are
     Strings, the rest carry boxed values (#3120, #3122). */
  int kw_only = is_exception_full_message(name) && argc == 1 &&
                nt_kind(nt, argv[0]) == NK_KeywordHashNode;
  if (recv >= 0 && rt == TY_POLY && (argc == 0 || kw_only) && !has_blk &&
      !URDM() &&
      (sp_streq(name, "message") || sp_streq(name, "result") ||
       sp_streq(name, "errno") || sp_streq(name, "error_code") ||
       sp_streq(name, "line") || sp_streq(name, "column") ||
       is_enc_error_reader(name) ||
       sp_streq(name, "key") || sp_streq(name, "receiver") || sp_streq(name, "matchee") ||
       sp_streq(name, "backtrace") || sp_streq(name, "cause") ||
       sp_streq(name, "full_message") || sp_streq(name, "detailed_message") || exc_own_acc(c, name) ||
       (an_exc_um_reentry(id) && exc_um_only_acc(name))))
    { *out = (sp_streq(name, "message") && !exc_has_nonstring_msg_override(c)) ||
             is_exception_full_message(name) ? TY_STRING : TY_POLY;
      return 1; }
  /* Time / Proc#arity surface on a boxed receiver (#3162, #4109). */
  if (recv >= 0 && rt == TY_POLY && !has_blk && !URDM()) {
    if (!UDR()) {
      static const AnPolyRule AN_POLY_TIME_UDR_RULES[] = {
        { "arity",      0, 0, 0,             TY_INT    }, { "year",       0, 0, 0,             TY_INT    },
        { "mon",        0, 0, 0,             TY_INT    }, { "month",      0, 0, 0,             TY_INT    },
        { "mday",       0, 0, 0,             TY_INT    }, { "hour",       0, 0, 0,             TY_INT    },
        { "sec",        0, 0, 0,             TY_INT    }, { "wday",       0, 0, 0,             TY_INT    },
        { "yday",       0, 0, 0,             TY_INT    }, { "tv_sec",     0, 0, 0,             TY_INT    },
        { "tv_usec",    0, 0, 0,             TY_INT    }, { "usec",       0, 0, 0,             TY_INT    },
        { "tv_nsec",    0, 0, 0,             TY_INT    }, { "nsec",       0, 0, 0,             TY_INT    },
        { "utc_offset", 0, 0, 0,             TY_INT    }, { "gmt_offset", 0, 0, 0,             TY_INT    },
        { "gmtoff",     0, 0, 0,             TY_INT    },
        { "utc?",       0, 0, 0,             TY_BOOL   }, { "gmt?",       0, 0, 0,             TY_BOOL   },
        { "dst?",       0, 0, 0,             TY_BOOL   }, { "isdst",      0, 0, 0,             TY_BOOL   },
        { "sunday?",    0, 0, 0,             TY_BOOL   }, { "monday?",    0, 0, 0,             TY_BOOL   },
        { "tuesday?",   0, 0, 0,             TY_BOOL   }, { "wednesday?", 0, 0, 0,             TY_BOOL   },
        { "thursday?",  0, 0, 0,             TY_BOOL   }, { "friday?",    0, 0, 0,             TY_BOOL   },
        { "saturday?",  0, 0, 0,             TY_BOOL   },
        { "zone",       0, 0, 0,             TY_STRING }, { "asctime",    0, 0, 0,             TY_STRING },
        { "ctime",      0, 0, 0,             TY_STRING }, { "subsec",     0, 0, 0,             TY_POLY   },
        { "iso8601",    0, 0, APR_FEAT_TIME, TY_STRING }, { "xmlschema",  0, 0, APR_FEAT_TIME, TY_STRING },
        { "httpdate",   0, 0, APR_FEAT_TIME, TY_STRING }, { "rfc2822",    0, 0, APR_FEAT_TIME, TY_STRING },
        { "rfc822",     0, 0, APR_FEAT_TIME, TY_STRING }, { "_dump",      0, 1, 0,             TY_STRING },
        { NULL, 0, 0, 0, TY_UNKNOWN }
      };
      static AnPolyRuleTable time_udr_tbl = { .rules = AN_POLY_TIME_UDR_RULES };
      const AnPolyRule *tr = an_poly_rule_find_h(c, &time_udr_tbl, name, nh, argc, argv, has_blk);
      if (tr) { *out = tr->ret; return 1; }
    }
    static const AnPolyRule AN_POLY_PRE_OSTRUCT_RULES[] = {
      { "utc",             0, 0,          0,             TY_POLY           },
      { "gmtime",          0, 0,          0,             TY_POLY           },
      { "getutc",          0, 0,          0,             TY_POLY           },
      { "getgm",           0, 0,          0,             TY_POLY           },
      { "round",           0, 0,          0,             TY_POLY           },
      { "localtime",       0, 1,          0,             TY_POLY           },
      { "getlocal",        0, 1,          0,             TY_POLY           },
      { "iso8601",         1, 1,          APR_FEAT_TIME, TY_STRING         },
      { "xmlschema",       1, 1,          APR_FEAT_TIME, TY_STRING         },
      { "to_hash",         0, 0,          0,             TY_POLY           },
      { "to_a",            0, 0,          0,             TY_POLY_ARRAY     },
      { "uniq",            0, 0,          0,             TY_POLY_ARRAY     },
      { "split",           0, 2,          0,             TY_STR_ARRAY      },
      { "each_index",      0, 0,          0,             TY_ENUMERATOR     },
      { "each_with_index", 0, 0,          0,             TY_ENUMERATOR     },
      { "merge",           1, APR_AC_ANY, 0,             TY_POLY_POLY_HASH },
      { NULL, 0, 0, 0, TY_UNKNOWN }
    };
    static AnPolyRuleTable pre_os_tbl = { .rules = AN_POLY_PRE_OSTRUCT_RULES };
    const AnPolyRule *pr = an_poly_rule_find_h(c, &pre_os_tbl, name, nh, argc, argv, has_blk);
    if (pr) { *out = pr->ret; return 1; }
  }
  /* merge!/update with a block on a poly value: the receiver, boxed */
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && has_blk &&
      !URDM() && is_hash_merge_bang(name))
    { *out = TY_POLY; return 1; }
  /* Enumerable#entries on a poly value: its element array (sp_poly_entries). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && sp_streq(name, "entries") &&
      !URDM() &&
      !((nt_str(nt, id, "dyn_name") || nt_int(nt, id, "dyn_arm", 0)) && an_user_defines_or_reads(c, "method_missing"))) {
    int ee = has_blk && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
    if (!has_blk || nt_kind(nt, blk) == NK_BlockNode ||
        (nt_kind(nt, blk) == NK_BlockArgumentNode && (ee < 0 || nt_kind(nt, ee) == NK_LocalVariableReadNode)))
      { *out = TY_POLY_ARRAY; return 1; }
  }
  /* The builtins' names an OpenStruct reads as a member (ostruct_member_name). */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !has_blk &&
      ostruct_member_name(name) && cls_fact_may_ostruct(c, recv)) {
    const BuiltinOp *op = an_bop_find(c, id, TY_POLY, name, 0, 0);
    if (!(op && op->emit == BOPE_TEMPLATE && op->result != TY_POLY)) { *out = TY_POLY; return 1; }
  }
  /* Collection / String / Symbol boxed surface after OpenStruct check. */
  if (recv >= 0 && rt == TY_POLY && !URDM()) {
    static const AnPolyRule AN_POLY_POST_OSTRUCT_RULES[] = {
      { "clear",       0, 0,          APR_NO_BLOCK, TY_POLY       },
      { "bytesplice",  3, 3,          APR_NO_BLOCK, TY_POLY       },
      { "replace",     1, APR_AC_ANY, 0,            TY_POLY       },
      { "prepend",     1, APR_AC_ANY, APR_NO_BLOCK, TY_POLY       },
      { "concat",      1, APR_AC_ANY, APR_NO_BLOCK, TY_POLY       },
      { "delete_at",   1, 1,          APR_NO_BLOCK, TY_POLY       },
      { "pop",         0, 0,          APR_NO_BLOCK, TY_POLY       },
      { "shift",       0, 0,          APR_NO_BLOCK, TY_POLY       },
      { "insert",      1, APR_AC_ANY, APR_NO_BLOCK, TY_POLY       },
      { "to_sym",      0, 0,          APR_NO_BLOCK, TY_SYMBOL     },
      { "intern",      0, 0,          APR_NO_BLOCK, TY_SYMBOL     },
      { "reduce",      0, 1,          APR_REQ_BLOCK, TY_POLY      },
      { "inject",      0, 1,          APR_REQ_BLOCK, TY_POLY      },
      { "start_with?", 1, 1,          APR_NO_BLOCK, TY_BOOL       },
      { "end_with?",   1, 1,          APR_NO_BLOCK, TY_BOOL       },
      { "sort",        0, 0,          0,            TY_POLY_ARRAY },
      { "min",         0, 0,          APR_REQ_BLOCK, TY_POLY      },
      { "max",         0, 0,          APR_REQ_BLOCK, TY_POLY      },
      { NULL, 0, 0, 0, TY_UNKNOWN }
    };
    static AnPolyRuleTable post_os_tbl = { .rules = AN_POLY_POST_OSTRUCT_RULES };
    const AnPolyRule *pr2 = an_poly_rule_find_h(c, &post_os_tbl, name, nh, argc, argv, has_blk);
    if (pr2) { *out = pr2->ret; return 1; }
  }
  /* Time accessors on a poly value (#3311), declined when any class exposes a
     reader of the name (e.g. Struct member `day`, #3239): the call is that
     reader's then. The builtin's own answer (an_builtin_answer, which a
     dispatch's default arm asks for a Time beside the reader's class) is the
     Integer still. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && !has_blk &&
      !URDM() &&
      (sp_streq(name, "year") || sp_streq(name, "mon") || sp_streq(name, "month") ||
       sp_streq(name, "mday") || sp_streq(name, "day") || sp_streq(name, "hour") ||
       sp_streq(name, "sec") || sp_streq(name, "wday") || sp_streq(name, "yday"))) {
    if (an_builtin_only_p() || !comp_name_reader_any(c, name)) { *out = TY_INT; return 1; }
  }
  /* Data#with on a poly value (a Data read out of a container) returns a new
     Data instance, boxed poly (#2890). */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && sp_streq(name, "with") &&
      nt_kind(nt, argv[0]) == NK_KeywordHashNode &&
      !URDM())
    { *out = TY_POLY; return 1; }
  /* poly.new(args): instantiating a Class value read out of a container yields
     a fresh object, boxed poly (#2888). */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "new") &&
      !URDM()) {
    /* (whatever the block: each class's `&blk` takes it, a yielding initialize a literal spliced into its arm or a
       `&pr` through its proc form, and a class that can take neither has an arm of its own that raises
       (codegen's ctor_block_arm_refused). A yielding initialize anywhere in the program left the call untyped,
       and its object was read as nil where the receiver held another class.) */
    *out = TY_POLY;
    return 1;
  }
#undef UDR
#undef URDM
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
