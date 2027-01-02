/* spinel_parse_internal.h -- shared Prism helpers and sub-unit declarations
 * internal to spinel_parse.c and its standalone parser sub-units
 * (prism_eval.c, sp_snippet.c, parse_errors.c, inline_rbs.c). */
#ifndef SPINEL_PARSE_INTERNAL_H
#define SPINEL_PARSE_INTERNAL_H

#include <stddef.h>
#include <string.h>
#include <prism.h>
#include "types.h"
#include "node_table.h"
#include "ct_value.h"

/* ---- Prism constant-pool & integer helpers ------------------------------ */

/* Single seam for Prism constant-pool lookups (isolates Prism 2.0's opaque
   pm_parser_constant() API change to one helper). */
static inline const pm_constant_t *sp_pm_constant(const pm_parser_t *p, pm_constant_id_t id) {
  return pm_constant_pool_id_to_constant(&p->constant_pool, id);
}

static inline int sp_pm_name_is(const pm_parser_t *parser, pm_constant_id_t id, const char *word) {
  const pm_constant_t *name = sp_pm_constant(parser, id);
  size_t n = strlen(word);
  return name->length == n && memcmp(name->start, word, n) == 0;
}

static inline char *sp_pool_str(const pm_parser_t *p, pm_constant_id_t id) {
  if (id == 0) return sp_xstrdup("");
  const pm_constant_t *c = sp_pm_constant(p, id);
  char *buf = sp_xmalloc(c->length + 1);
  memcpy(buf, c->start, c->length);
  buf[c->length] = '\0';
  return buf;
}

/* Is `n` the constant read `name` (bare or top-level rooted `::name`)? */
static inline int sp_pm_const_is(const pm_parser_t *p, const pm_node_t *n, const char *name) {
  if (!n) return 0;
  if (PM_NODE_TYPE(n) == PM_CONSTANT_READ_NODE)
    return sp_pm_name_is(p, ((const pm_constant_read_node_t *)n)->name, name);
  if (PM_NODE_TYPE(n) == PM_CONSTANT_PATH_NODE) {
    const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)n;
    return !cp->parent && sp_pm_name_is(p, cp->name, name);
  }
  return 0;
}

/* Path-expression call shapes shared by prism_eval.c and spinel_parse.c. */
typedef enum {
  SP_PM_PATH_NONE = 0,
  SP_PM_PATH_DIR,          /* __dir__ or File.dirname(__FILE__) */
  SP_PM_PATH_EXPAND,       /* File.expand_path(path[, dir]) */
  SP_PM_PATH_EXPAND_FILE,  /* File.expand_path(path, __FILE__) */
  SP_PM_PATH_JOIN,         /* File.join(a, ...) */
  SP_PM_PATH_FREEZE        /* expr.freeze */
} SpPmPathCall;

static inline SpPmPathCall sp_pm_path_call(const pm_parser_t *p, const pm_call_node_t *c) {
  if (!c || c->block) return SP_PM_PATH_NONE;
  const pm_node_list_t *args = c->arguments ? &c->arguments->arguments : NULL;
  size_t argc = args ? args->size : 0;
  if (!c->receiver)
    return !argc && sp_pm_name_is(p, c->name, "__dir__") ? SP_PM_PATH_DIR : SP_PM_PATH_NONE;
  if (!argc && sp_pm_name_is(p, c->name, "freeze")) return SP_PM_PATH_FREEZE;
  if (!argc || !sp_pm_const_is(p, c->receiver, "File")) return SP_PM_PATH_NONE;
  if (argc == 1 && sp_pm_name_is(p, c->name, "dirname") &&
      PM_NODE_TYPE(args->nodes[0]) == PM_SOURCE_FILE_NODE)
    return SP_PM_PATH_DIR;
  if (sp_pm_name_is(p, c->name, "expand_path") && argc <= 2)
    return (argc == 2 && PM_NODE_TYPE(args->nodes[1]) == PM_SOURCE_FILE_NODE)
      ? SP_PM_PATH_EXPAND_FILE : SP_PM_PATH_EXPAND;
  if (sp_pm_name_is(p, c->name, "join")) return SP_PM_PATH_JOIN;
  return SP_PM_PATH_NONE;
}

/* Target-width integer decoding (defined in spinel_parse.c). */
long long sp_pm_int_value(const pm_integer_t *integer);
int sp_pm_int_overflows(const pm_integer_t *integer);

/* ---- prism_eval.c ------------------------------------------------------- */

typedef struct { char *name; Mv v; } PevVar;
typedef struct PevCtx PevCtx;
typedef struct {
  /* caller-specific nodes: constants, `defined?` */
  int (*node)(PevCtx *c, pm_node_t *n, Mv *out);
  /* optional full call override (NULL: use pev_eval_call) */
  int (*call)(PevCtx *c, pm_call_node_t *n, Mv *out);
} PevHooks;
struct PevCtx {
  const pm_parser_t *parser;
  PevVar *loc; int nloc, loc_cap;
  int full;               /* a table was full: the evaluation cannot be trusted */
  const PevHooks *hooks;
  /* the directory of the file the expression is in, where it is asked what
     path it builds: `__dir__`, `File.dirname(__FILE__)`, `File.join`,
     `File.expand_path` and `freeze` are known only then (NULL: they are not) */
  const char *dir;
  void (*expand)(char *path);   /* collapses the "." and ".." of what `File.expand_path` answers (NULL: kept) */
  const char *home;       /* the home directory, which `File.expand_path` reads for `~` (NULL: `~` is read as a name) */
  int null_byte;          /* 1: a String with a null byte, which CRuby takes for no path, is not known; 2 once one was met */
  /* the program's own answer for builtin method `name` of class `cls` ("File." for File's own methods): 1 and *out (NULL: not asked) */
  int (*own)(const PevCtx *c, const char *cls, const pm_constant_t *name, Mv *out);
  int raises;             /* a nil the program's own method answered reached a call that raises for it */
  void *user;             /* caller state for hooks */
  int depth;              /* recursion guard (max 64) */
  int borrow_str;         /* borrow PM_STRING_NODE bytes (s + slen) without malloc */
  int pre_mode;           /* restrict evaluation to constant-guard node subset */
  const unsigned char *own_calls;   /* [mv_call_index] the core methods the program defines itself (NULL: not asked) */
  int own_call;           /* the evaluation ran one of them as the builtin */
};

void pev_bind(PevCtx *c, const char *name, Mv v);
int pev_eval(PevCtx *c, pm_node_t *n, Mv *out);

/* ---- sp_snippet.c ------------------------------------------------------- */

/* 1 when parsed `root` reads the same spliced into a class/module body. */
int sp_snippet_graftable(const pm_parser_t *parser, const pm_node_t *root);

/* ---- parse_errors.c ----------------------------------------------------- */

typedef enum {
  SP_ERRORS_FORMAT_PLAIN = 1,
  SP_ERRORS_FORMAT_STYLE = 2,
  SP_ERRORS_FORMAT_COLOR = 3
} sp_errors_format_type_t;

sp_errors_format_type_t sp_stderr_errors_format_type(void);
pm_error_level_t sp_errors_format_path(const pm_parser_t *parser,
                                       const char *filepath, size_t filepath_length,
                                       pm_buffer_t *buffer,
                                       sp_errors_format_type_t format_type);

/* ---- inline_rbs.c ------------------------------------------------------- */

int sp_inline_rbs_any(pm_parser_t *parser);
void sp_inline_rbs_declare(pm_parser_t *parser, pm_node_t *root, int is_builtin);
int sp_inline_rbs_run(pm_parser_t *parser, pm_node_t *root,
                      const char *path, int fid, int is_builtin);
void sp_inline_rbs_emit(NodeTable *nt, const pm_node_t *node, int id);
void sp_inline_rbs_done(void);
void sp_inline_rbs_free(void);

#endif /* SPINEL_PARSE_INTERNAL_H */
