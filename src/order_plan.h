/* order_plan.h -- the operand-order record (#11506).

   Ruby evaluates an operand list (a call's receiver and arguments, an
   interpolation's parts, a literal's elements) left to right, and a C
   expression over them promises no order. Which operands have to be
   evaluated ahead, in their Ruby place, is one decision per list, made
   here once from settled facts (order_plan.c). */
#ifndef ORDER_PLAN_H
#define ORDER_PLAN_H

#include "compiler.h"

/* A call with keywords, one splat and only plain keywords reads the splat after the positionals that follow it. */
int call_reads_splat_late(Compiler *c, const int *argv, int argc, int kwh);

/* What a walk of "runs no code" asks beside the node's own shape
   (order_pure_walk): `ran`, when set, answers a node that already ran into
   a temp, which reads that temp whatever its shape (emission's bindings,
   view_ran_first). The record asks `code` instead. */
typedef struct {
  int (*ran)(int node);
  /* when set, a node's answer once found (1 runs no code, 2 runs code),
     per node below memo_n: only for a walk without emission bindings */
  unsigned char *memo;
  int memo_n;
  /* when set, the record's question, whether code of the program runs or
     an effect happens: an operand that only reads or builds a value runs
     none -- a global's read, a constant's read with no effect
     (an_const_read_effect), a frozen literal standing alone
     (repr_frozen_literal_alone), a block or a lambda literal (its body
     runs when called, and that call is code) */
  int code;
  /* when set, an index read of an Array is left out too: a store to an
     element ahead of the read could change what it reads (a key the
     header cache's joint guard computes ahead of the stores before it) */
  int no_elems;
} OrderWalk;

/* Does evaluating the subtree at `id` run no code and store nothing --
   reads of variables and literals, scalar arithmetic, typed-array index
   reads and plain field reads, all the way down? A whitelist, so anything
   it does not name runs code. */
int order_pure_walk(Compiler *c, int id, const OrderWalk *w);

/* Does call `id` itself run no code of the program's, whatever its
   operands do: a builtin operator over scalars, an index read of a typed
   Array by an Integer (`@ref[addr & 3]`), an index read of a boxed value
   by a value whose methods run no code, in a program with no `[]` of its
   own and no Hash default block (`@bg_pattern_lut[@bg_pattern]`), a plain
   field read (`m.cols`), or a reader every class of a boxed receiver
   answers by an attr_reader (`node.name`, #10252)? A builtin handed one of
   the program's objects can call back into it, so any other call may. */
int order_call_runs_no_code(Compiler *c, int id);

/* ---- the list layer: an owner's operands in Ruby's order, no storage ----
   A call's (`[]=` and `o.x = v` too), super's and yield's: the receiver,
   then each argument, a keyword hash's keys and values one by one, a splat
   in place, the block-pass expression last; an interpolation's embedded
   parts; an Array literal's elements; a Hash literal's keys and values.
   An index op-write's receiver and keys, then its right-hand side (the slot
   read precedes that operand). Logical index writes and multiple assignment
   are not listed yet. */
typedef enum { OPL_CALL, OPL_SUPER, OPL_YIELD, OPL_INTERP, OPL_ARRAY, OPL_HASH, OPL_INDEX_OP_WRITE } OpListKind;
typedef enum { OPG_AT_CALL,      /* the guards run after every operand */
               OPG_AFTER_RECV    /* `&.`: the nil test runs after the receiver */
} OpGuard;
typedef struct {
  unsigned char kind, guard;
  int n, cap;
  int *node;
} OpList;

/* ---- the record ----
   One row per list whose answer is not "nothing bound": where each operand
   is evaluated, not the form it is held in (Repr's, from OPF_ACROSS). */
typedef enum { OPA_INLINE,   /* read where the consumer puts it, after every AHEAD operand */
               OPA_AHEAD,    /* runs code: evaluated in its Ruby place, ahead of the consumer */
               OPA_HOLD,     /* a read a later AHEAD operand may change: taken in its place */
               OPA_EFFECT    /* evaluated for its effect, its value not read */
} OpAt;
enum { OPF_CODE   = 1,       /* the operand runs code (order_runs_code) */
       OPF_ACROSS = 2 };     /* an AHEAD operand runs after it, before its consumer */
typedef struct { int node; unsigned char at, flags; int by; } OpSlot;   /* by: the operand index that made it HOLD, or -1 */
typedef struct { int owner; unsigned char kind, guard, steps; int first, n; } OpOrder;   /* its slots: first..first+n */

/* The analysis phase operand_order (analyze.c): the rows of every list in
   the program's tree (the file roots and each scope's def and body), into
   c->order. After the last type change, before the String marks; nothing
   it reads is written after it before the seal. */
void order_facts_build(Compiler *c);
void order_facts_free(Compiler *c);
/* Does the subtree run code or have an effect (the walk, asking neither of
   emission's questions)? From the phase's column. */
int order_runs_code(Compiler *c, int node);
/* Can evaluating the subtree at `node` store into an ivar, a class variable or a global, or run a method of the
   program's, whether the program names the call or not (an interpolation's to_s, a case's ===, a splat's to_a, an
   index's to_int)? What can change what a read of one of them answers, or drop what only it holds; a local's write is
   not one. From the phase's column (the OS_REASSIGN and OS_IMPL bits of order_sum); yes without the record or for a node it never saw. */
int order_may_drop_state(Compiler *c, int node);
/* The row of `owner`, or NULL: nothing is bound (every operand a pure read,
   or one code operand last beside immutable values), or the phase did not
   see the list (op_order_visited). */
const OpOrder *op_order_of(const Compiler *c, int owner);
/* Did the phase decide owner's list: 1 when it has a row or nothing is
   bound; 0 for a node out of the tree or made after the phase, of which
   the record knows nothing. */
int op_order_visited(const Compiler *c, int owner);
/* The slot of `node` in owner's row, or NULL. */
const OpSlot *op_slot_of(const Compiler *c, int owner, int node);

/* --dump-order (1; 2 with =all, the lists that have no row too) */
extern int g_dump_order;
/* --dump-order: one sorted line per row, taken once the analysis is final */
char *order_dump(Compiler *c);

/* A builtin reading a value of kind t runs no program code (numbers, Strings,
   Symbols, their ranges and typed Arrays). */
int ty_runs_no_code(TyKind t);
/* Can evaluating node / subtree store into an ivar, class variable or global,
   or run Ruby code it does not show? */
int node_may_reassign_state(Compiler *c, int id);
int subtree_may_reassign_state(Compiler *c, int id);
/* Builtin scalar operator predicates shared by ordering and codegen. */
int call_is_scalar_op(Compiler *c, int id);
int scalar_op_over_scalars(Compiler *c, int id);
int scalar_op_over_numbers(Compiler *c, int id);
int scalar_op_runs_no_code(Compiler *c, int id);
/* Can evaluating the subtree run a proc or block of the program's? A
   yield, a super, a block, a call of a method the program defines (or of a
   name it defines on any class), and a builtin handed anything but numbers,
   Strings, Symbols, their ranges and typed Arrays can; a builtin over those
   alone, with no block, cannot: `total + i.to_s`. */
int subtree_may_run_proc(Compiler *c, int id);
/* IO::Buffer binding and inline read shape, shared with codegen header cache. */
int order_iob_binding(Compiler *c, int id, TyKind t, const char *nm, int argc);
int order_iob_read_base(Compiler *c, int id, int *off_out);
int builtin_pure_read_shape(Compiler *c, int id);
int builtin_read_runs_no_code(Compiler *c, int id);

#endif
