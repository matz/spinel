/* codegen_call_arms.h -- emit_call_body's arms, by family, in the
   codegen_call_<family>.c files. emit_call_body (codegen_call.c) calls each
   at the position its arms held, in the same order; each answers 1 when it
   emitted the call, 0 to leave it to the arms after it. The helpers of
   codegen_call.c those arms call are declared here too. */
#ifndef SPINEL_CODEGEN_CALL_ARMS_H
#define SPINEL_CODEGEN_CALL_ARMS_H

#include "codegen_internal.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"

/* Compact table-driven lookup shared by Array, Range, and boxed receiver
   dispatch arms (codegen_call_array.c, codegen_call_recv.c). */
typedef struct {
  const char *method;
  uint8_t op;
  int8_t min_argc;
  int8_t max_argc; /* < 0 for unbounded */
  const char *fn;
  uint8_t flag;
} CallArmRow;

static inline const CallArmRow *call_arm_find(const CallArmRow *tbl, size_t n, const char *s, int argc) {
  if (!s) return NULL;
  for (size_t i = 0; i < n; i++) {
    if (argc >= tbl[i].min_argc && (tbl[i].max_argc < 0 || argc <= tbl[i].max_argc) &&
        sp_streq(s, tbl[i].method))
      return &tbl[i];
  }
  return NULL;
}
#define CALL_ARM_FIND(tbl, s, argc) call_arm_find((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s), (argc))

int array_fill_boxes_handle(Compiler *c, int id, int fill);
/* main's own `to_s` or `inspect` (cplan_main_text_call): main's text, the
   String sp_poly_to_s answers for main, with no dispatch and no box for its
   receiver, which is main. emit_call_inner asks it ahead of the arms. */
int emit_main_text_call(Compiler *c, int id, Buf *b);

/* ---- the arms ---- */
int emit_call_synchronize_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv);
int emit_call_bigint_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_call_identity_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_call_instance_eval_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc);
int emit_call_freeze_dup_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc);
int emit_call_safe_nav_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv);
int emit_call_object_override_arms(Compiler *c, int id, Buf *b, const NodeTable *nt);
int emit_call_print_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_call_compare_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_call_operator_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0);
int emit_call_reflection_arms(Compiler *c, int id, Buf *b, const char *name, int recv, int argc, const int *argv, TyKind rt);
void emit_cmethod_arm_call(Compiler *c, int id, int mi, int cls, const char *recv_val, int blk_tmp, Buf *b);
int emit_call_cmethod_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_new_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int cls_reader_is_boxed(Compiler *c, int id);
/* Module's comparison operator's number for sp_class_op_rv, < <= > >= <=>; -1 for another name */
int class_cmp_op_code(const char *op);
int emit_call_class_value_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
/* The name a class-value dispatch's NoMethodError names for call id of `name`: the written one where the
   desugar sent the call to method_missing (desugar_missing_cvalue_calls), whose BasicObject arm raises for it */
const char *cls_value_raise_name(const NodeTable *nt, int id, const char *name);
/* Is it a method_missing the call was split into, whose first argument is the written call's name? */
int cls_value_raise_mm(const NodeTable *nt, int id, const char *name);
/* A call on a constant naming a class of the program that nothing answers: CRuby's NoMethodError at run time,
   once its receiver and arguments are evaluated; 0 (nothing emitted) for any other call */
int emit_call_const_cmethod_unanswered(Compiler *c, int id, Buf *b);
int emit_call_cls_value_untaken(Compiler *c, int id, Buf *b);
/* A call on a class method's self, or with no receiver there, that raises: CRuby's NoMethodError naming the
   class self is as the method runs, once the arguments are evaluated; 0 (nothing emitted) for any other call */
int emit_cmethod_self_nomethod(Compiler *c, int id, Buf *b);
void emit_class_value_constants(Compiler *c, const char *cv, int inherit, Buf *b);
void emit_class_value_cvars(Compiler *c, const char *cv, Buf *b);
int emit_call_class_method_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_root_reopen_call(Compiler *c, int id, Buf *b, const NodeTable *nt, int recv, int ci, int mi);
int emit_vis_refusal_guard(Compiler *c, int id, Buf *b);   /* the refusal of a call a visibility cell guards, where the cell says private (cplan_guard_closed) */
/* Does every visibility word of the program run when its class body does? */
int vis_words_always_run(Compiler *c);
/* The test of a call that is open when self is an instance of a protected method's owner, and the writer of its
   two forms (codegen_call.c) */
int protected_self_cond(Compiler *c, int id, int owner, int rcv, Buf *b);
void emit_protected_self_split(const char *cond, Buf *closed, Buf *cpre, Buf *open, Buf *opre, Buf *b);
int emit_call_reopen_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, TyKind rt);
int emit_call_regexp_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0);
int emit_call_regexp_class_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_symbol_bool_string_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_call_file_dir_time_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_marshal_value_call(Compiler *c, int id, Buf *b);   /* codegen_call_module.c */
int emit_num_step_bad_step(Compiler *c, int id, Buf *b);
int emit_call_module_fn_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_builtin_cmethod_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_socket_option_cmethod(Compiler *c, Buf *b, const char *name, int recv, int argc, const int *argv);
int emit_call_enum_random_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_exception_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_raise_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv);
int emit_call_kernel_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_io_select(Compiler *c, int argc, const int *argv, Buf *b);
int emit_call_kernel_flow_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_append_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_store_value_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_call_array_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_array_random_kw(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_poly_queue_timeout(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_call_poly_io_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_io_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_argf_line_args(Compiler *c, const char *name, int argc, const int *argv, Buf *b);
int emit_call_handle_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_callable_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_method_obj_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
/* The value node id takes where a raise ahead of it runs, which nothing reads: its C type's zero */
void emit_unread_value(Compiler *c, int id, Buf *b);
int emit_call_poly_callable_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_poly_builtin_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_call_openstruct_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_hash_value_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_call_range_literal_arms(Compiler *c, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0);
int emit_call_iter_expr_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);
int emit_call_display_ivar_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt);
int emit_call_symbol_misc_arms(Compiler *c, Buf *b, const char *name, int recv, int argc, const int *argv, TyKind rt);
void emit_builtin_new_vis_check(Compiler *c, int id, int cls, Buf *b);
int emit_call_untyped_array_arms(Compiler *c, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, TyKind rt);
int emit_call_handle_op_arms(Compiler *c, int id, Buf *b, const char *name, int recv);
int emit_call_implicit_self_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv);
int emit_call_proc_literal_arms(Compiler *c, int id, Buf *b, const NodeTable *nt);

/* ---- codegen_call.c's helpers the arms call ---- */
/* An ordered, de-duplicated list of method names for the reflection folds.
   A name is recorded once, at its first (most derived) sighting, and listed
   only if that sighting was visible, so a subclass that makes an inherited
   method private hides the ancestor's public one. show[i] holds REFL_SHOWN
   for a visible sighting, REFL_ROW where a builtin row made it (a
   method present from the start, version 0, which the row answers) and
   REFL_OWN where the object's own singleton class made it (a method it has
   from its own def, which no cell of the class at `at_cls` tells), REFL_OBJ
   where a reopened Object's own method made it on a chain that does not reach
   Object's table (the plan asks Object, not `at_cls`, of it). at:
   the list call the names answer (its node + 1, 0 for a list no one site
   has), at_cls and at_side the receiver class and side it asks there
   (refl_at, cplan_list_omits). obj: the C expression of the object listed, whose own methods are listed once their
   statements have run (emit_sg_name_run); NULL for none. own:
   the list is of the object's own methods alone. */
enum { REFL_SHOWN = 1, REFL_ROW = 2, REFL_OWN = 4, REFL_OBJ = 8 };
/* slot: v by name, open-addressed (refl_find), once the list is long; hash: each name's sp_strhash */
typedef struct { char **v; unsigned char *show; int n, cap, at, at_cls, vis_mask; unsigned at_side, *hash; int *slot, nslot; const char *obj; int own; } ReflNames;
/* The classes a `k.new(...)` switch gives an ArgumentError arm, grouped by
   message so each message is emitted once. */
typedef struct { char msg[256]; int *cis; int ncis; } CtorArityArm;
typedef struct { CtorArityArm *arms; int narms; } CtorArityArms;
void emit_bigint_operand(Compiler *c, int node, Buf *b);
int cmp_operand_may_be_nil(Compiler *c, int id);
int emit_guard_kind_test(const char *cn, const char *v, Buf *b);
int emit_poly_isa_test(Compiler *c, const char *cn, int cid, const char *v, int exact, Buf *b);
int kind_query_to_dispatch(Compiler *c, int id, const char *name, TyKind rt);
int poly_isa_ids(Compiler *c, int cid, int exact, unsigned char *ids);
int emit_class_tests_or(Compiler *c, int id, Buf *b);
void emit_pre_root(Compiler *c, TyKind t, int tmp);
int emit_scalar_class_test(Compiler *c, int node, TyKind t, const char *cn, int mod, int exact, Buf *b);
int hoist_boxed_rooted(Compiler *c, int node);
TyKind user_cmp_invalid_ret(Compiler *c, int id, int op, int cid);
int user_cmp_needs_check(Compiler *c, int id, int op, int cid);
void emit_ie_param_default(Compiler *c, TyKind t, Buf *b);
int emit_ie_poly(Compiler *c, int id, Buf *b);
int ie_split_builtin_side(int id);
int emit_ie_proc(Compiler *c, int id, int recv, int self_cls, int blk, int tramp, Buf *b);
int emit_ie_untraced(Compiler *c, int id, int recv, int blk, Buf *b);
const char *ie_bind_fn(const NodeTable *nt, int id);
int emit_ie_non_proc_block(Compiler *c, int id, int recv, int blk, Buf *b);
int ie_body_ivar_write(const NodeTable *nt, int node);
TyKind ie_splice_value_ty(Compiler *c, int node);
TyKind ie_splice_value_ty_flags(Compiler *c, int node, unsigned flags);
/* basicobject_own_method is declared in builtin_names.h. */
void emit_poly_call2_ordered(Compiler *c, const char *fn, const char *lead, int recv, int arg, Buf *b);
void emit_poly_cmp_ordered(Compiler *c, const char *fn, int recv, int arg, Buf *b);
void emit_handle_inspect(Compiler *c, int recv, TyKind rt, Buf *b);
int bigint_cmp_operand_ok(TyKind t);
int emit_bigint_cmp_inexact(Compiler *c, int recv, int arg, const char *op, Buf *b);
Buf emit_cmp_self(Compiler *c, int recv, TyKind rt, int *tmp);
int emit_float_bigint_cmp(Compiler *c, int recv, int arg, const char *op, Buf *b);
void emit_int_flt_rel(Buf *b, const char *iv, const char *fv, int int_left, const char *op);
int emit_int_float_cmp(Compiler *c, int recv, int arg, const char *op, Buf *b);
int int_flt_lit_exact(Compiler *c, int id);
int emit_int_operand_fail(Compiler *c, int id, int recv, int arg, int is_shift, Buf *b);
int exc_subclass_defines_cmp(Compiler *c);
int obj_cmp_by_identity(TyKind t);
int object_defines_cmp(Compiler *c);
int any_class_responds(Compiler *c, const char *qm);
/* class_struct_kind is declared in compiler.h. */
int class_value_arms(Compiler *c, int id, const char *qm, CplanPresList *l, int *asked);
int class_value_arms_yes(const CplanPresList *l);
void class_value_responds(Compiler *c, const CplanPresList *l, int tv, Buf *b);
void class_value_responds_runtime(int tv, Buf *b);
void emit_class_value_responds_helper(Compiler *c, const char *const *texts, int ntexts, Buf *protos, Buf *defs);
int const_name_is_wrong(const char *s);
void guard_io_builtin_recv(Compiler *c, int id, const char *name, int boxed, Buf *recv);
void emit_io_pick(Compiler *c, int tv, const CplanIOArms *io, Buf *b);
void emit_io_responds(Compiler *c, int tv, const CplanIOArms *io, const char *all, const char *fallback, Buf *b);
void emit_poly_dispatch_key(Compiler *c, int tv, int cls0_cand, int prim_cand, int exc_cand, Buf *b);
void emit_poly_dispatch_key_now(Compiler *c, int tv, int cls0_cand, int prim_cand, int exc_cand, Buf *b);
/* The key the switch of call id's named dispatch of `name` reads off the
   boxed value in _t<tv>, in the plan's key form (PolyPlan.flags, PPF_KEY_*):
   the value takes the arm whose key it equals. A dispatch's switch and the test
   of a send split that leads into it (emit_send_blind) both read it, so the
   split's arm takes exactly the values the arms do. */
void emit_poly_plan_key(Compiler *c, int id, unsigned form, int tv, const char *name, Buf *b);
void emit_responds_name(Compiler *c, int k, const char *nm, Buf *pub, Buf *priv);
int emit_respond_to_by_cls(Compiler *c, int id, int recv, int cid, int nil_obj, const char *qm, int argc, const int *argv, Buf *b);
int emit_respond_to_exc_cls(Compiler *c, int id, int recv, const char *qm, int argc, const int *argv, Buf *b);
void emit_cell_match(Compiler *c, const char *cell, int value, Buf *b);
/* Is version cell `cell` an Integer's own global, `static sp_int gv_<cell>`, not a boxed or an optional one? */
int cell_is_plain_int(Compiler *c, const char *cell);
void emit_instance_arm_match(Compiler *c, const CplanInstanceArm *a, Buf *b);
struct CplanCells;
void emit_guarded_presence(Compiler *c, const struct CplanCells *cells, Buf *b);
/* The test ahead of public_method capture id (CallPlan.closed CP_CLOSED_RUN) of ci's method mn (on side sg): CRuby's
   NameError, naming class cn (or its singleton class when sg), where the cells there say no version is public, of the
   visibility they say, or none live (a statement) */
void emit_capture_closed_cells(Compiler *c, int id, const char *mn, int ci, int sg, const char *cn, Buf *b);
/* respond_to? call id (its argc arguments argv, asking qm) of a class's own
   class method whose answer the version cells hold (cplan_cmethod_presence),
   or of an instance (recv, of type rt) whose class's are (cplan_presence_cells):
   one of the versions' cells, or what the class answers with none of them,
   written to b. 0, writing nothing, for a call the plan does not answer so. */
int emit_respond_to_cells(Compiler *c, int id, int recv, TyKind rt, const char *qm, int argc, const int *argv, Buf *b);
/* Emit the live version tests before the caller's final operand, whose
   value is tail. Return how many parentheses to close after that operand. */
int emit_cells_test(Compiler *c, const CplanCells *cs, int tail, Buf *b);
/* The answer version cells cs give (cplan_presence_cells), the else arm's
   with none live, as one parenthesized C expression to b: 0, writing
   nothing, where a cell is no Integer slot the test can read; b NULL: only
   asked. */
int emit_cells_answer(Compiler *c, const CplanCells *cs, Buf *b);
/* ...and a class method's cells (cplan_cmethod_presence), els where none of their versions is live */
void emit_class_cells_answer(Compiler *c, const CplanCells *cs, int els, Buf *b);
/* The answer arm a of a presence list (cplan_presence_list) gives: its cells' (emit_cells_answer), or 1 or 0 */
void emit_presence_answer(Compiler *c, const CplanPresArm *a, Buf *b);
/* Each arm of presence list l as `<key><class> ? <answer> : `, to b: key is the test's text ahead of the class id
   (`_k3 == `), and the caller writes the answer for any other value after the last */
void emit_presence_arms(Compiler *c, const CplanPresList *l, const char *key, Buf *b);
/* The answer of PRL_OBJECT presence list l, to b: recv's value (-1: self) picks its class's arm, nil the list's own
   answer, any other class 0; of a PRL_MAIN list, its one arm's */
void emit_presence_object(Compiler *c, const CplanPresList *l, int recv, Buf *b);
/* The writes visibility word or include call `id` makes to its cells as its
   own call runs (cplan_vis_cell_after: the visibility cells, and the Kernel
   cells of the classes an include brings Kernel into), as an expression with
   no value of its own, `gv_<cell> = <v>, ...` (one of several classes' cells
   `_sp_cls.cls_id == <class> ? (void)(gv_<cell> = 1) : (void)0`), written to
   b. 0, writing nothing, for a call that writes none. */
int emit_vis_cell_write(Compiler *c, int id, Buf *b);
/* Emit the C visibility-cell equality condition for global `g` == `vis`
   (handling both boxed RK_BOXED and scalar global cells). */
void emit_vis_cell_eq(Compiler *c, const LocalVar *g, int vis, Buf *b);
/* For a UC_TOP call guarded by CallPlan.vis_cell, emit both its private and
   protected refusal arms into `ref_priv` and `ref_prot` and return the cell
   global; returns NULL (freeing any partially emitted buffers) when no guard
   pair applies. */
const LocalVar *emit_vis_cell_guard_pair(Compiler *c, int id, const CallPlan *pl, Buf *ref_priv, Buf *ref_prot);
/* Emit runtime execution-order markers (sp_anc_mark) for dynamic ancestor replay
   when mixin statement `node` (or Class.new site `cls`) belongs to a guarded chain. */
void emit_anc_dyn_mark(int node, Buf *b, int indent);
int emit_anc_dyn_mark_expr(int node, Buf *b);
int emit_anc_dyn_mark_cls_expr(int cls, Buf *b);
/* The error visibility word `id` (private, protected, public,
   module_function) raises where it runs, written to b as
   `sp_raise_cls(...)`: a NameError for the first name it takes that the
   class self is has no instance method of there (a Symbol's, a String's, a
   `def self.m`'s: the word looks the class method's name up among the
   instance methods), a TypeError for module_function given an Array, whose
   names it does not read. 0, writing nothing, where each is found. decl: the word stands as a declaration
   of a class's body (a bare statement), which tests only the names the call
   plan's cells decide */
int emit_vis_word_absent(Compiler *c, int id, int decl, Buf *b);
/* ...for a word on class cls, whatever self is where it stands (a word of a
   class_eval block on cls in a method's body), with no cell writes: those
   are the block's call's */
int emit_vis_word_absent_on(Compiler *c, int id, int cls, Buf *b);
/* Emit runtime presence check (raising NameError when absent) and version-cell
   write for a versioned method-body remove_method, undef_method, or `undef`.
   Returns 1 if handled, 0 otherwise. */
void emit_remove_step(Compiler *c, const CplanBodyRemove *step, Buf *b, int indent, int expr);
int emit_body_remove_undef(Compiler *c, int id, Buf *b, int indent, int expr);
/* 1 when the program's reopen of the builtin class or module `cls` (its
   chain) defines `name`, as call_target answers call id (-1: no call asks) */
int reopened_owns(Compiler *c, int id, const char *cls, const char *name);
int refl_md_dynamic_used(Compiler *c);
/* is call id the `singleton_class` a define_method by a run-time name is called on (DEDIT_SDEF)? */
int dedit_sdef_receiver(Compiler *c, int id);
/* the call cplan_feature_why asks as master did, ignoring the log's edit (dedit_refuse_unsupported) */
extern int g_dedit_send_refusal;
void emit_dedit_runtime(Compiler *c, Buf *b);
int emit_dedit_undef(Compiler *c, int id, Buf *b);
/* ...the sites it reaches: whether the program has one (read where the code
   is written), a guarded method's entry check (spliced: into a call, which
   cannot hand a removed method's call on), an observer call that reads the
   log (0 where call id is none), and sp_dedit_supported, written after the
   program's code */
int dedit_on(Compiler *c);
void emit_dedit_entry(Compiler *c, const Scope *s, const char *self, int spliced, Buf *b);
int emit_dedit_observer(Compiler *c, int id, Buf *b, void (*emit)(Compiler *, int, Buf *));
/* ...a call from outside a visibility edit may close, which checks the log ahead of the call (0 where call id is
   none), and whether a call is one CRuby lets reach a private or protected method (self's, a send's) */
int dedit_site_pending(Compiler *c, int id);
int emit_dedit_site(Compiler *c, int id, Buf *b);
/* may a call of name nm be refused for its visibility on some class (a private or protected declaration, an undef,
   an alias of it)? */
int dedit_vis_name_closed(Compiler *c, const char *nm);
/* ...the check of a call from outside whose body is spliced with its block, on the receiver self (a program
   object's pointer), after its arguments are bound */
void emit_dedit_inline_site(Compiler *c, int id, const char *self, Buf *b);
/* an alias by literal names in a class body, where the log may have given the old name a visibility (0 where the
   program has no visibility edit) */
int emit_dedit_alias_copy(Compiler *c, int id, Buf *b, int indent);
/* a def in a class body, where the log may hold an entry of its name on the class (0 where the program has no
   run-time edit) */
int emit_dedit_redef(Compiler *c, int id, Buf *b, int indent);
void emit_dedit_late(Compiler *c, Buf *b);
/* The version cells the method_defined? table's guarded rows read, each
   passed to keep: none where the table is not written (ver_cells_settle) */
void refl_md_table_cells(Compiler *c, void (*keep)(Compiler *, const char *));
/* The histories whose version cells rows of the method_defined? table read, class and name (-1: main), each passed to
   read, for their cells to be written: a top-level def's or an undefined name's that some caller may run before, or
   that only the run decides */
void refl_md_version_reads(Compiler *c, void (*read)(Compiler *, int cls, const char *name));
void emit_scope_parameters_pushes(Compiler *c, int mi, int tr4, Buf *b);
int refl_im_params_used(Compiler *c);
int emit_refl_im_params_call(Compiler *c, int id, Buf *b);
void emit_refl_im_params(Compiler *c, Buf *b);
void emit_refl_method_defined(Compiler *c, Buf *b);
void emit_call_body(Compiler *c, int id, Buf *b);
void emit_ffi_callback_arg(Compiler *c, int cbidx, int argnode, Buf *out);
void emit_ffi_num_arg(Compiler *c, int arg, TyKind at, const char *spec, int dbl, Buf *b);
int emit_or_take_back(Compiler *c, int id, Buf *b, int (*fn)(Compiler *, int, Buf *));
void emit_sg_reader_arity(Compiler *c, const int *argv, int argc, Buf *b);
int emit_sg_accessor(Compiler *c, int id, int ci, const char *cn, const char *name, int argc, const int *argv, Buf *b);
/* Does a value of class k answer call `call`'s `name` by a `class << self`
   accessor ahead of any class method of the name? (call_plan.c) And the arms
   of those classes in the class-tag ternary over the boxed value in _t<tv>. */
int cls_sg_accessor_owns(Compiler *c, int call, int k, const char *name);
void emit_boxed_cls_sg_first_arms(Compiler *c, int id, const char *name, int argc, const int *argv, int tv, Buf *b);
/* One switch case arm for class k's `class << self` accessor inside
   emit_poly_cls_value_prearm, reading/writing from hoisted argument temps. */
void emit_poly_cls_sg_case_arm(Compiler *c, int id, int k, const char *name, int argc,
                               const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h,
                               int blk_tmp, int tr, TyKind ret, int slot_o, Buf *b);
int cls_value_sg_accessor_any(Compiler *c, const char *name);   /* call_plan.c */
int cls_sg_accessor_name_held(Compiler *c, const char *name);
int cls_sg_accessor_any_kept(const Compiler *c, const char *name);
void cls_sg_accessor_any_keep(Compiler *c, const char *name, int ans);
int cls_sg_args_ok(const NodeTable *nt, const char *name, int argc, const int *argv);   /* call_plan.c */
int emit_cls_value_sg_accessor_of(Compiler *c, int id, int recv, const char *ktext, const char *name, int argc,
                                  const int *argv, Buf *b);
void ffi_check_buffer_bounds(Compiler *c, int id, int arg, const char *kind, int off, const char *dir);
int emit_cmethod_setter_assign(Compiler *c, int id, Buf *b);
int ctor_alloc_decl(Compiler *c, int cid, const char *rtid, Buf *b);
char *ctor_self_text(Compiler *c, int cid, int initm, int t);
int ctor_run_allocates(Compiler *c, int id, CtorRun run);
int ctor_site_allocates(Compiler *c, int id, int ci, int initm);
int emit_ctor_site_alloc(Compiler *c, int id, int ci, int argsn, const char *rtid, Buf *b);
void emit_ctor_new_args(Compiler *c, int id, int ci, int initm, const char *rtid, Buf *b);
/* The ArgumentError a construction `new` (call id of class ci) raises for a
   count its initialize does not take, written into pre once the arguments
   have run; 0 where none is raised. */
int emit_new_arity_check(Compiler *c, int id, int ci, int argc, const int *argv, Buf *pre);
void ctor_arity_add(CtorArityArms *g, int ci, const char *msg);
void ctor_arity_emit(CtorArityArms *g, Buf *b);
int ctor_arity_error(Compiler *c, int ci, int initm, int argc, char *msg, size_t n);
void ctor_arm_arg(Compiler *c, Scope *is, int j, const char *val, int pd_uid, Buf *pdpre, Buf *args);
int ctor_arm_incompat(Compiler *c, Scope *is, const ArgLayout *L, const int *argv);
int ctor_arm_takes(Compiler *c, Scope *is, int argc);
void emit_ctor_arm_data_kwrest(Compiler *c, const ClassInfo *d, Scope *is, int argc, const int *atmp, Buf *pdpre, Buf *out);
int ctor_block_arm_refused(Compiler *c, int id, int ci);
void ctor_block_refused_arm(Compiler *c, int id, int ci, int eval_args, Buf *b);
int ctor_block_splices(Compiler *c, int id);
void emit_builtin_new_arms(Compiler *c, int id, int argc, const int *atmp, int rt2, int kt, int boxed, Buf *b);
int emit_class_new_call(Compiler *c, int id, Buf *b);
void emit_class_value_new_kw(Compiler *c, int id, int recv, int boxed, Buf *b);
int emit_new_vis_arm(Compiler *c, int id, int ci, int eval_args, Buf *b);
/* The head of a Class-value `new` switch on `_t<kt>` (an sp_Class, or a
   boxed value when `boxed`), its result `_t<rt2>` seeded nil. A box's
   cls_id selects a constructor only when it holds a Class: an Integer's, a
   Symbol's or nil's can equal a user class's index, and a user
   object's is its class's, so anything else
   switches on -1, no arm's label, and takes the default's NoMethodError.
   recv is the receiver node (emit_class_value_key). In a program with a
   site class, sid (NULL where no arm builds an object) names the class id
   the arms build for, a temp bound once ahead of the switch where an arm
   writes it (ArmCtx.rt_switch, bind_switch_rt_id). */
typedef struct SwitchRtId {
  const char *text;   /* the temp the arms pass a site class's constructor
                         (emit_ctor_rt_arg), NULL in a program with none */
  char name[24];
  size_t at;          /* where in the switch's buffer its binding goes */
  size_t start;       /* where the switch's result temp is declared (dnew_share) */
  int rt;             /* that temp, _t<rt> */
  int kt, read;       /* read: an arm wrote the temp (rtclass_arg_text) */
  int tok;            /* the arm context the switch pushed */
  struct SwitchRtId *up;   /* the switch this one is written inside of */
} SwitchRtId;
void emit_class_value_new_switch(Compiler *c, int id, int recv, int rt2, int kt, int boxed, SwitchRtId *sid, Buf *b);
/* Once the switch's arms are written into b: pop its arm context and bind
   sid's temp ahead of the switch where an arm wrote it, so no switch
   declares an id nothing reads */
void bind_switch_rt_id(Compiler *c, SwitchRtId *sid, Buf *b);
/* A switch that reads nothing of its site but temporaries declared ahead of
   it, moved to a static function shared by every switch of its text, its
   site left calling it (after bind_switch_rt_id, which calls it) */
void dnew_share(Compiler *c, SwitchRtId *sid, Buf *b);
void dnew_share_reset(void);
/* The dispatch key of the class value held in the C name `val` (an
   sp_Class, or a box that holds a Class): what a switch over the program's
   classes takes, for every emitter that dispatches on a class value. recv
   is the node the value comes from, -1 for one only the run time gives (a
   generated function's parameter, a class method's own `_sp_cls`). */
void emit_class_value_key(Compiler *c, int recv, const char *val, Buf *b);
/* ...the same key as text, into out (n bytes), for a compare spelled with
   printf (`KEY == k`); every read of a class value's id against the
   program's classes goes through one of the two */
const char *class_value_key(Compiler *c, int recv, const char *val, char *out, size_t n);
void emit_ctor_arm_case(Compiler *c, int id, int ci, int initm, int rt2, int self_t, const char *pre, const char *args, int given,
                        const char *rtid, const char *member_fills, Buf *b);
void struct_nil_fill_stmts(Compiler *c, int ci, int given, const char *obj, Buf *out);
void emit_ctor_arm_param(Compiler *c, Scope *is, int j, const ArgLayout *L, const int *atmp, Buf *pdpre, Buf *out);
void emit_ctor_block_slot(Compiler *c, int id, int initm, const char *lead, Buf *b);
int emit_ctor_splice_arm(Compiler *c, int id, int ci, int rt2, const char *rtid, Buf *b);
void emit_exc_msg_arg(Compiler *c, int arg, Buf *b);
void emit_cv_container_result(Compiler *c, int id, int ci, int rt2, Buf *b);
int cv_container_fits(Compiler *c, int ci);
void emit_cv_ctor_arm(Compiler *c, int id, int ci, const char *argc_txt, const char *argv_txt, int rt2, Buf *b);
int emit_inherited_new_arm(Compiler *c, int id, int ci, int argc, const int *atmp, int rt2, Buf *b);
/* A program's reopening of a builtin exception above SystemCallError (StandardError#initialize
   and up): CRuby's syserr_initialize builds the errno message and then calls super with it, so
   the reopening runs on the BUILT message whatever arguments the call gave. syserr_reinit_initialize
   answers the initialize an exception built as the builtin cn at call id runs, or -1; the open/close
   pair wraps the expression that builds the exception (an sp_Exception *). */
int emit_syserr_family_new_reopened(Compiler *c, int id, const char *cn, int argc, const int *argv, Buf *b);
int syserr_reinit_initialize(Compiler *c, int id, const char *cn);
void syserr_reinit_open(int *t, Buf *b);
void syserr_reinit_close(Compiler *c, int initm, int t, Buf *b);
/* The class id a `new` or `allocate` on the constant or local recv naming
   class ci builds for: the receiver's value's (ctor_rt_id) for a site
   class, NULL for any other (codegen_call.c) */
const char *ctor_recv_rtid(Compiler *c, int ci, int recv, char *out, size_t n);
int emit_reopened_new_arm(Compiler *c, int id, int ci, int argc, const int *atmp, int hoisted, int eval_args, int rt2,
                          const char *cls, Buf *b);
int emit_user_new_arm(Compiler *c, int id, int ci, int argc, const int *atmp, int hoisted, int rt2, const char *cls,
                      Buf *b);
CgCtorBlock ctor_block_enter(Compiler *c, int id, Buf *b);
static inline void ctor_block_leave(CgCtorBlock saved) { g_cg.fn.ctor_block = saved; }
static inline int ctor_blk_tmp_of(int id) {
  return g_cg.fn.ctor_block.call == id ? g_cg.fn.ctor_block.tmp : -1;
}
int struct_nil_fills(const ClassInfo *k);
/* The arm of a Class-value `new` for a keyword_init Struct given no argument or a sole one (codegen_call_ctor.c) */
void emit_struct_kw_init_cv_arm(Compiler *c, int ci, int argc, const int *atmp, int rt2, Buf *b);
int class_program_owns_constant(Compiler *c, int ci, const char *nm);
int collect_class_constants(Compiler *c, int ci, int inherit, const char **out, const char **shown,
                            int max);
void emit_class_id_is(Compiler *c, int cname, const char *expr, Buf *b);
/* The test a reopened Class's or Module's method's arm takes (cls the class value; raise, a switch's NoMethodError):
   0 for none (the caller's case label), 1 for the switch's default or a ternary's test, 2 for a case label it wrote */
int emit_reopen_arm_test(Compiler *c, int kmi, const char *name, const char *cls, const char *raise, Buf *b);
int reopen_arm_answers(Compiler *c, int kmi, const char *name); /* analyze_scope.c */
/* The ArgumentError text of Module#name / to_s / inspect given these
   arguments; 0 when there are none or only the run time knows the count */
int class_name_reader_arity_msg(Compiler *c, int id, const char *nm, int argc, const int *argv, char *am, size_t n);
/* Hold arguments once for every arm. The returned view_mark covers
   the type views and the bindings, including typed ** operands. */
ViewMark hoist_dispatch_args(Compiler *c, int argsN, int hoist_plain);
/* A boxed Integer or Float at a call no target answers: the arms that
   answer it through the scalar kinds' rows ahead of the NoMethodError. */
typedef struct { int open, arms; ViewMark mark; } PolyKindArms;
int poly_kind_arms_open(Compiler *c, int id, PolyKindArms *pa, Buf *b);
int poly_kind_arms_wanted(Compiler *c, int id);
int poly_reentry_arm(Compiler *c, int id, TyKind kind, int tv, Buf *b);
void poly_kind_arms_close(PolyKindArms *pa, Buf *b);
void refl_class_singleton_methods(Compiler *c, int ci, int all, ReflNames *r);
void refl_class_extended_builtins(Compiler *c, int ci, int id, ReflNames *r);
void refl_class_private_methods(Compiler *c, int ci, ReflNames *r);
void refl_builtin_singleton_methods(const char *cls, int all, ReflNames *r);
void refl_class_instance_methods(Compiler *c, int ci, int pub, int prot, ReflNames *r);
void refl_module_instance_methods(Compiler *c, int m, int prot, ReflNames *r);
void refl_class_instance_methods_vis(Compiler *c, int ci, int pub, int prot, int priv, ReflNames *r);
void refl_module_instance_methods_vis(Compiler *c, int m, int pub, int prot, int priv, ReflNames *r);
void refl_module_own_methods(Compiler *c, int m, int pub, int prot, int priv, ReflNames *r);
void refl_core_instance_methods(Compiler *c, const char *cls, int vm, int inherit, ReflNames *r);
void refl_emit_sym_array(Compiler *c, int cid, ReflNames *r, Buf *b);
/* The tables of names those lists read, which finish_program_text writes ahead of the program's text */
void refl_tables_emit(Buf *out);
/* How many names of r that array may list: one shown, or one whose
   presence or visibility the run tells (a name the plan then omits counts
   too). */
int refl_names_may_list(Compiler *c, const ReflNames *r);
void refl_at(ReflNames *r, int id, int cls, unsigned side);
void refl_free(ReflNames *r);
/* Module#instance_methods or a kin of it (name) at the end of class method s's super chain (super id): the list of
   the receiving class the sp_Class text cls holds, its inherited one where the C truth inherit holds and its own
   where it does not ("1" or "0" where the super's argument fixes it), as an sp_PolyArray. The classes s may run on
   are its own and, where it takes its receiving class, those below it. 0, emitting nothing, where a class's list is
   not known ahead of time. */
int emit_super_instance_method_list(Compiler *c, int id, const Scope *s, const char *name, const char *cls,
                                    const char *inherit, Buf *b);
int refl_find(const ReflNames *r, const char *m);   /* where r holds m, -1 for none */
int refl_note(ReflNames *r, const char *m, int show);   /* r holds m once (1 when it was new) */
void refl_own_instance_methods(Compiler *c, int ci, int pub, int prot, int priv, int with_modules, ReflNames *r);
int emit_ctor_new_with_proc(Compiler *c, int id, int ci, const char *rtid, Buf *b);
void emit_struct_kw_member(Compiler *c, ClassInfo *cls, int a, int ht, Buf *b);
int emit_struct_new_early(Compiler *c, int ci, int argc, const int *argv, int kwh, int *nunk_out, int *late_out, Buf *b);
void emit_io_reopen_call(Compiler *c, int id, int recv, const char *name, Buf *b);
int emit_reopen_block_call(Compiler *c, int id, int recv, int mi, const char *box_fn, Buf *b);
/* `call`, a call of the proc form pf, as the value call `id` has */
void emit_reopen_pf_result(Compiler *c, int id, int pf, const char *call, Buf *b);
void emit_top_recv_effect(Compiler *c, int recv);
/* Record the format this call needs and return the unit's formatter.
   Only a unit whose formats are all known to exclude float conversions
   can leave the float parser and printer out of the link. */
const char *str_format_fn(Compiler *c, int recv);
/* the same for a format string the codegen holds (NULL: the full body) */
const char *str_format_fn_lit(const char *fmt);
/* Reserve a String handle across code that may mutate the format, or
   just its bytes when only the lifetime of the buffer is at issue. */
typedef enum { FMT_DIRECT, FMT_BYTES, FMT_HANDLE } FormatHold;
FormatHold str_format_hold(Compiler *c, int recv, int arg);
int reopen_yields_container(Compiler *c, Scope *m);
void emit_voided_operands(Compiler *c, int recv, int arg, int v, Buf *b);
/* Is node a literal no Class is equal to: a number, a String, a Symbol, true or false, a Regexp, an
   Array or a Hash? (A variable of such a kind may hold nil, as a Class slot may; a Range's === covers by
   its ends.) */
int value_never_a_class(Compiler *c, int node);
int class_compare_overridden(Compiler *c, int id);
int parse_named_format(const char *fmt, Buf *rew, const char **names, int *name_len, int maxn);
void emit_gvar_lastline_boxed(Compiler *c, Buf *b);
void emit_re_opts_flags(Compiler *c, int argc, const int *argv, Buf *out);
void emit_regexp_new(Compiler *c, int argc, const int *argv, Buf *b);
int emit_try_convert_boxed(Compiler *c, const char *cname, int arg, Buf *b);
int re_src_has_backref(const char *s);
int emit_time_civil_ctor(Compiler *c, int id, int is_utc, int is_new, Buf *b);
void emit_time_in_zone(Compiler *c, int ts, int zone, Buf *b);
int time_num_object(Compiler *c, int node);
int time_num_boxed(Compiler *c, int node);
void emit_time_num_boxed(Compiler *c, int node, Buf *b);
void emit_time_at_sec(Compiler *c, int node, int subsec, Buf *b);
void emit_utime_arg_ns(Compiler *c, int node, const char *sv, const char *nv, Buf *b);
int emit_clock_id(Compiler *c, int node, int res, Buf *b);
void emit_math_arg(Compiler *c, int node, Buf *out);
int json_to_json_is_builtin(Compiler *c, int id, int recv);
int node_is_stringio(Compiler *c, int node);
void emit_exc_exception(Compiler *c, int recv, int arg, Buf *b);
int emit_exc_new_kw(Compiler *c, const char *cn, int argc, const int *argv, Buf *b);
int emit_raise_nomethod_new(Compiler *c, int call, Buf *b);
int disp_nomethod_out_of_line(Compiler *c, int call);   /* (codegen.c's value scan asks it too) */
int hoist_exc_recv(Compiler *c, int recv);
int ctor_init_takes_block(Compiler *c, int initm);
int exc_builtin_reopen_initialize(Compiler *c, int id, const char *cn, int argc, const int *argv);
void emit_exc_reopen_construct_as(Compiler *c, const char *cname, int initm, int args, int msg_node, int call_id, Buf *b);
void emit_raise_class_value(Compiler *c, int id, int kn, int mn, Buf *b);
int exc_reopen_initialize(Compiler *c, int id, int ci);
void emit_exc_new_no_init(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b);
int raise_plain_arg(const NodeTable *nt, int node);
void emit_kconv_call(Compiler *c, int id, const int *av, int ac, int raise, Buf *b);
void emit_pre_format_args(Compiler *c, const int *av, int ac, int ta);
void emit_fiber_storage_key(Compiler *c, int key, Buf *b);
int poly_binop_recv_temp(Compiler *c, int recv, int arg, Buf *b, int *stmt_expr);
int attr_writer_named(Compiler *c, int id, int cls, const char *name);
int boxed_desc_control_arity(const char *name, int argc);
int boxed_printf_list_ok(Compiler *c, const int *argv, int argc);
int boxed_write_takes_list(Compiler *c, int id, const int *argv, int argc);
const char *io_line_reader(const char *name, int has_limit);
void emit_io_line_read(Compiler *c, const char *name, const char *r, const int *argv, int argc, Buf *b);
void emit_io_wait(Compiler *c, const char *name, int argc, const int *argv, const char *r, Buf *b);
void emit_io_socket_send_call(Compiler *c, const char *r, int argc, const int *argv, Buf *b);
void emit_push_arg_list(Compiler *c, const int *argv, int argc, int tpa, Buf *b);
void emit_push_format_arg_list(Compiler *c, const int *argv, int argc, int tpa, Buf *b);
void emit_stat_handle_nomethod(int th, int tv, const char *name, Buf *b);
void emit_stat_handle_only(int th, const char *name, Buf *b);
void emit_unbox_or_keep(Compiler *c, TyKind want, int t, Buf *b);
void emit_poly_kw_all(Compiler *c, int kwh, int th, int any, int ran, Buf *b);
int file_block_param_poly(Compiler *c, int id, const char *pname);
void gets_sep_arg_texts(Compiler *c, const int *argv, int argc, int strict, Buf *sep, Buf *lim, Buf *chomp);
int io_line_args_spread(Compiler *c, const int *argv, int argc);
char adapter_arg_kind(TyKind arr, int is_push, int is_set, int pos);
int bm_call_needs_layout(const NodeTable *nt, int id, const int *argv, int argc);
const char *bm_self_ctype(const Compiler *c, Scope *tm, int shift);
void emit_bm_self_arg(const char *sct, const char *bm, Buf *b);
int call_arg_sig(Compiler *c, const int *argv, int argc, char *out, size_t cap);
void emit_adapter_arg_boxed(const char *v, char kind, Buf *out);
void emit_adapter_arg_static(Compiler *c, int node, char kind, Buf *out);
int emit_bm_flat_args(Compiler *c, const int *argv, int argc, Buf *b);
void emit_bm_spread_call(Compiler *c, int id, int recv, const int *argv, int argc, Buf *b);
void emit_bound_method_call(Compiler *c, int id, int recv, int target, Buf *b);
void emit_method_call_block(Compiler *c, int id, Scope *tm, int lead_comma, Buf *b);
void emit_named_root(Compiler *c, TyKind t, const char *name, int idx, Buf *b);
void emit_named_root_h(Compiler *c, TyKind t, int handle, const char *name, int idx, Buf *b);
void emit_wrong_count(Compiler *c, int id, const char *exp, int eval_recv, int given, const char *after, Buf *b);
void emit_wrong_count_value(Compiler *c, int id, const char *exp, int given, const char *after, Buf *b);
const char *forwarded_real_proc(int blk0, int blk);
int is_proc_create(Compiler *c, int id);
void abi_sig_token(TyKind t, char *out);
const char *bind_owner_name(Compiler *c, int target);
int bind_owner_mismatch(Compiler *c, int target, int arg, TyKind ot);
const char *bind_runtime_check_owner(Compiler *c, int target, int arg, TyKind ot);
int bind_user_owner(Compiler *c, int target);   /* the class of the program an instance method of it binds objects of, or -1 */
int builtin_method_arity(const char *cls, const char *m, int *out);
const char *builtin_method_params(const char *owner, const char *m, int *in_c);
int builtin_method_known(const char *cls, const char *m);
int emit_value_methods_reflection(Compiler *c, int id, Buf *b);   /* codegen_call_refl.c */
void emit_value_methods_helpers(Compiler *c, const char *const *texts, int ntexts, Buf *protos,
                                Buf *defs);   /* codegen_call_refl.c */
int builtin_comparable_owns(const char *cls, const char *m);
int builtin_comparable_arity(const char *m);
int builtin_numeric_owns(const char *cls, const char *m);
int builtin_numeric_arity(const char *m, int *out);
void emit_bind_call(Compiler *c, int id, int target, const int *argv, int argc, Buf *b);
void emit_instance_lookup_absent(Compiler *c, int lookup, const char *sym, const char *cls, Buf *b);
void emit_instance_lookup_nomethod(Compiler *c, int id, int tv, Buf *b);
void emit_bind_call_boxed(Compiler *c, int id, int target, int kn, const char *sym, const int *argv, int argc, Buf *b);
int emit_bind_call_wrapper(Compiler *c, int id, int recv, int mi, int capture, int tu, int to, int tr, const int *argv, int argc, Buf *b);
int emit_bind_call_held(Compiler *c, int id, int recv, const int *argv, int argc, Buf *b);
int emit_bind_call_target(Compiler *c, int id, int recv, const CallPlan *plan, const int *argv, int argc, Buf *b);
/* The arms of method mi, a dispatcher of defs a run-time condition chooses, that a Method captured of it may hold
   (each taking and answering as mi does), in arms[], each one's cell test in preds[]; 0 for any other method
   (codegen_call_method.c) */
int cond_capture_arms(Compiler *c, int mi, int *arms, int *preds, int cap);
void emit_bm_abi_args(Buf *b, const char *rb, int abi, const char *sig, int fixed, int rest, int ret, int poly, int pfixed, const char *thunk, int tmin, int tmax);
int emit_method_obj_on_constant(Compiler *c, int id, int recv, const char *sym, Buf *b);
int method_obj_of_native_func(Compiler *c, int recv, const char *sym);
const char *emit_method_thunk(Compiler *c, int mi, int recv_bound, int self_cls, int *out_min, int *out_max);
int emit_method_tramp_fn(Compiler *c, Scope *tm, int shift, const char *fname, int boxed_src, int self_cls, int *out_min, int *out_max);
const char *emit_method_dsend_entry(Compiler *c, int mi, int *out_min, int *out_max);
const char *emit_method_dsend_entry_cls(Compiler *c, int mi, int cls, int *out_min, int *out_max);
void codegen_call_bind_caches_free(void);
int method_defaults_yield(Compiler *c, int mi);
int method_legacy_int_abi(Compiler *c, int mi, int recv_bound, char *out_sig, size_t sigcap, int *out_fixed, int *out_rest, int *out_ret);
int method_node_recv_class(Compiler *c, int recv, int dflt);
int method_poly_abi(Compiler *c, int mi, int recv_bound, int *out_fixed, int *out_ret);
int method_scope_arity(Compiler *c, int target, int *out);
int scope_params_node(Compiler *c, int mi);
/* Is m's parameter i, which has a name, the compiler's own: `__...`, and not one the program's def or define_method wrote? */
int scope_param_synthesized(Compiler *c, const Scope *m, int i);
void emit_bm_legacy_ok(Buf *b, int tmp, int argc, const char *arg_sig);
void emit_int_recv_named(Compiler *c, int recv, const char *name, Buf *b);
void emit_upto_recv(Compiler *c, int recv, int lim, Buf *b);
int emit_implicit_self_member(Compiler *c, int id, Buf *b);
int emit_reopen_own_call(Compiler *c, int id, int dispatch_cid, Buf *b);
int emit_reopen_recv_args(Compiler *c, int id, int mi, int recv, int boxed, const char *box_fn, size_t at, Buf *b);
int emit_reopen_recv_in_order(Compiler *c, int id, int mi, int recv, int boxed, const char *box_fn, size_t at, Buf *b);
void emit_reopen_self_arg(Compiler *c, int id, int mi, Buf *b);
int str_fresh_value(Compiler *c, int n);
int implicit_self_dispatch_cid(Compiler *c, int id, const Scope *self);
CallPlan implicit_self_plan(Compiler *c, int id, int dispatch_cid);

int emit_send_blind(Compiler *c, int id, Buf *b);

int emit_bare_sibling_cmethod_arm(Compiler *c, int id, const NodeTable *nt, const char *name, int argc, const int *argv, Buf *b);
int emit_call_const_cmethod_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv);

#endif
