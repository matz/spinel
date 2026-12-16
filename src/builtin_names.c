/* builtin_names.c -- the families of builtin method names (builtin_names.h).
   Each family is spelled once here; the order is the order its compares run
   in, the one most of the replaced chains used. */
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "types.h"
#include "sp_strtab.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "analyze_internal.h"
#include "../lib/sp_kernel_private.h"

/* ---- O(1) lazy FNV-1a trait bitset for fixed-set name predicates ----
   Replaces linear sp_streq chains and static-array scans with a single
   open-addressed hash probe returning a 128-bit trait bitset. */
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
  BN_STRING_POSITION_MUTATOR, BN_MATCH_FAMILY, BN_SCRIPT_ERROR_NAME, BN_COMPARABLE_BUILTIN_NAME,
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
  BN_TRAIT_COUNT
};
_Static_assert(BN_TRAIT_COUNT <= 128, "bn trait bitset fits in two uint64_t words");

#define BN_TRAIT_CAP 2048u
typedef struct { uint64_t w[2]; } BnTraits;
typedef struct { const char *name; BnTraits t; } BnTraitSlot;
static BnTraitSlot bn_trait_ht[BN_TRAIT_CAP];
static int bn_trait_ready = 0;

#define BN_TEST(t, bit) (((t).w[(bit) >> 6] & (UINT64_C(1) << ((bit) & 63))) != 0)

static void bn_trait_add_list(unsigned bit, const char *const *names, size_t n) {
  unsigned w = bit >> 6;
  uint64_t mask = UINT64_C(1) << (bit & 63);
  for (size_t i = 0; i < n; i++) {
    const char *name = names[i];
    unsigned h = sp_strhash(name) & (BN_TRAIT_CAP - 1);
    for (;; h = (h + 1) & (BN_TRAIT_CAP - 1)) {
      if (!bn_trait_ht[h].name) {
        bn_trait_ht[h].name = name;
        bn_trait_ht[h].t.w[w] |= mask;
        break;
      }
      if (sp_streq(bn_trait_ht[h].name, name)) {
        bn_trait_ht[h].t.w[w] |= mask;
        break;
      }
    }
  }
}

static void bn_trait_add_zlist(unsigned bit, const char *const *names) {
  size_t n = 0;
  while (names[n]) n++;
  bn_trait_add_list(bit, names, n);
}

static void bn_trait_add_iter(unsigned bit, const char *(*at)(int)) {
  for (int i = 0; ; i++) {
    const char *nm = at(i);
    if (!nm) break;
    bn_trait_add_list(bit, &nm, 1);
  }
}

static const BuiltinClass *builtin_class_by_id(int id);

#define BN_ADD(bit, ...) do { \
  static const char *const bn_l_[] = { __VA_ARGS__ }; \
  bn_trait_add_list((bit), bn_l_, sizeof(bn_l_) / sizeof(bn_l_[0])); \
} while (0)

/* The method lists and the *method_defined? queries, one row each: the name, how a presence reader asks it
   (ML_CHAIN: BN_METHOD_PRESENCE_LISTS, else BN_METHOD_PRESENCE_CHAIN_LISTS), whether a class's instances' methods
   are what it lists (ML_INSTANCE: BN_INSTANCE_METHOD_LIST), whether it is the object form the plan also walks for
   singleton-bearing receivers (ML_OBJECT) or the singleton list itself (ML_SINGLETON), and the visibilities it
   shows (method_list_vis_mask, method_defined_vis_mask). The traits, the masks and the name lists the call plan
   walks (method_list_name_at, singleton_list_name_at, method_defined_name_at) all read these rows.  */
enum { ML_CHAIN = 1, ML_INSTANCE = 2, ML_OBJECT = 4, ML_SINGLETON = 8 };
static const struct { const char *name; int flags, mask; } mlist_tbl[] = {
  { "instance_methods",           ML_CHAIN | ML_INSTANCE, 1 << SP_VIS_PUBLIC | 1 << SP_VIS_PROTECTED },
  { "public_instance_methods",    ML_CHAIN | ML_INSTANCE, 1 << SP_VIS_PUBLIC },
  { "private_instance_methods",   ML_INSTANCE,            1 << SP_VIS_PRIVATE },
  { "protected_instance_methods", ML_INSTANCE,            1 << SP_VIS_PROTECTED },
  { "methods",                    ML_CHAIN | ML_OBJECT,   1 << SP_VIS_PUBLIC | 1 << SP_VIS_PROTECTED },
  { "public_methods",             ML_CHAIN | ML_OBJECT,   1 << SP_VIS_PUBLIC },
  { "private_methods",            ML_OBJECT,              1 << SP_VIS_PRIVATE },
  { "protected_methods",          ML_OBJECT,              1 << SP_VIS_PROTECTED },
  { "singleton_methods",          ML_SINGLETON,           1 << SP_VIS_PUBLIC | 1 << SP_VIS_PROTECTED },
};
#define MLIST_N ((int)(sizeof mlist_tbl / sizeof mlist_tbl[0]))
static const struct { const char *name; int mask; } mdef_tbl[] = {
  { "method_defined?",           1 | 2 },
  { "public_method_defined?",    1 },
  { "private_method_defined?",   4 },
  { "protected_method_defined?", 2 },
};
#define MDEF_N ((int)(sizeof mdef_tbl / sizeof mdef_tbl[0]))
/* The i-th row whose flags include want (and none of the bits in skip), or NULL */
static const char *mlist_name_with(int i, int want, int skip) {
  for (int r = 0; i >= 0 && r < MLIST_N; r++)
    if ((mlist_tbl[r].flags & want) == want && !(mlist_tbl[r].flags & skip) && i-- == 0) return mlist_tbl[r].name;
  return NULL;
}
/* Every list but singleton_methods */
const char *method_list_name_at(int i) { return mlist_name_with(i, 0, ML_SINGLETON); }
/* singleton_methods first, then the object forms */
const char *singleton_list_name_at(int i) {
  return i == 0 ? mlist_name_with(0, ML_SINGLETON, 0) : mlist_name_with(i - 1, ML_OBJECT, 0);
}
const char *method_defined_name_at(int i) { return i >= 0 && i < MDEF_N ? mdef_tbl[i].name : NULL; }

static void bn_trait_init(void) {
  BN_ADD(BN_ROUND_FAMILY, "round", "ceil", "floor", "truncate");
  BN_ADD(BN_BASIC_ARITH, "+", "-", "*", "/");
  BN_ADD(BN_METHOD_NAME_REFLECTION,
    "method", "public_method", "instance_method", "define_method", "define_singleton_method",
    "alias_method", "singleton_method", "respond_to?", "method_defined?", "send", "__send__",
    "public_send");
  BN_ADD(BN_CODE_EVAL_NAME, "eval", "class_eval", "module_eval", "instance_eval");
  BN_ADD(BN_OPAQUE_REACHING_CALL,
    "call", "new", "lambda", "proc", "freeze", "eval", "send", "__send__", "public_send");
  BN_ADD(BN_QUANTIFIER, "all?", "any?", "none?", "one?");
  BN_ADD(BN_SET_OP, "&", "intersection", "|", "union", "-", "difference");
  BN_ADD(BN_COMBINATION_FAMILY, "combination", "permutation", "repeated_combination", "repeated_permutation");
  BN_ADD(BN_SELECT_BANG, "select!", "filter!", "keep_if", "reject!", "delete_if");
  BN_ADD(BN_STOP_WALK,
    "find_index", "each_with_index", "any?", "all?", "none?", "one?", "find", "detect", "take_while");
  BN_ADD(BN_SELF_COPY, "freeze", "dup", "clone", "itself");
  BN_ADD(BN_CLASS_EVAL_FAMILY, "class_eval", "module_eval", "class_exec", "module_exec");
  BN_ADD(BN_KEY_QUERY, "key?", "has_key?", "include?", "member?");
  BN_ADD(BN_REBINDING_REACH_CALL,
    "call", "()", "instance_variable_set", "yield", "send", "__send__", "public_send", "instance_eval",
    "instance_exec");
  BN_ADD(BN_RANGE_MEMBERSHIP, "cover?", "include?", "member?", "===");
  BN_ADD(BN_EACH_WALK_OR_WITH_INDEX, "each", "each_with_index", "reverse_each", "each_entry");
  BN_ADD(BN_CALL_OR_YIELD, "call", "()", "[]", "yield");
  BN_ADD(BN_QUANTIFIER_OR_COUNT, "all?", "any?", "none?", "one?", "count");
  BN_ADD(BN_PUSH_UNSHIFT, "<<", "push", "append", "unshift");
  BN_ADD(BN_IDENTITY_QUERY, "equal?", "object_id", "__id__", "frozen?");
  BN_ADD(BN_INT_BIT_OP, "&", "|", "^", "<<", ">>");
  BN_ADD(BN_STR_EACH_ITER, "each_char", "each_line", "each_byte", "each_codepoint");
  BN_ADD(BN_STR_STRING_YIELD, "each_char", "each_line", "upto", "chars", "lines", "split", "scrub");
  BN_ADD(BN_KERNEL_CONVERSION_NAME, "Integer", "Float", "String", "Array", "Hash", "Rational", "Complex");
  BN_ADD(BN_BLOCK_LOOP_METHOD, "times", "each", "upto", "downto", "step", "loop", "each_with_index");
  BN_ADD(BN_REFLECTIVE_ACCESS,
    "instance_variable_get", "instance_variable_set", "class_variable_get", "class_variable_set",
    "const_get", "const_set", "remove_instance_variable", "remove_class_variable", "remove_const");
  BN_ADD(BN_UNSPELLED_IVAR_WRITER,
    "instance_variable_set", "define_singleton_method", "Marshal", "YAML", "Psych", "instance_eval",
    "instance_exec");
  BN_ADD(BN_LOCAL_REFLECTION, "eval", "binding", "local_variable_get", "local_variable_set", "local_variables");
  BN_ADD(BN_OBJECT_RECEIVER_HANDOFF,
    "to_enum", "enum_for", "method", "public_method", "instance_eval", "instance_exec");
  BN_ADD(BN_CLASS_COMPARE, "==", "!=", "equal?", "eql?");
  BN_ADD(BN_PRINT_DISPLAY_NAME, "p", "pp", "print", "puts");
  BN_ADD(BN_SOCKET_CLASS_NAME, "Socket", "TCPServer", "TCPSocket", "UDPSocket", "UNIXServer", "UNIXSocket");
  BN_ADD(BN_TIME_CTOR_NAME, "at", "gm", "local", "mktime", "now", "utc");
  BN_ADD(BN_EXC_RECEIVER_KW_CLASS, "FrozenError", "KeyError", "NameError", "NoMethodError");
  BN_ADD(BN_CLASS_SELF_ANSWER,
    "private_class_method", "public_class_method", "private_constant", "public_constant", "remove_method",
    "undef_method", "include", "extend", "prepend");
  BN_ADD(BN_CLASS_RELATIVES_QUERY, "ancestors", "superclass", "subclasses", "descendants", "included_modules");
  bn_trait_add_zlist(BN_METHOD_OBJECT_MAKER, method_object_maker_names);
  BN_ADD(BN_CONSTANT_OR_OBJECT_REFLECTION,
    "const_get", "const_source_location", "nesting", "attached_object", "each_object", "eval", "binding");
  BN_ADD(BN_MODULE_HOOK_NAME,
    "inherited", "included", "extended", "prepended", "method_added", "method_removed", "method_undefined",
    "const_added");
  BN_ADD(BN_BIVAR_KEYED_CLASS, "Array", "Hash", "Random", "String");
  BN_ADD(BN_FROZEN_VALUE_CLASS, "Integer", "Float", "Symbol", "NilClass", "TrueClass", "FalseClass", "Range");
  BN_ADD(BN_IVAR_REFLECTION_NAME,
    "instance_variable_get", "instance_variable_set", "instance_variable_defined?", "instance_variables",
    "remove_instance_variable");
  BN_ADD(BN_ARRAY_PUSH_FAMILY, "push", "<<", "append", "unshift", "prepend");
  BN_ADD(BN_STR_REASSIGN_MUTATOR, "prepend", "<<", "concat", "replace", "delete_prefix!", "delete_suffix!");
  BN_ADD(BN_INTEGER_ITERATION, "times", "upto", "downto", "step");
  BN_ADD(BN_NAME_TAKES_KEYWORDS, "readlines", "readline", "Integer", "Float", "Rational", "Complex");
  BN_ADD(BN_STRING_POSITION_MUTATOR, "slice!", "setbyte", "insert", "clear", "[]=");
  BN_ADD(BN_MATCH_FAMILY, "=~", "!~", "match?", "match");
  BN_ADD(BN_SCRIPT_ERROR_NAME, "ScriptError", "LoadError", "NotImplementedError", "SyntaxError");
  BN_ADD(BN_COMPARABLE_BUILTIN_NAME,
    "String", "Numeric", "Rational", "Complex", "Time", "Symbol", "Integer", "Float");
  BN_ADD(BN_SYMBOL_EXCEPTION_ACCESSOR, "reason", "tag", "key", "name");
  BN_ADD(BN_BOXED_SELF_CLASS_NAME, "Object", "Numeric", "Array", "Hash");
  BN_ADD(BN_ARYSUB_KERNEL_NAME, "to_enum", "enum_for", "frozen?", "!=");
  BN_ADD(BN_METHOD_READER_NAME,
    "name", "arity", "owner", "parameters", "source_location", "inspect", "to_s", "==", "hash", "receiver",
    "class");
  BN_ADD(BN_ENGINE_STRING_CONST,
    "RUBY_DESCRIPTION", "RUBY_VERSION", "RUBY_PLATFORM", "RUBY_ENGINE", "RUBY_ENGINE_VERSION",
    "RUBY_RELEASE_DATE", "RUBY_REVISION", "RUBY_COPYRIGHT");
  BN_ADD(BN_EMBEDDING_BUILTIN, "Array", "Hash", "String", "Time", "Range");
  BN_ADD(BN_NATIVE_DECL_NAME,
    "native_lib", "native_struct", "native_new", "native_method", "native_func", "native_share",
    "native_obj", "native_obj_reflect", "native_subclass");
  BN_ADD(BN_FFI_DECL_NAME,
    "ffi_lib", "ffi_lib_flags", "ffi_convention", "attach_function", "attach_variable", "callback",
    "native_func", "ffi_func");
  BN_ADD(BN_HASH_SELF_ANSWER, "each", "each_pair", "each_key", "each_value", "freeze", "to_h");
  BN_ADD(BN_CORE_CHANGE_CALL,
    "prepend", "include", "define_method", "alias_method", "remove_method", "undef_method", "send",
    "__send__", "public_send", "class_eval", "module_eval", "class_exec", "module_exec");
  BN_ADD(BN_METHOD_NAMING_CALL,
    "define_method", "define_singleton_method", "alias_method", "remove_method", "undef_method", "attr",
    "attr_accessor", "attr_reader", "attr_writer");
  BN_ADD(BN_CODEGEN_INTRINSIC_NAME,
    "__exc_class", "__rself_bound", "__ie_bind", "__enum_chain", "__enum_chain_of", "__aseq_step", "__enum_pairs",
    "__enum_count_int", "__enum_named");
  BN_ADD(BN_CLASS_ONLY_METHOD, "new", "allocate", "attached_object", "subclasses", "superclass");
  BN_ADD(BN_FRESH_ARRAY_BUILTIN_NAME,
    "map", "collect", "flat_map", "collect_concat", "filter_map", "select", "filter", "reject", "sort",
    "sort_by", "reverse", "uniq", "compact", "flatten", "zip", "split", "chars", "bytes", "unpack",
    "lines", "scan", "keys", "values", "dup", "take", "drop", "take_while", "drop_while", "rotate",
    "shuffle", "divmod", "entries", "+", "-", "*", "&", "|");
  BN_ADD(BN_CLASS_BODY_ACTING_NAME,
    "puts", "print", "p", "pp", "printf", "putc", "warn", "raise", "fail", "exit", "exit!", "abort",
    "sleep", "at_exit", "srand", "loop", "catch", "Integer", "Float", "String", "Array", "Hash",
    "Rational", "Complex", "format", "sprintf", "rand", "gets", "readline", "readlines", "system", "spawn",
    "exec", "fork", "`", "trap", "select", "open", "test", "syscall");
  BN_ADD(BN_BINARY_OPERATOR,
    "==", "!=", "eql?", "equal?", "===", "=~", "<=>", "<", "<=", ">", ">=", "+", "-", "*", "/", "%", "**",
    "<<", ">>", "&", "|", "^");
  BN_ADD(BN_CLASS_PLAIN_QUERY,
    "new", "allocate", "name", "to_s", "inspect", "===", "==", "!=", "<", "<=", ">", ">=", "<=>", "hash",
    "eql?", "equal?", "respond_to?", "is_a?", "kind_of?", "instance_of?", "const_defined?",
    "method_defined?", "instance_methods", "attr_accessor", "attr_reader", "attr_writer", "include?",
    "public", "private", "protected", "module_function");
  BN_ADD(BN_ARRAY_ROW_READ,
    "[]", "first", "last", "fetch", "each", "each_with_index", "size", "length", "empty?", "inspect",
    "to_s");
  BN_ADD(BN_ARRAY_ANSWERS_RECEIVER_NAME,
    "<<", "push", "append", "unshift", "prepend", "insert", "concat", "fill", "replace", "sort!",
    "sort_by!", "reverse!", "rotate!", "shuffle!", "map!", "collect!", "tap", "freeze", "itself", "to_a",
    "to_ary");
  BN_ADD(BN_SOCK_CONST_ALWAYS,
    "AF_INET", "AF_INET6", "AF_UNIX", "PF_INET", "PF_INET6", "PF_UNIX", "SOCK_STREAM", "SOCK_DGRAM",
    "SHUT_RD", "SHUT_WR", "SHUT_RDWR");
  BN_ADD(BN_STRING_READ_ONLY_METHOD,
    "[]", "slice", "byteslice", "getbyte", "ord", "chr", "index", "rindex", "include?", "start_with?",
    "end_with?", "count", "length", "size", "bytesize", "empty?", "to_i", "to_f", "hex", "oct", "match?",
    "casecmp", "casecmp?", "upcase", "downcase", "capitalize", "swapcase", "reverse", "strip", "lstrip",
    "rstrip", "chomp", "chop", "center", "ljust", "rjust", "each_char", "each_byte", "each_line", "chars",
    "bytes", "lines", "split", "sum", "hash", "unpack", "unpack1", "codepoints", "scan");
  BN_ADD(BN_STRING_REBIND_MUTATOR,
    "<<", "concat", "prepend", "insert", "replace", "[]=", "slice!", "setbyte", "bytesplice", "sub!",
    "gsub!", "chomp!", "scrub!", "tr!", "tr_s!", "delete!", "squeeze!", "delete_prefix!", "delete_suffix!",
    "append_as_bytes", "force_encoding", "encode!", "unicode_normalize!");
  BN_ADD(BN_NIL_METHOD,
    "!", "!=", "!~", "&", "<=>", "==", "===", "=~", "^", "__id__", "__send__", "class", "clone",
    "define_singleton_method", "display", "dup", "enum_for", "eql?", "equal?", "extend", "freeze",
    "frozen?", "hash", "inspect", "instance_eval", "instance_exec", "instance_of?",
    "instance_variable_defined?", "instance_variable_get", "instance_variable_set", "instance_variables",
    "is_a?", "itself", "kind_of?", "method", "methods", "nil?", "object_id", "private_methods",
    "protected_methods", "public_method", "public_methods", "public_send", "rationalize",
    "remove_instance_variable", "respond_to?", "send", "singleton_class", "singleton_method",
    "singleton_methods", "tap", "then", "to_a", "to_c", "to_enum", "to_f", "to_h", "to_i", "to_r", "to_s",
    "yield_self", "|");
  BN_ADD(BN_ARYSUB_OBJECT_NAME,
    "class", "singleton_class", "is_a?", "kind_of?", "instance_of?", "respond_to?", "equal?", "object_id",
    "__id__", "dup", "clone", "itself", "tap", "then", "yield_self", "instance_variable_get",
    "instance_variable_set", "instance_variable_defined?", "instance_variables",
    "remove_instance_variable", "send", "public_send", "__send__", "method", "public_method", "methods",
    "public_methods", "singleton_methods", "define_singleton_method", "extend", "instance_eval",
    "instance_exec", "nil?", "!", "display");
  BN_ADD(BN_MATH_FN_NAME,
    "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "sinh", "cosh", "tanh", "asinh", "acosh",
    "atanh", "exp", "log", "log2", "log10", "sqrt", "cbrt", "hypot", "ldexp", "erf", "erfc", "gamma",
    "lgamma", "frexp", "expm1", "log1p");
  BN_ADD(BN_HASH_READ_ONLY,
    "each", "each_pair", "[]", "fetch", "key?", "has_key?", "include?", "member?", "key", "keys", "values",
    "size", "length", "empty?", "dig", "to_a", "frozen?", "freeze", "each_key", "each_value", "values_at",
    "has_value?", "value?", "count", "any?", "all?", "none?", "find", "detect", "map", "collect", "select",
    "filter", "reject", "min_by", "max_by", "sort_by", "group_by", "sum", "inject", "reduce", "to_h",
    "invert", "sort", "first", "inspect", "to_s", "hash", "==");
  BN_ADD(BN_STDLIB_CONST_NAME,
    "Abbrev", "Addrinfo", "Base64", "BasicSocket", "Benchmark", "BigDecimal", "CGI", "CSV", "Coverage",
    "DRb", "Date", "DateTime", "DelegateClass", "Delegator", "Digest", "ERB", "English", "Etc", "FFI",
    "Fcntl", "Fiddle", "FileUtils", "Find", "Forwardable", "Gem", "GetoptLong", "IPAddr", "IPSocket",
    "JSON", "Logger", "Matrix", "Minitest", "Monitor", "MonitorMixin", "Net", "Observable", "Open3",
    "OpenSSL", "OpenStruct", "OptionParser", "PP", "PStore", "Prime", "Psych", "RbConfig", "Readline",
    "Resolv", "Ripper", "SecureRandom", "Shellwords", "SimpleDelegator", "SingleForwardable", "Singleton",
    "Socket", "StringIO", "StringScanner", "TCPServer", "TCPSocket", "TSort", "Tempfile", "Test",
    "Timeout", "UDPSocket", "UNIXServer", "UNIXSocket", "URI", "Vector", "WeakRef", "YAML", "Zlib");
  BN_ADD(BN_TOPLEVEL_CONST_NAME,
    "ARGF", "ARGV", "ArgumentError", "Array", "BasicObject", "Binding", "Class", "ClosedQueueError",
    "Comparable", "Complex", "ConditionVariable", "Data", "Dir", "ENV", "EOFError", "Encoding",
    "EncodingError", "Enumerable", "Enumerator", "Errno", "Exception", "FalseClass", "Fiber", "FiberError",
    "File", "FileTest", "Float", "FloatDomainError", "FrozenError", "GC", "Hash", "IO", "IOError",
    "IndexError", "Integer", "Interrupt", "Kernel", "KeyError", "LoadError", "LocalJumpError", "Marshal",
    "MatchData", "Math", "Method", "Module", "Mutex", "NameError", "NilClass", "NoMatchingPatternError",
    "NoMatchingPatternKeyError", "NoMemoryError", "NoMethodError", "NotImplementedError", "Numeric",
    "Object", "ObjectSpace", "Pathname", "Proc", "Process", "Queue", "RUBY_COPYRIGHT", "RUBY_DESCRIPTION",
    "RUBY_ENGINE", "RUBY_ENGINE_VERSION", "RUBY_PATCHLEVEL", "RUBY_PLATFORM", "RUBY_RELEASE_DATE",
    "RUBY_REVISION", "RUBY_VERSION", "Ractor", "Random", "Range", "RangeError", "Rational", "Refinement",
    "Regexp", "RegexpError", "Ruby", "RubyVM", "RuntimeError", "STDERR", "STDIN", "STDOUT", "ScriptError",
    "SecurityError", "Set", "Signal", "SignalException", "SizedQueue", "StandardError", "StopIteration",
    "String", "Struct", "Symbol", "SyntaxError", "SystemCallError", "SystemExit", "SystemStackError",
    "TOPLEVEL_BINDING", "Thread", "ThreadError", "ThreadGroup", "Time", "TracePoint", "TrueClass",
    "TypeError", "UnboundMethod", "UncaughtThrowError", "UnicodeNormalize", "Warning", "ZeroDivisionError");
  BN_ADD(BN_CONSTLESS_BUILTIN_NAME,
    "Object", "BasicObject", "Kernel", "Comparable", "Enumerable", "Array", "Hash", "String", "Integer",
    "Numeric", "Struct", "Data", "Symbol", "Proc", "Range", "Module", "Class", "Time", "Rational", "Fiber",
    "Mutex", "Queue", "SizedQueue", "ConditionVariable", "MatchData", "Method", "UnboundMethod",
    "NilClass", "TrueClass", "FalseClass", "Signal", "Warning");
  BN_ADD(BN_OBJECT_LOADER_RECV, "Marshal", "YAML", "Psych", "ObjectSpace", "JSON");
  BN_ADD(BN_YAML_LOADER_METH, "load", "unsafe_load", "load_file", "unsafe_load_file");
  BN_ADD(BN_JSON_LOADER_METH, "load", "load_file", "unsafe_load");
  BN_ADD(BN_RECORD_CLASS_CMETHOD, "new", "[]", "members", "inspect");
  BN_ADD(BN_VALUE_CTOR_CLASS, "Hash", "Array", "String", "Object");
  BN_ADD(BN_SINGLETON_CLASS_MAKER,
    "singleton_class", "extend", "define_singleton_method", "instance_variable_set", "class_variable_set",
    "private_class_method", "public_class_method", "refine");
  BN_ADD(BN_CLASS_OBJ_PRIV_BOTH,
    "const_added", "extended", "included", "method_added", "method_removed", "method_undefined",
    "prepended", "private", "protected", "public", "remove_const", "using");
  BN_ADD(BN_CLASS_OBJ_PRIV_MODULE,
    "append_features", "extend_object", "module_function", "prepend_features", "refine");
  BN_ADD(BN_OBJ_OWNER_BASIC, "equal?", "__send__", "==", "!=", "!");
  BN_ADD(BN_OBJ_OWNER_KERN,
    "class", "clone", "dup", "display", "enum_for", "eql?",
    "extend", "freeze", "frozen?", "hash", "inspect", "instance_of?",
    "instance_variable_get", "instance_variable_set", "instance_variables",
    "is_a?", "itself", "kind_of?", "method", "methods", "nil?",
    "object_id", "public_send", "respond_to?", "send",
    "tap", "then", "to_s", "yield_self", "===");
  BN_ADD(BN_OBJECT_METHOD_NAME,
    "!", "!=", "!~", "<=>", "==", "===", "__callee__", "__dir__", "__id__", "__method__",
    "__send__", "`", "class", "clone", "define_singleton_method", "display", "dup", "enum_for",
    "eql?", "equal?", "extend", "freeze", "frozen?", "hash", "initialize", "initialize_clone",
    "initialize_copy", "initialize_dup", "inspect", "instance_eval", "instance_exec",
    "instance_of?", "instance_variable_defined?", "instance_variable_get",
    "instance_variable_set", "instance_variables", "is_a?", "itself", "kind_of?", "method",
    "method_missing", "methods", "nil?", "object_id", "private_methods", "protected_methods",
    "public_method", "public_methods", "public_send", "remove_instance_variable", "respond_to?",
    "respond_to_missing?", "send", "singleton_class", "singleton_method",
    "singleton_method_added", "singleton_method_removed", "singleton_method_undefined",
    "singleton_methods", "tap", "then", "to_enum", "to_s", "yield_self");
  bn_trait_add_iter(BN_CLASS_OBJ_UNIVERSAL, class_object_universal_name);
  bn_trait_add_iter(BN_KERNEL_PRIVATE, kernel_private_method_at);
  bn_trait_add_iter(BN_ALLOCATOR_UNDEFINED_CLASS, allocator_undefined_class_at);
  BN_ADD(BN_KERNEL_MODULE_FUNCTION,
    "puts", "print", "p", "pp", "printf", "sprintf", "format", "putc",
    "raise", "fail", "exit", "exit!", "abort", "at_exit",
    "rand", "srand", "sleep", "gets", "readline", "readlines", "loop", "lambda", "proc",
    "block_given?", "catch", "throw", "caller", "binding", "__method__",
    "require", "require_relative", "load", "warn", "system", "exec", "spawn", "fork",
    "select", "trap",
    "Integer", "Float", "String", "Array", "Hash", "Rational", "Complex");
  BN_ADD(BN_KERNEL_FN_USES_SELF, "binding", "puts", "print", "printf", "gets", "readline", "readlines");
  BN_ADD(BN_NUMERIC_OWNS,
    "%", "+@", "-@", "<=>", "abs", "abs2", "angle", "arg", "ceil", "clone", "coerce", "conj",
    "conjugate", "denominator", "div", "divmod", "dup", "eql?", "fdiv", "finite?", "floor", "i",
    "imag", "imaginary", "infinite?", "integer?", "magnitude", "modulo", "negative?", "nonzero?",
    "numerator", "phase", "polar", "positive?", "quo", "real", "real?", "rect", "rectangular",
    "remainder", "round", "step", "to_c", "to_int", "truncate", "zero?");
  BN_ADD(BN_LAZY_CHAIN_NAME,
    "chunk", "chunk_while", "collect", "collect_concat", "compact", "drop", "drop_while",
    "filter", "filter_map", "find_all", "flat_map", "grep", "grep_v", "lazy", "map", "reject",
    "select", "slice_after", "slice_before", "slice_when", "take", "take_while", "uniq", "with_index");
  BN_ADD(BN_LAZY_FORCING_ALWAYS,
    "all?", "any?", "count", "entries", "first", "force", "include?", "inject", "max",
    "member?", "min", "minmax", "none?", "one?", "reduce", "sort", "sum", "tally", "to_a",
    "to_h", "to_set");
  BN_ADD(BN_LAZY_FORCING_BLOCK,
    "cycle", "detect", "each", "each_with_index", "each_with_object", "find",
    "find_index", "group_by", "max_by", "min_by", "minmax_by", "partition", "sort_by",
    "with_object", "zip");
  BN_ADD(BN_CHECKED_GVAR_NAME,
    "$~", "$/", "$\\", "$,", "$;", "$-0", "$-F", "$-i", "$.", "$$", "$?", "$*", "$<",
    "$!", "$@", "$FILENAME", "$-W", "$-a", "$-l", "$-p");
  BN_ADD(BN_RUNTIME_GVAR_NAME,
    "stdout", "stderr", "stdin", "PROGRAM_NAME", "LOAD_PATH", "LOADED_FEATURES",
    "VERBOSE", "DEBUG", "FILENAME", "_");
  BN_ADD(BN_RUNTIME_CONST_NAME,
    "STDIN", "STDOUT", "STDERR", "ARGV", "ARGF", "ENV", "DATA", "TOPLEVEL_BINDING");
  BN_ADD(BN_FRAME_READING_FUNCTION,
    "__method__", "__callee__", "__dir__", "binding", "block_given?", "caller",
    "caller_locations", "local_variables");
  BN_ADD(BN_COMPARABLE_MODULE_METHOD, "<", "<=", "==", ">", ">=", "between?", "clamp");
  BN_ADD(BN_ENUMERABLE_BUILTIN_CLASS,
    "Array", "Hash", "Range", "Enumerator", "Struct", "IO", "File", "Dir");
  BN_ADD(BN_METHOD_PRESENCE_BY_NAME, "respond_to?", "instance_method", "public_instance_method", "method", "public_method");
  bn_trait_add_iter(BN_METHOD_PRESENCE_BY_NAME, method_defined_name_at);
  for (int i = 0; i < MLIST_N; i++) {
    bn_trait_add_list(mlist_tbl[i].flags & ML_CHAIN ? BN_METHOD_PRESENCE_LISTS : BN_METHOD_PRESENCE_CHAIN_LISTS, &mlist_tbl[i].name, 1);
    if (mlist_tbl[i].flags & ML_INSTANCE) bn_trait_add_list(BN_INSTANCE_METHOD_LIST, &mlist_tbl[i].name, 1);
  }
  BN_ADD(BN_CLASS_VALUE_REFLECTION,
    "const_defined?", "class_variable_get", "class_variable_set", "class_variable_defined?");
  bn_trait_add_zlist(BN_STRUCT_NAMES, struct_names);
  bn_trait_add_zlist(BN_STRUCT_CORE_NAMES, struct_core_names);
  bn_trait_add_zlist(BN_DYN_IVAR_SET_NAME, dyn_ivar_set_names);
  BN_ADD(BN_BUILTIN_IO_EXTRA, "print", "puts", "write", "syswrite", "gets", "readline", "readlines");
  BN_ADD(BN_MAIN_SELF_METHOD, "include", "public", "private", "define_method", "using", "ruby2_keywords");
  BN_ADD(BN_DEFERRED_BLOCK_BARE, "proc", "lambda", "define_method", "define_singleton_method", "at_exit");
  BN_ADD(BN_STRH_ELEM_1, "[]", "at", "fetch", "dig");
  BN_ADD(BN_STRH_ELEM_0, "first", "last", "min", "max", "sample");
  BN_ADD(BN_STRH_TAKE_0, "pop", "shift");
  bn_trait_ready = 1;
}
#undef BN_ADD

static inline BnTraits bn_traits(const char *s) {
  BnTraits z = { { 0, 0 } };
  if (!s) return z;
  if (!bn_trait_ready) bn_trait_init();
  unsigned h = sp_strhash(s) & (BN_TRAIT_CAP - 1);
  for (;; h = (h + 1) & (BN_TRAIT_CAP - 1)) {
    const char *k = bn_trait_ht[h].name;
    if (!k) return z;
    if (sp_streq(k, s)) return bn_trait_ht[h].t;
  }
}

static inline int bn_has(const char *s, unsigned bit) {
  BnTraits t = bn_traits(s);
  return BN_TEST(t, bit);
}

int is_zip_name(const char *n) {
  return sp_streq(n, "zip");
}

int is_dig_name(const char *n) {
  return sp_streq(n, "dig");
}

/* the match name that takes a start position (match?(pattern, pos)) */
int is_match_p_name(const char *n) {
  return sp_streq(n, "match?");
}

/* `Struct.new(...)` / `Data.define(...)`: the call that builds a record
   class, by its receiver's constant name and the method */
int is_record_class_builder(const char *recv, const char *meth) {
  return recv && meth && ((sp_streq(recv, "Struct") && sp_streq(meth, "new")) || is_data_class_builder(recv, meth));
}
/* ...of them, `Data.define(...)`, whose class is a Data class */
int is_data_class_builder(const char *recv, const char *meth) {
  return recv && meth && sp_streq(recv, "Data") && sp_streq(meth, "define");
}

/* The class methods a class Struct.new or Data.define makes answers of its
   own (its singleton's, not Struct's or Data's): new, [], members, inspect,
   and a Struct's keyword_init? (data: a Data class) */
int is_record_class_cmethod(const char *n, int data) {
  if (!n) return 0;
  return bn_has(n, BN_RECORD_CLASS_CMETHOD) || (!data && sp_streq(n, "keyword_init?"));
}
/* ...of them, the ones that take arguments: the constructors, new and [] */
int is_record_class_cmethod_with_args(const char *n) {
  return n && (sp_streq(n, "new") || sp_streq(n, "[]"));
}
/* ...of them, the ones a block Struct.new or Data.define runs answers on
   self, as Object's and Module's are: members, keyword_init? */
int is_record_block_self_cmethod(const char *n) {
  return n && (sp_streq(n, "members") || sp_streq(n, "keyword_init?"));
}

/* Class.new: the builder of an anonymous class */
int is_class_new(const char *recv, const char *meth) { return is_new_name(meth) && is_class_const_name(recv); }
/* Module.new: the builder of an anonymous module */
int is_module_new(const char *recv, const char *meth) { return is_new_name(meth) && is_module_const_name(recv); }

/* Struct.new, Data.define, Class.new, Module.new: the builders of a class or a
   module, whose block runs as its body */
int is_class_builder(const char *recv, const char *meth) {
  return is_record_class_builder(recv, meth) || is_class_new(recv, meth) || is_module_new(recv, meth);
}

/* Hash.new, Array.new, String.new, Object.new: a builtin's own constructor */
int is_value_constructor(const char *recv, const char *meth) {
  return recv && meth && sp_streq(meth, "new") && bn_has(recv, BN_VALUE_CTOR_CLASS);
}

/* the Array class's own name, exactly */
int is_array_class_name(const char *n) {
  return n && sp_streq(n, "Array");
}
/* `Array.new(...)`, by its receiver's constant name and the method */
int is_array_new(const char *recv, const char *meth) {
  return is_array_class_name(recv) && meth && sp_streq(meth, "new");
}

int is_call_alias(const char *n) {
  return sp_streq(n, "call") || sp_streq(n, "()") || sp_streq(n, "[]");
}

int is_method_invoke(const char *n) {
  return is_call_alias(n) || sp_streq(n, "===");
}

int is_bind_call(const char *n) { return n && sp_streq(n, "bind_call"); }
/* bind: an UnboundMethod's Method bound to its argument */
int is_bind_name(const char *n) { return n && sp_streq(n, "bind"); }

int is_kind_query(const char *n) {
  return sp_streq(n, "is_a?") || sp_streq(n, "kind_of?") || sp_streq(n, "instance_of?");
}

int is_instance_of_query(const char *n) { return n && sp_streq(n, "instance_of?"); }
int is_case_eq(const char *n) { return n && sp_streq(n, "==="); }


int is_round_family(const char *n) {
  return bn_has(n, BN_ROUND_FAMILY);
}

int is_push_alias(const char *n) {
  return sp_streq(n, "push") || sp_streq(n, "<<") || sp_streq(n, "append");
}

/* A builtin of this name answers, where it answers an Array, a new one
   nothing else holds. */
int fresh_array_builtin_name(const char *nm) {
  return bn_has(nm, BN_FRESH_ARRAY_BUILTIN_NAME);
}

int is_bit_op(const char *n) {
  return sp_streq(n, "&") || sp_streq(n, "|") || sp_streq(n, "^");
}

int is_basic_arith(const char *n) {
  return bn_has(n, BN_BASIC_ARITH);
}

int is_int_arith_op(const char *n) {
  return is_basic_arith(n) || sp_streq(n, "%");
}

int is_object_class_name(const char *n) {
  return sp_streq(n, "Object");
}

int is_object_root(const char *n) {
  return sp_streq(n, "Object") || sp_streq(n, "BasicObject") || sp_streq(n, "Kernel");
}

int is_send_family(const char *n) {
  return sp_streq(n, "send") || sp_streq(n, "__send__") || is_public_send(n);
}
const char *const send_family_names[] = { "send", "__send__", "public_send", NULL };
const char *const method_object_maker_names[] = { "method", "public_method", "singleton_method", "instance_method", "public_instance_method", NULL };
int is_public_send(const char *n) {
  return sp_streq(n, "public_send");
}

/* The calls whose arguments name a method by a value (a Symbol, a String,
   or one computed at run time): the send family, the Method and
   UnboundMethod readers, define/alias/respond_to?/method_defined?. A
   computed name among them can call or answer for any method the
   receiver has; the analysis bounds it by the literals that reach it
   (cf_collect_dyn), and the load graph counts a program's literals as
   names where one is. */
int is_method_name_reflection(const char *n) {
  return bn_has(n, BN_METHOD_NAME_REFLECTION);
}

/* The calls given their code as a String, which the load graph reads as the
   code it is */
int is_code_eval_name(const char *n) {
  return bn_has(n, BN_CODE_EVAL_NAME);
}

/* A Symbol made of a value: the name it makes is known only at run time */
int is_symbol_conversion(const char *n) {
  return sp_streq(n, "to_sym") || sp_streq(n, "intern");
}

/* The name a builtins/ file gives a helper of its own (the enumerator's
   `__enumw_map`, enumerable.rb's `__no_false`, ThreadGroup's `__remove`):
   a leading `__`, without the trailing one of CRuby's own `__send__`,
   `__id__` and `__method__`. A definition of that name in a builtins/ file
   is the compiler's, not a Ruby method (comp_scope_is_private_helper). */
int is_builtin_helper_name(const char *n) {
  size_t l = n ? strlen(n) : 0;
  return l > 2 && n[0] == '_' && n[1] == '_' && !(n[l - 1] == '_' && n[l - 2] == '_');
}
/* A call the compiler made, not the program: one a desugar makes for its own
   lowering (`__enum_chain_of`, a helper's name), or leaves out of the tree */
int is_compiler_call_name(const char *n) { return is_builtin_helper_name(n) || (n && sp_streq(n, ORPHANED_CALL_NAME)); }

/* A call that can run code the analysis does not see, or capture a String:
   send and its siblings, call, new, lambda/proc, freeze, eval, and the
   instance_* / class_* / module_* / *method* reflection families. */
int is_opaque_reaching_call(const char *n) {
  if (!n) return 0;
  return bn_has(n, BN_OPAQUE_REACHING_CALL) || strncmp(n, "instance_", 9) == 0 ||
         strncmp(n, "class_", 6) == 0 || strncmp(n, "module_", 7) == 0 ||
         strstr(n, "method") != NULL;
}

/* A builtin call that hands Ruby code to the runtime to run later, at a
   point where no call in the running method names it: a thread's or a
   fiber's body, and a signal handler (run inside the C handler, at any
   instruction). `recv` is the receiver's constant name, NULL for a bare
   call. */
int is_async_code_entry(const char *recv, const char *n) {
  if (!n) return 0;
  if (sp_streq(n, "trap")) return !recv || sp_streq(recv, "Signal");
  if (!recv) return 0;
  if (sp_streq(recv, "Thread"))
    return sp_streq(n, "new") || sp_streq(n, "start") || sp_streq(n, "fork");
  return sp_streq(recv, "Fiber") && sp_streq(n, "new");
}

/* at_exit: its block runs once the load phase is over, when the program exits */
int is_at_exit_name(const char *n) {
  return n && sp_streq(n, "at_exit");
}

/* Enumerator.new: its block is the Enumerator's generator, which hands its
   values out through the yielder and whose own value is thrown away */
int is_enumerator_generator(const char *recv, const char *n) {
  return recv && n && sp_streq(recv, "Enumerator") && sp_streq(n, "new");
}

/* A call whose block the program keeps to run later, not before the call
   answers: a Proc or lambda made of it (`proc`, `lambda`, `Proc.new`), a
   method body (`define_method`, `define_singleton_method`), code run on its
   own (a thread, a fiber, a signal handler: is_async_code_entry), at exit
   (`at_exit`) or at collection (`ObjectSpace.define_finalizer`), and an
   Enumerator's generator (`Enumerator.new`). */
int is_deferred_block_call(const char *recv, const char *n) {
  if (!n) return 0;
  if (bn_has(n, BN_DEFERRED_BLOCK_BARE) || is_async_code_entry(recv, n)) return 1;
  if (!recv) return 0;
  return (sp_streq(n, "new") && (sp_streq(recv, "Proc") || sp_streq(recv, "Enumerator"))) ||
         (sp_streq(recv, "ObjectSpace") && sp_streq(n, "define_finalizer"));
}

int is_name_reader(const char *n) {
  return sp_streq(n, "name") || sp_streq(n, "to_s") || sp_streq(n, "inspect");
}

/* A name every builtin class that has it (Module, Symbol, Method, Thread,
   Encoding, NameError) answers by reading a value, running no Ruby code */
int is_plain_builtin_reader(const char *n) {
  return sp_streq(n, "name");
}

/* `tap` alone: it answers its receiver, where then/yield_self answer the
   block's value (is_tap_alias takes all three) */
int is_tap_name(const char *n) {
  return sp_streq(n, "tap");
}

int is_itself_name(const char *n) {
  return sp_streq(n, "itself");
}

int is_each_char_name(const char *n) {
  return sp_streq(n, "each_char");
}
int is_run_grouping(const char *n) {
  return n && (sp_streq(n, "chunk_while") || sp_streq(n, "slice_when") || sp_streq(n, "slice_before") ||
         sp_streq(n, "slice_after") || sp_streq(n, "chunk"));
}

int is_tap_alias(const char *n) {
  return sp_streq(n, "tap") || sp_streq(n, "then") || sp_streq(n, "yield_self");
}

int is_quantifier(const char *n) {
  return bn_has(n, BN_QUANTIFIER);
}

/* NameError or NoMethodError, whose .new takes the missing name second */
int is_name_error_class(const char *n) {
  return n && (sp_streq(n, "NameError") || sp_streq(n, "NoMethodError"));
}

int is_no_method_error_class(const char *n) {
  return n && sp_streq(n, "NoMethodError");
}

int is_set_op(const char *n) {
  return bn_has(n, BN_SET_OP);
}

int is_combination_family(const char *n) {
  return bn_has(n, BN_COMBINATION_FAMILY);
}

/* The visibility a bare `module_function` / `public` / `private` /
   `protected` sets: BVIS_* as named, 0 for any other name. */
int visibility_of_name(const char *n) {
  static const struct { const char *name; int vis; } tbl[] = {
    { "public", BVIS_PUBLIC }, { "private", BVIS_PRIVATE },
    { "protected", BVIS_PROTECTED }, { "module_function", BVIS_MODULE_FUNCTION },
  };
  if (!n) return 0;
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
    if (sp_streq(n, tbl[i].name)) return tbl[i].vis;
  return 0;
}

int is_select_bang(const char *n) {
  return bn_has(n, BN_SELECT_BANG);
}




int is_stop_walk(const char *n) {
  return bn_has(n, BN_STOP_WALK);
}

int is_range_member_walk(const char *n) {
  return sp_streq(n, "each") || sp_streq(n, "each_entry") || sp_streq(n, "step");
}

int is_find_index(const char *n) {
  return sp_streq(n, "find_index");
}

int is_each_entry(const char *n) {
  return sp_streq(n, "each_entry");
}

int is_each_name(const char *n) {
  return sp_streq(n, "each");
}

int is_each_walk(const char *n) {
  return sp_streq(n, "each") || sp_streq(n, "each_entry") || sp_streq(n, "reverse_each");
}

int is_index_query(const char *n) {
  return sp_streq(n, "find_index") || sp_streq(n, "index") || sp_streq(n, "rindex");
}

int is_self_copy(const char *n) {
  return bn_has(n, BN_SELF_COPY);
}

int is_step_call(const char *n) { return sp_streq(n, "step"); }

int is_int_step(const char *n) {
  return sp_streq(n, "times") || sp_streq(n, "upto") || sp_streq(n, "downto");
}

/* The builtin protocol's next method when the receiver has no override, and
   what CRuby answers before it calls that method (BuiltinCut): the same object
   answers true for Comparable#== and Kernel#===, `!=` negates the `==` it
   calls so the same object answers false once that `==` goes on to `<=>` (a
   `==` that is itself undefined raises: `when` names the one delegate the
   shortcut is defined for), and clamp checks its bounds first. */
static const struct { const char *name, *delegate; int cut; const char *cut_when_gone; } k_operator_rows[] = {
  { "!=",       "==",  BCUT_SAME_FALSE, "<=>" },
  { "===",      "==",  BCUT_SAME_TRUE,  NULL },
  { "==",       "<=>", BCUT_SAME_TRUE,  NULL },
  { "<",        "<=>", BCUT_NONE,       NULL },
  { "<=",       "<=>", BCUT_NONE,       NULL },
  { ">",        "<=>", BCUT_NONE,       NULL },
  { ">=",       "<=>", BCUT_NONE,       NULL },
  { "between?", "<=>", BCUT_NONE,       NULL },
  { "clamp",    "<=>", BCUT_CLAMP,      NULL },
};
const char *builtin_operator_delegate(const char *name) {
  for (size_t i = 0; i < sizeof k_operator_rows / sizeof k_operator_rows[0]; i++)
    if (sp_streq(name, k_operator_rows[i].name)) return k_operator_rows[i].delegate;
  return NULL;
}
int builtin_operator_cut(const char *name, const char *gone) {
  if (sp_streq(name, gone)) return BCUT_NONE;   /* the operator itself is undefined: no shortcut runs */
  for (size_t i = 0; i < sizeof k_operator_rows / sizeof k_operator_rows[0]; i++)
    if (sp_streq(name, k_operator_rows[i].name))
      return !k_operator_rows[i].cut_when_gone || sp_streq(gone, k_operator_rows[i].cut_when_gone) ? k_operator_rows[i].cut : BCUT_NONE;
  return BCUT_NONE;
}

int is_rindex_name(const char *n) { return n && sp_streq(n, "rindex"); }

int is_equality_name(const char *n) {
  return sp_streq(n, "equal?") || sp_streq(n, "eql?") || sp_streq(n, "==");
}

int is_bits_query(const char *n) {
  return sp_streq(n, "allbits?") || sp_streq(n, "anybits?") || sp_streq(n, "nobits?");
}

int is_count_alias(const char *n) {
  return sp_streq(n, "length") || sp_streq(n, "size") || sp_streq(n, "count");
}

int is_class_eval_family(const char *n) {
  return bn_has(n, BN_CLASS_EVAL_FAMILY);
}

/* class_exec and module_exec: the block takes the call's arguments */
int is_class_exec_name(const char *n) {
  return sp_streq(n, "class_exec") || sp_streq(n, "module_exec");
}

int is_eval_exec_family(const char *n) {
  return is_class_eval_family(n) || sp_streq(n, "instance_eval") || sp_streq(n, "instance_exec");
}

/* The calls that run a String in the class or module they are called on, as
   its body's code: class_eval and module_eval (their exec kin take only a
   block) */
int is_class_eval_text_name(const char *n) {
  return sp_streq(n, "class_eval") || sp_streq(n, "module_eval");
}

/* The calls that read the frame a String of code runs in: one that runs
   code itself, the frame's binding, and its file's directory, which an
   eval's text answers its own */
int is_eval_frame_reader(const char *n) {
  return is_code_eval_name(n) || is_eval_exec_family(n) || sp_streq(n, "binding") || sp_streq(n, "__dir__");
}

int is_key_query(const char *n) {
  return bn_has(n, BN_KEY_QUERY);
}

int is_receiver_conversion(const char *n) {
  return sp_streq(n, "to_s") || sp_streq(n, "to_str") || sp_streq(n, "itself");
}
int is_to_s_name(const char *n) { return n && sp_streq(n, "to_s"); }

/* A call that can run code of the program's own the walk does not see, and
   so rebind a variable through it: a proc's call, a send, a reflective
   write or eval, a yield. */
int is_rebinding_reach_call(const char *n) {
  return bn_has(n, BN_REBINDING_REACH_CALL);
}

int is_message_name(const char *n) { return n && sp_streq(n, "message"); }

int is_range_membership(const char *n) {
  return bn_has(n, BN_RANGE_MEMBERSHIP);
}

int is_each_walk_or_with_index(const char *n) {
  return bn_has(n, BN_EACH_WALK_OR_WITH_INDEX);
}

int is_call_or_yield(const char *n) {
  return bn_has(n, BN_CALL_OR_YIELD);
}

int is_proc_invoke(const char *n) {
  return is_call_or_yield(n) || sp_streq(n, "===");
}

int is_quantifier_or_count(const char *n) {
  return bn_has(n, BN_QUANTIFIER_OR_COUNT);
}

/* A zero-argument Array mutator that answers its receiver: push, append and
   unshift with nothing to add. */
int is_array_self_mutator0(const char *n) {
  return sp_streq(n, "push") || sp_streq(n, "append") || sp_streq(n, "unshift");
}

int is_push_unshift(const char *n) {
  return bn_has(n, BN_PUSH_UNSHIFT);
}

/* The names of the calls that add to $LOAD_PATH: Array's pushes and concat. */
int is_load_path_write(const char *n) {
  return is_array_push_family(n) || is_concat_name(n);
}

/* The names whose call on a boxed receiver is written as Object's own
   builtin (the receiver's identity, hash key or instance variables)
   rather than as a dispatch over the classes that define the name
   (emit_call_identity_arms, emit_poly_ivar_list). */
int is_poly_object_surface_name(const char *n) {
  return is_identity_value_name(n) || sp_streq(n, "instance_variables");
}
/* A call whose answer tells an object from a copy of it: its identity, or
   whether it is frozen (a copy of a String later frozen is not). */
int is_identity_query(const char *n) {
  return bn_has(n, BN_IDENTITY_QUERY);
}

/* Fixed arity of a boxed String reader's builtin fallback in a general send. */
int string_boxed_reader_arity(const char *n) {
  if (is_len_alias(n) || sp_streq(n, "empty?")) return 0;
  if (is_spaceship_name(n) || sp_streq(n, "unpack1")) return 1;
  return -1;
}
int is_string_boxed_reader(const char *n) {
  return string_boxed_reader_arity(n) >= 0;
}

int is_len_alias(const char *n) {
  return sp_streq(n, "length") || sp_streq(n, "size");
}

/* The named spelling of Array#-: its functions raise under - (#9347). */
int is_difference_spelling(const char *n) {
  return sp_streq(n, "difference");
}

/* The spellings of an Array's or Hash's length whose function names length
   (sp_*Array_length_m): a nil receiver raises under the name as written, which
   is length's own only for length itself (#9347). */
int is_length_spelling(const char *n) {
  return sp_streq(n, "size") || sp_streq(n, "count") || sp_streq(n, "empty?");
}

int is_add_sub_mul(const char *n) {
  return sp_streq(n, "+") || sp_streq(n, "-") || sp_streq(n, "*");
}

int is_int_bit_op(const char *n) {
  return bn_has(n, BN_INT_BIT_OP);
}

int is_str_each_iter(const char *n) {
  return bn_has(n, BN_STR_EACH_ITER);
}

int is_freeze_name(const char *n) { return sp_streq(n, "freeze"); }

int is_str_line_method(const char *name) {
  return sp_streq(name, "lines") || sp_streq(name, "each_line");
}
int is_str_string_yield(const char *n) {
  return bn_has(n, BN_STR_STRING_YIELD);
}

int is_unpack_name(const char *n) {
  return sp_streq(n, "unpack");
}

int is_catch_name(const char *n) { return sp_streq(n, "catch"); }
int is_throw_name(const char *n) { return sp_streq(n, "throw"); }
int is_exit_name(const char *n) { return sp_streq(n, "exit") || sp_streq(n, "exit!"); }
int is_abort_name(const char *n) { return sp_streq(n, "abort"); }
int is_fork_name(const char *n) { return sp_streq(n, "fork"); }
int is_sleep_name(const char *n) { return sp_streq(n, "sleep"); }
int is_select_name(const char *n) { return sp_streq(n, "select"); }
int is_warn_name(const char *n) { return sp_streq(n, "warn"); }
int is_caller_name(const char *n) { return sp_streq(n, "caller"); }
int is_caller_locations_name(const char *n) { return sp_streq(n, "caller_locations"); }
int is_system_name(const char *n) { return sp_streq(n, "system"); }
int is_trap_name(const char *n) { return sp_streq(n, "trap"); }
int is_kernel_conversion_name(const char *n) {
  return bn_has(n, BN_KERNEL_CONVERSION_NAME);
}

int is_diverging_call(const char *n) {
  const BuiltinOp *r = bop_kernel_fn_named(n);
  return r && (r->flags & BOPF_DIVERGES);
}

int is_block_loop_method(const char *n) {
  return bn_has(n, BN_BLOCK_LOOP_METHOD);
}

int is_each_window(const char *n) {
  return sp_streq(n, "each_cons") || sp_streq(n, "each_slice");
}

int is_sum_name(const char *n) { return n && sp_streq(n, "sum"); }

int is_reduce_alias(const char *n) {
  return sp_streq(n, "inject") || sp_streq(n, "reduce");
}

const char *boxed_thread_method_fn(const char *n, int argc) {
  static const char *const names[][3] = {
    { "priority", "sp_poly_thread_priority", "0" }, { "stop?", "sp_poly_thread_stop_p", "0" },
    { "wakeup", "sp_poly_thread_wakeup", "0" }, { "run", "sp_poly_thread_run", "0" },
    { "name=", "sp_poly_thread_set_name", "1" }, { "report_on_exception=", "sp_poly_thread_set_report", "1" },
    { "abort_on_exception=", "sp_poly_thread_set_abort", "1" },
    { "priority=", "sp_poly_thread_set_priority", "1" } };
  for (size_t k = 0; n && k < sizeof names / sizeof names[0]; k++)
    if (sp_streq(n, names[k][0]) && argc == names[k][2][0] - '0') return names[k][1];
  return NULL;
}

int is_minmax_query(const char *n) {
  return sp_streq(n, "min") || sp_streq(n, "max");
}

int is_minmax_pair(const char *n) { return n && sp_streq(n, "minmax"); }

int is_endpoint_query(const char *n) {
  return sp_streq(n, "first") || sp_streq(n, "last");
}
int is_endpoint_first(const char *n) {
  return n && sp_streq(n, "first");
}

int is_map_alias(const char *n) {
  return sp_streq(n, "map") || sp_streq(n, "collect");
}

int is_instance_eval_family(const char *n) {
  return sp_streq(n, "instance_eval") || sp_streq(n, "instance_exec");
}
/* The reflective reads and writes of a variable by the name it is given: the
   ivar, class variable and constant accessors and removers */
int is_reflective_access(const char *n) {
  return bn_has(n, BN_REFLECTIVE_ACCESS);
}
/* The names that let a program set an instance variable it does not spell,
   or one of an object it does not name: instance_variable_set, a block run
   with another self (instance_eval, instance_exec, define_singleton_method),
   and Marshal, YAML and Psych, which load objects with their ivars set
   (ivar_never_set_in) */
int is_unspelled_ivar_writer(const char *n) {
  return bn_has(n, BN_UNSPELLED_IVAR_WRITER);
}
/* The calls that reach an object's instance variables or methods by a name
   or a block they are given, or hand the object on as a receiver: the ivar
   reflections, the method lookups and sends, a block run with the object as
   self, an Enumerator or Method made of it */
int is_object_reach_reflection(const char *n) {
  return n && (is_ivar_reflection_name(n) || is_unspelled_ivar_writer(n) || is_instance_eval_family(n) ||
               is_method_name_reflection(n) || is_object_receiver_handoff(n));
}
/* The methods whose CRuby answer turns on the name they are given: a
   NameError for one not allowed as a name of its kind, or for one that is
   not there. The reflective accesses of a variable or constant by name and
   the questions about one (`Object.class_variable_get("x")`,
   `const_source_location("lower")`), the method-list calls (attr_reader,
   remove_method, undef_method) and alias_method, the visibility calls given
   names, and ruby2_keywords. (The method lookups by name, instance_method
   and method, are the call plan's cu_lookup_by_name.) */
int is_name_checked_call(const char *n) {
  return n && (is_reflective_access(n) || is_const_query_name(n) || is_const_visibility_name(n) ||
               is_cvar_defined_name(n) || is_ivar_reflection_name(n) ||
               is_method_list_call(n) || is_alias_method_name(n) || visibility_of_name(n) ||
               class_method_vis_of_name(n) || sp_streq(n, "ruby2_keywords"));
}
/* The reflective listings of a kind of variable */
int is_reflective_listing(const char *n) {
  return sp_streq(n, "instance_variables") || sp_streq(n, "class_variables") || sp_streq(n, "constants");
}
/* The calls that reach a local by a name or a string of code */
int is_local_reflection(const char *n) {
  return bn_has(n, BN_LOCAL_REFLECTION);
}

/* Kernel#block_given?, which asks of the method it is written in */
int is_block_given_name(const char *n) {
  return sp_streq(n, "block_given?");
}

int is_find_alias(const char *n) {
  return sp_streq(n, "find") || sp_streq(n, "detect");
}

int is_mul_or_pow(const char *n) {
  return sp_streq(n, "*") || sp_streq(n, "**");
}

int is_proc_constructor(const char *n) {
  return sp_streq(n, "proc") || sp_streq(n, "lambda");
}

int is_lambda_constructor(const char *n) {
  return sp_streq(n, "lambda");
}

/* to_a / force: the calls ending a lazy chain that code generation lowers
   whole, as its terminal (it tests `first` itself beside them). Which call
   forces a Lazy at all, for the record's reading of where a chain runs, is
   is_lazy_forcing_name's question; these are a subset of its names. */
int is_lazy_force(const char *n) {
  return n && (sp_streq(n, "to_a") || sp_streq(n, "force"));
}
/* first: the terminal of a lazy chain that takes a count (bare, the element) */
int is_lazy_first(const char *n) {
  return n && sp_streq(n, "first");
}

int is_with_object_alias(const char *n) {
  return sp_streq(n, "each_with_object") || sp_streq(n, "with_object");
}

int is_indexed_each(const char *n) {
  return sp_streq(n, "each_index") || sp_streq(n, "each_with_index");
}

int is_range_bound_reader(const char *n) {
  return sp_streq(n, "begin") || sp_streq(n, "end");
}

int is_each_or_index(const char *n) {
  return sp_streq(n, "each") || sp_streq(n, "each_with_index");
}

int is_find_or_take_while(const char *n) {
  return sp_streq(n, "find") || sp_streq(n, "detect") || sp_streq(n, "take_while");
}

/* each_slice each_cons each_with_index find_index: the Enumerable names
   whose blockless Enumerator, or value search, a program Enumerable answers
   by running its #each only as far as it is read (__to_enum_each) */
int is_each_gen_reader(const char *n) {
  return n && (is_each_window(n) || sp_streq(n, "each_with_index") || sp_streq(n, "find_index"));
}

int is_membership_alias(const char *n) {
  return sp_streq(n, "include?") || sp_streq(n, "member?");
}

int is_element_at_alias(const char *n) {
  return sp_streq(n, "[]") || sp_streq(n, "at");
}

int is_hash_transform(const char *n) {
  return sp_streq(n, "transform_values") || sp_streq(n, "transform_keys");
}

/* the calls whose block is the fallback for a missing key or index: they
   hand it the one value they could not find */
int is_fallback_block_call(const char *n) {
  return sp_streq(n, "fetch") || sp_streq(n, "delete") || sp_streq(n, "fetch_values");
}
/* delete: removal by key */
int is_delete_name(const char *n) { return n && sp_streq(n, "delete"); }

int is_sort_family(const char *n) {
  return sp_streq(n, "sort") || sp_streq(n, "sort!");
}

int is_store_alias(const char *n) {
  return sp_streq(n, "[]=") || sp_streq(n, "store");
}

int is_hash_default_setter(const char *n) {
  return sp_streq(n, "default=");
}

int is_hash_merge_bang(const char *n) {
  return sp_streq(n, "merge!") || sp_streq(n, "update");
}

int is_append_concat(const char *n) {
  return sp_streq(n, "<<") || sp_streq(n, "concat");
}

int is_each_or_pair(const char *n) {
  return sp_streq(n, "each") || sp_streq(n, "each_pair");
}

int is_slice_alias(const char *n) {
  return sp_streq(n, "[]") || sp_streq(n, "slice");
}
int is_seq_index_call(const char *n) {
  return is_slice_alias(n) || sp_streq(n, "[]=") || sp_streq(n, "slice!") || sp_streq(n, "byteslice");
}

int is_element_pick(const char *n) {
  return sp_streq(n, "first") || sp_streq(n, "last") || sp_streq(n, "sample");
}

int is_equal_name(const char *n) {
  return sp_streq(n, "equal?");
}
int is_eqeq_name(const char *n) { return n && sp_streq(n, "=="); }
int is_eql_or_equal(const char *n) {
  return sp_streq(n, "equal?") || sp_streq(n, "eql?");
}

int is_with_index_alias(const char *n) {
  return sp_streq(n, "with_index") || sp_streq(n, "each_with_index");
}

int is_text_print(const char *n) {
  return sp_streq(n, "puts") || sp_streq(n, "print");
}

/* the output calls a singleton-class body runs where they stand */
int is_stmt_output_name(const char *n) {
  return n && (sp_streq(n, "puts") || sp_streq(n, "print") || sp_streq(n, "p"));
}

/* the Kernel calls that act (output, an exception, exit, the random
   state, input, a process) and so run where they stand in a class body,
   as CRuby runs it top to bottom: a conversion function (`Integer("zz")`)
   or a format raises there, and rand moves the generator */
int is_class_body_acting_name(const char *n) {
  return bn_has(n, BN_CLASS_BODY_ACTING_NAME);
}

int is_printf_name(const char *n) {
  return sp_streq(n, "printf");
}

int is_match_operator(const char *n) {
  return sp_streq(n, "=~") || sp_streq(n, "!~");
}

/* A method name written as an identifier: a letter or `_` (or a non-ASCII byte) then letters, digits and `_`,
   with a `?` or `!` last: no setter (`x=`), no operator, no `[]`. */
int is_identifier_method_name(const char *n) {
  if (!n || !(isalpha((unsigned char)n[0]) || n[0] == '_' || (unsigned char)n[0] >= 0x80)) return 0;
  size_t ln = strlen(n);
  for (size_t i = 1; i < ln; i++) {
    unsigned char ch = (unsigned char)n[i];
    if (!(isalnum(ch) || ch == '_' || ch >= 0x80 || (i == ln - 1 && (ch == '?' || ch == '!')))) return 0;
  }
  return 1;
}

/* The operators taking one operand: the comparisons, equalities, matches,
   arithmetic and bitwise ones. Their count is one whatever the receiver,
   and no block moves it: a splat into one (`a.==(*rest)`, an operator arm
   of `public_send(*args, &block)`) that passed the Array itself as the
   operand answered false for == and raised TypeError for +. */
int is_binary_operator(const char *n) {
  return bn_has(n, BN_BINARY_OPERATOR);
}

/* See builtin_names.h. */
int object_method_reads_block(const char *n) {
  return n && (is_tap_alias(n) || is_instance_eval_family(n) || is_define_singleton_method_name(n) || is_send_family(n) ||
               is_enumerator_maker(n));
}

/* See builtin_names.h. */
int object_self_call_unanswered(const char *n) {
  return n && (is_extend_name(n) || is_define_singleton_method_name(n) || is_method_object_maker(n) || is_match_operator(n));
}

/* See builtin_names.h. */
ObjectSuperArm object_super_arm(const char *n) {
  if (!n) return OSA_NONE;
  if (is_to_s_name(n) || is_inspect_name(n)) return OSA_TEXT;
  if (is_respond_to_name(n)) return OSA_RESPOND_TO;
  if (is_freeze_name(n)) return OSA_FREEZE;
  if (is_instance_of_query(n)) return OSA_INSTANCE_OF;
  if (is_kind_query(n)) return OSA_IS_A;
  if (is_eqeq_name(n) || is_equal_name(n)) return OSA_SAME;
  if (is_eql_or_equal(n)) return OSA_KERNEL_SAME;
  if (sp_streq(n, "!")) return OSA_FALSE;
  if (sp_streq(n, "nil?")) return OSA_KERNEL_FALSE;
  if (sp_streq(n, "frozen?")) return OSA_FROZEN;
  if (is_itself_name(n)) return OSA_SELF;
  return OSA_NONE;
}

/* See builtin_names.h. */
ClassSuperArm class_super_arm(const char *n) {
  static const struct { const char *name; ClassSuperArm arm; } tbl[] = {
    { "subclasses", CSA_SUBCLASSES }, { "superclass", CSA_SUPERCLASS },
    { "ancestors", CSA_ANCESTORS }, { "include?", CSA_INCLUDE_P },
    { "instance_variable_get", CSA_IVAR_GET },
    { "instance_variable_set", CSA_IVAR_SET },
    { "instance_variable_defined?", CSA_IVAR_DEFINED_P },
  };
  if (!n) return CSA_NONE;
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
    if (sp_streq(n, tbl[i].name)) return tbl[i].arm;
  return CSA_NONE;
}
int is_backtick_name(const char *n) { return n && sp_streq(n, "`"); }
int is_with_name(const char *n) { return n && sp_streq(n, "with"); }

/* Object's methods that hand their receiver on to code over its members or
   bind it into a wrapper: to_enum / enum_for walk each, instance_eval /
   instance_exec run a block with it as self, method / public_method bind a
   Method to it. */
int is_object_receiver_handoff(const char *n) {
  return bn_has(n, BN_OBJECT_RECEIVER_HANDOFF);
}

int is_eq_or_ne(const char *n) {
  return sp_streq(n, "==") || sp_streq(n, "!=");
}

int is_string_index(const char *n) {
  return sp_streq(n, "index") || sp_streq(n, "rindex");
}

int is_current_method(const char *n) {
  return sp_streq(n, "__method__") || sp_streq(n, "__callee__");
}

int is_freeze_family(const char *n) {
  return sp_streq(n, "freeze") || sp_streq(n, "frozen?");
}

int is_attr_writer_family(const char *n) {
  return sp_streq(n, "attr_writer") || sp_streq(n, "attr_accessor");
}

int is_mixin_call(const char *n) {
  return sp_streq(n, "include") || sp_streq(n, "extend") || sp_streq(n, "prepend");
}

int is_class_plain_query(const char *n) {
  return bn_has(n, BN_CLASS_PLAIN_QUERY);
}

int is_class_compare(const char *n) {
  return bn_has(n, BN_CLASS_COMPARE);
}

int is_eq_or_eqq_name(const char *n) {
  return is_class_compare(n) || sp_streq(n, "===");
}

int is_print_display_name(const char *n) {
  return bn_has(n, BN_PRINT_DISPLAY_NAME);
}

int is_socket_class_name(const char *n) {
  return bn_has(n, BN_SOCKET_CLASS_NAME);
}

int is_time_ctor_name(const char *n) {
  return bn_has(n, BN_TIME_CTOR_NAME);
}

int is_exc_receiver_kw_class(const char *n) {
  return bn_has(n, BN_EXC_RECEIVER_KW_CLASS);
}

int is_send_or_method(const char *n) {
  return is_send_family(n) || sp_streq(n, "method");
}

int is_class_self_answer(const char *n) {
  return bn_has(n, BN_CLASS_SELF_ANSWER);
}

int is_self_rebinding_call(const char *n) {
  return is_eval_exec_family(n) || sp_streq(n, "define_singleton_method");
}
/* ...and every call whose block runs with another self than the code
   around it: those, define_method's (an instance), a class builder's (the
   new class) */
int is_block_self_call(const char *recv, const char *n) {
  return n && (is_self_rebinding_call(n) || is_define_method_name(n) || is_class_builder(recv, n));
}

int is_ancestry_list_name(const char *n) {
  return n && (sp_streq(n, "ancestors") || sp_streq(n, "included_modules"));
}

int is_class_relatives_query(const char *n) {
  return bn_has(n, BN_CLASS_RELATIVES_QUERY);
}

int is_class_query(const char *n) {
  return sp_streq(n, "class");
}

int is_nil_query(const char *n) {
  return sp_streq(n, "nil?");
}

int is_method_owner_query(const char *n) {
  return sp_streq(n, "owner");
}

int is_instance_method_name(const char *n) { return n && (sp_streq(n, "instance_method") || sp_streq(n, "public_instance_method")); }
/* alias_method remove_method instance_method public_instance_method: a call whose arguments name methods
   that can run, or stop running, off the class whose body they are written in */
int is_method_relocating_call(const char *n) { return is_alias_method_name(n) || is_remove_method_name(n) || is_instance_method_name(n); }
/* public_instance_method, public_method: the lookups that take public methods only */
const char PUBLIC_METHOD_NAME[] = "public_method";
int is_public_method_lookup(const char *n) { return n && (sp_streq(n, "public_instance_method") || sp_streq(n, PUBLIC_METHOD_NAME)); }
/* method, public_method: a Method of the receiver's own method by name */
const char METHOD_NAME[] = "method";
int is_bound_method_maker(const char *n) { return n && (sp_streq(n, METHOD_NAME) || sp_streq(n, PUBLIC_METHOD_NAME)); }
/* super_method: the Method of the same method one step up its owner's chain */
int is_super_method_name(const char *n) { return n && sp_streq(n, "super_method"); }
/* unbind: the UnboundMethod of a Method */
int is_unbind_name(const char *n) { return n && sp_streq(n, "unbind"); }
int is_method_object_maker(const char *n) {
  return bn_has(n, BN_METHOD_OBJECT_MAKER);
}

int is_constant_or_object_reflection(const char *n) {
  return bn_has(n, BN_CONSTANT_OR_OBJECT_REFLECTION);
}

int is_const_reaching_name(const char *n) {
  return n && (is_constant_or_object_reflection(n) || is_constants_list_name(n) || is_const_table_def_name(n) || is_remove_const_name(n));
}

int is_const_set_name(const char *n) {
  return sp_streq(n, "const_set");
}

int is_const_defined_name(const char *n) {
  return n && sp_streq(n, "const_defined?");
}

int is_const_query_name(const char *n) {
  return sp_streq(n, "const_get") || is_const_defined_name(n) || sp_streq(n, "const_source_location");
}

int is_constants_list_name(const char *n) {
  return sp_streq(n, "constants");
}

int is_autoload_query_name(const char *n) {
  return sp_streq(n, "autoload?");
}

/* the hook a constant's definition calls on its namespace */
int is_const_added_name(const char *n) {
  return sp_streq(n, "const_added");
}

/* the methods a definition runs when the program defines them: inherited
   (class), included, extended, prepended, method_added, method_removed,
   method_undefined and their singleton kin, const_added */
int is_definition_hook_name(const char *n) {
  return is_module_hook_name(n) || is_basic_object_hook_name(n);
}

/* deconstruct deconstruct_keys: what a case/in pattern calls on the value it
   matches, with no call of the program's */
int is_pattern_protocol_name(const char *n) {
  return sp_streq(n, "deconstruct") || sp_streq(n, "deconstruct_keys");
}

/* ...the ones Class and Module define: their methods stand before Object's,
   so a top-level def of the name is no hook */
int is_module_hook_name(const char *n) {
  return bn_has(n, BN_MODULE_HOOK_NAME);
}

/* ...and the ones BasicObject defines (the singleton forms): its methods
   stand after Object's, so a top-level def of the name is one */
int is_basic_object_hook_name(const char *n) {
  return sp_streq(n, "singleton_method_added") || sp_streq(n, "singleton_method_removed") ||
         sp_streq(n, "singleton_method_undefined");
}

/* The hooks definition form `form` (given its arguments) fires, on the
   class that receives it (sg: as its singleton's), into out[0..1]: a
   mixin's on the module (included and append_features, extended and
   extend_object, prepended and prepend_features); a form that adds a
   method or changes one's visibility, method_added (singleton_method_added
   for a singleton's; module_function both); remove_method method_removed,
   undef_method method_undefined. Answers how many. */
int definition_form_hooks(const char *form, int sg, const char **out) {
  static const struct { const char *form, *inst, *sing, *second; } tbl[] = {
    { "include",                 "included",               NULL,                         "append_features" },
    { "extend",                  "extended",               NULL,                         "extend_object" },
    { "prepend",                 "prepended",              NULL,                         "prepend_features" },
    { "remove_method",           "method_removed",         "singleton_method_removed",   NULL },
    { "undef_method",            "method_undefined",       "singleton_method_undefined", NULL },
    { "module_function",         "singleton_method_added", NULL,                         "method_added" },
    { "define_singleton_method", "singleton_method_added", NULL,                         NULL },
  };
  if (!form) return 0;
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++) {
    if (sp_streq(form, tbl[i].form)) {
      out[0] = sg && tbl[i].sing ? tbl[i].sing : tbl[i].inst;
      if (tbl[i].second) { out[1] = tbl[i].second; return 2; }
      return 1;
    }
  }
  if (is_method_naming_call(form) || visibility_of_name(form)) {
    out[0] = sg ? "singleton_method_added" : "method_added";
    return 1;
  }
  return 0;
}

const char METHOD_MISSING_NAME[] = "method_missing";
int is_method_missing_method(const char *n) { return n && sp_streq(n, METHOD_MISSING_NAME); }
const char RESPOND_TO_MISSING_NAME[] = "respond_to_missing?";
int is_respond_to_missing_method(const char *n) { return n && sp_streq(n, RESPOND_TO_MISSING_NAME); }
int is_method_missing_name(const char *n) {
  return n && (sp_streq(n, METHOD_MISSING_NAME) || sp_streq(n, RESPOND_TO_MISSING_NAME));
}

int is_const_missing_name(const char *n) {
  return sp_streq(n, "const_missing");
}

/* the tables a const_get or const_defined? with a computed name becomes */
int is_const_table_def_name(const char *n) {
  return n && (sp_streq(n, "__const_get__") || sp_streq(n, "__const_defined__"));
}

/* Kernel#dup and #clone, which copy any object with its ivars */
int is_object_copy(const char *n) {
  return sp_streq(n, "dup") || sp_streq(n, "clone");
}

/* The reflective ivar write */
int is_ivar_set_name(const char *n) {
  return sp_streq(n, "instance_variable_set");
}

/* Object#inspect, the text p prints */
int is_inspect_name(const char *n) {
  return n && sp_streq(n, "inspect");
}

/* `Marshal.dump`, by its receiver's constant name and the method */
int is_marshal_dump(const char *recv, const char *meth) {
  return recv && meth && sp_streq(meth, "dump") && sp_streq(recv, "Marshal");
}

/* A Marshal load hook: `marshal_load`, or the class method `_load` (cmethod) */
int is_marshal_load_hook(const char *n, int cmethod) {
  return cmethod ? sp_streq(n, "_load") : sp_streq(n, "marshal_load");
}
/* `Marshal.load`, which builds the objects it reads without their initialize */
int is_marshal_load(const char *recv, const char *meth) {
  return recv && meth && sp_streq(meth, "load") && sp_streq(recv, "Marshal");
}

/* A core call that makes objects of whatever classes its data names (or
   finds any object): Marshal.load and restore, YAML's and Psych's load
   family, JSON.load, JSON.parse given options (create_additions),
   ObjectSpace._id2ref; argc its argument count */
int is_object_loader(const char *recv, const char *meth, int argc) {
  if (!recv || !meth || !bn_has(recv, BN_OBJECT_LOADER_RECV)) return 0;
  switch (recv[0]) {
    case 'M': return sp_streq(meth, "load") || sp_streq(meth, "restore");
    case 'Y': case 'P': return bn_has(meth, BN_YAML_LOADER_METH);
    case 'O': return sp_streq(meth, "_id2ref");
    case 'J': return bn_has(meth, BN_JSON_LOADER_METH) ||
                     (argc > 1 && (sp_streq(meth, "parse") || sp_streq(meth, "parse!")));
    default: return 0;
  }
}

/* UnboundMethod#bind and bind_call */
int is_method_bind_name(const char *n) {
  return is_bind_name(n) || is_bind_call(n);
}
int is_source_location_name(const char *n) {
  return n && sp_streq(n, "source_location");
}

/* Timeout.timeout(sec, klass): raises klass.new when the time runs out */
int is_timeout_call(const char *recv, const char *meth) {
  return recv && meth && sp_streq(recv, "Timeout") && sp_streq(meth, "timeout");
}

/* exception: Exception's class-level constructor (raise calls it) */
int is_exception_ctor_name(const char *n) {
  return n && sp_streq(n, "exception");
}

/* to_enum and enum_for: an Enumerator that calls the method they name */
int is_enumerator_maker(const char *n) {
  return n && (sp_streq(n, "to_enum") || sp_streq(n, "enum_for"));
}

/* Class#allocate, an object without its initialize run */
int is_allocate_name(const char *n) {
  return sp_streq(n, "allocate");
}

/* The reflective ivar removal */
int is_ivar_remove_name(const char *n) {
  return sp_streq(n, "remove_instance_variable");
}

int is_ivar_list_name(const char *n) {
  return sp_streq(n, "instance_variables");
}
int is_format_call_name(const char *n) {
  return is_format_alias(n) || is_printf_name(n);
}

/* A call that tells an ivar assigned from one never assigned: the
   reflective readers and removal, and the default inspect (inspect, and p
   and pp, which print it) */
int is_ivar_presence_read(const char *n) {
  return is_ivar_list_name(n) || sp_streq(n, "instance_variable_defined?") ||
         is_ivar_remove_name(n) || is_inspect_name(n) || is_inspect_print(n);
}

/* A builtin class whose values keep their ivars in the runtime's map
   (desugar_builtin_ivars), and one whose values are all frozen: an ivar
   of theirs reads nil and a write raises FrozenError */
int is_bivar_keyed_class(const char *n) {
  /* (a String's table is keyed by its shared handle: the share walk gives
     a String an instance variable is kept on that identity) */
  return bn_has(n, BN_BIVAR_KEYED_CLASS);
}
/* A runtime handle with no ivar slots whose attributes live in a store of
   its own (the walk's attr form, desugar_handle_ivars): the store's reader
   (write 0) or writer, a Thread's thread-local table or a Fiber's storage;
   NULL for any other class */
const char *handle_attr_store(const char *n, int write) {
  if (sp_streq(n, "Thread")) return write ? "thread_variable_set" : "thread_variable_get";
  if (sp_streq(n, "Fiber")) return write ? "__storage_set" : "__storage_get";
  return NULL;
}
int is_string_class_name(const char *n) {
  return sp_streq(n, "String");
}
int is_frozen_value_class(const char *n) {
  return bn_has(n, BN_FROZEN_VALUE_CLASS);
}

/* desugar_builtin_ivars' access to an ivar of a builtin class's self */
int is_bivar_access(const char *n) {
  return sp_streq(n, "__bivar_get") || sp_streq(n, "__bivar_set") || sp_streq(n, "__bivar_defined");
}
/* the reflection that reads or writes an object's instance variables by name */
int is_ivar_reflection_name(const char *n) {
  return bn_has(n, BN_IVAR_REFLECTION_NAME);
}

int is_attr_reader_family(const char *n) {
  return sp_streq(n, "attr_accessor") || sp_streq(n, "attr_reader");
}

int is_then_alias(const char *n) {
  return sp_streq(n, "then") || sp_streq(n, "yield_self");
}

int is_select_alias(const char *n) {
  return sp_streq(n, "select") || sp_streq(n, "filter");
}

int is_hash_key_value_each(const char *n) {
  return sp_streq(n, "each_value") || sp_streq(n, "each_key");
}

int is_bounded_int_step(const char *n) {
  return sp_streq(n, "upto") || sp_streq(n, "downto");
}

int is_upto_name(const char *n) {
  return sp_streq(n, "upto");
}

int is_add_sub(const char *n) {
  return sp_streq(n, "+") || sp_streq(n, "-");
}

int is_array_push_family(const char *n) {
  return bn_has(n, BN_ARRAY_PUSH_FAMILY);
}

int is_array_row_read(const char *n) {
  return bn_has(n, BN_ARRAY_ROW_READ);
}

int array_answers_receiver_name(const char *n) {
  return bn_has(n, BN_ARRAY_ANSWERS_RECEIVER_NAME);
}

int is_take_drop(const char *n) {
  return sp_streq(n, "take") || sp_streq(n, "drop");
}

int is_extrema_family(const char *n) {
  return sp_streq(n, "min") || sp_streq(n, "max") || sp_streq(n, "minmax");
}

int is_unary_sign(const char *n) {
  return sp_streq(n, "-@") || sp_streq(n, "+@");
}

int is_unary_minus(const char *n) {
  return sp_streq(n, "-@");
}

int is_text_conversion(const char *n) {
  return sp_streq(n, "to_s") || sp_streq(n, "inspect");
}

int is_substitution(const char *n) {
  return sp_streq(n, "gsub") || sp_streq(n, "sub");
}

int is_substitution_bang(const char *n) {
  return sp_streq(n, "gsub!") || sp_streq(n, "sub!");
}

/* The String mutators the reassignment arms raise FrozenError for on a
   String literal receiver, once their arguments ran (str_mutate_reassign_arms) */
int is_str_reassign_mutator(const char *n) {
  return bn_has(n, BN_STR_REASSIGN_MUTATOR);
}

int is_encoding_mutator(const char *n) {
  return sp_streq(n, "force_encoding") || sp_streq(n, "encode!");
}

int encoding_mutator_max_argc(const char *n) {
  return sp_streq(n, "encode!") ? 3 : 2;
}

int is_socket_address(const char *n) {
  return sp_streq(n, "addr") || sp_streq(n, "peeraddr");
}

/* BasicSocket#send's arities: to the connected peer (mesg, flags), to a
   packed sockaddr (mesg, flags, dest_sockaddr), and UDPSocket's to a host
   and port (mesg, flags, host, port) */
int is_socket_send_argc(int argc) {
  return argc >= 2 && argc <= 4;
}

int is_nonblock_io(const char *n) {
  return sp_streq(n, "read_nonblock") || sp_streq(n, "write_nonblock");
}

int is_io_wait(const char *n) {
  return sp_streq(n, "wait_readable") || sp_streq(n, "wait_writable") || sp_streq(n, "wait_priority");
}

int is_io_syswrite(const char *n) {
  return sp_streq(n, "syswrite");
}

int is_io_write(const char *n) {
  return sp_streq(n, "write") || is_io_syswrite(n);
}

int is_path_reader(const char *n) {
  return sp_streq(n, "path") || sp_streq(n, "to_path");
}

int is_hash_constructor(const char *n) {
  return sp_streq(n, "new") || sp_streq(n, "__hash_new_default");
}

/* A Struct or Data class's constructor calls: `S.new(...)` and `S[...]`. */
int is_struct_constructor(const char *n) {
  return sp_streq(n, "new") || sp_streq(n, "[]");
}

int is_exist_alias(const char *n) {
  return sp_streq(n, "exist?") || sp_streq(n, "exists?");
}

int is_open_constructor(const char *n) {
  return sp_streq(n, "open") || sp_streq(n, "new");
}

int cmethod_block_closes_handle(const char *cls, const char *n) {
  return cls && n && sp_streq(n, "open") && (sp_streq(cls, "File") || sp_streq(cls, "Dir"));
}

int is_socket_pair_alias(const char *n) {
  return sp_streq(n, "pair") || sp_streq(n, "socketpair");
}

int is_directory_entries(const char *n) {
  return sp_streq(n, "children") || sp_streq(n, "entries");
}

int is_io_position(const char *n) {
  return sp_streq(n, "tell") || sp_streq(n, "pos");
}

int is_rewind_name(const char *n) {
  return sp_streq(n, "rewind");
}

int is_io_offset_move(const char *n) {
  return sp_streq(n, "pos=") || sp_streq(n, "sysseek");
}

int is_byte_codepoint_each(const char *n) {
  return sp_streq(n, "each_byte") || sp_streq(n, "each_codepoint");
}

int is_to_array_alias(const char *n) {
  return sp_streq(n, "to_a") || sp_streq(n, "entries");
}

int is_select_reject(const char *n) {
  return sp_streq(n, "select") || sp_streq(n, "reject") || sp_streq(n, "filter");
}

int is_casecmp_predicate(const char *n) {
  return sp_streq(n, "casecmp?");
}

int is_casecmp_family(const char *n) {
  return sp_streq(n, "casecmp") || is_casecmp_predicate(n);
}

int str_int_promotes(const char *n, int argc) {
  if (sp_streq(n, "to_i")) return argc <= 1;
  return argc == 0 && (sp_streq(n, "hex") || sp_streq(n, "oct"));
}

int is_to_integer(const char *n) {
  return sp_streq(n, "to_i") || sp_streq(n, "to_int");
}

int is_add_or_mul(const char *n) {
  return sp_streq(n, "+") || sp_streq(n, "*");
}

int is_remainder_family(const char *n) {
  return sp_streq(n, "modulo") || sp_streq(n, "%") || sp_streq(n, "remainder");
}

int is_to_rational(const char *n) {
  return sp_streq(n, "to_r") || sp_streq(n, "rationalize");
}

int is_format_alias(const char *n) {
  return sp_streq(n, "format") || sp_streq(n, "sprintf");
}

int is_shift_op(const char *n) {
  return sp_streq(n, "<<") || sp_streq(n, ">>");
}

int is_named_set_operator(const char *n) {
  return sp_streq(n, "intersection") || sp_streq(n, "union") || sp_streq(n, "difference");
}

int is_exception_message(const char *n) {
  return sp_streq(n, "message") || sp_streq(n, "to_s");
}

int is_eq_or_eql(const char *n) {
  return sp_streq(n, "==") || sp_streq(n, "eql?");
}

int is_pop_shift(const char *n) {
  return sp_streq(n, "pop") || sp_streq(n, "shift");
}

int is_element_access(const char *n) {
  return sp_streq(n, "[]") || sp_streq(n, "[]=");
}

int is_index_assign(const char *n) {
  return sp_streq(n, "[]=");
}

/* A writer's name (`name=`, `[]=`), whose call in assignment form answers
   the value assigned: one ending in `=` that is no comparison operator */
int is_writer_name(const char *n) {
  size_t l = n ? strlen(n) : 0;
  return l > 0 && n[l - 1] == '=' && !sp_streq(n, "==") && !sp_streq(n, "!=") && !sp_streq(n, "<=") &&
         !sp_streq(n, ">=") && !sp_streq(n, "===");
}

/* The typed-array adapter a Method of an Integer or a String array's n
   binds (`@ram.method(:[]=)`, emit_method_obj_target): "get" for [],
   "set" for []=, "push"; NULL for any other name */
const char *typed_array_adapter_op(const char *n) {
  return !n ? NULL : sp_streq(n, "[]") ? "get" : is_index_assign(n) ? "set" : sp_streq(n, "push") ? "push" : NULL;
}

int is_fill_name(const char *n) { return sp_streq(n, "fill"); }

int is_first_or_take(const char *n) {
  return sp_streq(n, "first") || sp_streq(n, "take");
}

int is_uniq_family(const char *n) {
  return sp_streq(n, "uniq") || sp_streq(n, "uniq!");
}

int is_map_bang_alias(const char *n) {
  return sp_streq(n, "map!") || sp_streq(n, "collect!");
}

int is_exception_full_message(const char *n) {
  return sp_streq(n, "full_message") || sp_streq(n, "detailed_message");
}

int is_inspect_print(const char *n) {
  return sp_streq(n, "p") || sp_streq(n, "pp");
}

int is_select_reject_bang(const char *n) {
  return sp_streq(n, "reject!") || sp_streq(n, "select!") || sp_streq(n, "filter!");
}

int is_raise_alias(const char *n) {
  return sp_streq(n, "raise") || sp_streq(n, "fail");
}
/* +s alone: a route that answers its String operand unless frozen */
int is_unary_plus(const char *n) {
  return sp_streq(n, "+@");
}
/* Kernel#loop, whose value is what a break gives it */
int is_loop_name(const char *n) {
  return sp_streq(n, "loop");
}
/* Kernel#open, File.open's spelling without a receiver */
int is_kernel_open_name(const char *n) {
  return sp_streq(n, "open");
}
/* Kernel#eval, which runs a String as code */
int is_kernel_eval_name(const char *n) {
  return sp_streq(n, "eval");
}

int is_size_or_count(const char *n) {
  return sp_streq(n, "size") || sp_streq(n, "count");
}

int is_modulo_alias(const char *n) {
  return sp_streq(n, "%") || sp_streq(n, "modulo");
}

int is_bit_set_operator(const char *n) {
  return sp_streq(n, "&") || sp_streq(n, "|") || sp_streq(n, "-");
}

int is_rectangular_alias(const char *n) {
  return sp_streq(n, "rect") || sp_streq(n, "rectangular");
}

int is_partition_family(const char *n) {
  return sp_streq(n, "partition") || sp_streq(n, "rpartition");
}

int is_local_time(const char *n) {
  return sp_streq(n, "localtime") || sp_streq(n, "getlocal");
}

/* The Socket constants sp_sock_const (lib/sp_io.c) answers on every
   platform -- the entries of its table outside any #ifdef. The others are
   the system's to define, so only the run time knows them. */
int sock_const_always(const char *n) {
  return bn_has(n, BN_SOCK_CONST_ALWAYS);
}
int is_iso8601_alias(const char *n) {
  return sp_streq(n, "iso8601") || sp_streq(n, "xmlschema");
}

int is_rfc2822_alias(const char *n) {
  return sp_streq(n, "rfc2822") || sp_streq(n, "rfc822");
}

/* The formats Spinel's runtime writes and reads itself once "time" is
   required, which CRuby's time.rb (packages/time) defines in Ruby: Time#x
   and Time.x for each. time.rb's own definitions of them are not what a
   program reaches here; its parse and strptime are (#9946). */
int is_time_native_format(const char *n) {
  return is_iso8601_alias(n) || sp_streq(n, "httpdate") || is_rfc2822_alias(n);
}

/* Time's class-method parsers: parse, strptime and the native formats */
int is_time_parser_name(const char *n) {
  return sp_streq(n, "parse") || sp_streq(n, "strptime") || is_time_native_format(n);
}

int is_prepend_alias(const char *n) {
  return sp_streq(n, "unshift") || sp_streq(n, "prepend");
}

int is_push_operator(const char *n) {
  return sp_streq(n, "<<") || sp_streq(n, "push");
}

int is_integer_iteration(const char *n) {
  return bn_has(n, BN_INTEGER_ITERATION);
}

int is_numeric_conversion(const char *n) {
  return sp_streq(n, "to_i") || sp_streq(n, "to_f");
}

int is_succ_alias(const char *n) {
  return sp_streq(n, "succ") || sp_streq(n, "next");
}

int is_div_or_mod(const char *n) {
  return sp_streq(n, "/") || sp_streq(n, "%");
}

int is_div_name(const char *n) {
  return sp_streq(n, "div");
}

int is_divmod_name(const char *n) {
  return sp_streq(n, "divmod");
}

int is_modulo_name(const char *n) {
  return sp_streq(n, "modulo");
}

int is_mod_operator(const char *n) {
  return sp_streq(n, "%");
}

int is_initialize_name(const char *n) {
  return sp_streq(n, "initialize");
}

/* The names CRuby's core asks a receiver through rb_check_funcall, which
   calls method_missing when respond_to_missing? answers true */
int is_check_funcall_name(const char *n) {
  return n && (sp_streq(n, "respond_to?") || sp_streq(n, "respond_to_missing?") || sp_streq(n, "method_missing"));
}

/* The methods CRuby makes private wherever they are defined:
   initialize, its copy forms, and respond_to_missing? */
int is_implicitly_private_name(const char *n) {
  return n && (is_initialize_hook_name(n) || sp_streq(n, "respond_to_missing?"));
}

int is_initialize_copy_name(const char *n) { return sp_streq(n, "initialize_copy"); }
/* the methods Ruby makes private wherever they are defined, which every
   object has: public_method finds them and refuses them */
int builtin_private_object_method(const char *n) {
  static const char *const names[] = { "initialize", "initialize_copy", "initialize_dup", "initialize_clone",
                                       "respond_to_missing?", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(n, names[i])) return 1;
  return 0;
}
int is_initialize_family(const char *n) {
  return is_initialize_copy_name(n) || is_initialize_name(n);
}
int is_initialize_hook_name(const char *n) {
  return is_initialize_family(n) || sp_streq(n, "initialize_clone") || sp_streq(n, "initialize_dup");
}

int is_intersection_alias(const char *n) {
  return sp_streq(n, "&") || sp_streq(n, "intersection");
}

int is_union_alias(const char *n) {
  return sp_streq(n, "|") || sp_streq(n, "union");
}

int is_line_read(const char *n) {
  return sp_streq(n, "gets") || sp_streq(n, "readline");
}

/* Does the builtin of this name take keywords in CRuby? The rows say so for
   the names that have one (BOPF_KEYWORDS); readlines, readline and the
   Kernel conversion functions have none. */
int builtin_name_takes_keywords(const char *n) {
  return n && (bop_name_keywords(n) || bn_has(n, BN_NAME_TAKES_KEYWORDS));
}

int is_string_position_mutator(const char *n) {
  return bn_has(n, BN_STRING_POSITION_MUTATOR);
}

int is_range_end_reader(const char *n) {
  return sp_streq(n, "end") || sp_streq(n, "last");
}

int is_range_end_value(const char *n) {
  return is_range_end_reader(n) || sp_streq(n, "max");
}

int is_match_family(const char *n) {
  return bn_has(n, BN_MATCH_FAMILY);
}

int is_rational_class_name(const char *n) { return n && sp_streq(n, "Rational"); }
int is_integer_class_name(const char *n) {
  return sp_streq(n, "Integer") || sp_streq(n, "Fixnum");
}

int is_numeric_class_name(const char *n) {
  return sp_streq(n, "Integer") || sp_streq(n, "Float");
}

int is_range_or_time_class(const char *n) {
  return sp_streq(n, "Time") || sp_streq(n, "Range");
}

int is_range_class_name(const char *n) {
  return sp_streq(n, "Range");
}

int is_object_base_name(const char *n) {
  return sp_streq(n, "Object") || sp_streq(n, "BasicObject");
}

int is_basic_object_name(const char *n) {
  return sp_streq(n, "BasicObject");
}

/* The first row of each name, through a table hashed on the first ask: the
   lookup compared the name with every row, and is asked of class names per
   call (is_builtin_reopen, of each class a poly block dispatch weighs). */
#define BUILTIN_ROW_CAP 512   /* a power of two above 4 * the rows */
static struct { const char *name; short slot; } builtin_row_ht[BUILTIN_ROW_CAP];
static int builtin_row_built;
static void builtin_row_put(const char *name, short slot) {
  unsigned h = sp_strhash(name) & (BUILTIN_ROW_CAP - 1);
  while (builtin_row_ht[h].name && !sp_streq(builtin_row_ht[h].name, name))
    h = (h + 1) & (BUILTIN_ROW_CAP - 1);
  if (!builtin_row_ht[h].name) { builtin_row_ht[h].name = name; builtin_row_ht[h].slot = slot; }
}
int builtin_core_class_slot(const char *n) {
  if (!n) return -1;
  unsigned char c0 = (unsigned char)n[0];
  if ((c0 < 'A' || c0 > 'Z') && c0 != '_') return -1;
  const BuiltinClass *r;
  if (!builtin_row_built) {
    for (int i = 0; (r = builtin_class_at(i)) != NULL; i++)
      builtin_row_put(r->name, (short)i);   /* a later row of the name: the first answers */
    builtin_row_put("StringIO", CORE_STRINGIO);
    builtin_row_put("Set", CORE_SET);
    builtin_row_put(CLASS_REOPEN_NAME, CORE_CLASS_REOPEN);
    builtin_row_built = 1;
  }
  unsigned h = sp_strhash(n) & (BUILTIN_ROW_CAP - 1);
  while (builtin_row_ht[h].name) {
    if (sp_streq(builtin_row_ht[h].name, n)) return builtin_row_ht[h].slot;
    h = (h + 1) & (BUILTIN_ROW_CAP - 1);
  }
  return -1;
}

/* A class or module besides the builtin classes (is_builtin_reopen) whose
   methods every builtin value may run: Object, BasicObject, Kernel,
   Comparable, Enumerable, Module. */
int is_builtin_method_host_name(const char *n) {
  return is_object_root(n) || sp_streq(n, "Comparable") || sp_streq(n, "Enumerable") || sp_streq(n, "Module");
}

int is_queue_class_name(const char *n) {
  return sp_streq(n, "Queue") || sp_streq(n, "SizedQueue");
}

/* The four builtin classes that also live under Thread (`Thread::Mutex`). */
int is_thread_class_name(const char *n) {
  return is_queue_class_name(n) || sp_streq(n, "Mutex") || sp_streq(n, "ConditionVariable");
}

int is_thread_const_name(const char *n) { return n && sp_streq(n, "Thread"); }

/* A constant whose use makes the program threaded: Thread, Monitor and the
   classes under Thread. */
int is_threading_name(const char *n) {
  return is_thread_const_name(n) || sp_streq(n, "Monitor") || is_thread_class_name(n);
}

int is_standard_output_global(const char *n) {
  return sp_streq(n, "$stdout") || sp_streq(n, "$stderr");
}



int is_io_class_name(const char *n) {
  return sp_streq(n, "IO") || sp_streq(n, "File");
}

int is_program_name_global(const char *n) {
  return sp_streq(n, "$PROGRAM_NAME") || sp_streq(n, "$0");
}
int is_loaded_features_global(const char *n) {
  return n && (sp_streq(n, "$\"") || sp_streq(n, "$LOADED_FEATURES"));
}
int is_load_path_global(const char *n) {
  return n && (sp_streq(n, "$:") || sp_streq(n, "$LOAD_PATH") || sp_streq(n, "$-I"));
}
int gvar_name_runtime_owned(const char *n) {
  if (!n) return 0;
  /* (the run time's globals are defined from the start: $_, $~, $0, $-w,
     $stdout, $LOAD_PATH, $VERBOSE, $FILENAME and their kin) */
  return !n[0] || (!n[1] && !isalpha((unsigned char)n[0])) || n[0] == '-' ||
         is_runtime_gvar_name(n);
}
int gvar_runtime_owned(const char *gn) {
  return gn && gn[0] == '$' && gvar_name_runtime_owned(gn + 1);
}

int is_immediate_class_name(const char *n) {
  return sp_streq(n, "TrueClass") || sp_streq(n, "FalseClass") || sp_streq(n, "NilClass");
}

int is_numeric_literal_tag(const char *n) {
  return sp_streq(n, "Int") || sp_streq(n, "Float");
}

int is_boolean_class_name(const char *n) {
  return sp_streq(n, "TrueClass") || sp_streq(n, "FalseClass");
}

int is_array_hash_or_object_class(const char *n) {
  return sp_streq(n, "Array") || sp_streq(n, "Hash") || sp_streq(n, "Object");
}

int is_ivar_access(const char *n) {
  return sp_streq(n, "instance_variable_get") || is_ivar_set_name(n);
}

int is_plus_op(const char *n) {
  return sp_streq(n, "+");
}

int is_string_append_or_prepend(const char *n) {
  return is_append_concat(n) || sp_streq(n, "prepend");
}

int is_string_byte_mutator(const char *n) {
  return sp_streq(n, "bytesplice") || sp_streq(n, "append_as_bytes");
}

int is_replace_name(const char *n) {
  return sp_streq(n, "replace");
}

/* The arguments String mutator `n`, called with `argc` of them, takes as
   Strings: the first one's position (argc when none), the rest following
   it, and in *int_ok whether an Integer is taken there too. `<<`, concat
   and append_as_bytes take each one (an Integer as a codepoint), prepend
   each one, replace its one, insert its second and `[]=` its last (the
   value; the index is an Integer, a Range, a String or a Regexp). */
int str_mutator_str_args(const char *n, int argc, int *int_ok) {
  *int_ok = 0;
  if (is_append_concat(n) || sp_streq(n, "append_as_bytes")) { *int_ok = 1; return 0; }
  if (sp_streq(n, "prepend") || (is_replace_name(n) && argc == 1)) return 0;
  if (sp_streq(n, "insert") && argc == 2) return 1;
  if (sp_streq(n, "[]=") && (argc == 2 || argc == 3)) return argc - 1;
  return argc;
}

/* String methods that only read the receiver's bytes: they answer a scalar or
   build a new string, and never retain the pointer they were handed. A
   shared-mutable receiver can hand them its live buffer instead of a copy. */
int is_string_read_only_method(const char *name) {
  return bn_has(name, BN_STRING_READ_ONLY_METHOD);
}

int is_string_rebind_mutator(const char *n) {
  return bn_has(n, BN_STRING_REBIND_MUTATOR);
}

static int builtin_name_in(const char *name, const char *const *names) {
  for (int i = 0; names[i]; i++)
    if (sp_streq(name, names[i])) return 1;
  return 0;
}

/* The globals the runtime sets, by name without the `$` (the punctuation ones
   are told by their spelling): their values are the runtime's objects, not
   a write of the program's. tools/runtime_gvar_check.rb holds the list
   against CRuby's global_variables. */
int is_numbered_param_name(const char *n) {
  return n && n[0] == '_' && n[1] >= '1' && n[1] <= '9' && !n[2];
}

int is_runtime_gvar_name(const char *n) {
  return bn_has(n, BN_RUNTIME_GVAR_NAME);
}

/* The constants the runtime defines that are no class or module (the classes are is_builtin_class_name's): the
   standard streams, ARGV and the rest, DATA (which only a program with __END__ has), and every RUBY_ one.
   tools/runtime_gvar_check.rb holds the list against CRuby's Object.constants. */
int is_runtime_const_name(const char *n) {
  return n && (bn_has(n, BN_RUNTIME_CONST_NAME) || !strncmp(n, "RUBY_", 5));
}

/* A builtin module the ancestors tables list by its (negative) builtin id
   (Comparable, Enumerable, Kernel, Math): that id, 0 for any other name */
int builtin_mixin_module_id(const char *n) {
  int id = n ? builtin_class_id(n) : 0;
  return id == -114 || id == -115 || id == -119 || id == -130 ? id : 0;
}
/* See builtin_names.h. */
int is_file_constants_name(const char *n) { return sp_streq(n, "File::Constants"); }
int is_include_name(const char *n) { return sp_streq(n, "include"); }
int is_prepend_name(const char *n) { return sp_streq(n, "prepend"); }
int is_load_name(const char *n) { return sp_streq(n, "load"); }
int is_require_name(const char *n) { return sp_streq(n, "require") || sp_streq(n, "require_relative"); }
int is_require_relative_name(const char *n) { return sp_streq(n, "require_relative"); }
int is_extend_name(const char *n) { return sp_streq(n, "extend"); }
int is_autoload_name(const char *n) { return sp_streq(n, "autoload"); }
int is_file_load_name(const char *n) {
  return n && (is_require_name(n) || is_load_name(n) || is_autoload_name(n));
}
/* The builtin exception classes a `rescue` names that catch a LoadError:
   LoadError and the classes above it (ScriptError, Exception) */
int is_load_error_catch_name(const char *n) {
  return n && (sp_streq(n, "LoadError") || sp_streq(n, "ScriptError") || sp_streq(n, "Exception"));
}
/* ...LoadError alone, the one builtin class a `rescue LoadError` catches */
int is_load_error_name(const char *n) { return n && sp_streq(n, "LoadError"); }
/* ...and the ScriptError family: ScriptError and the classes below it */
int is_script_error_name(const char *n) {
  return bn_has(n, BN_SCRIPT_ERROR_NAME);
}
/* A LoadNode's `how` (spinel_parse.c, sp_load_resolve) that names no file
   at compile time: one not there (LoadError when it runs, for the feature
   the node carries), or a path the require computes when it runs
   (is_load_how_set). */
int is_load_how_missing(const char *how) { return how && sp_streq(how, "none"); }
/* ...a path computed when it runs: it names one of a set of files (the
   node's candidates, prog_load_cand), or any file of the program (open), or a
   feature the runtime provides, or none of them */
int is_load_how_set(const char *how) { return how && sp_streq(how, "set"); }
/* ...and the two the runtime provides without a file: a core capability
   (Thread, Enumerator, Rational: CRuby has it loaded already) and a native
   library (io/console, time, socket, ostruct, monitor). */
int is_load_how_core(const char *how) { return how && sp_streq(how, "core"); }
int is_load_how_native(const char *how) { return how && sp_streq(how, "native"); }
/* ...and a native library CRuby has loaded before the program runs
   (`monitor`, which rubygems requires), whose require answers false the
   first time as a core capability's does; the others answer true once. */
int is_native_lib_at_boot(const char *path) { return path && sp_streq(path, "monitor"); }

int is_enumerable_module_name(const char *n) {
  return n && sp_streq(n, "Enumerable");
}

/* Does the builtin class of id `bid`, or a builtin class above it, mix in
   the builtin module `mod` (Comparable or Enumerable), as CRuby lists its
   ancestors? Time and the numbers are Comparable, as String and Symbol
   are; IO, File, Dir and the sockets are Enumerable, as the containers,
   Range, Enumerator and Struct are. */
int builtin_class_mixes_module(int bid, const char *mod) {
  const BuiltinClass *r = builtin_class_by_id(bid);
  if (!r || !(r->flags & BC_CLASS) || !mod) return 0;
  if (sp_streq(mod, "Comparable")) return is_comparable_builtin_name(r->name);
  if (!sp_streq(mod, "Enumerable")) return 0;
  return (r->flags & BC_SOCKET) != 0 || bn_has(r->name, BN_ENUMERABLE_BUILTIN_CLASS);
}

/* The index of n among the methods `extend Enumerable` sends from a class
   to an instance-side twin, unless a class method of the name comes first
   (desugar_extend_enumerable), or -1 */
int extend_enumerable_name_index(const char *n) {
  static const char *const names[] = {
    "all?", "any?", "chain", "chunk", "chunk_while", "collect", "collect_concat", "compact", "count",
    "cycle", "detect", "drop", "drop_while", "each_cons", "each_entry", "each_slice", "each_with_index",
    "each_with_object", "entries", "filter", "filter_map", "find", "find_all", "find_index", "first",
    "flat_map", "grep", "grep_v", "group_by", "include?", "inject", "lazy", "map", "max", "max_by",
    "member?", "min", "min_by", "minmax", "minmax_by", "none?", "one?", "partition", "reduce", "reject",
    "reverse_each", "select", "slice_after", "slice_before", "slice_when", "sort", "sort_by", "sum",
    "take", "take_while", "tally", "to_a", "to_h", "to_set", "uniq", "zip",
    "is_a?", "kind_of?",   /* (the test of Enumerable itself, which a class method may answer too) */
    NULL };
  _Static_assert(sizeof names / sizeof names[0] == EXTEND_ENUMERABLE_NNAMES + 1, "EXTEND_ENUMERABLE_NNAMES counts the names");
  for (int i = 0; n && i < EXTEND_ENUMERABLE_NNAMES; i++) if (sp_streq(names[i], n)) return i;
  return -1;
}

int is_comparable_module_name(const char *n) {
  return n && sp_streq(n, "Comparable");
}

int is_comparable_builtin_name(const char *n) {
  return bn_has(n, BN_COMPARABLE_BUILTIN_NAME);
}

/* Numeric's default <=> tests identity, ignoring even a program ==.
   Object's default can call a program == ahead of Comparable; builtin ==
   below Comparable is shadowed by its recursive, false equality answer.
   String and Time instances use their builtin representation and comparator. */
BuiltinDefaultCmp builtin_default_cmp(int family) {
  if (family == builtin_class_id("String") || family == builtin_class_id("Time")) return BDC_BUILTIN;
  if (family == builtin_class_id("Numeric")) return BDC_IDENTITY;
  return BDC_EQUAL;
}

/* The modules a builtin class includes ahead of Object, with their own
   public methods as CRuby 4.0 lists them: Integer and Float are Numeric and
   Comparable, String and Symbol Comparable, Array, Hash and Range
   Enumerable. The builtin table holds each class's own methods only. */
/* Comparable's own instance methods, which a class that includes the
   module answers */
int is_comparable_module_method(const char *m) {
  return bn_has(m, BN_COMPARABLE_MODULE_METHOD);
}

/* Comparable's own methods on a builtin class that includes it: Integer,
   Float, String and Symbol. */
int builtin_comparable_owns(const char *cls, const char *m) {
  return is_comparable_builtin_name(cls) && is_comparable_module_method(m);
}

/* Enumerable's own public instance methods with their Method#arity, as
   CRuby 4.0 lists them (Enumerable.public_instance_methods(false),
   instance_method(m).arity), less the ones a Method's wrapper does not
   serve yet, whose capture stays the NameError it was: the wrapper's body
   call found no method (chunk, grep, grep_v, tally, and a Hash's
   collect_concat, drop_while, minmax_by and take_while), did not compile
   (each_with_object) or was refused (lazy), and cycle's raises
   NoMethodError. */
static const struct { const char *m; int a; } sp_enumerable_arity_tbl[] = {
  { "all?", -1 }, { "any?", -1 }, { "chain", -1 }, { "collect", 0 }, { "compact", 0 }, { "count", -1 },
  { "detect", -1 }, { "drop", 1 }, { "each_cons", 1 }, { "each_entry", -1 }, { "each_slice", 1 },
  { "each_with_index", -1 }, { "entries", -1 }, { "filter", 0 }, { "filter_map", 0 }, { "find", -1 },
  { "find_all", 0 }, { "find_index", -1 }, { "first", -1 }, { "flat_map", 0 }, { "group_by", 0 }, { "include?", 1 },
  { "inject", -1 }, { "map", 0 }, { "max", -1 }, { "max_by", -1 }, { "member?", 1 }, { "min", -1 }, { "min_by", -1 },
  { "minmax", 0 }, { "none?", -1 }, { "one?", -1 }, { "partition", 0 }, { "reduce", -1 }, { "reject", 0 },
  { "reverse_each", -1 }, { "select", 0 }, { "slice_after", -1 }, { "slice_before", -1 }, { "sort", 0 },
  { "sort_by", 0 }, { "sum", -1 }, { "take", 1 }, { "to_a", -1 }, { "to_h", -1 }, { "to_set", -1 }, { "uniq", 0 }, { "zip", -1 },
  { "chunk_while", 0 }, { "slice_when", 0 },
  { NULL, 0 } };

/* Method#arity of one of Enumerable's own methods */
int builtin_enumerable_arity(const char *m, int *out) {
  for (int i = 0; m && sp_enumerable_arity_tbl[i].m; i++)
    if (sp_streq(sp_enumerable_arity_tbl[i].m, m)) { *out = sp_enumerable_arity_tbl[i].a; return 1; }
  return 0;
}

/* Enumerable's own methods on a builtin class that includes it and does
   not define the name itself: an Array's inject, group_by and to_set, a
   Hash's map. The builtin table holds each class's own methods only, so
   `[1, 2].method(:inject)` found none and raised NameError. (Not a
   Range's: no Method of a Range's binds yet, its own methods' either.) */
int builtin_enumerable_owns(const char *cls, const char *m) {
  int a;
  if (!cls || !(sp_streq(cls, "Array") || sp_streq(cls, "Hash"))) return 0;
  return !builtin_method_known(cls, m) && builtin_enumerable_arity(m, &a);
}

/* Method#arity of a Comparable method: between?(min, max), clamp(min, max)
   or clamp(range), and the one-operand comparisons. */
int builtin_comparable_arity(const char *m) {
  return sp_streq(m, "between?") ? 2 : sp_streq(m, "clamp") ? -1 : 1;
}

/* Numeric's own methods on Integer and Float, which inherit them */
int builtin_numeric_owns(const char *cls, const char *m) {
  return is_numeric_class_name(cls) && bn_has(m, BN_NUMERIC_OWNS);
}

/* The builtin exception classes that define each class-gated accessor, one
   row per name (receiver has three owners). is_gated_exception_accessor and
   gated_exception_accessor_owners read this one table; the runtime's own
   gate (sp_exc_has_acc in lib/sp_exc.c) restates it, and
   test/exception_respond_to_gated_accessor*.rb compare every name against
   CRuby for every class, which is what keeps the two in step. */
static const struct { const char *name; const char *owners[4]; } gated_exc_acc[] = {
  {"key", {"KeyError", "NoMatchingPatternKeyError"}}, {"matchee", {"NoMatchingPatternKeyError"}}, {"receiver", {"NameError", "KeyError", "FrozenError"}},
  {"args", {"NoMethodError"}}, {"private_call?", {"NoMethodError"}},
  {"reason", {"LocalJumpError"}}, {"exit_value", {"LocalJumpError"}},
  {"tag", {"UncaughtThrowError"}}, {"value", {"UncaughtThrowError"}},
  {"status", {"SystemExit"}}, {"success?", {"SystemExit"}},
  {"signo", {"SignalException"}}, {"signm", {"SignalException"}},
  {"name", {"NameError"}}, {"errno", {"SystemCallError"}},
  {"error_code", {"Socket::ResolutionError"}}, {"result", {"StopIteration"}},
  {"line", {"JSON::ParserError"}}, {"column", {"JSON::ParserError"}},
  {"path", {"LoadError", "SyntaxError"}},
  {"error_char", {"Encoding::UndefinedConversionError"}},
  {"error_bytes", {"Encoding::InvalidByteSequenceError"}},
  {"readagain_bytes", {"Encoding::InvalidByteSequenceError"}},
  {"incomplete_input?", {"Encoding::InvalidByteSequenceError"}},
  {"source_encoding_name", {"Encoding::UndefinedConversionError", "Encoding::InvalidByteSequenceError"}},
  {"destination_encoding_name", {"Encoding::UndefinedConversionError", "Encoding::InvalidByteSequenceError"}},
  {"source_encoding", {"Encoding::UndefinedConversionError", "Encoding::InvalidByteSequenceError"}},
  {"destination_encoding", {"Encoding::UndefinedConversionError", "Encoding::InvalidByteSequenceError"}},
};
const char *const *gated_exception_accessor_owners(const char *n) {
  if (!n) return NULL;
  for (size_t i = 0; i < sizeof gated_exc_acc / sizeof gated_exc_acc[0]; i++)
    if (sp_streq(n, gated_exc_acc[i].name)) return gated_exc_acc[i].owners;
  return NULL;
}
int is_gated_exception_accessor(const char *n) { return gated_exception_accessor_owners(n) != NULL; }
int is_enc_error_reader(const char *n) {
  static const char *const T[] = { "source_encoding_name", "destination_encoding_name", "source_encoding",
                                   "destination_encoding", "error_char", "error_bytes", "readagain_bytes",
                                   "incomplete_input?", NULL };
  for (int i = 0; n && T[i]; i++) if (sp_streq(n, T[i])) return 1;
  return 0;
}

int is_symbol_exception_accessor(const char *n) {
  return bn_has(n, BN_SYMBOL_EXCEPTION_ACCESSOR);
}

int is_boxed_self_class_name(const char *name) {
  /* (a Range's too, where a Range of another kind reaches the reopening's methods) */
  extern int g_range_self_boxed;
  if (!name) return 0;
  if (g_range_self_boxed && sp_streq(name, "Range")) return 1;
  return bn_has(name, BN_BOXED_SELF_CLASS_NAME);
}

/* Classes whose reopenings keep the runtime value instead of a user struct.
   The names are a hash set, built at the first ask: the question is asked
   of every class of the program at each poly block dispatch the share facts
   weigh, where a chain of twenty-seven compares cost a Rails application
   ten seconds of its storage phase. */
static const char *const builtin_reopen_names[] = {
  "Toplevel", "String", "Integer", "Float", "Symbol", "TrueClass", "FalseClass",
  "NilClass", "Array", "Object", "Numeric", "Dir",
  /* runtime value types with a typedef of their own (sp_Range, sp_Time,
     sp_File, sp_Class): a user struct under that name was a C-level
     typedef collision before any call was reached (activesupport's
     blank.rb reopens Range and Time) */
  "Range", "Time", "Rational", "Proc", "Enumerator", "MatchData", "Complex",
  "Regexp", "Struct", "File", "Class", "Hash",
  /* a thread and a fiber are runtime handles too (activesupport's
     IsolatedExecutionState gives both an accessor) */
  "Thread", "Fiber", "Random",
  NULL };
#define BRN_CAP 128   /* a power of two above 4 * the names */
static signed char brn_slot[BRN_CAP];
static int brn_built;
int is_builtin_reopen_name(const char *name) {
  if (!brn_built) {
    for (int i = 0; i < BRN_CAP; i++) brn_slot[i] = -1;
    for (int i = 0; builtin_reopen_names[i]; i++) {
      unsigned h = sp_strhash(builtin_reopen_names[i]) & (BRN_CAP - 1);
      while (brn_slot[h] >= 0) h = (h + 1) & (BRN_CAP - 1);
      brn_slot[h] = (signed char)i;
    }
    brn_built = 1;
  }
  if (!name) return 0;
  unsigned h = sp_strhash(name) & (BRN_CAP - 1);
  while (brn_slot[h] >= 0) {
    if (sp_streq(builtin_reopen_names[brn_slot[h]], name)) return 1;
    h = (h + 1) & (BRN_CAP - 1);
  }
  return 0;
}

/* CRuby's nil.public_methods: NilClass's own (to_a, to_s, inspect, &, ...)
   and the ones every object has from Object and Kernel. A call of any other
   name on nil raises NoMethodError. */
int is_nil_method(const char *n) {
  return bn_has(n, BN_NIL_METHOD);
}

int is_io_read(const char *n) { return n && sp_streq(n, "read"); }
int is_io_sysread(const char *n) { return sp_streq(n, "sysread"); }
int io_output_buffer_pos(const char *n) {
  if (!n) return -1;
  if (sp_streq(n, "pread")) return 2;
  if (is_io_read(n) || is_io_sysread(n) || sp_streq(n, "readpartial") || sp_streq(n, "read_nonblock")) return 1;
  return -1;
}
int is_positional_io(const char *n) {
  return sp_streq(n, "pread") || sp_streq(n, "pwrite");
}

/* An Array subclass instance's questions about the object itself rather
   than its elements (#7449): the class's own answers, through the object
   paths. dup and clone keep the class and copy the elements. */
int is_arysub_object_name(const char *n) {
  return bn_has(n, BN_ARYSUB_OBJECT_NAME);
}

/* The Object methods an Array subclass instance answers as its Array
   (#7449): to_enum and enum_for walk its elements, frozen? reads the
   Array's frozen flag, != negates Array#==. */
int is_arysub_kernel_name(const char *n) {
  return bn_has(n, BN_ARYSUB_KERNEL_NAME);
}

int array_unseen_add_kind(const char *n) {
  if (sp_streq(n, "concat")) return ARRAY_ADD_CONCAT;
  if (sp_streq(n, "insert")) return ARRAY_ADD_INSERT;
  if (sp_streq(n, "prepend")) return ARRAY_ADD_PREPEND;
  return ARRAY_ADD_NONE;
}

int is_scan_name(const char *n) { return sp_streq(n, "scan"); }
int is_insert_name(const char *n) { return sp_streq(n, "insert"); }
int is_clear_name(const char *n) { return sp_streq(n, "clear"); }

/* with_index / with_object: an enumerator link that hands on its source's
   elements first */
int is_enumerator_with(const char *n) {
  return sp_streq(n, "with_index") || sp_streq(n, "with_object");
}
int is_lazy_name(const char *n) { return n && sp_streq(n, "lazy"); }
/* A call that answers a lazy enumerator on one (Enumerator::Lazy's own
   methods that return one, `lazy` too): its block runs once the chain is
   forced. zip, eager, force and to_enum are not among them. */
int is_lazy_chain_name(const char *n) {
  return bn_has(n, BN_LAZY_CHAIN_NAME);
}
/* A call on a lazy enumerator that runs its chain before it answers, with a
   value that is not the chain: always (first, to_a, sum, ...), or given a
   block (each, find, group_by, ...: with none, each answers the chain on as
   an enumerator). each_slice, each_cons, each_entry and reverse_each are
   not among them (given a block they force the chain and answer it again),
   nor are next and peek (they run it a step at a time). The calls code
   generation lowers a chain into as its terminal (is_lazy_force: to_a,
   force; `first`) are a subset of these. */
int is_lazy_forcing_name(const char *n, int block, int argc) {
  if (!n) return 0;
  BnTraits t = bn_traits(n);
  if (BN_TEST(t, BN_LAZY_FORCING_ALWAYS)) return 1;
  if (argc > 0 && sp_streq(n, "find_index")) return 1;
  return block && BN_TEST(t, BN_LAZY_FORCING_BLOCK);
}
int is_concat_name(const char *n) { return sp_streq(n, "concat"); }

/* `Array.new(...)`, by its receiver's constant name and the method */
int is_array_constructor(const char *recv, const char *meth) {
  return recv && meth && sp_streq(meth, "new") && sp_streq(recv, "Array");
}
int is_pow_name(const char *n) { return sp_streq(n, "pow"); }
/* `new`: a class's constructor (a native binding's "new" names them) */
int is_new_name(const char *n) { return n && sp_streq(n, "new"); }
/* `capacity:`: Hash.new's and String.new's keyword, converted as an Integer is (#to_int) */
int is_capacity_keyword(const char *n) { return n && sp_streq(n, "capacity"); }
/* `native_share`: a package's declaration of what a native binding does
   with the String its object keeps */
int is_native_share_decl(const char *n) { return n && sp_streq(n, "native_share"); }
/* `Proc.new`, by its receiver's constant name and the method */
int is_proc_new(const char *recv, const char *meth) {
  return recv && meth && sp_streq(meth, "new") && sp_streq(recv, "Proc");
}
/* `method`: Kernel#method, the Method of the name it is handed */
int is_method_ref_name(const char *n) { return n && sp_streq(n, "method"); }
/* a Method (or an UnboundMethod) of the name a call is handed: calling it
   runs that method, a writer included */
int is_method_object_name(const char *n) {
  return n && (sp_streq(n, "method") || sp_streq(n, "public_method") || sp_streq(n, "instance_method"));
}
/* A call on a Method (or an UnboundMethod) that only reads it: answers of
   the method, never running it nor handing it on. Any other call (`call`,
   a bind, its proc, a copy, `then`, `tap`) may run it. */
int is_method_reader_name(const char *n) {
  return bn_has(n, BN_METHOD_READER_NAME);
}
/* Marshal, whose load makes objects with any ivars set */
int is_marshal_const(const char *n) { return n && sp_streq(n, "Marshal"); }
/* ENV, which answers a new String each read */
int is_env_const(const char *n) { return n && sp_streq(n, "ENV"); }
/* RUBY_DESCRIPTION and its siblings: a builtin constant that is a frozen
   String (one object, read after read) */
int is_engine_string_const(const char *n) {
  /* (the String ones of the RUBY_ constants, by name: is_runtime_const_name takes the whole prefix, for a
     constant the program must not be taken to define, and RUBY_PATCHLEVEL is an Integer) */
  return bn_has(n, BN_ENGINE_STRING_CONST);
}
/* ARGV, whose Strings CRuby freezes */
int is_argv_const(const char *n) { return n && sp_streq(n, "ARGV"); }
/* to_proc alone */
int is_to_proc_name(const char *n) { return n && sp_streq(n, "to_proc"); }
/* to_proc curry: a proc made of a Symbol, a Method or a proc */
int is_proc_conversion_name(const char *n) { return is_to_proc_name(n) || (n && sp_streq(n, "curry")); }
/* `[]` alone: an element read, not its write */
int is_aref_name(const char *n) { return n && sp_streq(n, "[]"); }
/* `fetch`: an element read whose miss takes a fallback */
int is_fetch_name(const char *n) { return n && sp_streq(n, "fetch"); }
/* `<<` alone: String#<<'s append, a chain's link */
int is_shovel_name(const char *n) { return n && sp_streq(n, "<<"); }

/* Dir's surface rewrites keep the written name distinct from the builtin
   operation it lowers to. The iterator aliases apply only without a block. */
const char *dir_surface_alias(const char *n, int blockless_iter) {
  static const struct { const char *from, *to; int iter; } tbl[] = {
    { "foreach",    "entries",  1 },
    { "each_child", "children", 1 },
    { "getwd",      "pwd",      0 },
    { "delete",     "rmdir",    0 },
    { "unlink",     "rmdir",    0 },
    { "[]",         "glob",     0 },
  };
  if (!n) return NULL;
  int want = blockless_iter != 0;
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
    if (tbl[i].iter == want && sp_streq(n, tbl[i].from)) return tbl[i].to;
  return NULL;
}
/* Dir.foreach and Dir.each_child: without a block each answers an Enumerator
   over the entries (see sp_dir_foreach_enum). */
int is_dir_blockless_iter(const char *n) {
  return dir_surface_alias(n, 1) != NULL;
}

int is_kernel_module_name(const char *n) { return n && sp_streq(n, "Kernel"); }

/* Kernel functions that read the calling frame (the method's name, the block, the locals, the stack): the bare call
   answers the frame it is made in, which a super lowered into a method's body is not CRuby's. */
int is_frame_reading_function(const char *n) {
  return bn_has(n, BN_FRAME_READING_FUNCTION);
}

/* Kernel's module functions, by name. A whitelist rather than "anything with
   the Kernel receiver": Kernel is also a VALUE, so `Kernel === 5` asks whether
   5 is in the Object hierarchy, and `Kernel.name` / `.to_s` / `.freeze` /
   `.instance_methods` are Module's own methods on it. Dropping the receiver for
   those would change what they mean. Only names that Module does not also
   answer belong here. */
int is_kernel_module_function(const char *m) {
  return bn_has(m, BN_KERNEL_MODULE_FUNCTION);
}

/* Is m one of Kernel's module functions that never consults self (the ones
   is_kernel_module_function lists, but `binding`, which captures it, and the
   ones IO answers itself, which the names table does not list: a File as
   self writes to the file) */
int kernel_function_ignores_self(const char *m) {
  BnTraits t = bn_traits(m);
  return BN_TEST(t, BN_KERNEL_MODULE_FUNCTION) && !BN_TEST(t, BN_KERNEL_FN_USES_SELF);
}

/* The module that defines m, one of Object's own methods every object
   answers: BasicObject for the few it defines, Kernel for the rest; NULL
   for a name that is none of them */
static const char *builtin_object_method_owner(const char *m) {
  if (!m) return NULL;
  BnTraits t = bn_traits(m);
  if (BN_TEST(t, BN_OBJ_OWNER_BASIC)) return "BasicObject";
  return BN_TEST(t, BN_OBJ_OWNER_KERN) ? "Kernel" : NULL;
}

/* Is m one of Object's own methods every object answers? */
int builtin_object_method_known(const char *m) {
  return builtin_object_method_owner(m) != NULL;
}

/* Is m a method a Class instance answers from Module or Class (private, attr_accessor, define_method,
   instance_methods...), and no object's? Class undefines some of Module's (module_function, refine,
   append_features, prepend_features, extend_object), which a class does not answer. */
int builtin_module_method_known(const char *m) {
  const char *own = NULL;
  return m && core_method_vis("Class", m, 1, &own) > 0 && own && (sp_streq(own, "Module") || sp_streq(own, "Class")) &&
         !builtin_object_method_known(m);
}

/* Is nm one of Object's public or private instance methods (Kernel's
   private ones too, kernel_private_method): one an object answers before a
   define_method replaces it? builtin_object_method_known asks only the
   public ones the owner facts list. */
int is_object_method_name(const char *nm) {
  BnTraits t = bn_traits(nm);
  return BN_TEST(t, BN_OBJECT_METHOD_NAME) || BN_TEST(t, BN_KERNEL_PRIVATE);
}

/* The private methods of builtin_private_method, by the class or module that defines them, read from
   CRuby 4.0.10 (`K.instance_method(m)`'s owner, arity, parameters and #inspect): a class not listed for
   a name has it from its superclass, and in the end from BasicObject (initialize) or Kernel. */
static const BuiltinPrivMethod sp_builtin_priv_tbl[] = {
  {"BasicObject", "initialize", 0, "", NULL},
  {"Kernel", "initialize_copy", 1, "req", NULL},
  {"Kernel", "initialize_dup", 1, "req", NULL},
  {"Kernel", "initialize_clone", -1, "rest", NULL},
  {"Kernel", "respond_to_missing?", 2, "req req", NULL},
  {"Array", "initialize", -1, "rest", NULL},
  {"Array", "initialize_copy", 1, "req", NULL},
  {"Hash", "initialize", -1, "opt:ifnone key:capacity block:block", "<internal:hash>:37"},
  {"Hash", "initialize_copy", 1, "req", NULL},
  {"String", "initialize", -1, "rest", NULL},
  {"String", "initialize_copy", 1, "req", NULL},
  {"Range", "initialize", -1, "rest", NULL},
  {"Range", "initialize_copy", 1, "req", NULL},
  {"Regexp", "initialize", -1, "rest", NULL},
  {"Regexp", "initialize_copy", 1, "req", NULL},
  {"Time", "initialize", -1,
   "opt:year opt:mon opt:mday opt:hour opt:min opt:sec opt:zone key:in key:precision", "<internal:timev>:440"},
  {"Time", "initialize_copy", 1, "req", NULL},
  {"Struct", "initialize", -1, "rest", NULL},
  {"Struct", "initialize_copy", 1, "req", NULL},
  {"Data", "initialize", -1, "rest", NULL},
  {"Data", "initialize_copy", 1, "req", NULL},
  {"Set", "initialize", -1, "rest", NULL},
  {"Set", "initialize_copy", 1, "req", NULL},
  {"MatchData", "initialize_copy", 1, "req", NULL},
  {"IO", "initialize", -1, "rest", NULL},
  {"IO", "initialize_copy", 1, "req", NULL},
  {"File", "initialize", -1, "rest", NULL},
  {"Dir", "initialize", -2, "req:name key:encoding", "<internal:dir>:211"},
  {"Module", "initialize", 0, "", NULL},
  {"Module", "initialize_clone", -1, "rest", NULL},
  {"Class", "initialize", -1, "rest", NULL},
  {"Thread", "initialize", -1, "rest", NULL},
  {"Thread::Mutex", "initialize", 0, "", "<internal:thread_sync>:76"},
  {"Enumerator", "initialize", -1, "rest", NULL},
  {"Enumerator", "initialize_copy", 1, "req", NULL},
  {"Random::Base", "initialize", -1, "rest", NULL},
  {"Random", "initialize_copy", 1, "req", NULL},
  {"Exception", "initialize", -1, "rest", NULL},
  {"Exception", "respond_to_missing?", 2, "req req", NULL},
  {"FrozenError", "initialize", -1, "rest", NULL},
  {"Interrupt", "initialize", -1, "rest", NULL},
  {"KeyError", "initialize", -1, "rest", NULL},
  {"NameError", "initialize", -1, "rest", NULL},
  {"NoMatchingPatternKeyError", "initialize", -1, "rest", NULL},
  {"NoMethodError", "initialize", -1, "rest", NULL},
  {"SignalException", "initialize", -1, "rest", NULL},
  {"SyntaxError", "initialize", -1, "rest", NULL},
  {"SystemCallError", "initialize", -1, "rest", NULL},
  {"SystemExit", "initialize", -1, "rest", NULL},
  {"UncaughtThrowError", "initialize", -1, "rest", NULL},
  {NULL, NULL, 0, NULL, NULL}
};
static const BuiltinPrivMethod *builtin_priv_row(const char *owner, const char *m) {
  for (int i = 0; sp_builtin_priv_tbl[i].owner; i++)
    if (sp_streq(sp_builtin_priv_tbl[i].owner, owner) && sp_streq(sp_builtin_priv_tbl[i].m, m))
      return &sp_builtin_priv_tbl[i];
  return NULL;
}
/* The superclass whose private methods a builtin class has where it lists none of its own: File's
   IO, Mutex's and Random's own rows, an exception's Exception (or the one of its ancestors with a row) */
static const char *builtin_priv_parent(const char *cls) {
  static const char *const up[][2] = {
    {"File", "IO"}, {"Mutex", "Thread::Mutex"}, {"Random", "Random::Base"},
    {"Interrupt", "SignalException"}, {"NoMethodError", "NameError"},
    {"NoMatchingPatternKeyError", "NoMatchingPatternError"}, {"NoMatchingPatternError", "StandardError"},
    {"FrozenError", "RuntimeError"}, {"KeyError", "IndexError"}, {"UncaughtThrowError", "ArgumentError"},
    {"SyntaxError", "ScriptError"}, {"SystemCallError", "StandardError"},
    {NULL, NULL}};
  for (int i = 0; up[i][0]; i++)
    if (sp_streq(up[i][0], cls)) return up[i][1];
  if (!strncmp(cls, "Errno::", 7)) return "SystemCallError";
  if (!sp_streq(cls, "Exception") && is_builtin_exception_name(cls)) return "Exception";
  return NULL;
}
const BuiltinPrivMethod *builtin_private_method(const char *cls, const char *m) {
  if (!cls || !m) return NULL;
  if (!sp_streq(m, "initialize") && !sp_streq(m, "initialize_copy") && !sp_streq(m, "initialize_dup") &&
      !sp_streq(m, "initialize_clone") && !sp_streq(m, "respond_to_missing?")) return NULL;
  for (const char *k = cls; k; k = builtin_priv_parent(k)) {
    const BuiltinPrivMethod *r = builtin_priv_row(k, m);
    if (r) return r;
  }
  return builtin_priv_row(sp_streq(m, "initialize") ? "BasicObject" : "Kernel", m);
}

/* The builtin class or module that defines instance method m of cls (one
   of the classes the arity facts list their own methods for), as
   Method#owner names it: cls for one of its own (CRuby's
   public_instance_methods(false), which the facts are read from), Numeric
   or Comparable for one Integer and Float, or a class including Comparable,
   have from them, BasicObject or Kernel for one every object answers; NULL
   where the facts name none */
const char *builtin_method_owner(const char *cls, const char *m) {
  if (!cls || !m) return NULL;
  if (builtin_method_known(cls, m)) return cls;
  if (builtin_numeric_owns(cls, m)) return "Numeric";
  if (builtin_comparable_owns(cls, m)) return "Comparable";
  if (builtin_enumerable_owns(cls, m)) return "Enumerable";
  return builtin_object_method_owner(m);
}

/* The class or module that defines builtin method m of a true or a false,
   as Method#owner names it: one every object answers
   (builtin_object_method_owner: Kernel's frozen?, BasicObject's ==), or
   one of the value's own class, which the instance facts list under
   TrueClass (the rows of the methods outside Object's ancestry; the two
   classes define the same names): cls, the value's class, TrueClass or
   FalseClass, where it is known. NULL for that one of a value that may be
   either (cls NULL), and for one no fact names */
const char *builtin_bool_method_owner(const char *cls, const char *m) {
  if (!m) return NULL;
  if (!builtin_instance_method_known("TrueClass", m)) return builtin_object_method_owner(m);
  return cls && is_boolean_class_name(cls) ? cls : NULL;
}

/* The module that defines function m, which a receiverless method(:m)
   binds: Kernel, where the arity facts list m under it; NULL otherwise */
const char *builtin_function_owner(const char *m) {
  return m && (builtin_method_known("Kernel", m) || is_kernel_module_function(m)) ? "Kernel" : NULL;
}

/* respond_to?: whether the receiver itself answers a name, publicly or
   with include_all any */
const char INITIALIZE_NAME[] = "initialize";
const char RESPOND_TO_NAME[] = "respond_to?";
int is_respond_to_name(const char *n) { return n && sp_streq(n, RESPOND_TO_NAME); }
/* The names a Struct's instance answers from Struct itself. Data answers none of them: its own are the members and
   `with`, beside the names both have. */
const char *const struct_names[] = {
    "to_a", "values", "values_at", "dig", "each", "each_pair", "size",
    "length", "[]", "[]=", NULL };
const char *const struct_core_names[] = { "members", "to_h", "deconstruct", "deconstruct_keys", "with", NULL };
int is_struct_core_name(const char *n, int kind) {
  if (!n || !kind) return 0;
  if (sp_streq(n, "with")) return kind == 2;
  BnTraits t = bn_traits(n);
  return BN_TEST(t, BN_STRUCT_CORE_NAMES) || (kind == 1 && BN_TEST(t, BN_STRUCT_NAMES));
}
/* The calls that may set an ivar by a name they are handed: the send
   family, which can call a writer, and instance_variable_set */
const char *const dyn_ivar_set_names[] = { "send", "__send__", "public_send", "instance_variable_set", NULL };
int is_dyn_ivar_set_name(const char *n) { return bn_has(n, BN_DYN_IVAR_SET_NAME); }
/* A question whether a receiver has a method: of one by name (1), or a
   list of its methods: one that answers the whole program (2), or one a
   receiver's own chain decides (3) */
int is_method_presence_query(const char *n) {
  BnTraits t = bn_traits(n);
  if (BN_TEST(t, BN_METHOD_PRESENCE_BY_NAME)) return 1;
  if (BN_TEST(t, BN_METHOD_PRESENCE_LISTS)) return 2;
  return BN_TEST(t, BN_METHOD_PRESENCE_CHAIN_LISTS) ? 3 : 0;
}
/* The class methods that read and write a class's instance variable x for code
   outside its body (desugar_const_ivar_access, desugar_body_ivars): the
   getter, the setter, `defined?(@x)` and `instance_variable_defined?(:@x)`
   (the index is the accessor's kind). Compiler-made, no Ruby method. */
const char *const class_ivar_accessor_fmt[4] = {
  "__spinel_civget_%s", "__spinel_civset_%s", "__spinel_civdef_%s", "__spinel_civhas_%s" };
int is_class_ivar_accessor_name(const char *n) {
  for (int k = 0; n && k < 4; k++) {
    size_t l = (size_t)(strchr(class_ivar_accessor_fmt[k], '%') - class_ivar_accessor_fmt[k]);
    if (strncmp(n, class_ivar_accessor_fmt[k], l) == 0) return 1;
  }
  return 0;
}
/* A list of an object's own singleton methods (a class's, asked of the class) */
const char SINGLETON_METHODS_NAME[] = "singleton_methods";
int is_singleton_method_list(const char *n) { return n && sp_streq(n, SINGLETON_METHODS_NAME); }
/* A list of a class's instance methods, asked of the class or module itself
   (the others, asked of a class, list its class methods) */
int is_instance_method_list(const char *n) {
  return bn_has(n, BN_INSTANCE_METHOD_LIST);
}
/* The visibilities method list n shows, a mask of 1 << SP_VIS_*:
   instance_methods, methods and singleton_methods list the public and
   protected methods, public_methods and a public_, protected_ or private_
   instance_methods form its one kind; 0 for any other name */
int method_list_vis_mask(const char *n) {
  for (int i = 0; n && i < MLIST_N; i++)
    if (sp_streq(n, mlist_tbl[i].name)) return mlist_tbl[i].mask;
  return 0;
}
/* Any method list of the rows, whatever visibilities it shows */
int is_method_list(const char *n) {
  for (int i = 0; n && i < MLIST_N; i++)
    if (sp_streq(n, mlist_tbl[i].name)) return 1;
  return 0;
}
/* A list of the methods a chain answers (methods, public_methods and the instance-method lists, which a class
   or module asks for its instances), not the singleton list, which names an object's own */
int is_chain_method_list(const char *n) { return method_list_vis_mask(n) && !is_singleton_method_list(n); }
/* The Module methods that read a class's method table: the instance-method
   lists and instance_method */
int is_instance_method_table_read(const char *n) { return n && (is_instance_method_list(n) || sp_streq(n, "instance_method")); }
/* Does the builtin Module / Class method n answer from its receiver's
   class: an instance-method listing, const_defined?, class_variable_get,
   class_variable_set, class_variable_defined? (the Class emitters a
   class-tag arm tells its class, view_push_class_is)? */
int is_class_value_reflection(const char *n) {
  BnTraits t = bn_traits(n);
  return BN_TEST(t, BN_INSTANCE_METHOD_LIST) || BN_TEST(t, BN_CLASS_VALUE_REFLECTION);
}
/* Does every object (with cmeth, every class and module too) answer m with
   a builtin method: one of Object's own, Kernel's or Object's (Module's)? */
int builtin_every_object_answers(const char *m, int cmeth) {
  return builtin_object_method_known(m) || builtin_method_known("Kernel", m) || builtin_method_known("Object", m) ||
         (cmeth && builtin_method_known("Module", m));
}
/* CRuby's public methods of each core class or module as a value, beyond
   Class's or Module's (core_singleton_methods.inc, written by
   tools/gen_method_names.rb) */
#define CSM(k, m) { k, m },
typedef struct { const char *cls, *m; } CoreSingletonRow;
static const CoreSingletonRow core_singleton_methods[] = {
#include "core_singleton_methods.inc"
  { NULL, NULL }
};
#undef CSM
/* Does the core class or module cls answer m as a value (File.join,
   Kernel.trap) with a public method of CRuby's? cls "Class#" or "Module#"
   asks about every class or module (class_eval, attr_reader). */
static int csm_cmp(const void *a, const void *b) {
  const CoreSingletonRow *x = a, *y = b;
  int d = strcmp(x->cls, y->cls);
  return d ? d : strcmp(x->m, y->m);
}
/* (a binary search over the rows, sorted at the first ask: a call on a class value asked it of every row, a twentieth of a large program's compile) */
int core_class_value_answers(const char *cls, const char *m) {
  enum { N = sizeof core_singleton_methods / sizeof core_singleton_methods[0] - 1 };
  static CoreSingletonRow rows[N];
  static int sorted;
  if (!cls || !m) return 0;
  if (!sorted) {
    memcpy(rows, core_singleton_methods, sizeof rows);
    qsort(rows, N, sizeof rows[0], csm_cmp);
    sorted = 1;
  }
  CoreSingletonRow key = { cls, m };
  return bsearch(&key, rows, N, sizeof rows[0], csm_cmp) != NULL;
}
/* See builtin_names.h. */
static SpStrSet csm_mname_set;
static int csm_mname_ready;
int core_class_value_name_any(const char *m) {
  if (!m) return 0;
  if (!csm_mname_ready) {
    for (int i = 0; core_singleton_methods[i].cls; i++)
      sp_strset_add_ref(&csm_mname_set, core_singleton_methods[i].m, 1024);
    csm_mname_ready = 1;
  }
  return sp_strset_has(&csm_mname_set, m);
}
/* Does the builtin class of cls_id id (class_builtin_parent's answer), or
   a builtin class above it, answer m with a method of its own (with
   cmeth, a class method)? Every name the facts carry counts, the
   instance-count rows (Exception#message, ...) included */
int builtin_class_id_answers(int id, const char *m, int cmeth) {
  for (int depth = 0; id && m && depth < 16; id = builtin_class_parent_id(id), depth++) {
    const BuiltinClass *r = builtin_class_by_id(id);
    const char *nm[2] = { r ? r->name : NULL, r && (r->flags & BC_EXCEPTION) ? "Exception" : NULL };
    for (int j = 0; j < 2; j++)
      if (nm[j] && (cmeth ? builtin_cmethod_known(nm[j], m) : builtin_instance_method_known(nm[j], m))) return 1;
    if (id == builtin_class_parent_id(id)) break;   /* (Object) */
  }
  return 0;
}

#include "builtin_method_tables.inc"
typedef struct {
  const char *name;
  unsigned hash;
  unsigned short tidx;
  unsigned short flags;
  unsigned char sing;
  unsigned char has;
  unsigned char undef;
} BmtMemSlot;

static const BuiltinMethodTable **bmt_ht;
static unsigned bmt_ht_mask;
static const BuiltinMethodTable ***bmt_anc_ptrs;
static BmtMemSlot *bmt_mem_ht;
static unsigned bmt_mem_mask;
static const BmtAlias **bmt_alias_ht;
static unsigned bmt_alias_mask;
static int bmt_ht_built;

static void bmt_mem_put(unsigned short tidx, unsigned char sing, const char *name,
                        unsigned short flags, int is_undef) {
  unsigned nh = sp_strhash(name);
  unsigned h = (nh ^ ((unsigned)tidx * 2654435761u) ^ ((unsigned)sing * 2246822519u)) & bmt_mem_mask;
  while (bmt_mem_ht[h].name) {
    if (bmt_mem_ht[h].tidx == tidx && bmt_mem_ht[h].sing == sing &&
        bmt_mem_ht[h].hash == nh && sp_streq(bmt_mem_ht[h].name, name)) {
      if (is_undef) bmt_mem_ht[h].undef = 1;
      else { bmt_mem_ht[h].has = 1; bmt_mem_ht[h].flags = flags; }
      return;
    }
    h = (h + 1) & bmt_mem_mask;
  }
  bmt_mem_ht[h].name = name;
  bmt_mem_ht[h].hash = nh;
  bmt_mem_ht[h].tidx = tidx;
  bmt_mem_ht[h].sing = sing;
  if (is_undef) { bmt_mem_ht[h].undef = 1; }
  else { bmt_mem_ht[h].has = 1; bmt_mem_ht[h].flags = flags; }
}

static void bmt_tables_init(void) {
  if (bmt_ht_built) return;
  size_t n = sizeof BUILTIN_METHOD_TABLES / sizeof *BUILTIN_METHOD_TABLES;
  size_t cap = 16;
  while (cap < n * 4) cap <<= 1;
  bmt_ht = sp_xcalloc(cap, sizeof(*bmt_ht));
  bmt_ht_mask = (unsigned)(cap - 1);
  for (size_t i = 0; i < n; i++) {
    unsigned h = sp_strhash(BUILTIN_METHOD_TABLES[i].name) & bmt_ht_mask;
    while (bmt_ht[h]) h = (h + 1) & bmt_ht_mask;
    bmt_ht[h] = &BUILTIN_METHOD_TABLES[i];
  }
  /* Pre-resolve every ancestor name pointer so ancestor walks skip bmt_find. */
  bmt_anc_ptrs = sp_xcalloc(n, sizeof(*bmt_anc_ptrs));
  size_t total_mem = 0;
  for (size_t i = 0; i < n; i++) {
    const BuiltinMethodTable *t = &BUILTIN_METHOD_TABLES[i];
    total_mem += (size_t)t->ninst + (size_t)t->nsing + (size_t)t->nundef + (size_t)t->nsundef;
    if (t->nanc > 0) {
      bmt_anc_ptrs[i] = sp_xmalloc((size_t)t->nanc * sizeof(*bmt_anc_ptrs[i]));
      for (int j = 0; j < t->nanc; j++) {
        const char *an = t->ancestors[j];
        unsigned h = sp_strhash(an) & bmt_ht_mask;
        const BuiltinMethodTable *hit = NULL;
        while (bmt_ht[h]) {
          if (sp_streq(bmt_ht[h]->name, an)) { hit = bmt_ht[h]; break; }
          h = (h + 1) & bmt_ht_mask;
        }
        bmt_anc_ptrs[i][j] = hit;
      }
    }
  }
  size_t mcap = 16;
  while (mcap < total_mem * 4) mcap <<= 1;
  bmt_mem_ht = sp_xcalloc(mcap, sizeof(*bmt_mem_ht));
  bmt_mem_mask = (unsigned)(mcap - 1);
  for (size_t i = 0; i < n; i++) {
    const BuiltinMethodTable *t = &BUILTIN_METHOD_TABLES[i];
    for (int j = 0; j < t->ninst; j++) bmt_mem_put((unsigned short)i, 0, t->inst[j], t->iflags[j], 0);
    for (int j = 0; j < t->nsing; j++) bmt_mem_put((unsigned short)i, 1, t->sing[j], t->sflags[j], 0);
    for (int j = 0; j < t->nundef; j++) bmt_mem_put((unsigned short)i, 0, t->undef[j], 0, 1);
    for (int j = 0; j < t->nsundef; j++) bmt_mem_put((unsigned short)i, 1, t->sundef[j], 0, 1);
  }
  size_t na = sizeof BMT_ALIASES / sizeof *BMT_ALIASES;
  size_t acap = 16;
  while (acap < na * 4) acap <<= 1;
  bmt_alias_ht = sp_xcalloc(acap, sizeof(*bmt_alias_ht));
  bmt_alias_mask = (unsigned)(acap - 1);
  for (size_t i = 0; i < na; i++) {
    unsigned h = (sp_strhash(BMT_ALIASES[i].owner) ^ (sp_strhash(BMT_ALIASES[i].name) * 2654435761u)) & bmt_alias_mask;
    while (bmt_alias_ht[h]) h = (h + 1) & bmt_alias_mask;
    bmt_alias_ht[h] = &BMT_ALIASES[i];
  }
  bmt_ht_built = 1;
}

static const BuiltinMethodTable *bmt_find(const char *name) {
  if (!name) return NULL;
  if (!bmt_ht_built) bmt_tables_init();
  unsigned h = sp_strhash(name) & bmt_ht_mask;
  while (bmt_ht[h]) {
    if (sp_streq(bmt_ht[h]->name, name)) return bmt_ht[h];
    h = (h + 1) & bmt_ht_mask;
  }
  return NULL;
}
static inline const BmtMemSlot *bmt_mem_find(const BuiltinMethodTable *t, int sing_side, const char *m, unsigned nh) {
  unsigned tidx = (unsigned)(t - BUILTIN_METHOD_TABLES);
  unsigned h = (nh ^ (tidx * 2654435761u) ^ ((unsigned)sing_side * 2246822519u)) & bmt_mem_mask;
  while (bmt_mem_ht[h].name) {
    if (bmt_mem_ht[h].tidx == tidx && bmt_mem_ht[h].sing == (unsigned char)sing_side &&
        bmt_mem_ht[h].hash == nh && sp_streq(bmt_mem_ht[h].name, m))
      return &bmt_mem_ht[h];
    h = (h + 1) & bmt_mem_mask;
  }
  return NULL;
}
/* The name CRuby's Method#== knows builtin cls's instance method `name` by:
   the first of the names that are one method (Array#size and #length;
   TrueClass#to_s and #inspect), or `name` itself for a method with no
   alias. Two Methods of one builtin method are equal whichever name made
   them, so the Method's identity key is built from this. */
const char *builtin_method_canonical(const char *cls, const char *name) {
  if (!cls || !name) return name;
  if (!bmt_ht_built) bmt_tables_init();
  unsigned h = (sp_strhash(cls) ^ (sp_strhash(name) * 2654435761u)) & bmt_alias_mask;
  while (bmt_alias_ht[h]) {
    if (sp_streq(bmt_alias_ht[h]->owner, cls) && sp_streq(bmt_alias_ht[h]->name, name))
      return bmt_alias_ht[h]->canonical;
    h = (h + 1) & bmt_alias_mask;
  }
  return name;
}
/* Every name builtin cls's own alias group holds that CRuby's Method#== calls one
   method with `canonical` (itself included), as " a b c " with a space each
   side, so a name is found by searching " name "; NULL when the group is just
   `canonical`. A typed Method carries it: a held one, which has no owner to
   ask, finds its own written name in it. */
const char *builtin_method_alias_group(const char *cls, const char *canonical) {
  if (!cls || !canonical) return NULL;
  size_t n = 0, cap = strlen(canonical) + 4;
  for (size_t i = 0; i < sizeof BMT_ALIASES / sizeof *BMT_ALIASES; i++)
    if (!strcmp(BMT_ALIASES[i].owner, cls) && !strcmp(BMT_ALIASES[i].canonical, canonical)) { n++; cap += strlen(BMT_ALIASES[i].name) + 1; }
  if (!n) return NULL;
  char *out = sp_xmalloc(cap);
  if (!out) return NULL;
  size_t o = (size_t)snprintf(out, cap, " %s ", canonical);
  for (size_t i = 0; i < sizeof BMT_ALIASES / sizeof *BMT_ALIASES; i++)
    if (!strcmp(BMT_ALIASES[i].owner, cls) && !strcmp(BMT_ALIASES[i].canonical, canonical))
      o += (size_t)snprintf(out + o, cap - o, "%s ", BMT_ALIASES[i].name);
  return out;
}
/* The method a held Method's written name calls, for each builtin class a
   boxed receiver's run time may name, as " Class=Owner#canonical ..." with a
   space each side: Owner is the first of Class's ancestors that has the
   name, and canonical is the name's first spelling in Owner's alias group.
   Only classes where the name is in an alias group are listed. A class
   that skip(ud, Class) refuses (the program's reopening may answer the
   name first) is left out. Two held Methods of one receiver call one
   method when both list the receiver's class with the same Owner#canonical.
   NULL when no class lists the name. */
char *builtin_method_class_canon_map(const char *name, int (*skip)(void *, const char *), void *ud) {
  if (!name) return NULL;
  size_t cap = 0, o = 0;
  char *out = NULL;
  const BuiltinClass *r;
  for (int i = 0; (r = builtin_class_at(i)) != NULL; i++) {
    const char *cls = r->name, *own = NULL, *a;
    int dup = 0;
    for (int j = 0; j < i && !dup; j++) dup = sp_streq(builtin_class_at(j)->name, cls);
    if (dup) continue;
    for (int k = 0; (a = builtin_ancestor_at(cls, k)) && !own; k++)
      if (builtin_owns_instance_method(a, name)) own = a;
    if (!own) continue;
    const char *canon = builtin_method_canonical(own, name);
    const char *grp = builtin_method_alias_group(own, canon);
    if (!grp) continue;
    free((void *)grp);
    if (skip && skip(ud, cls)) continue;
    size_t need = strlen(cls) + strlen(own) + strlen(canon) + 4;
    if (o + need + 2 > cap) {
      cap = (o + need + 2) * 2;
      char *nb = sp_xrealloc(out, cap);
      if (!nb) { free(out); return NULL; }
      out = nb;
    }
    if (!o) out[o++] = ' ';
    o += (size_t)snprintf(out + o, cap - o, "%s=%s#%s ", cls, own, canon);
  }
  return out;
}
/* A number every spelling of one method shares, whichever class a Method's
   receiver is: the names that are aliases of each other in some class are
   one group (a union over every class, looser than any one class's own
   groups, which is safe for a hash and wrong for ==), and the number is the
   group's first name's hash. A name in no group is its own. A Method's hash
   takes it, so a held Method and a typed one that spell an alias differently
   still hash alike without either knowing the other's owner. */
enum { BNG_MAX = 2 * (int)(sizeof BMT_ALIASES / sizeof *BMT_ALIASES) };
static const char *bng_names[BNG_MAX];
static int bng_parent[BNG_MAX], bng_n = -1;
static int bng_find(int x) { while (bng_parent[x] != x) x = bng_parent[x]; return x; }
static int bng_index(const char *w) { int j = 0; while (j < bng_n && strcmp(bng_names[j], w)) j++; return j; }
unsigned builtin_name_group_hash(const char *name) {
  if (bng_n < 0) {
    bng_n = 0;
    for (size_t i = 0; i < sizeof BMT_ALIASES / sizeof *BMT_ALIASES; i++)
      for (int k = 0; k < 2; k++) {
        const char *w = k ? BMT_ALIASES[i].canonical : BMT_ALIASES[i].name;
        if (bng_index(w) == bng_n) { bng_names[bng_n] = w; bng_parent[bng_n] = bng_n; bng_n++; }
      }
    for (size_t i = 0; i < sizeof BMT_ALIASES / sizeof *BMT_ALIASES; i++)
      bng_parent[bng_find(bng_index(BMT_ALIASES[i].name))] = bng_find(bng_index(BMT_ALIASES[i].canonical));
  }
  const char *rep = name;
  int at = bng_index(name);
  if (at < bng_n)
    for (int j = 0, g = bng_find(at); j < bng_n; j++)
      if (bng_find(j) == g && strcmp(bng_names[j], rep) < 0) rep = bng_names[j];
  unsigned h = 5381;
  for (; *rep; rep++) h = h * 33 + (unsigned char)*rep;
  return h;
}
/* The libraries the program requires, in the table's flag bits (bit 0:
   none needed), and whether a name's flags hold for them: a reader that
   must be sure a method exists (must) counts only what CRuby has with no
   library or with a required one at the version CRuby ships. */
enum { BMT_PUBLIC = 1 << 14 };   /* public in every run that has the name */
/* (kept while no feature is added: every builtin-table lookup asks it, and
   the 12 asks of the set were a twentieth of a large program's analysis) */
static unsigned bmt_loaded(void) {
  static int seen = -1;
  static unsigned m;
  int n = sp_features_required_count();
  if (n == seen) return m;
  m = 1;
  for (unsigned i = 0; i < sizeof BMT_LIBS / sizeof *BMT_LIBS; i++) if (sp_feature_required(BMT_LIBS[i])) m |= 2u << i;
  seen = n;
  return m;
}
/* Does an ancestor of t ahead of root (NULL: any) have m among its own instance methods (sing_side: singleton
   methods of a class); pub: only a public one counts. 1 it does (*who, when given, names it), -1 the lookup
   reaches an ancestor that undefines m first (it stops there), 0 neither */
static int bmt_ancestors_have(const BuiltinMethodTable *t, const char *m, int sing_side, unsigned must, int pub, const char *root,
                              const char **who) {
  const BuiltinMethodTable *const *ancs = bmt_anc_ptrs[t - BUILTIN_METHOD_TABLES];
  unsigned nh = sp_strhash(m);
  for (int i = 0; i < t->nanc; i++) {
    if (root && sp_streq(t->ancestors[i], root)) break;
    const BuiltinMethodTable *a = ancs[i];
    if (!a || (must && !((t->aflags[i] & must) && (a->flags & must)))) continue;
    if (sing_side && a->module) continue;
    const BmtMemSlot *s = bmt_mem_find(a, sing_side, m, nh);
    if (!s) continue;
    if (s->has && (!must || ((s->flags & must) && (!pub || (s->flags & BMT_PUBLIC))))) {
      if (who) *who = t->ancestors[i];
      return 1;
    }
    if (s->undef) return -1;
  }
  return 0;
}
/* t's own singleton methods alone (a class's or a module's, not a superclass's): public m there 1, an undefine -1,
   neither 0 */
static int bmt_own_singleton(const BuiltinMethodTable *t, const char *m, unsigned must) {
  const BmtMemSlot *s = bmt_mem_find(t, 1, m, sp_strhash(m));
  if (!s) return 0;
  if (s->has && (!must || ((s->flags & must) && (s->flags & BMT_PUBLIC)))) return 1;
  return s->undef ? -1 : 0;
}
/* The class side of t ahead of Class's or Module's instance methods: a class's own and its superclasses'
   singleton methods (own: its own alone), a module's own; public m there is 1 (*who names the class or module that
   has it), an undefine on the way -1, neither 0 */
static int bmt_singleton_chain(const BuiltinMethodTable *t, const char *m, unsigned must, int own, const char **who) {
  if (!own && !t->module) return bmt_ancestors_have(t, m, 1, must, 1, NULL, who);
  int r = bmt_own_singleton(t, m, must);
  if (r > 0 && who) *who = t->name;
  return r;
}
int builtin_method_answers(const char *cls, const char *name, int certain) {
  const BuiltinMethodTable *t = bmt_find(cls);
  unsigned must = certain ? bmt_loaded() : 0;
  if (!name) return 0;
  /* a name CRuby defines that has no table (left out for any reason) may
     have the method: unknown never raises, and is no fresh program class;
     it is no sure answer */
  if (!t) return !certain && cls && (builtin_core_class_slot(cls) >= 0 || is_builtin_reopen_name(cls));
  if (must && !(t->flags & must)) return 0;
  return bmt_ancestors_have(t, name, 0, must, 1, NULL, NULL) > 0;
}
/* The class side of t for m: its singleton chain (bmt_singleton_chain), then Class's or Module's instance methods
   (their ancestors'), as one lookup. must 0 counts every library and visibility. Sets *chain to the chain's own answer
   (1 public there, -1 an undefine, 0 neither) and returns whether the lookup finds m. */
static int bmt_class_side(const BuiltinMethodTable *t, const char *m, unsigned must, int use_class_chain, int own, const char **who,
                          int *chain) {
  *chain = bmt_singleton_chain(t, m, must, own, who);
  if (*chain || !use_class_chain) return *chain > 0;
  const BuiltinMethodTable *k = bmt_find(t->module ? "Module" : "Class");
  return k && bmt_ancestors_have(k, m, 0, must, 1, NULL, NULL) > 0;
}
/* See builtin_names.h. */
int builtin_method_table_has(const char *cls) {
  return cls && bmt_find(cls) != NULL;
}
/* See builtin_names.h. */
BuiltinSingleton builtin_singleton(const char *cls, const char *name, unsigned want) {
  BuiltinSingleton r = { 0, 0, NULL, 0 };
  const BuiltinMethodTable *t = cls && name ? bmt_find(cls) : NULL;
  if (!name) return r;
  if (!t) {   /* (a name CRuby defines on a builtin it has no table of may have the method: unknown, the any answer) */
    r.any = (want & BSG_ANY) && cls && (builtin_core_class_slot(cls) >= 0 || is_builtin_reopen_name(cls));
    return r;
  }
  unsigned must = bmt_loaded();
  int chain;
  if ((want & (BSG_CHAIN | BSG_CERTAIN)) && (t->flags & must)) {
    const char *who = NULL;
    int found = bmt_class_side(t, name, must, (want & BSG_CERTAIN) != 0, (want & BSG_OWN) != 0, &who, &chain);
    if (want & BSG_CERTAIN) r.certain = found;
    r.owner = chain > 0 ? who : NULL;
    r.undefines = !t->module && chain < 0;
  }
  if (want & BSG_ANY) r.any = bmt_class_side(t, name, 0, 1, 0, NULL, &chain);
  return r;
}

/* Does an ancestor of builtin class cls ahead of root (NULL: any ancestor) own instance method m, of any
   visibility (a lookup finds a private builtin method first too), in a library the program has (none, or one
   it requires)? One that undefines m (Complex#floor) counts too: the lookup ends there, ahead of root. A class
   whose ancestry lacks root (a module, BasicObject) is not below it: 0, as is a class with no table. */
int builtin_answers_ahead_of(const char *cls, const char *m, const char *root) {
  const BuiltinMethodTable *t = bmt_find(cls);
  unsigned must = bmt_loaded();
  if (!t || !m || !(t->flags & must)) return 0;
  int below = !root;
  for (int i = 0; !below && i < t->nanc; i++) below = !strcmp(t->ancestors[i], root);
  return below && bmt_ancestors_have(t, m, 0, must, 0, root, NULL) != 0;
}
/* See builtin_names.h. */
/* (not every table walked per ask: send_kernel_fn_of asks it of the same names on every inference) */
typedef struct { char *m, *root; unsigned must; signed char ans; } BsaMemo;
static BsaMemo *g_bsa; static int g_bsa_cap, g_bsa_n;
static unsigned bsa_hash(const char *m, const char *root, unsigned must) {
  return sp_strhash(m) ^ (root ? sp_strhash(root) * 2654435761u : 0u) ^ must * 40503u;
}
int builtin_some_class_answers_ahead_of(const char *m, const char *root) {
  if (!bmt_ht_built) bmt_tables_init();
  if (!m) return 0;
  unsigned must = bmt_loaded();
  if (2 * (g_bsa_n + 1) > g_bsa_cap) {
    int ocap = g_bsa_cap, cap = ocap ? ocap * 2 : 256;
    BsaMemo *old = g_bsa;
    g_bsa = sp_xcalloc((size_t)cap, sizeof *g_bsa); g_bsa_cap = cap;
    for (int i = 0; i < ocap; i++) {
      if (!old[i].m) continue;
      unsigned j = bsa_hash(old[i].m, old[i].root, old[i].must) & (unsigned)(cap - 1);
      while (g_bsa[j].m) j = (j + 1) & (unsigned)(cap - 1);
      g_bsa[j] = old[i];
    }
    free(old);
  }
  unsigned j = bsa_hash(m, root, must) & (unsigned)(g_bsa_cap - 1);
  for (; g_bsa[j].m; j = (j + 1) & (unsigned)(g_bsa_cap - 1))
    if (g_bsa[j].must == must && sp_streq(g_bsa[j].m, m) &&
        (root ? g_bsa[j].root && sp_streq(g_bsa[j].root, root) : !g_bsa[j].root))
      return g_bsa[j].ans;
  int ans = 0;
  size_t n = sizeof BUILTIN_METHOD_TABLES / sizeof *BUILTIN_METHOD_TABLES;
  for (size_t i = 0; i < n && !ans; i++)
    if (!BUILTIN_METHOD_TABLES[i].module && builtin_answers_ahead_of(BUILTIN_METHOD_TABLES[i].name, m, root)) ans = 1;
  g_bsa[j] = (BsaMemo){ sp_xstrdup(m), root ? sp_xstrdup(root) : NULL, must, (signed char)ans };
  g_bsa_n++;
  return ans;
}
/* See builtin_names.h. */
int builtin_answering_classes_under(const char *m, const char *root, const char *base) {
  if (!bmt_ht_built) bmt_tables_init();
  size_t n = sizeof BUILTIN_METHOD_TABLES / sizeof *BUILTIN_METHOD_TABLES;
  int any = 0;
  for (size_t i = 0; i < n; i++) {
    const BuiltinMethodTable *t = &BUILTIN_METHOD_TABLES[i];
    if (t->module || !builtin_answers_ahead_of(t->name, m, root)) continue;
    int under = 0;
    for (int j = 0; j < t->nanc && !under; j++) under = !strcmp(t->ancestors[j], base);
    if (!under) return 0;
    any = 1;
  }
  return any;
}
/* See builtin_names.h. */
int builtin_answers_first_ahead_of(const char *cls, const char *m, const char *root) {
  if (!builtin_answers_ahead_of(cls, m, root)) return 0;
  /* (a superclass with a class row of its own that answers too lists the subtree; one with none, Random's
     Random::Base, leaves it to cls) */
  const BuiltinMethodTable *t = bmt_find(cls);
  for (int i = 1; t && i < t->nanc; i++) {
    const BuiltinMethodTable *a = bmt_find(t->ancestors[i]);
    int slot = a && !a->module ? builtin_core_class_slot(a->name) : -1;
    if (slot >= 0 && (builtin_class_at(slot)->flags & BC_CLASS) && builtin_answers_ahead_of(a->name, m, root)) return 0;
  }
  return 1;
}
/* The class or module of CRuby's tables whose instance method m a `super` reaches from a program class under
   builtin class root: the first ancestor of root's table with m (any visibility, in a library the program has),
   by its table name; NULL for none, and where an ancestor with no table of its own lies ahead (StringIO's
   IO::generic_writable: what it answers is not known, nor what is behind it) or one that undefines m does. after_root:
   the super's own place is root's (a reopening's method, or a module included into it), so root's own methods are
   ahead of it. Names only: where the program's classes and includes put the super is the caller's
   (comp_super_bowner). */
const char *builtin_super_owner(const char *root, const char *m, int after_root) {
  const BuiltinMethodTable *t = bmt_find(root);
  unsigned must = bmt_loaded();
  if (!t || !m || !(t->flags & must)) return NULL;
  const BuiltinMethodTable *const *ancs = bmt_anc_ptrs[t - BUILTIN_METHOD_TABLES];
  unsigned nh = sp_strhash(m);
  for (int i = after_root ? 1 : 0; i < t->nanc; i++) {
    if (!(t->aflags[i] & must)) continue;   /* (a library the program has not required) */
    const BuiltinMethodTable *a = ancs[i];
    if (!a) return NULL;
    if (!(a->flags & must)) continue;
    const BmtMemSlot *s = bmt_mem_find(a, 0, m, nh);
    if (!s) continue;
    if (s->has && (!must || (s->flags & must))) return a->name;
    if (s->undef) return NULL;
  }
  return NULL;
}
/* See builtin_names.h. */
BownKind builtin_owner_kind(const char *owner) {
  if (!owner) return BOWN_NONE;
  if (is_kernel_module_name(owner)) return BOWN_KERNEL;
  int slot = builtin_core_class_slot(owner);
  if (slot == CORE_STRUCT || slot == CORE_DATA) return BOWN_STRUCT;
  return BOWN_OTHER;
}
/* Does CRuby's method tables hold class or module name, in a library the program has? */
int builtin_table_known(const char *name) {
  const BuiltinMethodTable *t = bmt_find(name);
  return t && (t->flags & bmt_loaded());
}
/* The i-th ancestor of builtin class or module cls in CRuby's lookup order (0: cls itself), counting only those a
   library the program has defines; NULL past the last, and for a name with no table. The walk of a mixin's `super`
   steps through these, asking each for the name it looks up (builtin_owns_instance_method). */
/* (a walk asks i = 0, 1, ... of one class: the step after the last one
   answered goes on from its ancestor, not from the first again, which made
   every walk quadratic in the ancestors) */
static struct { const BuiltinMethodTable *t; unsigned must; int i, k; } bmt_walk = { NULL, 0, -1, -1 };
const char *builtin_ancestor_at(const char *cls, int i) {
  const BuiltinMethodTable *t = bmt_find(cls);
  unsigned must = bmt_loaded();
  if (!t || !(t->flags & must)) return NULL;
  int k = 0, j = i;
  if (bmt_walk.t == t && bmt_walk.must == must && i > bmt_walk.i) k = bmt_walk.k + 1, j = i - bmt_walk.i - 1;
  const BuiltinMethodTable *const *ancs = bmt_anc_ptrs[t - BUILTIN_METHOD_TABLES];
  for (; k < t->nanc; k++) {
    const BuiltinMethodTable *a = ancs[k];
    if (!a || !((t->aflags[k] & must) && (a->flags & must))) continue;
    if (j-- == 0) {
      bmt_walk.t = t, bmt_walk.must = must, bmt_walk.i = i, bmt_walk.k = k;
      return t->ancestors[k];
    }
  }
  return NULL;
}
/* Does builtin class or module cls own instance method m itself, of any visibility, in a library the program has? */
int builtin_owns_instance_method(const char *cls, const char *m) {
  const BuiltinMethodTable *t = bmt_find(cls);
  unsigned must = bmt_loaded();
  if (!t || !m || !(t->flags & must)) return 0;
  const BmtMemSlot *s = bmt_mem_find(t, 0, m, sp_strhash(m));
  return s && s->has && (!must || (s->flags & must));
}
/* Does builtin class or module cls own public instance method m itself, in a library the program has? */
int builtin_owns_public_instance_method(const char *cls, const char *m) {
  const BuiltinMethodTable *t = bmt_find(cls);
  unsigned must = bmt_loaded();
  if (!t || !m || !(t->flags & must)) return 0;
  const BmtMemSlot *s = bmt_mem_find(t, 0, m, sp_strhash(m));
  return s && s->has && (s->flags & must) && (s->flags & BMT_PUBLIC);
}
/* does the builtin class with run-time id `id` (-105 for Hash), or a builtin class above it and below Object,
   answer m? A program's class under it (`class MyH < Hash`) answers m by that method before a top-level def */
int builtin_id_below_object_answers(int id, const char *m) {
  const BuiltinClass *r = builtin_class_by_id(id);
  return r && builtin_answers_ahead_of(r->name, m, "Object");
}
/* does the lookup from the builtin class with run-time id `id` (-116 for Object) find instance method m, of any
   visibility, in a library the program has: one a visibility word in a program class under it names
   (`private :puts`, Kernel's)? An undefine on the way (Complex#floor) ends the lookup with none */
int builtin_id_has_instance_method(int id, const char *m) {
  const BuiltinClass *r = builtin_class_by_id(id);
  const BuiltinMethodTable *t = r && m ? bmt_find(r->name) : NULL;
  unsigned must = bmt_loaded();
  return t && (t->flags & must) && bmt_ancestors_have(t, m, 0, must, 0, NULL, NULL) > 0;
}

/* See builtin_names.h. The ancestors are the tables' (the class's own methods' owners ahead of Object and the
   modules it includes). A class with no table, or a slot with no name, is unknown: below anything. */
int builtin_core_is_a(int k, int anc) {
  if (k == anc) return 1;
  const char *kn = core_class_name(k), *an = core_class_name(anc);
  const BuiltinMethodTable *t = kn ? bmt_find(kn) : NULL;
  if (!t || !an) return 1;
  const BuiltinMethodTable *at = bmt_find(an);
  const char *ac = (at && at->nanc > 0 && at->ancestors[0]) ? at->ancestors[0] : an;
  for (int i = 0; i < t->nanc; i++)
    if (!strcmp(t->ancestors[i], an) || !strcmp(t->ancestors[i], ac)) return 1;
  return 0;
}

int builtin_core_is_module(int core) {
  if (core == CORE_CLASS_REOPEN) return 1;
  const BuiltinClass *r = builtin_class_at(core);
  return r ? (r->flags & BC_MODULE) != 0 : 0;
}

static short core_parent_cache[CORE_N];
static short core_enclosing_cache[CORE_N];
static int core_hier_ready;

static void builtin_core_hier_init(void) {
  if (core_hier_ready) return;
  for (int k = 0; k < CORE_N; k++) {
    core_parent_cache[k] = -1;
    core_enclosing_cache[k] = -1;
    const char *kn = core_class_name(k);
    if (!kn) continue;
    /* Enclosing namespace from qualified builtin name (e.g. Enumerator::Lazy -> Enumerator). */
    const char *sep = NULL;
    for (const char *p = strstr(kn, "::"); p; p = strstr(p + 2, "::")) sep = p;
    if (sep && (size_t)(sep - kn) < 128) {
      char pref[128];
      size_t pl = (size_t)(sep - kn);
      memcpy(pref, kn, pl);
      pref[pl] = 0;
      int enc = builtin_core_class_slot(pref);
      if (enc >= 0) core_enclosing_cache[k] = (short)enc;
    }
    if (k == CORE_BASIC_OBJECT || builtin_core_is_module(k)) continue;
    const BuiltinMethodTable *t = bmt_find(kn);
    int saw_direct_class = 0;
    if (t) {
      for (int i = 1; i < t->nanc; i++) {
        const char *anm = t->ancestors[i];
        int anc = builtin_core_class_slot(anm);
        if (anc == k) continue;
        if (anc >= 0 && builtin_core_is_module(anc)) continue;
        if (anc < 0 && is_builtin_module_name(anm)) continue;
        /* First non-module ancestor is the direct superclass; do not skip past
           an unslotted direct class (e.g. Errno::EAGAIN) to a grandparent. */
        saw_direct_class = 1;
        if (anc >= 0) core_parent_cache[k] = (short)anc;
        break;
      }
    }
    if (core_parent_cache[k] < 0 && !saw_direct_class) {
      const BuiltinClass *r = builtin_class_at(k);
      if (r && (r->flags & BC_EXCEPTION)) core_parent_cache[k] = (short)(k == CORE_EXCEPTION ? CORE_OBJECT : CORE_STANDARDERROR);
      else core_parent_cache[k] = (short)(k == CORE_OBJECT ? CORE_BASIC_OBJECT : CORE_OBJECT);
    }
  }
  core_hier_ready = 1;
}

int builtin_core_parent(int core) {
  if (core < 0 || core >= CORE_N) return -1;
  builtin_core_hier_init();
  return core_parent_cache[core];
}

int builtin_core_enclosing(int core) {
  if (core < 0 || core >= CORE_N) return -1;
  builtin_core_hier_init();
  return core_enclosing_cache[core];
}

const char *builtin_enumerator_flag_field(const char *cls) {
  if (!cls) return NULL;
  if (strcmp(cls, "Enumerator::Chain") == 0) return "is_chain";
  if (strcmp(cls, "Enumerator::Product") == 0) return "is_product";
  if (strcmp(cls, "Enumerator::ArithmeticSequence") == 0) return "is_aseq";
  return NULL;
}

int is_forwardable_mod_name(const char *n) {
  return n && (strcmp(n, "Forwardable") == 0 || strcmp(n, "SingleForwardable") == 0);
}

int is_forwardable_reserved_name(const char *n) {
  return n && (strcmp(n, "__id__") == 0 || strcmp(n, "__send__") == 0);
}

static inline unsigned bi_pair_hash(const char *a, const char *b) {
  return sp_strhash(a) ^ (sp_strhash(b) * 2654435761u);
}

/* The builtins whose keyword hash is one more positional, from CRuby's own
   facts (builtin_arity.inc): BAK the instance methods, BALK a library's,
   with the library (io/console's IO#winsize), which hold where
   builtin_library_fact_holds says; BACK the class methods (fixed arity, no keywords) */
#define BAI(...)
#define BAM(...)
#define BAS(...)
#define BAC(...)
#define BAK(c,m) {c,m,NULL},
#define BACK(...)
#define BAKT(...)
#define BAP(...)
#define BAL(...)
#define BALC(...)
#define BALK(f,c,m) {c,m,f},
static const struct { const char *cls, *m, *feature; } sp_builtin_kwpos_tbl[] = {
#include "builtin_arity.inc"
  {NULL, NULL, NULL}
};
#undef BAK
#undef BACK
#undef BALK
#define BAK(...)
#define BALK(...)
#define BACK(c,m) {c,m},
static const struct { const char *cls; const char *m; } sp_builtin_cmeth_kwpos_tbl[] = {
#include "builtin_arity.inc"
  {NULL, NULL}
};
#undef BACK
#undef BAKT
#define BACK(...)
#define BAKT(c,m,k,cside,max) {c,m,k,cside,max},
/* BAKT: the methods that take one keyword and pass a hash with any other
   key on as one more positional (Kernel.raise, Kernel.fail and Fiber#raise,
   cause:), with their most positionals */
static const struct { const char *cls, *m, *key; int cside, max; } sp_builtin_kw_taken_tbl[] = {
#include "builtin_arity.inc"
  {NULL, NULL, NULL, 0, 0}
};
#undef BAKT
#undef BAI
#undef BAM
#undef BAS
#undef BAC
#undef BAK
#undef BACK
#undef BAL
#undef BALC
#undef BALK
#undef BAP

/* O(1) hash indices over sp_builtin_kwpos_tbl, sp_builtin_cmeth_kwpos_tbl and
   sp_builtin_kw_taken_tbl, built once on first lookup. */
static int *bi_kwpos_ht = NULL;
static unsigned bi_kwpos_mask = 0;
static SpStrSet bi_kwpos_core_mset;
static SpStrIntMap bi_kwpos_lib_by_m;
static int *bi_kwpos_lib_next = NULL;
static int *bi_cmeth_kwpos_ht = NULL;
static unsigned bi_cmeth_kwpos_mask = 0;
static SpStrSet bi_cmeth_kwpos_mset;
static SpStrIntMap bi_kwt_by_m;
static int *bi_kwt_next = NULL;
static int bi_kw_ready = 0;

static void bi_kw_init(void) {
  if (bi_kw_ready) return;
  size_t n = 0;
  while (sp_builtin_kwpos_tbl[n].cls) n++;
  if (n > 0) {
    size_t cap = 16; while (cap < n * 4) cap <<= 1;
    bi_kwpos_ht = sp_xmalloc(cap * sizeof(int));
    memset(bi_kwpos_ht, -1, cap * sizeof(int));
    bi_kwpos_mask = (unsigned)(cap - 1);
    bi_kwpos_lib_next = sp_xmalloc(n * sizeof(int));
    for (size_t i = 0; i < n; i++) {
      const char *k = sp_builtin_kwpos_tbl[i].cls, *m = sp_builtin_kwpos_tbl[i].m;
      unsigned h = bi_pair_hash(k, m) & bi_kwpos_mask;
      while (bi_kwpos_ht[h] >= 0) h = (h + 1) & bi_kwpos_mask;
      bi_kwpos_ht[h] = (int)i;
      if (!sp_builtin_kwpos_tbl[i].feature)
        sp_strset_add_ref(&bi_kwpos_core_mset, m, (int)cap);
    }
    for (int i = (int)n - 1; i >= 0; i--) {
      bi_kwpos_lib_next[i] = -1;
      if (sp_builtin_kwpos_tbl[i].feature) {
        const char *m = sp_builtin_kwpos_tbl[i].m;
        bi_kwpos_lib_next[i] = sp_strint_get(&bi_kwpos_lib_by_m, m, -1);
        sp_strint_put_ref(&bi_kwpos_lib_by_m, m, i, 64);
      }
    }
  }
  size_t nc = 0;
  while (sp_builtin_cmeth_kwpos_tbl[nc].cls) nc++;
  if (nc > 0) {
    size_t cap = 16; while (cap < nc * 4) cap <<= 1;
    bi_cmeth_kwpos_ht = sp_xmalloc(cap * sizeof(int));
    memset(bi_cmeth_kwpos_ht, -1, cap * sizeof(int));
    bi_cmeth_kwpos_mask = (unsigned)(cap - 1);
    for (size_t i = 0; i < nc; i++) {
      const char *k = sp_builtin_cmeth_kwpos_tbl[i].cls, *m = sp_builtin_cmeth_kwpos_tbl[i].m;
      unsigned h = bi_pair_hash(k, m) & bi_cmeth_kwpos_mask;
      while (bi_cmeth_kwpos_ht[h] >= 0) {
        int j = bi_cmeth_kwpos_ht[h];
        if (sp_streq(sp_builtin_cmeth_kwpos_tbl[j].cls, k) && sp_streq(sp_builtin_cmeth_kwpos_tbl[j].m, m)) break;
        h = (h + 1) & bi_cmeth_kwpos_mask;
      }
      if (bi_cmeth_kwpos_ht[h] < 0) bi_cmeth_kwpos_ht[h] = (int)i;
      sp_strset_add_ref(&bi_cmeth_kwpos_mset, m, (int)cap);
    }
  }
  size_t nt = 0;
  while (sp_builtin_kw_taken_tbl[nt].cls) nt++;
  if (nt > 0) {
    bi_kwt_next = sp_xmalloc(nt * sizeof(int));
    for (int i = (int)nt - 1; i >= 0; i--) {
      const char *m = sp_builtin_kw_taken_tbl[i].m;
      bi_kwt_next[i] = sp_strint_get(&bi_kwt_by_m, m, -1);
      sp_strint_put_ref(&bi_kwt_by_m, m, i, 16);
    }
  }
  bi_kw_ready = 1;
}

/* See builtin_names.h. */
int builtin_library_fact_holds(const char *feature) {
  return !feature || sp_feature_required(feature);
}
/* See builtin_names.h. */
const char *builtin_kw_taken(const char *cls, const char *name, int cside) {
  if (!cls || !name) return NULL;
  if (!bi_kw_ready) bi_kw_init();
  for (int i = sp_strint_get(&bi_kwt_by_m, name, -1); i >= 0; i = bi_kwt_next[i])
    if (sp_builtin_kw_taken_tbl[i].cside == cside && sp_streq(sp_builtin_kw_taken_tbl[i].cls, cls))
      return sp_builtin_kw_taken_tbl[i].key;
  return NULL;
}
/* See builtin_names.h. */
const char *builtin_name_kw_taken(const char *name, int npos) {
  if (!name) return NULL;
  if (!bi_kw_ready) bi_kw_init();
  const char *key = NULL;
  int at_max = 0;
  for (int i = sp_strint_get(&bi_kwt_by_m, name, -1); i >= 0; i = bi_kwt_next[i]) {
    if (key && !sp_streq(key, sp_builtin_kw_taken_tbl[i].key)) return NULL;
    key = sp_builtin_kw_taken_tbl[i].key;
    if (npos >= sp_builtin_kw_taken_tbl[i].max) at_max = 1;
  }
  return at_max ? key : NULL;
}
/* See builtin_names.h. The facts' BAKT first; then the instance side: a
   fixed Method#arity, or a fixed accepted count where the class has no
   Method#arity row and some class has a fixed one, or the facts' BAK; the
   class side: cls's own class-side rows (bop_class_keywords), else the
   facts' BACK (BasicSocket.for_fd). */
int builtin_kw_positional(const char *cls, const char *name, int cside) {
  if (!cls || !name) return -1;
  if (builtin_kw_taken(cls, name, cside)) return 2;
  if (!bi_kw_ready) bi_kw_init();
  if (cside) {
    int kw = bop_class_keywords(cls, name);
    if (kw >= 0) return !kw;
    if (bi_cmeth_kwpos_ht) {
      unsigned h = bi_pair_hash(cls, name) & bi_cmeth_kwpos_mask;
      for (int i; (i = bi_cmeth_kwpos_ht[h]) >= 0; h = (h + 1) & bi_cmeth_kwpos_mask)
        if (sp_streq(sp_builtin_cmeth_kwpos_tbl[i].cls, cls) && sp_streq(sp_builtin_cmeth_kwpos_tbl[i].m, name))
          return 1;
    }
    return -1;
  }
  int fa, min, max;
  const char *lo, *hi;
  if (builtin_method_arity(cls, name, &fa)) { if (fa >= 0) return 1; }
  else if (builtin_method_fixed_any(name) && builtin_class_arity_spec(cls, name, &min, &max, &lo, &hi) && min == max)
    return 1;
  if (bi_kwpos_ht) {
    unsigned h = bi_pair_hash(cls, name) & bi_kwpos_mask;
    for (int i; (i = bi_kwpos_ht[h]) >= 0; h = (h + 1) & bi_kwpos_mask)
      if (sp_streq(sp_builtin_kwpos_tbl[i].cls, cls) && sp_streq(sp_builtin_kwpos_tbl[i].m, name) &&
          builtin_library_fact_holds(sp_builtin_kwpos_tbl[i].feature))
        return 1;
  }
  return -1;
}
/* See builtin_names.h. */
int builtin_name_kwless(const char *name) {
  if (!name) return 0;
  if (bop_name_kwless(name) || bop_class_name_kwless(name) || builtin_method_fixed_any(name)) return 1;
  if (!bi_kw_ready) bi_kw_init();
  if (sp_strset_has(&bi_kwpos_core_mset, name) || sp_strset_has(&bi_cmeth_kwpos_mset, name)) return 1;
  for (int i = sp_strint_get(&bi_kwpos_lib_by_m, name, -1); i >= 0; i = bi_kwpos_lib_next[i])
    if (builtin_library_fact_holds(sp_builtin_kwpos_tbl[i].feature)) return 1;
  return 0;
}

/* The names CRuby's own facts give Object, BasicObject, Kernel, Module and
   Class (builtin_arity.inc), sorted once per self kind for
   builtin_self_method_known */
#define BAI(c,m,...) {c,m},
#define BAM(c,m,a) {c,m},
#define BAS(c,m,...) {c,m},
#define BAC(...)
#define BAK(...)
#define BACK(...)
#define BAKT(...)
#define BAP(...)
#define BAL(...)
#define BALC(...)
#define BALK(...)
static const struct { const char *cls, *m; } self_fact_rows[] = {
#include "builtin_arity.inc"
};
#undef BAI
#undef BAM
#undef BAS
#undef BAC
#undef BAK
#undef BACK
#undef BAKT
#undef BAL
#undef BALC
#undef BALK
#undef BAP

/* O(1) hash tables over self_fact_rows (every (class, name) pair in
   builtin_arity.inc: BAI, BAM, BAS), built once on first lookup. */
static int *bi_names_ht = NULL;
static unsigned bi_names_mask = 0;
static SpStrSet bi_mname_set, bi_below_set, bi_cls_set;
static int bi_names_ready = 0;

static void bi_names_init(void) {
  if (bi_names_ready) return;
  size_t n = sizeof self_fact_rows / sizeof self_fact_rows[0];
  size_t cap = 16; while (cap < n * 4) cap <<= 1;
  bi_names_ht = sp_xmalloc(cap * sizeof(int));
  memset(bi_names_ht, -1, cap * sizeof(int));
  bi_names_mask = (unsigned)(cap - 1);
  for (size_t i = 0; i < n; i++) {
    const char *k = self_fact_rows[i].cls, *m = self_fact_rows[i].m;
    unsigned h = bi_pair_hash(k, m) & bi_names_mask;
    while (bi_names_ht[h] >= 0) {
      int j = bi_names_ht[h];
      if (sp_streq(self_fact_rows[j].cls, k) && sp_streq(self_fact_rows[j].m, m)) break;
      h = (h + 1) & bi_names_mask;
    }
    if (bi_names_ht[h] < 0) bi_names_ht[h] = (int)i;
    sp_strset_add_ref(&bi_mname_set, m, (int)cap);
    sp_strset_add_ref(&bi_cls_set, k, 256);
    if (!sp_streq(k, "Object") && !sp_streq(k, "Kernel") && !sp_streq(k, "BasicObject"))
      sp_strset_add_ref(&bi_below_set, m, (int)cap);
  }
  bi_names_ready = 1;
}

int builtin_instance_method_known(const char *cls, const char *m) {
  if (!cls || !m) return 0;
  if (!bi_names_ready) bi_names_init();
  unsigned h = bi_pair_hash(cls, m) & bi_names_mask;
  for (int i; (i = bi_names_ht[h]) >= 0; h = (h + 1) & bi_names_mask)
    if (sp_streq(self_fact_rows[i].cls, cls) && sp_streq(self_fact_rows[i].m, m)) return 1;
  return 0;
}
/* Does any builtin class have an instance method of this name? */
int builtin_instance_name_known(const char *m) {
  if (!m) return 0;
  if (!bi_names_ready) bi_names_init();
  return sp_strset_has(&bi_mname_set, m);
}
/* does a builtin class below Object (Integer, String, Array, ...) answer m?
   A lookup reaches its method before a top-level def, which is Object's */
int builtin_name_below_object(const char *m) {
  if (!m) return 0;
  if (!bi_names_ready) bi_names_init();
  return sp_strset_has(&bi_below_set, m);
}

/* Method#parameters of the builtins, by the class or module that defines
   each (BAP: CRuby's instance_method(m).parameters) */
#define BAI(...)
#define BAM(...)
#define BAS(...)
#define BAC(...)
#define BAK(...)
#define BACK(...)
#define BAKT(...)
#define BAL(...)
#define BALC(...)
#define BALK(...)
#define BAP(c,m,p,cside) {c,m,p,cside},
static const struct { const char *owner, *m, *params; int cside; } sp_builtin_params_tbl[] = {
#include "builtin_arity.inc"
  {NULL, NULL, NULL, 0}
};
#undef BAI
#undef BAM
#undef BAS
#undef BAC
#undef BAK
#undef BACK
#undef BAKT
#undef BAL
#undef BALC
#undef BALK
#undef BAP

static int *bi_params_ht = NULL;
static unsigned bi_params_mask = 0;
static int bi_params_ready = 0;

static void bi_params_init(void) {
  if (bi_params_ready) return;
  size_t n = 0;
  while (sp_builtin_params_tbl[n].owner) n++;
  if (n > 0) {
    size_t cap = 16; while (cap < n * 4) cap <<= 1;
    bi_params_ht = sp_xmalloc(cap * sizeof(int));
    memset(bi_params_ht, -1, cap * sizeof(int));
    bi_params_mask = (unsigned)(cap - 1);
    for (size_t i = 0; i < n; i++) {
      const char *o = sp_builtin_params_tbl[i].owner, *m = sp_builtin_params_tbl[i].m;
      unsigned h = bi_pair_hash(o, m) & bi_params_mask;
      while (bi_params_ht[h] >= 0) {
        int j = bi_params_ht[h];
        if (sp_streq(sp_builtin_params_tbl[j].owner, o) && sp_streq(sp_builtin_params_tbl[j].m, m)) break;
        h = (h + 1) & bi_params_mask;
      }
      if (bi_params_ht[h] < 0) bi_params_ht[h] = (int)i;
    }
  }
  bi_params_ready = 1;
}

/* The parameters CRuby lists for owner's instance method m, as
   sp_BoundMethod.params carries them ("kind[:name]" entries separated by
   spaces); NULL where the facts have none. *in_c (when given) is set to
   whether CRuby writes the method in C. */
const char *builtin_method_params(const char *owner, const char *m, int *in_c) {
  if (!owner || !m) return NULL;
  if (!bi_params_ready) bi_params_init();
  if (!bi_params_ht) return NULL;
  unsigned h = bi_pair_hash(owner, m) & bi_params_mask;
  for (int i; (i = bi_params_ht[h]) >= 0; h = (h + 1) & bi_params_mask)
    if (sp_streq(sp_builtin_params_tbl[i].owner, owner) && sp_streq(sp_builtin_params_tbl[i].m, m)) {
      if (in_c) *in_c = sp_builtin_params_tbl[i].cside;
      return sp_builtin_params_tbl[i].params;
    }
  return NULL;
}
/* See builtin_names.h: a "key" or "keyrest" entry among the parameters; a method the facts do not list takes none known. */
int builtin_method_takes_keywords(const char *owner, const char *m) {
  const char *ps = builtin_method_params(owner, m, NULL);
  for (const char *e = ps; e && *e; e = strchr(e, ' ') ? strchr(e, ' ') + 1 : NULL)
    if (!strncmp(e, "key", 3)) return 1;   /* (key:name, keyrest:name) */
  return 0;
}
/* See builtin_names.h. */
int builtin_method_hands_keywords(const char *owner, const char *m) {
  return builtin_method_takes_keywords(owner, m) || is_send_family(m);
}
/* See builtin_names.h. */
int builtin_method_plain_params(const char *owner, const char *m, int *req, int *rest) {
  const char *ps = builtin_method_params(owner, m, NULL);
  if (!ps) return 0;
  *req = *rest = 0;
  for (const char *e = ps; *e; e = strchr(e, ' ') ? strchr(e, ' ') + 1 : "") {
    if (!strncmp(e, "req", 3) && (e[3] == ' ' || e[3] == ':' || !e[3])) ++*req;
    else if (!strncmp(e, "rest", 4) && (e[4] == ' ' || e[4] == ':' || !e[4]) && !*rest) *rest = 1;
    else return 0;
  }
  return 1;
}

/* Method#arity and accepted positional counts projected from builtin_arity.inc. */
#define BAK(...)
#define BACK(...)
#define BAKT(...)
#define BAP(...)
#define BAL(...)
#define BALC(...)
#define BALK(...)
#define BAI(c,m,a,...) {c,m,a},
#define BAM(c,m,a) {c,m,a},
#define BAS(...)
#define BAC(...)
static const struct { const char *cls; const char *m; int a; } sp_builtin_arity_tbl[] = {
#include "builtin_arity.inc"
  {NULL, NULL, 0}
};
#undef BAI
#undef BAM
#undef BAS
#undef BAC
#define BAI(c,m,a,...) {c,m,__VA_ARGS__,BU_UNPROVED,0,NULL,NULL},
#define BAM(...)
#define BAS(...) {__VA_ARGS__,BU_UNPROVED,0,NULL,NULL},
#define BAC(...)
static const SpAritySpec
sp_builtin_arity_spec_tbl[] = {
#include "builtin_arity.inc"
  {NULL, NULL, 0, 0, NULL, NULL, 0, 0, NULL, NULL, BU_UNPROVED, 0, NULL, NULL}
};
#undef BAI
#undef BAM
#undef BAS
#undef BAC
#undef BAL
#undef BALC
#undef BALK
#define BAI(...)
#define BAM(...)
#define BAS(...)
#define BAC(...)
#define BAL(f, ...) {__VA_ARGS__, BU_UNPROVED, 0, NULL, f},
#define BALC(...)
#define BALK(...)
static const SpAritySpec
sp_builtin_lib_arity_spec_tbl[] = {
#include "builtin_arity.inc"
  {NULL, NULL, 0, 0, NULL, NULL, 0, 0, NULL, NULL, BU_UNPROVED, 0, NULL, NULL}
};
#undef BAL
#undef BALC
#undef BALK
#define BAL(...)
#define BALC(f, ...) {__VA_ARGS__, f},
#define BALK(...)
static const SpAritySpec
sp_builtin_lib_cmeth_arity_spec_tbl[] = {
#include "builtin_arity.inc"
  {NULL, NULL, 0, 0, NULL, NULL, 0, 0, NULL, NULL, BU_UNPROVED, 0, NULL, NULL}
};
#undef BAL
#undef BALC
#undef BAC
#define BAL(...)
#define BALC(...)
#define BAC(...) {__VA_ARGS__,NULL},
static const SpAritySpec
sp_builtin_cmeth_arity_spec_tbl[] = {
#include "builtin_arity.inc"
  {NULL, NULL, 0, 0, NULL, NULL, 0, 0, NULL, NULL, BU_UNPROVED, 0, NULL, NULL}
};
#undef BAI
#undef BAM
#undef BAS
#undef BAC
#undef BAK
#undef BACK
#undef BAKT
#undef BAL
#undef BALC
#undef BALK
#undef BAP

/* O(1) hash tables over sp_builtin_arity_tbl, built once on first lookup. */
static int *bi_arity_ht = NULL;
static unsigned bi_arity_mask = 0;
static SpStrSet bi_amname_set, bi_afixed_set;
static SpStrIntMap bi_arity_by_cls, bi_arity_by_m;
static int *bi_arity_cls_next = NULL;
static int *bi_arity_m_next = NULL;
static int bi_arity_ready = 0;

static void bi_arity_init(void) {
  if (bi_arity_ready) return;
  size_t n = 0;
  while (sp_builtin_arity_tbl[n].cls) n++;
  if (n > 0) {
    size_t cap = 16; while (cap < n * 4) cap <<= 1;
    bi_arity_ht = sp_xmalloc(cap * sizeof(int));
    memset(bi_arity_ht, -1, cap * sizeof(int));
    bi_arity_mask = (unsigned)(cap - 1);
    bi_arity_cls_next = sp_xmalloc(n * sizeof(int));
    bi_arity_m_next = sp_xmalloc(n * sizeof(int));
    for (size_t i = 0; i < n; i++) {
      const char *k = sp_builtin_arity_tbl[i].cls, *m = sp_builtin_arity_tbl[i].m;
      if (!m) continue;
      unsigned h = bi_pair_hash(k, m) & bi_arity_mask;
      while (bi_arity_ht[h] >= 0) {
        int j = bi_arity_ht[h];
        if (sp_streq(sp_builtin_arity_tbl[j].cls, k) && sp_streq(sp_builtin_arity_tbl[j].m, m)) break;
        h = (h + 1) & bi_arity_mask;
      }
      if (bi_arity_ht[h] < 0) bi_arity_ht[h] = (int)i;
      sp_strset_add_ref(&bi_amname_set, m, (int)cap);
      if (sp_builtin_arity_tbl[i].a >= 0)
        sp_strset_add_ref(&bi_afixed_set, m, (int)cap);
    }
    for (int i = (int)n - 1; i >= 0; i--) {
      const char *k = sp_builtin_arity_tbl[i].cls, *m = sp_builtin_arity_tbl[i].m;
      bi_arity_cls_next[i] = sp_strint_get(&bi_arity_by_cls, k, -1);
      sp_strint_put_ref(&bi_arity_by_cls, k, i, 128);
      if (m) {
        bi_arity_m_next[i] = sp_strint_get(&bi_arity_by_m, m, -1);
        sp_strint_put_ref(&bi_arity_by_m, m, i, cap);
      } else {
        bi_arity_m_next[i] = -1;
      }
    }
  }
  bi_arity_ready = 1;
}

int builtin_method_arity(const char *cls, const char *m, int *out) {
  if (!cls) return 0;
  if (!bi_arity_ready) bi_arity_init();
  if (!m) {
    int i = sp_strint_get(&bi_arity_by_cls, cls, -1);
    if (i >= 0) { *out = sp_builtin_arity_tbl[i].a; return 1; }
    return 0;
  }
  if (!bi_arity_ht) return 0;
  unsigned h = bi_pair_hash(cls, m) & bi_arity_mask;
  for (int i; (i = bi_arity_ht[h]) >= 0; h = (h + 1) & bi_arity_mask)
    if (sp_streq(sp_builtin_arity_tbl[i].cls, cls) && sp_streq(sp_builtin_arity_tbl[i].m, m))
      { *out = sp_builtin_arity_tbl[i].a; return 1; }
  return 0;
}
int builtin_method_known(const char *cls, const char *m) {
  int a;
  return builtin_method_arity(cls, m, &a);
}
/* Does any builtin class have a method `m`? */
int builtin_method_known_any(const char *m) {
  if (!m) return 0;
  if (!bi_arity_ready) bi_arity_init();
  return sp_strset_has(&bi_amname_set, m);
}
/* ...of a fixed Method#arity? */
int builtin_method_fixed_any(const char *m) {
  if (!m) return 0;
  if (!bi_arity_ready) bi_arity_init();
  return sp_strset_has(&bi_afixed_set, m);
}

/* O(1) hash indices over the instance, class, and library SpAritySpec tables,
   built once on first lookup. */
static int *bi_ispec_ht = NULL;
static unsigned bi_ispec_mask = 0;
static SpStrIntMap bi_ispec_by_cls, bi_ispec_by_m;
static int *bi_ispec_cls_next = NULL;
static int *bi_ispec_m_next = NULL;
static int *bi_lib_ispec_ht = NULL;
static unsigned bi_lib_ispec_mask = 0;
static int *bi_cspec_ht = NULL;
static unsigned bi_cspec_mask = 0;
static SpStrSet bi_cspec_mset, bi_cspec_all_mset;
static SpStrIntMap bi_cspec_by_cls, bi_cspec_by_m;
static int *bi_cspec_cls_next = NULL;
static int *bi_cspec_m_next = NULL;
static int *bi_lib_cspec_ht = NULL;
static unsigned bi_lib_cspec_mask = 0;
static int bi_spec_ready = 0;

static void bi_spec_init(void) {
  if (bi_spec_ready) return;
  size_t ni = 0;
  while (sp_builtin_arity_spec_tbl[ni].cls) ni++;
  if (ni > 0) {
    size_t cap = 16; while (cap < ni * 4) cap <<= 1;
    bi_ispec_ht = sp_xmalloc(cap * sizeof(int));
    memset(bi_ispec_ht, -1, cap * sizeof(int));
    bi_ispec_mask = (unsigned)(cap - 1);
    bi_ispec_cls_next = sp_xmalloc(ni * sizeof(int));
    bi_ispec_m_next = sp_xmalloc(ni * sizeof(int));
    for (size_t i = 0; i < ni; i++) {
      const char *k = sp_builtin_arity_spec_tbl[i].cls, *m = sp_builtin_arity_spec_tbl[i].m;
      if (!m) continue;
      unsigned h = bi_pair_hash(k, m) & bi_ispec_mask;
      while (bi_ispec_ht[h] >= 0) {
        int j = bi_ispec_ht[h];
        if (sp_streq(sp_builtin_arity_spec_tbl[j].cls, k) && sp_streq(sp_builtin_arity_spec_tbl[j].m, m)) break;
        h = (h + 1) & bi_ispec_mask;
      }
      if (bi_ispec_ht[h] < 0) bi_ispec_ht[h] = (int)i;
    }
    for (int i = (int)ni - 1; i >= 0; i--) {
      const char *k = sp_builtin_arity_spec_tbl[i].cls, *m = sp_builtin_arity_spec_tbl[i].m;
      bi_ispec_cls_next[i] = sp_strint_get(&bi_ispec_by_cls, k, -1);
      sp_strint_put_ref(&bi_ispec_by_cls, k, i, 256);
      if (m) {
        bi_ispec_m_next[i] = sp_strint_get(&bi_ispec_by_m, m, -1);
        sp_strint_put_ref(&bi_ispec_by_m, m, i, cap);
      } else {
        bi_ispec_m_next[i] = -1;
      }
    }
  }
  size_t nli = 0;
  while (sp_builtin_lib_arity_spec_tbl[nli].cls) nli++;
  if (nli > 0) {
    size_t cap = 16; while (cap < nli * 4) cap <<= 1;
    bi_lib_ispec_ht = sp_xmalloc(cap * sizeof(int));
    memset(bi_lib_ispec_ht, -1, cap * sizeof(int));
    bi_lib_ispec_mask = (unsigned)(cap - 1);
    for (size_t i = 0; i < nli; i++) {
      const char *k = sp_builtin_lib_arity_spec_tbl[i].cls, *m = sp_builtin_lib_arity_spec_tbl[i].m;
      if (!m) continue;
      unsigned h = bi_pair_hash(k, m) & bi_lib_ispec_mask;
      while (bi_lib_ispec_ht[h] >= 0) h = (h + 1) & bi_lib_ispec_mask;
      bi_lib_ispec_ht[h] = (int)i;
    }
  }
  size_t nc = 0;
  while (sp_builtin_cmeth_arity_spec_tbl[nc].cls) nc++;
  if (nc > 0) {
    size_t cap = 16; while (cap < nc * 4) cap <<= 1;
    bi_cspec_ht = sp_xmalloc(cap * sizeof(int));
    memset(bi_cspec_ht, -1, cap * sizeof(int));
    bi_cspec_mask = (unsigned)(cap - 1);
    bi_cspec_cls_next = sp_xmalloc(nc * sizeof(int));
    bi_cspec_m_next = sp_xmalloc(nc * sizeof(int));
    for (size_t i = 0; i < nc; i++) {
      const char *k = sp_builtin_cmeth_arity_spec_tbl[i].cls, *m = sp_builtin_cmeth_arity_spec_tbl[i].m;
      if (!m) continue;
      unsigned h = bi_pair_hash(k, m) & bi_cspec_mask;
      while (bi_cspec_ht[h] >= 0) {
        int j = bi_cspec_ht[h];
        if (sp_streq(sp_builtin_cmeth_arity_spec_tbl[j].cls, k) && sp_streq(sp_builtin_cmeth_arity_spec_tbl[j].m, m)) break;
        h = (h + 1) & bi_cspec_mask;
      }
      if (bi_cspec_ht[h] < 0) bi_cspec_ht[h] = (int)i;
      if (sp_builtin_cmeth_arity_spec_tbl[i].min == SP_ARITY_BLOCK_ONLY) continue;
      sp_strset_add_ref(&bi_cspec_mset, m, (int)cap);
      sp_strset_add_ref(&bi_cspec_all_mset, m, (int)cap);
    }
    for (int i = (int)nc - 1; i >= 0; i--) {
      const char *k = sp_builtin_cmeth_arity_spec_tbl[i].cls, *m = sp_builtin_cmeth_arity_spec_tbl[i].m;
      if (sp_builtin_cmeth_arity_spec_tbl[i].min == SP_ARITY_BLOCK_ONLY) { bi_cspec_cls_next[i] = bi_cspec_m_next[i] = -1; continue; }
      bi_cspec_cls_next[i] = sp_strint_get(&bi_cspec_by_cls, k, -1);
      sp_strint_put_ref(&bi_cspec_by_cls, k, i, 256);
      if (m) {
        bi_cspec_m_next[i] = sp_strint_get(&bi_cspec_by_m, m, -1);
        sp_strint_put_ref(&bi_cspec_by_m, m, i, cap);
      } else {
        bi_cspec_m_next[i] = -1;
      }
    }
  }
  size_t nlc = 0;
  while (sp_builtin_lib_cmeth_arity_spec_tbl[nlc].cls) nlc++;
  if (nlc > 0) {
    size_t cap = 16; while (cap < nlc * 4) cap <<= 1;
    bi_lib_cspec_ht = sp_xmalloc(cap * sizeof(int));
    memset(bi_lib_cspec_ht, -1, cap * sizeof(int));
    bi_lib_cspec_mask = (unsigned)(cap - 1);
    for (size_t i = 0; i < nlc; i++) {
      const char *k = sp_builtin_lib_cmeth_arity_spec_tbl[i].cls, *m = sp_builtin_lib_cmeth_arity_spec_tbl[i].m;
      if (!m) continue;
      unsigned h = bi_pair_hash(k, m) & bi_lib_cspec_mask;
      while (bi_lib_cspec_ht[h] >= 0) h = (h + 1) & bi_lib_cspec_mask;
      bi_lib_cspec_ht[h] = (int)i;
      sp_strset_add_ref(&bi_cspec_all_mset, m, 256);
    }
  }
  bi_spec_ready = 1;
}

static const SpAritySpec *bi_ispec_core(const char *cls, const char *m) {
  if (!cls || !m) return NULL;
  if (!bi_spec_ready) bi_spec_init();
  if (!bi_ispec_ht) return NULL;
  unsigned h = bi_pair_hash(cls, m) & bi_ispec_mask;
  for (int i; (i = bi_ispec_ht[h]) >= 0; h = (h + 1) & bi_ispec_mask)
    if (sp_streq(sp_builtin_arity_spec_tbl[i].cls, cls) && sp_streq(sp_builtin_arity_spec_tbl[i].m, m))
      return &sp_builtin_arity_spec_tbl[i];
  return NULL;
}

/* The class-side row of cls.m, one of the block use only (SP_ARITY_BLOCK_ONLY) too */
static const SpAritySpec *bi_cspec_row(const char *cls, const char *m) {
  if (!cls || !m) return NULL;
  if (!bi_spec_ready) bi_spec_init();
  if (!bi_cspec_ht) return NULL;
  unsigned h = bi_pair_hash(cls, m) & bi_cspec_mask;
  for (int i; (i = bi_cspec_ht[h]) >= 0; h = (h + 1) & bi_cspec_mask)
    if (sp_streq(sp_builtin_cmeth_arity_spec_tbl[i].cls, cls) && sp_streq(sp_builtin_cmeth_arity_spec_tbl[i].m, m))
      return &sp_builtin_cmeth_arity_spec_tbl[i];
  return NULL;
}
static const SpAritySpec *bi_cspec_core(const char *cls, const char *m) {
  const SpAritySpec *r = bi_cspec_row(cls, m);
  return r && r->min != SP_ARITY_BLOCK_ONLY ? r : NULL;
}

/* The row of one spec table (cside: 0 instance, 1 class/module) for (cls, name);
   takes in the rows of the libraries the program requires
   (builtin_library_fact_holds), or of every library when every_lib (the
   --check-bop-arity check, which has no program). */
const SpAritySpec *builtin_arity_spec_find(const char *cls, const char *name, int cside, int every_lib) {
  if (!cls || !name) return NULL;
  if (!bi_spec_ready) bi_spec_init();
  const SpAritySpec *r = cside ? bi_cspec_core(cls, name) : bi_ispec_core(cls, name);
  if (r) return r;
  const SpAritySpec *lib = cside ? sp_builtin_lib_cmeth_arity_spec_tbl : sp_builtin_lib_arity_spec_tbl;
  const int *ht = cside ? bi_lib_cspec_ht : bi_lib_ispec_ht;
  unsigned mask = cside ? bi_lib_cspec_mask : bi_lib_ispec_mask;
  if (!ht) return NULL;
  unsigned h = bi_pair_hash(cls, name) & mask;
  for (int i; (i = ht[h]) >= 0; h = (h + 1) & mask)
    if (sp_streq(lib[i].cls, cls) && sp_streq(lib[i].m, name) &&
        (every_lib || builtin_library_fact_holds(lib[i].feature)))
      return &lib[i];
  return NULL;
}

/* That row read for the bare or the block-carrying call. Answers whether
   the table has the row; exp receives CRuby's wording when argc falls
   outside the accepted counts. */
int builtin_arity_spec_row(const char *cls, const char *name, int cside,
                           int with_block, int argc, char *exp, size_t n) {
  const SpAritySpec *r = builtin_arity_spec_find(cls, name, cside, 0);
  if (!r) return 0;
  int mn = with_block ? r->blk_min : r->min;
  int mx = with_block ? r->blk_max : r->max;
  const char *lo = with_block ? r->blk_lo_exp : r->lo_exp;
  const char *hi = with_block ? r->blk_hi_exp : r->hi_exp;
  if (mn >= 0 && argc < mn && lo) snprintf(exp, n, "%s", lo);
  else if (mx >= 0 && argc > mx && hi) snprintf(exp, n, "%s", hi);
  return 1;
}

/* Method#arity of a Numeric method that Integer and Float inherit (abs2,
   quo, +@, step): the Method#arity rows are each class's own methods, so
   these have only the counts the class accepts. One count is the arity, a
   range -(min + 1), as CRuby gives a method with optional parameters. The
   two classes agree on every name both have. */
int builtin_numeric_arity(const char *m, int *out) {
  if (!builtin_numeric_owns("Integer", m)) return 0;
  /* clone and dup have no row for either class: clone takes only the
     keyword `freeze:`, so CRuby gives it -1, and dup takes nothing */
  if (is_object_copy(m)) { *out = sp_streq(m, "clone") ? -1 : 0; return 1; }
  const SpAritySpec *ri = bi_ispec_core("Integer", m), *rf = bi_ispec_core("Float", m);
  const SpAritySpec *r = NULL;
  if (ri && ri->min >= 0) r = ri;
  if (rf && rf->min >= 0 && (!r || rf < r)) r = rf;
  if (r) {
    *out = r->max == r->min ? r->min : -(r->min + 1);
    return 1;
  }
  return 0;
}
/* CRuby's accepted positional counts for cls#m without a block, and its
   "expected" texts for a call below and above them (NULL where no count
   is too few): 1 when the table proves them, 0 for a name it does not
   have or an unbounded maximum (*max -1). */
int builtin_class_arity_spec(const char *cls, const char *m, int *min, int *max,
                             const char **lo_exp, const char **hi_exp) {
  const SpAritySpec *r = bi_ispec_core(cls, m);
  if (!r || r->min < 0) return 0;
  *min = r->min; *max = r->max; *lo_exp = r->lo_exp; *hi_exp = r->hi_exp;
  return r->max >= 0;
}
/* Does cls's builtin `m`, called with no block, answer its Enumerator before
   it counts its arguments (RETURN_SIZED_ENUMERATOR ahead of rb_check_arity),
   so a count it does not take raises only when the Enumerator is walked? */
int builtin_counts_when_walked(const char *cls, const char *m) {
  return cls && m && sp_streq(cls, "Array") && sp_streq(m, "permutation");
}
/* Does every one of Array, Hash, String and Range that has a method `m`
   take at most cap arguments, with a block and without, and some one of
   them have it? (desugar_builtin_splat_forward spreads a splat into those
   counts once the receiver is typed.) */
int builtin_splat_forward_bounded(const char *m, int cap) {
  static const char *const cls[] = { "Array", "Hash", "String", "Range", NULL };
  if (!m) return 0;
  int found = 0;
  for (int k = 0; cls[k]; k++) {
    const SpAritySpec *r = bi_ispec_core(cls[k], m);
    if (!r) continue;
    if (r->min < 0 || r->max < 0 || r->max > cap || !r->hi_exp ||
        r->blk_min < 0 || r->blk_max < 0 || r->blk_max > cap || !r->blk_hi_exp) return 0;
    found = 1;
  }
  return found;
}
/* Has cls a row for m whose blockless counts the probe could not prove? */
int builtin_class_arity_unproved(const char *cls, const char *m) {
  const SpAritySpec *r = bi_ispec_core(cls, m);
  return r ? r->min < 0 : 0;
}
/* builtin_class_arity_spec's counts for the call with a block */
int builtin_class_arity_spec_blk(const char *cls, const char *m, int *min, int *max,
                                 const char **lo_exp, const char **hi_exp) {
  const SpAritySpec *r = bi_ispec_core(cls, m);
  if (!r || r->blk_min < 0) return 0;
  *min = r->blk_min; *max = r->blk_max; *lo_exp = r->blk_lo_exp; *hi_exp = r->blk_hi_exp;
  return r->blk_max >= 0;
}
/* Is `m` a method the builtin File (IO and its Enumerable included) has? */
int builtin_io_method_known(const char *m) {
  if (!m) return 0;
  return bi_ispec_core("File", m) != NULL || bn_has(m, BN_BUILTIN_IO_EXTRA);
}
/* The counts some builtin class takes for `name`, over every class with a
   row for it (skip_kernel: but Kernel's, whose functions no call with a
   receiver reaches). */
static int builtin_arity_span_rows(const char *name, int with_block, int skip_kernel, int *lo, int *hi) {
  if (!name) return 0;
  if (!bi_arity_ready) bi_arity_init();
  if (!bi_spec_ready) bi_spec_init();
  int found = 0, l = 0, h = 0;
  for (int i = sp_strint_get(&bi_arity_by_m, name, -1); i >= 0; i = bi_arity_m_next[i]) {
    const char *cls = sp_builtin_arity_tbl[i].cls;
    if (skip_kernel && sp_streq(cls, "Kernel")) continue;
    const SpAritySpec *sp = bi_ispec_core(cls, name);
    if (sp && (with_block ? sp->blk_min : sp->min) >= 0) continue;
    int a = sp_builtin_arity_tbl[i].a;
    int rl = a >= 0 ? a : -a - 1, rh = a >= 0 ? a : -1;
    if (!found) { l = rl; h = rh; found = 1; continue; }
    if (rl < l) l = rl;
    if (h >= 0 && (rh < 0 || rh > h)) h = rh;
  }
  for (int i = sp_strint_get(&bi_ispec_by_m, name, -1); i >= 0; i = bi_ispec_m_next[i]) {
    const SpAritySpec *r = &sp_builtin_arity_spec_tbl[i];
    if (skip_kernel && sp_streq(r->cls, "Kernel")) continue;
    int rl = with_block ? r->blk_min : r->min, rh = with_block ? r->blk_max : r->max;
    if (rl < 0) continue;
    if (!found) { l = rl; h = rh; found = 1; continue; }
    if (rl < l) l = rl;
    if (h >= 0 && (rh < 0 || rh > h)) h = rh;
  }
  if (found) { *lo = l; *hi = h; }
  return found;
}
int builtin_name_arity_span(const char *name, int with_block, int *lo, int *hi) {
  return builtin_arity_span_rows(name, with_block, 0, lo, hi);
}
/* ...as a call with a receiver reaches it, blockless */
int builtin_recv_arity_span(const char *name, int *lo, int *hi) {
  return builtin_arity_span_rows(name, 0, 1, lo, hi);
}
/* The classes with a row for `name` that a call with a receiver reaches
   (Kernel's aside), each once, into out (up to cap): how many, or -1 where
   Object or BasicObject has one, which every value answers. */
int builtin_recv_owner_classes(const char *name, const char **out, int cap) {
  if (!name) return 0;
  if (!bi_arity_ready) bi_arity_init();
  if (!bi_spec_ready) bi_spec_init();
  int n = 0;
  for (int pass = 0; pass < 2; pass++) {
    int i = sp_strint_get(pass ? &bi_ispec_by_m : &bi_arity_by_m, name, -1);
    const int *nxt = pass ? bi_ispec_m_next : bi_arity_m_next;
    for (; i >= 0; i = nxt[i]) {
      const char *cls = pass ? sp_builtin_arity_spec_tbl[i].cls : sp_builtin_arity_tbl[i].cls;
      if (!cls || sp_streq(cls, "Kernel")) continue;
      if (sp_streq(cls, "Object") || sp_streq(cls, "BasicObject")) return -1;
      int seen = 0;
      for (int k = 0; k < n && !seen; k++) seen = sp_streq(out[k], cls);
      if (seen) continue;
      if (n >= cap) return -1;
      out[n++] = cls;
    }
  }
  return n;
}
int builtin_method_names(const char *cls, const char **out, int cap) {
  if (!cls) return 0;
  if (!bi_arity_ready) bi_arity_init();
  if (!bi_spec_ready) bi_spec_init();
  int n = 0;
  for (int i = sp_strint_get(&bi_arity_by_cls, cls, -1); i >= 0 && n < cap; i = bi_arity_cls_next[i])
    out[n++] = sp_builtin_arity_tbl[i].m;
  for (int i = sp_strint_get(&bi_ispec_by_cls, cls, -1); i >= 0 && n < cap; i = bi_ispec_cls_next[i])
    out[n++] = sp_builtin_arity_spec_tbl[i].m;
  return n;
}
/* The counts a builtin class or module's own class method cls.name takes
   (Math.sqrt, Integer.sqrt), blockless: 1 where the table proves a bounded
   range */
int builtin_cmethod_span(const char *cls, const char *name, int *lo, int *hi) {
  const SpAritySpec *r = bi_cspec_core(cls, name);
  if (!r) return 0;
  *lo = r->min; *hi = r->max;
  return r->min >= 0 && r->max >= 0;
}
/* See builtin_names.h. (cls's own row where the probe called cls.name itself, else the row of the class on
   its singleton chain that has the method) */
const SpAritySpec *builtin_cmethod_row(const char *cls, const char *name) {
  const SpAritySpec *r = cls && name ? builtin_arity_spec_find(cls, name, 1, 0) : NULL;
  if (r || !cls || !name) return r;
  const char *owner = builtin_singleton(cls, name, BSG_CHAIN).owner;
  return owner ? builtin_arity_spec_find(owner, name, 1, 0) : NULL;
}
/* See builtin_names.h. */
BlockUse builtin_cmethod_block_use(const char *cls, const char *name, int *nyield, const char **ycls) {
  const SpAritySpec *r = builtin_cmethod_row(cls, name);
  if (!r) r = bi_cspec_row(cls, name);   /* (a row of the block use only) */
  BlockUse u = r ? r->blk_use : BU_UNPROVED;
  if (nyield) *nyield = u == BU_RUNS ? r->blk_nyield : 0;
  if (ycls) *ycls = u == BU_RUNS ? r->blk_ycls : NULL;
  return u;
}
int builtin_kernel_fn_span(const char *name, int with_block, int *lo, int *hi) {
  const SpAritySpec *r = bi_cspec_core("Kernel", name);
  if (!r) return 0;
  *lo = with_block ? r->blk_min : r->min;
  *hi = with_block ? r->blk_max : r->max;
  return *lo >= 0;
}
int builtin_cmethod_known(const char *cls, const char *name) {
  if (!cls || !name) return 0;
  /* Kernel module functions also occur in the instance method table. */
  return builtin_arity_spec_find(cls, name, 1, 0) != NULL ||
         (is_kernel_module_name(cls) &&
          (builtin_method_known(cls, name) || is_kernel_module_function(name)));
}
/* Does builtin cls's class method name take argc positional arguments (a
   method the arity table lacks, a Kernel function, is taken as taking
   them)? */
int builtin_cmethod_takes_argc(const char *cls, const char *name, int argc) {
  const SpAritySpec *r = cls && name ? builtin_arity_spec_find(cls, name, 1, 0) : NULL;
  if (!r) return 1;
  return !(r->min >= 0 && argc < r->min) && !(r->max >= 0 && argc > r->max);
}
/* Does any builtin class or module have a class method of this name? */
int builtin_cmethod_known_any(const char *name) {
  if (!name) return 0;
  if (!bi_spec_ready) bi_spec_init();
  return sp_strset_has(&bi_cspec_mset, name);
}
/* ...or a library's, whether or not the program requires it: a name no
   row of either class method table holds is no builtin's class method
   (Kernel's module functions aside, which its instance rows hold) */
int builtin_cmethod_name_any(const char *name) {
  if (!name) return 0;
  if (!bi_spec_ready) bi_spec_init();
  return sp_strset_has(&bi_cspec_all_mset, name);
}
void builtin_cmethod_each(const char *cls, void (*fn)(void *, const char *), void *ud) {
  if (!cls || !fn) return;
  if (!bi_spec_ready) bi_spec_init();
  for (int i = sp_strint_get(&bi_cspec_by_cls, cls, -1); i >= 0; i = bi_cspec_cls_next[i])
    fn(ud, sp_builtin_cmeth_arity_spec_tbl[i].m);
}
int builtin_super_cmethod_known(const char *cls, const char *name) {
  if (!cls || !name) return 0;
  if (is_kernel_module_name(cls) && builtin_cmethod_known(cls, name)) return 1;
  int bid = builtin_class_id(cls);
  if (!bid) return 0;
  int parent = builtin_class_parent_id(bid);
  if (!bi_spec_ready) bi_spec_init();
  for (int i = sp_strint_get(&bi_cspec_by_m, name, -1); i >= 0; i = bi_cspec_m_next[i])
    if (builtin_class_id(sp_builtin_cmeth_arity_spec_tbl[i].cls) == parent) return 1;
  return 0;
}
/* The Method#arity table against the spec table both come from (the same
   generator, the same CRuby): a fixed arity n is exactly the counts n..n,
   and -n-1 at least n required. A C method that counts its own arguments
   reads -1 and its spec row is narrower, which is no contradiction. */
int builtin_arity_tables_agree(void) {
  int checked = 0, bad = 0;
  for (int i = 0; sp_builtin_arity_tbl[i].cls; i++) {
    const char *cls = sp_builtin_arity_tbl[i].cls, *m = sp_builtin_arity_tbl[i].m;
    int a = sp_builtin_arity_tbl[i].a;
    const SpAritySpec *sp = bi_ispec_core(cls, m);
    if (!sp || sp->min < 0) continue;   /* no row, or the bare side unproved */
    checked++;
    if (a >= 0 ? sp->min == a && sp->max == a : sp->min >= -a - 1) continue;
    fprintf(stderr, "check-bop-arity: %s#%s: Method#arity %d, counts %d..%d\n", cls, m, a,
            sp->min, sp->max);
    bad++;
  }
  fprintf(stderr, "check-bop-arity: %d Method#arity rows checked, %d against their counts\n",
          checked, bad);
  return bad;
}
/* The count CRuby expects of cls#name for a call of argc arguments (with a
   block when with_block), into exp, when the instance arity table refuses
   the count; NULL when it admits it or has no row. */
const char *builtin_arity_expected(const char *cls, const char *name, int with_block, int argc,
                                   char *exp, size_t n) {
  exp[0] = 0;
  if (!builtin_arity_spec_row(cls, name, 0, with_block, argc, exp, n)) return NULL;
  return exp[0] ? exp : NULL;
}
int builtin_arity_admits(const char *cls, const char *name, int argc) {
  char exp[64];
  exp[0] = 0;
  if (!builtin_arity_spec_row(cls, name, 0, 0, argc, exp, sizeof exp)) return 1;
  return exp[0] == 0;
}

/* Does Spinel have values of table class k: a builtin class row, a synthetic slot, or a class the arity facts
   list (StringScanner, Set, StringIO)? */
static int bmt_held(const char *k) {
  if (builtin_core_class_slot(k) >= 0) return 1;
  if (!bi_names_ready) bi_names_init();
  return sp_strset_has(&bi_cls_set, k);
}
/* The next class of CRuby's tables, from table *i on, that Spinel has as a value and that answers m ahead of
   Object (Integer#to_s, Exception#message): a lookup reaches its method before a top-level def, which is
   Object's. The tables give a class a library adds (StringIO, StringScanner) only with the library; Set, which
   CRuby 4.0 defines with no require, is counted without one. NULL past the last. */
const char *builtin_next_class_answering(int *i, const char *m) {
  enum { N = sizeof BUILTIN_METHOD_TABLES / sizeof BUILTIN_METHOD_TABLES[0] };
  while (*i < N) {
    const char *k = BUILTIN_METHOD_TABLES[(*i)++].name;
    if (builtin_answers_ahead_of(k, m, "Object") && bmt_held(k)) return k;   /* (the cheap test first: few classes answer) */
  }
  return NULL;
}
static int self_fact_cmp(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }
/* main's singleton methods the core gives it: `to_s` and `inspect`, which
   answer "main" */
int main_singleton_method(const char *m) {
  return m && (sp_streq(m, "to_s") || sp_streq(m, "inspect"));
}
/* main's own methods, beside Object's: its singleton's (main_singleton_method)
   and the private ones a top-level body calls as a class body would
   (`include`, `private`, `define_method`, ...) */
int main_self_method(const char *m) {
  return main_singleton_method(m) || bn_has(m, BN_MAIN_SELF_METHOD);
}
/* See builtin_names.h. Kernel's module functions and Object's surface
   answer on every self; the facts' Object, BasicObject and Kernel methods
   too, Module's on a module or class, Class's on a class. A binary search
   over each kind's names, sorted at the first ask. */
int builtin_self_method_known(const char *name, int kind) {
  enum { N = sizeof self_fact_rows / sizeof self_fact_rows[0] };
  static const char *names[BSELF_N][N];
  static int n[BSELF_N] = { -1, -1, -1 };
  if (!name || kind < 0 || kind >= BSELF_N) return 0;
  if (is_kernel_module_function(name) || builtin_object_method_known(name) ||
      (kind == BSELF_MAIN && main_self_method(name))) return 1;
  if (n[kind] < 0) {
    static const char *const owners[BSELF_N][6] = {
      { "Object", "BasicObject", "Kernel", NULL },
      { "Object", "BasicObject", "Kernel", "Module", NULL },
      { "Object", "BasicObject", "Kernel", "Module", "Class", NULL } };
    n[kind] = 0;
    for (int i = 0; i < N; i++)
      if (builtin_name_in(self_fact_rows[i].cls, owners[kind])) names[kind][n[kind]++] = self_fact_rows[i].m;
    qsort(names[kind], (size_t)n[kind], sizeof names[kind][0], self_fact_cmp);
  }
  return bsearch(&name, names[kind], (size_t)n[kind], sizeof names[kind][0], self_fact_cmp) != NULL;
}

/* the builtins whose subclass instance IS the builtin (#7449) */
int is_embedding_builtin(const char *nm) {
  return bn_has(nm, BN_EMBEDDING_BUILTIN);
}

int is_class_name_name(const char *n) { return n && sp_streq(n, "name"); }

int is_alias_method_name(const char *n) { return n && sp_streq(n, "alias_method"); }

const char EXTEND_NAME[] = "extend";
const char DEFINE_METHOD_NAME[] = "define_method";
const char RT_BODY_METHOD_NAME[] = "__spinel_rt_body";
const char ORPHANED_CALL_NAME[] = "__orphaned__";
int is_define_method_name(const char *n) {
  return n && sp_streq(n, DEFINE_METHOD_NAME);
}
int is_define_singleton_method_name(const char *n) { return n && sp_streq(n, "define_singleton_method"); }
/* lambda define_method define_singleton_method: the builtins whose literal
   block's `return` leaves only the block (a lambda's, a method body's) */
const char *const block_return_binder_names[] = { "lambda", DEFINE_METHOD_NAME, "define_singleton_method", NULL };
int is_block_return_binder_name(const char *n) {
  return n && (is_lambda_constructor(n) || is_define_method_name(n) || is_define_singleton_method_name(n));
}
/* Kernel#singleton_class */
int is_singleton_class_name(const char *n) { return n && sp_streq(n, "singleton_class"); }
/* The receiver parameter of a method a builtin's reopening defines (String,
   Array): `def self.m` there names it, and the object it is a method of is the
   builtin one, whose class-method filing the walk keeps */
int is_reopen_self_name(const char *n) { return n && sp_streq(n, "__self"); }
/* Math's module functions, which answer from their arguments alone */
int is_math_fn_name(const char *n) {
  return bn_has(n, BN_MATH_FN_NAME);
}
int is_math_module_name(const char *n) { return n && sp_streq(n, "Math"); }
/* The native binding declarations of a module body (`native_lib`,
   `native_struct`, `native_method` ...), which the registration reads before
   any pass and the program never runs (register_ffi_decls) */
int is_native_decl_name(const char *n) {
  return bn_has(n, BN_NATIVE_DECL_NAME);
}
/* The ffi gem's and native_func's declarations, which a step before the
   registration's walk turns into methods (desugar_ffi_library_functions,
   desugar_native_func_defs) */
int is_ffi_decl_name(const char *n) {
  return bn_has(n, BN_FFI_DECL_NAME);
}
/* Module#method_defined? and its visibility kin */
int is_method_defined_query(const char *n) {
  return method_defined_vis_mask(n) != 0;
}
/* The visibilities a *method_defined? query counts (bit 1 public, 2 protected, 4 private), 0 for any other name:
   method_defined? is public and protected, each prefixed form its own */
int method_defined_vis_mask(const char *n) {
  for (size_t i = 0; n && i < sizeof mdef_tbl / sizeof mdef_tbl[0]; i++)
    if (sp_streq(n, mdef_tbl[i].name)) return mdef_tbl[i].mask;
  return 0;
}
/* respond_to? or a *method_defined? query: whether one method by name is there */
int is_method_presence_name_query(const char *n) {
  return is_respond_to_name(n) || is_method_defined_query(n);
}
int is_method_presence_reader(const char *n) {
  return is_method_presence_name_query(n) || is_method_list(n);
}
int is_undef_method_name(const char *n) { return n && sp_streq(n, "undef_method"); }
int is_remove_method_name(const char *n) { return n && sp_streq(n, "remove_method"); }

/* The encoding `Encoding::<nm>` names, or NULL. CRuby defines a constant
   for every encoding name and alias with `-` and `.` as `_`, as written and
   upcased (Encoding::Shift_JIS, Encoding::ISO_8859_1,
   Encoding::ANSI_X3_4_1968, Encoding::CP65001); the answer is the
   encoding's own name (CP65001 is UTF-8). */
static const char *const enc_const_names[][2] = {
#include "../lib/sp_encoding_names.h"
  { NULL, NULL } };
static int enc_const_spells(const char *name, const char *nm, int up) {
  for (; *name && *nm; name++, nm++) {
    char ch = *name == '-' || *name == '.' ? '_' : up && *name >= 'a' && *name <= 'z' ? (char)(*name - 'a' + 'A') : *name;
    if (ch != *nm) return 0;
  }
  return !*name && !*nm;
}
const char *encoding_const_name(const char *nm) {
  if (!nm || !*nm) return NULL;
  for (int k = 0; enc_const_names[k][0]; k++)
    if (enc_const_spells(enc_const_names[k][0], nm, 1) || enc_const_spells(enc_const_names[k][0], nm, 0))
      return enc_const_names[k][1];
  return NULL;
}

int strh_op(const char *n, int argc, int block) {
  if (!n || block) return STRH_NONE;
  if (argc == 0) {
    BnTraits t = bn_traits(n);
    if (BN_TEST(t, BN_STRH_ELEM_0)) return STRH_ELEM;
    return BN_TEST(t, BN_STRH_TAKE_0) ? STRH_TAKE : STRH_NONE;
  }
  if (argc == 1) {
    if (bn_has(n, BN_STRH_ELEM_1)) return STRH_ELEM;
    if (sp_streq(n, "delete_at")) return STRH_TAKE;
    if (sp_streq(n, "delete")) return STRH_DELETE;
  }
  return STRH_NONE;
}






int is_mul_op(const char *n) { return n && sp_streq(n, "*"); }

int is_pow_op(const char *n) { return n && sp_streq(n, "**"); }

int is_minus_op(const char *n) { return n && sp_streq(n, "-"); }

int is_ascending_order_op(const char *n) { return n && (sp_streq(n, "<") || sp_streq(n, "<=")); }

int is_order_op(const char *n) { return is_ascending_order_op(n) || (n && (sp_streq(n, ">") || sp_streq(n, ">="))); }

int is_pred_name(const char *n) { return n && sp_streq(n, "pred"); }

int is_abs_name(const char *n) { return n && (sp_streq(n, "abs") || sp_streq(n, "magnitude")); }

int is_clone_name(const char *n) { return n && sp_streq(n, "clone"); }

int is_cover_name(const char *n) { return n && sp_streq(n, "cover?"); }

int is_flatten_name(const char *n) { return n && sp_streq(n, "flatten"); }

int is_hash_name(const char *n) { return n && sp_streq(n, "hash"); }
int is_object_id_name(const char *n) { return n && (sp_streq(n, "object_id") || sp_streq(n, "__id__")); }
int is_identity_value_name(const char *n) { return is_hash_name(n) || is_object_id_name(n); }
int builtin_call_reads_identity(const char *n) {
  return n && (is_class_compare(n) || is_case_eq(n) || is_identity_value_name(n));
}

int is_puts_name(const char *n) { return n && sp_streq(n, "puts"); }

int is_to_f_name(const char *n) { return n && sp_streq(n, "to_f"); }

int is_to_i_name(const char *n) { return n && sp_streq(n, "to_i"); }

int is_intersect_name(const char *n) { return n && sp_streq(n, "intersect?"); }

int is_compare_by_identity_name(const char *n) { return n && sp_streq(n, "compare_by_identity"); }

int is_spaceship_name(const char *n) { return n && sp_streq(n, "<=>"); }
int is_object_hook_name(const char *n) { return is_hash_name(n) || (n && sp_streq(n, "eql?")) || is_spaceship_name(n); }


/* File::Stat's predicates, which the TY_IO arms answer for the handle a stat
   is carried in: the mode predicates by their slot in sp_stat_pred (zero?,
   slot 1, has its own poly arm), the type predicates by theirs in
   sp_stat_type_pred plus 100. -1 for any other name. */
int boxed_stat_pred(const char *name) {
  static const char *const spred[] = { "pipe?", "", "readable?", "writable?",
                                       "executable?", "blockdev?", "chardev?",
                                       "size?", "executable_real?", "readable_real?",
                                       "writable_real?", NULL };
  static const char *const tpred[] = { "file?", "directory?", "symlink?",
                                       "owned?", "grpowned?", "setuid?",
                                       "setgid?", "sticky?", "socket?", NULL };
  for (int k = 0; spred[k]; k++) if (spred[k][0] && sp_streq(name, spred[k])) return k;
  for (int k = 0; tpred[k]; k++) if (sp_streq(name, tpred[k])) return 100 + k;
  return -1;
}

/* File::Stat's numeric fields, which the TY_IO arms answer for the handle a
   stat is carried in; a field's index is its slot in sp_stat_field. The
   world_*? pair answer the permission bits or nil, as a field may. */
static const char *const boxed_stat_sfield[] = { "uid", "gid", "nlink", "dev", "ino",
                                                 "blksize", "blocks", "rdev", "dev_major", "dev_minor",
                                                 "world_readable?", "world_writable?", NULL };
/* a field's slot in sp_stat_field, or -1 */
int stat_field_slot(const char *name) {
  for (int k = 0; boxed_stat_sfield[k]; k++)
    if (sp_streq(name, boxed_stat_sfield[k])) return k;
  return -1;
}
/* mode or one of those fields */
int boxed_stat_name(const char *name) {
  return sp_streq(name, "mode") || stat_field_slot(name) >= 0;
}
/* File::Stat's readers that a boxed receiver always dispatches on, where a
   class of the program's own keeps its arm: mtime, atime and ftype (their
   TY_IO rows say what each answers). ctime is left out: on a boxed
   receiver it may be Time#ctime's String as well. */
int boxed_stat_reader(const char *name) {
  return sp_streq(name, "mtime") || sp_streq(name, "atime") || sp_streq(name, "ftype");
}

/* File::Stat shares the TY_IO carrier with streams, but does not
   inherit their methods. Include readers with dedicated boxed arms. */
int builtin_stat_method_known(const char *m) {
  return boxed_stat_name(m) || boxed_stat_reader(m) || boxed_stat_pred(m) >= 0 ||
         sp_streq(m, "size") || sp_streq(m, "zero?") ||
         sp_streq(m, "ctime") || sp_streq(m, "birthtime");
}

/* The lowerings onto a library's method (builtin_names.h, LowerRow): one
   row per shape, in the order each family's desugar asked its names. */
static const char *const lr_walk_sources[] = { "each", "cycle", "new", NULL };
static const LowerRow lower_rows[] = {
  /* system(cmd, ..., out: File::NULL): CRuby's spawn-and-wait, with options */
  { LR_SYSTEM_OPTIONS, "system", LR_RECV_NONE, NULL, NULL, NULL, 2, -1, LR_NO_BLOCK | LR_KWHASH, 0, 0, 0,
    "__sp_system_spawn", "builtins/system_spawn" },
  { LR_SYSTEM_OPTIONS, "system", LR_RECV_CONST, "Kernel", NULL, NULL, 2, -1, LR_NO_BLOCK | LR_KWHASH, 0, 0, 0,
    "__sp_system_spawn", "builtins/system_spawn" },
  /* IO.popen(cmd) { |io| ... } / IO.popen(cmd): the command on a pipe, the
     child reaped by the close (the blockless form's target is __sp_popen_io,
     in the same library) */
  { LR_POPEN_BLOCK, "popen", LR_RECV_CONST, "IO", NULL, NULL, 0, -1, 0, 0, 0, 0,
    "__sp_popen", "builtins/io_popen" },
  /* IO.pipe { |r, w| ... }: the pair yielded, both ends closed after */
  { LR_PIPE_BLOCK, "pipe", LR_RECV_CONST, "IO", NULL, NULL, 0, 0, LR_BLOCK, 0, 0, 0,
    "__sp_pipe", "builtins/io_pipe" },
  /* File.foreach(path).first(n): the first n lines, read one at a time */
  { LR_FOREACH_FIRST, "first", LR_RECV_CALL, "foreach", "File", NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS,
    1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, "__sp_foreach_first", "builtins/file_foreach_first" },
  { LR_FOREACH_FIRST, "first", LR_RECV_CALL, "foreach", "IO", NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS,
    1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, "__sp_foreach_first", "builtins/file_foreach_first" },
  /* an Enumerator's walk whose block breaks: the helper drives `each` */
  { LR_ENUM_WALK, "map", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_map", "builtins/enumerator" },
  { LR_ENUM_WALK, "collect", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_map", "builtins/enumerator" },
  { LR_ENUM_WALK, "select", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_select", "builtins/enumerator" },
  { LR_ENUM_WALK, "filter", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_select", "builtins/enumerator" },
  { LR_ENUM_WALK, "reject", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_reject", "builtins/enumerator" },
  { LR_ENUM_WALK, "filter_map", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_filter_map", "builtins/enumerator" },
  { LR_ENUM_WALK, "each_with_object", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_each_with_object", "builtins/enumerator" },
  { LR_ENUM_WALK, "with_object", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_each_with_object", "builtins/enumerator" },
  { LR_ENUM_WALK, "inject", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_inject0", "builtins/enumerator" },
  { LR_ENUM_WALK, "inject", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_inject1", "builtins/enumerator" },
  { LR_ENUM_WALK, "reduce", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_inject0", "builtins/enumerator" },
  { LR_ENUM_WALK, "reduce", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_inject1", "builtins/enumerator" },
  { LR_ENUM_WALK, "each_slice", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_each_slice", "builtins/enumerator" },
  { LR_ENUM_WALK, "each_cons", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_each_cons", "builtins/enumerator" },
  { LR_ENUM_WALK, "each_entry", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_each_entry", "builtins/enumerator" },
  { LR_ENUM_WALK, "find_all", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_select", "builtins/enumerator" },
  { LR_ENUM_WALK, "sum", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_sum0", "builtins/enumerator" },
  { LR_ENUM_WALK, "sum", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_BLOCK_LITERAL | LR_BREAKS, 0, 0, 0,
    "__enumw_sum1", "builtins/enumerator" },
  /* a Proc or a Method for the pattern of a query is called with each
     element (Proc#===, Method#===) */
  { LR_QUANT_CALLABLE, "any?", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, 0,
    "__quantc_any", "builtins/enumerator" },
  { LR_QUANT_CALLABLE, "all?", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, 0,
    "__quantc_all", "builtins/enumerator" },
  { LR_QUANT_CALLABLE, "none?", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, 0,
    "__quantc_none", "builtins/enumerator" },
  { LR_QUANT_CALLABLE, "one?", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, 0,
    "__quantc_one", "builtins/enumerator" },
  /* `arr.map.with_index { }` is map's: only an Enumerator that walks its
     source (each, cycle, a generator) is a plain walk with a counter */
  { LR_ENUM_WALK, "with_index", LR_RECV_SOME, NULL, NULL, lr_walk_sources, 0, 1, LR_BLOCK_LITERAL | LR_BREAKS,
    0, 0, 0, "__enumw_with_index", "builtins/enumerator" },
  /* a String's piece walk with an index, the String no variable or the block breaking */
  { LR_STR_WALK, "with_index", LR_RECV_CALL, "each_char", NULL, NULL, 0, 1, LR_BLOCK_LITERAL | LR_NO_SPLAT,
    0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS, "__enumw_str_chars_with_index", "builtins/enumerator" },
  { LR_STR_WALK, "with_index", LR_RECV_CALL, "each_line", NULL, NULL, 0, 1, LR_BLOCK_LITERAL | LR_NO_SPLAT,
    0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS, "__enumw_str_lines_with_index", "builtins/enumerator" },
  /* (str.each_char.each_with_index { } and each_line's are lowered as
     with_index { } (enum_chain_node), which takes the walk's helper) */
  { LR_STR_WALK, "each_with_index", LR_RECV_CALL, "each_char", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT | LR_NO_ARGS,
    0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS, "__enumw_str_chars_with_index", "builtins/enumerator" },
  { LR_STR_WALK, "each_with_index", LR_RECV_CALL, "each_line", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT | LR_NO_ARGS,
    0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS, "__enumw_str_lines_with_index", "builtins/enumerator" },
  { LR_STR_WALK, "with_index", LR_RECV_CALL, "each_byte", NULL, NULL, 0, 1, LR_BLOCK_LITERAL | LR_NO_SPLAT,
    0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS, "__enumw_str_bytes_with_index", "builtins/enumerator" },
  { LR_STR_WALK, "with_index", LR_RECV_CALL, "each_codepoint", NULL, NULL, 0, 1, LR_BLOCK_LITERAL | LR_NO_SPLAT,
    0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS, "__enumw_str_codepoints_with_index", "builtins/enumerator" },
  /* str.each_char.m with m an early answer (all?, find, first, ..): the
     characters walked in place, the walk left at the answer; and
     str.each_char.with_index(off).m { |c, i| } (desugar_str_stop_calls) */
  { LR_STR_STOP, "all?", LR_RECV_CALL, "each_char", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_all", "builtins/enumerator" },
  { LR_STR_STOP, "all?", LR_RECV_CALL, "each_char", NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_all_p", "builtins/enumerator" },
  { LR_STR_STOP, "any?", LR_RECV_CALL, "each_char", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_any", "builtins/enumerator" },
  { LR_STR_STOP, "any?", LR_RECV_CALL, "each_char", NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_any_p", "builtins/enumerator" },
  { LR_STR_STOP, "none?", LR_RECV_CALL, "each_char", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_none", "builtins/enumerator" },
  { LR_STR_STOP, "none?", LR_RECV_CALL, "each_char", NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_none_p", "builtins/enumerator" },
  { LR_STR_STOP, "one?", LR_RECV_CALL, "each_char", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_one", "builtins/enumerator" },
  { LR_STR_STOP, "one?", LR_RECV_CALL, "each_char", NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_one_p", "builtins/enumerator" },
  { LR_STR_STOP, "find", LR_RECV_CALL, "each_char", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_find", "builtins/enumerator" },
  { LR_STR_STOP, "detect", LR_RECV_CALL, "each_char", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_find", "builtins/enumerator" },
  { LR_STR_STOP, "find_index", LR_RECV_CALL, "each_char", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_find_index", "builtins/enumerator" },
  { LR_STR_STOP, "find_index", LR_RECV_CALL, "each_char", NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_find_index_of", "builtins/enumerator" },
  { LR_STR_STOP, "include?", LR_RECV_CALL, "each_char", NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_include", "builtins/enumerator" },
  { LR_STR_STOP, "member?", LR_RECV_CALL, "each_char", NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_include", "builtins/enumerator" },
  { LR_STR_STOP, "first", LR_RECV_CALL, "each_char", NULL, NULL, 0, 0, LR_NO_BLOCK, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_first", "builtins/enumerator" },
  { LR_STR_STOP, "first", LR_RECV_CALL, "each_char", NULL, NULL, 1, 1, LR_NO_BLOCK | LR_PLAIN_ARGS, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_first_n", "builtins/enumerator" },
  { LR_STR_STOP, "take_while", LR_RECV_CALL, "each_char", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 0, LR_NO_BLOCK | LR_HAS_RECV | LR_NO_ARGS,
    "__strw_chars_take_while", "builtins/enumerator" },
  { LR_STR_STOP, "all?", LR_RECV_CALL, "with_index", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 1, LR_NO_BLOCK | LR_HAS_RECV | LR_PLAIN_ARGS,
    "__strw_chars_wi_all", "builtins/enumerator" },
  { LR_STR_STOP, "any?", LR_RECV_CALL, "with_index", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 1, LR_NO_BLOCK | LR_HAS_RECV | LR_PLAIN_ARGS,
    "__strw_chars_wi_any", "builtins/enumerator" },
  { LR_STR_STOP, "none?", LR_RECV_CALL, "with_index", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 1, LR_NO_BLOCK | LR_HAS_RECV | LR_PLAIN_ARGS,
    "__strw_chars_wi_none", "builtins/enumerator" },
  { LR_STR_STOP, "one?", LR_RECV_CALL, "with_index", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 1, LR_NO_BLOCK | LR_HAS_RECV | LR_PLAIN_ARGS,
    "__strw_chars_wi_one", "builtins/enumerator" },
  { LR_STR_STOP, "find", LR_RECV_CALL, "with_index", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 1, LR_NO_BLOCK | LR_HAS_RECV | LR_PLAIN_ARGS,
    "__strw_chars_wi_find", "builtins/enumerator" },
  { LR_STR_STOP, "detect", LR_RECV_CALL, "with_index", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 1, LR_NO_BLOCK | LR_HAS_RECV | LR_PLAIN_ARGS,
    "__strw_chars_wi_find", "builtins/enumerator" },
  { LR_STR_STOP, "find_index", LR_RECV_CALL, "with_index", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 1, LR_NO_BLOCK | LR_HAS_RECV | LR_PLAIN_ARGS,
    "__strw_chars_wi_find_index", "builtins/enumerator" },
  { LR_STR_STOP, "take_while", LR_RECV_CALL, "with_index", NULL, NULL, 0, 0, LR_BLOCK_LITERAL | LR_NO_SPLAT, 0, 1, LR_NO_BLOCK | LR_HAS_RECV | LR_PLAIN_ARGS,
    "__strw_chars_wi_take_while", "builtins/enumerator" },
  /* str.each_char.A(..).m, A each_with_index, with_index, each_slice or
     each_cons and m an early answer: each_char's block form walked through
     the adapter, the walk left at the answer (desugar_str_chain_call) */
  { LR_STR_CHAIN, "each_char", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_NO_BLOCK, 0, 0, 0,
    "__strw_chain_walk", "builtins/enumerator" },
  /* Enumerable's other names for a definition builtins/enumerable.rb has */
  { LR_ENUM_NAME, "collect_concat", LR_RECV_ANY, NULL, NULL, NULL, 0, -1, 0, 0, 0, 0, "flat_map", "builtins/enumerable" },
  { LR_ENUM_NAME, "detect", LR_RECV_ANY, NULL, NULL, NULL, 0, -1, 0, 0, 0, 0, "find", "builtins/enumerable" },
  /* Array#index with a block and no argument is find_index */
  { LR_INDEX_BLOCK, "index", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_BLOCK | LR_NO_ARGS, 0, 0, 0,
    "find_index", "builtins/enumerable" },
  /* a stored Enumerator's with_object(memo), with a block or without one,
     is each_with_object */
  { LR_WITH_OBJECT, "with_object", LR_RECV_SOME, NULL, NULL, NULL, 1, 1, 0, 0, 0, 0,
    "each_with_object", "builtins/enumerable" },
  /* to_set is Set.new(recv.to_a) */
  { LR_TO_SET, "to_set", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, 0, 0, 0, 0, "Set", "set" },
  /* e.backtrace_locations: Locations of the frames e.backtrace answers */
  { LR_BT_LOCATIONS, "backtrace_locations", LR_RECV_SOME, NULL, NULL, NULL, 0, 0, LR_NO_BLOCK, 0, 0, 0,
    "__sp_backtrace_locations", "backtrace_locations" },
};
#define LOWER_ROW_N ((int)(sizeof lower_rows / sizeof lower_rows[0]))

const LowerRow *lower_row_at(int i) {
  return i >= 0 && i < LOWER_ROW_N ? &lower_rows[i] : NULL;
}
const LowerRow *lower_row_of(int family) {
  for (int i = 0; i < LOWER_ROW_N; i++) if (lower_rows[i].family == family) return &lower_rows[i];
  return NULL;
}
const LowerRow *lower_row_named(int family, const char *name) {
  if (!name) return NULL;
  for (int i = 0; i < LOWER_ROW_N; i++)
    if (lower_rows[i].family == family && sp_streq(lower_rows[i].name, name)) return &lower_rows[i];
  return NULL;
}

/* The pre-installed packages' facts, from their manifests (package_facts.inc) */
#include "package_facts.inc"
#define SP_PACKAGE_FACT_ROW(pkg, feature, boot, rides) { pkg, feature, boot, rides },
static const PackageFact package_facts[] = { SP_PACKAGE_FACTS(SP_PACKAGE_FACT_ROW) };
#undef SP_PACKAGE_FACT_ROW
const PackageFact *package_fact_at(int i) {
  return i >= 0 && i < (int)(sizeof package_facts / sizeof package_facts[0]) ? &package_facts[i] : NULL;
}

/* One table for the builtin class/module/exception names. These four
   predicates were four independent lists that had to be kept in step by hand,
   and the code has a comment noting where they already disagree. A row now
   carries every fact about one name: the flags say which predicate accepts it,
   and `id` is its negative cls_id (0 when codegen has none). Adding a name is
   one row instead of four edits.

   The rows are exactly the union of the old lists, flags included, so every
   predicate answers what it answered before -- what the table changes is that
   the answers can no longer drift apart. It also makes the existing gaps
   visible rather than implicit: six names are classes with no cls_id
   (Encoding, GC, Method, ObjectSpace, Process, UnboundMethod), seven have a
   cls_id but are not bare constants (the Thread:: / Process:: / Math::
   qualified forms), and fourteen exception names have no id. Each is a
   deliberate answer today; closing any of them is a behavior change and does
   not belong in the same commit as the table.

   The `CRUBY_KNOWN` list in codegen_call.c is a fifth list, for a different
   question (names CRuby defines that spinel does not implement), and is left
   alone here. */
#define X(k, n, id, flags) { n, id, flags },
static const BuiltinClass BUILTIN_CLASSES[] = { SP_BUILTIN_CLASSES(X) };
#undef X
#define BUILTIN_CLASS_N ((int)(sizeof BUILTIN_CLASSES / sizeof BUILTIN_CLASSES[0]))

/* The i-th row, NULL past the last. The socket rows are a constant only
   after `require "socket"`: the analysis's predicates ask that themselves. */
const BuiltinClass *builtin_class_at(int i) {
  return i >= 0 && i < BUILTIN_CLASS_N ? &BUILTIN_CLASSES[i] : NULL;
}
/* O(1) lazy direct-indexed lookup for non-zero BuiltinClass ids (first matching row). */
static const BuiltinClass **bc_id_tbl;
static int bc_id_min, bc_id_max, bc_id_ready;
static const BuiltinClass *builtin_class_by_id(int id) {
  if (!id) return NULL;
  if (!bc_id_ready) {
    int lo = 0, hi = 0;
    for (int i = 0; i < BUILTIN_CLASS_N; i++) {
      int cid = BUILTIN_CLASSES[i].id;
      if (!cid) continue;
      if (!lo || cid < lo) lo = cid;
      if (!hi || cid > hi) hi = cid;
    }
    if (lo && hi >= lo) {
      size_t span = (size_t)(hi - lo) + 1;
      bc_id_tbl = (const BuiltinClass **)sp_xcalloc(span, sizeof(const BuiltinClass *));
      bc_id_min = lo;
      bc_id_max = hi;
      for (int i = 0; i < BUILTIN_CLASS_N; i++) {
        int cid = BUILTIN_CLASSES[i].id;
        if (cid && !bc_id_tbl[cid - lo]) bc_id_tbl[cid - lo] = &BUILTIN_CLASSES[i];
      }
    }
    bc_id_ready = 1;
  }
  if (!bc_id_tbl || id < bc_id_min || id > bc_id_max) return NULL;
  return bc_id_tbl[id - bc_id_min];
}
/* See builtin_names.h. */
int builtin_class_id_lowest(void) {
  (void)builtin_class_by_id(-1);
  return bc_id_min < 0 ? bc_id_min : 0;
}
int builtin_singleton_at_boot(int slot) {
  const BuiltinClass *r = builtin_class_at(slot);
  return r && (r->flags & BC_SG_BOOT);
}
int builtin_empty_new(const char *name) {
  const BuiltinClass *r = builtin_class_at(builtin_core_class_slot(name));
  return r && (r->flags & BC_EMPTY_NEW);
}
int builtin_new_keywords(const char *name) {
  const BuiltinClass *r = builtin_class_at(builtin_core_class_slot(name));
  return r && (r->flags & BC_NEW_KEYWORDS);
}
int builtin_init_no_keywords(const char *name) {
  const BuiltinClass *r = builtin_class_at(builtin_core_class_slot(name));
  return r && (r->flags & BC_INIT_NO_KEYWORDS);
}
int builtin_keywords_new_own(const char *name) {
  const BuiltinClass *r = builtin_class_at(builtin_core_class_slot(name));
  return r && (r->flags & BC_KEYWORDS_NEW_OWN);
}
int builtin_boxed_by_tag(int slot) {
  const BuiltinClass *r = builtin_class_at(slot);
  return r && (r->flags & BC_TAGGED);
}
/* Is a yielding method a program's reopening of builtin class `core`
   (CORE_*) defines called through its proc form, with the call's block as a
   proc, since it has no function of its own? (The Array, Hash, NilClass,
   Numeric and Object reopenings are reached another way.) */
int core_reopen_calls_proc_form(int core) {
  return core == CORE_STRING || core == CORE_INTEGER || core == CORE_FLOAT || core == CORE_SYMBOL ||
         core == CORE_RANDOM || core == CORE_FIBER || core == CORE_THREAD || core == CORE_RANGE ||
         core == CORE_TIME || core == CORE_MATCHDATA;
}
/* The core class of a receiver kind; each reader keeps its own kind filter. */
int core_of_type(TyKind t) {
  if (t == TY_INT || t == TY_BIGINT) return CORE_INTEGER;
  if (t == TY_FLOAT) return CORE_FLOAT;
  if (ty_is_string(t)) return CORE_STRING;
  if (t == TY_SYMBOL) return CORE_SYMBOL;
  if (t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE || t == TY_TIME_RANGE || t == TY_OBJ_RANGE) return CORE_RANGE;
  if (t == TY_TIME) return CORE_TIME;
  if (t == TY_IO) return CORE_FILE;
  if (t == TY_CLASS) return CORE_CLASS;
  if (t == TY_NIL) return CORE_NILCLASS;
  if (t == TY_MATCHDATA) return CORE_MATCHDATA;
  if (t == TY_REGEX) return CORE_REGEXP;
  if (t == TY_THREAD) return CORE_THREAD;
  if (t == TY_FIBER) return CORE_FIBER;
  if (t == TY_RANDOM) return CORE_RANDOM;
  if (ty_is_array(t) || ty_is_obj_array(t)) return CORE_ARRAY;
  if (ty_is_hash(t)) return CORE_HASH;
  if (t == TY_ENUMERATOR) return CORE_ENUMERATOR;
  if (t == TY_RATIONAL) return CORE_RATIONAL;
  if (t == TY_COMPLEX) return CORE_COMPLEX;
  if (t == TY_PROC) return CORE_PROC;
  if (t == TY_QUEUE) return CORE_QUEUE;
  if (t == TY_MUTEX) return CORE_MUTEX;
  if (t == TY_EXCEPTION) return CORE_EXCEPTION;
  return -1;
}
/* The spelling held by a core row, including the library and synthetic slots. */
const char *core_class_name(int k) {
  const BuiltinClass *r = builtin_class_at(k);
  if (r) return r->name;
  switch (k) {
  case CORE_STRINGIO: return "StringIO";
  case CORE_SET: return "Set";
  case CORE_CLASS_REOPEN: return CLASS_REOPEN_NAME;
  default: return NULL;
  }
}
/* Is `n` a class or module Spinel has natively (any row, the socket ones
   and OpenStruct whether or not their library is required)? The load
   graph asks it of a library's `class X`: a native X is reopened, and the
   methods the library adds to it are what a program's names reach. */
int is_native_class_name(const char *n) {
  int slot = builtin_core_class_slot(n);
  return slot >= 0 && slot < BUILTIN_CLASS_N;
}
/* Is the builtin class of cls_id `id` (class_builtin_superclass's answer) one
   whose subclass in a program has no method of an Enumerable walk from it:
   Object, BasicObject, Data, or an exception? Such a class answers the walk
   only through its own chain. */
int is_plain_builtin_superclass(int id) {
  const BuiltinClass *r = builtin_class_by_id(id);
  return r && (r->flags & (BC_PLAIN | BC_EXCEPTION)) != 0;
}

/* ---- the compile-time evaluation and its questions ---- */
int is_class_const_name(const char *n) { return n && sp_streq(n, "Class"); }
int is_module_const_name(const char *n) { return n && sp_streq(n, "Module"); }
int is_hash_const_name(const char *n) { return n && sp_streq(n, "Hash"); }
int is_erb_const_name(const char *n) { return n && sp_streq(n, "ERB"); }
int is_ffi_registry_name(const char *n) { return n && sp_streq(n, "FFI__Registry"); }
int is_hash_read_only(const char *n) {
  return bn_has(n, BN_HASH_READ_ONLY);
}
int is_to_a_name(const char *n) { return n && sp_streq(n, "to_a"); }
/* The reflection calls (is_method_name_reflection) whose name argument is
   a method they call (the send family) or hand on to be called later, with
   any block or none (Kernel#method and its kin, alias_method): all but the
   ones that only define a method of the name or ask whether there is one. */
int is_method_handoff_name(const char *n) {
  return is_method_name_reflection(n) && !is_define_method_name(n) && !sp_streq(n, "define_singleton_method") &&
         !sp_streq(n, "respond_to?") && !is_method_defined_query(n);
}

int is_hash_self_answer(const char *n) {
  return bn_has(n, BN_HASH_SELF_ANSWER);
}
int is_core_change_call(const char *n) {
  return bn_has(n, BN_CORE_CHANGE_CALL);
}
int is_singleton_reach_call(const char *n) {
  return n && (sp_streq(n, "define_singleton_method") || sp_streq(n, "extend") ||
               sp_streq(n, "singleton_class") || is_instance_eval_family(n));
}
/* A call on a module that makes its singleton class, given argc
   arguments: CRuby makes a module's singleton class only on the first of
   its makers, and Method's NameError names it `#<Class:M>` from then on,
   `Module` before (elab_singleton_made). A bare module_function makes
   none; the defs after it make the copies the record holds. A def on the
   singleton, `class << m`, an instance or class variable write and an
   eval's text are the record's own forms. */
int is_singleton_class_maker(const char *n, int argc) {
  if (!n) return 0;
  if (sp_streq(n, "module_function")) return argc > 0;
  return bn_has(n, BN_SINGLETON_CLASS_MAKER);
}
int is_method_naming_call(const char *n) {
  return bn_has(n, BN_METHOD_NAMING_CALL);
}
/* The attribute declarations (`attribute`/`attributes` are Spinel's own
   compile-time class-body declarations, accessors as attr_accessor's) */
int is_attr_name(const char *n) {
  return n && (sp_streq(n, "attr") || is_attr_reader_family(n) || is_attr_writer_family(n));
}
/* Whether Spinel's class-body `attribute` and `attributes` declare
   accessors: not in a program that defines a method of either name, whose
   own method a class-body call runs, as in CRuby (Module has neither). */
static int g_attr_synonyms_on = 1;
void attr_synonyms_set(int on) { g_attr_synonyms_on = on; }
static int is_attr_synonym(const char *n) {
  return g_attr_synonyms_on && (sp_streq(n, "attribute") || sp_streq(n, "attributes"));
}
int is_attr_decl_reader(const char *n) {
  return n && (sp_streq(n, "attr") || is_attr_reader_family(n) || is_attr_synonym(n));
}
int is_attr_decl_writer(const char *n) {
  return n && (is_attr_writer_family(n) || is_attr_synonym(n));
}
/* A call that may declare a writer: the writer declarations, and `attr`
   (whose `attr :x, true` form is one) */
int is_attr_may_write(const char *n) {
  return n && (is_attr_decl_writer(n) || sp_streq(n, "attr"));
}
/* The class-body declarations that run no code of the class's own: a
   visibility change (of instance methods, class methods or constants), an
   attribute, a mixin, an alias, or a method undefined or removed */
int is_class_declaration_call(const char *n) {
  return n && (visibility_of_name(n) || class_method_vis_of_name(n) || is_const_visibility_name(n) ||
               is_attr_decl_reader(n) || is_attr_decl_writer(n) || is_mixin_call(n) || is_alias_method_name(n) ||
               is_undef_method_name(n) || is_remove_method_name(n));
}
int class_method_vis_of_name(const char *n) {
  return !n ? 0 : sp_streq(n, "private_class_method") ? BVIS_PRIVATE : sp_streq(n, "public_class_method") ? BVIS_PUBLIC : 0;
}
int is_refine_name(const char *n) { return n && sp_streq(n, "refine"); }
/* The compiler's own enumerable helpers, which a receiverless call names the way
   a Kernel function is named */
int is_enum_helper_name(const char *n) {
  return n && (sp_streq(n, "__enum_pairs") || sp_streq(n, "__enum_count_int") || sp_streq(n, "__enum_named"));
}
int is_enum_item_helper(const char *n) { return n && sp_streq(n, "__enum_item"); }
/* The receiverless calls the compiler writes for itself and codegen emits by name (no Kernel row holds them) */
int is_codegen_intrinsic_name(const char *n) {
  return bn_has(n, BN_CODEGEN_INTRINSIC_NAME);
}
/* The calls by which a method body changes what the load record holds:
   ones that define, undefine or set methods, constants or variables, mix
   a module in or refine, load a file, or run code it cannot follow from
   the call (a send, an eval, a block or proc called) */
int is_load_effect_call(const char *n) {
  return n && (visibility_of_name(n) || class_method_vis_of_name(n) || is_method_naming_call(n) || is_mixin_call(n) || is_refine_name(n) ||
               is_using_name(n) || is_code_eval_name(n) || is_eval_exec_family(n) || is_rebinding_reach_call(n) ||
               is_const_set_name(n) || is_remove_const_name(n) || is_const_visibility_name(n) || is_cvar_write_name(n) ||
               is_ivar_remove_name(n) || is_file_load_name(n));
}
int is_using_name(const char *n) { return n && sp_streq(n, "using"); }
int is_remove_const_name(const char *n) { return n && sp_streq(n, "remove_const"); }
/* private_constant public_constant deprecate_constant */
int is_const_visibility_name(const char *n) {
  static const char *const names[] = { "private_constant", "public_constant", "deprecate_constant", NULL };
  return n && builtin_name_in(n, names);
}
/* class_variable_set remove_class_variable */
int is_cvar_write_name(const char *n) { return n && (sp_streq(n, "class_variable_set") || sp_streq(n, "remove_class_variable")); }
int is_cvar_set_name(const char *n) { return n && sp_streq(n, "class_variable_set"); }
int is_cvar_get_name(const char *n) { return n && sp_streq(n, "class_variable_get"); }
int is_cvar_defined_name(const char *n) { return n && sp_streq(n, "class_variable_defined?"); }
int is_cvar_remove_name(const char *n) { return n && sp_streq(n, "remove_class_variable"); }
/* class_variable_get class_variable_set class_variable_defined?: the
   reflection on one class variable of self's class, by its name */
int is_cvar_reflection_name(const char *n) {
  static const char *const names[] = { "class_variable_get", "class_variable_set", "class_variable_defined?",
                                       "remove_class_variable", NULL };
  return n && builtin_name_in(n, names);
}
int is_hook_protocol_name(const char *n) {
  return n && (sp_streq(n, "append_features") || sp_streq(n, "extend_object") || sp_streq(n, "prepend_features"));
}

/* $!: the exception being handled, nil outside a rescue. */
int is_errinfo_gvar_name(const char *n) { return n && sp_streq(n, "$!"); }

int is_noarg_display_name(const char *n) {
  return n && (sp_streq(n, "to_s") || sp_streq(n, "inspect"));
}
int is_port_gvar_name(const char *n) {
  return n && (sp_streq(n, "$stdout") || sp_streq(n, "$stderr") || sp_streq(n, "$>"));
}
/* The globals whose write CRuby checks (a TypeError for a value of the wrong class: `$~ = 1`, `$/ = 1`, `$. = "x"`,
   `$stdout = 1`) or refuses (a NameError: `$$`, `$?`, `$LOAD_PATH` and the rest are read-only), by their name with
   the `$`. A write of one may raise, whatever the value (`$@ = 1` raises too, an ArgumentError, or a TypeError in a
   rescue, but it is not read-only). */
int is_checked_gvar_name(const char *n) {
  if (!n || n[0] != '$') return 0;
  return bn_has(n, BN_CHECKED_GVAR_NAME) || is_port_gvar_name(n) || is_program_name_global(n) ||
         is_load_path_global(n) || is_loaded_features_global(n);
}

int synth_stands_for(const char *name, int i, const char **proto) {
  /* the generator over #each (synth_to_enum_generators): the boxed
     receiver's first, take, include?, lazy, blockless windows and
     each_with_index, and find_index run it (sp_obj_each_gen) */
  static const char *const noarg_to_s[] = { "to_s" };
  static const char *const noarg_inspect[] = { "inspect" };
  static const char *const enum_to_a[] = { "each", "to_a", "deconstruct" };
  static const char *const to_enum_each[] = {
    "first", "take", "include?", "member?", "lazy",
    "each_slice", "each_cons", "each_with_index", "find_index",
  };
  static const struct { const char *name; const char *const *protos; int n; } tbl[] = {
    { "__noarg to_s",    noarg_to_s,    (int)(sizeof noarg_to_s / sizeof noarg_to_s[0]) },
    { "__noarg inspect", noarg_inspect, (int)(sizeof noarg_inspect / sizeof noarg_inspect[0]) },
    { "__enum_to_a",     enum_to_a,     (int)(sizeof enum_to_a / sizeof enum_to_a[0]) },
    { "__to_enum_each",  to_enum_each,  (int)(sizeof to_enum_each / sizeof to_enum_each[0]) },
  };
  if (!name || i < 0) return 0;
  for (size_t k = 0; k < sizeof tbl / sizeof tbl[0]; k++) {
    if (sp_streq(name, tbl[k].name)) {
      if (i >= tbl[k].n) return 0;
      if (proto) *proto = tbl[k].protos[i];
      return 1;
    }
  }
  return 0;
}
int is_method_list_call(const char *n) {
  return n && (sp_streq(n, "attr") || is_attr_reader_family(n) || is_attr_writer_family(n) ||
               sp_streq(n, "remove_method") || sp_streq(n, "undef_method"));
}

/* The standard library's top-level names: a program that requires one
   reaches it from anywhere */
int is_stdlib_const_name(const char *n) {
  return bn_has(n, BN_STDLIB_CONST_NAME);
}

/* A name CRuby (or a library spinel provides) answers at the top level: the classes and modules, and the
   constants of is_runtime_const_name (listed here by name, but DATA, which a program has only with __END__). */
int is_toplevel_const_name(const char *n) {
  if (!n) return 1;
  BnTraits t = bn_traits(n);
  if (BN_TEST(t, BN_TOPLEVEL_CONST_NAME) || BN_TEST(t, BN_STDLIB_CONST_NAME)) return 1;
  return builtin_class_id(n) != 0 || is_builtin_class_name(n) || is_builtin_module_name(n) ||
         is_builtin_exception_name(n);
}

/* A builtin ancestor with no constants of its own (CRuby 4.0's
   `K.constants - Object.constants` is empty): the user's reopenings are all
   it can contribute. Any other builtin ancestor may answer the name itself. */
int is_constless_builtin_name(const char *n) {
  if (!n) return 0;
  if (bn_has(n, BN_CONSTLESS_BUILTIN_NAME)) return 1;
  return is_builtin_exception_name(n) && !strchr(n, ':');
}

/* The builtin classes whose allocator CRuby leaves undefined: `K.allocate`
   raises TypeError "allocator undefined for K" (checked against CRuby 4.0 by
   test/allocate_undefined_allocator_builtins.rb). Rational and Complex undef
   `allocate` itself (NoMethodError), so they are not here; String, Array,
   Hash and Object answer an instance. Both the static `K.allocate` and the
   runtime's dispatch on a class value read this list. */
static const char *const allocator_undefined_names[] = {
  "Integer", "Float", "Symbol", "NilClass", "TrueClass", "FalseClass", "Proc", "Thread", "Struct", "Data", NULL
};
int is_allocator_undefined_class(const char *n) {
  return bn_has(n, BN_ALLOCATOR_UNDEFINED_CLASS);
}
const char *allocator_undefined_class_at(int i) {
  return i >= 0 && i < (int)(sizeof allocator_undefined_names / sizeof *allocator_undefined_names) - 1 ? allocator_undefined_names[i] : NULL;
}

/* The methods Kernel defines private (sp_kernel_private.h). */
/* The count Kernel's private function m expects, as CRuby's ArgumentError words it, where argc is fewer than it
   takes (a send of it on an object whose class has no method of the name); NULL where argc is enough, or for a
   function that raises otherwise (format's "too few arguments") or one this table does not hold. */
static const struct { const char *name; int min; const char *expected; } kernel_fn_counts[] = {
  {"spawn", 1, "1+"}, {"exec", 1, "1+"}, {"system", 1, "1+"}, {"load", 1, "1..2"}, {"require", 1, "1"},
  {"require_relative", 1, "1"}, {"autoload", 2, "2"}, {"select", 1, "1..4"}, {"putc", 1, "1"},
  {"Integer", 1, "1..2"}, {"Float", 1, "1"}, {"String", 1, "1"}, {"Array", 1, "1"}, {"Hash", 1, "1"},
  {"Rational", 1, "1..2"}, {"Complex", 1, "1..2"}, {"throw", 1, "1..2"}, {"open", 1, "1..3"},
  {"trap", 1, "1..2"}, {"test", 2, "2..3"}, {"eval", 1, "1..4"},
};
const char *kernel_fn_too_few(const char *m, int argc) {
  for (size_t i = 0; m && i < sizeof kernel_fn_counts / sizeof kernel_fn_counts[0]; i++)
    if (sp_streq(m, kernel_fn_counts[i].name)) return argc < kernel_fn_counts[i].min ? kernel_fn_counts[i].expected : NULL;
  return NULL;
}
/* The i-th name kernel_fn_too_few holds, NULL past the last */
const char *kernel_fn_counted_at(int i) {
  return i >= 0 && (size_t)i < sizeof kernel_fn_counts / sizeof kernel_fn_counts[0] ? kernel_fn_counts[i].name : NULL;
}
int kernel_private_method(const char *name) {
  return bn_has(name, BN_KERNEL_PRIVATE);
}
/* The names the program's aliases of Kernel functions give every object
   (`alias say puts` at the top level): private methods too, for the
   NoMethodError an explicit receiver gets */
static char *kernel_fn_aliases[32];
int kernel_fn_alias_name(const char *name);
static int nkernel_fn_aliases;
void kernel_fn_alias_add(const char *name) {
  if (!name || kernel_fn_alias_name(name) || nkernel_fn_aliases >= 32) return;
  kernel_fn_aliases[nkernel_fn_aliases++] = strdup(name);
}
int kernel_fn_alias_name(const char *name) {
  for (int i = 0; name && i < nkernel_fn_aliases; i++) if (sp_streq(kernel_fn_aliases[i], name)) return 1;
  return 0;
}
/* ...the i-th of them, NULL past the last */
const char *kernel_private_method_at(int i) {
  static const char *const names[] = {
#define X(n) n,
    SP_KERNEL_PRIVATE(X)
#undef X
    NULL
  };
  return i >= 0 && i < (int)(sizeof names / sizeof *names) ? names[i] : NULL;
}

int is_block_value_dropped_iter(const char *n) {
  return is_block_loop_method(n) || is_each_walk(n) || is_each_window(n) || is_str_each_iter(n) ||
         is_hash_key_value_each(n) || sp_streq(n, "each_pair") || sp_streq(n, "each_with_object");
}

/* The Class/Module surface every class object carries, `new` included (a
   MODULE object answers everything here except `new`, which its callers gate).
   One list, so a core class object and a user one answer alike (#3494). */
/* Class's public instance methods beyond Object's, from ruby 4.0.1 */
static const char *const cls_uni[] = {
  "new", "allocate", "attached_object", "subclasses", "superclass",
  "<", "<=", ">", ">=", "alias_method", "ancestors", "attr", "attr_accessor",
  "attr_reader", "attr_writer", "autoload", "autoload?", "class_eval", "class_exec",
  "class_variable_defined?", "class_variable_get", "class_variable_set",
  "class_variables", "const_defined?", "const_get", "const_missing", "const_set",
  "const_source_location", "constants", "define_method", "deprecate_constant",
  "include", "include?", "included_modules", "instance_method", "instance_methods",
  "method_defined?", "module_eval", "module_exec", "name", "prepend",
  "private_class_method", "private_constant", "private_instance_methods",
  "private_method_defined?", "protected_instance_methods", "protected_method_defined?",
  "public_class_method", "public_constant", "public_instance_method",
  "public_instance_methods", "public_method_defined?", "refinements",
  "remove_class_variable", "remove_method", "set_temporary_name", "singleton_class?",
  "undef_method", "undefined_instance_methods", NULL };
int class_object_universal_method(const char *qm) {
  return bn_has(qm, BN_CLASS_OBJ_UNIVERSAL);
}
/* ...the i-th of them, NULL past the last (the run-time helper's list, emit_class_value_responds_helper) */
const char *class_object_universal_name(int i) {
  return cls_uni[i];
}
/* The ones a module object does not have: they are Class's own. */
int class_only_method(const char *qm) {
  return bn_has(qm, BN_CLASS_ONLY_METHOD);
}
/* Class's or Module's private instance methods beyond Object's, which a
   class object answers only to respond_to?(name, true). Not
   ruby2_keywords, which spinel refuses (docs/limitations.md): code guarded
   by respond_to?(:ruby2_keywords, true) skips it. */
int class_object_private_method(const char *qm, int is_module) {
  if (!qm) return 0;
  BnTraits t = bn_traits(qm);
  if (BN_TEST(t, BN_CLASS_OBJ_PRIV_BOTH)) return 1;
  return is_module ? BN_TEST(t, BN_CLASS_OBJ_PRIV_MODULE) : sp_streq(qm, "inherited");
}
/* Does a class object (a module's when is_module) answer `qm` with one of
   Class's or Module's own methods, public or private: what a bare call in
   its body or in one of its class methods reaches? */
int class_object_answers_builtin(const char *qm, int is_module) {
  if (class_object_universal_method(qm)) return !(is_module && class_only_method(qm));
  return class_object_private_method(qm, is_module);
}
/* Does a class object (a module's when is_module; an Exception class's when exc; a Struct's or Data's
   class when record is 1 or 2) answer respond_to?(qm) with one of its builtin class methods? */
int class_object_builtin_responds(const char *qm, int is_module, int exc, int record) {
  /* A module's `module_function` methods are recorded class-level, the
     program's (cplan_class_responds). Its plain `def m` are instance methods,
     which the module object itself does NOT respond to -- answering true for
     those made `Greeter.respond_to?(:greet)` disagree with CRuby (#3467). */
  /* builtin Class/Module methods every class object inherits; a module
     lacks Class's own (`new`, `superclass`, ...) */
  if (class_object_universal_method(qm)) return !(is_module && class_only_method(qm));
  /* Exception's class-level `exception` */
  if (is_exception_ctor_name(qm) && exc) return 1;
  /* A Struct or Data CLASS object answers its record class's own builtins
     (is_record_class_cmethod: `members`, a Struct's `keyword_init?`, ...)
     the way its instances answer theirs (#3482), before a program's def of
     one as after it, an anonymous `Struct.new(...)` too */
  return record && is_record_class_cmethod(qm, record == 2);
}

/* CRuby's own instance methods of each core class and module with their
   visibility, the ones it undefines (CORE_VIS_UNDEF: Complex#floor, which
   CRuby's lookup stops at with no method), and its ancestors
   (core_class_methods.inc, written by tools/gen_method_names.rb) */
enum { CORE_VIS_UNDEF = 8 };
#define CCM(k, m, v) { k, m, v },
#define CCU(k, m) { k, m, CORE_VIS_UNDEF },
#define CCA(k, a)
static const struct { const char *cls, *m; int vis; } core_cls_methods[] = {
#include "core_class_methods.inc"
  { NULL, NULL, 0 }
};
#undef CCM
#undef CCU
#undef CCA
#define CCM(k, m, v)
#define CCU(k, m)
#define CCA(k, a) { k, a },
static const struct { const char *cls, *anc; } core_cls_ancestors[] = {
#include "core_class_methods.inc"
  { NULL, NULL }
};
#undef CCM
#undef CCU
#undef CCA

/* Open-addressing hash tables built once over the static core_cls_methods and
   core_cls_ancestors tables so core_own_vis, core_class_ancestors, and
   core_method_name_any run in O(1) instead of scanning thousands of rows. */
static int *core_vis_ht = NULL;
static unsigned core_vis_mask = 0;
static int *core_anc_ht = NULL;
static unsigned core_anc_mask = 0;
static const char **core_mname_ht = NULL;
static unsigned core_mname_mask = 0;
static int core_tables_ready = 0;

static inline unsigned core_hash_n(const char *s, size_t n) {
  return sp_strnhash(s, (unsigned)n);
}

static void core_tables_init(void) {
  if (core_tables_ready) return;
  size_t nm = 0, na = 0;
  while (core_cls_methods[nm].cls) nm++;
  while (core_cls_ancestors[na].cls) na++;
  size_t vcap = 16; while (vcap < nm * 4) vcap <<= 1;
  size_t acap = 16; while (acap < na * 4) acap <<= 1;
  size_t mcap = 16; while (mcap < nm * 4) mcap <<= 1;
  core_vis_ht = sp_xmalloc(vcap * sizeof(int));
  core_anc_ht = sp_xmalloc(acap * sizeof(int));
  core_mname_ht = sp_xcalloc(mcap, sizeof(const char *));
  memset(core_vis_ht, -1, vcap * sizeof(int));
  memset(core_anc_ht, -1, acap * sizeof(int));
  core_vis_mask = (unsigned)(vcap - 1);
  core_anc_mask = (unsigned)(acap - 1);
  core_mname_mask = (unsigned)(mcap - 1);
  for (size_t i = 0; i < nm; i++) {
    const char *c = core_cls_methods[i].cls, *m = core_cls_methods[i].m;
    unsigned h = (core_hash_n(c, strlen(c)) ^ (sp_strhash(m) * 2654435761u)) & core_vis_mask;
    while (core_vis_ht[h] >= 0) {
      int k = core_vis_ht[h];
      if (sp_streq(core_cls_methods[k].m, m) && sp_streq(core_cls_methods[k].cls, c)) break;
      h = (h + 1) & core_vis_mask;
    }
    if (core_vis_ht[h] < 0) core_vis_ht[h] = (int)i;
    if (core_cls_methods[i].vis != CORE_VIS_UNDEF) {
      unsigned mh = sp_strhash(m) & core_mname_mask;
      while (core_mname_ht[mh] && !sp_streq(core_mname_ht[mh], m)) mh = (mh + 1) & core_mname_mask;
      if (!core_mname_ht[mh]) core_mname_ht[mh] = m;
    }
  }
  for (size_t i = 0; i < na; i++) {
    const char *c = core_cls_ancestors[i].cls;
    unsigned h = sp_strhash(c) & core_anc_mask;
    while (core_anc_ht[h] >= 0) {
      if (sp_streq(core_cls_ancestors[core_anc_ht[h]].cls, c)) break;
      h = (h + 1) & core_anc_mask;
    }
    if (core_anc_ht[h] < 0) core_anc_ht[h] = (int)i;
  }
  core_tables_ready = 1;
}

static int core_own_vis(const char *cls, size_t cl, const char *m, const char **owner) {
  if (!cls || !m) return 0;
  if (!core_tables_ready) core_tables_init();
  unsigned h = (core_hash_n(cls, cl) ^ (sp_strhash(m) * 2654435761u)) & core_vis_mask;
  for (int i; (i = core_vis_ht[h]) >= 0; h = (h + 1) & core_vis_mask) {
    if (core_cls_methods[i].m[0] == m[0] && sp_streq(core_cls_methods[i].m, m) &&
        !strncmp(core_cls_methods[i].cls, cls, cl) && !core_cls_methods[i].cls[cl]) {
      if (owner && core_cls_methods[i].vis != CORE_VIS_UNDEF) *owner = core_cls_methods[i].cls;
      return core_cls_methods[i].vis;
    }
  }
  return 0;
}

/* CRuby's ancestors of core class or module `cls`, nearest first and
   separated by spaces, or NULL where the table does not hold it */
const char *core_class_ancestors(const char *cls) {
  if (!cls) return NULL;
  if (!core_tables_ready) core_tables_init();
  unsigned h = sp_strhash(cls) & core_anc_mask;
  for (int i; (i = core_anc_ht[h]) >= 0; h = (h + 1) & core_anc_mask)
    if (sp_streq(core_cls_ancestors[i].cls, cls)) return core_cls_ancestors[i].anc;
  return NULL;
}

/* The ancestor at p in a core_class_ancestors list: its length in *len, and
   the next one, NULL after the last (core_method_vis, cu_name_absent) */
const char *core_ancestor_step(const char *p, size_t *len) {
  const char *e = strchr(p, ' ');
  *len = e ? (size_t)(e - p) : strlen(p);
  return e ? e + 1 : NULL;
}

/* Is name a member of this space-separated list of core ancestors? */
int core_ancestry_contains(const char *ancestors, const char *name) {
  if (!name) return 0;
  size_t len = strlen(name);
  for (const char *p = ancestors; p && *p;) {
    size_t n;
    const char *next = core_ancestor_step(p, &n);
    if (n == len && strncmp(p, name, n) == 0) return 1;
    p = next;
  }
  return 0;
}

/* Calls f(ud, m, vis) for each instance method core class or module `cls`
   (its first `cl` bytes) defines itself, in the table's order */
void core_own_methods_each(const char *cls, size_t cl, void (*f)(void *, const char *, int), void *ud) {
  for (int i = 0; core_cls_methods[i].cls; i++)
    if (strlen(core_cls_methods[i].cls) == cl && !strncmp(core_cls_methods[i].cls, cls, cl) &&
        core_cls_methods[i].vis != CORE_VIS_UNDEF)
      f(ud, core_cls_methods[i].m, core_cls_methods[i].vis);
}

/* ...and its undefs too, each with vis 0 (an undef ends the lookup of the name there) */
void core_own_methods_each_undef(const char *cls, size_t cl, void (*f)(void *, const char *, int), void *ud) {
  for (int i = 0; core_cls_methods[i].cls; i++)
    if (strlen(core_cls_methods[i].cls) == cl && !strncmp(core_cls_methods[i].cls, cls, cl))
      f(ud, core_cls_methods[i].m, core_cls_methods[i].vis == CORE_VIS_UNDEF ? 0 : core_cls_methods[i].vis);
}

/* Is `m` an instance method, of any visibility, of some core class or
   module in CRuby? */
int core_method_name_any(const char *m) {
  if (!m) return 0;
  if (!core_tables_ready) core_tables_init();
  unsigned mh = sp_strhash(m) & core_mname_mask;
  while (core_mname_ht[mh]) {
    if (sp_streq(core_mname_ht[mh], m)) return 1;
    mh = (mh + 1) & core_mname_mask;
  }
  return 0;
}

/* The visibility (1 public, 2 protected, 4 private) of instance method `m`
   of core class or module `cls` in CRuby, through its ancestors with
   `inherit` (only those above `cls` with 2, where its `super` looks); 0
   where it has none (an ancestor that undefines it ends the lookup there),
   -1 where the table does not hold `cls`. `owner`, when given, is set to
   the class or module that defines it. */
int core_method_vis(const char *cls, const char *m, int inherit, const char **owner) {
  const char *anc = core_class_ancestors(cls);
  if (!anc) return -1;
  if (!inherit) {
    int v = core_own_vis(cls, strlen(cls), m, owner);
    return v == CORE_VIS_UNDEF ? 0 : v;
  }
  size_t l;
  for (const char *p = *anc ? anc : NULL, *nx; p; p = nx) {
    nx = core_ancestor_step(p, &l);
    int v = inherit == 2 && p == anc ? 0 : core_own_vis(p, l, m, owner);
    if (v) return v == CORE_VIS_UNDEF ? 0 : v;
  }
  return 0;
}

/* The SP_VIS_* of a core_method_vis bit (1 public, 2 protected, 4
   private); -1 for none (0 or -1) */
int core_vis_of_bit(int bit) {
  return bit == 4 ? SP_VIS_PRIVATE : bit == 2 ? SP_VIS_PROTECTED : bit == 1 ? SP_VIS_PUBLIC : -1;
}
/* ...and core_method_vis's bit of SP_VIS_* vis; -1 for none */
int core_bit_of_vis(int vis) {
  return vis == SP_VIS_PRIVATE ? 4 : vis == SP_VIS_PROTECTED ? 2 : vis == SP_VIS_PUBLIC ? 1 : -1;
}

int core_method_undefined(const char *cls, const char *m) {
  return cls && m && core_own_vis(cls, strlen(cls), m, NULL) == CORE_VIS_UNDEF;
}

int is_object_space_name(const char *n) {
  return n && sp_streq(n, "ObjectSpace");
}

int is_pure_numeric_const(const char *mod, const char *name) {
  if (!mod || !name) return 0;
  if (sp_streq(mod, "Float"))
    return sp_streq(name, "INFINITY") || sp_streq(name, "NAN") || sp_streq(name, "MAX") ||
           sp_streq(name, "MIN") || sp_streq(name, "EPSILON");
  if (sp_streq(mod, "Math"))
    return sp_streq(name, "PI") || sp_streq(name, "E");
  return 0;
}

/* Is call id of an Enumerable method one that runs each before anything
   else it does (so that, with no each, it raises NoMethodError for each):
   with a block, all but those that return an Enumerator; without one, those
   that never return one. An argument CRuby reads before each runs changes
   the result (`first(0)` is [], `first(-1)` and `each_slice(0) { }` an
   ArgumentError), but for the methods that hand the argument on. */
int enum_call_runs_each_first(const NodeTable *nt, int id) {
  static const char *const lazy[] = { "chunk", "chunk_while", "slice_when", "slice_before", "slice_after", "lazy", NULL };
  static const char *const eager[] = { "to_a", "entries", "first", "min", "max", "minmax", "sum", "count", "include?",
    "member?", "sort", "tally", "none?", "any?", "all?", "one?", "to_h", "to_set", "uniq", "inject", "reduce", NULL };
  /* (the predicates' pattern, `any?(1)`, is only compared with what each yields) */
  static const char *const hands_on[] = { "include?", "member?", "count", "sum", "each_with_object", "inject", "reduce",
    "find", "detect", "any?", "all?", "none?", "one?", NULL };
  const char *name = nt_str(nt, id, "name");
  int ar;
  if (!name || !builtin_enumerable_arity(name, &ar)) return 0;
  int blk = nt_ref(nt, id, "block"), in_lazy = 0, in_eager = 0, in_hands = 0;
  for (int i = 0; lazy[i]; i++) in_lazy |= sp_streq(name, lazy[i]);
  for (int i = 0; eager[i]; i++) in_eager |= sp_streq(name, eager[i]);
  for (int i = 0; hands_on[i]; i++) in_hands |= sp_streq(name, hands_on[i]);
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  /* (find_index(obj) only compares obj with what each yields) */
  if (blk < 0 && ac == 1 && sp_streq(name, "find_index")) return 1;
  if (blk >= 0 ? in_lazy : !in_eager) return 0;
  /* (each_slice(n) and each_cons(n) with a block check n first: a literal n above 0 passes) */
  if (blk >= 0 && ac == 1 && (sp_streq(name, "each_slice") || sp_streq(name, "each_cons")))
    return nt_kind(nt, av[0]) == NK_IntegerNode && nt_int(nt, av[0], "value", 0) > 0;
  return !(ac > 1 || (ac == 1 && !in_hands));
}

/* What a call of an Enumerable method answers, on a class with no each,
   that the two tests around this one leave out: ENE_EMPTY for first(0) and
   take(0), which answer [] before each; ENE_ARGERR for a count CRuby
   refuses first (each_slice(0), each_cons(-1), first(-1), take(-1)), its
   message in *msg; ENE_EACH for a call that runs each with a count it
   passes (first(2), take(2)) or Arrays to zip; ENE_GEN for chunk_while,
   slice_when, slice_before, slice_after and chunk with a block, which
   answer an Enumerator over a generator; ENE_LAZY for lazy. */
int enum_call_no_each_form(const NodeTable *nt, int id, const char **msg) {
  const char *name = nt_str(nt, id, "name");
  if (!name) return ENE_NONE;
  int blk = nt_ref(nt, id, "block");
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  int lit = ac == 1 && nt_kind(nt, av[0]) == NK_IntegerNode;
  long long n = lit ? nt_int(nt, av[0], "value", 0) : 0;
  if (lit && (sp_streq(name, "each_slice") || sp_streq(name, "each_cons")) && n <= 0) {
    *msg = sp_streq(name, "each_slice") ? "invalid slice size" : "invalid size";
    return ENE_ARGERR;
  }
  if (blk < 0 && lit && (sp_streq(name, "first") || sp_streq(name, "take"))) {
    if (n < 0) { *msg = "attempt to take negative size"; return ENE_ARGERR; }
    return n == 0 ? ENE_EMPTY : ENE_EACH;
  }
  if (sp_streq(name, "zip") && ac > 0 && (blk < 0 || nt_kind(nt, blk) == NK_BlockNode)) {
    for (int i = 0; i < ac; i++) if (nt_kind(nt, av[i]) != NK_ArrayNode) return ENE_NONE;
    return ENE_EACH;
  }
  if (ac == 0 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode &&
      (sp_streq(name, "chunk_while") || sp_streq(name, "slice_when") || sp_streq(name, "slice_before") ||
       sp_streq(name, "slice_after") || sp_streq(name, "chunk")))
    return ENE_GEN;
  if (ac == 0 && blk < 0 && sp_streq(name, "lazy")) return ENE_LAZY;
  return ENE_NONE;
}

/* Is call id a blockless call of an Enumerable method that answers an
   Enumerator without running each (`b.map`, `b.each_slice(2)`): with no
   argument, or one CRuby checks first that a literal passes (each_slice(n)
   and each_cons(n), n above 0) or only keeps (each_with_object(memo))? */
int enum_call_blockless_enumerator(const NodeTable *nt, int id) {
  static const char *const plain[] = { "map", "collect", "flat_map", "collect_concat", "select", "filter",
    "filter_map", "reject", "find_all", "partition", "group_by", "min_by", "max_by", "minmax_by", "sort_by",
    "each_with_index", "each_entry", "find", "detect", "find_index", "take_while", "drop_while", "chunk",
    "reverse_each", NULL };
  const char *name = nt_str(nt, id, "name");
  if (!name || nt_ref(nt, id, "block") >= 0) return 0;
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  if (ac == 0) {
    for (int i = 0; plain[i]; i++) if (sp_streq(name, plain[i])) return 1;
    return 0;
  }
  if (ac != 1) return 0;
  if (sp_streq(name, "each_with_object")) return 1;
  if (sp_streq(name, "each_slice") || sp_streq(name, "each_cons"))
    return nt_kind(nt, av[0]) == NK_IntegerNode && nt_int(nt, av[0], "value", 0) > 0;
  return 0;
}
