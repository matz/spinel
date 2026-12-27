#ifndef SP_ARGF_H
#define SP_ARGF_H
/* sp_argf.h -- ARGV/ARGF state + cold accessors.
 *
 * sp_argv is populated by the generated main() (codegen emits
 * `sp_argv.len = argc - 1; sp_argv.data = ...` directly), so its storage
 * stays defined in the generated TU -- just non-static now, resolved at
 * the final link the same way lib/sp_core.c reaches sp_sprintf. sp_argf_obj
 * (ARGF's single-instance read cursor) follows the same pattern.
 */
#include "sp_types.h"   /* sp_int */
#include "sp_gc.h"      /* sp_static_gc_hdr */
#include <stdio.h>      /* FILE */

typedef struct{const char**data;sp_int len;}sp_Argv;
extern sp_Argv sp_argv;               /* defined in the generated TU */

typedef struct { FILE *cur; int started; const char *fname; } sp_Argf;
/* A static that a boxed value may hold has the header of an object ahead of it (sp_static_gc_hdr, sp_gc.h):
   freeze and frozen? read and write it, and the collector leaves it alone. */
typedef struct { sp_static_gc_hdr g; sp_Argf o; } sp_static_argf;
_Static_assert(offsetof(sp_static_argf, o) == sizeof(sp_gc_hdr), "the header must sit immediately before ARGF");
extern sp_static_argf sp_argf_box;     /* defined in the generated TU */
#define sp_argf_obj (sp_argf_box.o)
/* `$-i` (-i): ARGF edits the files it reads in place, the suffix of each
   backup ("" for none); NULL, the default, reads them as they are */
extern const char *sp_argf_inplace;

/* ENV: the process environment has no state of its own to hold; the object
   is what the ENV value points at, so that it has an identity, can share a
   slot with nil and boxes under SP_BUILTIN_ENV. */
typedef struct { char unused; } sp_env_object;
typedef struct { sp_static_gc_hdr g; sp_env_object o; } sp_static_env;
_Static_assert(offsetof(sp_static_env, o) == sizeof(sp_gc_hdr), "the header must sit immediately before ENV");
extern sp_static_env sp_env_box;       /* defined in the generated TU */
#define sp_env_obj (sp_env_box.o)

/* the ARGV-as-poly-array materialization cache: allocated lazily by
   sp_get_ARGV (lib/sp_cold.c), read by sp_re_mark_globals's GC root scan
   (spinel_rt.h) -- extern so both sides see the same object. */
extern sp_StrArray *sp_argv_array_cache;

sp_StrArray *sp_get_ARGV(void);
/* ARGV as the general Array, for a program that stores another value into
   it: built from sp_get_ARGV's Strings the first time (sp_get_ARGV_poly,
   lib/sp_poly_cold.c), then the one ARGV every read reaches. The cache is a
   sp_PolyArray, marked with the runtime's roots; ARGF takes its files off it
   through sp_argv_poly_shift, which answers 0 when it is empty, else 1 with
   the String it took off the front (a name that is no String raises). */
extern void *sp_argv_poly_cache;
extern int (*sp_argv_poly_shift)(sp_strelem *out);

/* $LOADED_FEATURES (`$"`): an Array of Strings the program reads and pushes
   onto. It starts empty: the files the program requires were compiled into
   it rather than loaded as it runs, so none is listed. Allocated lazily by
   sp_get_loaded_features (lib/sp_cold.c) and marked with the runtime
   globals, as ARGV's array is. */
extern sp_StrArray *sp_loaded_features_cache;
sp_StrArray *sp_get_loaded_features(void);
/* `require path` with a path known only at run time names a file the program
   was compiled with, found as CRuby finds one.
   A path is
     - absolute: that file;
     - `./` or `../`: relative to the current directory, expanded then;
     - `require_relative`'s (`rel`): relative to `dir`, the requiring file's
       directory;
     - bare: searched along $LOAD_PATH as it stands when the require runs, in
       order. An entry names a file of the program by its absolute path; the
       entry that is the compiler's feature root (sp_load_path_seed) also
       names the features the compiler's rule for a literal `require "x"`
       maps to a file (`bare`, newline-separated), the native libraries and
       the features loaded already.
   A candidate is
     - a file of the program (`top`): its absolute path without ".rb"; the
       program's Kernel#require or Kernel#require_relative (`require`, so the
       load has its frame) runs it the first time, answering true, and
       answers false after;
     - a native library (`loaded` only): its feature; its flag answers true
       the first time;
     - a feature loaded already (neither): its feature; false.
   Any other path raises CRuby's LoadError. Answers whether this call ran
   the file.
   A file that defines (`defines`, prog_file_defines) has its methods and
   classes placed at its literal load. A require the load model does not
   see (`unplaced`: a computed-name send of require, a CallNode require)
   cannot run it ahead of that load: one that would raises
   NotImplementedError (not where the file's load began and raised); once
   the file has run it answers false, as any require does. */
typedef struct { const char *path; const char *bare; int *loaded; void (*top)(void); int defines; } sp_LoadCand;
/* A load that began and raised (sp_load_file) is retried by such a require,
   as CRuby retries it: the file's literal load has been reached. */
void sp_load_note_failed(int *loaded);
int sp_load_failed(const int *loaded);
int sp_require_search(const char *path, const sp_LoadCand *cands, int n, const char *dir, int rel, int unplaced,
                      int (*require)(const char *, int *, void (*)(void)));
/* What $LOAD_PATH holds as the program starts, under the graph model, as
   CRuby's does: the directories from -I, as File.expand_path gives them
   (against the directory the program was compiled in), in order, then the
   compiler's feature root (the place CRuby's own library directories take,
   so a directory the program appends comes after it and one it puts in front
   comes before). The strings are static; the array is made when the program
   first reads $LOAD_PATH or searches it. */
void sp_load_path_seed(const char *const *dirs, int n, const char *feature_root);
/* The LoadError of a require that loads nothing, as CRuby raises it: the
   message names the feature, and LoadError#path answers it. */
SP_NORETURN void sp_raise_load_error(const char *feature);

/* $LOAD_PATH (`$:`, `$-I`): an Array of Strings the program reads and
   changes. It starts empty (under the graph model, as sp_load_path_seed
   gives it): requires are resolved when the program is compiled, so there
   is no directory to look in as it runs, and a change the program makes to
   it looks nothing up, except for a path computed when the require runs
   (sp_require_search). Allocated and marked as
   $LOADED_FEATURES' array is. */
extern sp_StrArray *sp_load_path_cache;
/* Called ahead of each read of the Array: an interpreter in the program has a
   $LOAD_PATH of its own, and brings this one up to it (Fluxpinel). */
extern void (*sp_load_path_hook)(void);
/* Set by a read, and it stays: whoever read the Array can keep and change it. */
extern int sp_load_path_read;
sp_StrArray *sp_get_load_path(void);
int sp_argf_ensure(void);
const char *sp_argf_gets(void);
const char *sp_argf_read(void);
sp_StrArray *sp_argf_readlines(void);
const char *sp_argf_gets_limit(const char *sep, sp_oint limit, sp_bool chomp);
sp_StrArray *sp_argf_readlines_sep(const char *sep, sp_int limit, sp_bool chomp);
const char *sp_argf_filename(void);
sp_bool sp_argf_eof(void);

#endif
