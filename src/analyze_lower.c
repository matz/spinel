/* analyze_lower.c -- the load stage's lowerings, as rows of one table.

   A lowering rewrites one surface shape into the forms the passes below it
   read (`m(&nil)` into the blockless call, `x => pat` into a one-arm case,
   `|a, (b, c)|` into a flat parameter and an assignment). Each is a row of
   `lowerings`: the step name its appended nodes are named after (nt_set_pass),
   the kinds of node it enters at, its visit, which rewrites the shape at one
   node, and its left, which says whether that shape is at a node.

   lower_run is the one loop. It visits every node below the count at its
   entry, in ascending id, the nodes no root reaches included (a pass that
   reads the whole table afterwards reads what they hold). A row appends nodes
   past that count and never visits them, as the loops it replaces did not.
   A row that decides from the whole program whether it applies at all has a
   gate, asked once at the start of a run. A row that works on the statements
   of class and module bodies (LF_STMT) is entered at each statement, the
   owner and the body in the lowering context. A row that reads a node's
   parent asks lower_parents, which makes the map of every node's parent when
   a row first needs it in a run. A row that makes shapes it must itself lower
   runs again while a run changes the table (fix).

   Code a step splices into a body after rows have run (a hook's body, the
   text of a class_eval) is a span: lower_span runs over it every row that has
   run, in the order of the table, as their runs over the program would have,
   had the code been there. A row enters at the span's nodes and the nodes
   rows append for it; a row that enters at statements (LF_STMT) takes the
   span's statements, with the body they stand in as its owner and body; a row
   that names the locals of a scope (LF_SCOPE) takes each splice's statements
   as a scope of their own, apart from the body's (one call of a hook, one
   class_eval block); any other row whose kinds include that owner's visits
   the owner, as its run did. A gate asks the whole program, so a span asks it
   again once a step, and a yes runs the row on every span of the step. A gate
   that said 0 over the program and says yes after the splice (the splice
   brought in what it asks for, a def of ` say) makes code outside the spans
   the row's too: lower_settle runs the row over the program once more at the
   end of the step. So does every pass over the whole program (LF_PROGRAM),
   which a span cannot be asked of: once per step, however many spans it
   splices. Nothing in a span is rebuilt for the program: the answers a row
   keeps of the whole program (its gate's among them) last the step.

   SPINEL_LOWER_CHECK=1 checks the rows instead of compiling. After each row
   it reports a node still in the row's shape, and a second run of the row
   that changes the table: a lowering that is not idempotent cannot be
   applied again to code a later pass splices in. At the end of the stage it
   reports every row's shape still present, every row that changes the table
   when the rows run once more in order. The report goes to stderr and the
   compile stops there, as it does under --dump-load-record: a second run
   perturbs the table, so no C follows. */

#include "analyze_internal.h"

enum {
  LF_MARKS = 1,   /* sets marks only: no shape is eliminated, so no left */
  LF_STMT = 2,    /* enters at the statements of the bodies of its kinds, not at the nodes */
  LF_PROGRAM = 4, /* a pass over the whole program: visited once, with id -1, and nothing is asked of a node */
  LF_SCOPE = 8,   /* names the locals of the scope a node of its kinds opens: visited at the node, with the
                     scope's statements and the node that names it in the lowering context (lc->scope) */
  LF_FRAMES = 16  /* enters, besides at its kinds, at every definition whose body opens a frame (class_def_opens_frame):
                     self and definee are the class there, which is what a def, alias or define_method in the body asks */
};
enum { LW_MAX_KINDS = 6 };

typedef struct {
  const char *name;                 /* the step name (nt_set_pass) */
  unsigned flags;                   /* LF_* */
  NodeKind kinds[LW_MAX_KINDS];     /* the kinds it enters at; NK_NONE ends the list */
  LowerFn *visit;                   /* rewrites the shape at id: 1 when it did */
  LowerFn *left;                    /* the shape is at id; NULL: only a second run is checked */
  const char *shape;                /* the shape it eliminates, for the check's report */
  LowerGate *gate;                  /* NULL: none. Asked once at the start of a run; 0 skips it. */
  int fix;                          /* 0: one run. n: runs again while a run changed the table, n runs at most */
} Lowering;

/* In the order the stage runs the rows; a row run twice (nil_block_arg) is
   one row. Where a row must come before another, the order is in the
   stage's list (an_phase_desugar_register). */
static const Lowering lowerings[LW__COUNT] = {
  [LW_ATTR_FLAG] = { "desugar_attr_flag", 0, { NK_CallNode },
    desugar_attr_flag_at, desugar_attr_flag_left, "`attr :name, true` or `attr :name, false` in a class body" },
  [LW_ERRPOS_GVAR] = { "desugar_errpos_gvar", 0, { NK_GlobalVariableReadNode },
    desugar_errpos_gvar_at, desugar_errpos_gvar_left, "a read of `$@`" },
  [LW_MIXIN_TERNARY_ARG] = { "desugar_mixin_ternary_arg", LF_STMT, { NK_ClassNode, NK_ModuleNode, NK_SingletonClassNode },
    desugar_mixin_ternary_arg_at, desugar_mixin_ternary_arg_left, "`include(c ? M : N)` in a body" },
  [LW_DEFINE_METHOD_ZSUPER] = { "desugar_define_method_zsuper", 0, { NK_ForwardingSuperNode, NK_SuperNode },
    desugar_define_method_zsuper_at, desugar_define_method_zsuper_left, "a `super` in a `define_method` block" },
  [LW_SEQ_OPERAND] = { "desugar_seq_operand", 0, { NK_ParenthesesNode, NK_BeginNode },
    desugar_seq_operand_at, desugar_seq_operand_left, "`(f; x).m`, `v = (f; x)`: a sequence its owner evaluates first", NULL, 8 },
  [LW_CONST_PICKED_VALUE] = { "desugar_const_picked_value", 0, { NK_ConstantWriteNode, NK_ConstantPathWriteNode, NK_CallNode },
    desugar_const_picked_value_at, desugar_const_picked_value_left,
    "`X = [v, 1][0]`, `X = (1; v)`, `define_method(:m, [v, 1][0])`: an element picked by a literal" },
  [LW_SYM_PROC_BLOCK] = { "desugar_sym_proc_block", 0, { NK_BlockArgumentNode },
    desugar_sym_proc_block_at, desugar_sym_proc_block_left,
    "`&:name` block argument -> `{ |_spx| _spx.name }`" },
  [LW_FWD_SUPER_TO_REST] = { "desugar_fwd_super_to_rest", LF_STMT, { NK_ClassNode },
    desugar_fwd_super_to_rest_at, desugar_fwd_super_to_rest_left,
    "`def m(...)` with bare `super` in a Hash/Array subclass" },
  [LW_FORWARDABLE_DELEGATORS] = { "desugar_forwardable_delegators", 0, { NK_StatementsNode },
    desugar_forwardable_delegators_at, desugar_forwardable_delegators_left,
    "`def_delegator(s)` in a body", desugar_forwardable_delegators_gate },
  [LW_INTERP_UNDEF_ALIAS_NAMES] = { "desugar_interp_undef_alias_names", 0, { NK_UndefNode, NK_AliasMethodNode },
    desugar_interp_undef_alias_names_at, desugar_interp_undef_alias_names_left,
    "constant-foldable interpolated symbol name in `undef` or `alias`" },
  [LW_NIL_BLOCK_ARG] = { "desugar_nil_block_arg", 0, { NK_CallNode },
    desugar_nil_block_arg_at, desugar_nil_block_arg_left, "`m(&nil)`" },
  [LW_GUARDED_INCLUDE] = { "desugar_guarded_include", 0, { NK_UnlessNode },
    desugar_guarded_include_at, desugar_guarded_include_left, "`include M unless include?(M)`", desugar_guarded_include_gate },
  [LW_UNDEF_RESCUED] = { "desugar_undef_rescued", 0, { NK_RescueModifierNode },
    desugar_undef_rescued_at, desugar_undef_rescued_left, "`undef_method :method_missing rescue nil`", desugar_undef_rescued_gate },
  [LW_CONST_LOCAL_MIXIN] = { "desugar_const_local_mixin", 0, { NK_CallNode },
    desugar_const_local_mixin_at, desugar_const_local_mixin_left, "`m = M; include m`" },
  [LW_DEFINED_SENDS] = { "desugar_defined_sends", 0, { NK_DefinedNode },
    desugar_defined_sends_at, NULL, "`defined?(x.send(:m))`, `defined?(Class.new)`" },
  [LW_CONST_SET_WRITE] = { "desugar_const_set_write", 0, { NK_CallNode },
    desugar_const_set_write_at, desugar_const_set_write_left, "`M.const_set(:N, v)` with a literal name",
    desugar_const_set_write_gate },
  [LW_TOP_CONST_PATH_WRITE] = { "desugar_top_const_path_write", 0, { NK_ConstantPathWriteNode },
    desugar_top_const_path_write_at, desugar_top_const_path_write_left, "`::N = v`, `Object::N = v` at the top level",
    desugar_top_const_path_write_gate },
  [LW_THREAD_START] = { "desugar_thread_start", 0, { NK_CallNode },
    desugar_thread_start_at, desugar_thread_start_left, "`Thread.start`, `Thread.fork`", desugar_thread_start_gate },
  [LW_MARSHAL_RESTORE] = { "desugar_marshal_restore", 0, { NK_CallNode },
    desugar_marshal_restore_at, desugar_marshal_restore_left, "`Marshal.restore`", desugar_marshal_restore_gate },
  [LW_SOCKET_OPEN] = { "desugar_socket_open", 0, { NK_CallNode },
    desugar_socket_open_at, desugar_socket_open_left, "a blockless `TCPSocket.open` and the other socket classes'", desugar_socket_open_gate },
  [LW_SYSTEM_OPTIONS] = { "desugar_system_options", 0, { NK_CallNode },
    desugar_system_options_at, desugar_system_options_left, "`system(cmd, out: ..)`", desugar_system_options_gate },
  [LW_KERNEL_GEM] = { "desugar_kernel_gem", 0, { NK_CallNode },
    desugar_kernel_gem_at, desugar_kernel_gem_left, "`gem \"name\"`", desugar_kernel_gem_gate },
  [LW_RANDOM_DRAWS] = { "desugar_random_draws", 0, { NK_CallNode },
    desugar_random_draws_at, desugar_random_draws_left, "`sample(random: g)` and `shuffle(random: g)`", desugar_random_draws_gate },
  [LW_BACKTRACE_LOCATIONS] = { "desugar_backtrace_locations", 0, { NK_CallNode },
    desugar_backtrace_locations_at, desugar_backtrace_locations_left, "`e.backtrace_locations`", desugar_backtrace_locations_gate },
  [LW_IO_POPEN_BLOCK] = { "desugar_io_popen_block", 0, { NK_CallNode },
    desugar_io_popen_block_at, desugar_io_popen_block_left, "`IO.popen(cmd)` with a literal mode", desugar_io_popen_block_gate },
  [LW_USER_BACKTICK] = { "desugar_user_backtick", 0, { NK_XStringNode, NK_InterpolatedXStringNode },
    desugar_user_backtick_at, NULL, "a backtick literal in a program that defines ` itself", desugar_user_backtick_gate },
  [LW_LITERAL_UNDEF_METHOD] = { "desugar_literal_undef_method", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_literal_undef_method_at, desugar_literal_undef_method_left, "`undef_method :a` in a body" },
  [LW_EXPLICIT_INITIALIZE_CALLS] = { "desugar_explicit_initialize_calls", LF_PROGRAM, { NK_NONE },
    desugar_explicit_initialize_calls_at, NULL, "`initialize(x)` called in a method" },
  [LW_NOARG_DISPLAY_WRAPPERS] = { "desugar_noarg_display_wrappers", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_noarg_display_wrappers_at, desugar_noarg_display_wrappers_left, "`def inspect(i = 0)` in a body" },
  [LW_BIND_ATTR_HELPERS] = { "desugar_bind_attr_helpers", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_bind_attr_helpers_at, desugar_bind_attr_helpers_left, "`attr_reader :x` an `instance_method(:x)` names", desugar_bind_attr_helpers_gate },
  [LW_PAREN_BLOCK_ARG] = { "desugar_paren_block_arg", 0, { NK_BlockArgumentNode },
    desugar_paren_block_arg_at, desugar_paren_block_arg_left, "`&(e)`: a block argument in parentheses" },
  [LW_PAREN_OPERANDS] = { "desugar_paren_operands", 0,
    { NK_CallNode, NK_SingletonClassNode, NK_LocalVariableWriteNode, NK_InstanceVariableWriteNode,
      NK_ClassVariableWriteNode, NK_ConstantWriteNode },
    desugar_paren_operands_at, desugar_paren_operands_left, "`(e).m`, `class << (e)`, `x = (e)`: a receiver or value in parentheses",
    NULL, 8 },
  [LW_OWN_METHODS_LIST] = { "desugar_own_methods_list", 0, { NK_CallNode },
    desugar_own_methods_list_at, desugar_own_methods_list_left, "`v.methods(false)`: the receiver's singleton methods",
    desugar_own_methods_list_gate },
  [LW_SEND_CLASS_MAKERS] = { "desugar_send_class_makers", 0, { NK_CallNode },
    desugar_send_class_makers_at, desugar_send_class_makers_left, "`Struct.send(:new, ..)`, `Data.send(:define, ..)`" },
  [LW_CLASS_VALUE_RECORD_BUILDERS] = { "desugar_class_value_record_builders", 0, { NK_CallNode },
    desugar_class_value_record_builders_at, desugar_class_value_record_builders_left,
    "`v.define(:a)`, `v.new(:a)`, `v[a: 1]` on a value that may hold Data, Struct, Class, Module or Hash", desugar_class_value_record_builders_gate },
  [LW_BODY_MIXIN_EACH] = { "desugar_body_mixin_each", 0, { NK_CallNode },
    desugar_body_mixin_each_at, desugar_body_mixin_each_left, "`LIST.each { |m| include m }` in a class body: a list of modules the program writes once" },
  [LW_BODY_SEND_DECL] = { "desugar_body_send_decl", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_body_send_decl_at, desugar_body_send_decl_left, "`send(:attr_accessor, :v)`: a declaration sent by a literal name in a class body" },
  [LW_DEF_SEND_DECL] = { "desugar_def_send_decl", 0, { NK_CallNode },
    desugar_def_send_decl_at, desugar_def_send_decl_left, "`send(:attr_accessor, n)`: a declaration sent by a literal name in a def" },
  [LW_BODY_CLASS_EXEC_ARGS] = { "desugar_body_class_exec_args", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_body_class_exec_args_at, desugar_body_class_exec_args_left, "`class_exec(a) { |p| .. }` in a class body" },
  [LW_BUILTIN_REOPEN_SELF_CALLS] = { "desugar_builtin_reopen_self_calls", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_builtin_reopen_self_calls_at, NULL, "a bare call in a def a builtin class's reopening holds" },
  [LW_RESCUE_NONLOCAL_REF] = { "desugar_rescue_nonlocal_ref", 0, { NK_RescueNode },
    desugar_rescue_nonlocal_ref_at, desugar_rescue_nonlocal_ref_left, "`rescue => @e`: a rescue reference that is not a local" },
  [LW_BUILTIN_IVARS] = { "desugar_builtin_ivars", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_builtin_ivars_at, NULL, "an instance variable in a def a builtin class's reopening holds" },
  [LW_SELF_SUPERCLASS] = { "desugar_self_superclass", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_self_superclass_at, desugar_self_superclass_left, "`class I < self` in a class body" },
  [LW_STRUCT_SUBCLASS_NEW_WRITE] = { "desugar_struct_subclass_new_write", 0, { NK_ConstantWriteNode },
    desugar_struct_subclass_new_write_at, desugar_struct_subclass_new_write_left, "`X = K.new(..)` where K < Struct" },
  [LW_REFUSE_SUPERCLASS_EXPRS] = { "refuse_superclass_exprs", 0, { NK_ClassNode },
    refuse_superclass_exprs_at, NULL, "a superclass that is not a constant" },
  [LW_RESCUE_BLOCK_BODIES] = { "desugar_rescue_block_bodies", 0, { NK_BlockNode },
    desugar_rescue_block_bodies_at, desugar_rescue_block_bodies_left, "a block whose body is not a StatementsNode" },
  [LW_BIND_MEMBER_HELPERS] = { "desugar_bind_member_helpers", 0, { NK_ConstantWriteNode, NK_LocalVariableWriteNode, NK_ConstantPathWriteNode, NK_ClassNode },
    desugar_bind_member_helpers_at, desugar_bind_member_helpers_left, "a Struct.new member an `instance_method(:x)` names", desugar_bind_attr_helpers_gate },
  [LW_MARK_SYM_PROC_BLOCKS] = { "mark_sym_proc_blocks", LF_MARKS, { NK_BlockNode },
    mark_sym_proc_blocks_at, NULL, NULL },
  [LW_BUILDER_BLOCK_PARAM] = { "desugar_builder_block_param", 0, { NK_ConstantWriteNode, NK_ConstantPathWriteNode, NK_LocalVariableWriteNode },
    desugar_builder_block_param_at, desugar_builder_block_param_left, "a class builder's block parameter `|k|`" },
  [LW_BODY_LOCAL_SCOPES] = { "desugar_body_local_scopes", LF_SCOPE | LF_FRAMES, { NK_ClassNode, NK_ModuleNode, NK_SingletonClassNode },
    desugar_body_local_scopes_at, NULL, "a local of a class body" },
  [LW_ERRNO_ALIASES] = { "desugar_errno_aliases", 0, { NK_ConstantPathNode },
    desugar_errno_aliases_at, desugar_errno_aliases_left, "`Errno::EWOULDBLOCK`, an alias of another errno's class" },
  [LW_SELF_EXTEND_STMTS] = { "desugar_self_extend_stmts", LF_STMT, { NK_ClassNode, NK_ModuleNode },
    desugar_self_extend_stmts_at, desugar_self_extend_stmts_left, "`self.extend M` in a class or module body" },
  [LW_PAREN_DEF_BODY] = { "desugar_paren_def_body", 0, { NK_DefNode },
    desugar_paren_def_body_at, desugar_paren_def_body_left, "`def m = (a; b)`" },
  [LW_DEF_CALL_ARGS] = { "desugar_def_call_args", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_def_call_args_at, desugar_def_call_args_left, "`memo def m .. end` in a body" },
  [LW_MARK_MATCH_RANGES] = { "mark_match_ranges", LF_MARKS, { NK_WhenNode, NK_CallNode },
    mark_match_ranges_at, NULL, NULL },
  /* after mark_match_ranges: it skips a range an index call has marked */
  [LW_MARK_RANGE_LOCALS] = { "mark_match_ranges", LF_MARKS, { NK_LocalVariableWriteNode },
    mark_range_locals_at, NULL, NULL },
  [LW_DUPLICATE_UNDERSCORE_PARAMS] = { "desugar_duplicate_underscore_params", 0, { NK_DefNode, NK_BlockNode, NK_LambdaNode },
    desugar_duplicate_underscore_params_at, desugar_duplicate_underscore_params_left, "a parameter list that binds one `_x` twice" },
  [LW_ENCODING_QUERIES] = { "desugar_encoding_queries", 0, { NK_CallNode },
    desugar_encoding_queries_at, desugar_encoding_queries_left, "`Encoding.default_internal`, `Encoding.find(\"utf-8\")`" },
  [LW_ALIAS_METHOD_STRING_NAMES] = { "desugar_alias_method_string_names", 0, { NK_CallNode },
    desugar_alias_method_string_names_at, desugar_alias_method_string_names_left, "`alias_method \"a\", \"b\"`" },
  [LW_ALIAS_METHOD_SELF] = { "desugar_alias_method_self", 0, { NK_CallNode },
    desugar_alias_method_self_at, desugar_alias_method_self_left, "`alias_method m, m` of one local" },
  [LW_ALIAS_METHOD_VALUES] = { "desugar_alias_method_values", LF_STMT | LF_FRAMES, { NK_SingletonClassNode },
    desugar_alias_method_values_at, desugar_alias_method_values_left, "a value-used `alias_method` in a body" },
  [LW_BODY_INHERITED_ALIAS] = { "desugar_body_inherited_alias", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_body_inherited_alias_at, NULL, "an alias of a builtin's method in a class whose chain is rooted at Hash, Array or String" },
  [LW_REASSIGNED_BLOCK_PARAMS] = { "desugar_reassigned_block_params", 0, { NK_BlockNode, NK_LambdaNode, NK_DefNode },
    desugar_reassigned_block_params_at, desugar_reassigned_block_params_left, "a block parameter the body assigns" },
  [LW_BODY_SINGLETON_CLASS_META] = { "desugar_singleton_class_meta", 0, { NK_CallNode },
    desugar_body_singleton_class_meta_at, NULL, "`Foo.singleton_class.attr_accessor :a` / `singleton_class.alias_method :a, :b`" },
  [LW_CLASS_BODY_VALUES] = { "desugar_class_body_values", 0, { NK_ClassNode, NK_ModuleNode, NK_SingletonClassNode },
    desugar_class_body_values_at, desugar_class_body_values_left, "a class, module or singleton class body whose value is taken" },
  [LW_BODY_SELF_IVAR_ACCESS] = { "desugar_body_self_ivar_access", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_body_self_ivar_access_at, NULL, "`instance_variable_set(:@x, v)` on self in a class or module body" },
  [LW_CONST_IVAR_CALL] = { "desugar_const_ivar_call", 0, { NK_CallNode },
    desugar_const_ivar_call_at, NULL, "`K.instance_variable_set(:@x, v)` on a class or module of the program" },
  [LW_BLK_PARAM_WRITES] = { "desugar_blk_param_writes", 0, { NK_DefNode },
    desugar_blk_param_writes_at, desugar_blk_param_writes_left, "a write to a method's `&blk` parameter" },
  [LW_REST_PARAM_WRITES] = { "desugar_rest_param_writes", 0, { NK_DefNode },
    desugar_rest_param_writes_at, desugar_rest_param_writes_left, "a write to a method's `*args` parameter" },
  [LW_YIELD_IN_CLOSURE] = { "desugar_yield_in_closure", 0, { NK_DefNode },
    desugar_yield_in_closure_at, desugar_yield_in_closure_left, "a `yield` or `block_given?` inside a proc or lambda literal" },
  [LW_SAFE_NAV_ATTR_WRITE] = { "desugar_safe_nav_attr_write", 0,
    { NK_CallOperatorWriteNode, NK_CallOrWriteNode, NK_CallAndWriteNode },
    desugar_safe_nav_attr_write_at, desugar_safe_nav_attr_write_left, "`r&.a op= v`" },
  [LW_CONST_ATTR_OP_ASSIGN] = { "desugar_const_attr_op_assign", 0,
    { NK_CallOperatorWriteNode, NK_CallOrWriteNode, NK_CallAndWriteNode },
    desugar_const_attr_op_assign_at, desugar_const_attr_op_assign_left, "`Klass.a op= v`, `self.a op= v` with self a class" },
  [LW_STORED_ENUM_EACH] = { "desugar_stored_enum_each", 0, { NK_CallNode },
    desugar_stored_enum_each_at, NULL, "`e.each { }` on a stored enumerator" },
  [LW_CONST_OP_WRITE_VALUE] = { "desugar_const_op_write_value", 0, { NK_ConstantOperatorWriteNode },
    desugar_const_op_write_value_at, NULL, "`p(X += 1)`: a constant's operator write read as a value" },
  [LW_SINGLETON_CLASS_DEFINE_METHOD] = { "desugar_singleton_class_define_method", LF_STMT | LF_FRAMES, { NK_NONE },
    desugar_singleton_class_define_method_at, desugar_singleton_class_define_method_left, "`singleton_class.define_method` in a body" },
  [LW_EMPTY_HASH_COMPARE_BY_IDENTITY] = { "desugar_empty_hash_compare_by_identity", 0, { NK_CallNode },
    desugar_empty_hash_compare_by_identity_at, desugar_empty_hash_compare_by_identity_left, "`{}.compare_by_identity`" },
  [LW_DEFINE_METHOD_PROC_ARG] = { "desugar_define_method_proc_arg", LF_STMT | LF_FRAMES,
    { NK_SingletonClassNode, NK_ProgramNode, NK_ConstantWriteNode },
    desugar_define_method_proc_arg_at, NULL, "`define_method(:m, proc)` in a body" },
  [LW_DEFINE_METHOD_PROC_ARG_EVAL] = { "desugar_define_method_proc_arg_eval", 0, { NK_CallNode },
    desugar_define_method_proc_arg_eval_at, NULL, "`define_method(:m, proc)` in a `K.class_eval` block" },
  /* A span visits each row once. Expand numbered parameters after both
     rows that turn a Proc argument into a block. */
  [LW_DEFINE_METHOD_NUMBERED_PARAMS] = { "desugar_define_method_numbered_params", 0, { NK_CallNode },
    desugar_define_method_numbered_params_at, desugar_define_method_numbered_params_left,
    "a `define_method` or `define_singleton_method` block with numbered parameters or `it`" },
  [LW_DEFINE_METHOD_CAPTURES] = { "desugar_define_method_captures", LF_FRAMES, { NK_ProgramNode, NK_ClassNode, NK_ModuleNode, NK_SingletonClassNode },
    desugar_define_method_captures_at, NULL, "a body local a define_method block captures" },
  [LW_DEFINE_METHOD_KEYWORDS] = { "desugar_define_method_keywords", LF_STMT | LF_FRAMES, { NK_SingletonClassNode, NK_ProgramNode },
    desugar_define_method_keywords_at, NULL, "a `define_method` block with keyword or rest parameters" },
  [LW_NAME_ANON_BLOCK_KWREST] = { "name_anon_block_kwrest", 0, { NK_BlockNode, NK_LambdaNode },
    name_anon_block_kwrest_at, name_anon_block_kwrest_left, "an anonymous `**` block parameter" },
  [LW_SYM_TO_PROC_CALL] = { "desugar_sym_to_proc_call", 0, { NK_CallNode },
    desugar_sym_to_proc_call_at, NULL, "`:m.to_proc.call(r, a)`" },
  [LW_SYM_TO_PROC_LAMBDA] = { "desugar_sym_to_proc_lambda", 0, { NK_CallNode },
    desugar_sym_to_proc_lambda_at, NULL, "`:m.to_proc`" },
  [LW_ENUM_CHAIN_SHAPES] = { "desugar_enum_chain_shapes", 0, { NK_CallNode },
    desugar_enum_chain_shapes_at, NULL, "an iterator chain: each_char.with_index, each.with_object, ..", NULL, 2 },
  [LW_BUILTIN_KWSPLAT] = { "desugar_builtin_kwsplat", 0, { NK_CallNode },
    desugar_builtin_kwsplat_at, NULL, "`**h` into step, sample and the other keyword builtins", desugar_builtin_kwsplat_gate },
  [LW_RIGHTWARD_PATTERN] = { "desugar_rightward_pattern", 0, { NK_MatchRequiredNode },
    desugar_rightward_pattern_at, desugar_rightward_pattern_left, "`x => pattern`" },
  [LW_MATCH_PREDICATE] = { "desugar_match_predicate", 0, { NK_MatchPredicateNode },
    desugar_match_predicate_at, desugar_match_predicate_left, "`x in pattern`" },
  [LW_SORT_BY_WITH_INDEX] = { "desugar_sort_by_with_index", 0, { NK_CallNode },
    desugar_sort_by_with_index_at, desugar_sort_by_with_index_left, "`sort_by.with_index { }`" },
  [LW_FORWARDING_TO_REST_CALLEE] = { "desugar_forwarding_to_rest_callee", LF_PROGRAM, { NK_NONE },
    desugar_forwarding_to_rest_callee_at, NULL, "`def m(...) = f(*a, **k)` forwarding to a rest callee" },
  [LW_ANON_BLOCK_PARAM] = { "desugar_anon_block_param", 0, { NK_DefNode },
    desugar_anon_block_param_at, desugar_anon_block_param_left, "an anonymous `&`, `*` or `**` method parameter" },
  [LW_BLOCK_IMPLICIT_REST] = { "desugar_block_implicit_rest", 0, { NK_BlockParametersNode },
    desugar_block_implicit_rest_at, desugar_block_implicit_rest_left, "`|x,|` outside a lambda" },
  [LW_MULTI_VALUE_JUMP] = { "desugar_multi_value_jump", 0,
    { NK_ReturnNode, NK_BreakNode, NK_NextNode, NK_YieldNode, NK_CallNode },
    desugar_multi_value_jump_at, desugar_multi_value_jump_left, "`return *a, b`: a jump or call handing out several values" },
  [LW_CMP_BLOCK_REST] = { "desugar_cmp_block_rest", 0, { NK_CallNode },
    desugar_cmp_block_rest_at, desugar_cmp_block_rest_left, "`a.sort { |*b| }`: a comparator block's rest parameter" },
  [LW_BLOCK_DESTRUCTURE_PARAMS] = { "desugar_block_destructure_params", 0, { NK_BlockNode, NK_LambdaNode, NK_DefNode },
    desugar_block_destructure_params_at, desugar_block_destructure_params_left, "`|a, (b, c)|`: a destructuring parameter" },
  [LW_FOR_NONLOCAL_INDEX] = { "desugar_for_nonlocal_index", 0, { NK_ForNode },
    desugar_for_nonlocal_index_at, desugar_for_nonlocal_index_left, "`for $g in xs`: a `for` index that is not a local" },
  [LW_ENUM_FOR_WITH_ARGS] = { "desugar_enum_for_with_args", 0, { NK_DefNode },
    desugar_enum_for_with_args_at, NULL, "`return enum_for(:m, args)`" },
  [LW_ENUMERATOR_PRODUCE] = { "desugar_enumerator_produce", 0, { NK_CallNode },
    desugar_enumerator_produce_at, desugar_enumerator_produce_left, "`Enumerator.produce(x) { }`" },
  [LW_PARAM_DEFAULT_ASSIGNS_LOCAL] = { "desugar_param_default_assigns_local", 0, { NK_DefNode },
    desugar_param_default_assigns_local_at, NULL, "a parameter default that needs the method's local bindings" },
  [LW_RECURSIVE_PARAM_DEFAULTS] = { "desugar_recursive_param_defaults", LF_PROGRAM, { NK_NONE },
    desugar_recursive_param_defaults_at, NULL, "a default that calls its own method" },
};

/* ---- the kinds a row enters at ---- */

enum { LOWER_SITE_MAX_KINDS = LW_MAX_KINDS + 8 };
typedef struct { unsigned long long w[(NK__COUNT + 63) / 64]; } KindSet;

static KindSet lower_kset[LW__COUNT];
static NodeKind lower_ks[LW__COUNT][LOWER_SITE_MAX_KINDS];
static int lower_nk[LW__COUNT];
static unsigned char lower_koverflow[LW__COUNT];
static KindSet lower_frame_kset;
static int lower_tables_ready = 0;

static void kind_set_add(KindSet *s, NodeKind k) {
  if (k > 0 && k < NK__COUNT) s->w[k >> 6] |= 1ull << (k & 63);
}

static int kind_set_has(const KindSet *s, NodeKind k) { return (int)(s->w[k >> 6] >> (k & 63) & 1); }

static int kind_set_intersects(const KindSet *a, const KindSet *b) {
  for (size_t i = 0; i < sizeof a->w / sizeof a->w[0]; i++)
    if (a->w[i] & b->w[i]) return 1;
  return 0;
}

static void lower_init_tables(void) {
  if (lower_tables_ready) return;
  memset(&lower_frame_kset, 0, sizeof lower_frame_kset);
  int ncdk = 0;
  const NodeKind *cdk = class_def_kinds(&ncdk);
  for (int k = 0; k < ncdk; k++) kind_set_add(&lower_frame_kset, cdk[k]);
  for (int row = 0; row < LW__COUNT; row++) {
    const Lowering *w = &lowerings[row];
    KindSet *set = &lower_kset[row];
    memset(set, 0, sizeof *set);
    int nk = 0, overflow = 0;
    for (int k = 0; k < LW_MAX_KINDS && w->kinds[k]; k++) {
      kind_set_add(set, w->kinds[k]);
      int dup = 0;
      for (int j = 0; j < nk; j++) if (lower_ks[row][j] == w->kinds[k]) { dup = 1; break; }
      if (!dup) lower_ks[row][nk++] = w->kinds[k];
    }
    if (w->flags & LF_FRAMES) {
      for (int k = 0; k < ncdk; k++) {
        int dup = kind_set_has(set, cdk[k]);
        for (int j = 0; !dup && j < nk; j++) if (lower_ks[row][j] == cdk[k]) dup = 1;
        if (!dup) {
          if (nk == LOWER_SITE_MAX_KINDS) { overflow = 1; break; }
          lower_ks[row][nk++] = cdk[k];
        }
      }
    }
    lower_nk[row] = nk;
    lower_koverflow[row] = (unsigned char)overflow;
  }
  lower_tables_ready = 1;
}

/* Does row w enter at node id: a node of its kinds (set), or for a row that
   enters at frames (LF_FRAMES) a definition that opens one */
static int lower_enters(const NodeTable *nt, const Lowering *w, const KindSet *set, int id) {
  return kind_set_has(set, nt_kind(nt, id)) || ((w->flags & LF_FRAMES) && class_def_opens_frame(nt, id));
}

/* ---- the parent map ---- */

/* Every node's parent (an_parent_map's: -1 for a root and for the root of a
   subtree no root reaches), made when a row first asks within a run and kept
   for the rest of it, as the maps the rows made for themselves were. A run
   after one that left the table as it found it asks the same map. */
const int *lower_parents(Compiler *c, LowerCtx *lc) {
  const NodeTable *nt = c->nt;
  if (!lc->parent_live) {
    lc->parent_live = 1;
    if (lc->parent && lc->parent_n == nt->count && lc->parent_version == nt->version && lc->parent_edits == nt->edits)
      return lc->parent;
    free(lc->parent);
    lc->parent_n = nt->count;
    lc->parent = an_parent_map(nt);
    if (!lc->parent) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    lc->parent_version = nt->version;
    lc->parent_edits = nt->edits;
  }
  return lc->parent;
}

/* ---- the driver ---- */

int lower_stmt_at(const NodeTable *nt, const LowerCtx *lc, int stmt) {
  int n = 0;
  const int *st = nt_arr(nt, lc->body, "body", &n);
  for (int i = 0; i < n; i++) if (st[i] == stmt) return i;
  return -1;
}

/* A row's run starts afresh: its scratch, and the parent map checked
   against the table at its first ask (a run before it, or the run a check
   follows, may have edited the table after asking for the map). */
static void lower_scratch_reset(LowerCtx *lc) {
  lc->parent_live = 0;
  lc->serial = 0;
  /* A splice can define the class's own attr before the next span. */
  lc->attr_flag_taken = -1;
  /* a span's row keeps what the step's first span made it ask of the whole
     program: the program's names and answers (lower_settle drops them) */
  if (!lc->span) {
    for (int i = 0; i < 6; i++) lc->prog_memo[i] = -1;
    lc->send_defined[0] = lc->send_defined[1] = 0;
    lc->send_scanned[0] = lc->send_scanned[1] = 0;
  }
  if (!lc->span) free(lc->ids);   /* a span's are its gate's, kept for the step (span_ids) */
  lc->ids = NULL;
  lc->nids = 0;
  free(lc->aliases);
  lc->aliases = NULL;
  lc->naliases = 0;
}

/* The statements sv[0..sn) of the body of `owner`, for a row that enters at
   statements: a copy, so a statement a visit inserts is not visited */
static int lower_stmts(Compiler *c, LowerCtx *lc, const Lowering *w, int owner, int body, const int *sv, int sn,
                       int ask, int *first) {
  if (sn <= 0) return 0;
  int n = 0;
  int *st = sp_xmalloc(sizeof(int) * (size_t)sn);
  memcpy(st, sv, sizeof(int) * (size_t)sn);
  for (int i = 0; i < sn; i++) {
    lc->owner = owner;
    lc->body = body;
    lc->stmt_index = i;
    int r = ask ? w->left(c, lc, st[i]) : w->visit(c, lc, st[i]);
    if (r && first && *first < 0) *first = st[i];
    n += ask ? r != 0 : r;
  }
  free(st);
  return n;
}

/* A row that names a scope's locals (LF_SCOPE), at `owner`: the scope of
   the statements sv[0..sn), which `scope` names */
static int lower_scope(Compiler *c, LowerCtx *lc, const Lowering *w, int owner, int scope, const int *sv, int sn,
                       int ask, int *first) {
  if (scope != owner) sp_bits_set(&lc->splice_scopes, scope);
  lc->scope = scope;
  lc->scope_stmts = sv;
  lc->scope_n = sn;
  int r = ask ? w->left(c, lc, owner) : w->visit(c, lc, owner);
  lc->scope_stmts = NULL;
  lc->scope_n = 0;
  if (r && first && *first < 0) *first = owner;
  return ask ? r != 0 : r;
}

/* A row's site at node id, one of its kinds */
static int lower_site(Compiler *c, LowerCtx *lc, const Lowering *w, int id, int ask, int *first) {
  const NodeTable *nt = c->nt;
  if (w->flags & LF_SCOPE) {
    int body = class_def_body(nt, id);
    return body >= 0 ? lower_scope(c, lc, w, id, id, &body, 1, ask, first) : 0;
  }
  if (w->flags & LF_STMT) {
    /* (the top level's statements, for a row that names the program among its kinds) */
    int body = nt_kind(nt, id) == NK_ProgramNode ? nt_ref(nt, id, "statements") : class_def_body(nt, id);
    if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
    int sn = 0;
    const int *sv = nt_arr(nt, body, "body", &sn);
    return lower_stmts(c, lc, w, id, body, sv, sn, ask, first);
  }
  int r = ask ? w->left(c, lc, id) : w->visit(c, lc, id);
  if (r && first && *first < 0) *first = id;
  return ask ? r != 0 : r;
}

static int lower_span_sites(Compiler *c, LowerCtx *lc, const Lowering *w);
/* Every site of a row, in the order the loops it replaces took them: with
   `ask` 0 its visit rewrites each and the answer is how many it did; with 1
   its left answers for each and the answer is how many are in the shape
   (*first the first of them). A row that enters at nodes takes the nodes below
   the count at entry (the current count when asking) that are of its kinds,
   in ascending id. A row that enters at statements (LF_STMT) takes the nodes
   of its kinds, each a body owner, in ascending id, and the statements the
   owner's body held when it was reached, in order: a statement a visit
   inserts is not visited, one it moves is visited where it stood. */

/* Collect all node ids of kinds `ks[0..nk)` in `[cur, end)` in ascending order
   into `sbuf` (or grown `*hbuf`). Returns total count; `*out_buf` points to the
   active buffer. */
static int lower_collect_kinds(const NodeTable *nt, const NodeKind *ks, int nk, int cur, int end,
                               int *sbuf, int scap, int **hbuf, int *hcap, int **out_buf) {
  int total = 0, nonempty = 0;
  int *buf = sbuf, cap = scap;
  for (int k = 0; k < nk; k++) {
    int cnt = 0;
    const int *ids = nt_nodes_of_kind(nt, ks[k], &cnt);
    int lo = 0, hi = cnt;
    while (lo < hi) {
      int m = lo + (hi - lo) / 2;
      if (ids[m] < cur) lo = m + 1; else hi = m;
    }
    int lo2 = lo, hi2 = cnt;
    while (lo2 < hi2) {
      int m = lo2 + (hi2 - lo2) / 2;
      if (ids[m] < end) lo2 = m + 1; else hi2 = m;
    }
    int len = lo2 - lo;
    if (len <= 0) continue;
    if (total + len > cap) {
      int need = total + len;
      if (need > *hcap) SP_VEC_ENSURE(*hbuf, *hcap, need, 512);
      if (buf == sbuf && total > 0) memcpy(*hbuf, sbuf, sizeof(int) * (size_t)total);
      buf = *hbuf; cap = *hcap;
    }
    memcpy(buf + total, ids + lo, sizeof(int) * (size_t)len);
    total += len;
    nonempty++;
  }
  if (nonempty > 1) qsort(buf, (size_t)total, sizeof(int), sp_int_cmp);
  *out_buf = buf;
  return total;
}

static int lower_sites(Compiler *c, LowerCtx *lc, const Lowering *w, int ask, int *first) {
  const NodeTable *nt = c->nt;
  int row = (int)(w - lowerings);
  const KindSet *set = &lower_kset[row];
  int n = 0, end = ask ? nt->count : lc->n0;
  if (w->flags & LF_PROGRAM) {
    /* what a whole-program pass rewrote is not counted; whether it changed the table is */
    unsigned long edits = nt->edits;
    int r = ask ? 0 : w->visit(c, lc, -1);
    return r ? r : nt->edits != edits;
  }
  if (lc->span && !ask) return lower_span_sites(c, lc, w);
  const NodeKind *ks = lower_ks[row];
  int nk = lower_nk[row];
  if (lower_koverflow[row]) {
    for (int id = 0; id < end; id++)
      if (lower_enters(nt, w, set, id)) n += lower_site(c, lc, w, id, ask, first);
    return n;
  }
  if (nk == 0) return 0;
  /* Single-kind fast path: iterate nt_nodes_of_kind directly without copying;
     restart from id + 1 only if a visit drops the kind index or retypes a
     node INTO ks[0] (leavers are already filtered live by lower_enters). */
  if (nk == 1) {
    int cur = 0;
    while (cur < end) {
      NtKindIter it = nt_kind_iter_begin(nt, ks[0]);
      int lo = 0, hi = it.n;
      while (lo < hi) {
        int m = lo + (hi - lo) / 2;
        if (it.ids[m] < cur) lo = m + 1; else hi = m;
      }
      unsigned dv0 = nt->kind_drop_ver;
      unsigned jv0 = nt_kind_join_ver(nt, ks[0]);
      int restarted = 0;
      for (int i = lo; i < it.n; i++) {
        int id = it.ids[i];
        if (id >= end) break;
        if (lower_enters(nt, w, set, id)) n += lower_site(c, lc, w, id, ask, first);
        if (nt->kind_drop_ver != dv0 || nt_kind_join_ver(nt, ks[0]) != jv0) {
          cur = id + 1; restarted = 1; break;
        }
      }
      nt_kind_iter_close(&it);
      if (!restarted) break;
    }
    return n;
  }
  /* Multi-kind path: merge matching ids in [cur, end) in ascending id order. */
  int sbuf[256], *hbuf = NULL, hcap = 0;
  int cur = 0;
  while (cur < end) {
    int *buf = NULL;
    int total = lower_collect_kinds(nt, ks, nk, cur, end, sbuf, (int)(sizeof sbuf / sizeof sbuf[0]), &hbuf, &hcap, &buf);
    if (total == 0) break;
    unsigned dv0 = nt->kind_drop_ver;
    unsigned jv0[LOWER_SITE_MAX_KINDS];
    for (int k = 0; k < nk; k++) jv0[k] = nt_kind_join_ver(nt, ks[k]);
    int restarted = 0;
    for (int i = 0; i < total; i++) {
      int id = buf[i];
      if (lower_enters(nt, w, set, id)) n += lower_site(c, lc, w, id, ask, first);
      int joined = nt->kind_drop_ver != dv0;
      for (int k = 0; !joined && k < nk; k++)
        if (nt_kind_join_ver(nt, ks[k]) != jv0[k]) joined = 1;
      if (joined) { cur = id + 1; restarted = 1; break; }
    }
    if (!restarted) break;
  }
  free(hbuf);
  return n;
}

/* A row's gate, over the program: lower_span asks again a gate that said 0 */
static int lower_gate(Compiler *c, LowerCtx *lc, const Lowering *w) {
  int yes = w->gate(c, lc) != 0;
  lc->gate_no[w - lowerings] = !yes;
  return yes;
}

/* A row's gate in a span, asked of the program once a step, at the first
   span that reaches the row; the ids it collects last the step. A gate that
   said 0 over the program and says yes now leaves the row to lower_settle
   as well. */
static int lower_span_gate(Compiler *c, LowerCtx *lc, const Lowering *w) {
  int row = (int)(w - lowerings);
  if (!lc->span_gate[row] || (row == LW_FORWARDABLE_DELEGATORS && lc->span_gate[row] == 1)) {
    int yes = w->gate(c, lc) != 0;
    lc->span_gate[row] = yes ? 2 : 1;
    lc->span_ids[row] = lc->ids;
    lc->span_nids[row] = lc->nids;
    if (yes && lc->gate_no[row]) lc->settle[row] = 1;
  }
  lc->ids = lc->span_ids[row];
  lc->nids = lc->span_nids[row];
  return lc->span_gate[row] == 2;
}

/* One run of a row: its gate, its sites. The arrays that follow the table grow
   once, at the end. */
static int lower_once(Compiler *c, LowerCtx *lc, const Lowering *w) {
  lc->n0 = c->nt->count;
  lower_scratch_reset(lc);
  if (w->gate && !(lc->span ? lower_span_gate(c, lc, w) : lower_gate(c, lc, w))) return 0;
  int rewrote = lower_sites(c, lc, w, 0, NULL);
  comp_grow_node_arrays(c);
  return rewrote;
}

/* A row with a run cap (fix) runs again while a run changed the table, up to
   that many runs. */
static int lower_pass(Compiler *c, LowerCtx *lc, const Lowering *w) {
  const NodeTable *nt = c->nt;
  unsigned long edits = nt->edits;
  int count = nt->count, rewrote = lower_once(c, lc, w);
  for (int run = 1; run < w->fix && (nt->edits != edits || nt->count != count); run++) {
    edits = nt->edits;
    count = nt->count;
    rewrote += lower_once(c, lc, w);
  }
  return rewrote;
}

/* ---- SPINEL_LOWER_CHECK ---- */

void lower_say(LowerCtx *lc, const char *row, const char *what) {
  lc->findings++;
  fprintf(stderr, "spinel: lower check: %s: %s\n", row, what);
}

static void lower_where(const NodeTable *nt, int id, char *buf, size_t n) {
  long long ln = nt_int(nt, id, "node_line", 0);
  const char *file = nt_file_path(nt, (int)nt_int(nt, id, "node_file", 0));
  if (!file || !*file) file = nt->source_file;
  if (ln > 0) snprintf(buf, n, "%s:%lld", file && *file ? file : "source.rb", ln);
  else snprintf(buf, n, "no line");
}

/* The nodes of a row's kinds that are still in the shape it eliminates; the
   first is reported. */
static void lower_check_left(Compiler *c, LowerCtx *lc, int row, const char *when) {
  const Lowering *w = &lowerings[row];
  if (!w->left) return;
  const NodeTable *nt = c->nt;
  lc->n0 = nt->count;
  lower_scratch_reset(lc);
  if (w->gate && !w->gate(c, lc)) return;   /* the row does not apply to this program */
  int first = -1, n = lower_sites(c, lc, w, 1, &first);
  if (!n) return;
  char where[600], what[1000];
  lower_where(nt, first, where, sizeof where);
  snprintf(what, sizeof what, "%d node(s) still in the shape %s %s (first %s)", n, w->shape, when, where);
  lower_say(lc, w->name, what);
}

/* Run the row again over the table the first run left, and report a change.
   The row's own hash and count are what is compared. */
static void lower_check_again(Compiler *c, LowerCtx *lc, int row) {
  const Lowering *w = &lowerings[row];
  const NodeTable *nt = c->nt;
  unsigned long long h = nt_content_hash(nt);
  int n = nt->count;
  int again = lower_pass(c, lc, w);
  if (nt_content_hash(nt) == h) return;
  char what[200];
  snprintf(what, sizeof what, "a second run rewrote %d node(s) and changed the table (%d -> %d nodes)", again, n, nt->count);
  lower_say(lc, w->name, what);
}

/* A row is about to blank the subtree at `root`, which it has taken out of the
   tree. Report a node of it that a root still reaches. */
void lower_check_unreachable(Compiler *c, LowerCtx *lc, const char *row, int root) {
  const NodeTable *nt = c->nt;
  int cap = nt_nroots(nt) + 64, top = 0;   /* every root, then the walk's growth */
  int *st = sp_xmalloc(sizeof(int) * (size_t)cap);
  unsigned char *seen = sp_xcalloc((size_t)nt->count + 1, 1);
  for (int pass = 0; pass < 2; pass++) {
    /* pass 0 marks what the roots reach, pass 1 walks the subtree and asks */
    if (pass == 0) for (int r = 0; r < nt_nroots(nt); r++) st[top++ ] = nt_root(nt, r);
    else st[top++] = root;
    while (top > 0) {
      int id = st[--top];
      if (id < 0 || id >= nt->count) continue;
      if (pass == 0) { if (seen[id]) continue; seen[id] = 1; }
      else if (seen[id]) {
        char what[120];
        snprintf(what, sizeof what, "a node (%d) of the subtree it blanked at %d is still in the tree", id, root);
        lower_say(lc, row, what);
        break;
      }
      int nr = nt_num_refs(nt, id), na = nt_num_arrs(nt, id);
      for (int i = 0; i < nr + na; i++) {
        int n = 1, one = 0;
        const int *ch = &one;
        if (i < nr) one = nt_ref_at(nt, id, i); else ch = nt_arr_at(nt, id, i - nr, &n);
        for (int e = 0; e < n; e++) {
          if (top == cap) { cap *= 2; st = sp_xrealloc(st,
                                                       sizeof(int) * (size_t)cap); }
          st[top++] = ch[e];
        }
      }
    }
    top = 0;
  }
  free(st);
  free(seen);
}

void lower_begin(Compiler *c, LowerCtx *lc) {
  (void)c;
  lower_init_tables();
  memset(lc, 0, sizeof *lc);
  const char *e = getenv("SPINEL_LOWER_CHECK");
  lc->check = e && *e && *e != '0';
}

int lower_run(Compiler *c, LowerCtx *lc, int row) {
  NodeTable *nt = (NodeTable *)c->nt;
  const Lowering *w = &lowerings[row];
  lc->ran[row] = 1;
  const char *was = nt_set_pass(nt, w->name);
  int rewrote = lower_pass(c, lc, w);
  lc->rewrote[row] += rewrote;
  if (lc->check) {
    lower_check_left(c, lc, row, "after its run");
    lower_check_again(c, lc, row);
  }
  nt_set_pass(nt, was);
  return rewrote;
}

enum { LOWER_BATCH_MAX = 16 };

typedef struct {
  int row;
  int *ids;
  int nids;
  const char **aliases;
  int naliases;
  int serial;
  int memo[6];
  int send_defined[2];
  int send_scanned[2];
} LowerBatchSlot;

/* Run one active batch slot at `id`, keeping all per-row scratch isolated and
   invalidating `lc->parent_live` if the visit mutated `nt`. */
static int lower_batch_visit(Compiler *c, LowerCtx *lc, LowerBatchSlot *slot, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  const Lowering *w = &lowerings[slot->row];
  lc->ids = slot->ids;
  lc->nids = slot->nids;
  lc->aliases = slot->aliases;
  lc->naliases = slot->naliases;
  lc->serial = slot->serial;
  memcpy(lc->prog_memo, slot->memo, sizeof lc->prog_memo);
  memcpy(lc->send_defined, slot->send_defined, sizeof lc->send_defined);
  memcpy(lc->send_scanned, slot->send_scanned, sizeof lc->send_scanned);
  nt_set_pass(nt, w->name);
  unsigned long e0 = nt->edits;
  int c0 = nt->count;
  int r = w->visit(c, lc, id);
  slot->ids = lc->ids;
  slot->nids = lc->nids;
  slot->aliases = lc->aliases;
  slot->naliases = lc->naliases;
  slot->serial = lc->serial;
  memcpy(slot->memo, lc->prog_memo, sizeof slot->memo);
  memcpy(slot->send_defined, lc->send_defined, sizeof slot->send_defined);
  memcpy(slot->send_scanned, lc->send_scanned, sizeof slot->send_scanned);
  lc->ids = NULL;
  lc->nids = 0;
  lc->aliases = NULL;
  lc->naliases = 0;
  if (r) lc->rewrote[slot->row] += r;
  if (nt->edits != e0 || nt->count != c0) lc->parent_live = 0;
  return r;
}

/* Fused single-pass sweep over contiguous compatible rows (`fix == 0`, same
   kind set and flags: either `flags == 0` with identical `kinds`, or
   `LF_STMT | LF_FRAMES` with empty `kinds`). Callers must only batch rows
   that are semantically independent in interleaved ascending-id order:
   no cross-row gate or visit dependence, no cloning of unvisited subtrees
   that can contain another row's shape (clones land >= lc->n0 and would be
   missed by the other row), and for `LF_STMT` batches no deleting,
   replacing, or inserting statements matched by another row in the batch.
   Runs each row's gate once up front with isolated per-row scratch, visits
   every matching node or frame statement once in ascending order, and
   verifies every row under SPINEL_LOWER_CHECK=1. */
int lower_run_batch(Compiler *c, LowerCtx *lc, const int *rows, int nrows) {
  if (nrows <= 0) return 0;
  if (nrows == 1 || nrows > LOWER_BATCH_MAX) {
    int tot = 0;
    for (int i = 0; i < nrows; i++) tot += lower_run(c, lc, rows[i]);
    return tot;
  }
  NodeTable *nt = (NodeTable *)c->nt;
  int r0 = rows[0];
  unsigned bflags = lowerings[r0].flags;
  int bnk = lower_nk[r0];
  int ok = !lower_koverflow[r0] && lowerings[r0].fix == 0 &&
           (bflags == 0 || (bflags == (LF_STMT | LF_FRAMES) && lowerings[r0].kinds[0] == NK_NONE));
  for (int i = 1; ok && i < nrows; i++) {
    int r = rows[i];
    if (lowerings[r].flags != bflags || lowerings[r].fix != 0 || lower_nk[r] != bnk || lower_koverflow[r] ||
        memcmp(&lower_kset[r], &lower_kset[r0], sizeof(KindSet)) != 0) {
      ok = 0; break;
    }
    for (int k = 0; k < bnk; k++) if (lower_ks[r][k] != lower_ks[r0][k]) { ok = 0; break; }
  }
  if (!ok) {
    int tot = 0;
    for (int i = 0; i < nrows; i++) tot += lower_run(c, lc, rows[i]);
    return tot;
  }

  const char *was_pass = nt_set_pass(nt, lowerings[r0].name);
  LowerBatchSlot slots[LOWER_BATCH_MAX];
  int nactive = 0;
  lc->n0 = nt->count;
  for (int i = 0; i < nrows; i++) {
    int row = rows[i];
    const Lowering *w = &lowerings[row];
    lc->ran[row] = 1;
    nt_set_pass(nt, w->name);
    lower_scratch_reset(lc);
    if (w->gate && !lower_gate(c, lc, w)) continue;
    LowerBatchSlot *s = &slots[nactive++];
    s->row = row;
    s->ids = lc->ids;
    s->nids = lc->nids;
    s->aliases = lc->aliases;
    s->naliases = lc->naliases;
    s->serial = 0;
    memcpy(s->memo, lc->prog_memo, sizeof s->memo);
    memcpy(s->send_defined, lc->send_defined, sizeof s->send_defined);
    memcpy(s->send_scanned, lc->send_scanned, sizeof s->send_scanned);
    lc->ids = NULL;
    lc->nids = 0;
    lc->aliases = NULL;
    lc->naliases = 0;
  }

  lower_scratch_reset(lc);
  int total_rewrote = 0;
  if (nactive == 1) {
    int row = slots[0].row;
    const Lowering *w = &lowerings[row];
    lc->ids = slots[0].ids;
    lc->nids = slots[0].nids;
    lc->aliases = slots[0].aliases;
    lc->naliases = slots[0].naliases;
    lc->serial = 0;
    memcpy(lc->prog_memo, slots[0].memo, sizeof lc->prog_memo);
    memcpy(lc->send_defined, slots[0].send_defined, sizeof lc->send_defined);
    memcpy(lc->send_scanned, slots[0].send_scanned, sizeof lc->send_scanned);
    slots[0].ids = NULL;
    slots[0].aliases = NULL;
    nt_set_pass(nt, w->name);
    int r = lower_sites(c, lc, w, 0, NULL);
    comp_grow_node_arrays(c);
    lc->rewrote[row] += r;
    total_rewrote = r;
    lower_scratch_reset(lc);
  }
  else if (nactive > 1) {
    int end = lc->n0;
    const NodeKind *ks = lower_ks[r0];
    const KindSet *set0 = &lower_kset[r0];
    const Lowering *w0 = &lowerings[slots[0].row];
    int is_stmt = (bflags & LF_STMT) != 0;
    int sbuf[256], *hbuf = NULL, hcap = 0;
    int cur = 0;
    while (cur < end) {
      if (bnk == 1 && !is_stmt) {
        NtKindIter it = nt_kind_iter_begin(nt, ks[0]);
        int lo = 0, hi = it.n;
        while (lo < hi) {
          int m = lo + (hi - lo) / 2;
          if (it.ids[m] < cur) lo = m + 1; else hi = m;
        }
        unsigned dv0 = nt->kind_drop_ver;
        unsigned jv0 = nt_kind_join_ver(nt, ks[0]);
        int restarted = 0;
        for (int i = lo; i < it.n; i++) {
          int id = it.ids[i];
          if (id >= end) break;
          for (int a = 0; a < nactive; a++) {
            if (!lower_enters(nt, w0, set0, id)) break;
            total_rewrote += lower_batch_visit(c, lc, &slots[a], id);
          }
          if (nt->kind_drop_ver != dv0 || nt_kind_join_ver(nt, ks[0]) != jv0) {
            cur = id + 1; restarted = 1; break;
          }
        }
        nt_kind_iter_close(&it);
        if (!restarted) break;
        continue;
      }
      int *buf = NULL;
      int total = lower_collect_kinds(nt, ks, bnk, cur, end, sbuf, (int)(sizeof sbuf / sizeof sbuf[0]), &hbuf, &hcap, &buf);
      if (total == 0) break;
      unsigned dv0 = nt->kind_drop_ver;
      unsigned jv0[LOWER_SITE_MAX_KINDS];
      for (int k = 0; k < bnk; k++) jv0[k] = nt_kind_join_ver(nt, ks[k]);
      int restarted = 0;
      for (int i = 0; i < total; i++) {
        int id = buf[i];
        if (!lower_enters(nt, w0, set0, id)) continue;
        if (is_stmt) {
          int body = class_def_body(nt, id);
          if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
          int sn = 0;
          const int *sv = nt_arr(nt, body, "body", &sn);
          if (sn <= 0) continue;
          int *st = sp_xmalloc(sizeof(int) * (size_t)sn);
          memcpy(st, sv, sizeof(int) * (size_t)sn);
          int owner_ok = 1;
          for (int si = 0; si < sn && owner_ok; si++) {
            for (int a = 0; a < nactive; a++) {
              if (!lower_enters(nt, w0, set0, id) || class_def_body(nt, id) != body) { owner_ok = 0; break; }
              lc->owner = id;
              lc->body = body;
              total_rewrote += lower_batch_visit(c, lc, &slots[a], st[si]);
            }
          }
          free(st);
        }
        else {
          for (int a = 0; a < nactive; a++) {
            if (!lower_enters(nt, w0, set0, id)) break;
            total_rewrote += lower_batch_visit(c, lc, &slots[a], id);
          }
        }
        int joined = nt->kind_drop_ver != dv0;
        for (int k = 0; !joined && k < bnk; k++)
          if (nt_kind_join_ver(nt, ks[k]) != jv0[k]) joined = 1;
        if (joined) { cur = id + 1; restarted = 1; break; }
      }
      if (!restarted) break;
    }
    free(hbuf);
    comp_grow_node_arrays(c);
    for (int a = 0; a < nactive; a++) { free(slots[a].ids); free(slots[a].aliases); }
    lower_scratch_reset(lc);
  }
  if (lc->check) {
    for (int i = 0; i < nrows; i++) {
      int row = rows[i];
      nt_set_pass(nt, lowerings[row].name);
      lower_check_left(c, lc, row, "after its run");
      lower_check_again(c, lc, row);
    }
  }
  nt_set_pass(nt, was_pass);
  return total_rewrote;
}

static void lower_release(LowerCtx *lc) {
  lc->span = NULL;
  lower_scratch_reset(lc);
  free(lc->parent);
  sp_bits_free(&lc->splice_scopes);
  free(lc->later);
}

/* ---- spans ---- */

typedef struct LowerSpan {
  int owner, body;      /* the frame: the body the statements stand in, and its owner */
  int *stmts;           /* the current roots of the spliced statements */
  const int *scopes;    /* per statement, the node that names its scope: one per splice */
  int nstmts;
  int *nodes;           /* their nodes, ascending */
  int nnodes;
  int count0;           /* the count when the span was handed over: the rows' own nodes are past it */
} LowerSpan;

/* Later rows enter a splice through its statement roots. Keep the scope
   identity, but follow a replacement in the body being spliced. The live
   position may differ from the span index after other statements grew. */
void lower_replace_stmt(NodeTable *nt, LowerCtx *lc, int at, int replacement) {
  nt_arr_replace(nt, lc->body, "body", at, replacement);
  LowerSpan *s = lc->span;
  if (s && s->body == lc->body && s->owner == lc->owner)
    s->stmts[lc->stmt_index] = replacement;
}

/* The nodes of the subtrees at stmts, ascending: a walk of the span alone */
static void lower_span_collect(NodeTable *nt, LowerSpan *s) {
  s->nodes = nt_subtree_ids(nt, s->stmts, s->nstmts, &s->nnodes);
  qsort(s->nodes, (size_t)s->nnodes, sizeof(int), sp_int_cmp);
}

/* A row that visits a span's owner, in a span of the walk's: left to
   lower_settle, which visits each owner once for all the spans of its body
   (the walk splices one call at a time, and the visit takes the whole
   body). A pair already noted for the row's last owner is not noted again. */
static void lower_later(LowerCtx *lc, int row, int owner) {
  int k = lc->nlater - 1;
  while (k >= 0 && lc->later[2 * k] != row) k--;
  if (k >= 0 && lc->later[2 * k + 1] == owner) return;
  if (lc->nlater == lc->clater) {
    lc->clater = lc->clater ? lc->clater * 2 : 16;
    lc->later = sp_xrealloc(lc->later, sizeof(int) * 2 * (size_t)lc->clater);
  }
  lc->later[2 * lc->nlater] = row;
  lc->later[2 * lc->nlater++ + 1] = owner;
}

/* A row's sites in the span: the frame's owner where the row enters at its
   kind (only the spliced statements, for a row that enters at statements;
   each splice's, as a scope of its own, for a row that names a scope's
   locals), then the span's nodes and the ones the rows appended for it,
   ascending */
static int lower_span_sites(Compiler *c, LowerCtx *lc, const Lowering *w) {
  const NodeTable *nt = c->nt;
  const LowerSpan *s = lc->span;
  const KindSet *set = &lower_kset[w - lowerings];
  int n = 0;
  if (s->owner >= 0 && lower_enters(nt, w, set, s->owner)) {
    if (w->flags & LF_STMT) n += lower_stmts(c, lc, w, s->owner, s->body, s->stmts, s->nstmts, 0, NULL);
    else if (w->flags & LF_SCOPE)
      for (int i = 0, j; i < s->nstmts; i = j) {
        for (j = i + 1; j < s->nstmts && s->scopes[j] == s->scopes[i]; j++) {}
        n += lower_scope(c, lc, w, s->owner, s->scopes[i], s->stmts + i, j - i, 0, NULL);
      }
    else if (lc->span_now) lower_later(lc, (int)(w - lowerings), s->owner);
    else n += lower_site(c, lc, w, s->owner, 0, NULL);
  }
  if (s->body >= 0 && kind_set_has(set, nt_kind(nt, s->body)))
    n += lower_site(c, lc, w, s->body, 0, NULL);
  for (int i = 0; i < s->nnodes; i++)
    if (s->nodes[i] < lc->n0 && lower_enters(nt, w, set, s->nodes[i])) n += lower_site(c, lc, w, s->nodes[i], 0, NULL);
  for (int id = s->count0; id < lc->n0; id++)
    if (lower_enters(nt, w, set, id)) n += lower_site(c, lc, w, id, 0, NULL);
  return n;
}

static void lower_span_kinds_build(const NodeTable *nt, const LowerSpan *s, KindSet *out) {
  memset(out, 0, sizeof *out);
  if (s->owner >= 0) kind_set_add(out, nt_kind(nt, s->owner));
  if (s->body >= 0) kind_set_add(out, nt_kind(nt, s->body));
  for (int i = 0; i < s->nnodes; i++) kind_set_add(out, nt_kind(nt, s->nodes[i]));
  for (int id = s->count0; id < nt->count; id++) kind_set_add(out, nt_kind(nt, id));
}

/* Statements stmts[0..n), which a step has put into `body` (owner's), lowered
   by every row that has run, in the order of the table; scopes[i] names the
   scope of stmts[i], the same node for the statements of one splice. A
   whole-program row is left to lower_settle. The nodes the rows rewrote. */
int lower_span(Compiler *c, LowerCtx *lc, int owner, int body, int *stmts, const int *scopes, int n) {
  NodeTable *nt = (NodeTable *)c->nt;
  int any = 0;
  for (int row = 0; row < LW__COUNT && !any; row++) any = lc->ran[row];
  if (!any || n <= 0) return 0;
  if (!lc->span_step) {   /* the step's first span: its rows ask the program afresh */
    lower_scratch_reset(lc);
    for (int row = 0; row < LW__COUNT; row++) memcpy(lc->span_memo[row], lc->prog_memo, sizeof lc->prog_memo);
    lc->span_step = 1;
  }
  LowerSpan s = { owner, body, stmts, scopes, n, NULL, 0, nt->count };
  lower_span_collect(nt, &s);
  KindSet span_kinds;
  lower_span_kinds_build(nt, &s, &span_kinds);
  int span_scanned = nt->count;
  unsigned kver = nt->kind_retype_ver;
  lc->span = &s;
  int rewrote = 0;
  for (int row = 0; row < LW__COUNT; row++) {
    if (!lc->ran[row]) continue;
    const Lowering *w = &lowerings[row];
    if (w->flags & LF_PROGRAM) { lc->settle[row] = 1; continue; }
    int hits = kind_set_intersects(&span_kinds, &lower_kset[row]) ||
               ((w->flags & LF_FRAMES) && kind_set_intersects(&span_kinds, &lower_frame_kset));
    /* Even without sites, a splice can turn a closed gate into a request
       to run the row over the whole program at lower_settle. */
    if (!hits && !(w->gate && lc->gate_no[row])) continue;
    const char *was = nt_set_pass(nt, w->name);
    memcpy(lc->prog_memo, lc->span_memo[row], sizeof lc->prog_memo);
    int r = 0;
    if (hits) r = lower_pass(c, lc, w);
    else {
      lc->n0 = nt->count;
      lower_scratch_reset(lc);
      (void)lower_span_gate(c, lc, w);
    }
    memcpy(lc->span_memo[row], lc->prog_memo, sizeof lc->prog_memo);
    lc->rewrote[row] += r;
    rewrote += r;
    nt_set_pass(nt, was);
    if (nt->kind_retype_ver != kver) {
      lower_span_kinds_build(nt, &s, &span_kinds);
      span_scanned = nt->count;
      kver = nt->kind_retype_ver;
    }
    else if (nt->count > span_scanned) {
      for (int id = span_scanned; id < nt->count; id++) kind_set_add(&span_kinds, nt_kind(nt, id));
      span_scanned = nt->count;
    }
  }
  lc->span = NULL;
  lc->ids = NULL;
  lc->nids = 0;
  free(s.nodes);
  return rewrote;
}

/* The end of a step that lowered spans: each row they left runs once more
   over the program, in the order of the table, and the answers the spans
   kept are dropped. A row left an owner of the walk's spans visits it once
   (lower_later). */
void lower_settle(Compiler *c, LowerCtx *lc) {
  if (!lc->span_step) return;
  NodeTable *nt = (NodeTable *)c->nt;
  lc->span_step = 0;
  lc->span_now = 0;
  lower_scratch_reset(lc);
  for (int row = 0; row < LW__COUNT; row++) {
    free(lc->span_ids[row]);
    lc->span_ids[row] = NULL;
    lc->span_gate[row] = 0;
  }
  for (int row = 0; row < LW__COUNT; row++) {
    for (int k = 0; k < lc->nlater; k++) {
      if (lc->later[2 * k] != row) continue;
      const char *was = nt_set_pass(nt, lowerings[row].name);
      lc->n0 = nt->count;
      lower_scratch_reset(lc);
      lc->rewrote[row] += lower_site(c, lc, &lowerings[row], lc->later[2 * k + 1], 0, NULL);
      comp_grow_node_arrays(c);
      nt_set_pass(nt, was);
    }
    if (!lc->settle[row]) continue;
    lc->settle[row] = 0;
    lower_run(c, lc, row);
  }
  free(lc->later);
  lc->later = NULL;
  lc->nlater = lc->clater = 0;
}

int lower_row_once(Compiler *c, int row) {
  LowerCtx lc;
  lower_begin(c, &lc);
  lc.check = 0;   /* the check is of the stage's run */
  int rewrote = lower_run(c, &lc, row);
  lower_release(&lc);
  return rewrote;
}

/* One row's visit at one node, after the stage: a pass that makes the row's
   shape at a node it rewrites asks the row there, not over the program
   (desugar_public_send_recv retargets `r.send(:max, n) { }` to the max(n)
   desugar_enum_chain_shapes lowers). Answers whether the table changed.
   The stage runs before the scopes are made, and this after: the nodes the
   visit makes take the node's scope, and a local one of them writes is
   declared there (max(n) { cmp } holds its count in a local of its own). */
int lower_row_visit_at(Compiler *c, int row, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  const Lowering *w = &lowerings[row];
  LowerCtx lc;
  lower_begin(c, &lc);
  lc.check = 0;
  int base = nt->count;
  lc.n0 = base;
  comp_grow_node_arrays(c);
  int sc = c->nscope[id];
  unsigned long edits = nt->edits;
  const char *was = nt_set_pass(nt, w->name);
  w->visit(c, &lc, id);
  comp_stamp_new_scope(c, base, sc);
  if (sc >= 0 && sc < c->nscopes)
    for (int j = base; j < nt->count; j++)
      if (nt_kind(nt, j) == NK_LocalVariableWriteNode && nt_str(nt, j, "name"))
        scope_local_intern(&c->scopes[sc], nt_str(nt, j, "name"));
  nt_set_pass(nt, was);
  lower_release(&lc);
  return nt->edits != edits;
}

/* The end of the stage: every row's shape, then the rows once more in the
   order of the table. */
static void lower_check_end(Compiler *c, LowerCtx *lc) {
  const NodeTable *nt = c->nt;
  for (int row = 0; row < LW__COUNT; row++) lower_check_left(c, lc, row, "at the end of the stage");
  for (int row = 0; row < LW__COUNT; row++) {
    unsigned long long h = nt_content_hash(nt);
    int n = nt->count;
    int again = lower_pass(c, lc, &lowerings[row]);
    if (nt_content_hash(nt) == h) continue;
    char what[200];
    snprintf(what, sizeof what, "run once more after the stage it rewrote %d node(s) and changed the table (%d -> %d nodes)",
             again, n, nt->count);
    lower_say(lc, lowerings[row].name, what);
  }
  fprintf(stderr, "spinel: lower check: %d rows, %d finding(s); rewrote:", LW__COUNT, lc->findings);
  for (int row = 0; row < LW__COUNT; row++)
    if (lc->rewrote[row] > 0) fprintf(stderr, " %s(%d)", lowerings[row].name, lc->rewrote[row]);
  fprintf(stderr, "\n");
}

void lower_finish(Compiler *c, LowerCtx *lc) {
  if (lc->check) {
    lower_check_end(c, lc);
    exit(0);
  }
  lower_release(lc);
}
