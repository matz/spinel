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
#include <stdint.h>
#include "types.h"

typedef struct { uint64_t w[3]; } BnTraits;

enum {
  BN_ROUND_FAMILY = 0, BN_BASIC_ARITH, BN_METHOD_NAME_REFLECTION, BN_CODE_EVAL_NAME,
  BN_OPAQUE_REACHING_CALL, BN_QUANTIFIER, BN_SET_OP, BN_COMBINATION_FAMILY, BN_SELECT_BANG,
  BN_STOP_WALK, BN_SELF_COPY, BN_CLASS_EVAL_FAMILY, BN_KEY_QUERY, BN_REBINDING_REACH_CALL,
  BN_RANGE_MEMBERSHIP, BN_EACH_WALK_OR_WITH_INDEX, BN_CALL_OR_YIELD, BN_QUANTIFIER_OR_COUNT,
  BN_PUSH_UNSHIFT, BN_IDENTITY_QUERY, BN_INT_BIT_OP, BN_STR_EACH_ITER, BN_STR_STRING_YIELD,
  BN_KERNEL_CONVERSION_NAME, BN_BLOCK_LOOP_METHOD, BN_REFLECTIVE_ACCESS, BN_UNSPELLED_IVAR_WRITER,
  BN_LOCAL_REFLECTION, BN_OBJECT_RECEIVER_HANDOFF, BN_CLASS_COMPARE, BN_PRINT_DISPLAY_NAME,
  BN_SOCKET_CLASS_NAME, BN_TIME_CTOR_NAME, BN_EXC_RECEIVER_KW_CLASS, BN_CLASS_SELF_ANSWER,
  BN_CLASS_RELATIVES_QUERY, BN_METHOD_OBJECT_MAKER, BN_CONSTANT_OR_OBJECT_REFLECTION,
  BN_MODULE_HOOK_NAME, BN_BIVAR_KEYED_CLASS, BN_FROZEN_VALUE_CLASS, BN_IVAR_REFLECTION_NAME,
  BN_ARRAY_PUSH_FAMILY, BN_STR_REASSIGN_MUTATOR, BN_INTEGER_ITERATION, BN_NAME_TAKES_KEYWORDS,
  BN_MATCH_FAMILY, BN_SCRIPT_ERROR_NAME, BN_COMPARABLE_BUILTIN_NAME,
  BN_SYMBOL_EXCEPTION_ACCESSOR, BN_BOXED_SELF_CLASS_NAME, BN_ARYSUB_KERNEL_NAME, BN_METHOD_READER_NAME,
  BN_ENGINE_STRING_CONST, BN_EMBEDDING_BUILTIN, BN_NATIVE_DECL_NAME, BN_FFI_DECL_NAME,
  BN_HASH_SELF_ANSWER, BN_CORE_CHANGE_CALL, BN_METHOD_NAMING_CALL, BN_CODEGEN_INTRINSIC_NAME,
  BN_CLASS_ONLY_METHOD, BN_FRESH_ARRAY_BUILTIN_NAME, BN_CLASS_BODY_ACTING_NAME, BN_BINARY_OPERATOR,
  BN_CLASS_PLAIN_QUERY, BN_ARRAY_ROW_READ, BN_ARRAY_ANSWERS_RECEIVER_NAME, BN_SOCK_CONST_ALWAYS,
  BN_STRING_READ_ONLY_METHOD, BN_STRING_REBIND_MUTATOR, BN_NIL_METHOD, BN_ARYSUB_OBJECT_NAME,
  BN_MATH_FN_NAME, BN_HASH_READ_ONLY, BN_STDLIB_CONST_NAME, BN_TOPLEVEL_CONST_NAME,
  BN_CONSTLESS_BUILTIN_NAME, BN_OBJECT_LOADER_RECV, BN_YAML_LOADER_METH, BN_JSON_LOADER_METH,
  BN_RECORD_CLASS_CMETHOD, BN_VALUE_CTOR_CLASS, BN_SINGLETON_CLASS_MAKER, BN_CLASS_OBJ_PRIV_BOTH,
  BN_CLASS_OBJ_PRIV_MODULE, BN_OBJ_OWNER_BASIC, BN_OBJ_OWNER_KERN, BN_OBJECT_METHOD_NAME,
  BN_CLASS_OBJ_UNIVERSAL, BN_KERNEL_PRIVATE, BN_ALLOCATOR_UNDEFINED_CLASS,
  BN_KERNEL_MODULE_FUNCTION, BN_KERNEL_FN_USES_SELF, BN_NUMERIC_OWNS, BN_LAZY_CHAIN_NAME,
  BN_LAZY_FORCING_ALWAYS, BN_LAZY_FORCING_BLOCK, BN_CHECKED_GVAR_NAME, BN_RUNTIME_GVAR_NAME,
  BN_RUNTIME_CONST_NAME, BN_FRAME_READING_FUNCTION, BN_COMPARABLE_MODULE_METHOD,
  BN_ENUMERABLE_BUILTIN_CLASS, BN_METHOD_PRESENCE_BY_NAME, BN_METHOD_PRESENCE_LISTS,
  BN_METHOD_PRESENCE_CHAIN_LISTS, BN_INSTANCE_METHOD_LIST, BN_CLASS_VALUE_REFLECTION,
  BN_STRUCT_NAMES, BN_STRUCT_CORE_NAMES, BN_DYN_IVAR_SET_NAME, BN_BUILTIN_IO_EXTRA,
  BN_MAIN_SELF_METHOD, BN_DEFERRED_BLOCK_BARE, BN_STRH_ELEM_1, BN_STRH_ELEM_0, BN_STRH_TAKE_0,
  BN_P_BOXED_STAT_READER, BN_P_IS_ADD_SUB_MUL, BN_P_IS_ARRAY_SELF_MUTATOR0, BN_P_IS_BASIC_OBJECT_HOOK_NAME,
  BN_P_IS_BITS_QUERY, BN_P_IS_BIT_OP, BN_P_IS_BIT_SET_OPERATOR, BN_P_IS_BIVAR_ACCESS,
  BN_P_IS_CALL_ALIAS, BN_P_IS_CHECK_FUNCALL_NAME, BN_P_IS_COUNT_ALIAS, BN_P_IS_EACH_WALK,
  BN_P_IS_ELEMENT_PICK, BN_P_IS_ENUM_HELPER_NAME, BN_P_IS_EQUALITY_NAME, BN_P_IS_EXTREMA_FAMILY,
  BN_P_IS_FALLBACK_BLOCK_CALL, BN_P_IS_HOOK_PROTOCOL_NAME, BN_P_IS_IMMEDIATE_CLASS_NAME, BN_P_IS_INDEX_QUERY,
  BN_P_IS_INT_STEP, BN_P_IS_IO_WAIT, BN_P_IS_KIND_QUERY, BN_P_IS_LENGTH_SPELLING,
  BN_P_IS_LOAD_ERROR_CATCH_NAME, BN_P_IS_LOAD_PATH_GLOBAL, BN_P_IS_METHOD_OBJECT_NAME, BN_P_IS_MIXIN_CALL,
  BN_P_IS_NAMED_SET_OPERATOR, BN_P_IS_NAME_READER, BN_P_IS_OBJECT_ROOT, BN_P_IS_PORT_GVAR_NAME,
  BN_P_IS_PUSH_ALIAS, BN_P_IS_RANGE_MEMBER_WALK, BN_P_IS_RECEIVER_CONVERSION, BN_P_IS_REFLECTIVE_LISTING,
  BN_P_IS_REMAINDER_FAMILY, BN_P_IS_SELECT_REJECT, BN_P_IS_SELECT_REJECT_BANG, BN_P_IS_STMT_OUTPUT_NAME,
  BN_P_IS_TAP_ALIAS,
  BN_TRAIT_COUNT
};
_Static_assert(BN_TRAIT_COUNT <= 192, "bn trait bitset fits in three uint64_t words");
BnTraits bn_traits_of(const char *s);
int bn_has(const char *s, unsigned bit);
int bn_has_any2(const char *s, unsigned b1, unsigned b2);

static inline int is_zip_name(const char *n) { return n && sp_streq(n, "zip"); }       /* zip: tuple-yielding iteration */
static inline int is_dig_name(const char *n) { return n && sp_streq(n, "dig"); }       /* dig: a path through containers */
extern const char *const class_ivar_accessor_fmt[4];   /* the name of each kind of a class ivar accessor, `%s` its ivar */
int is_class_ivar_accessor_name(const char *n);   /* __spinel_civget_x and its kin */
static inline int is_case_eq(const char *n) { return n && sp_streq(n, "==="); }        /* === */
static inline int is_call_alias(const char *n) { return bn_has(n, BN_P_IS_CALL_ALIAS); }     /* call () []: a Proc/Method's invocation */
static inline int is_method_invoke(const char *n) { return is_call_alias(n) || is_case_eq(n); }  /* call () [] ===: Method invocation */
static inline int is_bind_call(const char *n) { return n && sp_streq(n, "bind_call"); }  /* bind_call: an UnboundMethod bound and called in one */
static inline int is_method_block_call(const char *n) { return is_method_invoke(n) || is_bind_call(n); }
static inline int is_bind_name(const char *n) { return n && sp_streq(n, "bind"); }  /* bind: an UnboundMethod's Method bound to its argument */
static inline int is_kind_query(const char *n) { return bn_has(n, BN_P_IS_KIND_QUERY); }     /* is_a? kind_of? instance_of? */
static inline int is_instance_of_query(const char *n) { return n && sp_streq(n, "instance_of?"); }   /* instance_of? */
static inline int is_round_family(const char *n) { return bn_has(n, BN_ROUND_FAMILY); }   /* round ceil floor truncate */
static inline int is_push_alias(const char *n) { return bn_has(n, BN_P_IS_PUSH_ALIAS); }     /* push << append */
static inline int fresh_array_builtin_name(const char *nm) { return bn_has(nm, BN_FRESH_ARRAY_BUILTIN_NAME); }   /* map sort split divmod ...: a new Array where it answers one */
static inline int is_bit_op(const char *n) { return bn_has(n, BN_P_IS_BIT_OP); }         /* & | ^ */
static inline int is_basic_arith(const char *n) { return bn_has(n, BN_BASIC_ARITH); }    /* + - * / (is_arith_op adds % and **) */
static inline int is_int_arith_op(const char *n) { return is_basic_arith(n) || (n && sp_streq(n, "%")); }   /* + - * / %: an Integer's arithmetic that answers an Integer */
static inline int is_add_sub_mul(const char *n) { return bn_has(n, BN_P_IS_ADD_SUB_MUL); }    /* + - * */
static inline int is_int_bit_op(const char *n) { return bn_has(n, BN_INT_BIT_OP); }     /* & | ^ << >>: Integer's bitwise operators */
static inline int is_embedding_builtin(const char *nm) { return bn_has(nm, BN_EMBEDDING_BUILTIN); } /* Array Hash String Time Range: subclass instances embed the builtin */
static inline int is_class_name_name(const char *n) { return n && sp_streq(n, "name"); }   /* name */
static inline int is_inspect_name(const char *n) { return n && sp_streq(n, "inspect"); }       /* inspect */
static inline int is_object_class_name(const char *n) { return n && sp_streq(n, "Object"); }   /* Object alone: the top level's constants */
static inline int is_object_root(const char *n) { return bn_has(n, BN_P_IS_OBJECT_ROOT); }    /* Object Kernel BasicObject: the classes every object has */
int is_send_family(const char *n);    /* send __send__ public_send */
extern const char *const send_family_names[];   /* the names is_send_family answers, NULL-terminated */
extern const char *const method_object_maker_names[];   /* the names is_method_object_maker answers, NULL-terminated */
extern const char *const bound_method_maker_names[];    /* the names is_bound_method_maker answers, NULL-terminated */
const char *method_defined_name_at(int i);   /* method_defined? and its public_/private_/protected_ forms, NULL past the last */
const char *method_list_name_at(int i);   /* the lists a class answers of its instances' methods (the instance-method lists, then methods and its prefixed forms), NULL past the last */
const char *singleton_list_name_at(int i);   /* the lists an object answers of its own methods (singleton_methods, methods and its prefixed forms), NULL past the last */
static inline int is_public_send(const char *n) { return n && sp_streq(n, "public_send"); }    /* public_send, which enforces visibility */
extern const char *const dyn_ivar_set_names[]; /* send __send__ public_send instance_variable_set: may set an ivar by a name they are handed, NULL-terminated */
static inline int is_dyn_ivar_set_name(const char *n) { return bn_has(n, BN_DYN_IVAR_SET_NAME); } /* a name in dyn_ivar_set_names */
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
void builtin_span_join_block(const char *name, int *lo, int *hi);
int builtin_recv_owner_classes(const char *name, const char **out, int cap);
int builtin_method_names(const char *cls, const char **out, int cap);
int builtin_cmethod_known(const char *cls, const char *name);
int builtin_cmethod_takes_argc(const char *cls, const char *name, int argc);
int builtin_cmethod_known_any(const char *name);
int builtin_cmethod_name_any(const char *name);
/* Does some builtin class or module answer this name, for its instances or itself (`Time.now`), whether or not
   the program requires its library? */
int builtin_name_answered_any(const char *name);
int builtin_cmethod_span(const char *cls, const char *name, int with_block, int *lo, int *hi);
/* The class-side row (builtin_arity.inc) of builtin class cls's own class method `name`, found on its singleton
   chain as CRuby looks it up (File.foreach is IO's), of the core or a library the program has: NULL for none. */
const SpAritySpec *builtin_cmethod_row(const char *cls, const char *name);
/* What that method does with a block, as its row says: BU_UNPROVED where there is no row, or the probe could not
   tell. For BU_RUNS, *nyield the values a step yields (-1: they differ) and *ycls the first one's class (NULL: it
   differs); either may be NULL. */
BlockUse builtin_cmethod_block_use(const char *cls, const char *name, int *nyield, const char **ycls);
/* ...and of builtin class cls's instance method m, as the instance rows say (BAB): BU_UNPROVED where the probe
   did not prove it */
BlockUse builtin_method_block_use(const char *cls, const char *m, int *nyield, const char **ycls);
/* Does some builtin class's instance method m leave a block it is given unused, and none of them run or keep it? */
int builtin_name_ignores_block(const char *m);
int builtin_kernel_fn_span(const char *name, int with_block, int *lo, int *hi);
int kernel_fn_few_counts(const char *name, int *lo, int *hi);   /* the counts of exit, abort, sleep .., which that table lacks */
int kernel_fn_few_refuses(const char *name, int argc, char *exp, size_t n);
int builtin_super_cmethod_known(const char *cls, const char *name);
void builtin_cmethod_each(const char *cls, void (*fn)(void *, const char *), void *ud);
int builtin_io_method_known(const char *m);
int builtin_stat_method_known(const char *m);
const SpAritySpec *builtin_arity_spec_find(const char *cls, const char *name, int cside, int every_lib);
int builtin_arity_spec_row(const char *cls, const char *name, int cside,
                           int with_block, int argc, char *exp, size_t n);
/* a row's text for a call given a pattern and a block, where one of them is taken */
#define ARITY_EXP_BOTH "pattern or block"
void arity_exp_message(char *out, size_t n, int given, const char *exp);
const char *builtin_arity_expected(const char *cls, const char *name, int with_block, int argc,
                                   char *exp, size_t n);
int builtin_arity_admits(const char *cls, const char *name, int argc);
int builtin_arity_tables_agree(void);
static inline int is_method_name_reflection(const char *n) { return bn_has(n, BN_METHOD_NAME_REFLECTION); } /* send family, method public_method instance_method define_method define_singleton_method alias_method singleton_method respond_to? method_defined? */
static inline int is_code_eval_name(const char *n) { return bn_has(n, BN_CODE_EVAL_NAME); }  /* eval class_eval module_eval instance_eval: given its code as a String */
static inline int is_symbol_conversion(const char *n) { return n && (sp_streq(n, "to_sym") || sp_streq(n, "intern")); } /* to_sym intern: a Symbol made of a value */
int is_builtin_helper_name(const char *n); /* __x but not __x__: a builtins/ file's own helper */
int is_compiler_call_name(const char *n);  /* a desugar's own call: a helper's name or ORPHANED_CALL_NAME */
int is_opaque_reaching_call(const char *n); /* send family, call, new, lambda/proc, freeze, eval, instance_/class_/module_*, *method* */
int is_async_code_entry(const char *recv, const char *n); /* Thread.new/start/fork, Fiber.new, trap, Signal.trap */
int is_deferred_block_call(const char *recv, const char *n); /* proc, Proc.new, define_method, at_exit, Enumerator.new, ...: the block runs later */
static inline int is_name_reader(const char *n) { return bn_has(n, BN_P_IS_NAME_READER); }    /* name to_s inspect: a Class's or Module's name */
static inline int is_plain_builtin_reader(const char *n) { return n && sp_streq(n, "name"); } /* name: every builtin with it reads a value */
static inline int is_tap_alias(const char *n) { return bn_has(n, BN_P_IS_TAP_ALIAS); }      /* tap then yield_self */
/* Object's methods that answer from self alone, calling no other method of the receiver's */
static inline int object_self_only_method(const char *n) { return is_tap_alias(n) || (n && sp_streq(n, "itself")); }
static inline int is_tap_name(const char *n) { return n && sp_streq(n, "tap"); }       /* tap */
static inline int is_quantifier(const char *n) { return bn_has(n, BN_QUANTIFIER); }     /* all? any? none? one? */
static inline int is_name_error_class(const char *n) { return n && (sp_streq(n, "NameError") || sp_streq(n, "NoMethodError")); }   /* NameError NoMethodError: .new(msg, name, ...) */
static inline int is_no_method_error_class(const char *n) { return n && sp_streq(n, "NoMethodError"); }   /* NoMethodError: .new(msg, name, args, ...) */
static inline int is_set_op(const char *n) { return bn_has(n, BN_SET_OP); }         /* & intersection | union - difference */
static inline int is_combination_family(const char *n) { return bn_has(n, BN_COMBINATION_FAMILY); }  /* combination permutation repeated_combination repeated_permutation */
/* the visibility word a call names: module_function first, so that a
   method visibility is `visibility_of_name(n) > BVIS_MODULE_FUNCTION` */
enum { BVIS_MODULE_FUNCTION = 1, BVIS_PUBLIC, BVIS_PRIVATE, BVIS_PROTECTED };
int visibility_of_name(const char *n);    /* module_function public private protected: BVIS_*, else 0 */
static inline int is_select_bang(const char *n) { return bn_has(n, BN_SELECT_BANG); }    /* select! filter! keep_if reject! delete_if: the in-place filters */
static inline int is_each_name(const char *n) { return n && sp_streq(n, "each"); } /* each */
static inline int is_each_entry(const char *n) { return n && sp_streq(n, "each_entry"); } /* each_entry */
int is_find_all_name(const char *n); /* find_all selects elements even on a Hash */
static inline int is_find_index(const char *n) { return n && sp_streq(n, "find_index"); } /* find_index */
static inline int is_range_member_walk(const char *n) { return bn_has(n, BN_P_IS_RANGE_MEMBER_WALK); } /* each each_entry step: a Range's block walks of its members */
static inline int is_stop_walk(const char *n) { return bn_has(n, BN_STOP_WALK); } /* find detect take_while find_index each_with_index any? all? none? one?: walks that stop at the block's answer */
static inline int is_each_walk(const char *n) { return bn_has(n, BN_P_IS_EACH_WALK); }      /* each each_entry reverse_each */
static inline int is_index_query(const char *n) { return bn_has(n, BN_P_IS_INDEX_QUERY); }    /* find_index index rindex */
static inline int is_itself_name(const char *n) { return n && sp_streq(n, "itself"); }    /* itself */

static inline int is_run_grouping(const char *n) { return n && (sp_streq(n, "chunk_while") || sp_streq(n, "slice_when") || sp_streq(n, "slice_before") || sp_streq(n, "slice_after") || sp_streq(n, "chunk")); }   /* chunk_while slice_when slice_before slice_after chunk */
static inline int is_self_copy(const char *n) { return bn_has(n, BN_SELF_COPY); }      /* freeze dup clone itself: the receiver, or a copy of it */
static inline int is_step_call(const char *n) { return n && sp_streq(n, "step"); }       /* step: Numeric#step and Range#step */
static inline int is_int_step(const char *n) { return bn_has(n, BN_P_IS_INT_STEP); }       /* times upto downto: Integer's counting iterators */
static inline int is_equality_name(const char *n) { return bn_has(n, BN_P_IS_EQUALITY_NAME); }  /* equal? eql? == */
static inline int is_bits_query(const char *n) { return bn_has(n, BN_P_IS_BITS_QUERY); }     /* allbits? anybits? nobits? */
static inline int is_count_alias(const char *n) { return bn_has(n, BN_P_IS_COUNT_ALIAS); }    /* length size count */
static inline int is_class_eval_family(const char *n) { return bn_has(n, BN_CLASS_EVAL_FAMILY); }  /* class_eval module_eval class_exec module_exec */
static inline int is_class_exec_name(const char *n) { return n && (sp_streq(n, "class_exec") || sp_streq(n, "module_exec")); }    /* class_exec module_exec */
static inline int is_class_eval_text_name(const char *n) { return n && (sp_streq(n, "class_eval") || sp_streq(n, "module_eval")); }  /* class_eval module_eval: run a String as the body's code */
int is_eval_frame_reader(const char *n);  /* eval and exec forms, binding, __dir__: read an eval's frame */
static inline int is_eval_exec_family(const char *n) { return n && (is_class_eval_family(n) || sp_streq(n, "instance_eval") || sp_streq(n, "instance_exec")); }   /* class/module/instance eval and exec */
static inline int is_key_query(const char *n) { return bn_has(n, BN_KEY_QUERY); }      /* key? has_key? include? member?: Hash/ENV membership aliases */
static inline int is_value_query(const char *n) { return n && (sp_streq(n, "value?") || sp_streq(n, "has_value?")); } /* value? has_value?: Hash value membership aliases */
static inline int is_rebinding_reach_call(const char *n) { return bn_has(n, BN_REBINDING_REACH_CALL); } /* call () send instance_variable_set instance_eval yield...: code the walk cannot see */
static inline int is_to_s_name(const char *n) { return n && sp_streq(n, "to_s"); }
static inline int is_message_name(const char *n) { return n && sp_streq(n, "message"); }
static inline int is_range_membership(const char *n) { return bn_has(n, BN_RANGE_MEMBERSHIP); } /* cover? include? member? ===: Range membership predicates */
static inline int is_each_walk_or_with_index(const char *n) { return bn_has(n, BN_EACH_WALK_OR_WITH_INDEX); } /* each each_entry reverse_each each_with_index */
static inline int is_call_or_yield(const char *n) { return bn_has(n, BN_CALL_OR_YIELD); }  /* call () [] yield: is_call_alias's names and yield */
static inline int is_proc_invoke(const char *n) { return is_call_or_yield(n) || is_case_eq(n); }    /* call () [] yield ===: every name that invokes a Proc */
static inline int is_quantifier_or_count(const char *n) { return bn_has(n, BN_QUANTIFIER_OR_COUNT); }  /* all? any? none? one? count: is_quantifier's names and count */
static inline int is_array_self_mutator0(const char *n) { return bn_has(n, BN_P_IS_ARRAY_SELF_MUTATOR0); }   /* push append unshift: a bare call answering the Array itself */
static inline int is_push_unshift(const char *n) { return bn_has(n, BN_PUSH_UNSHIFT); }   /* << push append unshift: is_push_alias's names and unshift */
int is_load_path_write(const char *n); /* << push append unshift prepend concat: the calls that add to $LOAD_PATH */
int is_poly_object_surface_name(const char *n); /* hash object_id __id__ instance_variables: a boxed receiver's call is emitted as Object's builtin, whatever a reopened builtin defines */
static inline int is_identity_query(const char *n) { return bn_has(n, BN_IDENTITY_QUERY); } /* equal? object_id __id__ frozen?: tells an object from its copy */
int is_string_boxed_reader(const char *n);
int string_boxed_reader_arity(const char *n);
static inline int is_len_alias(const char *n) { return n && (sp_streq(n, "length") || sp_streq(n, "size")); }      /* length size */
static inline int is_length_spelling(const char *n) { return bn_has(n, BN_P_IS_LENGTH_SPELLING); } /* size count empty? */
static inline int is_difference_spelling(const char *n) { return n && sp_streq(n, "difference"); } /* difference */
static inline int is_str_each_iter(const char *n) { return bn_has(n, BN_STR_EACH_ITER); }  /* each_char each_line each_byte each_codepoint: String's element iterators */
static inline int is_str_line_method(const char *name) { return name && (sp_streq(name, "lines") || sp_streq(name, "each_line")); } /* String's lines and each_line */
static inline int is_freeze_name(const char *n) { return n && sp_streq(n, "freeze"); }    /* freeze */
static inline int is_str_string_yield(const char *n) { return bn_has(n, BN_STR_STRING_YIELD); } /* each_char each_line upto chars lines split scrub: String methods whose block takes a String */
static inline int is_unpack_name(const char *n) { return n && sp_streq(n, "unpack"); } /* unpack: a String decoded into values, which a block takes one by one */
static inline int is_catch_name(const char *n) { return n && sp_streq(n, "catch"); } /* catch: a tagged non-local jump target */
static inline int is_throw_name(const char *n) { return n && sp_streq(n, "throw"); } /* throw: a tagged non-local jump */
static inline int is_exit_name(const char *n) { return n && (sp_streq(n, "exit") || sp_streq(n, "exit!")); } /* exit exit!: ends the program, by a SystemExit or at once */

static inline int is_fork_name(const char *n) { return n && sp_streq(n, "fork"); } /* fork: a child process */

static inline int is_system_name(const char *n) { return n && sp_streq(n, "system"); } /* system: a command in a subshell */

static inline int is_kernel_conversion_name(const char *n) { return bn_has(n, BN_KERNEL_CONVERSION_NAME); } /* Integer Float String Array Hash Rational Complex: Kernel's conversion functions */
int is_diverging_call(const char *n); /* raise fail throw exit exit! abort: a Kernel call that never returns */
static inline int is_block_loop_method(const char *n) { return bn_has(n, BN_BLOCK_LOOP_METHOD); } /* times each upto downto step loop each_with_index: a block run an unbounded number of times */
int is_block_value_dropped_iter(const char *n); /* the above, each_entry reverse_each each_slice each_cons each_char each_line each_byte each_codepoint each_key each_value each_pair each_with_object: a builtin iterator that answers its receiver, a memo or nil, never its block's value */

static inline int is_each_window(const char *n) { return n && (sp_streq(n, "each_cons") || sp_streq(n, "each_slice")); } /* each_cons each_slice: consecutive or disjoint element windows */
static inline int is_sum_name(const char *n) { return n && sp_streq(n, "sum"); }
static inline int is_reduce_alias(const char *n) { return n && (sp_streq(n, "inject") || sp_streq(n, "reduce")); } /* inject reduce: Enumerable reduction aliases */
/* priority stop? wakeup run (no argument), name= report_on_exception= abort_on_exception= priority= (one):
   the Thread methods a boxed receiver calls through sp_poly_thread_*, the helper's name or NULL */
const char *boxed_thread_method_fn(const char *n, int argc);
static inline int is_minmax_query(const char *n) { return n && (sp_streq(n, "min") || sp_streq(n, "max")); } /* min max: extrema queries */
static inline int is_minmax_pair(const char *n) { return n && sp_streq(n, "minmax"); } /* minmax: both extrema in one answer */
static inline int is_endpoint_query(const char *n) { return n && (sp_streq(n, "first") || sp_streq(n, "last")); } /* first last: collection or Range endpoints */
static inline int is_endpoint_first(const char *n) { return n && sp_streq(n, "first"); } /* first: the endpoint at the front (element 0) */
static inline int is_map_alias(const char *n) { return n && (sp_streq(n, "map") || sp_streq(n, "collect")); } /* map collect: Enumerable transformation aliases */
static inline int is_instance_eval_family(const char *n) { return n && (sp_streq(n, "instance_eval") || sp_streq(n, "instance_exec")); } /* instance_eval instance_exec */
static inline int is_reflective_access(const char *n) { return bn_has(n, BN_REFLECTIVE_ACCESS); } /* instance_variable_get/set, class_variable_get/set, const_get/set, remove_* */
static inline int is_unspelled_ivar_writer(const char *n) { return bn_has(n, BN_UNSPELLED_IVAR_WRITER); } /* instance_variable_set, instance_eval/exec, define_singleton_method, Marshal, YAML, Psych */
int is_object_reach_reflection(const char *n); /* the ivar reflections, sends and method lookups, instance_eval/exec, to_enum, method */
int is_name_checked_call(const char *n); /* CRuby's answer turns on the name given: a NameError for one not allowed or not there */
static inline int is_reflective_listing(const char *n) { return bn_has(n, BN_P_IS_REFLECTIVE_LISTING); } /* instance_variables class_variables constants */
static inline int is_local_reflection(const char *n) { return bn_has(n, BN_LOCAL_REFLECTION); } /* eval binding local_variable_get/set local_variables */
static inline int is_find_alias(const char *n) { return n && (sp_streq(n, "find") || sp_streq(n, "detect")); } /* find detect: Enumerable search aliases */

static inline int is_text_conversion(const char *n) { return n && (sp_streq(n, "to_s") || sp_streq(n, "inspect")); } /* inspect to_s */
static inline int is_slice_alias(const char *n) { return n && (sp_streq(n, "[]") || sp_streq(n, "slice")); } /* [] slice */
static inline int is_seq_index_call(const char *n) { return is_slice_alias(n) || (n && (sp_streq(n, "[]=") || sp_streq(n, "slice!") || sp_streq(n, "byteslice"))); } /* [] []= slice slice! byteslice: an Array or String index */
static inline int is_shift_op(const char *n) { return n && (sp_streq(n, "<<") || sp_streq(n, ">>")); } /* << >> */
static inline int is_hash_merge_bang(const char *n) { return n && (sp_streq(n, "merge!") || sp_streq(n, "update")); } /* merge! update */
static inline int is_hash_merge(const char *n) { return n && (sp_streq(n, "merge") || is_hash_merge_bang(n)); } /* merge merge! update */
static inline int is_membership_alias(const char *n) { return n && (sp_streq(n, "include?") || sp_streq(n, "member?")); } /* include? member? */
static inline int is_each_gen_reader(const char *n) { return n && (is_each_window(n) || sp_streq(n, "each_with_index") || sp_streq(n, "find_index")); }  /* each_slice each_cons each_with_index find_index */
static inline int is_eql_or_equal(const char *n) { return n && (sp_streq(n, "equal?") || sp_streq(n, "eql?")); } /* eql? equal? */
static inline int is_equal_name(const char *n) { return n && sp_streq(n, "equal?"); }   /* equal? */
static inline int is_eqeq_name(const char *n) { return n && sp_streq(n, "=="); }    /* == */
static inline int is_neq_name(const char *n) { return n && sp_streq(n, "!="); }     /* != */
static inline int is_affix_query(const char *n) { return n && (sp_streq(n, "start_with?") || sp_streq(n, "end_with?")); } /* start_with? end_with? */
static inline int is_delete_affix_bang(const char *n) { return n && (sp_streq(n, "delete_prefix!") || sp_streq(n, "delete_suffix!")); } /* delete_prefix! delete_suffix! */
static inline int is_flat_map_alias(const char *n) { return n && (sp_streq(n, "flat_map") || sp_streq(n, "collect_concat")); } /* flat_map collect_concat */
static inline int is_extrema_by(const char *n) { return n && (sp_streq(n, "min_by") || sp_streq(n, "max_by")); } /* min_by max_by */
static inline int is_rational_part_name(const char *n) { return n && (sp_streq(n, "numerator") || sp_streq(n, "denominator")); } /* numerator denominator */
static inline int is_substitution(const char *n) { return n && (sp_streq(n, "gsub") || sp_streq(n, "sub")); } /* gsub sub */
static inline int is_substitution_bang(const char *n) { return n && (sp_streq(n, "gsub!") || sp_streq(n, "sub!")); } /* gsub! sub! */
/* The argument-taking transforms with a direct statement writeback. */
int is_str_statement_transform(const char *n);
static inline int is_str_reassign_mutator(const char *n) { return bn_has(n, BN_STR_REASSIGN_MUTATOR); } /* prepend << concat replace delete_prefix! delete_suffix! */
static inline int is_aref_name(const char *n) { return n && sp_streq(n, "[]"); }         /* []: an element read */
static inline int is_at_name(const char *n) { return n && sp_streq(n, "at"); } /* at: one index, never a slice */
static inline int is_element_at_alias(const char *n) { return is_aref_name(n) || is_at_name(n); } /* [] at */
static inline int is_uniq_family(const char *n) { return n && (sp_streq(n, "uniq") || sp_streq(n, "uniq!")); } /* uniq uniq! */
static inline int is_map_bang_alias(const char *n) { return n && (sp_streq(n, "map!") || sp_streq(n, "collect!")); } /* collect! map! */
static inline int is_each_or_pair(const char *n) { return n && (sp_streq(n, "each") || sp_streq(n, "each_pair")); } /* each each_pair */
static inline int is_proc_constructor(const char *n) { return n && (sp_streq(n, "proc") || sp_streq(n, "lambda")); } /* lambda proc */
static inline int is_lambda_constructor(const char *n) { return n && sp_streq(n, "lambda"); } /* lambda */

static inline int is_inspect_print(const char *n) { return n && (sp_streq(n, "p") || sp_streq(n, "pp")); } /* p pp */
static inline int is_then_alias(const char *n) { return n && (sp_streq(n, "then") || sp_streq(n, "yield_self")); } /* then yield_self */
static inline int is_intersection_alias(const char *n) { return n && (sp_streq(n, "&") || sp_streq(n, "intersection")); } /* & intersection */
static inline int is_add_sub(const char *n) { return n && (sp_streq(n, "+") || sp_streq(n, "-")); } /* + - */
static inline int is_store_alias(const char *n) { return n && (sp_streq(n, "[]=") || sp_streq(n, "store")); } /* []= store */
static inline int is_hash_default_setter(const char *n) { return n && sp_streq(n, "default="); } /* default= */
static inline int is_pop_shift(const char *n) { return n && (sp_streq(n, "pop") || sp_streq(n, "shift")); } /* pop shift */
static inline int is_prepend_alias(const char *n) { return n && (sp_streq(n, "unshift") || sp_streq(n, "prepend")); } /* prepend unshift */
static inline int is_text_print(const char *n) { return n && (sp_streq(n, "puts") || sp_streq(n, "print")); } /* print puts */
static inline int is_printf_name(const char *n) { return n && sp_streq(n, "printf"); } /* printf: formats its operands, then writes them */
static inline int is_union_alias(const char *n) { return n && (sp_streq(n, "|") || sp_streq(n, "union")); } /* union | */
static inline int is_eq_or_ne(const char *n) { return is_eqeq_name(n) || is_neq_name(n); } /* != == */
static inline int is_size_or_count(const char *n) { return n && (sp_streq(n, "size") || sp_streq(n, "count")); } /* count size */
static inline int is_bounded_int_step(const char *n) { return n && (sp_streq(n, "upto") || sp_streq(n, "downto")); } /* downto upto */
static inline int is_upto_name(const char *n) { return n && sp_streq(n, "upto"); }      /* upto */

static inline int is_indexed_each(const char *n) { return n && (sp_streq(n, "each_index") || sp_streq(n, "each_with_index")); } /* each_index each_with_index */
static inline int is_to_array_alias(const char *n) { return n && (sp_streq(n, "to_a") || sp_streq(n, "entries")); } /* entries to_a */
static inline int is_match_p_name(const char *n) { return n && sp_streq(n, "match?"); }   /* match? */
int is_record_class_builder(const char *recv, const char *meth); /* Struct.new, Data.define */
int is_data_class_builder(const char *recv, const char *meth);   /* Data.define */
int is_record_class_cmethod(const char *n, int data); /* new [] members inspect keyword_init? (not on a Data class) */
const char *record_class_cmethod_name(int i, int data); /* the i-th of them beyond new and inspect, NULL after the last */
static inline int is_record_class_cmethod_with_args(const char *n) { return n && (sp_streq(n, "new") || sp_streq(n, "[]")); } /* new [] */
static inline int is_record_block_self_cmethod(const char *n) { return n && (sp_streq(n, "members") || sp_streq(n, "keyword_init?")); } /* members keyword_init? */
int is_class_new(const char *recv, const char *meth); /* Class.new */
int is_module_new(const char *recv, const char *meth); /* Module.new */
int is_class_builder(const char *recv, const char *meth); /* Struct.new, Data.define, Class.new, Module.new */
int is_value_constructor(const char *recv, const char *meth); /* Hash.new, Array.new, String.new, Object.new */
int is_array_new(const char *recv, const char *meth); /* Array.new */
static inline int is_array_class_name(const char *n) { return n && sp_streq(n, "Array"); } /* Array */
static inline int is_string_index(const char *n) { return n && (sp_streq(n, "index") || sp_streq(n, "rindex")); } /* index rindex */
static inline int is_rindex_name(const char *n) { return n && sp_streq(n, "rindex"); }  /* rindex */
static inline int is_modulo_alias(const char *n) { return n && (sp_streq(n, "%") || sp_streq(n, "modulo")); } /* % modulo */
static inline int is_append_concat(const char *n) { return n && (sp_streq(n, "<<") || sp_streq(n, "concat")); } /* << concat */
static inline int is_socket_address(const char *n) { return n && (sp_streq(n, "addr") || sp_streq(n, "peeraddr")); } /* addr peeraddr */
int is_socket_send_argc(int argc); /* send(mesg, flags[, dest_sockaddr | host, port]) */
static inline int is_attr_writer_family(const char *n) { return n && (sp_streq(n, "attr_writer") || sp_streq(n, "attr_accessor")); } /* attr_accessor attr_writer */
static inline int is_take_drop(const char *n) { return n && (sp_streq(n, "take") || sp_streq(n, "drop")); } /* drop take */
static inline int is_byte_codepoint_each(const char *n) { return n && (sp_streq(n, "each_byte") || sp_streq(n, "each_codepoint")); } /* each_byte each_codepoint */
static inline int is_with_index_alias(const char *n) { return n && (sp_streq(n, "with_index") || sp_streq(n, "each_with_index")); } /* each_with_index with_index */
static inline int is_freeze_family(const char *n) { return n && (sp_streq(n, "freeze") || sp_streq(n, "frozen?")); } /* freeze frozen? */
static inline int is_bivar_access(const char *n) { return bn_has(n, BN_P_IS_BIVAR_ACCESS); }  /* __bivar_get __bivar_set __bivar_defined */
static inline int is_ivar_reflection_name(const char *n) { return bn_has(n, BN_IVAR_REFLECTION_NAME); } /* instance_variable_get/set/defined?, instance_variables, remove_instance_variable */
static inline int is_object_copy(const char *n) { return n && (sp_streq(n, "dup") || sp_streq(n, "clone")); }   /* dup clone */
static inline int is_ivar_set_name(const char *n) { return n && sp_streq(n, "instance_variable_set"); } /* instance_variable_set */
int is_marshal_dump(const char *recv, const char *meth); /* Marshal.dump */
int is_marshal_load(const char *recv, const char *meth); /* Marshal.load */
int is_marshal_load_hook(const char *n, int cmethod); /* marshal_load (instance), _load (class method): what rebuilds an object from a stream */
int is_object_loader(const char *recv, const char *meth, int argc); /* Marshal.load/restore, YAML/Psych.load family, JSON.load, JSON.parse with options, ObjectSpace._id2ref */
static inline int is_method_bind_name(const char *n) { return is_bind_name(n) || is_bind_call(n); } /* bind bind_call */
static inline int is_source_location_name(const char *n) { return n && sp_streq(n, "source_location"); } /* source_location */
int is_timeout_call(const char *recv, const char *meth); /* Timeout.timeout(sec, klass) */
static inline int is_exception_ctor_name(const char *n) { return n && sp_streq(n, "exception"); } /* exception */
static inline int class_object_universal_method(const char *n) { return bn_has(n, BN_CLASS_OBJ_UNIVERSAL); } /* Class's public instance methods beyond Object's: new superclass ancestors attr ... */
const char *class_object_universal_name(int i); /* ...the i-th of them, NULL past the last */
static inline int class_only_method(const char *n) { return bn_has(n, BN_CLASS_ONLY_METHOD); } /* new allocate attached_object subclasses superclass: not a module object's */
int class_object_private_method(const char *n, int is_module); /* Class's or Module's private ones beyond Object's: included private ... */
int class_object_answers_builtin(const char *n, int is_module); /* one of the two a class (module) object answers */
int class_object_builtin_responds(const char *n, int is_module, int exc, int record); /* ...to respond_to?, with exception and a record class's own */
static inline int is_enumerator_maker(const char *n) { return n && (sp_streq(n, "to_enum") || sp_streq(n, "enum_for")); } /* to_enum enum_for */
static inline int is_allocate_name(const char *n) { return n && sp_streq(n, "allocate"); } /* allocate */
static inline int is_ivar_remove_name(const char *n) { return n && sp_streq(n, "remove_instance_variable"); } /* remove_instance_variable */
static inline int is_ivar_list_name(const char *n) { return n && sp_streq(n, "instance_variables"); } /* instance_variables */
int is_format_call_name(const char *n); /* format sprintf printf: formats its operands, %p among them (String#% too: is_mod_operator on a String receiver) */
static inline int is_ivar_presence_read(const char *n) { return is_ivar_list_name(n) || (n && sp_streq(n, "instance_variable_defined?")) || is_ivar_remove_name(n) || is_inspect_name(n) || is_inspect_print(n); } /* instance_variables instance_variable_defined? remove_instance_variable inspect p pp */
int is_bivar_keyed_class(const char *n);  /* Array Hash Random */
static inline int is_string_class_name(const char *n) { return n && sp_streq(n, "String"); }   /* String */
const char *handle_attr_store(const char *n, int write); /* Thread Fiber: thread_variable_get/_set, __storage_get/_set */
static inline int is_frozen_value_class(const char *n) { return bn_has(n, BN_FROZEN_VALUE_CLASS); } /* Integer Float Symbol NilClass TrueClass FalseClass Range */
static inline int is_nonblock_io(const char *n) { return n && (sp_streq(n, "read_nonblock") || sp_streq(n, "write_nonblock")); } /* read_nonblock write_nonblock */
static inline int is_io_read(const char *n) { return n && sp_streq(n, "read"); } /* read */
static inline int is_io_sysread(const char *n) { return n && sp_streq(n, "sysread"); }
int io_output_buffer_pos(const char *n);

static inline int is_mul_or_pow(const char *n) { return n && (sp_streq(n, "*") || sp_streq(n, "**")); } /* * ** */
static inline int is_unary_sign(const char *n) { return n && (sp_streq(n, "-@") || sp_streq(n, "+@")); } /* +@ -@ */
static inline int is_unary_minus(const char *n) { return n && sp_streq(n, "-@"); } /* -@ */
static inline int is_casecmp_predicate(const char *n) { return n && sp_streq(n, "casecmp?"); }
static inline int is_casecmp_family(const char *n) { return (n && sp_streq(n, "casecmp")) || is_casecmp_predicate(n); } /* casecmp casecmp? */
/* String#to_i([base]), #hex, #oct: the parses promote mode reads as a
   Bignum past sp_int */
int str_int_promotes(const char *n, int argc);
static inline int is_hash_key_value_each(const char *n) { return n && (sp_streq(n, "each_value") || sp_streq(n, "each_key")); } /* each_key each_value */
static inline int is_encoding_mutator(const char *n) { return n && (sp_streq(n, "force_encoding") || sp_streq(n, "encode!")); } /* encode! force_encoding */
/* the most arguments the arms serve: force_encoding's one (two read as a
   refusal), encode!'s two encodings and its option hash */
static inline int encoding_mutator_max_argc(const char *n) { return sp_streq(n, "encode!") ? 3 : 2; }
static inline int is_range_end_reader(const char *n) { return n && (sp_streq(n, "end") || sp_streq(n, "last")); } /* end last */
static inline int is_range_end_value(const char *n) { return is_range_end_reader(n) || (n && sp_streq(n, "max")); } /* end last max, without a count */
static inline int is_raise_alias(const char *n) { return n && (sp_streq(n, "raise") || sp_streq(n, "fail")); } /* fail raise */
static inline int is_unary_plus(const char *n) { return n && sp_streq(n, "+@"); } /* +@ */
static inline int is_loop_name(const char *n) { return n && sp_streq(n, "loop"); } /* loop */
static inline int is_kernel_open_name(const char *n) { return n && sp_streq(n, "open"); } /* open */
static inline int is_kernel_eval_name(const char *n) { return n && sp_streq(n, "eval"); } /* eval */
static inline int is_first_or_take(const char *n) { return n && (sp_streq(n, "first") || sp_streq(n, "take")); } /* first take */
static inline int is_lazy_force(const char *n) { return n && (sp_streq(n, "to_a") || sp_streq(n, "force")); } /* force to_a */
static inline int is_lazy_first(const char *n) { return n && sp_streq(n, "first"); } /* first */
static inline int is_local_time(const char *n) { return n && (sp_streq(n, "localtime") || sp_streq(n, "getlocal")); } /* getlocal localtime */
static inline int is_utc_alias(const char *n) { return n && (sp_streq(n, "utc") || sp_streq(n, "gmtime")); } /* gmtime utc */
static inline int is_line_read(const char *n) { return n && (sp_streq(n, "gets") || sp_streq(n, "readline")); } /* gets readline */
static inline int is_open_constructor(const char *n) { return n && (sp_streq(n, "open") || sp_streq(n, "new")); } /* new open */
/* Does class method cls.n, given a block, yield a handle it closes when the block ends any way (File.open,
   Dir.open)? */
int cmethod_block_closes_handle(const char *cls, const char *n);

static inline int is_succ_alias(const char *n) { return n && (sp_streq(n, "succ") || sp_streq(n, "next")); } /* next succ */

static inline int is_io_desc_control(const char *n) { return n && (sp_streq(n, "fcntl") || sp_streq(n, "sysseek") || sp_streq(n, "flock") || sp_streq(n, "advise")); } /* the descriptor controls with an arm beside a program's own (PB_IO_DESC); ioctl has one of its own */
static inline int is_io_offset_move(const char *n) { return n && (sp_streq(n, "pos=") || sp_streq(n, "sysseek")); } /* pos= sysseek: the descriptor-control calls (boxed_desc_control_arity) whose first argument is an offset, NUM2OFFT-converted */
static inline int is_sort_family(const char *n) { return n && (sp_streq(n, "sort") || sp_streq(n, "sort!")); } /* sort sort! */
static inline int is_hash_transform_bang(const char *n) { return n && (sp_streq(n, "transform_values!") || sp_streq(n, "transform_keys!")); }
static inline int is_hash_transform(const char *n) { return n && (sp_streq(n, "transform_values") || sp_streq(n, "transform_keys")); } /* transform_values transform_keys */
static inline int is_transform_keys_family(const char *n) { return n && (sp_streq(n, "transform_keys") || sp_streq(n, "transform_keys!")); } /* transform_keys transform_keys! */
static inline int is_fallback_block_call(const char *n) { return bn_has(n, BN_P_IS_FALLBACK_BLOCK_CALL); } /* fetch delete fetch_values: the block is the fallback */
static inline int is_delete_name(const char *n) { return n && sp_streq(n, "delete"); }       /* delete: removal by key (ENV's missing-key block answers) */
static inline int is_io_syswrite(const char *n) { return n && sp_streq(n, "syswrite"); }
static inline int is_io_write(const char *n) { return (n && sp_streq(n, "write")) || is_io_syswrite(n); } /* syswrite write */
static inline int is_to_integer(const char *n) { return n && (sp_streq(n, "to_i") || sp_streq(n, "to_int")); } /* to_i to_int */
static inline int is_match_operator(const char *n) { return n && (sp_streq(n, "=~") || sp_streq(n, "!~")); } /* !~ =~ */
int is_identifier_method_name(const char *n); /* a method name written as an identifier: no setter, operator or `[]` */
static inline int is_binary_operator(const char *n) { return bn_has(n, BN_BINARY_OPERATOR); } /* == != eql? equal? === =~ <=> < <= > >= + - * / % ** << >> & | ^ */
static inline int is_object_receiver_handoff(const char *n) { return bn_has(n, BN_OBJECT_RECEIVER_HANDOFF); } /* to_enum enum_for instance_eval instance_exec method public_method */
static inline int is_div_or_mod(const char *n) { return n && (sp_streq(n, "/") || sp_streq(n, "%")); } /* % / */
static inline int is_fdiv_name(const char *n) { return n && sp_streq(n, "fdiv"); } /* floating quotient */
static inline int is_div_name(const char *n) { return n && sp_streq(n, "div"); } /* div: the named floored quotient */
static inline int is_divmod_name(const char *n) { return n && sp_streq(n, "divmod"); } /* divmod: the [quotient, modulo] pair */
static inline int is_modulo_name(const char *n) { return n && sp_streq(n, "modulo"); } /* modulo: the named method, not the % operator */
static inline int is_mod_operator(const char *n) { return n && sp_streq(n, "%"); } /* %: the operator */
static inline int is_add_or_mul(const char *n) { return n && (sp_streq(n, "+") || sp_streq(n, "*")); } /* * + */
static inline int is_push_operator(const char *n) { return n && (sp_streq(n, "<<") || sp_streq(n, "push")); } /* << push */
static inline int is_queue_push_name(const char *n) { return is_push_operator(n) || (n && sp_streq(n, "enq")); } /* << push enq: Queue push aliases */
static inline int is_eq_or_eql(const char *n) { return n && (sp_streq(n, "==") || sp_streq(n, "eql?")); } /* == eql? */
static inline int is_element_access(const char *n) { return n && (sp_streq(n, "[]") || sp_streq(n, "[]=")); } /* [] []= */
static inline int is_index_assign(const char *n) { return n && sp_streq(n, "[]="); } /* []= */
int is_writer_name(const char *n); /* name= []=, not == != <= >= === */
const char *typed_array_adapter_op(const char *n); /* [] get, []= set, push: a typed array's Method adapter */
static inline int is_fill_name(const char *n) { return n && sp_streq(n, "fill"); }        /* fill */

static inline int is_current_method(const char *n) { return n && (sp_streq(n, "__method__") || sp_streq(n, "__callee__")); } /* __callee__ __method__ */
static inline int is_struct_constructor(const char *n) { return n && (sp_streq(n, "new") || sp_streq(n, "[]")); } /* new [] */
static inline int is_attr_reader_family(const char *n) { return n && (sp_streq(n, "attr_accessor") || sp_streq(n, "attr_reader")); } /* attr_accessor attr_reader */
static inline int is_range_bound_reader(const char *n) { return n && (sp_streq(n, "begin") || sp_streq(n, "end")); } /* begin end */

static inline int is_exception_full_message(const char *n) { return n && (sp_streq(n, "full_message") || sp_streq(n, "detailed_message")); } /* detailed_message full_message */
static inline int is_each_or_index(const char *n) { return n && (sp_streq(n, "each") || sp_streq(n, "each_with_index")); } /* each each_with_index */
static inline int is_with_object_alias(const char *n) { return n && (sp_streq(n, "each_with_object") || sp_streq(n, "with_object")); } /* each_with_object with_object */
static inline int is_exist_alias(const char *n) { return n && (sp_streq(n, "exist?") || sp_streq(n, "exists?")); } /* exist? exists? */
static inline int is_select_alias(const char *n) { return n && (sp_streq(n, "select") || sp_streq(n, "filter")); } /* filter select */
static inline int is_format_alias(const char *n) { return n && (sp_streq(n, "format") || sp_streq(n, "sprintf")); } /* format sprintf */
static inline int is_initialize_name(const char *n) { return n && sp_streq(n, "initialize"); } /* initialize */
int is_initialize_family(const char *n); /* initialize initialize_copy */
static inline int is_initialize_copy_name(const char *n) { return n && sp_streq(n, "initialize_copy"); } /* initialize_copy */
static inline int is_initialize_copy_hook(const char *n) { return n && (sp_streq(n, "initialize_clone") || sp_streq(n, "initialize_dup")); } /* initialize_clone initialize_dup */
static inline int is_initialize_hook_name(const char *n) { return is_initialize_family(n) || is_initialize_copy_hook(n); } /* initialize initialize_copy initialize_clone initialize_dup: private on every class, defined or not */

static inline int is_iso8601_alias(const char *n) { return n && (sp_streq(n, "iso8601") || sp_streq(n, "xmlschema")); } /* iso8601 xmlschema */
static inline int is_rfc2822_alias(const char *n) { return n && (sp_streq(n, "rfc2822") || sp_streq(n, "rfc822")); }   /* rfc2822 rfc822 */
static inline int is_time_native_format(const char *n) { return is_iso8601_alias(n) || (n && sp_streq(n, "httpdate")) || is_rfc2822_alias(n); }   /* iso8601 xmlschema httpdate rfc2822 rfc822: Time#x and Time.x the runtime answers once "time" is required */
static inline int is_time_answer_name(const char *n) { return n && (sp_streq(n, "utc") || sp_streq(n, "gmtime") || sp_streq(n, "getutc") || sp_streq(n, "getgm") || sp_streq(n, "gm") || sp_streq(n, "local") || sp_streq(n, "mktime")); }   /* getgm getutc gm gmtime local mktime utc: of the runtime's own methods only Time's (its class's) have these names; each answers a Time and takes no zone object */
static inline int is_time_parser_name(const char *n) { return (n && (sp_streq(n, "parse") || sp_streq(n, "strptime"))) || is_time_native_format(n); }   /* parse strptime and the native formats: Time's class-method parsers */
static inline int sock_const_always(const char *n) { return bn_has(n, BN_SOCK_CONST_ALWAYS); } /* Socket constants every platform defines */
static inline int is_exception_message(const char *n) { return n && (sp_streq(n, "message") || sp_streq(n, "to_s")); } /* message to_s */
static inline int is_socket_pair_alias(const char *n) { return n && (sp_streq(n, "pair") || sp_streq(n, "socketpair")); } /* pair socketpair */
static inline int is_partition_family(const char *n) { return n && (sp_streq(n, "partition") || sp_streq(n, "rpartition")); } /* partition rpartition */
static inline int is_to_rational(const char *n) { return n && (sp_streq(n, "to_r") || sp_streq(n, "rationalize")); } /* rationalize to_r */
static inline int is_rectangular_alias(const char *n) { return n && (sp_streq(n, "rect") || sp_streq(n, "rectangular")); } /* rect rectangular */
static inline int is_numeric_conversion(const char *n) { return n && (sp_streq(n, "to_i") || sp_streq(n, "to_f")); } /* to_f to_i */
static inline int is_remainder_family(const char *n) { return bn_has(n, BN_P_IS_REMAINDER_FAMILY); } /* % modulo remainder */
static inline int is_select_reject(const char *n) { return bn_has(n, BN_P_IS_SELECT_REJECT); } /* filter reject select */
static inline int is_bit_set_operator(const char *n) { return bn_has(n, BN_P_IS_BIT_SET_OPERATOR); } /* & - | */
static inline int is_find_or_take_while(const char *n) { return is_find_alias(n) || (n && sp_streq(n, "take_while")); } /* detect find take_while */
static inline int is_named_set_operator(const char *n) { return bn_has(n, BN_P_IS_NAMED_SET_OPERATOR); } /* difference intersection union */

static inline int is_select_reject_bang(const char *n) { return bn_has(n, BN_P_IS_SELECT_REJECT_BANG); } /* filter! reject! select! */
static inline int is_element_pick(const char *n) { return bn_has(n, BN_P_IS_ELEMENT_PICK); } /* first last sample */
static inline int is_extrema_family(const char *n) { return bn_has(n, BN_P_IS_EXTREMA_FAMILY); } /* max min minmax */
static inline int is_io_wait(const char *n) { return bn_has(n, BN_P_IS_IO_WAIT); } /* wait_priority wait_readable wait_writable */
static inline int is_match_family(const char *n) { return bn_has(n, BN_MATCH_FAMILY); } /* !~ =~ match match? */
static inline int is_integer_iteration(const char *n) { return bn_has(n, BN_INTEGER_ITERATION); } /* downto step times upto */
static inline int is_mixin_call(const char *n) { return bn_has(n, BN_P_IS_MIXIN_CALL); } /* include extend prepend */
/* The calls on a class's constant or self that answer neither the class nor
   a block of its own (comp_class_may_be_value): new allocate name to_s
   inspect === == ... respond_to? attr_* visibility. Not include, extend,
   prepend, private_constant, private_class_method and public_class_method:
   those answer their receiver. */
static inline int is_class_compare(const char *n) { return bn_has(n, BN_CLASS_COMPARE); }         /* == != equal? eql? */
static inline int is_eq_or_eqq_name(const char *n) { return is_class_compare(n) || is_case_eq(n); }        /* == != === eql? equal? */
static inline int is_print_display_name(const char *n) { return bn_has(n, BN_PRINT_DISPLAY_NAME); }    /* p pp print puts */
static inline int is_socket_class_name(const char *n) { return bn_has(n, BN_SOCKET_CLASS_NAME); }     /* Socket TCPServer TCPSocket UDPSocket UNIXServer UNIXSocket */
static inline int is_time_ctor_name(const char *n) { return bn_has(n, BN_TIME_CTOR_NAME); }        /* at gm local mktime now utc */
static inline int is_exc_receiver_kw_class(const char *n) { return bn_has(n, BN_EXC_RECEIVER_KW_CLASS); } /* FrozenError KeyError NameError NoMethodError */
static inline int is_send_or_method(const char *n) { return is_send_family(n) || (n && sp_streq(n, "method")); }        /* send __send__ public_send method */
static inline int is_class_plain_query(const char *n) { return bn_has(n, BN_CLASS_PLAIN_QUERY); }
static inline int is_class_self_answer(const char *n) { return bn_has(n, BN_CLASS_SELF_ANSWER); } /* include extend prepend private_class_method public_class_method private_constant public_constant remove_method undef_method: answer their receiver */
static inline int is_self_rebinding_call(const char *n) { return is_eval_exec_family(n) || (n && sp_streq(n, "define_singleton_method")); } /* instance_/class_/module_ eval and exec, define_singleton_method */
int is_block_self_call(const char *recv, const char *n); /* those, define_method, a class builder: the block's self is another object */
static inline int is_class_relatives_query(const char *n) { return bn_has(n, BN_CLASS_RELATIVES_QUERY); } /* ancestors superclass subclasses descendants included_modules */
static inline int is_ancestry_list_name(const char *n) { return n && (sp_streq(n, "ancestors") || sp_streq(n, "included_modules")); }     /* ancestors included_modules: the lists a class's mixins are in */
static inline int is_class_query(const char *n) { return n && sp_streq(n, "class"); } /* class */
static inline int is_nil_query(const char *n) { return n && sp_streq(n, "nil?"); } /* nil? */
static inline int is_method_owner_query(const char *n) { return n && sp_streq(n, "owner"); } /* owner */
static inline int is_instance_method_name(const char *n) { return n && (sp_streq(n, "instance_method") || sp_streq(n, "public_instance_method")); } /* instance_method public_instance_method */
int is_method_relocating_call(const char *n); /* alias_method remove_method instance_method public_instance_method */
int is_public_method_lookup(const char *n); /* public_instance_method public_method */
static inline int is_method_object_maker(const char *n) { return bn_has(n, BN_METHOD_OBJECT_MAKER); } /* method public_method singleton_method instance_method public_instance_method */
int is_bound_method_maker(const char *n);  /* method public_method: a Method of the receiver's own method */
static inline int is_super_method_name(const char *n) { return n && sp_streq(n, "super_method"); }   /* super_method: the Method one step up its owner's chain */
static inline int is_unbind_name(const char *n) { return n && sp_streq(n, "unbind"); }         /* unbind: the UnboundMethod of a Method */
/* const_get const_source_location nesting attached_object each_object eval binding */
static inline int is_constant_or_object_reflection(const char *n) { return bn_has(n, BN_CONSTANT_OR_OBJECT_REFLECTION); }
/* is_constant_or_object_reflection, constants, __const_get__ __const_defined__: a call that reaches a
   constant by a name it computes, or an object past the reads the program's syntax shows */
int is_const_reaching_name(const char *n);
static inline int is_const_set_name(const char *n) { return n && sp_streq(n, "const_set"); } /* const_set */
static inline int is_const_defined_name(const char *n) { return n && sp_streq(n, "const_defined?"); } /* const_defined? */
static inline int is_const_query_name(const char *n) { return (n && sp_streq(n, "const_get")) || is_const_defined_name(n) || (n && sp_streq(n, "const_source_location")); } /* const_get const_defined? const_source_location */
static inline int is_constants_list_name(const char *n) { return n && sp_streq(n, "constants"); } /* constants */
static inline int is_autoload_query_name(const char *n) { return n && sp_streq(n, "autoload?"); } /* autoload? */
static inline int is_stmt_output_name(const char *n) { return bn_has(n, BN_P_IS_STMT_OUTPUT_NAME); } /* puts print p */
static inline int is_class_body_acting_name(const char *n) { return bn_has(n, BN_CLASS_BODY_ACTING_NAME); } /* output, raise, exit and the like */
int is_definition_hook_name(const char *n); /* inherited included extended prepended method_added method_removed method_undefined their singleton forms const_added */
int is_enumerator_generator(const char *recv, const char *n); /* Enumerator.new: a generator block, whose value is thrown away */
static inline int is_pattern_protocol_name(const char *n) { return n && (sp_streq(n, "deconstruct") || sp_streq(n, "deconstruct_keys")); } /* deconstruct deconstruct_keys: what a case/in pattern calls */
static inline int is_module_hook_name(const char *n) { return bn_has(n, BN_MODULE_HOOK_NAME); } /* ...Class's and Module's: all but the singleton forms */
static inline int is_basic_object_hook_name(const char *n) { return bn_has(n, BN_P_IS_BASIC_OBJECT_HOOK_NAME); } /* ...BasicObject's: singleton_method_added singleton_method_removed singleton_method_undefined */
static inline int is_const_added_name(const char *n) { return n && sp_streq(n, "const_added"); } /* const_added */
int is_method_missing_name(const char *n); /* method_missing respond_to_missing?: what a call of a name an object has no method by runs */
extern const char METHOD_MISSING_NAME[];   /* "method_missing", the name a lookup of that method asks */
int is_method_missing_method(const char *n);   /* method_missing itself, not respond_to_missing? (is_method_missing_name) */
extern const char RESPOND_TO_MISSING_NAME[];   /* "respond_to_missing?", what a Method capture asks of a name it finds no method by */
extern const char MISSING_TO_STR_NAME[];   /* "__missing to_str", to_str by a class's method_missing (desugar_missing_to_ary) */
int is_respond_to_missing_method(const char *n);   /* respond_to_missing? itself */
int definition_form_hooks(const char *form, int sg, const char **out); /* the hooks a definition form fires: included and append_features for include, method_added for attr_accessor, ... (up to 2) */
static inline int is_const_missing_name(const char *n) { return n && sp_streq(n, "const_missing"); } /* const_missing */
static inline int is_const_table_def_name(const char *n) { return n && (sp_streq(n, "__const_get__") || sp_streq(n, "__const_defined__")); } /* __const_get__ __const_defined__ */

static inline int is_array_push_family(const char *n) { return bn_has(n, BN_ARRAY_PUSH_FAMILY); } /* << append prepend push unshift */
static inline int is_array_row_read(const char *n) { return bn_has(n, BN_ARRAY_ROW_READ); }  /* [] first last fetch each each_with_index size length empty? inspect to_s: an Array read that adds no element */
static inline int array_answers_receiver_name(const char *n) { return bn_has(n, BN_ARRAY_ANSWERS_RECEIVER_NAME); } /* << push concat sort! map! tap itself to_a to_ary ...: an Array method that answers its receiver itself */

static inline int is_io_class_name(const char *n) { return n && (sp_streq(n, "IO") || sp_streq(n, "File")); } /* File IO */
static inline int is_immediate_class_name(const char *n) { return bn_has(n, BN_P_IS_IMMEDIATE_CLASS_NAME); } /* FalseClass NilClass TrueClass */
static inline int is_object_base_name(const char *n) { return n && (sp_streq(n, "Object") || sp_streq(n, "BasicObject")); } /* BasicObject Object */
static inline int is_basic_object_name(const char *n) { return n && sp_streq(n, "BasicObject"); } /* BasicObject alone: the root a blank slate descends from */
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
static inline int is_runtime_gvar_name(const char *n) { return bn_has(n, BN_RUNTIME_GVAR_NAME); }   /* a global the runtime sets (stdout, PROGRAM_NAME, ...), by its name without the $ */
static inline int is_numbered_param_name(const char *n) { return n && n[0] == '_' && n[1] >= '1' && n[1] <= '9' && !n[2]; }   /* `_1`..`_9`, the names a block's numbered parameters are written with */
int is_runtime_const_name(const char *n);   /* a constant the runtime defines that is no class (STDERR, ARGV, ENV, RUBY_VERSION) */
int core_reopen_calls_proc_form(int core);   /* a reopened builtin's yielding method goes through its proc form */
const char *core_class_name(int k);
/* Class-gated exception readers answered only on the boxed exception path. */
int exc_um_only_acc(const char *name);
/* Runtime reader function for a class-gated exception accessor, or NULL. */
const char *exc_gated_acc_fn(const char *name);
static inline int is_builtin_method_host_name(const char *n) { return is_object_root(n) || (n && (sp_streq(n, "Comparable") || sp_streq(n, "Enumerable") || sp_streq(n, "Module"))); } /* Object BasicObject Kernel Comparable Enumerable Module */
static inline int is_boolean_class_name(const char *n) { return n && (sp_streq(n, "TrueClass") || sp_streq(n, "FalseClass")); } /* FalseClass TrueClass */
static inline int is_numeric_literal_tag(const char *n) { return n && (sp_streq(n, "Int") || sp_streq(n, "Float")); } /* Float Int */
static inline int is_match_global_name(const char *n) { return n && n[0] == '$' && (n[1] == '~' || n[1] == '&' || n[1] == '`' || n[1] == '\'' || n[1] == '+') && !n[2]; } /* $~ $& $` $' $+: Regexp match globals */
static inline int is_std_stream_global(const char *n) { return n && (sp_streq(n, "$stdin") || sp_streq(n, "$stdout") || sp_streq(n, "$stderr")); } /* $stderr $stdin $stdout */
static inline int is_standard_output_global(const char *n) { return n && (sp_streq(n, "$stdout") || sp_streq(n, "$stderr")); } /* $stderr $stdout */
static inline int is_program_name_global(const char *n) { return n && (sp_streq(n, "$PROGRAM_NAME") || sp_streq(n, "$0")); } /* $0 $PROGRAM_NAME */
static inline int is_loaded_features_global(const char *n) { return n && (sp_streq(n, "$\"") || sp_streq(n, "$LOADED_FEATURES")); } /* $" $LOADED_FEATURES */
static inline int is_load_path_global(const char *n) { return bn_has(n, BN_P_IS_LOAD_PATH_GLOBAL); } /* $: $-I $LOAD_PATH */
int gvar_name_runtime_owned(const char *n); /* bare name (without '$'): runtime-owned global */
static inline int gvar_runtime_owned(const char *gn) { return gn && gn[0] == '$' && gvar_name_runtime_owned(gn + 1); }     /* '$'-prefixed runtime-owned global */
static inline int is_range_class_name(const char *n) { return n && sp_streq(n, "Range"); } /* Range */
static inline int is_range_or_time_class(const char *n) { return n && (sp_streq(n, "Time") || sp_streq(n, "Range")); } /* Range Time */
static inline int is_numeric_class_name(const char *n) { return n && (sp_streq(n, "Integer") || sp_streq(n, "Float")); } /* Float Integer */
static inline int is_queue_class_name(const char *n) { return n && (sp_streq(n, "Queue") || sp_streq(n, "SizedQueue")); } /* Queue SizedQueue */
static inline int is_openstruct_class_name(const char *n) { return n && sp_streq(n, "OpenStruct"); } /* OpenStruct */
/* The builtin a class of builtins/queue.rb or builtins/ostruct.rb stands under, for a program's subclass of it; NULL for another class */
static inline const char *queue_base_builtin(const char *n) {
  return !n ? NULL : sp_streq(n, "Spinel__Queue") ? "Queue" : sp_streq(n, "Spinel__SizedQueue") ? "SizedQueue"
             : sp_streq(n, "Spinel__OpenStruct") ? "OpenStruct" : NULL;
}
static inline int is_thread_class_name(const char *n) { return is_queue_class_name(n) || (n && (sp_streq(n, "Mutex") || sp_streq(n, "ConditionVariable"))); } /* Queue SizedQueue Mutex ConditionVariable */
static inline int is_thread_const_name(const char *n) { return n && sp_streq(n, "Thread"); } /* Thread */
static inline int is_threading_name(const char *n) { return is_thread_const_name(n) || (n && sp_streq(n, "Monitor")) || is_thread_class_name(n); } /* Thread Monitor and is_thread_class_name's */

static inline int is_integer_class_name(const char *n) { return n && (sp_streq(n, "Integer") || sp_streq(n, "Fixnum")); } /* Fixnum Integer */
static inline int is_rational_class_name(const char *n) { return n && sp_streq(n, "Rational"); } /* Rational */

static inline int is_ivar_access(const char *n) { return (n && sp_streq(n, "instance_variable_get")) || is_ivar_set_name(n); }   /* instance_variable_get instance_variable_set */
static inline int is_plus_op(const char *n) { return n && sp_streq(n, "+"); }       /* +: the operator `+=` writes through */

static inline int is_string_append_or_prepend(const char *n) { return is_append_concat(n) || (n && sp_streq(n, "prepend")); } /* << concat prepend */

static inline int is_string_byte_mutator(const char *n) { return n && (sp_streq(n, "bytesplice") || sp_streq(n, "append_as_bytes")); } /* bytesplice append_as_bytes: byte-level mutators answering the receiver */
static inline int is_replace_name(const char *n) { return n && sp_streq(n, "replace"); } /* replace: a String's, Array's or Hash's contents swapped for another's, which ignores a block */

static inline int is_string_rebind_mutator(const char *n) { return bn_has(n, BN_STRING_REBIND_MUTATOR); } /* mutators needing argument-rebind snapshots */
/* String methods that only read the receiver's bytes and never retain the
   pointer: a shared-mutable receiver hands them its live buffer. */
static inline int is_string_read_only_method(const char *name) { return bn_has(name, BN_STRING_READ_ONLY_METHOD); }
int str_mutator_str_args(const char *n, int argc, int *int_ok); /* the arguments a String mutator takes as Strings */

int builtin_answers_ahead_of(const char *cls, const char *m, const char *root); /* an ancestor of cls ahead of root (NULL: any) owns instance method m, or undefines it (CRuby's tables) */
int builtin_some_class_answers_ahead_of(const char *m, const char *root); /* builtin_answers_ahead_of for some class of CRuby's tables the program has */
int builtin_alias_answers_differ(const char *m, int lazy);   /* does a class of CRuby's tables other than Array answer m by a method of its own, not Enumerable's or Object's? lazy: ask Enumerator::Lazy too */
int builtin_answering_classes_under(const char *m, const char *root, const char *base, const char *base2); /* some class does, and every one that does is base, base2 (or NULL) or below it */
int builtin_answers_first_ahead_of(const char *cls, const char *m, const char *root); /* ...and no superclass with a class row does: the topmost row of a subtree that does */
const char *builtin_super_owner(const char *root, const char *m, int after_root);   /* the table name of the ancestor of root that a super's method m reaches, NULL for none */
/* What an owner is, for the readers that ask: Kernel (the default inspect and to_s of a plain class), Struct or Data (the default
   #<struct ...> text), any other builtin. */
typedef enum { BOWN_NONE, BOWN_KERNEL, BOWN_STRUCT, BOWN_OTHER } BownKind;
BownKind builtin_owner_kind(const char *owner);
int builtin_table_known(const char *name);   /* CRuby's method tables hold the class or module, in a library the program has */
int builtin_methods_named(const char *cls);   /* may builtin_method_answers find a method of cls? */
const char *builtin_ancestor_at(const char *cls, int i);   /* the i-th ancestor in CRuby's lookup order (may start with prepended modules), NULL past the last */
const char *builtin_ancestor_above_at(const char *cls, int i);   /* the i-th loaded ancestor strictly after cls itself (skipping any prepended modules), NULL past the last */
int builtin_owns_instance_method(const char *cls, const char *m);   /* cls's own instance method m, any visibility (CRuby's tables) */
int builtin_core_method_name(const char *m);   /* some builtin class or module has an instance method m, of any visibility, with no library loaded */
int builtin_owns_public_instance_method(const char *cls, const char *m);   /* cls's own public instance method m (CRuby's tables) */
const char *builtin_next_class_answering(int *i, const char *m);   /* the next class of the tables, from table *i, that Spinel has as a value and that answers m ahead of Object */
int builtin_id_below_object_answers(int id, const char *m);   /* the builtin class with run-time id `id` does */
int builtin_id_has_instance_method(int id, const char *m);   /* ...or an ancestor of its has m, any visibility, no undefine ahead */
enum { BUILTIN_MIXIN_MODULE_COUNT = 4 };
extern const int builtin_mixin_module_ids[BUILTIN_MIXIN_MODULE_COUNT]; /* -114 Comparable, -115 Enumerable, -119 Kernel, -130 Math */
int builtin_mixin_module_id(const char *n);      /* Comparable Enumerable Kernel Math: its builtin id */
const char *builtin_mixin_module_name(int id);   /* -114/-115/-119/-130: its name, NULL otherwise */
static inline int is_include_name(const char *n) { return n && sp_streq(n, "include"); }
static inline int is_prepend_name(const char *n) { return n && sp_streq(n, "prepend"); }
static inline int is_load_name(const char *n) { return n && sp_streq(n, "load"); }
static inline int is_require_name(const char *n) { return n && (sp_streq(n, "require") || sp_streq(n, "require_relative")); } /* require, require_relative */
int builtin_private_object_method(const char *n);
static inline int is_require_relative_name(const char *n) { return n && sp_streq(n, "require_relative"); }
static inline int is_extend_name(const char *n) { return n && sp_streq(n, "extend"); }
static inline int is_stdlib_const_name(const char *n) { return bn_has(n, BN_STDLIB_CONST_NAME); }       /* a standard library's top-level constant */
static inline int is_loaded_stdlib_class(const char *n) {
  return n && is_stdlib_const_name(n) && builtin_table_known(n);
}
int builtin_interned_name(const char *n);     /* an ID already present at startup */
int is_toplevel_const_name(const char *n);     /* a constant CRuby, or a library spinel provides, answers at the top level */
int is_constless_builtin_name(const char *n);  /* a builtin class or module with no constants of its own */
static inline int is_autoload_name(const char *n) { return n && sp_streq(n, "autoload"); }
static inline int is_file_load_name(const char *n) { return n && (is_require_name(n) || is_load_name(n) || is_autoload_name(n)); }    /* require require_relative load autoload: a call that runs a file's text */
static inline int is_load_error_catch_name(const char *n) { return bn_has(n, BN_P_IS_LOAD_ERROR_CATCH_NAME); }   /* LoadError ScriptError Exception */
static inline int is_load_error_name(const char *n) { return n && sp_streq(n, "LoadError"); }         /* LoadError alone */
static inline int is_script_error_name(const char *n) { return bn_has(n, BN_SCRIPT_ERROR_NAME); }       /* ScriptError LoadError NotImplementedError SyntaxError */
static inline int is_load_how_missing(const char *how) { return how && sp_streq(how, "none"); }
static inline int is_load_how_set(const char *how) { return how && sp_streq(how, "set"); }
static inline int is_load_how_core(const char *how) { return how && sp_streq(how, "core"); }
static inline int is_load_how_native(const char *how) { return how && sp_streq(how, "native"); }
static inline int is_native_lib_at_boot(const char *path) { return path && sp_streq(path, "monitor"); }
static inline int is_comparable_module_name(const char *n) { return n && sp_streq(n, "Comparable"); }
static inline int is_enumerable_module_name(const char *n) { return n && sp_streq(n, "Enumerable"); }
int builtin_class_mixes_module(int bid, const char *mod); /* Time: Comparable; IO, Dir: Enumerable; ... */
/* the index of n among the methods `extend Enumerable` sends to an
   instance-side twin (desugar_extend_enumerable), or -1 */
enum { EXTEND_ENUMERABLE_NNAMES = 63 };
int extend_enumerable_name_index(const char *n);
const char *extend_enumerable_name(int i);
static inline int is_comparable_builtin_name(const char *n) { return bn_has(n, BN_COMPARABLE_BUILTIN_NAME); }
typedef enum { BDC_BUILTIN, BDC_IDENTITY, BDC_EQUAL } BuiltinDefaultCmp;
BuiltinDefaultCmp builtin_default_cmp(int family);   /* asks builtin_class_id */
int builtin_class_id(const char *name);   /* analyze_util.c: a builtin class's id, 0 for none */
static inline int is_file_constants_name(const char *n) { return n && sp_streq(n, "File::Constants"); }    /* "File::Constants": the module IO includes, a class value known by its name */
int builtin_class_known(const char *name);   /* ...a row of the table, with an id or without */
int builtin_class_val_id(const char *name);   /* ...-1 for none: the cls_id of its class value */
int builtin_class_id_lowest(void);            /* the lowest cls_id a builtin's class value carries (below zero) */
/* < <= == > >= between? clamp: Comparable's own (inline 1-byte switch to
   avoid hashing on every call_target hit; kept in sync with BN_COMPARABLE_MODULE_METHOD) */
static inline int is_comparable_module_method(const char *name) {
  if (!name) return 0;
  switch (name[0]) {
    case '<': case '>': return name[1] == 0 || (name[1] == '=' && name[2] == 0);
    case '=': return name[1] == '=' && name[2] == 0;
    case 'b': return sp_streq(name, "between?");
    case 'c': return sp_streq(name, "clamp");
    default:  return 0;
  }
}
int builtin_comparable_owns(const char *cls, const char *name); /* Comparable's, on a class including it */
static inline int builtin_comparable_arity(const char *m) { return sp_streq(m, "between?") ? 2 : sp_streq(m, "clamp") ? -1 : 1; }
int kernel_fn_takes_block(const char *name); /* a function of Kernel's that calls the block it is given */
int builtin_enumerable_owns(const char *cls, const char *name); /* Enumerable's, on Array or Hash, not the class's own */
int builtin_enumerable_arity(const char *name, int *out);
int builtin_enumerable_call_arity(const char *name, int *out); /* ...with the names a Method's wrapper does not serve */
const char *builtin_enumerable_arity_name(int i);
int builtin_numeric_owns(const char *cls, const char *name); /* Numeric's, on Integer or Float */
int builtin_numeric_arity(const char *name, int *out);

int is_gated_exception_accessor(const char *n); /* accessors owned by specific exception classes */
int is_enc_error_reader(const char *n);         /* the readers of the Encoding conversion errors */
const char *const *gated_exception_accessor_owners(const char *n); /* the builtin classes that define it, NULL-terminated; NULL when n is not gated */
static inline int is_symbol_exception_accessor(const char *n) { return bn_has(n, BN_SYMBOL_EXCEPTION_ACCESSOR); } /* exception accessors that can return a Symbol */

int is_builtin_reopen_name(const char *name);
int basicobject_own_method(const char *n);
/* A reopened class whose instance methods take self boxed (`sp_RbVal self`,
   emit_method_signature): Object, Numeric, Array, Hash. */
int is_boxed_self_class_name(const char *name);

static inline int is_nil_method(const char *n) { return bn_has(n, BN_NIL_METHOD); } /* NilClass's public methods, its own and Object's: what nil answers */
static inline int is_positional_io(const char *n) { return n && (sp_streq(n, "pread") || sp_streq(n, "pwrite")); } /* pread / pwrite: IO at an offset */

/* Array subclasses (#7449) */
static inline int is_arysub_object_name(const char *n) { return bn_has(n, BN_ARYSUB_OBJECT_NAME); }        /* class is_a? dup ...: the object, not its elements */
static inline int is_arysub_kernel_name(const char *n) { return bn_has(n, BN_ARYSUB_KERNEL_NAME); }        /* to_enum frozen? != ...: answered as the Array */

/* The Array adders the element store (strbuf_container_store_values) does
   not take: concat (of a literal), insert and prepend. */
enum { ARRAY_ADD_NONE, ARRAY_ADD_CONCAT, ARRAY_ADD_INSERT, ARRAY_ADD_PREPEND };
int array_unseen_add_kind(const char *n);

static inline int is_scan_name(const char *n) { return n && sp_streq(n, "scan"); } /* scan: a String's match iterator */
static inline int is_insert_name(const char *n) { return n && sp_streq(n, "insert"); } /* insert */
static inline int is_clear_name(const char *n) { return n && sp_streq(n, "clear"); } /* clear */
static inline int is_enumerator_with(const char *n) { return n && (sp_streq(n, "with_index") || sp_streq(n, "with_object")); } /* with_index with_object: an enumerator link */
static inline int is_lazy_chain_name(const char *n) { return bn_has(n, BN_LAZY_CHAIN_NAME); }   /* a Lazy's call that answers a Lazy: map, select, take, ... */
int is_lazy_forcing_name(const char *n, int block, int argc); /* a Lazy's call that forces it: first, to_a, find_index(v), each { }, ... */
static inline int is_concat_name(const char *n) { return n && sp_streq(n, "concat"); }     /* concat */
int is_array_constructor(const char *recv, const char *meth); /* Array.new */
static inline int is_pow_name(const char *n) { return n && sp_streq(n, "pow"); } /* pow: Integer power, with an optional modulus */

static inline int is_lazy_name(const char *n) { return n && sp_streq(n, "lazy"); }         /* lazy: makes a Lazy of its receiver */
static inline int is_new_name(const char *n) { return n && sp_streq(n, "new"); }          /* new: a class's constructor */
static inline int is_capacity_keyword(const char *n) { return n && sp_streq(n, "capacity"); }  /* capacity: Hash.new's and String.new's keyword, an Integer through #to_int */
static inline int is_native_share_decl(const char *n) { return n && sp_streq(n, "native_share"); } /* native_share: a package's share declaration */
int is_proc_new(const char *recv, const char *meth); /* Proc.new */
static inline int is_method_ref_name(const char *n) { return n && sp_streq(n, "method"); }   /* method: Kernel#method */
int is_method_handoff_name(const char *n); /* is_method_name_reflection less the define and ask names */
static inline int is_method_object_name(const char *n) { return bn_has(n, BN_P_IS_METHOD_OBJECT_NAME); } /* method public_method instance_method: a Method of the name handed */
static inline int is_method_reader_name(const char *n) { return bn_has(n, BN_METHOD_READER_NAME); } /* name arity owner parameters source_location inspect to_s == hash receiver class: reads a Method, runs it not */
static inline int is_marshal_const(const char *n) { return n && sp_streq(n, "Marshal"); }     /* Marshal, whose load makes objects with any ivars */
static inline int is_env_const(const char *n) { return n && sp_streq(n, "ENV"); }         /* ENV */
static inline int is_argv_const(const char *n) { return n && sp_streq(n, "ARGV"); }        /* ARGV */
int is_engine_string_const(const char *n); /* RUBY_DESCRIPTION RUBY_VERSION ...: a frozen String */
static inline int is_to_proc_name(const char *n) { return n && sp_streq(n, "to_proc"); } /* to_proc */
static inline int is_proc_conversion_name(const char *n) { return is_to_proc_name(n) || (n && sp_streq(n, "curry")); } /* to_proc curry: makes a proc */
static inline int is_fetch_name(const char *n) { return n && sp_streq(n, "fetch"); }        /* fetch: an element read with a fallback */
static inline int is_shovel_name(const char *n) { return n && sp_streq(n, "<<"); }       /* <<: an append, a chain's link */

const char *dir_surface_alias(const char *n, int blockless_iter);
int is_dir_blockless_iter(const char *n);  /* foreach each_child: an Enumerator without a block */

static inline int is_kernel_module_name(const char *n) { return n && sp_streq(n, "Kernel"); }
static inline int is_frame_reading_function(const char *n) { return bn_has(n, BN_FRAME_READING_FUNCTION); }   /* __method__ __callee__ __dir__ binding block_given? caller caller_locations local_variables: Kernel functions that read the calling frame */
int builtin_method_takes_keywords(const char *owner, const char *m);   /* CRuby's parameters of owner's instance method m (BAP) list a keyword or a keyword rest */
int builtin_method_hands_keywords(const char *owner, const char *m);   /* ...or m is a send, which hands the method it names the keywords it was given */
/* CRuby's parameters of owner's instance method m (BAP) are required ones and a rest alone: their counts (*rest 0 or 1);
   0 where the facts have no row for it, or list an optional, a keyword or a block parameter. A rest may stand for
   optionals of a method whose counts are bounded (`respond_to?(name, all = false)`): a super of it switches on the
   count the run gives, and the builtin raises its own ArgumentError */
int builtin_method_plain_params(const char *owner, const char *m, int *req, int *rest);
static inline int is_kernel_module_function(const char *n) { return bn_has(n, BN_KERNEL_MODULE_FUNCTION); }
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
  OSA_KERNEL_FALSE, OSA_FROZEN, OSA_SELF, OSA_HASH, OSA_DUP
} ObjectSuperArm;
ObjectSuperArm object_super_arm(const char *n);
/* The same of a `super` in a class method: Class#subclasses, Class#superclass, Module#ancestors, Module#include?,
   Object#instance_variable_get, Object#instance_variable_set, Object#instance_variable_defined?, Module#name,
   #to_s and #inspect (CSA_TEXT), Module#instance_methods and its public_, private_ and protected_ kin
   (CSA_INSTANCE_METHODS), and Module#included_modules.
   CSA_NONE for any other name. */
typedef enum {
  CSA_NONE, CSA_SUBCLASSES, CSA_SUPERCLASS, CSA_ANCESTORS, CSA_INCLUDE_P,
  CSA_IVAR_GET, CSA_IVAR_SET, CSA_IVAR_DEFINED_P, CSA_TEXT, CSA_INSTANCE_METHODS, CSA_INCLUDED_MODULES
} ClassSuperArm;
ClassSuperArm class_super_arm(const char *n);
static inline int is_backtick_name(const char *n) { return n && sp_streq(n, "`"); }   /* ` (Kernel#`) */
static inline int is_with_name(const char *n) { return n && sp_streq(n, "with"); }   /* with (Data#with) */
int builtin_module_method_known(const char *m);   /* one of Module's own methods a class answers, and no object's */
static inline int kernel_private_method(const char *name) { return bn_has(name, BN_KERNEL_PRIVATE); }   /* one of the methods Kernel defines private */
void kernel_fn_alias_add(const char *name);   /* the program aliases a Kernel function by name on every object */
int kernel_fn_alias_name(const char *name);   /* ...one of those names */
const char *kernel_fn_too_few(const char *m, int argc);   /* the count CRuby's ArgumentError says Kernel function m expects, where argc is too few */
const char *kernel_fn_miscounted(const char *m, int argc);   /* the same, where argc is too few or too many */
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
extern const char *const enumerable_names[];   /* Enumerable's public instance methods, NULL-terminated */
extern const char *const comparable_names[];   /* Comparable's instance methods, NULL-terminated */
int name_is_enumerable_module_method(const char *m);
extern const char *const respond_universal[];   /* Object's public instance methods, NULL-terminated */
extern const char *const respond_universal_all[];   /* Object's instance methods, public and private, NULL-terminated */
int core_method_name(const char *n);   /* a core class's public instance method */
int object_public_method_name(const char *n);   /* one of Object's public instance methods */
int object_instance_method_name(const char *n);   /* one of Object's instance methods, public or private */
const char *const *object_private_method_names(void);   /* Object's private instance methods, NULL-terminated */
int object_private_method_name(const char *qm);
int is_method_presence_query(const char *n); /* 1: respond_to? *method_defined? (public_)instance_method (public_)method; 2: (public_)instance_methods (public_)methods, answered for the whole program; 3: private_/protected_instance_methods, private_/protected_methods, singleton_methods, answered by the receiver's chain */
static inline int is_instance_method_list(const char *n) { return bn_has(n, BN_INSTANCE_METHOD_LIST); } /* (public_|private_|protected_)instance_methods */
int method_list_vis_mask(const char *n); /* the visibilities a method list shows, 1 << SP_VIS_* each: public and protected for instance_methods, methods, singleton_methods; the prefixed forms one; 0 for no list */
int is_method_list(const char *n);   /* any method list, whatever visibilities it shows */
int is_chain_method_list(const char *n); /* methods, public_methods and the instance-method lists: lists of a chain's methods (not singleton_methods) */
static inline int is_instance_method_table_read(const char *n) { return n && (is_instance_method_list(n) || sp_streq(n, "instance_method")); } /* is_instance_method_list names, instance_method */
int is_class_value_reflection(const char *n); /* a listing, const_defined?, class_variable_get/set/defined?: from the receiver's class */
extern const char SINGLETON_METHODS_NAME[];   /* "singleton_methods", the name a lookup of the class-side lists goes by */
extern const char PUBLIC_METHOD_NAME[];   /* "public_method", the name a lookup of the captures of public methods goes by until desugared */
extern const char METHOD_NAME[];   /* "method", the name a lookup of the captures goes by, a public_method's too once desugared (public_capture) */
int is_singleton_method_list(const char *n); /* singleton_methods */
static inline int is_object_method_list(const char *n) { return is_method_list(n) && !is_instance_method_list(n) && !is_singleton_method_list(n); } /* methods public_methods private_methods protected_methods */
int builtin_every_object_answers(const char *m, int cmeth); /* Object's own, Kernel's, Object's; with cmeth Module's too */
const char *builtin_class_name_of_id(int id);   /* the builtin class of cls_id id, NULL for none */
int builtin_class_id_answers(int id, const char *m, int cmeth); /* the builtin class of cls_id id, or one above it, has m (cmeth: a class method) */
int core_class_value_answers(const char *cls, const char *m); /* CRuby's core class or module cls (or "Class#"/"Module#": every one) answers m as a value */
const char *core_class_value_name_next(const char *cls, int *it); /* those names of cls, one at each ask, from *it = 0; NULL after the last */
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
/* Does the row of builtin class cls's method `name` that names library `feature` (NULL: the core's) state where CRuby has
   it: 0 where CRuby's tables have the method only with a library and that is not `feature`, 1 otherwise (the --check-bop-features
   check) */
int builtin_method_lib_ok(const char *cls, const char *name, const char *feature);
/* Does the builtin method need a library the program has not loaded? */
int builtin_name_unloaded(const char *m);

/* Does CRuby's method table hold builtin class or module cls? Where it does not, builtin_method_answers' 0 and builtin_singleton's
   any say nothing: the builtin may have the method. */
int builtin_method_table_has(const char *cls);
/* Is anc among builtin cls's ancestors in CRuby? 1 where the tables lack cls. */
int builtin_class_below(const char *cls, const char *anc);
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
static inline int main_singleton_method(const char *m) { return m && (sp_streq(m, "to_s") || sp_streq(m, "inspect")); }
/* Is `m` one of main's own methods, beside Object's (its to_s and inspect, the
   private ones a top-level body calls as a class body would)? */
static inline int main_self_method(const char *m) { return main_singleton_method(m) || bn_has(m, BN_MAIN_SELF_METHOD); }
int is_builtin_module_const_name(const char *n);
int is_untabled_native_class_name(const char *n);

int is_define_method_name(const char *n); /* define_method */
extern const char EXTEND_NAME[];   /* "extend", the name a lookup of an object's mixin asks */
extern const char DEFINE_METHOD_NAME[];   /* "define_method", the name a lookup of Module's definer asks */
extern const char RT_BODY_METHOD_NAME[];  /* the class method a run-time site's block statements move to (cn_rt_body) */
extern const char ORPHANED_CALL_NAME[];   /* the name a desugar gives a call node it leaves out of the tree: one no pass
                                            matches (is_compiler_call_name) */
static inline int is_define_singleton_method_name(const char *n) { return n && sp_streq(n, "define_singleton_method"); } /* define_singleton_method */
extern const char *const block_return_binder_names[];   /* lambda define_method define_singleton_method: a builtin's
                                                          literal block's `return` leaves only the block, NULL-terminated */
static inline int is_block_return_binder_name(const char *n) { return n && (is_lambda_constructor(n) || is_define_method_name(n) || is_define_singleton_method_name(n)); }   /* a name in block_return_binder_names */
static inline int is_singleton_class_name(const char *n) { return n && sp_streq(n, "singleton_class"); } /* singleton_class */
static inline int is_reopen_self_name(const char *n) { return n && sp_streq(n, "__self"); }       /* __self: the receiver of a method a builtin's reopening defines */
static inline int is_math_fn_name(const char *n) { return bn_has(n, BN_MATH_FN_NAME); }         /* sqrt sin log ...: Math's module functions */
static inline int is_math_module_name(const char *n) { return n && sp_streq(n, "Math"); }     /* Math */
static inline int is_native_decl_name(const char *n) { return bn_has(n, BN_NATIVE_DECL_NAME); }     /* native_lib native_struct native_method ...: a module body's native binding declarations */
static inline int is_ffi_decl_name(const char *n) { return bn_has(n, BN_FFI_DECL_NAME); }        /* ffi_lib attach_function attach_variable callback native_func ...: declarations made methods before the walk */
int is_method_defined_query(const char *n); /* method_defined? public_/private_/protected_method_defined? */
int method_defined_vis_mask(const char *n); /* the visibilities that query counts: 1 public, 2 protected, 4 private; 0 for any other name */
static inline int is_method_presence_name_query(const char *n) { return is_respond_to_name(n) || is_method_defined_query(n); }   /* respond_to? or a method_defined? query above */
static inline int is_method_presence_reader(const char *n) { return is_method_presence_name_query(n) || is_method_list(n); }   /* a presence query above or a method list: reads whether a method of a name is there, runs it not */
static inline int is_undef_method_name(const char *n) { return n && sp_streq(n, "undef_method"); }  /* undef_method */
static inline int is_remove_method_name(const char *n) { return n && sp_streq(n, "remove_method"); } /* remove_method */
extern const char *const method_removal_names[]; /* remove_method undef_method, NULL-terminated */
static inline int is_method_removal_name(const char *n) { return is_remove_method_name(n) || is_undef_method_name(n); } /* remove_method undef_method */
static inline int is_check_funcall_name(const char *n) { return bn_has(n, BN_P_IS_CHECK_FUNCALL_NAME); }   /* respond_to? respond_to_missing? method_missing: what rb_check_funcall asks */
static inline int is_implicitly_private_name(const char *n) { return n && (is_initialize_hook_name(n) || sp_streq(n, "respond_to_missing?")); } /* initialize initialize_copy/_clone/_dup respond_to_missing? */
static inline int is_class_body_word_name(const char *n) {  /* the words of Module's, but attr_*, whose own def in a class a macro's run follows (ct_exec_super) */
  return n && (sp_streq(n, "alias_method") || sp_streq(n, "private_constant") || sp_streq(n, "define_method") || is_method_removal_name(n) ||
               sp_streq(n, "private") || sp_streq(n, "public") || sp_streq(n, "protected"));
}
static inline int is_alias_method_name(const char *n) { return n && sp_streq(n, "alias_method"); }  /* alias_method */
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

/* the k-th encoding name or alias spelled as Encoding's constant, upcased (up) or as written, into out: 1, 0 where
   that spelling is no constant name, -1 past the last */
int encoding_const_spelling_at(int k, int up, char *out, size_t n);
const char *encoding_const_name(const char *nm);  /* Encoding::NM's encoding name, or NULL */
const char *builtin_operator_delegate(const char *name);
/* what CRuby answers before it calls the delegate `gone` of operator `name` (BCUT_*) */
enum { BCUT_NONE, BCUT_SAME_TRUE, BCUT_SAME_FALSE, BCUT_CLAMP };
int builtin_operator_cut(const char *name, const char *gone);
static inline int is_mul_op(const char *n) { return n && sp_streq(n, "*"); } /* * */
static inline int is_pow_op(const char *n) { return n && sp_streq(n, "**"); } /* ** */
static inline int is_minus_op(const char *n) { return n && sp_streq(n, "-"); } /* - */
int is_order_op(const char *n); /* < <= > >= */
static inline int is_ascending_order_op(const char *n) { return n && (sp_streq(n, "<") || sp_streq(n, "<=")); } /* < <=: the receiver is the lesser side (is_order_op's other half is > >=) */
static inline int is_abs_name(const char *n) { return n && (sp_streq(n, "abs") || sp_streq(n, "magnitude")); } /* abs magnitude */
static inline int is_pred_name(const char *n) { return n && sp_streq(n, "pred"); } /* pred */
static inline int is_clone_name(const char *n) { return n && sp_streq(n, "clone"); } /* clone */
static inline int is_cover_name(const char *n) { return n && sp_streq(n, "cover?"); } /* cover? */
static inline int is_flatten_name(const char *n) { return n && sp_streq(n, "flatten"); } /* flatten */
static inline int is_hash_name(const char *n) { return n && sp_streq(n, "hash"); } /* hash */
static inline int is_object_id_name(const char *n) { return n && (sp_streq(n, "object_id") || sp_streq(n, "__id__")); } /* object_id __id__ */
/* Object's identity values of its receiver: hash object_id __id__. */
static inline int is_identity_value_name(const char *n) { return is_hash_name(n) || is_object_id_name(n); }
/* A builtin call that reads its receiver's identity: Object's comparisons (== != === equal? eql?, the address)
   and its identity values (is_identity_value_name). A by-value layout has no identity to read. */
static inline int builtin_call_reads_identity(const char *n) { return n && (is_class_compare(n) || is_case_eq(n) || is_identity_value_name(n)); }
static inline int is_spaceship_name(const char *n) { return n && sp_streq(n, "<=>"); } /* <=> */
static inline int is_object_hook_name(const char *n) { return is_hash_name(n) || (n && sp_streq(n, "eql?")) || is_spaceship_name(n); } /* hash eql? <=>: what the runtime's hash-key and sort hooks call on a program object, with no block */
static inline int is_puts_name(const char *n) { return n && sp_streq(n, "puts"); } /* puts */
static inline int is_to_f_name(const char *n) { return n && sp_streq(n, "to_f"); } /* to_f */
static inline int is_to_i_name(const char *n) { return n && sp_streq(n, "to_i"); } /* to_i */
static inline int is_intersect_name(const char *n) { return n && sp_streq(n, "intersect?"); } /* intersect? */
static inline int is_compare_by_identity_name(const char *n) { return n && sp_streq(n, "compare_by_identity"); } /* compare_by_identity */
/* File::Stat's names, as the TY_IO arms answer them for a stat's handle */
int boxed_stat_pred(const char *n);   /* a mode predicate's sp_stat_pred kind, a type predicate's sp_stat_type_pred kind + 100, else -1 */
int stat_field_slot(const char *n);   /* a numeric field's sp_stat_field slot, else -1 */
static inline int boxed_stat_name(const char *name) { return sp_streq(name, "mode") || stat_field_slot(name) >= 0; }   /* mode or a numeric field */
static inline int boxed_stat_reader(const char *n) { return bn_has(n, BN_P_BOXED_STAT_READER); } /* mtime, atime, ftype */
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
  LR_KERNEL_GEM,       /* desugar_kernel_gem */
  LR_POPEN_BLOCK,      /* desugar_io_popen_block */
  LR_PIPE_BLOCK,       /* desugar_dir_surface */
  LR_SOCKET_OPEN_BLOCK,   /* desugar_socket_open */
  LR_ADDRINFO_OPEN,    /* desugar_socket_open */
  LR_FOREACH_FIRST,    /* desugar_dir_surface's File.foreach(..).first(n) */
  LR_ENUM_WALK,        /* desugar_enum_walk_calls */
  LR_ZIP_SPLAT,        /* desugar_zip_splat_args */
  LR_QUANT_CALLABLE,   /* desugar_quant_callable_pattern: any?(pattern) with a Proc or a Method for the pattern */
  LR_STR_WALK,         /* the String walk with an index (desugar_iter_receivers) */
  LR_ENUM_NAME,        /* desugar_builtin_enum_calls: a name for a builtins/enumerable.rb definition */
  LR_INDEX_BLOCK,      /* desugar_builtin_enum_calls: Array#index with a block */
  LR_WITH_OBJECT,      /* a stored Enumerator's with_object */
  LR_STR_STOP,         /* a String's each_char walk an early answer may leave (desugar_str_stop_calls) */
  LR_STR_CHAIN,        /* each_char's Enumerator handed on to an early answer (desugar_str_chain_call) */
  LR_TO_SET,           /* to_set -> Set.new(recv.to_a) */
  LR_BT_LOCATIONS,     /* desugar_backtrace_locations */
  LR_PRODUCE_SIZE,     /* desugar_enumerator_produce_at: a size: it converts at run time */
  LR_GETIFADDRS,       /* none: builtins/socket_ifaddr.rb defines Socket.getifaddrs itself */
  LR_SOCKET_SERVER,    /* none: builtins/socket_server.rb defines Socket.tcp_server_loop and the others itself */
  LR_RANDOM_DRAWS,     /* desugar_random_draws */
  LR_RECVMSG,          /* none: the runtime makes and reads the Socket::AncillaryData of the message calls */
  LR_TO_SET_SPLAT      /* none: the call is split by its count, and the one of no argument is LR_TO_SET's */
};
/* the receiver: no condition, none, one, the constant recv_name, or a call
   named recv_name (on the constant recv_const when that is not NULL) */
enum { LR_RECV_ANY, LR_RECV_NONE, LR_RECV_SOME, LR_RECV_CONST, LR_RECV_CALL };
enum {
  LR_BLOCK = 1,          /* a block, literal or `&arg` */
  LR_BLOCK_LITERAL = 2,  /* a literal block */
  LR_NO_BLOCK = 4,
  LR_BREAKS = 8,         /* the literal block's body breaks out of it, or returns from the method around it */
  LR_KWHASH = 16,        /* an argument is a keyword hash */
  LR_NO_SPLAT = 32,      /* no argument is a splat */
  LR_PLAIN_ARGS = 64,    /* no argument is a splat, a keyword hash or a block argument */
  LR_HAS_RECV = 128,     /* the call has a receiver (for the receiver call: of its own) */
  LR_NO_ARGS = 256,      /* no ArgumentsNode at all (a synthesized call may carry an empty one) */
  LR_SPLATS = 512        /* every argument is a splat */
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
int sp_feature_required(const char *name);        /* spinel_parse.c */
/* Does row `r` apply to the program? #recvmsg or #sendmsg is a socket's, and #connect
   or #listen with a block an Addrinfo's, only where the program requires that library:
   any class may have a method of the name. */
static inline int lower_row_loaded(const LowerRow *r) {
  return (r->family != LR_RECVMSG && r->family != LR_ADDRINFO_OPEN) || sp_feature_required("socket");
}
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
/* (the values are with the list, which the runtime reads BC_MODULE from) */
#define SP_BUILTIN_CLASS_FLAGS
#include "../lib/sp_builtin_classes.h"
typedef struct { const char *name; int id; unsigned flags; } BuiltinClass;
const BuiltinClass *builtin_class_at(int i);   /* the i-th row, NULL past the last */
int is_native_class_name(const char *n);       /* any row: a class Spinel has without a library */
int builtin_class_id_has(int id, const char *m);   /* has the builtin class of cls_id `id` a method m? */
int is_plain_builtin_superclass(int id);       /* BC_PLAIN or an exception: gives a program's subclass no method of an Enumerable walk */
int builtin_singleton_at_boot(int slot);      /* BC_SG_BOOT of row slot (CORE_*): the module's singleton class exists before the program runs */
int builtin_empty_new(const char *name);       /* BC_EMPTY_NEW of the class named name */
int builtin_new_keywords(const char *name);    /* BC_NEW_KEYWORDS of the class named name */
int builtin_init_no_keywords(const char *name); /* BC_INIT_NO_KEYWORDS of the class named name */
int builtin_keywords_new_own(const char *name); /* BC_KEYWORDS_NEW_OWN of the class named name */
int builtin_boxed_by_tag(int slot);           /* BC_TAGGED of row slot (CORE_*): a boxed value of the class carries a tag of its own, not SP_TAG_OBJ */
/* names the compile-time evaluation and its questions ask about (ct_eval.c,
   analyze_ct.c) */
static inline int is_class_const_name(const char *n) { return n && sp_streq(n, "Class"); }    /* Class: the constant Class.new is called on */
static inline int is_module_const_name(const char *n) { return n && sp_streq(n, "Module"); }   /* Module: the constant Module.new is called on */
static inline int is_class_or_module_const(const char *n) { return is_class_const_name(n) || is_module_const_name(n); } /* Class Module */
static inline int is_hash_const_name(const char *n) { return n && sp_streq(n, "Hash"); }     /* Hash: the class a program's `class Hash` reopens */
static inline int is_erb_const_name(const char *n) { return n && sp_streq(n, "ERB"); }      /* ERB: a class of the program's own by that name */
static inline int is_ffi_registry_name(const char *n) { return n && sp_streq(n, "FFI__Registry"); }   /* FFI__Registry: the module the bundled ffi package defines */
static inline int is_hash_read_only(const char *n) { return bn_has(n, BN_HASH_READ_ONLY); }      /* the Hash calls that read a table and leave it as it is */
static inline int is_to_ary_name(const char *n) { return n && sp_streq(n, "to_ary"); }       /* to_ary: implicit Array conversion */
static inline int is_to_a_name(const char *n) { return n && sp_streq(n, "to_a"); }           /* to_a: the receiver's own Array, for an Array */
static inline int is_hash_self_answer(const char *n) { return bn_has(n, BN_HASH_SELF_ANSWER); }    /* each each_pair each_key each_value freeze to_h: answer the Hash itself */
static inline int is_core_change_call(const char *n) { return bn_has(n, BN_CORE_CHANGE_CALL); }    /* class_eval .. module_exec include prepend define_method send family alias_method remove_method undef_method: may change a class's methods */
static inline int is_singleton_reach_call(const char *n) { return n && (sp_streq(n, "define_singleton_method") || sp_streq(n, "extend") || sp_streq(n, "singleton_class") || is_instance_eval_family(n)); }/* define_singleton_method extend singleton_class instance_eval instance_exec: give an object methods of its own */
int is_singleton_class_maker(const char *n, int argc); /* singleton_class extend define_singleton_method instance_variable_set class_variable_set private_class_method public_class_method refine, module_function with names: make a module's singleton class */
static inline int is_method_naming_call(const char *n) { return bn_has(n, BN_METHOD_NAMING_CALL); }  /* define_method define_singleton_method alias_method remove_method undef_method attr*: give or take a method its argument names */
static inline int is_attr_name(const char *n) { return n && (sp_streq(n, "attr") || is_attr_reader_family(n) || is_attr_writer_family(n)); }           /* attr attr_reader attr_writer attr_accessor: the Module methods that define accessors */
int is_attr_decl_reader(const char *n);    /* attr attr_reader attr_accessor, and Spinel's class-body attribute attributes: declare a reader of each name */
int is_attr_decl_writer(const char *n);    /* attr_writer attr_accessor attribute attributes: declare a writer of each name */
static inline int is_attr_may_write(const char *n) { return n && (is_attr_decl_writer(n) || sp_streq(n, "attr")); }
void attr_synonyms_set(int on);         /* whether attribute and attributes are is_attr_decl_reader and _writer names */      /* is_attr_decl_writer's, and attr (`attr :x, true`) */
int class_method_vis_of_name(const char *n); /* private_class_method public_class_method: BVIS_PRIVATE / BVIS_PUBLIC, else 0 */
static inline int is_refine_name(const char *n) { return n && sp_streq(n, "refine"); }         /* refine */
static inline int is_enum_helper_name(const char *n) { return bn_has(n, BN_P_IS_ENUM_HELPER_NAME); }   /* __enum_pairs __enum_count_int __enum_named __enum_sizeless __enum_each_answer: the compiler's helpers a receiverless call names */
static inline int is_codegen_intrinsic_name(const char *n) { return bn_has(n, BN_CODEGEN_INTRINSIC_NAME); }   /* those, __exc_class, __rself_bound and __enum_chain(_of): a receiverless call the program never writes */
static inline int is_enum_item_helper(const char *n) { return n && sp_streq(n, "__enum_item"); }
int is_load_effect_call(const char *n);    /* a method body's call that defines, writes, loads or runs code the load record cannot follow */
static inline int is_using_name(const char *n) { return n && sp_streq(n, "using"); }          /* using */
static inline int is_remove_const_name(const char *n) { return n && sp_streq(n, "remove_const"); }   /* remove_const */
static inline int is_method_added_hook(const char *n) { return n && (sp_streq(n, "method_added") || sp_streq(n, "singleton_method_added")); }   /* run for each def */
int is_const_visibility_name(const char *n);   /* private_constant public_constant deprecate_constant */
static inline int is_cvar_write_name(const char *n) { return n && (sp_streq(n, "class_variable_set") || sp_streq(n, "remove_class_variable")); }     /* class_variable_set remove_class_variable */
static inline int is_cvar_set_name(const char *n) { return n && sp_streq(n, "class_variable_set"); }       /* class_variable_set */
static inline int is_cvar_get_name(const char *n) { return n && sp_streq(n, "class_variable_get"); }       /* class_variable_get */
static inline int is_cvar_defined_name(const char *n) { return n && sp_streq(n, "class_variable_defined?"); }   /* class_variable_defined? */
static inline int is_cvar_remove_name(const char *n) { return n && sp_streq(n, "remove_class_variable"); }    /* remove_class_variable */
int is_cvar_reflection_name(const char *n);   /* class_variable_get class_variable_set class_variable_defined? */
static inline int is_hook_protocol_name(const char *n) { return bn_has(n, BN_P_IS_HOOK_PROTOCOL_NAME); }  /* append_features extend_object prepend_features: what include, extend and prepend send before their hooks */
static inline int is_mixin_hook_name(const char *n) { return n && (is_hook_protocol_name(n) || sp_streq(n, "included") || sp_streq(n, "extended") || sp_streq(n, "prepended")); } /* included extended prepended append_features extend_object prepend_features */
static inline int is_errinfo_gvar_name(const char *n) { return n && sp_streq(n, "$!"); } /* $!, the exception being handled */
static inline int is_port_gvar_name(const char *n) { return bn_has(n, BN_P_IS_PORT_GVAR_NAME); }      /* $stdout $stderr $>: assigning an object makes it the port output goes to */
int is_checked_gvar_name(const char *n);   /* a global whose write CRuby checks or refuses (with the $): $~ $/ $\ $, $; $. $-0 $-F $-i $stdout $stderr $> $0 $PROGRAM_NAME, $@ (an ArgumentError), and the read-only $$ $? $* $: $" $< $! $FILENAME $LOAD_PATH $LOADED_FEATURES $-I $-W $-a $-l $-p */

/* A name the compiler synthesizes for a protocol method (the no-argument
   display wrappers `__noarg to_s` and `__noarg inspect`, the Enumerable
   materializer `__enum_to_a`): 1, and in *proto the i-th protocol name it
   answers for, else 0. The materializer is what Enumerable#to_a runs (it
   calls each), what a Struct's to_a and deconstruct read (its members; CRuby
   calls nothing), so it answers for each, to_a and deconstruct. */
int synth_stands_for(const char *name, int i, const char **proto);
static inline int is_noarg_display_name(const char *n) { return n && (sp_streq(n, "to_s") || sp_streq(n, "inspect")); }   /* to_s inspect: a def of one with all-optional parameters gets a `__noarg` sibling */
static inline int is_method_list_call(const char *n) { return n && (sp_streq(n, "attr") || is_attr_reader_family(n) || is_attr_writer_family(n) || sp_streq(n, "remove_method") || sp_streq(n, "undef_method")); }    /* attr attr_reader attr_writer attr_accessor remove_method undef_method: every argument names a method */
/* The builtin classes whose `allocate` raises TypeError "allocator undefined for K" in CRuby: the predicate, and the i-th name (NULL past the end) for a
   caller that emits one compare each. */
static inline int is_allocator_undefined_class(const char *n) { return bn_has(n, BN_ALLOCATOR_UNDEFINED_CLASS); }
const char *allocator_undefined_class_at(int i);
const char *builtin_enumerator_flag_field(const char *cls);
int is_forwardable_mod_name(const char *n);
int is_forwardable_reserved_name(const char *n);
static inline int is_object_space_name(const char *n) { return n && sp_streq(n, "ObjectSpace"); }
int is_pure_numeric_const(const char *mod, const char *name);
/* Does CRuby hold a constant `nm` under a builtin class or module? */
int is_cruby_scoped_const(const char *nm);
/* Builtin defaults that read a splat directly: key lists, String
   prefix and suffix lists, and line reader arguments. */
int poly_splat_keyed(const char *name);
#endif
