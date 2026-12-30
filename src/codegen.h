#ifndef SPINEL_CODEGEN_H
#define SPINEL_CODEGEN_H

#include "node_table.h"

/* Generate the full C translation unit for the program in `nt`.
   Returns a malloc'd NUL-terminated buffer (caller frees). Aborts the
   process with a diagnostic on an unsupported construct. */
char *codegen_program(const NodeTable *nt);

/* --check-traits / --dump-traits (ty_traits_check.c): compare the ty_traits
   table with the functions it summarizes, or print it from them, after the
   program's analysis, then stop */
extern int g_check_traits, g_dump_traits;

/* Write `text` to `path`: 1, or 0 with a warning on stderr */
int write_text_file(const char *path, const char *text);

/* --check-bop-arity: each builtin-op row with a count range of its own
   against the arity table's accepted counts for its class and name; the
   rows outside, reported on stderr */
int builtin_ops_arity_check(void);

/* Driver-configured codegen knobs (codegen.c / codegen_util.c) */
extern int g_no_root_elision;
extern int g_no_root_frame;
extern int g_opt_poll_hook;   /* --poll-hook */
extern int g_opt_level;
/* RUBY_DESCRIPTION for the compiled program, in the `ruby -v` shape:
   "spinel <RUBY_VERSION> (<release> revision <rev>)" (codegen appends the
   platform). */
extern const char *g_ruby_description;
extern int g_inline_hot;
extern int g_no_write_barrier;
/* A data file selected by --embed-file (any number of times) for whole-file library reads. */
int codegen_embed_file(const char *path);
/* --file-prefix-map OLD=NEW (any number of times): 0 for a spec with no OLD= */
int codegen_file_prefix_map(const char *spec);
enum { SP_OUT_PATH_MAX = 4352 };   /* the room a mapped path is written into */
/* path with a leading OLD a --file-prefix-map gives replaced (into buf), else path itself */
const char *codegen_out_path(const char *path, char *buf, size_t sz);
/* The i-th --file-prefix-map, in the order given; 0 past the last */
int codegen_file_prefix_map_at(int i, const char **old_p, const char **new_p);
/* Warn of each selected file no whole-file library read named, after codegen. */
void codegen_embed_report_unused(void);
extern const char *g_ext_init_name;
extern const char *g_ext_entries;
extern const char *g_ext_classes;
extern const char *g_ext_target;
extern const char *g_ext_feature;
extern char *g_ext_header_text;
extern char *g_ext_shim_text;
void unit_incremental_set(int on);   /* codegen_util.c: --incremental's unit pragmas */

#endif
