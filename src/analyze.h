/* Whole-program type inference (the analyzer pass).
 *
 * Populates the per-node type cache and the local-variable type table in
 * the Compiler. Mirrors the legacy analyzer's role but shares state with
 * codegen in memory instead of via an IR file. infer_type is also the
 * type query codegen uses (through the cache it fills here).
 */
#ifndef SPINEL_ANALYZE_H
#define SPINEL_ANALYZE_H

#include "compiler.h"

#define SP_RUBY_VERSION "4.0.10"

/* Does method n run its block once for each element: each, map, select, reduce and the like? */
int iter_elem_block_method(const char *n);

/* Block forwarding and emission use the same constructor cycle marks. */
int proc_form_source(Compiler *c, int s);
int ctor_site_on_cycle(Compiler *c, int id, int initm);

/* Resolve a literal Struct dig to its final member, or -1 for a runtime
   step. On success owner names the leaf's class. path, if supplied, takes
   the member index for each of the count keys. */
int struct_dig_member(Compiler *c, ClassInfo **owner, const int *keys, int count, int *path);

/* The item projection in the compiler's Enumerable definition. */
int an_builtin_enum_item_call(const NodeTable *nt, int id);

/* Whether a boxed ivar setter's receiver can hold class k; an unproved
   receiver conservatively reaches every class. Shared by layout/emission. */
int poly_ivar_set_reaches(Compiler *c, int call, int k);
/* The classes the boxed receiver of call `call` can be an instance of, *n
   of them, or NULL when the analysis cannot bound them (analyze_scope.c) */
/* Kernel#String uses its argument as the conversion's implicit receiver. */
const int *poly_recv_classes(Compiler *c, int call, int *n);
/* Does an instantiated class of the program that the boxed receiver of `call`
   can be (any, when the walk does not bound it) define a method `name`? */
int poly_recv_defines(Compiler *c, int call, const char *name);
/* May the receiver of poly call `call` be an instance of class k: the classes the analysis bounds it to, or any class
   where it does not (poly_recv_classes); a reopened builtin always may be */
int poly_recv_may_be(Compiler *c, int call, int k);
/* Does a method of the program answer the call `call` (the builtin reflection
   it names, a program's method of that name in its receiver's class chain)? A
   boxed receiver is asked by the classes it can be, a typed one by the call
   plan's targets. */
int call_reaches_program_method(Compiler *c, int call);
/* The classes and modules the same receiver can be ITSELF, as a value (a
   constant naming one, `{b: Integer}`), marked in a set over the class
   table, or NULL when the walk cannot bound the receiver's values. A mark
   holds CV_SITE where a Class.new site's value is the class (the site's
   one class, or one made at run time keyed by it), CV_VALUE for any other
   way. */
enum { CV_VALUE = 1, CV_SITE = 2 };
const char *poly_recv_class_values(Compiler *c, int call);
/* The builtin classes' ids (builtin_class_id) among the class values poly_recv_class_values bounds, *n of them (none
   where it bounds none); valid until the next query */
const int *poly_recv_builtin_class_values(Compiler *c, int call, int *n);
/* Can the Class value at node recv reach a method on class k, by the
   class facts alone? Includes subclasses and universal class methods. */
int cls_value_reaches(Compiler *c, int recv, int k);
/* Can a class method of class k be reached through that receiver: k is a
   class every class value answers for (Class, Module, ...), or one of
   the receiver's Class values is k or under it; 1 when the walk cannot
   bound them. Shared by the dispatch's arms and the call's type. */
int poly_cls_value_reaches(Compiler *c, int call, int k);
/* Is the class-value arm for class method kmi of class k left out of boxed
   call `call`: a module's own `def self.x` when no box can hold the module
   or none reaches the method, or a later singleton def when the boxed
   capture inherited a root. The dispatch (poly_cls_value_cands) and the
   call's type (an_class_concrete) both ask it, so they take the same arms. */
int poly_cls_arm_left_out(Compiler *c, int call, int k, int kmi);
/* May program class k be held in a value, and has it its try_convert from bn (String, Array or Hash) above it alone? */
int try_convert_inherits(Compiler *c, int k, const char *bn);
/* A class method of `name` on one of the Class values the boxed receiver of
   `call` holds, as far as the walk bounds them (poly_cls_value_reaches): a
   String face then answers only part of the call, and the call's type meets
   the class method's answer. No when the walk leaves the values unbounded. */
int poly_recv_cls_method_owns(Compiler *c, int call, const char *name);
/* Can that receiver be a builtin value as well (nil, a literal, a builtin
   class's instance), which no class it lists stands for? 1 also when the
   walk cannot bound it. */
int poly_recv_builtin(Compiler *c, int call);
/* As poly_recv_builtin, but 0 where the analysis does not bound the receiver */
int poly_recv_known_builtin(Compiler *c, int call);
/* The same walk for a value no call takes as its receiver (an argument of
   `p`): the classes node v, or with elems one of its elements, can be an
   instance of, marked in set (c->nclasses entries); 0 when it cannot bound
   them. */
int pivs_value_classes(Compiler *c, int v, int elems, char *set);
/* The same for the boxed ivar ivn of class cid: the classes its stores can
   put there, marked in set; 0 when it cannot bound them. */
int pivs_ivar_classes(Compiler *c, int cid, const char *ivn, char *set);
/* the callable literals (a lambda, a proc's literal
   block, a top-level method's `method(:name)`) the receiver of call `call`
   can be, by the same walk: into out (at most cap), their count, or -1
   when it cannot bound them. */
int pivs_callables(Compiler *c, int call, int *out, int cap);
/* Frees the facts poly_ivar_set_reaches keeps on the compiler (c->pivs). */
void pivs_facts_free(Compiler *c);

/* Build-mode and verification flags set by src/main.c (defined in analyze.c):
   --int-overflow=promote/wrap, --no-bigint, --exceptions=abort,
   --target=wasm32-wasi, --gc=none, --plan-check (#7100), --arm-check (#7483). */
typedef struct {
  int promote_mode;
  int wrap_mode;
  int no_bigint;
  int exc_abort;
  int target_wasi;
  int gc_none;
  int plan_check;
  int arm_check;
} SpBuildModes;
extern SpBuildModes g_mode;
#define g_promote_mode (g_mode.promote_mode)
#define g_wrap_mode    (g_mode.wrap_mode)
#define g_no_bigint    (g_mode.no_bigint)
#define g_exc_abort    (g_mode.exc_abort)
#define g_target_wasi  (g_mode.target_wasi)
#define g_gc_none      (g_mode.gc_none)
#define g_plan_check   (g_mode.plan_check)
#define g_arm_check    (g_mode.arm_check)
int an_rat_boxed(const Compiler *c, int id);
int an_rat_value(Compiler *c, int n);
int an_float_step_dynamic_limit(Compiler *c, int id);
int an_int_step_boxed(Compiler *c, int id, int infer);
int an_range_step_rat(Compiler *c, int id, int infer);
/* is a def's value (the Symbol it names) used? par: an_parent_map */
int an_def_value_used(const NodeTable *nt, const int *par, int v);
int *an_parent_map(const NodeTable *nt);
/* the per-arm facts (analyze_arm.c, #7483) */
typedef struct ArmFact { int block; TyKind kind; int n; int *nodes; TyKind *types;
  /* A binding has up to three slots. Its first type is kind. */
  int bound;
  TyKind second, third, accumulator;
  struct ArmInput { int read; TyKind type; } *inputs;
  int ninputs;
} ArmFact;
void an_arm_facts(Compiler *c);
const ArmFact *arm_fact_find(const Compiler *c, int block, TyKind kind);
void arm_facts_free(Compiler *c);

/* The nil fact (analyze_nil.c, #7444): whether an object-typed value, or a
   builtin one held as a pointer or Symbol (nil_fact_tracked), may be nil, decided once
   by the analysis for every node and every slot (a local,
   a parameter, a block parameter, a global, a constant, an ivar, a method's
   value). an_phase_value_types computes it, ahead of the value-type
   selection. nil_fact_node answers for a node, nil_fact_ivar for ivar `ivn`
   (with its '@') of class cid; the slots carry LocalVar.obj_may_nil and
   Scope.ret_obj_may_nil. repr_of and repr_of_slot read them into may_nil. */
enum { NF_UNKNOWN, NF_NOT_NIL, NF_MAY_NIL, NF_GUARDED /* not nil past a guard */ };
void an_nil_facts(Compiler *c);
/* Whole-program conservative may_raise / nothrow analysis (analyze_raise.c).
   One place per decision: codegen reads these settled facts for both setjmp
   emission (emit_begin, RescueModifierNode) and volatile qualification
   (is_setjmp_construct, scope_emits_setjmp, begin_volatile_names). */
void an_raise_facts(Compiler *c);
int an_expr_may_raise(Compiler *c, int id);
int an_begin_elides_setjmp(const Compiler *c, int id);
int an_begin_else_dead(Compiler *c, int id);   /* analyze_infer.c: the body ends in a raise, so the else never runs */
int an_rescue_mod_elides_setjmp(const Compiler *c, int id);
int an_rescue_elided(const Compiler *c, int id);
int an_subtree_has_local_jump(const NodeTable *nt, int id);
/* Does the subtree under `node` read or write an ivar (past depth 200: it
   may)? depth is the caller's, 0 at the top. */
int an_subtree_has_ivar(const NodeTable *nt, int node, int depth);
/* Which constants a read can reach before their assignment: sets
   LocalVar.const_early on each one whose assignment is not settled
   (analyze_const.c). Runs once the constants are registered, ahead of the
   folds that decide `defined?(K)`. */
void an_const_presence(Compiler *c);
void an_consts_never_set(Compiler *c);
/* Whether the read at node id finds constant name assigned: the load
   record's answer at the read's point, the one an_const_presence asks of
   every read (analyze_const.c). */
int an_const_read_finds(Compiler *c, int id, const char *name);
int const_has_flag(const LocalVar *lv);
int elab_const_path_owner_at(Compiler *c, int cls, const char *name, int site);
/* ...the owner where the record settles that the read finds the name (ELAB_YES), -1 otherwise */
int elab_const_sure_owner_at(Compiler *c, int cls, const char *name, int site);
/* mixin_guard: 1 + the class of a path `K::NM` whose NM only an include that may not run brings,
   mixin_mod that include's module: the read asks whether it ran */
typedef struct { const LocalVar *presence; int class_presence; int mixin_guard, mixin_mod; } ConstReadEffect;
/* Does a constant read with this effect run nothing of its own: no autoload,
   no presence check that can raise NameError, no class-presence check? The
   one answer the value-position predicates ask (poly_inert, the order
   record's walk_value_only, the String operand binder, the read's prefix).
   A path's parent is asked separately. */
static inline int an_const_effect_runs_nothing(ConstReadEffect e) {
  return !e.presence && !e.class_presence && !e.mixin_guard;
}
int an_class_needs_presence(Compiler *c, int ci);
int an_class_presence_is_read(const Compiler *c, int ci);
int an_time_self_call(Compiler *c, int id);
int an_time_sub_has_own(Compiler *c, int cid, const char *name); /* a Time subclass `cid` or one below defines it */
int an_class_presence_write(Compiler *c, int id);
ConstReadEffect an_const_read_effect(Compiler *c, int id);
/* Do the segments of constant / constant path node v all resolve at compile
   time? Those with a presence flag (a segment whose assignment a read can
   precede, LocalVar.const_early, is defined only once it has run) have their
   keys put in early (at most cap), in the order the path is walked, and are
   counted in the answer; -1 when a segment does not resolve, more have a flag
   than fit, or the path is no plain one. */
int an_const_path_keys(Compiler *c, int v, const char **early, int cap, int *reads);
/* Can a read of constant (path) node id raise NameError: a segment does not
   resolve at compile time or may be read before its assignment
   (an_const_path_keys), a segment of a path names a private constant
   (const_path_is_private), a top-level one through a class
   (const_path_misses_toplevel) or one the scope the load record settles
   holds none of (elab_path_names_none), or the read checks a presence flag
   (an_const_read_effect: also a constant whose value never returns, which
   only inference shows)? 1 for any other node. The one answer for the raise
   facts, the defined? fold and the desugars before inference, which read
   the same facts less the inferred one. */
int an_const_read_may_raise(Compiler *c, int id);
int an_const_read_keeps_class(Compiler *c, int id);
int an_const_read_is_value(Compiler *c, int id);
/* The program's files (analyze_program.c, #9898):
   their top-level scopes and roots, and what the model refuses for now. */
void prog_file_scopes(Compiler *c);
void prog_refuse_loads(Compiler *c);
void prog_refuse_nested_lambda_returns(Compiler *c);
void prog_settle_files(Compiler *c);
/* The files a load of file t runs (mark), whether running them may raise a LoadError, and the constant an
   autoload whose load runs file f registers (guard_autoload_load_errors) */
void prog_load_closure(Compiler *c, int t, unsigned char *mark);
int prog_file_of_node(const NodeTable *nt, int node);   /* the graph file a node is in, -1 for none */
int prog_files_may_raise_load_error(Compiler *c, const unsigned char *mark);
int prog_autoload_may_raise_load_error(Compiler *c, int ld);
int prog_autoload_const_of_file(Compiler *c, int f, char *buf, size_t bn);
/* Is node in a required file prog_settle_files dropped, as no live require
   reaches it? */
int prog_node_in_dropped_file(Compiler *c, int node);
int prog_is_top_scope(const Compiler *c, const Scope *s);
int an_own_dsm_on_main(Compiler *c);   /* a define_singleton_method of the program's own that answers on main (analyze_scope.c) */
int an_dsm_call_runs_own_on_main(Compiler *c, int id);   /* a top-level define_singleton_method call that runs it */
int an_dsm_call_runs_own(Compiler *c, int id);   /* ...or the program's own on a class or module (analyze_scope.c) */
int prog_is_root(const Compiler *c, int id);
int prog_is_root_stmts(const Compiler *c, int st);
int prog_root_stmts(const Compiler *c, int i);
int prog_defines_only(const Compiler *c, int i);
/* Per file: does it, or a file it loads, define a method, class or module (sp_require_search's `defines`)? The caller frees it. */
unsigned char *prog_files_defining(const Compiler *c);
void prog_file_tops(Compiler *c, unsigned char *has, void (*native)(void *ud, int load), void *ud);
int prog_load_sets_flag(Compiler *c, int id);
int prog_load_deferred(const Compiler *c, int f);
int prog_file_boots(const Compiler *c, int f);
int prog_ordered_load(const Compiler *c, int id);
int prog_site_places(const Compiler *c, int id);
int prog_load_ncand(const NodeTable *nt, int load);
int prog_load_per_word(const NodeTable *nt, int load);
int prog_load_cand(const NodeTable *nt, int load, int k);
int prog_load_open(const NodeTable *nt, int load);
int prog_rescue_runs(const NodeTable *nt, int rescue);
int prog_const_write_dead(Compiler *c, int w);
enum { PROG_RS_MAY, PROG_RS_STARTS, PROG_RS_SURE };
int prog_rescue_sure(const NodeTable *nt, int st);
int prog_stmt_quiet(const NodeTable *nt, int st);
int require_is_computed(const NodeTable *nt, int id);
int prog_load_path_seeded(const NodeTable *nt);
void prog_top_stmts(const Compiler *c, void (*fn)(void *ud, int stmt), void *ud);
int *prog_top_seq(const Compiler *c, int *n, int **file);
/* Order verdicts returned by elab_order / elab_cmp / prog_cmp_run:
   PROG_UNKNOWN where no order is known (e.g. a file loaded only from a
   method, condition, or block, against another file). Note that elab_order
   falls back to node-ID order (PROG_BEFORE / PROG_AFTER) when either node
   has no placement or both share a statement, which breaks ties rather than
   establishing a proven execution order. */
enum { PROG_BEFORE = -1, PROG_SAME = 0, PROG_AFTER = 1, PROG_UNKNOWN = 2 };
void prog_sort(Compiler *c, int *v, int n, const int *node_of);
int prog_cmp_run(Compiler *c, int a, int b, int at, const char *reader);   /* program order in the record's run order: BEGIN first */
/* The load-phase record (analyze_elab.c, #9898): where each statement of
   the load phase runs, as a point (region, seq). Region 0 is the load phase
   the load graph places, each other region one file it does not place;
   seq is the order statements run in. region -1: no point (a method body,
   a lambda or a block run later). elab_cmp answers PROG_BEFORE / AFTER /
   SAME, or PROG_UNKNOWN across regions or without a point. node: the node
   whose point it is (elab_point_of), against which a query orders the
   entries of its own statement as they run (lr_run_order); -1 for a
   statement's point. */
typedef struct { int region, seq, node; } LoadPoint;
typedef struct LoadRecord LoadRecord;
LoadPoint elab_point_of(Compiler *c, int node);
int elab_point_may(Compiler *c, int node);
int elab_point_partial(Compiler *c, int node);
const NodeKind *elab_const_write_kinds(int *n);   /* the node kinds that write a constant */
LoadPoint elab_point_from(Compiler *c, int node);
void elab_hold(Compiler *c, int on);   /* keep the map as the first question made it, until released */
const int *elab_node_parents(Compiler *c, int *n);
/* refine.c: stamp every node with the refinements in force where it is written (a program with a `using` or a
   `refine` only), and the environment of node id (an index into Compiler.rf_envs, 0 for none) */
void rf_stamp(Compiler *c);
void rf_drop_unactivated(Compiler *c);
void rf_raise_conditional(Compiler *c);
int rf_env_of(Compiler *c, int id);
int prog_stmt_call_executable(Compiler *c, int node, int ci);
int prog_class_answers(Compiler *c, int id, int ci, const char *name);
int prog_declaration_overridden(Compiler *c, int id, int ci);
int prog_sclass_call_executable(Compiler *c, int node);
/* The class of the value node v, a literal or one frozen (own_freeze: the program defines a freeze), as CRuby's
   "wrong argument type" names it ("Integer", "nil"); NULL for any other node */
const char *elab_literal_class(const NodeTable *nt, int v, int own_freeze);
LoadPoint elab_point_done(Compiler *c, int node);
int elab_in_method_body(Compiler *c, int node);
int elab_cmp(LoadPoint a, LoadPoint b);
int elab_order(Compiler *c, int a, int b);
void elab_top_place(Compiler *c, int node, int *file, int *rank);
int elab_map_builds(const Compiler *c);
long long elab_sort_key(Compiler *c, int node);
int elab_check_on(Compiler *c);
void elab_dump(Compiler *c, FILE *out);
/* --warn-conditional-def (analyze_elab.c): a definition the load phase may not run, or not as often as it is written,
   as the record places it. node: the form (a def, an attr or visibility word, an alias, a mixin, a constant write, a
   class body); what: its text; how: when it runs; why_line, why_col, why_file, why: what decides that (why NULL where
   no one construct does). Lines are 1-based, columns 0-based. */
typedef enum { CDH_COND, CDH_ITER, CDH_KEPT, CDH_LATER } CdWhen;
typedef struct { int node, file, line, col, end_line, end_col, why_file, why_line, why_col; CdWhen how; char *what, *why; } CdWarn;
extern CdWarn *g_cond_defs;
extern int g_ncond_defs;
void elab_note_conditional_defs(Compiler *c);   /* fills g_cond_defs, in source order, from the finished record */
void elab_free(Compiler *c);
void elab_note_method_ids(Compiler *c);
void elab_note_const_writes(Compiler *c);   /* the source's constant writes, before any pass */
/* The constants set under a name only the run gives (analyze_const.c, lib/sp_rtconst.h) */
int rtconst_call(Compiler *c, int id);             /* is call id Module#const_set with a computed name? */
int rtconst_stays(Compiler *c, const int *par, int id);   /* ...one no expansion gives a literal name later */
int rtconst_calls(Compiler *c);                    /* does the program hold one? */
void rtconst_note_reads(Compiler *c);              /* the constant reads the program writes, before any pass */
void rtconst_note_text(Compiler *c, const NodeTable *text);   /* ...and those of an evaluated text, as it is parsed */
void elab_note_spliced_const_write(Compiler *c, int node);   /* ...and one a form of the walk splices in (#10791) */
int elab_source_writes_const(Compiler *c, const char *name, int top);   /* ...one of them writes `name` (top: where the top level finds it) */
int elab_source_values_const(Compiler *c, const char *name);   /* ...one of them gives `name` a value (`K = e.class`), not a class or module header */
int elab_source_const_opaque(Compiler *c, const char *name);   /* ...one of them gives `name` a value that no constant spells (`K = e.class`), not an alias of a constant or `Class.new(C)` */
int elab_const_names_open(Compiler *c);   /* may a failed constant lookup be answered or a name be added unseen: a const_missing however defined, a const_set or autoload of a computed name (what elab_const_path_fails declines on)? */
int elab_consts_by_value(Compiler *c, int unheld);   /* may it write a constant by a name it computes (const_set, eval; unheld: autoload, const_missing)? */
int elab_lexical_header(const NodeTable *nt, const int *par, int id);   /* the header whose body is id's lexical scope, -1 for the top level */
extern int g_dump_load_record;   /* --dump-load-record */
/* The load record's histories (analyze_elab.c), recorded by elab_program,
   which takes the scope walk's place: a method's versions by (class,
   singleton, name), with class -1 for main's (Object's) methods; a class's
   bodies (LrOpen) and mixins; the writes of globals (named without `$`),
   main's instance variables and constants. A version keeps its node and
   reads its point from the map (elab_point_of), so a rebuilt map moves
   none. The queries answer ELAB_YES / ELAB_NO / ELAB_UNKNOWN as of point
   p: what a statement in another region, or one that may not run, did
   before p is UNKNOWN. A p with no point (a method body) asks as of the
   end of the load phase. */
enum { ELAB_NO, ELAB_YES, ELAB_UNKNOWN };
int elab_const_may_fall_out(Compiler *c, int node, int *inner, int *outer, int *inner_w, int *outer_w);
const ANameHash *elab_const_fallout_names(Compiler *c);
/* (an answer of the method lookups that read an undef: the lookup stops
   there, the name is undefined: elab_main_singleton_at) */
enum { ELAB_STOP = 3 };
enum { LR_MAY_IN = 2, LR_MAY_GATE = 3 };   /* LrDef.may: LR_MAY_GATE, the `may` of an entry with LrDef.gate set where the word stands under no condition of its own */
enum { LR_HAS_CELL = 2 };   /* a name's presence at a word the run's version cells decide (elab_word_elem_cell) */
/* When a call's block (or an END body) runs, from the syntax alone
   (elab_block_runs): not now, at a time the syntax does not tell (a later
   def may or may not have run by then); not known (a program method may
   run or keep it); taken to run at once (master's reading of an
   iterator's name, class_eval, a class builder: a method of the program's
   the call reaches may keep it, which only the typed call target tells);
   at once, for certain (a builtin iterator on a literal of a builtin class
   the program does not reopen) */
enum { ELAB_BLK_LATER = -1, ELAB_BLK_UNKNOWN, ELAB_BLK_ASSUMED, ELAB_BLK_NOW };
int elab_block_runs(Compiler *c, int call);
typedef enum { LR_DEF, LR_DEFINE_METHOD, LR_READER, LR_WRITER, LR_ALIAS, LR_COPY, LR_UNDEF, LR_REMOVE, LR_VIS, LR_WRITE, LR_OPAQUE } LrKind;
typedef struct {
  int node;
  unsigned char kind;   /* LrKind */
  unsigned char vis;    /* SP_VIS_*, for a method version; BVIS_*, for a bare visibility word */
  unsigned char may;    /* recorded under a condition: may not have run;
                           LR_MAY_IN when the condition is inside its
                           statement (`[x && (def m = 1)]`), which a later
                           statement of its list has not run it for */
  unsigned char nil;    /* a write of nil */
  const char *target;   /* an alias's or a copy's original name, an alias
                           forwarder def's (lr_def) */
  int owner;            /* a write's: the class whose constant it is (LR_MAIN:
                           Object's), below LR_MAIN when not known or not a
                           constant's; for a singleton's constant, the class it
                           is the singleton of; an alias's or copy's: the class
                           that captured its target; unused in other versions */
  unsigned char unplaced; /* in a body the walk does not place (a builder's
                             block, lr_body_defs): no version, and no query
                             at a point sees it; LR_UNPLACED_LATER for a
                             visibility word that runs at a time the record
                             does not order (lr_unplaced_words), which also
                             applies at no point nor as the load ends, and
                             leaves which entry is live as it was
                             (lr_hist_unarmed) */
  int body;             /* a def's version a body makes (lr_body_versions,
                           lr_body_defs; no other kind is one yet,
                           lr_method): the node of the body that holds it
                           (a def, a lambda, a block, an exit handler); such
                           a version has no load point but an extent, from
                           the first statement that body may run on, any
                           number of times (lr_version_order), after every
                           point of the load for a body that first runs
                           once it is over (ElabWindow.post); 0 for one at
                           a point */
  int scope;            /* a def's or a define_method's: the method scope
                           the scope walk made of it (its Scope index; 0,
                           the program's top level, for none); a
                           module_function copy's of one, that one's; a
                           class-side accessor's that a def replaces, the
                           method made of it (elab_attr_scope) */
  unsigned char absent; /* an alias whose original the class has no method of
                           where it runs: it raises there and makes no
                           method, so it is no version and no entry
                           (elab_absent_aliases) */
  unsigned char arm_vis; /* a version's: the visibility its face arm takes
                            (elab_version_vis, -1 for the run's), plus 2;
                            0 not asked yet */
  unsigned char early;  /* a method version's (a def, an alias, an undef,
                           ...): no object of the class, or of one below it, may
                           exist where it runs, so no call on one runs
                           ahead of it (lr_early_settle); 0 where one may,
                           or where the record does not place it */
  unsigned char record_ctor; /* a definite alias of the original Struct or Data [] */
  int arm1;             /* a conditional def's dispatcher (cond_lone_disp): the
                           first of its arms (`name#__condN`, cond_arm) by
                           node, which runs where its branch does and makes
                           the method as the dispatcher stands after the
                           last (lr_cond_first_arm); 0 for any other version */
  unsigned char cut;    /* a visibility word's entry of a name past the names the word reaches (lr_word_reach), where its
                           statement is partial: the word has not changed it, so it is no run version (lr_word_runs) */
  unsigned char gate;   /* a visibility word's entry of a word that takes a name the run's cells decide (lr_word_reach), up to the end of the
                           reach: the word changes the names from that one on only where the names ahead of it are present, so it writes the
                           visibility cells as it passes each name, between the tests (elab_version_word), whatever condition holds the word */
  unsigned char multi;  /* a self-receiver definer in an inherited class method recorded on each class self may be: its cell write selects by self's class */
  unsigned char unread; /* an opaque entry's: it may define only for a definer whose name the record cannot read (lr_opaque_unread) */
  unsigned char inherited; /* LR_VIS repeating inherited visibility leaves no local forwarding entry */
  unsigned char word_makes; /* a class-side LR_VIS ahead of any entry of its class: 1 it makes one, 2 it repeats what the class inherits, 3 not
                               known, 0 not asked yet (lr_run_vis) */
  unsigned char ordered_remove; /* Readers can observe only a prefix of this removal. */
  unsigned char alias_snapshot; /* LR_ALIAS_PENDING until resolved, LR_ALIAS_CELL for a run-time copy. */
  int capture_scope;   /* Addressable accessor body for instance_method and super_method. */
  int edit_hook;       /* The hook call for a later name of an attr, removal or undef, or 0.
                           Earlier hooks run before this name's version is written. */
  int kept_source;      /* Unique later def copied by a kept singleton alias, node + 1. */
  unsigned char kword;  /* An entry in Object's table of a visibility word in a reopened Kernel's body that is not a
                           statement of the body (`1.times { private :m }`, lr_kernel_word_on_copy): Kernel's word. */
} LrDef;
enum { LR_ALIAS_PENDING = 1, LR_ALIAS_CELL };
enum { LR_UNPLACED_LATER = 2 };   /* LrDef.unplaced */
typedef struct { int node, body; } LrOpen;
typedef enum { LR_INCLUDE, LR_EXTEND, LR_PREPEND, LR_SG_PREPEND } LrMixKind;   /* LR_SG_PREPEND: a prepend of the singleton class, ahead of its own methods */
/* kind: LrMixKind; mod: the module's class, -2 one the record does not
   know; ref: the argument naming it; dup, once asked (lr_mixin_dup): 1 +
   whether mod is already among the class's ancestors where the mixin
   runs, ELAB_YES / NO / UNKNOWN; cond: a condition (a branch, a loop, a
   rescue clause, a modifier, the right of `&&` / `||`) stands between the
   call and the body, or main's file, holding it, so it may not run when
   that body does. A class body opened under a condition is no condition
   of its statements. applied: the load phase runs the call whenever its
   body runs, as the registration applies an entry (elab_entries): no
   condition between them, not in an iterator's block or a begin with a
   rescue clause. open: the statement whose body the call stands in
   (LrOpen.node; a file's root for main's). early: the call's statement
   runs whenever its body does (no condition of its own, elab_point_may),
   and stands in the body that made the class, or in a reopening that runs
   before any object of the class, or of one below it, may exist
   (lr_early_settle). unplaced: recorded by a body the walk does not
   place (lr_nested_body), as an unplaced LrDef is: its statement's point
   is no point the call runs at. may: it may not run where its
   statement does (a body in a value in a rescued begin, behind a part
   that may raise, lr_nested_body), as a may LrDef of LR_MAY_IN;
   elab_mixin_may reads it with the statement's. asked: code that may ask
   whether the class has the module, or call one of its methods on the
   class's objects, runs ahead of it in the body that made the class
   (lr_asked_settle). */
typedef struct { int node, kind, mod, ref; unsigned char dup, cond, applied; int open; unsigned char early, unplaced, may, asked; int body; } LrMixin;
typedef enum { ELAB_GVAR, ELAB_MAIN_IVAR, ELAB_CONST } ElabVar;
struct HostStep;
/* ELAB_UNKNOWN for an unresolved receiver, ELAB_YES for possible shadowing on a resolved chain. */
int elab_autoload_shadow(Compiler *c, int id);
/* Whether a literal lambda block's constructor reaches builtin Kernel#lambda. */
int elab_builtin_lambda(Compiler *c, int call, const int *parent);
void elab_program(Compiler *c, struct HostStep *h);
void elab_const_keys(Compiler *c);   /* assign opaque ConstIds to value-constant writes and resolved reads */
extern int elab_cmx_bi_marks;   /* how many reads elab_const_keys marked cmx_bi (a fallback to a builtin class) */
int elab_const_node_id(Compiler *c, int node);   /* ConstId (0..nckey-1) of a value constant write/read, or -1 */
const char *elab_const_mixin_fallback(Compiler *c, int node); /* key later in lookup if a conditional mixin is absent */
int elab_const_id_differs(Compiler *c, int cid); /* 1 if ConstId's canonical key differs from its written leaf */
int elab_const_leaf_collides(Compiler *c, const char *leaf); /* 1 if some value constant of this leaf collided */
const char *elab_const_node_key(Compiler *c, int node);   /* the key of the value constant entity a write is of or a read names; NULL for none */
const char *elab_const_owned_key(Compiler *c, int cls, const char *name);   /* the key of the value constant class cls (LR_MAIN: Object's own) holds under leaf name; NULL for none */
int elab_const_descendant_writes(Compiler *c, int cls, const char *name);   /* does a descendant of cls write leaf name as its own */
int elab_const_write_owner(Compiler *c, int node);   /* the class a constant write puts its constant on; -2 for none */
int elab_const_write_on_singleton(Compiler *c, int node);   /* does a constant write put its constant on a singleton's table */
int elab_const_keys_gen(Compiler *c);   /* bumped each time elab_const_keys keys the entities: a cache by key is of one */
/* Did elab_const_keys bind the node to a value constant whose canonical key
   differs from the leaf name it carries? */
static inline int const_key_differs(Compiler *c, int node) {
  int cid = elab_const_node_id(c, node);
  return cid >= 0 && elab_const_id_differs(c, cid);
}
/* Was the leaf of a constant path bound to one member's slot (the record
   keyed it, const_key_differs, or the qualifying pass renamed it,
   qc_orig_name)? Such a read is that member's: no run-time question of
   which class the path's receiver holds (analyze_infer.c, codegen_expr.c). */
static inline int const_leaf_bound(Compiler *c, int node) {
  return nt_str(c->nt, node, "qc_orig_name") != 0 || comp_node_explicit_class(c, node) >= 0 || const_key_differs(c, node);
}
/* the name a constant node's slot goes by: its entity's key, else the name it carries */
static inline const char *const_key_at(Compiler *c, int node) {
  const char *k = elab_const_node_key(c, node);
  if (k) return k;
  int ec = comp_node_explicit_class(c, node);
  if (ec >= 0 && c->classes[ec].name) return c->classes[ec].name;
  return nt_key_name(c->nt, node);
}
/* The value constant slot the node names (its entity's key, const_key_at),
   or NULL for none registered: the analysis readers ask by node (#10787
   PR 3a), so a slot can later be the entity's instead of a name's */
#ifndef SP_CODEGEN_TU
LocalVar *comp_const_at(Compiler *c, int node);
#endif
/* A constant can hold an ordinary receiver, even one named like a
   builtin class. Its new is a method call. Keep class aliases on the
   constructor path and missing constants on the lookup-error path. */
int const_recv_is_value(Compiler *c, int recv);
/* The constant writes (`NAME = v`, `NAME ||= v`, ...) of the slot key
   `key` (const_key_at), newest first: const_writes_head gives the first or
   -1, const_writes_next the one after a write or -1. The chain holds until
   the tree or the keys change. */
int const_writes_head(Compiler *c, const char *key);
int const_writes_next(Compiler *c, int node);
/* the plain `K::X = v` writes of the key, chained by const_writes_next too */
int const_path_writes_head(Compiler *c, const char *key);
/* The one write of the constant `name`, a plain `name = v` or a top-level
   path write, where the program writes the name once; -1 otherwise. */
int const_writes_single(Compiler *c, const char *name);
void const_writes_free(Compiler *c);
/* What main's own singleton answers for `name` at p, ahead of Object's
   table: ELAB_YES with *out a program's `def self.m` (or alias) there, or
   with *out NULL the core's own method of main's (main_self_method:
   `to_s`, `inspect`, `include`, `private`, ...) that main has from the
   start; ELAB_NO when the singleton holds no method of the name,
   ELAB_STOP where an undef there (main's own, a prepended or an extended
   module's) stops the lookup, the core's methods' too, ELAB_UNKNOWN when
   the record cannot say. */
int elab_main_singleton_at(Compiler *c, const char *name, LoadPoint p, const LrDef **out);
/* The scope of the one top-level `def self.name` (main's singleton
   method) when no other def of the name exists, -1 otherwise. */
int an_main_singleton_only(Compiler *c, const char *name);
/* What a self-call of `name` on main (from_object: on another Object
   instance, Object's chain alone) meets at p, in CRuby's lookup order:
   main's singleton (its prepends and own methods, EMC_MAIN; the core's of
   main's, EMC_CORE; its extends, EMC_EXTEND), Object's prepends
   (EMC_PREPEND), Object's own entries with main's top-level defs
   (EMC_OWN), Object's includes (EMC_INCLUDE), Kernel's reopening
   (EMC_KERNEL), each mixin from its point on. ELAB_YES with *out the
   definition and *step its step; ELAB_NO for none of the program's
   (EMC_NONE: the core's Kernel, or NoMethodError; EMC_STOP: an undef stops
   it); ELAB_UNKNOWN where the record cannot say (*step EMC_UNSURE where a mixin or def
   of the name runs under a condition or from a body that may not have run). */
enum { EMC_NONE, EMC_STOP, EMC_MAIN, EMC_CORE, EMC_EXTEND, EMC_PREPEND, EMC_OWN, EMC_INCLUDE, EMC_KERNEL, EMC_UNSURE };
int elab_main_chain_at(Compiler *c, const char *name, LoadPoint p, int from_object, const LrDef **out, int *step);
/* Did a removal clear this exact instance table entry by p? */
int elab_own_removed_at(Compiler *c, int cls, const char *name, LoadPoint p);
/* Has an undef on cls's own slot of name run by p, with no version of the name since (elab_own_removed_at's ask,
   for an undef)? */
int elab_own_undef_at(Compiler *c, int cls, const char *name, LoadPoint p);
/* Does cls's own instance history of name hold an undef or a removal, at any point (1 where the record is not made
   yet)? */
int elab_own_has_undef(Compiler *c, int cls, const char *name);
/* ...an undef only, not a removal (1 where the record is not made yet)? */
int elab_own_has_undef_only(Compiler *c, int cls, const char *name);
/* May any class's or module's own history of name hold an undef or a removal (elab_own_has_undef of some class; 1
   where the record is not made yet)? */
int elab_name_may_be_gone(Compiler *c, const char *name);
/* ...the i-th name that may be, in the record's order; NULL past the last */
const char *elab_gone_name(Compiler *c, int i);
/* Does cls's own instance history of name hold an undef or a removal that runs inside a call (a receiver, an
   argument or a block: `"x".upcase((class String; undef upcase; end; 1))`), or one the record does not place? A
   query at a point may not order it. */
int elab_own_undef_in_call(Compiler *c, int cls, const char *name);
/* Does some class or module prepend module m, itself or through one that brings it (1 where the record is not made
   yet)? */
int elab_mod_prepended(Compiler *c, int m);
/* The undef or removal leaving no method of the program at p, including
   mixins. Only an undef stops lookup before a builtin ancestor. */
const LrDef *elab_instance_removal_at(Compiler *c, int cls, const char *name, LoadPoint p);
/* Does lookup of cls's instance method name stop at an undef at p, a mixin's one included (an included module that
   defines and then undefs the name hides the superclass's method)? 1 too where the record cannot tell. */
int elab_undef_stop_at(Compiler *c, int cls, const char *name, LoadPoint p);
/* Is instance lookup absent at the capture even through builtin ancestors and unplaced edits? */
int elab_instance_missing_at(Compiler *c, int cls, const char *name, int site);
/* the version of cls's method `name` (singleton when sg) live at p, through
   its ancestors as they stood at p; *out (when asked) the version found. A
   hook (`inherited`, `included`, `method_added`, ...) is asked as the
   singleton method it is: sg = 1. */
int elab_method_at(Compiler *c, int cls, const char *name, int sg, LoadPoint p, const LrDef **out);
/* while the walk records: does the record hold a def or a definer form of `name` (a def, an alias, an attr form, a
   define_method) a method body makes as that body's version (lr_body_held), one that may act on the class side of
   class cls (-1: any)? Such a version is in no history yet, so elab_method_at answers past it; a body that ran before
   the point may have replaced the method it answers */
int elab_name_body_held(Compiler *c, const char *name, int cls);
int elab_name_body_any(Compiler *c, const char *name, int cls, int answered);   /* ...or by one the record cannot follow, on any class */
/* does a call of `name` on class cls at p meet an undef first on the class side: the class's own singleton, its
   extends' (a mixin's undef stops the lookup, as in CRuby), then its superclasses'? 0 also where the record cannot
   tell, or for p with no point */
int elab_cmethod_stops_at(Compiler *c, int cls, const char *name, LoadPoint p);
/* Does the lookup of `name` on class cls's instance side (its class side for sg) at p end at an undef that certainly
   ran, in a class or module of the program's? 0 where the record cannot tell. */
int elab_undef_met_at(Compiler *c, int cls, int sg, const char *name, LoadPoint p);
/* Does visibility word `node` find method `name` in a builtin module on class cls's class side (`extend Enumerable`, an
   include in `class << self`)? `unsure` where the record cannot tell, or holds no entry of the word for the name that
   certainly ran. */
int elab_word_meets_builtin(Compiler *c, int cls, const char *name, int node, int unsure);
/* Has the load record recorded any LR_UNDEF entry for method `name`? O(1) presence filter so undef-only
   queries skip LoadPoint / chain work when `name` is never undefined in the program. */
int elab_name_has_undef(const Compiler *c, const char *name);
int elab_name_has_multi(const Compiler *c, const char *name);
/* Is a version of `name`, on any class, an alias (yes where nothing is recorded)? */
int elab_name_aliased(Compiler *c, const char *name);
int elab_chain_has_unplaced(Compiler *c, int cls, const char *name);
/* Is non-singleton cls's instance chain for `name` completely closed in the
   load record (recorded, no unseen runs, every AST definer/removal/mixin for
   `name` recorded as placed, no open superclass, no unplaced entry or opaque
   definer on any reachable chain class, and for Struct no history on reopened
   Enumerable)? */
int elab_chain_closed(Compiler *c, int cls, const char *name);
/* Does non-builtin, non-native, non-record, non-singleton class/module `cls`'s
   own instance history for `name` have zero entries of any kind in a complete
   load record (no unseen runs, no open superclass, no unrecorded AST
   definer/removal for `name`, and no opaque definer on `cls`)? */
int elab_own_history_absent(Compiler *c, int cls, const char *name);
typedef struct { char **v; int n, cap; char **cb; int ncb, ccb; } ElabMade;   /* the names class-body macros made, sorted */
void elab_made_add(ElabMade *m, const char *name);
int elab_made_has(const ElabMade *m, const char *name);
void elab_made_free(ElabMade *m);
int elab_code_may_redefine(Compiler *c, const char *name, int stmt, const ElabMade *made, const ElabMade *run);
int elab_stmt_may_redefine(Compiler *c, const char *name, int stmt);   /* may stmt, run, make a def of name (a statement a macro's run leaves as written) */
int elab_stmt_sends_computed(Compiler *c, int stmt);   /* ...reach a send of a computed name, which may write any variable */
/* ...and whether the program gives cls's instance side a method `name` of its own at p, or through a prepend: what shadows the class's own core method (an ancestor's, a Numeric's or Object's, does not, nor an include's); ELAB_YES also for one removed, ELAB_UNKNOWN for one that may not have run (under a condition) */
int elab_class_remove_builtin(Compiler *c, int node, int cls);
int elab_own_method_at(Compiler *c, int cls, const char *name, LoadPoint p);
/* Does this side have an entry that remove_method can take at p? */
int elab_removable_at(Compiler *c, int cls, int sg, const char *name, LoadPoint p);
/* The method_defined? family at p, as for a class-body guard. -1 where
   the load record cannot decide the answer. */
int elab_method_query_at(Compiler *c, int cls, const char *m, int mask, int inherit, LoadPoint p);
/* Object's entry behind hoisted Kernel copies, at p or in the final table. */
int elab_object_local_bits(Compiler *c, const char *name, LoadPoint p);
/* Own method visibility bits at the query, 0 for absent, -1 if unknown. */
int elab_own_method_bits_at(Compiler *c, int cls, const char *m, LoadPoint p);
int elab_original_cmethod_at(Compiler *c, int cls, const char *name, LoadPoint p);
/* Is the class's original singleton entry still unshadowed at p? */
int elab_builtin_cmethod_at(Compiler *c, int cls, const char *name, LoadPoint p);
/* Visibility of the original public constructor at p, or -1 if unresolved or replaced. *at: the class whose word gave
   it, untouched where none did. */
int elab_builtin_new_vis_at(Compiler *c, int cls, LoadPoint p, int *at);
/* The extension that supplies the initial constructor visibility, or -1. */
int elab_builtin_new_vis_mixin(Compiler *c, int cell, int *vis);
/* The visibility cell for a constructor with no singleton definition.
   Returns -1 if this history cannot be tracked by visibility writes alone. *up: the class above it whose word is met
   until one of this history runs, -1 for none. */
int elab_builtin_new_vis_cell(Compiler *c, int cls, int *up);
/* The class whose constructor history `cell` is. */
int elab_new_vis_cell_class(Compiler *c, int cell);
/* A first capture of the record constructor, optionally replacing one
   prior scope. An optional terminal undef is recorded in stop.
   Through last_word the history holds only repeats of the
   capture and certain visibility words. vis_mask holds one bit
   (1 << SP_VIS_*) per visibility the alias takes. */
typedef struct {
  int prior, vis_mask;
  const LrDef *capture, *last_word, *stop;
} ElabRecordAlias;
int elab_record_alias(Compiler *c, int cls, const char *name, int at, ElabRecordAlias *out);
int elab_own_cmethod_at(Compiler *c, int cls, const char *name, LoadPoint p);
int elab_own_cmethod_absent_at(Compiler *c, int id, int cls, const char *name, int after);
/* ...and whether cls's instance side reaches a method `name` at p from its own part of the lookup: its prepends, its own entries (a visibility change of the name too) and its includes, not its superclass; ELAB_YES also for one removed */
int elab_reached_method_at(Compiler *c, int cls, const char *name, LoadPoint p);
/* may a call at p run on cls: on its class object (sg) once a header has
   opened it, on an instance once one may exist? 1 where the record cannot
   tell */
int elab_class_live_at(Compiler *c, int cls, int sg, LoadPoint p);
/* is the history of cls's method `name` (singleton when sg) open: does a
   version after its last surely applied one (applied 1, lr_stmt_applied)
   stand under a run-time condition in its class body (applied 2), or in an
   iterator's block or a begin body with rescue clauses (partial), so that
   the method the load phase ends with is the last version that ran, which
   only the run time knows? Made once for every history, as the record
   stands (a later entry asks it again). 0 before the record is made. */
int elab_history_open(Compiler *c, int cls, int sg, const char *name);
/* Does Object hold a def of name written inside a statement of a reopened Kernel's body, which Kernel's own lists
   and queries name too (kr_object_arms)? */
int elab_kernel_inner(Compiler *c, const char *name);
/* ...does cls's own history of `name` hold a visibility word (`private :name`, a section), whose cell
   the run writes? */
int elab_history_vis_word(Compiler *c, int cls, int sg, const char *name);
/* Is main's def `name` private from each entry the record has of it, with no word elsewhere that may change it? */
int elab_main_always_private(Compiler *c, const char *name);
/* Does a placed visibility word for name's instance method stand in a class on cls's chains (cls, its superclasses,
   its descendants) or a module that may be mixed into one of them (onto an object too), past Object's and main's? */
int elab_chain_vis_word(Compiler *c, int cls, const char *name);
/* The cell of cls's history of `name` (side sg) whose entries are all visibility words of one visibility (*vis), each
   placed: a builtin method's that a reopening closes, with no def of its own; -1 for any other history */
int elab_word_history_cell(Compiler *c, int cls, int sg, const char *name, int *vis);
/* A conditional forwarding entry and the inherited method its words
   see. Iterate from after = -1 to place the writes of each history. */
typedef struct {
  const LrDef *words;
  const char *name;
  int n, vis, cls, owner;   /* cls for a generated member, < 0 for a builtin */
  int sg;                   /* the class side's (a class method's word: private_class_method) */
} ElabForwarding;
/* The visibility cls's words over name give, each placed unconditionally ahead of node id; -1 otherwise. */
int elab_word_vis_before(Compiler *c, int cls, const char *name, int id);
/* Does a `private :name` word in an Object or Kernel reopening stand ahead of call id in load order
   (unconditionally unless `may` is non-zero)? */
int elab_root_private_word_before(Compiler *c, int id, const char *name, int may);
/* True when the load record proves class `cls` has no instance-side method or visibility entry for `name`
   active at placed load point `p`. */
int elab_vis_absent_at(Compiler *c, int cls, const char *name, LoadPoint p);
int elab_forwarding_cell(Compiler *c, int cls, const char *name, ElabForwarding *out);
/* ...the class side's (elab_next_forwarding hands both sides) */
int elab_cforwarding_cell(Compiler *c, int cls, const char *name, ElabForwarding *out);
int elab_next_forwarding(Compiler *c, int after, ElabForwarding *out);
int elab_only_inherited_words(Compiler *c, int cls, int sg, const char *name);
/* ...and whether a word that always runs, in the body that makes the class (no query comes before it), and changes
   the inherited visibility left cls an entry of its own for the
   name (`private :m` in a subclass), which no later remove or undef took away: ELAB_YES or ELAB_NO; ELAB_UNKNOWN where
   the record does not tell the inherited visibility */
int elab_own_word_entry(Compiler *c, int cls, const char *name);
/* Visibility of BasicObject#method_missing on cls's chain (side sg) before any
   open/body definition of method_missing runs: the nearest applied non-body
   visibility declaration on method_missing along the chain, defaulting to
   SP_VIS_PRIVATE. If own_decl is non-NULL, sets *own_decl to 1 when cls itself
   declares a visibility word that installs a wrapper entry (differs from
   inherited visibility). */
int elab_basic_mm_vis(Compiler *c, int cls, int sg, int *own_decl);
/* ...and open with no version applied for sure (all may not have run, or
   are partial): the method may be absent wherever it is asked */
int elab_history_absent(Compiler *c, int cls, int sg, const char *name);
/* fn(arg, cls, sg, name) for each open history, in the order the record
   made them; fn does not change the record */
void elab_open_histories(Compiler *c, void (*fn)(void *arg, int cls, int sg, const char *name), void *arg);
/* does call node id find a method `name` on cls's chain (its singleton's
   when sg; main's when cls < 0, both its sides, as the top-level functions
   are) where it runs: ELAB_YES / NO / UNKNOWN, for a reader that acts on
   ELAB_NO. ELAB_UNKNOWN, not ELAB_NO, for a call at no point, in a block a
   call may keep to run later, one that runs any time after its point (an
   END body, a lazy chain's block: elab_runs_later), or a pass made (a hook
   the language calls);
   for a chain through a class whose superclass the record does not hold
   (`Struct.new`, a core class); after an undef or a removal of an earlier
   definition; and where what the record cannot order may supply the name
   (a version or mixin a pass made or copied, one of the builtin prelude or
   of a package CRuby loads at boot, code the record cannot follow run on
   the chain before the call, a load it could not resolve). For the Class
   reopening's class side, its instance side is searched too. Only the
   program's methods: a builtin one that answers (a record class's own,
   elab_record_cmethod) is the caller's to ask. */
/* With mm 0, a method_missing or respond_to_missing? of the program does not
   make a none unknown (an alias's original is looked up in the method tables
   alone, so a method that only they answer is none); a call passes 1. */
int elab_call_method(Compiler *c, int id, int cls, const char *name, int sg, int mm);
/* ...the same of cls's own methods alone (its singleton's own when sg), as
   a call that asks the class itself sees them (CT_OWN: singleton_methods(false)):
   its own history of name at the call, none of its ancestors'; with
   mixins, its side's prepends' and includes' or extends' too, each from
   its point on (the Class reopening's class side reads its instance side
   too, as elab_call_method does) */
int elab_call_own_method(Compiler *c, int id, int cls, const char *name, int sg, int mixins);
/* the class a record builder made (`Foo = Struct.new(:a)`), or one whose
   header's superclass is the class a builder makes (`class Foo <
   Struct.new(:a)`), that cls is or inherits from; -1 for none. Past it
   the chain is the builtin Struct or Data's. */
int elab_record_class_of(Compiler *c, int cls);
/* does that class answer class method `name` with its own builtin (new,
   [], members, inspect: is_record_class_cmethod) */
int elab_record_cmethod(Compiler *c, int cls, const char *name);
/* the class self is where node runs at its load point: a class or module
   body's, or a constant's class builder's block; -1 for main's top level;
   -2 for any other frame (a singleton class body, an eval form's or an
   anonymous builder's block) or no point */
int elab_self_at(Compiler *c, int node);
/* elab_self_at for a node no block stands between it and that body: a
   statement of the class or module body, or of the class builder's block,
   itself (a block of another call may run under another self, as
   class_exec's does); -2 otherwise, and for main's top level */
int elab_self_value_at(Compiler *c, int node);
/* Does the load phase never run the block of `call`, a call on self in the
   body of class cls, where self is the class (the scope walk's direct
   class: under a condition or in an expression of the body, not in a
   block or a method): the record finds a def of the program's among the
   class's class methods for it there, its own, its extends' or a
   superclass's, and no method the program defines by that name uses the
   block it is given, whichever of them is live when the call runs? 0 where
   that is not sure: a name the walk reads by itself (elab_block_when), one
   the program takes away somewhere, a statement that may run again. */
int elab_block_never_runs(Compiler *c, int call, int cls);
/* Fold a class-body `unless method_defined?(:m)` / `unless public_method_defined?(:m)`
   statement deferred by desugar_def_unless_method_defined, at its execution point
   during the scope walk (after class-body macros, mixins, undefs and visibility
   changes ahead of it have been recorded). Returns the replacement statement node
   (first spliced statement of the `unless` body when absent, first spliced
   statement of a nonempty `else` branch when present, or a `NilNode` when the
   selected branch is absent/empty), or -1 to leave the guard dynamic for version
   cells. */
int elab_fold_md_guard(Compiler *c, int id, int list, int j, int cls);
/* Has module cls's singleton class been made where node at runs, which
   CRuby makes on the first of its makers (is_singleton_class_maker, a def
   on the singleton, `class << m`, an instance or class variable write), or
   at boot for a builtin module (builtin_singleton_at_boot): ELAB_YES it is
   or a maker surely ran before at; ELAB_NO no form of the program can make
   it before at; ELAB_UNKNOWN otherwise. A node in a body with no point of
   its own is asked from the first statement the body may run on
   (elab_call_window): a maker surely run before it makes it for every run.
   own (or NULL): a name where none of its singleton's versions is live,
   whose forms (a def of it, its module_function copy) have not run there
   unless a removal follows them: they are not asked. A Method's NameError
   names the class `#<Class:M>` once it is made, `Module` before. */
int elab_singleton_made(Compiler *c, int cls, int at, const char *own);
/* Does the program remove or undefine a method of cls (its class side for sg)? */
int elab_class_removes(Compiler *c, int cls, int sg);
/* Does an extend in a begin of module cls's body bring method own? */
int elab_begin_extend_brings(Compiler *c, int cls, const char *own);
/* May module cls be on a singleton class's chain, so that a Method of
   that class side finds its instance methods: an extend of it (or of a
   module the record cannot name), a prepend to a singleton, an include
   into a core class (Object, Kernel, Module, ...), or one into a receiver
   the record does not hold as a class */
int elab_module_on_singleton_chain(Compiler *c, int cls);
/* May module mod be on class host's singleton ancestor chain (core host
   modules like Kernel/Object/Module/Class, an unresolved/dynamic singleton
   mixin anywhere, or an extend/singleton prepend on host or a superclass)? */
int elab_module_on_class_singleton_chain(Compiler *c, int host, int mod);
/* What a reflection on class cls at call id (from the first statement of
   its window, elab_call_window) cannot answer as the load's end does: of
   `kinds`, each whose every contributor the record cannot prove ran for
   sure (placed, on no condition, in no body that may not run) before the
   window. ELAB_GAIN_METHODS: its own instance side's entries and the
   defs, aliases and attrs its tables hold; ELAB_GAIN_INHERITED: an
   ancestor's (a top-level def, private, aside) and the mixins, and any
   at all while main, Object, Kernel or BasicObject holds one (the
   emitters do not list theirs); ELAB_GAIN_CONSTS: the constants written
   into it, an ancestor or Object, a mixin, and any at all while one is
   written in a singleton class body or by a const_set or remove_const
   on another receiver than cls; ELAB_GAIN_CVARS: each class variable its
   tables or an ancestor's hold, written in the body itself, a mixin, a
   class_variable_set. Every kind where it cannot tell (no window, an
   ancestry it does not know). keep: the call plan asks it outside any
   view, scope move or splice, so the answer from the record and the
   tables is kept for the passes that ask it again (by call, class and
   window), while none of the epochs of what it reads has moved. */
enum { ELAB_GAIN_METHODS = 1, ELAB_GAIN_INHERITED = 2, ELAB_GAIN_CONSTS = 4, ELAB_GAIN_CVARS = 8 };
/* (what a class-tag arm's emitter reads of its class where no gain changes it, view_class_is: the class itself) */
enum { ELAB_READ_SETTLED = 16 };
unsigned elab_class_unsettled(Compiler *c, int cls, unsigned kinds, int id, int keep);
/* Has class cls all the methods of its own wherever code outside its body holds it, call id's among it? Its one
   header's body makes them all, and no statement there runs code of the program's or stops the body: who holds the
   class holds it whole, though the call may run before the class is there. */
int elab_class_whole_held(Compiler *c, int cls, int id);
/* every mixin the record holds of cls and its ancestors ran for sure before call id's window (analyze_elab.c) */
int elab_class_mixins_before(Compiler *c, int cls, int id);
/* the class whose body is node's lexical scope (cref), which owns a
   constant node writes: a class or module body's; a class builder's block
   keeps the scope it is written in. -1 for main's top level; -2 in a
   singleton class body or with no point */
int elab_cref_at(Compiler *c, int node);
/* Bare constant lookup from the selected slot. A module reached through
   a late edge is visible only while it belongs to site's ancestry.
   The caller frees the array. The record owns the keys. */
typedef struct { const char *key; int site, mod; } ElabConstFallback;
ElabConstFallback *elab_const_fallbacks(Compiler *c, int node, const char *current, int *n);
/* ...the class a class variable node reads or writes looks its name up
   from (CRuby's cvar base): the cref past singleton class bodies, for a
   node anywhere, a method body's being its def's. -1 for main's top
   level, -2 with no point (a node a pass made) */
int elab_cvar_cref_at(Compiler *c, int node);
/* the versions of method `name` the record holds, in every class's and
   module's histories: defs, define_methods, attrs, aliases, module_function
   copies, undefs and removes (not visibility changes) */
int elab_method_versions(Compiler *c, const char *name);
/* ...does one of them on cls's instance side lookup, not a visibility change, stand after p or unordered against it? */
int elab_method_recorded_after(Compiler *c, int cls, const char *name, LoadPoint p);
/* ...or may a mixin after p bring one? stop: the removal in force at p */
int elab_mixin_brings_after(Compiler *c, int cls, const char *name, const LrDef *stop, LoadPoint p);
int elab_instance_has(Compiler *c, int cls, const char *name);   /* has cls the instance method, for certain, from the first statement an instance of it may exist? */
/* Is there one answer to the lookup of instance method `name` on cls, a method (has) or none (!has), with one visibility,
   from the first statement an instance of cls may exist at on? 0 where the record cannot tell */
int elab_instance_settled(Compiler *c, int cls, const char *name, int has);
/* May a visibility word, an undef or a remove_method change instance method `name`: on every class (ELAB_RESTRICTED), on
   some, which elab_method_restricted answers by class (ELAB_RESTRICTED_SOME), or on none (0)? *cond (*ncond of them, the
   caller's to free) lists the calls that do on every class where their receiver may be a class or a module
   (elab_recv_may_be_class). */
enum { ELAB_RESTRICTED = 1, ELAB_RESTRICTED_SOME };
int elab_name_restricted(Compiler *c, const char *name, int **cond, int *ncond);
int elab_method_restricted(Compiler *c, int cls, const char *name);
int elab_recv_may_be_class(Compiler *c, int id);
/* ...the i-th name the record holds versions of, in no order; NULL past the last */
const char *elab_version_name(Compiler *c, int i);
int elab_version_on_main(Compiler *c, int i);   /* ...does main hold a history of the i-th name, a top-level def's or a `def self.m`'s? */
/* ...the classes holding a history of `name` on side sg (1: the class side) with a version, out[0..cap), by the
   record's list of the name's histories: their count, which may pass cap; -1 with no record, or on the class
   side where a module is mixed onto a singleton (elab_history_classes_own lists the histories there too) */
int elab_history_classes(Compiler *c, const char *name, int sg, int *out, int cap);
int elab_history_classes_own(Compiler *c, const char *name, int sg, int *out, int cap);
/* ...does class k's own step of a singleton chain hold more than its histories: a module mixed onto its singleton, a
   builtin's own singleton methods (a reopening), or no record of it at all; *sup, the class the chain goes on to
   (below 0: the tail every class's chain shares, or every module's) */
int elab_cside_step_mixed(Compiler *c, int k, int *sup);
/* may a call of `name` reach a replaced version: does some class's (or
   main's) history of it hold more than one version, or an alias, which
   names the version it captured? */
int elab_method_replaced(Compiler *c, const char *name);
/* Can a call change name without a corresponding history entry? */
int elab_method_edit_unrecorded(Compiler *c, const char *name);
/* may the visibility of `name` differ between two points of the load: does
   one of its histories hold a visibility change of it (`private :m`), or
   do the methods its versions give have more than one visibility (a
   module's private one and a class's public one)? */
int elab_method_vis_varies(Compiler *c, const char *name);
/* May a visibility word name the method on the chain of cls (sg: its singleton's), whatever the point: a word in an
   ancestor's body, or any word of the name where the record does not hold the chain?
   With inherited_only, skip owners with a definition. elab_version_vis checks the visibility of each definition. */
int elab_vis_word_on_chain(Compiler *c, int cls, int sg, const char *name, int inherited_only);
/* ...an instance method the class it stands in only inherits: may a private or protected word close that one? */
int elab_inherited_closed(Compiler *c, int cls, const char *name);
/* ...is every entry of `name` a def or a visibility word that runs whenever
   the program does (on a straight-line path, under no condition, not cut
   short by a raise, in no body), so that the record's answer at a point is
   the visibility there? */
int elab_method_vis_words_sure(Compiler *c, const char *name);
/* ...and of cls's own history of instance method `name` alone */
int elab_history_words_sure(Compiler *c, int cls, const char *name);
/* ...does a visibility word of `name` stand under a condition the run decides, with a write that keeps the name's
   visibility cell (lr_vis_cellable), so that a call and a reader read that cell? The name's one def is versioned for
   it alone: a face entry over the def, whose arm tests the cell. Of the instance side's histories: a class method's
   word waits for the class side's cells */
int elab_method_vis_gated(Compiler *c, const char *name);
/* ...and is the last change of the name along cls's lookup at p (mixins and prepends among it) a word that takes a name the run's cells decide
   (LrDef.gate), standing in class def_cls, the class of the def a public_method capture binds? Then the table's visibility, the word taken
   as run, is the one the capture reads, as it was where the record applied such a word whole. A subclass's own def, an extended module's, a
   singleton's, or a word under a condition after it is another answer */
int elab_method_vis_tied(Compiler *c, int cls, const char *name, int def_cls, LoadPoint p);
/* does the k-th name of visibility word node, taken on instance-side class cls, stand where the word runs by the run's version cells
   (LR_HAS_CELL): its versions a method's body makes may or may not have run, each with a cell that tells? The word then tests the
   cells, raises NameError where the name is absent, and changes the names from there on only where it passes (cplan_word_elem_presence) */
int elab_word_elem_cell(Compiler *c, int node, int cls, int k);
/* does the k-th element of visibility word node name a method class cls (side sg) surely has none of where the word runs:
   one nothing makes, or one only method bodies make that run later or never? */
int elab_word_elem_missing(Compiler *c, int node, int cls, int sg, int k);
/* does word node take any name the run's cells decide on instance-side class cls (elab_word_elem_cell)? */
int elab_word_has_cell(Compiler *c, int node, int cls);
/* visibility word node's elements, and the name of the k-th (NULL for none or for one that is no name; *def says it is a def) */
int elab_word_elems(const NodeTable *nt, int node);
const char *elab_word_elem(const NodeTable *nt, int node, int k, int *def);
/* is call id a visibility word with names a method body runs on the class
   self is there, as the record reads it from the tree, a version of that
   body or not, where it takes no def (its value is then the word's, as in a
   class body)? One that takes a def: is it a version of that body? A
   class-method word (private_class_method) counts only as a version. *cls:
   the class it acts on. */
int elab_body_word(Compiler *c, int id, int *cls);
/* does a history of `name` hold such a word (elab_body_word), whose change
   the record orders only against the points its body's extent spans? On
   side sg 0 a singleton's history does not count: no singleton's method is
   an instance method; on side 1 every one does (an extended module's words
   reach the class side) */
int elab_method_body_word(Compiler *c, const char *name, int sg);
int elab_class_body_word(Compiler *c, int cls, int sg, const char *name, int desc);
/* ...or a visibility word that may change `name` the record does not
   place (LrDef.unplaced) or holds no entry of (a word or a section in a
   method body or a block that is no version of it), whose change no query
   at a point sees? */
int elab_method_vis_unplaced(Compiler *c, const char *name);
/* Are all changes of name recorded defs, with no visibility words,
   aliases, removals or edits missing from the record? */
int elab_method_defs_only(Compiler *c, const char *name);
/* Does module mod have instance method nm where its module_function looks the name up, as rb_mod_modfunc does: an
   entry the record holds of the name (a def, an alias, an attribute, a define_method) on the module or a module it
   includes, or on Object, Kernel or a module Object includes, where CRuby's lookup falls back to; or a builtin
   instance method of a builtin module among those, or of Object's (Kernel's) table? Not a def only another class
   has, nor the module object's own methods (`name`, `instance_methods`), which the word does not find */
int elab_module_has_method(Compiler *c, int mod, const char *nm);
int elab_object_has_method(Compiler *c, const char *nm);   /* ...and does Object, by the record: a def of main's or of a reopened Object or Kernel, or a module either includes, wherever it stands? */
/* does class cls's own body undef or remove name */
int elab_removes_name(Compiler *c, int cls, const char *name);
/* ...or a method's body, or a block? */
int elab_takes_name(Compiler *c, int cls, const char *name);
/* Does class cls, or a module it includes or prepends, undef instance method name, wherever that runs? */
int elab_class_undefs(Compiler *c, int cls, const char *name, unsigned char *memo);
/* Can a module included or prepended by cls supply name through its chain? */
int elab_mixin_has_method(Compiler *c, int cls, const char *name);
/* Include the full superclass chain and implicit Object tail. */
int elab_chain_mixin_has_method(Compiler *c, int cls, const char *name);
/* The class whose singleton class a visibility word at id acts on (a `class << self` body's, in a class or a
   module, as lr_word_side reads its self), and in *levels how many singleton classes deep (2 in a `class << self`
   body inside another); -1 where its self is no singleton class or the record cannot tell */
int elab_word_singleton(Compiler *c, int id, int *levels);
/* may a method `name` the program gives be protected at some point of the
   load: does one of its histories hold a protected def, alias or visibility
   word of it? 1 where the load is not recorded. */
int elab_method_may_be_protected(Compiler *c, const char *name);
/* ... or hidden from a call: an undef or remove of name in the load record, or, unless the call is on self
   (on_self: a bare or self. call that is no public_send), a version of it that is not public (1 where nothing is
   recorded) */
int elab_method_may_be_hidden(Compiler *c, const char *name, int on_self);
/* The names of the instance histories on class cls's chain (cls, a superclass, a module it mixes in, main's, which
   is Object's) that hold a private or protected version recorded under a run-time condition (may, or a lowered
   conditional def's dispatcher, arm1), each once, in *out (malloc'd, the caller frees it; NULL for none): how many
   (0 where nothing is recorded); *sub 1 where a strict subclass's line holds one too (its own history, a module only
   its chain mixes in), whose answer the class of self tells */
int elab_hidden_names(Compiler *c, int cls, const char ***out, int *sub);
/* Does class k, below cls, hold a version of its own (or of a module only its chain reaches) of one of the n `names`
   (cls's elab_hidden_names): an undef's or another def's, which answers there in place of cls's? */
int elab_hidden_name_replaced(Compiler *c, int cls, int k, const char *const *names, int n);
/* Does the subtree at id write the variable nm of kind (a local, or a constant)? (codegen_stmt.c) */
enum { VW_LOCAL, VW_CONST };
int subtree_writes_var(Compiler *c, int id, const char *nm, int kind);
/* does a call of `name` run, or open the window of the bodies around it,
   ahead of the first version of one of its histories, where the name is
   absent on that class and side? */
int elab_method_late(Compiler *c, const char *name);
/* elab_method_late for the one history that holds method scope `scope`'s
   version (LrDef.scope): another class's history of the name, late or not,
   leaves it alone; the name's answer where no history holds the scope */
int elab_scope_late(Compiler *c, const char *name, int scope);
/* Does a reflection reader that answers from the method table (respond_to?,
   method_defined?, defined?, a list of methods: not a Method's maker) name
   `name` among the methods of side sg (1 the class side), or one name any
   (lr_refl_take)? A reader of instance methods counts for the class side
   too in a program with an extend (lr_singleton_mixed), but one the plan's
   presence answers (refl_fixed). A respond_to? whose answer the version
   cells hold for a class method (sg) does not. */
int elab_method_reflected(Compiler *c, const char *name, int sg);
/* Does the program list the instance methods of a class the run gives, whose arms answer by the table: a reader on
   the instance side then finds no cell of a placed method */
int elab_lists_class_value(Compiler *c);
int elab_reopen_answers(Compiler *c, const char *cls, const char *name);
int elab_main_answers(Compiler *c, const char *name);
int elab_core_class_unrecorded(Compiler *c, int slot);
/* The class of cls's chain whose class-side history holds alias version d of name, -1 for none. */
int elab_alias_holder(Compiler *c, int cls, const char *name, const LrDef *d);
/* The record's histories of method `name`, one class and side at a time:
   the first with i -1, then the one after i; -1 past the last. *cls the
   class (-1 main's), *sg 1 for its singleton side. */
int elab_method_holder(Compiler *c, const char *name, int i, int *cls, int *sg);
/* Sets each method scope's version facts (Scope.versioned, .replaced) from
   the record: as it is made, and again once the passes after it have
   copied (mixins), renamed (prepend shadows, alias captures) and made
   their methods, ahead of the inference. */
void elab_mark_versions(Compiler *c);
/* Record the defining scope shared by copies of a captured definition. */
void elab_mark_capture_def(Compiler *c, int mi);
int elab_reads_super_method(Compiler *c);
void elab_mark_super_captures(Compiler *c);
int elab_super_include(Compiler *c, int cls, int mod, const char *name);
/* does node run whenever the body of def node `def` runs: is it inside that
   body with no lambda, nested def or deferred block between? */
int elab_runs_with(Compiler *c, int node, int def);
/* does node run when its statement does, for certain: every block between
   it and the body it runs in (a def's, or a file's root) runs at once
   where its call runs, with no lambda or END body between? */
int elab_blocks_run_at_once(Compiler *c, int node);
/* ...or by the type of its call's receiver, once it is typed: a builtin
   iterator's block on a value of a builtin class, as on a literal of it */
int elab_blocks_run_at_once_typed(Compiler *c, int node);
/* May the statement `node` stands in run more than once, as the record has it (LrStmt.rep: a loop's body, an iterator's
   block, a begin body a rescue may retry, a clause of such a begin; a loop's own condition)? 1 too where the record
   places no point for it: it cannot tell. */
int elab_runs_again(Compiler *c, int node);
/* Does `node`, which stands after node `at`, also run before it, as the record has it (lr_runs_again: its statement is
   in a body around `at` that runs again, a loop's, an iterator's block, a retried begin)? 1 where the record places
   no point for `at`. */
int elab_runs_before(Compiler *c, int node, int at);
/* may a method of the program's take a call of nm over from the builtin's:
   one it defines by that name anywhere (elab_names_method), or a
   method_missing? (NULL: not known, so it may.) */
int elab_program_may_take(Compiler *c, const char *nm);
/* does an instance_eval or instance_exec named nm run its literal block once,
   on its receiver, before it answers: no method of the program's may take
   the call (elab_program_may_take)? The record places such a block at its
   call, and a bare call in it may take the receiver as self. */
int elab_ie_runs_block_now(Compiler *c, const char *nm);
/* Does every method of the program's a call of nm may run only run the block it is given before it answers, with the
   self the block was written on: by a yield or a call, or a hand-on to a method that does so too? */
int elab_name_keeps_block_self(Compiler *c, const char *nm);
/* the scope walk made method scope `scope` of def or define_method node
   `node`: the record's version of it holds it (LrDef.scope) */
void elab_def_scope(Compiler *c, int node, int scope);
/* the class a receiver-less def in an instance_eval frame defines on (in *sg, on its singleton), -1 for none */
int elab_def_definee(Compiler *c, int node, int *sg);
int elab_def_scope_of(Compiler *c, int node);   /* the scope elab_def_scope filed for the def, 0 for none */
/* the def node whose body holds node, with no class body or other def
   between; -1 for none */
int elab_body_def(Compiler *c, int node);
/* The body whose runs make definer call `call` (define_method or the like in
   a body, lr_body_call) a version, ordered against the calls by its extent
   (LrDef.body: a def, or the define_method call whose block it is), with the
   class and side it defines on in *cls and *sg; -1 where the record holds it
   as no version */
int elab_body_call_version(Compiler *c, int call, int *cls, int *sg);
/* Does the tree bar definer call `call` in a method body from ever being a version (lr_bform_bars)? A walk's answer is
   the finished record's, unlike elab_body_call_version's, which holds none until the walk has recorded the call. */
int elab_body_call_never_version(Compiler *c, int call);
/* All target classes (in tgts[0..cap)) where method-body definer/remove/undef
   `call` holds a recorded body version; sets *sg and returns target count. */
int elab_body_call_targets(Compiler *c, int call, int *tgts, int cap, int *sg);
int elab_body_word_targets(Compiler *c, int word, int *tgts, int cap, int *sg);
/* Did a method-body include/prepend call get compiled with link-cell guards
   (lr_body_mixins + register_includes/register_prepends)? */
int elab_body_mixin_guarded(Compiler *c, int call);
/* Did a method-body `extend` call get compiled with class-side link-cell
   guards (lr_body_extends + register_extends)? */
int elab_body_extend_guarded(Compiler *c, int call);
/* The scope filed for body alias `call` (NK_AliasMethodNode or alias_method), 0 for none. */
int elab_body_alias_scope(Compiler *c, int call);
/* Ruby name and receiver id for an alias lookup failure. */
const char *elab_alias_error_owner(Compiler *c, int cls, int *owner);
int elab_body_call_owner(Compiler *c, int call);   /* does every run of the body's definer call define on one class and side */
int elab_body_call_per_class(Compiler *c, int call);   /* ...or a define_method/define_singleton_method in a class method on the class each run is on, its environment kept per class */
int cplan_dsm_memo(Compiler *c, int id);   /* a define_singleton_method replacing the module method it stands in, run per class (call_plan.c) */
/* The define_method call whose block makes self an object where node
   stands, with no class body, eval block (or the spliced value of one),
   def or define_singleton_method's block between (lr_body_frame), or -1. Read from the tree alone (the
   record's parents once it is made), so the registration's walk asks it
   too. */
int elab_body_self_object(Compiler *c, int node);
/* Does node run whenever body (a def's, a lambda's or a call's block node)
   runs, once it gets past its start (lr_runs_with_body): no condition, rescued
   begin, block of its own or early exit between them? */
int elab_runs_with_body(Compiler *c, int node, int body);
/* the k-th name definer call node defines (an attr_accessor's reader, then
   its writer, `x=`, in buf, which holds ELAB_FORM_NAME_CAP bytes: a call
   with a longer name makes no versions, lr_body_call), NULL past the last;
   *writer (where set) says whether it is a writer */
enum { ELAB_FORM_NAME_CAP = 256 };
const char *elab_call_form_name(const NodeTable *nt, int node, int k, char *buf, size_t nb, int *writer);
/* A failed lookup or removal reports a String until the spelling has
   an ID. For a runtime choice, *evals lists the statements that can
   introduce it. elab_next_id_site returns each node or -1 at end. */
int elab_method_string_name(Compiler *c, int site, int arg, const char *name, int *evals);
enum { ID_AT_STATEMENT, ID_AT_CALL, ID_AT_COMPUTED_IVAR, ID_AT_CIV_SETTER };
int elab_next_id_site(Compiler *c, int *evals, int *in_call);
int elab_method_id_definer(Compiler *c, int node);
void elab_index_method_id(Compiler *c, const char *name);
/* Does a Method's maker that reads the method tables (method,
   instance_method and their kin, by a literal name, LR_REFL_MAKER) name
   `name`? */
int elab_method_captured(Compiler *c, const char *name);
/* Does the program define a hook that definition form `form` (a definer call's name) fires on class cls's side sg, on
   the class's chain, or one the record cannot tell (method_added, singleton_method_added)? A version a body's definer makes
   would not call it where the body runs. */
int elab_definer_hook_live(Compiler *c, int cls, int sg, const char *form);
/* does the load phase apply def or define_method node `def` whenever the
   body it stands in runs (lr_stmt_applied): not under a run-time
   condition there, nor in an iterator's block, except a define_method an
   applied `[lits].each` unrolls (dm_each_inner)? 1 for one at no point,
   which the record leaves to its body */
int elab_def_applied(Compiler *c, int def);
/* Is the alias or alias_method statement node, in a class body, surely reached where the body runs (a begin body's with a
   rescue clause too, where nothing ahead of it may raise), so that the registration makes its method? */
int elab_alias_runs(Compiler *c, int node);
/* has def node `def` run wherever its class exists: a def the load phase applies whenever its body runs
   (elab_def_applied), in the one body that opens its class, after only defs on self, under a header that fires no
   hook of the program's and with no method_added hook of the program's, so that no code runs between the class's
   making and the def */
int elab_def_with_class(Compiler *c, int def);
int elab_version_held_row(const LrDef *v, const char *name, int cside);   /* a version recorded under a condition of a name a Kernel row answers, on the instance side */
/* Whether class cls has Kernel among its ancestors, as the record resolves its chain: KERN_HAS where it does or the
   record cannot tell (a superclass of another expression, a module it cannot name); KERN_LACKS where the chain ends at
   BasicObject without reaching Object, and no include on it that surely runs may bring Kernel in. An include that may
   not run, and one a method body makes, bring none here: the call plan's cells say whether they ran (KERN_CELL,
   cplan_class_kernel). */
enum { KERN_HAS, KERN_LACKS, KERN_CELL };
int elab_class_kernel(Compiler *c, int cls);
/* Does class cls's chain, as the record resolves it, surely bring Kernel in: an include of it (through a module too)
   that surely runs, where elab_class_kernel's KERN_HAS may also be a chain the record cannot tell? */
int elab_class_includes_kernel(Compiler *c, int cls);
int elab_is_recorded(const Compiler *c);
/* Fill out[0..c->nclasses-1] with 1 (superclass chain ends at BasicObject,
   resolving constant aliases and qualified paths), 0 (known non-BasicObject
   root or BasicObject itself), or -1 (unrecorded/unknown superclass) in O(N). */
void elab_fill_basic_roots(Compiler *c, signed char *out);
/* Does the module a mixin call's argument node names bring Kernel into the class that mixes it in: 1 for the core
   Kernel and for a module of the program that includes it, 0 for a module that does not, -1 for one the record cannot
   name (a parameter, an expression) */
/* ...and surely, through mixins that surely run (an include under a condition does not count) */
int elab_mixin_certain_kernel(Compiler *c, int ref);
/* Does mixin m run only under a condition: its statement's (elab_point_may), or its own inside the statement (LrMixin.may)? */
int elab_mixin_may(Compiler *c, const LrMixin *m);
int elab_mixin_may_not_run(const LrMixin *m);   /* under a condition, after one that decides, or in a reopening that may run after an object of the class exists */
/* Can the ancestors of class cls be asked before mixin m has run: one under a condition, or an include or prepend in a
   body that did not make cls (a reopening, `K.include(M)`), which a query on cls itself (`K.ancestors`, `K < M`) can
   run ahead of with no object of cls */
int elab_mixin_anc_late(Compiler *c, int cls, const LrMixin *m);
/* Is m an extend in a reopening of class cls, which a query can run ahead of? */
int elab_extend_reopened(Compiler *c, int cls, const LrMixin *m);
/* ...or one behind code of the class's own body that may ask for it (LrMixin.asked)? */
int elab_extend_asked(Compiler *c, int cls, const LrMixin *m);
/* Does a superclass of class cls surely have module mod, and its methods (elab_mixin_lost), where statement stmt runs?
   asked: only where code ahead of an
   include or prepend among the superclasses' may ask about it (LrMixin.asked) */
int elab_super_mixed(Compiler *c, int cls, int mod, int stmt, int asked);
/* Does class cls have module mod, by a mixin of its own or of a superclass, only by a prepend inside a prepended
   module, whose methods the class gets no copy of? */
int elab_mixin_lost(Compiler *c, int cls, int mod);
/* Does the lookup of instance method nm on cls, from node, meet an include or prepend that may not run where its
   statement does (LrMixin.may: behind a part of its statement that may raise first) in a module that cls or a
   superclass mixes in, whose module brings nm, ahead of a def of the class that surely ran (lr_class_def_sure)? (One
   on the class or a superclass itself makes guarded copies there, whose cells the capture reads.) */
int elab_chain_cut_mixin_has(Compiler *c, int node, int cls, const char *nm);
/* Does cls's chain (cls, its superclasses, the modules they mix in) hold an include or prepend that may not run where
   its body does (elab_mixin_may_not_run, elab_mixin_may), one that brings nm (NULL: any)? in_body: only one its body
   may not run, behind a condition or a part of its statement that may raise first (LrMixin.cond, LrMixin.may) */
int elab_chain_may_mixin(Compiler *c, int cls, const char *nm, int in_body);
/* Does some class or module body hold an include or prepend of module mod that the body may not run (behind a
   condition or a part of its statement that may raise first: LrMixin.cond, LrMixin.may)? */
int elab_body_may_mixes(Compiler *c, int mod);
/* What a call of name on an object of class d finds on d's chain below class upto (its prepends, own table, includes
   and their modules' mixins, then its superclass's, up to upto's, which is left out), the same from the first point an
   object of d may exist to the load's end: ELAB_YES where it runs the def or define_method at one of nodes (an alias
   followed to its original) -- with entry, the n arms of a version entry, where the versions under a condition hold it,
   decided before any object of d exists; ELAB_STOP where an undef there ends the lookup, a module's among them;
   ELAB_NO where none below upto holds the name; ELAB_UNKNOWN where an entry, or a mixin whose module holds the name,
   may run once an object of d exists (LrDef.early, elab_mixin_may_not_run), the record does not place it, the chain
   holds a module it cannot name, or the method it finds is not at nodes */
int elab_runs_below(Compiler *c, int d, int upto, const char *name, const int *nodes, int n, int entry);
/* A number that changes with every change to the record's histories and mixins (a cache of an answer read from them is of it) */
unsigned long elab_mixin_gen(Compiler *c);
/* call_target's questions about call id read the record's facts as its
   first such question found them (analyze_elab.c): 1 when the frame is in,
   until elab_plan_leave; 0 for a node it cannot place */
int elab_plan_enter(Compiler *c, int id);
/* Does a call of `name` on an instance of a class with no builtin above it but Object tell whether the program's def of
   it has run, whatever the core answers for the name before (the late histories, lr_late_asked)? */
int elab_core_name_followed(Compiler *c, const char *name);
int elab_accessor_first(Compiler *c, int node, const char *name, int cls);
unsigned long elab_hgen(Compiler *c);   /* bumped by every change to the histories and the mixins */
/* The state of the record an answer read through it is of, for a memo kept
   before the node-class map is ready (const_node_class_ref): the histories'
   generation, the map's builds, the hold, the provisional classes, the
   map's size; under the registration's walk also the walk's statements
   and the nodes placed. 1 once the record is made, outside the call
   plan's frame; 2 inside it (whose map is the copy it made once,
   elab_plan_enter); 3 under the walk, inside one lookup of a constant
   reference it asks (lr_class_ref_at), and only there; 0 where no answer
   may be kept: otherwise before the record is made, or under
   SPINEL_ELAB_CHECK */
#define ELAB_REF_MEMO_N 9
int elab_ref_memo_state(Compiler *c, unsigned long out[ELAB_REF_MEMO_N]);
void elab_plan_leave(Compiler *c);
void elab_check_version(Compiler *c, int id, int vi, int dc, int now, int ndc);   /* SPINEL_ELAB_CHECK */
void elab_check_surface(Compiler *c);   /* SPINEL_ELAB_CHECK: the record's surface against the class tables */
void elab_check_visibility(Compiler *c);   /* SPINEL_ELAB_CHECK: after all scopes are made or copied */
/* where the version recorded at def node `node` in cls's history of `name`
   (singleton when sg) is replaced: ELAB_YES with *end the next version's
   point; ELAB_NO when none follows, so it stays to the end; ELAB_UNKNOWN
   when node is no version there or has no point, or the next version may
   not run or runs in another region */
/* ...and is that version on cls's singleton (cls's history of `name` on its
   class side), not its instance side? */
int elab_version_on_singleton(Compiler *c, int cls, const char *name, int node);
/* The statements over which a call may run, [from, to): its own, or the
   outermost body around it that runs again (wraps: a loop's body, an
   iterator's block); in a method body, from the def with a point around it
   on, up to the next version of a replaced one whose body runs only in its
   interval (closed), else to its region's end; in a block kept to run
   later, from the statement that makes it on. ELAB_UNKNOWN when the call
   has no point there (a file the load graph does not place). never: the
   body around the call never runs (lr_rta found no call or load that
   reaches it, and no --ext-entry or --ext-class lets a host call in after
   the load), so
   the call runs at no statement at all; from and to then hold its
   region's last statement only to stay a window, and prove nothing about
   which version the call meets. post: the call may also run in the
   post-load phase, once the load is over (an exit handler's body, or one
   a handler runs: LoadRecord.post), so the window reaches past `to` into the
   versions bodies make there (an exit handler's, a method only one calls).
   after: the call runs in the post-load phase only (in an exit handler's
   body, or in a method whose body first runs there: LrExt.from LR_POST), so
   every statement of the load, `from`'s own included, has run before it;
   never where the program may keep a handler's Proc (at_exit's answer) and
   call it during the load. */
typedef struct { LoadPoint from, to; unsigned char closed, wraps, never, post, after; } ElabWindow;
typedef struct ClassValueVis { int may; ElabWindow w; } ClassValueVis;   /* cplan_class_value_vis */
int elab_call_window(Compiler *c, int id, ElabWindow *w);
/* is the def (a DefNode) made before call id can first run, in the order the load phase runs, so that every run of the call
   finds it? 0 where the record cannot say (a call in a closure that may run ahead of it, a def under a condition's window) */
int elab_def_before_call(Compiler *c, int id, int def);
/* ...and is it made after every run of the call, during the load? */
int elab_def_after_call(Compiler *c, int id, int def);
/* ...the same against a window elab_call_window gave for the call: a caller that asks of many defs takes it once */
int elab_def_before_window(Compiler *c, const ElabWindow *w, int def);
/* Does cls's own history of `name` hold a visibility word that may run after window w opens? */
int elab_vis_word_after(Compiler *c, int cls, int sg, const char *name, const ElabWindow *w);
/* The calls that run the closure node id is in, with no def or block
   between (a lambda, `proc { }`), into sites[0..cap): the call that invokes
   it (is_proc_invoke), or each that invokes a read of the local it is
   written to whole, in the same body. How many; -1 for no closure or past
   cap. Where its value, or a read of that local, goes anywhere else it may
   run at any time, which no site places. */
int elab_closure_runs(Compiler *c, int id, int *sites, int cap);
/* ...and the calls that force the lazy chain whose block node id is in
   (elab_block_runs answers it later: lr_lazy_later), with only blocks run
   at once between: the chain's value written whole to a local, each call
   on a read of it in the same body that forces it (is_lazy_forcing_name),
   followed through the calls that chain it on into another such local.
   How many; -1 for no such chain, past cap, and where the chain, or a read
   of such a local, goes anywhere else (handed on as it is, to a method,
   returned), so that every site is where the block may run. */
int elab_lazy_runs(Compiler *c, int id, int *sites, int cap);
/* does the body of def node `def` keep the block it is given for later,
   for certain, by the record's reading of its uses of the block (a store,
   a closure that escapes, a hand-on to a call that keeps it), with none
   that runs it now or is unsure? */
int elab_def_keeps_block(Compiler *c, int def);
/* ...and whether node id is in a block whose typed call target keeps it
   (Call node `blk_kept`, an_mark_kept_blocks: one the record takes to run
   at once, ELAB_BLK_ASSUMED, or one given to a method of the program's,
   ELAB_BLK_UNKNOWN), with no def or lambda between: node id may then run
   any time after its point, and elab_window_open widens w to its region's
   end. */
int elab_in_kept_block(Compiler *c, int id);
/* ...and whether node id is in a block the record answers later
   (elab_block_runs: a lazy chain's) or in an END body: it may run any time
   after its point too */
int elab_runs_later(Compiler *c, int id);
/* Does call id, which has a point of its own, stand in a block the record keeps
   to run at a time the syntax does not tell (LrExt.kept: a Hash's default
   block, one a builtin or a method of the program's may keep)? It may run after
   any later statement of the load and from an exit handler, so its versions are
   asked over its window, not at its point (ct_meet_how). */
int elab_in_record_kept_block(Compiler *c, int id);
/* ...and whether node id is in a block whose run time the record does not
   place for certain (elab_block_runs: any answer but ELAB_BLK_NOW, a
   block kept, assumed to run now, given to a call the record cannot read,
   or run later) or in an END body, with no def or lambda between */
int elab_in_unplaced_block(Compiler *c, int id);
void elab_window_open(Compiler *c, ElabWindow *w);
/* the versions of cls's method `name` (singleton when sg) a call running
   over window w can reach, each once, into out[0..cap) (NULL: none): the
   one live over each stretch of w between changes of the name on cls's
   chain where a statement may run code of the program's (for an instance
   method once an instance can exist), the one at an open w's end, and the
   only one when nothing changes. How many; ELAB_SPAN_ANY when any version
   on cls's chain may be the one (a version inside w that may not run, runs
   elsewhere or the record cannot order, the changes of more than one
   history in a body that runs again, a stretch whose version the record
   cannot tell); -1 when cls's chain moves inside w (a mixin of a module
   that has or may have the name, code the record cannot follow that may
   define). */
enum { ELAB_SPAN_ANY = -2 };
int elab_method_span(Compiler *c, int cls, const char *name, int sg, const ElabWindow *w, const LrDef **out, int cap);
/* ...and may the chain hold no version of it where w opens (once a call may
   run on cls): the lookup there finds none past the parts it cannot place
   (a version or a mixin that may not have run), which a window of any
   version (ELAB_SPAN_ANY) does not tell */
int elab_span_may_lack(Compiler *c, int cls, const char *name, int sg, const ElabWindow *w);
/* Has class cls a class method `name`, its own or an extended module's, wherever call id may run on it: one made before
   any statement that may run code of the program's, from where the class opens on, and never taken away? */
int elab_cmethod_before_call(Compiler *c, int id, int cls, const char *name);
/* Does class cls open only after call id has run for the last time? */
int elab_class_after_call(Compiler *c, int id, int cls);
/* What an undef does to `name` on class cls's class side, its own or one it inherits, where call id runs: none takes it
   away; one certainly has, wherever the call may run; or one may have, or may yet (under a condition, in a loop, after the
   call too, or where a method body undefines, hides or defines the name). id -1: a question with no call, NONE or MAY */
enum { ELAB_UNDEF_NONE, ELAB_UNDEF_RAN, ELAB_UNDEF_MAY };
int elab_cside_undef_at(Compiler *c, int id, int cls, const char *name);
/* ...over the whole load and after it, for an instance of cls: the
   versions of its instance method `name` an object with cls among its
   ancestors may meet from the first statement one may exist (lr_rta) on. In
   a program of more regions too: ELAB_SPAN_ANY where one of them stands in
   another region, which runs at a time the record does not know */
int elab_instance_span(Compiler *c, int cls, const char *name, const LrDef **out, int cap);
/* The versions call id may meet as cls's `name` (singleton when sg), the
   one fact the call plan binds the call from (ct_version_at) and the record
   asks whether a version is met by (elab_version_met): where the call runs
   at its point (how without 1: not in a block run later or kept,
   ct_after_point), the version live there (at, d: elab_method_at); where
   that is not known, its window and the versions over it (win, w, n and
   out[0..cap): elab_call_span, the window opened where it runs after its
   point; n is 0 where not asked). With ELAB_MEET_COPY, id is asked as
   the call in a mixin's copy of the body holding it: at no point, in the
   window elab_call_window answers for the copy's call. */
typedef struct { int at, win, n; const LrDef *d; ElabWindow w; } ElabMeet;
enum { ELAB_MEET_COPY = 2, ELAB_MEET_RECORD = 4, ELAB_MEET_CLASS = 8 };
/* ELAB_MEET_RECORD (with 1): the call runs after its point only because the
   record keeps the block around it (elab_in_record_kept_block), not because
   the plan proves it runs later: where the window gives no answer (the span
   cannot tell: the chain may move in it), the version live at the point is
   the answer, as it was before the window was asked. ELAB_MEET_CLASS: the
   call asks an instance-side history of the class object (a method_defined?
   kin, a list of its instance methods), which it may do from the header that
   opens the class on, not only once an instance may exist. */
void elab_call_meet(Compiler *c, int id, int cls, const char *name, int sg, int how, ElabMeet *m, const LrDef **out, int cap);
/* ...and its window half, which needs no point: the versions of cls's
   `name` (singleton when sg) call id may meet over its window
   (elab_call_window; *w when given), widened to its region's end
   (elab_window_open) when `open` has 1 (the call may run after its
   point: how & 1 to elab_call_meet), from the class's header on when it
   has 2 (ELAB_MEET_CLASS), into out[0..cap): elab_method_span's answer, or
   ELAB_SPAN_NO_WINDOW for a call with no window. elab_call_meet asks it
   after its answer at the point (elab_method_at). The call plan asks it
   itself where it needs no answer at the point (cplan_window_version and
   the absence tests beside it: a hook, an initialize, a class method a
   call makes) or where its answer there is elab_call_method's, not
   elab_method_at's (capture_live_at). */
enum { ELAB_SPAN_NO_WINDOW = -3 };
int elab_call_span(Compiler *c, int id, int cls, const char *name, int sg, int open, ElabWindow *w, const LrDef **out, int cap);
/* does the program reach the version made at def node `def` on cls's
   chain (its singleton's when sg) under `name`: is a call of the name, or
   a Method's maker naming it, whose self may be cls or a class under it,
   bound to it by the versions it may meet (elab_call_meet:
   elab_version_called), or does an alias capture it (elab_version_met)? */
int elab_version_called(Compiler *c, int cls, int sg, const char *name, int def);
int elab_version_met(Compiler *c, int cls, int sg, const char *name, int def);
/* does cls's chain (its singleton's when sg) hold still for `name` from p
   to the load's end: each mixin of a module that has or may have the name
   into a class on it ran before p for certain, and no code the record
   cannot follow that may define (not one that only writes) runs on one of
   them? Then the chain the record holds at
   the load's end (elab_chain_versions) is the one a call after p meets. */
int elab_chain_settled(Compiler *c, int cls, int sg, const char *name, LoadPoint p);
/* Is v, the one version of cls's chain for `name`, live there from the first
   statement an object of cls may exist at, with the chain still from then on?
   No call on an object meets the chain without it. 0 where the record cannot
   tell. */
int elab_version_before_objects(Compiler *c, int cls, const char *name, const LrDef *v);
/* the versions of cls's method `name` (singleton when sg) in the histories
   of cls's chain as the record holds it at the load's end, nearest history
   first (prepends, own, includes, then the superclass's; where a
   singleton's chain ends, the instance methods it goes on into: for
   main's own singleton, Object's), into
   out[0..cap): each with its history (hist), the run-time cell its
   statement writes (cell, call_plan.c's version entries: its history's,
   or for main's and Object's histories of a name, which are one entry of
   Object's table, the one both write) and its number there, 1-based, in
   the record's order over both. How many; -1 when a class on the chain is
   one the record does not hold, a mixin's module is not known, or past
   cap. */
typedef struct { const LrDef *v; int hist, cell, n; } ElabVersion;
/* the mixin statement where module version v becomes a class's method, a call able to run between: -1 none */
int elab_version_mixed_at(Compiler *c, const ElabVersion *v);
int elab_chain_versions(Compiler *c, int cls, int sg, const char *name, ElabVersion *out, int cap);
/* ...and how many of those of class cls's instances stand ahead of a core superclass's own method of the name, where
   the lookup ends (String#== for a class below String, past which are Object's), -1 with no such superclass. */
int elab_versions_ahead_of_core(Compiler *c, int cls, const char *name, ElabVersion *out, int cap);
/* ...the def the super in def `node`, a version of cls's singleton method `name`, reaches at point p, while the walk
   makes the record too: the next one on the chain, where each def of the name on it surely ran before p; ELAB_ABOVE_NONE
   where no other class or module on it has one */
enum { ELAB_ABOVE_NONE = -2, ELAB_ABOVE_UNKNOWN = -1 };
int elab_cmethod_above_at(Compiler *c, int cls, const char *name, int node, LoadPoint p);
/* ...those a super in the def `node` may reach, cls the class it looks from: none past a class whose one def of the
   name surely ran before node did, which hides them for good. A mixin's def hides nothing, as its include may come
   later. */
int elab_super_versions(Compiler *c, int cls, int sg, const char *name, int node, ElabVersion *out, int cap);
/* Instance versions reachable at a capture from this point on. A
   builtin mixin already answering the name ends the search. For one
   that can run later, record its ancestry cell before the first
   version it shadows. Together the two lists fit in cap. covered means
   a user history always stops the search before the builtin fallback. */
/* Adjacent cells joined by and_next are one path through nested includes. */
typedef struct { int before, cell, and_next, absent; } ElabCaptureInclude;
/* A visibility entry owns inherited versions starting at from, until
   removal exposes the next entry. Recorded in lookup order. */
typedef struct { int from, owner; } ElabCaptureForward;
typedef struct {
  ElabCaptureInclude *items;
  int n, covered;
  int ambiguous;  /* include order depends on an unrepresented history */
  int placed;  /* the capture runs at this point, not at a later call */
  int later;   /* a builtin include is still ahead of the capture */
  int fixed;   /* a builtin answers without a guarded include */
  ElabCaptureForward *forwards;
  int nforwards, cforwards, track_forwards;  /* caller frees forwards when requested */
} ElabCaptureIncludes;
int elab_capture_versions(Compiler *c, int cls, const char *name, LoadPoint from, ElabVersion *out, int cap,
                          ElabCaptureIncludes *includes);
/* the body whose extent version ev takes (a call may run before that body
   does): the method body that makes it (LrDef.body), or the file root of
   the load region it stands in, where its region's requires order it
   (analyze_elab.c's lr_version_extent); 0 for a version at a point */
int elab_version_extent(Compiler *c, const ElabVersion *ev);
/* Does the first version of class cls's history of name on side sg (1 the class side) sit where it may not have run when
   a reader after it runs (its extent, a condition, or a block around it that may run no time)? 0 where there is no
   such history. */
int elab_history_first_unsure(Compiler *c, int cls, int sg, const char *name);
/* class id (>= 0) whose cell write for version ev must be guarded by self's
   class (LrDef.multi), or -1 for an unconditional write */
int elab_version_by_class(Compiler *c, const ElabVersion *ev);
/* Does class cls undefine method name or give it a visibility in words of its own, each of which surely runs ahead of
   every call on an object of cls? */
int elab_closed_early(Compiler *c, int cls, const char *name);
/* Does an undef or visibility word of `name` in class k's own history (each one, word or undef) stand where an object
   of cls, or of a class below it, or the class object of one, may already exist? 1 too where the record places one
   nowhere. */
int elab_closing_words_late(Compiler *c, int k, const char *name, int cls);
/* Does class or module cls's own history of `name` (a def, a word, an undef, a removal) hold an entry that may run at
   or after point from, or one the record places nowhere? 1 too where the record cannot answer. */
int elab_own_changes_after(Compiler *c, int cls, const char *name, LoadPoint from);
/* Does class or module cls's own history of `name`, its singleton side's for sg, hold an entry (1 too where the record
   cannot answer)? */
int elab_own_has(Compiler *c, int cls, const char *name, int sg);
/* The number of entries of class or module cls's own history of `name`, each placed, under no condition and not in a
   body; *late the node of the one that runs after point from (-1 for none). -1 where the record cannot answer, an
   entry is not so, or more than one runs after from. */
int elab_own_entries(Compiler *c, int cls, const char *name, LoadPoint from, int *late);
/* Is stmt a statement of the body that made class cls, with none ahead of it there that runs a call? */
int class_body_starts_to(Compiler *c, int cls, int stmt);
/* A direct definition in the class's original body, before the header
   or any earlier statement can run program code; or one of a module the
   class, or a superclass, takes in there. */
int elab_version_at_creation(Compiler *c, int cls, const ElabVersion *ev);
int elab_capture_undef(Compiler *c, const ElabVersion *ev);
/* Did the record read a send of a spelled name, or an alias of a class method, on class cls as the call it makes? */
int elab_class_followed(Compiler *c, int cls);
/* Is ev a version of a method body no run of the program reaches? */
int elab_version_never_runs(Compiler *c, const ElabVersion *ev);
int elab_version_owner(Compiler *c, const ElabVersion *ev);   /* the class or module owning this history */
/* Does class cls on side sg hold a multi-target body version (LrDef.multi > 1)
   for name, whose scope belongs to a superclass? */
int elab_has_multi_own(Compiler *c, int cls, int sg, const char *name);
/* Next name of a multi-target body version (LrDef.multi > 1) on class cls and
   side sg (start with *iter = 0); NULL when done. */
const char *elab_multi_own_name(Compiler *c, int cls, int sg, int *iter);
/* Is method scope `scope` defined by a multi-target self-receiver definer in
   an inherited class method (LrDef.multi > 0)? */
int elab_scope_is_multi(Compiler *c, int scope);
/* the late bit of the histories of `name` that versions vs[0..n) are in
   (elab_chain_versions): 2 where a call may run ahead of the first version
   of one of them, 3 where none is but one was not asked (a name a
   builtin's method answers, an instance-side history of a name of two or
   more, one a reflection reader names), else 1; for n -1, the name's: 2
   where one of its histories is, else 3 */
int elab_versions_late(Compiler *c, const char *name, const ElabVersion *vs, int n);
/* ...and the versions of cls's own history of `name` alone, numbered as
   there */
int elab_history_versions(Compiler *c, int cls, int sg, const char *name, ElabVersion *out, int cap);
/* All versions of one history, for a cell reader with no dispatch arms.
   The caller frees *out. */
int elab_own_versions(Compiler *c, int cls, int sg, const char *name, ElabVersion **out);
/* All versions along cls's chain, growing *out dynamically past VER_MAX_ARMS.
   Returns -1 (with *out = NULL) if the chain cannot be walked. Caller frees *out. */
int elab_chain_versions_all(Compiler *c, int cls, int sg, const char *name, ElabVersion **out);
/* an alias version ev whose original's visibility only the run tells, as the alias finds it (`private :orig if c;
   alias copy orig`): the original's versions into src[0..cap) (elab_history_versions), and 1 + the index of the one
   the alias copies, whose visibility cell the alias's own takes as it runs; 0 for any other version */
int elab_alias_vis_source(Compiler *c, const ElabVersion *ev, ElabVersion *src, int cap);
/* The versions whose cell the alias copies when it runs, in the same
   order as the destination versions. Zero for a fixed copy. */
int elab_alias_sources(Compiler *c, const ElabVersion *ev, ElabVersion *src, int cap);
/* ...is the instance-side alias of `name` made at node in class cls one such alias? */
int elab_alias_vis_runtime(Compiler *c, int cls, const char *name, int node);
/* ...and whether one of them is the method scope `scope` made of (its def
   or alias: LrDef.scope): 1, 0, or -1 with no record */
int elab_history_holds_scope(Compiler *c, int cls, int sg, const char *name, int scope);
/* ...and whether it holds a def or define_method in a body the walk does
   not place (LrDef.unplaced: a class body in a lambda or a proc), of which
   no version is made, or one the compiler made no method scope of
   (LrDef.scope 0: `K.define_method(:m) { }` in a block), or with removals
   an undef or a remove_method in such a body, which no window sees: 1,
   else 0 (also with no record) */
int elab_history_unplaced(Compiler *c, int cls, int sg, const char *name, int removals);
/* ...and whether main's history of `name` and Object's are one entry of
   Object's method table, each holding a version (a top-level def and a
   reopening of Object's): their versions write one cell, and a call on main
   meets them along Object's chain */
int elab_main_object_one_entry(Compiler *c, const char *name);
/* ...and the visibility (SP_VIS_*) version ev's arm of a face entry takes:
   its def's, or that of a visibility word the record proves runs on the
   version ahead of every call that may meet it; -1 where only the run
   tells, a word the record cannot place on the version or ahead of its
   calls, which the arm reads of the version's visibility cell. Asked once
   per version (LrDef.arm_vis). */
int elab_version_vis(Compiler *c, const ElabVersion *ev);
/* The initial visibility of an inherited method before a conditional
   override, or -1 without a proven initial visibility word. */
int elab_initial_word_vis(Compiler *c, const ElabVersion *ev);
/* Does another version, an undef or a removal end the version of cls's method `name` that node makes? *end is its point. */
int elab_version_end(Compiler *c, int cls, const char *name, int sg, int node, LoadPoint *end);
/* The visibility method `name` (a class method when sg) has for call id on class cls by a word of a subclass
   (`public :m`, `public_class_method :m`) that changed the one it inherits: the nearest class on cls's chain with an
   entry of the name holds words alone, which surely run, ahead of the call. That class then has an entry of its own,
   which no later word of the parent changes. -1 for any other. */
int elab_class_word_vis(Compiler *c, int cls, int sg, const char *name, int id);
int elab_physical_version_vis(Compiler *c, const ElabVersion *ev);
/* ...and the visibility words that write that cell (`public :m`, in the
   version's history or the one that is one table entry with it), by the
   index i of the two histories' entries: 1 for a word (its node and
   visibility in *node, *vis, and in *elem the element of the word that names it; 2 for a word whose entry applies only
   where the names of the word ahead of it the run's cells decide are present, LR_MAY_GATE), 0 for another entry, -1 past
   the last. */
int elab_version_word(Compiler *c, const ElabVersion *ev, int i, int *node, int *vis, int *elem, int *only);
/* ...and whether Object's own history of `name` (its reopenings' defs, not
   main's top-level ones) holds a live version at p: ELAB_YES, ELAB_NO, or
   ELAB_UNKNOWN where the record cannot say */
int elab_object_own_version_at(Compiler *c, const char *name, LoadPoint p);
/* ...and whether main's top-level history of `name` holds a version whose node carries the int mark `mark` (set by a desugar) */
/* is `name` made on cls's instance side for sure by point p (elab_method_at, but a def under a condition or in an iterator's body
   that p does not follow answers ELAB_UNKNOWN, as elab_own_method_at's) */
int elab_method_made_at(Compiler *c, int cls, const char *name, LoadPoint p);
int elab_main_history_marked(Compiler *c, const char *name, const char *mark);
/* The visibility (SP_VIS_*) of a reopened Kernel's def of name (main's
   version marked kernel_def), the last one placed before node runs, as
   Kernel holds it at node: the last of Kernel's words of the name placed
   before node that follows the def, else the word the def was made under
   (kernel_vis); -1 for none, for more versions than the record's buffer
   holds, or where the record cannot place a word against node or one
   after node may run before it again. With node < 0, only a single
   stable Kernel definition can supply the table's visibility. */
int elab_kernel_def_vis_at(Compiler *c, int node, const char *name);
/* The state of the record and the node table an answer of elab_chain_versions
   was read from: a kept answer holds while the stamp does (the table's
   version, and the record's made-ness, size and map). Made-ness counts the
   extents' build: while it runs no version is ordered by an extent yet
   (elab_version_extent answers a method body's alone), so an answer kept
   then does not hold once the extents are made. */
typedef struct { unsigned nt, rec; int nhist, ncls, recorded, building; } ElabStamp;
ElabStamp elab_stamp(Compiler *c);
int elab_stamp_same(ElabStamp a, ElabStamp b);
/* can the program run code the record has not seen: a load whose target
   it could not resolve (a computed path, a load the parse left)? */
int elab_runs_unseen(Compiler *c);
/* Does node n, which names load, require, require_relative or autoload,
   surely not reach Kernel's method of the name nor hand its name on? A call
   without a receiver or on self that finds its class's own def (the load
   record's lr_own_file_load), and the Symbol an `alias` in such a class
   takes as its old name, or a `private` or `private_class_method`, which
   only hides a method, whose value is dropped. 0 where the record cannot
   tell. */
int elab_not_kernel_load(Compiler *c, int n);
/* does the program define a method by a name the record cannot read (a
   define_method, alias_method or attr_* of a computed name, an eval of a
   String, a send of one of those)? *sends (when given) is set where a send
   of a computed name with arguments or a block may also be one of them, as
   its name may be a definer's; LoadRecord.names_any is the two together */
int elab_defines_unreadable(Compiler *c, int *sends);
/* does send call n of a name the source does not spell make no method or
   constant: one that passes at most one plain argument and no block, as no
   arm of the computed send reaches a builtin form that would
   (lr_send_names_nothing)? */
int elab_send_names_nothing(const NodeTable *nt, int n);
/* may a version of `name` run outside its interval: does the program name
   the method by a Symbol or a String, name or make methods by computed
   names, or run code the record has not seen? */
int elab_version_captured(Compiler *c, const char *name);
/* Is call id one the program wrote: not a call a rewrite made, such as a version entry's of its versions, but for
   the calls a rewrite makes in a written call's place (a super's switch on its count, super_spread_by_length)? */
int an_written_call(const Compiler *c, int id);
/* does a Symbol or a String literal of the program spell `name`, but node except? With runs, only one that may
   run the method, in the program's own code (an_written_call): an argument of a presence query (respond_to?,
   method_defined? and its kin, is_method_presence_name_query), which answers without running it, is none; at runs 2
   neither is an attribute declaration's or a visibility call's argument, which defines or restricts the method */
int elab_name_spelled(Compiler *c, const char *name, int except, int runs);
/* The literal spelling name other than except, -1 if none, -2 if several. */
int elab_sole_spelling(Compiler *c, const char *name, int except);
/* is module mod in the ancestors of cls (of its singleton when sg) at p? */
int elab_mixed_at(Compiler *c, int cls, int sg, int mod, LoadPoint p);
/* Does the core Kernel's own method `name` come ahead of module mod's for the include of mod into class cls (main -1) at
   statement stmt: Kernel's own include, or one that runs where Kernel includes mod already (and does not prepend it),
   which leaves mod where it is among the ancestors, behind Kernel? (Not where mod makes aliases, whose originals keep their copies.) */
int elab_kernel_fn_ahead(Compiler *c, int cls, int mod, const char *name, int stmt);
/* ...for every include of mod the top level and Object have (0 with none) */
int elab_object_kernel_fn_ahead(Compiler *c, int mod, const char *name);
/* was a non-nil value written to the variable before p: a write that
   completed before p, on every path? (a constant: one the top level writes,
   Object's) */
int elab_written_before(Compiler *c, ElabVar kind, const char *name, LoadPoint p);
int elab_written_ever(Compiler *c, ElabVar kind, const char *name);
/* a write a pass adds after the record: stmt, a statement of the load
   phase that writes a global or main's instance variable */
void elab_record_write(Compiler *c, int stmt);
/* does definition-form call node (attr_accessor, include, private :m, ...)
   run code of the program's: a method of its own name, or a hook it fires
   (included, method_added, ...) on the class receiving it, there? */
int elab_form_runs(Compiler *c, int node);
/* does the program define a method `name` anywhere: by a def, an alias, an
   attr form, a define_method or an alias_method, or by a name the record
   cannot read (a computed one, a send of a definition form, an eval of a
   String)? Yes too while the record is not being made. */
int elab_names_method(Compiler *c, const char *name);
/* Does the literal block of call `call` run with the self around it: an iterator of the core classes, of a name neither
   the program nor a method_missing of its own answers? */
int elab_block_keeps_self(Compiler *c, int call);
/* the kinds a walk for `return` asks the jump fact (vp_first_jump): VJ_RETURN,
   with VJ_BLOCKS_AS_PROCS when the program defines a method by a name whose
   builtin binds its literal block's `return` (block_return_binder_names, as
   elab_names_method reads them): such a call's block may be one a method of
   the program's yields, a proc's, which binds none */
unsigned elab_return_jumps(Compiler *c);
/* adds a method the compiler makes for the program to that set */
void elab_names_add(Compiler *c, const char *name);
/* the bodies cls runs, in the order they run, each as the tree has it now
   (-1: empty); *n their number. The call updates the record's body ids
   from the tree. */
const LrOpen *elab_class_bodies(Compiler *c, int cls, int *n);
/* every class's bodies (-1 for an empty one), in the order the class-body
   passes take them: each class's bodies up to its definition's (the
   def_node's, also where the record holds no opening of it), the classes
   in index order, then every other body in the order they run. A class's own bodies are in run order either way; the
   interleaving of classes orders only what the passes make. The caller
   frees the array. */
typedef struct { int cls, body, only_stmt; } ElabBody;
ElabBody *elab_all_bodies(Compiler *c, int *n);
int elab_foreign_mixin_open(Compiler *c, int cls, int body, int only_stmt);   /* the frame of cls's mixins taken from another body's list body, -1 */
/* the mixins run on cls (-1: main's, at a file's top level), one per
   module, in the order they run: `include A, B` as `include B` then
   `include A`, A nearest; *n their number */
const LrMixin *elab_class_mixins(Compiler *c, int cls, int *n);
void elab_hold_singleton(Compiler *c, int cls);
void elab_note_singleton_extend(Compiler *c, int cls, int mod, int node, int arg);
int elab_class_mixin_stmt_first(Compiler *c, int cls, int stmt);   /* first index in elab_class_mixins(c, cls) with node == stmt, or -1 */
int elab_class_mixin_repeats(Compiler *c, int cls, int i);   /* does mixin i of elab_class_mixins(c, cls) change nothing, its module among the ancestors already: ELAB_YES / NO / UNKNOWN */
int elab_class_mixin_stmt_next(Compiler *c, int cls, int idx);     /* next index after idx with the same statement node, or -1 */
int elab_method_versioned(Compiler *c, const char *name);   /* is name one of several versions (elab_method_replaced, elab_method_versions), late, gated by a visibility word, or a conditional accessor's? */
int elab_method_cond_accessor(Compiler *c, const char *name);   /* does a history of name hold one (elab_hist_cond_accessor)? */
int elab_hist_cond_accessor(Compiler *c, int hist);   /* does history hist hold an accessor's version under a run-time condition of a class body (lr_applied 2), one a guarded undef may skip, or one a call may meet before its first version runs (lr_late_make)? Its accessor versions are methods of their own (elab_replaced_attrs), whose entry answers by the cells */
/* How the record reads the blocks around mixin m's statement that a call on self hands to a method of the
   program's: ELAB_MIXBLK_NOW each such method runs its block only before it answers (lr_target_runs_block), so the
   statement runs in its list or not at all; ELAB_MIXBLK_UNPROVED one of them is a call no def of whose name keeps
   its block, and the record proves no run now either (a hand-on, a call in a block that repeats): the class would
   lack the module where the block ran; ELAB_MIXBLK_NONE any other (no such block, or a def that keeps it, whose
   block another class may run: a concern's `included do`). */
enum { ELAB_MIXBLK_NONE, ELAB_MIXBLK_NOW, ELAB_MIXBLK_UNPROVED };
int elab_mixin_block_run(Compiler *c, const LrMixin *m);
int elab_conditional_mixin_list(Compiler *c, const LrMixin *m);   /* the list a conditional include or prepend runs in, inside its body; -1 */
int elab_mix_on_singleton(int kind);   /* an extend, or a prepend of the singleton class */
/* Does class k's ancestry hold the builtin module named mod already apart from k's own include of it (Kernel under
   Object, String's Comparable), so that the include changes no lookup, as CRuby skips it? */
int comp_include_held(Compiler *c, int k, const char *mod);
/* does a body of cls define name with a def of its own on its instance
   side, wherever in the body (under a condition, in a block), placed or
   not? */
int elab_defines(Compiler *c, int cls, const char *name);
/* Does class cls itself declare an accessor named name, with no undef or removal of it? */
int elab_declares_accessor(Compiler *c, int cls, const char *name);
/* the module mixin m names: the one the record resolved where the call
   stands, else the one its constant names (elab_module_named); -1 for none */
int elab_mixin_module(Compiler *c, const LrMixin *m);
/* the module a constant named nm names, for a mixin the record did not
   resolve: the class of the name, a builtin module's (negative) id
   (builtin_mixin_module_id), or what an alias of either names (`Loud =
   Shout`, `E = Enumerable`); -1 for none */
int elab_module_named(Compiler *c, const char *nm);
/* what constant `name`, read in node's lexical scopes, resolves to at p
   (node's own point when p has none): its lexical scopes' own constants,
   innermost first, then the innermost one's ancestors and Object's; *out
   the write or class definition found, its owner the class it is in;
   on ELAB_UNKNOWN a visible candidate, or NULL when no searched table
   supplies a binding (such as an unknown builtin module's constants).
   A lowered read name is searched under its original lexical name. */
int elab_const_at(Compiler *c, int node, const char *name, LoadPoint p, const LrDef **out);
/* ...constant `name` read of class cls (`Types::Text`) or, cls -1, of the top level (`::Text`) */
int elab_const_in(Compiler *c, int cls, const char *name, LoadPoint p, const LrDef **out);
int elab_builtin_class_stays(Compiler *c, const char *name);   /* `name` is the builtin class in every scope: nothing writes or removes it */
/* Is every write of a constant named `name` the program may make d's
   (elab_const_at's answer): d itself, or a header of d's class (a
   reopening)? No other write of the name in the source or the tree as it
   stands, no literal const_set of it, and nothing that may write a constant
   by a name the source does not spell (elab_consts_by_value). Then a read
   of `name` that finds d from one scope finds it from any scope that found
   it once, whenever it runs -- among the program's constants: a builtin's
   own (Math::PI) is no write, and is the caller's to rule out
   (elab_scopes_hold_builtin_consts). */
int elab_const_written_only_by(Compiler *c, const char *name, const LrDef *d);
/* ...or by writes of a constant of the name in another scope (`K::Gen` beside `Made::Gen`): for a caller that asks what the
   read finds at its point, not what a later one does */
int elab_const_written_only_by_in_scope(Compiler *c, const char *name, const LrDef *d);
/* Does a send of a name the run gives have to raise NotImplementedError
   where it reaches remove_const, const_set or an eval of a String? The
   record leaves such a send out of a constant's finality (lr_final_index),
   so where a constant may be taken as bound once, those calls, which could
   change it, are refused at run time (emit_dynamic_send). */
int elab_dsend_guards_consts(Compiler *c);
/* May a class or module whose body holds node (lexically), or an ancestor
   of one, hold a builtin's own constants (Math's PI, Process's Status),
   which neither the record nor elab_const_written_only_by sees? Also 1
   for a header the record does not place, and for a singleton class's body
   but a class body's own `class << self`, where the program hands no such
   builtin on that the class could extend. */
int elab_scopes_hold_builtin_consts(Compiler *c, int node);
/* Whether a definite write of flat name completes before p: ELAB_YES;
   no possible earlier write: ELAB_NO; an uncertain one: ELAB_UNKNOWN. */
int elab_const_slot_present_at(Compiler *c, const char *name, LoadPoint p);
/* The first plain body assignment of flat name, or -1; *early says a
   non-plain write may precede its completion. */
int elab_const_first_write(Compiler *c, const char *name, int *early);
/* Whether the constant write node `write` assigns is bound once: the only
   write of its name, and no remove_const may take it away (lr_const_final). */
int elab_const_write_final(Compiler *c, int write);
/* ...and of a constant by its name: no write but its one (a literal-name const_set is one, desugared), no
   remove_const of it, and no send or code the record cannot follow (a read of it names what it named when it was set) */
int elab_const_name_final(Compiler *c, const char *name);
/* what constant `name` of class owner's own (-1: Object's) was before p,
   as `class X` asks it of its owner: no lexical scope's, no ancestor's;
   *out the write or header found, on ELAB_UNKNOWN the last one that may
   have run before p */
int elab_const_own_at(Compiler *c, int owner, const char *name, LoadPoint p, const LrDef **out);
/* the class constant reference node (a ConstantReadNode or
   ConstantPathNode) names where it stands, as the record resolves it
   there; -1 for Object (main's), below -1 for one it does not know.
   Asked after recording, it answers at the node's source position (the
   call plan's frame), and not known for a node the frame cannot place.
   *core (when non-NULL): the CORE_* slot of the builtin the reference
   names when Object holds no program constant of that name (reopened,
   reopened later, or not), else -1. */
int elab_class_ref_at(Compiler *c, int node, int *core);
/* does the record settle that constant path node (A::B) names nothing
   where it stands: A names a class or module of the program (its index in
   *scope), and neither it nor its ancestors hold B there? A scoped read does
   not fall back to Object's constants (CRuby's NameError). */
int elab_path_names_none(Compiler *c, int node, int *scope);
/* is node a value no module can be there: a builtin's own constructor
   (`Object.new`), or a constant holding one? */
int elab_value_not_module(Compiler *c, int node);
void gvar_writes_free(Compiler *c);   /* the names gvar_has_write kept (analyze_infer.c) */
/* What a pass that asks elab_class_named for many reads holds (built on
   the first ask that needs it, freed by elab_names_end; zero-initialize to
   start): the program's class headers by the Ruby path each spells, which a
   path through a builtin (`Regexp::Syntax::Token`) is matched against, and
   its classes by Ruby name and by leaf (elab_const_keys), so that no read
   scans every header or class. The record and the classes must not change
   while it is used. */
typedef struct ElabNames ElabNames;
void elab_names_end(ElabNames *nx);
int elab_class_named(Compiler *c, ElabNames *nx, int node);   /* the program class a constant read names wherever its lookup finds one, -1 for none known */
int elab_declared_class_read(Compiler *c, int node);
int elab_class_candidates(Compiler *c, int node, int **out);   /* the classes a constant read the record cannot settle may name, in a buffer *out the caller frees; -1 for no bounded answer */
int elab_class_ref_one(Compiler *c, int node);   /* the one class every write a read the record cannot settle may end in makes; -1 for none */
/* the node -> class map: the class class or module header `node` opens,
   as registration decided it there (below -1: none); *owner and *leaf,
   when asked, its entity: the class whose constants hold its name (-1:
   Object's; below -1 not known) and the name (NULL outside the load
   phase's walk) */
int elab_header_class(const Compiler *c, int node, int *owner, const char **leaf);
int elab_unplaced_header_class(const Compiler *c, int owner, const char *leaf);
/* The core slot of the builtin that owns the entity of the header at node,
   written under a builtin the program has not opened (`class
   String::Helper`); -1 for any other header */
int elab_header_core_owner(const Compiler *c, int node);
/* The name a class or module header's constant path (or a read) is keyed by,
   asked of the compiler: nt_key_name, where the readers move from the name
   the header was stamped with to the class it opened (#10793). */
const char *key_name(const Compiler *c, int n);
const char *const_path_builtin_name(const Compiler *c, int n);   /* analyze_util.c: the builtin a constant path names whole, or NULL */
/* Does the program define `===` on Class or Module, which every `K === v`
   with K a class calls (analyze_desugar.c)? */
int class_case_eq_defined(Compiler *c, int pred);
/* ...and the class a class builder's write opens (`X = Struct.new(:a) do`,
   `k = Data.define(:a) do`), -1 for a write no builder made a class at */
int elab_builder_class(Compiler *c, int node);
/* the readers of a class definition node (analyze_scope.c), from the node
   table alone: a class's def_node, or a node a pass walked to */
int class_def_is_record_call(const NodeTable *nt, int val);   /* a `Struct.new(..)` / `Data.define(..)` call */
int class_def_record(const NodeTable *nt, int def_node);   /* the record call a constant or local write holds, -1 for none */
int class_def_record_is_data(const NodeTable *nt, int call);   /* is record call `call` Data.define's? */
const NodeKind *class_def_kinds(int *n);   /* the node kinds a definition can be */
const NodeKind *class_def_module_kinds(int *n);   /* ...a module's definition can be */
/* The literal block of a class_eval, class_exec, module_eval or module_exec call that takes no argument (`C.class_eval { }`), -1 for any other node */
int class_eval_block(const NodeTable *nt, int call);
int class_def_builder(const NodeTable *nt, int def_node);   /* a constant write's Class.new / Module.new call that defines a class, -1 for none */
int class_def_path(const NodeTable *nt, int def_node);   /* the constant node it writes: a header's path, a builder's write or path target */
int mixin_stmt_args(const NodeTable *nt, int st, int *prepend, const int **av);   /* a body's receiverless include/prepend: its argument count, -1 for another node */
const char *class_def_name(const NodeTable *nt, int def_node);   /* the constant name it writes, NULL for none */
const char *class_def_bare_name(const NodeTable *nt, int def_node);   /* ...written as a plain constant, NULL under a path */
const char *vis_arg_name(const NodeTable *nt, int arg);   /* a Symbol or String argument's method name (analyze_scope.c) */
/* ...asked of the compiler: where the readers move from the name the header
   was stamped with to the class it opened (#10793) */
const char *class_def_key(const Compiler *c, int def_node);
const char *class_def_bare_key(const Compiler *c, int def_node);
void class_def_set_body(NodeTable *nt, int def_node, int body);   /* its body statements, as a pass rebuilds them */
/* output call id has no block, or one its value form can drop (analyze_infer.c) */
int an_output_block_ok(Compiler *c, int id);
int class_def_body(const NodeTable *nt, int def_node);   /* its body statements, -1 for none */
int class_def_super(const NodeTable *nt, int def_node);   /* its superclass reference, -1 for none */
int an_class_parent(Compiler *c, int k);   /* also before resolve_parents */
int class_super_index(Compiler *c, int i, int *wr);   /* the class class i's definition names as superclass: -1 none, -2 run-time pick */
int class_def_is_module(const NodeTable *nt, int def_node);
int class_def_is_class(const NodeTable *nt, int def_node);   /* written as `class` */
int an_range_ivar_read(const char *iv);   /* could a read of a Range's ivar iv miss a dropped write? */
int class_def_opens_frame(const NodeTable *nt, int def_node);   /* self and definee are the class */
int class_def_opens_cref(const NodeTable *nt, int def_node);   /* its constants are a scope of their own */
int program_writes_const_in(Compiler *c, const char *pn, const char *nm);   /* in a body of pn, or `pn::nm = v` */
int const_leaf_on_class_table(Compiler *c, int k, const char *nm);   /* a write puts the leaf nm on class k's own table */
void const_pairs_free(Compiler *c);   /* the pairs program_writes_const_in kept (analyze_util.c) */
/* what a class builder's call (Class.new, Module.new) makes, as the
   builders' lowering noted it ahead of the walk (elab_builder_note); a copy
   answers as the node it copies: EB_NONE for none noted; EB_DYNAMIC_SUPER,
   a class of a superclass only the run time holds; EB_RT_SITE (written
   with a block) and EB_RT_BARE (without), a call evaluated more than once,
   each evaluation a class of its own whose code is the site class: the
   class node elab_builder_site answers (-1 for any other) */
enum { EB_NONE, EB_DYNAMIC_SUPER, EB_RT_SITE, EB_RT_BARE };
int elab_builder_kind(const Compiler *c, int node);
int elab_builder_site(const Compiler *c, int node);
void elab_builder_note(Compiler *c, int node, int kind, int site_def);
/* nt_swap_nodes, and the record's entries of the two nodes trade places
   with their contents */
void elab_swap_nodes(Compiler *c, int a, int b);
/* Is `node` lexically inside a deferred method-defined guard (`defer_md_guard`
   or `md_guard_elsif`) without an intervening def/lambda/block boundary? */
static inline int an_in_md_guard(const NodeTable *nt, const int *par, int node) {
  if (!par || node < 0 || node >= nt->count) return 0;
  for (int p = par[node]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode || k == NK_LambdaNode || k == NK_BlockNode) return 0;
    if (nt_is_cond_kind(k) && (nt_int(nt, p, "defer_md_guard", 0) || nt_int(nt, p, "md_guard_elsif", 0))) return 1;
  }
  return 0;
}
/* what constant reference ref (a ConstantReadNode or ConstantPathNode)
   names, read where statement `site` stands: ELAB_NO when it names no
   constant there and the record sees every write of the name there can
   be, *miss then the name that names nothing (ref's or a parent's) and
   *owner the class it was looked up in (-1: Object's, the top level) */
int elab_const_ref_at(Compiler *c, int ref, int site, const char **miss, int *owner);
/* the segment of constant read node (`Missing`, `Known::Thing`) its lookup
   fails on where the read stands, or -1 for none the record is sure of: a
   first name the program defines nowhere, or a name a class or module of
   the program the path reaches does not hold, nor its ancestors, in a
   program with no const_missing and no const_set or autoload of a computed
   name */
int elab_const_path_fails(Compiler *c, int node);
/* the superclass the first header of cls naming one names, as the record
   resolved it there; -1 when it names none or one the record does not know */
int elab_class_super(Compiler *c, int cls);
/* ...while the walk runs too: the program's class, ELAB_SUP_NONE where no header that ran names one, ELAB_SUP_CORE and
   the builtin's CORE_* in *core, or ELAB_SUP_UNKNOWN */
enum { ELAB_SUP_NONE = -1, ELAB_SUP_CORE = -2, ELAB_SUP_UNKNOWN = -3 };
int elab_class_super_now(Compiler *c, int cls, int *core);
/* does the superclass the first header of cls names (a bare constant) name a class or module whose header there may
   not have run (under a condition), where another write of the name makes another class: the run picks which */
int elab_class_super_by_run(Compiler *c, int cls);
/* is that superclass a constant which two or more writes of the program give a value, where the record cannot say which
   of them ran (`if x; Base = A; else; Base = B; end; class K < Base`) */
int elab_class_super_two_writes(Compiler *c, int cls);
/* the visibility a `def` at node would take from its body: the last bare
   `public` / `private` / `protected` / `module_function` before it in the
   same body (BVIS_*), a class body's public and a file's top level's
   private by default; 0 when not known */
int elab_body_visibility_at(Compiler *c, int node);
/* method `name`'s visibility on cls (singleton when sg) at p: SP_VIS_*,
   -1 when not known or not defined */
int elab_method_vis_at(Compiler *c, int cls, const char *name, int sg, LoadPoint p);
int elab_no_version_before(Compiler *c, int cls, const char *name, int sg, LoadPoint p);   /* no version at or before p */
/* the visibility bit (1 public, 2 protected, 4 private) of main's own
   method `name` where node runs: a top-level def or alias, a method of
   Object's own; 0 where main has none there; -1 where the record cannot
   tell (node in a method body, a def under a condition, an undef, an
   Object entry of the name under a condition, an entry of either that may
   run again before node) */
int elab_main_method_vis_at(Compiler *c, int node, const char *name);
/* Is main's def of `name` (a top-level def or alias) the live entry of
   Object's method table where node runs, rather than Object's own def?
   The later of the two answers: 1 main's, 0 Object's, -1 where the record
   cannot tell (as elab_main_method_vis_at). */
int elab_main_def_live_at(Compiler *c, int node, const char *name);
/* Is every entry of class cls's own instance-side history of `name` placed after node, which runs once where the
   record places it: no method of the class's own of the name has been made there (an own method list leaves it out);
   0 where the record cannot tell */
int elab_own_defs_all_after(Compiler *c, int cls, const char *name, int node);
/* The visibility class method `name` has on cls over the whole of window w (elab_call_window): the last entry ahead of w
   on the class's side of the chain, where a word equal to what its class inherits at the word makes none, as CRuby has
   it; -1 where an entry inside w may change it, or the record cannot tell */
int elab_cmethod_vis_over(Compiler *c, int cls, const char *name, const ElabWindow *w);
/* ...and instance method `name`'s visibility on cls over window w: ELAB_VIS_NONE where no entry of the program's
   (a def, an alias, a visibility word) on cls's chain, its mixins' included, has run ahead of w or may run inside
   it, so that a builtin's method answers (Object's to_s); -1 where an entry inside w may change it, or the record
   cannot tell. (A visibility word on a class or module with no def of the name there is no entry of the record's:
   the caller asks about it apart) */
enum { ELAB_VIS_NONE = -2 };
int elab_method_vis_over(Compiler *c, int cls, const char *name, const ElabWindow *w);
/* ... when no change of it follows: elab_method_vis_at's answer at p, or -1
   where an entry of the name's histories along cls's superclass chain at or
   after p (one in another region too, whose order is not known, and an
   unplaced one, a visibility call in a method body that runs at a point
   the record does not know) gives another visibility, or a call of a
   program's method that may define something runs on the class at or after
   p, whose body may change it (a send or an eval is passed over: the
   record holds it opaque whatever it names, and the forms of it that
   change a visibility are raised or refused today) */
int elab_method_vis_held_from(Compiler *c, int cls, const char *name, int sg, LoadPoint p);
/* The entries a class side (cls, LR_MAIN for main's; sg) has of a name
   as the load phase ends, as the registration applies them: an attr form,
   an undef, a module_function copy or an alias counts when no condition in
   its class body stands before it (one around the body is the body's) and
   it is in no iterator's block; the visibility is the last one given,
   under a condition too (SP_VIS_*, -1 for none). An entry with no load
   point (L3) is not one, unless its body is one the walk does not place. */
typedef struct {
  const char *name, *alias;   /* alias: the last alias's original name */
  int node;                   /* the name's last entry */
  int first;                  /* its first entry that gives it a visibility, -1 for none */
  signed char vis;
  unsigned char reader, writer, undef, copy;
} ElabSurface;
const ElabSurface *elab_class_surface(Compiler *c, int cls, int sg, int *n);
/* An entry the registration applies, as the load phase ends (lr_applied):
   on class side (cls, LR_MAIN for main's; sg), of kind LrKind, by node, of
   name (an alias's original in target), with its version's scope
   (LrDef.scope), and whether a method body makes it (LrDef.body); names
   point into the record. A capture_only accessor leaves ordinary
   calls on their direct slot path. */
typedef struct { int cls, sg, kind, node; const char *name, *target; int scope; unsigned char body, version, capture_only; } ElabEntry;
/* every class side's entries of the kinds in mask (1 << LrKind), in the
   order the load phase makes them: by class and side, then statement, then
   the argument that names them (a reader before its writer); *n of them,
   the caller frees the array. ELAB_ENTRY_MAY in mask also takes those under
   a run-time condition, which the registration otherwise leaves to the run
   time (lr_stmt_applied: 2) */
enum { ELAB_ENTRY_MAY = 1 << 30 };
ElabEntry *elab_entries(Compiler *c, unsigned mask, int *n);
/* The load record's generation of its histories and mixins (LoadRecord.hgen),
   bumped by every change to them; 0 with no record. A list read from the
   histories (elab_entries) holds while it is the same. */
unsigned long elab_hist_gen(Compiler *c);
/* Drop the aliases whose original no method answers where they run (see
   LrDef.absent), once the accessors are registered; each statement carries
   its NameError message ("alias_absent") for the emitter. */
void elab_absent_aliases(Compiler *c);
/* The accessor versions of each history, on either side, that mixes
   accessors and defs in either order (`class << self; attr_writer :cfg;
   end`, then `def self.cfg=`; `def x`, then `attr_reader :x`): a call that
   runs while one is live runs the accessor, any other the def, so each is
   a version of its own, a method register_attr_versions makes and
   elab_attr_scope links to it (LrDef.scope); so is the version of an
   accessor a body declares (LrDef.body), which is no slot of its class's
   from the start, and of one a placed body in a value declares where it
   may not run (LR_MAY_IN), taken as run with the body; *n of them, the
   caller frees the array. A dynamic instance_method capture also
   needs the body of each declaration it can meet. */
ElabEntry *elab_replaced_attrs(Compiler *c, int *n);
/* Unlinked method-body aliases and aliases in kept blocks. Each positive
   scope identifies a def to copy. For a run-time copy version is its
   one-based slot in the destination history. Only a body alias of a
   fixed target may look it up by name (scope zero).
   *n entries, caller frees the array. */
ElabEntry *elab_body_aliases(Compiler *c, int *n);
/* Does the history also contain a def that can replace the accessor? */
int elab_attr_mixed(Compiler *c, const ElabEntry *e);
void elab_attr_scope(Compiler *c, const ElabEntry *e, int scope);
int elab_copy_attr_origin(Compiler *c, const ElabEntry *ce, ElabEntry *out);
void elab_copy_set_scope(Compiler *c, const ElabEntry *ce, int scope);
/* is accessor entry e (elab_replaced_attrs) the only kind of version its history holds: no def replaces it, and it is
   a method of its own because a method body's word sets its class side's visibility? */
int elab_attr_lone(Compiler *c, const ElabEntry *e);
/* does class cls's side sg (0: the instance side, 1: the singleton side) hold such an accessor version of name? */
int elab_attr_replaced(Compiler *c, int cls, int sg, const char *name);
/* Does a later method of class cls's own instance side replace its
   attr_* accessor `name` (a writer's as `x=`) as the load phase ends: the
   class's last version of the name the registration applies is a def, an
   alias or another method, not the accessor? */
int elab_inst_attr_replaced(Compiler *c, int cls, const char *name);
int elab_inst_attr_late(Compiler *c, int cls, const char *name);   /* is cls's instance accessor name one a call may meet before its first version runs (lr_late_make)? Its versions are methods of their own (elab_replaced_attrs), which a subclass finds by its chain */
/* The attr_* call that declares the accessor name (a writer's as `x=`)
   class cls's instances answer: its own, or a module's it includes or
   prepends, or a superclass's; -1 for none (a Struct's or a Data's member,
   which no call declares) */
int elab_accessor_node(Compiler *c, int cls, const char *name);
/* did code the record cannot follow (a send, an eval of a String, a mixin
   of a module it does not know, a computed method name, a method of the
   program its body calls) run on cls before p? */
int elab_opaque_before(Compiler *c, int cls, LoadPoint p);
int elab_opaque_before_bar_state(Compiler *c, int cls, LoadPoint p, const char *name, int *writes);   /* ...leaving out the state-only macro calls the walk ran (ct_state_note); with writes, code that only writes variables too (*writes 1), and a call that cannot make a method of `name` (*writes 2) */
int elab_name_stays(Compiler *c, const char *name);   /* is the one method of the name a def at the top of the load, and the name spelled in no Symbol or String? */
int nil_fact_node(const Compiler *c, int node);
int nil_fact_ivar(const Compiler *c, int cid, const char *ivn);
int nil_fact_ivar_own(const Compiler *c, int cid, const char *ivn);   /* ...from a nil of the program's own */
/* where a nil comes from: a node's (nil_fact_why), a slot's flag itself.
   A value with several sources is reported with the first in this order:
   the nils the program writes, then the ones the analysis cannot bound. */
enum {
  NFW_NONE,      /* not nil */
  NFW_NIL,       /* a nil written: a literal, an empty body, a bare return */
  NFW_NO_ELSE,   /* an if, unless or case with no branch for the other case */
  NFW_SAFE_NAV,  /* a `&.` call */
  NFW_UNSET,     /* a local's read that can run before any write (the
                    definite-assignment walk, a `||=` slot) */
  NFW_ELEM_NIL,  /* an element of an Array the program stores nil into or
                    leaves a gap in (a block parameter an iteration over it
                    binds, an element read or pick out of it) */
  NFW_TAKEN,     /* a pop, shift, delete_at or delete of an object Array,
                    which answers nil once the Array is empty, the index is
                    outside it or no element is equal */
  NFW_ELEM,      /* an element read or a pick that can miss (Array, Hash,
                    String) */
  NFW_GLOBAL,    /* a global, or the main object's ivar, read where no write
                    can be shown to run first (a method's read of one) */
  NFW_IVAR,      /* an ivar some class's initialize does not set first, or one
                    of a class or a module */
  NFW_CALLER,    /* a parameter a caller the analysis does not see binds (a
                    send, a method(:m), a proc or a lambda, a callback) */
  NFW_OPAQUE,    /* a value the analysis does not model: a builtin's answer, a
                    splat's element, a pattern's binding, a yield's value */
  NFW_GUARDED    /* (nil_fact_why only) not nil: a guard narrowed the read */
};
int nil_fact_why(const Compiler *c, int node);
/* May node's value be a nil the program itself leaves: one of NFW_NIL ..
   NFW_UNSET, not a nil the fact cannot bound? */
int nil_fact_written(const Compiler *c, int node);
int nil_fact_string_key(const Compiler *c, int node);
int nil_fact_printed(Compiler *c, int id);
int nil_fact_block_value(Compiler *c, int id);
/* Can an element of Array node `node`'s value be nil: one whose elements
   are pointers that the program stores nil into or leaves a gap in
   (NFW_ELEM_NIL's Arrays)? */
int nil_elem_fact_node(const Compiler *c, int node);
/* Does the fact track a value of type t: an object, or a builtin held as a
   pointer that is NULL for nil (a String, an Array, a Hash, an IO)? */
int nil_fact_tracked(TyKind t);

/* One post-convergence bind pass fills UNKNOWN params from empty
   array-literal args (fst([]) with def fst(a) = a.first). */

/* Unified value type of a slot's `recv[k] = v` writes; nwrites (optional)
   reports how many contributed, so a caller can tell "no evidence" from
   "evidence not derived yet". Defined in analyze_pass.c. */
TyKind aset_value_type_ex(Compiler *c, int recv, int *nwrites);
TyKind local_aset_key_type(Compiler *c, Scope *sc, const char *name, int *nwrites);

/* Run inference over the whole program: register locals, reach a fixpoint
   on their types, and fill the node type cache. */
void analyze_program(Compiler *c);
int lower_rows_check(const NodeTable *nt);   /* SPINEL_LOWER_ROWS_CHECK: the parse's lowering rows against the node's */
/* The program as written gives no class a method named `nm`, beyond `defs`
   (0 or 1) defs of that name: read ahead of the desugars, by absence. */
int an_prog_never_gives(const char *nm, int defs);
int an_prog_names_method(const char *nm);
/* ...by a word that gives, takes away, renames or hides a method (an alias, an undef,
   define_method, a visibility word), or names methods by a computed name at all */
int an_prog_meta_names_method(const char *nm);
/* May a Symbol or a String of the program run a method named `nm`? Read ahead of the desugars: unless the program
   names methods by a computed name (Compiler.names_by_value) or runs code the load record has not seen
   (elab_runs_unseen), only a Symbol that a by-name word takes as its argument or receiver (a send, a Method maker,
   an enum_for, an inject, a to_proc, an alias_method or a delegator), an alias's or a block-pass's runs one; a String
   at such a site is a computed name. A Symbol held as data (a Hash key, `p :name`), an attribute declaration's, a
   visibility call's or a define_method's names a method it does not run. A Symbol or a String a pass made, which
   the program's text does not spell, may run its method. NULL: yes. */
int an_name_run_spelled(Compiler *c, const char *nm);
/* Kernel itself as call id's constant receiver (analyze_util.c) */
int an_kernel_backtick_recv(Compiler *c, int id, int recv, int fresh, int in_default);
int *an_blank_slates_lacking(Compiler *c, const char *name, int *n);
/* The argument shape of a `super` in a ` override (analyze_util.c) */
int an_super_backtick_shape(Compiler *c, int id, const Scope *s, int *arg);
/* Can spawn check unknown option keys after the Ruby wrappers have
   processed the Hash without a program method changing the result? */
int an_spawn_check_keys(Compiler *c);
int an_prog_meta_by_value(void);
int an_prog_gives_by_value(void);   /* does the program define or rename a method by a name it computes? */
/* A single word-sized Integer literal, including nested parentheses. */
int an_pow_literal(const NodeTable *nt, int id, long long *value);
/* the timeout: value of a call in Queue's timed pop / push form, -1 otherwise
   (analyze_infer.c) */
int an_queue_timeout_arg(const NodeTable *nt, int id);
/* the keyword Hash of a call in one of Queue's keyword forms (any keywords),
   -1 otherwise (analyze_infer.c) */
int an_queue_kw_hash(const NodeTable *nt, int id);
/* a push onto a typed Array a builtin call just built, given an element of
   another kind: it answers the general Array (analyze_infer.c) */
int an_push_widens_fresh(Compiler *c, int id);
/* ...and onto one a boxed receiver's builtin built (`x.to_s.scan(re) << 99`
   with x.to_s boxed): the kinds the push stores (AN_LIFT_*), for which the
   receiver's builtin arms box their typed Array as the general one
   (analyze_infer.c) */
enum { AN_LIFT_INT = 1, AN_LIFT_FLOAT = 2, AN_LIFT_STRING = 4, AN_LIFT_SYMBOL = 8, AN_LIFT_OTHER = 16 };
int an_push_lifts_boxed(Compiler *c, int id);
/* The parameter of a literal lambda that an `in` arm's pattern (or the one
   under its guard) calls with the subject, as Proc#=== does: exactly one
   required parameter the body does not assign, a body that leaves only by its
   last value, and no === of the program's own on Proc. Analysis types that
   parameter from the subject and codegen inlines the call; any other lambda pattern is left as
   it was. Its RequiredParameterNode, or -1 (analyze_pass.c). */
int case_in_lambda_param(Compiler *c, int lam);
/* the value of node n is dropped where it is: a statement's, a loop
   body's, an ensure clause's (an_value_dropped, analyze_infer.c) */
int an_node_dropped(Compiler *c, int n);
/* the outermost node whose value node n's value is, through conditionals'
   arms and the right of `&&` or `||`; -1 past the tested left of `||`
   (an_value_top, analyze_infer.c) */
int an_value_top(Compiler *c, int n);
/* True if a regex source contains a capturing group: an unescaped '(' that
   isn't the start of a non-capturing/extension group '(?...'. scan returns
   nested arrays for capturing patterns, which the str_array path can't model. */
int an_re_has_captures(const char *src);
int an_send_name_is_computed(Compiler *c, int arg);
int an_send_computes_name(Compiler *c, int id, int arg);
int class_is_string_sub(Compiler *c, int k);   /* is class k below String (`class Name < String`)? */
/* Runtime method edits on self. dedit_shape classifies a call with its
   written name. dedit_edit_call also checks possible argument values. */
enum { DEDIT_UNDEF = 1, DEDIT_REMOVE, DEDIT_VIS, DEDIT_ALIAS, DEDIT_SDEF };
int dedit_edit_call(Compiler *c, int id);
/* The visibility names node v may hold, as bits 1 << BVIS_*; 0 when it may hold anything else. */
int dedit_vis_values(Compiler *c, int v);
int dedit_edit_used(Compiler *c);
int dedit_shape(Compiler *c, int id, const char *name);
int dedit_vis_any(Compiler *c);
int dedit_undef_any(Compiler *c);
/* A receiver dependency in the node itself. A visibility guard added
   during emission can require a capture even for an explicit receiver. */
static inline int an_node_uses_self(const NodeTable *nt, int id, NodeKind k) {
  return nt_is_ivar_kind(k) || nt_is_super_kind(k) || k == NK_SelfNode ||
         (k == NK_CallNode && nt_ref(nt, id, "receiver") < 0);
}
int an_recv_reads_self(const NodeTable *nt, int recv);
int an_call_vis_exempt(const NodeTable *nt, int id, int recv);
int dedit_call_vis_exempt(const NodeTable *nt, int id);

/* Is `arg` a read of the name parameter of the method_missing it stands in
   (its first required parameter, or the first of its rest where it has no other, `*args` or `args[0]`, which nothing in the
   method binds again or changes)?
   A send of it forwards the names the method_missing is handed. */
int an_missing_name_param(Compiler *c, int arg);
/* ...or of a copy of one that takes its block as a Proc (`method_missing#pf`)? */
int an_missing_name_param_any(Compiler *c, int arg);
/* Is sc a method_missing, or a copy of one: its Proc form (`method_missing#pf`), an arm of a conditional one
   (`method_missing#__cond1`)? A program's own `define_method(:"method_missing#x")` is none. */
int an_scope_is_mm(Compiler *c, const Scope *sc);
/* ...and the one that calls the arms, handing each what it was given (disp_def_build)? None where an alias of a
   method_missing may be handed any name. */
int an_scope_dispatches_mm(Compiler *c, const Scope *sc);
/* Can the name `nm` be handed to a method_missing that forwards the names it
   is handed (compute_reachable)? The arm of a name that cannot is not emitted. */
int an_fwd_name_arrives(const char *nm);
/* Does the program hold a forwarding method_missing's arm (desugar_dynamic_send)? */
extern int g_dsend_fwd_arms;
/* Is scope si an iterator synth_struct_each generated, not a def? */
int scope_is_struct_synth(Compiler *c, int si);
int an_str_mutator_name(const char *nm);
int an_str_changing_name(const char *nm);
typedef struct { int unknown, n; TyKind ty[4]; } DynParams;
void dyn_blk_params(Compiler *c, int mi, int k, DynParams *out);
/* The code under node may append to local vn in place, or hand it to a
   parameter that appends to it: 1 also for a subtree too deep to be walked
   to the bottom */
int an_subtree_may_lend_local(Compiler *c, int node, const char *vn);
int refl_im_params_call(Compiler *c, int id);
int an_indexed_each_source(const NodeTable *nt, int recv);
/* The absolute path a whole-file read in a required library names, from an absolute literal or
   File.expand_path("...", __dir__) (malloc'd), or NULL. */
char *an_library_read_path(Compiler *c, int nid);
void an_node_dir(const NodeTable *nt, int id, char *dir, size_t cap);
/* The builtin answer t of the call id on a boxed receiver, or TY_POLY where a
   method of the name the receiver may reach answers another type. */
TyKind an_poly_concrete(Compiler *c, int id, const char *name, TyKind t);

#ifndef SP_CODEGEN_TU
/* Infer (and cache) the type of node `id`. Used during analysis; codegen
   reads the settled results via Repr / CallPlan (cg_infer_calls == 0). */
TyKind infer_type(Compiler *c, int id);
#endif
/* Does a receiver of type `rt` have a real method named `name`, among the
   per-call-site-cloned generic Enumerable names (analyze_desugar.c's
   builtin_enum_name_index list) or transform_keys!/transform_values!?
   Used by rt_probe_answer (analyze_desugar.c) for a respond_to? probe on
   one of these names, which the one-shot rewrites that actually type
   them never reach (K-026 cause A). */
int rt_probe_answer(Compiler *c, int id, int *yes);   /* the respond_to? probes' answer: 1 when a probe types or a builtin receiver has the name (*yes); 0 where none was synthesized */
int enum_unrename(NodeTable *nt, int id);
/* empty infer_type's memo of earlier queries' answers: the start or end of
   a pass whose writes are not all counted (#8852) */
void infer_memo_boundary(void);
void infer_memo_forget_since(Compiler *c, unsigned long at);
/* A pure read of the settled analysis (repr_of) asks its questions between
   an_pure_read_begin and an_pure_read_end. infer_type answers as usual but
   records nothing it derives: not the node-type cache, a poly call's
   builtin answer, --plan-check's call records, a block parameter's pinned
   type, the narrowing memo or a call's alias resolution (its name and
   builtin_only, kept for the inference asking). So asking cannot change
   what codegen reads next. They nest. */
void an_pure_read_begin(void);
/* pin one node against infer_type recording its answer; returns the previous pin */
int an_pin_node(int id);
void an_pure_read_end(void);
/* Read a recorded arm, or measure an unrecorded signature under
   the current view without publishing it as a fact about the site. */
TyKind an_read_builtin_arm(Compiler *c, int id, int omit_block);
TyKind an_read_builtin_behind_root(Compiler *c, int id, int omit_block);

/* String#lines' argument shapes besides none: (sep), (chomp: ...) and
   (sep, chomp: ...), sep a String -- what a boxed receiver takes the
   typed String path for. */
int poly_lines_args(Compiler *c, int argc, const int *argv);
int lines_sep_ty(Compiler *c, int a);

/* `recv` is a blockless call making an Enumerator that yields two values per
   element: each_with_index, with_index, each_with_object, with_object. */
int enum_pair_source_call(const NodeTable *nt, int recv);
int enum_pair_spread_iter_name(const char *name);   /* a call whose block a step's several values spread into */

/* map and the selecting Enumerables, which a boxed Array answers a blockless
   call of with an Enumerator, as it does each (analyze_infer_recv.c) */
int poly_blockless_enum_name(const char *name);
int an_range_sub_own_each(Compiler *c, int k);   /* a subclass of Range with an #each of its own below Range */
/* Is a block_given? or an iterator?, bare or on self, in the subtree at node (no nested def's or class's)? */
int an_subtree_asks_block_given(const NodeTable *nt, int node);
int poly_blockless_walk_enum_name(const char *name);

/* True when node `id`'s value, held in an unboxed scalar slot, can be the
   nil it carries beside the value (an sp_oint / sp_ofloat). The slot type alone
   cannot say -- an `Integer?` and an `Integer` are both TY_INT -- so codegen
   asks this before choosing between sp_box_int and sp_box_oint at a poly
   boundary. Valid only after analyze_program has settled the marking. */
int nn_bigint_can_be_nil(const NodeTable *nt, int v);
int nullable_int_value(Compiler *c, int id);
int box_nullable_arg(Compiler *c, int v);
/* Same as nullable_int_value, except when id == builtin_call the program's
   methods and readers of the name are not targets (used by poly dispatch
   builtin arms re-entering the call node). Pass -1 for normal queries. */
int nullable_int_value_for(Compiler *c, int id, int builtin_call);
/* Whether the poly dispatch of call id can itself answer a nil scalar (a
   method answering nil or a reader over a scalar field), not counting the
   nil a safe-navigation guard adds. */
int an_poly_dispatch_nullable(Compiler *c, int id, const char *name);
/* Does an arm of the switch a call with a block takes, its method mi or an
   override below class cid, take a block that can answer nil, so that the
   call's value may be that nil? */
int an_dispatch_hands_block_nil(Compiler *c, int call, int cid, int mi, const char *name);
/* Is instance method mi an override: of a method its class inherits, or of
   Object's or a top-level def's? */
int an_scope_overrides(Compiler *c, int mi);
/* 1: the typed Integer-valued Hash `node` evaluates to (TY_STR_INT_HASH /
   TY_INT_INT_HASH) may hold a nil VALUE; 0 for every other kind and for
   node < 0 (DESIGN.md D3b-ii) */
int hash_vals_nullable(Compiler *c, int node);
/* The same, asked of the variable rather than of the read: what it can hold
   anywhere, the nil narrowing's facts left out. */
int nullable_int_value_raw(Compiler *c, int id);
/* `@x = v` at write node id leaves @x's nil bit clear, as it already was */
int nn_ivar_write_keeps_clear(Compiler *c, int id);
/* `a[i]` on a pointer array proven to read within it (no nil past the end) */
int an_elem_read_in_bounds(Compiler *c, int id);
/* is the Integer expression `id` shown >= 0 by the nil-narrowing facts (a literal, a local the walk knew non-negative, `hi - lo` of ordered locals, a sum or product of such, abs, a builtin container's size)? */
int an_int_nonneg(Compiler *c, int id);
/* is position pos of a multiple assignment's value, read from a constant Array of a proven length, within it and no nil (a position from the end is not asked)? */
int masgn_const_elem_in_range(Compiler *c, int value, long long pos);
int nil_object_own_call(Compiler *c, int id);
int scalar_nil_only_call(Compiler *c, int id, TyKind rt);
int nil_object_match_call(Compiler *c, int id);
int an_builtin_reopen_answers(Compiler *c, int id, const char *name, int recv, TyKind rt, int bonly);   /* analyze_infer.c */
int nullable_scalar_nil_only_call(Compiler *c, int id);
int nullable_int_elem_array(Compiler *c, int node);
/* A boxed local proven to hold only arrays or nil, safe for direct indexing. */
int expr_is_arr_or_nil(Compiler *c, int v);
/* an Array literal with an element and no splat: it is never empty */
int array_literal_filled(const NodeTable *nt, int v);
int elem_nil_reach_expr(Compiler *c, int v);
TyKind tuple_elem_read_unboxed(Compiler *c, int node);

/* Re-infer every node of the subtree at `id` (children first), refreshing the
   whole type cache under the CURRENT scope-local types. The shadow-typing
   emitters (a block param pinned to the receiver's element type for the body's
   emission) need this: infer_type alone does not descend into call ARGUMENTS
   -- a call's type is its callee's return -- so an argument that reads the
   re-typed param kept its stale widened type and was passed unboxed. Stops at
   nested defs/classes (their locals are outside the shadow). */
#ifndef SP_CODEGEN_TU
void infer_subtree(Compiler *c, int id);
#endif

/* Unified type of every value-carrying `break`/`next` in a block body (not
   descending into nested blocks/loops), or TY_UNKNOWN if none. Lets a
   collecting emitter widen its element type past the tail expression so a
   `next <other-type>` is boxed rather than assigned to a mismatched temp. */
TyKind ie_block_break_next_ty(Compiler *c, int node);
TyKind then_block_value_ty(Compiler *c, int body, TyKind tail);
TyKind hash_merge_block_value_ty(Compiler *c, int id);
int miss_block_gives_no_value(Compiler *c, int blk);   /* does fetch's literal block only raise, exit or return */
/* The value type of every `next` that leaves the block whose body is `node`.
   Only `next`: a `break` leaves the ITERATOR, so its value is the iterator
   call's, not the block's. The analysis joins this with the block's tail to
   type a yield, and the emitter joins it with the same tail to type the
   splice the yield reads -- one answer for one question. */
TyKind block_next_value_ty(Compiler *c, int node);
/* The same walk reads settled types during emission. */
TyKind block_next_value_ntype(const Compiler *c, int node);
/* A block's value: its tail type joined with every `next` value, an empty
   container handed to `next` included. */
TyKind block_value_join_ty(Compiler *c, int body, TyKind tail);
/* A fold's Array or Hash accumulator beside a `next` value of another kind */
int fold_next_other_kind(Compiler *c, int body, TyKind acc);
int block_leaving_jump(Compiler *c, int blk);
int block_next_value_nullable(Compiler *c, int blk);
/* The slots a block reads under an iteration arm, resolved through the
   original Ruby names. An indexed reduction can bind two leaves. */
typedef struct {
  LocalVar *slot[3];
  TyKind type[3], saved[3];
  int changed;
  /* A numeric element narrowed from a box retains its nil bit. */
  int nullable_element, saved_nullable;
} ArmBinding;
LocalVar *tap_empty_array_slot(Compiler *c, int block, int recv);
ArmBinding tap_binding(Compiler *c, int block, TyKind receiver);
ArmBinding filter_binding(Compiler *c, int block, TyKind receiver);
ArmBinding iteration_binding(Compiler *c, int block, TyKind kind);
ArmBinding element_binding(Compiler *c, int block, int recv);
/* Is binding b's first parameter a boxed slot the block (a nested block of it, past the split of a direct write)
   writes over an element of another kind: one the walk binds boxed rather than shadowing it with the element's type? */
int arm_param_kept_boxed(Compiler *c, int block, const ArmBinding *b);
ArmBinding comparator_binding(Compiler *c, int block, TyKind elem);
ArmBinding boxed_merge_binding(Compiler *c, int block);
ArmBinding hash_block_binding(Compiler *c, int block, TyKind hash_ty, int solo_mode);
ArmBinding int_elem_binding(Compiler *c, int block, int count);
/* Install or restore the same slots in analysis and its scoped view. */
void arm_bind_slots(const ArmBinding *binding, int restore);
ArmBinding fold_binding(Compiler *c, int block, TyKind acc, TyKind elem, int indexed);
ArmBinding indexed_terminal_binding(Compiler *c, int block, TyKind elem);
TyKind fold_accumulator_after_body(Compiler *c, TyKind acc, int tail);
TyKind fold_probe(Compiler *c, int block, TyKind acc, TyKind elem, int indexed, const int *bb, int bn);
/* A recorded fact is borrowed. A synthetic arm, or an independent
   check, uses a temporary result owned by this read. */
typedef struct { ArmFact fact; int owned; } ArmRead;
ArmRead arm_read(Compiler *c, int block, TyKind kind, const ArmBinding *binding,
                 const int *body, int n);
ArmRead iteration_read(Compiler *c, int block, TyKind kind, int pair);
void arm_read_release(ArmRead *read);
typedef struct {
  TyKind acc;
  int empty_array, empty_hash, boxed_string;
} FoldSeed;
FoldSeed fold_seed(Compiler *c, int id, int block, int init, int tail, TyKind elem, int indexed);
int fold_seed_slot_has_no_nil(TyKind t);
int fold_block_may_answer_nil(Compiler *c, int blk);
TyKind block_store_value_ty(Compiler *c, int body, int tail, TyKind joined, TyKind elem, unsigned *num);

/* True if CallNode `id` is an Enumerable method on a Range that spinel does not
   handle natively but supports on arrays -- served by materializing the range
   to an int array (both inference and codegen then treat the receiver as an int
   array). Excludes range-native methods (each/map/select/sum/min/count-no-arg). */
int range_enum_redispatch(Compiler *c, int id);
int hash_enum_redispatch(Compiler *c, int id);
int range_hop_maybe_open(Compiler *c, int n);   /* a to_a put in front of a Range that may have an open side? */
int prog_may_own_name(const NodeTable *nt, const char *nm, int an);   /* may the program give an object its own nm? */
int an_reopen_owner(Compiler *c, int id, int cn);   /* a builtin class reopen's method of the call's name, or -1 */
int an_reopen_owner_named(Compiler *c, int id, int cn, const char *name);
/* Settled Range facts for signature output. An Integer Range can
   retain a Float endpoint that is invisible through its carrier. */
int an_rbs_range_may_end_float(Compiler *c);
int an_rbs_range_result_uncertain(Compiler *c, const Scope *s);
int range_lit_float_end(Compiler *c, int recv);   /* (1..5.5): the Float end node, else -1 */
int an_frange_minmax_poly(Compiler *c, int recv);   /* its #minmax may pair an Integer bound with a Float */
int an_frange_may_int(Compiler *c, int recv);   /* the Float Range recv holds may have an Integer bound (-Float::INFINITY..5) no literal shows */
int an_range_may_fend(Compiler *c, int recv);   /* the Integer Range recv holds may keep a Float end (1..2.5, 1..Float::INFINITY) */
int range_lit_endless(Compiler *c, int recv);     /* (1..): an endless literal with a begin */
int range_lit_endless_each(Compiler *c, int recv); /* ... or an Integer begin up to Float::INFINITY, for Range#each */
int range_lit_int_end(Compiler *c, int recv);      /* a literal with an Integer end: a walk of it stops inside the word */
int range_lit_steps_floats(Compiler *c, int recv); /* ...with a Float end, which a step walks in Floats */
int range_lit_ends_pending(Compiler *c, int recv); /* a literal with an end untyped yet or an object: maybe no Integer Range (2: endless) */
int range_lit_int_span(Compiler *c, int recv);     /* ...with an Integer begin: -1 if not, else whether exclusive */
/* A literal or a local whose sole value is a literal with reusable
   endpoints. The receiver itself may still have effects. */
int range_lit_node(Compiler *c, int recv);
int range_lit_beginless(Compiler *c, int recv);
int reduce_tail_from_acc(Compiler *c, int tail, const char *accp, TyKind seed);

/* A `break v` that leaves the loop whose body (or predicate) is `root`. */
int loop_has_valued_break(Compiler *c, int root);
int loop_answers_nil(Compiler *c, int v);
/* A rescue modifier's nil-typed try that answers its nil on some path
   (analyze_infer.c): one of its value positions does. */
int rescue_try_answers_nil(Compiler *c, int e);
/* A `while true` / `until false` with no break of its own: it never
   completes normally, so it answers no value. */
int loop_never_completes(Compiler *c, int node);
/* True if CallNode `id` takes a literal block whose body has a top-level
   break and is an inlined iterator the break wrapper should catch (a real
   receiver, not instance_exec/eval). When true, the call returns the break
   value on break, so its result type widens to poly. */
int call_breaks(Compiler *c, int id);
int an_poly_str_upto(Compiler *c, int id);   /* a boxed upto a String receiver may take */
int an_poly_str_upto_emits(Compiler *c, int id);   /* ...the same at emission, whatever the program defines */
int an_int_step_range_chain(Compiler *c, int id); /* a blockless times/upto/downto kept as its Range */
int an_blockless_tuples_kept(Compiler *c, int id); /* a blockless combination & co. kept as its Array */
/* Scope of an inline-able yielding user method a block-bearing CallNode
   resolves to (its literal block is spliced at yield sites), else -1. */
int call_user_yield_mi(Compiler *c, int id);
/* True if scope `scope_idx` contains an explicit `return`. */
int scope_has_return(Compiler *c, int scope_idx);
/* When set, the call_breaks override in infer_call is suppressed so the
   wrapper can compute the call's normal (no-break) result type. */
/* Recompute a node's type without consulting the cache (used by the break
   wrapper with g_infer_ignore_brk set to recover the normal result type). */
TyKind infer_uncached(Compiler *c, int id);
/* infer_type answered node id as an Array subclass instance's Array (#7449) */
void an_ary_viewed_mark(Compiler *c, int id);
int an_ary_viewed(Compiler *c, int id);
/* Does a class below k answer the op-write id's `[]` or `[]=` with its own,
   ahead of the builtin's k has? */
int an_ixw_user_below(Compiler *c, int id, int k);
/* Pin/read the receiver node the inference should answer as `kind` while
   codegen re-enters a typed emitter for a boxed receiver (the face table in
   types.h). Node -1 clears the pin. */
/* The face kind node is pinned to (the face table, types.h): the innermost
   pin, codegen's on the view stack (view_push_face) or inference's own
   (an_face_push / an_face_pop), answers for its node; TY_UNKNOWN for any
   other node, or when none is pinned. face_active() says whether one is. */
TyKind face_of(int node);
int face_active(void);
/* how many codegen views are open (codegen_view.c): a view pins nodes'
   types while an arm is emitted, 0 outside the emission */
int view_depth(void);
const char *view_swap_target(Compiler *c, int node, int include_index_ctor);
const char *view_swap_name(Compiler *c, int node);
void an_face_push(int node, TyKind kind);
void an_retype_push(int node, TyKind kind);   /* a pin that is no face (a Range subclass instance as its Range) */
void an_face_pop(void);
int an_face_pinned(int node);
int view_face_top(int *node, TyKind *kind);   /* codegen_view.c */
int view_in_typed_face(void);                 /* codegen_view.c: a typed face of a boxed value is open */
int view_face_top_is_retype(void);            /* codegen_view.c: the top face only retypes its node */
/* Name of a block's idx-th required parameter, or NULL. */
const char *block_param_name(Compiler *c, int block, int idx);
int native_call_ret_plain_num(Compiler *c, int v);   /* a native method declared :int / :float */
int param_strict(Compiler *c, int mi, int k, const char **what, int *ord);   /* a parameter whose nil raises at its first use */
int block_param_used_up(Compiler *c, int blk, const char *nm, int value);
/* May the body of `loop { }` call loop_call raise StopIteration, which
   Kernel#loop rescues (analyze_util.c)? 0 only when nothing in it, nor any
   method it calls by name, can: its emitters then open no setjmp frame. */
int loop_may_stop(Compiler *c, int loop_call);
/* Before the types are inferred: mark each `loop` whose value is read and that a StopIteration may end, whose answer is
   then that exception's result, so boxed. With no type known a call is any method's of its name, so none is missed. */
void mark_stopped_loops(Compiler *c);
/* The name of a numbered block parameter (`_1`..`_9`) on this parameters node:
   the slot its block owns (`B<n>_<tag>__1`). Every site that needs the name goes here. */
const char *numbered_param_name(Compiler *c, int params_node, int idx);
/* Name of a block's trailing rest parameter (`|*a|`), or NULL. */
const char *block_rest_name(Compiler *c, int block);
/* A literal block that takes no values: no parameters, or locals only. */
int block_takes_no_values(Compiler *c, int block);
const char *block_opt_name(Compiler *c, int block, int idx);
int call_plain_argc(Compiler *c, int call);
const char *block_post_name(Compiler *c, int block, int idx);
int block_lone_rest(Compiler *c, int block);
int block_rest_marker(Compiler *c, int block);
int block_lead_only(Compiler *c, int block);
int product_block_binds_elems(Compiler *c, int block);
int block_auto_splats(int P, int O, int Q, int R);
int block_no_keywords(Compiler *c, int block);
void block_fill(int P, int O, int Q, int R, int n, int *ot, int *ps);
/* The value of local read x's one write ahead of it, or -1. */
int local_sole_write(Compiler *c, int x);
/* The array literal a splat of this local is sure to spread, or -1. */
int splat_local_sure_lit(Compiler *c, int x);
const char *block_kwrest_name(Compiler *c, int block);
int block_opt_default(Compiler *c, int block, int idx);
const char *block_keyword_name(Compiler *c, int block, int idx);
int block_keyword_node(Compiler *c, int block, int idx);
int block_keyword_default(Compiler *c, int block, int idx);

/* True if `id` is a `proc {}` / `lambda {}` / `Proc.new {}` literal (a CallNode
   whose block becomes its own lowered proc fn), or the `Proc` constant. Declared
   here (not analyze_internal.h) so codegen can distinguish an inlined iteration
   block from a nested proc/lambda literal. */
int is_proc_constant(const NodeTable *nt, int n);
/* Shape shared by analysis and emission for a lambda, a proc call,
   or a block lifted directly into a Proc. */
int a_proc_params_node(Compiler *c, int create);
int a_proc_body(Compiler *c, int create);
int is_proc_literal(Compiler *c, int id);
/* Can the callable call id forwards (`a.m(&b)`) be nil at run time? The
   enclosing method's own block is where some call enters the method
   without a block or with a callable that may be nil, read from every
   call that reaches it (its name or an alias's, a `super`, a send; a
   Method of it or a computed name may enter it either way); a Symbol, a
   proc or lambda literal, a method(:x) and a local every write of which
   is one, written as a statement of its method's or file's body, are not;
   any other value (a parameter, an ivar, a call's answer, a local set
   under a branch) may be. Nor is the method's own block where a guard
   before the forward returns when it is nil (`return x unless blk`,
   `return x if blk.nil?`, `unless block_given?`), or the forward is in a
   branch taken only with it (`blk ? a.map(&blk) : x`), and the method
   writes no other value into it. */
int an_fwd_block_may_be_nil(Compiler *c, int id);
/* May builtin `name`, called at `id`, run a method the program gives a builtin class? */
int an_prog_reopens_into(Compiler *c, int id, const char *name);
/* Call id forwards its method's own block parameter by name (`&blk`, not
   an anonymous `&`, which the forward desugar always turns into a yield). */
int an_fwd_block_is_named_param(Compiler *c, int id);
/* Call id's `&` operand is a callable value of its own (a Proc, a Method
   or a Curry: `&->(x) { }`, `&pr`, `&method(:puts)`), not the method's
   block parameter and not a Symbol, which the forward desugar takes. */
int an_fwd_block_callable_value(Compiler *c, int id);
/* Does call id's `&` operand hold nil at each call of its method: a block parameter no call of the method
   fills, or a local only nil is written to? It then hands on no block, wherever the call goes. */
int an_fwd_block_always_nil(Compiler *c, int id);
/* Does scope s write local xn (its block parameter's name) anywhere? */
int an_block_param_written(Compiler *c, const Scope *s, const char *xn);
/* Does each call entering method s hand it no block, a literal block, or a Proc or nil? */
int an_block_param_callers_callable(Compiler *c, const Scope *s);
/* A `Hash.new { }` default block lowered to a real proc (analyze_util.c);
   codegen emits it that way. */
int hash_new_block_is_proc(Compiler *c, int id);
int an_hash_merge_source_list(const NodeTable *nt, int id);
/* A conflict block must be captured when the update uses the runtime
   loop. A typed source can widen inline if the destination can store
   both its keys and its boxed values. A to_hash conversion is separate. */
typedef enum { HASH_UPDATE_DIRECT, HASH_UPDATE_WIDEN, HASH_UPDATE_RUNTIME } HashUpdateLayout;
static inline HashUpdateLayout hash_update_layout(TyKind dst, TyKind src) {
  if (src == dst) return HASH_UPDATE_DIRECT;
  if (src == TY_POLY) return HASH_UPDATE_RUNTIME;
  if (!ty_is_hash(src)) return HASH_UPDATE_DIRECT;
  if (src != TY_POLY_POLY_HASH && ty_hash_val(dst) == TY_POLY &&
      (dst == TY_POLY_POLY_HASH || ty_hash_key(dst) == ty_hash_key(src))) return HASH_UPDATE_WIDEN;
  return HASH_UPDATE_RUNTIME;
}

/* Element type an `each_with_object([])` accumulator is filled with, inferred
   from how the memo param is pushed to (following a forwarded callable's body).
   TY_UNKNOWN when undetermined; callers default an empty `[]` to int_array. */
TyKind ewo_memo_elem_type(Compiler *c, int callid);

/* For a curry-application node, whether it completes the curry (reaches the base
   proc's arity) and the proc's return type. Returns 1 for a recognized chain. */
int curry_apply_info(Compiler *c, int node, int *out_complete, TyKind *out_ret);
int curry_count_max(Compiler *c, int recv);
int an_program_builds_methods(Compiler *c);   /* the program builds Method objects at all */
int an_program_names_name_error(Compiler *c);   /* the program names NameError or NoMethodError */
int an_program_sees_close(Compiler *c);   /* an ensure of the program's can run when an Enumerator's walk is closed */
int an_program_makes_dir(Compiler *c);   /* the program names Dir anywhere */
int an_program_names_path_exc(Compiler *c);   /* the program names LoadError, SyntaxError or ScriptError */
int an_program_makes_bsearch_enum(Compiler *c);   /* Array#bsearch without a block, anywhere */
int an_program_makes_collector_enum(Compiler *c);   /* a blockless, argless map, select, index, ... anywhere */
const char *enum_walk_name(Compiler *c, int id, int recv, const char *name);
int an_program_reads_enum_block_shape(Compiler *c);
int an_each_collector_arm(Compiler *c, int id);   /* an `each { }` a collector's Enumerator takes as a proc */
int an_enum_each_source(Compiler *c, int recv);   /* the Enumerator an `each { }` on recv walks, or -1 */
int an_block_in_collector_arm(Compiler *c, int id); /* its block also runs as a proc beside the inline walk */
int an_block_value_dropped(Compiler *c, int id); /* Ruby throws away every answer of call id's literal block */
int an_blockless_chunk_raises(Compiler *c, int id);   /* a blockless chunk_while / slice_when: ArgumentError */
int an_blockless_bang_enum_name(const char *nm);   /* map!, select!, ... whose blockless Enumerator holds its receiver */
int an_boxed_bang_enum(Compiler *c, int id);   /* boxed receiver uses the builtin Enumerator */
int an_program_makes_io(Compiler *c);   /* a boxed value may be an IO (a syntactic test) */
int an_program_makes_bigint(Compiler *c);   /* a boxed value may be a Bignum in the default mode */
int an_named_code_makes_bigint(Compiler *c);   /* the same, but for methods nothing names */
int an_program_makes_complex(Compiler *c, const NodeTable *nt);   /* the program builds a Complex */
int an_range_lit_may_open(Compiler *c, int rn);   /* a Range literal with a side that may be absent, nil or an infinite Float */
int an_program_makes_open_range(Compiler *c);   /* the program may build an endless or beginless Integer Range */
int an_poly_size_may_be_inf(Compiler *c, int recv);   /* a boxed receiver's size or count may be Infinity */
int an_zero_arg_builtin_shadowed(Compiler *c, const char *name, int argc);
/* Does a def's parameter list (its ParametersNode pn, -1 for none) take no
   argument it must be given: no required or post-splat positional, no
   required keyword? */
int def_params_all_optional(const NodeTable *nt, int pn);
int an_user_recv_defines_method(Compiler *c, const char *name);
/* Can a value the program makes answer lazy with a method of the program's (a class of it that has one is
   instantiated, a module, a reopened builtin or the top level)? A boxed source's lazy chain fuses where not. */
int an_lazy_user_live(Compiler *c);
/* ...one that `src.lazy` may reach (not where desugar_lazy_values found it to be the builtin's) */
int an_lazy_user_live_at(Compiler *c, int src);
/* `<boxed>.binding.receiver` keeps the ordinary dispatch where a class of the
   program has a `binding` of its own: the fused read answers a Proc's
   alone (proc_binding_selves) */
int an_proc_binding_poly_user(Compiler *c);
/* obj.methods / public_methods / singleton_methods on an instance of `cid`
   fold to a static symbol list */
int an_object_methods_listable(Compiler *c, int id, int cid, const char *name);
int an_blank_slate_kernel(Compiler *c, int cid);   /* class cid below `< BasicObject`: 1 Kernel surely in its chain, 0 surely not, -1 neither or no such class */
int an_ivar_reflection_spelled(Compiler *c);   /* a computed name may be an ivar reflection's: the program spells one */
int an_object_methods_all_arg(Compiler *c, int cid, int argc, const int *argv);
int an_poly_object_methods_listable(Compiler *c, int id, const char *name, int argc, const int *argv);   /* a boxed receiver's list, per class it can hold */
/* obj.methods / public_methods on a builtin value: the core class it lists as */
const char *an_value_methods_class(Compiler *c, int recv, TyKind rt, const char *name, int argc,
                                   const int *argv);
const char *an_value_methods_class_at(Compiler *c, int id, int recv, TyKind rt, const char *name, int argc,
                                      const int *argv);
int an_class_method_list_foldable(Compiler *c, const char *name, int recv, int argc, const int *argv);
int an_class_arm_unlisted(Compiler *c, const char *name, int recv, int argc, const int *argv);   /* singleton_methods of a class whose list is not made, in the arm a value of any kind takes when it is that class: raised there, where the call of the constant itself is refused */

/* Class index when a receiverless instance_eval/exec resolves to self, else -1. */
int ie_implicit_self_class(Compiler *c, int id);
int ie_caller_class_value(Compiler *c, int id);
int ie_mixed_class_target(Compiler *c, int id);
int ie_on_main(Compiler *c, int call);   /* an instance_exec or instance_eval whose block runs on main, written at main? */
int ie_poly_self_classes(Compiler *c, int call, const char *name, int body, int *out, int max,
                         const char **need);
typedef struct { int *snapshot; int poly_else; } IeBody;
IeBody ie_body_retype(Compiler *c, int body, int cls, int fallback);
void ie_body_restore(Compiler *c, IeBody state);

/* instance_exec keyword-arg helpers: the call's trailing KeywordHashNode (or
   -1), and the value node bound to a keyword name within it (or -1). */
int ie_call_kwhash(Compiler *c, int id);
/* What a parameter node the desugar made or named stands for, as its
   "desugared_param" mark says (desugared_param_name) */
enum { DPN_OWN, DPN_WRITTEN, DPN_NAMELESS, DPN_NONE };
int desugared_param_name(const NodeTable *nt, int p, const char **written);
/* Visit the public parameters of a ParametersNode in Ruby reflection order.
   The name is NULL for a nameless slot. Return the Proc arity for this view. */
typedef void (*ParamVisitor)(void *data, const char *kind, const char *name);
/* Is nm one of Struct's own instance methods that a super from an object's own def reaches (sg_guard_params)? */
int struct_own_method(const char *nm);
int an_each_parameter(const NodeTable *nt, int pn, int lambda, ParamVisitor visit, void *data);

int ie_kwhash_value(Compiler *c, int kwhash, const char *name);
TyKind ie_kwhash_computed_type(Compiler *c, int kwhash);
int ie_kwhash_computed_value(const NodeTable *nt, int el);

/* instance_exec trampoline body-arg resolution (mixed local/ivar/literal args):
   effective arg count, and the node to bind/emit for the p-th block param
   (caller arg substituted for a trampoline param read). -1 to bail. */
int ie_tramp_effective_argc(Compiler *c, int caller_id);
int ie_tramp_effective_arg(Compiler *c, int caller_id, int p);

/* Returns 1 if the idx-th required param is a MultiTargetNode (tuple destructure). */
int block_param_is_multi(Compiler *c, int block, int idx);

/* Returns the number of leaves in the MultiTargetNode at requireds[idx]. */
int block_param_multi_count(Compiler *c, int block, int idx);

/* Returns the name of the leaf_idx-th leaf inside the MultiTargetNode at requireds[idx]. */
const char *block_param_multi_leaf(Compiler *c, int block, int idx, int leaf_idx);

NodeKind block_arg_bool_literal(Compiler *c, int e); /* NK_NONE unless all known leaves agree */

/* Bound-Method (`method(:sym)`) resolution, shared with codegen. */
const char *method_sym_arg(Compiler *c, int node);   /* :sym arg name, or NULL */
int is_method_obj_call(Compiler *c, int node);        /* is node a method(:sym) call? */
int method_value_leaves_or_nil(Compiler *c, int mi, int *out, int cap); /* the values a method may answer, a nil adding none; -1 when unknown */
int method_obj_target_mi(Compiler *c, int node);      /* target method scope idx, or -1 */
int method_bound_copy(Compiler *c, int node, int mi);   /* mi, or the copy a bound object runs */
/* A `method(:sym)` on self (bare or `self.`) in an instance method, or on a local's or an
   ivar's read holding an object of the program's: the subclasses of the receiver's class on
   whose instances sym binds another method than the capture's own target
   (method_obj_target_mi; the proc form of a yielding one), as CRuby's lookup starts from
   the receiver's class at run time. Their class ids and methods in *cls and *mi (the caller frees both),
   their count the answer; 0 with NULLs for none or any other capture. */
int method_obj_self_family(Compiler *c, int node, int **cls, int **mi);
int method_obj_alias_owner(Compiler *c, int node, int *sg); /* the class an alias it names was made in, or -1 */
/* The class whose chain a `method(:sym)` node's lookup searched: its
   receiver's (a constant's, self's, an object's class), which a Method of a
   method it inherits or copies renders ahead of the owner, CRuby's
   `#<Class:D>(V)#v`; -1 for main's chain or none */
int method_obj_from_class(Compiler *c, int node);
const char *class_value_instance_method_sym(Compiler *c, int node); /* instance_method on a run-time class */
int class_value_bind_call_target(Compiler *c, int cap, int ci, const char *sym, int *armless);
int class_value_bind_call_static_ci(Compiler *c, int cap);
int class_value_bind_call_arm_class(Compiler *c, int cap, int k);
int class_value_bind_call_gap(Compiler *c, int node);
TyKind method_obj_adapter_ret(TyKind arr, const char *op); /* typed-array adapter Ruby return */
/* Capture sites that can supply an UnboundMethod. Caller frees *out. */
int an_unbound_method_captures(Compiler *c, int **out);
const char *dyn_instance_method_class(Compiler *c, int id, int *ci);
int an_unbound_alternatives(Compiler *c, int site, int **out);
int method_recv_node(Compiler *c, int recv);          /* the method(:sym) node behind a Method expr */
int method_recv_nodes(Compiler *c, int recv, int **out); /* every one a re-written local may hold */
int method_receiver_lookup(Compiler *c, int recv);   /* the lookup whose receiver a Method holds */
int method_recv_stamped(Compiler *c, int recv);           /* ...each from a bind site that stamps its position */
int bigint_aref_is_field(Compiler *c, int arg);   /* a Bignum's n[arg] reads a bit field (an Integer Range) */
int bigint_aref_boxed_arg(Compiler *c, int arg);   /* ...an index known only at run time, read boxed */
TyKind bigint_aref_field_type(Compiler *c, int argc, const int *argv);   /* ...its type: int for a literal width up to 31, else boxed */
int method_recv_owner_unknown(Compiler *c, int recv);     /* may a Method expr hold a builtin's whose owner no fact names */
int bam_owner(Compiler *c, int mi, const char **name);     /* the owner a builtin's or accessor's wrapper stands for */
int bam_main_singleton(Compiler *c, int mi);   /* does the wrapper stand for a method of main's singleton? */
int bam_struct_member(Compiler *c, int mi);                 /* is it a Struct member's accessor wrapper */
/* The kind of a builtin's Method wrapper, scope mi (`method(:name)` retargeted at a synthesized
   `__bam_N`): the one its maker stamped on the def, BAM_KIND_NONE for every other scope, so a program's
   own `__bam_x` method, or a parameter of that name, is no wrapper. */
enum { BAM_KIND_NONE = 0, BAM_KIND_RECV, BAM_KIND_POLY, BAM_KIND_KERNEL };
int bam_is_wrapper(const Compiler *c, int mi);       /* any kind */
int bam_recv_wrapper(const Compiler *c, int mi);     /* binds a typed receiver in its first parameter */
int bam_poly_wrapper(const Compiler *c, int mi);     /* binds a boxed receiver, read back as __bam_r[0] */
int bam_kernel_wrapper(const Compiler *c, int mi);   /* a Kernel function's: its first parameter is an argument */
int bam_binop_wrapper(const Compiler *c, int mi);    /* a fixed operand parameter follows its first */
int bam_wrapper_symbol(const NodeTable *nt, int node);   /* does the literal name a wrapper the maker retargeted */
/* A Method-typed expression's kind: an UnboundMethod (instance_method with no bind crossed, unbind), a Method (a bound
   lookup, a bind), or MK_UNTOLD */
typedef enum { MK_UNTOLD, MK_UNBOUND, MK_BOUND } MethodKind;
MethodKind method_expr_kind(Compiler *c, int recv);
int proc_to_proc_method_nodes(Compiler *c, int recv, int **out); /* the method(:sym) nodes behind <method>.to_proc */
int method_call_param_shift(Compiler *c, int mn, int mi); /* 1 when self carries param[0] (__bam wrapper) */

/* Can a call ever arrive at an instance method of class/module `ci`? Only
   through a value that is one, so a class nobody instantiates -- and that no
   instantiated class inherits from or includes -- cannot be reached. Unsure
   (out-of-range ci) answers 1. Shared by the by-reference name group
   (analyze.c) and codegen's user_defines_or_reads. */
int an_class_can_be_reached(Compiler *c, int ci);

/* Can a Class value reach a receiver the analysis cannot pin? Memoized
   alongside dynamic constructor binding; shared with boxed ivar emission. */
int class_value_escapes(Compiler *c, int cid);
int class_value_escapes_used_infer(void);

int a_block_is_lifted(Compiler *c, int id);
int a_block_taken_by_class_switch(Compiler *c, int id);   /* (analyze_capture.c) */
int an_adjacent_predicate_mode(Compiler *c, int id);

/* The parameter of Struct/Data initialize scope `s` that a bare `super`
   forwards into member `a`: the keyword of the member's name, else the a-th
   positional parameter. An index into s->pnames, or -1. When member `a` falls
   in the rest parameter, that is the index and *rest_off is the element's
   offset in it; otherwise *rest_off is -1. */
int struct_zsuper_param(Compiler *c, Scope *s, int a, const char *member, int *rest_off);
int struct_super_spreads(Compiler *c, const ClassInfo *cls, int args);
/* Does explicit `super(...)` su into a Struct's own initialize leave
   member a of class cls out, which Struct's initialize then sets nil: a
   position past the arguments, or a keyword no literal key names? Not for
   a Data (whose missing keyword raises), a `*a` / `**h` (struct_super_spreads),
   or a keyword_init: false Struct, which takes the keywords as one Hash. */
int struct_super_omits(Compiler *c, int su, const ClassInfo *cls, int a);

/* The positional binding plan of a call, shared by codegen, which renders
   it, and inference, which types the parameters from it (codegen_fold.c).
   Where one positional parameter's value comes from, in a call's layout: */
typedef enum {
  ARG_BY_NAME,    /* a keyword parameter or the **kwrest: bound by name */
  ARG_DEFAULT,    /* no argument reaches it: its default */
  ARG_NODE,       /* the argument argv[arg] */
  ARG_KWH,        /* the keyword hash, one more positional argument */
  ARG_ELEM,       /* element `arg` of the splat spread in place, or of the gather */
  ARG_REST,       /* the rest: what the layout leaves between the others */
  ARG_GATHERED,   /* the gather's element by its run-time count (emit_gathered_param) */
} ArgFrom;
/* What a call's keyword hash is to one callee (kw_plan, codegen_fold.c). */
typedef enum {
  KWH_NONE,        /* the call passes no keyword hash */
  KWH_KEYWORDS,    /* keywords: the callee declares a keyword or a **kwrest */
  KWH_POSITIONAL,  /* one more positional Hash: the callee takes no keywords */
  KWH_REFUSED,     /* a `**nil` callee: holding a key, `no keywords accepted` */
} KwhRole;
/* The positionals a keyword hash adds to the count: none, one, or one when
   the run time finds a key in it (only `**` spreads, KWH_POSITIONAL). */
enum { KWC_NONE = 0, KWC_ONE = 1, KWC_NONEMPTY = -1 };
/* The keyword decisions of one call into one callee, taken once: what the
   hash is, what it adds to the positional count, and which keywords the
   call statically gets wrong, in CRuby's order (count, missing, unknown). */
typedef struct {
  int kwh;              /* the trailing KeywordHashNode, or -1 */
  KwhRole role;
  int count;            /* KWC_*: the positionals the hash adds */
  int literal;          /* a literal key (`k: v`, `"s" => v`) */
  int spread;           /* a `**` operand: its keys are the run time's (emit_ds_kwarg_check) */
  int computed;         /* a key only the run time knows (`k => v`) */
  int nmissing;         /* required keywords no key names, when no `**` may name them */
  char missing[512];
  int nunknown;         /* literal keys no keyword takes, each as #inspect writes it */
  char unknown[512];
  int unknown_el[32];   /* ... the kwh elements holding the first 32 of them */
  char first_sym[300];  /* the first of them a Symbol, or "" */
  int args_first;       /* the keywords are judged at run time: every argument runs first */
} KwPlan;
/* The positional layout of one call into one callee (arg_layout, codegen_fold.c):
   decided once, read by each binder that walks the parameters. */
#define ARG_LAYOUT_INLINE 16
typedef struct {
  int kwh, pos_argc;    /* the trailing keyword hash (-1) and the positionals ahead of it */
  int kwh_slot;         /* the parameter the hash binds as a positional (kwh_positional_slot) */
  int bind_argc;        /* the positionals, and the hash when it binds as one */
  int rest_argc;        /* the arguments a rest and its posts are laid out over (rest_bind_argc) */
  int rest_kwh;         /* the hash a rest takes at its tail (rest_kwh_tail) */
  int gather;           /* the count is the run time's: every positional from one array */
  int gather_kwh;       /* the gather's last element is the hash: 1 when it holds a key, 2 always */
  int splat;            /* static: the argv index of the splat spread in place, or -1 */
  KwPlan kw;            /* the keyword hash's own decisions */
  int n;
  ArgFrom *from;        /* per parameter */
  int *arg;             /* ARG_NODE: the argv index; ARG_ELEM: the element index */
  ArgFrom from_inline[ARG_LAYOUT_INLINE];
  int arg_inline[ARG_LAYOUT_INLINE];
} ArgLayout;
void arg_layout(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh, int inlined,
                ArgLayout *L);
/* The layout inference types the parameters from, asked before they have
   the types it gives them. */
void arg_layout_untyped(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh,
                        ArgLayout *L);
void arg_layout_free(ArgLayout *L);
/* The parameter of user method `m` that its one positional argument binds
   to (not always the first: an optional may come before a required one),
   or -1 when none does. (codegen_fold.c) */
int arm_arg_param(Compiler *c, Scope *m);
/* The corresponding local, with its index if requested. */
LocalVar *arm_arg_local(Compiler *c, Scope *m, int *index);
/* May source `s` of a gathered call (argument s, or at pos_argc the hash
   the gather carries by gather_kwh) land in parameter i (analyze_pass.c)? */
/* Is m's parameter list the compiler's plumbing (the slots of `...` among
   them), which no splat of an unknown count binds? */
int params_synthesized(Compiler *c, const Scope *m);
int gather_reaches(Compiler *c, Scope *m, const int *argv, int pos_argc, int gather_kwh, int s, int i);
/* Does a bare `super` from `s` into `pm` pass `s`'s keywords as one more
   positional Hash? It does when `pm` takes no keyword at all (no keyword
   parameter, no `**kwrest`, no `**nil`) and `s` declares one: CRuby
   passes them as keywords, which such a method takes positionally. */
int zsuper_kw_positional(Compiler *c, Scope *s, Scope *pm);
int std_stream_boxed(Compiler *c, const char *nm);   /* $stdout/$stderr may hold a non-IO */
int gvar_has_write(Compiler *c, const char *name);   /* is global name (no `$`) assigned anywhere */
int std_stream_assigned(Compiler *c, const char *nm);   /* ... or is assigned at all */
int sbo_text_first(Compiler *c, int id, int port, int t, int wr);   /* a write to port, after a method_missing's (desugar_std_stream_bare_output) */
int std_stream_value_classes(Compiler *c, char *set);   /* classes the streams' stores hold; 0: unbounded */
int std_stream_foreign_writer(Compiler *c);   /* an object warn cannot write to */
int std_stream_bare_call_own(Compiler *c, int id, const char *nm);   /* bare nm reaches the program's own */
int std_stream_io_frozen(Compiler *c);   /* the program calls freeze on an IO */
/* Builtin operation returning a stored String from a typed Array or
   Hash (StrhOp, builtin_names.h). A reopening has its own result. */
int strh_call_op(Compiler *c, int call, TyKind rt);
int strh_var_read(const NodeTable *nt, int n);   /* a variable's read, whatever its kind of variable */
int oa_args_plain(const NodeTable *nt, int id);

/* Pure Layer 1 queries (analyze_util.c): class-method receiving class,
   builtin display reopening, scope shadowing, and null-nil node check. */
enum { CM_SELF_LIST = 2 };
int cm_self_cls_node(const Scope *s);
int env_per_class(Compiler *c, const Scope *dm);
int dsm_memo_host(Compiler *c, int si);
int cm_versioned(const Compiler *c, int si);
int cm_civ_family(Compiler *c, int d, const char *nm, int *out, int cap);
int cm_versioned_civ(Compiler *c, int si);
int cmethod_takes_self_cls(Compiler *c, const Scope *s);

typedef struct {
  const char *cls;
  int to_s_only;
  int guarded;
} BuiltinDisplayRow;
#define BUILTIN_DISPLAY_COUNT 15
extern const BuiltinDisplayRow builtin_display_rows[BUILTIN_DISPLAY_COUNT + 1];
int builtin_display_mi(Compiler *c, int row, int inspect);
int builtin_display_has_to_s(Compiler *c, const char *cls);
int builtin_display_has(Compiler *c, const char *cls, int inspect);
int builtin_display_any(Compiler *c);

int scope_is_shadowed(Compiler *c, int s);
int node_may_be_null_nil(Compiler *c, int node);
int ie_trace_bodies(Compiler *c, int x, int *out, int cap, int depth);
int file_stat_nil_call(Compiler *c, int v);
int init_accepts_kw_call(Compiler *c, int initm, const int *argv, int argc);
int dsend_env_mode(void);

/* Analyzer queries shared with codegen (analyze*.c) */
const int *comp_parent_map(Compiler *c);
int *du_parent_map(const NodeTable *nt);
int du_read_maybe_unset(Compiler *c, int rd, const char *nm);
void du_hold(int on);
int enum_call_blockless_enumerator(const NodeTable *nt, int id);
int gvar_seeded_before_read(Compiler *c, const char *gname);
int an_calls_named_first(Compiler *c, const char *name);
int an_calls_named_next(int id);
int ie_forwards_block_tail(Compiler *c, int node);
int an_user_method_kinds(Compiler *c, const char *name);
const char *builtin_class_of_type(TyKind t);
const char *root_receiver_class(TyKind t);
int anh_has(const ANameHash *st, const char *nm);
int anh_find(const ANameHash *st, const char *nm);   /* insertion index, or -1 */
void anh_add(ANameHash *st, const char *nm);
void anh_free(ANameHash *st);
void anh_free_owned(ANameHash *st);   /* free owned key strings, anh_free, and zero *st */
void anh_copy(ANameHash *dst, const ANameHash *src);   /* dst, empty, takes src's names (keys shared) */
const char *cext_numeric_to_int_route(Compiler *c, const char *cn, int bit);
int fiber_body_uses_self(Compiler *c, int id);
int block_arg_typed_nil(Compiler *c, int id);

/* A Lazy held as a value: whether the program calls `lazy`; what tells the driver that a compile met a chain no loop
   takes in, `refused` refusals after its start, whose `lazy` stands at file and line; and that the second compile
   writes the one there as a Lazy (NULL: they are all told) */
int lazy_program_calls(const NodeTable *nt);
void lazy_retry_note(int refused, const char *file, int line);
int lazy_retry_placed(const char *file, int line);

/* Node-table-keyed int memo and pure regex-literal resolution (analyze_util.c). */
typedef struct CgMemoEnt CgMemoEnt;
typedef struct {
  CgMemoEnt **tab; const NodeTable *nt; int count; int nscopes;
  int (*touches)(Compiler *c, int id);
} CgMemo;
int cg_memo_get(Compiler *c, CgMemo *m, const char *key, int tag, int *val);
void cg_memo_put(CgMemo *m, const char *key, int tag, int val);
int re_lit_node(Compiler *c, int nid);
const char *re_lit_src(Compiler *c, int nid);

/* analyze.c: does the keyword hash `kwh` with a `**` operand always hold a key? */
int kwh_never_empty(const NodeTable *nt, int kwh);
#endif
