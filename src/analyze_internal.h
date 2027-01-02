/* Internal shared declarations for the split analyzer (was one 8.4k-line
 * file): util (helpers) / infer (type inference) / scope (registration &
 * specialization) / pass (fixpoint passes) / analyze.c (driver). */
#ifndef SPINEL_ANALYZE_INTERNAL_H
#define SPINEL_ANALYZE_INTERNAL_H
#include "analyze.h"
#include "value_pos.h"
#include "ffi_spec.h"
#ifndef SP_CODEGEN_TU
#include "ast_build.h"
#endif
#include "implied_calls.h"
#include "sp_strtab.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The receiver class for a node inside an instance_eval/exec block, or -1. */
/* codegen_util.c's refusal, called from the analyzer too: declared here so
   no analyzer TU calls it undeclared (an implicit `int` prototype, which a
   wasm link reports as a signature mismatch and an LP64 link hides) */
__attribute__((noreturn)) void unsupported_feature(Compiler *c, int id, const char *msg);
/* A call that would reach a `def self.m` (or a `class << self` def) made
   inside an instance method of the receiver's class (sg_self_in_method,
   analyze_scope.c): in CRuby that def gives the one instance that ran the
   method a method of its own, which a compiled class cannot hold, and the
   scope walk filed it as a class method. Refused, instead of raising
   NoMethodError at run time (#11157). The def itself compiles, as a method
   nobody calls does. Runs after the type fixpoint, on the receivers' types. */
void refuse_self_singleton_calls(Compiler *c);
void unsupported_feature_collect(Compiler *c, int id, const char *msg);
int defer_refusals(void); /* codegen_util.c: explicit opt-in to runtime refusals */
int defer_refusals_at(const Compiler *c, int node); /* ...or the node's file's `# spinel: defer-refusals` */
int ie_class_of(Compiler *c, int node);
int attr_reader_ty(Compiler *c, int id, int cid, const char *name, TyKind *out);
int ie_poly_classes_at(Compiler *c, int node, int *out, int max);
/* an empty row a nested seed built at its kind (narrow_object_arrays) */
int oa_seed_row_literal(int lit);
/* Does the program make a bare Object (`Object.new`)? (analyze_infer.c) */
int an_program_news_object(Compiler *c);
int ie_kernel_global(const char *n);
int ie_call_stays_bare(Compiler *c, int call);
/* set while desugar_missing_method_calls runs: ivn_build keeps the writer entries it read (analyze_pass.c) */

/* Forward declarations for FFI helpers defined later in this file. */
int ffi_arg_int(const NodeTable *nt, int nid);
TyKind ffi_spec_to_ty(const char *spec);
TyKind ffi_ret_to_ty(const char *spec);
int ffi_int64_boxes(const char *spec);
int ffi_find_func(Compiler *c, const char *mod, const char *name);
/* `Fiber.new { }`'s block, or -1 */
int ffi_find_buf(Compiler *c, const char *mod, const char *name);
int ffi_find_reader(Compiler *c, const char *mod, const char *name);
int ffi_find_writer(Compiler *c, const char *mod, const char *name);


/* Re-entrancy guard for yield_value_type: prevents infinite recursion when a
   recursive method forwards its block to itself (e.g. countdown { blk.call }). */
#define MAX_YVT_DEPTH 32

/* Temporary class override for instance_eval block body inference.
   -1 = no override; set to the receiver's class_id while inferring
   the block body so that InstanceVariableReadNode uses the right class. */
extern int an_ie_class_id;
extern int an_ie_usite_ver; /* bumped on each ie_usite mark, which adds no node */


/* method(:sym) helpers (defined in analyze_util.c, shared with codegen) */
const char *method_sym_arg(Compiler *c, int node);
int is_method_obj_call(Compiler *c, int node);
int method_user_override_recv(Compiler *c, int node);
int method_obj_target_mi(Compiler *c, int node);
int method_bound_copy(Compiler *c, int node, int mi);
int method_obj_self_family(Compiler *c, int node, int **cls, int **mi);
int method_obj_alias_owner(Compiler *c, int node, int *sg);
int method_recv_node(Compiler *c, int recv);
int local_takes_unwritten_value(Compiler *c, Scope *sc, const char *vn);
/* 1 for a present block, -1 if split on nil, 0 to keep ordinary forwarding. */
int an_stream_block_pass(Compiler *c, int id, int blk);
int sb_proc_only_literal(Compiler *c, int v, int depth);
int *method_caps_boxed(Compiler *c, int *out_n);
int boxed_recv_may_be_callable(Compiler *c, int recv, const char *name);
int method_recv_nodes(Compiler *c, int recv, int **out);
int method_receiver_lookup(Compiler *c, int recv);   /* the lookup whose receiver a Method holds */
int proc_method_targets_known(Compiler *c, int recv);
int local_sole_range_shape(Compiler *c, int recv);
int local_sole_range_scoped(Compiler *c, int recv);  /* ...passing over same-name locals of scopes that cannot reach it */
int an_range_node_ends(Compiler *c, int n);          /* literal or single-def local Range with finite non-nil ends */
int an_range_shape_may_be_open(Compiler *c, int recv); /* 1 unless recv is shown to be a bounded non-Float Range */
int an_range_end_integer(Compiler *c, int n);        /* Range end shown to be Integer/Bignum (or nil), never Float/Object */
int const_array_elems_all_int_array(Compiler *c, const char *cname);
int *an_parent_map(const NodeTable *nt);
/* May the object const_get call `id` answers be changed or handed on to code that changes it (analyze_desugar_sce.c)?
   `par` is the parent map of the whole table. */
int sce_const_get_kept(const NodeTable *nt, const int *par, int id);
/* Does the program define a const_get of its own? */
int sce_const_get_defined(const NodeTable *nt);
int ll_frame_def(Compiler *c, const NodeTable *nt, const int *parent, int node);   /* the def, class body or thread or fiber block whose $_ node reaches, -1 for the top level; with c NULL no block counts (analyze_desugar.c) */
int ll_is_frame_local(const NodeTable *nt, int node);   /* is lvar node a frame's $_ (analyze_desugar.c): LL_DEF, LL_BLOCK or 0 */
/* (borrowed: an edit that changes the table's version or count, followed by
   another ask, frees it; see analyze_util.c) */
const int *comp_parent_map(Compiler *c);
int header_becomes_raise(Compiler *c, int id, const char *cls, const char *msg);   /* analyze_scope.c: a class or module header made the raise of cls with msg */
int desugar_superclass_races(Compiler *c);
/* Is DefNode d a module mixin hook the load walk splices into each mixing
   class (lr_fire_mixin): `def self.included/extended/prepended` in a module
   body, or `def included/...` in its `class << self` (analyze_desugar.c) */
int an_is_spliced_hook_def(const NodeTable *nt, const int *parent, int d);
/* Is s the detached scope, where code nothing runs as written is filed
   (a hook's own `base.class_eval` block, hook_base_eval_block)?
   analyze_scope.c */
int scope_is_detached(const Scope *s);
int an_record_index_alias(Compiler *c, int ci, int i, ElabRecordAlias *out);
/* lr_fire_mixin's choice to copy a hook's body, shared with the scope
   walk (analyze_elab.c): the mixin site's half, the hook's half, and
   whether the hook's body holds a super */
int lr_mixin_body_site(const NodeTable *nt, int node, int frame);
int lr_hook_body_copies(const NodeTable *nt, int dn, int hb, const char *param, int acts);
int lr_hook_has_super(const NodeTable *nt, int hb);
/* The definite-assignment walk (analyze_unset.c), shared with the nil facts
   (analyze_nil.c): the program's parent map, whether a read of local `nm`
   can run before any write of it (caching the parent map, statement
   positions, per-list memo and per-read answers across unchanged trees),
   and cleanup at the end of analysis. */
int *du_parent_map(const NodeTable *nt);
void du_memo_free(void);
/* Shared nil-guard predicate recognizer (analyze_nil.c): whether NilClass or
   an ancestor reopens a nil-test predicate, atomic nil-test classification on
   a local, and composite predicate implication (&&, ||, !). */
int an_guard_writes_local(const NodeTable *nt, int n, const char *nm, int captured_only);
int an_nil_pred_reopened(Compiler *c, const char *cn);
int an_nil_test_atom(Compiler *c, int node, int allow_write, int *out_var);
int an_pred_implies_nonnil(Compiler *c, int pred, Scope *scope, const char *nm,
                           int when_truthy, int allow_write);
/* The edges an_value_dropped climbs: where a value is passed on to the
   statement or the block that holds it. */
enum { AN_DROP_CLIMB = VPS_ALL };
int an_value_dropped(Compiler *c, const int *parent, int node);
/* The String rule for a local or parameter slot: it holds the handle (analyze_pass.c) */
/* A runtime protocol name: the emitted program can call the method with
   no CallNode of its own (`puts obj` calls to_s). analyze.c */
int method_name_implicitly_invoked(const char *nm);
int local_all_writes_empty_hash(Compiler *c, Scope *sc, const char *name);
int local_all_writes_empty_hash_or_new(Compiler *c, Scope *sc, const char *name);
int local_all_writes_hash_new_or_empty(Compiler *c, Scope *sc, const char *name);
int method_call_param_shift(Compiler *c, int mn, int mi);
void mark_path_builders(Compiler *c);   /* analyze_desugar.c */
void mark_builtin_nil_tests(Compiler *c);   /* analyze_desugar.c */

/* The local whose write's value infer_write_types is typing, or NULL: a read
   of it there is the write reading itself (`t = t.alias(n)`). analyze.c */

#include "sp_strlist.h"
typedef SpNameList ANameSet;
#define QC_MAXDEPTH 8
#define QC_SEGW 256   /* a constant path segment's bytes: a name of SP_NAME_MAX and more */
/* salt: leading underscores of the qualified name, for a class whose plain
   qualified name is one the program's own class already has. head: the
   name of the parent a compact header names and the passes cannot place,
   or "". is_class: a `class` (or a Struct / Data class) the class pass
   recorded, not a `module`. */
/* (QCWrite and pre-record lexical qualification deleted; #10793) */

/* ---- cross-part function declarations (generated by the split) ---- */
int is_builtin_class_name(const char *n);
int process_rlimit_const(const char *n);
const char *process_platform_const_at(int i);
int process_clock_const(const char *n);
void refuse_unreachable_bare_constants(Compiler *c);
int is_builtin_module_name(const char *n);
int const_path_in_closed_builtin(Compiler *c, int id);
int const_path_misses_toplevel(Compiler *c, int id);
int const_path_private(Compiler *c, int id, char *msg, size_t msg_n);
int const_path_is_private(Compiler *c, int id);
int const_class_private_at(Compiler *c, int ci, const char *nm, int site, char *msg, size_t msg_n);
int builtin_module_at(int i, const char **name, int *id);
int is_builtin_exception_name(const char *n);
const char *superclass_builtin_exc_name(const Compiler *c, const NodeTable *nt, int sc);   /* analyze_util.c */
int is_syserr_family_name(const char *n);           /* analyze_util.c */
int builtin_method_known(const char *cls, const char *m);
int builtin_method_known_any(const char *m);   /* codegen_call.c */
int builtin_method_fixed_any(const char *m);   /* ...of a fixed Method#arity (codegen_call.c) */
int builtin_instance_name_known(const char *m);   /* builtin_names.c */
int builtin_name_below_object(const char *m);   /* builtin_names.c */
int enum_call_runs_each_first(const NodeTable *nt, int id);   /* builtin_names.c: an Enumerable call that runs each first */
enum { ENE_NONE, ENE_EMPTY, ENE_ARGERR, ENE_EACH, ENE_GEN, ENE_LAZY };
int enum_call_no_each_form(const NodeTable *nt, int id, const char **msg);
typedef enum { RS_WALK, RS_ENDPOINTS, RS_GUARD } RangeSumRoute;
int an_guard_range_each(Compiler *c, int id, int recv);
/* recv holds a class value (a class, or a Struct.new / Data.define / Class.new answer through a constant or local): its `<<` is no push */
int an_holds_class_value(Compiler *c, int recv);
int an_range_uses_each(Compiler *c, int id, const char *name);
RangeSumRoute an_range_sum_route(Compiler *c, int id);
int enum_no_each_call_class(Compiler *c, int id);   /* analyze_desugar.c: the no-each Enumerable class call id is on, or -1 */   /* builtin_names.c: the other forms on a class with no each */
int builtin_object_method_known(const char *m);   /* builtin_names.c */
int core_method_name_any(const char *m);   /* builtin_names.c: an instance method of any core class */
int builtin_method_arity(const char *cls, const char *m, int *out);
int builtin_cmethod_known(const char *cls, const char *name);
int builtin_cmethod_takes_argc(const char *cls, const char *name, int argc);   /* codegen_call.c */
int builtin_cmethod_known_any(const char *name);
int builtin_cmethod_name_any(const char *name);
int builtin_instance_method_known(const char *cls, const char *m);   /* builtin_names.c */
int prog_code_runs_before(const NodeTable *nt, int st);   /* analyze_desugar.c: may code run ahead of statement st */
int builtin_super_cmethod_known(const char *cls, const char *name);
int builtin_method_names(const char *cls, const char **out, int cap);
int builtin_name_arity_span(const char *name, int with_block, int *lo, int *hi);
int builtin_recv_arity_span(const char *name, int *lo, int *hi);
int builtin_recv_owner_classes(const char *name, const char **out, int cap);
int an_bi_generic_splat(Compiler *c, int id);
int builtin_kernel_fn_span(const char *name, int with_block, int *lo, int *hi);
int builtin_cmethod_span(const char *cls, const char *name, int with_block, int *lo, int *hi);
int builtin_arity_violation(Compiler *c, int id, int non_nil);
int builtin_count_refused_boxed(Compiler *c, int id);
int io_library_count_refused(Compiler *c, int id, const struct BuiltinOp *op, const char *name);
int is_handler_proc_block(Compiler *c, int id);
int builtin_class_id(const char *name);
int md_interp_can_be(const NodeTable *nt, int node, const char *cand);   /* analyze_util.c: can an interpolated String or Symbol spell cand */
int class_is_prim_reopen(Compiler *c, int k);   /* call_plan.c */
const char *elab_const_sole_key(Compiler *c, const char *leaf);
int stdlib_name_from_source(const char *n);
int builtin_class_parent_id(int id);
int desugar_builtin_reopen_named_superclass(Compiler *c);
int desugar_builtin_reopen_self_class(Compiler *c);
int desugar_exc_reopen_bare_calls(Compiler *c);
const char *zsuper_rest_local(Compiler *c, const int *par, int at, const char *nm, char *cp, size_t cap);
int desugar_time_singleton_bare_ctor(Compiler *c);
int desugar_instance_method_mixins(Compiler *c);
int desugar_self_extend_stmts(Compiler *c);
int desugar_builtin_reopen_self_cmethods(Compiler *c);
/* class_ruby_name, class_builtin_superclass_name are declared in compiler.h. */
int builtin_object_method_known(const char *m);
/* core_method_name, object_public_method_name, and object_instance_method_name are declared in builtin_names.h. */
/* analyze_desugar.c, the method_missing facts the bare-call owner
   (cplan_bare_arm) reads: does class k answer nm at call id without
   method_missing, for the call's form? roots_none: the caller found that the
   roots answer nm for k with nothing (cplan_root_answers), so it is not asked again. */
int mm_answers(Compiler *c, int id, int k, const char *nm, int roots_none);
/* ...the part of it every object has: a method of the roots, a top-level def among them, as the bare-call owner
   finds it for self (a class, a class value's side, or BARE_SELF_ANY), or Object's or Kernel's method */
int mm_object_answers(Compiler *c, int id, const char *nm, int self, int roots_none);
/* basicobject_own_method is declared in builtin_names.h. */
/* ...the part of it a builtin class above k's chain answers (String#length for a String subclass); own: only by a
   method of the builtin's own, ahead of Object (not Kernel's Array, which every object has) */
int mm_builtin_above_answers(Compiler *c, int k, const char *nm, int own);
int builtin_read_ignores_block(const char *nm);
int builtin_ignores_block_at(Compiler *c, int id, const char *nm);
int yield_chain_block_unused(Compiler *c, int id);
int boxed_row_has_block(Compiler *c, int id, const char *nm);
int call_block_arg_callable(Compiler *c, int id);
int json_to_json_drops_block(Compiler *c, int id);   /* analyze_infer.c */
int call_block_unused(Compiler *c, int id);
int call_ignored_block_drops(Compiler *c, int id);
int call_block_reaches_no_method_missing(Compiler *c, int id);
int class_inherits_builtin_exception(Compiler *c, int ci);
/* 1 if super node n, in instance method mi `inspect` / `to_s` of a plain
   class, reaches Kernel's, which builds a new String each call. */
int an_user_defines_or_reads(Compiler *c, const char *name);
/* ...counting only the classes that can have an object (analyze_infer.c) */
int an_live_user_defines_or_reads(Compiler *c, const char *name);
/* Does a definition of the program give a class's class_eval family a
   method of its own (a reopening of Module, a singleton def, a module that
   may extend it)? A plain class's instance method of the name is no such
   one (analyze_desugar.c) */
int an_program_owns_class_eval(Compiler *c);
/* Can class k have an object: the census before the fixpoint (ctor_reachable) or
   a builtin, a reopened primitive or a module, whose objects it does not count
   (analyze_infer.c) */
int an_class_live(Compiler *c, int k);
/* ty_matches_class is declared in compiler.h (defined in analyze_util.c). */
/* The universal "what a receiver answers" table (analyze_infer.c) and the
   lookup its consumers use. See the note on AN_POLY_RAW. */
struct an_poly_raw_row { const char *n; int ac; TyKind t; };
extern const struct an_poly_raw_row AN_POLY_RAW[];
int an_poly_raw_argc(const char *name);
/* 1 when a user class defines `name` as an instance method whose return is not
   `want`: the poly dispatch accumulates its arm beside the builtin ones in one
   C temp, so the call must be typed for what both can hold. */
int an_user_ret_disagrees(Compiler *c, int id, const char *name, TyKind want);
/* str.unpack(fmt): can the Integer Array its literal format answers hold a
   nil (a counted directive past the end of the String)? */
int an_unpack_lit_may_pad(const NodeTable *nt, int arg);
TyKind an_class_concrete(Compiler *c, int id, const char *name, TyKind t);
/* analyze_infer.c: what call `id` of `name` answers on an object of a class
   that has no method of the name while classes below it do (#4023's
   dispatch): the join of the plain returns of the arms the dispatch runs;
   TY_POLY for a name a builtin or Object answers, or an arm that is no plain
   method or may answer nil; TY_UNKNOWN while an arm is untyped and
   inference is optimistic */
TyKind an_subclass_dispatch_ret(Compiler *c, int id, const char *name);
void an_record_poly_builtin_ty(Compiler *c, int id, TyKind t);
int an_ty_holds_nil(TyKind t);
/* Is lv a parameter that keeps its type where a pattern binds it: a block's or lambda's that a nested block reads too,
   a `**x` left whole, or one an RBS signature pins? */
int pm_param_kept(const Scope *ms, const LocalVar *lv);
int gvar_seeded_before_read(Compiler *c, const char *gname);
int main_ivar_seeded_before_methods(Compiler *c, const char *name);
int an_empty_container_kind(Compiler *c, int b);
int an_empty_operand_kind(Compiler *c, int b);
int an_bare_empty_container(Compiler *c, int b);
int an_setter_empty_open(Compiler *c, int id, int mi);
int an_setter_empty_read(Compiler *c, int id, int mi);
int an_literal_int_rows(Compiler *c, int arr);
int an_empty_container_disagrees(int kind, TyKind other);
TyKind an_unify_value(Compiler *c, TyKind other, int v);
TyKind an_jump_value_ty(Compiler *c, int v);
int an_or_empty_hash_fallback(Compiler *c, int node);
int an_chunk_family_to_a(Compiler *c, int id);
int yield_mixes_objects(Compiler *c, int mi);
int enum_struct_owns(const char *nm);
const char *an_regex_lit_src(Compiler *c, int nid);
/* str_in is declared in types.h. */
/* array element facts analyze_nullable.c's Integer/Float Array marks and the nil
   fact's pointer Array marks (analyze_nil.c) share */
int slice_read_call(Compiler *c, int call);
int mutated_array(Compiler *c, int recv);
int array_mutation_stores(Compiler *c, int call, int strict, int *from, int *to, int *elems);
int strbuf_elem_first_iterator(const char *n);
int elem_block_params(Compiler *c, int call, int *recv_out);
int nullable_elem_ivar_in(const Compiler *c, int cid, const char *nm, ClassInfo **out);
int nullable_elem_ivar(Compiler *c, int at, ClassInfo **out);
void mark_array_or_nil_slots(Compiler *c);
int mark_nullable_params_of_args(Compiler *c, const int *av, int an, int mi);
void bind_case_callable_subjects(Compiler *c, int nullable, int *changed);

/* The calls named `name`, ascending: for (id = an_calls_named_first(c, nm);
   id >= 0; id = an_calls_named_next(id)). Check each node as before. */
int an_calls_named_first(Compiler *c, const char *name);
int an_calls_named_next(int id);
/* Does the program reach the method `name`: a call of it the program wrote, or a Symbol or String spelling it
   besides node except that may run it (elab_name_spelled: a send, an alias or alias_method, a method object, an
   instance_method copy; not respond_to? or method_defined?)? */
int an_name_reached(Compiler *c, const char *name, int except);
/* May call `call` reach an instance of class or module k, or of a class under it, by its receiver's class facts
   (cls_fact_excludes, as a dynamic call's kill asks them: a module's by the classes that mix it in, a class's under
   a builtin superclass by that builtin's values), or by self's class (a define_method's block's object is its class's
   instance, elab_body_self_object; main, a class body's and a class method's self are none)? A call in a method
   nothing reaches (Scope.reachable) reaches none. */
int an_call_may_reach_instance(Compiler *c, int call, int k);
/* Puts a call `name` (args, -1 for none) between call id and its receiver,
   carrying id's `&.` and receiver visibility; the new call, or -1. */
int an_interpose_recv_call(Compiler *c, int id, const char *name, int args);
void an_keep_written_name(NodeTable *nt, int call, int id);
/* The calls below n0 named any of names (NULL-terminated), ascending, into
   *out, which the caller frees: their count. A pass that acts only on calls
   of those names, and renames no call it has not reached yet, walks these
   instead of every node of the table, and reaches the calls it would. */
int an_calls_named_any(Compiler *c, const char *const *names, int n0, int **out);
/* The same for the calls whose name pred accepts. */
int an_calls_named_if(Compiler *c, int (*pred)(const char *), int n0, int **out);
/* The same for the calls passed a block argument (`&x`). */
int an_calls_with_block_arg(Compiler *c, int n0, int **out);
const int *an_instance_lookup_prelude(Compiler *c, int site, int *count);
/* The local variable writes named `name`, ascending, the same way. */
int an_local_writes_named_first(Compiler *c, const char *name);
int an_local_writes_named_next(int id);
/* Every write and target of a local of the name, the plain writes first */
int an_local_stores_first(Compiler *c, const char *name);
int an_local_stores_next(Compiler *c, const char *name, int id);
/* Is node n under root with no def, class or module between them? -1 where a node on the way has several parents */
int an_place_under(Compiler *c, int n, int root);
/* The calls that can name method m, ascending (the caller frees the list):
   its own name, `new` for an initialize, and the alias names whose chain
   leads to it. Each still has to be resolved; the list only narrows. */
int *an_scope_call_candidates(Compiler *c, Scope *m, int *n);
/* a name the runtime calls with no call the program writes (analyze_cls.c) */
int an_protocol_method_name(const char *nm);
/* Is method scope mi one that only a send of a computed name can call (analyze.c)? */
int an_scope_send_only(Compiler *c, int mi);
/* Is an eval of a run-time text, or a binding, one that raises where it runs (cplan_late_code_why)? */
int an_late_code_site(Compiler *c, int id);
int is_arith_op(const char *op);
int node_is_empty_container(Compiler *c, int node);
int empty_container_copy_recv(Compiler *c, int node, int *frozen_out);
int nt_self_singleton_class(const NodeTable *nt, int recv);
int bind_coerce_operator_params(Compiler *c);
int bind_marshal_hook_params(Compiler *c);
int is_cmp_op(const char *op);
int is_numeric_coerce_op(const char *op);
int numeric_coerce_boxed_op(Compiler *c, const char *op, TyKind rt, TyKind at);
int class_coerce_emittable(Compiler *c, int k);
int class_has_coerce_shape(Compiler *c, int site, int op, int k);
int class_has_to_str_shape(Compiler *c, int site, int op, int k);
int is_eq_op(const char *op);
int an_call_raises(Compiler *c, int id);     /* ...of those, a raise or fail (analyze_infer.c) */
/* Resolve a struct member from a literal key node: a SymbolNode names a
   member; an IntegerNode is a positional index. Returns the member index
   (0-based, matching ivar order) or -1. */
int struct_member_idx(Compiler *c, ClassInfo *sc, int keynode);
int struct_member_idx_float(Compiler *c, ClassInfo *sc, int keynode);
/* A Struct `[]=` (analyze_scope.c): 1 for call id on a receiver typed as
   a class (*cls; only a key no literal names is left a `[]=` there), 2 on
   a boxed one, which reaches the classes poly_recv_classes lists, 0 for no
   such call. struct_aset_members: 1 when class k's `[]=` is the Struct's
   own (no `[]=` of the program's; cplan_struct_aset's), with the members
   [*lo, *hi) the key can name (none for a literal naming no member: it
   raises). */
int struct_aset_receiver(Compiler *c, int id, int *cls);
int struct_aset_members(Compiler *c, int id, int k, int *lo, int *hi);
/* Can the `[]=` that node id makes on its receiver (a call, an index
   op-write, an index target) store into a Struct's member: a receiver typed
   as such a Struct, or a box that can hold one (every box whose classes the
   analysis cannot bound, when the program has one)? */
int struct_aset_may_reach(Compiler *c, int id);
/* Whether an index argument is a Range: a slice, not one element. */
int an_range_index(Compiler *c, int n);
int an_in_def_self(Compiler *c, int n);
/* Is node `block` the block of a builtin iterator's call that runs it with the self around the call, so no
   instance_eval, define_method or method of the program's can give it another (analyze_util.c)? par: the parent map. */
int an_iter_block_keeps_self(const NodeTable *nt, const int *par, int block);
/* Last statement of a scope's body, or -1. */
int scope_body_last(Compiler *c, int mi);
int yield_in_result_position(Compiler *c, int id);
int scope_block_given_else_last(Compiler *c, Scope *sc);
TyKind scope_noblock_ret_with_returns(Compiler *c, Scope *sc, TyKind et);   /* ...joined with its returns' values */
/* ...or the begin a def's own rescue makes its body (analyze_util.c). */
int scope_body_value(Compiler *c, int mi);
/* The block can run in a custom new, its initialize, or both. */
int an_new_block_target(Compiler *c, int id, int *several);
int an_def_value_only(const NodeTable *nt, int def);   /* body and defaults run no user code or ivar reads */
int scope_calls_super(Compiler *c, int s);   /* analyze_reach.c */
/* The expressions whose value method scope mi answers (its body's and each
   `return`'s; see analyze_pass.c). Answers the count, or -1. */
enum { VL_NIL = 1 };
int comp_method_leaves(Compiler *c, int mi, int *out, int cap, int opts, int *has_nil_out);
int method_value_leaves(Compiler *c, int mi, int *out, int cap);
int method_returns_node(Compiler *c, int mi, int id);
int method_value_leaves_or_nil(Compiler *c, int mi, int *out, int cap);
int cmethod_receiver_class(Compiler *c, int mi, int ci);
int block_given_tail_then_last(Compiler *c, int last);
int super_forwards_caller_block(Compiler *c, int id);
int block_pass_is_callers(Compiler *c, const Scope *scope, int block);
/* 1 if `node` is `<&block-param>.call(...)` / .() / [] for method mi -- the
   explicit-call equivalent of `yield`, inlined the same way. */
int is_blk_param_call(Compiler *c, int node, int mi);
int is_yield_or_blk_param_call(Compiler *c, int node);
/* 1 if `node` is an instance_eval / instance_exec handing the method's own block on
   as the value the method ends with: inlined, it answers each site's block value. */
int ie_forwards_block_tail(Compiler *c, int node);
/* 1 if the `return` is written in a lambda, which it leaves instead of the method. */
int return_in_lambda(Compiler *c, int rid);
/* 1 if a ReturnNode lies under `root`, other than under `skip` (-1: none); a def, class or module is a boundary. */
int subtree_has_return(const NodeTable *nt, int root, int skip);
/* 1 if scope `si` returns, other than at `guard_ret`, before it. */
int return_before(Compiler *c, int si, int guard_ret);
TyKind pinned_guard_unpin_ret(Compiler *c, int mi);
/* A proc-typed local's proc_ret: the join of the answers of the procs it is written. 1 on a change. */
int join_local_proc_rets(Compiler *c);
/* Scan a subtree for BreakNode values and return their unified type.
   Stops at DefNode/BlockNode boundaries (inner blocks have their own break scope). */
TyKind scan_break_type(Compiler *c, int body);
/* Unify the value types of every `throw <tag>, <val>` inside a catch block.
   A nested inner BlockNode is still scanned because `throw` is dynamic. */
TyKind scan_throw_type(Compiler *c, const char *tag);
/* The value type of `yield` / a `<&block-param>.call` inside method mi: the
   block-body value type at a (any) call site of mi. Polymorphic, resolved from
   the first matching caller -- matches how the rewrite inlines per call site. */
TyKind yield_value_type(Compiler *c, int mi);
/* Tail expressions of the blocks reaching `mi`'s yield (see analyze_util.c). */
int yield_block_tails(Compiler *c, int mi, int *out, int max);
int yield_block_tails_all(Compiler *c, int mi, int **out, int max);
/* The NextNode ids of a block body that leave that block (vp_each_jump: a
   nested block's, lambda's, def's or loop's own `next` excluded), and its
   BreakNodes too while yield_block_tails_next is 2, at most max; answers how
   many. A `next v` hands v out as the block's value. */
int an_block_nexts(const NodeTable *nt, int body, int *out, int max);
/* The calls whose literal block reaches `mi`'s yield, or -1 when not all
   are known (see analyze_util.c). */
int yield_block_calls(Compiler *c, int mi, int *out, int max);
/* Set: yield_block_tails answers a literal block's `next v` too. */
extern int yield_block_tails_next;
/* The block value reaching `mi` from a child's `super` (see analyze_util.c). */
TyKind yield_value_type_via_super(Compiler *c, int mi);
int method_hands_block_tail(Compiler *c, int mi);   /* mi ends in a super handing its block to a yield-tailed chain */
TyKind method_block_value(Compiler *c, int mi);   /* what the blocks mi is entered with answer, joined */
int method_may_lack_block(Compiler *c, int mi);   /* may some call enter mi without a block? */
/* Whether a block-passing call hands on its enclosing method's own block
   (`...`, `&` of the block parameter) rather than a proc value of its own. */
int call_forwards_own_block(Compiler *c, int cid);
int yield_value_diverges(Compiler *c, int mi);
/* A question of method mi's yield put to the tails of its sites' blocks. A
   recursive call's block can end in that very yield (`r(n - 1) { yield }`):
   asked again on the way, it adds no answer of its own. yield_ask_enter
   answers 0 there; after a 1, yield_ask_leave ends the question. */
typedef enum { YA_DIVERGES, YA_NIL, YA_OPERAND, YA_RECEIVER, YA_ELEMS, YA_BOXED, YA_WIDEN } YieldAskKind;
typedef struct YieldAsk { int mi; YieldAskKind kind; const struct YieldAsk *up; } YieldAsk;
int yield_ask_enter(YieldAsk *a, int mi, YieldAskKind kind);
void yield_ask_leave(const YieldAsk *a);
int yield_boxed_site(Compiler *c, int mi);
int yield_node_diverges(Compiler *c, int node);
int yield_answer_boxed(Compiler *c, int mi);
int nt_subtree_yields(const NodeTable *nt, int id, int in_blocks);
/* Is node `id` the value scope `mi` returns by falling off its end? */
int node_is_scope_tail(Compiler *c, int mi, int id);
TyKind yield_aware_elem_ty(Compiler *c, int node);
int an_user_defines_method(Compiler *c, const char *name);
int an_user_defines_method_any_side(Compiler *c, const char *name);
int an_core_class_defines(const NodeTable *nt, const char *cls, const char *name);
void an_note_meta_symbol(Compiler *c, const char *nm, int is_alias);
int an_prog_touches_method(Compiler *c, const char *name);
int an_prog_own_touches_method(Compiler *c, const char *name);   /* ...in the program's own code (not builtins/) */
int an_struct_members_of_class_value(Compiler *c, int recv, TyKind rt);
int exc_super_reopen_initialize(Compiler *c, int ci);   /* call_plan.c */
int an_rational_conv_maybe(Compiler *c);   /* the program may give an object a to_r or to_int Kernel#Rational calls (analyze_infer.c) */
int an_rational_operand_own_conv(Compiler *c, TyKind t);   /* a Kernel#Rational operand that converts through its own to_r or to_int (analyze_infer.c) */
int an_rational_operand_conv_free(Compiler *c, TyKind t);   /* a Kernel#Rational operand no number that no program #to_r or #to_int reaches (analyze_infer.c) */
/* May a call with these arguments be match(pattern) or match(pattern, position), as far as their count says: a splat or
   keywords leave it to the run */
static inline int match_takes_args(const NodeTable *nt, const int *argv, int argc) {
  int open = nt_argv_has_splat(nt, argv, argc);
  for (int k = 0; k < argc && !open; k++) open = nt_kind(nt, argv[k]) == NK_KeywordHashNode;
  return argc == 1 || argc == 2 || (argc > 2 && open);
}
/* Can the value of `node` be a Hash literal (a local's, a parameter's, a
   program method's, followed as a block argument's Symbols are)? */
int psb_may_be_hash(Compiler *c, int node);
int psb_may_be_symbol(Compiler *c, int node);   /* ... a Symbol: 1 where one may be made at run time, 2 where only literals are found */
int an_complex_operand_no_number(Compiler *c, TyKind t);   /* a Kernel#Complex operand that is no number (analyze_infer.c) */
int an_complex_operand_object(Compiler *c, TyKind t);      /* a Kernel#Complex operand that is a program object (analyze_infer.c) */
int an_rational_conv_maybe(Compiler *c);   /* the program may give an object a to_r or to_int Kernel#Rational calls (analyze_infer.c) */
int an_rational_operand_no_number(Compiler *c, TyKind t);   /* a Kernel#Rational operand that is no number (analyze_infer.c) */
/* Does the program define a method of this name that a Class value may
   run: any def but an instance method of a program class whose instances
   are no classes (a class method, a module's, a singleton's, Object's,
   Module's, Class's, a top-level one, one inside a block)? */
int an_defines_for_class_value(Compiler *c, const char *name);
int an_enum_own_find_index(Compiler *c, int id);
int an_enum_prog_method(Compiler *c, const char *nm);
int an_enum_prog_call(Compiler *c, int id, const char *nm);
int an_enum_reopen_ran(Compiler *c, int id);
int an_enum_reopen_takes_sub(Compiler *c, int id, TyKind rt, const char *nm);
int enum_def_supers(const NodeTable *nt, int n);
/* Split call id, whose name a reopening of Enumerable defines that may run after it, by whether it has: the reopening's
   copy, or the builtin's own (on an object, its class's method or Enumerable's). The first arm, -1 where the order is told. */
int an_guard_enum_reopen(Compiler *c, int id, int recv);
int an_enum_reopen_serves(Compiler *c, int id, TyKind rt, const char *nm);
int an_enum_reopen_copy(Compiler *c, int id, TyKind rt, const char *nm);
int demr_user_method_ignores_block(Compiler *c, int er);
/* Can no method of the program take `name`: no def of it or of method_missing, and no alias, define_method, attr_* or Struct / Data member that names it (or names a method only the run time knows)? */
int an_name_binder_free(Compiler *c, const char *name);
/* ...as how asks (NB_*): does no def (NB_NO_DEFS: no def counts), alias, define_method, attr_* or Struct / Data
   member make a method `name`, nor a method_missing def take its calls (NB_MM: a method_missing counts)? */
enum { NB_MM = 1, NB_NO_DEFS = 2 };
int an_name_maker_free(Compiler *c, const char *name, unsigned how);
/* While held (on), the two above answer from the program as it was when the hold began: for a pass that makes only
   methods of the compiler's own names, and would read every def and maker again after each one. */
void an_name_makers_hold(Compiler *c, int on);
/* Does no object have a method `name`: no core class has it, and the program can make it nowhere? (analyze_method_obj.c) */
int an_name_never_made(Compiler *c, const char *name);
int an_name_unmade(Compiler *c, const char *name);
int an_native_defines_method(Compiler *c, const char *name);
int an_user_recv_defines_method(Compiler *c, const char *name);
int an_any_class_cmethod_at(Compiler *c, int id, const char *name);

/* Compact data-driven typing rows for builtin / boxed call surfaces whose
   return kind depends only on (name, argc, block/splat/feature guards). */
enum {
  APR_AC_ANY      = 127,
  APR_NO_BLOCK    = 1u << 0,
  APR_REQ_BLOCK   = 1u << 1,
  APR_NO_SPLAT    = 1u << 2,
  APR_NO_KWH      = 1u << 3,
  APR_REQ_SOCKET  = 1u << 4,
  APR_FEAT_TIME   = 1u << 5,
  APR_NO_OWN_ARM  = 1u << 6,
  APR_DIRECT      = 1u << 7
};
typedef struct {
  const char *name;
  signed char min_ac, max_ac;
  unsigned char flags;
  TyKind ret;
} AnPolyRule;
enum { AN_POLY_TBL_CAP = 128, AN_POLY_TBL_MAX = 64 };
typedef struct {
  const AnPolyRule *rules;
  signed char head[AN_POLY_TBL_CAP];
  signed char next[AN_POLY_TBL_MAX];
  unsigned char built;
} AnPolyRuleTable;
const AnPolyRule *an_poly_rule_find_h(Compiler *c, AnPolyRuleTable *tbl, const char *name,
                                      unsigned name_hash, int argc, const int *argv, int has_blk);
const AnPolyRule *an_poly_rule_find(Compiler *c, AnPolyRuleTable *tbl, const char *name,
                                    int argc, const int *argv, int has_blk);
/* where the program's own method of a definer's name sits (an_user_method_kinds):
   the self a receiverless call of the name could reach it from */
enum { UDM_CLASS_SELF = 1, UDM_INSTANCE_SELF = 2, UDM_ANY_SELF = 4 };
int an_user_method_kinds(Compiler *c, const char *name);
int an_user_method_reaches(Compiler *c, const char *name, int class_self);
/* a define_method or attr_* on self in scope s whose self is an object no method of the program's answers it on:
   CRuby's NoMethodError, defining nothing */
int an_object_definer_missing(Compiler *c, int call, const Scope *s);
int dsm_memo_form(const Compiler *c, int call, int d, int body);   /* a define_singleton_method replacing the module method it stands in */
const char *dsm_memo_name(const char *nm);
int dsm_memo_call(const Compiler *c, int si);
int dsm_memo_companion(Compiler *c, int si);
int an_block_captures(const NodeTable *nt, int node, int level);
void an_block_env(const NodeTable *nt, int block, ANameSet *names, int *yields);
int an_const_set_call(const NodeTable *nt, int w, const char **name);
int an_const_set_any(const NodeTable *nt, const int *parent, int n);
const char *an_literal_name(const NodeTable *nt, int node);   /* a Symbol or String node's text, or NULL */
int an_visibility_word(const NodeTable *nt, int id);   /* a bare `private`, `module_function`: its BVIS_*, else 0 */
int an_reopens_builtin(const Compiler *c, int id);
int an_subtree_param_named(const NodeTable *nt, int root, const char *name);
int an_paren_tail(const NodeTable *nt, int n);
void *an_grow(void *p, int n, int *cap, size_t sz);   /* room for one more after n entries of sz bytes */
int an_aliases_name(Compiler *c, const char *a, const char *b);   /* does the program alias method a or b (b may be NULL), or an alias it cannot read */
const char *an_block_env_gap(const NodeTable *nt, int block);   /* why a define_method block cannot close over the method around it (it yields to its block), or NULL */
/* The return type of a call to method `mi`. A method whose body is just a
   bare `yield` returns the block's value -- and since it inlines per call
   site, use THIS site's block value type rather than the unified return. */
TyKind method_call_ret(Compiler *c, int mi, int call_id);
int an_encl_always_given_block(Compiler *c, int call_id);
int an_new_keeps_return(Compiler *c, int ci, int smi);
/* A program's own Object method serving a call on a boxed receiver, for a
   name the builtin surface lacks (see analyze_infer.c). */
int sclass_value_call(Compiler *c, int id);   /* analyze_infer.c */
/* is_proc_constant / is_proc_literal are declared in analyze.h (codegen needs them). */
/* 1 if `id` is any proc-creating literal: a proc/lambda/Proc.new call (above)
   or a `->(){}` LambdaNode. */
int is_proc_create(Compiler *c, int id);
int is_lambda_create(Compiler *c, int create);
int local_proc_literal_param_of(Compiler *c, Scope *sc, const char *nm);
int an_store_call_name(const char *nm);   /* a name a call stores into its receiver by */
int an_bam_widen_literal(Compiler *c, int cap);   /* a copied capture's Hash literal follows its wrapper's receiver */
int an_bam_repin_capture(Compiler *c, int cap);   /* a wrapper's receiver pin follows a receiver its stores widened */
int proc_literal_calls_in_sight(Compiler *c, int lit);
void desugar_dynamic_new_kwrest(Compiler *c);   /* analyze_pass.c */
int proc_literal_uncalled(Compiler *c, int lit);
int proc_lit_carrier(Compiler *c, int v, int lit);
int widen_hash_arg_for_store(Compiler *c, int arg, TyKind hk, TyKind hv);
int widen_boxed_arrays_of(Compiler *c, int v);
int pivs_settle_hash_stores(Compiler *c);
int pivs_hash_stores_widened(Compiler *c);
int pivs_hold_box_store(Compiler *c);
void pivs_box_store_widened(Compiler *c);
int pivs_box_stores_widened(Compiler *c);
int pivs_arr_stores_widened(Compiler *c);
int pivs_arr_stores_pending(Compiler *c);
/* A builtin iterator moved onto its copy, `__enum_each_with_index__3(recv) { }`
   (desugar_builtin_enum_calls), iterates its first argument as `recv.each_with_index { }`
   does: the iterator's name in buf, 1 for such a call name. */
int pivs_enum_iter(const char *name, char *buf, size_t n);
int subtree_has_side_effect(Compiler *c, int id);   /* order_plan.c */
/* Can evaluating subtree id raise, or run the program's code, where
   subtree_has_side_effect sees no effect: a constant read that does not find
   its constant at compile time (an_const_read_may_raise: CRuby's NameError,
   or a const_missing), a class variable read (NameError while unset), a call
   CRuby makes that the program does not name (nt_implied_calls: an
   interpolation's to_s, a Hash key's hash, a splat's to_a), a range literal
   whose ends do not compare (nt_range_lit_builds)? Asked before inference,
   where it reads the tree and the constant facts: the settled answers
   (an_expr_may_raise, the operand-order record) exist only after it, and a
   desugar that drops a value nobody reads asks this. After inference a scalar
   operator may have no effect and still raise. (order_plan.c) */
int subtree_may_raise(Compiler *c, int id);
int an_operand_must_run(Compiler *c, int id);
int call_unused_block(Compiler *c, int id);   /* order_plan.c */

/* Nil narrowing (analyze_nullable.c): the facts for a round of the nullable marking,
   and the start of a type-inference round, whose facts are computed when
   first asked. */
void nn_compute(Compiler *c, int round);
void nn_inference_round(Compiler *c);
/* Shared cached ivar-write index (analyze_pass.c): the ivar analogue of the
   local-write index, keyed by ivar name only. Callers confirm name (hash
   collisions), node kind, and defining class on each record. */
int ivw_shared_first(Compiler *c, const char *name);
int ivd_class(const Compiler *c, const Scope *s);
int ivd_first(Compiler *c, const char *name, int cls);
int ivd_node(int rec);
int ivd_next(int rec);
int ivw_shared_node(int rec);
int ivw_shared_next(int rec);
/* A read of an ivar no object of its class can have set (ivar_never_set_in)
   is a written nil: it always answers nil and reads nothing that runs, so
   every rule a literal nil takes applies to it. Run once the class tables,
   the attrs and the mixins are registered, before inference. */
void rewrite_never_set_ivar_reads(Compiler *c);
/* The body return type of a proc-creating node (proc/lambda CallNode literal,
   or a LambdaNode). The last statement of the block/lambda body is the value. */
TyKind proc_node_ret(Compiler *c, int create);
/* Is the Integer a proc's body answers never nil, at each of its exits? */
int int_body_never_nil(Compiler *c, int body);
/* What the proc or method of body `body`, curried, answers: an Integer that may be nil is boxed. */
TyKind curry_body_ret(Compiler *c, int body);
/* The body return type (`#call`'s result) of a proc-valued expression, or
   TY_UNKNOWN if not statically known. Resolves a literal directly, a local's
   recorded proc_ret, and a method call's recorded ret_proc_ret. */
TyKind proc_ret_of(Compiler *c, int node);
/* The return type of a proc-typed expression's `.call`; poly when unknown. */
TyKind proc_call_ret(Compiler *c, int recv);
#ifndef SP_CODEGEN_TU
TyKind infer_call(Compiler *c, int id);
#endif
TyKind infer_uncached(Compiler *c, int id);
void scope_reserve_param(Scope *s);
void scope_add_param(Scope *s, const char *name, const char *wname, int defnode);
void collect_def_params(Compiler *c, int def_id, Scope *s);
/* Class k's instance method `name` that def (disp_def_build, at no line of
   the program) declares, a helper no call of the program names (the space
   in its name, name_is_synth_method), its scope walked, reached when run */
int synth_def_scope(Compiler *c, int k, const char *name, int def, int run);
char *dm_eval_name(Compiler *c, int node, const char *bv, int lit);
const char *builtin_class_of_type(TyKind t);
int object_fallback_class_of_type(TyKind t);
/* Whether method `m` can take call `call_id`'s arguments (analyze_pass.c) */
int method_takes_call_args(Compiler *c, Scope *m, int call_id);
const char *resolve_class_alias(Compiler *c, const char *cname);
int resolve_class_alias_id(Compiler *c, const char *cname);
const char *resolve_class_alias_chain(Compiler *c, const char *cname);
const char *const_alias_source(Compiler *c, const char *cname);
int const_alias_value(Compiler *c, const char *cname);
void walk_scope(Compiler *c, int id, int scope_idx, int class_id);
/* Where the load phase stands at a node (analyze_elab.c): the statement it
   is in (e, its seq; -1 where no record is made) and how that statement
   runs -- its file, the top-level statement holding it, the statement whose
   body opened its class frame (-1: main's), its nesting for the dump,
   whether it may not run or may run partly (may, partial), the statement
   around it whose body may run again (rep, LrStmt.rep) -- and what the
   node is to it (kind, EP_*). A statement's node and the nodes on its path
   to the bodies it runs (EP_SPINE: a branch, a rescue clause, a written
   value's call, a block run at once) lead to those bodies: a statement
   list (EP_LIST), whose elements are statements, or a lone expression
   (EP_NEW), which is one. Any other node is one of the statement's
   (EP_NODE). bits: LR_LATE / LR_BODY of the node; defer: a block whose call
   keeps it to run later, so that its nodes are late; kept: on a block of a
   call the record does not know (elab_block_runs 0), which may run it at
   once or keep it to run later, so its statements may run after any later
   point too. fmay: may, counted
   from the frame: a condition stands between the node and the body (or
   main's file) holding it; fpartial: partial, counted from the frame. sure:
   an else clause that runs whenever its
   condition is reached (the condition's predicate is a constant false,
   nt_pred_const). rescued: the body of a begin with rescue clauses, whose
   statements may not run but for those that run whenever the begin does
   (prog_rescue_sure), or a list in the first of them that may raise,
   which runs: 1 in the begin's own frame, 2 in a frame opened under it (a
   class body), whose statements may not run only from outside it. bmay:
   in the body of a top-level reopening of a builtin class that a
   condition holds (LrStmt.bmay). blk: in an iterator's block, counted from
   the frame; skip: surely not reached when the frame's body runs (a block
   around it that surely runs no time, a statement ahead of it in a block
   that surely leaves it); unsure: neither that nor surely reached (a block
   not known to run at least once, a statement ahead of it in a block that
   may raise or leave it): LrStmt.blk, skip, unsure. A block whose call
   keeps it to run later (defer: a define_method's, a proc's, at_exit's, a
   Thread's) keeps the three of the block around it: one in a block that
   never runs is never made. norun: inside an iterator's block that may run no time (its count not sure, or surely
   zero), whatever frame opens under it: a class body there runs only where the block does. */
typedef struct {
  int e, file, top, frame, depth, rep;
  int list;   /* the statement list the node is an element of (a StatementsNode), -1 for a lone expression */
  unsigned char may, partial, kind, bits, defer, fmay, fpartial, sure, kept, rescued, bmay, blk, skip, unsure, norun;
} ElabPos;
enum { EP_NODE, EP_SPINE, EP_LIST, EP_NEW };
ElabPos elab_child(Compiler *c, int p, int ch, const ElabPos *pp);
int elab_may_freeze_class(Compiler *c);   /* a method-table edit can raise FrozenError */
int elab_write_value_kind(NodeKind k, int *may);   /* a write whose value the load walk places where the write stands */
int elab_ref_last(const NodeTable *nt, int id, int ref);
int elab_walk_enter(Compiler *c, int ch, ElabPos *pos);
void elab_walk_leave(Compiler *c, int e);
void elab_walk_rest(Compiler *c, int id, ElabPos pos);
void elab_walk_site(Compiler *c, int id, const ElabPos *pos);
int elab_header_entity(Compiler *c, int node, const ElabPos *pos);
int elab_header_clash(Compiler *c, int node, int *value);
/* ...the earlier `class` header of the same class that has surely run before class header `node` (the class
   it reopens), -1 for none */
int elab_header_prior_class(Compiler *c, int node);
/* ...do superclass reference a of class header `header` and b of an earlier header name the same class, as the record
   resolves each where it stands (`T = S` then `class C < T` names S's class): 1 the same, 0 two different classes, -1
   where the record does not know either one */
int elab_super_refs_same(Compiler *c, int header, int a, int b);
/* ...a definition of the header's constant that may have run before it (a write under a condition) and holds a
   literal value, which the header cannot reopen where it has run: its node, -1 for none */
int elab_header_value_may(Compiler *c, int node);
void elab_place_path(Compiler *c, int node, int path, const ElabPos *pos);
int scope_qualified_name(Compiler *c, int id, int np, int salt, char *out, size_t cap, char *rb, size_t rcap);
char **elab_const_key_map(Compiler *c);
void qc_rule_prepare(Compiler *c, char **keys);
void qc_rule_release(void);
int qc_rule_qualifies(Compiler *c, int id, int k);
int isa_guard_class(Compiler *c, int id, int *ret);   /* `return v if v.is_a?(K)`: K (analyze_pass.c) */
int qc_rule_nested(Compiler *c, int id);
void elab_builder_entity(Compiler *c, int node, const ElabPos *pos);
void elab_header_opened(Compiler *c, int node, int cls, int made);
int elab_rec_open(Compiler *c, int node, int cp, const char *cname, const char *rname, int encl);
void elab_prov_apply(Compiler *c);
void elab_unplaced_headers_check(Compiler *c);
void header_parent_encloses(Compiler *c, int par, int child, const char *leaf, int named);
enum { ELAB_SITE_SURE = 2 };
void elab_load_sites(Compiler *c, int stmt, void (*fn)(void *ud, int load, int in_place), void *ud);
void walk_scope_stmt(Compiler *c, int stmt, int k, int scope_idx, ElabPos pos);
int scope_own_defaults(Compiler *c, int di);
void register_module_functions(Compiler *c);
void register_method_visibility(Compiler *c);
void register_locals(Compiler *c);
int new_recv_classes(Compiler *c, int recv, int *out, int cap);
int new_recv_every_class(Compiler *c, int recv);
int dm_each_inner(const NodeTable *nt, int call);   /* the define_method call of `[...].each { |v| define_method(...) { } }`, else -1 */
void register_struct_members(Compiler *c, ClassInfo *cls, int val);
/* The member names a splat's list resolves to (`Struct.new(*KEYS)`), or -1 */
int resolve_symbol_list(Compiler *c, int node, const char **out, int cap, int depth);
int struct_member_names(Compiler *c, int val, const char **out, int cap);   /* a record call's member names, as registered */
int struct_member_accessor(Compiler *c, int val, const char *name);
void register_structs(Compiler *c);
int desugar_object_extends(Compiler *c);
void register_singleton_defs(Compiler *c);
void register_attr_versions(Compiler *c);
void register_attrs(Compiler *c);
void register_sg_civ_after_extends(Compiler *c);
void register_builtin_bare_new(Compiler *c);
void register_aliases(Compiler *c);
void register_alias_methods(Compiler *c, int modules, int early);   /* analyze_scope.c */
void scope_copy_method_shape(Scope *dst, Scope *src);    /* analyze_scope.c */
void register_undefs(Compiler *c);
int class_side_undef(Compiler *c, int id, int cls, const char *name);   /* analyze_scope.c: an undef takes name from cls's class side at call id (1), may (2) */
void register_removes(Compiler *c);
int is_c_ident(const char *s);
int is_c_ident_u8(const char *s);
void register_globals_consts(Compiler *c);
void desugar_method_singleton_define(Compiler *c);
int ffi_arg_int(const NodeTable *nt, int nid);
TyKind ffi_spec_to_ty(const char *spec);
void register_ffi_decls(Compiler *c);
void rewrite_ffi_alias_calls(Compiler *c);
void ffi_check_active_callbacks(Compiler *c);
int ffi_find_func(Compiler *c, const char *mod, const char *name);
int ffi_find_func_over_builtin(Compiler *c, const char *mod, const char *name);
int ffi_find_buf(Compiler *c, const char *mod, const char *name);
int ffi_find_reader(Compiler *c, const char *mod, const char *name);
int ffi_find_writer(Compiler *c, const char *mod, const char *name);
int infer_global_const_types(Compiler *c);
int infer_multiwrite_const_types(Compiler *c);
int masgn_tuple_rhs(const NodeTable *nt, int value);
int multi_return_elem_types(Compiler *c, int value, TyKind *out, int max);
int oa_value_dropped(Compiler *c, int id);   /* does nothing read the value of statement id? (analyze_obj_array.c) */
int multi_return_elem_nodes(Compiler *c, int value, const int **elems);
int scope_tuple_elem_nodes(Compiler *c, int mi, const int **elems);   /* analyze_pass.c: the same for a method scope */
int method_overridden_below(Compiler *c, int site, int cid, const char *name, int mi);   /* analyze_pass.c: a descendant answers `name` with another method */
void resolve_parents(Compiler *c);
int module_alias_def_source(Compiler *c, int mod_id, int an, const char *nw, const char *root);   /* the method a module's alias can be a copied def of, or -1 */
void register_rt_sites(Compiler *c);   /* ClassInfo.rt_site of the run-time classes' site classes */
/* the names the program defines methods of (analyze_desugar.c); does a
   statements body only declare, so nothing it runs sees its class? */
int program_def_names(const NodeTable *nt, ANameHash *defnames);
int body_only_declares(const NodeTable *nt, int body, const ANameHash *defnames);
/* `@x op= v` / `@x ||= v` / `@x &&= v` as the plain read and write, in place */
int cbi_defined_ivar_node(const NodeTable *nt, int node);
void cbi_ivar_presence_result(NodeTable *nt, int node, int predicate);
void cbi_lower_op_writes(NodeTable *nt, int node);
int cbi_rewritten_access(const NodeTable *nt, int id);
void cbi_restore_access(NodeTable *nt, int id);
void resolve_inherited_aliases(Compiler *c);
void settle_object_builtin_aliases(Compiler *c);
void settle_mixin_aliases(Compiler *c);       /* an alias names the method in effect where it appears */
void process_include_body(Compiler *c, int ci, int body_node, int only_stmt);
void register_includes(Compiler *c);
int desugar_included_self_class(Compiler *c, int body, const char *cn);
int desugar_included_bare_builtin(Compiler *c, int body, const char *cn);
void register_include_attrs(Compiler *c);
void rewrite_attr_supers(Compiler *c);
void rewrite_self_attr_empty_writes(Compiler *c);
void unmark_referenced_module_sources(Compiler *c);
void register_extends(Compiler *c);
/* Can another receiver use this class method without specializing the body? */
int an_singleton_bind_shared(Compiler *c, const Scope *s);
int cmethod_needs_specialization(Compiler *c, int mi, int ci, int def_cls, int *has_new);
int cmethod_needs_specialization_kept(Compiler *c, int mi, int ci, int def_cls, int *has_new);
void specialize_inherited_cls_new(Compiler *c);
void register_prepends(Compiler *c);
void inherit_members(Compiler *c);
int infer_inherited_ivars(Compiler *c);
int infer_cvar_types(Compiler *c, int nil_only);
int infer_ivar_types(Compiler *c);
/* 1 if `name` (incl '@') is an ivar pinned by an --rbs seed in class `ci`;
   the ivar inference write sites consult this to avoid widening a pinned slot. */
int class_ivar_pinned(ClassInfo *ci, const char *name);
/* The --rbs declared type of the ivar a read node names (analyze_rbs.c); TY_UNKNOWN when none. */
TyKind rbs_ivar_read_declared(Compiler *c, int id);
void class_pin_ivar(ClassInfo *ci, const char *name);
void class_unpin_ivar(ClassInfo *ci, const char *name);
/* 1 if a seed still pins the slot against a value of type `vt`; a Hash
   keyed by boxed values reaching a Hash the seed keys by one class drops
   the seed (see seed_form_gives_way in analyze.c) */
int rbs_ivar_pins_drop_class_side(Compiler *c);
int class_ivar_pin_holds(Compiler *c, ClassInfo *ci, const char *name, TyKind vt);
int param_seed_holds(Compiler *c, LocalVar *lv, TyKind at);
int param_seed_takes_bigint(LocalVar *lv, TyKind at);
int ret_seed_holds(Compiler *c, Scope *s, TyKind r);
/* A version a later definition replaces, which a version entry may still run, whose
   body answers, at any value it can return, a type its return seed cannot hold: the seed is dropped there.
   The signature describes the method its class ends with. */
int replaced_ret_seed_gives_way(Compiler *c, int si);
void apply_inline_rbs(Compiler *c);
void apply_rbs_seeds(Compiler *c, const char *path);
int pdl_is_absent_marker(const NodeTable *nt, int v);  /* the Symbol an omitted argument leaves for a default the body runs */
void apply_seed_family_returns(Compiler *c);
int inline_rbs_has_errors(const Compiler *c);
void check_rbs_obj_array_seeds(Compiler *c);
void check_seed_contradictions(Compiler *c);
int reassert_rbs_param_seeds(Compiler *c);
void analyze_rbs_reset(Compiler *c);
void analyze_strict_reset(void);
static inline int is_empty_array_literal(const NodeTable *nt, int id, int cap) {
  if (id < 0 || id >= cap || nt_kind(nt, id) != NK_ArrayNode) return 0;
  int en = 0; nt_arr(nt, id, "elements", &en);
  return en == 0;
}
void sp_narrow_memo_bump(void);
int infer_write_types(Compiler *c);
void seed_unsupplied_nil_defaults(Compiler *c);
int infer_container_flow(Compiler *c);
void an_cls_facts(Compiler *c);   /* analyze_cls.c (#8530) */
int an_builtin_only_p(void);
int an_reads_behind_root(int id);   /* is the call read for its builtin answer, Object's method left out? */
/* Is the builtin-only re-derivation (an_builtin_answer) asking about the call whose receiver is recv: the answer of
   a dispatch's default arm, which takes the receivers no class's method of the name answers? */
int an_builtin_reading(int recv);
int an_read_only_inference(void);
void infer_note_tree_edits(Compiler *c);   /* the node table's edits since the last look, as moves of the owners of the nodes */
unsigned long infer_memo_edits(const Compiler *c); /* what infer_type's memo is keyed by */
int infer_memo_usable(void);                       /* ... and whether it is in use */
void infer_memo_recursion_cut(void);
unsigned an_infer_tree_gen(void);                  /* the open top-level inference tree's generation, 0 outside one */
#ifndef SP_CODEGEN_TU
TyKind an_builtin_answer(Compiler *c, int id);
#endif
void an_prepare_builtin_entries(Compiler *c);
void an_builtin_arm_facts(Compiler *c);
/* the kind of a value of class self_cls: a reopened builtin's own (Time -> TY_TIME),
   else the object */
TyKind infer_builtin_self(Compiler *c, int self_cls);
TyKind builtin_value_kind(const char *n);   /* the builtin class n's own value kind, or TY_UNKNOWN */
TyKind an_self_node_type(Compiler *c, int id);
int an_yield_site_builtin_answer(Compiler *c, int id, TyKind kind, TyKind *out);
/* g_scopes_settled is declared in compiler.h. */
int poly_expr_flows_container(Compiler *c, int node);
int rejoin_local_writes(Compiler *c);
int widen_arrays_from_map_bang(Compiler *c);
void intern_block_params(Compiler *c);
int local_all_writes_empty_array(Compiler *c, Scope *sc, const char *name);
int local_all_writes_fresh_array(Compiler *c, Scope *sc, const char *name);   /* analyze_pass.c */
/* Widen what array argument `arg` can be to the general Array (analyze_pass.c):
   1 on a change */
int widen_arg_array(Compiler *c, int arg);
/* Can every array value `v` can be be the general Array (analyze_pass.c)? */
int array_sources_widenable(Compiler *c, int v);
int infer_param_hash_value(Compiler *c);
/* Apply a parameter pass to each initialize that super in self.new can
   reach. Only the type pass marks a newly reached version entry. */
int visit_super_new_initializers(Compiler *c, int id, Scope *s, int reach,
                                 int (*visit)(Compiler *, int, int));
int bind_call_params(Compiler *c, int call_id, int mi);
/* Does NilClass's method mi leave what its calls pass as it is, so that its parameters can be boxed without a store the
   caller's object misses: it only reads them, and an Array or a Hash does not leave by its answer? *given (NULL at
   first, the caller frees it) holds what the calls pass, read once for the methods asked about. */
int nil_method_reads_params(Compiler *c, int mi, unsigned char **given);
int param_src_misfits(Compiler *c, Scope *m, LocalVar *p, TyKind ct, const int *argv,
                      const ArgLayout *L);
void call_layout(Compiler *c, Scope *m, const int *argv, int argc, ArgLayout *L);
int layout_plain_arg(Compiler *c, Scope *m, const int *argv, const ArgLayout *L, int i);
int call_param_arg(Compiler *c, Scope *m, const int *argv, int argc, int i);
int spliced_rest_poison(Compiler *c, Scope *m);
int unassigned_param_read(Compiler *c, Scope *sc, int n);
int param_rest_misfits(Compiler *c, Scope *m, LocalVar *p, TyKind ct, const int *argv, int an);
/* opt_before_required and arg_slot_for_param are declared in compiler.h. */
int arg_layout_plain_arg(Compiler *c, Scope *m, int pos_argc, int i); /* codegen_fold.c */
int arg_layout_param_node(Compiler *c, Scope *m, int call, int i, int *spread); /* codegen_fold.c */
int zsuper_param_source(Compiler *c, Scope *s, Scope *pm, int j);         /* codegen_fold.c */
int ty_runs_no_code(TyKind t);  /* order_plan.c: a builtin reading such a value runs no program code */
int refl_member_of_struct_superclass(Compiler *c, int ci, const char *m);  /* analyze_scope.c */
int reopen_arm_answers(Compiler *c, int kmi, const char *name);            /* analyze_scope.c */
/* rest_packable_arm, cls_switch_rest_arm, and class_is_comparable are declared in compiler.h. */
/* More codegen-side helpers the analyzer calls (declared here so no analyzer
   TU calls one undeclared, as with unsupported_feature above; codegen_internal.h
   declares the same). */
/* call_args is an inline alias to nt_call_args in node_table.h. */
int recv_is_const(const Compiler *c, const NodeTable *nt, int recv, const char *name);  /* analyze_elab.c */
int is_exc_name(const char *n);                                  /* codegen.c */
/* Is call id a respond_to? by a literal Symbol or String, with a literal include_all if
   any (on any receiver: a class value's arms read the cells of each class it
   may hold, cplan_class_value_presence)? */
int respond_to_literal_shape(const NodeTable *nt, int id);
/* ...one the version cells may answer (cplan_cmethod_presence), on a
   constant, self or no receiver? The load record asks it of the source's
   readers (lr_refl_take) before any class is known (analyze_util.c). */
int respond_to_cells_shape(const NodeTable *nt, int id);
/* ...and is it `method(:k)` / `public_method(:k)` by a literal Symbol on a
   constant, self or no receiver: a Method's maker that takes the entry a
   call of the name takes (lr_refl_take)? */
int capture_cells_shape(const NodeTable *nt, int id);
/* Is call id a method list on a constant whose names the version cells may answer (cplan_list_cells;
   lr_refl_take asks it): 1 for `C.singleton_methods` (or `(true)`, `(false)`), a class's class-side list;
   2 for `C.instance_methods(false)` and its public_, private_ and protected_ forms, its own instance
   methods', on self too where self is one class a class body or a class_eval block runs on, or a class method of a
   class (list_cmethod_class); 0 for any other */
int list_cells_shape(Compiler *c, int id);
void desugar_attr_flag(Compiler *c);
/* The class whose own instance methods list id names (shape 2 of list_cells_shape): the class its receiver names, or
   for a receiverless list the class self is in a class body or a class_eval block; -1 for none (and for one in a
   class method, list_cmethod_class) */
int list_recv_static_ci(Compiler *c, int id);
/* The class or module whose class method's body holds own list id (list_cells_shape 2) on self or with no
   receiver, a `def self.m` or a def in `class << self`: self there is that class or one below it, or the module;
   -1 for any other list */
int list_cmethod_class(Compiler *c, int id);
/* ...is that method one of Module, Class or a module, whose self is the class of the scope? */
int list_module_method(Compiler *c, int id);
/* ...and is call id a list of a whole chain's methods, of one the plan may read the cells of (cplan_list_cells):
   `x.methods`, `x.public_methods`, `K.instance_methods` and the like with no argument or `true` (an object's list
   also with a flag the run decides), and no block; 0 for any other (its own methods' form, `(false)`, reads the
   tables) */
int list_chain_shape(const NodeTable *nt, int id);
/* Is id a list of a class's own instance methods (`k.instance_methods(false)` and its kin) on a value the run gives,
   whose arm for each class the value may be reads that class's cells as the list on its constant does? */
int list_own_class_value(const NodeTable *nt, int id);
/* ...and `x.public_methods(false)`, an object's list of its class's own public methods, or its private_methods(false)
   or protected_methods(false) (the plan reads their cells as it reads a chain's) */
int list_own_object_shape(const NodeTable *nt, int id);
/* May a respond_to? answer for a name other than by the methods: the program
   defines respond_to_missing? (a method_missing is no answer: respond_to?
   does not ask it). The cells answer no respond_to? then. */
int respond_to_missing_defined(Compiler *c);
/* ...of an instance of class cls: a respond_to_missing? its chain holds, or
   one the tables do not place on a class (one a binder makes, or a top level
   or root class's def, which every object has); cls < 0: any. A singleton's
   or an extended module's is not asked here: the mixin passes keep master's
   handling for such programs (rtm_singleton_reach, analyze_scope.c) */
int respond_to_missing_reaches(Compiler *c, int cls);
/* ...answer respond_to? call id for an instance of cls: not the methods half
   the split keeps (rtm_or, desugar_respond_to_missing), and one reaches cls */
int respond_to_missing_answers(Compiler *c, int id, int cls);
int exc_has_nonstring_msg_override(Compiler *c);                 /* call_plan.c */
int exc_has_nonstring_inspect_override(Compiler *c);             /* call_plan.c */
int is_fresh_array(Compiler *c, int v);                          /* analyze_pass.c */
int an_is_fresh_hash_value(Compiler *c, int node);               /* analyze_pass.c */
int an_is_fresh_array_value(Compiler *c, int node);              /* analyze_pass.c */
int ivar_assigned_in_initialize(Compiler *c, int k, const char *ivn);
/* Does class k's initialize write ivar ivn on every path, through both arms of an `if` or a `case`, `super` and self's
   own methods (analyze_nil.c)? Asked while the types are inferred, so it finds the methods by name alone. */
int new_sets_ivar(Compiler *c, int k, const char *ivn);
/* May an `allocate` make an object of class k with ivn unset (analyze_nullable.c)? */
int allocated_without(Compiler *c, int k, const char *ivn);  /* analyze_nullable.c */
/* kwh_lookup and kwh_named_captures_string_keys are declared in node_table.h. */
int lazy_endpoint_is_infinite(Compiler *c, int right);           /* analyze_util.c */
int scope_is_shadowed(Compiler *c, int s);                       /* codegen_util.c */
int str_append_chain(Compiler *c, int recv, int **chain, int *base);  /* codegen_util.c */
int subtree_may_reassign_state(Compiler *c, int id);             /* order_plan.c */
int subtree_may_run_proc(Compiler *c, int id);                   /* order_plan.c */
/* The type a READ of ivar slot `iv` yields (a shared-mutable string slot
   reads as a plain String). Shared with the receiver-face helpers. */
TyKind ivar_value_ty(ClassInfo *ci, int iv);
int infer_range_call(Compiler *c, int id, TyKind rt, TyKind *out);
int range_object_face(const char *name);  /* Object's face of a Float / String range */
int infer_poly_call(Compiler *c, int id, TyKind rt, TyKind *out);
int an_arg_may_be_bignum(Compiler *c, int arg);
int infer_object_call(Compiler *c, int id, TyKind rt, TyKind *out);
int infer_arysub_call(Compiler *c, int id, TyKind *out);
TyKind infer_op_assign_type(Compiler *c, TyKind lhs, int write);
int op_assign_widens(const NodeTable *nt, int id, TyKind rhs);
int op_assign_boxes_rational(const NodeTable *nt, int id, TyKind lhs, TyKind rhs);
/* what an Integer power (`b ** e`, `b.pow(e)`, `x **= e`) is beyond a plain Integer, or TY_UNKNOWN; recv -1 for the op-write */
TyKind infer_int_pow_type(Compiler *c, int id, int recv, int exp);
int infer_array_call(Compiler *c, int id, TyKind rt, TyKind *out);
int infer_array_reduce(Compiler *c, int id, TyKind rt, TyKind *out);
/* The Array kind an empty `[]` seed of reduce/inject call id takes from its block's pushes
   (analyze_infer_recv.c): an Integer or Float Array, TY_UNKNOWN while not typed, else TY_POLY_ARRAY */
TyKind reduce_empty_seed_kind(Compiler *c, int id);
int infer_hash_call(Compiler *c, int id, TyKind rt, TyKind *out);
/* bop_find for the call `id`, recording the row under --plan-check */
struct BuiltinOp;
const struct BuiltinOp *an_bop_find(Compiler *c, int id, TyKind rt, const char *name,
                                    int argc, int has_block);
/* an_bop_find for the BOPF_BOXED row of kind rt (bop_find_boxed) */
const struct BuiltinOp *an_bop_find_boxed(Compiler *c, int id, TyKind rt, const char *name,
                                          int argc, int has_block);
/* an_bop_find with the call's arguments' kinds (inferred), so the rows that
   guard an argument are read too */
const struct BuiltinOp *an_bop_find_arg(Compiler *c, int id, TyKind rt, const char *name,
                                        int argc, const int *argv, int has_block);
/* the row inference finds for call `id` on a receiver of kind `rt`, recording nothing */
const struct BuiltinOp *an_bop_row_for_kind(Compiler *c, int id, TyKind rt);
int an_matchdata_opt_int(Compiler *c, int call, TyKind rt, const char *name, int argc);
/* bop_result_args with the call's arguments' kinds (inferred) */
TyKind an_bop_result(Compiler *c, const struct BuiltinOp *op, TyKind rt, int id, int argc, const int *argv);
int an_open_eq_reaches(Compiler *c, int open, TyKind rt, int arg);
int an_delete_asks_open_eq(Compiler *c, int id, TyKind rt, int arg);
/* the facts bop_result_args reads beside the operands' kinds (BOPX_*) */
int an_bop_facts(Compiler *c, const struct BuiltinOp *op, int id);
/* method_call_ret(c, mi, id) for a call an arm of infer_call bound to the
   user method mi, recording the binding (via UC_*, the class owner_ci whose
   chain was searched) under --plan-check */
TyKind an_user_call(Compiler *c, int id, int mi, int via, int owner_ci);
/* the record alone, for an arm that answers the bound call another way */
void an_user_call_record(Compiler *c, int id, int mi, int via, int owner_ci);
int infer_numeric_call(Compiler *c, int id, TyKind rt, TyKind *out);
/* arg1's kind (TY_UNKNOWN when there is no second argument) and whether a
   one-argument Range literal's own left/right bound is Float-typed (0
   otherwise) -- the two extra pieces ty_recv_builtin_result's clamp arms
   need beyond arg0, computed the same comp_ntype-based way both of its
   callers already compute arg0. const-safe (comp_ntype only reads an
   already-settled cache), so codegen's const Compiler* can call it too. */
void ty_recv_call_extra_args(const Compiler *c, const int *av, int argc,
                              TyKind *arg1, int *range_has_float_bound);
/* The array a map-shaped call answers from its block's tail (analyze_infer_recv.c). */
TyKind infer_sum_block_ty(Compiler *c, int block);
int for_frame_of(const NodeTable *nt, const int *par, int id);   /* analyze.c: the nearest def, block, lambda, class body or program around id, a `for`'s own block aside */
TyKind infer_map_block_ty(Compiler *c, int id, int block);
TyKind infer_map_block_elem_ty(Compiler *c, int block);
void step_kw_positional(Compiler *c, NodeTable *nt, int id, int args, int to_v, int by_v, int by_first);
int step_kw_unknown(Compiler *c, NodeTable *nt, int id, int args);
int step_kw_own_method(Compiler *c, int id);
/* kw_error_message, kw_names_add, kw_key_inspect are declared in compiler.h; kw_key_again in node_table.h. */
/* A range endpoint that is the infinite Float constant (analyze_infer.c). */
int infer_end_is_float_inf(Compiler *c, int right);
int propagate_prep_params(Compiler *c);
int infer_default_param_types(Compiler *c);
int infer_params_from_ivar_hash_ops(Compiler *c);
int infer_hash_params(Compiler *c);
int infer_array_params(Compiler *c);
int infer_string_params(Compiler *c);
int infer_param_types(Compiler *c);
int infer_param_types_settle(Compiler *c);
/* Every node's type at one point of the late passes (node_types_take): a
   pass handed one joins again only the calls and stores whose inputs have
   widened since. A node made after it had no type then. */
typedef struct { TyKind *ty; int n; } NodeTypes;
void node_types_take(Compiler *c, NodeTypes *s);
int an_store_widened(Compiler *c, int id, const NodeTypes *before);
int infer_changed_param_types(Compiler *c, const NodeTypes *before);
int rejoin_changed_masgn(Compiler *c, const NodeTypes *before);
int rejoin_changed_pattern_locals(Compiler *c, const NodeTypes *before);
int infer_changed_store_types(Compiler *c, const NodeTypes *before);
int infer_for_index(Compiler *c);
int infer_catch_block_params(Compiler *c);
void infer_bigint_loop_locals(Compiler *c);
/* --no-bigint: refuse each place a Bignum value starts (a node typed Bignum
   none of whose operands is); see analyze.h g_no_bigint. */
void refuse_bigint_values(Compiler *c);
void block_sites_index(Compiler *c);
int block_forward_sites(int si, const int **sites);
int block_sites(Compiler *c, int si, const int **sites);
int block_site_args(Compiler *c, int si, int site, int call);
int method_obj_block_sites_each(Compiler *c, int ymi, int call, int depth,
                                int (*visit)(Compiler *, int, const int *, int, void *), void *ctx);
int a_is_fiber_or_gen_create(Compiler *c, int id);   /* analyze.c */
/* A block's (or a proc literal's) parameters as its binders count them:
   P leading requireds, O optionals, Q posts, R a rest marker (`*r`, `*`,
   a trailing comma), nk keywords; kw when a trailing keyword hash goes to
   the keywords (named ones, or any `**`), never to a positional. */
typedef struct { int pn, num, P, O, Q, R, nk, kw, lambda; } BlockSig;
void block_sig(Compiler *c, int params, int lambda, BlockSig *s);
const char *block_sig_name(Compiler *c, const BlockSig *s, int i);
const char *block_sig_kw_name(Compiler *c, const BlockSig *s, int k);
/* What block_site_types records per positional beside its type: a site may
   leave it without a value (BS_ABSENT), or pass it a literal nil (BS_NIL). */
enum { BS_ABSENT = 1, BS_NIL = 2 };
void block_site_types(Compiler *c, const BlockSig *s, const int *av, int ac,
                      TyKind *pos, char *absent, TyKind *kws);
/* How a value binds a block parameter (block_site_values): itself, one of
   its elements, or one of its elements' elements (a lone splat's operand
   whose one element the block takes apart). BLOCK_REST names the rest,
   whose elements the values are; rix the one of them at a literal index
   (ELEM_ANY: any). */
enum { BV_WHOLE, BV_ELEM, BV_ELEM2 };
enum { BLOCK_REST = -2 };
typedef int (*BlockValueVisit)(Compiler *c, int v, int how, void *ctx);
int block_site_values(Compiler *c, const BlockSig *s, const int *av, int ac, int at, int rix,
                      BlockValueVisit fn, void *ctx);
int block_param_values(Compiler *c, int holder, int at, int rix, BlockValueVisit fn, void *ctx);
int block_param_index_values(Compiler *c, Scope *sc, const char *nm, int rest, int rix,
                             BlockValueVisit fn, void *ctx);
int block_param_element_sources(Compiler *c, Scope *sc, const char *nm, int (*fn)(Compiler *, int, void *), void *ctx);
int block_settle_types(Compiler *c, int blk, const BlockSig *s,
                       const TyKind *pos, const char *absent, const TyKind *kws);
int infer_block_params(Compiler *c);
LocalVar *when_eqq_param(Compiler *c, int wn, int cond);
int narrow_site_boxed_block_params(Compiler *c);
/* Prefix call id with n statements. stm has room for the call at stm[n]. */
void fwd_wrap_call(Compiler *c, int id, int *stm, int n);
int desugar_to_proc_block_arg(Compiler *c);
/* The block argument of a send by a run-time name that block argument blk, of a call the send may make, stands for;
   -1 for any other. The send converts its block, once for every call it may make: they convert none. */
int dsend_block_source(const NodeTable *nt, int blk);
/* The one write of the local a send by a run-time name hands its block argument blk in, the slot its calls read; -1 where
   blk is no such send's. */
int dsend_slot(Compiler *c, int blk);
int dsend_waits(const NodeTable *nt, int id);   /* a send whose calls wait for its block argument's slot */
/* Give the slot val, with statement hold (or -1) ahead of it: nodes from base on are new. */
int dsend_slot_set(Compiler *c, int slot, int hold, int val, int base);
int in_defined_operand(Compiler *c, int id);
int psb_may_be_symbol(Compiler *c, int node);
/* The innermost enclosing block or lambda in this frame, or -1. */
int an_local_block(NodeTable *nt, int id);
void an_add_block_local(NodeTable *nt, int block, const char *name);
int desugar_proc_expr_block_arg(Compiler *c);
int desugar_to_hash_splat(Compiler *c);
int desugar_kernel_array_conv(Compiler *c);
int desugar_splat_to_a(Compiler *c);
int desugar_builtin_splat_forward(Compiler *c);
int desugar_callable_index_splat(Compiler *c);
int desugar_boxed_splat_arity_raise(Compiler *c);
int desugar_boxed_lazy_ignored_block(Compiler *c);
int desugar_marshal_dump_to(Compiler *c);
int desugar_scrub_bang_block(Compiler *c);
int desugar_match_block(Compiler *c);
void an_blockless_answer(NodeTable *nt, int id);   /* a call that lost its block no longer answers as the block form does */
void an_blockless_arm_name(NodeTable *nt, int arm, int id);   /* a renamed call's blockless arm takes the written name */
int an_fiber_raise_scope(Compiler *c, int si);
int an_fiber_raise_defined(Compiler *c);
int an_call_blk_is_own_param(Compiler *c, int id);   /* recv.m(.., &block), block the method's own `&block` */
int lower_transform_keys_mapping(Compiler *c, int id, int late);   /* transform_keys(mapping) -> a block */
int an_time_kwsplat_split(Compiler *c, int call);   /* Time.new(*a, **h) -> h.key?(:in) ? Time.new(*a, in: ..) : Time.new(*a) */
void split_forwarded_kwsplat_calls(Compiler *c);   /* send(:puts, *, **) made of `...` -> **.empty? ? send(:puts, *) : .. */
int builtin_class_arity_spec(const char *cls, const char *m, int *min, int *max,
                             const char **lo_exp, const char **hi_exp);
int builtin_class_arity_spec_blk(const char *cls, const char *m, int *min, int *max,
                                 const char **lo_exp, const char **hi_exp);
#define SPL_MAX_ARITY 7   /* the most arguments desugar_builtin_splat_forward spreads a splat into */
int builtin_splat_forward_bounded(const char *m, int cap);
int builtin_class_arity_unproved(const char *cls, const char *m);
int builtin_counts_when_walked(const char *cls, const char *m);
/* The row an Integer or a Float (k) answers `name` with argc arguments
   from (and a literal block, has_block, where the row's block form takes
   one), for a boxed value that may be either, or NULL: only where CRuby's
   argument counts prove argc right for the class, as a row's own range can
   be the legacy any-count one (analyze_infer.c) */
#ifndef POLY_ROW_KINDS
#define POLY_ROW_KINDS
/* A builtin kind a boxed value answers its own rows for: the class CRuby counts its arguments by, and the run-time
   test of the box (the temp, up to three times) */
typedef struct { TyKind kind; const char *cls, *test; } PolyRowKind;
extern const PolyRowKind poly_row_kinds[];   /* ended by a NULL cls */
int poly_kind_answers(Compiler *c, const PolyRowKind *p, const char *name);
#endif
const struct BuiltinOp *poly_kind_row(Compiler *c, TyKind k, const char *name, int argc, int has_block);
int desugar_lazy_method_call(Compiler *c);
int desugar_value_callable_forwards(Compiler *c);
/* a Range's call forwarding the method's own block, split on block_given? (analyze_desugar.c) */
int an_range_fwd_branch(Compiler *c, int id);
int desugar_blockless_enum_chain(Compiler *c);
int desugar_root_scoped_constants(Compiler *c);
void desugar_reopened_builtin_constants(Compiler *c);
int desugar_singleton_body_ivars(Compiler *c);
int desugar_singleton_reflect_attrs(Compiler *c);
int desugar_once_or_const_writes(Compiler *c);
const char *errno_canonical_name(const char *n);   /* analyze_util.c */
int errno_const_listed(const char *n);   /* analyze_util.c: Errno::N is a CRuby Errno constant */
const char *const_node_errno_name(Compiler *c, int v);   /* analyze_util.c: Errno::N path to static name */
void desugar_class_reopen(Compiler *c);
int is_class_const(const NodeTable *nt, int id);   /* a `Class` constant read */
typedef struct {
  int negated;        /* 1 if effective polarity is inverted (UnlessNode XOR odd `!`) */
  int has_bang;       /* 1 if a `!` call was stripped from the predicate */
  int pred_call;      /* CallNode for *_method_defined? */
  int recv;           /* receiver node (-1 bare, SelfNode, or const ref) */
  const char *pred;   /* predicate method name */
  const char *method; /* literal target method name */
  int mask;           /* visibility bitmask: 1=pub, 2=prot, 4=priv, 3=pub|prot */
  int inherit;        /* 1 (default/true) or 0 (false/nil) */
  int then_body;      /* StatementsNode for main branch (-1 if empty) */
  int else_clause;    /* ElseNode or elsif IfNode (-1 if none) */
} MdGuardInfo;
int parse_md_guard(const NodeTable *nt, int st, MdGuardInfo *out);
/* target: the class the guard asks (NULL: not known), so a mutator whose
   self cannot be it or a superclass of it is passed over */
/* Does subtree n write local `name` (an assignment or a target of it, at
   any depth), or call binding, through which a local may be written? */
int lr_local_written(const NodeTable *nt, int n, const char *name);
int md_has_pending_body_mutator(Compiler *c, const char *m, const char *pred,
                                LoadPoint before_p, const char *target);
int elab_point_repeats(Compiler *c, int node);
int elab_walk_strictly_after(Compiler *c, int node, LoadPoint before_p);
int elab_node_in_unentered_deferred_file(Compiler *c, int node);
/* A proven forwarding entry made by changing an inherited method's
   visibility in a class method before node, or -1. */
int elab_inherited_word_vis(Compiler *c, int cls, const char *name, int node);
int elab_explicit_vis_for_builtin_at(Compiler *c, int cls, const char *name, int own, LoadPoint p);
/* Does every visibility word and undef the program gives `name` on cls surely run where it stands (none under a
   condition, in a block or a method body, or past a throw)? 1 where there is none. */
int elab_body_words_sure(Compiler *c, int cls, const char *name);
/* Do all the visibility words the program gives `name` on cls (`private :m`), one at least, run after point p for sure? */
int elab_vis_words_all_after(Compiler *c, int cls, const char *name, LoadPoint p);
int md_pred_defined_in_ast(const NodeTable *nt, const char *pred);
int desugar_def_unless_method_defined(Compiler *c);
int desugar_with_object_index(Compiler *c);
int lazy_chain_held(const NodeTable *nt, int id, int *indexed);
int lazy_source_known(const NodeTable *nt, int id);   /* is its source surely asked for Enumerable's lazy? */
int desugar_builtins(Compiler *c);
int desugar_enum_walk_calls(Compiler *c);
int desugar_catch_without_block(Compiler *c);
int desugar_eval_without_block(Compiler *c);
int desugar_quant_callable_pattern(Compiler *c);
int desugar_index_op_write_user(Compiler *c);
int desugar_var_op_write_user(Compiler *c);
void spell_out_op_writes_for_missing(Compiler *c);
int desugar_main_self_call(Compiler *c);
int desugar_cmethod_cvar_reflection(Compiler *c);
int desugar_builtin_enum_calls(Compiler *c);
int undo_enum_direct_calls(Compiler *c);
int an_builtin_root_enum_each(Compiler *c, int ci, const char *name);
int an_builtin_root_enum_super(Compiler *c, int ci, const char *name);
int an_container_own_walk(Compiler *c, int id, TyKind rt, const char *name);   /* a reopened #each on Array or Hash, and a method of the class's own (analyze.c) */
int an_builtin_sub_own_call(Compiler *c, int id, int ci, const char *name);   /* ...at call id (analyze.c) */
int an_builtin_sub_own_each(Compiler *c, int ci, const char *name);   /* a Hash or Array subclass with a program #each, whose builtin defines name itself (analyze.c) */
int an_array_sub_answers(Compiler *c, int ci, const char *name);
int bam_boxed_reopen_clone(Compiler *c, int def_node, const char *name);
int desugar_builtin_scalar_defs(Compiler *c);
int desugar_builtin_scalar_calls(Compiler *c);
int desugar_random_draws_typed(Compiler *c);
void unrewrite_cloned_scalar_calls(Compiler *c, int base);
int revert_widened_builtin_scalar_calls(Compiler *c);
/* Block iterator the nested-table narrow pass keeps. each / map / zip stay
   on the typed emitter. each_with_index / reduce / inject are rewritten
   onto builtins/enumerable.rb; the copy's own each is what walks the table. */
/* what a walk's block does with each row of a table (nested_row_iter_call) */
enum { ROW_WALK_NONE, ROW_WALK_BINDS, ROW_WALK_SPLITS };
int nested_row_iter_call(Compiler *c, int id);
int fold_static_is_a(Compiler *c);
int merge_block_recorded(Compiler *c);
int narrow_empty_array_args_by_yield(Compiler *c);
int builtin_enum_name_index(const char *name);
void enum_send_copy_take(NodeTable *nt, int call);
void enum_send_copy_take_own(NodeTable *nt, int call);
int an_class_includes_enumerable(Compiler *c, int ci);
int an_enum_reaches(Compiler *c, int ci);   /* analyze.c: ...through a superclass or a mixin too; -1 where it may */
int method_body_next_to_return(NodeTable *nt, int id);
int desugar_enumerable_via_to_a(Compiler *c);
int desugar_enumerable_via_to_a_settled(Compiler *c);
int desugar_public_method(Compiler *c);
int desugar_lister_flag_arg(Compiler *c);
int desugar_class_eval_value(Compiler *c);
int desugar_instance_eval_builtin(Compiler *c);
int desugar_kernel_conv_builtin_owned(Compiler *c);
/* First binding of a saved constructor name, including a prior def. */
int an_record_alias_start(Compiler *c, int an);
int an_lower_record_index_alias(Compiler *c, int id, int ci, int an);
/* Visibility predicate for a captured constructor, or -1. table_only
   means the caller already supplies the respond_to_missing? arm. */
int an_record_alias_pred(Compiler *c, int id, int table_only);
/* Record constructor alias reached by a literal send to a constant or
   fixed class self. Return the alias node and set *owner, or return -1. */
int an_record_send_alias(Compiler *c, int id, int recv, const char *nm, int *owner);
int desugar_builtin_class_var_recv(Compiler *c);
const char *bca_nested(const char *path);
void bca_spell_path(NodeTable *nt, int id, int up, const char *in);
int desugar_class_body_bare_new(Compiler *c);
int desugar_bare_spawn(Compiler *c);
int desugar_json_state_to_json(Compiler *c);
int desugar_copy_hook_supers(Compiler *c);
int super_passes_copy_original(Compiler *c, int id, const char *param);
int desugar_kw_init_zsuper(Compiler *c);
int desugar_kw_init_hash_new(Compiler *c);
int desugar_json_parse_core(Compiler *c);
int desugar_json_generate_core(Compiler *c);
int desugar_bare_class_self_calls(Compiler *c);
int desugar_bare_sg_reader_calls(Compiler *c);
int desugar_ie_bare_object_calls(Compiler *c);
int desugar_main_singleton_calls(Compiler *c);
int desugar_bare_attr_method_obj(Compiler *c);
int desugar_bare_object_reopen_calls(Compiler *c);
int desugar_bare_reopen_override_calls(Compiler *c);
int desugar_descendant_reader_calls(Compiler *c);
int desugar_owned_require_loads(Compiler *c);
int desugar_masgn_store_evidence(Compiler *c);
int desugar_index_assign_user_recv(Compiler *c);
int desugar_index_assign_value(Compiler *c);
int desugar_io_console_modes(Compiler *c);
int desugar_io_nonblock_block(Compiler *c);
int desugar_blockless_tap(Compiler *c);
/* Is a tap on a boxed receiver Kernel's wherever no class of the program defines or undefines the name: no OpenStruct
   may have a member of it, no attribute reader answers it, and no BasicObject lacks it? */
int an_kernel_tap_alone(Compiler *c);
/* A call of tap or then on a boxed receiver, split by whether a class of the program answers the name for it: the
   other values' arm is marked as Kernel's. 1 when made. */
int an_split_own_kernel_call(Compiler *c, int id, int recv, const char *name);
int desugar_reader_index_write(Compiler *c);
int class_eval_on_body_self(Compiler *c, int call);   /* the block runs as the statements of the body the call stands in, self its class */
int incl_give_self(Compiler *c, NodeTable *nt, int node, int cls);
void incl_give_sclass_self(NodeTable *nt, int node, const char *cls);
void incl_sclass_blk_base(NodeTable *nt, int node, const char *param, int cls, int in_blk);
int incl_writes_param(NodeTable *nt, int node, const char *param);
int cb_walk_give_self(Compiler *c, int frame);
int elab_has_singleton_method(Compiler *c, int cls, const char *name, LoadPoint p);
int elab_class_builtin_method(Compiler *c, int cls, const char *name, LoadPoint p);
int desugar_socket_constants(Compiler *c);
int desugar_file_constants(Compiler *c);
int desugar_path_exception_reopens(Compiler *c);
void desugar_hook_param_defs(Compiler *c);
int desugar_hook_defs(Compiler *c);
int desugar_own_class_eval(Compiler *c);
int desugar_own_allocate_super(Compiler *c);
int desugar_core_body_calls(Compiler *c);
int desugar_outside_removals(Compiler *c);
int desugar_outside_defs(Compiler *c);
void odf_deepen(NodeTable *nt, int node, int lv);   /* node, moved into a block: the locals of a scope lv or more levels out of it stand one deeper */
int desugar_class_eval_mixed(Compiler *c);
int desugar_own_class_eval_defs(Compiler *c);
int desugar_clone_rest(Compiler *c);
int desugar_removals_over_enumerable(Compiler *c);
int desugar_hash_subclass_patterns(Compiler *c);
int desugar_forwarding_beside_builtin(Compiler *c);
int desugar_own_vis_word_defs(Compiler *c);
int desugar_block_to_class_eval(Compiler *c);
int desugar_class_list_evals(Compiler *c);
char *sce_known_text(const NodeTable *nt, int call);   /* the literal text a class_eval call runs, NULL for another (freed by the caller) */
int desugar_object_definers(Compiler *c);
int desugar_blockless_definers(Compiler *c);
int refuse_instance_eval_defs(Compiler *c);
int desugar_class_side_self_class_new(Compiler *c);
int desugar_class_new_singletons(Compiler *c);
int desugar_user_send_others(Compiler *c);
int desugar_method_missing_super(Compiler *c);
int desugar_exc_missing_calls(Compiler *c);
int desugar_ostruct_delete_field_block(Compiler *c);
int desugar_super_method_missing(Compiler *c);
int desugar_missing_cmethod_calls(Compiler *c);
int desugar_missing_method_calls(Compiler *c);
int desugar_missing_cvalue_calls(Compiler *c);
int desugar_nilable_object_nil_methods(Compiler *c);
int desugar_method_missing_why(Compiler *c);
int desugar_self_kernel_call(Compiler *c);
int desugar_bare_main_split(Compiler *c);
int desugar_bare_kernel_split(Compiler *c);
int desugar_core_kernel_name_split(Compiler *c);
int ie_receiverless_self_class_of(Compiler *c, int id);
int ie_block_self_class_of(Compiler *c, int id);
int desugar_self_class_eval_blocks(Compiler *c);
int desugar_builtin_class_eval_body(Compiler *c);
int desugar_self_eval_block_args(Compiler *c);
int enumerator_own_with_object(Compiler *c, int id);
const LowerRow *lower_row_nt(const NodeTable *nt, int id, int family);   /* the family's row call id's shape matches */
int lower_row_spliced(const NodeTable *nt, int family);
int desugar_const_recv_vis_words(Compiler *c);
int desugar_math_runtime_vis(Compiler *c);
int desugar_class_eval_undefined_guards(Compiler *c);
int desugar_eval_block_self_param(Compiler *c);
int desugar_builtin_class_eval(Compiler *c);
int desugar_class_eval_block_stmts(Compiler *c);
int desugar_class_eval_aliases_elsewhere(Compiler *c);
int desugar_class_eval_guard_jump(Compiler *c);
int desugar_class_eval_value_tail(Compiler *c);
int desugar_class_eval_value_hoist(Compiler *c);
int desugar_iter_block_vis_words(Compiler *c);
int desugar_inherited_new_words(Compiler *c);
int desugar_kernel_reopen(Compiler *c);
int desugar_missing_to_ary(Compiler *c);
int desugar_top_public_object(Compiler *c);
int desugar_object_new_block_ivars(Compiler *c);
int is_builtin_module_mixin_name(const char *leaf);
const char *builtin_explicit_mixin_name(const NodeTable *nt, int st, int *is_sclass);
int toplevel_include_object_eligible(Compiler *c, int st);
const char *method_body_builtin_sclass_mixin(const NodeTable *nt, int st);
void elab_ensure_builtin_mixin_class(Compiler *c, int node, const char *leaf);
/* Tell the load record of class cls, made for a builtin the program opens without a header (`def Kernel.m`): its walks
   compare with the record's core slots. */
void elab_core_class_made(Compiler *c, int cls);
int desugar_table_loop_const_sets(Compiler *c);
int args_seen_copies(Compiler *c, int args, int **out);
int desugar_builtin_class_alias_reads(Compiler *c);
int desugar_table_loop_defines(Compiler *c);
int desugar_define_method_numbered_params(Compiler *c);
int desugar_errpos_gvar(Compiler *c);
int desugar_attr_const_splat(Compiler *c);
int attr_splat_may_name(Compiler *c, int call, int splat, const char *name);
int desugar_alias_runtime_names(Compiler *c);
int desugar_sclass_readers_through_class(Compiler *c);
int desugar_self_accessors(Compiler *c);
void mark_self_accessors(Compiler *c);
int desugar_protocol_readers(Compiler *c);
int desugar_constant_path_self_alias(Compiler *c);
void desugar_builtin_subclasses_include(Compiler *c);
void desugar_missing_to_hash(Compiler *c);
int desugar_dynamic_const_get_arms(Compiler *c);
int desugar_value_const_missing(Compiler *c);
int desugar_const_get_missing(Compiler *c);
int fwd_body_def(const NodeTable *nt, int st);
int an_plain_const_name(const char *s);   /* a constant name that starts with an ASCII capital, no path */
int desugar_reopen_implicit_self(Compiler *c);
int desugar_handle_ivars(Compiler *c);
int desugar_fiber_prepended_init(Compiler *c);
int desugar_handle_reopen_self_recv(Compiler *c);
int desugar_call_or_write_reopen(Compiler *c, int settled);
void desugar_diverging_or_writes(Compiler *c);
int for_frame_of(const NodeTable *nt, const int *par, int id);   /* analyze.c: the nearest def, block, lambda, class body or program around id, a `for`'s own block aside */
int ct_node_binds(const NodeTable *nt, int id, const char *meth);
int ct_method_defined(const NodeTable *nt, const char *meth);   /* the program defines `meth` anywhere (analyze_ct.c) */
int ct_method_defined_from(const NodeTable *nt, const char *meth, int from);   /* ...in the nodes from `from` on */
int ct_method_defined_for_class_values(const NodeTable *nt, const int *parent, const char *meth);   /* ...where a class or module value reaches it */
int ct_loop_consts_given_elsewhere(const NodeTable *nt, const int *parent, int count, int loop,
                                   const char *const *leaves, int n);   /* a const_set loop's names are given a value elsewhere (analyze_ct.c) */
int ct_table_each_changed(const NodeTable *nt, const int *parent, int count, const char *cls, const char *meth);   /* the program changes cls#meth (analyze_ct.c) */
void ct_table_each_memo_reset(void);
int ct_table_each_changed_now(NodeTable *nt, const char *cls, const char *meth);   /* the same of the whole table, kept as a step appends nodes */
int ct_in_walk_loop_block(const NodeTable *nt, const int *parent, int call);   /* a call in a loop the walk may run (analyze_ct.c) */
int ct_value_discarded(const NodeTable *nt, const int *parent, int id);   /* nothing reads the value of `id` (analyze_ct.c) */

/* ---- the lowering table (analyze_lower.c, #9898) ----
   The rewrites the load stage makes are the rows of one table, run by one
   driver. A row's visit rewrites the shape it eliminates at one node; its
   left says whether that shape is at a node, for SPINEL_LOWER_CHECK. The
   driver owns the loop: lower_run visits every node below the count at its
   entry, in ascending id, those no root reaches included. */

/* the rows, in the order the stage runs them */
enum {
  LW_DEFINE_METHOD_ZSUPER, LW_SEQ_OPERAND, LW_CONST_PICKED_VALUE, LW_SYM_PROC_BLOCK, LW_FWD_SUPER_TO_REST, LW_FORWARDABLE_DELEGATORS, LW_INTERP_UNDEF_ALIAS_NAMES, LW_NIL_BLOCK_ARG, LW_GUARDED_INCLUDE, LW_UNDEF_RESCUED, LW_CONST_LOCAL_MIXIN, LW_CONST_SET_WRITE, LW_TOP_CONST_PATH_WRITE, LW_THREAD_START, LW_MARSHAL_RESTORE, LW_SOCKET_OPEN, LW_SYSTEM_OPTIONS, LW_KERNEL_GEM, LW_RANDOM_DRAWS, LW_BACKTRACE_LOCATIONS, LW_IO_POPEN_BLOCK,
  LW_USER_BACKTICK, LW_LITERAL_UNDEF_METHOD, LW_EXPLICIT_INITIALIZE_CALLS, LW_NOARG_DISPLAY_WRAPPERS, LW_BIND_ATTR_HELPERS,
  LW_PAREN_BLOCK_ARG, LW_PAREN_OPERANDS, LW_OWN_METHODS_LIST, LW_SEND_CLASS_MAKERS, LW_CLASS_VALUE_RECORD_BUILDERS, LW_BODY_SEND_DECL, LW_DEF_SEND_DECL, LW_BODY_MIXIN_EACH, LW_BODY_CLASS_EXEC_ARGS, LW_BUILTIN_REOPEN_SELF_CALLS, LW_RESCUE_NONLOCAL_REF, LW_BUILTIN_IVARS, LW_SELF_SUPERCLASS, LW_STRUCT_SUBCLASS_NEW_WRITE,
  LW_REFUSE_SUPERCLASS_EXPRS, LW_RESCUE_BLOCK_BODIES, LW_BIND_MEMBER_HELPERS,
  LW_MARK_SYM_PROC_BLOCKS, LW_BUILDER_BLOCK_PARAM, LW_BODY_LOCAL_SCOPES, LW_ERRNO_ALIASES, LW_PAREN_DEF_BODY, LW_MARK_MATCH_RANGES,
  LW_MARK_RANGE_LOCALS, LW_DUPLICATE_UNDERSCORE_PARAMS, LW_ENCODING_QUERIES, LW_ALIAS_METHOD_STRING_NAMES, LW_ALIAS_METHOD_SELF,
  LW_ALIAS_METHOD_VALUES, LW_BODY_INHERITED_ALIAS, LW_REASSIGNED_BLOCK_PARAMS, LW_BODY_SINGLETON_CLASS_META, LW_CLASS_BODY_VALUES,
  LW_BODY_SELF_IVAR_ACCESS, LW_CONST_IVAR_CALL, LW_BLK_PARAM_WRITES, LW_REST_PARAM_WRITES, LW_YIELD_IN_CLOSURE,
  LW_SAFE_NAV_ATTR_WRITE, LW_CONST_ATTR_OP_ASSIGN, LW_STORED_ENUM_EACH,
  LW_SINGLETON_CLASS_DEFINE_METHOD, LW_EMPTY_HASH_COMPARE_BY_IDENTITY, LW_DEFINE_METHOD_PROC_ARG, LW_DEFINE_METHOD_PROC_ARG_EVAL,
  LW_DEFINE_METHOD_CAPTURES, LW_DEFINE_METHOD_KEYWORDS, LW_NAME_ANON_BLOCK_KWREST,
  LW_SYM_TO_PROC_CALL, LW_SYM_TO_PROC_LAMBDA, LW_ENUM_CHAIN_SHAPES, LW_BUILTIN_KWSPLAT, LW_RIGHTWARD_PATTERN, LW_MATCH_PREDICATE,
  LW_SORT_BY_WITH_INDEX, LW_FORWARDING_TO_REST_CALLEE, LW_ANON_BLOCK_PARAM, LW_BLOCK_IMPLICIT_REST,
  LW_MULTI_VALUE_JUMP, LW_CMP_BLOCK_REST, LW_BLOCK_DESTRUCTURE_PARAMS, LW_FOR_NONLOCAL_INDEX, LW_ENUM_FOR_WITH_ARGS,
  LW_ENUMERATOR_PRODUCE, LW_PARAM_DEFAULT_ASSIGNS_LOCAL, LW_RECURSIVE_PARAM_DEFAULTS,
  LW__COUNT
};

typedef struct LowerCtx {
  int check;                /* SPINEL_LOWER_CHECK=1: the rows are checked and the compile stops */
  int findings;             /* what the check reported */
  int rewrote[LW__COUNT];   /* per row, the nodes it rewrote (the check's report) */
  int n0;                   /* the node count at the running row's entry */
  int owner, body;          /* LF_STMT: the body owner being visited and its StatementsNode */
  int scope;                /* LF_SCOPE: the node whose tag names the scope being visited (the owner, or a splice's first statement) */
  const int *scope_stmts;   /* ... and the scope's statements: the owner's body, or the splice's statements */
  int scope_n;
  /* scratch of the running row, zero at each run */
  int serial;               /* the fresh-name counter of a run */
  int *ids;                 /* node ids a row's gate collected for its visits */
  int nids;
  const char **aliases;     /* recursive_param_defaults: the program's alias pairs, new name then old */
  int naliases;
  /* the parent map (lower_parents), valid for the table it was made of */
  int *parent;
  int parent_n, parent_live;
  unsigned parent_version;
  unsigned long parent_edits;
  int prog_memo[6];         /* answers of the whole program a row asks for as needed: -1 until asked */
  int send_defined[2];      /* does the program define send, public_send, among its first send_scanned nodes */
  int send_scanned[2];
  /* spans (lower_span): code a step splices in after rows have run */
  unsigned char ran[LW__COUNT];     /* the row has run over the program */
  unsigned char settle[LW__COUNT];  /* ... and a span left it to lower_settle: LF_PROGRAM, or its gate said yes anew */
  unsigned char gate_no[LW__COUNT]; /* its gate said 0 at its last run over the program */
  unsigned char span_gate[LW__COUNT];   /* its gate in this step's spans: 0 not asked yet, 1 no, 2 yes */
  int *span_ids[LW__COUNT];         /* the ids that ask collected (ids), for the step */
  int span_nids[LW__COUNT];
  struct LowerSpan *span;   /* the span being lowered, or NULL: the program */
  int span_step;            /* spans were lowered since the last lower_settle */
  int span_now;             /* ... and they are the walk's, lowered one splice at a time as it makes them */
  int *later, nlater, clater;   /* span_now: (row, owner) pairs, a row that visits the body's owner, which
                                   lower_settle visits once for all the spans of that body */
  int fw_gate_scanned;      /* forwardable gate: high-water node count already scanned negative */
} LowerCtx;

typedef int LowerFn(Compiler *c, LowerCtx *lc, int id);
/* a row's question of the whole program, asked once at the start of a run: 0 skips the run */
typedef int LowerGate(Compiler *c, LowerCtx *lc);

int lower_stmt_at(const NodeTable *nt, const LowerCtx *lc, int stmt);   /* the place of stmt in lc->body (LF_STMT rows) */
const int *lower_parents(Compiler *c, LowerCtx *lc);   /* every node's parent, made at a row's first ask in a run */
void lower_begin(Compiler *c, LowerCtx *lc);
void lower_check_unreachable(Compiler *c, LowerCtx *lc, const char *row, int root);   /* SPINEL_LOWER_CHECK: no root reaches the subtree at root */
void lower_say(LowerCtx *lc, const char *row, const char *what);   /* SPINEL_LOWER_CHECK: one finding of row's */
int lower_run(Compiler *c, LowerCtx *lc, int row);   /* the nodes it rewrote */
int lower_run_batch(Compiler *c, LowerCtx *lc, const int *rows, int nrows);   /* fused single-pass sweep over compatible contiguous rows */
#define LOWER_BATCH(c, lc, ...) do { \
  static const int _lb_rows[] = { __VA_ARGS__ }; \
  lower_run_batch((c), (lc), _lb_rows, (int)(sizeof _lb_rows / sizeof _lb_rows[0])); \
} while (0)
int lower_row_once(Compiler *c, int row);   /* a row on a context of its own, for a pass the fixpoint repeats */
int lower_row_visit_at(Compiler *c, int row, int id);    /* a row's visit at one node a later pass rewrote */
int an_forwardable_delegator_kind(const char *nm, int *plural, int *single);
const char *nt_sym_proc_name(const NodeTable *nt, int id);
int desugar_sym_proc_block_at(Compiler *c, LowerCtx *lc, int id);
int desugar_sym_proc_block_left(Compiler *c, LowerCtx *lc, int id);
int desugar_fwd_super_to_rest_at(Compiler *c, LowerCtx *lc, int id);
int desugar_fwd_super_to_rest_left(Compiler *c, LowerCtx *lc, int id);
int desugar_forwardable_delegators_gate(Compiler *c, LowerCtx *lc);
int desugar_forwardable_delegators_at(Compiler *c, LowerCtx *lc, int id);
int desugar_forwardable_delegators_left(Compiler *c, LowerCtx *lc, int id);
int lower_span(Compiler *c, LowerCtx *lc, int owner, int body, const int *stmts, const int *scopes, int n);   /* the rows that ran, on spliced statements */
void lower_settle(Compiler *c, LowerCtx *lc);   /* the rows spans left to the program, once per step */

/* ---- the host (analyze_elab.c, #9898) ----
   A step that splices code into a body after the load stage began, or makes
   a block a class body (Class.new do..end), hands it to the host, which
   makes it what the program's own code is at that point:
   the static class_eval text in it is grafted (analyze_desugar.c's sce),
   and its statements are lowered by the rows that have run (lower_span), at
   host_end, once the step has spliced everything. What the text graft asks
   of the whole program is asked once per step. */
typedef struct HostStep {
  LowerCtx *lc;
  struct SceFacts *sce;    /* the graft's answers about the whole program, made at its first ask in the step */
  int *spans;              /* (owner, body, statement, its splice's first statement) of each statement the step spliced */
  int nspans, cspans;
  int now;                 /* the registration's walk reaches each splice next: it is lowered as it is made */
  struct CtMacroFacts *ct; /* the class-body macros' answers about the whole program, made at their first ask in the walk */
} HostStep;
void host_begin(HostStep *h, LowerCtx *lc);
int host_splice(Compiler *c, HostStep *h, int owner, int body, int at, int n, const char *locals, const char *gone);   /* the n statements at body[at], in a frame of locals but gone (NULL: not known): the count they become */
void host_end(Compiler *c, HostStep *h);
int ct_table_loop_form(Compiler *c, int st, int list, int j);   /* analyze_ct.c: a table loop that makes no class, statement j of `list`, run under the walk (#10791): the statement now first in its place, or -1 */
int ct_macro_form(Compiler *c, int call, int list, int j);   /* analyze_ct.c: class-body macro call `call`, statement j of `list`, run under the walk: the statement now first in its place, or -1 */
/* The call whose value statement st of a class body reads before it does anything else: what a local's, a constant's
   or an instance variable's write gives it, or the one argument (or splat) of a call on self; -1 for none. */
int ct_value_call(const NodeTable *nt, int st);
/* The walk marked a define_method of a computed name (define_method_name 1), maybe after ct_macro_form first asked
   whether the program has one. */
void ct_note_computed_definer(Compiler *c);
const char *handle_attr_decl(const NodeTable *nt, int call);   /* analyze_desugar.c: Thread or Fiber for a `Thread.attr_accessor :x` declaration, else NULL */
int sc_declaration(const char *nm);   /* analyze_desugar.c: a declaration a class body makes by a call (attr_*, define_method, alias_method, a visibility word, a mixin, a removal) */
int handle_attr_form(Compiler *c, int call, int list, int j, int now, int file);   /* analyze_desugar.c: `Thread.attr_accessor :x` reached by the walk (statement j of list, run there when now, in file): the reopening in its place (its first statement), -2 at the file's end, -1 none */
void ct_macro_facts_free(struct CtMacroFacts *f);
int ct_macro_made(const HostStep *h, const char *name);   /* analyze_ct.c: has a text the walk's macros spliced so far defined a method `name`? */
struct HostStep *elab_walk_host(Compiler *c);   /* analyze_elab.c: the host a walk-time form splices through, while the walk runs */
int mf_arm_base_len(const char *nm);   /* analyze_scope.c: the length of the name a conditional def's arm (`m#__condN`) stands for, -1 when nm is no arm */
int elab_fire_after(Compiler *c, int list, int j);   /* analyze_elab.c: the hook calls the versions statement j of `list` added, spliced after it (the number) */
void elab_tag_mixin_hook_frame(NodeTable *nt, int id, int frame);   /* analyze_elab.c: tag mixin, send and string-eval calls under id with their enclosing mixin hook frame */
void elab_tag_feature_parent(NodeTable *nt, int id, int parent);   /* analyze_elab.c: tag mixin and string-eval calls under id with their enclosing feature hook */
int elab_walk_replace(Compiler *c, int old, int with);   /* ...and node with, spliced in place of entered statement old, takes its point */
int elab_class_opening_body(Compiler *c, int cls, int i, int *header);   /* the i-th opening's statements of class cls the record holds (-1: none), -2 past the last; *header its header */
int lr_may_load(Compiler *c, int id, int stop, int cls, int depth);   /* may what runs of statement id (the header of class cls, or -1) before node `stop` in it load a file: 1, 0, or 2 where it comes to `stop` first */
int elab_stmt_list(Compiler *c, int node, int *frame);   /* the statement list statement node is an element of, *frame the class or module header around it (-1: main's); -1 for no statement */
int sce_walk_frame(Compiler *c, HostStep *h, int frame);
int sce_text_stmt_names(int s, void (*add)(void *ud, const char *name), void *ud);   /* the names a read statement's class_eval texts define */
void sce_text_names_drop(void);
int elab_text_names(const NodeTable *t, void (*add)(void *ud, const char *name), void *ud);
void sce_pending_clear(void);   /* the texts' defs the folds ahead of the walk read are the walk's now */
int enum_sites_after_graft(Compiler *c, HostStep *h, int body, int at, int n);   /* a grafted text's sites of a builtin's Ruby implementation take their copies */
void host_lower_now(Compiler *c, HostStep *h, int owner, int body, int at, int n, int scope);
void elab_rerecord_write(Compiler *c, int stmt);   /* a recorded statement a row made a global's write */
void elab_note_eval_ids(Compiler *c, NodeTable *text, int first);
int declare_class_eval_texts(Compiler *c, HostStep *h);   /* analyze_desugar.c: the defs of every class_eval text written in a class or module body, read for the folds ahead of the walk; the walk grafts the texts (sce_walk_frame) */
int sce_span(Compiler *c, HostStep *h, int owner, int body, int at, int n, const char *locals, const char *gone);   /* ... over spliced statements */
void sce_facts_free(struct SceFacts *f);
int sce_graft_text(Compiler *c, HostStep *h, int owner, const char *text, int site, LoadPoint at, int **out, int *n);   /* a macro's computed class_eval text, grafted, not placed */
int an_temp_node(NodeTable *nt, Scope *sc, const char *nm, int value);   /* analyze_desugar.c: a local temp's write of value, or (value < 0) its read */
int bo_shallow_copy(NodeTable *nt, int id);   /* analyze.c: a copy of a call's fields in a fresh node, for the parentheses that run it in the call's place */
const char *scg_getter_const(const char *name);   /* analyze_desugar_const.c: the constant a getter of desugar_self_const_get reads */
int bo_may_act(Compiler *c, int e);   /* Can evaluating e have an observable effect, including a constant read that may raise? */
int host_prewalk_shape(NodeTable *nt, const int *ids, int n);   /* a node of the span a pre-walk step reads, or -1 */
enum { HPS_WALK = 1, HPS_NO_ALIAS = 2 };
int host_prewalk_shape_at(NodeTable *nt, const int *ids, int n, int flags);
void lower_finish(Compiler *c, LowerCtx *lc);   /* frees; under the check, reports and exits */

/* the rows' functions, in the files that own the rewrites */
LowerFn desugar_nil_block_arg_at, desugar_nil_block_arg_left;               /* analyze_desugar.c */
LowerFn desugar_guarded_include_at, desugar_guarded_include_left;         /* analyze_desugar.c */
/* the def, class, module or file whose locals node id names, by the parent map par (analyze_desugar_sce.c) */
int dmu_local_frame(const NodeTable *nt, const int *par, int id);
/* does every read of constant name that finds one find the builtin's class, reopened or not (analyze_elab.c)? */
int elab_const_stays_builtin(Compiler *c, const char *name);
LowerFn desugar_undef_rescued_at, desugar_undef_rescued_left;           /* analyze_desugar_sce.c */
LowerFn desugar_const_local_mixin_at, desugar_const_local_mixin_left;     /* analyze_desugar_sce.c */
/* A def made for a builtin class's reopening named cn after the step ran (a
   conditional attr_*'s version, register_attr_versions): its instance
   variables read and write the builtin value's, as desugar_builtin_ivars
   rewrites the reopening's own defs. 1 when it rewrote any. */
int desugar_builtin_ivars_def(Compiler *c, const char *cn, int d);
LowerGate desugar_guarded_include_gate;
LowerGate desugar_undef_rescued_gate;
LowerGate desugar_thread_start_gate, desugar_marshal_restore_gate, desugar_socket_open_gate;   /* analyze.c */
LowerGate desugar_kernel_gem_gate, desugar_random_draws_gate, desugar_system_options_gate, desugar_io_popen_block_gate, desugar_backtrace_locations_gate;
LowerFn desugar_thread_start_at, desugar_thread_start_left;
LowerFn desugar_marshal_restore_at, desugar_marshal_restore_left;
LowerFn desugar_socket_open_at, desugar_socket_open_left;
LowerFn desugar_system_options_at, desugar_system_options_left;
LowerFn desugar_kernel_gem_at, desugar_kernel_gem_left;
LowerFn desugar_random_draws_at, desugar_random_draws_left;
LowerFn desugar_backtrace_locations_at, desugar_backtrace_locations_left;
LowerFn desugar_io_popen_block_at, desugar_io_popen_block_left;
LowerGate desugar_builtin_kwsplat_gate;
LowerGate desugar_const_set_write_gate, desugar_top_const_path_write_gate;
LowerFn desugar_body_send_decl_at, desugar_body_send_decl_left, desugar_def_send_decl_at, desugar_def_send_decl_left;              /* analyze_body_desugar.c */
LowerFn desugar_body_mixin_each_at, desugar_body_mixin_each_left;
LowerFn desugar_body_class_exec_args_at, desugar_body_class_exec_args_left;
LowerFn desugar_builtin_reopen_self_calls_at, desugar_builtin_ivars_at;      /* analyze_desugar.c */
LowerFn desugar_body_self_ivar_access_at, desugar_body_singleton_class_meta_at, desugar_body_inherited_alias_at, desugar_const_ivar_call_at;
int iua_prog_has_const_write(const NodeTable *nt, const char *cname);   /* analyze_desugar.c */
LowerFn desugar_const_set_write_at, desugar_const_set_write_left;            /* analyze.c */
LowerFn desugar_top_const_path_write_at, desugar_top_const_path_write_left;  /* analyze_desugar.c */
LowerFn desugar_const_picked_value_at, desugar_const_picked_value_left;   /* analyze_desugar.c */
LowerFn desugar_struct_subclass_new_write_at, desugar_struct_subclass_new_write_left;   /* analyze_body_desugar.c */
LowerFn refuse_superclass_exprs_at;
LowerFn desugar_sym_to_proc_call_at, desugar_sym_to_proc_lambda_at, desugar_builtin_kwsplat_at;   /* analyze.c */
LowerGate desugar_user_backtick_gate;
LowerFn desugar_user_backtick_at;                                            /* analyze.c */
LowerFn desugar_explicit_initialize_calls_at;                                /* analyze_body_desugar.c */
LowerFn desugar_body_local_scopes_at, desugar_define_method_captures_at;     /* analyze_desugar.c */
LowerFn desugar_builder_block_param_at, desugar_builder_block_param_left;   /* analyze_desugar.c */
LowerFn desugar_forwarding_to_rest_callee_at, desugar_recursive_param_defaults_at;
LowerFn desugar_stored_enum_each_at;                                         /* analyze_desugar.c */
int program_makes_method(const NodeTable *nt, int n0, const char *name);   /* analyze_desugar.c */
int own_enum_rewrite(NodeTable *nt, int id, const char *mname, int walked, int size);   /* recv.to_enum(:m) -> Enumerator.new; analyze_desugar.c */
int own_enum_block_exits(const NodeTable *nt, int id);   /* a return or a break under id; analyze_desugar.c */
LowerFn desugar_literal_undef_method_at, desugar_literal_undef_method_left;
/* May undef_method call st be answered by a method of the program's own, which the class-body macro's run and the load walk
   follow as a call? */
int undef_method_own(const NodeTable *nt, int st);
LowerFn desugar_alias_method_values_at, desugar_alias_method_values_left;
LowerFn desugar_class_body_values_at, desugar_class_body_values_left;
LowerFn desugar_singleton_class_define_method_at, desugar_singleton_class_define_method_left;
LowerFn desugar_define_method_proc_arg_at, desugar_define_method_proc_arg_eval_at, desugar_define_method_keywords_at;
LowerFn desugar_block_implicit_rest_at, desugar_block_implicit_rest_left;
LowerFn desugar_noarg_display_wrappers_at, desugar_noarg_display_wrappers_left;   /* analyze_body_desugar.c */
/* The `__noarg` sibling desugar_noarg_display_wrappers made for the display
   of method mi under name (to_s or inspect; mi's def, or the def an alias
   of that name runs, links it): class cls's version of it (a module's def:
   the copy cls has; *dc, when given, the class it belongs to), else the
   sibling's own scope; -1 for none (analyze_body_desugar.c) */
int noarg_display_wrapper(Compiler *c, int cls, int mi, const char *name, int *dc);
/* Link each def with parameters a singleton class holds (register_singleton_defs
   moved it there: `def o.m`, a `class << o` body) and no sibling of its own
   links to the `__noarg` sibling its name has in the class above (the
   parent's chain, once resolve_parents and the mixins made it): the desugar
   makes siblings in class and module bodies only, and the class's sibling
   calls the name on the object, which dispatches to the singleton's version
   with its defaults (analyze_body_desugar.c) */
void noarg_link_singleton_defs(Compiler *c);
LowerFn desugar_bind_attr_helpers_at, desugar_bind_attr_helpers_left;
LowerGate desugar_bind_attr_helpers_gate;
LowerFn desugar_bind_member_helpers_at, desugar_bind_member_helpers_left;
LowerFn desugar_self_superclass_at, desugar_self_superclass_left;
LowerFn desugar_enum_chain_shapes_at;                                        /* analyze.c */
LowerFn desugar_paren_block_arg_at, desugar_paren_block_arg_left;            /* analyze_body_desugar.c */
LowerFn desugar_seq_operand_at, desugar_seq_operand_left;
LowerFn desugar_paren_operands_at, desugar_paren_operands_left;
LowerFn desugar_own_methods_list_at, desugar_own_methods_list_left;
LowerGate desugar_own_methods_list_gate;
LowerFn desugar_send_class_makers_at, desugar_send_class_makers_left;
LowerFn desugar_class_value_record_builders_at, desugar_class_value_record_builders_left;
LowerGate desugar_class_value_record_builders_gate;
LowerFn desugar_rescue_block_bodies_at, desugar_rescue_block_bodies_left;
LowerFn mark_sym_proc_blocks_at;                                             /* analyze_desugar.c */
LowerFn desugar_errno_aliases_at, desugar_errno_aliases_left;
LowerFn desugar_paren_def_body_at, desugar_paren_def_body_left;
LowerFn desugar_define_method_zsuper_at, desugar_define_method_zsuper_left;
LowerFn mark_match_ranges_at, mark_range_locals_at;
LowerFn desugar_duplicate_underscore_params_at, desugar_duplicate_underscore_params_left;
LowerFn desugar_encoding_queries_at, desugar_encoding_queries_left;
LowerFn desugar_alias_method_string_names_at, desugar_alias_method_string_names_left;
LowerFn desugar_interp_undef_alias_names_at, desugar_interp_undef_alias_names_left;
LowerFn desugar_alias_method_self_at, desugar_alias_method_self_left;
LowerFn desugar_reassigned_block_params_at, desugar_reassigned_block_params_left;
LowerFn desugar_blk_param_writes_at, desugar_blk_param_writes_left;         /* analyze_desugar.c */
LowerFn desugar_rest_param_writes_at, desugar_rest_param_writes_left;
int yic_is_closure_call(const NodeTable *nt, int node);
int closure_supers(Compiler *c, int id, int in_closure, const char *bp);
int closure_is_method_body(const NodeTable *nt, int id);
LowerFn desugar_yield_in_closure_at, desugar_yield_in_closure_left;
LowerFn desugar_safe_nav_attr_write_at, desugar_safe_nav_attr_write_left;
LowerFn desugar_const_attr_op_assign_at, desugar_const_attr_op_assign_left;
LowerFn desugar_empty_hash_compare_by_identity_at, desugar_empty_hash_compare_by_identity_left;
LowerFn name_anon_block_kwrest_at, name_anon_block_kwrest_left;             /* analyze.c */
LowerFn desugar_rightward_pattern_at, desugar_rightward_pattern_left;       /* analyze_desugar.c */
LowerFn desugar_match_predicate_at, desugar_match_predicate_left;
LowerFn desugar_sort_by_with_index_at, desugar_sort_by_with_index_left;
int sbwi_waits(Compiler *c, int id, int n0);   /* analyze_desugar.c: a sort_by.each_with_index { } left for desugar_hash_iter_with_index */
LowerFn desugar_anon_block_param_at, desugar_anon_block_param_left;
LowerFn desugar_multi_value_jump_at, desugar_multi_value_jump_left;
int an_block_param_targets(NodeTable *nt, int pn, int mw);
LowerFn desugar_block_destructure_params_at, desugar_block_destructure_params_left;  /* analyze_pass.c */
LowerFn desugar_cmp_block_rest_at, desugar_cmp_block_rest_left;  /* analyze_pass.c */
LowerFn desugar_for_nonlocal_index_at, desugar_for_nonlocal_index_left;
LowerFn desugar_rescue_nonlocal_ref_at, desugar_rescue_nonlocal_ref_left;
LowerFn desugar_enum_for_with_args_at;                                       /* analyze.c */
LowerFn desugar_enumerator_produce_at, desugar_enumerator_produce_left;
LowerFn desugar_param_default_assigns_local_at;                              /* analyze_desugar.c */
int desugar_compose_method_operand(Compiler *c);
int desugar_mutator_receiver_value(Compiler *c);
int desugar_method_curry(Compiler *c);
int desugar_curry_arity_to_int(Compiler *c);
int desugar_int_enum_with_index(Compiler *c);
int desugar_hash_iter_with_index(Compiler *c);
int desugar_array_op_to_ary(Compiler *c);
int desugar_array_op_write_to_ary(Compiler *c);
int desugar_masgn_to_ary(Compiler *c);
void desugar_core_extend(Compiler *c);   /* analyze_core_extend.c */
int desugar_masgn_class_setters(Compiler *c);
/* Does multiple assignment (or nested target list) id destructure into a
   nested target list? */
int widen_shared_cmp_params(Compiler *c);
int widen_dig_walk_params(Compiler *c);
int widen_default_cmp_eq_params(Compiler *c);
int widen_pattern_eq_params(Compiler *c);
int widen_block_key_cmp_params(Compiler *c);
int desugar_reduce_proc_arg(Compiler *c);
int ie_call_unknown(Compiler *c, int n);
typedef struct { int *par, n; } LazyParents;   /* the parent of each node, while the table has n of them */
int lazy_block_arg_one(Compiler *c, int id, LazyParents *m);
int desugar_reduce_splat_args(Compiler *c);
int desugar_zip_splat_args(Compiler *c);
int desugar_zip_walk(Compiler *c);
int zip_splat_splits(Compiler *c, int id);   /* is call id a zip(*a) { } that pass is to tell apart by its count? */
int desugar_block_capture_wrap(Compiler *c);
int desugar_user_not_match(Compiler *c);
int desugar_user_match_operand(Compiler *c);
int desugar_exception_class_ctor(Compiler *c);
/* Is node id a super (bare or not) in a class method `exception` of an
   Exception class (not a module)? desugar_exception_super_new spells the
   ones that reach Exception.exception `self.new`. The class facts
   (an_cls_facts) and the early census (compute_instantiated), which run
   before it, count each as building its class. */
int exc_super_in_exception_cmethod(Compiler *c, int id);
int desugar_exception_super_new(Compiler *c);
int desugar_raise_own_exception(Compiler *c);
int desugar_concurrency_raise_class(Compiler *c);
/* Does `exception` at call id on class ci build as `new` does: a class of
   Exception, with neither a class method `exception` nor a `new` of its own? */
int exc_ctor_class(Compiler *c, int id, int ci);
/* Does the program def a method of attr family name nm (`def self.attr_accessor`, a module's
   `def attr_reader`), or make one by an alias or a define_method? A call of nm may reach it in place of Module's. */
int attr_name_defined(const NodeTable *nt, const char *nm);
/* Is class ci an exception class, a builtin one the program reopens or one below it: what `__exc_class(k)` answers? */
int class_builds_exception(Compiler *c, int ci);
/* Is call id the send of a boxed value's `to_proc` (sym_to_proc_poly_split) whose name is one of the Symbols the
   program spells, where it spells no name of a method that makes, takes away or mixes in methods, runs code given as
   text, loads a file or sends by name? No such method runs there then, whatever the send's other arguments are. */
int an_literal_symbol_send_plain(Compiler *c, int id);
/* The class self is at call id, in a class method or a class body; else -1 */
int exc_ctor_self_class(Compiler *c, int id);
int desugar_env_enum(Compiler *c);
int undo_env_enum(Compiler *c);   /* a call on ENV's snapshot back onto its variable, which widened after */
/* Scan ENV constant reads once: sets *has_lit if any literal ENV read exists,
   *has_val if any expression other than a direct ENV receiver can hold TY_ENV,
   and (when lit_calls != NULL) collects direct parent CallNodes of literal ENV
   reads (setting *lit_shared = 1 if any ENV read has multiple parents). */
void an_env_flow_info(Compiler *c, int n0, int *has_lit, int *has_val,
                      int *lit_shared, int **lit_calls, int *nlit_calls);
int desugar_open_range_walk(Compiler *c);
int desugar_obj_range_via_a(Compiler *c);
int mixin_def_module(Compiler *c, Scope *src);   /* the module whose own method a copy is */
int desugar_dir_surface(Compiler *c);
int kernel_open_as_file(Compiler *c, int id);
int desugar_open_block_ensure(Compiler *c);
int local_write_binds_value(NodeKind k);
int desugar_enumerable_chain(Compiler *c);
int desugar_kernel_fn_aliases(Compiler *c);
int desugar_enum_method_aliases(Compiler *c);
int desugar_called_visibility_block(Compiler *c);
int desugar_cond_visibility_attrs(Compiler *c);
int desugar_object_named_attrs(Compiler *c);
int desugar_reopened_visibility_words(Compiler *c);
/* Write each attr word of a class body that makes a name of h as its defs, `def e = @e`: 1 where one is written so */
int attr_cond_worded_defs(Compiler *c, int call, int **defs, int *nd);   /* the defs attr_* call `call` stands for, where a visibility word under a condition names one of them; 0 for none */
int attr_words_to_defs(Compiler *c, const ANameHash *h);
int dmu_class_path(const NodeTable *nt, const int *par, int k, char *buf, size_t cap);   /* class or module node k's full name */
/* Write the accessors h names of the members of record call rec as defs, `def a = <the member>` and `def a=(val)`, which a later
   def or visibility word of the program's has versions of: in its block where node at gives a constant the class (`S =
   Struct.new(:a)`), in the class's body where at is a class over it (`class S < Struct.new(:a)`). 1 if any was. */
int record_members_to_defs(Compiler *c, int at, int rec, const ANameHash *h);
int desugar_exc_text_readers(Compiler *c);
int desugar_local_class_eval_recv(Compiler *c);
int desugar_called_class_lambda(Compiler *c);
int desugar_basic_object_defs(Compiler *c);
int desugar_guarded_mixins(Compiler *c);
int desugar_sclass_plain_begin(Compiler *c);
int desugar_sclass_self_calls(Compiler *c);
int desugar_sclass_body_new(Compiler *c);
int desugar_feat_name_checks(Compiler *c);
int desugar_cond_include_aliases(Compiler *c);
int desugar_body_word_value(Compiler *c);
void desugar_singleton_method_copy(Compiler *c);
int desugar_attr_word_loops(Compiler *c);
int desugar_vis_word_args(Compiler *c);
int desugar_module_method_vis_words(Compiler *c);
int an_class_owns_send(Compiler *c, int id, int ci, const char *name);
int desugar_implicit_send(Compiler *c);
int desugar_send_block_top_def(Compiler *c);
int desugar_public_send_recv(Compiler *c);
int desugar_class_value_builtin_cmethod(Compiler *c);
int desugar_class_value_class_eval(Compiler *c);
void an_rewrite_array_subclass_new(Compiler *c, int id);
/* ...for a call a literal send (`Row.send(:new, *a)`) has just become: the splats of the calls it makes are spread by
   length too, as the pass over the written ones does at its end. */
void an_rewrite_sent_subclass_new(Compiler *c, int id);
/* `Module.nesting` at call id, once it stands in the tree: the classes and modules whose bodies hold it (analyze_body_desugar.c) */
void an_lower_module_nesting(Compiler *c, int id);
int type_block_rest_params(Compiler *c);
void check_block_rest_support(Compiler *c);
int block_rest_unbound_name(const char *nm);   /* a builtin walk whose emitter binds no `*rest` of its block; analyze_pass.c */
int desugar_dynamic_send(Compiler *c);
int desugar_send_block_slots(Compiler *c);
int desugar_kind_query_nonclass(Compiler *c);
int desugar_class_value_eval_blocks(Compiler *c);
/* Why expand_static_splat_args left a call whole (spl_typed_wait). */
enum { SPL_WAIT_BUILTIN = 1, SPL_WAIT_REST_OWNER, SPL_WAIT_KEYWORDS, SPL_WAIT_CONCRETE_BUILTIN };
int splat_name_aliased(const Compiler *c, const char *nm);
void expand_static_splat_args(Compiler *c, int from, int count);
int nt_recv_self_class(const NodeTable *nt, int r);
int od_top_const(NodeTable *nt, const char *name);
int an_spread_waiting_printf(Compiler *c, int rest);
/* May a call of nm on recv, a variable's or a call's value, be a builtin class's own class method: one the program reads as
   a value somewhere (a call's receiver is none) has it. `v` keeps those classes over the calls of one pass (n -1 at first) */
typedef struct { int n, slot[CORE_N]; } SplatClassVals;
int splat_may_be_class_method(Compiler *c, int recv, const char *nm, SplatClassVals *v);
int send_family_user_answers(Compiler *c, int id, int recv, const char *name);   /* may a method of the program's named name (send, __send__, public_send) answer call id on recv? */
int spl_part_empty_keywords(Compiler *c, int id);   /* a send's arm m(*a, **k) -> k.empty? ? m(*a) : m(*a, **k) */
int dsend_kwless_fallback(Compiler *c, int id);   /* an arm of a send's held kwless list (kwsplat_hold_kwless_list) */
void rest_param_copy_name(char *out, size_t cap, const char *rp);   /* the local the reads of an assigned *rest move to */
int fwd_fixed_call_arity(const NodeTable *nt, const char *name);   /* the one positional count every call of a `...` forwarder passes, -1 when they differ or pass a splat or keywords, -2 for no call */
int fwd_call_counts(const NodeTable *nt, const char *name, int kw_one, int *lo, int *hi);   /* the counts the calls of a `...` forwarder pass, *lo..*hi (*lo > *hi for none); with kw_one literal keywords are one Hash; 0 for a splat, a `...`, keywords without kw_one, or a `**` */
int desugar_dynamic_method(Compiler *c);
/* analyze_method_obj.c: `x.method(..)` on a boxed x split on the classes with a `method` of their own (sym NULL: a run-time name) */
/* `k.method(n)` on a value that may be a class with a `def self.method`: that class's call apart; 1 when split */
int bam_split_class_method(Compiler *c, int id, int recv, const char *sym, TyKind rt);
int bam_split_user_method(Compiler *c, int id, int recv, const char *sym, TyKind rt);
void bsu_tab_free(void);
int desugar_method_call_runtime_name(Compiler *c);
int desugar_send_splat_name(Compiler *c);
int desugar_later_undefs(Compiler *c, int cond);   /* analyze_desugar.c (cond: the bodies under a condition, else the others) */
int desugar_builtin_method_defined_conds(Compiler *c);
int desugar_hash_own_to_a_splat(Compiler *c);
int desugar_core_remove_method(Compiler *c);
int desugar_engine_branches(Compiler *c);
int desugar_const_later_alias(Compiler *c);
void analyze_cond_def_groups(Compiler *c);
int desugar_vis_section_words(Compiler *c);   /* send(:private) -> private, EV == 5 ? private : public -> the arm */
int desugar_vis_section_conds(Compiler *c);   /* private if c; def m -> v = 3 if c; def m; private :m if v == 3 */
int desugar_and_or_defs(Compiler *c);
int desugar_def_call_args(Compiler *c);
int desugar_root_instance_method(Compiler *c);
int desugar_mixin_stand_ins(Compiler *c);
int desugar_singleton_behinds(Compiler *c);
int desugar_singleton_param_guards(Compiler *c);
/* the hidden name of the mixin's method of a name, for one of n required parameters and a block or none */
#define MIXIN_BEHIND_FMT "__sg_behind%d%d_%s"
/* The hidden method that runs Enumerable's or Comparable's method of s's name (desugar_singleton_behinds), where s is
   an object's own method (`def o.first`) of a name its class has from the mixin alone; -1 for none */
int an_mixin_behind(Compiler *c, const Scope *s);
/* ...and the one on the object itself (`def o.__sg_behind = super`), which meets the version of the class's method in
   force when it runs; -1 for none, or where the class has no method of the program's of the name */
int an_own_behind(Compiler *c, const Scope *s);
int desugar_conditional_defs(Compiler *c);
int desugar_feature_hook_removes(Compiler *c);
int desugar_concat_builtin_version(Compiler *c);
int desugar_method_builtin_version(Compiler *c);
int desugar_method_override_super(Compiler *c);
int attr_as_def(NodeTable *nt, int call, const char *base, int writer);   /* `def x = @x` / `def x=(value) = (@x = value)` (analyze_desugar.c) */
/* A dispatcher def over arms `<sel> == <val>` calling `callee` with the
   def's parameters passed on, and an else arm (disp_def_build,
   analyze_desugar.c); for that arm `raise NoMethodError.new(msg, :name,
   [<args>], receiver: self)`, the args the def's ar parameters (with
   vcall, the NameError a variable-like call raises: disp_raise_no_method's
   vcall). An arm whose stmt is set (1 + a node) runs that statement in
   place of the call: a version entry's arm for an undef raises there */
typedef struct { const char *sel; int val; const char *callee; int hist, stmt;
                 int branch, test, call;   /* node ids filled by disp_def_build */
               } DispArm;
int disp_def_build(NodeTable *nt, int like, const char *name, int sg, int ar, int blk,
                   DispArm *arm, int narm, int els);
/* `if <arm[0].sel> == <arm[0].val> || ... then <then> end`, a statement
   ahead of a call kept as it is behind its versions' cells, its test alone,
   `if <pred> then <then> else <els> end`, `case when <when[0]> then
   <then[0]> ... else <els> end`, `self.instance_of?(K)` for class ci (the
   builtin's class test), and `(<st[0]>; ...; <expr>)` (analyze_desugar.c) */
int disp_cell_guard(NodeTable *nt, const DispArm *arm, int narm, int then);
int disp_cell_any(NodeTable *nt, const DispArm *arm, int narm);
int disp_choose(NodeTable *nt, int pred, int then, int els);
int disp_case(NodeTable *nt, const int *when, const int *then, int n, int els);
int disp_self_class_is(Compiler *c, int ci);
int disp_self_is_class(Compiler *c, int ci);
int disp_class_method_missing_call(Compiler *c, int ci, const char *name, int ar, int why);
void cplan_cside_mm_note(Compiler *c, int ci, const char *name);
int cplan_cside_mm_hook_ok(Compiler *c, int ci);
int disp_ahead(NodeTable *nt, const int *st, int n, int expr);
/* The operands of call id that run code held in locals in CRuby's order,
   their writes into *pre, malloc'd with room for one more (analyze.c): how
   many, -1 for a form not held. SD_HOLD_TAIL: the caller runs code of its
   own after the operands, so every read is held; SD_HOLD_LEAF_BLOCK: a
   `&` of a leaf stays on the call */
enum { SD_HOLD_TAIL = 1, SD_HOLD_LEAF_BLOCK = 2 };
int sd_hold_call_operands(Compiler *c, int id, int **pre, int flags);
int sd_hold_discarded_call(Compiler *c, int id, int **prep);
void sd_reset_keeping_arm(NodeTable *nt, int id, const char *kind, int keep_loc);
const int *call_keywords_to_hash(Compiler *c, int id, int *argc);
int sd_hold_call_all(Compiler *c, int id, int **pre);
/* ...where the writes run ahead of call id alone, not of other arms of its send */
int sd_hold_call_own(Compiler *c, int id, int **pre);
int sd_reject_excess_args(Compiler *c, int id, int max, const char *expected);
int disp_raise_nil_call(Compiler *c, const char *name, const int *args, int n);
/* The streaming helper (synth_enum_stream) of the Enumerable method that method s of an object's singleton class stands in
   front of, where the object's class has the name from Enumerable alone; -1 for none (analyze.c) */
int an_enum_stream_behind(Compiler *c, const Scope *s);
int enum_blockless_enumerates(const char *mn, int argc);   /* does the builtin mn answer an Enumerator for argc arguments and no block? */
int disp_raise_undefined_on(Compiler *c, int cls, const char *name, int recv, const int *args, int n);
int disp_raise_remove_absent(Compiler *c, int cls, int sg, const char *name, int interned);
int disp_raise_undef_absent(Compiler *c, int cls, int recv, const char *name);
int disp_raise_no_method(Compiler *c, const char *name, const char *msg, int ar, int vcall);
/* The raise of the NoMethodError a call of `name` with no argument meets on class cls's side sg that has no such
   method, its message as CRuby's (call_plan.c) */
int cplan_no_method_raise(Compiler *c, int cls, int sg, const char *name);
int disp_raise_no_method_self(Compiler *c, const char *name, const char *head, int inst, int ar, int vcall);
int disp_raise_no_method_self_args(Compiler *c, const char *name, const char *head, int inst, int args, int ar, int vcall);
int disp_raise_no_method_recv_desc(Compiler *c, const char *name, const char *head, int ar, int vcall);
int disp_raise_no_conversion(Compiler *c, int cls, const NtConversion *cv);
int disp_rescue_no_method(Compiler *c, int body, int answer);
int disp_forward_call(NodeTable *nt, const char *callee, int ar, int blk);
int disp_self_call(NodeTable *nt, const char *callee, int ar, int blk);
int disp_string_reader_def(NodeTable *nt, int like, const char *name, int arity, int *call);
/* The parameters of builtin owner's instance method `name` as CRuby lists them (builtin_method_plain_params): a
   ParametersNode, -1 for none, -2 where the facts do not spell them (analyze_desugar.c) */
int disp_builtin_params(NodeTable *nt, const char *owner, const char *name);
/* The body of the method behind a guard's copies of a send, __send__ or public_send, whose parameters are the send's
   (disp_builtin_params): a first argument that names one of the three re-sends the others by it, as CRuby's send
   does, through whichever method of that name the receiver has; any other runs sup, the super into the run-time-name
   send, which lists none of the three (dsend_candidates) (analyze_desugar.c) */
int disp_send_behind_body(NodeTable *nt, int sup);
int disp_when_fixed_arity(Compiler *c, int call, int arity, int builtin_keywords);
int disp_kernel_copy_hook(Compiler *c, const char *name, int ar, int copy);
int disp_raise_arity(Compiler *c, int given, int arity);
int disp_raise_arity_text(Compiler *c, int given, const char *count);
int an_builtin_keyword_hash(NodeTable *nt, const char *name, int hash);
const char *an_builtin_one_keyword(const char *name, const char **default_kind);
int disp_cell_test(NodeTable *nt, const char *sel, int val, int then, int els);
int disp_cell_and(NodeTable *nt, int pred, const char *sel, int val);
int disp_is_nil(NodeTable *nt, int operand);
int disp_raise_no_method_self(Compiler *c, const char *name, const char *head, int inst, int ar, int vcall);
int disp_super_call(NodeTable *nt, int ar, int blk);
/* Why a call runs method_missing, the reason BasicObject#method_missing tells its error by (sp_exc_mm_why,
   lib/sp_exc_ctx.h): a call that found no method, a variable-like call's (NameError), a super's. The faces' raise
   kinds are the same (call_plan.c, ver_face_raise) */
enum { MM_WHY_NONE, MM_WHY_VCALL, MM_WHY_SUPER };
/* `method_missing(:name, <the forward's arguments>, &blk)`, marked with why (desugar_method_missing_why) */
int disp_method_missing_call(NodeTable *nt, const char *name, int ar, int blk, int why);
/* BasicObject#method_missing's fallback raise for a version entry of method_missing (VK_BASIC_MM):
   reads the entry's __cond0.. or *__condr, **__condk parameters and __mm_why, and raises CRuby's
   NoMethodError / NameError / ArgumentError. */
int disp_basic_mm_raise(Compiler *c, int cls, int sg, int ar);
/* Can a call be split to method_missing scope mi: 0 when a super of its
   reaches BasicObject#method_missing as written (the NoMethodError naming
   the call, which a spliced super does not raise) or anything but another
   method_missing that can; 2 when it, or one its supers reach, raises that
   error itself (desugar_method_missing_super's mm_super_raise, or one that
   pass will rewrite so); 1 else. The one answer to "may a call reach this
   hook" for the split and the call plan's arms alike (analyze_desugar.c) */
int mm_chain(Compiler *c, int mi);
/* Is the method_missing def `own` (a scope) of class cls a statement the load
   makes for sure, at a point of its own, where an instance of cls may already
   exist (elab_class_live_at: a reopening, not the body that makes the class),
   past where a bare call named `name` whose self may be an instance of cls
   may first run (elab_call_window), as a reopening below the first call is?
   A bare call's receiver of cls meets no method_missing there: the call's own
   NameError names that class. 0 where the record cannot say (a method body's
   def, one under a condition), where a call keeps reaching the hook. The one
   answer for the split and the call plan's arms alike (analyze_desugar.c) */
int mm_made_after_a_call(Compiler *c, const char *name, int own, int cls);
int desugar_dynamic_respond_to(Compiler *c);
int desugar_toplevel_instance_exec(Compiler *c);
int desugar_ostruct_member_shadow(Compiler *c);
int desugar_ostruct_boxed_writer(Compiler *c);
int desugar_ostruct_walk(Compiler *c);
int desugar_ie_stored_block_self_recv(Compiler *c);   /* instance method: instance_exec(&<stored>) -> self.instance_exec */
int desugar_binding_lvget(Compiler *c);
int desugar_set_subclass_compat(Compiler *c, HostStep *h);
int desugar_mixin_args_split(Compiler *c);
int desugar_mixin_ternary_arg(Compiler *c);
int anon_super_class(Compiler *c, int k);   /* k, or a class above it, has an anonymous superclass */
int desugar_toplevel_cond_include(Compiler *c);
int desugar_toplevel_cond_extend(Compiler *c);
int desugar_kernel_name_ahead(Compiler *c);
int desugar_kernel_kwsplat(Compiler *c);
int desugar_kernel_mixins(Compiler *c);
int desugar_object_hook_builtins(Compiler *c);
int desugar_kernel_body_frames(Compiler *c);
int class_body_begins(Compiler *c, int on);
int desugar_object_kernel_def_supers(Compiler *c);
int desugar_cond_mixin_chain(Compiler *c);
int desugar_mixin_above(Compiler *c);
int desugar_mixin_brought_order(Compiler *c);
int desugar_set_subclass_compat(Compiler *c, HostStep *h);
int desugar_binding_eval_backref(Compiler *c);
int note_lazy_indexed_chains(Compiler *c);   /* a held Lazy with an indexed stage: a second compile */
int desugar_lazy_values(Compiler *c);
int desugar_step_kwargs(Compiler *c);
int mark_step_values_use(Compiler *c);
int an_step_answers_aseq(Compiler *c, int id);
int desugar_arith_seq_step(Compiler *c);
int desugar_nil_count_arg(Compiler *c);
int desugar_defined_method_call(Compiler *c);
int desugar_defined_sends(Compiler *c);
int desugar_respond_to_flag(Compiler *c);
int desugar_respond_to_missing(Compiler *c);
int desugar_respond_to_probe(Compiler *c);
int desugar_call_op_write(Compiler *c, int settled);
int desugar_program_name_op_write(Compiler *c);
/* Make the node a rewrite puts in call id's place, top, the arm of a send by a run-time name that id is: the send finds
   its arms by dyn_name, and one without it has no arm of the name (a NoMethodError, or an arm made again each round). */
void dyn_arm_carry(NodeTable *nt, int id, int top);
int desugar_gets_sets_lastline(Compiler *c);
int desugar_lastline_frame_local(Compiler *c);
int desugar_argv_global(Compiler *c);
void desugar_readonly_gvar_write(Compiler *c);
void desugar_sclass_body_ivars(Compiler *c);
int desugar_match_nil_to_s(Compiler *c);
int desugar_match_last_line(Compiler *c);
int desugar_print_last_line(Compiler *c);
int desugar_enum_no_each_call(Compiler *c);
int an_range_size_args(NodeTable *nt, int recv);
/* Has call id, one of Integer() and its kin, no block, or only the method's own `&b`, which it does not call? */
int conv_block_unused(Compiler *c, int id);
int desugar_conv_keywords(Compiler *c);
int desugar_reopened_op_write(Compiler *c);
int desugar_array_empty_brackets(Compiler *c);
int desugar_const_op_write_value(Compiler *c);
int desugar_rescue_eqq(Compiler *c);
int desugar_array_at(Compiler *c);
void desugar_data_positional_new_at(Compiler *c, const int *ids, int n, int sent);
int builtin_name_under_scope(Compiler *c, const char *nm);
void desugar_data_positional_new_at(Compiler *c, const int *ids, int n, int sent);
int desugar_define_method_block_given(Compiler *c);
int desugar_held_const_get(Compiler *c);
int desugar_unused_block_arg(Compiler *c);
int desugar_class_value_unused_block(Compiler *c);
int desugar_unpack_block(Compiler *c);
int desugar_interp_reopened_to_s(Compiler *c);
int desugar_interp_elided_to_s(Compiler *c);
int desugar_array_first_last(Compiler *c);
int desugar_enum_iter_splat_args(Compiler *c);
int desugar_index_value_block_pass(Compiler *c);
int desugar_display_port(Compiler *c);
int desugar_value_form_drop_block(Compiler *c);
int desugar_iter_splat_args(Compiler *c);
int desugar_class_value_iters(Compiler *c);
int desugar_missing_splat_args(Compiler *c);
int reduce_left_operator(Compiler *c, int id);
/* Does a class of the program define method_missing, for its instances or for itself? */
int iter_program_missing(Compiler *c);
int desugar_builtin_iter_block_shapes(Compiler *c);
/* m of a block written out for `&:m`, or NULL */
const char *sym_proc_block_name(const NodeTable *nt, int blk);
int desugar_enum_pair_lone_param(Compiler *c);
int prune_unnamed_methods(Compiler *c);   /* blank the methods nothing names and reading tells nothing (#11708) */
/* The names the program may call a method by, into *named (the caller
   frees it); 0 when a name made at run time or a listing may call any. */
int program_called_names(Compiler *c, ANameHash *named);
/* Does the program never name def d (named: program_called_names's)? */
int def_never_named(Compiler *c, const ANameHash *named, int d);
/* The nodes that may make a method's name at run time, or -1 (program_name_makers) */
int program_name_makers(Compiler *c, int **out);
/* The nodes that name nm as program_called_names counts (the caller
   frees *out); their number. */
int name_mention_nodes(Compiler *c, const char *nm, int **out);
int pum_name_is_callback(const char *nm);   /* a name builtin code may call unspelled */
int lr_name_makes_code(const char *name);   /* a builtin name that hands back code to run later (analyze_elab.c) */
int pum_name_is_implicit_callback(const char *nm);   /* the names builtin code calls back unspelled, builtin method names left out */
/* The fixpoint's rounds infer the methods a run may reach alone (analyze.c; SPINEL_REACH_SKIP=0 infers them all) */
int an_reach_skip_on(void);
int an_reach_live_update(Compiler *c, int ask);
int an_reach_woken(void);
void an_reach_park(Compiler *c);
void an_reach_settle(Compiler *c);
int sym_block_override_counts(Compiler *c, int id, int *lo, int *hi);
void an_reach_wake(Compiler *c, int d);
void an_reach_called(Compiler *c, const char *name);
void an_reach_wake_called(Compiler *c);
int sym_block_open(Compiler *c, int id);
int sym_block_arms(Compiler *c, int id, const char *name, int by, int lo, int hi);
int desugar_open_sym_block(Compiler *c);
int sym_block_values(Compiler *c, int id);
void enum_hop_yield_view(Compiler *c, int id, int hop);
int enum_hop_view_undo(Compiler *c, int id, int hop);   /* the block back as it was before the shaping, once the hop is unwrapped */
int sym_proc_poly_pair_view(Compiler *c, int id);
int desugar_to_h_block(Compiler *c);
int to_h_block_walked(const NodeTable *nt, int id);
int desugar_hash_brackets_value(Compiler *c);
int desugar_ffi_library_functions(Compiler *c);
int desugar_native_func_defs(Compiler *c);
int comp_ffi_library_module(const NodeTable *nt, const char *mn);
/* a literal attach_function of the scalar vocabulary, called through the
   pointer the attach resolves (#11362): its name, C symbol (NULL: the
   name), parameter Array node and return spec */
int ffi_attach_direct(const NodeTable *nt, int call, const char **fname, const char **csym, int *arr,
                      const char **ret);
int ffi_attach_direct_stmt(const NodeTable *nt, int body, int call);
int rewrite_ffi_dynamic_calls(Compiler *c);
int desugar_builtin_reopen_const_reads(Compiler *c);
int desugar_builtin_inherited_const_paths(Compiler *c);
int desugar_builtin_qualified_const_reads(Compiler *c);
int desugar_builtin_reopen_self_calls(Compiler *c);
int note_root_names_both(Compiler *c);
int desugar_builtin_reopen_methods(Compiler *c);
void mark_written_proc_calls(Compiler *c);
int desugar_object_method_builtin_overrides(Compiler *c);
int desugar_body_ivars(Compiler *c);
void body_ivars_restore(NodeTable *nt, int node);
int desugar_const_ivar_access(Compiler *c);
int desugar_class_eval_ivars(Compiler *c);
int node_in_rebound_block(Compiler *c, int node);
int cev_body_has_own_ivar(Compiler *c, int body);
int desugar_builtin_ivars(Compiler *c);
int desugar_builtin_ivars_subclasses(Compiler *c);
int desugar_struct_member_ivars(Compiler *c);    /* S = Struct.new(:x) { def m = @x } -> instance_variable_get(:@x) */
int desugar_send_aliases(Compiler *c);
int desugar_comparable_eql_aliases(Compiler *c);
int desugar_object_method_aliases(Compiler *c);
int desugar_computed_record_const(Compiler *c);
int desugar_sclass_cond_builtin_aliases(Compiler *c);
int desugar_record_instance_aliases(Compiler *c);
int desugar_record_class_aliases(Compiler *c);
int desugar_ext_forwarders(Compiler *c);
const char *const *elab_prov_qualified_leaves(int *n);
void elab_prov_free_leaves(void);
int elab_prov_any(void);
int desugar_builtin_alias_calls(Compiler *c);
int desugar_core_initialize_calls(Compiler *c);
int desugar_random_number_calls(Compiler *c);
int desugar_rescued_module_function(Compiler *c);
int desugar_dead_load_error_rescue(Compiler *c);
int desugar_readers_over_inherited_defs(Compiler *c);
int desugar_const_vis_word_locals(Compiler *c);
int desugar_inline_struct_blocks(Compiler *c);
int desugar_record_to_h_super(Compiler *c);
int desugar_record_sent_initialize(Compiler *c);
int program_calls_initialize(const NodeTable *nt);
int desugar_class_new_blocks(Compiler *c, HostStep *h);
int desugar_class_new_self_super(Compiler *c);
int desugar_extend_enumerable(Compiler *c, HostStep *h);
int desugar_cls_side_helpers(Compiler *c);
int cls_value_block_waits(Compiler *c, int id);
int desugar_cls_value_blocks(Compiler *c);
int desugar_include_math_methods(Compiler *c, HostStep *h);
int desugar_delegate_class_superclass(Compiler *c, HostStep *h);   /* class X < DelegateClass(C) -> a Delegator subclass of C's delegating methods ahead of it */
#define SUPERCLASS_CALL_WHAT "a call other than Struct.new, Data.define, a Struct subclass's new or a blockless Class.new(Constant)"
void refuse_superclass_expr(Compiler *c, int id, const char *what);   /* analyze_body_desugar.c */
int lexical_prefixes(const NodeTable *nt, const int *par, int at, char out[][256], int *encl, int cap);
int def_qualified(const NodeTable *nt, const int *par, int id, char *q, size_t cap);
int desugar_superclass_maker(Compiler *c, HostStep *h);   /* analyze_supermaker.c: class X < M.make(C) -> the class make builds, ahead of X */
int desugar_unused_literal_blocks(Compiler *c);   /* analyze_unused_block.c: xs.take(2) { } -> xs.take(2), where no method the call reaches runs a block */
int unused_block_name(const char *nm);   /* ...and is nm such a name on every receiver, for an arm of a run-time name's send? */
void superclass_maker_check(Compiler *c, int id);   /* ...and, as the walk enters such a class, whether the call reaches that def there */
/* An included / extended / prepended hook body spliced at its mixin
   (elab_fire_after, at the walk's mixin event): what the cloned body is
   rewritten with: the hook's parameter, the mixin's argument naming the
   module, the module's class id and load point (for singleton-method lookup
   and rooted paths when mod_rooted is set), and a node naming the including
   class that a read of the parameter becomes a copy of (-1: SelfNode). */
typedef struct {
  const char *param;
  int mod, mod_cls, mod_rooted, cls_node;
  LoadPoint p;
} InclSubst;
void incl_subst(Compiler *c, NodeTable *nt, int node, const InclSubst *is, int self_mod);
int incl_self_ivar_call(const NodeTable *nt, int node);   /* `instance_variable_get(:@x)`, `_set` or `_defined?` on self, the name a literal: its accessor kind + 1 */
int incl_const_path_ok(const char *name);   /* is name a valid Ruby constant path for incl_const_path_node? */
int incl_const_path_node(NodeTable *nt, int like, const char *name);   /* `::A::B` for the Ruby path name, a new node like `like`; -1 for no path */
const char *incl_self_ivar_call_name(const NodeTable *nt, int node);   /* ...and the ivar it names */
void incl_self_ivar_calls(Compiler *c, NodeTable *nt, int node, const InclSubst *is);   /* each such call of a hook's body, where self is the module: the module's accessor's */
void incl_emit_stmt(const NodeTable *nt, int s, int **out, int *no, int *cap, char **frame);
void incl_detach_shell(NodeTable *nt, int node, const int *out, int no);   /* an unwrapped container lets its statements go */
int incl_hook_acts_on_param(const NodeTable *nt, int node, const char *param);
int incl_hook_called(const NodeTable *nt, int body, const char *param, int acts_known);
int desugar_struct_block_anonymous(Compiler *c);
int desugar_eval_method_block(Compiler *c);
int desugar_singleton_body_self(Compiler *c);
int desugar_visibility_names(Compiler *c);
int desugar_range_reverse_each(Compiler *c);
int desugar_kernel_yield_override(Compiler *c);
int desugar_self_const_get(Compiler *c);
int desugar_value_path_write(Compiler *c);   /* analyze_desugar_const.c: m::X = v, m a value */
int desugar_holder_block_self_const(Compiler *c);
int an_kernel_fn_own_call(Compiler *c, int id, const char *name);   /* analyze.c: is call id of Kernel function name its own, whatever the program defines */
int desugar_dynamic_const_get(Compiler *c);
TyKind return_node_type(Compiler *c, int id);
const Scope *sg_override_parent(Compiler *c, const Scope *sc);
TyKind sg_object_default_ret(Compiler *c, const Scope *sc);
int infer_return_types(Compiler *c);
int backprop_hash_return_types(Compiler *c);
int backprop_call_target(Compiler *c, int call_id);
/* the classes whose ivar a value reads (ivar_src_slots, analyze_pass.c), or
   reads or stores as a write's value (ivar_value_slots): cls[0..n), in
   `one` for a single class, else malloc'd (ivar_slots_free) */
typedef struct { int *cls, n, one; } IvarSlots;
int ivar_src_slots(Compiler *c, int v, const char **ivn, IvarSlots *sl);
int ivar_value_slots(Compiler *c, int v, const char **ivn, IvarSlots *sl);
int ivar_given_values(Compiler *c, int cls, const char *ivn, int (*each)(Compiler *, int, void *), void *ud);
void ivar_slots_free(IvarSlots *sl);
/* the ivars a zero-argument getter's tail and every `return` hand back
   (`@x`, `@x ||= v`, `@x = v`), their count; 0 when an exit is anything
   else (analyze_pass.c) */
int getter_exit_ivars(Compiler *c, int mi, const char **names, int max);
void cr_collect_calls(Compiler *c, const NodeTable *nt, int id, char ***out, int *n, int *cap, int instance_self);
/* Drop the hook op name -> entry scopes lists cr_collect_calls's
   cr_mark_hook_entries memoizes: valid for one compute_reachable call, so it
   runs before and after each. */
void cr_hook_memo_reset(void);
void cr_collect_program_end(Compiler *c, char ***out, int *n, int *cap);   /* the printer of an uncaught exception */
int cr_ty_builtin_value(Compiler *c, TyKind t);
void compute_reachable(Compiler *c, int typed);
/* What the calls of builtins bind to is kept between these (cr_implied): one reachability pass */
void cr_implied_begin(void);
void cr_implied_end(void);
void refuse_native_singleton_reopen(Compiler *c, Scope *s);
void compute_instantiated(Compiler *c, int early);
void mark_classes_never_made(Compiler *c);
void aname_add(ANameSet *s, const char *nm);
void a_collect_alias_used(Compiler *c, int id, ANameSet *out, int depth);   /* names a closure reads through a lazy chain local */
/* (ANameHash and anh_*: compiler.h / analyze.h) */
/* Names with a number each (a node, a class, a write), added in any order
   and sorted by name once (ani_sort); the entries of one name then follow
   each other, in the order they were added. A scan of every entry for the
   ones of a name, once per ask, was N^2 for N asks (ani_first finds the
   first by bisection). Names are borrowed; zero-initialize to start. */
typedef struct { const char *name; int v, ord; } ANameInt;
typedef struct { ANameInt *e; int n, cap; } ANameIndex;
void ani_add(ANameIndex *x, const char *name, int v);
void ani_sort(ANameIndex *x);
int ani_first(const ANameIndex *x, const char *name);   /* the first entry of name, x->n for none */
void ani_free(ANameIndex *x);
/* The lookups of the record's class questions (analyze_elab.c), held by the
   pass that asks them, each built on the first question that needs it:
   hdr, the class headers by the Ruby path each spells (a class number each,
   -1 for a header whose class is not registered), and hdr_unknown, set when
   a qualified header's class is not registered yet, which makes every
   answer unknown; byname and byleaf, the classes by Ruby name and by the
   last segment of it, in class order. The header names are the index's own
   copies; the class names are the classes'. */
struct ElabNames { ANameIndex hdr; int hdr_unknown, hdr_built; ANameIndex byname, byleaf; int cls_built; };
void cr_class_only_names(Compiler *c, ANameHash *out);   /* the names only plain classes' methods hold */
/* The block-passing call sites, and the supers, of the node table, indexed
   for yield_value_type and its kin (yvt_build, analyze_util.c): built once
   per node table and held by the Compiler (Compiler.yvt), freed with it
   (yvt_free). nt and ntc are the table and the node count it was built from. */
struct YvtIndex {
  const NodeTable *nt;
  int ntc, n, sup_n;
  int *ids, *sup_ids;
  /* the sup_ids entries by the method each may run, in order (yvt_sup_index): the chain of scope t from
     sup_head[t] along sup_next, sup_at the entry */
  int *sup_head, *sup_tail, *sup_at, *sup_next, sup_nl, sup_nsc;
  unsigned char *sup_depth;   /* the least depth each was filed at */
  unsigned sup_memo_gen;      /* Compiler.ver_memo_gen as filed */
  unsigned sup_stamp[COMP_LOOKUP_STAMP];
  /* per sup_ids entry: the key of the name its super asks for, 0 where a method of
     any name may be what it reaches (yield_value_type_via_super) */
  unsigned *sup_key;
  /* the entries by call name, each chain ascending (nm_head by name hash
     into nb buckets, nm_next along the chain), and the ones any method may
     be reached by (always) */
  int *nm_head, *nm_next, *always;
  int nb, always_n;
  /* the alias-named entries by the names their alias may stand for: name t's
     are tg_ii[tg_off[t] .. tg_off[t + 1]), ascending (yvt_tg_build); the
     names are copies of their own (tg_owned) */
  ANameHash tg_names;
  int *tg_off, *tg_ii, tg_nn;
  char **tg_owned;
  int tg_nowned, tg_ocap;
  unsigned char *alias_name;   /* per ids entry: its name is an alias somewhere */
  unsigned char *fwd;          /* per ids entry: yvt_call_forwards_block */
};
typedef struct YvtIndex YvtIndex;
/* The scopes of a name, ascending: the first, and the next after s (-1 at
   the end); from a table while the scope index is frozen, else a scan
   (analyze.c). A pass walking every scope for a name's methods per call
   asks these instead. */
int an_scopes_named_first(Compiler *c, const char *nm);
int an_scopes_named_next(Compiler *c, const char *nm, int s);
/* the `return` nodes of def `def` into *out, which the caller frees: how many, or -1 when the body is too deep to walk */
int def_returns(const NodeTable *nt, int def, int **out);
int an_scopes_named_top_def(Compiler *c, const char *nm);
void a_collect_used(Compiler *c, int id, ANameSet *out);
const char *a_type_proc_block_param(Compiler *c, int create, int pn);  /* analyze.c */
int a_block_is_lifted(Compiler *c, int id);
/* 1 if scope `si` creates a proc whose `return` leaves it (codegen.c): the method needs a proc-return frame. */
int scope_creates_returning_proc(Compiler *c, int si);
int a_proc_create_or_lifted(Compiler *c, int id);
int an_mark_kept_blocks(Compiler *c);
void mark_proc_captures(Compiler *c);
void mark_ie_subtree(Compiler *c, int node, int cls);
void build_ie_map(Compiler *c);
void analyze_sce_caches_free(Compiler *c);
void analyze_ie_caches_free(Compiler *c);
int ie_block_body(Compiler *c, int blk);
/* The block an instance_eval / instance_exec call on a receiver other than
   self runs: its literal block, the block of a proc literal handed with `&`,
   or that of the proc literal that is the one write of a local handed with
   `&`; -1 for another call or block. */
int ie_own_recv_block(Compiler *c, int call);
/* The rebound marks, by node (c->ie_map.rb, cap entries), short of a def,
   class or module: IE_RB_ROOT on each ie_own_recv_block, IE_RB_OWN on its
   nodes, and IE_RB_IN on the nodes whose self is another object than their
   scope's: OWN ones, and the blocks build_ie_map resolves to a call that
   hands them to another receiver, a forwarding method's (`def build(&b) =
   @root.instance_eval(&b)`) too, IE_RB_FWD on each such literal block. Read afresh by each build_ie_map, the
   structure's also when the tree grew; c->ie_map.rb_ver moves with them. */
const unsigned char *ie_rebound_marks(Compiler *c);
int ie_rebound_node(Compiler *c, int node);
int ie_class_of(Compiler *c, int node);
int ie_own_class_of(Compiler *c, int node);
/* For a block body run by instance_eval/instance_exec on a Module or Class
   (direct or via &block forwarding): static class id (>= 0), -1 for dynamic
   TY_CLASS, or -2 when not a Class/Module instance_eval block. */
int ie_class_eval_target(Compiler *c, int body);
enum { IE_RSELF_BOXED = 1, IE_RSELF_INHERITED };
/* Is the node in an instance_eval/exec block whose receiver this round has not typed yet? */
int ie_pending_node(Compiler *c, int node);
int blkp_binds_param(Compiler *c, int create, const char *name);
int qc_read_chain(const NodeTable *nt, int node, char (*chain)[QC_SEGW], int *abs_anchor);
void qualify_colliding_reads(Compiler *c);
int qualify_reads_pending(void);
void scope_read_keys_from(Compiler *c);
void topup_forwarding_arity(Compiler *c);
void expand_struct_forwarding_super(Compiler *c);
void refuse_super_init_value(Compiler *c);
void mark_captured_init_values(Compiler *c);
void refuse_initialize_call_value(Compiler *c);
void refuse_load_path_alias(Compiler *c);
void mark_overtaken_class_vars(Compiler *c);
void refine_literal_target_raises(Compiler *c);
int exc_raise_node(NodeTable *nt, int rc, const char *cls, const char *msg, const char *name,
                   long long line, long long file);   /* node rc becomes `raise cls, msg` */
void refuse_cond_core_mixins(Compiler *c);   /* analyze_desugar.c: a builtin module's include or extend under a run-time condition */
void refuse_conv_hook_at(Compiler *c, int site, int val, const char *hook);   /* analyze_desugar.c: one site of it */
void refuse_conv_hook_sites(Compiler *c);   /* analyze_desugar.c: an implicit conversion a reopening's hook would not answer */
void refuse_reopened_to_s_writers(Compiler *c);   /* analyze_desugar.c: a puts, print or join argument a reopened builtin to_s would not convert */
void refuse_regexp_prepend_overrides(Compiler *c);   /* analyze_desugar.c: a prepended inspect or === that p and case/when would pass over */
/* Defined in codegen.c; the analyzer uses it to specialize/type a
   `rescue <UserExc> => e` binding (#1415). */
int class_is_exc_subclass(Compiler *c, int ci);
const int *comp_exc_subclasses(Compiler *c, int *n);   /* call_plan.c */
/* the native-binding registries' growth and `;`-merge (analyze_scope.c),
   shared with a bundled extension's __cext_link (analyze_cext.c) */
void ffi_semi_append(char **slot, const char *add);
void *ffi_grow(void *p, int n, int *cap, int init, size_t sz);
int super_reaches_exc_text(Compiler *c, int id, int reopen);
int exc_message_super_to_s(Compiler *c, int id, int *out, int cap);
/* exc_um_only_acc and exc_gated_acc_fn are declared in builtin_names.h. */
int exc_own_acc(Compiler *c, const char *name);   /* call_plan.c */
int exc_um_reentered(int id);
int exc_um_state_reader(int id, const char *name);
int an_exc_um_reentry(int id);
/* Defined in codegen_fold.c; 1 if class `k` is `anc` or a descendant of it. */
int is_descendant(Compiler *c, int k, int anc);
/* nt_replace_child, for an expression that may stand anywhere: where it is a parameter's default, the scope's record of it
   (pdefault), which a call that leaves the parameter out evaluates, follows. */
void an_replace_child(Compiler *c, int parent, int old, int with);
void desugar_flip_flop(Compiler *c);
int class_includes_module(Compiler *c, int cid, int mod);
/* Defined in call_plan.c; distinct implementations of call `call`'s
   `name` across cid's subtree. */
int dispatch_impl_count(Compiler *c, int call, int cid, const char *name);
/* scope_proc_form_of is declared in compiler.h. */
/* Defined in codegen_fold.c; the parameter a keyword hash binds as one more
   positional argument after `pos_argc` others, or -1. */
int kwh_arg_param(Compiler *c, Scope *m, int pos_argc);

/* --ext-entry designations (see codegen_internal.h / ext-design.md) */
extern const char *g_ext_entries;
TyKind ext_param_scalar(const LocalVar *lv);   /* the number or bool a host's argument is held as, else TY_UNKNOWN */
void ext_entries_each(void (*f)(const char *cls, const char *meth, void *ud), void *ud);   /* each --ext-entry: Module, method */
extern const char *g_ext_classes;

/* the class every value of a boxed-value hash slot holds, or -1 (#4846) */
int hv_value_class(Compiler *c, int recv);
int nil_param_read(Compiler *c, int node);   /* analyze_pass.c: a read of an always-nil `= nil` parameter */
int comp_class_is_module(Compiler *c, const ClassInfo *ci);
int poly_ivar_set_class(Compiler *c, int k);
int is_builtin_reopen(const char *name);
char **dsend_candidates(Compiler *c, int *out_n);
int dsend_builtin_name(Compiler *c, const char *n);   /* a builtin answers the name, on some value or class value */
int dsend_env_mode(void);   /* SPINEL_DSEND at compile time: 1 table, 2 switch, 0 unset (analyze_util.c) */
int exc_builtin_reopen_initialize(Compiler *c, int id, const char *cn, int argc, const int *argv);   /* call_plan.c */

int infer_cext_builtin_constant(Compiler *c, int node);
/* What a `super` reaches, from the load record (analyze_elab.c): bits 1 << MX_*, *reach the program defs it reaches first
   (the caller frees it), *reader an attr reader, *opaque a version with no def to read. A module's def asks every position the
   module has; a class's, one chain, from after its own def (own 0) or from the class (own 1). */
enum { MX_NONE, MX_PROGRAM, MX_BUILTIN, MX_UNKNOWN };
int elab_module_super_owners(Compiler *c, int holder, const char *name, int **reach, int *nreach, int *reader, int *opaque);
int elab_class_super_owner(Compiler *c, int cls, int own, const char *name, int **reach, int *nreach, int *reader, int *opaque);
/* A `...` def's method scope takes its parameters after the forwarding lowering (analyze_scope.c) */
int def_takes_forwarding(const NodeTable *nt, int def);   /* analyze_util.c */
void scope_forwarding_params(Compiler *c);
extern const ANameHash *g_cr_typed, *g_cr_untyped;
extern int g_enum_late;
int promote_boxed_var_read(Compiler *c, int v);
int call_answer_may_be_nil(Compiler *c, int v);
void cr_literal_locals_build(Compiler *c);
void cr_literal_locals_drop(void);   /* none known, until the next build */
#ifndef SP_CODEGEN_TU
void infer_subtree(Compiler *c, int id);   /* analyze_infer.c */
#endif

/* Shared query helpers currently defined in codegen*.c */
int class_is_comparable(Compiler *c, int cid);
/* callee_has_kwarg, callee_declares_kwargs, and callee_param_is_declared_kwarg
   are declared in compiler.h; kwh_only_spreads and subtree_reads_local are in
   node_table.h. */
int gather_lead_placed(Compiler *c, Scope *m, const int *argv, int argc, int i);
int stmts_read_local_first(const NodeTable *nt, int stmts, const char *nm);
int scope_refuses_keywords(Compiler *c, const Scope *m);
const char *proc_param_name(Compiler *c, int create, int idx);
int proc_opt_count(Compiler *c, int create);
int proc_post_count(Compiler *c, int create);
int proc_has_rest(Compiler *c, int create);
const char *proc_rest_name(Compiler *c, int create);
/* shared by analyze_desugar.c and analyze_desugar_sce.c (a class body elaborated at compile time) */
int sce_program_owns_class_eval(const Compiler *c, const NodeTable *nt);
void bsc_mark_toplevel(NodeTable *nt, int n, char *top);
int fw_enclosing_prefix(const NodeTable *nt, const int *par, int par_n, int id, char *buf, size_t cap);
int fw_classify_exact_const(const NodeTable *nt, const int *par, int par_n, const char *cand, int depth);
void xc_push(int **arr, int *n, int v);
void sce_pending_add(int stmt, const char *name);
void sce_pending_vis_add(int stmt);
void sce_pending_const_add(int stmt, const char *name, int shadow);
void sce_text_names_clear(void);
void sce_text_names_note(const NodeTable *tmp, int stmt);
void sce_text_names_fail(int stmt);
int dmc_local_kind(NodeKind k);
int cb_program_defines(const NodeTable *nt, const char *nm, const char *cname);
extern int sce_names_only;
/* analyze_narrow_int.c */
void narrow_poly_int_locals(Compiler *c);
/* shared by analyze.c and analyze_capture.c (proc capture detection); the
   (key, scope) -> node list index is analyze.c's (mp_add) */
typedef struct MpEnt { const char *key; int sc; int *ids; int n, cap; struct MpEnt *next; } MpEnt;
typedef struct { MpEnt **tab; int nb; } MpIx;
int aname_has(ANameSet *s, const char *nm);
void a_mark_subtree(Compiler *c, int id, char *inproc);
int a_call_lifts_block(Compiler *c, int id);
int an_object_method_reached(Compiler *c, int id, const char *name);
/* A lifted closure needs the enclosing block for both operations. */
static inline int an_reads_implicit_block(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_YieldNode) return 1;
  if (k != NK_CallNode || !nt_name_is(nt, id, SYM_BLOCK_GIVEN_P)) return 0;
  int r = nt_ref(nt, id, "receiver");
  return r < 0 || nt_kind(nt, r) == NK_SelfNode;
}
int a_block_forwarded_to_proc(Compiler *c, int id);
int a_scope_returns_a_yield(Compiler *c, int mi);
void detect_bigint_loop_vars(Compiler *c);
void propagate_bigint_cascade(Compiler *c);
int cmp_int_asc(const void *a, const void *b);
int an_alias_first(Compiler *c, const char *nm);
int an_alias_cls(int e);
int an_alias_next(int e);
int an_alias_by_old_first(Compiler *c, const char *nm);
/* Does anything under node `id` read the local `nm` (a read or an
   op-write of it, or a bare `super`, which passes the parameters)? A
   nested def or class is another scope; a block is searched. */
int an_tree_reads_local(const NodeTable *nt, int id, const char *nm);
int an_call_target_any(Compiler *c, int u, int (*pred)(Compiler *, int));
void mp_add(MpIx *ix, const char *k, int sc, int id);
const int *mp_get(const MpIx *ix, const char *k, int sc, int *n);
void mp_free(MpIx *ix);
/* analyze_narrow.c */
int an_builtin_reopen_answers(Compiler *c, int id, const char *name, int recv, TyKind rt, int bonly);
void narrow_rescue_arm_reads(Compiler *c);
void narrow_isa_guards(Compiler *c);
void narrow_nil_guard_locals(Compiler *c);
void narrow_nil_guard_params(Compiler *c);
int narrow_nonblock_guards(Compiler *c);
/* shared by analyze.c and analyze_ie.c (the instance_eval self map) */
int ie_nonobj_node(Compiler *c, int node);
int ie_blk_only_evaled(Compiler *c, int n, const char *bp, int depth);
int ie_recv_mark(Compiler *c, int id, TyKind rt);
void proc_binding_selves(Compiler *c);
void mark_ie_rebindable_literals(Compiler *c);
/* After the rewrites that turn a call no method answers into `recv.method_missing(:m, ..., &blk)`, which run
   after mark_ie_rebindable_literals: the block literals such a call hands a method_missing that takes a block,
   which it may keep and another instance_exec run, are rebindable as one handed a method of the name's is */
void ie_rself_mark_mm_literals(Compiler *c);
/* Compact growable per-node bitset for single-pass transient marks (avoids
   allocating SpNode.i entries and bumping NodeTable.edits). */
typedef struct { uint64_t *w; int nwords; } SpBitset;
static inline int sp_bits_test(const SpBitset *b, int id) {
  if (id < 0) return 0;
  int wi = (int)((unsigned)id >> 6);
  return wi < b->nwords && ((b->w[wi] >> ((unsigned)id & 63u)) & 1ull) != 0;
}
static inline void sp_bits_set(SpBitset *b, int id) {
  if (id < 0) return;
  int wi = (int)((unsigned)id >> 6);
  if (wi >= b->nwords) {
    int nw = b->nwords ? b->nwords * 2 : 16;
    while (nw <= wi) nw *= 2;
    b->w = (uint64_t *)sp_xrealloc(b->w, sizeof(uint64_t) * (size_t)nw);
    memset(b->w + b->nwords, 0, sizeof(uint64_t) * (size_t)(nw - b->nwords));
    b->nwords = nw;
  }
  b->w[wi] |= 1ull << ((unsigned)id & 63u);
}
static inline void sp_bits_free(SpBitset *b) {
  free(b->w);
  b->w = NULL;
  b->nwords = 0;
}

extern int g_fixpoint_total_rounds;
int register_ie_block_ivars(Compiler *c);

/* Shared helpers between analyze_desugar.c and analyze_desugar_engine.c. */
typedef struct { int stmt; char *name; } ScePending;
extern ScePending *g_sce_pend;
extern int g_sce_npend;
extern int me_order_skipped;
int engine_const(const NodeTable *nt, int id, const char *name);
int engine_lexically_nested(NodeTable *nt, int id);
int engine_exclusive_arms(NodeTable *nt, int a, int b);
int engine_parent_is_object(NodeTable *nt, int path);
int mo_def_is_toplevel(NodeTable *nt, int def);
void pre_nt_record_dead_locals(NodeTable *nt, int cond_id, int dead_id);
int me_leaf_defined(const NodeTable *nt, const char *leaf);
int sce_pending_stmt_defines(const NodeTable *nt, int s, const char *m);
int me_stmt_defines(const NodeTable *nt, int s, const char *m);
int me_runs_after(Compiler *c, int a, int at, int *once);
int me_body_defines(Compiler *c, const char *leaf, const char *m, int skip, int at);
int me_body_defines_only_after(Compiler *c, const char *leaf, const char *m, int skip, int at);
int cev_literal(const NodeTable *nt, int r);

/* Per-Compiler caches owned by analyze.c (c->an_main); allocated lazily on
   first use and released by an_main_caches_free(c) from analyze_caches_free. */
typedef struct { const char *mn; unsigned hash; int single, at, row, v; } WrySlot;
typedef struct { int s, local; TyKind row; const char *nm; } WalkRowKept;
typedef struct { int *v, n, arms; } SoCalls;
typedef struct { int k; char *ivn; int v; } IaiMemoSlot;

typedef struct AnMainCaches {
  struct { const NodeTable *nt; int count; unsigned version; unsigned long edits; int check; } spawn_opts;
  struct { const NodeTable *nt; int count; unsigned version; ANameHash h; } made_spells;
  struct {
    const NodeTable *nt;
    unsigned ver;
    unsigned long edits;
    int count;
    uint32_t *gen;
    int cap;
    uint32_t cur;
    int any;
    int fallback;
  } cr_sup;
  struct { ANameHash h; const NodeTable *nt; int cnt; } enum_cls;
  struct {
    const NodeTable *nt;
    unsigned table_gen, sidx_gen, shape_gen;
    int nscopes, nclasses, total_aliases;
    ANameHash names;
  } demr_eun;
  struct {
    const NodeTable *nt;
    NtStamp stamp;
    int count;
    unsigned long edits;
    unsigned sidx_gen, scope_edit_gen;
    int nscopes;
    int *ids;
    int n, cap;
  } demr_cand;
  struct {
    int *of;
    int n_of;
    const NodeTable *nt;
    unsigned ver;
    unsigned long edits;
  } wry_of;
  struct {
    WrySlot *tab;
    int used, cap;
    const NodeTable *nt;
    unsigned ver;
    unsigned long edits, ty_edits;
    int count;
  } wry_memo;
  struct { int n, cap; WalkRowKept *v; } walk_row_kept;
  struct {
    const NodeTable *nt;
    NtStamp st;
    int count, nscopes;
    unsigned long edits;
    unsigned sc_edit, lgen;
    LocalVar **out;
    int n, cap;
  } oa_wloc;
  struct {
    const NodeTable *nt;
    NtStamp st;
    int count, cap;
    unsigned long edits;
    unsigned char *in_blk;
  } oa_ib;
  struct {
    ANameHash names;
    int *top, *seen;
    int ntop, cap, stamp_n;
    unsigned stamp_gen, stamp_edit;
  } top_def;
  struct {
    const NodeTable *nt;
    int count, nscopes;
    unsigned long edits;
    unsigned gen;
    ANameHash lit;
    int *sup_sc, nsup_sc, cap_sup_sc;
    unsigned char *memo;
    int cap;
    ANameHash names;
    SoCalls *calls;
    int ccalls;
  } so_idx;
  struct { signed char *risk; int n, count; } dyn_new_risk;
  struct { IaiMemoSlot *tab; int cap, used, ncls, nsc; } iai_memo;
  struct { ANameHash h; int any; const NodeTable *nt; int count; unsigned ver; } pw_held;
} AnMainCaches;

/* shared between analyze.c and analyze_obj_array.c */
AnMainCaches *an_main_get(Compiler *c);
int an_prog_string_name(const char *nm);
int an_prog_symbol_name(const char *nm);
int prog_defines_method_named(const NodeTable *nt, const char *nm);
int lit_name_is(const NodeTable *nt, int n, const char *nm);
int dyn_def_binds_name(const NodeTable *nt, int call, const char *nm);   /* an alias_method or define_method of nm, or of a name not written out */
int qc_written_before(const NodeTable *nt, int a, int b);

/* analyze_obj_array.c */
int freeze_receiver(const NodeTable *nt, int v);
void widen_ivars_read_into_poly(Compiler *c);
void widen_ivars_from_pushed_params(Compiler *c);
const char *bw_enum_copy_of(Compiler *c, int mi);
void bw_sites_held_typed(Compiler *c, const int *sites, int ns, char *ok);
int widen_bound_from_general_slots(Compiler *c);
int narrow_int_table_ivars(Compiler *c, int in_round);
int narrow_locals_from_arrays(Compiler *c);
int enum_copy_site(Compiler *c, const Scope *sc);
void an_unread_returns(Compiler *c);
int oa_name_may_be_removed(Compiler *c, const char *sn);
void settle_returned_tables(Compiler *c);
int narrow_object_arrays_framed(Compiler *c);
int narrow_object_arrays_post_fixpoint(Compiler *c);
void analyze_obj_array_caches_free(void);
int self_rebound_at(Compiler *c, int id);   /* analyze.c */
void split_self_calls_undefined_below(Compiler *c);   /* analyze_desugar.c */
void split_queries_before_undef(Compiler *c);

/* Shared helpers between analyze_desugar.c and analyze_desugar_{op_write,md_guard}.c. */
int sce_pending_stmt_has_vis(int s);
int ary_operand_has_to_ary(Compiler *c, int id, int op);
int ix_store_call(NodeTable *nt, int call);
int ixw_read(NodeTable *nt, const char *name);
int ix_held_store(NodeTable *nt, const char *vname, int value, int set, int into);

/* shared by analyze_desugar.c and analyze_desugar_const.c */
typedef struct {
  char **qn;          /* each class and module node's qualified name */
  int *grp, *next;    /* its group, and the next node of the group or -1 */
  int *head;          /* each group's first node */
  ANameHash names;    /* the groups' names */
  int as_written;     /* the modules of one include are searched in the order written */
  SpStrIntMap def;    /* "group name": the last body of the group that defines the name, plus one */
  char *has_inc;      /* per group: a body includes */
  int *last_inc;      /* per group: the last include or prepend among its ancestors, -2 before asked */
} ScgQual;
const char *scg_const_name(const NodeTable *nt, int n);
void scg_qual_build(const NodeTable *nt, const int *parent, int n0, ScgQual *q);
void scg_qual_free(ScgQual *q, int n0);
int scg_qual_resolve(const NodeTable *nt, const int *parent, const ScgQual *q, int scope, int path);
int scg_qual_includes(const NodeTable *nt, const int *parent, const ScgQual *q, int x, int prepends,
                      int *out, int cap);
int scg_qual_super(const NodeTable *nt, const int *parent, const ScgQual *q, int g);
void cg_collect(const NodeTable *nt, const char *mn, int n0, char ***names, int *nn, int *cap);
void cg_collect_qual(const NodeTable *nt, const int *parent, const ScgQual *q, int g, int n0,
                     char ***names, int *nn, int *cap);
int cg_blank_slate(const NodeTable *nt, int n0, int cls, int depth);
int cg_def(NodeTable *nt, int like, const char *mname, const char *op,
           char **names, int nn, const char *mod, const char *rbn, int plain);
int fwd_new_call(NodeTable *nt, int recv, const char *name, int arg);
int fwd_new_node_like(NodeTable *nt, int like, const char *ty);
char **inh_qualified_names(const NodeTable *nt, const int *parent, int n0, char ***qsuper);
int inh_scope_of(const NodeTable *nt, const int *parent, int id);
const char *sym_or_str_literal(const NodeTable *nt, int node);
#endif
