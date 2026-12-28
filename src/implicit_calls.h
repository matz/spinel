/* implicit_calls.h -- the methods CRuby calls that the program does not name.

   Two tables say which: src/implied_calls.inc (what a node's syntax calls: the
   to_s of an interpolation, the each of a `for`, the inherited of a class
   header; nt_implied_calls) and src/builtin_callbacks.inc (what a builtin
   calls back on the values it is handed: sort asks its elements for <=>;
   bop_name_callbacks). This module reads both for the passes that ask "may
   this method run?" (reachability, which keeps a method CRuby calls back once
   a node that makes the call can run).

   A call has the name CRuby sends, the operand that receives it and, for a
   builtin's callback, the role the operand is handed over in (BCR_*). Nothing
   here decides what a pass does with a call. */
#ifndef SPINEL_IMPLICIT_CALLS_H
#define SPINEL_IMPLICIT_CALLS_H

#include <stdio.h>
#include "compiler.h"
#include "analyze_internal.h"
#include "implied_calls.h"
#include "builtin_ops.h"

/* ic_node_calls's answer for a call of a core name the builtin table does not
   cover: it may call anything */
#define IC_ANY (-1)

typedef struct IcCall {
  const char *name;
  int operand;         /* a syntax row: the node whose value receives the call,
                          or an NTI_ code. A builtin's callback: the call node,
                          whose receiver, arguments and block `role` picks */
  unsigned short role; /* 0 for a syntax row, else one BCR_ bit */
  unsigned char recv;  /* 1: `operand` is the receiver itself (the callbacks of an
                          implied call), not a call node */
  const char *target;  /* a syntax row's conversion: the builtin class whose values
                          it leaves as they are, receiving no call
                          (implied_calls.yml `conversions`); NULL for none */
  unsigned char side;  /* a planned syntax row's NTS_ sides (call_node_implied_names):
                          an instance, a class object or both receive the call */
} IcCall;

/* What node `id` makes CRuby call without naming it: its kind's rows, and for a
   call the callbacks of the builtin of its name (an implied call of a core
   name takes the callbacks of its operand's elements and its own as well). Out
   to out[0..max), their number answered (more than max when it was short);
   IC_ANY for a call of a core name the table does not cover; none for a call
   that runs no builtin (ic_node_runs_builtin). */
int ic_node_calls(Compiler *c, int id, IcCall *out, int max);

/* Does node `id` run the builtin whose callbacks it lists: any node but a call,
   or a super, that runs a method of the program's, which runs no builtin and
   so none of its callbacks? A == whose method a class below passes over for
   Comparable's (cplan_eq_by_comparable_below) runs that too, and its <=>.
   Typed runs only say no; before them
   every call may run its builtin. The one answer the readers of a node's
   implied calls ask: reachability, the unread returns, the operand order, the
   call plan's implied calls and the version entries they ask. */
int ic_node_runs_builtin(Compiler *c, int id);

/* Whether node `id` makes CRuby call `name`: one of its syntax rows, or a
   callback of its call's builtin whether or not the program defines it
   (ic_node_calls keeps only the defined ones), or for a call of a core name
   the table does not cover, any name CRuby calls on that side (class_side as
   for ic_core_callback). The question of a reader that attributes a read of
   `name` to the node. */
int ic_node_calls_name(Compiler *c, int id, const char *name, int class_side);

/* The node whose implied call an operand receives: the call, super, yield or
   when that node `op` is an argument, the receiver or a condition of,
   through the argument list, parentheses, a keyword hash and its pairs, the
   interpolation `#{op}` it is the value of, or the `in` clause or pattern it
   is a pattern of (a hash pattern's through its pairs, a guarded clause's
   through the guard, nt_unguarded_pattern); op itself where it
   is none of these. The node a reader of the operand's conversion
   asks the plan at (cplan_implied_target), and the node the method table
   check tests a read under the operand against. */
int ic_operand_host(Compiler *c, int op);

/* Whether a node that node `id` holds directly (a child, or an element of an
   array field) has a syntax row named `name`: an interpolation's to_s on its
   part, a case's === on its when. Not the callbacks of a child call's builtin. */
int ic_held_rows_name(Compiler *c, int id, const char *name);

/* Whether CRuby calls a method `name` on a program's object it is handed
   (class_side 0: a method of the object's class) or on a class object it is
   handed (class_side 1: a singleton method), from some builtin or, for an
   object, from some syntax. A name only the table names, whatever node or
   builtin makes the call: for the passes that ask before knowing which. */
int ic_core_callback(const char *name, int class_side);

/* Whether the operand that receives the call may hold an object of the
   program's. Before inference, or when the types do not settle it, yes. */
int ic_operand_may_hold(Compiler *c, const IcCall *k);

/* Does node `id` itself make CRuby call a method the program defines,
   without the program naming the call (an interpolation's to_s, `&obj`'s
   to_proc, a splat's to_a, a builtin's callback), on a value that may be
   one of the program's objects (ic_operand_may_hold)? Such a call may run
   any of the program's methods. A call that runs no builtin
   (ic_node_runs_builtin) makes none of these calls. Its operands
   are not asked: the operand-order record walks them (order_sum). */
int ic_node_may_call_program(Compiler *c, int id);

/* May a call of method mi ask == of an object of the program's before it
   returns: by name, through a builtin (Kernel's <=>, !=, an Array's include?, a
   `when`), in a method it calls, its super or an initialize a builtin runs for
   it, or in code a value carries (a stored Proc, a Hash's default block)? Asked
   once the types settle. Each method's text is read once, so the answers for
   all methods together take time linear in the program. */
int ic_method_asks_eq(Compiler *c, int mi);

/* The node of the value a block answers: the last statement of its body, -1
   for an empty one */
int ic_block_value(const NodeTable *nt, int blk);


/* Does program-method call `id` hand an object to a String parameter, which converts it through #to_str? */
int ic_call_converts_to_str(Compiler *c, int id);

/* Additional callbacks of builtin/helper name `name` not present in
   bop_name_callbacks (compiler helpers, ENV/Queue/Socket conversions, and
   oracle-probe omissions). Writes up to `cap` names into `out` and returns
   the count. */
int ic_extra_callbacks(const char *name, const char **out, int cap);

/* the text --dump-implicit gives for a call of node `id` */
void ic_cause(Compiler *c, int node, const IcCall *k, char *buf, size_t n);

/* ---- the run's state (Compiler.ic) ---- */

typedef struct { char *name, *cause; int scope; } IcMark;
typedef struct { char *name, *cause; } IcLive;
typedef struct { int from, next; } IcCaller;
struct IcState {
  int typed;           /* the run's types are settled (1 or 2), else 0 */
  int scope;           /* the scope being collected */
  ANameHash class_only;/* the names only plain classes' methods hold (cr_class_only_names) */
  ANameHash defined;   /* the names some scope or alias defines, or a method_missing answers for a conversion */
  ANameHash cext;      /* the names of the methods a C extension defines: a call of one hands its values to C code */
  int has_cext;        /* the program loads a C extension */
  int obj_range;       /* some value is a Range of objects (TY_OBJ_RANGE), typed run only */
  int obj_coll;        /* some value is an Array or a Hash whose elements may be objects, typed run only */
  unsigned char *plain;/* per class: 0 not asked, 1 not plain, 2 plain (comp_plain_class) */
  /* ic_method_asks_eq: what is known of each method, and its callers met so
     far (a list in eq_calls, by its place there plus 1); the methods in the
     order their texts are read, and in the order they were found to ask */
  unsigned char *eq;
  int *eq_callers, *eq_read, *eq_ask;
  IcCaller *eq_calls;
  int neq_calls, capeq_calls, neq_read, eq_read_at, neq_ask, eq_ask_at;
  int eq_core;         /* the program gives a core class or a class object an == or a <=> of its own */
  /* --dump-implicit alone: what each scope's nodes call, and the calls of
     the reachable scopes, one per name */
  IcMark *marks;
  int nmarks, capmarks;
  IcLive *live;
  int nlive, caplive;
  ANameHash live_set;
};

/* start a reachability run: forget the last one's, with the types settled or not */
void ic_begin(Compiler *c, int typed);
/* the scope whose nodes the walk is collecting the calls of */
void ic_scope(Compiler *c, int scope);
/* Is `name` defined by some scope or alias? A call of a name nothing defines
   keeps nothing alive. */
int ic_defined(const Compiler *c, const char *name);
/* The current scope has a node that calls `name`; `cause` is a short text for
   --dump-implicit, which alone keeps it. A name of "*" is a call the builtin
   table does not cover. */
void ic_record(Compiler *c, const char *name, const char *cause);
/* the walk is over: the names of the scopes it reached are live (--dump-implicit) */
void ic_end(Compiler *c);
void ic_free(Compiler *c);

/* --dump-implicit: each live implicit name with a cause, and each reachable def
   of the program's own file */
void ic_dump(Compiler *c, FILE *out);
extern int g_dump_implicit;

#endif
