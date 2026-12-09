/* pre_const.h -- compile-time target platform, -D defines, and pure
 * constant-branch evaluation shared by the parser (before require
 * resolution) and analysis (desugar_engine_branches). */
#ifndef SPINEL_PRE_CONST_H
#define SPINEL_PRE_CONST_H

#include <stddef.h>
#include "ct_value.h"

/* Target platform string (matching lib/spinel_rt.h's SP_RUBY_ARCH "-" SP_RUBY_OS). */
void sp_pre_set_target_platform(const char *platform);
int sp_pre_target_platform_known(void);
const char *sp_pre_target_host_os(void);
const char *sp_pre_rbconfig_value(const char *key, size_t len);
int sp_pre_is_hash_mutator(const char *name, size_t len);
int sp_pre_eval_regexp_match(const Mv *str, const char *src, size_t len,
                             int ignore_case, const char *op, Mv *out);

/* CLI -D NAME[=VALUE] compile-time constants. */
int sp_pre_define_cli(const char *spec, char *err, size_t err_cap);
int sp_pre_define_count(void);
const char *sp_pre_define_name(int idx);
const Mv *sp_pre_define_val(int idx);
int sp_pre_define_index(const char *name, size_t len);

/* Look up a provably fixed compile-time constant (RUBY_ENGINE, RUBY_PLATFORM,
 * RUBY_VERSION, or a non-shadowed -D constant). Returns 1 if resolved. */
int sp_pre_lookup_const(const char *name, size_t len,
                        int allow_engine, int allow_platform, int allow_version,
                        const unsigned char *def_shadowed, Mv *out);

/* Is `defined?(name)` / `Object.const_defined?(:name)` provably true on every
 * run of this target before any require executes? Conservative: returns 1 only
 * when provably defined, -1 otherwise (never returns 0 before require loading). */
int sp_pre_defined_const_fixed(const char *name, size_t len, int has_remove_const);

/* Is `op` one of the core String/Integer/Object predicate methods folded here? */
int sp_pre_is_folded_op(const char *op);

/* Is `name` a core class/module whose reopening can change a folded op? */
int sp_pre_is_core_op_owner(const char *name, size_t len);
/* `$~`, and the globals that read through it (`$&`, `` $` ``, `$'`, `$+`): a
   match sets them for its frame */
int sp_pre_is_match_global(const char *name, size_t len);

/* Pure evaluation of String#start_with? / String#end_with? on compile-time values. */
int sp_pre_eval_str_affix(const Mv *recv, int is_start,
                          const Mv *args, int nargs, Mv *out);

#endif
