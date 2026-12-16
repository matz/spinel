/* builtin_names.h -- families of builtin method, class, and global names,
   plus numeric literal tags, that the compiler asks about in many places:
   `[] () call`, `is_a? kind_of? instance_of?`,
   ... Each predicate answers whether a name is one of its family; the
   family's names are listed once, in builtin_names.c, where every site that
   spelled the chain out now asks. A predicate compares the name with each of
   its family in turn, as the chains did (sp_streq counts the work).
   Near-families (a set one name larger or smaller) are
   different questions and keep their own spelling. */
#ifndef SPINEL_BUILTIN_NAMES_H
#define SPINEL_BUILTIN_NAMES_H

#include <stddef.h>
#include "types.h"

int is_zip_name(const char *n);       /* zip: tuple-yielding iteration */
int is_dig_name(const char *n);       /* dig: a path through containers */
extern const char *const class_ivar_accessor_fmt[4];   /* the name of each kind of a class ivar accessor, `%s` its ivar */
int is_class_ivar_accessor_name(const char *n);   /* __spinel_civget_x and its kin */
int is_call_alias(const char *n);     /* call () []: a Proc/Method's invocation */
int is_method_invoke(const char *n);  /* call () [] ===: Method invocation */
int is_bind_call(const char *n);  /* bind_call: an UnboundMethod bound and called in one */
int is_bind_name(const char *n);  /* bind: an UnboundMethod's Method bound to its argument */
int is_kind_query(const char *n);     /* is_a? kind_of? instance_of? */
int is_instance_of_query(const char *n);   /* instance_of? */
int is_case_eq(const char *n);        /* === */
int is_round_family(const char *n);   /* round ceil floor truncate */
int is_push_alias(const char *n);     /* push << append */
int fresh_array_builtin_name(const char *nm);   /* map sort split divmod ...: a new Array where it answers one */
int is_bit_op(const char *n);         /* & | ^ */
int is_basic_arith(const char *n);    /* + - * / (is_arith_op adds % and **) */
int is_int_arith_op(const char *n);   /* + - * / %: an Integer's arithmetic that answers an Integer */
int is_add_sub_mul(const char *n);    /* + - * */
int is_int_bit_op(const char *n);     /* & | ^ << >>: Integer's bitwise operators */
int is_embedding_builtin(const char *nm); /* Array Hash String Time Range: subclass instances embed the builtin */
int is_class_name_name(const char *n);   /* name */
int is_inspect_name(const char *n);       /* inspect */
int is_object_class_name(const char *n);   /* Object alone: the top level's constants */
int is_object_root(const char *n);    /* Object Kernel BasicObject: the classes every object has */
int is_send_family(const char *n);    /* send __send__ public_send */
extern const char *const send_family_names[];   /* the names is_send_family answers, NULL-terminated */
extern const char *const method_object_maker_names[];   /* the names is_method_object_maker answers, NULL-terminated */
const char *method_defined_name_at(int i);   /* method_defined? and its public_/private_/protected_ forms, NULL past the last */
const char *method_list_name_at(int i);   /* the lists a class answers of its instances' methods (the instance-method lists, then methods and its prefixed forms), NULL past the last */
const char *singleton_list_name_at(int i);   /* the lists an object answers of its own methods (singleton_methods, methods and its prefixed forms), NULL past the last */
int is_public_send(const char *n);    /* public_send, which enforces visibility */
extern const char *const dyn_ivar_set_names[]; /* send __send__ public_send instance_variable_set: may set an ivar by a name they are handed, NULL-terminated */
int is_dyn_ivar_set_name(const char *n); /* a name in dyn_ivar_set_names */
int builtin_name_takes_keywords(const char *n);   /* a builtin of the name takes keywords in CRuby (clone, round, lines ...) */
/* Does a CRuby fact of a method of `feature` hold for this program: a core
   method's (feature NULL) always, a library's (io/console) where the
   program writes the require. The default require mode provides a
   library's methods without the require, but CRuby has no such method
   there: its counts and keyword facts (BAL, BALC, BALK) and its op rows'
   keyword answer do not apply, and the call answers as an unknown method's. */
int builtin_library_fact_holds(const char *feature);
/* Is a keyword hash one more positional of cls's builtin method `name` (its
   class method where cside), as CRuby counts a method that takes no
   keywords: 1; 0 where the method takes keywords; 2 where it takes the one
   keyword builtin_kw_taken names and counts a hash with any other key as
   a positional; -1 where no fact says. A library's method has its fact
   where the program requires the library (io/console's IO#winsize: 1). */
int builtin_kw_positional(const char *cls, const char *name, int cside);
/* The one keyword that method takes where its keyword fact is 2 (`cause`
   for Kernel.raise, Kernel.fail and Fiber#raise); NULL otherwise. */
const char *builtin_kw_taken(const char *cls, const char *name, int cside);
/* The keyword every builtin named `name` that takes one that way takes,
   where `npos` positionals reach the most one of them takes (from there a
   hash with another key is one more refused argument, which CRuby's message
   counts); NULL where none does, two take different ones, or npos is below
   every such maximum. */
const char *builtin_name_kw_taken(const char *name, int npos);
/* Does some builtin of the name take no keywords: an op row or class-side
   row without BOPF_KEYWORDS, a fixed Method#arity, the facts' BAK or BACK,
   or a BALK of a library the program requires.
   The `**` split's gate. */
int builtin_name_kwless(const char *name);
/* What a builtin method does with a block, as CRuby 4.0 was seen to (builtin_arity.inc's class-side rows):
   unproved (no row, or the probe could not tell), ignores it (and warns), runs it during the call (with self
   rebound, class_eval-style), or keeps it (the answer reaches it). */
typedef enum { BU_UNPROVED, BU_IGNORES, BU_IGNORES_WARNS, BU_RUNS, BU_RUNS_SELF, BU_KEEPS } BlockUse;
/* The minimum of a class-side row that records only the block use of a method taking any count (Dir.[]): the
   readers of counts, and of the names a class answers, skip it */
enum { SP_ARITY_BLOCK_ONLY = -2 };
/* Accepted positional counts projected from builtin_arity.inc (builtin_names.c); a class-side row's block use,
   and for BU_RUNS the values a step yields (-1: they differ) and the first one's class (NULL: it differs). */
typedef struct {
  const char *cls;
  const char *m;
  int min;
  int max;
  const char *lo_exp;
  const char *hi_exp;
  int blk_min;
  int blk_max;
  const char *blk_lo_exp;
  const char *blk_hi_exp;
  BlockUse blk_use;
  int blk_nyield;
  const char *blk_ycls;
  const char *feature;
} SpAritySpec;
int builtin_method_arity(const char *cls, const char *m, int *out);
int builtin_method_known(const char *cls, const char *m);
int builtin_method_known_any(const char *m);
int builtin_method_fixed_any(const char *m);
const char *builtin_method_params(const char *owner, const char *m, int *in_c);
int builtin_class_arity_spec(const char *cls, const char *m, int *min, int *max,
                             const char **lo_exp, const char **hi_exp);
int builtin_class_arity_spec_blk(const char *cls, const char *m, int *min, int *max,
                                 const char **lo_exp, const char **hi_exp);
int builtin_class_arity_unproved(const char *cls, const char *m);
int builtin_counts_when_walked(const char *cls, const char *m);
int builtin_splat_forward_bounded(const char *m, int cap);
int builtin_name_arity_span(const char *name, int with_block, int *lo, int *hi);
int builtin_recv_arity_span(const char *name, int *lo, int *hi);
int builtin_recv_owner_classes(const char *name, const char **out, int cap);
int builtin_method_names(const char *cls, const char **out, int cap);
int builtin_cmethod_known(const char *cls, const char *name);
int builtin_cmethod_takes_argc(const char *cls, const char *name, int argc);
int builtin_cmethod_known_any(const char *name);
int builtin_cmethod_name_any(const char *name);
int builtin_cmethod_span(const char *cls, const char *name, int *lo, int *hi);
/* The class-side row (builtin_arity.inc) of builtin class cls's own class method `name`, found on its singleton
   chain as CRuby looks it up (File.foreach is IO's), of the core or a library the program has: NULL for none. */
const SpAritySpec *builtin_cmethod_row(const char *cls, const char *name);
/* What that method does with a block, as its row says: BU_UNPROVED where there is no row, or the probe could not
   tell. For BU_RUNS, *nyield the values a step yields (-1: they differ) and *ycls the first one's class (NULL: it
   differs); either may be NULL. */
BlockUse builtin_cmethod_block_use(const char *cls, const char *name, int *nyield, const char **ycls);
int builtin_kernel_fn_span(const char *name, int with_block, int *lo, int *hi);
int builtin_super_cmethod_known(const char *cls, const char *name);
void builtin_cmethod_each(const char *cls, void (*fn)(void *, const char *), void *ud);
int builtin_io_method_known(const char *m);
int builtin_stat_method_known(const char *m);
const SpAritySpec *builtin_arity_spec_find(const char *cls, const char *name, int cside, int every_lib);
int builtin_arity_spec_row(const char *cls, const char *name, int cside,
                           int with_block, int argc, char *exp, size_t n);
const char *builtin_arity_expected(const char *cls, const char *name, int with_block, int argc,
                                   char *exp, size_t n);
int builtin_arity_admits(const char *cls, const char *name, int argc);
int builtin_arity_tables_agree(void);
int is_method_name_reflection(const char *n); /* send family, method public_method instance_method define_method define_singleton_method alias_method singleton_method respond_to? method_defined? */
int is_code_eval_name(const char *n);  /* eval class_eval module_eval instance_eval: given its code as a String */
int is_symbol_conversion(const char *n); /* to_sym intern: a Symbol made of a value */
int is_builtin_helper_name(const char *n); /* __x but not __x__: a builtins/ file's own helper */
int is_compiler_call_name(const char *n);  /* a desugar's own call: a helper's name or ORPHANED_CALL_NAME */
int is_opaque_reaching_call(const char *n); /* send family, call, new, lambda/proc, freeze, eval, instance_/class_/module_*, *method* */
int is_async_code_entry(const char *recv, const char *n); /* Thread.new/start/fork, Fiber.new, trap, Signal.trap */
int is_at_exit_name(const char *n);   /* at_exit: its block runs once the load phase is over, when the program exits */
int is_deferred_block_call(const char *recv, const char *n); /* proc, Proc.new, define_method, at_exit, Enumerator.new, ...: the block runs later */
int is_name_reader(const char *n);    /* name to_s inspect: a Class's or Module's name */
int is_plain_builtin_reader(const char *n); /* name: every builtin with it reads a value */
int is_tap_alias(const char *n);      /* tap then yield_self */
int is_tap_name(const char *n);       /* tap */
int is_quantifier(const char *n);     /* all? any? none? one? */
int is_name_error_class(const char *n);   /* NameError NoMethodError: .new(msg, name, ...) */
int is_no_method_error_class(const char *n);   /* NoMethodError: .new(msg, name, args, ...) */
int is_set_op(const char *n);         /* & intersection | union - difference */
int is_combination_family(const char *n);  /* combination permutation repeated_combination repeated_permutation */
/* the visibility word a call names: module_function first, so that a
   method visibility is `visibility_of_name(n) > BVIS_MODULE_FUNCTION` */
enum { BVIS_MODULE_FUNCTION = 1, BVIS_PUBLIC, BVIS_PRIVATE, BVIS_PROTECTED };
int visibility_of_name(const char *n);    /* module_function public private protected: BVIS_*, else 0 */
int is_select_bang(const char *n);    /* select! filter! keep_if reject! delete_if: the in-place filters */
int is_each_name(const char *n); /* each */
int is_each_entry(const char *n); /* each_entry */
int is_find_index(const char *n); /* find_index */
int is_range_member_walk(const char *n); /* each each_entry step: a Range's block walks of its members */
int is_stop_walk(const char *n); /* find detect take_while find_index each_with_index any? all? none? one?: walks that stop at the block's answer */
int is_each_walk(const char *n);      /* each each_entry reverse_each */
int is_index_query(const char *n);    /* find_index index rindex */
int is_itself_name(const char *n);    /* itself */
int is_each_char_name(const char *n);  /* each_char */
int is_run_grouping(const char *n);   /* chunk_while slice_when slice_before slice_after chunk */
int is_self_copy(const char *n);      /* freeze dup clone itself: the receiver, or a copy of it */
int is_step_call(const char *n);       /* step: Numeric#step and Range#step */
int is_int_step(const char *n);       /* times upto downto: Integer's counting iterators */
int is_equality_name(const char *n);  /* equal? eql? == */
int is_bits_query(const char *n);     /* allbits? anybits? nobits? */
int is_count_alias(const char *n);    /* length size count */
int is_class_eval_family(const char *n);  /* class_eval module_eval class_exec module_exec */
int is_class_exec_name(const char *n);    /* class_exec module_exec */
int is_class_eval_text_name(const char *n);  /* class_eval module_eval: run a String as the body's code */
int is_eval_frame_reader(const char *n);  /* eval and exec forms, binding, __dir__: read an eval's frame */
int is_eval_exec_family(const char *n);   /* class/module/instance eval and exec */
int is_key_query(const char *n);      /* key? has_key? include? member?: Hash/ENV membership aliases */
int is_receiver_conversion(const char *n); /* to_s to_str itself: conversions a String answers with itself */
int is_rebinding_reach_call(const char *n); /* call () send instance_variable_set instance_eval yield...: code the walk cannot see */
int is_to_s_name(const char *n);
int is_message_name(const char *n);
int is_range_membership(const char *n); /* cover? include? member? ===: Range membership predicates */
int is_each_walk_or_with_index(const char *n); /* each each_entry reverse_each each_with_index */
int is_call_or_yield(const char *n);  /* call () [] yield: is_call_alias's names and yield */
int is_proc_invoke(const char *n);    /* call () [] yield ===: every name that invokes a Proc */
int is_quantifier_or_count(const char *n);  /* all? any? none? one? count: is_quantifier's names and count */
int is_array_self_mutator0(const char *n);   /* push append unshift: a bare call answering the Array itself */
int is_push_unshift(const char *n);   /* << push append unshift: is_push_alias's names and unshift */
int is_load_path_write(const char *n); /* << push append unshift prepend concat: the calls that add to $LOAD_PATH */
int is_poly_object_surface_name(const char *n); /* hash object_id __id__ instance_variables: a boxed receiver's call is emitted as Object's builtin, whatever a reopened builtin defines */
int is_identity_query(const char *n); /* equal? object_id __id__ frozen?: tells an object from its copy */
int is_string_boxed_reader(const char *n);
int string_boxed_reader_arity(const char *n);
int is_len_alias(const char *n);      /* length size */
int is_length_spelling(const char *n); /* size count empty? */
int is_difference_spelling(const char *n); /* difference */
int is_str_each_iter(const char *n);  /* each_char each_line each_byte each_codepoint: String's element iterators */
int is_str_line_method(const char *name); /* String's lines and each_line */
int is_freeze_name(const char *n);    /* freeze */
int is_str_string_yield(const char *n); /* each_char each_line upto chars lines split scrub: String methods whose block takes a String */
int is_unpack_name(const char *n); /* unpack: a String decoded into values, which a block takes one by one */
int is_catch_name(const char *n); /* catch: a tagged non-local jump target */
int is_throw_name(const char *n); /* throw: a tagged non-local jump */
int is_exit_name(const char *n); /* exit exit!: ends the program, by a SystemExit or at once */
int is_abort_name(const char *n); /* abort: ends the program with a message, by a SystemExit */
int is_fork_name(const char *n); /* fork: a child process */
int is_sleep_name(const char *n); /* sleep: Kernel's pause, a Kernel module function */
int is_select_name(const char *n); /* select: Kernel's private IO.select */
int is_warn_name(const char *n); /* warn: a message to $stderr */
int is_caller_name(const char *n); /* caller: the call stack as Strings */
int is_caller_locations_name(const char *n); /* caller_locations: the call stack as locations */
int is_system_name(const char *n); /* system: a command in a subshell */
int is_trap_name(const char *n); /* trap: a signal handler */
int is_kernel_conversion_name(const char *n); /* Integer Float String Array Hash Rational Complex: Kernel's conversion functions */
int is_diverging_call(const char *n); /* raise fail throw exit exit! abort: a Kernel call that never returns */
int is_block_loop_method(const char *n); /* times each upto downto step loop each_with_index: a block run an unbounded number of times */
int is_block_value_dropped_iter(const char *n); /* the above, each_entry reverse_each each_slice each_cons each_char each_line each_byte each_codepoint each_key each_value each_pair each_with_object: a builtin iterator that answers its receiver, a memo or nil, never its block's value */

int is_each_window(const char *n); /* each_cons each_slice: consecutive or disjoint element windows */
int is_sum_name(const char *n);
int is_reduce_alias(const char *n); /* inject reduce: Enumerable reduction aliases */
/* priority stop? wakeup run (no argument), name= report_on_exception= abort_on_exception= priority= (one):
   the Thread methods a boxed receiver calls through sp_poly_thread_*, the helper's name or NULL */
const char *boxed_thread_method_fn(const char *n, int argc);
int is_minmax_query(const char *n); /* min max: extrema queries */
int is_minmax_pair(const char *n); /* minmax: both extrema in one answer */
int is_endpoint_query(const char *n); /* first last: collection or Range endpoints */
int is_endpoint_first(const char *n); /* first: the endpoint at the front (element 0) */
int is_map_alias(const char *n); /* map collect: Enumerable transformation aliases */
int is_instance_eval_family(const char *n); /* instance_eval instance_exec */
int is_reflective_access(const char *n); /* instance_variable_get/set, class_variable_get/set, const_get/set, remove_* */
int is_unspelled_ivar_writer(const char *n); /* instance_variable_set, instance_eval/exec, define_singleton_method, Marshal, YAML, Psych */
int is_object_reach_reflection(const char *n); /* the ivar reflections, sends and method lookups, instance_eval/exec, to_enum, method */
int is_name_checked_call(const char *n); /* CRuby's answer turns on the name given: a NameError for one not allowed or not there */
int is_reflective_listing(const char *n); /* instance_variables class_variables constants */
int is_local_reflection(const char *n); /* eval binding local_variable_get/set local_variables */
int is_block_given_name(const char *n); /* block_given? */
int is_find_alias(const char *n); /* find detect: Enumerable search aliases */

int is_text_conversion(const char *n); /* inspect to_s */
int is_slice_alias(const char *n); /* [] slice */
int is_seq_index_call(const char *n); /* [] []= slice slice! byteslice: an Array or String index */
int is_shift_op(const char *n); /* << >> */
int is_hash_merge_bang(const char *n); /* merge! update */
int is_membership_alias(const char *n); /* include? member? */
int is_each_gen_reader(const char *n);  /* each_slice each_cons each_with_index find_index */
int is_eql_or_equal(const char *n); /* eql? equal? */
int is_equal_name(const char *n);   /* equal? */
int is_eqeq_name(const char *n);    /* == */
int is_substitution(const char *n); /* gsub sub */
int is_substitution_bang(const char *n); /* gsub! sub! */
int is_str_reassign_mutator(const char *n); /* prepend << concat replace delete_prefix! delete_suffix! */
int is_element_at_alias(const char *n); /* [] at */
int is_uniq_family(const char *n); /* uniq uniq! */
int is_map_bang_alias(const char *n); /* collect! map! */
int is_each_or_pair(const char *n); /* each each_pair */
int is_proc_constructor(const char *n); /* lambda proc */
int is_lambda_constructor(const char *n); /* lambda */

int is_inspect_print(const char *n); /* p pp */
int is_then_alias(const char *n); /* then yield_self */
int is_intersection_alias(const char *n); /* & intersection */
int is_add_sub(const char *n); /* + - */
int is_store_alias(const char *n); /* []= store */
int is_hash_default_setter(const char *n); /* default= */
int is_pop_shift(const char *n); /* pop shift */
int is_prepend_alias(const char *n); /* prepend unshift */
int is_text_print(const char *n); /* print puts */
int is_printf_name(const char *n); /* printf: formats its operands, then writes them */
int is_union_alias(const char *n); /* union | */
int is_eq_or_ne(const char *n); /* != == */
int is_size_or_count(const char *n); /* count size */
int is_bounded_int_step(const char *n); /* downto upto */
int is_upto_name(const char *n);      /* upto */

int is_indexed_each(const char *n); /* each_index each_with_index */
int is_to_array_alias(const char *n); /* entries to_a */
int is_match_p_name(const char *n);   /* match? */
int is_record_class_builder(const char *recv, const char *meth); /* Struct.new, Data.define */
int is_data_class_builder(const char *recv, const char *meth);   /* Data.define */
int is_record_class_cmethod(const char *n, int data); /* new [] members inspect keyword_init? (not on a Data class) */
int is_record_class_cmethod_with_args(const char *n); /* new [] */
int is_record_block_self_cmethod(const char *n); /* members keyword_init? */
int is_class_new(const char *recv, const char *meth); /* Class.new */
int is_module_new(const char *recv, const char *meth); /* Module.new */
int is_class_builder(const char *recv, const char *meth); /* Struct.new, Data.define, Class.new, Module.new */
int is_value_constructor(const char *recv, const char *meth); /* Hash.new, Array.new, String.new, Object.new */
int is_array_new(const char *recv, const char *meth); /* Array.new */
int is_array_class_name(const char *n); /* Array */
int is_string_index(const char *n); /* index rindex */
int is_rindex_name(const char *n);  /* rindex */
int is_modulo_alias(const char *n); /* % modulo */
int is_append_concat(const char *n); /* << concat */
int is_socket_address(const char *n); /* addr peeraddr */
int is_socket_send_argc(int argc); /* send(mesg, flags[, dest_sockaddr | host, port]) */
int is_attr_writer_family(const char *n); /* attr_accessor attr_writer */
int is_take_drop(const char *n); /* drop take */
int is_byte_codepoint_each(const char *n); /* each_byte each_codepoint */
int is_with_index_alias(const char *n); /* each_with_index with_index */
int is_freeze_family(const char *n); /* freeze frozen? */
int is_bivar_access(const char *n);  /* __bivar_get __bivar_set __bivar_defined */
int is_ivar_reflection_name(const char *n); /* instance_variable_get/set/defined?, instance_variables, remove_instance_variable */
int is_object_copy(const char *n);   /* dup clone */
int is_ivar_set_name(const char *n); /* instance_variable_set */
int is_marshal_dump(const char *recv, const char *meth); /* Marshal.dump */
int is_marshal_load(const char *recv, const char *meth); /* Marshal.load */
int is_marshal_load_hook(const char *n, int cmethod); /* marshal_load (instance), _load (class method): what rebuilds an object from a stream */
int is_object_loader(const char *recv, const char *meth, int argc); /* Marshal.load/restore, YAML/Psych.load family, JSON.load, JSON.parse with options, ObjectSpace._id2ref */
int is_method_bind_name(const char *n); /* bind bind_call */
int is_source_location_name(const char *n); /* source_location */
int is_timeout_call(const char *recv, const char *meth); /* Timeout.timeout(sec, klass) */
int is_exception_ctor_name(const char *n); /* exception */
int class_object_universal_method(const char *n); /* Class's public instance methods beyond Object's: new superclass ancestors attr ... */
const char *class_object_universal_name(int i); /* ...the i-th of them, NULL past the last */
int class_only_method(const char *n); /* new allocate attached_object subclasses superclass: not a module object's */
int class_object_private_method(const char *n, int is_module); /* Class's or Module's private ones beyond Object's: included private ... */
int class_object_answers_builtin(const char *n, int is_module); /* one of the two a class (module) object answers */
int class_object_builtin_responds(const char *n, int is_module, int exc, int record); /* ...to respond_to?, with exception and a record class's own */
int is_enumerator_maker(const char *n); /* to_enum enum_for */
int is_allocate_name(const char *n); /* allocate */
int is_ivar_remove_name(const char *n); /* remove_instance_variable */
int is_ivar_list_name(const char *n); /* instance_variables */
int is_format_call_name(const char *n); /* format sprintf printf: formats its operands, %p among them (String#% too: is_mod_operator on a String receiver) */
int is_ivar_presence_read(const char *n); /* instance_variables instance_variable_defined? remove_instance_variable inspect p pp */
int is_bivar_keyed_class(const char *n);  /* Array Hash Random */
int is_string_class_name(const char *n);   /* String */
const char *handle_attr_store(const char *n, int write); /* Thread Fiber: thread_variable_get/_set, __storage_get/_set */
int is_frozen_value_class(const char *n); /* Integer Float Symbol NilClass TrueClass FalseClass Range */
int is_nonblock_io(const char *n); /* read_nonblock write_nonblock */
int is_io_read(const char *n); /* read */
int is_io_sysread(const char *n);
int io_output_buffer_pos(const char *n);

int is_mul_or_pow(const char *n); /* * ** */
int is_unary_sign(const char *n); /* +@ -@ */
int is_unary_minus(const char *n); /* -@ */
int is_casecmp_predicate(const char *n);
int is_casecmp_family(const char *n); /* casecmp casecmp? */
/* String#to_i([base]), #hex, #oct: the parses promote mode reads as a
   Bignum past sp_int */
int str_int_promotes(const char *n, int argc);
int is_hash_key_value_each(const char *n); /* each_key each_value */
int is_encoding_mutator(const char *n); /* encode! force_encoding */
/* the most arguments the arms serve: force_encoding's one (two read as a
   refusal), encode!'s two encodings and its option hash */
int encoding_mutator_max_argc(const char *n);
int is_range_end_reader(const char *n); /* end last */
int is_range_end_value(const char *n); /* end last max, without a count */
int is_raise_alias(const char *n); /* fail raise */
int is_unary_plus(const char *n); /* +@ */
int is_loop_name(const char *n); /* loop */
int is_kernel_open_name(const char *n); /* open */
int is_kernel_eval_name(const char *n); /* eval */
int is_first_or_take(const char *n); /* first take */
int is_lazy_force(const char *n); /* force to_a */
int is_lazy_first(const char *n); /* first */
int is_local_time(const char *n); /* getlocal localtime */
int is_line_read(const char *n); /* gets readline */
int is_open_constructor(const char *n); /* new open */
/* Does class method cls.n, given a block, yield a handle it closes when the block ends any way (File.open,
   Dir.open)? */
int cmethod_block_closes_handle(const char *cls, const char *n);

int is_succ_alias(const char *n); /* next succ */
int is_path_reader(const char *n); /* path to_path */
int is_io_position(const char *n); /* pos tell */
int is_rewind_name(const char *n); /* rewind: an Enumerator's restart, or a stream's seek to its start */
int is_io_offset_move(const char *n); /* pos= sysseek: the descriptor-control calls (boxed_desc_control_arity) whose first argument is an offset, NUM2OFFT-converted */
int is_sort_family(const char *n); /* sort sort! */
int is_hash_transform(const char *n); /* transform_values transform_keys */
int is_fallback_block_call(const char *n); /* fetch delete fetch_values: the block is the fallback */
int is_delete_name(const char *n);       /* delete: removal by key (ENV's missing-key block answers) */
int is_io_syswrite(const char *n);
int is_io_write(const char *n); /* syswrite write */
int is_to_integer(const char *n); /* to_i to_int */
int is_match_operator(const char *n); /* !~ =~ */
int is_identifier_method_name(const char *n); /* a method name written as an identifier: no setter, operator or `[]` */
int is_binary_operator(const char *n); /* == != eql? equal? === =~ <=> < <= > >= + - * / % ** << >> & | ^ */
int is_object_receiver_handoff(const char *n); /* to_enum enum_for instance_eval instance_exec method public_method */
int is_div_or_mod(const char *n); /* % / */
int is_div_name(const char *n); /* div: the named floored quotient */
int is_divmod_name(const char *n); /* divmod: the [quotient, modulo] pair */
int is_modulo_name(const char *n); /* modulo: the named method, not the % operator */
int is_mod_operator(const char *n); /* %: the operator */
int is_add_or_mul(const char *n); /* * + */
int is_push_operator(const char *n); /* << push */
int is_eq_or_eql(const char *n); /* == eql? */
int is_element_access(const char *n); /* [] []= */
int is_index_assign(const char *n); /* []= */
int is_writer_name(const char *n); /* name= []=, not == != <= >= === */
const char *typed_array_adapter_op(const char *n); /* [] get, []= set, push: a typed array's Method adapter */
int is_fill_name(const char *n);        /* fill */

int is_current_method(const char *n); /* __callee__ __method__ */
int is_hash_constructor(const char *n); /* __hash_new_default new */
int is_struct_constructor(const char *n); /* new [] */
int is_attr_reader_family(const char *n); /* attr_accessor attr_reader */
int is_range_bound_reader(const char *n); /* begin end */
int is_directory_entries(const char *n); /* children entries */
int is_exception_full_message(const char *n); /* detailed_message full_message */
int is_each_or_index(const char *n); /* each each_with_index */
int is_with_object_alias(const char *n); /* each_with_object with_object */
int is_exist_alias(const char *n); /* exist? exists? */
int is_select_alias(const char *n); /* filter select */
int is_format_alias(const char *n); /* format sprintf */
int is_initialize_name(const char *n); /* initialize */
int is_initialize_family(const char *n); /* initialize initialize_copy */
int is_initialize_copy_name(const char *n); /* initialize_copy */
int is_initialize_hook_name(const char *n); /* initialize initialize_copy initialize_clone initialize_dup: private on every class, defined or not */

int is_iso8601_alias(const char *n); /* iso8601 xmlschema */
int is_rfc2822_alias(const char *n);   /* rfc2822 rfc822 */
int is_time_native_format(const char *n);   /* iso8601 xmlschema httpdate rfc2822 rfc822: Time#x and Time.x the runtime answers once "time" is required */
int is_time_parser_name(const char *n);   /* parse strptime and the native formats: Time's class-method parsers */
int sock_const_always(const char *n); /* Socket constants every platform defines */
int is_exception_message(const char *n); /* message to_s */
int is_socket_pair_alias(const char *n); /* pair socketpair */
int is_partition_family(const char *n); /* partition rpartition */
int is_to_rational(const char *n); /* rationalize to_r */
int is_rectangular_alias(const char *n); /* rect rectangular */
int is_numeric_conversion(const char *n); /* to_f to_i */
int is_remainder_family(const char *n); /* % modulo remainder */
int is_select_reject(const char *n); /* filter reject select */
int is_bit_set_operator(const char *n); /* & - | */
int is_find_or_take_while(const char *n); /* detect find take_while */
int is_named_set_operator(const char *n); /* difference intersection union */

int is_select_reject_bang(const char *n); /* filter! reject! select! */
int is_element_pick(const char *n); /* first last sample */
int is_extrema_family(const char *n); /* max min minmax */
int is_io_wait(const char *n); /* wait_priority wait_readable wait_writable */
int is_match_family(const char *n); /* !~ =~ match match? */
int is_integer_iteration(const char *n); /* downto step times upto */
int is_mixin_call(const char *n); /* include extend prepend */
/* The calls on a class's constant or self that answer neither the class nor
   a block of its own (comp_class_may_be_value): new allocate name to_s
   inspect === == ... respond_to? attr_* visibility. Not include, extend,
   prepend, private_constant, private_class_method and public_class_method:
   those answer their receiver. */
int is_class_compare(const char *n);         /* == != equal? eql? */
int is_eq_or_eqq_name(const char *n);        /* == != === eql? equal? */
int is_print_display_name(const char *n);    /* p pp print puts */
int is_socket_class_name(const char *n);     /* Socket TCPServer TCPSocket UDPSocket UNIXServer UNIXSocket */
int is_time_ctor_name(const char *n);        /* at gm local mktime now utc */
int is_exc_receiver_kw_class(const char *n); /* FrozenError KeyError NameError NoMethodError */
int is_send_or_method(const char *n);        /* send __send__ public_send method */
int is_class_plain_query(const char *n);
int is_class_self_answer(const char *n); /* include extend prepend private_class_method public_class_method private_constant public_constant remove_method undef_method: answer their receiver */
int is_self_rebinding_call(const char *n); /* instance_/class_/module_ eval and exec, define_singleton_method */
int is_block_self_call(const char *recv, const char *n); /* those, define_method, a class builder: the block's self is another object */
int is_class_relatives_query(const char *n); /* ancestors superclass subclasses descendants included_modules */
int is_ancestry_list_name(const char *n);     /* ancestors included_modules: the lists a class's mixins are in */
int is_class_query(const char *n); /* class */
int is_nil_query(const char *n); /* nil? */
int is_method_owner_query(const char *n); /* owner */
int is_instance_method_name(const char *n); /* instance_method public_instance_method */
int is_method_relocating_call(const char *n); /* alias_method remove_method instance_method public_instance_method */
int is_public_method_lookup(const char *n); /* public_instance_method public_method */
int is_method_object_maker(const char *n); /* method public_method singleton_method instance_method public_instance_method */
int is_bound_method_maker(const char *n);  /* method public_method: a Method of the receiver's own method */
int is_super_method_name(const char *n);   /* super_method: the Method one step up its owner's chain */
int is_unbind_name(const char *n);         /* unbind: the UnboundMethod of a Method */
/* const_get const_source_location nesting attached_object each_object eval binding */
int is_constant_or_object_reflection(const char *n);
/* is_constant_or_object_reflection, constants, __const_get__ __const_defined__: a call that reaches a
   constant by a name it computes, or an object past the reads the program's syntax shows */
int is_const_reaching_name(const char *n);
int is_const_set_name(const char *n); /* const_set */
int is_const_defined_name(const char *n); /* const_defined? */
int is_const_query_name(const char *n); /* const_get const_defined? const_source_location */
int is_constants_list_name(const char *n); /* constants */
int is_autoload_query_name(const char *n); /* autoload? */
int is_stmt_output_name(const char *n); /* puts print p */
int is_class_body_acting_name(const char *n); /* output, raise, exit and the like */
int is_definition_hook_name(const char *n); /* inherited included extended prepended method_added method_removed method_undefined their singleton forms const_added */
int is_enumerator_generator(const char *recv, const char *n); /* Enumerator.new: a generator block, whose value is thrown away */
int is_pattern_protocol_name(const char *n); /* deconstruct deconstruct_keys: what a case/in pattern calls */
int is_module_hook_name(const char *n); /* ...Class's and Module's: all but the singleton forms */
int is_basic_object_hook_name(const char *n); /* ...BasicObject's: singleton_method_added singleton_method_removed singleton_method_undefined */
int is_const_added_name(const char *n); /* const_added */
int is_method_missing_name(const char *n); /* method_missing respond_to_missing?: what a call of a name an object has no method by runs */
extern const char METHOD_MISSING_NAME[];   /* "method_missing", the name a lookup of that method asks */
int is_method_missing_method(const char *n);   /* method_missing itself, not respond_to_missing? (is_method_missing_name) */
extern const char RESPOND_TO_MISSING_NAME[];   /* "respond_to_missing?", what a Method capture asks of a name it finds no method by */
int is_respond_to_missing_method(const char *n);   /* respond_to_missing? itself */
int definition_form_hooks(const char *form, int sg, const char **out); /* the hooks a definition form fires: included and append_features for include, method_added for attr_accessor, ... (up to 2) */
int is_const_missing_name(const char *n); /* const_missing */
int is_const_table_def_name(const char *n); /* __const_get__ __const_defined__ */
int is_string_position_mutator(const char *n); /* []= clear insert setbyte slice! */
int is_array_push_family(const char *n); /* << append prepend push unshift */
int is_array_row_read(const char *n);  /* [] first last fetch each each_with_index size length empty? inspect to_s: an Array read that adds no element */
int array_answers_receiver_name(const char *n); /* << push concat sort! map! tap itself to_a to_ary ...: an Array method that answers its receiver itself */

int is_io_class_name(const char *n); /* File IO */
int is_immediate_class_name(const char *n); /* FalseClass NilClass TrueClass */
int is_object_base_name(const char *n); /* BasicObject Object */
int is_basic_object_name(const char *n); /* BasicObject alone: the root a blank slate descends from */
/* The classes a class's singleton chain ends in, which the load record
   holds by the header that reopens each (builtin_core_class_slot), are among
   these builtin rows. The list generates the builtin table and core-class
   slots in the same order; non-row slots follow in the enum. */
#include "../lib/sp_builtin_classes.h"

/* A method added to Class is a class method of every class: the top-level
   `class Class` / `Class.class_eval { }` body becomes this module, and
   register_extends extends it into every root class, whose subclasses inherit. */
#define CLASS_REOPEN_NAME "Class__reopen"

enum {
#define X(k, n, id, flags) CORE_##k,
  SP_BUILTIN_CLASSES(X)
#undef X
  CORE_STRINGIO, CORE_SET, CORE_CLASS_REOPEN,
  CORE_N
};
/* CORE_* for any builtin row or non-row slot above, -1 for any other name. */
int builtin_core_class_slot(const char *n);
int core_of_type(TyKind t);
int builtin_core_is_a(int k, int anc);   /* CORE_k is CORE_anc or has it among its ancestors in CRuby's tables; 1 for a class the tables lack */
int builtin_core_parent(int core);       /* direct builtin superclass CORE_* slot, or -1 (modules, BasicObject) */
int builtin_core_enclosing(int core);    /* enclosing builtin namespace CORE_* slot (e.g. Enumerator::Lazy -> Enumerator), or -1 */
int builtin_core_is_module(int core);    /* 1 if CORE_* is a builtin module (Kernel, Enumerable, Comparable, ...), else 0 */
int is_runtime_gvar_name(const char *n);   /* a global the runtime sets (stdout, PROGRAM_NAME, ...), by its name without the $ */
int is_numbered_param_name(const char *n);   /* `_1`..`_9`, the names a block's numbered parameters are written with */
int is_runtime_const_name(const char *n);   /* a constant the runtime defines that is no class (STDERR, ARGV, ENV, RUBY_VERSION) */
int core_reopen_calls_proc_form(int core);   /* a reopened builtin's yielding method goes through its proc form */
const char *core_class_name(int k);
int is_builtin_method_host_name(const char *n); /* Object BasicObject Kernel Comparable Enumerable Module */
int is_boolean_class_name(const char *n); /* FalseClass TrueClass */
int is_numeric_literal_tag(const char *n); /* Float Int */
int is_standard_output_global(const char *n); /* $stderr $stdout */
int is_program_name_global(const char *n); /* $0 $PROGRAM_NAME */
int is_loaded_features_global(const char *n); /* $" $LOADED_FEATURES */
int is_load_path_global(const char *n); /* $: $-I $LOAD_PATH */
int gvar_name_runtime_owned(const char *n); /* bare name (without '$'): runtime-owned global */
int gvar_runtime_owned(const char *gn);     /* '$'-prefixed runtime-owned global */
int is_range_or_time_class(const char *n); /* Range Time */
int is_range_class_name(const char *n); /* Range */
int is_numeric_class_name(const char *n); /* Float Integer */
int is_queue_class_name(const char *n); /* Queue SizedQueue */
int is_thread_class_name(const char *n); /* Queue SizedQueue Mutex ConditionVariable */
int is_thread_const_name(const char *n); /* Thread */
int is_threading_name(const char *n); /* Thread Monitor and is_thread_class_name's */
int is_array_hash_or_object_class(const char *n); /* Array Hash Object */

int is_integer_class_name(const char *n); /* Fixnum Integer */
int is_rational_class_name(const char *n); /* Rational */

int is_ivar_access(const char *n);   /* instance_variable_get instance_variable_set */
int is_plus_op(const char *n);       /* +: the operator `+=` writes through */

int is_string_append_or_prepend(const char *n); /* << concat prepend */

int is_string_byte_mutator(const char *n); /* bytesplice append_as_bytes: byte-level mutators answering the receiver */
int is_replace_name(const char *n); /* replace: a String's, Array's or Hash's contents swapped for another's, which ignores a block */

int is_string_rebind_mutator(const char *n); /* mutators needing argument-rebind snapshots */
/* String methods that only read the receiver's bytes and never retain the
   pointer: a shared-mutable receiver hands them its live buffer. */
int is_string_read_only_method(const char *name);
int str_mutator_str_args(const char *n, int argc, int *int_ok); /* the arguments a String mutator takes as Strings */

int builtin_answers_ahead_of(const char *cls, const char *m, const char *root); /* an ancestor of cls ahead of root (NULL: any) owns instance method m, or undefines it (CRuby's tables) */
int builtin_some_class_answers_ahead_of(const char *m, const char *root); /* builtin_answers_ahead_of for some class of CRuby's tables the program has */
int builtin_answering_classes_under(const char *m, const char *root, const char *base); /* some class does, and every one that does is base or below it */
int builtin_answers_first_ahead_of(const char *cls, const char *m, const char *root); /* ...and no superclass with a class row does: the topmost row of a subtree that does */
const char *builtin_super_owner(const char *root, const char *m, int after_root);   /* the table name of the ancestor of root that a super's method m reaches, NULL for none */
/* What an owner is, for the readers that ask: Kernel (the default inspect and to_s of a plain class), Struct or Data (the default
   #<struct ...> text), any other builtin. */
typedef enum { BOWN_NONE, BOWN_KERNEL, BOWN_STRUCT, BOWN_OTHER } BownKind;
BownKind builtin_owner_kind(const char *owner);
int builtin_table_known(const char *name);   /* CRuby's method tables hold the class or module, in a library the program has */
const char *builtin_ancestor_at(const char *cls, int i);   /* the i-th ancestor (0: cls) in CRuby's lookup order, NULL past the last */
int builtin_owns_instance_method(const char *cls, const char *m);   /* cls's own instance method m, any visibility (CRuby's tables) */
int builtin_owns_public_instance_method(const char *cls, const char *m);   /* cls's own public instance method m (CRuby's tables) */
const char *builtin_next_class_answering(int *i, const char *m);   /* the next class of the tables, from table *i, that Spinel has as a value and that answers m ahead of Object */
int builtin_id_below_object_answers(int id, const char *m);   /* the builtin class with run-time id `id` does */
int builtin_id_has_instance_method(int id, const char *m);   /* ...or an ancestor of its has m, any visibility, no undefine ahead */
int builtin_mixin_module_id(const char *n);   /* Comparable Enumerable Kernel Math: its builtin id */
int is_include_name(const char *n);
int is_prepend_name(const char *n);
int is_load_name(const char *n);
int is_require_name(const char *n); /* require, require_relative */
int builtin_private_object_method(const char *n);
int is_require_relative_name(const char *n);
int is_extend_name(const char *n);
int is_stdlib_const_name(const char *n);       /* a standard library's top-level constant */
int is_toplevel_const_name(const char *n);     /* a constant CRuby, or a library spinel provides, answers at the top level */
int is_constless_builtin_name(const char *n);  /* a builtin class or module with no constants of its own */
int is_autoload_name(const char *n);
int is_file_load_name(const char *n);    /* require require_relative load autoload: a call that runs a file's text */
int is_load_error_catch_name(const char *n);   /* LoadError ScriptError Exception */
int is_load_error_name(const char *n);         /* LoadError alone */
int is_script_error_name(const char *n);       /* ScriptError LoadError NotImplementedError SyntaxError */
int is_load_how_missing(const char *how);
int is_load_how_set(const char *how);
int is_load_how_core(const char *how);
int is_load_how_native(const char *how);
int is_native_lib_at_boot(const char *path);
int is_comparable_module_name(const char *n);
int is_enumerable_module_name(const char *n);
int builtin_class_mixes_module(int bid, const char *mod); /* Time: Comparable; IO, Dir: Enumerable; ... */
/* the index of n among the methods `extend Enumerable` sends to an
   instance-side twin (desugar_extend_enumerable), or -1 */
enum { EXTEND_ENUMERABLE_NNAMES = 63 };
int extend_enumerable_name_index(const char *n);
int is_comparable_builtin_name(const char *n);
typedef enum { BDC_BUILTIN, BDC_IDENTITY, BDC_EQUAL } BuiltinDefaultCmp;
BuiltinDefaultCmp builtin_default_cmp(int family);   /* asks builtin_class_id */
int builtin_class_id(const char *name);   /* analyze_util.c: a builtin class's id, 0 for none */
int is_file_constants_name(const char *n);    /* "File::Constants": the module IO includes, a class value known by its name */
int builtin_class_known(const char *name);   /* ...a row of the table, with an id or without */
int builtin_class_val_id(const char *name);   /* ...-1 for none: the cls_id of its class value */
int builtin_class_id_lowest(void);            /* the lowest cls_id a builtin's class value carries (below zero) */
int is_comparable_module_method(const char *name); /* < <= == > >= between? clamp: Comparable's own */
int builtin_comparable_owns(const char *cls, const char *name); /* Comparable's, on a class including it */
int builtin_comparable_arity(const char *name);
int builtin_enumerable_owns(const char *cls, const char *name); /* Enumerable's, on Array or Hash, not the class's own */
int builtin_enumerable_arity(const char *name, int *out);
int builtin_numeric_owns(const char *cls, const char *name); /* Numeric's, on Integer or Float */
int builtin_numeric_arity(const char *name, int *out);

int is_gated_exception_accessor(const char *n); /* accessors owned by specific exception classes */
int is_enc_error_reader(const char *n);         /* the readers of the Encoding conversion errors */
const char *const *gated_exception_accessor_owners(const char *n); /* the builtin classes that define it, NULL-terminated; NULL when n is not gated */
int is_symbol_exception_accessor(const char *n); /* exception accessors that can return a Symbol */

int is_builtin_reopen_name(const char *name);
/* A reopened class whose instance methods take self boxed (`sp_RbVal self`,
   emit_method_signature): Object, Numeric, Array, Hash. */
int is_boxed_self_class_name(const char *name);

int is_nil_method(const char *n); /* NilClass's public methods, its own and Object's: what nil answers */
int is_positional_io(const char *n); /* pread / pwrite: IO at an offset */

/* Array subclasses (#7449) */
int is_arysub_object_name(const char *n);        /* class is_a? dup ...: the object, not its elements */
int is_arysub_kernel_name(const char *n);        /* to_enum frozen? != ...: answered as the Array */

/* The Array adders the element store (strbuf_container_store_values) does
   not take: concat (of a literal), insert and prepend. */
enum { ARRAY_ADD_NONE, ARRAY_ADD_CONCAT, ARRAY_ADD_INSERT, ARRAY_ADD_PREPEND };
int array_unseen_add_kind(const char *n);

int is_scan_name(const char *n); /* scan: a String's match iterator */
int is_insert_name(const char *n); /* insert */
int is_clear_name(const char *n); /* clear */
int is_enumerator_with(const char *n); /* with_index with_object: an enumerator link */
int is_lazy_chain_name(const char *n);   /* a Lazy's call that answers a Lazy: map, select, take, ... */
int is_lazy_forcing_name(const char *n, int block, int argc); /* a Lazy's call that forces it: first, to_a, find_index(v), each { }, ... */
int is_concat_name(const char *n);     /* concat */
int is_array_constructor(const char *recv, const char *meth); /* Array.new */
int is_pow_name(const char *n); /* pow: Integer power, with an optional modulus */

int is_lazy_name(const char *n);         /* lazy: makes a Lazy of its receiver */
int is_new_name(const char *n);          /* new: a class's constructor */
int is_capacity_keyword(const char *n);  /* capacity: Hash.new's and String.new's keyword, an Integer through #to_int */
int is_native_share_decl(const char *n); /* native_share: a package's share declaration */
int is_proc_new(const char *recv, const char *meth); /* Proc.new */
int is_method_ref_name(const char *n);   /* method: Kernel#method */
int is_method_handoff_name(const char *n); /* is_method_name_reflection less the define and ask names */
int is_method_object_name(const char *n); /* method public_method instance_method: a Method of the name handed */
int is_method_reader_name(const char *n); /* name arity owner parameters source_location inspect to_s == hash receiver class: reads a Method, runs it not */
int is_marshal_const(const char *n);     /* Marshal, whose load makes objects with any ivars */
int is_env_const(const char *n);         /* ENV */
int is_argv_const(const char *n);        /* ARGV */
int is_engine_string_const(const char *n); /* RUBY_DESCRIPTION RUBY_VERSION ...: a frozen String */
int is_to_proc_name(const char *n); /* to_proc */
int is_proc_conversion_name(const char *n); /* to_proc curry: makes a proc */
int is_aref_name(const char *n);         /* []: an element read */
int is_fetch_name(const char *n);        /* fetch: an element read with a fallback */
int is_shovel_name(const char *n);       /* <<: an append, a chain's link */

const char *dir_surface_alias(const char *n, int blockless_iter);
int is_dir_blockless_iter(const char *n);  /* foreach each_child: an Enumerator without a block */

int is_kernel_module_name(const char *n);
int is_frame_reading_function(const char *n);   /* __method__ __callee__ __dir__ binding block_given? caller caller_locations local_variables: Kernel functions that read the calling frame */
int builtin_method_takes_keywords(const char *owner, const char *m);   /* CRuby's parameters of owner's instance method m (BAP) list a keyword or a keyword rest */
int builtin_method_hands_keywords(const char *owner, const char *m);   /* ...or m is a send, which hands the method it names the keywords it was given */
/* CRuby's parameters of owner's instance method m (BAP) are required ones and a rest alone: their counts (*rest 0 or 1);
   0 where the facts have no row for it, or list an optional, a keyword or a block parameter. A rest may stand for
   optionals of a method whose counts are bounded (`respond_to?(name, all = false)`): a super of it switches on the
   count the run gives, and the builtin raises its own ArgumentError */
int builtin_method_plain_params(const char *owner, const char *m, int *req, int *rest);
int is_kernel_module_function(const char *n);
/* ...and one that never consults self (not `binding`). */
int kernel_function_ignores_self(const char *n);
int builtin_object_method_known(const char *m);   /* one of Object's own methods every object answers */
int object_method_reads_block(const char *n);   /* one of Object's public methods that reads its block: tap then yield_self instance_eval instance_exec define_singleton_method send __send__ public_send to_enum enum_for */
/* One of Object's public methods whose call on a program object's self the call layer does not answer as CRuby does
   yet: extend and define_singleton_method (an object gets methods of its own only at a call site whose receiver and
   module the compiler sees), method and public_method (a Method of a builtin's method), !~ (no route). */
int object_self_call_unanswered(const char *n);
/* The answer the super emission (emit_super_value) gives a `super` from a program class into BasicObject's, Object's or
   Kernel's method n itself, rather than the builtin's own call the lowering of builtin supers makes: the default text
   (to_s inspect), the method table's (respond_to?), the object frozen (freeze), its class against the argument (is_a?
   kind_of?, instance_of?), the same object (== equal?; eql?, Kernel's), false (!; nil?, Kernel's), the frozen bit
   (frozen?), the object (itself). OSA_NONE for any other name. */
typedef enum {
  OSA_NONE, OSA_TEXT, OSA_RESPOND_TO, OSA_FREEZE, OSA_IS_A, OSA_INSTANCE_OF, OSA_SAME, OSA_KERNEL_SAME, OSA_FALSE,
  OSA_KERNEL_FALSE, OSA_FROZEN, OSA_SELF
} ObjectSuperArm;
ObjectSuperArm object_super_arm(const char *n);
/* The same of a `super` in a class method: Class#subclasses, Class#superclass, Module#ancestors, Module#include?,
   Object#instance_variable_get, Object#instance_variable_set, Object#instance_variable_defined?.
   CSA_NONE for any other name. */
typedef enum {
  CSA_NONE, CSA_SUBCLASSES, CSA_SUPERCLASS, CSA_ANCESTORS, CSA_INCLUDE_P,
  CSA_IVAR_GET, CSA_IVAR_SET, CSA_IVAR_DEFINED_P
} ClassSuperArm;
ClassSuperArm class_super_arm(const char *n);
int is_backtick_name(const char *n);   /* ` (Kernel#`) */
int is_with_name(const char *n);   /* with (Data#with) */
int builtin_module_method_known(const char *m);   /* one of Module's own methods a class answers, and no object's */
int kernel_private_method(const char *name);   /* one of the methods Kernel defines private */
void kernel_fn_alias_add(const char *name);   /* the program aliases a Kernel function by name on every object */
int kernel_fn_alias_name(const char *name);   /* ...one of those names */
const char *kernel_fn_too_few(const char *m, int argc);   /* the count CRuby's ArgumentError says Kernel function m expects, where argc is too few */
const char *kernel_fn_counted_at(int i);   /* the i-th name kernel_fn_too_few holds, NULL past the last */
const char *kernel_private_method_at(int i);   /* ...the i-th of them, NULL past the last */
int is_object_method_name(const char *nm);   /* one of Object's public or private instance methods, Kernel's private ones too */
const char *builtin_method_owner(const char *cls, const char *m);   /* the class or module defining builtin cls's m */
/* One of the methods every builtin class keeps private (initialize, initialize_copy, initialize_dup,
   initialize_clone, respond_to_missing?), as instance_method and method see it: the module or class that
   defines it, its Method#arity, its parameters (builtin_method_params' form) and the location CRuby's
   #inspect adds for one written in Ruby (NULL for a C method). respond_to? and the public method facts
   do not read it. */
typedef struct { const char *owner, *m; int arity; const char *params, *loc; } BuiltinPrivMethod;
const BuiltinPrivMethod *builtin_private_method(const char *cls, const char *m);   /* NULL where cls has no such m */
const char *builtin_bool_method_owner(const char *cls, const char *m);   /* ...a true's or false's m, of class cls when known; NULL where it is not known */
const char *builtin_function_owner(const char *m);   /* the module defining the function a receiverless method(:m) binds */
extern const char INITIALIZE_NAME[];   /* "initialize" */
extern const char RESPOND_TO_NAME[];   /* "respond_to?", the name a lookup of the calls that ask presence goes by */
int is_respond_to_name(const char *n); /* respond_to?: does the receiver itself answer a name */
extern const char *const struct_names[];   /* the names a Struct's instance answers from Struct (not a Data's), NULL-terminated */
extern const char *const struct_core_names[];   /* the names a Struct and a Data answer from their core classes: members, to_h, deconstruct, deconstruct_keys, and Data's with */
int is_struct_core_name(const char *n, int kind);   /* a name a Struct (kind 1) or a Data (kind 2) instance answers from its core class: members, to_h, deconstruct, deconstruct_keys, and Data#with or Struct's struct_names */
int is_method_presence_query(const char *n); /* 1: respond_to? *method_defined? (public_)instance_method (public_)method; 2: (public_)instance_methods (public_)methods, answered for the whole program; 3: private_/protected_instance_methods, private_/protected_methods, singleton_methods, answered by the receiver's chain */
int is_instance_method_list(const char *n); /* (public_|private_|protected_)instance_methods */
int method_list_vis_mask(const char *n); /* the visibilities a method list shows, 1 << SP_VIS_* each: public and protected for instance_methods, methods, singleton_methods; the prefixed forms one; 0 for no list */
int is_method_list(const char *n);   /* any method list, whatever visibilities it shows */
int is_chain_method_list(const char *n); /* methods, public_methods and the instance-method lists: lists of a chain's methods (not singleton_methods) */
int is_instance_method_table_read(const char *n); /* is_instance_method_list names, instance_method */
int is_class_value_reflection(const char *n); /* a listing, const_defined?, class_variable_get/set/defined?: from the receiver's class */
extern const char SINGLETON_METHODS_NAME[];   /* "singleton_methods", the name a lookup of the class-side lists goes by */
extern const char PUBLIC_METHOD_NAME[];   /* "public_method", the name a lookup of the captures of public methods goes by until desugared */
extern const char METHOD_NAME[];   /* "method", the name a lookup of the captures goes by, a public_method's too once desugared (public_capture) */
int is_singleton_method_list(const char *n); /* singleton_methods */
int builtin_every_object_answers(const char *m, int cmeth); /* Object's own, Kernel's, Object's; with cmeth Module's too */
int builtin_class_id_answers(int id, const char *m, int cmeth); /* the builtin class of cls_id id, or one above it, has m (cmeth: a class method) */
int core_class_value_answers(const char *cls, const char *m); /* CRuby's core class or module cls (or "Class#"/"Module#": every one) answers m as a value */
int core_class_value_name_any(const char *m); /* some core class or module answers m as a value */
/* One builtin class or module's row of CRuby's own method tables
   (builtin_method_tables.inc, generated): its own instance method names
   (public, private, protected), its own singleton method names and its
   ancestors, sorted, with their lengths, then the names it and its singleton
   class undefine (Complex#floor, Rational.allocate), where a lookup stops. */
typedef struct { const char *name; int module; unsigned flags; const char *const *inst; const unsigned short *iflags; int ninst;
                 const char *const *sing; const unsigned short *sflags; int nsing; const char *const *ancestors; const unsigned short *aflags; int nanc;
                 const char *const *undef; int nundef; const char *const *sundef; int nsundef; } BuiltinMethodTable;
/* Does CRuby's builtin class or module cls, or an ancestor of it, have an
   instance method `name` (its class side: builtin_singleton)? A name CRuby
   undefines on the way (Complex#floor, Rational.allocate) is not there. A builtin the tables
   do not hold (a builtin class row, a reopened builtin) answers 1, unknown, so
   it never raises; 0 for any other name. With certain, only a method CRuby
   has with no library required, or with one the program requires, at the
   version CRuby ships: a reader that drops a method_missing or a
   NoMethodError because of the answer needs it sure, and an unknown builtin
   is none. */
int builtin_method_answers(const char *cls, const char *name, int certain);
/* Does CRuby's method table hold builtin class or module cls? Where it does not, builtin_method_answers' 0 and builtin_singleton's
   any say nothing: the builtin may have the method. */
int builtin_method_table_has(const char *cls);
/* The first name of the group of builtin cls's instance methods that CRuby's
   Method#== calls one method, name itself when it has no alias. */
const char *builtin_method_canonical(const char *cls, const char *name);
/* " a b c ": the names of cls's alias group of `canonical` (heap, never freed), NULL for none. */
const char *builtin_method_alias_group(const char *cls, const char *canonical);
/* One number for every name that is an alias of another in any builtin class. */
unsigned builtin_name_group_hash(const char *name);
char *builtin_method_class_canon_map(const char *name, int (*skip)(void *, const char *), void *ud);
/* What CRuby's own tables say of the class side of builtin class or module cls for `name`: its singleton chain (a
   class's own and its superclasses' singleton methods, a module's own), then Class's or Module's instance methods,
   walked once for each answer asked in `want`. certain (BSG_CERTAIN): the lookup finds a public method, in the
   libraries the program requires, as builtin_method_answers' certain does (0 where the tables hold no such builtin).
   any (BSG_ANY): it finds the method at any visibility or in any library, or the builtin has no table of its own and
   may have it (a core class the tables leave out, a reopened builtin). owner, with BSG_CHAIN or BSG_CERTAIN: the
   builtin whose own singleton holds the public method ahead of Class's or Module's instance methods (cls's own or a
   superclass's: Array.new, File.open, IO's; Class.constants, Module's; a module's own: Kernel.global_variables), NULL
   where none holds it there. undefines, likewise: a class (or a superclass) undefines the name ahead of Class's
   instance methods (Integer.new, Rational.allocate), so its class object does not answer the Class method of the
   name. BSG_OWN narrows the chain owner and undefines read to cls's own singleton methods, a superclass's left out
   (what singleton_methods(false) lists). Each is 0 unless its bit is in want. */
typedef struct {
  int certain;
  int any;
  const char *owner;
  int undefines;
} BuiltinSingleton;
enum { BSG_CHAIN = 1, BSG_CERTAIN = 2, BSG_ANY = 4, BSG_OWN = 8 };
BuiltinSingleton builtin_singleton(const char *cls, const char *name, unsigned want);
/* Does a builtin answer `name` on a self of the kind: main (Kernel's,
   Object's and main's own methods), a module (also Module's) or a class
   (also Class's)? */
enum { BSELF_MAIN, BSELF_MODULE, BSELF_CLASS, BSELF_N };
int builtin_self_method_known(const char *name, int kind);
/* Is `m` a singleton method the core gives main (to_s, inspect)? */
int main_singleton_method(const char *m);
/* Is `m` one of main's own methods, beside Object's (its to_s and inspect, the
   private ones a top-level body calls as a class body would)? */
int main_self_method(const char *m);
int is_builtin_module_const_name(const char *n);
int is_untabled_native_class_name(const char *n);

int is_define_method_name(const char *n); /* define_method */
extern const char EXTEND_NAME[];   /* "extend", the name a lookup of an object's mixin asks */
extern const char DEFINE_METHOD_NAME[];   /* "define_method", the name a lookup of Module's definer asks */
extern const char RT_BODY_METHOD_NAME[];  /* the class method a run-time site's block statements move to (cn_rt_body) */
extern const char ORPHANED_CALL_NAME[];   /* the name a desugar gives a call node it leaves out of the tree: one no pass
                                            matches (is_compiler_call_name) */
int is_define_singleton_method_name(const char *n); /* define_singleton_method */
extern const char *const block_return_binder_names[];   /* lambda define_method define_singleton_method: a builtin's
                                                          literal block's `return` leaves only the block, NULL-terminated */
int is_block_return_binder_name(const char *n);   /* a name in block_return_binder_names */
int is_singleton_class_name(const char *n); /* singleton_class */
int is_reopen_self_name(const char *n);       /* __self: the receiver of a method a builtin's reopening defines */
int is_math_fn_name(const char *n);         /* sqrt sin log ...: Math's module functions */
int is_math_module_name(const char *n);     /* Math */
int is_native_decl_name(const char *n);     /* native_lib native_struct native_method ...: a module body's native binding declarations */
int is_ffi_decl_name(const char *n);        /* ffi_lib attach_function attach_variable callback native_func ...: declarations made methods before the walk */
int is_method_defined_query(const char *n); /* method_defined? public_/private_/protected_method_defined? */
int method_defined_vis_mask(const char *n); /* the visibilities that query counts: 1 public, 2 protected, 4 private; 0 for any other name */
int is_method_presence_name_query(const char *n);   /* respond_to? or a method_defined? query above */
int is_method_presence_reader(const char *n);   /* a presence query above or a method list: reads whether a method of a name is there, runs it not */
int is_undef_method_name(const char *n);  /* undef_method */
int is_remove_method_name(const char *n); /* remove_method */
int is_check_funcall_name(const char *n);   /* respond_to? respond_to_missing? method_missing: what rb_check_funcall asks */
int is_implicitly_private_name(const char *n); /* initialize initialize_copy/_clone/_dup respond_to_missing? */
int is_alias_method_name(const char *n);  /* alias_method */
int is_class_declaration_call(const char *n);  /* visibility, attr_*, include/extend/prepend, alias_method, undef/remove_method */
/* The operations on a String Array (whose elements are handles) that answer
   an element's handle, by name, argument count and block (0 none, 1 a
   literal block, 2 a block argument). */
typedef enum {
  STRH_NONE,
  STRH_ELEM,     /* [](i), at(i), fetch(i), dig(i), first, last, min, max, sample: the element, a String */
  STRH_TAKE,     /* pop, shift, delete_at(i): removes and answers the element */
  STRH_DELETE    /* delete(s): removes the elements equal to a String and answers one of them */
} StrhOp;
int strh_op(const char *n, int argc, int block);
/* the receiver kind a block-taking iterator name belongs to */
enum { BITER_NONE, BITER_ARRAY, BITER_INTEGER, BITER_STRING };


const char *encoding_const_name(const char *nm);  /* Encoding::NM's encoding name, or NULL */
const char *builtin_operator_delegate(const char *name);
/* what CRuby answers before it calls the delegate `gone` of operator `name` (BCUT_*) */
enum { BCUT_NONE, BCUT_SAME_TRUE, BCUT_SAME_FALSE, BCUT_CLAMP };
int builtin_operator_cut(const char *name, const char *gone);
int is_mul_op(const char *n); /* * */
int is_pow_op(const char *n); /* ** */
int is_minus_op(const char *n); /* - */
int is_order_op(const char *n); /* < <= > >= */
int is_ascending_order_op(const char *n); /* < <=: the receiver is the lesser side (is_order_op's other half is > >=) */
int is_abs_name(const char *n); /* abs magnitude */
int is_pred_name(const char *n); /* pred */
int is_clone_name(const char *n); /* clone */
int is_cover_name(const char *n); /* cover? */
int is_flatten_name(const char *n); /* flatten */
int is_hash_name(const char *n); /* hash */
int is_object_id_name(const char *n); /* object_id __id__ */
/* Object's identity values of its receiver: hash object_id __id__. */
int is_identity_value_name(const char *n);
/* A builtin call that reads its receiver's identity: Object's comparisons (== != === equal? eql?, the address)
   and its identity values (is_identity_value_name). A by-value layout has no identity to read. */
int builtin_call_reads_identity(const char *n);
int is_spaceship_name(const char *n); /* <=> */
int is_object_hook_name(const char *n); /* hash eql? <=>: what the runtime's hash-key and sort hooks call on a program object, with no block */
int is_puts_name(const char *n); /* puts */
int is_to_f_name(const char *n); /* to_f */
int is_to_i_name(const char *n); /* to_i */
int is_intersect_name(const char *n); /* intersect? */
int is_compare_by_identity_name(const char *n); /* compare_by_identity */
/* File::Stat's names, as the TY_IO arms answer them for a stat's handle */
int boxed_stat_pred(const char *n);   /* a mode predicate's sp_stat_pred kind, a type predicate's sp_stat_type_pred kind + 100, else -1 */
int stat_field_slot(const char *n);   /* a numeric field's sp_stat_field slot, else -1 */
int boxed_stat_name(const char *n);   /* mode or a numeric field */
int boxed_stat_reader(const char *n); /* mtime, atime, ftype */
/* ---- Lowerings onto a library's method: the shared shape rows ----
   A call of one of these shapes is lowered by the analysis onto a method or
   constant a library defines (the .rb files of builtins/, Set): `system(cmd, out: ...)`
   onto builtins/system_spawn.rb's __sp_system_spawn, and so on. Each row is
   the shape, the name it lowers to and the library that defines that name.
   The desugar a row's family names reads its shape from here; conditions on
   a value, a type or the rest of the program (the receiver is an
   Enumerator, the mode is a read, the program defines no `system`) stay in
   the desugar. A shape is only what the parsed call shows, so graph mode
   can ask the same rows which libraries a program's trees reach. A
   rewrite that falls back to a native method when the library is absent
   (sort_by.with_index, rfind) has no row. */
enum {
  LR_SYSTEM_OPTIONS,   /* desugar_system_options */
  LR_POPEN_BLOCK,      /* desugar_io_popen_block */
  LR_PIPE_BLOCK,       /* desugar_dir_surface */
  LR_FOREACH_FIRST,    /* desugar_dir_surface's File.foreach(..).first(n) */
  LR_ENUM_WALK,        /* desugar_enum_walk_calls */
  LR_QUANT_CALLABLE,   /* desugar_quant_callable_pattern: any?(pattern) with a Proc or a Method for the pattern */
  LR_STR_WALK,         /* the String walk with an index (desugar_iter_receivers) */
  LR_ENUM_NAME,        /* desugar_builtin_enum_calls: a name for a builtins/enumerable.rb definition */
  LR_INDEX_BLOCK,      /* desugar_builtin_enum_calls: Array#index with a block */
  LR_WITH_OBJECT,      /* a stored Enumerator's with_object */
  LR_STR_STOP,         /* a String's each_char walk an early answer may leave (desugar_str_stop_calls) */
  LR_STR_CHAIN,        /* each_char's Enumerator handed on to an early answer (desugar_str_chain_call) */
  LR_TO_SET,           /* to_set -> Set.new(recv.to_a) */
  LR_BT_LOCATIONS      /* desugar_backtrace_locations */
};
/* the receiver: no condition, none, one, the constant recv_name, or a call
   named recv_name (on the constant recv_const when that is not NULL) */
enum { LR_RECV_ANY, LR_RECV_NONE, LR_RECV_SOME, LR_RECV_CONST, LR_RECV_CALL };
enum {
  LR_BLOCK = 1,          /* a block, literal or `&arg` */
  LR_BLOCK_LITERAL = 2,  /* a literal block */
  LR_NO_BLOCK = 4,
  LR_BREAKS = 8,         /* the literal block's body breaks out of it */
  LR_KWHASH = 16,        /* an argument is a keyword hash */
  LR_NO_SPLAT = 32,      /* no argument is a splat */
  LR_PLAIN_ARGS = 64,    /* no argument is a splat, a keyword hash or a block argument */
  LR_HAS_RECV = 128,     /* the call has a receiver (for the receiver call: of its own) */
  LR_NO_ARGS = 256       /* no ArgumentsNode at all (a synthesized call may carry an empty one) */
};
typedef struct {
  int family;                      /* LR_*: the desugar that reads it */
  const char *name;                /* the call's name */
  int recv;                        /* LR_RECV_* */
  const char *recv_name;           /* LR_RECV_CONST: the constant; LR_RECV_CALL: the call */
  const char *recv_const;          /* LR_RECV_CALL: that call's receiver constant, or NULL */
  const char *const *recv_calls;   /* when the receiver is a blockless call, its name is one of these (NULL: any) */
  signed char argc_min, argc_max;  /* the call's argument count (-1: no bound) */
  unsigned short flags;            /* LR_* bits for the call */
  signed char rargc_min, rargc_max;   /* LR_RECV_CALL: the receiver call's */
  unsigned short rflags;
  const char *target;              /* the method (or, for LR_TO_SET, the constant) it lowers to */
  const char *lib;                 /* the library that defines target, as a require names it */
} LowerRow;
const LowerRow *lower_row_at(int i);              /* the i-th row, NULL past the last */
/* SPINEL_LOWER_ROWS_CHECK: the rows a call's parse matched travel on its node
   as a mask of row indices (`lr_rows`), so only this many rows are checked */
#define LOWER_ROWS_MASK_BITS 63
const LowerRow *lower_row_of(int family);         /* the family's first row */
const LowerRow *lower_row_named(int family, const char *name);   /* the family's row for a call name */

/* ---- The pre-installed packages' facts ----
   Generated from their manifests (packages/<package>/spin.toml) into
   src/package_facts.inc by tools/gen_package_facts.rb: the feature a package
   is required by, whether CRuby has it loaded at boot, and the require it
   rides as an add-on. */
typedef struct {
  const char *package;   /* "set" */
  const char *feature;   /* its file, packages/<package>/<feature>.rb: "set", "io/buffer" */
  int boot;              /* CRuby has it loaded before a program runs */
  const char *rides;     /* the require that makes the add-on available ("time"), or NULL */
} PackageFact;
const PackageFact *package_fact_at(int i);   /* the i-th row, NULL past the last */

/* ---- Spinel's native classes, modules and exceptions (BUILTIN_CLASSES) ----
   One row per name: which predicate accepts it (BC_*) and its negative
   cls_id (0 when codegen has none). BC_PLAIN marks Object, BasicObject and
   Data, below which a program's class is an object of its own; BC_SG_BOOT
   a module CRuby 4.0 boots with its singleton class made (its module
   functions'), as Comparable and Enumerable are not; BC_OSTRUCT
   OpenStruct, a constant only after `require "ostruct"` (builtin_row), and
   BC_MONITOR Monitor, one only where the monitor library is in;
   BC_TAGGED a class whose boxed value carries a tag of its own
   (SP_TAG_INT, SP_TAG_CLASS, SP_TAG_ENCODING ...), not SP_TAG_OBJ.
   BC_EMPTY_NEW a class whose `new` with no arguments builds a usable empty
   value (`[]`, `{}`, `""`), the value CRuby's `new` leaves when the program's
   own initialize runs instead of the builtin's and sets nothing: Time, Range,
   Fiber and the like build an uninitialized object that raises when used.
   BC_NEW_KEYWORDS a class whose `new` applies the keywords it is given itself
   (String's `encoding:` and `capacity:`) or to which they make no difference
   (Hash's `capacity:`), so that an initialize which drops them is not observed:
   Time's `in:`, Fiber's `blocking:` and Regexp's `timeout:` take effect in
   initialize. BC_INIT_NO_KEYWORDS a class whose initialize takes no
   keywords and takes the ones it is given as a last positional Hash, so that
   it sees the same call when a forward passes them on as that Hash (Array's
   and Range's): Hash's takes `capacity:` as a keyword. BC_KEYWORDS_NEW_OWN
   a class whose own `new`, given keywords, builds the value from them itself
   and runs no initialize, a program's or its own (String's: `String.new("ab",
   capacity: 10)`); its subclasses' `new` runs it. */
enum { BC_CLASS = 1, BC_MODULE = 2, BC_EXCEPTION = 4, BC_SOCKET = 8, BC_PLAIN = 16, BC_SG_BOOT = 32, BC_OSTRUCT = 64,
       BC_TAGGED = 128, BC_EMPTY_NEW = 256, BC_NEW_KEYWORDS = 512, BC_INIT_NO_KEYWORDS = 1024,
       BC_KEYWORDS_NEW_OWN = 2048, BC_MONITOR = 4096 };
typedef struct { const char *name; int id; unsigned flags; } BuiltinClass;
const BuiltinClass *builtin_class_at(int i);   /* the i-th row, NULL past the last */
int is_native_class_name(const char *n);       /* any row: a class Spinel has without a library */
int is_plain_builtin_superclass(int id);       /* BC_PLAIN or an exception: gives a program's subclass no method of an Enumerable walk */
int builtin_singleton_at_boot(int slot);      /* BC_SG_BOOT of row slot (CORE_*): the module's singleton class exists before the program runs */
int builtin_empty_new(const char *name);       /* BC_EMPTY_NEW of the class named name */
int builtin_new_keywords(const char *name);    /* BC_NEW_KEYWORDS of the class named name */
int builtin_init_no_keywords(const char *name); /* BC_INIT_NO_KEYWORDS of the class named name */
int builtin_keywords_new_own(const char *name); /* BC_KEYWORDS_NEW_OWN of the class named name */
int builtin_boxed_by_tag(int slot);           /* BC_TAGGED of row slot (CORE_*): a boxed value of the class carries a tag of its own, not SP_TAG_OBJ */
/* names the compile-time evaluation and its questions ask about (ct_eval.c,
   analyze_ct.c) */
int is_class_const_name(const char *n);    /* Class: the constant Class.new is called on */
int is_module_const_name(const char *n);   /* Module: the constant Module.new is called on */
int is_hash_const_name(const char *n);     /* Hash: the class a program's `class Hash` reopens */
int is_erb_const_name(const char *n);      /* ERB: a class of the program's own by that name */
int is_ffi_registry_name(const char *n);   /* FFI__Registry: the module the bundled ffi package defines */
int is_hash_read_only(const char *n);      /* the Hash calls that read a table and leave it as it is */
int is_to_a_name(const char *n);           /* to_a: the receiver's own Array, for an Array */
int is_hash_self_answer(const char *n);    /* each each_pair each_key each_value freeze to_h: answer the Hash itself */
int is_core_change_call(const char *n);    /* class_eval .. module_exec include prepend define_method send family alias_method remove_method undef_method: may change a class's methods */
int is_singleton_reach_call(const char *n);/* define_singleton_method extend singleton_class instance_eval instance_exec: give an object methods of its own */
int is_singleton_class_maker(const char *n, int argc); /* singleton_class extend define_singleton_method instance_variable_set class_variable_set private_class_method public_class_method refine, module_function with names: make a module's singleton class */
int is_method_naming_call(const char *n);  /* define_method define_singleton_method alias_method remove_method undef_method attr*: give or take a method its argument names */
int is_attr_name(const char *n);           /* attr attr_reader attr_writer attr_accessor: the Module methods that define accessors */
int is_attr_decl_reader(const char *n);    /* attr attr_reader attr_accessor, and Spinel's class-body attribute attributes: declare a reader of each name */
int is_attr_decl_writer(const char *n);    /* attr_writer attr_accessor attribute attributes: declare a writer of each name */
int is_attr_may_write(const char *n);
void attr_synonyms_set(int on);         /* whether attribute and attributes are is_attr_decl_reader and _writer names */      /* is_attr_decl_writer's, and attr (`attr :x, true`) */
int class_method_vis_of_name(const char *n); /* private_class_method public_class_method: BVIS_PRIVATE / BVIS_PUBLIC, else 0 */
int is_refine_name(const char *n);         /* refine */
int is_enum_helper_name(const char *n);   /* __enum_pairs __enum_count_int __enum_named: the compiler's helpers a receiverless call names */
int is_codegen_intrinsic_name(const char *n);   /* those, __exc_class, __rself_bound and __enum_chain(_of): a receiverless call the program never writes */
int is_enum_item_helper(const char *n);
int is_load_effect_call(const char *n);    /* a method body's call that defines, writes, loads or runs code the load record cannot follow */
int is_using_name(const char *n);          /* using */
int is_remove_const_name(const char *n);   /* remove_const */
int is_const_visibility_name(const char *n);   /* private_constant public_constant deprecate_constant */
int is_cvar_write_name(const char *n);     /* class_variable_set remove_class_variable */
int is_cvar_set_name(const char *n);       /* class_variable_set */
int is_cvar_get_name(const char *n);       /* class_variable_get */
int is_cvar_defined_name(const char *n);   /* class_variable_defined? */
int is_cvar_remove_name(const char *n);    /* remove_class_variable */
int is_cvar_reflection_name(const char *n);   /* class_variable_get class_variable_set class_variable_defined? */
int is_hook_protocol_name(const char *n);  /* append_features extend_object prepend_features: what include, extend and prepend send before their hooks */
int is_errinfo_gvar_name(const char *n); /* $!, the exception being handled */
int is_port_gvar_name(const char *n);      /* $stdout $stderr $>: assigning an object makes it the port output goes to */
int is_checked_gvar_name(const char *n);   /* a global whose write CRuby checks or refuses (with the $): $~ $/ $\ $, $; $. $-0 $-F $-i $stdout $stderr $> $0 $PROGRAM_NAME, $@ (an ArgumentError), and the read-only $$ $? $* $: $" $< $! $FILENAME $LOAD_PATH $LOADED_FEATURES $-I $-W $-a $-l $-p */

/* A name the compiler synthesizes for a protocol method (the no-argument
   display wrappers `__noarg to_s` and `__noarg inspect`, the Enumerable
   materializer `__enum_to_a`): 1, and in *proto the i-th protocol name it
   answers for, else 0. The materializer is what Enumerable#to_a runs (it
   calls each), what a Struct's to_a and deconstruct read (its members; CRuby
   calls nothing), so it answers for each, to_a and deconstruct. */
int synth_stands_for(const char *name, int i, const char **proto);
int is_noarg_display_name(const char *n);   /* to_s inspect: a def of one with all-optional parameters gets a `__noarg` sibling */
int is_method_list_call(const char *n);    /* attr attr_reader attr_writer attr_accessor remove_method undef_method: every argument names a method */
/* The builtin classes whose `allocate` raises TypeError "allocator undefined for K" in CRuby: the predicate, and the i-th name (NULL past the end) for a
   caller that emits one compare each. */
int is_allocator_undefined_class(const char *n);
const char *allocator_undefined_class_at(int i);
const char *builtin_enumerator_flag_field(const char *cls);
int is_forwardable_mod_name(const char *n);
int is_forwardable_reserved_name(const char *n);
int is_object_space_name(const char *n);
int is_pure_numeric_const(const char *mod, const char *name);
#endif
