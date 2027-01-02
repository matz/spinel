/*
 * spinel_parse.c - Prism AST Serializer (C version)
 *
 * Equivalent to spinel_parse.rb but links with libprism directly.
 * Parses Ruby source and fills the compiler's NodeTable (node_table.h) as
 * it walks Prism's tree: each node gets the next id, its type and its named
 * string / int / float / ref / array fields. nt_dump prints the table in the
 * text form docs/internals/AST.md describes (--dump-ast).
 *
 * Build: linked into the compiler binary (build/csrc/sp_parse_lib.o).
 */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>      /* readlink: resolve the executable for gem lookup */
#include <sys/stat.h>    /* stat: a require's file is a regular one */
#include <dirent.h>      /* opendir: the builtins/ a graph program may load */
#include <ctype.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h> /* _NSGetExecutablePath */
#endif
#include <prism.h>
#include "node_table.h"
#include "builtin_names.h"   /* the name layer: lowering rows, native classes, package facts */
#include "pre_const.h"       /* compile-time target platform, -D defines, constant-branch evaluator */
#include "spinel_parse_internal.h"

/* node_table.h names the node flags the passes read without including Prism;
   each must be the value Prism's own constant has. */
_Static_assert(NT_RANGE_EXCLUDE_END == PM_RANGE_FLAGS_EXCLUDE_END, "range exclude-end flag");
_Static_assert(NT_LOOP_BEGIN_MODIFIER == PM_LOOP_FLAGS_BEGIN_MODIFIER, "loop begin-modifier flag");
_Static_assert(NT_RE_IGNORE_CASE == PM_REGULAR_EXPRESSION_FLAGS_IGNORE_CASE, "regexp /i flag");
_Static_assert(NT_RE_EXTENDED == PM_REGULAR_EXPRESSION_FLAGS_EXTENDED, "regexp /x flag");
_Static_assert(NT_RE_MULTI_LINE == PM_REGULAR_EXPRESSION_FLAGS_MULTI_LINE, "regexp /m flag");
_Static_assert(NT_RE_ONCE == PM_REGULAR_EXPRESSION_FLAGS_ONCE, "regexp /o flag");
_Static_assert(NT_RE_EUC_JP == PM_REGULAR_EXPRESSION_FLAGS_EUC_JP, "regexp /e flag");
_Static_assert(NT_RE_ASCII_8BIT == PM_REGULAR_EXPRESSION_FLAGS_ASCII_8BIT, "regexp /n flag");
_Static_assert(NT_RE_WINDOWS_31J == PM_REGULAR_EXPRESSION_FLAGS_WINDOWS_31J, "regexp /s flag");
_Static_assert(NT_RE_UTF_8 == PM_REGULAR_EXPRESSION_FLAGS_UTF_8, "regexp /u flag");

#if defined(_WIN32)
char *sp_w32_overlay(char *content, const char *path);   /* lib/win32/sp_win32_driver.c */
int sp_w32_package_absent(const char *pkg);               /* lib/win32/sp_win32_driver.c */
#endif

/* ---- Flattener context ----
   All active per-flatten state lives in one struct so sp_parse_snippet_in can
   save and restore it in a single assignment instead of ~14 loose globals. */
typedef struct SpPreFileCtx SpPreFileCtx;
typedef struct SpLoadGraph SpLoadGraph;
typedef struct SpGraphFile SpGraphFile;
typedef struct { SpLoadGraph *g; SpGraphFile *r; int next; } SpGraphFlat;
typedef struct { int start_line; int file; int line; } SpDispSpan;

typedef struct {
  NodeTable *nt;               /* output table being filled */
  int next_id;                 /* next node id (node_counter) */
  const pm_parser_t *parser;   /* active Prism parser */
  const char *source_file;     /* entry script path (or snippet eval path) */
  int emit_end;                /* stamp node_end_line / node_end_col (--emit-types / --warn-widen) */
  int file;                    /* active file id in sp_file_table (0 = entry) */
  int builtin;                 /* 1 while flattening a builtins/ file */
  int bi_base;                 /* enclosing builtin def/top-stmt node id (-1 outside builtins/) */
  const pm_node_t *top_stmts;  /* top-level StatementsNode of active ProgramNode */
  int in_pattern;              /* inside a pattern-matching InNode */
  int in_basic_object;         /* nesting depth inside `class X < BasicObject` */
  const SpPreFileCtx *pre;     /* pre-analysis constant-branch context */
  SpGraphFlat sites;           /* require sites for the file being flattened */
  SpDispSpan *disp;            /* sorted `#<SPINEL_SOURCE>` display spans */
  int ndisp;
} SpFlatCtx;

static SpFlatCtx g_flat = { .source_file = "", .bi_base = -1 };
#define out_nt            (g_flat.nt)
#define node_counter      (g_flat.next_id)
#define g_parser          (g_flat.parser)
#define g_source_file     (g_flat.source_file)
#define g_emit_end        (g_flat.emit_end)
#define g_flat_file       (g_flat.file)
#define g_flat_builtin    (g_flat.builtin)
#define g_bi_base         (g_flat.bi_base)
#define g_in_pattern      (g_flat.in_pattern)
#define g_in_basic_object (g_flat.in_basic_object)
#define g_flat_pre        (g_flat.pre)
#define g_flat_sites      (g_flat.sites)

/* Lookup `#<SPINEL_SOURCE>` display override for physical 1-based line `bl`.
   Spans are sorted by start_line; returns NULL when no override applies. */
static const SpDispSpan *sp_disp_lookup(int bl) {
  int n = g_flat.ndisp;
  if (n <= 0) return NULL;
  const SpDispSpan *s = g_flat.disp;
  if (bl < s[0].start_line) return NULL;
  int lo = 0, hi = n - 1;
  while (lo < hi) {
    int mid = lo + (hi - lo + 1) / 2;
    if (s[mid].start_line <= bl) lo = mid;
    else hi = mid - 1;
  }
  return s[lo].line > 0 ? &s[lo] : NULL;
}

_Static_assert(NT_PMF_ARGS_FORWARDING  == PM_ARGUMENTS_NODE_FLAGS_CONTAINS_FORWARDING, "pm_flags mismatch");
_Static_assert(NT_PMF_ARGS_KEYWORDS    == PM_ARGUMENTS_NODE_FLAGS_CONTAINS_KEYWORDS, "pm_flags mismatch");
_Static_assert(NT_PMF_ARGS_KWSPLAT     == PM_ARGUMENTS_NODE_FLAGS_CONTAINS_KEYWORD_SPLAT, "pm_flags mismatch");
_Static_assert(NT_PMF_ARGS_SPLAT       == PM_ARGUMENTS_NODE_FLAGS_CONTAINS_SPLAT, "pm_flags mismatch");
_Static_assert(NT_PMF_ARGS_MULTI_SPLAT == PM_ARGUMENTS_NODE_FLAGS_CONTAINS_MULTIPLE_SPLATS, "pm_flags mismatch");
_Static_assert(NT_PMF_ARR_SPLAT        == PM_ARRAY_NODE_FLAGS_CONTAINS_SPLAT, "pm_flags mismatch");
_Static_assert(NT_PMF_KWH_SYMBOL_KEYS  == PM_KEYWORD_HASH_NODE_FLAGS_SYMBOL_KEYS, "pm_flags mismatch");
_Static_assert(NT_PMF_ISTR_FROZEN      == PM_INTERPOLATED_STRING_NODE_FLAGS_FROZEN, "pm_flags mismatch");
_Static_assert(NT_PMF_ISTR_MUTABLE     == PM_INTERPOLATED_STRING_NODE_FLAGS_MUTABLE, "pm_flags mismatch");
/* The switches of the entry file's `#!` line, as CRuby reads them when it
   runs `ruby file.rb`: -n and -p wrap the program in `while gets`, -a splits
   $_ into $F (by $;, which -F sets), -0 sets $/, -l chomps each line and
   sets $\ to $/, as each is read, and -i edits ARGF's files in place. -r and -x are not read from a #! line
   (CRuby skips them there too). -s is refused: it names globals by the run's
   arguments, and a compiled program's globals are fixed when it is compiled.
   The entry path is set when the entry file is read. */
static const char *sp_main_path;

typedef struct {
  uint8_t flags;      /* Prism's command-line bits */
  int set_rs;         /* -0: $/ is rs (NULL for nil) */
  int set_ors;        /* -l: $\ is ors (NULL for nil) */
  const char *rs, *ors, *fs;   /* fs: -F's pattern, NULL for none */
  const char *ip;     /* -i's backup suffix, NULL for no -i */
  size_t rs_len, ors_len, fs_len, ip_len;
} SpShebang;

static void sp_shebang_refuse(const char *path, const char *sw, const char *why) {
  fprintf(stderr, "spinel: %s:1: the %s switch on the #! line is not supported (%s)\n", path, sw, why);
  exit(1);
}

/* 1 when `path` is the entry file and its first line is a `#!` naming ruby */
static int sp_shebang_switches(const char *path, const char *src, size_t len, SpShebang *sw) {
  memset(sw, 0, sizeof *sw);
  if (!sp_main_path || !path || strcmp(path, sp_main_path) != 0) return 0;
  if (len < 2 || src[0] != '#' || src[1] != '!') return 0;
  size_t eol = 0;
  while (eol < len && src[eol] != '\n') eol++;
  static char line[512];   /* (rs, ors and fs point into it) */
  if (eol >= sizeof line) eol = sizeof line - 1;
  memcpy(line, src, eol);
  line[eol] = 0;
  char *p = strstr(line, "ruby");
  if (!p) return 0;
  p += 4;
  while (*p && *p != ' ' && *p != '\t') p++;   /* (ruby3.4, ruby.exe) */
  static char rsbuf[1];
  sw->rs = "\n"; sw->rs_len = 1;   /* $/ as the switches read it */
  for (;;) {
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    if (*p != '-' || p[1] == '-' || !p[1]) break;
    p++;
    int more = 1;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r' && more) {
      switch (*p) {
      case 'n': sw->flags |= PM_OPTIONS_COMMAND_LINE_N; break;
      case 'p': sw->flags |= PM_OPTIONS_COMMAND_LINE_P; break;
      case 'a': sw->flags |= PM_OPTIONS_COMMAND_LINE_A; break;
      case 'l':
        sw->flags |= PM_OPTIONS_COMMAND_LINE_L;
        sw->set_ors = 1; sw->ors = sw->rs; sw->ors_len = sw->rs_len;
        break;
      case '0': {
        /* -0[octal], the 0 one of up to four digits: past 0377 nil (-0777
           reads the whole file), "00" paragraph mode, else that byte */
        int v = 0, n = 0;
        while (n < 4 && p[n] >= '0' && p[n] <= '7') { v = v * 8 + (p[n] - '0'); n++; }
        sw->set_rs = 1;
        if (v > 0377) { sw->rs = NULL; sw->rs_len = 0; }
        else if (v == 0 && n >= 2) { sw->rs = ""; sw->rs_len = 0; }
        else { rsbuf[0] = (char)v; sw->rs = rsbuf; sw->rs_len = 1; }
        p += n - 1;
        break;
      }
      case 'F': {
        /* the rest of the word is the pattern of $; */
        char *e = p + 1;
        while (*e && *e != ' ' && *e != '\t' && *e != '\r') e++;
        sw->fs = p + 1; sw->fs_len = (size_t)(e - (p + 1));
        more = 0;
        break;
      }
      case 's': sp_shebang_refuse(path, "-s", "it defines globals named by the run's arguments, and a compiled program's globals are fixed when it is compiled");
      case 'i': {
        /* -i[ext]: the rest of the word is the backup suffix */
        char *e = p + 1;
        while (*e && *e != ' ' && *e != '\t' && *e != '\r') e++;
        sw->ip = p + 1; sw->ip_len = (size_t)(e - (p + 1));
        more = 0;
        break;
      }
      case 'r': case 'x': case 'I': case 'C': case 'E': case 'K': case 'T': case 'W': more = 0; break;   /* (take the rest of the word) */
      default: break;
      }
      if (more) p++;
    }
    while (*p && *p != ' ' && *p != '\t') p++;
  }
  if (sw->flags & PM_OPTIONS_COMMAND_LINE_P) sw->flags |= PM_OPTIONS_COMMAND_LINE_N;   /* (-p implies -n) */
  return 1;
}

/* -n and -p: Prism wraps the program in `while gets($/)`. A bare `gets` here
   does not set $_ (the program reads it), so the condition becomes
   `$_ = ARGF.gets` (with -l, `ARGF.gets(chomp: true)`, the keyword Prism
   gave kept and the `$/` argument dropped). */
static void sp_wrap_gets(pm_parser_t *parser, pm_node_t *root) {
  pm_statements_node_t *top = ((pm_program_node_t *)root)->statements;
  if (!top || top->body.size == 0 || PM_NODE_TYPE(top->body.nodes[0]) != PM_WHILE_NODE) return;
  pm_while_node_t *w = (pm_while_node_t *)top->body.nodes[0];
  if (!w->predicate || PM_NODE_TYPE(w->predicate) != PM_CALL_NODE) return;
  pm_call_node_t *c = (pm_call_node_t *)w->predicate;
  if (c->receiver || !c->arguments || c->arguments->arguments.size == 0) return;
  pm_node_list_t *al = &c->arguments->arguments;
  if (al->size == 1) c->arguments = NULL;
  else { memmove(al->nodes, al->nodes + 1, (al->size - 1) * sizeof *al->nodes); al->size--; }
  pm_constant_read_node_t *k = sp_xcalloc(1, sizeof *k);
  k->base.type = PM_CONSTANT_READ_NODE;
  k->base.node_id = ++parser->node_id;
  k->base.location = c->base.location;
  k->name = pm_constant_pool_insert_constant(&parser->constant_pool, (const uint8_t *)"ARGF", 4);
  c->receiver = (pm_node_t *)k;
  c->call_operator_loc = c->base.location;
  c->call_operator_loc.end = c->call_operator_loc.start;
  pm_global_variable_write_node_t *g = sp_xcalloc(1, sizeof *g);
  g->base.type = PM_GLOBAL_VARIABLE_WRITE_NODE;
  g->base.node_id = ++parser->node_id;
  g->base.location = c->base.location;
  g->name = pm_constant_pool_insert_constant(&parser->constant_pool, (const uint8_t *)"$_", 2);
  g->name_loc = g->operator_loc = c->base.location;
  g->value = (pm_node_t *)c;
  w->predicate = (pm_node_t *)g;
}

/* -F: the entry file's reads of $; (-a's split among them), which read
   as the pattern's Regexp */
static char *sp_fs_pat;
static size_t sp_fs_pat_len;
static const pm_node_t **sp_fs_reads;
static int sp_fs_nreads, sp_fs_capreads;
static bool sp_fs_visit(const pm_node_t *node, void *data) {
  pm_parser_t *parser = data;
  if (PM_NODE_TYPE(node) == PM_GLOBAL_VARIABLE_READ_NODE) {
    const pm_constant_t *k = pm_constant_pool_id_to_constant(&parser->constant_pool, ((const pm_global_variable_read_node_t *)node)->name);
    if (k->length == 2 && memcmp(k->start, "$;", 2) == 0) {
      SP_VEC_ENSURE(sp_fs_reads, sp_fs_capreads, sp_fs_nreads + 1, 16);
      sp_fs_reads[sp_fs_nreads++] = node;
    }
  }
  pm_visit_child_nodes(node, sp_fs_visit, data);
  return false;
}
static int sp_fs_read_p(const pm_node_t *node) {
  for (int i = 0; i < sp_fs_nreads; i++) if (sp_fs_reads[i] == node) return 1;
  return 0;
}

/* -n and -p: a `print` with no argument prints $_ */
static bool sp_bare_print_visit(const pm_node_t *node, void *data) {
  pm_parser_t *parser = data;
  if (PM_NODE_TYPE(node) == PM_CALL_NODE) {
    pm_call_node_t *c = (pm_call_node_t *)node;
    const pm_constant_t *k = pm_constant_pool_id_to_constant(&parser->constant_pool, c->name);
    if (!c->receiver && !c->arguments && !c->block && k->length == 5 && memcmp(k->start, "print", 5) == 0) {
      pm_arguments_node_t *a = sp_xcalloc(1, sizeof *a);
      a->base.type = PM_ARGUMENTS_NODE;
      a->base.node_id = ++parser->node_id;
      a->base.location = c->base.location;
      pm_global_variable_read_node_t *g = sp_xcalloc(1, sizeof *g);
      g->base.type = PM_GLOBAL_VARIABLE_READ_NODE;
      g->base.node_id = ++parser->node_id;
      g->base.location = c->base.location;
      g->name = pm_constant_pool_insert_constant(&parser->constant_pool, (const uint8_t *)"$_", 2);
      pm_node_list_append(&a->arguments, (pm_node_t *)g);
      c->arguments = a;
    }
  }
  pm_visit_child_nodes(node, sp_bare_print_visit, data);
  return false;
}

/* A String (or nil, for a NULL s) value, synthesized at `loc` */
static pm_node_t *sp_syn_str(pm_parser_t *parser, pm_location_t loc, const char *s, size_t n) {
  if (!s) {
    pm_nil_node_t *z = sp_xcalloc(1, sizeof *z);
    z->base.type = PM_NIL_NODE;
    z->base.flags = PM_NODE_FLAG_STATIC_LITERAL;
    z->base.node_id = ++parser->node_id;
    z->base.location = loc;
    return (pm_node_t *)z;
  }
  pm_string_node_t *v = sp_xcalloc(1, sizeof *v);
  v->base.type = PM_STRING_NODE;
  v->base.flags = PM_NODE_FLAG_STATIC_LITERAL | PM_STRING_FLAGS_FROZEN;
  v->base.node_id = ++parser->node_id;
  v->base.location = loc;
  v->content_loc = loc;
  char *copy = sp_xmalloc(n + 1);
  memcpy(copy, s, n); copy[n] = 0;
  pm_string_constant_init(&v->unescaped, copy, n);
  if (n != 1 || s[0] == '\n') return (pm_node_t *)v;
  /* -0's byte is a BINARY String, as CRuby makes it: `"\0".b` ("\n" and ""
     read the same either way) */
  pm_call_node_t *b = sp_xcalloc(1, sizeof *b);
  b->base.type = PM_CALL_NODE;
  b->base.node_id = ++parser->node_id;
  b->base.location = loc;
  b->receiver = (pm_node_t *)v;
  b->call_operator_loc = b->message_loc = loc;
  b->name = pm_constant_pool_insert_constant(&parser->constant_pool, (const uint8_t *)"b", 1);
  return (pm_node_t *)b;
}

/* `name = value` put ahead of the program's statements, at `*at` */
static void sp_prelude_write(pm_parser_t *parser, pm_statements_node_t *top, size_t *at, const char *name, pm_node_t *value) {
  pm_global_variable_write_node_t *g = sp_xcalloc(1, sizeof *g);
  g->base.type = PM_GLOBAL_VARIABLE_WRITE_NODE;
  g->base.node_id = ++parser->node_id;
  g->base.location = value->location;
  g->name = pm_constant_pool_insert_constant(&parser->constant_pool, (const uint8_t *)name, strlen(name));
  g->name_loc = g->operator_loc = value->location;
  g->value = value;
  pm_node_list_append(&top->body, (pm_node_t *)g);
  pm_node_t **nodes = top->body.nodes;
  memmove(nodes + *at + 1, nodes + *at, (top->body.size - 1 - *at) * sizeof *nodes);
  nodes[(*at)++] = (pm_node_t *)g;
}

/* -0, -l and -F: the globals they set, written before the program runs
   (and before the -n loop) */
static void sp_shebang_prelude(pm_parser_t *parser, pm_node_t *root, const SpShebang *sw) {
  pm_statements_node_t *top = ((pm_program_node_t *)root)->statements;
  if (!top) return;
  pm_location_t loc = { parser->start, parser->start };
  size_t at = 0;
  if (sw->set_rs) sp_prelude_write(parser, top, &at, "$/", sp_syn_str(parser, loc, sw->rs, sw->rs_len));
  if (sw->set_ors) sp_prelude_write(parser, top, &at, "$\\", sp_syn_str(parser, loc, sw->ors, sw->ors_len));
  if (sw->ip) sp_prelude_write(parser, top, &at, "$-i", sp_syn_str(parser, loc, sw->ip, sw->ip_len));
  if (sw->fs) {
    sp_fs_pat = sp_xmalloc(sw->fs_len + 1);
    memcpy(sp_fs_pat, sw->fs, sw->fs_len); sp_fs_pat[sw->fs_len] = 0;
    sp_fs_pat_len = sw->fs_len;
    pm_visit_node(root, sp_fs_visit, parser);
  }
}

/* ---- Prism, told Spinel's policy ----
   Every Prism parser the front end makes is created here (#9898), with the
   options a CRuby 4.0 run of the program has: string literals frozen
   (Spinel has no chilled mode; see docs/limitations.md), the 4.0 grammar
   (with no options Prism parses as its latest version), the file's path
   when the text is one file's (NULL for a buffer of several, or a
   class_eval string; a hoisted file's, with what it required inlined, is
   that file's). Prism keeps `path` (not a copy) for the parser's life.
   No parser is the main script, the entry file's included: in Prism 1.9.0
   that flag makes a main script whose first line is a shebang not naming
   ruby (`#!/usr/bin/env spinel`) a search for one that does, as `ruby -x`
   would, and a parse error when there is none, which Spinel, compiling the
   file as written, must not take (the dead-require fold reads that parse).
   It would buy nothing else here: Spinel reads no shebang options. */
static void sp_pm_options_init(pm_options_t *opts, const char *path) {
  memset(opts, 0, sizeof *opts);
  pm_options_line_set(opts, 1);
  pm_options_frozen_string_literal_set(opts, true);
  pm_options_version_set(opts, "4.0", 3);
  if (path) pm_options_filepath_set(opts, path);
  /* the text of -e is parsed as ruby -e parses it, which differs only in
     the warnings: no unused local at the top level, and no literal in a
     condition taken for a comparison with $. */
  if (path && g_opt_eval_path && strcmp(path, g_opt_eval_path) == 0)
    pm_options_command_line_set(opts, PM_OPTIONS_COMMAND_LINE_E);
}
static void sp_pm_parser_init_at(pm_parser_t *parser, const char *src, size_t len,
                                 const char *path, int32_t start_line) {
  pm_options_t opts;
  sp_pm_options_init(&opts, path);
  { SpShebang sw; if (sp_shebang_switches(path, src, len, &sw)) pm_options_command_line_set(&opts, sw.flags); }
  if (start_line > 1) pm_options_line_set(&opts, start_line);
  pm_parser_init(parser, (const uint8_t *)src, len, &opts);
  pm_options_free(&opts);
}
static void sp_kw_names_scan(const pm_parser_t *p, const pm_node_t *root);
static void sp_pm_parser_init(pm_parser_t *parser, const char *src, size_t len,
                              const char *path) {
  sp_pm_parser_init_at(parser, src, len, path, 1);
}

/* One file parsed by itself: its frozen_string_literal pragma, source
   encoding, and requires are read from this parse. */
typedef struct {
  const char *path;
  const char *shown;   /* the path a message names, when not path (sp_shown_path) */
  pm_parser_t parser;
  pm_node_t *root;
} SpSrcFile;

/* The name a message gives file `path` (the whole path the graph holds),
   a file of the program's own (a compiler's library keeps the path it was
   found at): from the current directory when the entry file is given
   relative to it and the file is under it, else the path. A pointer into
   path. */
static const char *sp_shown_path(const char *path, const char *entry) {
  char cwd[1024];
  size_t cl = entry && entry[0] != '/' && getcwd(cwd, sizeof cwd) ? strlen(cwd) : 0;
  return cl && strncmp(path, cwd, cl) == 0 && path[cl] == '/' ? path + cl + 1 : path;
}

static void sp_src_file_parse(SpSrcFile *f, const char *text, size_t len, const char *path) {
  f->path = path;
  f->shown = NULL;
  sp_pm_parser_init(&f->parser, text, len, path);
  f->root = pm_parse(&f->parser);
  sp_kw_names_scan(&f->parser, f->root);
  { SpShebang sw; if (sp_shebang_switches(path, text, len, &sw) && f->root) {
    if (sw.flags & (PM_OPTIONS_COMMAND_LINE_N | PM_OPTIONS_COMMAND_LINE_P)) {
      sp_wrap_gets(&f->parser, f->root);
      pm_visit_node(f->root, sp_bare_print_visit, &f->parser);
    }
    sp_shebang_prelude(&f->parser, f->root, &sw);
  } }
}

static void sp_src_file_free(SpSrcFile *f) {
  pm_node_destroy(&f->parser, f->root);
  pm_parser_free(&f->parser);
}

/* The file's `# spinel: defer-refusals` magic comment: the file's refusals
   compile to raises of NotImplementedError where they stand, as
   --defer-refusals makes every file's (defer_refusals_at). A vendored
   library carries it where a feature Spinel does not compile (sqlite3's
   create_aggregate builds a class per call) must not keep a program that
   never calls it from building. The paths are kept until the node table
   takes its file table (sp_defer_paths_mark). */
static char **sp_defer_paths; static int sp_defer_npaths, sp_defer_cappaths;
static char **sp_file_table; static int sp_file_count;   /* (defined with the map builder below) */
/* A file id the table holds twice under one path (sp_intern_display_file)
   says which of the two defers: 0 = its path decides, 1 = no, 2 = yes. */
static unsigned char *sp_file_defer_force;
static bool sp_magic_comment_is(const pm_magic_comment_t *mc, const char *key, const char *value) {
  if (mc->key_length != strlen(key) || mc->value_length != strlen(value)) return false;
  for (uint32_t i = 0; i < mc->key_length; i++) {
    char ch = (char)tolower(mc->key_start[i]);
    if ((ch == '-' ? '_' : ch) != key[i]) return false;
  }
  for (uint32_t i = 0; i < mc->value_length; i++) {
    char ch = (char)tolower(mc->value_start[i]);
    if ((ch == '_' ? '-' : ch) != value[i]) return false;
  }
  return true;
}
static void sp_src_file_note_defers(const SpSrcFile *f) {
  for (const pm_list_node_t *n = f->parser.magic_comment_list.head; n; n = n->next) {
    if (!sp_magic_comment_is((const pm_magic_comment_t *)n, "spinel", "defer-refusals")) continue;
    SP_VEC_ENSURE(sp_defer_paths, sp_defer_cappaths, sp_defer_npaths + 1, 8);
    sp_defer_paths[sp_defer_npaths++] = sp_xstrdup(f->shown ? f->shown : f->path);   /* (the file table's name for it) */
    return;
  }
}
static int sp_path_defers(const char *path) {
  for (int k = 0; k < sp_defer_npaths; k++)
    if (path && strcmp(path, sp_defer_paths[k]) == 0) return 1;
  return 0;
}
/* Does file id i defer its refusals: as its own path says, unless the id was
   made for a marker's name (sp_intern_display_file) and says it itself. */
static int sp_file_id_defers(int i) {
  if (sp_file_defer_force && sp_file_defer_force[i]) return sp_file_defer_force[i] == 2;
  return sp_path_defers(sp_file_table[i]);
}
static void sp_defer_paths_reset(void) {
  for (int k = 0; k < sp_defer_npaths; k++) free(sp_defer_paths[k]);
  sp_defer_npaths = 0;
}
static void sp_defer_paths_mark(NodeTable *nt) {
  for (int i = 0; i < sp_file_count; i++)
    if (sp_file_id_defers(i)) nt_put_file_defers(nt, i);
}

/* The frozen_string_literal flag of the file's literals: 1, in every file.
   Prism reads the pragma wherever CRuby does (any comment ahead of the
   first token) and starts from Spinel's frozen default, so it answers
   DISABLED only for a `false` pragma. Spinel has no chilled mode (the
   mutable-string machinery needs the whole-program guarantee; see
   docs/limitations.md): an explicit opt-out is ignored loudly rather than
   honored partially, with a warning at the pragma's line each time the
   file is read. */
static void sp_src_file_fsl(const SpSrcFile *f) {
  if (f->parser.frozen_string_literal != PM_OPTIONS_FROZEN_STRING_LITERAL_DISABLED) return;
  int32_t line = 1;
  for (const pm_list_node_t *n = f->parser.magic_comment_list.head; n; n = n->next) {
    const pm_magic_comment_t *mc = (const pm_magic_comment_t *)n;
    if (sp_magic_comment_is(mc, "frozen_string_literal", "false")) {
      line = pm_newline_list_line(&f->parser.newline_list, mc->key_start, f->parser.start_line);
      break;
    }
  }
  fprintf(stderr,
          "spinel: %s:%d: warning: frozen_string_literal: false is not supported "
          "in Spinel (string literals are always frozen); the pragma is "
          "ignored\n", f->shown ? f->shown : f->path, (int)line);
}

/* Spinel's Strings are UTF-8 (#9898). A magic comment naming another
   encoding is honoured where Prism reads the text (a byte that encoding
   allows in a literal parses), and each literal keeps the bytes it is
   written with, but every String, literals included, takes UTF-8 as its
   encoding, and so does `__ENCODING__`, where CRuby gives them the
   comment's. The warning at the comment's line says so. */
static int sp_other_encoding;   /* a file of the program has one (NodeTable.other_encoding) */
static void sp_src_file_warn_encoding(const SpSrcFile *f) {
  if (f->parser.encoding == PM_ENCODING_UTF_8_ENTRY) return;
  sp_other_encoding = 1;
  int32_t line = pm_newline_list_line(&f->parser.newline_list, f->parser.encoding_comment_start,
                                      f->parser.start_line);
  fprintf(stderr,
          "spinel: %s:%d: warning: source encoding %s: Spinel's Strings are "
          "UTF-8, so this file's literals keep the bytes they are written with "
          "but take UTF-8 as their encoding\n", f->shown ? f->shown : f->path, (int)line, f->parser.encoding->name);
}

/* What `__FILE__` answers in a required file: its absolute path, as CRuby
   gives for require_relative and for a -I load path. When flattening a graph
   file, `g_flat_sites.g->file[g_flat_file]` already holds the canonical
   realpath(), so avoid repeating realpath() per node. */
static char *sp_required_file_path(const char *path) {
  char *abs = realpath(path, NULL);
  return abs ? abs : sp_xstrdup(path);
}
static const char *sp_flat_required_path(char **owned);

static char *cstr(pm_constant_id_t id) {
  return sp_pool_str(g_parser, id);
}

/* ---- `alias $NEW $special` ----
   english.rb names the interpreter's special globals ($ERROR_INFO for $!,
   $MATCH for $&, $NR for $., ...). Those are not storage slots: codegen
   reads each by its node kind and name (`$~` is the last MatchData, `$&` a
   BackReferenceReadNode), so the register_globals_consts alias table, which
   maps one storage slot onto another, does not reach them, and a read of
   $NEW was a plain global that nothing writes: nil. They are resolved here
   instead, before the node table: every file's aliases are collected first
   (english.rb is its own file in the load graph, with its own constant
   pool, hence names, not constant ids), and a read or write of $NEW is
   emitted as the node $special would have been. A write of an alias of a
   match global stays a write of $NEW: CRuby refuses those too. */
/* SP_GA_NONE: `alias $NEW $ordinary` -- the register_globals_consts table's;
   recorded so a later one overrides an earlier alias of $NEW to a special */
enum { SP_GA_NONE = 0, SP_GA_GVAR, SP_GA_BACKREF, SP_GA_NUMREF };
typedef struct { char *from; int kind; char *to; int number; } SpGvarAlias;
static SpGvarAlias *g_gvar_alias = NULL;
static int g_ngvar_alias = 0, g_capgvar_alias = 0;
static int g_in_gvar_alias = 0;   /* flattening an alias's own operands: leave them */

/* a global the program can't give a slot of its own: `$` and a name that
   is not an identifier ($!, $~, $;, $0 ...) */
static int sp_gvar_special(const char *nm) {
  if (!nm || nm[0] != '$' || !nm[1]) return 0;
  if (nm[1] >= '0' && nm[1] <= '9') return 1;
  for (const char *q = nm + 1; *q; q++)
    if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_')) return 1;
  return 0;
}
static void sp_gvar_alias_reset(void) {
  for (int i = 0; i < g_ngvar_alias; i++) { free(g_gvar_alias[i].from); free(g_gvar_alias[i].to); }
  g_ngvar_alias = 0;
}
/* the alias a global's name stands for, NULL for none */
static const SpGvarAlias *sp_gvar_alias_of(pm_constant_id_t name) {
  if (!g_ngvar_alias || g_in_gvar_alias) return NULL;
  char *nm = cstr(name);
  const SpGvarAlias *hit = NULL;
  for (int i = g_ngvar_alias - 1; i >= 0 && !hit; i--)
    if (strcmp(g_gvar_alias[i].from, nm) == 0) hit = &g_gvar_alias[i];
  free(nm);
  return hit && hit->kind != SP_GA_NONE ? hit : NULL;
}

/* `$>` is `$stdout` under another name in CRuby -- one variable, which a
   write of either sets -- so it is emitted as `$stdout`, read or written,
   and an `alias $DEFAULT_OUTPUT $>` (English's) aliases `$stdout`. */
static const char *sp_gvar_canon(const char *nm) {
  return nm && strcmp(nm, "$>") == 0 ? "$stdout" : nm;
}

/* `s` as the body of a JSON string: the two escapes JSON requires and the
   control characters, for the parse-error diagnostics --emit-types writes
   before codegen (whose own writer) exists. */
static void json_fputs(const char *s, FILE *f) {
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if (*p == '"' || *p == '\\') { fputc('\\', f); fputc(*p, f); }
    else if (*p < 0x20) fprintf(f, "\\u%04x", *p);
    else fputc(*p, f);
  }
}

/* Convert "PM_FOO_BAR_NODE" -> "FooBarNode" into `out`, truncated to
   out_size-1 chars + NUL. Prism's node-type strings are pure ASCII
   upper + underscore so we add 32 to lowercase non-leading letters. */
static size_t prism_kind_to_pascal(const char *raw, char *out, size_t out_size) {
  if (out_size == 0) return 0;
  if (strncmp(raw, "PM_", 3) == 0) raw += 3;
  size_t j = 0;
  int upper = 1;
  for (; *raw && j < out_size - 1; raw++) {
    if (*raw == '_') { upper = 1; continue; }
    out[j++] = upper ? *raw : (char)(*raw + 32);
    upper = 0;
  }
  out[j] = '\0';
  return j;
}

/* ---- Forward ---- */
static int flatten(const pm_node_t *node);
static void sp_lower_rows_note(const pm_node_t *node, int id);   /* SPINEL_LOWER_ROWS_CHECK */
static int sp_load_call(const pm_call_node_t *n);
/* Each `load` of the program: a load that runs at most once, of a file no
   other call loads, is a LoadNode as a require is; `why` says why not. */
typedef struct { const pm_node_t *call; const char *why; char *path, **roots; int nroots, f, edge, deferred, at; char *name, *found; } SpLoadOnce;   /* at: the sites of its file ahead of it; name: the path, and found: the file it gave */
/* path: a file found, not in the graph yet; roots: the load path at the call, which the file starts with.
   A directory the program puts on $LOAD_PATH: NULL for one the compiler does not know, "" for one that is not there. f and at are the file and the
   statement that puts it there, f -1 for a write the compiler does not follow (under a condition, in a method). */
typedef struct { char *dir, *home; const uint8_t *at, *call, *arg; int f, first; } SpLoadDir;   /* home: a directory under `~`; call, arg: where the write's call ends and the argument starts; first: added at the front */
static struct { SpLoadOnce *v; int n, cap, own, au; SpLoadDir *d; int nd, dcap; } g_lo;
#define SP_ROOT_UNKNOWN "\1"   /* the place of such a directory in sp_feature_roots: no file is found there */
static const char sp_load_dir_why[] = "the program changes $LOAD_PATH where the compiler does not follow it: after the load, "
  "under a condition, in a method, in another file, or by a directory that is relative or computed when the program runs";
static int sp_name_buf(const pm_parser_t *pp, pm_constant_id_t id, char *buf, size_t cap);
static int sp_flatten_call_as(int id, pm_call_node_t *n);
static int sp_flatten_autoload(int id, pm_call_node_t *n, int *lidp);
static int sp_flatten_autoload_query(int id, pm_call_node_t *n);
static void sp_flatten_load(int lid, pm_call_node_t *n, int auto_load);
static int sp_flatten_statements_placed(int id, const pm_node_t *node);
static bool sp_au_reach_visit(const pm_node_t *node, void *data);
static int sp_graph_site_take(int id, const pm_node_t *call);   /* 1: its path is computed when it runs */
/* --no-inline-rbs: the driver clears it, and comments are only comments */
int sp_inline_rbs_enabled = 1;
/* set when an inline RBS error, already reported, stopped the parse */
int sp_inline_rbs_failed = 0;

/* ---- Emit helpers ---- */
static void emit_bytes(int id, const char *field, const char *val, size_t len) {
  nt_put_str(out_nt, id, field, val, len);
}

static void emit_str(int id, const char *field, const char *val) {
  nt_put_str(out_nt, id, field, val, strlen(val));
}

static void emit_pm_string(int id, const char *field, const pm_string_t *s) {
  nt_put_str(out_nt, id, field, (const char *)pm_string_source(s), pm_string_length(s));
}

static void emit_int(int id, const char *field, long long val) {
  nt_put_int(out_nt, id, field, val);
}

/* ---- The scope a local belongs to ----
   Prism pushes a scope at a program, class, module, singleton class, def,
   block and lambda; `for`, BEGIN/END and rescue push none, and a local's
   `depth` counts the scopes that way. The ids of the scopes being flattened,
   outermost first, make a local node's `depth` a node: its "decl" is the
   scope that declares it (stack[top - depth]), and a parameter's or block-
   local's is the innermost. A snippet's host scopes stand as -1 (a local
   there has no decl). */
/* An `it` block's parameters, lowered to one numbered parameter that Proc#parameters names no more than CRuby does. */
static void emit_it_parameters(int id) {
  nt_put_kind(out_nt, id, NK_NumberedParametersNode);
  emit_int(id, "maximum", 1);
  emit_int(id, "implicit_it", 1);
}
static void decl_push(int id) { nt_build_scope_push(out_nt, id); }
static void decl_pop(void) { nt_build_scope_pop(out_nt); }
/* Node id is a local variable, parameter or block-local the program wrote as `w` in the scope `depth` out of the
   innermost: its name as written, and its decl (comp_name_locals gives a local of a scope that is no frame root its
   slot name). */
static void emit_local_s(int id, const char *w, int depth) {
  int d = nt_build_scope_at(out_nt, depth);
  emit_str(id, "name", w);
  if (d >= 0) emit_int(id, "decl", d);
}
/* Per-parser cache on out_nt mapping Prism's dense pm_constant_id_t (1..size)
   to out_nt's interned SpSymId, so repeated identifiers in a file resolve in
   one array lookup instead of rehashing on every AST node. */
static SpSymId *sp_pm_sym_push(const pm_parser_t *p, size_t *saved_cap) {
  SpSymId *saved = out_nt->pm_sym_map;
  *saved_cap = out_nt->pm_sym_cap;
  size_t need = p ? p->constant_pool.size + 1 : 0;
  if (need > 1) {
    out_nt->pm_sym_map = calloc(need, sizeof(SpSymId));
    if (!out_nt->pm_sym_map) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    out_nt->pm_sym_cap = need;
  } else {
    out_nt->pm_sym_map = NULL;
    out_nt->pm_sym_cap = 0;
  }
  return saved;
}

static void sp_pm_sym_pop(SpSymId *saved, size_t saved_cap) {
  free(out_nt->pm_sym_map);
  out_nt->pm_sym_map = saved;
  out_nt->pm_sym_cap = saved_cap;
}

static SpSymId sp_pm_sym(pm_constant_id_t cid) {
  if (cid == 0) return nt_sym_intern(out_nt, "", 0);
  if (out_nt->pm_sym_map && (size_t)cid < out_nt->pm_sym_cap) {
    SpSymId s = out_nt->pm_sym_map[cid];
    if (s) return s;
  }
  const pm_constant_t *c = sp_pm_constant(g_parser, cid);
  SpSymId s = nt_sym_intern(out_nt, (const char *)c->start, c->length);
  if (out_nt->pm_sym_map && (size_t)cid < out_nt->pm_sym_cap) out_nt->pm_sym_map[cid] = s;
  return s;
}

static void emit_const_name(int id, const char *field, pm_constant_id_t cid) {
  SpSymId sym = sp_pm_sym(cid);
  if (field[0] == 'n' && strcmp(field, "name") == 0) {
    nt_put_name_sym(out_nt, id, sym);
    return;
  }
  nt_put_str_sym(out_nt, id, field, sym);
}
/* The long names of keyword parameters in the program: such a name is also the keyword's key, so its local keeps
   the name as written (sp_kw_names_scan, after each parse whose tree is flattened) */
static char **sp_long_kw_names;
static size_t sp_long_kw_n, sp_long_kw_cap;
static int sp_long_kw_name(const uint8_t *s, size_t len) {
  for (size_t i = 0; i < sp_long_kw_n; i++)
    if (strlen(sp_long_kw_names[i]) == len && memcmp(sp_long_kw_names[i], s, len) == 0) return 1;
  return 0;
}
static bool sp_kw_names_visit(const pm_node_t *node, void *data) {
  const pm_parser_t *p = data;
  pm_constant_id_t cid = 0;
  if (PM_NODE_TYPE(node) == PM_REQUIRED_KEYWORD_PARAMETER_NODE) cid = ((const pm_required_keyword_parameter_node_t *)node)->name;
  else if (PM_NODE_TYPE(node) == PM_OPTIONAL_KEYWORD_PARAMETER_NODE) cid = ((const pm_optional_keyword_parameter_node_t *)node)->name;
  if (cid) {
    const pm_constant_t *c = sp_pm_constant(p, cid);
    if (c->length > NT_NAME_BOUND && !sp_long_kw_name(c->start, c->length)) {
      if (sp_long_kw_n == sp_long_kw_cap) {
        sp_long_kw_cap = sp_long_kw_cap ? sp_long_kw_cap * 2 : 8;
        sp_long_kw_names = sp_xrealloc(sp_long_kw_names, sp_long_kw_cap * sizeof *sp_long_kw_names);
      }
      char *w = sp_xmalloc(c->length + 1);
      memcpy(w, c->start, c->length); w[c->length] = '\0';
      sp_long_kw_names[sp_long_kw_n++] = w;
    }
  }
  return true;
}
static void sp_kw_names_scan(const pm_parser_t *p, const pm_node_t *root) {
  if (root) pm_visit_node(root, sp_kw_names_visit, (void *)p);
}
/* A local's name as the compiler holds it (nt_name_bounded): the name written, or for a long one, unless it is a
   keyword's too, the bounded one */
static const char *sp_local_held(const pm_parser_t *p, pm_constant_id_t cid) {
  const pm_constant_t *c = sp_pm_constant(p, cid);
  if (c->length <= NT_NAME_BOUND || sp_long_kw_name(c->start, c->length)) return NULL;
  return nt_name_bounded(out_nt, (const char *)c->start, c->length, NULL);
}
static void emit_local(int id, pm_constant_id_t name, int depth) {
  int d = nt_build_scope_at(out_nt, depth);
  const char *held = name ? sp_local_held(g_parser, name) : NULL;
  if (held) emit_str(id, "name", held);
  else emit_const_name(id, "name", name);
  if (d >= 0) emit_int(id, "decl", d);
}
static void emit_float(int id, double val) {
  /* Issue #766: 64-byte buf; "%.17g" produces at most 24 chars, plus
     ".0" trailer = 26. Safe by margin.
     Issue #767: snprintf is locale-sensitive (de_DE produces "3,14"
     for 3.14, which then fails to parse as a C float literal).
     Format into a fresh sprintf via the C locale by using a manual
     dot conversion: produce in current locale then replace ',' -> '.'.
     The lib-side replacement is safe because Ruby float literals never
     contain a comma. */
  char buf[64];
  /* an out-of-range literal (1e400) parses to +/-inf, which "%.17g" prints
     as "inf" -- not a C token. Emit the C99 macros instead. */
  if (isinf(val)) { nt_put_content(out_nt, id, val > 0 ? "INFINITY" : "-INFINITY"); return; }
  if (isnan(val)) { nt_put_content(out_nt, id, "NAN"); return; }
  snprintf(buf, sizeof(buf), "%.17g", val);
  for (char *p = buf; *p; p++) if (*p == ',') *p = '.';
  if (!strchr(buf, '.') && !strchr(buf, 'e') && !strchr(buf, 'E')) {
    size_t l = strlen(buf);
    if (l + 3 < sizeof(buf)) memcpy(buf + l, ".0", 3);
  }
  nt_put_content(out_nt, id, buf);
}

static void emit_ref(int id, const char *field, const pm_node_t *child) {
  int cid = child ? flatten(child) : -1;
  nt_put_ref(out_nt, id, field, cid);
}

/* Field `field` of scope node id, flattened inside the scope. */
static void flat_scoped(int id, const char *field, const pm_node_t *child) {
  decl_push(id);
  emit_ref(id, field, child);
  decl_pop();
}

/* `class A < (Base)`: parentheses around a single expression carry no
   meaning, but every pass reads the superclass by its node kind, and a
   ParenthesesNode read as no superclass at all (Object). The superclass
   without them. */
static const pm_node_t *flat_superclass(const pm_node_t *sup) {
  while (sup && PM_NODE_TYPE(sup) == PM_PARENTHESES_NODE) {
    const pm_node_t *pb = ((const pm_parentheses_node_t *)sup)->body;
    if (!pb || PM_NODE_TYPE(pb) != PM_STATEMENTS_NODE ||
        ((const pm_statements_node_t *)pb)->body.size != 1) break;
    sup = ((const pm_statements_node_t *)pb)->body.nodes[0];
  }
  return sup;
}

/* `in [Integer => a, (Integer => b)]`: parentheses around a sub-pattern
   group it and mean nothing more, but each pass that reads a pattern (the
   matcher, the bindings, their types) asks for its node kind. Unwrap single-
   pattern ParenthesesNode shells read-only on the fly without mutating Prism
   nodes. A pinned expression `^(expr)` clears g_in_pattern and keeps its
   parentheses. */
static const pm_node_t *sp_unwrap_pattern(const pm_node_t *pat) {
  while (pat && PM_NODE_TYPE(pat) == PM_PARENTHESES_NODE) {
    const pm_node_t *pb = ((const pm_parentheses_node_t *)pat)->body;
    if (!pb) break;
    if (PM_NODE_TYPE(pb) == PM_STATEMENTS_NODE) {
      const pm_statements_node_t *st = (const pm_statements_node_t *)pb;
      if (st->body.size != 1) break;
      pb = st->body.nodes[0];
    }
    pat = pb;
  }
  return pat;
}

static void emit_pattern_ref(int id, const char *field, const pm_node_t *pat) {
  emit_ref(id, field, sp_unwrap_pattern(pat));
}

static void emit_pattern_array(int id, const char *field, const pm_node_list_t *list) {
  if (!list || list->size == 0) {
    nt_put_arr(out_nt, id, field, NULL, 0);
    return;
  }
  int *ids = malloc(sizeof(int) * list->size);
  if (!ids) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (size_t i = 0; i < list->size; i++)
    ids[i] = flatten(sp_unwrap_pattern(list->nodes[i]));
  nt_put_arr(out_nt, id, field, ids, (int)list->size);
}

/* A scope's own locals, joined with commas. A block's or lambda's (params +
   first-assigned-inside): Ruby scoping makes the non-param ones FRESH on
   every call, and a name the enclosing scope assigns only after the block's
   text is the block's own, not the enclosing one. A class or module body's:
   the frame an eval's text in it reads (sp_parse_snippet_in), as a def's
   is (a hook's, whose text runs where the hook is spliced). */
static void out_scope_locals(int id, const pm_constant_id_list_t *locals) {
  if (locals->size == 0) return;
  /* join Prism's constant-pool slices directly in one allocation */
  size_t total = 1;
  for (size_t li = 0; li < locals->size; li++) {
    pm_constant_id_t cid = locals->ids[li];
    if (cid) total += sp_pm_constant(g_parser, cid)->length;
    total++;
  }
  char *joined = sp_xmalloc(total);
  char *w = joined;
  for (size_t li = 0; li < locals->size; li++) {
    if (li) *w++ = ',';
    pm_constant_id_t cid = locals->ids[li];
    if (cid) {
      const pm_constant_t *c = sp_pm_constant(g_parser, cid);
      /* (a long name as held, never longer than the written one) */
      const char *held = sp_local_held(g_parser, cid);
      size_t hl = held ? strlen(held) : c->length;
      memcpy(w, held ? (const uint8_t *)held : c->start, hl);
      w += hl;
    }
  }
  *w = '\0';
  emit_bytes(id, "locals", joined, (size_t)(w - joined));
  free(joined);
}

/* A def's fields: its name, parameters, body and receiver, and its locals */
static void flat_def(int id, const pm_def_node_t *n) {
  emit_const_name(id, "name", n->name);
  decl_push(id);
  emit_ref(id, "parameters", (pm_node_t *)n->parameters);
  emit_ref(id, "body", (pm_node_t *)n->body);
  decl_pop();
  emit_ref(id, "receiver", (pm_node_t *)n->receiver);
  out_scope_locals(id, &n->locals);
}

static void emit_node_array(int id, const char *field, const pm_node_list_t *list) {
  if (!list || list->size == 0) {
    nt_put_arr(out_nt, id, field, NULL, 0);
    return;
  }
  int *ids = malloc(sizeof(int) * list->size);
  if (!ids) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (size_t i = 0; i < list->size; i++)
    ids[i] = flatten(list->nodes[i]);
  nt_put_arr(out_nt, id, field, ids, (int)list->size);
}

/* ---- Integer value extraction ---- */
/* The width of the TARGET's sp_int (a pointer's, lib/sp_types.h): 64 on a
   64-bit host, 32 on a 32-bit one, and whatever the C compiler named by
   --cc builds for, which main.c asks it. A literal past that width is a
   Bignum on the target, as it is in CRuby there, so it is carried as its
   decimal text (bigval) rather than truncated into the smaller sp_int. */
int sp_target_int_bits = (int)(sizeof(void *) * CHAR_BIT);
static uint64_t pm_int_max_positive(void) { return sp_target_int_bits == 32 ? (uint64_t)INT32_MAX : (uint64_t)LLONG_MAX; }
/* Extract up to 64 bits of magnitude from Prism's pm_integer_t; returns 1
   if any limb above 64 bits is non-zero. */
static int pm_int_decode(const pm_integer_t *integer, uint64_t *mag_out) {
  const size_t limb_bits = 32;
  const size_t max_limbs = (sizeof(uint64_t) * CHAR_BIT) / limb_bits;
  uint64_t val = 0;
  int overflow = 0;
  if (integer->values == NULL) {
    val = (uint64_t)integer->value;
  } else {
    for (size_t i = 0; i < integer->length; i++) {
      if (i >= max_limbs) {
        if (integer->values[i] != 0) overflow = 1;
        continue;
      }
      val |= ((uint64_t)integer->values[i]) << (i * limb_bits);
    }
  }
  *mag_out = val;
  return overflow;
}

long long sp_pm_int_value(const pm_integer_t *integer) {
  uint64_t val = 0;
  int overflow = pm_int_decode(integer, &val);
  uint64_t max_positive = pm_int_max_positive();
  uint64_t max_negative = max_positive + 1ULL;
  if (integer->negative) {
    if (overflow || val >= max_negative) return -(long long)max_positive - 1;
    return -(long long)val;
  }
  if (overflow || val > max_positive) return (long long)max_positive;
  return (long long)val;
}

/* Whether an integer literal does not fit in the target's signed sp_int
   (so sp_pm_int_value saturated it). */
int sp_pm_int_overflows(const pm_integer_t *integer) {
  uint64_t val = 0;
  int overflow = pm_int_decode(integer, &val);
  uint64_t max_positive = pm_int_max_positive();
  uint64_t max_negative = max_positive + 1ULL;
  /* -2**63 (-2**31 on a 32-bit target) is an sp_int: no bit pattern of the
     word is reserved for nil any more */
  if (integer->negative) return overflow || val > max_negative;
  return overflow || val > max_positive;
}

/* The exact decimal text of an integer literal, as CRuby prints it (the
   caller frees). pm_buffer_value is not NUL-terminated; bound by length. */
static char *pm_int_text(pm_integer_t *integer) {
  pm_buffer_t bb;
  pm_buffer_init(&bb);
  pm_integer_string(&bb, integer);
  size_t bl = pm_buffer_length(&bb);
  char *s = malloc(bl + 1);
  if (!s) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  memcpy(s, pm_buffer_value(&bb), bl);
  s[bl] = '\0';
  pm_buffer_free(&bb);
  return s;
}

/* `__FILE__` (1), `$0` / `$PROGRAM_NAME` (2), either one under a single
   `File.expand_path(...)` (the same code), anything else 0. */
static int sp_guard_operand(pm_node_t *node, int wrapped) {
  if (!node) return 0;
  if (PM_NODE_TYPE(node) == PM_SOURCE_FILE_NODE) return 1;
  if (PM_NODE_TYPE(node) == PM_GLOBAL_VARIABLE_READ_NODE) {
    pm_constant_id_t gn = ((pm_global_variable_read_node_t *)node)->name;
    return sp_pm_name_is(g_parser, gn, "$0") || sp_pm_name_is(g_parser, gn, "$PROGRAM_NAME") ? 2 : 0;
  }
  if (wrapped || PM_NODE_TYPE(node) != PM_CALL_NODE) return 0;
  pm_call_node_t *c = (pm_call_node_t *)node;
  return sp_pm_path_call(g_parser, c) == SP_PM_PATH_EXPAND && c->arguments->arguments.size == 1
    ? sp_guard_operand(c->arguments->arguments.nodes[0], 1) : 0;
}

/* `__FILE__ == $0` and its spellings (either order, `$PROGRAM_NAME`, both
   sides under File.expand_path, `!=`): 1 when true, 2 when false, 0 when
   `node` is not the idiom. True in the entry script, false in a required
   file; `$0` itself stays the binary's argv[0]. */
static int sp_program_guard(pm_node_t *node) {
  if (PM_NODE_TYPE(node) != PM_CALL_NODE) return 0;
  pm_call_node_t *c = (pm_call_node_t *)node;
  if (!c->receiver || c->block || !c->arguments || c->arguments->arguments.size != 1) return 0;
  int eq = sp_pm_name_is(g_parser, c->name, "==") ? 1 : sp_pm_name_is(g_parser, c->name, "!=") ? 0 : -1;
  if (eq < 0) return 0;
  pm_node_t *rhs = c->arguments->arguments.nodes[0];
  int rk = sp_guard_operand(c->receiver, 0), ak = sp_guard_operand(rhs, 0);
  if (rk + ak != 3) return 0;
  if ((PM_NODE_TYPE(c->receiver) == PM_CALL_NODE) != (PM_NODE_TYPE(rhs) == PM_CALL_NODE)) return 0;
  int entry = g_flat_file == 0;
  return entry == eq ? 1 : 2;
}

/* sp_word_char is in types.h. */

/* The node a block argument's proc is read from: `:name.to_proc`'s Symbol,
   as the proc is the one `&:name` passes, and any other node itself. */
static const pm_node_t *sp_sym_proc_source(const pm_node_t *e) {
  if (!e || PM_NODE_TYPE(e) != PM_CALL_NODE) return e;
  const pm_call_node_t *c = (const pm_call_node_t *)e;
  char name[8];
  if (!c->receiver || PM_NODE_TYPE(c->receiver) != PM_SYMBOL_NODE || c->arguments || c->block ||
      !sp_name_buf(g_parser, c->name, name, sizeof name) || !is_to_proc_name(name)) return e;
  return c->receiver;
}
/* The receiver of `class << e` with the wrappers that change nothing taken off: parentheses and a begin with no
   rescue, else or ensure around one statement, when that statement is self or a constant (`class <<
   (begin; self; end)` is `class << self`). Any other e as it is. */
static const pm_node_t *sp_sclass_plain_expression(const pm_node_t *e) {
  const pm_node_t *in = e;
  for (int d = 0; in && d < 64; d++) {
    const pm_node_t *body;
    if (PM_NODE_TYPE(in) == PM_PARENTHESES_NODE) body = ((const pm_parentheses_node_t *)in)->body;
    else if (PM_NODE_TYPE(in) == PM_BEGIN_NODE) {
      const pm_begin_node_t *bn = (const pm_begin_node_t *)in;
      if (bn->rescue_clause || bn->else_clause) return e;
      if (bn->ensure_clause && bn->ensure_clause->statements) {
        /* (an ensure that runs nothing: nil, true, false or self statements) */
        const pm_node_list_t *el = &bn->ensure_clause->statements->body;
        for (size_t i = 0; i < el->size; i++) {
          pm_node_type_t et = PM_NODE_TYPE(el->nodes[i]);
          if (et != PM_NIL_NODE && et != PM_TRUE_NODE && et != PM_FALSE_NODE && et != PM_SELF_NODE) return e;
        }
      }
      body = (const pm_node_t *)bn->statements;
    }
    else break;
    if (!body) return e;
    if (PM_NODE_TYPE(body) == PM_STATEMENTS_NODE) {
      if (((const pm_statements_node_t *)body)->body.size != 1) return e;
      body = ((const pm_statements_node_t *)body)->body.nodes[0];
    }
    in = body;
  }
  if (in && (PM_NODE_TYPE(in) == PM_SELF_NODE || PM_NODE_TYPE(in) == PM_CONSTANT_READ_NODE ||
             PM_NODE_TYPE(in) == PM_CONSTANT_PATH_NODE)) return in;
  return e;
}

/* The name of the Symbol block argument `node` that LW_SYM_PROC_BLOCK lowers
   to `{ |_spx| _spx.name }` (its length, the bytes in *s); 0 for any other
   node. Used read-only by sp_pm_args_fit (SPINEL_LOWER_ROWS_CHECK) to match
   nt_sym_proc_name in analyze_util.c. */
static size_t sp_sym_proc_name(const pm_node_t *node, const char **s) {
  if (PM_NODE_TYPE(node) != PM_BLOCK_ARGUMENT_NODE) return 0;
  const pm_node_t *e = ((const pm_block_argument_node_t *)node)->expression;
  while (e && PM_NODE_TYPE(e) == PM_PARENTHESES_NODE) {
    const pm_node_t *pb = ((const pm_parentheses_node_t *)e)->body;
    if (!pb || PM_NODE_TYPE(pb) != PM_STATEMENTS_NODE || ((const pm_statements_node_t *)pb)->body.size != 1) { e = NULL; break; }
    e = ((const pm_statements_node_t *)pb)->body.nodes[0];
  }
  e = sp_sym_proc_source(e);
  if (!e || PM_NODE_TYPE(e) != PM_SYMBOL_NODE) return 0;
  const pm_symbol_node_t *y = (const pm_symbol_node_t *)e;
  const char *p = (const char *)pm_string_source(&y->unescaped);
  size_t n = pm_string_length(&y->unescaped);
  if (!p || n == 0) return 0;
  for (size_t i = 0; i < n; i++) if (p[i] == '\0') return 0;
  int word = 1;
  for (size_t i = 0; i < n; i++)
    if (!sp_word_char(p[i]) && p[i] != '?' && p[i] != '!' && (unsigned char)p[i] < 0x80) word = 0;
  if (!word && !(n == 2 && (p[0] == '-' || p[0] == '+') && p[1] == '@') && !(n == 1 && p[0] == '~'))
    return 0;
  *s = p;
  return n;
}

/* ---- Main flattening ---- */
static int flatten_node(const pm_node_t *node);
extern int g_require_unread;
static void sp_note_load_site(pm_node_type_t t, const pm_node_t *node);
static int flatten(const pm_node_t *node) {
  int saved = g_bi_base;
  /* the node's inline RBS facts, under the id flatten_node gives it next */
  if (node) sp_inline_rbs_emit(out_nt, node, node_counter);
  int id = flatten_node(node);
  sp_lower_rows_note(node, id);
  g_bi_base = saved;
  return id;
}

static void flatten_statements(int id, const pm_node_list_t *list) {
  emit_node_array(id, "body", list);
}

/* The parameter node kinds: the name, an optional default, and Prism's flags,
   whose PM_PARAMETER_FLAGS_REPEATED_PARAMETER marks a name an earlier
   parameter of the list already bound (`def m(_, _)`; nt_param_repeated). */
static void flatten_parameter(int id, const pm_node_t *node) {
  NodeKind kind = NK_NONE;
  pm_constant_id_t name = 0;
  pm_node_t *value = NULL;
  switch (PM_NODE_TYPE(node)) {
  case PM_REQUIRED_PARAMETER_NODE:
    kind = NK_RequiredParameterNode; name = ((pm_required_parameter_node_t *)node)->name; break;
  case PM_OPTIONAL_PARAMETER_NODE:
    kind = NK_OptionalParameterNode; name = ((pm_optional_parameter_node_t *)node)->name;
    value = ((pm_optional_parameter_node_t *)node)->value; break;
  case PM_REST_PARAMETER_NODE:
    kind = NK_RestParameterNode; name = ((pm_rest_parameter_node_t *)node)->name; break;
  case PM_BLOCK_PARAMETER_NODE:
    kind = NK_BlockParameterNode; name = ((pm_block_parameter_node_t *)node)->name; break;
  case PM_BLOCK_LOCAL_VARIABLE_NODE:
    kind = NK_BlockLocalVariableNode; name = ((pm_block_local_variable_node_t *)node)->name; break;
  case PM_KEYWORD_REST_PARAMETER_NODE:
    kind = NK_KeywordRestParameterNode; name = ((pm_keyword_rest_parameter_node_t *)node)->name; break;
  case PM_REQUIRED_KEYWORD_PARAMETER_NODE:
    kind = NK_RequiredKeywordParameterNode; name = ((pm_required_keyword_parameter_node_t *)node)->name; break;
  default:
    kind = NK_OptionalKeywordParameterNode; name = ((pm_optional_keyword_parameter_node_t *)node)->name;
    value = ((pm_optional_keyword_parameter_node_t *)node)->value; break;
  }
  nt_put_kind(out_nt, id, kind);
  emit_int(id, "flags", node->flags);
  if (name) emit_local(id, name, 0);
  if (value) emit_ref(id, "value", value);
}

/* An attribute's `+=`, `||=` and `&&=` calls the reader and then the writer:
   both names, the reader as `name` and the writer as `write_name`. */
static void emit_attr_names(int id, pm_constant_id_t read, pm_constant_id_t write) {
  emit_const_name(id, "name", read);
  emit_const_name(id, "write_name", write);
}

/* The Prism flags of a CallNode that the passes read by name, each written
   only when Prism set it: `recv&.name` (nt_safe_nav); `recv.name = v`,
   `recv.name=(v)` and `recv[i] = v`, which `recv.send(:name=, v)` is not
   (nt_attr_write); and a bare identifier (no receiver/parens/args), a
   variable-or-method read whose unresolved form is CRuby's NameError, not
   NoMethodError (vcall). Private calls use Prism's receiverless or literal
   self permission (nt_ignore_visibility). */
static void emit_call_flags(int id, const pm_node_t *node) {
  if (PM_NODE_FLAG_P(node, PM_CALL_NODE_FLAGS_IGNORE_VISIBILITY)) emit_int(id, "ignore_visibility", 1);
  if (PM_NODE_FLAG_P(node, PM_CALL_NODE_FLAGS_SAFE_NAVIGATION)) emit_int(id, "safe_nav", 1);
  if (PM_NODE_FLAG_P(node, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE)) emit_int(id, "attr_write", 1);
  if (PM_NODE_FLAG_P(node, PM_CALL_NODE_FLAGS_VARIABLE_CALL)) emit_int(id, "vcall", 1);
}
static void emit_index_write_fields(int id, const pm_node_t *node, pm_node_t *receiver,
                                    pm_arguments_node_t *arguments, pm_node_t *value) {
  emit_ref(id, "receiver", receiver);
  emit_ref(id, "arguments", (pm_node_t *)arguments);
  emit_ref(id, "value", value);
  emit_call_flags(id, node);
}
/* ---- Pre-analysis constant-branch evaluation (Prism AST) ----
 * Shared with analysis via pre_const.c ("One place per decision"). Runs before
 * require resolution, boot-library name scanning, and flattening so untaken
 * RUBY_PLATFORM / RUBY_ENGINE / target-fixed defined? / -D branches never load
 * missing libraries, widen inference, or pollute g_require_unread, while
 * preserving Ruby's lexical local variable declarations (`dead_locals`). */

/* A frame (a file's top level, a method, a class body) of a scanned file, and
   whether it reads the match state (`$~`, `$1`, `Regexp.last_match`): a match
   in such a frame is run, not folded, since it sets `$~` for the frame. */
typedef struct { const pm_parser_t *p; const uint8_t *start, *end; int hot; } SpPreFrame;

struct SpPreFileCtx {
  int initialized;
  int allow_engine;
  int allow_platform;
  int allow_version;
  int allow_object;
  int has_remove_const;
  int core_ops_reopened;
  int cli_defined_only;
  unsigned char *def_shadowed;
  int ndefs;
  int allow_rbconfig;   /* RbConfig is builtins/rbconfig.rb's, not the program's own */
  SpPreFrame *frames;   /* the frames of the files scanned so far */
  int nframes, capframes;
  int match_aliased;    /* a global aliases a match global (English's `$MATCH`): every frame may read one */
  unsigned char own_calls[MV_CALL_NAMES];   /* [mv_call_index] the program defines it in String */
};

static void sp_pre_ctx_free(SpPreFileCtx *c) {
  if (!c) return;
  free(c->def_shadowed);
  free(c->frames);
  memset(c, 0, sizeof *c);
}

static void sp_pre_frame_add(SpPreFileCtx *c, const SpPreFrame *f) {
  for (int i = 0; i < c->nframes; i++)
    if (c->frames[i].p == f->p && c->frames[i].start == f->start && c->frames[i].end == f->end) return;
  if (c->nframes == c->capframes) {
    c->capframes = c->capframes ? c->capframes * 2 : 64;
    c->frames = realloc(c->frames, (size_t)c->capframes * sizeof *c->frames);
    if (!c->frames) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  }
  c->frames[c->nframes++] = *f;
}

/* Does the frame `node` is in read the match state? Its innermost frame
   answers; 1 when a global aliases a match global, or no frame of its file
   is known (a file the scan skipped). */
static int sp_pre_pm_match_hot(const SpPreFileCtx *ctx, const pm_parser_t *p, const pm_node_t *node) {
  if (!ctx || ctx->match_aliased) return 1;
  const SpPreFrame *in = NULL;
  for (int i = 0; i < ctx->nframes; i++) {
    const SpPreFrame *f = &ctx->frames[i];
    if (f->p != p || node->location.start < f->start || node->location.start >= f->end) continue;
    /* the innermost: the later start, or on one start the narrower (a file
       that opens with a def starts with its method) */
    if (!in || f->start > in->start || (f->start == in->start && f->end < in->end)) in = f;
  }
  return in ? in->hot : 1;
}

/* Merge `src` into `dst`. Returns 1 if `dst` was already initialized and any
   permissive flag became more restrictive (cross-file shadowing / reopening). */
static int sp_pre_ctx_merge(SpPreFileCtx *dst, const SpPreFileCtx *src) {
  if (!dst || !src) return 0;
  if (!dst->initialized) {
    dst->initialized = 1;
    dst->allow_engine = src->allow_engine;
    dst->allow_platform = src->allow_platform;
    dst->allow_version = src->allow_version;
    dst->allow_object = src->allow_object;
    dst->allow_rbconfig = src->allow_rbconfig;
    dst->has_remove_const = src->has_remove_const;
    dst->core_ops_reopened = src->core_ops_reopened;
    memcpy(dst->own_calls, src->own_calls, sizeof dst->own_calls);
    dst->match_aliased = src->match_aliased;
    dst->frames = NULL; dst->nframes = dst->capframes = 0;
    for (int i = 0; i < src->nframes; i++) sp_pre_frame_add(dst, &src->frames[i]);
    dst->cli_defined_only = 0;
    dst->ndefs = src->ndefs;
    if (src->ndefs > 0) {
      dst->def_shadowed = calloc((size_t)src->ndefs, 1);
      if (!dst->def_shadowed) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
      if (src->def_shadowed) memcpy(dst->def_shadowed, src->def_shadowed, (size_t)src->ndefs);
    }
    return 0;
  }
  int tightened = 0;
  if (!src->allow_engine && dst->allow_engine) { dst->allow_engine = 0; tightened = 1; }
  if (!src->allow_platform && dst->allow_platform) { dst->allow_platform = 0; tightened = 1; }
  if (!src->allow_version && dst->allow_version) { dst->allow_version = 0; tightened = 1; }
  if (!src->allow_object && dst->allow_object) { dst->allow_object = 0; tightened = 1; }
  if (!src->allow_rbconfig && dst->allow_rbconfig) { dst->allow_rbconfig = 0; tightened = 1; }
  if (src->has_remove_const && !dst->has_remove_const) { dst->has_remove_const = 1; tightened = 1; }
  if (src->core_ops_reopened && !dst->core_ops_reopened) { dst->core_ops_reopened = 1; tightened = 1; }
  if (src->match_aliased && !dst->match_aliased) { dst->match_aliased = 1; tightened = 1; }
  for (int i = 0; i < MV_CALL_NAMES; i++)
    if (src->own_calls[i] && !dst->own_calls[i]) { dst->own_calls[i] = 1; tightened = 1; }
  for (int i = 0; i < src->nframes; i++) sp_pre_frame_add(dst, &src->frames[i]);
  for (int i = 0; i < dst->ndefs && i < src->ndefs; i++)
    if (src->def_shadowed && src->def_shadowed[i] && !dst->def_shadowed[i]) {
      dst->def_shadowed[i] = 1;
      tightened = 1;
    }
  return tightened;
}

static int sp_pre_pm_const_name(const pm_parser_t *p, const pm_node_t *node,
                                const char **out, size_t *len, int allow_bare) {
  if (!node) return 0;
  pm_constant_id_t cid = 0;
  if (PM_NODE_TYPE(node) == PM_CONSTANT_READ_NODE) {
    if (!allow_bare) return 0;
    cid = ((const pm_constant_read_node_t *)node)->name;
  }
  else if (PM_NODE_TYPE(node) == PM_CONSTANT_PATH_NODE) {
    const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)node;
    if (cp->parent) {
      const char *pn = NULL; size_t pl = 0;
      if (!sp_pre_pm_const_name(p, cp->parent, &pn, &pl, allow_bare)) return 0;
      if (pl != 6 || memcmp(pn, "Object", 6) != 0) return 0;
    }
    cid = cp->name;
  }
  else return 0;
  const pm_constant_t *nm = sp_pm_constant(p, cid);
  *out = (const char *)nm->start;
  *len = nm->length;
  return 1;
}

static int sp_pm_enters_basic_object(const pm_parser_t *p, const pm_node_t *node) {
  if (!node || PM_NODE_TYPE(node) != PM_CLASS_NODE) return 0;
  const char *nm = NULL; size_t len = 0;
  return sp_pre_pm_const_name(p, ((const pm_class_node_t *)node)->superclass, &nm, &len, 1) &&
         len == 11 && memcmp(nm, "BasicObject", 11) == 0;
}

static int sp_pre_pm_is_core_op_owner(const pm_parser_t *p, const pm_node_t *cpath) {
  const char *nm = NULL; size_t len = 0;
  return sp_pre_pm_const_name(p, cpath, &nm, &len, 1) && sp_pre_is_core_op_owner(nm, len);
}

static int sp_pm_body_only_defs(const pm_node_t *body) {
  if (!body) return 1;
  if (PM_NODE_TYPE(body) != PM_STATEMENTS_NODE) return 0;
  const pm_node_list_t *st = &((const pm_statements_node_t *)body)->body;
  for (size_t i = 0; i < st->size; i++)
    if (PM_NODE_TYPE(st->nodes[i]) != PM_DEF_NODE) return 0;
  return 1;
}

static int sp_pm_visit_branch(const pm_parser_t *p, const pm_node_t *node,
                              const SpPreFileCtx *pre, int *in_pattern,
                              int allow_bare, int allow_pure_lit, int *had_pre_fold,
                              bool (*visit)(const pm_node_t *, void *), void *data);

typedef struct { const pm_parser_t *p; const SpPreFileCtx *pure; int in_pattern; int hit; } SpPreOpScan;

static bool sp_pre_pm_op_visit(const pm_node_t *node, void *data) {
  SpPreOpScan *s = data;
  if (s->hit) return false;
  if (sp_pm_visit_branch(s->p, node, s->pure, &s->in_pattern, 0, 1, NULL, sp_pre_pm_op_visit, s))
    return false;
  pm_node_type_t t = PM_NODE_TYPE(node);
  if (t == PM_CLASS_NODE || t == PM_MODULE_NODE || t == PM_SINGLETON_CLASS_NODE) return false;
  if (t == PM_DEF_NODE) {
    const pm_def_node_t *d = (const pm_def_node_t *)node;
    if (!d->receiver) {
      const pm_constant_t *nm = sp_pm_constant(s->p, d->name);
      char buf[32];
      if (nm->length < sizeof buf) {
        memcpy(buf, nm->start, nm->length); buf[nm->length] = '\0';
        if (sp_pre_is_folded_op(buf)) { s->hit = 1; return false; }
      }
    }
    return false;
  }
  if (t == PM_ALIAS_METHOD_NODE) {
    const pm_node_t *nn = ((const pm_alias_method_node_t *)node)->new_name;
    if (nn && PM_NODE_TYPE(nn) == PM_INTERPOLATED_SYMBOL_NODE) { s->hit = 1; return false; }
    if (nn && PM_NODE_TYPE(nn) == PM_SYMBOL_NODE) {
      const pm_string_t *u = &((const pm_symbol_node_t *)nn)->unescaped;
      char buf[32];
      if (pm_string_length(u) < sizeof buf) {
        memcpy(buf, pm_string_source(u), pm_string_length(u)); buf[pm_string_length(u)] = '\0';
        if (sp_pre_is_folded_op(buf)) { s->hit = 1; return false; }
      }
    }
    return false;
  }
  if (t == PM_UNDEF_NODE) {
    const pm_node_list_t *nl = &((const pm_undef_node_t *)node)->names;
    for (size_t i = 0; i < nl->size; i++) {
      if (PM_NODE_TYPE(nl->nodes[i]) == PM_INTERPOLATED_SYMBOL_NODE) { s->hit = 1; return false; }
      if (PM_NODE_TYPE(nl->nodes[i]) == PM_SYMBOL_NODE) {
        const pm_string_t *u = &((const pm_symbol_node_t *)nl->nodes[i])->unescaped;
        char buf[32];
        if (pm_string_length(u) < sizeof buf) {
          memcpy(buf, pm_string_source(u), pm_string_length(u)); buf[pm_string_length(u)] = '\0';
          if (sp_pre_is_folded_op(buf)) { s->hit = 1; return false; }
        }
      }
    }
    return false;
  }
  if (t == PM_CALL_NODE) {
    const pm_call_node_t *c = (const pm_call_node_t *)node;
    if (!c->receiver && (sp_pm_name_is(s->p, c->name, "define_method") ||
                         sp_pm_name_is(s->p, c->name, "alias_method") ||
                         sp_pm_name_is(s->p, c->name, "undef_method") ||
                         sp_pm_name_is(s->p, c->name, "remove_method") ||
                         sp_pm_name_is(s->p, c->name, "include") ||
                         sp_pm_name_is(s->p, c->name, "prepend"))) {
      s->hit = 1;
      return false;
    }
  }
  return true;
}

/* The methods String's body defines, aliases or undefines by a name mv_call runs, noted in ctx->own_calls. Its own
   statements alone: one under a guard (`unless method_defined?(:upcase)`) may make none. */
static void sp_pre_own_name(SpPreFileCtx *ctx, const char *nm, size_t len) {
  int k = mv_call_index(nm, len);
  if (k >= 0) ctx->own_calls[k] = 1;
}
static void sp_pre_own_sym(SpPreFileCtx *ctx, const pm_node_t *sym) {
  if (!sym || PM_NODE_TYPE(sym) != PM_SYMBOL_NODE) return;
  const pm_string_t *u = &((const pm_symbol_node_t *)sym)->unescaped;
  sp_pre_own_name(ctx, (const char *)pm_string_source(u), pm_string_length(u));
}
static void sp_pre_own_defs(const pm_parser_t *p, const pm_node_t *body, SpPreFileCtx *ctx) {
  if (!body || PM_NODE_TYPE(body) != PM_STATEMENTS_NODE) return;
  const pm_node_list_t *st = &((const pm_statements_node_t *)body)->body;
  for (size_t i = 0; i < st->size; i++) {
    const pm_node_t *n = st->nodes[i];
    if (PM_NODE_TYPE(n) == PM_DEF_NODE && !((const pm_def_node_t *)n)->receiver) {
      const pm_constant_t *nm = sp_pm_constant(p, ((const pm_def_node_t *)n)->name);
      sp_pre_own_name(ctx, (const char *)nm->start, nm->length);
    }
    else if (PM_NODE_TYPE(n) == PM_ALIAS_METHOD_NODE) sp_pre_own_sym(ctx, ((const pm_alias_method_node_t *)n)->new_name);
    else if (PM_NODE_TYPE(n) == PM_UNDEF_NODE)
      for (size_t k = 0; k < ((const pm_undef_node_t *)n)->names.size; k++) sp_pre_own_sym(ctx, ((const pm_undef_node_t *)n)->names.nodes[k]);
  }
}

typedef struct {
  const pm_parser_t *p;
  const SpPreFileCtx *ctx;
  int allow_bare;
  int used_const;   /* PRE_USES_* */
} SpPrePev;
enum { PRE_USES_ENGINE = 1, PRE_USES_PLATFORM = 2, PRE_USES_VERSION = 4, PRE_USES_OTHER = 8 };
static int sp_pre_uses(const char *nm, size_t len) {
  return len == 11 && memcmp(nm, "RUBY_ENGINE", 11) == 0 ? PRE_USES_ENGINE : len == 13 && memcmp(nm, "RUBY_PLATFORM", 13) == 0 ? PRE_USES_PLATFORM
       : len == 12 && memcmp(nm, "RUBY_VERSION", 12) == 0 ? PRE_USES_VERSION : PRE_USES_OTHER;
}

static int sp_pre_pev_node(PevCtx *ev, pm_node_t *node, Mv *out) {
  SpPrePev *st = ev->user;
  pm_node_type_t t = PM_NODE_TYPE(node);
  const char *nm = NULL; size_t len = 0;
  if (t == PM_CONSTANT_READ_NODE || t == PM_CONSTANT_PATH_NODE) {
    if (sp_pre_pm_const_name(st->p, node, &nm, &len, st->allow_bare) &&
        sp_pre_lookup_const(nm, len, st->ctx->allow_engine, st->ctx->allow_platform,
                            st->ctx->allow_version, st->ctx->def_shadowed, out)) {
      st->used_const |= sp_pre_uses(nm, len);
      return 1;
    }
    return 0;
  }
  if (t == PM_DEFINED_NODE) {
    if (sp_pre_pm_const_name(st->p, ((const pm_defined_node_t *)node)->value, &nm, &len, st->allow_bare) &&
        (!st->ctx->cli_defined_only || sp_pre_define_index(nm, len) >= 0) &&
        sp_pre_defined_const_fixed(nm, len, st->ctx->has_remove_const) == 1) {
      st->used_const |= PRE_USES_OTHER;
      *out = (Mv){ .k = MV_STR, .s = (char *)"constant", .slen = 8 };
      return 1;
    }
    return 0;
  }
  return 0;
}

/* Is `node` `RbConfig::CONFIG` (`::RbConfig::CONFIG` too; the bare RbConfig
   only where a bare constant is Object's, allow_bare), the build
   configuration builtins/rbconfig.rb gives a program that defines none? */
static int sp_pre_pm_is_rbconfig_config(const pm_parser_t *p, const pm_node_t *node, int allow_bare) {
  if (!node || PM_NODE_TYPE(node) != PM_CONSTANT_PATH_NODE) return 0;
  const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)node;
  const pm_constant_t *cn = sp_pm_constant(p, cp->name);
  if (!cp->parent || cn->length != 6 || memcmp(cn->start, "CONFIG", 6) != 0) return 0;
  pm_constant_id_t pid;
  if (PM_NODE_TYPE(cp->parent) == PM_CONSTANT_READ_NODE) {
    if (!allow_bare) return 0;
    pid = ((const pm_constant_read_node_t *)cp->parent)->name;
  }
  else if (PM_NODE_TYPE(cp->parent) == PM_CONSTANT_PATH_NODE && !((const pm_constant_path_node_t *)cp->parent)->parent)
    pid = ((const pm_constant_path_node_t *)cp->parent)->name;
  else return 0;
  const pm_constant_t *pn = sp_pm_constant(p, pid);
  return pn->length == 8 && memcmp(pn->start, "RbConfig", 8) == 0;
}

static int sp_pre_pev_call(PevCtx *ev, pm_call_node_t *c, Mv *out) {
  SpPrePev *st = ev->user;
  if (c->block || !c->receiver || st->ctx->core_ops_reopened) return 0;
  int snav = PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_SAFE_NAVIGATION);
  const pm_constant_t *nm = sp_pm_constant(st->p, c->name);
  char op[32];
  if (nm->length >= sizeof op) return 0;
  memcpy(op, nm->start, nm->length);
  op[nm->length] = '\0';
  size_t ac = c->arguments ? c->arguments->arguments.size : 0;
  pm_node_t **av = c->arguments ? c->arguments->arguments.nodes : NULL;
  /* RbConfig::CONFIG["host_os"]: the target's, when RbConfig is the builtin's */
  if (!snav && ac == 1 && st->ctx->allow_rbconfig && strcmp(op, "[]") == 0 && PM_NODE_TYPE(av[0]) == PM_STRING_NODE &&
      sp_pre_pm_is_rbconfig_config(st->p, c->receiver, st->allow_bare)) {
    const pm_string_t *u = &((const pm_string_node_t *)av[0])->unescaped;
    const char *v = sp_pre_rbconfig_value((const char *)pm_string_source(u), pm_string_length(u));
    if (!v) return 0;
    st->used_const = 1;
    *out = (Mv){ .k = MV_STR, .s = (char *)v, .slen = strlen(v) };
    return 1;
  }
  /* `RUBY_PLATFORM =~ /mswin|mingw/`, `!~`, `match?`, the regexp on either side */
  if (!snav && ac == 1 && (strcmp(op, "=~") == 0 || strcmp(op, "!~") == 0 || strcmp(op, "match?") == 0)) {
    const pm_node_t *re = PM_NODE_TYPE(av[0]) == PM_REGULAR_EXPRESSION_NODE ? av[0]
                        : PM_NODE_TYPE(c->receiver) == PM_REGULAR_EXPRESSION_NODE ? c->receiver : NULL;
    if (!re) return 0;
    if (strcmp(op, "match?") != 0 && sp_pre_pm_match_hot(st->ctx, st->p, (const pm_node_t *)c)) return 0;
    Mv sv;
    if (!pev_eval(ev, re == av[0] ? c->receiver : av[0], &sv)) return 0;
    const pm_string_t *u = &((const pm_regular_expression_node_t *)re)->unescaped;
    return sp_pre_eval_regexp_match(&sv, (const char *)pm_string_source(u), pm_string_length(u),
                                    PM_NODE_FLAG_P(re, PM_REGULAR_EXPRESSION_FLAGS_IGNORE_CASE) != 0, op, out);
  }
  if (!snav && st->ctx->allow_object && strcmp(op, "const_defined?") == 0 && ac == 1) {
    const char *rn = NULL; size_t rl = 0;
    const pm_string_t *arg_s = PM_NODE_TYPE(av[0]) == PM_SYMBOL_NODE ? &((const pm_symbol_node_t *)av[0])->unescaped :
                               PM_NODE_TYPE(av[0]) == PM_STRING_NODE ? &((const pm_string_node_t *)av[0])->unescaped : NULL;
    if (arg_s && sp_pre_pm_const_name(st->p, c->receiver, &rn, &rl, st->allow_bare) && rl == 6 && memcmp(rn, "Object", 6) == 0 &&
        (!st->ctx->cli_defined_only || sp_pre_define_index((const char *)pm_string_source(arg_s), pm_string_length(arg_s)) >= 0) &&
        sp_pre_defined_const_fixed((const char *)pm_string_source(arg_s), pm_string_length(arg_s), st->ctx->has_remove_const) == 1) {
      st->used_const = 1;
      *out = (Mv){ .k = MV_TRUE };
      return 1;
    }
    return 0;
  }
  Mv rv;
  if (!pev_eval(ev, c->receiver, &rv)) return 0;
  if (snav && rv.k == MV_NIL) return 0;
  if (ac == 0)
    return sp_pre_is_folded_op(op) && mv_call(op, rv, 0, mv_undef(), out);
  if (strcmp(op, "start_with?") == 0 || strcmp(op, "end_with?") == 0) {
    if (ac > 16) return 0;
    Mv avals[16];
    for (size_t i = 0; i < ac; i++)
      if (!pev_eval(ev, av[i], &avals[i])) return 0;
    return sp_pre_eval_str_affix(&rv, strcmp(op, "start_with?") == 0, avals, (int)ac, out);
  }
  if (ac == 1) {
    if (!sp_pre_is_folded_op(op)) return 0;
    Mv av0;
    if (!pev_eval(ev, av[0], &av0)) return 0;
    return mv_call(op, rv, 1, av0, out);
  }
  return 0;
}

static const PevHooks sp_pre_pev_hooks = { sp_pre_pev_node, sp_pre_pev_call };

/* The value the facts fix for `node`; 0 when none. `*used` says whether a
   fixed constant decided it. */
static int sp_pre_pm_value(const pm_parser_t *p, const pm_node_t *node, const SpPreFileCtx *ctx, int allow_bare,
                           Mv *out, int *used) {
  if (!node || !ctx) return 0;
  SpPrePev st = { p, ctx, allow_bare, 0 };
  PevCtx ev;
  memset(&ev, 0, sizeof ev);
  ev.parser = p;
  ev.hooks = &sp_pre_pev_hooks;
  ev.user = &st;
  ev.borrow_str = 1;
  ev.pre_mode = 1;
  if (!pev_eval(&ev, (pm_node_t *)node, out)) return 0;
  *used = st.used_const;
  return 1;
}

/* 1 if provably truthy, 0 if provably falsy, -1 otherwise.
 * When allow_pure_lit == 0, only predicates that depend on a provably fixed
 * compile-time constant (RUBY_ENGINE, RUBY_PLATFORM, RUBY_VERSION, -D NAME,
 * or target-fixed defined?) are folded. */
static int sp_pre_pm_truth(const pm_parser_t *p, const pm_node_t *node, const SpPreFileCtx *ctx,
                           int allow_bare, int allow_pure_lit) {
  Mv v; int used = 0;
  if (!sp_pre_pm_value(p, node, ctx, allow_bare, &v, &used)) return -1;
  if (!allow_pure_lit && !used) return -1;
  return mv_truthy(v) ? 1 : 0;
}
/* A `case` whose predicate the facts fix, with `when` conditions that are
   regexps of plain alternatives or values the facts fix (`case
   RbConfig::CONFIG["host_os"] when /mswin|mingw/`): 1 when the branch that
   runs is decided, `*live` its statements (NULL for an empty one) and
   `*is_else` whether it is the else, or no when matched. 0 when a condition
   ahead of the first match is not decided here, or the predicate is not
   fixed, which leaves the case to run time; so does a program that reopens a
   core `===` or `==`, and a frame that reads the match state, which a
   regexp `when` sets. */
static int sp_pre_pm_case_live(const pm_parser_t *p, const pm_case_node_t *n, const SpPreFileCtx *ctx, int allow_bare,
                               const pm_node_t **live, int *is_else) {
  if (!n->predicate || !ctx || ctx->core_ops_reopened) return 0;
  int used = 0; Mv pv;
  if (!sp_pre_pm_value(p, n->predicate, ctx, allow_bare, &pv, &used) || !used) return 0;
  for (size_t i = 0; i < n->conditions.size; i++) {
    const pm_when_node_t *w = (const pm_when_node_t *)n->conditions.nodes[i];
    for (size_t k = 0; k < w->conditions.size; k++) {
      const pm_node_t *cn = w->conditions.nodes[k];
      int hit;
      if (PM_NODE_TYPE(cn) == PM_REGULAR_EXPRESSION_NODE) {
        if (sp_pre_pm_match_hot(ctx, p, cn)) return 0;
        const pm_string_t *u = &((const pm_regular_expression_node_t *)cn)->unescaped;
        Mv r;
        if (!sp_pre_eval_regexp_match(&pv, (const char *)pm_string_source(u), pm_string_length(u),
                                      PM_NODE_FLAG_P(cn, PM_REGULAR_EXPRESSION_FLAGS_IGNORE_CASE) != 0, "===", &r)) return 0;
        hit = mv_truthy(r);
      }
      else {
        int cu = 0; Mv cv;
        if (PM_NODE_TYPE(cn) == PM_SPLAT_NODE || !sp_pre_pm_value(p, cn, ctx, allow_bare, &cv, &cu)) return 0;
        hit = mv_eq(cv, pv);
      }
      if (hit) {
        *live = (const pm_node_t *)w->statements;
        *is_else = 0;
        return 1;
      }
    }
  }
  *live = n->else_clause ? (const pm_node_t *)n->else_clause->statements : NULL;
  *is_else = 1;
  return 1;
}

typedef struct {
  const pm_node_t *pred, *body, *other;
  int is_unless;
} SpPmCond;

static int sp_pm_cond_parts(const pm_node_t *node, SpPmCond *out) {
  if (PM_NODE_TYPE(node) == PM_UNLESS_NODE) {
    const pm_unless_node_t *n = (const pm_unless_node_t *)node;
    out->pred = n->predicate; out->body = (const pm_node_t *)n->statements;
    out->other = (const pm_node_t *)n->else_clause; out->is_unless = 1;
    return 1;
  }
  if (PM_NODE_TYPE(node) == PM_IF_NODE) {
    const pm_if_node_t *n = (const pm_if_node_t *)node;
    out->pred = n->predicate; out->body = (const pm_node_t *)n->statements;
    out->other = n->subsequent; out->is_unless = 0;
    return 1;
  }
  return 0;
}

/* Constant-guard branch pruning shared by the Prism walkers: tracks
 * `*in_pattern` across `PM_IN_NODE` / `PM_PINNED_EXPRESSION_NODE` (mirroring
 * `flat_in` / `flatten_pattern_node` / `flat_cond` so `in pat if guard` is not
 * folded while expressions inside `^(expr)` and guard predicates still prune)
 * and walks only the live arm of a statically decided `case` / `if` / `unless`.
 * Returns 1 if `node` was handled. */
static int sp_pm_visit_branch(const pm_parser_t *p, const pm_node_t *node,
                              const SpPreFileCtx *pre, int *in_pattern,
                              int allow_bare, int allow_pure_lit, int *had_pre_fold,
                              bool (*visit)(const pm_node_t *, void *), void *data) {
  pm_node_type_t t = PM_NODE_TYPE(node);
  if (t == PM_IN_NODE) {
    const pm_in_node_t *in = (const pm_in_node_t *)node;
    int prev = *in_pattern;
    *in_pattern = 1;
    if (in->pattern) pm_visit_node(in->pattern, visit, data);
    *in_pattern = prev;
    if (in->statements) pm_visit_node((const pm_node_t *)in->statements, visit, data);
    return 1;
  }
  if (t == PM_PINNED_EXPRESSION_NODE) {
    const pm_pinned_expression_node_t *pe = (const pm_pinned_expression_node_t *)node;
    int prev = *in_pattern;
    *in_pattern = 0;
    if (pe->expression) pm_visit_node(pe->expression, visit, data);
    *in_pattern = prev;
    return 1;
  }
  if (*in_pattern) {
    SpPmCond c;
    if (!sp_pm_cond_parts(node, &c)) return 0;
    int prev = *in_pattern;
    *in_pattern = 0;
    if (c.pred) pm_visit_node(c.pred, visit, data);
    *in_pattern = prev;
    if (c.body) pm_visit_node(c.body, visit, data);
    *in_pattern = 0;
    if (c.other) pm_visit_node(c.other, visit, data);
    *in_pattern = prev;
    return 1;
  }
  if (!pre) return 0;
  const pm_node_t *live = NULL;
  if (t == PM_CASE_NODE) {
    int is_else = 0;
    if (!sp_pre_pm_case_live(p, (const pm_case_node_t *)node, pre, allow_bare, &live, &is_else)) return 0;
  }
  else {
    SpPmCond c;
    if (!sp_pm_cond_parts(node, &c)) return 0;
    int tr = sp_pre_pm_truth(p, c.pred, pre, allow_bare, allow_pure_lit);
    if (tr < 0) return 0;
    live = (tr != c.is_unless) ? c.body : c.other;
  }
  if (had_pre_fold) *had_pre_fold = 1;
  if (live) pm_visit_node(live, visit, data);
  return 1;
}

/* `pre` is the file's constant-guard facts (sp_pre_pm_truth): an alias in a
   branch a fixed guard rules out (`if RUBY_ENGINE == "jruby"`) never runs,
   so it is not collected, as a dead branch's require is skipped */
typedef struct { const pm_parser_t *p; const SpPreFileCtx *pre; int in_pattern; } SpGaCollect;
static bool sp_gvar_alias_visit(const pm_node_t *node, void *data) {
  SpGaCollect *cx = data;
  if (sp_pm_visit_branch(cx->p, node, cx->pre, &cx->in_pattern, 1, 1, NULL, sp_gvar_alias_visit, data)) return false;
  if (PM_NODE_TYPE(node) != PM_ALIAS_GLOBAL_VARIABLE_NODE) return true;
  const pm_alias_global_variable_node_t *n = (const pm_alias_global_variable_node_t *)node;
  if (PM_NODE_TYPE(n->new_name) != PM_GLOBAL_VARIABLE_READ_NODE) return false;
  SpGvarAlias a = { NULL, 0, NULL, 0 };
  switch (PM_NODE_TYPE(n->old_name)) {
  case PM_GLOBAL_VARIABLE_READ_NODE:
    a.to = sp_pool_str(cx->p, ((const pm_global_variable_read_node_t *)n->old_name)->name);
    if (sp_gvar_special(a.to)) a.kind = SP_GA_GVAR;
    else {
      /* an alias of a name an earlier alias made one of a special (`alias $one $<; alias $two $one`) aliases
         that special; another ordinary global undoes an earlier special alias of the name */
      const SpGvarAlias *prev = NULL;
      for (int i = g_ngvar_alias - 1; i >= 0 && !prev; i--)
        if (strcmp(g_gvar_alias[i].from, a.to) == 0) prev = &g_gvar_alias[i];
      free(a.to); a.to = NULL; a.kind = SP_GA_NONE;
      if (prev && prev->kind != SP_GA_NONE) { a.kind = prev->kind; a.to = prev->to ? strdup(prev->to) : NULL; a.number = prev->number; }
    }
    if (a.kind == SP_GA_GVAR && strcmp(a.to, "$>") == 0) { free(a.to); a.to = strdup("$stdout"); }   /* (sp_gvar_canon) */
    break;
  case PM_BACK_REFERENCE_READ_NODE:
    a.to = sp_pool_str(cx->p, ((const pm_back_reference_read_node_t *)n->old_name)->name);
    a.kind = SP_GA_BACKREF;
    break;
  case PM_NUMBERED_REFERENCE_READ_NODE:
    a.number = (int)((const pm_numbered_reference_read_node_t *)n->old_name)->number;
    a.kind = SP_GA_NUMREF;
    break;
  default:
    return false;
  }
  a.from = sp_pool_str(cx->p, ((const pm_global_variable_read_node_t *)n->new_name)->name);
  if (g_ngvar_alias == g_capgvar_alias) {
    g_capgvar_alias = g_capgvar_alias ? g_capgvar_alias * 2 : 16;
    g_gvar_alias = realloc(g_gvar_alias, (size_t)g_capgvar_alias * sizeof *g_gvar_alias);
    if (!g_gvar_alias) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  }
  g_gvar_alias[g_ngvar_alias++] = a;   /* a later alias of the same name wins (lookup scans back) */
  return false;
}
static void sp_gvar_alias_collect(const pm_parser_t *p, const pm_node_t *root, const SpPreFileCtx *pre) {
  if (!root) return;
  SpGaCollect cx = { p, pre, 0 };
  pm_visit_node(root, sp_gvar_alias_visit, &cx);
}

/* Does the frame whose body is under `node` read the match state? The reads
   of its own frame count (a block's are its frame's); a nested def, class or
   module is a frame of its own. As subtree_reads_match_globals reads the
   flattened tree. */
typedef struct { const pm_parser_t *p; int hit; } SpPreMatchScan;
static bool sp_pre_pm_match_read_visit(const pm_node_t *node, void *data) {
  SpPreMatchScan *m = data;
  if (m->hit) return false;
  switch (PM_NODE_TYPE(node)) {
  case PM_DEF_NODE: case PM_CLASS_NODE: case PM_MODULE_NODE: case PM_SINGLETON_CLASS_NODE: return false;
  case PM_BACK_REFERENCE_READ_NODE: case PM_NUMBERED_REFERENCE_READ_NODE: m->hit = 1; return false;
  /* `$~ ||= v`, `&&=`: a read of the state before the write */
  case PM_GLOBAL_VARIABLE_READ_NODE: case PM_GLOBAL_VARIABLE_OR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_AND_WRITE_NODE: case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE: {
    pm_constant_id_t id = PM_NODE_TYPE(node) == PM_GLOBAL_VARIABLE_READ_NODE ? ((const pm_global_variable_read_node_t *)node)->name
                        : PM_NODE_TYPE(node) == PM_GLOBAL_VARIABLE_OR_WRITE_NODE ? ((const pm_global_variable_or_write_node_t *)node)->name
                        : PM_NODE_TYPE(node) == PM_GLOBAL_VARIABLE_AND_WRITE_NODE ? ((const pm_global_variable_and_write_node_t *)node)->name
                        : ((const pm_global_variable_operator_write_node_t *)node)->name;
    const pm_constant_t *nm = sp_pm_constant(m->p, id);
    if (sp_pre_is_match_global((const char *)nm->start, nm->length)) { m->hit = 1; return false; }
    return true;
  }
  case PM_CALL_NODE: {
    const pm_call_node_t *c = (const pm_call_node_t *)node;
    const pm_constant_t *nm = sp_pm_constant(m->p, c->name);
    const char *rn = NULL; size_t rl = 0;
    if (nm->length == 10 && memcmp(nm->start, "last_match", 10) == 0 && c->receiver &&
        sp_pre_pm_const_name(m->p, c->receiver, &rn, &rl, 1) && rl == 6 && memcmp(rn, "Regexp", 6) == 0) { m->hit = 1; return false; }
    return true;
  }
  default: return true;
  }
}

/* Note the frame `node` opens (a def, class, module, singleton class, or the
   program) and whether its body reads the match state. */
static void sp_pre_note_frame(const pm_parser_t *p, SpPreFileCtx *ctx, const pm_node_t *node) {
  const pm_node_t *body = NULL;
  switch (PM_NODE_TYPE(node)) {
  case PM_DEF_NODE: body = ((const pm_def_node_t *)node)->body; break;
  case PM_CLASS_NODE: body = ((const pm_class_node_t *)node)->body; break;
  case PM_MODULE_NODE: body = ((const pm_module_node_t *)node)->body; break;
  case PM_SINGLETON_CLASS_NODE: body = ((const pm_singleton_class_node_t *)node)->body; break;
  case PM_PROGRAM_NODE: body = (const pm_node_t *)((const pm_program_node_t *)node)->statements; break;
  default: return;
  }
  SpPreMatchScan m = { p, 0 };
  /* a method's parameter defaults are its frame's (its receiver, `def obj.m`, the enclosing one's) */
  if (PM_NODE_TYPE(node) == PM_DEF_NODE && ((const pm_def_node_t *)node)->parameters)
    pm_visit_node((const pm_node_t *)((const pm_def_node_t *)node)->parameters, sp_pre_pm_match_read_visit, &m);
  if (body) pm_visit_node(body, sp_pre_pm_match_read_visit, &m);
  SpPreFrame f = { p, node->location.start, node->location.end, m.hit };
  sp_pre_frame_add(ctx, &f);
}

typedef struct {
  const pm_parser_t *p;
  SpPreFileCtx *ctx;
  SpPreFileCtx pure;
  unsigned char *def_guarded;
  unsigned char *all_shad;
  int in_cli_def_dead;
  int in_pattern;
  int in_bo;
  int nest_depth;
  unsigned char *def_guarded_call;   /* guarded by a predicate that makes a call */
  int in_cli_def_dead_call;
} SpPreScan;

static void sp_pre_scan_note_const(SpPreScan *s, const char *nm, size_t len, int is_class_or_mod) {
  if (!nm || !len) return;
  if (len == 11 && memcmp(nm, "RUBY_ENGINE", 11) == 0) s->ctx->allow_engine = 0;
  else if (len == 13 && memcmp(nm, "RUBY_PLATFORM", 13) == 0) s->ctx->allow_platform = 0;
  else if (len == 12 && memcmp(nm, "RUBY_VERSION", 12) == 0) s->ctx->allow_version = 0;
  else if (!is_class_or_mod && len == 6 && memcmp(nm, "Object", 6) == 0) s->ctx->allow_object = 0;
  if (len == 8 && memcmp(nm, "RbConfig", 8) == 0) s->ctx->allow_rbconfig = 0;
  int di = sp_pre_define_index(nm, len);
  if (di >= 0 && di < s->ctx->ndefs) {
    if (s->in_cli_def_dead) {
      s->def_guarded[di] = 1;
      if (s->in_cli_def_dead_call) s->def_guarded_call[di] = 1;
    }
    else s->ctx->def_shadowed[di] = 1;
  }
}

/* Effective method name of a call, resolving send/__send__/public_send when its
   first argument is a Symbol or String literal (`*via` = 1 if dispatched via send). */
static int sp_pre_pm_sent_name(const pm_parser_t *p, const pm_call_node_t *c,
                               const char **out, size_t *len, int *via) {
  const pm_constant_t *nm = sp_pm_constant(p, c->name);
  *via = 0;
  if ((nm->length == 4 && memcmp(nm->start, "send", 4) == 0) ||
      (nm->length == 8 && memcmp(nm->start, "__send__", 8) == 0) ||
      (nm->length == 11 && memcmp(nm->start, "public_send", 11) == 0)) {
    const pm_node_t *a0 = c->arguments && c->arguments->arguments.size >= 1 ? c->arguments->arguments.nodes[0] : NULL;
    const pm_string_t *u = a0 && PM_NODE_TYPE(a0) == PM_SYMBOL_NODE ? &((const pm_symbol_node_t *)a0)->unescaped
                         : a0 && PM_NODE_TYPE(a0) == PM_STRING_NODE ? &((const pm_string_node_t *)a0)->unescaped : NULL;
    if (!u) return 0;
    *out = (const char *)pm_string_source(u);
    *len = pm_string_length(u);
    *via = 1;
    return 1;
  }
  *out = (const char *)nm->start;
  *len = nm->length;
  return 1;
}

/* Does deciding `pred` make a call: anything but defined?, and, or and
   parentheses around them? `defined?(NAME)` dispatches no method, so a
   reopened core operator cannot change what it answers. */
static int sp_pre_pm_pred_calls(const pm_node_t *pred) {
  if (!pred) return 0;
  switch (PM_NODE_TYPE(pred)) {
    case PM_DEFINED_NODE: return 0;
    case PM_AND_NODE: return sp_pre_pm_pred_calls(((const pm_and_node_t *)pred)->left) ||
                             sp_pre_pm_pred_calls(((const pm_and_node_t *)pred)->right);
    case PM_OR_NODE: return sp_pre_pm_pred_calls(((const pm_or_node_t *)pred)->left) ||
                            sp_pre_pm_pred_calls(((const pm_or_node_t *)pred)->right);
    case PM_PARENTHESES_NODE: {
      const pm_node_t *b = ((const pm_parentheses_node_t *)pred)->body;
      if (b && PM_NODE_TYPE(b) == PM_STATEMENTS_NODE && ((const pm_statements_node_t *)b)->body.size == 1)
        return sp_pre_pm_pred_calls(((const pm_statements_node_t *)b)->body.nodes[0]);
      return 1;
    }
    default: return 1;
  }
}

static bool sp_pre_scan_visit(const pm_node_t *node, void *data) {
  SpPreScan *s = data;
  pm_node_type_t t = PM_NODE_TYPE(node);
  if (t == PM_DEF_NODE || t == PM_CLASS_NODE || t == PM_MODULE_NODE || t == PM_SINGLETON_CLASS_NODE) sp_pre_note_frame(s->p, s->ctx, node);
  if (sp_pm_visit_branch(s->p, node, &s->pure, &s->in_pattern, !s->in_bo, 1, NULL, sp_pre_scan_visit, s))
    return false;
  SpPmCond cond;
  if (!s->in_pattern && s->ctx->ndefs > 0 && s->all_shad && sp_pm_cond_parts(node, &cond)) {
    /* Evaluate ONLY `defined?(NAME)` / `Object.const_defined?(:NAME)` for CLI -D
       defines (all -D values shadowed) so `NAME = "default" unless defined?(NAME)`
       marks its dead default write as guarded rather than shadowing NAME. */
    SpPreFileCtx dctx = { 1, 0, 0, 0, s->ctx->allow_object, 0, 0, 1, s->all_shad, s->ctx->ndefs };
    int tr = sp_pre_pm_truth(s->p, cond.pred, &dctx, !s->in_bo, 0);
    if (tr >= 0) {
      int take_body = tr != cond.is_unless, calls = sp_pre_pm_pred_calls(cond.pred);
      pm_visit_node(cond.pred, sp_pre_scan_visit, s);
      if (cond.body) {
        s->in_cli_def_dead += !take_body; s->in_cli_def_dead_call += !take_body && calls;
        pm_visit_node(cond.body, sp_pre_scan_visit, s);
        s->in_cli_def_dead -= !take_body; s->in_cli_def_dead_call -= !take_body && calls;
      }
      if (cond.other) {
        s->in_cli_def_dead += take_body; s->in_cli_def_dead_call += take_body && calls;
        pm_visit_node(cond.other, sp_pre_scan_visit, s);
        s->in_cli_def_dead -= take_body; s->in_cli_def_dead_call -= take_body && calls;
      }
      return false;
    }
  }
  switch (t) {
    case PM_CONSTANT_WRITE_NODE:
    case PM_CONSTANT_OPERATOR_WRITE_NODE:
    case PM_CONSTANT_OR_WRITE_NODE:
    case PM_CONSTANT_AND_WRITE_NODE:
    case PM_CONSTANT_TARGET_NODE: {
      pm_constant_id_t cid = t == PM_CONSTANT_WRITE_NODE ? ((const pm_constant_write_node_t *)node)->name
                           : t == PM_CONSTANT_OPERATOR_WRITE_NODE ? ((const pm_constant_operator_write_node_t *)node)->name
                           : t == PM_CONSTANT_OR_WRITE_NODE ? ((const pm_constant_or_write_node_t *)node)->name
                           : t == PM_CONSTANT_AND_WRITE_NODE ? ((const pm_constant_and_write_node_t *)node)->name
                           : ((const pm_constant_target_node_t *)node)->name;
      const pm_constant_t *nm = sp_pm_constant(s->p, cid);
      sp_pre_scan_note_const(s, (const char *)nm->start, nm->length, 0);
      break;
    }
    case PM_CONSTANT_PATH_WRITE_NODE:
    case PM_CONSTANT_PATH_OPERATOR_WRITE_NODE:
    case PM_CONSTANT_PATH_OR_WRITE_NODE:
    case PM_CONSTANT_PATH_AND_WRITE_NODE:
    case PM_CONSTANT_PATH_TARGET_NODE: {
      const pm_node_t *tgt = t == PM_CONSTANT_PATH_WRITE_NODE ? (const pm_node_t *)((const pm_constant_path_write_node_t *)node)->target
                           : t == PM_CONSTANT_PATH_OPERATOR_WRITE_NODE ? (const pm_node_t *)((const pm_constant_path_operator_write_node_t *)node)->target
                           : t == PM_CONSTANT_PATH_OR_WRITE_NODE ? (const pm_node_t *)((const pm_constant_path_or_write_node_t *)node)->target
                           : t == PM_CONSTANT_PATH_AND_WRITE_NODE ? (const pm_node_t *)((const pm_constant_path_and_write_node_t *)node)->target
                           : node;
      if (t == PM_CONSTANT_PATH_TARGET_NODE) {
        const pm_constant_path_target_node_t *cpt = (const pm_constant_path_target_node_t *)node;
        const pm_constant_t *cn = sp_pm_constant(s->p, cpt->name);
        const char *pn = NULL; size_t pl = 0;
        int is_top = !cpt->parent || (sp_pre_pm_const_name(s->p, cpt->parent, &pn, &pl, 1) && pl == 6 && memcmp(pn, "Object", 6) == 0);
        sp_pre_scan_note_const(s, (const char *)cn->start, cn->length, !is_top);
      }
      else if (tgt && PM_NODE_TYPE(tgt) == PM_CONSTANT_PATH_NODE) {
        const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)tgt;
        const pm_constant_t *cn = sp_pm_constant(s->p, cp->name);
        const char *tn = NULL; size_t tl = 0;
        int is_top = sp_pre_pm_const_name(s->p, tgt, &tn, &tl, 1);
        sp_pre_scan_note_const(s, (const char *)cn->start, cn->length, !is_top);
      }
      break;
    }
    case PM_CLASS_NODE: case PM_MODULE_NODE: {
      int is_cls = t == PM_CLASS_NODE;
      const pm_node_t *cp = is_cls ? ((const pm_class_node_t *)node)->constant_path
                                   : ((const pm_module_node_t *)node)->constant_path;
      const pm_node_t *sup = is_cls ? ((const pm_class_node_t *)node)->superclass : NULL;
      const pm_node_t *body = is_cls ? ((const pm_class_node_t *)node)->body
                                     : ((const pm_module_node_t *)node)->body;
      if (cp && PM_NODE_TYPE(cp) == PM_CONSTANT_READ_NODE) {
        const pm_constant_t *cn = sp_pm_constant(s->p, ((const pm_constant_read_node_t *)cp)->name);
        sp_pre_scan_note_const(s, (const char *)cn->start, cn->length, 1);
      }
      else if (cp && PM_NODE_TYPE(cp) == PM_CONSTANT_PATH_NODE) {
        const pm_constant_t *cn = sp_pm_constant(s->p, ((const pm_constant_path_node_t *)cp)->name);
        sp_pre_scan_note_const(s, (const char *)cn->start, cn->length, 1);
      }
      const char *top_nm = NULL; size_t top_len = 0;
      int opens_top = sp_pre_pm_const_name(s->p, cp, &top_nm, &top_len, s->nest_depth == 0);
      if (!s->ctx->core_ops_reopened && body && opens_top && sp_pre_is_core_op_owner(top_nm, top_len)) {
        SpPreOpScan os = { s->p, &s->pure, 0, 0 };
        pm_visit_node(body, sp_pre_pm_op_visit, &os);
        if (os.hit) s->ctx->core_ops_reopened = 1;
      }
      if (is_cls && opens_top && top_len == 6 && memcmp(top_nm, "String", 6) == 0) sp_pre_own_defs(s->p, body, s->ctx);
      if (cp) pm_visit_node(cp, sp_pre_scan_visit, s);
      if (sup) pm_visit_node(sup, sp_pre_scan_visit, s);
      int is_bo = sp_pm_enters_basic_object(s->p, node);
      int is_top_obj = is_cls && opens_top && top_len == 6 && memcmp(top_nm, "Object", 6) == 0;
      s->in_bo += is_bo;
      if (!is_top_obj) s->nest_depth++;
      if (body) pm_visit_node(body, sp_pre_scan_visit, s);
      if (!is_top_obj) s->nest_depth--;
      s->in_bo -= is_bo;
      return false;
    }
    case PM_SINGLETON_CLASS_NODE: {
      const pm_singleton_class_node_t *sc = (const pm_singleton_class_node_t *)node;
      if (sc->expression) pm_visit_node(sc->expression, sp_pre_scan_visit, s);
      s->nest_depth++;
      if (sc->body) pm_visit_node(sc->body, sp_pre_scan_visit, s);
      s->nest_depth--;
      return false;
    }
    /* `RbConfig::CONFIG["host_os"] += s`, `||=`, `&&=`, and a target of a
       multiple assignment write the table as its `[]=` does */
    case PM_INDEX_OPERATOR_WRITE_NODE: case PM_INDEX_AND_WRITE_NODE: case PM_INDEX_OR_WRITE_NODE: case PM_INDEX_TARGET_NODE: {
      const pm_node_t *recv = t == PM_INDEX_OPERATOR_WRITE_NODE ? ((const pm_index_operator_write_node_t *)node)->receiver
                            : t == PM_INDEX_AND_WRITE_NODE ? ((const pm_index_and_write_node_t *)node)->receiver
                            : t == PM_INDEX_OR_WRITE_NODE ? ((const pm_index_or_write_node_t *)node)->receiver
                            : ((const pm_index_target_node_t *)node)->receiver;
      if (recv && sp_pre_pm_is_rbconfig_config(s->p, recv, 1)) s->ctx->allow_rbconfig = 0;
      break;
    }
    /* `alias $m $~` (English's): a read of the alias reads the match state */
    case PM_ALIAS_GLOBAL_VARIABLE_NODE: {
      const pm_node_t *old = ((const pm_alias_global_variable_node_t *)node)->old_name;
      if (!old) break;
      if (PM_NODE_TYPE(old) == PM_BACK_REFERENCE_READ_NODE || PM_NODE_TYPE(old) == PM_NUMBERED_REFERENCE_READ_NODE) s->ctx->match_aliased = 1;
      else if (PM_NODE_TYPE(old) == PM_GLOBAL_VARIABLE_READ_NODE) {
        const pm_constant_t *nm = sp_pm_constant(s->p, ((const pm_global_variable_read_node_t *)old)->name);
        if (sp_pre_is_match_global((const char *)nm->start, nm->length)) s->ctx->match_aliased = 1;
      }
      break;
    }
    case PM_CALL_NODE: {
      const pm_call_node_t *c = (const pm_call_node_t *)node;
      const char *mn = NULL; size_t ml = 0; int via = 0;
      if (!sp_pre_pm_sent_name(s->p, c, &mn, &ml, &via)) break;
      if (c->receiver && sp_pre_pm_is_rbconfig_config(s->p, c->receiver, 1) && sp_pre_is_hash_mutator(mn, ml))
        s->ctx->allow_rbconfig = 0;
      if (ml == 12 && memcmp(mn, "remove_const", 12) == 0) {
        s->ctx->has_remove_const = 1;
      }
      else if (ml == 9 && memcmp(mn, "const_set", 9) == 0) {
        size_t ai = (size_t)via;
        const pm_node_t *a0 = c->arguments && c->arguments->arguments.size > ai ? c->arguments->arguments.nodes[ai] : NULL;
        const pm_string_t *u = a0 && PM_NODE_TYPE(a0) == PM_SYMBOL_NODE ? &((const pm_symbol_node_t *)a0)->unescaped
                             : a0 && PM_NODE_TYPE(a0) == PM_STRING_NODE ? &((const pm_string_node_t *)a0)->unescaped : NULL;
        if (u) sp_pre_scan_note_const(s, (const char *)pm_string_source(u), pm_string_length(u), 0);
        else if (s->ctx->ndefs > 0) memset(s->ctx->def_shadowed, 1, (size_t)s->ctx->ndefs);
      }
      else if (!s->ctx->core_ops_reopened && c->receiver &&
               ((ml == 13 && memcmp(mn, "define_method", 13) == 0) ||
                (ml == 12 && memcmp(mn, "alias_method", 12) == 0) ||
                (ml == 12 && memcmp(mn, "undef_method", 12) == 0) ||
                (ml == 13 && memcmp(mn, "remove_method", 13) == 0) ||
                (ml == 7 && memcmp(mn, "include", 7) == 0) ||
                (ml == 7 && memcmp(mn, "prepend", 7) == 0) ||
                (ml == 10 && memcmp(mn, "class_eval", 10) == 0) ||
                (ml == 11 && memcmp(mn, "module_eval", 11) == 0)) &&
               sp_pre_pm_is_core_op_owner(s->p, c->receiver)) {
        /* (`Object.class_eval do ... end` that only defines methods writes them where they can be read) */
        if ((ml == 10 || ml == 11) && !c->arguments && c->block && PM_NODE_TYPE(c->block) == PM_BLOCK_NODE &&
            sp_pm_body_only_defs(((const pm_block_node_t *)c->block)->body)) {
          SpPreOpScan os = { s->p, &s->pure, 0, 0 };
          if (((const pm_block_node_t *)c->block)->body) pm_visit_node(((const pm_block_node_t *)c->block)->body, sp_pre_pm_op_visit, &os);
          if (os.hit) s->ctx->core_ops_reopened = 1;
          const char *on = NULL; size_t ol = 0;
          if (sp_pre_pm_const_name(s->p, c->receiver, &on, &ol, s->nest_depth == 0) && ol == 6 && memcmp(on, "String", 6) == 0)
            sp_pre_own_defs(s->p, ((const pm_block_node_t *)c->block)->body, s->ctx);
        }
        else s->ctx->core_ops_reopened = 1;
      }
      break;
    }
    default: break;
  }
  return true;
}

static void sp_pre_scan_file(const pm_parser_t *p, const pm_node_t *root,
                             const SpPreFileCtx *inherit, SpPreFileCtx *out) {
  memset(out, 0, sizeof *out);
  int nd = sp_pre_define_count();
  out->initialized = 1;
  out->allow_engine = inherit && inherit->initialized ? inherit->allow_engine : 1;
  out->allow_platform = inherit && inherit->initialized ? inherit->allow_platform : 1;
  out->allow_version = inherit && inherit->initialized ? inherit->allow_version : 1;
  out->allow_object = inherit && inherit->initialized ? inherit->allow_object : 1;
  out->allow_rbconfig = inherit && inherit->initialized ? inherit->allow_rbconfig : 1;
  out->has_remove_const = inherit && inherit->initialized ? inherit->has_remove_const : 0;
  out->core_ops_reopened = inherit && inherit->initialized ? inherit->core_ops_reopened : 0;
  out->match_aliased = inherit && inherit->initialized ? inherit->match_aliased : 0;
  if (inherit && inherit->initialized) memcpy(out->own_calls, inherit->own_calls, sizeof out->own_calls);
  out->ndefs = nd;
  if (nd > 0) {
    out->def_shadowed = calloc((size_t)nd, 1);
    if (!out->def_shadowed) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    if (inherit && inherit->def_shadowed)
      memcpy(out->def_shadowed, inherit->def_shadowed, (size_t)(nd < inherit->ndefs ? nd : inherit->ndefs));
  }
  if (!root) return;
  unsigned char *guarded = nd > 0 ? calloc((size_t)nd, 1) : NULL;
  unsigned char *guarded_call = nd > 0 ? calloc((size_t)nd, 1) : NULL;
  unsigned char *all_shad = nd > 0 ? malloc((size_t)nd) : NULL;
  if (nd > 0 && (!guarded || !guarded_call || !all_shad)) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  if (all_shad) memset(all_shad, 1, (size_t)nd);
  SpPreFileCtx pure = {
    .initialized = 1,
    .has_remove_const = 1,
    .core_ops_reopened = 1,
    .cli_defined_only = 1,
    .def_shadowed = all_shad,
    .ndefs = nd,
  };
  SpPreScan s = { p, out, pure, guarded, all_shad, 0, 0, 0, 0, guarded_call, 0 };
  pm_visit_node(root, sp_pre_scan_visit, &s);
  sp_pre_note_frame(p, out, root);
  /* The guards were decided as if no core operator were reopened: one that
     made a call (Object.const_defined?(:NAME)) is not trusted once one is */
  if (out->has_remove_const || out->core_ops_reopened || !out->allow_object) {
    for (int i = 0; i < nd; i++)
      if (guarded[i] && (out->has_remove_const || !out->allow_object || guarded_call[i])) out->def_shadowed[i] = 1;
  }
  free(guarded);
  free(guarded_call);
  free(all_shad);
}

/* Collect depth-0 local variable names bound inside a dead Prism subtree so
 * Ruby's lexical local-variable declaration rules hold (`if false; x = 1; end;
 * defined?(x) == "local-variable" && x.nil?`). */
typedef struct {
  const pm_parser_t *p;
  char *buf;
  size_t len, cap;
} SpDeadLocalWalk;

static void sp_dead_local_add(SpDeadLocalWalk *w, pm_constant_id_t cid) {
  const pm_constant_t *nm = sp_pm_constant(w->p, cid);
  if (!nm->length) return;
  size_t need = w->len + (w->len ? 1 : 0) + nm->length + 1;
  if (need > w->cap) {
    size_t ncap = w->cap ? w->cap * 2 : 64;
    while (ncap < need) ncap *= 2;
    char *nb = realloc(w->buf, ncap);
    if (!nb) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    w->buf = nb; w->cap = ncap;
  }
  if (w->len) w->buf[w->len++] = ',';
  /* (a long name as held, never longer than the written one) */
  const char *held = sp_local_held(w->p, cid);
  size_t hl = held ? strlen(held) : nm->length;
  memcpy(w->buf + w->len, held ? (const uint8_t *)held : nm->start, hl);
  w->len += hl;
  w->buf[w->len] = '\0';
}

static bool sp_dead_local_visit(const pm_node_t *node, void *data) {
  SpDeadLocalWalk *w = data;
  switch (PM_NODE_TYPE(node)) {
    case PM_DEF_NODE: case PM_CLASS_NODE: case PM_MODULE_NODE:
    case PM_SINGLETON_CLASS_NODE: case PM_BLOCK_NODE: case PM_LAMBDA_NODE:
      return false;
    case PM_LOCAL_VARIABLE_WRITE_NODE: {
      const pm_local_variable_write_node_t *n = (const pm_local_variable_write_node_t *)node;
      if (n->depth == 0) sp_dead_local_add(w, n->name);
      return true;
    }
    case PM_LOCAL_VARIABLE_OR_WRITE_NODE: {
      const pm_local_variable_or_write_node_t *n = (const pm_local_variable_or_write_node_t *)node;
      if (n->depth == 0) sp_dead_local_add(w, n->name);
      return true;
    }
    case PM_LOCAL_VARIABLE_AND_WRITE_NODE: {
      const pm_local_variable_and_write_node_t *n = (const pm_local_variable_and_write_node_t *)node;
      if (n->depth == 0) sp_dead_local_add(w, n->name);
      return true;
    }
    case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE: {
      const pm_local_variable_operator_write_node_t *n = (const pm_local_variable_operator_write_node_t *)node;
      if (n->depth == 0) sp_dead_local_add(w, n->name);
      return true;
    }
    case PM_LOCAL_VARIABLE_TARGET_NODE: {
      const pm_local_variable_target_node_t *n = (const pm_local_variable_target_node_t *)node;
      if (n->depth == 0) sp_dead_local_add(w, n->name);
      return false;
    }
    default: return true;
  }
}

static void sp_pre_pm_dead_locals(const pm_parser_t *p, const pm_node_t *dead_node, int cond_id) {
  if (!dead_node) return;
  SpDeadLocalWalk w = { p, NULL, 0, 0 };
  pm_visit_node(dead_node, sp_dead_local_visit, &w);
  if (w.buf && w.len) {
    /* the names are as written, in the scope the branch is in: its decl, for comp_name_locals */
    int d = nt_build_scope_at(out_nt, 0);
    if (d >= 0) emit_int(cond_id, "decl", d);
    const char *prev = nt_str(out_nt, cond_id, "dead_locals");
    if (prev && *prev) {
      size_t pl = strlen(prev);
      char *merged = sp_xmalloc(pl + 1 + w.len + 1);
      memcpy(merged, prev, pl);
      merged[pl] = ',';
      memcpy(merged + pl + 1, w.buf, w.len + 1);
      emit_str(cond_id, "dead_locals", merged);
      free(merged);
    }
    else emit_str(cond_id, "dead_locals", w.buf);
  }
  free(w.buf);
}

static void sp_pre_emit_cli_defines(int root_id, int after_boot) {
  int nd = sp_pre_define_count();
  if (nd <= 0 || root_id < 0) return;
  int st = nt_ref(out_nt, root_id, "statements");
  if (st < 0) {
    st = node_counter++;
    nt_put_kind(out_nt, st, NK_StatementsNode);
    nt_put_ref(out_nt, root_id, "statements", st);
  }
  int *cids = malloc(sizeof(int) * (size_t)nd);
  if (!cids) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (int i = 0; i < nd; i++) {
    const char *nm = sp_pre_define_name(i);
    const Mv *v = sp_pre_define_val(i);
    int vid = node_counter++;
    if (v->k == MV_TRUE || v->k == MV_FALSE) {
      nt_put_kind(out_nt, vid, v->k == MV_TRUE ? NK_TrueNode : NK_FalseNode);
    }
    else if (v->k == MV_NIL) {
      nt_put_kind(out_nt, vid, NK_NilNode);
    }
    else if (v->k == MV_INT) {
      nt_put_kind(out_nt, vid, NK_IntegerNode);
      emit_int(vid, "value", v->i);
      if (sp_target_int_bits == 32 && (v->i < INT32_MIN || v->i > INT32_MAX)) {
        char bbuf[32];
        snprintf(bbuf, sizeof bbuf, "%lld", v->i);
        emit_str(vid, "bigval", bbuf);
      }
    }
    else {
      nt_put_kind(out_nt, vid, NK_StringNode);
      emit_str(vid, "content", v->s ? v->s : "");
      emit_int(vid, "fzl", 1);
    }
    int wid = node_counter++;
    nt_put_kind(out_nt, wid, NK_ConstantWriteNode);
    emit_str(wid, "name", nm);
    nt_put_ref(out_nt, wid, "value", vid);
    emit_int(wid, "cli_define", 1);
    cids[i] = wid;
  }
  int n = 0;
  const int *v = nt_arr(out_nt, st, "body", &n);
  int at = after_boot < 0 ? 0 : (after_boot > n ? n : after_boot);
  int *nv = malloc(sizeof(int) * (size_t)(n + nd));
  if (!nv) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  if (at > 0) memcpy(nv, v, sizeof(int) * (size_t)at);
  memcpy(nv + at, cids, sizeof(int) * (size_t)nd);
  if (n > at) memcpy(nv + at + nd, v + at, sizeof(int) * (size_t)(n - at));
  nt_node_set_arr(out_nt, st, "body", nv, n + nd);
  free(nv);
  free(cids);
}

/* `case RbConfig::CONFIG["host_os"] when /mswin|mingw/ ... else ... end`
   whose branch the facts decide (sp_pre_pm_case_live): flattened as the
   if/unless a fixed guard is (flat_cond), an IfNode whose predicate is the
   fixed truth, stamped engine_check, with the branch that runs as its
   statements (the else as its subsequent, under a false predicate) and the
   others dropped, their local variables noted as a dead branch's. 1 when it
   was; 0 leaves the case as written. */
static int flat_case_fixed(int id, pm_case_node_t *n) {
  const pm_node_t *live = NULL; int is_else = 0;
  if (g_in_pattern || !g_flat_pre ||
      !sp_pre_pm_case_live(g_parser, n, g_flat_pre, !g_in_basic_object, &live, &is_else)) return 0;
  nt_put_kind(out_nt, id, NK_IfNode);
  int pid = node_counter++;
  nt_put_kind(out_nt, pid, is_else ? NK_FalseNode : NK_TrueNode);
  emit_int(pid, "engine_check", 1);
  emit_int(pid, "node_line", (int)pm_newline_list_line(&g_parser->newline_list, n->predicate->location.start, g_parser->start_line));
  nt_put_ref(out_nt, id, "predicate", pid);
  sp_pre_pm_dead_locals(g_parser, n->predicate, id);
  for (size_t i = 0; i < n->conditions.size; i++) {
    const pm_when_node_t *w = (const pm_when_node_t *)n->conditions.nodes[i];
    if (is_else || (const pm_node_t *)w->statements != live) sp_pre_pm_dead_locals(g_parser, (const pm_node_t *)w, id);
  }
  if (is_else) {
    nt_put_ref(out_nt, id, "statements", -1);
    emit_ref(id, "subsequent", (pm_node_t *)n->else_clause);
  }
  else {
    emit_ref(id, "statements", (pm_node_t *)live);
    nt_put_ref(out_nt, id, "subsequent", -1);
    if (n->else_clause) sp_pre_pm_dead_locals(g_parser, (const pm_node_t *)n->else_clause, id);
  }
  return 1;
}

static void flat_cond(int id, const pm_node_t *node, int is_unless) {
  SpPmCond cond;
  sp_pm_cond_parts(node, &cond);
  const char *other_k = is_unless ? "else_clause" : "subsequent";
  nt_put_kind(out_nt, id, is_unless ? NK_UnlessNode : NK_IfNode);
  if (!g_in_pattern && g_flat_pre) {
    int truth = sp_pre_pm_truth(g_parser, cond.pred, g_flat_pre, !g_in_basic_object, 0);
    if (truth >= 0) {
      int pid = node_counter++;
      nt_put_kind(out_nt, pid, truth ? NK_TrueNode : NK_FalseNode);
      nt_pass_flag_set(out_nt, pid, NT_PF_ENGINE_CHECK);
      emit_int(pid, "node_line", (int)pm_newline_list_line(&g_parser->newline_list, cond.pred->location.start, g_parser->start_line));
      nt_put_ref(out_nt, id, "predicate", pid);
      sp_pre_pm_dead_locals(g_parser, cond.pred, id);
      if (truth != is_unless) {
        emit_ref(id, "statements", cond.body);
        nt_put_ref(out_nt, id, other_k, -1);
        if (cond.other) sp_pre_pm_dead_locals(g_parser, cond.other, id);
      }
      else {
        nt_put_ref(out_nt, id, "statements", -1);
        emit_ref(id, other_k, cond.other);
        if (cond.body) sp_pre_pm_dead_locals(g_parser, cond.body, id);
      }
      return;
    }
  }
  if (g_in_pattern) {
    /* `in pat if guard`: guard predicate is a normal expression, while the
       single-statement body holds the arm's pattern (unwrap parens read-only). */
    int prev = g_in_pattern;
    g_in_pattern = 0;
    emit_ref(id, "predicate", cond.pred);
    g_in_pattern = prev;
    emit_ref(id, "statements", cond.body);
    g_in_pattern = 0;
    emit_ref(id, other_k, cond.other);
    g_in_pattern = prev;
    return;
  }
  emit_ref(id, "predicate", cond.pred);
  emit_ref(id, "statements", cond.body);
  emit_ref(id, other_k, cond.other);
}

static void flat_in(int id, const pm_in_node_t *n) {
  nt_put_kind(out_nt, id, NK_InNode);
  int prev = g_in_pattern;
  g_in_pattern = 1;
  emit_pattern_ref(id, "pattern", n->pattern);
  g_in_pattern = prev;
  emit_ref(id, "statements", (const pm_node_t *)n->statements);
}

static void flat_class(int id, const pm_class_node_t *n) {
  nt_put_kind(out_nt, id, NK_ClassNode);
  out_scope_locals(id, &n->locals);
  emit_ref(id, "constant_path", n->constant_path);
  emit_ref(id, "superclass", flat_superclass(n->superclass));
  int is_bo = sp_pm_enters_basic_object(g_parser, (const pm_node_t *)n);
  g_in_basic_object += is_bo;
  flat_scoped(id, "body", n->body);
  g_in_basic_object -= is_bo;
}

#define N(kind) nt_put_kind(out_nt, id, NK_##kind)
#define S(field, val) emit_str(id, field, val)
#define I(field, val) emit_int(id, field, val)
#define R(field, child) emit_ref(id, field, (pm_node_t *)(child))
#define A(field, list) emit_node_array(id, field, list)
#define NAME(field, cid) emit_const_name(id, field, cid)
/* a global's name as the node keeps it (sp_gvar_canon) */
static void sp_emit_gvar_name(int id, pm_constant_id_t name) {
  char *nm = cstr(name);
  const char *cn = sp_gvar_canon(nm);
  if (cn != nm) emit_str(id, "name", cn);
  else NAME("name", name);
  free(nm);
}

/* Variable, constant, index, and call-assign node flattening (called from flatten_node). */
static int flatten_var_node(pm_node_type_t t, const pm_node_t *node, int id) {
  switch (t) {
  case PM_CONSTANT_WRITE_NODE: {
    pm_constant_write_node_t *n = (pm_constant_write_node_t *)node;
    N(ConstantWriteNode);
    NAME("name", n->name);
    R("value", n->value);
    break;
  }
  case PM_CONSTANT_PATH_WRITE_NODE: {
    pm_constant_path_write_node_t *n = (pm_constant_path_write_node_t *)node;
    N(ConstantPathWriteNode);
    R("value", n->value);
    R("target", n->target);
    break;
  }
  case PM_CONSTANT_OPERATOR_WRITE_NODE: {
    pm_constant_operator_write_node_t *n = (pm_constant_operator_write_node_t *)node;
    N(ConstantOperatorWriteNode);
    NAME("name", n->name);
    NAME("binary_operator", n->binary_operator);
    R("value", n->value);
    break;
  }
  case PM_CONSTANT_OR_WRITE_NODE: {
    pm_constant_or_write_node_t *n = (pm_constant_or_write_node_t *)node;
    N(ConstantOrWriteNode);
    NAME("name", n->name);
    R("value", n->value);
    break;
  }
  case PM_CONSTANT_AND_WRITE_NODE: {
    pm_constant_and_write_node_t *n = (pm_constant_and_write_node_t *)node;
    N(ConstantAndWriteNode);
    NAME("name", n->name);
    R("value", n->value);
    break;
  }
  case PM_CONSTANT_PATH_OPERATOR_WRITE_NODE: {
    pm_constant_path_operator_write_node_t *n = (pm_constant_path_operator_write_node_t *)node;
    N(ConstantPathOperatorWriteNode);
    NAME("binary_operator", n->binary_operator);
    R("value", n->value);
    R("target", (pm_node_t *)n->target);
    break;
  }
  case PM_CONSTANT_PATH_OR_WRITE_NODE: {
    pm_constant_path_or_write_node_t *n = (pm_constant_path_or_write_node_t *)node;
    N(ConstantPathOrWriteNode);
    R("value", n->value);
    R("target", (pm_node_t *)n->target);
    break;
  }
  case PM_CONSTANT_PATH_AND_WRITE_NODE: {
    pm_constant_path_and_write_node_t *n = (pm_constant_path_and_write_node_t *)node;
    N(ConstantPathAndWriteNode);
    R("value", n->value);
    R("target", (pm_node_t *)n->target);
    break;
  }
  case PM_CONSTANT_READ_NODE: {
    pm_constant_read_node_t *n = (pm_constant_read_node_t *)node;
    N(ConstantReadNode);
    NAME("name", n->name);
    break;
  }
  case PM_CONSTANT_PATH_NODE: {
    pm_constant_path_node_t *n = (pm_constant_path_node_t *)node;
    N(ConstantPathNode);
    R("parent", n->parent);
    NAME("name", n->name);
    break;
  }
  case PM_LOCAL_VARIABLE_WRITE_NODE: {
    pm_local_variable_write_node_t *n = (pm_local_variable_write_node_t *)node;
    N(LocalVariableWriteNode);
    emit_local(id, n->name, n->depth); I("depth", n->depth);
    R("value", n->value);
    break;
  }
  case PM_LOCAL_VARIABLE_READ_NODE: {
    pm_local_variable_read_node_t *n = (pm_local_variable_read_node_t *)node;
    N(LocalVariableReadNode);
    emit_local(id, n->name, n->depth); I("depth", n->depth);
    break;
  }
  case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE: {
    pm_local_variable_operator_write_node_t *n = (pm_local_variable_operator_write_node_t *)node;
    N(LocalVariableOperatorWriteNode);
    emit_local(id, n->name, n->depth); I("depth", n->depth);
    NAME("binary_operator", n->binary_operator);
    R("value", n->value);
    break;
  }
  case PM_LOCAL_VARIABLE_OR_WRITE_NODE: {
    pm_local_variable_or_write_node_t *n = (pm_local_variable_or_write_node_t *)node;
    N(LocalVariableOrWriteNode);
    emit_local(id, n->name, n->depth); I("depth", n->depth);
    R("value", n->value);
    break;
  }
  case PM_LOCAL_VARIABLE_AND_WRITE_NODE: {
    pm_local_variable_and_write_node_t *n = (pm_local_variable_and_write_node_t *)node;
    N(LocalVariableAndWriteNode);
    emit_local(id, n->name, n->depth); I("depth", n->depth);
    R("value", n->value);
    break;
  }
  case PM_LOCAL_VARIABLE_TARGET_NODE: {
    pm_local_variable_target_node_t *n = (pm_local_variable_target_node_t *)node;
    N(LocalVariableTargetNode);
    emit_local(id, n->name, n->depth); I("depth", n->depth);
    break;
  }
  case PM_INSTANCE_VARIABLE_WRITE_NODE: {
    pm_instance_variable_write_node_t *n = (pm_instance_variable_write_node_t *)node;
    N(InstanceVariableWriteNode);
    NAME("name", n->name);
    R("value", n->value);
    break;
  }
  case PM_INSTANCE_VARIABLE_READ_NODE: {
    pm_instance_variable_read_node_t *n = (pm_instance_variable_read_node_t *)node;
    N(InstanceVariableReadNode);
    NAME("name", n->name);
    break;
  }
  case PM_INSTANCE_VARIABLE_TARGET_NODE: {
    pm_instance_variable_target_node_t *n = (pm_instance_variable_target_node_t *)node;
    N(InstanceVariableTargetNode);
    NAME("name", n->name);
    break;
  }
  case PM_CALL_TARGET_NODE: {
    pm_call_target_node_t *n = (pm_call_target_node_t *)node;
    N(CallTargetNode);
    NAME("name", n->name);
    R("receiver", n->receiver);
    emit_call_flags(id, node);
    break;
  }
  case PM_CONSTANT_TARGET_NODE: {
    pm_constant_target_node_t *n = (pm_constant_target_node_t *)node;
    N(ConstantTargetNode);
    NAME("name", n->name);
    break;
  }
  case PM_CLASS_VARIABLE_TARGET_NODE: {
    pm_class_variable_target_node_t *n = (pm_class_variable_target_node_t *)node;
    N(ClassVariableTargetNode);
    NAME("name", n->name);
    break;
  }
  case PM_CONSTANT_PATH_TARGET_NODE: {
    pm_constant_path_target_node_t *n = (pm_constant_path_target_node_t *)node;
    N(ConstantPathTargetNode);
    R("parent", n->parent);
    NAME("name", n->name);
    break;
  }
  case PM_INSTANCE_VARIABLE_AND_WRITE_NODE: {
    pm_instance_variable_and_write_node_t *n = (pm_instance_variable_and_write_node_t *)node;
    N(InstanceVariableAndWriteNode);
    NAME("name", n->name);
    R("value", n->value);
    break;
  }
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE: {
    pm_instance_variable_or_write_node_t *n = (pm_instance_variable_or_write_node_t *)node;
    N(InstanceVariableOrWriteNode);
    NAME("name", n->name);
    R("value", n->value);
    break;
  }
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE: {
    pm_instance_variable_operator_write_node_t *n = (pm_instance_variable_operator_write_node_t *)node;
    N(InstanceVariableOperatorWriteNode);
    NAME("name", n->name);
    NAME("binary_operator", n->binary_operator);
    R("value", n->value);
    break;
  }
  case PM_CLASS_VARIABLE_WRITE_NODE: {
    pm_class_variable_write_node_t *n = (pm_class_variable_write_node_t *)node;
    N(ClassVariableWriteNode);
    NAME("name", n->name);
    R("value", n->value);
    break;
  }
  case PM_CLASS_VARIABLE_READ_NODE: {
    pm_class_variable_read_node_t *n = (pm_class_variable_read_node_t *)node;
    N(ClassVariableReadNode);
    NAME("name", n->name);
    break;
  }
  case PM_CLASS_VARIABLE_OPERATOR_WRITE_NODE: {
    pm_class_variable_operator_write_node_t *n = (pm_class_variable_operator_write_node_t *)node;
    N(ClassVariableOperatorWriteNode);
    NAME("name", n->name);
    NAME("binary_operator", n->binary_operator);
    R("value", n->value);
    break;
  }
  case PM_CLASS_VARIABLE_OR_WRITE_NODE: {
    pm_class_variable_or_write_node_t *n = (pm_class_variable_or_write_node_t *)node;
    N(ClassVariableOrWriteNode);
    NAME("name", n->name);
    R("value", n->value);
    break;
  }
  case PM_CLASS_VARIABLE_AND_WRITE_NODE: {
    pm_class_variable_and_write_node_t *n = (pm_class_variable_and_write_node_t *)node;
    N(ClassVariableAndWriteNode);
    NAME("name", n->name);
    R("value", n->value);
    break;
  }
  case PM_INDEX_OPERATOR_WRITE_NODE: {
    pm_index_operator_write_node_t *n = (pm_index_operator_write_node_t *)node;
    N(IndexOperatorWriteNode);
    NAME("binary_operator", n->binary_operator);
    emit_index_write_fields(id, node, n->receiver, n->arguments, n->value);
    break;
  }
  case PM_INDEX_AND_WRITE_NODE: {
    pm_index_and_write_node_t *n = (pm_index_and_write_node_t *)node;
    N(IndexAndWriteNode);
    emit_index_write_fields(id, node, n->receiver, n->arguments, n->value);
    break;
  }
  case PM_INDEX_OR_WRITE_NODE: {
    pm_index_or_write_node_t *n = (pm_index_or_write_node_t *)node;
    N(IndexOrWriteNode);
    emit_index_write_fields(id, node, n->receiver, n->arguments, n->value);
    break;
  }
  case PM_INDEX_TARGET_NODE: {
    pm_index_target_node_t *n = (pm_index_target_node_t *)node;
    N(IndexTargetNode);
    /* CRuby refuses private []= on masgn and for targets, even on self. */
    R("receiver", n->receiver);
    R("arguments", n->arguments);
    break;
  }
  case PM_CALL_OPERATOR_WRITE_NODE: {
    pm_call_operator_write_node_t *n = (pm_call_operator_write_node_t *)node;
    N(CallOperatorWriteNode);
    R("receiver", n->receiver);
    emit_attr_names(id, n->read_name, n->write_name);
    NAME("binary_operator", n->binary_operator);
    R("value", n->value);
    emit_call_flags(id, node);
    break;
  }
  case PM_CALL_AND_WRITE_NODE: {
    pm_call_and_write_node_t *n = (pm_call_and_write_node_t *)node;
    N(CallAndWriteNode);
    R("receiver", n->receiver);
    emit_attr_names(id, n->read_name, n->write_name);
    R("value", n->value);
    emit_call_flags(id, node);
    break;
  }
  case PM_CALL_OR_WRITE_NODE: {
    pm_call_or_write_node_t *n = (pm_call_or_write_node_t *)node;
    N(CallOrWriteNode);
    R("receiver", n->receiver);
    emit_attr_names(id, n->read_name, n->write_name);
    R("value", n->value);
    emit_call_flags(id, node);
    break;
  }
  case PM_GLOBAL_VARIABLE_WRITE_NODE: {
    pm_global_variable_write_node_t *n = (pm_global_variable_write_node_t *)node;
    N(GlobalVariableWriteNode);
    { const SpGvarAlias *ga = sp_gvar_alias_of(n->name);   /* a write of `alias $NEW $special`'s $NEW */
      if (ga && ga->kind == SP_GA_GVAR) emit_str(id, "name", ga->to);
      else sp_emit_gvar_name(id, n->name); }
    R("value", n->value);
    break;
  }
  case PM_GLOBAL_VARIABLE_READ_NODE: {
    pm_global_variable_read_node_t *n = (pm_global_variable_read_node_t *)node;
    const SpGvarAlias *ga = sp_gvar_alias_of(n->name);   /* `alias $NEW $special` (above) */
    if (ga && ga->kind == SP_GA_BACKREF) { N(BackReferenceReadNode); emit_str(id, "name", ga->to); break; }
    if (ga && ga->kind == SP_GA_NUMREF) { N(NumberedReferenceReadNode); I("number", ga->number); break; }
    if (sp_fs_nreads && sp_fs_read_p(node)) {
      N(RegularExpressionNode);
      nt_put_str(out_nt, id, "unescaped", sp_fs_pat, sp_fs_pat_len);
      I("flags", 0);
      break;
    }
    N(GlobalVariableReadNode);
    if (ga) emit_str(id, "name", ga->to);
    else sp_emit_gvar_name(id, n->name);
    break;
  }
  case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE: {
    pm_global_variable_operator_write_node_t *n = (pm_global_variable_operator_write_node_t *)node;
    N(GlobalVariableOperatorWriteNode);
    { const SpGvarAlias *ga = sp_gvar_alias_of(n->name);   /* a write of `alias $NEW $special`'s $NEW */
      if (ga && ga->kind == SP_GA_GVAR) emit_str(id, "name", ga->to);
      else sp_emit_gvar_name(id, n->name); }
    NAME("binary_operator", n->binary_operator);
    R("value", n->value);
    break;
  }
  case PM_GLOBAL_VARIABLE_OR_WRITE_NODE: {
    pm_global_variable_or_write_node_t *n = (pm_global_variable_or_write_node_t *)node;
    N(GlobalVariableOrWriteNode);
    { const SpGvarAlias *ga = sp_gvar_alias_of(n->name);   /* a write of `alias $NEW $special`'s $NEW */
      if (ga && ga->kind == SP_GA_GVAR) emit_str(id, "name", ga->to);
      else sp_emit_gvar_name(id, n->name); }
    R("value", n->value);
    break;
  }
  case PM_GLOBAL_VARIABLE_AND_WRITE_NODE: {
    pm_global_variable_and_write_node_t *n = (pm_global_variable_and_write_node_t *)node;
    N(GlobalVariableAndWriteNode);
    { const SpGvarAlias *ga = sp_gvar_alias_of(n->name);   /* a write of `alias $NEW $special`'s $NEW */
      if (ga && ga->kind == SP_GA_GVAR) emit_str(id, "name", ga->to);
      else sp_emit_gvar_name(id, n->name); }
    R("value", n->value);
    break;
  }
  case PM_GLOBAL_VARIABLE_TARGET_NODE: {
    pm_global_variable_target_node_t *n = (pm_global_variable_target_node_t *)node;
    N(GlobalVariableTargetNode);
    { const SpGvarAlias *ga = sp_gvar_alias_of(n->name);   /* a write of `alias $NEW $special`'s $NEW */
      if (ga && ga->kind == SP_GA_GVAR) emit_str(id, "name", ga->to);
      else sp_emit_gvar_name(id, n->name); }
    break;
  }
  default:
    return 0;
  }
  return 1;
}

/* Pattern-matching node flattening (called from flatten_node). */
static int flatten_pattern_node(pm_node_type_t t, const pm_node_t *node, int id) {
  switch (t) {
  case PM_MATCH_REQUIRED_NODE: {
    /* Rightward assignment: `expr => var` (Ruby 3.0+). When the
       pattern is a single LocalVariableTargetNode, this is just
       `var = expr` and we lower it to a LocalVariableWriteNode so
       the codegen reuses the regular assignment path. Full pattern
       matching (array / hash patterns, pinned vars) is out of scope
       and falls through to the unknown-node passthrough. */
    const pm_match_required_node_t *n = (const pm_match_required_node_t *)node;
    const pm_node_t *pat = sp_unwrap_pattern(n->pattern);
    if (pat && PM_NODE_TYPE_P(pat, PM_LOCAL_VARIABLE_TARGET_NODE)) {
      const pm_local_variable_target_node_t *t = (const pm_local_variable_target_node_t *)pat;
      N(LocalVariableWriteNode);
      emit_local(id, t->name, t->depth);
      R("value", n->value);
    }
else {
      N(MatchRequiredNode);
      R("value", n->value);
      int prev = g_in_pattern;
      g_in_pattern = 1;
      emit_ref(id, "pattern", pat);
      g_in_pattern = prev;
    }
    break;
  }
  case PM_MATCH_PREDICATE_NODE: {
    /* `expr in pattern`: a boolean one-line pattern test (Ruby 3.0+). */
    const pm_match_predicate_node_t *n = (const pm_match_predicate_node_t *)node;
    N(MatchPredicateNode);
    R("value", n->value);
    int prev = g_in_pattern;
    g_in_pattern = 1;
    emit_pattern_ref(id, "pattern", n->pattern);
    g_in_pattern = prev;
    break;
  }
  case PM_ALTERNATION_PATTERN_NODE: {
    const pm_alternation_pattern_node_t *n = (const pm_alternation_pattern_node_t *)node;
    N(AlternationPatternNode);
    emit_pattern_ref(id, "left", n->left);
    emit_pattern_ref(id, "right", n->right);
    break;
  }
  case PM_ARRAY_PATTERN_NODE: {
    /* `case x in [a, b, c]`. requireds is the list of fixed-position
       sub-patterns. rest / posts cover `[a, *, c]`. constant covers
       `Foo[a, b]` (Foo() destructuring). Minimal initial support:
       emit requireds as a node-id array; rest / posts / constant
       handled later when the codegen path catches up. Issue #669. */
    const pm_array_pattern_node_t *n = (const pm_array_pattern_node_t *)node;
    N(ArrayPatternNode);
    R("constant", n->constant);
    emit_pattern_array(id, "requireds", &n->requireds);
    R("rest", n->rest);
    emit_pattern_array(id, "posts", &n->posts);
    break;
  }
  case PM_HASH_PATTERN_NODE: {
    /* `case x in {a:, b: 2}`. elements is a list of AssocNodes
       (key + sub-pattern); a `:b:` shorthand binds the key's symbol
       as a same-named LV. Constant covers `Foo[a:]` destructuring
       (not yet handled by codegen). Rest covers `**rest` (also not
       yet handled). Issue #805. */
    const pm_hash_pattern_node_t *n = (const pm_hash_pattern_node_t *)node;
    N(HashPatternNode);
    R("constant", n->constant);
    A("elements", &n->elements);
    R("rest", n->rest);
    break;
  }
  case PM_FIND_PATTERN_NODE: {
    /* `case x in [*a, b, *c]` -- find-anywhere pattern with leading
       and trailing wildcards plus required middle elements.
       Currently surfaces all three slots so the codegen can match
       on length + extract requireds; the find-anywhere semantics
       (variable-position match) are not yet implemented but the
       shape no longer drops to UnsupportedNode. Issue #805. */
    const pm_find_pattern_node_t *n = (const pm_find_pattern_node_t *)node;
    N(FindPatternNode);
    R("constant", n->constant);
    R("left", (const pm_node_t *)n->left);
    emit_pattern_array(id, "requireds", &n->requireds);
    R("right", n->right);
    break;
  }
  case PM_CAPTURE_PATTERN_NODE: {
    /* `case x in pat => var` -- match `pat`, bind matched value to
       `var` (LocalVariableTargetNode). Issue #884. */
    const pm_capture_pattern_node_t *n = (const pm_capture_pattern_node_t *)node;
    N(CapturePatternNode);
    emit_pattern_ref(id, "value", (const pm_node_t *)n->value);
    R("target", n->target);
    break;
  }
  case PM_PINNED_EXPRESSION_NODE: {
    /* `case x in ^(expr)`. The pinned expression is evaluated at
       match time and compared by `==` against the scrutinee. */
    const pm_pinned_expression_node_t *n = (const pm_pinned_expression_node_t *)node;
    N(PinnedExpressionNode);
    int prev = g_in_pattern;
    g_in_pattern = 0;
    R("expression", n->expression);
    g_in_pattern = prev;
    break;
  }
  case PM_PINNED_VARIABLE_NODE: {
    /* `case x in ^var`. The wrapped variable can be any read-shape
       node prism emits for `^var` -- LocalVariableReadNode,
       InstanceVariableReadNode, ClassVariableReadNode,
       GlobalVariableReadNode, ConstantReadNode,
       NumberedReferenceReadNode, BackReferenceReadNode. Routed to
       the same `@nd_expression` slot as PinnedExpressionNode so the
       codegen treats them uniformly -- both are "match the scrutinee
       by `==` against this expression". */
    pm_pinned_variable_node_t *n = (pm_pinned_variable_node_t *)node;
    N(PinnedVariableNode);
    R("expression", n->variable);
    break;
  }
  default:
    return 0;
  }
  return 1;
}

/* Stamp a flattened node with its source file, line, column, and optional end span. */
static void flat_stamp_location(int id, const pm_node_t *node) {
  pm_line_column_t lc = pm_newline_list_line_column(&g_parser->newline_list,
                                                    node->location.start,
                                                    g_parser->start_line);
  int orig = (int)lc.line;
  int fid = g_flat_file;
  const SpDispSpan *disp = sp_disp_lookup(orig);
  if (disp) {
    if (disp->file != fid) emit_int(id, "node_src_file", (long long)fid);
    orig = disp->line; fid = disp->file;
  }
  emit_int(id, "node_line", (long long)orig);
  emit_int(id, "node_file", (long long)fid);
  emit_int(id, "node_col", (long long)lc.column);
  if (g_emit_end) {
    pm_line_column_t le = pm_newline_list_line_column(&g_parser->newline_list,
                                                      node->location.end,
                                                      g_parser->start_line);
    int eorig = (int)le.line;
    const SpDispSpan *edisp = sp_disp_lookup(eorig);
    if (edisp) eorig = edisp->line;
    emit_int(id, "node_end_line", (long long)eorig);
    emit_int(id, "node_end_col", (long long)le.column);
  }
}

/* Synthesize a 1-element StatementsNode wrapping `child_id` and attach it as `field` on `parent_id`. */
static void flat_wrap_single_stmt(int parent_id, const char *field, int child_id, int in_bi) {
  int stmts_id = node_counter++;
  nt_put_kind(out_nt, stmts_id, NK_StatementsNode);
  if (in_bi) emit_int(stmts_id, "node_bi", g_bi_base + 1);
  int *body = malloc(sizeof(int));
  if (!body) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  body[0] = child_id;
  nt_put_arr(out_nt, stmts_id, "body", body, 1);
  nt_put_ref(out_nt, parent_id, field, stmts_id);
}

static void flat_call_node(int id, const pm_node_t *node, pm_call_node_t *n) {
  if (sp_flatten_call_as(id, n)) return;
  if (!g_flat_builtin && g_flat_sites.g && !g_require_unread &&
      (sp_pm_name_is(g_parser, n->name, "require") || sp_pm_name_is(g_parser, n->name, "require_relative")))
    g_require_unread = 1;
  N(CallNode);
  NAME("name", n->name);
  if ((!n->receiver || PM_NODE_TYPE(n->receiver) == PM_CONSTANT_READ_NODE) &&
      sp_pm_name_is(g_parser, n->name, "warn")) {
    int32_t wl = pm_newline_list_line(&g_parser->newline_list, node->location.start, g_parser->start_line);
    I("warn_line", (long long)wl);
    char *owned = NULL;
    const char *ap = sp_flat_required_path(&owned);
    emit_str(id, "warn_path", ap ? ap : g_source_file);
    free(owned);
  }
  R("receiver", n->receiver);
  R("arguments", n->arguments);
  R("block", n->block);
  if (n->block && PM_NODE_TYPE(n->block) == PM_BLOCK_ARGUMENT_NODE) I("block_arg", 1);
  emit_call_flags(id, node);
  if (!n->receiver && !n->arguments && sp_pm_name_is(g_parser, n->name, "__dir__")) {
    char *owned = NULL;
    const char *ap = sp_flat_required_path(&owned);
    if (ap) emit_str(id, "src_file", ap);
    free(owned);
  }
}

static void flat_block_node(int id, const pm_block_node_t *n, int in_bi) {
  N(BlockNode); decl_push(id);
  out_scope_locals(id, &n->locals);
  if (n->parameters) {
    if (PM_NODE_TYPE(n->parameters) == PM_BLOCK_PARAMETERS_NODE) {
      pm_block_parameters_node_t *bp = (pm_block_parameters_node_t *)n->parameters;
      int bpid = node_counter++;
      nt_put_kind(out_nt, bpid, NK_BlockParametersNode);
      if (in_bi) emit_int(bpid, "node_bi", g_bi_base + 1);
      if (bp->parameters) emit_ref(bpid, "parameters", (pm_node_t *)bp->parameters);
      emit_node_array(bpid, "locals", &bp->locals);
      nt_put_ref(out_nt, id, "parameters", bpid);
    } else if (PM_NODE_TYPE(n->parameters) == PM_NUMBERED_PARAMETERS_NODE) {
      pm_numbered_parameters_node_t *np = (pm_numbered_parameters_node_t *)n->parameters;
      int npid = node_counter++;
      nt_put_kind(out_nt, npid, NK_NumberedParametersNode);
      if (in_bi) emit_int(npid, "node_bi", g_bi_base + 1);
      emit_int(npid, "maximum", np->maximum);
      nt_put_ref(out_nt, id, "parameters", npid);
    } else {
      R("parameters", n->parameters);
    }
  }
  R("body", n->body);
  decl_pop();
}

static void flat_lambda_node(int id, const pm_node_t *node, const pm_lambda_node_t *n) {
  N(LambdaNode);
  decl_push(id); out_scope_locals(id, &n->locals);
  int32_t l0 = pm_newline_list_line(&g_parser->newline_list, node->location.start, g_parser->start_line);
  int32_t l1 = pm_newline_list_line(&g_parser->newline_list, n->opening_loc.start, g_parser->start_line);
  if (l1 > l0) I("open_line_delta", l1 - l0);
  if (n->parameters && PM_NODE_TYPE(n->parameters) == PM_NUMBERED_PARAMETERS_NODE)
    I("numbered_max", ((pm_numbered_parameters_node_t *)n->parameters)->maximum);
  else if (n->parameters && PM_NODE_TYPE(n->parameters) == PM_IT_PARAMETERS_NODE) {
    I("numbered_max", 1); I("implicit_it", 1);
  }
  if (n->parameters) {
    if (PM_NODE_TYPE(n->parameters) == PM_BLOCK_PARAMETERS_NODE) {
      pm_block_parameters_node_t *bp = (pm_block_parameters_node_t *)n->parameters;
      if (bp->parameters) R("parameters", bp->parameters);
      A("block_locals", &bp->locals);
    } else if (PM_NODE_TYPE(n->parameters) != PM_NUMBERED_PARAMETERS_NODE &&
               PM_NODE_TYPE(n->parameters) != PM_IT_PARAMETERS_NODE) {
      R("parameters", n->parameters);
    }
  }
  if (n->body) R("body", n->body);
  decl_pop();
}

/* Program, statement, definition, call, parameter, and assignment-structure flattening. */
static int flatten_struct_node(pm_node_type_t t, const pm_node_t *node, int id, int in_bi) {
  switch (t) {
  case PM_PROGRAM_NODE: {
    pm_program_node_t *n = (pm_program_node_t *)node;
    N(ProgramNode);
    const pm_node_t *prev_top = g_flat.top_stmts;
    g_flat.top_stmts = (const pm_node_t *)n->statements;
    flat_scoped(id, "statements", (pm_node_t *)n->statements);
    g_flat.top_stmts = prev_top;
    break;
  }
  case PM_STATEMENTS_NODE:
    N(StatementsNode);
    if (g_in_pattern && ((pm_statements_node_t *)node)->body.size == 1)
      emit_pattern_array(id, "body", &((pm_statements_node_t *)node)->body);
    else if (!sp_flatten_statements_placed(id, node))
      flatten_statements(id, &((pm_statements_node_t *)node)->body);
    break;
  case PM_CLASS_NODE:
    flat_class(id, (pm_class_node_t *)node);
    break;
  case PM_MODULE_NODE: {
    pm_module_node_t *n = (pm_module_node_t *)node;
    N(ModuleNode);
    out_scope_locals(id, &n->locals);
    R("constant_path", n->constant_path);
    flat_scoped(id, "body", n->body);
    break;
  }
  case PM_SINGLETON_CLASS_NODE: {
    pm_singleton_class_node_t *n = (pm_singleton_class_node_t *)node;
    N(SingletonClassNode);
    R("expression", sp_sclass_plain_expression(n->expression));
    if (n->body && PM_NODE_TYPE(n->body) == PM_BEGIN_NODE) {
      decl_push(id);
      int beg = flatten(n->body);
      decl_pop();
      flat_wrap_single_stmt(id, "body", beg, in_bi);
    } else flat_scoped(id, "body", n->body);
    break;
  }
  case PM_DEF_NODE:
    N(DefNode);
    flat_def(id, (const pm_def_node_t *)node);
    break;
  case PM_CALL_NODE:
    flat_call_node(id, node, (pm_call_node_t *)node);
    break;
  case PM_BLOCK_NODE:
    flat_block_node(id, (const pm_block_node_t *)node, in_bi);
    break;
  case PM_LAMBDA_NODE:
    flat_lambda_node(id, node, (const pm_lambda_node_t *)node);
    break;
  case PM_PARAMETERS_NODE: {
    pm_parameters_node_t *n = (pm_parameters_node_t *)node;
    N(ParametersNode);
    A("requireds", &n->requireds);
    A("optionals", &n->optionals);
    A("keywords", &n->keywords);
    if (n->rest) R("rest", n->rest);
    if (n->block) R("block", n->block);
    A("posts", &n->posts);
    if (n->keyword_rest) R("keyword_rest", n->keyword_rest);
    break;
  }
  case PM_NO_KEYWORDS_PARAMETER_NODE:
    N(NoKeywordsParameterNode);
    break;
  case PM_REQUIRED_PARAMETER_NODE:
  case PM_OPTIONAL_PARAMETER_NODE:
  case PM_REST_PARAMETER_NODE:
  case PM_BLOCK_PARAMETER_NODE:
  case PM_BLOCK_LOCAL_VARIABLE_NODE:
  case PM_KEYWORD_REST_PARAMETER_NODE:
  case PM_REQUIRED_KEYWORD_PARAMETER_NODE:
  case PM_OPTIONAL_KEYWORD_PARAMETER_NODE:
    flatten_parameter(id, node);
    break;
  case PM_BLOCK_ARGUMENT_NODE:
    N(BlockArgumentNode);
    R("expression", ((pm_block_argument_node_t *)node)->expression);
    break;
  case PM_BLOCK_PARAMETERS_NODE: {
    pm_block_parameters_node_t *n = (pm_block_parameters_node_t *)node;
    N(BlockParametersNode);
    if (n->parameters) R("parameters", n->parameters);
    break;
  }
  case PM_NUMBERED_PARAMETERS_NODE:
    N(NumberedParametersNode);
    I("maximum", ((pm_numbered_parameters_node_t *)node)->maximum);
    break;
  case PM_ARGUMENTS_NODE: {
    pm_arguments_node_t *n = (pm_arguments_node_t *)node;
    N(ArgumentsNode);
    nt_put_pm_flags(out_nt, id, n->base.flags);
    A("arguments", &n->arguments);
    break;
  }
  case PM_PARENTHESES_NODE:
    N(ParenthesesNode);
    R("body", ((pm_parentheses_node_t *)node)->body);
    break;
  case PM_SPLAT_NODE:
    N(SplatNode);
    R("expression", ((pm_splat_node_t *)node)->expression);
    break;
  case PM_ASSOC_SPLAT_NODE:
    N(AssocSplatNode);
    R("value", ((pm_assoc_splat_node_t *)node)->value);
    break;
  case PM_SUPER_NODE: {
    pm_super_node_t *n = (pm_super_node_t *)node;
    N(SuperNode);
    R("arguments", n->arguments);
    R("block", n->block);
    break;
  }
  case PM_FORWARDING_SUPER_NODE:
    N(ForwardingSuperNode);
    R("block", (pm_node_t *)((pm_forwarding_super_node_t *)node)->block);
    break;
  case PM_MULTI_WRITE_NODE: {
    pm_multi_write_node_t *n = (pm_multi_write_node_t *)node;
    N(MultiWriteNode);
    A("lefts", &n->lefts);
    if (n->rest) R("rest", n->rest);
    A("rights", &n->rights);
    R("value", n->value);
    break;
  }
  case PM_MULTI_TARGET_NODE: {
    pm_multi_target_node_t *n = (pm_multi_target_node_t *)node;
    N(MultiTargetNode);
    A("lefts", &n->lefts);
    if (n->rest) R("rest", n->rest);
    A("rights", &n->rights);
    break;
  }
  case PM_IMPLICIT_REST_NODE:
    N(ImplicitRestNode);
    break;
  case PM_FORWARDING_PARAMETER_NODE:
    N(ForwardingParameterNode);
    break;
  case PM_FORWARDING_ARGUMENTS_NODE:
    N(ForwardingArgumentsNode);
    break;
  case PM_ALIAS_METHOD_NODE: {
    pm_alias_method_node_t *n = (pm_alias_method_node_t *)node;
    N(AliasMethodNode);
    R("new_name", n->new_name);
    R("old_name", n->old_name);
    break;
  }
  case PM_ALIAS_GLOBAL_VARIABLE_NODE: {
    pm_alias_global_variable_node_t *n = (pm_alias_global_variable_node_t *)node;
    N(AliasGlobalVariableNode);
    g_in_gvar_alias++;
    R("new_name", n->new_name);
    R("old_name", n->old_name);
    g_in_gvar_alias--;
    break;
  }
  case PM_UNDEF_NODE:
    N(UndefNode);
    A("names", &((pm_undef_node_t *)node)->names);
    break;
  default:
    return 0;
  }
  return 1;
}

/* Literal, container, regex, xstring, and source/implicit-it node flattening. */
static int flatten_literal_node(pm_node_type_t t, const pm_node_t *node, int id, int in_bi) {
  switch (t) {
  case PM_INTEGER_NODE: {
    pm_integer_node_t *n = (pm_integer_node_t *)node;
    N(IntegerNode);
    I("value", sp_pm_int_value(&n->value));
    if (sp_pm_int_overflows(&n->value)) S("bigval", pm_int_text(&n->value));
    break;
  }
  case PM_FLOAT_NODE:
    N(FloatNode);
    emit_float(id, ((pm_float_node_t *)node)->value);
    break;
  case PM_IMAGINARY_NODE:
    N(ImaginaryNode);
    R("numeric", ((pm_imaginary_node_t *)node)->numeric);
    break;
  case PM_RATIONAL_NODE: {
    pm_rational_node_t *n = (pm_rational_node_t *)node;
    N(RationalNode);
    S("rat_num", pm_int_text(&n->numerator));
    S("rat_den", pm_int_text(&n->denominator));
    int big = (sp_pm_int_overflows(&n->numerator) ? 1 : 0) | (sp_pm_int_overflows(&n->denominator) ? 2 : 0);
    if (big) I("rat_big", big);
    break;
  }
  case PM_STRING_NODE:
    N(StringNode);
    emit_pm_string(id, "content", &((pm_string_node_t *)node)->unescaped);
    I("fzl", 1);
    break;
  case PM_INTERPOLATED_STRING_NODE: {
    pm_interpolated_string_node_t *n = (pm_interpolated_string_node_t *)node;
    N(InterpolatedStringNode);
    if (g_parser->frozen_string_literal != PM_OPTIONS_FROZEN_STRING_LITERAL_DISABLED)
      nt_put_pm_flags(out_nt, id, n->base.flags);
    A("parts", &n->parts);
    I("fzl", 1);
    break;
  }
  case PM_EMBEDDED_STATEMENTS_NODE:
    N(EmbeddedStatementsNode);
    R("statements", ((pm_embedded_statements_node_t *)node)->statements);
    break;
  case PM_EMBEDDED_VARIABLE_NODE: {
    pm_embedded_variable_node_t *n = (pm_embedded_variable_node_t *)node;
    N(EmbeddedStatementsNode);
    int var_id = flatten(n->variable);
    flat_wrap_single_stmt(id, "statements", var_id, in_bi);
    break;
  }
  case PM_SYMBOL_NODE:
    N(SymbolNode);
    emit_pm_string(id, "value", &((pm_symbol_node_t *)node)->unescaped);
    break;
  case PM_INTERPOLATED_SYMBOL_NODE:
    N(InterpolatedSymbolNode);
    A("parts", &((pm_interpolated_symbol_node_t *)node)->parts);
    break;
  case PM_TRUE_NODE:  N(TrueNode);  break;
  case PM_FALSE_NODE: N(FalseNode); break;
  case PM_NIL_NODE:   N(NilNode);   break;
  case PM_SELF_NODE:  N(SelfNode);  break;
  case PM_ARRAY_NODE: {
    pm_array_node_t *n = (pm_array_node_t *)node;
    N(ArrayNode);
    nt_put_pm_flags(out_nt, id, n->base.flags);
    A("elements", &n->elements);
    break;
  }
  case PM_HASH_NODE:
    N(HashNode);
    A("elements", &((pm_hash_node_t *)node)->elements);
    break;
  case PM_ASSOC_NODE: {
    const pm_assoc_node_t *n = (const pm_assoc_node_t *)node;
    N(AssocNode);
    R("key", n->key);
    if (g_in_pattern) emit_pattern_ref(id, "value", n->value);
    else R("value", n->value);
    break;
  }
  case PM_KEYWORD_HASH_NODE: {
    pm_keyword_hash_node_t *n = (pm_keyword_hash_node_t *)node;
    N(KeywordHashNode);
    nt_put_pm_flags(out_nt, id, n->base.flags);
    A("elements", &n->elements);
    break;
  }
  case PM_RANGE_NODE: {
    pm_range_node_t *n = (pm_range_node_t *)node;
    N(RangeNode);
    R("left", n->left);
    R("right", n->right);
    I("flags", n->base.flags);
    break;
  }
  case PM_FLIP_FLOP_NODE: {
    pm_flip_flop_node_t *n = (pm_flip_flop_node_t *)node;
    /* (an Integer literal as an end is compared with $., which no read sets here) */
    if ((n->left && PM_NODE_TYPE_P(n->left, PM_INTEGER_NODE)) || (n->right && PM_NODE_TYPE_P(n->right, PM_INTEGER_NODE))) {
      N(UnsupportedNode);
      S("kind", "FlipFlopNode");
      break;
    }
    N(FlipFlopNode);
    R("left", n->left);
    R("right", n->right);
    I("flags", n->base.flags);
    break;
  }
  case PM_X_STRING_NODE:
    N(XStringNode);
    emit_pm_string(id, "content", &((pm_x_string_node_t *)node)->unescaped);
    break;
  case PM_INTERPOLATED_X_STRING_NODE:
    N(InterpolatedXStringNode);
    A("parts", &((pm_interpolated_x_string_node_t *)node)->parts);
    break;
  case PM_REGULAR_EXPRESSION_NODE: {
    pm_regular_expression_node_t *n = (pm_regular_expression_node_t *)node;
    N(RegularExpressionNode);
    emit_pm_string(id, "unescaped", &n->unescaped);
    I("flags", n->base.flags);
    break;
  }
  case PM_INTERPOLATED_REGULAR_EXPRESSION_NODE: {
    pm_interpolated_regular_expression_node_t *n = (pm_interpolated_regular_expression_node_t *)node;
    N(InterpolatedRegularExpressionNode);
    A("parts", &n->parts);
    I("flags", n->base.flags);
    break;
  }
  case PM_MATCH_LAST_LINE_NODE: {
    pm_match_last_line_node_t *n = (pm_match_last_line_node_t *)node;
    N(RegularExpressionNode);
    emit_pm_string(id, "unescaped", &n->unescaped);
    I("flags", n->base.flags);
    I("last_line", 1);
    break;
  }
  case PM_INTERPOLATED_MATCH_LAST_LINE_NODE: {
    pm_interpolated_match_last_line_node_t *n = (pm_interpolated_match_last_line_node_t *)node;
    N(InterpolatedRegularExpressionNode);
    A("parts", &n->parts);
    I("flags", n->base.flags);
    I("last_line", 1);
    break;
  }
  case PM_NUMBERED_REFERENCE_READ_NODE:
    N(NumberedReferenceReadNode);
    I("number", ((pm_numbered_reference_read_node_t *)node)->number);
    break;
  case PM_MATCH_WRITE_NODE: {
    pm_match_write_node_t *n = (pm_match_write_node_t *)node;
    N(MatchWriteNode);
    R("call", n->call);
    A("targets", &n->targets);
    break;
  }
  case PM_BACK_REFERENCE_READ_NODE:
    N(BackReferenceReadNode);
    NAME("name", ((pm_back_reference_read_node_t *)node)->name);
    break;
  case PM_SOURCE_LINE_NODE: {
    N(SourceLineNode);
    int32_t line = pm_newline_list_line(&g_parser->newline_list, node->location.start, g_parser->start_line);
    I("start_line", (long long)line);
    break;
  }
  case PM_SOURCE_FILE_NODE: {
    N(SourceFileNode);
    char *owned = NULL;
    const char *ap = sp_flat_required_path(&owned);
    emit_str(id, "content", ap ? ap : g_source_file);
    free(owned);
    I("fzl", 1);
    break;
  }
  case PM_SOURCE_ENCODING_NODE:
    N(SourceEncodingNode);
    break;
  case PM_IT_PARAMETERS_NODE:
    emit_it_parameters(id);
    break;
  case PM_IT_LOCAL_VARIABLE_READ_NODE:
    N(LocalVariableReadNode); I("implicit_it", 1);
    emit_local_s(id, "_1", 0);
    break;
  default:
    return 0;
  }
  return 1;
}

/* Control-flow, exception, boolean-operator, and BEGIN/END hook node flattening. */
static int flatten_control_node(pm_node_type_t t, const pm_node_t *node, int id, int in_bi) {
  switch (t) {
  case PM_IF_NODE:
    flat_cond(id, node, 0);
    break;
  case PM_UNLESS_NODE:
    flat_cond(id, node, 1);
    break;
  case PM_ELSE_NODE:
    N(ElseNode);
    R("statements", ((pm_else_node_t *)node)->statements);
    break;
  case PM_WHILE_NODE: {
    pm_while_node_t *n = (pm_while_node_t *)node;
    N(WhileNode);
    R("predicate", n->predicate);
    R("statements", n->statements);
    I("flags", n->base.flags);
    break;
  }
  case PM_UNTIL_NODE: {
    pm_until_node_t *n = (pm_until_node_t *)node;
    N(UntilNode);
    R("predicate", n->predicate);
    R("statements", n->statements);
    I("flags", n->base.flags);
    break;
  }
  case PM_FOR_NODE: {
    pm_for_node_t *n = (pm_for_node_t *)node;
    N(ForNode);
    R("index", n->index);
    R("collection", n->collection);
    R("statements", n->statements);
    break;
  }
  case PM_CASE_NODE: {
    pm_case_node_t *n = (pm_case_node_t *)node;
    if (flat_case_fixed(id, n)) break;
    N(CaseNode);
    R("predicate", n->predicate);
    A("conditions", &n->conditions);
    R("else_clause", n->else_clause);
    break;
  }
  case PM_CASE_MATCH_NODE: {
    pm_case_match_node_t *n = (pm_case_match_node_t *)node;
    N(CaseMatchNode);
    R("predicate", n->predicate);
    A("conditions", &n->conditions);
    R("else_clause", n->else_clause);
    break;
  }
  case PM_WHEN_NODE: {
    pm_when_node_t *n = (pm_when_node_t *)node;
    N(WhenNode);
    A("conditions", &n->conditions);
    R("statements", n->statements);
    break;
  }
  case PM_IN_NODE:
    flat_in(id, (pm_in_node_t *)node);
    break;
  case PM_BEGIN_NODE: {
    pm_begin_node_t *n = (pm_begin_node_t *)node;
    N(BeginNode);
    R("statements", n->statements);
    R("rescue_clause", n->rescue_clause);
    R("ensure_clause", n->ensure_clause);
    R("else_clause", n->else_clause);
    break;
  }
  case PM_ENSURE_NODE:
    N(EnsureNode);
    R("statements", ((pm_ensure_node_t *)node)->statements);
    break;
  case PM_RESCUE_NODE: {
    pm_rescue_node_t *n = (pm_rescue_node_t *)node;
    N(RescueNode);
    A("exceptions", &n->exceptions);
    R("reference", n->reference);
    R("statements", n->statements);
    R("subsequent", n->subsequent);
    break;
  }
  case PM_RESCUE_MODIFIER_NODE: {
    pm_rescue_modifier_node_t *n = (pm_rescue_modifier_node_t *)node;
    N(RescueModifierNode);
    R("expression", n->expression);
    R("rescue_expression", n->rescue_expression);
    break;
  }
  case PM_RETURN_NODE:
    N(ReturnNode);
    R("arguments", ((pm_return_node_t *)node)->arguments);
    break;
  case PM_BREAK_NODE:
    N(BreakNode);
    R("arguments", ((pm_break_node_t *)node)->arguments);
    break;
  case PM_NEXT_NODE:
    N(NextNode);
    R("arguments", ((pm_next_node_t *)node)->arguments);
    break;
  case PM_RETRY_NODE:
    N(RetryNode);
    break;
  case PM_REDO_NODE:
    N(RedoNode);
    break;
  case PM_YIELD_NODE:
    N(YieldNode);
    R("arguments", ((pm_yield_node_t *)node)->arguments);
    break;
  case PM_AND_NODE: {
    pm_and_node_t *n = (pm_and_node_t *)node;
    N(AndNode);
    R("left", n->left);
    R("right", n->right);
    break;
  }
  case PM_OR_NODE: {
    pm_or_node_t *n = (pm_or_node_t *)node;
    N(OrNode);
    R("left", n->left);
    R("right", n->right);
    break;
  }
  case PM_DEFINED_NODE:
    N(DefinedNode);
    R("value", ((pm_defined_node_t *)node)->value);
    break;
  case PM_POST_EXECUTION_NODE: {
    pm_post_execution_node_t *n = (pm_post_execution_node_t *)node;
    N(CallNode);
    emit_str(id, "name", "at_exit");
    I("end_once", 1);
    int bid = node_counter++;
    nt_put_kind(out_nt, bid, NK_BlockNode);
    if (in_bi) emit_int(bid, "node_bi", g_bi_base + 1);
    emit_ref(bid, "body", (pm_node_t *)n->statements);
    nt_put_ref(out_nt, id, "block", bid);
    break;
  }
  case PM_PRE_EXECUTION_NODE:
    N(PreExecutionNode);
    R("statements", ((pm_pre_execution_node_t *)node)->statements);
    break;
  default:
    return 0;
  }
  return 1;
}

static int flatten_node(const pm_node_t *node) {
  if (!node) return -1;

  pm_node_type_t t = PM_NODE_TYPE(node);
  if (t == PM_IMPLICIT_NODE)
    return flatten(((pm_implicit_node_t *)node)->value);
  if (t == PM_SHAREABLE_CONSTANT_NODE)
    return flatten(((pm_shareable_constant_node_t *)node)->write);
  if (t == PM_MISSING_NODE) {
    fprintf(stderr, "spinel_parse: internal error: MissingNode reached flatten() at byte offset %td; parse error not in error_list\n",
            node->location.start - g_parser->start);
    exit(1);
  }

  int id = node_counter++;
  if (!g_flat_builtin && g_flat_sites.g && !g_require_unread)
    sp_note_load_site(t, node);
  int in_bi = g_flat_builtin && t != PM_PROGRAM_NODE && node != g_flat.top_stmts;
  if (in_bi) {
    if (g_bi_base < 0 || t == PM_DEF_NODE) g_bi_base = id;
    emit_int(id, "node_bi", g_bi_base + 1);
  }
  flat_stamp_location(id, node);

  if (!flatten_struct_node(t, node, id, in_bi) &&
      !flatten_literal_node(t, node, id, in_bi) &&
      !flatten_control_node(t, node, id, in_bi) &&
      !flatten_var_node(t, node, id) &&
      !flatten_pattern_node(t, node, id)) {
    char pretty[128];
    size_t plen = prism_kind_to_pascal(pm_node_type_to_str(t), pretty, sizeof(pretty));
    int32_t line = pm_newline_list_line(&g_parser->newline_list, node->location.start, g_parser->start_line);
    N(UnsupportedNode);
    emit_bytes(id, "kind", pretty, plen);
    emit_int(id, "source_line", (long long)line);
  }

#undef N
#undef S
#undef I
#undef F
#undef R
#undef A
#undef NAME

  return id;
}

/* A call flattened as node `id` of another kind: `__FILE__ == $0` and its
   spellings as the constant they answer, stamped program_guard; and a
   require as its LoadNode, which carries its path when
   it is one literal (or the one path its expression names), else the
   expression that computes it when it runs, and what its site resolved to
   before the file was flattened (sp_graph_site_take). 0 for a call
   flattened as a CallNode. */
static int sp_flatten_call_as(int id, pm_call_node_t *n) {
  pm_node_t *node = (pm_node_t *)n;
  int pg = sp_program_guard(node);
  if (pg) {
    nt_put_kind(out_nt, id, pg == 1 ? NK_TrueNode : NK_FalseNode);
    emit_int(id, "program_guard", 1);
    return 1;
  }
  if (sp_pm_name_is(g_parser, n->name, "autoload?") && sp_flatten_autoload_query(id, n)) return 1;
  int auto_load = sp_pm_name_is(g_parser, n->name, "autoload");
  int lid = id;   /* the LoadNode */
  int au = auto_load ? sp_flatten_autoload(id, n, &lid) : 0;
  int once = 0;
  for (int i = 0; i < g_lo.n && !once; i++) {
    if (g_lo.v[i].call != node || g_lo.own) continue;
    if (g_lo.v[i].why) emit_str(id, "load_why", g_lo.v[i].why);
    else once = 1;
  }
  if (auto_load ? !au : !once && !sp_load_call(n)) return 0;
  if (au == 2) return 1;   /* (its load stands later in a statement list) */
  sp_flatten_load(lid, n, auto_load);
  return 1;
}
/* The LoadNode `lid` of require or autoload call n. */
static void sp_flatten_load(int lid, pm_call_node_t *n, int auto_load) {
  pm_node_t *node = (pm_node_t *)n;
  pm_node_t *arg = n->arguments->arguments.nodes[auto_load ? 1 : 0];
  nt_put_kind(out_nt, lid, NK_LoadNode);
  if (auto_load) {
    emit_str(lid, "method", "require"); emit_int(lid, "autoload", 1);
    /* (the name it registers, for where a LoadError its file raises is raised: guard_autoload_load_errors) */
    const pm_node_t *an = n->arguments->arguments.nodes[0];
    if (PM_NODE_TYPE(an) == PM_SYMBOL_NODE) emit_pm_string(lid, "au_name", &((const pm_symbol_node_t *)an)->unescaped);
    else if (PM_NODE_TYPE(an) == PM_STRING_NODE) emit_pm_string(lid, "au_name", &((const pm_string_node_t *)an)->unescaped);
  }
  else emit_const_name(lid, "method", n->name);
  emit_int(lid, "line", pm_newline_list_line(&g_parser->newline_list, node->location.start, g_parser->start_line));
  if (PM_NODE_TYPE(arg) == PM_STRING_NODE) emit_pm_string(lid, "path", &((pm_string_node_t *)arg)->unescaped);
  /* (for a class's own require, desugar_owned_require_loads: Kernel.require
     stays Kernel's, and a literal path keeps its frozen state) */
  if (n->receiver || auto_load) emit_int(lid, "kernel_recv", 1);   /* (an autoload's load is never the program's own require) */
  if (PM_NODE_TYPE(arg) == PM_STRING_NODE) emit_int(lid, "path_fzl", 1);
  if (sp_graph_site_take(lid, node)) emit_ref(lid, "argument", arg);
}

/* ---- require_relative resolution ---- */
/* read_file, with the byte length in *lenp (a NUL byte in the text, as in
   a data section, is part of it) */
static char *read_file_len(const char *path, size_t *lenp);
static char *read_file(const char *path) { return read_file_len(path, NULL); }
static char *read_file_len(const char *path, size_t *lenp) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
  long len = ftell(f);
  /* Issue #768: ftell returning -1 (stream error) used to wrap len + 1
     to 0, malloc(0) returns NULL, then fread(NULL, 1, SIZE_MAX, f)
     tried to read 16 exabytes. Bail cleanly. */
  if (len < 0) { fclose(f); return NULL; }
  if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
  char *buf = malloc((size_t)len + 1);
  if (!buf) { fclose(f); return NULL; }
  size_t nread = fread(buf, 1, (size_t)len, f);
  /* Issue #763: detect short read and bail rather than processing
     a truncated source file silently. */
  if (nread != (size_t)len) { free(buf); fclose(f); return NULL; }
  buf[nread] = '\0';
  fclose(f);
  if (lenp) *lenp = nread;
  return buf;
}

/* ---- strict-require: features enabled by a `require "name"` ----
   SPINEL_STRICT_REQUIRE: when set, a require-only stdlib feature (stringio,
   io/console, ...) is provided only if its `require` textually appears in the
   program, matching CRuby's uninitialized-constant / NoMethodError. Default off
   keeps the historical always-available behaviour. The feature name is the
   require argument verbatim ("stringio", "io/console"). Marked as each plain
   require is resolved (file-backed or native); read at analyze/codegen time via
   sp_feature_enabled(). Definitions here (spinel_parse.c includes no project
   headers); declared extern in compiler.h. */
int g_strict_require = 0;
int g_strict_require_cli = 0;   /* --strict-require */
int g_dump_load_graph = 0;    /* --dump-load-graph */
int sp_parse_reported = 0;    /* the parse failed and said why (the driver adds nothing) */
static char **sp_req_feats = NULL;
static int sp_req_feats_n = 0;
static int sp_req_feats_cap = 0;

static char **sp_grow_strs(char **a, int n, int *cap, int init) {
  if (n < *cap) return a;
  int nc = *cap == 0 ? init : *cap * 2;
  char **np = (char **)realloc(a, sizeof(char *) * nc);
  if (!np) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  *cap = nc;
  return np;
}

/* The required features by name: an open-addressed set of indices into
   sp_req_feats, kept at most half full. The analysis asks it for each of
   the method tables' libraries at every builtin-table lookup (bmt_loaded),
   and a scan of the list made that grow with the calls times the files a
   program requires (#11722). */
static int *sp_req_slots = NULL;
static int sp_req_nslots = 0;
static unsigned sp_req_hash(const char *s) { return sp_strhash(s); }
static int sp_req_find(const char *name) {
  if (!sp_req_nslots) return -1;
  for (unsigned i = sp_req_hash(name) & (unsigned)(sp_req_nslots - 1);; i = (i + 1) & (unsigned)(sp_req_nslots - 1)) {
    int k = sp_req_slots[i];
    if (k < 0) return -1;
    if (strcmp(sp_req_feats[k], name) == 0) return k;
  }
}
static void sp_req_place(int k) {
  unsigned i = sp_req_hash(sp_req_feats[k]) & (unsigned)(sp_req_nslots - 1);
  while (sp_req_slots[i] >= 0) i = (i + 1) & (unsigned)(sp_req_nslots - 1);
  sp_req_slots[i] = k;
}

static void sp_feature_reset(void) {
  for (int k = 0; k < sp_req_feats_n; k++) free(sp_req_feats[k]);
  sp_req_feats_n = 0;
  for (int i = 0; i < sp_req_nslots; i++) sp_req_slots[i] = -1;
}

static void sp_feature_mark(const char *name) {
  if (!name || sp_req_find(name) >= 0) return;
  sp_req_feats = sp_grow_strs(sp_req_feats, sp_req_feats_n, &sp_req_feats_cap, 64);
  sp_req_feats[sp_req_feats_n++] = sp_xstrdup(name);
  if (2 * sp_req_feats_n > sp_req_nslots) {
    free(sp_req_slots);
    sp_req_nslots = sp_req_nslots ? sp_req_nslots * 2 : 128;
    sp_req_slots = (int *)malloc(sizeof(int) * (size_t)sp_req_nslots);
    if (!sp_req_slots) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    for (int i = 0; i < sp_req_nslots; i++) sp_req_slots[i] = -1;
    for (int k = 0; k < sp_req_feats_n; k++) sp_req_place(k);
  }
  else sp_req_place(sp_req_feats_n - 1);
}

int sp_feature_enabled(const char *name) {
  if (!g_strict_require) return 1;   /* gate off: always provide (baseline) */
  if (!name) return 1;
  return sp_req_find(name) >= 0;
}

/* Like sp_feature_enabled, but the require is mandatory REGARDLESS of the
   strict-require mode: true only when the program actually `require`d the
   feature. For stdlib whose classes CRuby only defines after the require
   (socket's TCPServer/TCPSocket) -- without this, the baseline mode would
   grow the constants unconditionally and diverge from CRuby's NameError. */
int sp_feature_required(const char *name) {
  return name && sp_req_find(name) >= 0;
}
/* How many features the program has required: a set that only grows, so
   an answer made from them holds while the count stays (bmt_loaded). */
int sp_features_required_count(void) {
  return sp_req_feats_n;
}

/* Feature search roots from `-I <dir>` (like ruby -I). A plain `require "X"`
   that is not a bundled lib or native feature is looked up here, in order, as
   <root>/X.rb (CRuby single-file form), and then, where no root has that, as
   <root>/X/<last>.rb (the colocated directory form, where one feature's sources
   share a directory). */
static char **sp_feature_roots = NULL;
static int sp_feature_roots_n = 0;
static int sp_feature_roots_cap = 0;

/* (the roots change from statement to statement, sp_roots_set: these are all there were) */
static char **sp_feature_seen = NULL;
static int sp_feature_seen_n = 0;
static int sp_feature_seen_cap = 0;
static void sp_feature_root_note(const char *dir) {
  for (int i = 0; i < sp_feature_seen_n; i++) if (strcmp(sp_feature_seen[i], dir) == 0) return;
  sp_feature_seen = sp_grow_strs(sp_feature_seen, sp_feature_seen_n, &sp_feature_seen_cap, 16);
  sp_feature_seen[sp_feature_seen_n++] = sp_xstrdup(dir);
}
static void sp_feature_root_at(const char *dir, int first) {
  if (!dir) return;
  sp_feature_roots = sp_grow_strs(sp_feature_roots, sp_feature_roots_n, &sp_feature_roots_cap, 16);
  if (first) memmove(sp_feature_roots + 1, sp_feature_roots, sizeof *sp_feature_roots * (size_t)sp_feature_roots_n);
  sp_feature_roots[first ? 0 : sp_feature_roots_n] = sp_xstrdup(dir);
  sp_feature_roots_n++;
  if (strcmp(dir, SP_ROOT_UNKNOWN) != 0) sp_feature_root_note(dir);
}
void sp_add_feature_root(const char *dir) { sp_feature_root_at(dir, 0); }
/* Every directory that was a root of the load path at some statement of the program, once each */
int sp_feature_root_list(const char *const **out) { *out = (const char *const *)sp_feature_seen; return sp_feature_seen_n; }

/* Resolve a path to its canonical form for dedup. realpath() returns NULL
   on missing files; in that case fall back to an allocated copy of the
   literal path (or "" if NULL) via sp_xstrdup, so callers always receive a
   non-NULL owned string. */
static char *sp_canonical_path(const char *path) {
  if (!path) return sp_xstrdup("");
  char *real = realpath(path, NULL);
  return real ? real : sp_xstrdup(path);
}

/* A generated .rb names the source its lines came from (#7630):
   `#<SPINEL_SOURCE>greeting.html.erb:12` pins file and line for the lines
   after it, until the next marker or the end of the file it is in. */
#define SP_SOURCE_PREFIX "#<SPINEL_SOURCE>"

static char **sp_file_table = NULL;  /* id -> path (declared above flatten) */
static unsigned char *sp_file_tier = NULL;   /* id -> where `require` found it (SP_LIB_*) */
static int sp_file_count = 0, sp_file_cap = 0;

/* A file's tier once another require finds it too (one canonical path,
   reached through two spellings): the later of the two in SP_LIB_*'s
   order, so a builtin's or a package's stays that once found; SP_LIB_NONE
   (a require_relative, the entry) changes nothing. */
static int sp_tier_merge(int old, int tier) { return tier > old ? tier : old; }

static void sp_file_table_reset(void) {
  for (int i = 0; i < sp_file_count; i++) free(sp_file_table[i]);
  sp_file_count = 0;
}

static int sp_new_file(const char *path, int tier) {
  int cap = sp_file_cap;
  sp_file_table = sp_grow_strs(sp_file_table, sp_file_count, &sp_file_cap, 8);
  if (sp_file_cap != cap) {
    sp_file_tier = sp_xrealloc(sp_file_tier, (size_t)sp_file_cap);
    sp_file_defer_force = sp_xrealloc(sp_file_defer_force, (size_t)sp_file_cap);
  }
  sp_file_table[sp_file_count] = sp_xstrdup(path);
  sp_file_tier[sp_file_count] = (unsigned char)tier;
  sp_file_defer_force[sp_file_count] = 0;
  return sp_file_count++;
}

static void sp_insert_file_slots(int at, int count) {
  if (at < 0 || count <= 0 || at > sp_file_count) return;
  int need = sp_file_count + count;
  if (need > sp_file_cap) {
    int cap = sp_file_cap ? sp_file_cap : 8;
    while (cap < need) cap *= 2;
    sp_file_table = sp_xrealloc(sp_file_table, sizeof(char *) * (size_t)cap);
    sp_file_tier = sp_xrealloc(sp_file_tier, (size_t)cap);
    sp_file_defer_force = sp_xrealloc(sp_file_defer_force, (size_t)cap);
    sp_file_cap = cap;
  }
  if (at < sp_file_count) {
    size_t tail = (size_t)(sp_file_count - at);
    memmove(sp_file_table + at + count, sp_file_table + at, sizeof(char *) * tail);
    memmove(sp_file_tier + at + count, sp_file_tier + at, tail);
    memmove(sp_file_defer_force + at + count, sp_file_defer_force + at, tail);
  }
  memset(sp_file_table + at, 0, sizeof(char *) * (size_t)count);
  memset(sp_file_tier + at, 0, (size_t)count);
  memset(sp_file_defer_force + at, 0, (size_t)count);
  sp_file_count = need;
}

static int sp_intern_file(const char *path, int tier) {
  for (int i = 0; i < sp_file_count; i++)
    if (sp_file_table[i] && strcmp(sp_file_table[i], path) == 0) {
      sp_file_tier[i] = (unsigned char)sp_tier_merge(sp_file_tier[i], tier);
      return i;
    }
  return sp_new_file(path, tier);
}

/* The file id a `#<SPINEL_SOURCE>` marker in physical file `phys` shows: the
   one for the name it gives, as the table has it. The name says nothing about
   which file's `# spinel: defer-refusals` governs the lines under it, so a
   name the table already has for a file of the other answer (the marker's
   file defers and the name's file does not, or the reverse) gets an id of its
   own, the same path, that answers as `phys` does. Every copy of the position
   a node made then carries the answer with it.
   A path has at most two ids, and the first, made by sp_intern_file, is
   never one of these: a file read by that path is found by it and keeps its
   own answer and tier, so a marker's own id always comes after its path's
   first id. */
static int sp_intern_display_file(const char *path, int phys) {
  int want = phys >= 0 && phys < sp_file_count && sp_file_id_defers(phys);
  int first = sp_intern_file(path, SP_LIB_NONE);
  /* id 0 is the entry script, and also what the frame stack holds for "no
     marker": a marker naming it is not taken, and its lines keep the id of
     the file they are in, which answers as that file does */
  if (first == 0) return 0;
  for (int i = first; i < sp_file_count; i++) {
    if (strcmp(sp_file_table[i], path) != 0) continue;
    if (sp_file_id_defers(i) == want) return i;
  }
  int id = sp_new_file(path, SP_LIB_NONE);
  sp_file_defer_force[id] = want ? 2 : 1;
  return id;
}

/* The file table's tiers, onto the node table's */
static void sp_file_tiers_mark(NodeTable *nt) {
  for (int i = 0; i < sp_file_count; i++) {
    int src = i;   /* an id made for a marker's name has its path's first id's tier */
    if (sp_file_defer_force && sp_file_defer_force[i])
      for (int k = 0; k < i; k++) if (strcmp(sp_file_table[k], sp_file_table[i]) == 0) { src = k; break; }
    if (sp_file_tier[src] != SP_LIB_NONE) nt_put_file_tier(nt, i, sp_file_tier[src]);
  }
}
/* Build sorted display-override spans from `#<SPINEL_SOURCE>file:line`
   comments in `parser->comment_list`. `fid` is the physical file's id in
   sp_file_table. Allocates nothing when the file has no valid markers. */
static void sp_build_disp_spans(const pm_parser_t *parser, int fid) {
  const size_t pfx = sizeof(SP_SOURCE_PREFIX) - 1;
  int cap = 0;
  for (const pm_comment_t *c = (const pm_comment_t *)parser->comment_list.head; c;
       c = (const pm_comment_t *)c->node.next) {
    if (c->type != PM_COMMENT_INLINE) continue;
    size_t len = (size_t)(c->location.end - c->location.start);
    if (len < pfx || memcmp(c->location.start, SP_SOURCE_PREFIX, pfx) != 0) continue;
    pm_line_column_t lc = pm_newline_list_line_column(&parser->newline_list,
                                                      c->location.start,
                                                      parser->start_line);
    if (lc.column != 0) continue;
    /* file:line, split at the last colon; anything else is a plain comment */
    char pathbuf[1024];
    size_t plen = len - pfx;
    if (plen >= sizeof(pathbuf)) plen = sizeof(pathbuf) - 1;
    memcpy(pathbuf, c->location.start + pfx, plen);
    pathbuf[plen] = '\0';
    while (plen > 0 && (pathbuf[plen - 1] == '\r' || pathbuf[plen - 1] == '\n' || pathbuf[plen - 1] == ' '))
      pathbuf[--plen] = '\0';
    char *colon = strrchr(pathbuf, ':');
    char *end = NULL;
    long ln = colon ? strtol(colon + 1, &end, 10) : 0;
    if (!colon || colon == pathbuf || !end || end == colon + 1 || *end != '\0' || ln <= 0 || ln >= 1000000000)
      continue;
    *colon = '\0';
    int dfile = sp_intern_display_file(pathbuf, fid);
    int dline = dfile ? (int)ln : 0;
    int start = (int)lc.line + 1;
    if (g_flat.ndisp > 0 && g_flat.disp[g_flat.ndisp - 1].start_line == start) {
      g_flat.disp[g_flat.ndisp - 1] = (SpDispSpan){ start, dfile, dline };
      continue;
    }
    if (g_flat.ndisp == cap) {
      cap = cap ? cap * 2 : 8;
      g_flat.disp = sp_xrealloc(g_flat.disp, (size_t)cap * sizeof *g_flat.disp);
    }
    g_flat.disp[g_flat.ndisp++] = (SpDispSpan){ start, dfile, dline };
  }
}

/* Lexically collapse "." and ".." path segments, like File.expand_path,
   without touching the filesystem. require_relative targets are formed as
   `dir + "/" + rel_path` and then have ".rb" appended; a rel_path ending in
   ".." -- e.g. `require_relative ".."`, which Ruby resolves to the parent
   directory's `<dir>.rb` (it normalizes `a/b/..` -> `a` then appends ".rb")
   -- would otherwise get ".rb" glued onto the literal ".." to form a bogus
   "...rb". (A ".." in the middle of a path happened to work only because the
   OS resolves it when the final file is opened; a trailing ".." cannot,
   since ".rb" makes it a literal "...rb" name.) Rewrites in place; the
   result is never longer than the input. */
static void sp_normalize_dots(char *path) {
  if (!path || !*path) return;
  int absolute = (path[0] == '/');
  size_t len = strlen(path);
  char *copy = (char *)malloc(len + 1);
  if (!copy) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  memcpy(copy, path, len + 1);

  const char **seg = (const char **)malloc((len + 1) * sizeof(char *));
  size_t *seglen = (size_t *)malloc((len + 1) * sizeof(size_t));
  if (!seg || !seglen) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  size_t n = 0;

  char *p = copy;
  while (*p) {
    while (*p == '/') p++;                 /* skip separators */
    if (!*p) break;
    char *s = p;
    while (*p && *p != '/') p++;
    size_t l = (size_t)(p - s);
    if (l == 1 && s[0] == '.') continue;   /* "." */
    if (l == 2 && s[0] == '.' && s[1] == '.') {
      if (n > 0 && !(seglen[n-1] == 2 && seg[n-1][0] == '.' && seg[n-1][1] == '.')) {
        n--;                               /* pop a real parent segment */
        continue;
      }
      if (absolute) continue;              /* cannot ascend past root */
      /* relative with nothing to pop: keep the ".." */
    }
    seg[n] = s; seglen[n] = l; n++;
  }

  char *w = path;
  if (absolute) *w++ = '/';
  for (size_t i = 0; i < n; i++) {
    if (i > 0) *w++ = '/';
    memcpy(w, seg[i], seglen[i]);
    w += seglen[i];
  }
  if (w == path) *w++ = '.';               /* empty relative result -> "." */
  *w = '\0';

  free(copy); free(seg); free(seglen);
}

/* `Kernel.require "x"` (`::Kernel.` too) is the bare require: the textual
   resolver has treated it so since 0c0f61fff, so a dead branch must drop it
   exactly as it drops a receiver-less `require`, or --strict-require refuses
   a call that never runs. */
static int sp_call_receiver_is_kernel(const pm_parser_t *parser, const pm_node_t *receiver) {
  if (!receiver) return 0;
  if (PM_NODE_TYPE(receiver) == PM_CONSTANT_READ_NODE)
    return sp_pm_name_is(parser, ((const pm_constant_read_node_t *)receiver)->name, "Kernel");
  if (PM_NODE_TYPE(receiver) == PM_CONSTANT_PATH_NODE) {
    const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)receiver;
    return !cp->parent && sp_pm_name_is(parser, cp->name, "Kernel");
  }
  return 0;
}

/* g_require_unread: may the program load a file this compiler did not read?
   Such a file can define or reopen anything, so a pass that asks what the
   program gives a class has to take the answer as unknown where this is set.
   It stays clear only where the program proves there is no such file, noted
   as each non-builtin file is flattened into the load graph
   (sp_note_load_site), up to the file's `__END__` line:
     - none of $LOAD_PATH, $:, $-I, $LOADED_FEATURES, $" is read or written
       (a variable node of the file's tree), so a name is looked up where
       this compiler looks;
     - no call is named load or autoload (a call node of the tree);
     - every require and require_relative call of the tree resolved to a
       LoadNode naming a file, a native/core feature, or a computed set: a
       LoadNode that names no file (SP_LOAD_NONE) or a require call that did
       not lower to a LoadNode sets the flag directly during flatten.
   The flag is final when the parser returns.
   All of it is read from the trees, so the word in a comment or a string
   sets nothing. Declared extern in compiler.h. */
int g_require_unread = 0;
/* Does the program require a feature that is not a core library its start
   loads? A core library is read like the program, so its defs are in the
   node table; another feature can be native and define methods none sees.
   Computed directly from the load graph at the end of sp_parse_graph(). */
static int sp_has_non_boot_feature = 0;
int sp_requires_non_boot_feature(void) {
  return sp_has_non_boot_feature;
}
static int sp_has_fileless_feature = 0;
int sp_requires_fileless_feature(void) {
  return sp_has_fileless_feature;
}

/* Note a single live flattened node of a non-builtin graph file for
   g_require_unread: a call named load or autoload, or a global variable that
   is the load path or the loaded features (any of these sets the flag).
   Unresolved require / require_relative calls are marked directly when
   flattened (PM_CALL_NODE and sp_graph_site_take). A name the program computes
   is not found here: the analysis reads `send(:load)` or `method(:load)` as a
   name given by value. */
static void sp_note_load_site(pm_node_type_t t, const pm_node_t *node) {
  pm_constant_id_t id;
  int call = 0;
  switch (t) {
    case PM_CALL_NODE: id = ((const pm_call_node_t *)node)->name; call = 1; break;
    case PM_GLOBAL_VARIABLE_READ_NODE: id = ((const pm_global_variable_read_node_t *)node)->name; break;
    case PM_GLOBAL_VARIABLE_WRITE_NODE: id = ((const pm_global_variable_write_node_t *)node)->name; break;
    case PM_GLOBAL_VARIABLE_TARGET_NODE: id = ((const pm_global_variable_target_node_t *)node)->name; break;
    case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE: id = ((const pm_global_variable_operator_write_node_t *)node)->name; break;
    case PM_GLOBAL_VARIABLE_OR_WRITE_NODE: id = ((const pm_global_variable_or_write_node_t *)node)->name; break;
    case PM_GLOBAL_VARIABLE_AND_WRITE_NODE: id = ((const pm_global_variable_and_write_node_t *)node)->name; break;
    default: return;
  }
  const pm_constant_t *nm = sp_pm_constant(g_parser, id);
  char name[32];   /* (every name asked below is shorter) */
  if (nm->length >= sizeof name) return;
  memcpy(name, nm->start, nm->length);
  name[nm->length] = '\0';
  if (!call) {
    if (is_load_path_global(name) || is_loaded_features_global(name)) g_require_unread = 1;
  }
  else if (is_load_name(name) || is_autoload_name(name)) g_require_unread = 1;
}

/* ---- the directories a program puts on its load path ----
 *
 * `$LOAD_PATH.unshift __dir__`, `$: << File.expand_path("lib", __dir__)` as a
 * statement of a file's top level: a directory the evaluator knows becomes a
 * root of the load path, as one from -I is (sp_feature_roots), for the
 * requires that run after the statement. A write under a condition, in a
 * method or in a block is none: the compiler does not follow whether or
 * when it runs, and a file it would name is not found. */

/* Does the evaluator know the load-path argument `arg` of the file in `dir`
   (a path)? 0 for a splat or a computed value. *real: the real directory it
   names, NULL when there is none; *home, where asked, the directory under `~` that `File.expand_path("~/x", dir)` names, "" for
   the home of a user it names (`~user/x`), which is not looked up. */
static int sp_load_dir_arg(const pm_parser_t *pp, const pm_node_t *arg, const char *dir, char **real, char **home) {
  PevCtx ev;
  memset(&ev, 0, sizeof ev);
  ev.parser = pp;
  ev.dir = dir;
  Mv v;
  ev.null_byte = 1;
  int ok = pev_eval(&ev, (pm_node_t *)arg, &v) && v.k == MV_STR && v.s[0] == '/';
  struct stat st;
  *real = ok ? realpath(v.s, NULL) : NULL;
  if (*real && !(stat(*real, &st) == 0 && S_ISDIR(st.st_mode))) { free(*real); *real = NULL; }
  ev.home = ok && home ? getenv("HOME") : NULL;
  if (ev.home && ev.home[0] == '/') {
    Mv u;
    if (!pev_eval(&ev, (pm_node_t *)arg, &u) || u.k != MV_STR) *home = sp_xstrdup("");
    else if (!sp_streq(u.s, v.s)) *home = realpath(u.s, NULL);
  }
  return ok;
}

/* The directory of `file`, real, or NULL */
static char *sp_file_real_dir(const char *file) {
  char *real = file ? realpath(file, NULL) : NULL, *sl = real ? strrchr(real, '/') : NULL;
  if (!sl) { free(real); return NULL; }
  *sl = 0;
  return real;
}

/* Real directory `dir` put on the load path the way the program's write
   puts it: at the front (`first`: unshift, prepend), where the search finds
   it first even if it was on the path already, as CRuby's does through the
   new entry; or at the end, where one already on the path changes nothing. */
static void sp_feature_root_put(const char *dir, int first) {
  for (int i = 0; i < sp_feature_roots_n; i++) {
    char *r = realpath(sp_feature_roots[i], NULL);
    int same = r && strcmp(r, dir) == 0;
    free(r);
    if (!same) continue;
    if (!first) return;
    free(sp_feature_roots[i]);
    memmove(sp_feature_roots + i, sp_feature_roots + i + 1, sizeof *sp_feature_roots * (size_t)(sp_feature_roots_n - i - 1));
    sp_feature_roots_n--;
    break;
  }
  sp_feature_root_at(dir, first);
}

/* Constant `id`'s name copied to `buf` (0 when it does not fit), for the
   name layer's predicates. */
static int sp_name_buf(const pm_parser_t *pp, pm_constant_id_t id, char *buf, size_t cap) {
  const pm_constant_t *nm = sp_pm_constant(pp, id);
  if (nm->length >= cap) return 0;
  memcpy(buf, nm->start, nm->length);
  buf[nm->length] = '\0';
  return 1;
}

/* Top-level statement `stmt` of the file in `dir`, a write to the load path
   (a call, or a chain of calls, on the load path's global): the directories
   it adds are roots from here on, in the order CRuby's path takes them.
   Nothing is added unless the evaluator knows every argument of every link
   of the chain (it does not know a splat or a computed value): the known
   ones alone would put a file's directory in the wrong place. A chain
   (`$: << a << b`) adds its receiver's directories first. 1 when `stmt` is
   such a write; the directories are added when `apply`, and only counted as
   known otherwise, so a chain is added whole or not at all. */
static int sp_load_path_stmt(const pm_parser_t *pp, const pm_node_t *stmt, const char *dir, int apply) {
  if (PM_NODE_TYPE(stmt) != PM_CALL_NODE) return 0;
  const pm_call_node_t *c = (const pm_call_node_t *)stmt;
  char name[16];
  if (!c->receiver || c->block || !c->arguments || !sp_name_buf(pp, c->name, name, sizeof name) || !is_load_path_write(name)) return 0;
  if (PM_NODE_TYPE(c->receiver) == PM_GLOBAL_VARIABLE_READ_NODE) {
    char gv[16];
    if (!sp_name_buf(pp, ((const pm_global_variable_read_node_t *)c->receiver)->name, gv, sizeof gv) || !is_load_path_global(gv)) return 0;
  }
  else if (!sp_load_path_stmt(pp, c->receiver, dir, apply)) return 0;
  const pm_node_list_t *args = &c->arguments->arguments;
  int concat = is_concat_name(name), first = is_prepend_alias(name);
  if (is_shovel_name(name) && args->size != 1) return 0;   /* (`<<` takes one argument: more raise ArgumentError) */
  /* the directory nodes in argument order: concat's are its array literals' elements */
  size_t total = 0, n = 0;
  for (size_t i = 0; i < args->size; i++)
    total += concat && PM_NODE_TYPE(args->nodes[i]) == PM_ARRAY_NODE ? ((const pm_array_node_t *)args->nodes[i])->elements.size : 1;
  const pm_node_t **nodes = sp_xmalloc(sizeof *nodes * (total + 1));
  char **real = sp_xcalloc(total + 1, sizeof *real);
  int known = 1;
  for (size_t i = 0; i < args->size; i++) {
    const pm_node_t *arg = args->nodes[i];
    if (!concat) nodes[n++] = arg;
    else if (PM_NODE_TYPE(arg) != PM_ARRAY_NODE) known = 0;
    else
      for (size_t k = 0; k < ((const pm_array_node_t *)arg)->elements.size; k++)
        nodes[n++] = ((const pm_array_node_t *)arg)->elements.nodes[k];
  }
  for (size_t i = 0; known && i < n; i++) known = sp_load_dir_arg(pp, nodes[i], dir, &real[i], NULL);
  /* unshift(a, b) leaves [a, b, *old]: the last argument goes in first */
  for (size_t i = 0; apply && known && i < n; i++) {
    const char *d = real[first ? n - 1 - i : i];
    if (d) sp_feature_root_put(d, first);
  }
  for (size_t i = 0; i < n; i++) free(real[i]);
  free(real);
  free(nodes);
  return known;
}

/* Is `node` a write to the load path, a call or a chain of calls? 1 when it adds at the end, 2 when a link adds at
   the front, 0 for any other node. */
static int sp_load_path_write(const pm_parser_t *pp, const pm_node_t *node) {
  const pm_call_node_t *c = (const pm_call_node_t *)node;
  char name[16];
  if (!node) return 0;
  if (PM_NODE_TYPE(node) != PM_CALL_NODE || !c->receiver || !sp_name_buf(pp, c->name, name, sizeof name) || !is_load_path_write(name)) return 0;
  int first = is_prepend_alias(name) ? 2 : 1;
  if (PM_NODE_TYPE(c->receiver) == PM_GLOBAL_VARIABLE_READ_NODE)
    return sp_name_buf(pp, ((const pm_global_variable_read_node_t *)c->receiver)->name, name, sizeof name) && is_load_path_global(name) ? first : 0;
  int up = sp_load_path_write(pp, c->receiver);
  return up > first || !up ? up : first;
}

/* A file's first `return` of its own (sp_req_always_runs): where it starts, NULL for none, once known. */
typedef struct { const uint8_t *at; int known; } SpFileReturn;
/* Where a file's first `return` of its own (not in a method, block or lambda) starts, once for the file's tree: every
   require of the file asks it (sp_req_always_runs). at is NULL for none; known once the tree was visited. */
static bool sp_first_return_visit(const pm_node_t *node, void *data) {
  int t = PM_NODE_TYPE(node);
  const uint8_t **at = data;
  if (t == PM_DEF_NODE || t == PM_BLOCK_NODE || t == PM_LAMBDA_NODE) return false;
  if (t == PM_RETURN_NODE && (!*at || node->location.start < *at)) *at = node->location.start;
  return true;
}

/* Does the require `node` (below the ancestors stack[0..depth), the file's ProgramNode first) always run where its
   file's statements run? The load graph's LoadNode carries its negation as req_deferred, written here and nowhere
   else. It does when both hold:
   - the require is a statement of its own, and every ancestor is the file's top-level statement list, a class,
     module or singleton class body, or the body of a `begin` that has no rescue clause (with one, an earlier
     statement's raise can skip it; without, the raise ends the program, and nothing observes the difference);
   - no `return` of the file's own (conditional or not) starts before it, in an earlier statement of the top level or of
     an enclosing begin, which ends the load before the require.
   Every other placement (a method, a block, a lambda, a branch, a loop, a condition or short-circuit in expression
   position, a rescue clause, an argument) is deferred; and a file required from a deferred one is deferred
   (prog_stamp_deferred). */
static int sp_req_always_runs(const pm_node_t *const *stack, int depth, const pm_node_t *node, SpFileReturn *ret) {
  if (depth < 1 || PM_NODE_TYPE(stack[0]) != PM_PROGRAM_NODE) return 0;
  pm_node_type_t pt = PM_NODE_TYPE(stack[depth - 1]);
  if (pt != PM_STATEMENTS_NODE && pt != PM_PROGRAM_NODE) return 0;
  for (int i = 0; i < depth; i++) {
    const pm_node_t *a = stack[i], *child = i + 1 < depth ? stack[i + 1] : node;
    switch (PM_NODE_TYPE(a)) {
    case PM_PROGRAM_NODE: case PM_STATEMENTS_NODE: break;
    case PM_BEGIN_NODE:
      if (((const pm_begin_node_t *)a)->rescue_clause || child != (const pm_node_t *)((const pm_begin_node_t *)a)->statements) return 0;
      break;
    case PM_CLASS_NODE: if (child != ((const pm_class_node_t *)a)->body) return 0; break;
    case PM_MODULE_NODE: if (child != ((const pm_module_node_t *)a)->body) return 0; break;
    case PM_SINGLETON_CLASS_NODE: if (child != ((const pm_singleton_class_node_t *)a)->body) return 0; break;
    default: return 0;
    }
  }
  /* (every ancestor above is a list, a class or module body or a begin body, and a `return` in a class body is a
     syntax error: one that starts before the require is in an earlier statement of a list on the way to it) */
  if (!ret->known) { pm_visit_node(stack[0], sp_first_return_visit, &ret->at); ret->known = 1; }
  if (ret->at && ret->at < node->location.start) return 0;
  return 1;
}

static int sp_path_exists(const char *p) { FILE *f = fopen(p, "r"); if (f) { fclose(f); return 1; } return 0; }

typedef struct {
  const pm_parser_t *parser;
  const char *var, *val;     /* a loop's block parameter and the word it stands for */
  char *out; size_t o, cap;
  int n, bad;
} SpJoin;

static bool sp_join_visit(const pm_node_t *node, void *data);

/* The quoted literals of a computed require's argument, joined by '/', with
   the loop's parameter standing for its word ('.' and '/' pieces dropped).
   `__dir__` and `File.dirname(__FILE__)` stand for the requiring file's
   directory, the one the joined path is taken from. */
static bool sp_join_visit(const pm_node_t *node, void *data) {
  SpJoin *j = data;
  const char *piece = NULL; size_t plen = 0;
  switch (PM_NODE_TYPE(node)) {
  case PM_CALL_NODE: {
    const pm_call_node_t *c = (const pm_call_node_t *)node;
    SpPmPathCall pk = sp_pm_path_call(j->parser, c);
    if (pk == SP_PM_PATH_DIR) return false;
    if (pk == SP_PM_PATH_EXPAND_FILE) {
      if (j->n) { j->bad = 1; return false; }
      pm_visit_node(c->arguments->arguments.nodes[0], sp_join_visit, j);
      return false;
    }
    return true;
  }
  case PM_STRING_NODE: {
    const pm_string_node_t *sn = (const pm_string_node_t *)node;
    if (!sn->opening_loc.start) return false;
    piece = (const char *)pm_string_source(&sn->unescaped);
    plen = pm_string_length(&sn->unescaped);
    if (memchr(piece, '\0', plen)) { j->bad = 1; return false; }
    break;
  }
  case PM_INTERPOLATED_STRING_NODE: case PM_SOURCE_FILE_NODE:
    j->bad = 1; return false;
  case PM_LOCAL_VARIABLE_READ_NODE:
    if (j->var && sp_pm_name_is(j->parser, ((const pm_local_variable_read_node_t *)node)->name, j->var)) {
      piece = j->val; plen = strlen(j->val);
    }
    break;
  default:
    return true;
  }
  while (plen && piece[0] == '/') { piece++; plen--; }   /* `File.dirname(__FILE__) + "/x"` */
  if (!piece || !plen || (plen == 1 && piece[0] == '.')) return false;
  if (j->o + plen + 2 >= j->cap) { j->bad = 1; return false; }
  if (j->n++) j->out[j->o++] = '/';
  memcpy(j->out + j->o, piece, plen);
  j->o += plen;
  j->out[j->o] = 0;
  return false;
}


/* ---- The load graph (#9898) ----
 *
 * The files the program loads, keyed by canonical path, and each require
 * site of each file read, resolved to its target: what a model that runs
 * each file's top level when it is first required (CRuby's) compiles
 * from. --dump-load-graph prints the graph and its sites. A literal with
 * interpolation gets an edge to a path known only at run time; a require
 * of any other expression
 * (`require File.join("lib", ARGV[0])`) is not a site yet. Files are the
 * ones named or read; a file only the graph names is not walked yet.
 * builtins/ and the libraries the parser prepends (Set, IO::Buffer) are
 * left out for now. */
enum { SP_LOAD_FILE, SP_LOAD_NATIVE, SP_LOAD_CORE, SP_LOAD_NONE, SP_LOAD_SET };
typedef struct {
  int from, line, plain;  /* the requiring file, the call's line, `require` (not _relative) */
  char *name;             /* the path as written */
  int how, to;            /* SP_LOAD_*; the target file for SP_LOAD_FILE */
  int stmt, top;          /* the top-level statement of `from` the
                             call stands in (a boot library's: below 0, ahead of the
                             entry's first), and 1 when the call is that statement */
  int node;               /* its LoadNode, once flattened (-1 before) */
  int begin_block;        /* ... and 1 when its statement is a `BEGIN { }`, which runs ahead of the file's others */
  int ncand, *cand;       /* SP_LOAD_SET: the files a path computed when it runs may name, ... */
  int open;               /* ... or (open) any file of the program, the candidates being
                             those only this require is known to name (sp_req_file) */
  char *pat_pre, *pat_suf; /* ... a plain require's literal head and tail around what
                             only the run time knows (`"x/#{v}/n"`): open narrows to the
                             program's files a path of that shape can name */
  char **autoload, **auto_path; int *auto_file, nauto;
  int per_word;           /* SP_LOAD_SET: the set is one file for each word of the
                             `each` or `each_with_index` block over a literal Array of
                             Strings the call stands in directly, every word naming one
                             (SpPaths.per_word) */
  int uses;               /* the known path reads constants the target fixes (PRE_USES_*), ... */
  int sure, redo;         /* ... those assigned for sure before the call runs, and 1 for a path to compute again with them */
  int gen;                /* ... and pre_gen when it was computed (sp_graph_site_again) */
  int gem_glob;           /* the require of a plugin RubyGems finds (sp_gem_glob_pattern) */
  char *fileless;         /* the features without a file an open one may name (sp_req_file): a line each, 'n'ative or 'c'ore ahead */
} SpLoadEdge;

/* a require of a file's tree: its edge, the call node it
   was found at, and how many LoadNodes flatten made of that call (one). */
typedef struct { int kind; char *name; } SpAuSelf;   /* what self is where an autoload call stands (AU_SELF_*) */
typedef struct { int edge; const pm_node_t *call; int taken; int deferred; unsigned char is_autoload; unsigned char au, au_bare, au_out, au_place; SpAuSelf au_self; char *au_name; const pm_node_t **au_stack; int au_depth, au_stmt, au_flag; char *guard; } SpGraphSite;   /* deferred: sp_req_always_runs says no; is_autoload: the call stays a CallNode (au_out, sp_autoload_settle) */

/* one file of the graph, read and parsed before any file
   is flattened, and its sites, in the order its tree has them. */
struct SpGraphFile {
  char *text;
  size_t text_len;
  char *owned_path;       /* heap path for pre-parsed files (e.g. autoload), NULL otherwise */
  int read_tier;          /* SP_LIB_* tier used when text was prepared */
  SpSrcFile src;
  int read;               /* text and src are set */
  char *data_text;        /* synthetic BEGIN prelude when entry file reads DATA */
  SpSrcFile data_src;
  int has_data_src;
  int root;               /* its ProgramNode, once flattened */
  SpGraphSite *site; int nsite, sitecap;
  char **dirs; int ndirs; /* the directories the program had put on its load path when the file was first named */
  SpPreFileCtx pre;       /* pre-analysis constant-branch context for this file */
  int has_pre;
  int had_pre_fold;       /* 1 if a constant guard folded a branch during scan */
  int has_gvar_alias;     /* 1 if the file contains an `alias $new $old` node */
  int stmt_x2;            /* its edges' statements are numbered 2s + 1 (sp_au_place_sites) */
};

struct SpLoadGraph {
  char lib_dir[1024];     /* where plain requires look first (sp_lib_dir) */
  char **file; int nfile, filecap;
  char **found; int foundcap;               /* [file] the path it was first found at, before
                                               symlinks are resolved (sp_graph_read) */
  unsigned char *flags; int flagcap;        /* [file] SP_FILE_* */
  SpLoadEdge *edge; int nedge, edgecap;     /* the tree's sites */
  /* the files */
  SpGraphFile **gf; int gfcap;              /* [file], each where it was made: a
                                               parser is not moved once it has parsed */
  struct { int to; const char *rides; } *addon; int naddon, addoncap;   /* the file that a require of `rides` loads (sp_graph_addon_load) */
  int *boot; int nboot, bootcap;            /* the edges of the libraries loaded at the
                                               program's start (sp_graph_boot) */
  int *entered;                             /* [file] where it runs in load order (--dump-load-graph) */
  char **iroots; int niroots;               /* the roots from -I, which the load path starts with */
  SpPreFileCtx pre_inherit;                 /* top-level shadowing propagated to subsequent files */
  int has_pre_inherit;
  int pre_tightened;                        /* set if a newly read file tightened pre_inherit */
  int pre_gen;                              /* how many files did */
  int has_native_or_core;                   /* 1 if any require resolved to SP_LOAD_NATIVE or SP_LOAD_CORE */
};

static const char *sp_flat_required_path(char **owned) {
  *owned = NULL;
  if (g_flat_file <= 0) return NULL;
  if (g_flat_sites.g && g_flat_file < g_flat_sites.g->nfile)
    return g_flat_sites.g->file[g_flat_file];
  const char *rf = sp_file_table[g_flat_file];
  if (!rf) return NULL;
  *owned = sp_required_file_path(rf);
  return *owned;
}

/* The file `path`'s id, added the first time it is named: one file per
   canonical path, which keeps the path it was first named by too. */
static int sp_load_file(SpLoadGraph *g, const char *path) {
  char *canon = sp_canonical_path(path);
  for (int i = 0; i < g->nfile; i++) if (strcmp(g->file[i], canon) == 0) { free(canon); return i; }
  g->file = sp_grow_strs(g->file, g->nfile, &g->filecap, 16);
  g->found = sp_grow_strs(g->found, g->nfile, &g->foundcap, 16);
  g->file[g->nfile] = canon;
  g->found[g->nfile] = strdup(path);
  if (!g->found[g->nfile]) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  return g->nfile++;
}

/* Per-file flags in SpLoadGraph.flags[]. */
enum { SP_FILE_BUILTIN = 2,    /* a builtins/ file: its nodes are builtin ones */
       SP_FILE_TIER_SHIFT = 2,     /* bits 2..4: where `require` found it (SP_LIB_*) */
       SP_FILE_BOOT = 32 };        /* a boot library's file or a Ruby file it requires */
static unsigned char *sp_load_flags(SpLoadGraph *g, int id) {
  if (id >= g->flagcap) {
    int cap = g->flagcap ? g->flagcap : 16;
    while (cap <= id) cap *= 2;
    g->flags = realloc(g->flags, (size_t)cap);
    if (!g->flags) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    memset(g->flags + g->flagcap, 0, (size_t)(cap - g->flagcap));
    g->flagcap = cap;
  }
  return &g->flags[id];
}
static void sp_load_edge_free(SpLoadEdge *e) {
  free(e->name);
  for (int k = 0; k < e->nauto; k++) { free(e->autoload[k]); free(e->auto_path[k]); }
  free(e->autoload); free(e->auto_path); free(e->auto_file);
  free(e->cand); free(e->fileless);
  free(e->pat_pre); free(e->pat_suf);
}
static int sp_load_tier(SpLoadGraph *g, int id) { return (*sp_load_flags(g, id) >> SP_FILE_TIER_SHIFT) & 7; }
static void sp_load_set_tier(SpLoadGraph *g, int id, int tier) {
  if (id < 0) return;
  unsigned char *f = sp_load_flags(g, id);
  *f = (unsigned char)((*f & ~(7 << SP_FILE_TIER_SHIFT)) | (sp_tier_merge(sp_load_tier(g, id), tier) << SP_FILE_TIER_SHIFT));
}

static void sp_load_edge(SpLoadEdge **v, int *n, int *cap, int from, int line, int plain,
                         const char *name, int how, int to) {
  if (*n == *cap) {
    *cap = *cap ? *cap * 2 : 16;
    *v = realloc(*v, sizeof **v * (size_t)*cap);
    if (!*v) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  }
  SpLoadEdge e = { from, line, plain, strdup(name), how, to, -1, 0, -1 };
  if (!e.name) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  (*v)[(*n)++] = e;
}

static int sp_lib_is_native(const char *name);
static int sp_require_tolerated(const char *name);
static const char *sp_package_feature(const char *lib_name);

/* A regular file that can be read: a directory named `foo.rb` is not one,
   and the lookup goes on past it, as it did when it read each candidate. */
static int sp_lib_file(const char *path) {
  struct stat st;
  return stat(path, &st) == 0 && S_ISREG(st.st_mode) && sp_path_exists(path);
}

/* Where `require "<lib_name>"` (".rb" taken off) finds its file, in the
   order the plain pass looks: lib/, lib/ one level up, the `-I` roots,
   builtins/, packages/ and packages/ one level up, the ffi and fiddle
   packages only where their object is built. The tier that answers
   (SP_LIB_*, node_table.h), with the file in `out`; SP_LIB_NONE when no
   file does. */
/* Pre-installed package `pkg`'s file for `feature`
   (packages/<pkg>/<feature>.rb), beside lib/ or one level up, into out: 0
   when there is none */
static int sp_package_file(const char *lib_dir, const char *pkg, const char *feature, char *out, size_t n) {
  int base_len = (int)strlen(lib_dir);
  if (base_len >= 4 && strcmp(lib_dir + base_len - 4, "/lib") == 0) base_len -= 4;
  snprintf(out, n, "%.*s/packages/%s/%s.rb", base_len, lib_dir, pkg, feature);
  if (sp_lib_file(out)) return 1;
  snprintf(out, n, "%.*s/../packages/%s/%s.rb", base_len, lib_dir, pkg, feature);
  return sp_lib_file(out);
}

/* The compiler's own builtins/ file of the name `lib_name` ("builtins/<x>"), beside lib/ or one level up, into
   out: 0 when there is none */
static int sp_builtin_file(const char *lib_dir, const char *lib_name, char *out, size_t n) {
  if (strncmp(lib_name, "builtins/", 9) != 0) return 0;
  int base_len = (int)strlen(lib_dir);
  if (base_len >= 4 && strcmp(lib_dir + base_len - 4, "/lib") == 0) base_len -= 4;
  snprintf(out, n, "%.*s/%s.rb", base_len, lib_dir, lib_name);
  if (sp_lib_file(out)) return 1;
  snprintf(out, n, "%.*s/../%s.rb", base_len, lib_dir, lib_name);
  return sp_lib_file(out);
}
/* The tier of file `found`, which an `-I` root answered lib_name with: the root's, but the compiler's own
   builtins/ file keeps its own where the root is the compiler's directory */
static int sp_root_file_tier(const char *lib_dir, const char *lib_name, const char *found) {
  char own[1200];
  if (!sp_builtin_file(lib_dir, lib_name, own, sizeof own)) return SP_LIB_ROOT;
  char *a = sp_canonical_path(own), *b = sp_canonical_path(found);
  int same = a && b && strcmp(a, b) == 0;
  free(a); free(b);
  return same ? SP_LIB_BUILTIN : SP_LIB_ROOT;
}

static int sp_lib_lookup(const char *lib_dir, const char *lib_name, char *out, size_t n, int allow_ext) {
  snprintf(out, n, "%s/%s.rb", lib_dir, lib_name);
  if (sp_lib_file(out)) return SP_LIB_LIB;
  /* the compiler binary may live one level below the repo root (e.g.
     build/spinel with the stdlib at ../lib) */
  int exe_len = (int)strlen(lib_dir) - 4;   /* strip the trailing "/lib" */
  if (exe_len < 0) exe_len = 0;
  snprintf(out, n, "%.*s/../lib/%s.rb", exe_len, lib_dir, lib_name);
  if (sp_lib_file(out)) return SP_LIB_LIB;
  /* `-I <dir>` feature roots: <root>/X.rb, else <root>/X/<last>.rb. They
     come before the pre-installed packages, so a project's package of the
     same name as a bundled one is the one a require reaches (#7207). Every
     root is asked for X.rb before a generated extension loader X.so.rb. */
  const char *last = strrchr(lib_name, '/');
  last = last ? last + 1 : lib_name;
  for (int ri = 0; ri < sp_feature_roots_n; ri++) {
    snprintf(out, n, "%s/%s.rb", sp_feature_roots[ri], lib_name);
    if (sp_lib_file(out)) return sp_root_file_tier(lib_dir, lib_name, out);
  }
  if (allow_ext) {
    for (int ri = 0; ri < sp_feature_roots_n; ri++) {
      snprintf(out, n, "%s/%s.so.rb", sp_feature_roots[ri], lib_name);
      if (sp_lib_file(out)) return SP_LIB_ROOT;
    }
  }
  for (int ri = 0; ri < sp_feature_roots_n; ri++) {
    snprintf(out, n, "%s/%s/%s.rb", sp_feature_roots[ri], lib_name, last);
    if (sp_lib_file(out)) return SP_LIB_ROOT;
  }
  /* builtins/: the core methods written in Ruby, `require "builtins/<x>"`
     is <root>/builtins/<x>.rb */
  if (sp_builtin_file(lib_dir, lib_name, out, n)) return SP_LIB_BUILTIN;
  /* pre-installed packages (the carved-out stdlib), beside lib/: the package
     root is the require root, so `require "erb/util"` is
     packages/erb/erb/util.rb */
  const char *pkg = sp_package_feature(lib_name);
  if (!pkg) return SP_LIB_NONE;
  char first[256];
  const char *sl = strchr(pkg, '/');
  size_t fl = sl ? (size_t)(sl - pkg) : strlen(pkg);
  if (fl >= sizeof first) fl = sizeof first - 1;
  memcpy(first, pkg, fl);
  first[fl] = 0;
#if defined(_WIN32)
  /* a package Windows has no facility for (pty): none to find there */
  if (sp_w32_package_absent(first)) return SP_LIB_NONE;
#endif
  if (!sp_package_file(lib_dir, first, pkg, out, n)) return SP_LIB_NONE;
  /* the ffi package is glue over the system libffi and fiddle its native
     layer: without the built object the require stays the builtin DSL's */
  int ffi = strcmp(lib_name, "ffi") == 0, fiddle = strcmp(lib_name, "fiddle") == 0;
  if (ffi || fiddle) {
    char op[1200];
    snprintf(op, sizeof op, "%.*s%s", (int)(strlen(out) - strlen(ffi ? "ffi.rb" : "fiddle/fiddle.rb")), out,
             ffi ? "sp_ffi.o" : "ffi/sp_ffi.o");
    if (!sp_lib_file(op)) return SP_LIB_NONE;
  }
  return SP_LIB_PACKAGE;
}

/* What the compiler appends after a library file's own text, asked in
   the one place that reads the file, so no reader differs on its text. Only the compiler's own libraries
   (`tier` is SP_LIB_BUILTIN or SP_LIB_PACKAGE, as the require that found
   the file says) have any. `content` is the file's text and is consumed;
   `path` is the file as found: what a native Windows build answers
   differently for it, lib/win32/overlay/<the same path>
   (sp_win32_driver.c). */
static char *sp_lib_text_appended(char *content, size_t *lenp, const char *path, int tier) {
  if (!content || tier < SP_LIB_BUILTIN) return content;
#if defined(_WIN32)
  content = sp_w32_overlay(content, path);
  if (content) *lenp = strlen(content);
#else
  (void)lenp; (void)path;
#endif
  return content;
}

/* Is `arg` of a kind that names no path (a number, a Symbol, nil, true,
   false, an Array or a Hash)? Kernel#require raises TypeError for it, so a
   call that passes one is a method of the program's own that has the
   name. */
static int sp_req_not_path(const pm_node_t *arg) {
  switch (PM_NODE_TYPE(arg)) {
    case PM_INTEGER_NODE: case PM_FLOAT_NODE: case PM_SYMBOL_NODE: case PM_NIL_NODE: case PM_TRUE_NODE:
    case PM_FALSE_NODE: case PM_ARRAY_NODE: case PM_HASH_NODE: return 1;
    default: return 0;
  }
}

/* Is `n` a require the load model loads: `require` or `require_relative`,
   receiverless or on Kernel, with one argument that can name a path and no
   block? Or an autoload with two arguments and no block, receiverless or on
   self or a constant, the receivers that can be a module: on any other
   value it is a method of the program's own or a NoMethodError, which
   loads nothing. */
static int sp_load_call(const pm_call_node_t *n) {
  if (sp_pm_name_is(g_parser, n->name, "autoload")) {
    pm_node_type_t rt = n->receiver ? PM_NODE_TYPE(n->receiver) : PM_SELF_NODE;
    return !n->block && n->arguments && n->arguments->arguments.size == 2 &&
           PM_NODE_TYPE(n->arguments->arguments.nodes[1]) != PM_SPLAT_NODE &&
           (rt == PM_SELF_NODE || rt == PM_CONSTANT_READ_NODE || rt == PM_CONSTANT_PATH_NODE);
  }
  if (!sp_pm_name_is(g_parser, n->name, "require") && !sp_pm_name_is(g_parser, n->name, "require_relative"))
    return 0;
  if (n->receiver && (!sp_call_receiver_is_kernel(g_parser, n->receiver) ||
                      !n->call_operator_loc.start || *n->call_operator_loc.start != '.')) return 0;
  return !n->block && n->arguments && n->arguments->arguments.size == 1 &&
         PM_NODE_TYPE(n->arguments->arguments.nodes[0]) != PM_SPLAT_NODE &&
         !sp_req_not_path(n->arguments->arguments.nodes[0]);
}

/* Sites by file, then line (the plain ones were noted first). */
static int sp_load_edge_cmp(const void *x, const void *y) {
  const SpLoadEdge *a = x, *b = y;
  return a->from != b->from ? a->from - b->from : a->line - b->line;
}

static void sp_load_graph_dump(const SpLoadGraph *g) {
  static const char *const how[] = { "", "native", "core", "unresolved", "set" };
  /* the sites in an insertion-sorted copy, which keeps two sites of one
     line in the order they were noted (the edges' own order is what the
     load order's indices name) */
  SpLoadEdge *sorted = malloc(sizeof *sorted * (size_t)(g->nedge + 1));
  if (!sorted) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  if (g->nedge) memcpy(sorted, g->edge, sizeof *sorted * (size_t)g->nedge);
  for (int i = 1; i < g->nedge; i++)
    for (int j = i; j > 0 && sp_load_edge_cmp(&sorted[j - 1], &sorted[j]) > 0; j--) {
      SpLoadEdge t = sorted[j]; sorted[j] = sorted[j - 1]; sorted[j - 1] = t;
    }
  printf("load graph: %d files, %d sites\n", g->nfile, g->nedge);
  for (int i = 0; i < g->nfile; i++) printf("file %d %s\n", i, g->file[i]);
  for (int i = 0; i < g->nedge; i++) {
    const SpLoadEdge *e = &sorted[i];
    printf("site %d:%d %s \"%s\" -> ", e->from, e->line, e->plain ? "require" : "require_relative", e->name);
    if (e->how == SP_LOAD_FILE) printf("%d\n", e->to);
    else printf("%s\n", how[e->how]);
  }
  free(sorted);
}

static void sp_load_graph_free(SpLoadGraph *g) {
  for (int i = 0; i < g->gfcap; i++) {
    SpGraphFile *r = g->gf[i];
    if (!r) continue;
    if (r->read) { sp_src_file_free(&r->src); free(r->text); }
    free(r->owned_path);
    if (r->has_data_src) { sp_src_file_free(&r->data_src); free(r->data_text); }
    if (r->has_pre) sp_pre_ctx_free(&r->pre);
    for (int k = 0; k < r->nsite; k++) { free(r->site[k].au_self.name); free(r->site[k].au_name); free(r->site[k].au_stack); free(r->site[k].guard); }
    free(r->site);
    for (int k = 0; k < r->ndirs; k++) free(r->dirs[k]);
    free(r->dirs);
    free(r);
  }
  if (g->has_pre_inherit) sp_pre_ctx_free(&g->pre_inherit);
  free(g->gf); free(g->boot); free(g->addon); free(g->entered);
  for (int i = 0; i < g->niroots; i++) free(g->iroots[i]);
  free(g->iroots);
  for (int i = 0; i < g->nfile; i++) { free(g->file[i]); free(g->found[i]); }
  for (int i = 0; i < g->nedge; i++) {
    sp_load_edge_free(&g->edge[i]);
  }
  free(g->file); free(g->found); free(g->flags); free(g->edge);
}

/* A `require "X"` whose X has no bundled lib/X.rb may still be provided
   natively by the Spinel runtime/codegen (e.g. the JSON module). Such a
   require is a harmless no-op and must not warn. Bundled .rb libs (set,
   stringio, strscan, erb, ...) are resolved by file existence and never
   reach the not-found branch, so they don't belong here -- only the
   C-native modules that map to a stdlib require name do. */
static int sp_lib_is_native(const char *name) {
  /* "json" moved to packages/json (a native binding, resolved by file) */
  static const char *const natives[] = { "io/console", "monitor", "time", "socket", "ostruct", NULL };
  for (int i = 0; natives[i]; i++) {
    if (strcmp(name, natives[i]) == 0) return 1;
  }
  return 0;
}

/* A `require "X"` for a capability Spinel provides as core, without a bundled
   file -- Thread/Mutex/Queue, Enumerator, Fiber. Modern CRuby treats these as
   no-ops (the feature is already loaded), so the strict-require tolerates them
   rather than failing with "cannot load such file". */
static int sp_require_tolerated(const char *name) {
  /* "ffi", where the bundled package is not built (no libffi): the builtin
     FFI DSL accepts the ffi gem's spellings (attach_function/callback,
     :string/:pointer/... types, extend FFI::Library as a no-op).
     "rational" / "complex": both classes are built in, so the require has
     nothing to load and nothing to warn about -- CRuby satisfies them
     silently for the same reason (#3455).
     "rbconfig" / "rubygems": the parser boot-loads builtins/rbconfig.rb and
     builtins/gem.rb for a program that names RbConfig or Gem, and CRuby has
     both loaded before the program starts, so the require answers false.
     Refused under --strict-require, they broke every spin build using the
     bundled optparse, which requires rbconfig (#9441). ("gem" is no library
     in CRuby either: its require stays a LoadError there.) */
  static const char *const tolerated[] = { "thread", "enumerator", "fiber", "ffi",
                                           "rational", "complex", "io/wait",
                                           "rbconfig", "rubygems", NULL };
  for (int i = 0; tolerated[i]; i++) {
    if (strcmp(name, tolerated[i]) == 0) return 1;
  }
  return 0;
}

/* The name a plain require looks up under packages/, or NULL to skip the
   lookup. packages/time/time.rb is CRuby's time.rb, for Time.parse and
   Time.strptime: a plain `require "time"` stays the runtime's, whose
   formatters and strict parsers are C, so a program that does not parse
   keeps the C it had (#9946). The file is reached only through
   SP_TIME_PARSERS_FEATURE, the internal feature key used to load it as an
   add-on when Time.parse / Time.strptime is named (`require "time"` itself
   stays native unless the add-on rides on it). */
#define SP_TIME_PARSERS_FEATURE "spinel/time_parsers"
static const char *sp_package_feature(const char *lib_name) {
  if (strcmp(lib_name, "time") == 0) return NULL;
  if (strcmp(lib_name, SP_TIME_PARSERS_FEATURE) == 0) return "time";
  return lib_name;
}

/* ---- Plain require resolution ---- */
static void sp_lib_dir(const char *exe_path, char *lib_dir, size_t lib_dir_n);
/* ---- builtins/: pre-generated boot entry names and container method names ----
   Generated from builtins/ and src/package_facts.inc by tools/gen_boot_tables.rb
   so compiling a program does not speculatively read and parse ~20 library files. */
#include "boot_tables.inc"

/* ---- builtins/: the core methods written in Ruby ----
   The names builtins/enumerable.rb defines: the analyzer rewrites a call to
   one of them on an Enumerable receiver into a call of the top-level
   function the definition becomes (desugar_builtins). Stored as a heap copy
   so analyze_desugar.c can append user-defined Enumerable methods. */
char **sp_builtin_enum_names = NULL;
int sp_builtin_enum_names_n = 0;

/* ---- builtins/: the other containers (Integer, Float, Comparable, Monitor) ----
   Same load-if-mentioned idea as enumerable.rb above, generalized to a
   small table so a new container is one more row here plus its own file
   under builtins/ and its own desugar container/prefix in
   analyze_desugar.c (desugar_builtin_scalar_defs / _calls). Two
   differences from enumerable.rb, both because these are optional and
   younger: (1) a missing file is not an error -- a container with no
   builtins/<name>.rb yet simply is not loaded, whereas enumerable.rb's
   absence is a broken toolchain; (2) each file is loaded independently in
   the load graph, so a program using only Integer names never parses
   float.rb or comparable.rb at all. SPINEL_NO_BUILTINS gates all of them. */
typedef struct {
  const char *file;   /* "builtins/integer.rb" */
  const char *req;    /* the require name: "builtins/integer" */
  const char *const *gen_names;
  int gen_names_n;
  const char *const *names;
  int names_n;
  int scanned;         /* the file presence check was attempted */
} SpBuiltinExtra;

static SpBuiltinExtra sp_builtin_extras[] = {
  { "builtins/integer.rb", "builtins/integer", sp_gen_builtin_defs_integer, SP_GEN_BUILTIN_DEFS_INTEGER_N, NULL, 0, 0 },
  { "builtins/float.rb", "builtins/float", sp_gen_builtin_defs_float, SP_GEN_BUILTIN_DEFS_FLOAT_N, NULL, 0, 0 },
  { "builtins/comparable.rb", "builtins/comparable", sp_gen_builtin_defs_comparable, SP_GEN_BUILTIN_DEFS_COMPARABLE_N, NULL, 0, 0 },
  { "builtins/monitor.rb", "builtins/monitor", sp_gen_builtin_defs_monitor, SP_GEN_BUILTIN_DEFS_MONITOR_N, NULL, 0, 0 },
};
#define SP_BUILTIN_EXTRA_N ((int)(sizeof(sp_builtin_extras) / sizeof(sp_builtin_extras[0])))

/* Accessors for analyze_desugar.c (desugar_builtin_scalar_defs/_calls):
   sp_builtin_extras is static to this file, and its `names` arrays are
   populated lazily when boot libraries are scanned, which by the time
   analysis runs has already happened for every extra a program's source
   could have mentioned. Container indices match SP_BUILTIN_EXTRA_N's table
   order: 0 = Integer, 1 = Float, 2 = Comparable, 3 = Monitor. */
int sp_builtin_extra_names_n(int idx) {
  return (idx >= 0 && idx < SP_BUILTIN_EXTRA_N) ? sp_builtin_extras[idx].names_n : 0;
}
int sp_builtin_extra_name_index(int idx, const char *name) {
  if (!name || idx < 0 || idx >= SP_BUILTIN_EXTRA_N) return -1;
  for (int i = 0; i < sp_builtin_extras[idx].names_n; i++)
    if (strcmp(sp_builtin_extras[idx].names[i], name) == 0) return i;
  return -1;
}

/* The file a bare command name runs, found on PATH as the shell finds it:
   where the system names no executable path of the process (OpenBSD has no
   /proc), a compiler run from PATH has only that name in argv[0]. */
int sp_path_lookup(const char *name, char *out, size_t outsz) {
  const char *path = getenv("PATH");
  if (!name || strchr(name, '/') || !path) return 0;
  for (;;) {
    const char *end = strchr(path, ':');
    size_t len = end ? (size_t)(end - path) : strlen(path);
    struct stat st;
    /* (an empty entry is the current directory; a candidate must be a
       regular executable file) */
    int n = len ? snprintf(out, outsz, "%.*s/%s", (int)len, path, name) : snprintf(out, outsz, "./%s", name);
    if (n > 0 && n < (int)outsz && stat(out, &st) == 0 && S_ISREG(st.st_mode) && access(out, X_OK) == 0)
      return 1;
    if (!end) break;
    path = end + 1;
  }
  return 0;
}

/* lib/ relative to this executable, resolving symlinks the same way the
   compiler locates its runtime (#1663): an installed tree runs through the
   /usr/local/bin/spinel symlink, and dirname(argv0) would point the
   bundled-gem lookup at bin/. */
static void sp_lib_dir(const char *exe_path, char *lib_dir, size_t lib_dir_n) {
  char self[1024];
  self[0] = '\0';
#if defined(__APPLE__)
  uint32_t bsz = (uint32_t)sizeof self;
  if (_NSGetExecutablePath(self, &bsz) != 0) self[0] = '\0';
  if (self[0]) {
    char rp[1024];
    if (realpath(self, rp)) snprintf(self, sizeof self, "%s", rp);
  }
#else
  ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
  if (n > 0) self[n] = '\0'; else self[0] = '\0';
#endif
  if (!self[0]) {
    char rp[PATH_MAX], found[1024];
    if (sp_path_lookup(exe_path, found, sizeof found)) exe_path = found;
    if (exe_path && realpath(exe_path, rp)) snprintf(self, sizeof self, "%s", rp);
    else snprintf(self, sizeof self, "%s", exe_path ? exe_path : ".");
  }
  char *slash = strrchr(self, '/');
  if (slash) *slash = '\0';
  snprintf(lib_dir, lib_dir_n, "%s/lib", slash ? self : ".");
}

/* ---- Main ---- */

/* Parse `source_file` into a new node table. `argv0` is the invoking
   program path (used to locate the stdlib for plain `require`s). Returns
   the table, or NULL on a read or parse error. This is the library copy
   (the in-process lib API; no standalone CLI main). */
/* What a require of file `from` of graph `g` loads -- `method` of `path` (NULL
   for an expression computed when it runs), on `line` -- recorded as an edge
   of the graph, whose index it answers: a file of the graph (added the first
   time), the runtime's native stand-in, a core no-op, nothing (warned at
   compile time, LoadError when it runs), or a path computed when it runs. */
/* What a require_relative of `path` in file `from` names: the path from the
   file's own directory, as CRuby expands it (before any ".rb"). */
static void sp_load_rel_path(const SpLoadGraph *g, int from, const char *path, char *out, size_t cap) {
  char *dir = strdup(g->file[from]), *sl = dir ? strrchr(dir, '/') : NULL;
  if (!dir) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  if (sl) *sl = 0;
  snprintf(out, cap, path[0] == '/' ? "%s%s" : "%s/%s", path[0] == '/' ? "" : dir, path);
  free(dir);
  sp_normalize_dots(out);
}

static void sp_graph_inherit(SpLoadGraph *g, int f);

/* The program's file a require of `path` (relative to the file when `rel`)
   from file `from` names, in found[cap]: 1 when there is one, its tier in
   *tier (0 for a relative one). */
static int sp_load_find(SpLoadGraph *g, int from, int rel, const char *path, char *found, size_t cap, int *tier) {
  *tier = 0;
  if (rel) {
    sp_load_rel_path(g, from, path, found, cap);
    size_t fl = strlen(found);
    if (cap >= 4 && fl < cap - 4 && (fl < 3 || strcmp(found + fl - 3, ".rb") != 0)) memcpy(found + fl, ".rb", 4);
    return sp_lib_file(found);
  }
  char lib_name[256];
  snprintf(lib_name, sizeof lib_name, "%s", path);
  size_t ln = strlen(lib_name);
  int ruby_only = ln > 3 && strcmp(lib_name + ln - 3, ".rb") == 0;
  if (ruby_only) lib_name[ln - 3] = '\0';
  return (*tier = sp_lib_lookup(g->lib_dir, lib_name, found, cap, !ruby_only)) != 0;
}

/* What a require of `path` (relative to the file when `rel`) from file
   `from` names: SP_LOAD_*, the target file in `to` for SP_LOAD_FILE (-1
   otherwise). The features it enables are noted. */
static int sp_load_target(SpLoadGraph *g, int from, int rel, const char *path, int *to) {
  int tier;
  char found[1024];
  int how = sp_load_find(g, from, rel, path, found, sizeof found, &tier) ? SP_LOAD_FILE : SP_LOAD_NONE;
  if (!rel) {
    char lib_name[256];
    snprintf(lib_name, sizeof lib_name, "%s", path);
    size_t ln = strlen(lib_name);
    if (ln > 3 && strcmp(lib_name + ln - 3, ".rb") == 0) lib_name[ln - 3] = '\0';
    if (how == SP_LOAD_NONE && sp_lib_is_native(lib_name)) how = SP_LOAD_NATIVE;
    else if (how == SP_LOAD_NONE && sp_require_tolerated(lib_name)) {
      how = SP_LOAD_CORE;
      /* `require "ffi"` with the package's object unbuilt (no libffi when
         spinel was built, or a probe that could not run): the builtin DSL
         answers the gem's declarations, without the gem's FFI::Pointer
         methods, and a NULL :pointer is nil. Said once, so a program that
         then calls `null?` on one knows why the method is missing (#12868). */
      static int said_ffi;
      if (!said_ffi && strcmp(lib_name, "ffi") == 0) {
        said_ffi = 1;
        fprintf(stderr, "spinel: note: require \"ffi\": packages/ffi/sp_ffi.o is not built, so the builtin FFI DSL "
                        "answers the declarations (no FFI::Pointer methods; a NULL :pointer is nil)\n");
      }
    }
    /* the features a require enables (strict require) */
    if (how == SP_LOAD_FILE || how == SP_LOAD_NATIVE) sp_feature_mark(lib_name);
    if (how == SP_LOAD_NATIVE || how == SP_LOAD_CORE) g->has_native_or_core = 1;
  }
  int known = g->nfile;
  *to = how == SP_LOAD_FILE ? sp_load_file(g, found) : -1;
  if (*to >= known) sp_graph_inherit(g, *to);
  if (tier == SP_LIB_BUILTIN) *sp_load_flags(g, *to) |= SP_FILE_BUILTIN;
  sp_load_set_tier(g, *to, tier);
  /* a boot library's own Ruby files load with it */
  if (how == SP_LOAD_FILE && (*sp_load_flags(g, from) & SP_FILE_BOOT))
    *sp_load_flags(g, *to) |= SP_FILE_BOOT;
  return how;
}

/* `force_rel`: the path is the file's directory's (a path built on `__dir__`),
   whichever the call. */
static int sp_load_resolve(SpLoadGraph *g, int from, const char *method, const char *path, int line, int force_rel) {
  int rel = force_rel || (method && strcmp(method, "require_relative") == 0), to = -1;
  /* (an absolute path is the file it names, not a feature: no directory of
     the load path goes before it) */
  int how = sp_load_target(g, from, rel || path[0] == '/', path, &to);
  sp_load_edge(&g->edge, &g->nedge, &g->edgecap, from, line, !rel, path, how, to);
  return g->nedge - 1;
}

/* ---- What the program names, read from the trees (graph mode) ----
 *
 * The libraries CRuby has loaded before a program runs -- builtins/, Set,
 * IO::Buffer (answer 6 of #9898) -- and the add-ons a require makes
 * available (CRuby's time.rb for `require "time"`) load when the program's
 * trees name something they define: one rule, a reachability test on names,
 * asked to a fixpoint because a loaded library's own names count. It is the
 * coarse filter: what a loaded library's methods cost is the analysis's
 * per-method reachability, the fine one. The names, tagged:
 *   m:  a method name: a call, a Symbol (`:name`, a `%i[]` word, not a hash
 *       key's `name:`), a String or Symbol a method-name reflection is
 *       given (`send("tally")`), and the def a `super` is in
 *   c:  a constant: each one read, a path whole (`IO::Buffer`) and a
 *       top-level `::X`; a `class X` nested in another names no top-level X
 *   l:  a compiler-private helper (`__sp_popen`), which only a lowering
 *       reaches: the shape rows (LowerRow) a call matches
 *   s:  a String literal that reads as a name, and dyn: the program has a
 *       method-name reflection or a const_get of a computed name. Where it
 *       does, the literals count as names, the bound the analysis puts on
 *       such a call (cf_collect_dyn): a name built at run time is not seen.
 * A String an `eval` family call is given is read as the code it is, an
 * interpolation in it as a name. */
typedef struct { char **v; int n, cap, sorted; } SpNames;

static void sp_names_add(SpNames *s, const char *tag, const char *b, size_t blen) {
  if (s->n == s->cap) {
    s->cap = s->cap ? s->cap * 2 : 256;
    s->v = realloc(s->v, sizeof *s->v * (size_t)s->cap);
    if (!s->v) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  }
  size_t tl = strlen(tag);
  char *k = malloc(tl + blen + 1);
  if (!k) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  memcpy(k, tag, tl); memcpy(k + tl, b, blen); k[tl + blen] = '\0';
  s->v[s->n++] = k;
  s->sorted = 0;
}

static int sp_names_cmp(const void *x, const void *y) {
  return strcmp(*(char *const *)x, *(char *const *)y);
}

/* (sorted once per batch of adds, a name kept once) */
static int sp_names_has(SpNames *s, const char *key) {
  if (!s->sorted) {
    qsort(s->v, (size_t)s->n, sizeof *s->v, sp_names_cmp);
    int k = 0;
    for (int i = 0; i < s->n; i++) {
      if (k && strcmp(s->v[k - 1], s->v[i]) == 0) { free(s->v[i]); continue; }
      s->v[k++] = s->v[i];
    }
    s->n = k;
    s->sorted = 1;
  }
  return bsearch(&key, s->v, (size_t)s->n, sizeof *s->v, sp_names_cmp) != NULL;
}

static void sp_names_free(SpNames *s) {
  for (int i = 0; i < s->n; i++) free(s->v[i]);
  free(s->v);
  memset(s, 0, sizeof *s);
}

/* `name` (len bytes) under the tag a lowering's target takes: a constant's
   for a capitalized one (Set), a helper's for a `__` one, else a method's */
static const char *sp_names_target_tag(const char *name) {
  if (name[0] >= 'A' && name[0] <= 'Z') return "c:";
  return name[0] == '_' && name[1] == '_' ? "l:" : "m:";
}

enum {
  SP_NAME_SEEN_M = 1u << 0,          /* "m:<cid>" emitted */
  SP_NAME_SEEN_C = 1u << 1,          /* "c:<cid>" emitted */
  SP_NAME_SEEN_U = 1u << 2,          /* "u:<cid>" emitted */
  SP_NAME_CALL_PLAIN = 1u << 3       /* call name has no lowering/reflection/eval hook */
};

typedef struct {
  SpNames *s;
  const pm_parser_t *p;
  int nested;                 /* inside a class or module body */
  pm_constant_id_t def;       /* the def the walk is in, 0 outside one */
  const pm_node_t *defined;   /* the operand of the defined? the walk is at: it does not run */
  const SpPreFileCtx *pre;    /* skip provably dead constant-guard branches */
  int in_pattern;             /* inside a pattern-matching InNode */
  int in_bo;                  /* inside a BasicObject subclass */
  int *has_gvar_alias;        /* set to 1 if any live AliasGlobalVariableNode is seen */
  int *had_pre_fold;          /* set to 1 if any constant guard folded a branch */
  unsigned char *seen_cid;    /* [1..seen_cap-1] per-file SP_NAME_* bitmask by constant id */
  size_t seen_cap;
  uint64_t seen_rows;         /* lower_row_at(i) targets already emitted (i < 64) */
  int seen_dyn;               /* "dyn" already emitted */
} SpNamesWalk;

static void sp_names_const(SpNamesWalk *w, const char *tag, pm_constant_id_t id) {
  unsigned char bit = tag[0] == 'm' ? SP_NAME_SEEN_M
                    : tag[0] == 'c' ? SP_NAME_SEEN_C
                    : tag[0] == 'u' ? SP_NAME_SEEN_U : 0;
  if (bit && w->seen_cid && (size_t)id < w->seen_cap) {
    if (w->seen_cid[id] & bit) return;
    w->seen_cid[id] |= bit;
  }
  const pm_constant_t *c = sp_pm_constant(w->p, id);
  sp_names_add(w->s, tag, (const char *)c->start, c->length);
}

static void sp_names_dyn(SpNamesWalk *w) {
  if (w->seen_dyn) return;
  w->seen_dyn = 1;
  sp_names_add(w->s, "dyn", "", 0);
}

/* `A::B::C` written into buf (cap bytes) from its constants, 0 when a part
   is not a constant (`x::C`) or it does not fit */
static int sp_names_path(const pm_parser_t *p, const pm_node_t *n, char *buf, size_t cap) {
  if (!n || cap < 2) return 0;
  pm_constant_id_t id;
  size_t at = 0;
  if (PM_NODE_TYPE(n) == PM_CONSTANT_READ_NODE) id = ((const pm_constant_read_node_t *)n)->name;
  else if (PM_NODE_TYPE(n) == PM_CONSTANT_PATH_NODE) {
    const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)n;
    id = cp->name;
    if (cp->parent) {
      if (!sp_names_path(p, cp->parent, buf, cap)) return 0;
      at = strlen(buf);
      if (at + 2 >= cap) return 0;
      buf[at++] = ':'; buf[at++] = ':';
    }
  }
  else return 0;
  const pm_constant_t *c = sp_pm_constant(p, id);
  if (at + c->length + 1 > cap) return 0;
  memcpy(buf + at, c->start, c->length);
  buf[at + c->length] = '\0';
  return 1;
}

/* Does `n` hold a `break` that leaves the block it sits in, rather than a
   loop or a block nested inside it? (vp_first_jump's VJ_BREAK, of a parsed
   body: a for's index and collection are outside its body) */
static bool sp_pm_breaks_visit(const pm_node_t *n, void *data) {
  switch (PM_NODE_TYPE(n)) {
    case PM_BREAK_NODE: *(int *)data = 1; return false;
    case PM_FOR_NODE: {
      const pm_for_node_t *f = (const pm_for_node_t *)n;
      pm_visit_node(f->index, sp_pm_breaks_visit, data);
      if (!*(int *)data) pm_visit_node(f->collection, sp_pm_breaks_visit, data);
      return false;
    }
    case PM_WHILE_NODE: case PM_UNTIL_NODE: case PM_BLOCK_NODE: case PM_LAMBDA_NODE:
    case PM_DEF_NODE: case PM_CLASS_NODE: case PM_MODULE_NODE: case PM_SINGLETON_CLASS_NODE: return false;
    default: return !*(int *)data;
  }
}
/* ...or a `return` that leaves the method around it, from a loop or a block in it too? (its VJ_RETURN under
   VJ_BLOCKS_AS_PROCS) */
static bool sp_pm_returns_visit(const pm_node_t *n, void *data) {
  switch (PM_NODE_TYPE(n)) {
    case PM_RETURN_NODE: *(int *)data = 1; return false;
    case PM_LAMBDA_NODE: case PM_DEF_NODE: case PM_CLASS_NODE: case PM_MODULE_NODE:
    case PM_SINGLETON_CLASS_NODE: return false;
    default: return !*(int *)data;
  }
}
static int sp_pm_block_breaks(const pm_node_t *body) {
  int hit = 0;
  if (body) pm_visit_node(body, sp_pm_breaks_visit, &hit);
  if (body && !hit) pm_visit_node(body, sp_pm_returns_visit, &hit);
  return hit;
}

/* Whether call `c` passes lo..hi arguments of the kinds `flags` allows and
   has the block and the receiver they ask for (lower_row_nt's test, of a
   parsed call) */
static int sp_pm_args_fit(const pm_call_node_t *c, int lo, int hi, unsigned flags, int drop) {
  const pm_node_list_t *args = c->arguments ? &c->arguments->arguments : NULL;
  int an = (args ? (int)args->size : 0) - drop;
  if (an < lo || (hi >= 0 && an > hi)) return 0;
  const pm_node_t *blk = c->block;
  if ((flags & LR_NO_BLOCK) && blk) return 0;
  if ((flags & LR_BLOCK) && !blk) return 0;
  /* a `&:name` flatten makes a block of is a literal block, one that never breaks */
  const char *sym;
  int made = blk && sp_sym_proc_name(blk, &sym) > 0;
  if ((flags & LR_BLOCK_LITERAL) && !made && (!blk || PM_NODE_TYPE(blk) != PM_BLOCK_NODE)) return 0;
  if ((flags & LR_BREAKS) && (!blk || PM_NODE_TYPE(blk) != PM_BLOCK_NODE)) return 0;
  if ((flags & LR_HAS_RECV) && !c->receiver) return 0;
  if ((flags & LR_NO_ARGS) && an > 0) return 0;
  int kwh = an >= 2 && PM_NODE_TYPE(args->nodes[an - 1]) == PM_HASH_NODE;
  for (int i = 0; i < an; i++) {
    pm_node_type_t k = PM_NODE_TYPE(args->nodes[i]);
    if (k == PM_KEYWORD_HASH_NODE) kwh = 1;
    if ((flags & (LR_NO_SPLAT | LR_PLAIN_ARGS)) && k == PM_SPLAT_NODE) return 0;
    if ((flags & LR_SPLATS) && k != PM_SPLAT_NODE) return 0;
    if ((flags & LR_PLAIN_ARGS) && (k == PM_KEYWORD_HASH_NODE || k == PM_BLOCK_ARGUMENT_NODE)) return 0;
  }
  if ((flags & LR_KWHASH) && !kwh) return 0;
  if ((flags & LR_BREAKS) && !sp_pm_block_breaks(((const pm_block_node_t *)blk)->body)) return 0;
  return 1;
}

/* Does call `c` (named `name`, parsed by `p`) have the shape of lowering row
   `r`? lower_row_nt's question, of a parsed call: the graph decides its
   libraries before flattening. SPINEL_LOWER_ROWS_CHECK holds the two to
   one answer (sp_lower_rows_note, lower_rows_check). */
static int sp_pm_row_shape(const pm_parser_t *p, const pm_call_node_t *c, const char *name, const LowerRow *r, int drop) {
  if (strcmp(name, r->name) != 0) return 0;
  const pm_node_t *recv = c->receiver;
  if (r->recv == LR_RECV_NONE && recv) return 0;
  if (r->recv == LR_RECV_SOME && !recv) return 0;
  if (r->recv == LR_RECV_CONST && !sp_pm_const_is(p, recv, r->recv_name)) return 0;
  if (r->recv == LR_RECV_CALL) {
    if (!recv || PM_NODE_TYPE(recv) != PM_CALL_NODE) return 0;
    const pm_call_node_t *rc = (const pm_call_node_t *)recv;
    if (!sp_pm_name_is(p, rc->name, r->recv_name)) return 0;
    if (r->recv_const && !sp_pm_const_is(p, rc->receiver, r->recv_const)) return 0;
    if (!sp_pm_args_fit(rc, r->rargc_min, r->rargc_max, r->rflags, 0)) return 0;
  }
  if (r->recv_calls && recv && PM_NODE_TYPE(recv) == PM_CALL_NODE && !((const pm_call_node_t *)recv)->block) {
    int k = 0;
    while (r->recv_calls[k] && !sp_pm_name_is(p, ((const pm_call_node_t *)recv)->name, r->recv_calls[k])) k++;
    if (!r->recv_calls[k]) return 0;
  }
  return sp_pm_args_fit(c, r->argc_min, r->argc_max, r->flags, drop);
}

/* Does call `c` end in `**` operands that may all pass nothing (an empty
   operand)? Then the analysis splits it into the call with them and the call
   without (split_kwsplat_calls in analyze_splat.c, whose rule this one repeats:
   not the operand of `defined?` (`defined`, the node the walk is at, or
   NULL where it is not known: that call is never split, so the shape this
   notes for it is never looked for), no splat beside the `**` but a lone
   one of a local after a send's method name, beside operands that run no
   code, no pair-only
   hash literal among the operands, which is never empty); the one without
   takes the rows of its own shape. */
static int sp_pm_kwsplat_may_drop(const pm_call_node_t *c, const pm_node_t *defined) {
  const pm_node_list_t *args = c->arguments ? &c->arguments->arguments : NULL;
  if (!args || !args->size || PM_NODE_TYPE(args->nodes[args->size - 1]) != PM_KEYWORD_HASH_NODE ||
      (const pm_node_t *)c == defined)
    return 0;
  const pm_node_list_t *el = &((const pm_keyword_hash_node_t *)args->nodes[args->size - 1])->elements;
  int drop = 1, nsplat = 0, lvar_splat = 1;
  for (size_t k = 0; k < args->size - 1; k++) {
    pm_node_type_t t = PM_NODE_TYPE(args->nodes[k]);
    if (t == PM_FORWARDING_ARGUMENTS_NODE) drop = 0;
    if (t == PM_SPLAT_NODE) {
      const pm_node_t *x = ((const pm_splat_node_t *)args->nodes[k])->expression;
      nsplat++;
      if (!x || PM_NODE_TYPE(x) != PM_LOCAL_VARIABLE_READ_NODE) lvar_splat = 0;
    }
  }
  /* (a lone splat of a local after a send's method name is split too
     where the `**` operands and the `&` operand run no code) */
  if (nsplat > 0) {
    if (nsplat > 1 || !lvar_splat || PM_NODE_TYPE(args->nodes[0]) == PM_SPLAT_NODE ||
        !(sp_pm_name_is(g_parser, c->name, "__send__") || sp_pm_name_is(g_parser, c->name, "send") ||
          sp_pm_name_is(g_parser, c->name, "public_send")))
      drop = 0;
    const pm_node_t *bk = c->block;
    if (bk && PM_NODE_TYPE(bk) != PM_BLOCK_NODE) {
      const pm_node_t *bx = PM_NODE_TYPE(bk) == PM_BLOCK_ARGUMENT_NODE
                            ? ((const pm_block_argument_node_t *)bk)->expression : NULL;
      if (PM_NODE_TYPE(bk) != PM_BLOCK_ARGUMENT_NODE ||
          (bx && PM_NODE_TYPE(bx) != PM_LOCAL_VARIABLE_READ_NODE && PM_NODE_TYPE(bx) != PM_SYMBOL_NODE))
        drop = 0;
    }
    for (size_t k = 0; k < el->size; k++) {
      const pm_node_t *v = PM_NODE_TYPE(el->nodes[k]) == PM_ASSOC_SPLAT_NODE
                           ? ((const pm_assoc_splat_node_t *)el->nodes[k])->value : NULL;
      if (!v || !(PM_NODE_TYPE(v) == PM_LOCAL_VARIABLE_READ_NODE || PM_NODE_TYPE(v) == PM_NIL_NODE ||
                  (PM_NODE_TYPE(v) == PM_HASH_NODE && ((const pm_hash_node_t *)v)->elements.size == 0)))
        drop = 0;
    }
  }
  for (size_t k = 0; k < el->size; k++) {
    if (PM_NODE_TYPE(el->nodes[k]) != PM_ASSOC_SPLAT_NODE) { drop = 0; continue; }
    const pm_node_t *v = ((const pm_assoc_splat_node_t *)el->nodes[k])->value;
    if (!v || PM_NODE_TYPE(v) != PM_HASH_NODE) continue;
    const pm_node_list_t *he = &((const pm_hash_node_t *)v)->elements;
    int has_splat = 0;
    for (size_t q = 0; q < he->size; q++) if (PM_NODE_TYPE(he->nodes[q]) == PM_ASSOC_SPLAT_NODE) has_splat = 1;
    if (he->size && !has_splat) drop = 0;
  }
  return drop;
}

/* The lowerings call `c` has the shape of (builtin_names.c's rows): each
   names the method or constant it lowers to. Returns 1 if any row has
   r->name == name (even if this call's shape does not fit), 0 otherwise. */
static int sp_names_lowerings(SpNamesWalk *w, const pm_call_node_t *c, const char *name) {
  const LowerRow *r;
  int drop = -1, any = 0;
  for (int i = 0; (r = lower_row_at(i)) != NULL; i++) {
    if (strcmp(name, r->name) != 0) continue;
    any = 1;
    if (i < 64 && (w->seen_rows & (1ULL << i))) continue;
    if (drop < 0) drop = sp_pm_kwsplat_may_drop(c, w->defined);
    /* (by its shape alone: a file read later may require the library the row asks for, so sp_graph_boot decides) */
    /* (`t.index(*a, &b)` is split by the list's length, an empty one the block's form: enum_block_alone) */
    int alone = r->family == LR_INDEX_BLOCK && c->block && c->arguments && c->arguments->arguments.size == 1 &&
                PM_NODE_TYPE(c->arguments->arguments.nodes[0]) == PM_SPLAT_NODE;
    if (alone || sp_pm_row_shape(w->p, c, name, r, 0) || (drop && sp_pm_row_shape(w->p, c, name, r, 1))) {
      if (i < 64) w->seen_rows |= 1ULL << i;
      sp_names_add(w->s, sp_names_target_tag(r->target), r->target, strlen(r->target));
    }
  }
  return any;
}

/* SPINEL_LOWER_ROWS_CHECK: each call flattened in graph mode notes the
   lowering rows its parse has the shape of (sp_pm_row_fits), a mask of
   row indices (`lr_rows`); the analysis's lower_rows_check compares it
   with the rows the node it became matches (lower_row_nt). A call that may
   be split on its `**` operands (sp_pm_kwsplat_may_drop) notes the rows of
   the call without them too (`lr_rows_drop`), which split_kwsplat_calls
   hands to the call it builds, so both shapes are checked. Only the first
   row of a family is compared: the names the graph loads for a call are a
   superset of the rows' targets by construction (sp_names_add), and extra
   names are not this check's business. */
static int sp_pm_row_fits(const pm_parser_t *p, const pm_call_node_t *c, const char *name, const LowerRow *r, int drop) {
  return lower_row_loaded(r) && sp_pm_row_shape(p, c, name, r, drop);
}
static int g_lower_rows_check = -1;
static void sp_lower_rows_note(const pm_node_t *node, int id) {
  if (g_lower_rows_check < 0) g_lower_rows_check = getenv("SPINEL_LOWER_ROWS_CHECK") != NULL;
  if (!g_lower_rows_check || !node || PM_NODE_TYPE(node) != PM_CALL_NODE || id < 0) return;
  const pm_call_node_t *c = (const pm_call_node_t *)node;
  const pm_constant_t *nm = sp_pm_constant(g_parser, c->name);
  char name[64];
  snprintf(name, sizeof name, "%.*s", (int)nm->length, (const char *)nm->start);
  long long mask = 0, dmask = 0;
  const LowerRow *r;
  int drop = sp_pm_kwsplat_may_drop(c, NULL);
  for (int i = 0; i < LOWER_ROWS_MASK_BITS && (r = lower_row_at(i)) != NULL; i++) {
    if (sp_pm_row_fits(g_parser, c, name, r, 0)) mask |= 1LL << i;
    if (drop && sp_pm_row_fits(g_parser, c, name, r, 1)) dmask |= 1LL << i;
  }
  emit_int(id, "lr_rows", mask);
  if (drop) emit_int(id, "lr_rows_drop", dmask);
}

/* Method name `b` given as a value (a Symbol, a String a reflection is
   given): a row that asks only the name and a receiver (an Enumerable
   alias, to_set) is reached by it as by a call, whatever arguments the
   call is given (a superset only loads more); an Enumerator's with_object
   too, which a send or a Method's call may give its memo */
static void sp_names_method(SpNames *s, const uint8_t *b, size_t n) {
  sp_names_add(s, "m:", (const char *)b, n);
  const LowerRow *r;
  for (int i = 0; (r = lower_row_at(i)) != NULL; i++)
    if ((r->recv == LR_RECV_ANY || r->recv == LR_RECV_SOME) && !r->flags && (r->argc_min == 0 || r->family == LR_WITH_OBJECT) &&
        strlen(r->name) == n && memcmp(r->name, b, n) == 0)
      sp_names_add(s, sp_names_target_tag(r->target), r->target, strlen(r->target));
}

static void sp_names_of(SpNames *s, const pm_parser_t *p, const pm_node_t *root, const SpPreFileCtx *pre,
                        int *has_gvar_alias, int *had_pre_fold);

static void sp_names_call(SpNamesWalk *w, const pm_call_node_t *c) {
  if (w->seen_cid && (size_t)c->name < w->seen_cap && (w->seen_cid[c->name] & SP_NAME_CALL_PLAIN))
    return;
  sp_names_const(w, "m:", c->name);
  const pm_constant_t *nm = sp_pm_constant(w->p, c->name);
  /* (every name a row or a family below asks is shorter) */
  if (nm->length >= 32) {
    if (w->seen_cid && (size_t)c->name < w->seen_cap) w->seen_cid[c->name] |= SP_NAME_CALL_PLAIN;
    return;
  }
  char name[32];
  memcpy(name, nm->start, nm->length);
  name[nm->length] = '\0';
  int has_row = sp_names_lowerings(w, c, name);
  int reflect = is_method_name_reflection(name), cget = is_const_query_name(name);
  int symconv = is_symbol_conversion(name), eval_call = is_code_eval_name(name);
  if (!has_row && !reflect && !cget && !symconv && !eval_call) {
    if (w->seen_cid && (size_t)c->name < w->seen_cap) w->seen_cid[c->name] |= SP_NAME_CALL_PLAIN;
    return;
  }
  const pm_node_list_t *args = c->arguments ? &c->arguments->arguments : NULL;
  const pm_node_t *a0 = args && args->size ? args->nodes[0] : NULL;
  int t = a0 ? (int)PM_NODE_TYPE(a0) : 0;
  /* a name given by a value: a String names as a Symbol does, a computed
     one leaves the program's literals to bound it */
  if (reflect || cget) {
    if (t == PM_STRING_NODE) {
      const pm_string_t *str = &((const pm_string_node_t *)a0)->unescaped;
      if (reflect) sp_names_method(w->s, pm_string_source(str), pm_string_length(str));
      else sp_names_add(w->s, "c:", (const char *)pm_string_source(str), pm_string_length(str));
    }
    else if (t == PM_SYMBOL_NODE) {
      /* respond_to?(:to_set), send(:to_set): the method the Symbol names */
      const pm_string_t *str = &((const pm_symbol_node_t *)a0)->unescaped;
      if (reflect) sp_names_method(w->s, pm_string_source(str), pm_string_length(str));
      else sp_names_add(w->s, "c:", (const char *)pm_string_source(str), pm_string_length(str));
    }
    else if (a0) sp_names_dyn(w);   /* (`req.method` names none) */
  }
  /* a Symbol made of a String names what the String says */
  if (symconv) sp_names_dyn(w);
  if (!eval_call || !a0) return;
  if (t != PM_STRING_NODE && t != PM_INTERPOLATED_STRING_NODE) {
    sp_names_dyn(w);   /* code built at run time */
    return;
  }
  /* the code, an interpolation read as a name (`def watch_#{kind}` is a def) */
  const pm_node_list_t *parts = t == PM_STRING_NODE ? NULL : &((const pm_interpolated_string_node_t *)a0)->parts;
  size_t len = 0, np = parts ? parts->size : 1;
  for (size_t i = 0; i < np; i++) {
    const pm_node_t *pt = parts ? parts->nodes[i] : a0;
    len += PM_NODE_TYPE(pt) == PM_STRING_NODE ? pm_string_length(&((const pm_string_node_t *)pt)->unescaped) : 1;
  }
  char *code = malloc(len + 1);
  if (!code) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  len = 0;
  for (size_t i = 0; i < np; i++) {
    const pm_node_t *pt = parts ? parts->nodes[i] : a0;
    if (PM_NODE_TYPE(pt) != PM_STRING_NODE) { code[len++] = 'x'; continue; }
    const pm_string_t *str = &((const pm_string_node_t *)pt)->unescaped;
    memcpy(code + len, pm_string_source(str), pm_string_length(str));
    len += pm_string_length(str);
  }
  code[len] = '\0';
  pm_parser_t ep;
  sp_pm_parser_init(&ep, code, len, NULL);
  pm_node_t *er = pm_parse(&ep);
  /* The interpolations stand in as `x`, which may not parse (`"::#{n}"` reads as `::x`);
     Prism's recovered tree then holds names it never set, so such code counts as
     built at run time, as a non-literal String does. */
  if (ep.error_list.size > 0) sp_names_dyn(w);
  else sp_names_of(w->s, &ep, er, NULL, NULL, NULL);
  pm_node_destroy(&ep, er);
  pm_parser_free(&ep);
  free(code);
}

/* Does the String read as a method or constant name? */
static int sp_names_word(const uint8_t *b, size_t n) {
  if (!n || n > 64 || !(isalpha(b[0]) || b[0] == '_')) return 0;
  for (size_t i = 1; i < n; i++)
    if (!(isalnum(b[i]) || b[i] == '_' || (i == n - 1 && (b[i] == '?' || b[i] == '!' || b[i] == '=')))) return 0;
  return 1;
}

/* A superclass written as a constant (`< Numeric`, `< ::Numeric`): named
   with a u: fact beside its read, for a library whose methods only a
   subclass reaches (builtins/numeric.rb, sp_entry_visit) */
static void sp_names_subclassed(SpNamesWalk *w, const pm_node_t *sup) {
  char path[256];
  if (!sup || (PM_NODE_TYPE(sup) != PM_CONSTANT_READ_NODE && PM_NODE_TYPE(sup) != PM_CONSTANT_PATH_NODE)) return;
  sp_names_const(w, "k:", PM_NODE_TYPE(sup) == PM_CONSTANT_READ_NODE ? ((const pm_constant_read_node_t *)sup)->name
                                                                     : ((const pm_constant_path_node_t *)sup)->name);
  if (PM_NODE_TYPE(sup) == PM_CONSTANT_READ_NODE) {
    sp_names_const(w, "u:", ((const pm_constant_read_node_t *)sup)->name);
    return;
  }
  if (!sp_names_path(w->p, sup, path, sizeof path)) return;
  const char *nm = !strncmp(path, "::", 2) ? path + 2 : path;
  sp_names_add(w->s, "u:", nm, strlen(nm));
}

/* A constant whose value names Queue or SizedQueue (`Impl = ::Queue`, or in
   an arm of an `if`) is a q: fact, and a superclass's last name a k: one: a
   name that is both loads builtins/queue.rb as a header that names Queue does */
typedef struct { SpNamesWalk *w; const pm_constant_t *target; int found; } SpQueueValue;
static bool sp_names_queue_visit(const pm_node_t *n, void *data) {
  SpQueueValue *q = data;
  pm_constant_id_t id = PM_NODE_TYPE(n) == PM_CONSTANT_READ_NODE ? ((const pm_constant_read_node_t *)n)->name
                      : PM_NODE_TYPE(n) == PM_CONSTANT_PATH_NODE ? ((const pm_constant_path_node_t *)n)->name : 0;
  if (!id) return true;
  if (sp_pm_name_is(q->w->p, id, "Queue") || sp_pm_name_is(q->w->p, id, "SizedQueue")) { q->found = 1; return true; }
  const pm_constant_t *from = sp_pm_constant(q->w->p, id);
  char edge[600];
  int len = snprintf(edge, sizeof edge, "%.*s %.*s", (int)from->length, (const char *)from->start,
                     (int)q->target->length, (const char *)q->target->start);
  if (len > 0 && (size_t)len < sizeof edge) sp_names_add(q->w->s, "a:", edge, (size_t)len);
  return true;
}
static void sp_names_queue_alias(SpNamesWalk *w, pm_constant_id_t id, const pm_node_t *value) {
  SpQueueValue q = { w, sp_pm_constant(w->p, id), 0 };
  pm_visit_node(value, sp_names_queue_visit, &q);
  if (q.found) sp_names_const(w, "q:", id);
}
/* An a: fact is `from to`, a write whose value reads another constant: `to` holds a queue where `from` does,
   whichever file or block writes first, so the q: facts are spread until none is new */
static int sp_names_queue_alias_subclassed(SpNames *facts) {
  char k[600];
  for (;;) {
    SpNames more = { 0 };
    sp_names_has(facts, "");   /* sorted now, and not added to while read */
    for (int i = 0; i < facts->n; i++) {
      const char *e = facts->v[i], *to = strncmp(e, "a:", 2) ? NULL : strchr(e, ' ');
      if (!to) continue;
      snprintf(k, sizeof k, "q:%.*s", (int)(to - e - 2), e + 2);
      if (!sp_names_has(facts, k)) continue;
      snprintf(k, sizeof k, "q:%s", to + 1);
      if (!sp_names_has(facts, k)) sp_names_add(&more, "q:", to + 1, strlen(to + 1));
    }
    if (!more.n) break;
    for (int i = 0; i < more.n; i++) sp_names_add(facts, "", more.v[i], strlen(more.v[i]));
    sp_names_free(&more);
  }
  for (int i = 0; i < facts->n; i++) {
    if (strncmp(facts->v[i], "q:", 2)) continue;
    snprintf(k, sizeof k, "k:%s", facts->v[i] + 2);
    if (sp_names_has(facts, k)) return 1;
  }
  return 0;
}

/* Is the file whose names are being read one of the program's own, not a
   library's (sp_graph_scan_sites sets it)? */
static int sp_names_program_file = 1;
/* An assignment of a constant named Ruby, in any form and at any depth,
   makes the name the program's own: builtins/ruby_module.rb is then left
   out, and the program compiles as without it. */
static void sp_names_ruby_assigned(SpNamesWalk *w, pm_constant_id_t id) {
  if (sp_pm_name_is(w->p, id, "Ruby")) sp_names_add(w->s, "w:", "Ruby", 4);
}

/* Is n the Symbol or the String text? */
static int sp_names_literal(const pm_node_t *n, const char *text) {
  const pm_string_t *s = PM_NODE_TYPE(n) == PM_SYMBOL_NODE   ? &((const pm_symbol_node_t *)n)->unescaped
                         : PM_NODE_TYPE(n) == PM_STRING_NODE ? &((const pm_string_node_t *)n)->unescaped
                                                             : NULL;
  return s && pm_string_length(s) == strlen(text) && !memcmp(pm_string_source(s), text, strlen(text));
}

/* A constant held as a value, not read for a call or a path under it
   (`Psych` passed on, `include Psych`, `m = YAML`): a v: fact, for an
   add-on that loads when the program may reach its methods through the
   module (sp_entry_visit's names do not say how). */
static void sp_names_const_value(SpNamesWalk *w, const pm_node_t *v) {
  char path[256];
  if (v && sp_names_path(w->p, v, path, sizeof path)) sp_names_add(w->s, "v:", path, strlen(path));
}

/* A call on a constant (`Psych.parse`): an r: fact of the path and the
   name, "r:Psych.parse", beside the plain m: one; each constant among its
   arguments is a value (sp_names_const_value). */
static void sp_names_const_call(SpNamesWalk *w, const pm_call_node_t *c) {
  char path[256];
  const pm_node_t *r = c->receiver;
  if (r && sp_names_path(w->p, r, path, sizeof path)) {
    const pm_constant_t *nm = sp_pm_constant(w->p, c->name);
    size_t at = strlen(path);
    if (at + nm->length + 2 <= sizeof path) {
      path[at] = '.';
      memcpy(path + at + 1, nm->start, nm->length);
      sp_names_add(w->s, "r:", path, at + 1 + nm->length);
    }
  }
  if (c->arguments)
    for (size_t i = 0; i < c->arguments->arguments.size; i++) {
      const pm_node_t *a = c->arguments->arguments.nodes[i];
      if (PM_NODE_TYPE(a) == PM_SPLAT_NODE) a = ((const pm_splat_node_t *)a)->expression;
      sp_names_const_value(w, a);
    }
}

/* `const_set(:Ruby, x)` assigns it as `Ruby = x` does, also through send. */
static void sp_names_ruby_const_set(SpNamesWalk *w, const pm_call_node_t *cn) {
  if (!cn->arguments) return;
  const pm_node_list_t *a = &cn->arguments->arguments;
  size_t at = 0;
  if (!sp_pm_name_is(w->p, cn->name, "const_set")) {
    if (a->size == 0 || !sp_names_literal(a->nodes[0], "const_set")) return;
    at = 1;
  }
  if (a->size == at + 2 && sp_names_literal(a->nodes[at], "Ruby")) sp_names_add(w->s, "w:", "Ruby", 4);
}

/* A program that defines detailed_message, whichever way it is written, brings
   in the call the runtime makes of it (packages/detailed_message). */
static void sp_names_detailed_message(SpNamesWalk *w) {
  static const char target[] = "__sp_detailed_message";
  sp_names_add(w->s, "l:", target, sizeof target - 1);
}
/* `define_method(:detailed_message)`, `alias_method :detailed_message, :x`,
   also through send. (Not a reader of the name: called with highlight: it can
   only raise.) */
static void sp_names_detailed_message_call(SpNamesWalk *w, const pm_call_node_t *cn) {
  if (!cn->arguments) return;
  const pm_node_list_t *a = &cn->arguments->arguments;
  size_t at = 0;
  if (sp_pm_name_is(w->p, cn->name, "send") || sp_pm_name_is(w->p, cn->name, "__send__") ||
      sp_pm_name_is(w->p, cn->name, "public_send")) {
    if (a->size == 0 || !(sp_names_literal(a->nodes[0], "define_method") || sp_names_literal(a->nodes[0], "alias_method"))) return;
    at = 1;
  }
  else if (!sp_pm_name_is(w->p, cn->name, "define_method") && !sp_pm_name_is(w->p, cn->name, "alias_method")) return;
  if (a->size > at && sp_names_literal(a->nodes[at], "detailed_message")) sp_names_detailed_message(w);
}

/* May this undef or removal take `original_message` away (it names it, or a
   name the run computes)? builtins/did_you_mean is left out of such a
   program: CRuby's method is not the class's own to take. */
static void sp_names_taken(SpNamesWalk *w, const pm_node_t *name) {
  const pm_string_t *s = !name ? NULL
    : PM_NODE_TYPE(name) == PM_SYMBOL_NODE ? &((const pm_symbol_node_t *)name)->unescaped
    : PM_NODE_TYPE(name) == PM_STRING_NODE ? &((const pm_string_node_t *)name)->unescaped : NULL;
  if (!s || (pm_string_length(s) == 16 && !memcmp(pm_string_source(s), "original_message", 16)))
    sp_names_add(w->s, "x:", "original_message", 16);
}

static bool sp_names_visit(const pm_node_t *n, void *data) {
  SpNamesWalk *w = data;
  switch (PM_NODE_TYPE(n)) {
    case PM_IN_NODE: case PM_PINNED_EXPRESSION_NODE: case PM_CASE_NODE: case PM_IF_NODE: case PM_UNLESS_NODE:
      if (sp_pm_visit_branch(w->p, n, w->pre, &w->in_pattern, !w->in_bo, 0, w->had_pre_fold, sp_names_visit, w)) return false;
      break;
    case PM_CALL_NODE: {
      /* `Class.new(Numeric)` subclasses as `class X < Numeric` does */
      const pm_call_node_t *cn = (const pm_call_node_t *)n;
      const pm_constant_t *nm = sp_pm_constant(w->p, cn->name);
      sp_names_ruby_const_set(w, cn);
      sp_names_detailed_message_call(w, cn);
      sp_names_const_call(w, cn);
      if (cn->receiver && PM_NODE_TYPE(cn->receiver) == PM_CONSTANT_READ_NODE && cn->arguments &&
          cn->arguments->arguments.size >= 1 && nm->length == 3 && !memcmp(nm->start, "new", 3)) {
        const pm_constant_t *rc = sp_pm_constant(w->p, ((const pm_constant_read_node_t *)cn->receiver)->name);
        if (rc->length == 5 && !memcmp(rc->start, "Class", 5)) sp_names_subclassed(w, cn->arguments->arguments.nodes[0]);
      }
      /* A file of the program's own that can make an Enumerator of code's
         steps (to_enum, enum_for, each_entry, a blockless gsub or gsub!;
         Enumerator.new by the constant, below) or one with no end to read to (cycle, a blockless
         `loop`, a call on an endless Range, `(1..).each_slice(2)`) walks it
         one step at a time under map, select, inject and the rest, whether
         or not the block breaks: the walks (builtins/enumerator.rb's
         __enumw_*) load with it, for desugar_enum_walk_calls. Not asked of
         a library's files, whose Enumerators the program's blocks do not
         meet that way: a program that only requires one compiles as before. */
      if (sp_names_program_file) { const pm_node_t *er = cn->receiver;
        while (er && PM_NODE_TYPE(er) == PM_PARENTHESES_NODE) {
          const pm_node_t *pb = ((const pm_parentheses_node_t *)er)->body;
          if (!pb || PM_NODE_TYPE(pb) != PM_STATEMENTS_NODE || ((const pm_statements_node_t *)pb)->body.size != 1) break;
          er = ((const pm_statements_node_t *)pb)->body.nodes[0];
        }
        if ((er && PM_NODE_TYPE(er) == PM_RANGE_NODE && !((const pm_range_node_t *)er)->right) ||
            (!cn->receiver && !cn->block && !cn->arguments && nm->length == 4 && !memcmp(nm->start, "loop", 4)) ||
            (nm->length == 7 && !memcmp(nm->start, "to_enum", 7)) || (nm->length == 8 && !memcmp(nm->start, "enum_for", 8)) ||
            (!cn->block && !cn->arguments &&
             (sp_pm_name_is(w->p, cn->name, "each") || sp_pm_name_is(w->p, cn->name, "each_pair") ||
              sp_pm_name_is(w->p, cn->name, "each_key") || sp_pm_name_is(w->p, cn->name, "each_value") ||
              sp_pm_name_is(w->p, cn->name, "map") || sp_pm_name_is(w->p, cn->name, "collect") ||
              sp_pm_name_is(w->p, cn->name, "each_index") || sp_pm_name_is(w->p, cn->name, "each_with_index"))) ||
            (!cn->block && sp_pm_name_is(w->p, cn->name, "with_index")) ||
            (nm->length == 10 && !memcmp(nm->start, "each_entry", 10)) || (nm->length == 5 && !memcmp(nm->start, "cycle", 5)) ||
            (cn->receiver && !cn->block && cn->arguments && cn->arguments->arguments.size == 1 &&
             ((nm->length == 4 && !memcmp(nm->start, "gsub", 4)) || (nm->length == 5 && !memcmp(nm->start, "gsub!", 5)))))
          sp_names_add(w->s, "l:", "__enumw_map", strlen("__enumw_map")); }
      sp_names_call(w, cn);
      /* (a program's own call of Kernel#pp, which CRuby answers by requiring pp: sp_bundled_parts) */
      if (sp_names_program_file && sp_pm_name_is(w->p, cn->name, "pp") &&
          (!cn->receiver || PM_NODE_TYPE(cn->receiver) == PM_SELF_NODE ||
           (PM_NODE_TYPE(cn->receiver) == PM_CONSTANT_READ_NODE &&
            sp_pm_name_is(w->p, ((const pm_constant_read_node_t *)cn->receiver)->name, "Kernel"))))
        sp_names_add(w->s, "f:", "pp", 2);
      if (cn->arguments && (sp_pm_name_is(w->p, cn->name, "undef_method") || sp_pm_name_is(w->p, cn->name, "remove_method")))
        for (size_t i = 0; i < cn->arguments->arguments.size; i++) sp_names_taken(w, cn->arguments->arguments.nodes[i]);
      break;
    }
    case PM_UNDEF_NODE: {
      const pm_undef_node_t *u = (const pm_undef_node_t *)n;
      for (size_t i = 0; i < u->names.size; i++) sp_names_taken(w, u->names.nodes[i]);
      break;
    }
    case PM_DEFINED_NODE: w->defined = ((const pm_defined_node_t *)n)->value; break;
    case PM_SYMBOL_NODE: {
      /* `:name` or a `%i[]` word (a hash key's `name:` names no method) */
      const pm_symbol_node_t *sy = (const pm_symbol_node_t *)n;
      if (sy->opening_loc.start || !sy->closing_loc.start)
        sp_names_method(w->s, pm_string_source(&sy->unescaped), pm_string_length(&sy->unescaped));
      break;
    }
    case PM_STRING_NODE: {
      const pm_string_t *str = &((const pm_string_node_t *)n)->unescaped;
      if (sp_names_word(pm_string_source(str), pm_string_length(str)))
        sp_names_add(w->s, "s:", (const char *)pm_string_source(str), pm_string_length(str));
      break;
    }
    case PM_ALIAS_METHOD_NODE: {
      const pm_node_t *old = ((const pm_alias_method_node_t *)n)->old_name;
      if (PM_NODE_TYPE(old) == PM_SYMBOL_NODE) {
        const pm_string_t *str = &((const pm_symbol_node_t *)old)->unescaped;
        sp_names_add(w->s, "m:", (const char *)pm_string_source(str), pm_string_length(str));
      }
      if (sp_names_literal(((const pm_alias_method_node_t *)n)->new_name, "detailed_message")) sp_names_detailed_message(w);
      break;
    }
    case PM_ALIAS_GLOBAL_VARIABLE_NODE:
      if (w->has_gvar_alias) *w->has_gvar_alias = 1;
      break;
    case PM_SUPER_NODE: case PM_FORWARDING_SUPER_NODE:
      if (w->def) sp_names_const(w, "m:", w->def);
      break;
    case PM_CONSTANT_READ_NODE: {
      const pm_constant_t *kn = sp_pm_constant(w->p, ((const pm_constant_read_node_t *)n)->name);
      if (sp_names_program_file && kn->length == 10 && !memcmp(kn->start, "Enumerator", 10))
        sp_names_add(w->s, "l:", "__enumw_map", strlen("__enumw_map"));
      sp_names_const(w, "c:", ((const pm_constant_read_node_t *)n)->name);
      break;
    }
    case PM_CONSTANT_WRITE_NODE:
      sp_names_const(w, "c:", ((const pm_constant_write_node_t *)n)->name);
      sp_names_ruby_assigned(w, ((const pm_constant_write_node_t *)n)->name);
      sp_names_queue_alias(w, ((const pm_constant_write_node_t *)n)->name, ((const pm_constant_write_node_t *)n)->value);
      break;
    case PM_CONSTANT_TARGET_NODE:
      sp_names_ruby_assigned(w, ((const pm_constant_target_node_t *)n)->name);
      break;
    case PM_CONSTANT_OPERATOR_WRITE_NODE:
      sp_names_ruby_assigned(w, ((const pm_constant_operator_write_node_t *)n)->name);
      break;
    case PM_CONSTANT_OR_WRITE_NODE:
      sp_names_ruby_assigned(w, ((const pm_constant_or_write_node_t *)n)->name);
      break;
    case PM_CONSTANT_AND_WRITE_NODE:
      sp_names_ruby_assigned(w, ((const pm_constant_and_write_node_t *)n)->name);
      break;
    case PM_CONSTANT_PATH_WRITE_NODE:
      sp_names_ruby_assigned(w, ((const pm_constant_path_write_node_t *)n)->target->name);
      break;
    case PM_CONSTANT_PATH_OPERATOR_WRITE_NODE:
      sp_names_ruby_assigned(w, ((const pm_constant_path_operator_write_node_t *)n)->target->name);
      break;
    case PM_CONSTANT_PATH_OR_WRITE_NODE:
      sp_names_ruby_assigned(w, ((const pm_constant_path_or_write_node_t *)n)->target->name);
      break;
    case PM_CONSTANT_PATH_AND_WRITE_NODE:
      sp_names_ruby_assigned(w, ((const pm_constant_path_and_write_node_t *)n)->target->name);
      break;
    case PM_CONSTANT_PATH_TARGET_NODE:
      sp_names_ruby_assigned(w, ((const pm_constant_path_target_node_t *)n)->name);
      break;
    case PM_PRE_EXECUTION_NODE:
      /* a BEGIN block runs before the constants of builtins/ruby_module.rb
         are set, so a program with one is left without them */
      sp_names_add(w->s, "w:", "Ruby", 4);
      break;
    case PM_CONSTANT_PATH_NODE: {
      /* `A::B` names A (its own read) and the path, not a top-level B */
      const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)n;
      char path[256];
      if (sp_names_path(w->p, n, path, sizeof path)) sp_names_add(w->s, "c:", path, strlen(path));
      if (!cp->parent) sp_names_const(w, "c:", cp->name);
      break;
    }
    case PM_CLASS_NODE: case PM_MODULE_NODE: {
      /* a `module X` nested in another opens Outer::X, no top-level X */
      int is_class = PM_NODE_TYPE(n) == PM_CLASS_NODE;
      const pm_node_t *cpath = is_class ? ((const pm_class_node_t *)n)->constant_path
                                        : ((const pm_module_node_t *)n)->constant_path;
      if (!(w->nested && PM_NODE_TYPE(cpath) == PM_CONSTANT_READ_NODE)) pm_visit_node(cpath, sp_names_visit, w);
      if (is_class && ((const pm_class_node_t *)n)->superclass) {
        const pm_node_t *sup = ((const pm_class_node_t *)n)->superclass;
        pm_visit_node(sup, sp_names_visit, w);
        sp_names_subclassed(w, sup);
      }
      const pm_node_t *body = is_class ? ((const pm_class_node_t *)n)->body : ((const pm_module_node_t *)n)->body;
      int was = w->nested;
      int is_bo = sp_pm_enters_basic_object(w->p, n);
      w->nested = 1;
      w->in_bo += is_bo;
      if (body) pm_visit_node(body, sp_names_visit, w);
      w->in_bo -= is_bo;
      w->nested = was;
      return false;
    }
    case PM_DEF_NODE: {
      pm_constant_id_t was = w->def;
      w->def = ((const pm_def_node_t *)n)->name;
      /* Kernel#fork calls Process._fork even when an override omits super. */
      if (sp_pm_name_is(w->p, w->def, "_fork")) sp_names_const(w, "m:", w->def);
      if (sp_pm_name_is(w->p, w->def, "detailed_message")) sp_names_detailed_message(w);
      /* (a program's own pp, which its calls of pp reach instead of the package's) */
      if (sp_names_program_file && sp_pm_name_is(w->p, w->def, "pp")) sp_names_add(w->s, "d:", "pp", 2);
      pm_visit_child_nodes(n, sp_names_visit, w);
      w->def = was;
      return false;
    }
    case PM_LOCAL_VARIABLE_WRITE_NODE: sp_names_const_value(w, ((const pm_local_variable_write_node_t *)n)->value); break;
    case PM_INSTANCE_VARIABLE_WRITE_NODE: sp_names_const_value(w, ((const pm_instance_variable_write_node_t *)n)->value); break;
    case PM_GLOBAL_VARIABLE_WRITE_NODE: sp_names_const_value(w, ((const pm_global_variable_write_node_t *)n)->value); break;
    case PM_CLASS_VARIABLE_WRITE_NODE: sp_names_const_value(w, ((const pm_class_variable_write_node_t *)n)->value); break;
    default: break;
  }
  /* (a library's `YAML = Psych` is no use of the module by the program) */
  if (PM_NODE_TYPE(n) == PM_CONSTANT_WRITE_NODE && sp_names_program_file)
    sp_names_const_value(w, ((const pm_constant_write_node_t *)n)->value);
  return true;
}

static void sp_names_of(SpNames *s, const pm_parser_t *p, const pm_node_t *root, const SpPreFileCtx *pre,
                        int *has_gvar_alias, int *had_pre_fold) {
  if (!root) return;
  size_t seen_cap = p ? p->constant_pool.size + 1 : 0;
  unsigned char *seen_cid = seen_cap > 1 ? calloc(seen_cap, 1) : NULL;
  if (seen_cap > 1 && !seen_cid) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  SpNamesWalk w = { s, p, 0, 0, NULL, pre, 0, 0, has_gvar_alias, had_pre_fold, seen_cid, seen_cap, 0, 0 };
  pm_visit_node(root, sp_names_visit, &w);
  free(seen_cid);
}

/* ---- What a library defines that a program can reach ----
 * A library's entry names, read from its own tree: the methods it adds to
 * a class or module Spinel has without it (the top level's Object, a
 * native class: is_native_class_name), and the constants it creates. A
 * class it creates is reached through its constant; its methods are no
 * entry names. A `__` method is the compiler's own: an l: name, reached
 * only by a lowering. An add-on's definitions of a Time format the runtime
 * answers itself (is_time_native_format) are not what the program reaches. */
typedef struct {
  SpNames *s;
  const pm_parser_t *p;
  int addon;         /* a require's add-on: the runtime's own formats stay */
  char ns[256];      /* the class or module the walk is in, "" at the top */
} SpEntryWalk;

static void sp_entry_def(SpEntryWalk *w, const uint8_t *b, size_t n) {
  if (w->addon && n < 32) {
    char nm[32];
    memcpy(nm, b, n); nm[n] = '\0';
    if (is_time_native_format(nm)) return;
  }
  sp_names_add(w->s, n >= 2 && b[0] == '_' && b[1] == '_' ? "l:" : "m:", (const char *)b, n);
}

static bool sp_entry_visit(const pm_node_t *n, void *data) {
  SpEntryWalk *w = data;
  switch (PM_NODE_TYPE(n)) {
    case PM_CLASS_NODE: case PM_MODULE_NODE: {
      int is_class = PM_NODE_TYPE(n) == PM_CLASS_NODE;
      const pm_node_t *cpath = is_class ? ((const pm_class_node_t *)n)->constant_path
                                        : ((const pm_module_node_t *)n)->constant_path;
      const pm_node_t *body = is_class ? ((const pm_class_node_t *)n)->body : ((const pm_module_node_t *)n)->body;
      char own[256], full[256];
      if (!sp_names_path(w->p, cpath, own, sizeof own)) return false;
      snprintf(full, sizeof full, "%s%s%s", w->ns, w->ns[0] ? "::" : "", own);
      if (!is_native_class_name(full)) {
        /* builtins/queue.rb's classes stand above a program's own subclass of
           Queue or SizedQueue: they are reached by the u: fact of its header
           (builtins/ostruct.rb's above one of OpenStruct) */
        const char *qb = queue_base_builtin(full);
        if (qb) {
          char thr[64];
          snprintf(thr, sizeof thr, "Thread::%s", qb);
          sp_names_add(w->s, "u:", qb, strlen(qb));
          if (strcmp(qb, "OpenStruct")) sp_names_add(w->s, "u:", thr, strlen(thr));
          return false;
        }
        sp_names_add(w->s, "c:", full, strlen(full));   /* created: reached by its constant */
        return false;
      }
      /* The methods a library adds to Numeric are reached only through a
         program's own subclass of it (`class Money < Numeric`): Integer and
         Float answer every one of them with their own, and a boxed
         Rational or Complex its own. The library loads when the program
         subclasses Numeric (a u: fact, sp_names_subclassed). */
      if (is_class && !strcmp(full, "Numeric")) {
        sp_names_add(w->s, "u:", full, strlen(full));
        return false;
      }
      SpEntryWalk in = *w;
      snprintf(in.ns, sizeof in.ns, "%s", full);
      if (body) pm_visit_node(body, sp_entry_visit, &in);
      return false;
    }
    case PM_DEF_NODE: {
      const pm_constant_t *c = sp_pm_constant(w->p, ((const pm_def_node_t *)n)->name);
      sp_entry_def(w, c->start, c->length);
      return false;
    }
    case PM_ALIAS_METHOD_NODE: {
      const pm_node_t *nw = ((const pm_alias_method_node_t *)n)->new_name;
      if (PM_NODE_TYPE(nw) == PM_SYMBOL_NODE) {
        const pm_string_t *str = &((const pm_symbol_node_t *)nw)->unescaped;
        sp_entry_def(w, pm_string_source(str), pm_string_length(str));
      }
      return false;
    }
    case PM_CONSTANT_WRITE_NODE: {
      const pm_constant_t *c = sp_pm_constant(w->p, ((const pm_constant_write_node_t *)n)->name);
      char full[256];
      snprintf(full, sizeof full, "%s%s%.*s", w->ns, w->ns[0] ? "::" : "", (int)c->length, (const char *)c->start);
      sp_names_add(w->s, "c:", full, strlen(full));
      return true;
    }
    default: return true;
  }
}

/* A library a program may load at its start, or with a require it makes */
typedef struct {
  char lib[128];       /* as a require names it: "builtins/gem", "set" */
  char path[1024];     /* its file */
  int tier;            /* sp_lib_lookup's (SP_LIB_PACKAGE for an add-on) */
  const char *rides;   /* an add-on: the require that makes it available ("time") */
  const char *package; /* ... and the package whose file answers that require, or NULL (sp_bundled_parts) */
  SpNames entry;       /* dynamically scanned entry names (fallback only) */
  const char *const *static_entry;   /* pre-generated entry names from boot_tables.inc */
  int static_entry_n;
  int loaded;
} SpBootLib;

/* A new slot at the end of `*libs` */
static SpBootLib *sp_boot_lib_slot(SpBootLib **libs, int n, int *cap) {
  if (n == *cap) {
    *cap = *cap ? *cap * 2 : 32;
    *libs = realloc(*libs, sizeof **libs * (size_t)*cap);
    if (!*libs) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  }
  return &(*libs)[n];
}

/* Library `lib`'s file, found as a require of it is (sp_lib_lookup), into
   a fresh `out`: 0 when there is none */
static int sp_boot_lib_find(const char *lib_dir, const char *lib, SpBootLib *out) {
  memset(out, 0, sizeof *out);
  snprintf(out->lib, sizeof out->lib, "%s", lib);
  out->tier = sp_lib_lookup(lib_dir, lib, out->path, sizeof out->path, 1);
  return out->tier != SP_LIB_NONE;
}

/* Library `b`'s entry names: served from the pre-generated boot_tables.inc
   without reading or parsing the file, falling back to parsing on disk only
   for a new local library not yet in the generated table. */
static int sp_boot_lib_read(SpBootLib *b) {
  for (int i = 0; i < SP_GEN_BOOT_TABLES_N; i++) {
    if (strcmp(sp_gen_boot_tables[i].lib, b->lib) == 0) {
      b->static_entry = sp_gen_boot_tables[i].entries;
      b->static_entry_n = sp_gen_boot_tables[i].n;
      return 1;
    }
  }
  char *text = read_file(b->path);
  if (!text) return 0;
  pm_parser_t bp;
  sp_pm_parser_init(&bp, text, strlen(text), NULL);
  pm_node_t *br = pm_parse(&bp);
  SpEntryWalk w;
  memset(&w, 0, sizeof w);
  w.s = &b->entry; w.p = &bp; w.addon = b->rides != NULL;
  int ok = br && !bp.error_list.size;
  if (ok) pm_visit_node(br, sp_entry_visit, &w);
  pm_node_destroy(&bp, br);
  pm_parser_free(&bp);
  free(text);
  return ok;
}

/* The directory builtins/ is in, beside the compiler's lib/ or one level
   up (sp_lib_lookup's two places), into out; 0 when there is none */
static int sp_builtins_dir(const char *lib_dir, char *out, size_t n) {
  int base_len = (int)strlen(lib_dir);
  if (base_len >= 4 && strcmp(lib_dir + base_len - 4, "/lib") == 0) base_len -= 4;
  struct stat st;
  snprintf(out, n, "%.*s/builtins", base_len, lib_dir);
  if (stat(out, &st) == 0 && S_ISDIR(st.st_mode)) return 1;
  snprintf(out, n, "%.*s/../builtins", base_len, lib_dir);
  return stat(out, &st) == 0 && S_ISDIR(st.st_mode);
}

/* file `f`'s record, made the first time it is asked for. */
static SpGraphFile *sp_graph_rec(SpLoadGraph *g, int f) {
  if (f >= g->gfcap) {
    int cap = g->gfcap ? g->gfcap : 16;
    while (cap <= f) cap *= 2;
    SpGraphFile **v = realloc(g->gf, sizeof *v * (size_t)cap);
    if (!v) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    memset(v + g->gfcap, 0, sizeof *v * (size_t)(cap - g->gfcap));
    g->gf = v;
    g->gfcap = cap;
  }
  if (!g->gf[f] && !(g->gf[f] = calloc(1, sizeof **g->gf))) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  return g->gf[f];
}

/* ---- the files a computed require may name ----
 *
 * A require whose path is not a literal: the values its expression can take,
 * read from the tree with the parse-side evaluator (prism_eval.c) over the
 * file's directory. The locals it reads are bound first: a local assigned
 * one expression in its scope takes that expression's value, the block
 * parameter of `%w(a b).each` takes each word in turn, and a local of that
 * block assigned one expression of the word (`f = word.downcase`) the value
 * the word gives it. One value is that
 * literal require. Several, or (for a plain require) the literals a path
 * built on a constant joins (the Mr Bones layout, sp_join_visit), which name
 * files beside this one, are a closed set of files (SP_LOAD_SET, with
 * candidates). A path not known is a set too, an open one: it may name any
 * file of the program. */
#define SP_REQ_MAX 16
#define SP_REQ_WORDS 1024   /* ... and of what a call gives a wrapper (sp_req_wrap_call), each a path of its own */
static int sp_paths_max = SP_REQ_MAX, sp_paths_over;   /* over: some were left out (sp_req_values, sp_paths_add) */
/* unsure: a local the path reads may not hold its one value where the path
   is read: it escapes or is changed (sp_local_scan), or its write is not a
   plain statement of its scope */
typedef struct { char *v[SP_REQ_WORDS]; int n, open, unsure, per_word, derived, uses, nwas; char *was[SP_REQ_WORDS]; } SpPaths;   /* per_word: a path for each word of the loop the innermost scope is (sp_req_paths, sp_req_beside); derived: the path reads a local made of the loop's word; uses: the constants the target fixes that it reads (PRE_USES_*); was: the paths the builtin methods give, where the program's own take a constant */
typedef struct { const pm_parser_t *pp; const pm_node_t *const *stack; int depth; const char *dir; const SpPreFileCtx *pre; int in_bo; } SpReqCtx;

static void sp_paths_free(SpPaths *k) {
  for (int i = 0; i < k->n; i++) free(k->v[i]);
  for (int i = 0; i < k->nwas; i++) free(k->was[i]);
  k->n = k->nwas = 0;
}
static void sp_paths_open(SpPaths *k) {   /* (`was` stays) */
  for (int i = 0; i < k->n; i++) free(k->v[i]);
  k->n = 0; k->open = 1; k->per_word = 0;
}
static void sp_paths_add(SpPaths *k, const char *s, size_t len) {
  if (k->n == sp_paths_max) { sp_paths_over = 1; sp_paths_open(k); return; }
  if (!(k->v[k->n] = strndup(s, len))) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  k->n++;
}

static int sp_scope_node(pm_node_type_t t) {
  return t == PM_BLOCK_NODE || t == PM_LAMBDA_NODE || t == PM_DEF_NODE || t == PM_CLASS_NODE ||
         t == PM_MODULE_NODE || t == PM_SINGLETON_CLASS_NODE || t == PM_PROGRAM_NODE;
}
static const pm_node_t *sp_scope_params(const pm_node_t *s) {
  switch (PM_NODE_TYPE(s)) {
    case PM_BLOCK_NODE: return ((const pm_block_node_t *)s)->parameters;
    case PM_LAMBDA_NODE: return ((const pm_lambda_node_t *)s)->parameters;
    case PM_DEF_NODE: return (const pm_node_t *)((const pm_def_node_t *)s)->parameters;
    default: return NULL;
  }
}
static const pm_node_t *sp_scope_body(const pm_node_t *s) {
  switch (PM_NODE_TYPE(s)) {
    case PM_BLOCK_NODE: return ((const pm_block_node_t *)s)->body;
    case PM_LAMBDA_NODE: return ((const pm_lambda_node_t *)s)->body;
    case PM_DEF_NODE: return ((const pm_def_node_t *)s)->body;
    case PM_PROGRAM_NODE: return (const pm_node_t *)((const pm_program_node_t *)s)->statements;
    case PM_CLASS_NODE: return ((const pm_class_node_t *)s)->body;
    case PM_MODULE_NODE: return ((const pm_module_node_t *)s)->body;
    case PM_SINGLETON_CLASS_NODE: return ((const pm_singleton_class_node_t *)s)->body;
    default: return NULL;
  }
}

/* Does the parameter list under `n` bind local `id`? */
typedef struct { pm_constant_id_t id; int found; } SpParamScan;
static bool sp_param_binds(const pm_node_t *n, void *data) {
  SpParamScan *p = data;
  pm_constant_id_t id = 0;
  switch (PM_NODE_TYPE(n)) {
    case PM_REQUIRED_PARAMETER_NODE: id = ((const pm_required_parameter_node_t *)n)->name; break;
    case PM_OPTIONAL_PARAMETER_NODE: id = ((const pm_optional_parameter_node_t *)n)->name; break;
    case PM_REST_PARAMETER_NODE: id = ((const pm_rest_parameter_node_t *)n)->name; break;
    case PM_REQUIRED_KEYWORD_PARAMETER_NODE: id = ((const pm_required_keyword_parameter_node_t *)n)->name; break;
    case PM_OPTIONAL_KEYWORD_PARAMETER_NODE: id = ((const pm_optional_keyword_parameter_node_t *)n)->name; break;
    case PM_KEYWORD_REST_PARAMETER_NODE: id = ((const pm_keyword_rest_parameter_node_t *)n)->name; break;
    case PM_BLOCK_PARAMETER_NODE: id = ((const pm_block_parameter_node_t *)n)->name; break;
    case PM_BLOCK_LOCAL_VARIABLE_NODE: id = ((const pm_block_local_variable_node_t *)n)->name; break;
    case PM_LOCAL_VARIABLE_TARGET_NODE: id = ((const pm_local_variable_target_node_t *)n)->name; break;
    default: return true;
  }
  if (id == p->id) p->found = 1;
  return true;
}

/* The writes of one local of a scope: `lvl` soft scopes below it, a write
   names it by that depth. A plain write is counted (its value and the write
   kept); any other form that assigns it (a target, an operator write) is
   `other`. It `escapes` where the String it holds may change: a call on it
   but a reader of String's or `+` (`path << "x"`), and any read but such a
   receiver, an argument of File.join (`File.join(path, "x")`) and `self`, the
   read being resolved (`alias = path`, `m(path)`). */
typedef struct {
  pm_constant_id_t name; int lvl, nwrite, other, escapes;
  const pm_node_t *val, *write, *self, *reader;
} SpLocalScan;
static bool sp_local_scan(const pm_node_t *n, void *data) {
  SpLocalScan *s = data;
  switch (PM_NODE_TYPE(n)) {
    case PM_DEF_NODE: case PM_CLASS_NODE: case PM_MODULE_NODE: case PM_SINGLETON_CLASS_NODE: return false;
    case PM_BLOCK_NODE: case PM_LAMBDA_NODE:
      s->lvl++; pm_visit_child_nodes(n, sp_local_scan, s); s->lvl--;
      return false;
    case PM_LOCAL_VARIABLE_WRITE_NODE: {
      const pm_local_variable_write_node_t *w = (const pm_local_variable_write_node_t *)n;
      if (w->name == s->name && (int)w->depth == s->lvl) { s->nwrite++; s->val = w->value; s->write = n; }
      return true;
    }
    case PM_LOCAL_VARIABLE_READ_NODE: {
      const pm_local_variable_read_node_t *r = (const pm_local_variable_read_node_t *)n;
      if (r->name == s->name && (int)r->depth == s->lvl && n != s->self && n != s->reader) s->escapes = 1;
      return true;
    }
#define SP_LOCAL_OTHER(T, t) case T: \
      if (((const t *)n)->name == s->name && (int)((const t *)n)->depth == s->lvl) s->other = 1; \
      return true;
    SP_LOCAL_OTHER(PM_LOCAL_VARIABLE_TARGET_NODE, pm_local_variable_target_node_t)
    SP_LOCAL_OTHER(PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE, pm_local_variable_operator_write_node_t)
    SP_LOCAL_OTHER(PM_LOCAL_VARIABLE_OR_WRITE_NODE, pm_local_variable_or_write_node_t)
    SP_LOCAL_OTHER(PM_LOCAL_VARIABLE_AND_WRITE_NODE, pm_local_variable_and_write_node_t)
#undef SP_LOCAL_OTHER
    case PM_CALL_NODE: {
      const pm_call_node_t *c = (const pm_call_node_t *)n;
      const pm_local_variable_read_node_t *r = c->receiver && PM_NODE_TYPE(c->receiver) == PM_LOCAL_VARIABLE_READ_NODE ?
                                               (const pm_local_variable_read_node_t *)c->receiver : NULL;
      if (r && r->name == s->name && (int)r->depth == s->lvl) {
        const pm_constant_t *m = sp_pm_constant(g_parser, c->name);
        char name[32];
        if (m->length >= sizeof name) s->escapes = 1;
        else {
          memcpy(name, m->start, m->length);
          name[m->length] = '\0';
          if (!is_string_read_only_method(name) && strcmp(name, "+") != 0) s->escapes = 1;
          else s->reader = c->receiver;   /* (visited next) */
        }
      }
      if (sp_pm_path_call(g_parser, c) == SP_PM_PATH_JOIN) {
        const pm_node_list_t *a = &c->arguments->arguments;
        for (size_t i = 0; i < a->size; i++) {
          if (PM_NODE_TYPE(a->nodes[i]) == PM_LOCAL_VARIABLE_READ_NODE) s->reader = a->nodes[i];
          pm_visit_node(a->nodes[i], sp_local_scan, s);
        }
        return false;
      }
      return true;
    }
    default: return true;
  }
}

/* A block parameter of `%w(a b).each { |p| ... }`, or the first of
   `each_with_index { |p, i| ... }`: the words, and 1 when scope `si` is such
   a block whose parameter is `want` (any when 0); `got` is that parameter */
static int sp_each_words(const SpReqCtx *x, int si, pm_constant_id_t want, const pm_node_list_t **words, pm_constant_id_t *got) {
  const pm_node_t *s = x->stack[si];
  if (si < 1 || PM_NODE_TYPE(s) != PM_BLOCK_NODE || PM_NODE_TYPE(x->stack[si - 1]) != PM_CALL_NODE) return 0;
  const pm_call_node_t *c = (const pm_call_node_t *)x->stack[si - 1];
  const pm_node_t *bp = ((const pm_block_node_t *)s)->parameters;
  char name[16];
  if (c->block != s || c->arguments || !c->receiver || PM_NODE_TYPE(c->receiver) != PM_ARRAY_NODE ||
      !sp_name_buf(x->pp, c->name, name, sizeof name) || !is_each_or_index(name) || !bp || PM_NODE_TYPE(bp) != PM_BLOCK_PARAMETERS_NODE) return 0;
  int indexed = is_with_index_alias(name);   /* (each_with_index: the index is the second parameter) */
  const pm_parameters_node_t *pa = ((const pm_block_parameters_node_t *)bp)->parameters;
  const pm_array_node_t *list = (const pm_array_node_t *)c->receiver;
  if (!pa || pa->requireds.size != (indexed ? 2 : 1) || pa->optionals.size || pa->rest || pa->posts.size || pa->keywords.size ||
      pa->keyword_rest || pa->block || !list->elements.size ||
      PM_NODE_TYPE(pa->requireds.nodes[0]) != PM_REQUIRED_PARAMETER_NODE ||
      (indexed && PM_NODE_TYPE(pa->requireds.nodes[1]) != PM_REQUIRED_PARAMETER_NODE) ||
      (want && ((const pm_required_parameter_node_t *)pa->requireds.nodes[0])->name != want)) return 0;
  *got = ((const pm_required_parameter_node_t *)pa->requireds.nodes[0])->name;
  for (size_t i = 0; i < list->elements.size; i++)
    if (PM_NODE_TYPE(list->elements.nodes[i]) != PM_STRING_NODE) return 0;
  *words = &list->elements;
  return 1;
}

/* Is a path built as the Mr Bones layout builds one: literals, the loop's
   word, and calls on constants (`File.join(LIBPATH, "x", f)`,
   `Gem.libpath(["x", f])`), with at least one constant? */
typedef struct { int constants, bad; } SpShape;
static bool sp_shape_visit(const pm_node_t *n, void *data) {
  SpShape *s = data;
  switch (PM_NODE_TYPE(n)) {
    case PM_CONSTANT_READ_NODE: case PM_CONSTANT_PATH_NODE: s->constants++; return true;
    case PM_STRING_NODE: case PM_LOCAL_VARIABLE_READ_NODE: case PM_ARRAY_NODE: case PM_ARGUMENTS_NODE:
    case PM_CALL_NODE: return true;
    default: s->bad = 1; return false;
  }
}


/* The locals an expression reads (a block in it is not followed) */
typedef struct { const pm_local_variable_read_node_t *rd[8]; int n, bad; } SpReads;
static bool sp_reads_visit(const pm_node_t *n, void *data) {
  SpReads *r = data;
  if (PM_NODE_TYPE(n) == PM_BLOCK_NODE || PM_NODE_TYPE(n) == PM_LAMBDA_NODE) { r->bad = 1; return false; }
  if (PM_NODE_TYPE(n) != PM_LOCAL_VARIABLE_READ_NODE) return true;
  const pm_local_variable_read_node_t *rd = (const pm_local_variable_read_node_t *)n;
  for (int i = 0; i < r->n; i++) if (r->rd[i]->name == rd->name && r->rd[i]->depth == rd->depth) return true;
  if (r->n == 8) r->bad = 1;
  else r->rd[r->n++] = rd;
  return true;
}

/* Is `w` a statement of scope body `body` itself (not under a condition, a
   loop or a block)? */
static int sp_plain_stmt(const pm_node_t *body, const pm_node_t *w) {
  if (!body || !w || PM_NODE_TYPE(body) != PM_STATEMENTS_NODE) return 0;
  const pm_node_list_t *l = &((const pm_statements_node_t *)body)->body;
  for (size_t i = 0; i < l->size; i++) if (l->nodes[i] == w) return 1;
  return 0;
}

/* Is `val`, the expression local of scope `si` is assigned, one of the word of the loop that scope is the block of
   (sp_each_words) and of no other local, the word being assigned nowhere? */
static int sp_req_of_word(const SpReqCtx *x, int si, const pm_node_t *val, const pm_node_list_t **words, pm_constant_id_t *wid) {
  SpReads rs = { { NULL }, 0, 0 };
  pm_visit_node(val, sp_reads_visit, &rs);
  if (rs.bad || rs.n != 1 || rs.rd[0]->depth != 0 || !sp_each_words(x, si, rs.rd[0]->name, words, wid)) return 0;
  SpLocalScan sc = { rs.rd[0]->name, 0, 0, 0, 0, NULL, NULL, NULL, NULL };
  pm_visit_node(sp_scope_body(x->stack[si]), sp_local_scan, &sc);
  return !sc.nwrite && !sc.other;
}
/* Local `rd` of the require at `x`: its value bound in `ev` (a local assigned
   one expression in its scope, that expression's), or the words of the loop
   it is the parameter of, or those and in *of the expression of the word it
   is assigned. 0 when it is none: any value. */
static int sp_req_bind(const SpReqCtx *x, PevCtx *ev, const pm_local_variable_read_node_t *rd,
                       const pm_node_list_t **words, pm_constant_id_t *wid, const pm_node_t **of, int *unsure) {
  int si = -1, hop = 0;
  for (int i = x->depth - 1; i >= 0 && si < 0; i--) {
    pm_node_type_t t = PM_NODE_TYPE(x->stack[i]);
    if (!sp_scope_node(t)) continue;
    if (hop++ == (int)rd->depth) si = i;
    else if (t != PM_BLOCK_NODE && t != PM_LAMBDA_NODE) break;
  }
  if (si < 0) return 0;
  const pm_node_t *s = x->stack[si], *params = sp_scope_params(s), *body = sp_scope_body(s);
  pm_constant_id_t pid = 0;
  int word = sp_each_words(x, si, rd->name, words, &pid);
  if (!word && params) {   /* a parameter, or a block-local, of the scope: any value */
    SpParamScan ps = { rd->name, 0 };
    pm_visit_node(params, sp_param_binds, &ps);
    if (ps.found) return 0;
  }
  SpLocalScan sc = { rd->name, 0, 0, 0, 0, NULL, NULL, (const pm_node_t *)rd, NULL };
  if (body) pm_visit_node(body, sp_local_scan, &sc);
  *unsure |= sc.escapes;
  if (sc.other || (word ? sc.nwrite != 0 : sc.nwrite != 1)) return 0;
  if (word) { *wid = pid; return 1; }
  int plain = sp_plain_stmt(body, sc.write);
  *unsure |= !plain;
  if (plain && sp_req_of_word(x, si, sc.val, words, wid)) { *of = sc.val; return 1; }
  PevCtx sub;   /* (the expression's own locals are not looked into) */
  memset(&sub, 0, sizeof sub);
  sub.parser = x->pp;
  sub.dir = x->dir;
  Mv v;
  char *nm = sp_pool_str(x->pp, rd->name);
  int ok = pev_eval(&sub, (pm_node_t *)sc.val, &v) && v.k == MV_STR;
  if (ok) pev_bind(ev, nm, v);
  free(nm);
  return ok;
}

/* The paths `arg` takes: one for each word of the loop it reads, or one.
   Open when a local it reads is no known value or the evaluator does not
   know the rest. */
static void sp_req_paths(const SpReqCtx *x, const pm_node_t *arg, SpPaths *out) {
  PevVar loc_buf[64];
  PevCtx ev;
  memset(&ev, 0, sizeof ev);
  ev.parser = x->pp;
  ev.loc = loc_buf;
  ev.loc_cap = 64;
  ev.dir = x->dir;
  /* A path can depend on the target, as in RUBY_PLATFORM.include?("darwin"). */
  static const PevHooks constants = { sp_pre_pev_node, NULL };
  SpPrePev st = { x->pp, x->pre, !x->in_bo, 0 };
  if (x->pre && !x->pre->core_ops_reopened) { ev.hooks = &constants; ev.user = &st; ev.own_calls = x->pre->own_calls; }
  SpReads rs = { { NULL }, 0, 0 };
  pm_visit_node(arg, sp_reads_visit, &rs);
  const pm_node_list_t *words = NULL;
  pm_constant_id_t wid = 0;
  int ok = !rs.bad, inner = 0;
  struct { char *name; const pm_node_t *val; } made[8];   /* the locals made of the word */
  int nmade = 0;
  for (int i = 0; ok && i < rs.n; i++) {
    const pm_node_list_t *w = NULL;
    const pm_node_t *of = NULL;
    pm_constant_id_t id = 0;
    ok = sp_req_bind(x, &ev, rs.rd[i], &w, &id, &of, &out->unsure);
    if (!ok || !w) continue;
    ok = !words || words == w;
    words = w; wid = id;
    if (of) { made[nmade].name = sp_pool_str(x->pp, rs.rd[i]->name); made[nmade++].val = of; }
    else inner = rs.rd[i]->depth == 0;   /* (depth 0: the loop is the innermost scope) */
  }
  char *wname = words ? sp_pool_str(x->pp, wid) : NULL;
  for (size_t k = 0; ok && k < (words ? words->size : 1); k++) {
    Mv v;
    if (words) {
      const pm_string_t *u = &((const pm_string_node_t *)words->nodes[k])->unescaped;
      Mv word = mv_str((const char *)pm_string_source(u), pm_string_length(u), MV_STR);
      pev_bind(&ev, wname, word);
      for (int m = 0; ok && m < nmade; m++) {
        PevVar one[1];
        PevCtx sub;
        memset(&sub, 0, sizeof sub);
        sub.parser = x->pp; sub.dir = x->dir; sub.loc = one; sub.loc_cap = 1;
        pev_bind(&sub, wname, word);
        ok = pev_eval(&sub, (pm_node_t *)made[m].val, &v) && (v.k == MV_STR || v.k == MV_SYM);
        if (ok) pev_bind(&ev, made[m].name, v);
        for (int i = 0; i < sub.nloc; i++) free(one[i].name);
      }
      if (!ok) break;
    }
    int str = pev_eval(&ev, (pm_node_t *)arg, &v) && v.k == MV_STR;
    if (str && st.used_const && ev.own_call) {   /* (`class String; def upcase` takes the constant: its value is the run time's) */
      if (out->nwas < SP_REQ_WORDS) out->was[out->nwas++] = sp_xstrdup(v.s);
      ok = 0;
    }
    else if (str) sp_paths_add(out, v.s, strlen(v.s));
    else ok = 0;
  }
  if (ok) out->uses |= st.used_const;
  if (!ok) sp_paths_open(out);
  else { out->per_word = words && inner && !nmade; out->derived = nmade > 0; }
  for (int m = 0; m < nmade; m++) free(made[m].name);
  free(wname);
  for (int i = 0; i < ev.nloc; i++) free(ev.loc[i].name);
}

/* The literals a computed path joins, for a require naming a file beside
   this one (sp_join_visit): one path for each word of the `%w(...).each`
   the require stands in, or one path. Open when the path is not built so,
   or joins no literal. */
static void sp_req_beside(const SpReqCtx *x, const pm_node_t *arg, SpPaths *out) {
  const pm_node_list_t *words = NULL;
  SpShape shape = { 0, 0 };
  pm_visit_node(arg, sp_shape_visit, &shape);
  if (shape.bad || !shape.constants) { sp_paths_open(out); return; }
  pm_constant_id_t pid = 0;
  int scope = x->depth - 1, wi = -1;   /* (the innermost scope, and the loop's) */
  while (scope >= 0 && !sp_scope_node(PM_NODE_TYPE(x->stack[scope]))) scope--;
  for (int i = x->depth - 1; i >= 0 && !words; i--)
    if (PM_NODE_TYPE(x->stack[i]) == PM_BLOCK_NODE && sp_each_words(x, i, 0, &words, &pid)) {
      wi = i;
      SpLocalScan sc = { pid, 0, 0, 0, 0, NULL };   /* (a word the block assigns anew is not the loop's) */
      pm_visit_node(sp_scope_body(x->stack[i]), sp_local_scan, &sc);
      if (sc.nwrite || sc.other) { sp_paths_open(out); return; }
    }
  /* A local the path reads other than the loop's word (the index of an
     each_with_index, any other local) has a value only the run time knows, so
     the literals alone name other files than the path does: it stays open. */
  SpReads rs = { { NULL }, 0, 0 };
  pm_visit_node(arg, sp_reads_visit, &rs);
  for (int i = 0; i < rs.n && !rs.bad; i++) rs.bad = !words || rs.rd[i]->name != pid;
  if (rs.bad) { sp_paths_open(out); return; }
  char *var = words ? cstr(pid) : NULL;
  for (size_t k = 0; k < (words ? words->size : 1) && !out->open; k++) {
    const pm_string_t *u = words ? &((const pm_string_node_t *)words->nodes[k])->unescaped : NULL;
    char *val = u ? strndup((const char *)pm_string_source(u), pm_string_length(u)) : NULL, joined[512];
    SpJoin j = { x->pp, var, val, joined, 0, sizeof joined, 0, 0 };
    joined[0] = 0;
    pm_visit_node(arg, sp_join_visit, &j);
    if (j.bad || !j.n) sp_paths_open(out);
    else {
      if (j.o > 3 && strcmp(joined + j.o - 3, ".rb") == 0) j.o -= 3;
      sp_paths_add(out, joined, j.o);
    }
    free(val);
  }
  out->per_word = !out->open && words && wi == scope;
  free(var);
}


/* Does the file's directory hold `path`? */
static int sp_beside_file(SpLoadGraph *g, int from, const char *path) {
  char found[1024];
  sp_load_rel_path(g, from, path, found, sizeof found);
  size_t fl = strlen(found);
  if (fl < sizeof found - 4 && (fl < 3 || strcmp(found + fl - 3, ".rb") != 0)) memcpy(found + fl, ".rb", 4);
  return sp_lib_file(found);
}

/* The bare features that name file `f`, newline-separated (NULL for none):
   the ends of its path, from a '/', that a literal `require` of resolves to
   it (sp_lib_lookup, the one rule, so the load path's order decides which
   file a feature names), and the directory's, where the lookup reads
   <root>/X/X.rb as X. Those the compiler's own roots answer (lib/, builtins/,
   packages/): a computed bare path names a file by exactly these at the
   compiler's root of the run-time $LOAD_PATH. A file under a root from -I is
   named by that root's entry there, which sp_require_search matches by the
   file's path. */
static void sp_append_line(char **list, size_t *len, size_t *cap, const char *s, size_t sl) {
  if (*len > SIZE_MAX - 2 || sl > SIZE_MAX - 2 - *len) {
    fprintf(stderr, "spinel: out of memory\n");
    exit(1);
  }
  size_t need = *len + sl + 2;
  if (need > *cap) {
    size_t nc = *cap ? *cap : 128;
    while (nc < need) nc = nc <= SIZE_MAX / 2 ? nc * 2 : need;
    *list = sp_xrealloc(*list, nc);
    *cap = nc;
  }
  if (sl) memcpy(*list + *len, s, sl);
  *len += sl;
  (*list)[(*len)++] = '\n';
  (*list)[*len] = '\0';
}

static char *sp_bare_features_path(const char *lib_dir, const char *canon_path, const SpLoadGraph *g, int f) {
  char *a = sp_xstrdup(canon_path), *list = NULL;
  size_t al = strlen(a), ll = 0, lcap = 0;
  if (al > 3 && strcmp(a + al - 3, ".rb") == 0) a[al -= 3] = 0;
  const char *last = strrchr(a, '/');
  for (int dirpass = 0; dirpass < 2; dirpass++) {
    if (dirpass) {   /* X for <root>/X/X */
      size_t ln = last ? strlen(last + 1) : 0;
      if (!ln || al < 2 * ln + 2 || a[al - ln - 1] != '/' || a[al - 2 * ln - 2] != '/' || strncmp(a + al - 2 * ln - 1, a + al - ln, ln) != 0) break;
      a[al - ln - 1] = 0;
    }
    for (const char *t = strchr(a, '/'); t; t = strchr(t + 1, '/')) {
      char found[1024], *canon;
      int tier = t[1] ? sp_lib_lookup(lib_dir, t + 1, found, sizeof found, 1) : SP_LIB_NONE;
      /* (a file under a root from -I is named by that entry of the run-time $LOAD_PATH, not by the compiler's root) */
      if (tier == SP_LIB_NONE || tier == SP_LIB_ROOT) continue;
      int same = (canon = sp_canonical_path(found)) && strcmp(canon, canon_path) == 0;
      free(canon);
      for (int i = 0; g && i < g->naddon && same; i++) same = g->addon[i].to == f || strcmp(g->addon[i].rides, t + 1) != 0;
      if (!same) continue;
      sp_append_line(&list, &ll, &lcap, t + 1, strlen(t + 1));
    }
  }
  /* (and the library that `f` is an add-on of, whose own file has the name no more) */
  for (int i = 0; g && i < g->naddon; i++)
    if (g->addon[i].to == f) sp_append_line(&list, &ll, &lcap, g->addon[i].rides, strlen(g->addon[i].rides));
  free(a);
  return list;
}

static char *sp_bare_features(SpLoadGraph *g, int f) {
  return sp_bare_features_path(g->lib_dir, g->file[f], g, f);
}

/* The directories -I names as File.expand_path gives them (against the
   current directory, "." and ".." folded, a symlink left as written), one
   per line and in order: the first entries of the run-time $LOAD_PATH, as
   CRuby's start with them (sp_load_path_seed). NULL for none. */
static char *sp_seed_dirs(const SpLoadGraph *g) {
  char *list = NULL;
  size_t ll = 0, lcap = 0;
  for (int i = 0; i < g->niroots; i++) {
    char cwd[1024], full[2048];
    const char *r = g->iroots[i];
    if (r[0] != '/' && getcwd(cwd, sizeof cwd)) snprintf(full, sizeof full, "%s/%s", cwd, r);
    else snprintf(full, sizeof full, "%s", r);
    sp_normalize_dots(full);
    sp_append_line(&list, &ll, &lcap, full, strlen(full));
  }
  return list;
}

/* The requires of a file's tree, in the tree's order, each resolved
   (sp_load_resolve), noted with the top-level statement it stands in, and
   kept with its call node, which flatten's LoadNode looks it up by
   (sp_graph_site_take). `stack` holds the nodes above the one visited,
   from the file's root. */
typedef struct { SpLoadGraph *g; int f, stmt; const pm_node_t *top; const pm_node_t **stack; int depth, cap; SpFileReturn ret; const SpPreFileCtx *pre; int in_pattern; int in_bo; int builtin; } SpSiteWalk;

/* The edge of a require whose path is no literal: the one file a known path
   names, as that literal does; the files a known set or the files beside
   this one name (SP_LOAD_SET); or open (SP_LOAD_SET too, `open`: any file
   of the program). */
/* Attach a pre-parsed SpGraphFile to graph slot `f` without moving its
   pm_parser_t in memory, or free it if slot `f` is already read or unused. */
static void sp_graph_attach_parsed(SpLoadGraph *g, int f, SpGraphFile *pre) {
  if (!pre) return;
  if (f >= 0) {
    SpGraphFile *r = sp_graph_rec(g, f);
    if (!r->read) {
      pre->dirs = r->dirs;
      pre->ndirs = r->ndirs;
      free(r);
      g->gf[f] = pre;
      return;
    }
  }
  sp_src_file_free(&pre->src);
  free(pre->text);
  free(pre->owned_path);
  free(pre);
}

/* Does the file an autoload of `path` from file `from` names parse? 1 when
   it names none (which the require edge reports as a require would), or
   when it parses cleanly — in which case `*pre_out` holds the parsed
   SpGraphFile so sp_graph_read does not read or parse it a second time. */
static int sp_load_parses(SpLoadGraph *g, int from, const char *path, SpGraphFile **pre_out) {
  char found[1024];
  int tier;
  if (!sp_load_find(g, from, path[0] == '/', path, found, sizeof found, &tier)) return 1;
  char *canon = sp_canonical_path(found);
  int existing = -1;
  for (int i = 0; i < g->nfile; i++) {
    if (strcmp(g->file[i], canon) == 0) {
      if (i < g->gfcap && g->gf[i] && g->gf[i]->read) { free(canon); return 1; }
      existing = i;
      break;
    }
  }
  int eff_tier = existing >= 0 ? sp_tier_merge(sp_load_tier(g, existing), tier) : tier;
  const char *decl_path = existing >= 0 ? g->found[existing] : found;
  size_t tlen = 0;
  char *text = sp_lib_text_appended(read_file_len(found, &tlen), &tlen, decl_path, eff_tier);
  if (!text) { free(canon); return 1; }
  SpGraphFile *pre = sp_xcalloc(1, sizeof *pre);
  pre->text = text;
  pre->text_len = tlen;
  pre->owned_path = canon;
  pre->read_tier = eff_tier;
  sp_src_file_parse(&pre->src, text, tlen, canon);
  pre->read = 1;
  if (pre->src.parser.error_list.size != 0) {
    sp_graph_attach_parsed(g, -1, pre);
    return 0;
  }
  *pre_out = pre;
  return 1;
}

/* The literal head and tail of an interpolated path (`"x/#{v}/n"`: "x/"
   and "/n"), kept on edge e: the parts before the first part only the run
   time knows and after the last, a require_relative's head (from, the
   requiring file) made absolute. Neither is kept when both are empty, or
   for a head a plain require reads against the current directory. */
static char *sp_pm_str_parts(const pm_node_list_t *ps, size_t from, size_t to) {
  size_t len = 0;
  for (size_t i = from; i < to; i++) len += pm_string_length(&((const pm_string_node_t *)ps->nodes[i])->unescaped);
  char *out = malloc(len + 1), *o = out;
  if (!out) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (size_t i = from; i < to; i++) {
    const pm_string_t *u = &((const pm_string_node_t *)ps->nodes[i])->unescaped;
    memcpy(o, pm_string_source(u), pm_string_length(u));
    o += pm_string_length(u);
  }
  *o = 0;
  return out;
}
/* Past the last "." or ".." segment of literal text t, which the path a require resolves drops (NULL: none) */
static const char *sp_after_dot_segment(const char *t) {
  const char *after = NULL;
  for (const char *p = t; *p; ) {
    const char *q = strchr(p, '/');
    size_t n = q ? (size_t)(q - p) : strlen(p);
    if ((n == 1 && p[0] == '.') || (n == 2 && p[0] == '.' && p[1] == '.')) after = p + n;
    if (!q) break;
    p = q + 1;
  }
  return after;
}
/* "a//b" names a/b once the require resolves it */
static void sp_squeeze_slashes(char *t) {
  char *o = t;
  for (const char *p = t; *p; p++)
    if (!(*p == '/' && o > t && o[-1] == '/')) *o++ = *p;
  *o = 0;
}
/* `File.join(dir, "persistence", "#{type}_persistence")` (aasm's require_persistence): the arguments joined by '/',
   each part no literal gives a gap. Only the literal after the last gap is kept, as the tail: a gap can hold "../"
   (or name a symlink's target) and climb out of any literal before it, so no head holds. */
static void sp_req_join_pattern(const pm_call_node_t *c, SpLoadEdge *e) {
  const pm_node_list_t *as = &c->arguments->arguments;
  char run[1024];
  size_t rl = 0;
  int gaps = 0;
  for (size_t i = 0; i < as->size; i++) {
    const pm_node_t *a = as->nodes[i], *const *ps = &a;
    size_t pn = 1;
    if (PM_NODE_TYPE(a) == PM_INTERPOLATED_STRING_NODE) {
      ps = (const pm_node_t *const *)((const pm_interpolated_string_node_t *)a)->parts.nodes;
      pn = ((const pm_interpolated_string_node_t *)a)->parts.size;
    }
    for (size_t k = 0; k < pn + (i > 0); k++) {
      const pm_node_t *q = k == 0 && i > 0 ? NULL : ps[k - (i > 0)];
      if (q && PM_NODE_TYPE(q) != PM_STRING_NODE) { gaps++; rl = 0; continue; }
      const pm_string_t *u = q ? &((const pm_string_node_t *)q)->unescaped : NULL;
      const char *t = u ? (const char *)pm_string_source(u) : "/";
      size_t tl = u ? pm_string_length(u) : 1;
      if (rl + tl >= sizeof run) return;
      memcpy(run + rl, t, tl);
      rl += tl;
    }
  }
  if (!gaps) return;
  run[rl] = 0;
  /* ("a//b" and "a/./b" name a/b once the require resolves the path: the tail holds past a dot segment) */
  sp_squeeze_slashes(run);
  const char *tail = sp_after_dot_segment(run) ? sp_after_dot_segment(run) : run;
  size_t tl = strlen(tail);
  if (tl >= 3 && strcmp(tail + tl - 3, ".rb") == 0) tl -= 3;
  /* (a tail of only '/' or nothing narrows nothing: the edge stays open) */
  if (!tl || (tl == 1 && tail[0] == '/')) return;
  e->pat_pre = sp_xstrdup("");
  e->pat_suf = sp_xmalloc(tl + 1);
  memcpy(e->pat_suf, tail, tl);
  e->pat_suf[tl] = '\0';
}
static void sp_req_pattern(const pm_node_t *arg, const char *from, SpLoadEdge *e) {
  if (!from && PM_NODE_TYPE(arg) == PM_CALL_NODE) {
    const pm_call_node_t *c = (const pm_call_node_t *)arg;
    if (sp_pm_path_call(g_parser, c) == SP_PM_PATH_JOIN) sp_req_join_pattern(c, e);
    return;
  }
  if (PM_NODE_TYPE(arg) != PM_INTERPOLATED_STRING_NODE) return;
  const pm_node_list_t *ps = &((const pm_interpolated_string_node_t *)arg)->parts;
  size_t h = 0, t = ps->size;
  while (h < ps->size && PM_NODE_TYPE(ps->nodes[h]) == PM_STRING_NODE) h++;
  while (t > h && PM_NODE_TYPE(ps->nodes[t - 1]) == PM_STRING_NODE) t--;
  if (h == ps->size) return;
  char *pre = sp_pm_str_parts(ps, 0, h), *suf = sp_pm_str_parts(ps, t, ps->size);
  size_t sl = strlen(suf);
  if (sl >= 3 && strcmp(suf + sl - 3, ".rb") == 0) suf[sl - 3] = 0;
  if (!pre[0] && !suf[0]) { free(pre); free(suf); return; }
  /* a require_relative's head is read from the requiring file's directory */
  if (from && pre[0] != '/') {
    const char *sl = strrchr(from, '/');
    size_t dl = sl ? (size_t)(sl - from) : 0, hl = strlen(pre);
    char *abs = malloc(dl + hl + 2);
    if (!abs) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    memcpy(abs, from, dl);
    abs[dl] = '/';
    memcpy(abs + dl + 1, pre, hl + 1);
    sp_normalize_dots(abs);
    free(pre);
    pre = abs;
  }
  else if (pre[0] == '.' || pre[0] == '~') { free(pre); free(suf); return; }
  e->pat_pre = pre;
  e->pat_suf = suf;
}
/* Can a require of a path with head pre and tail suf, whatever comes
   between, name file `path` (".rb" taken off) from some directory of the
   run-time $LOAD_PATH: path ends in suf, and has pre at its start for an
   absolute head, else after a '/', before that tail (a '/' they both have
   at the join may be one: "x//n" names x/n) */
static int sp_req_pattern_names(const char *pre, const char *suf, const char *path) {
  size_t pl = strlen(path), sl = strlen(suf), hl = strlen(pre);
  if (pl >= 3 && strcmp(path + pl - 3, ".rb") == 0) pl -= 3;
  if (sl > pl || strncmp(path + pl - sl, suf, sl) != 0) return 0;
  size_t tail = pl - sl;
  int join = hl && pre[hl - 1] == '/' && sl && suf[0] == '/';
  if (!hl) return 1;
  if (pre[0] == '/') return hl <= tail + (size_t)join && strncmp(path, pre, hl) == 0;
  for (size_t i = 0; i + hl <= tail + (size_t)join; i++)
    if (path[i] == '/' && i + 1 + hl <= pl && strncmp(path + i + 1, pre, hl) == 0 && i + 1 + hl <= tail + (size_t)join) return 1;
  return 0;
}

/* ---- the program's own `autoload` ----
 *
 * `autoload :X, path` loads `path` where the call runs, as a require of it
 * does: the call becomes a LoadNode. Which calls are Kernel's or Module's is
 * read from the trees alone, before any file is placed: a `def autoload`
 * (or `def self.autoload`) of the program takes the calls that reach it.
 * One whose body calls `super` is a wrapper around the registration (the
 * ActiveSupport::Autoload shape): a call it takes is a registration still,
 * of the path the call names. One without is a method like any other, and
 * a call that reaches it stays a call. A call the trees do not settle (it
 * may run a plain method of the program or the builtin) is refused, as is
 * a call to a wrapper that names no path.
 *
 * What is read: each def named autoload with the scope it stands in, each
 * class and module header with its superclass, each `extend` / `include`
 * whose receiver and arguments are constants, and the names constants are
 * assigned. Names are compared by their last segment. */
enum { AU_SELF_MAIN, AU_SELF_MOD, AU_SELF_INST, AU_SELF_ANY, AU_SELF_CONST };   /* CONST: the constant the call is written on */
enum { AU_OUT_REG, AU_OUT_WRAP, AU_OUT_CALL, AU_OUT_KEEP, AU_OUT_AMBIG, AU_OUT_NOPATH };   /* (CALL: the program's own method; KEEP: a call the program layer reads; AMBIG and NOPATH: refused, prog_refuse_loads) */
enum { AU_DEF_TOP, AU_DEF_INST, AU_DEF_SING, AU_DEF_META, AU_DEF_WILD };
typedef struct { int file, owner; char *name; int in_module, wrapper; } SpAuDef;
typedef struct { int file; char *name, *sup; int is_class, sup_open; } SpAuHeader;
typedef struct { int file; char *name, *mod; } SpAuMixin;   /* name NULL: a mixin the scan does not place */
typedef struct { int file; char *name, *alias; } SpAuConst;   /* alias: the constant it is assigned (`O = Object`) */
typedef struct { int file; const pm_node_t *call; SpAuSelf self; int out; } SpAuCall;   /* a call of another shape than a registration's */
static struct {
  SpAuDef *def; int ndef, cdef;
  SpAuHeader *hdr; int nhdr, chdr;
  SpAuMixin *mix; int nmix, cmix;
  SpAuConst *cw; int ncw, ccw;
  SpAuCall *call; int ncall, ccall;
  int query_named;   /* the program names a method `autoload?` */
} g_au;

static char *sp_au_dup(const char *s) {
  char *d = s ? strdup(s) : NULL;
  if (s && !d) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  return d;
}
static char *sp_au_leaf(const pm_node_t *n) {
  if (n && PM_NODE_TYPE(n) == PM_CONSTANT_READ_NODE) return cstr(((const pm_constant_read_node_t *)n)->name);
  if (n && PM_NODE_TYPE(n) == PM_CONSTANT_PATH_NODE) return cstr(((const pm_constant_path_node_t *)n)->name);
  return NULL;
}
static int sp_au_is_const(const pm_node_t *n) {
  return n && (PM_NODE_TYPE(n) == PM_CONSTANT_READ_NODE || PM_NODE_TYPE(n) == PM_CONSTANT_PATH_NODE);
}
/* Forget what file f gave (its sites are scanned again). */
static void sp_au_forget(int f) {
  int m = 0;
  for (int i = 0; i < g_au.ndef; i++) { if (g_au.def[i].file == f) free(g_au.def[i].name); else g_au.def[m++] = g_au.def[i]; }
  g_au.ndef = m; m = 0;
  for (int i = 0; i < g_au.nhdr; i++) { if (g_au.hdr[i].file == f) { free(g_au.hdr[i].name); free(g_au.hdr[i].sup); } else g_au.hdr[m++] = g_au.hdr[i]; }
  g_au.nhdr = m; m = 0;
  for (int i = 0; i < g_au.nmix; i++) { if (g_au.mix[i].file == f) { free(g_au.mix[i].name); free(g_au.mix[i].mod); } else g_au.mix[m++] = g_au.mix[i]; }
  g_au.nmix = m; m = 0;
  for (int i = 0; i < g_au.ncw; i++) { if (g_au.cw[i].file == f) { free(g_au.cw[i].name); free(g_au.cw[i].alias); } else g_au.cw[m++] = g_au.cw[i]; }
  g_au.ncw = m;
}
static void sp_au_reset(void) {
  for (int i = 0; i < g_au.ndef; i++) free(g_au.def[i].name);
  for (int i = 0; i < g_au.nhdr; i++) { free(g_au.hdr[i].name); free(g_au.hdr[i].sup); }
  for (int i = 0; i < g_au.nmix; i++) { free(g_au.mix[i].name); free(g_au.mix[i].mod); }
  for (int i = 0; i < g_au.ncw; i++) { free(g_au.cw[i].name); free(g_au.cw[i].alias); }
  for (int i = 0; i < g_au.ncall; i++) free(g_au.call[i].self.name);
  free(g_au.def); free(g_au.hdr); free(g_au.mix); free(g_au.cw); free(g_au.call);
  memset(&g_au, 0, sizeof g_au);
}
static void sp_au_add_def(int f, int owner, char *name, int in_module, int wrapper) {
  SP_VEC_ENSURE(g_au.def, g_au.cdef, g_au.ndef + 1, 8);
  g_au.def[g_au.ndef++] = (SpAuDef){ f, owner, name, in_module, wrapper };
}
static void sp_au_add_mixin(int f, char *name, char *mod) {
  SP_VEC_ENSURE(g_au.mix, g_au.cmix, g_au.nmix + 1, 8);
  g_au.mix[g_au.nmix++] = (SpAuMixin){ f, name, mod };
}
static int sp_au_name_in(const char *s, const char *const *set) {
  for (int i = 0; s && set[i]; i++) if (strcmp(s, set[i]) == 0) return 1;
  return 0;
}
/* Does a block of a call of this name run with another self? */
static int sp_au_block_rebinds(const pm_node_t *block, const pm_node_t *call) {
  static const char *const names[] = { "instance_eval", "instance_exec", "class_eval", "class_exec", "module_eval", "module_exec",
    "new", "define_method", "define_singleton_method", "refine", NULL };
  if (!call || PM_NODE_TYPE(call) != PM_CALL_NODE || ((const pm_call_node_t *)call)->block != block) return 1;
  char nb[40];
  return sp_name_buf(g_parser, ((const pm_call_node_t *)call)->name, nb, sizeof nb) && sp_au_name_in(nb, names);
}
/* The class or module whose body stack[0..depth) ends in (its innermost
   scope), for a def with (sing) or without a `self.` receiver, or for a
   statement of the body itself (stmt). */
static SpAuSelf sp_au_scope(const pm_node_t *const *stack, int depth, int sing, int stmt) {
  for (int i = depth - 1; i >= 0; i--) {
    const pm_node_t *a = stack[i];
    switch (PM_NODE_TYPE(a)) {
      case PM_BLOCK_NODE:
        if (sp_au_block_rebinds(a, i > 0 ? stack[i - 1] : NULL)) return (SpAuSelf){ AU_SELF_ANY, NULL };
        break;
      case PM_DEF_NODE: {
        if (!stmt) return (SpAuSelf){ AU_SELF_ANY, NULL };   /* (a def in a def) */
        const pm_def_node_t *d = (const pm_def_node_t *)a;
        if (!d->receiver) return sp_au_scope(stack, i, 0, 0);
        if (PM_NODE_TYPE(d->receiver) == PM_SELF_NODE) return sp_au_scope(stack, i, 1, 0);
        if (sp_au_is_const(d->receiver)) return (SpAuSelf){ AU_SELF_MOD, sp_au_leaf(d->receiver) };
        return (SpAuSelf){ AU_SELF_ANY, NULL };
      }
      case PM_CLASS_NODE: case PM_MODULE_NODE: {
        const pm_node_t *cp = PM_NODE_TYPE(a) == PM_CLASS_NODE ? ((const pm_class_node_t *)a)->constant_path : ((const pm_module_node_t *)a)->constant_path;
        char *leaf = sp_au_leaf(cp);
        if (!leaf) return (SpAuSelf){ AU_SELF_ANY, NULL };
        return (SpAuSelf){ stmt || sing ? AU_SELF_MOD : AU_SELF_INST, leaf };
      }
      case PM_SINGLETON_CLASS_NODE: {
        /* a def in `class << self` is the class's own; a statement there runs on its singleton class */
        if (stmt || sing || PM_NODE_TYPE(((const pm_singleton_class_node_t *)a)->expression) != PM_SELF_NODE) return (SpAuSelf){ AU_SELF_ANY, NULL };
        return sp_au_scope(stack, i, 1, 0);
      }
      default: break;
    }
  }
  if (stmt || sing) return (SpAuSelf){ AU_SELF_MAIN, NULL };
  return (SpAuSelf){ AU_SELF_INST, sp_au_dup("Object") };   /* (a def of the top level is Object's) */
}
/* What self is at an autoload call, by its receiver and where it stands. */
static SpAuSelf sp_au_call_self(const pm_node_t *const *stack, int depth, const pm_call_node_t *n) {
  if (n->receiver && sp_au_is_const(n->receiver)) return (SpAuSelf){ AU_SELF_CONST, sp_au_leaf(n->receiver) };
  if (n->receiver && PM_NODE_TYPE(n->receiver) != PM_SELF_NODE) return (SpAuSelf){ AU_SELF_ANY, NULL };
  return sp_au_scope(stack, depth, 0, 1);
}
/* The constant a path of constant reads names, as written ("A::B"; a
   leading `::` dropped); NULL for any other node. */
static char *sp_const_path_text(const pm_node_t *n) {
  const pm_constant_t *c;
  char *head = NULL;
  if (PM_NODE_TYPE(n) == PM_CONSTANT_READ_NODE) c = sp_pm_constant(g_parser, ((const pm_constant_read_node_t *)n)->name);
  else if (PM_NODE_TYPE(n) == PM_CONSTANT_PATH_NODE) {
    const pm_constant_path_node_t *p = (const pm_constant_path_node_t *)n;
    if (p->parent && !(head = sp_const_path_text(p->parent))) return NULL;
    c = sp_pm_constant(g_parser, p->name);
  }
  else return NULL;
  size_t hl = head ? strlen(head) + 2 : 0;
  char *s = sp_xmalloc(hl + c->length + 1);
  if (head) { memcpy(s, head, hl - 2); memcpy(s + hl - 2, "::", 2); free(head); }
  memcpy(s + hl, c->start, c->length);
  s[hl + c->length] = '\0';
  return s;
}
/* The constant C of `require ... unless defined?(C)` around require call
   `node` (stack: its ancestors, innermost last), a statement of a file's
   top level of its own: the require runs only where C is not defined.
   NULL for any other require. */
static char *sp_req_defined_guard(const pm_node_t *const *stack, int depth, const pm_node_t *node) {
  if (depth < 3 || PM_NODE_TYPE(stack[depth - 1]) != PM_STATEMENTS_NODE || PM_NODE_TYPE(stack[depth - 2]) != PM_UNLESS_NODE)
    return NULL;
  const pm_unless_node_t *u = (const pm_unless_node_t *)stack[depth - 2];
  if ((const pm_node_t *)u->statements != stack[depth - 1] || u->statements->body.size != 1 || u->statements->body.nodes[0] != node ||
      !u->predicate || PM_NODE_TYPE(u->predicate) != PM_DEFINED_NODE)
    return NULL;
  /* (at the file's top level, where the path is read from Object) */
  for (int k = 0; k < depth - 2; k++) {
    pm_node_type_t t = PM_NODE_TYPE(stack[k]);
    if (t != PM_PROGRAM_NODE && t != PM_STATEMENTS_NODE) return NULL;
  }
  return sp_const_path_text(((const pm_defined_node_t *)u->predicate)->value);
}
static bool sp_au_super_visit(const pm_node_t *node, void *data) {
  pm_node_type_t t = PM_NODE_TYPE(node);
  if (t == PM_SUPER_NODE || t == PM_FORWARDING_SUPER_NODE) *(int *)data = 1;
  return t != PM_DEF_NODE && t != PM_CLASS_NODE && t != PM_MODULE_NODE && t != PM_SINGLETON_CLASS_NODE;
}
static int sp_au_lit_is(const pm_node_t *n, const char *word) {
  const pm_string_t *u = NULL;
  if (n && PM_NODE_TYPE(n) == PM_SYMBOL_NODE) u = &((const pm_symbol_node_t *)n)->unescaped;
  else if (n && PM_NODE_TYPE(n) == PM_STRING_NODE) u = &((const pm_string_node_t *)n)->unescaped;
  return u && pm_string_length(u) == strlen(word) && memcmp(pm_string_source(u), word, strlen(word)) == 0;
}
/* Note what `node` of file f tells about the program's autoload methods
   (stack: its ancestors, innermost last). */
static void sp_au_note(int f, const pm_node_t *const *stack, int depth, const pm_node_t *node) {
  static const char *const object_names[] = { "Object", "Kernel", "BasicObject", NULL };
  static const char *const meta_names[] = { "Module", "Class", NULL };
  static const char *const definers[] = { "alias_method", "define_method", "define_singleton_method", "undef_method", "remove_method",
    "attr", "attr_reader", "attr_writer", "attr_accessor", "send", "__send__", "public_send", "method", "instance_method", "module_function", NULL };
  static const char *const mixers[] = { "extend", "include", "prepend", NULL };
  switch (PM_NODE_TYPE(node)) {
    case PM_DEF_NODE: {
      const pm_def_node_t *d = (const pm_def_node_t *)node;
      if (sp_pm_name_is(g_parser, d->name, "autoload?")) g_au.query_named = 1;
      if (!sp_pm_name_is(g_parser, d->name, "autoload")) return;
      int wrapper = 0;
      if (d->body) pm_visit_node(d->body, sp_au_super_visit, &wrapper);
      if (d->receiver && sp_au_is_const(d->receiver)) { sp_au_add_def(f, AU_DEF_SING, sp_au_leaf(d->receiver), 0, wrapper); return; }
      if (d->receiver && PM_NODE_TYPE(d->receiver) != PM_SELF_NODE) { sp_au_add_def(f, AU_DEF_WILD, NULL, 0, wrapper); return; }
      SpAuSelf o = sp_au_scope(stack, depth, d->receiver != NULL, 0);
      if (o.kind == AU_SELF_ANY) sp_au_add_def(f, AU_DEF_WILD, NULL, 0, wrapper);
      else if (o.kind == AU_SELF_MAIN || sp_au_name_in(o.name, object_names)) { free(o.name); sp_au_add_def(f, AU_DEF_TOP, NULL, 0, wrapper); }
      else if (o.kind == AU_SELF_MOD) sp_au_add_def(f, AU_DEF_SING, o.name, 0, wrapper);
      else if (sp_au_name_in(o.name, meta_names)) {   /* (in_module: Module's, which a module's own chain reaches too) */
        int of_module = strcmp(o.name, "Module") == 0;
        free(o.name);
        sp_au_add_def(f, AU_DEF_META, NULL, of_module, wrapper);
      }
      else {
        int in_module = 0;
        for (int i = depth - 1; i >= 0 && !in_module; i--) {
          if (PM_NODE_TYPE(stack[i]) == PM_CLASS_NODE) break;
          in_module = PM_NODE_TYPE(stack[i]) == PM_MODULE_NODE;
        }
        sp_au_add_def(f, AU_DEF_INST, o.name, in_module, wrapper);
      }
      return;
    }
    case PM_ALIAS_METHOD_NODE: {
      const pm_alias_method_node_t *a = (const pm_alias_method_node_t *)node;
      if (sp_au_lit_is(a->new_name, "autoload") || sp_au_lit_is(a->old_name, "autoload")) sp_au_add_def(f, AU_DEF_WILD, NULL, 0, 0);
      if (sp_au_lit_is(a->new_name, "autoload?") || sp_au_lit_is(a->old_name, "autoload?")) g_au.query_named = 1;
      return;
    }
    case PM_UNDEF_NODE: {
      const pm_undef_node_t *u = (const pm_undef_node_t *)node;
      for (size_t i = 0; i < u->names.size; i++)
        if (sp_au_lit_is(u->names.nodes[i], "autoload")) sp_au_add_def(f, AU_DEF_WILD, NULL, 0, 0);
      return;
    }
    case PM_CLASS_NODE: case PM_MODULE_NODE: {
      int is_class = PM_NODE_TYPE(node) == PM_CLASS_NODE;
      const pm_node_t *cp = is_class ? ((const pm_class_node_t *)node)->constant_path : ((const pm_module_node_t *)node)->constant_path;
      const pm_node_t *sup = is_class ? ((const pm_class_node_t *)node)->superclass : NULL;
      char *leaf = sp_au_leaf(cp);
      if (!leaf) return;
      SP_VEC_ENSURE(g_au.hdr, g_au.chdr, g_au.nhdr + 1, 16);
      g_au.hdr[g_au.nhdr++] = (SpAuHeader){ f, leaf, sp_au_leaf(sup), is_class, sup && !sp_au_is_const(sup) };
      return;
    }
    case PM_CONSTANT_WRITE_NODE: case PM_CONSTANT_PATH_WRITE_NODE: case PM_CONSTANT_OR_WRITE_NODE:
    case PM_CONSTANT_TARGET_NODE: case PM_CONSTANT_PATH_TARGET_NODE: case PM_CONSTANT_PATH_OR_WRITE_NODE: {
      char *leaf = NULL;
      switch (PM_NODE_TYPE(node)) {
        case PM_CONSTANT_WRITE_NODE: leaf = cstr(((const pm_constant_write_node_t *)node)->name); break;
        case PM_CONSTANT_OR_WRITE_NODE: leaf = cstr(((const pm_constant_or_write_node_t *)node)->name); break;
        case PM_CONSTANT_TARGET_NODE: leaf = cstr(((const pm_constant_target_node_t *)node)->name); break;
        case PM_CONSTANT_PATH_WRITE_NODE: leaf = sp_au_leaf((const pm_node_t *)((const pm_constant_path_write_node_t *)node)->target); break;
        case PM_CONSTANT_PATH_OR_WRITE_NODE: leaf = sp_au_leaf((const pm_node_t *)((const pm_constant_path_or_write_node_t *)node)->target); break;
        default: leaf = cstr(((const pm_constant_path_target_node_t *)node)->name); break;
      }
      if (!leaf) return;
      const pm_node_t *val = PM_NODE_TYPE(node) == PM_CONSTANT_WRITE_NODE ? ((const pm_constant_write_node_t *)node)->value :
                             PM_NODE_TYPE(node) == PM_CONSTANT_PATH_WRITE_NODE ? ((const pm_constant_path_write_node_t *)node)->value : NULL;
      SP_VEC_ENSURE(g_au.cw, g_au.ccw, g_au.ncw + 1, 16);
      g_au.cw[g_au.ncw++] = (SpAuConst){ f, leaf, sp_au_leaf(val) };
      return;
    }
    case PM_CALL_NODE: {
      const pm_call_node_t *n = (const pm_call_node_t *)node;
      char name[40];
      if (!sp_name_buf(g_parser, n->name, name, sizeof name)) return;
      size_t argc = n->arguments ? n->arguments->arguments.size : 0;
      const pm_node_t *const *argv = argc ? (const pm_node_t *const *)n->arguments->arguments.nodes : NULL;
      if (sp_au_name_in(name, definers)) {   /* a method named autoload made, removed or reached by its name */
        for (size_t i = 0; i < argc; i++) if (sp_au_lit_is(argv[i], "autoload?")) g_au.query_named = 1;
        for (size_t i = 0; i < argc; i++)
          if (sp_au_lit_is(argv[i], "autoload")) { sp_au_add_def(f, AU_DEF_WILD, NULL, 0, 0); break; }
        return;
      }
      if (!sp_au_name_in(name, mixers)) return;
      /* whose chain the mixin joins: X's own (`extend` in X's body, `X.extend`,
         `include` in X's `class << self`), or X's instances' (`include` at
         the top level joins Object's) */
      char *to = NULL;
      int own = strcmp(name, "extend") == 0;
      if (n->receiver && sp_au_is_const(n->receiver)) { if (own) to = sp_au_leaf(n->receiver); else return; }
      else if (n->receiver && PM_NODE_TYPE(n->receiver) != PM_SELF_NODE) { sp_au_add_mixin(f, NULL, NULL); return; }
      else {
        int i = depth - 1;
        while (i >= 0 && (PM_NODE_TYPE(stack[i]) == PM_STATEMENTS_NODE || PM_NODE_TYPE(stack[i]) == PM_BEGIN_NODE ||
                          PM_NODE_TYPE(stack[i]) == PM_ARGUMENTS_NODE || PM_NODE_TYPE(stack[i]) == PM_PROGRAM_NODE)) i--;
        if (i < 0) to = sp_au_dup("Object");   /* (main: its own chain and Object's instances') */
        else if (PM_NODE_TYPE(stack[i]) == PM_CLASS_NODE || PM_NODE_TYPE(stack[i]) == PM_MODULE_NODE) {
          if (!own) return;   /* (an include reaches instances: every instance def counts for them) */
          SpAuSelf o = sp_au_scope(stack, i + 1, 0, 1);
          if (o.kind != AU_SELF_MOD) { free(o.name); sp_au_add_mixin(f, NULL, NULL); return; }
          to = o.name;
        }
        else if (PM_NODE_TYPE(stack[i]) == PM_SINGLETON_CLASS_NODE && !own &&
                 PM_NODE_TYPE(((const pm_singleton_class_node_t *)stack[i])->expression) == PM_SELF_NODE) {
          SpAuSelf o = sp_au_scope(stack, i, 0, 1);
          if (o.kind == AU_SELF_MAIN) to = sp_au_dup("Object");
          else if (o.kind == AU_SELF_MOD) to = o.name;
          else { free(o.name); sp_au_add_mixin(f, NULL, NULL); return; }
        }
        else { sp_au_add_mixin(f, NULL, NULL); return; }
      }
      for (size_t i = 0; i < argc; i++) {
        if (PM_NODE_TYPE(argv[i]) == PM_SELF_NODE) sp_au_add_mixin(f, sp_au_dup(to), sp_au_dup(to));
        else if (sp_au_is_const(argv[i])) sp_au_add_mixin(f, sp_au_dup(to), sp_au_leaf(argv[i]));
        else sp_au_add_mixin(f, NULL, NULL);
      }
      free(to);
      return;
    }
    default: return;
  }
}

typedef struct { int n, wrap, plain, sure; } SpAuReach;
static void sp_au_reach_add(SpAuReach *r, const SpAuDef *d) { r->n++; if (d->wrapper) r->wrap++; else r->plain++; }
/* The defs of `owner` kind (and name, where one is given; modules only with in_module) */
static int sp_au_reach_defs(SpAuReach *r, int owner, const char *name, int in_module) {
  int n = 0;
  for (int i = 0; i < g_au.ndef; i++) {
    const SpAuDef *d = &g_au.def[i];
    if (d->owner != owner || (name && (!d->name || strcmp(d->name, name) != 0)) || (in_module && !d->in_module)) continue;
    sp_au_reach_add(r, d);
    n++;
  }
  return n;
}
/* The instance defs of the modules joined to `name`'s own chain */
static int sp_au_reach_mixins(SpAuReach *r, const char *name) {
  int n = 0;
  for (int i = 0; i < g_au.nmix; i++)
    if (g_au.mix[i].name && strcmp(g_au.mix[i].name, name) == 0) n += sp_au_reach_defs(r, AU_DEF_INST, g_au.mix[i].mod, 0);
  return n;
}
/* The outcome of an autoload call whose self is `self`: the defs of the
   program it may run, and whether it surely runs one of them. */
static int sp_au_outcome(const SpAuSelf *self0) {
  SpAuSelf named = *self0;
  const SpAuSelf *self = &named;
  int kind = self->kind;
  if (kind == AU_SELF_CONST) {
    /* a constant the program assigns holds any value, a module or not: the
       call stays one, which the program layer reads (a value no module can
       be raises NoMethodError; any other is refused). One it only opens as
       a class or module, or does not name (a builtin's), is a module, and
       so is one assigned such a constant and nothing else (`O = Object`). */
    const char *alias = NULL;
    for (int i = 0; i < g_au.ncw; i++) {
      if (strcmp(g_au.cw[i].name, self->name) != 0) continue;
      if (!g_au.cw[i].alias || (alias && strcmp(alias, g_au.cw[i].alias) != 0)) return AU_OUT_KEEP;
      alias = g_au.cw[i].alias;
    }
    for (int i = 0; alias && i < g_au.ncw; i++) if (strcmp(g_au.cw[i].name, alias) == 0) return AU_OUT_KEEP;
    if (alias) named.name = (char *)alias;
    kind = AU_SELF_MOD;
  }
  if (!g_au.ndef) return AU_OUT_REG;
  SpAuReach r = { 0, 0, 0, 0 };
  int loose = 0;
  for (int i = 0; i < g_au.nmix; i++) loose |= !g_au.mix[i].name;
  sp_au_reach_defs(&r, AU_DEF_WILD, NULL, 0);
  if (kind == AU_SELF_ANY) {
    for (int i = 0; i < g_au.ndef; i++) if (g_au.def[i].owner != AU_DEF_WILD) sp_au_reach_add(&r, &g_au.def[i]);
  }
  else if (kind == AU_SELF_MAIN) {
    r.sure = sp_au_reach_defs(&r, AU_DEF_TOP, NULL, 0) > 0;
    if (loose) sp_au_reach_defs(&r, AU_DEF_INST, NULL, 1);
    else sp_au_reach_mixins(&r, "Object") , sp_au_reach_mixins(&r, "Kernel");
  }
  else if (kind == AU_SELF_INST) {
    /* an instance of the class, of a subclass, or of a module's includer: any instance def, then Object's */
    int own = sp_au_reach_defs(&r, AU_DEF_INST, self->name, 0);
    for (int i = 0; i < g_au.ndef; i++) {
      const SpAuDef *d = &g_au.def[i];
      if (d->owner == AU_DEF_INST && (!d->name || strcmp(d->name, self->name) != 0)) sp_au_reach_add(&r, d);
    }
    int top = sp_au_reach_defs(&r, AU_DEF_TOP, NULL, 0);
    r.sure = own > 0 || top > 0;
    /* (a module's method runs on the module too, where it extends itself) */
    int is_class = 0, is_module = strcmp(self->name, "Object") != 0;
    for (int i = 0; i < g_au.nhdr; i++) if (strcmp(g_au.hdr[i].name, self->name) == 0 && g_au.hdr[i].is_class) is_class = 1;
    if (is_module && !is_class) { if (sp_au_reach_defs(&r, AU_DEF_SING, NULL, 0) + sp_au_reach_defs(&r, AU_DEF_META, NULL, 0)) r.sure = 0; }
  }
  else {
    /* a class or module X: its own singleton defs, the modules it extends,
       then its superclasses' the same way, then Module's and Class's */
    char *cur = sp_au_dup(self->name);
    int open = 0, done = 0;
    /* (one the program also assigns may be a class made at run time, of any superclass) */
    for (int i = 0; i < g_au.ncw; i++) open |= strcmp(g_au.cw[i].name, self->name) == 0;
    for (int hop = 0; cur && !done && !open && hop < 64; hop++) {
      int here = sp_au_reach_defs(&r, AU_DEF_SING, cur, 0);
      if (!here) here = sp_au_reach_mixins(&r, cur);
      if (here) { r.sure = 1; done = 1; break; }
      const char *sup = NULL;
      int found = 0, has_sup = 0;
      for (int i = 0; i < g_au.nhdr && !open; i++) {
        const SpAuHeader *h = &g_au.hdr[i];
        if (strcmp(h->name, cur) != 0) continue;
        found = 1;
        if (h->sup_open) open = 1;
        else if (h->sup) { if (sup && strcmp(sup, h->sup) != 0) open = 1; sup = h->sup; has_sup = 1; }
      }
      if (open || !found || !has_sup) break;
      char *next = sp_au_dup(sup);
      free(cur);
      cur = next;
    }
    free(cur);
    if (!done) {
      if (open) { sp_au_reach_defs(&r, AU_DEF_SING, NULL, 0); sp_au_reach_defs(&r, AU_DEF_INST, NULL, 1); }
      else if (loose) sp_au_reach_defs(&r, AU_DEF_INST, NULL, 1);
      /* (Class's methods are not a module's: one the program only opens with `module`) */
      int is_class = 0, is_module = 0;
      for (int i = 0; i < g_au.nhdr; i++)
        if (strcmp(g_au.hdr[i].name, self->name) == 0) { if (g_au.hdr[i].is_class) is_class = 1; else is_module = 1; }
      int meta = sp_au_reach_defs(&r, AU_DEF_META, NULL, is_module && !is_class);
      r.sure = meta > 0 && r.n == meta;
    }
  }
  if (!r.n) return AU_OUT_REG;
  if (!r.plain) return AU_OUT_WRAP;
  if (!r.wrap && r.sure) return AU_OUT_CALL;
  return AU_OUT_AMBIG;
}

/* ---- the plugins RubyGems finds ----
 *
 * `Gem.find_files("minitest/*_plugin.rb").each { |path| require path }`:
 * RubyGems answers the files the glob names under each directory of the load
 * path, and the require loads one of them. A compiled program finds those of
 * its own files (desugar_gem_find_files), so the require names one of them:
 * the set the glob's head and tail name, not any file. A glob of one `*`, in
 * its last segment. */

/* The glob of `Gem.find_files(GLOB).each { |p| ... }` (find_latest_files,
   each_with_index) when scope `si` is such a block whose first parameter is
   `want`, else NULL */
static const pm_string_t *sp_gem_files_glob(const SpReqCtx *x, int si, pm_constant_id_t want) {
  const pm_node_t *s = x->stack[si];
  if (si < 1 || PM_NODE_TYPE(s) != PM_BLOCK_NODE || PM_NODE_TYPE(x->stack[si - 1]) != PM_CALL_NODE) return NULL;
  const pm_call_node_t *c = (const pm_call_node_t *)x->stack[si - 1];
  const pm_node_t *bp = ((const pm_block_node_t *)s)->parameters;
  char name[24];
  if (c->block != s || c->arguments || !c->receiver || PM_NODE_TYPE(c->receiver) != PM_CALL_NODE ||
      !sp_name_buf(x->pp, c->name, name, sizeof name) || !is_each_or_index(name) || !bp ||
      PM_NODE_TYPE(bp) != PM_BLOCK_PARAMETERS_NODE) return NULL;
  const pm_call_node_t *ff = (const pm_call_node_t *)c->receiver;
  const pm_node_t *gem = ff->receiver;
  if (!gem || ff->block || !ff->arguments || ff->arguments->arguments.size < 1 || ff->arguments->arguments.size > 2 ||
      !sp_name_buf(x->pp, ff->name, name, sizeof name) || (strcmp(name, "find_files") && strcmp(name, "find_latest_files")))
    return NULL;
  pm_constant_id_t gid = PM_NODE_TYPE(gem) == PM_CONSTANT_READ_NODE ? ((const pm_constant_read_node_t *)gem)->name
                       : PM_NODE_TYPE(gem) == PM_CONSTANT_PATH_NODE && !((const pm_constant_path_node_t *)gem)->parent
                         ? ((const pm_constant_path_node_t *)gem)->name : 0;
  if (!gid || !sp_pm_name_is(x->pp, gid, "Gem")) return NULL;
  const pm_node_t *glob = ff->arguments->arguments.nodes[0];
  const pm_parameters_node_t *pa = ((const pm_block_parameters_node_t *)bp)->parameters;
  if (PM_NODE_TYPE(glob) != PM_STRING_NODE || !pa || !pa->requireds.size ||
      PM_NODE_TYPE(pa->requireds.nodes[0]) != PM_REQUIRED_PARAMETER_NODE ||
      ((const pm_required_parameter_node_t *)pa->requireds.nodes[0])->name != want) return NULL;
  return &((const pm_string_node_t *)glob)->unescaped;
}

/* When local `rd` of a require is the parameter of such a loop and nothing
   else writes it: the glob's head and tail around its `*` (".rb" off) as the
   edge's pattern, which flatten narrows to the program's files it names
   (sp_graph_site_take), and 1; 0 otherwise. */
static int sp_gem_glob_pattern(const SpReqCtx *x, const pm_local_variable_read_node_t *rd, SpLoadEdge *e) {
  int si = -1, hop = 0;
  for (int i = x->depth - 1; i >= 0 && si < 0; i--) {
    pm_node_type_t t = PM_NODE_TYPE(x->stack[i]);
    if (!sp_scope_node(t)) continue;
    if (hop++ == (int)rd->depth) si = i;
    else if (t != PM_BLOCK_NODE && t != PM_LAMBDA_NODE) break;
  }
  const pm_string_t *gs = si >= 0 ? sp_gem_files_glob(x, si, rd->name) : NULL;
  if (!gs) return 0;
  SpLocalScan sc = { rd->name, 0, 0, 0, 0, NULL, NULL, (const pm_node_t *)rd, NULL };
  const pm_node_t *body = sp_scope_body(x->stack[si]);
  if (body) pm_visit_node(body, sp_local_scan, &sc);
  if (sc.other || sc.nwrite) return 0;
  char glob[512];
  size_t gl = pm_string_length(gs);
  if (gl == 0 || gl >= sizeof glob) return 0;
  memcpy(glob, pm_string_source(gs), gl);
  glob[gl] = 0;
  if (gl > 3 && strcmp(glob + gl - 3, ".rb") == 0) glob[gl -= 3] = 0;
  /* (one `*`, in the last segment; no other pattern, no absolute or relative head) */
  char *star = strchr(glob, '*'), *seg = strrchr(glob, '/');
  if (!star || strchr(star + 1, '*') || strpbrk(glob, "?[{\\") || (seg && seg > star) || glob[0] == '/' || glob[0] == '.')
    return 0;
  *star = 0;
  e->pat_pre = sp_xstrdup(glob);
  e->pat_suf = sp_xstrdup(star + 1);
  return 1;
}

/* ---- a require in a method that takes the path ----
 *
 * `def load_it(name) = require(name)`: the path is what a caller passes. The
 * require stays open (it may name any file of the program), and the files the
 * program's calls name are made files of it: each call of the method's name,
 * whatever its receiver, is one of the wrapper's, and the paths its argument
 * takes (sp_req_values) go through the require's own expression, resolved as
 * that require would. A caller that passes its own parameter on is a wrapper
 * in turn where its receiver can be the method's (sp_req_recv_reaches), noted
 * once for each such call, and a path goes from one to the next by the called
 * name (sp_req_wrap_pass). A call the walk met before the
 * wrapper is met again, as a new wrapper has the files walked once more
 * (sp_parse_graph). */
typedef struct {
  int f, dead;                  /* the file; its tree was freed */
  int edge, to_pos;             /* the require's edge, or (-1) an argument of a call of method `to` */
  const pm_parser_t *pp;
  const pm_node_t *arg;         /* what the method hands on */
  char *name, *param, *to;      /* the method's name, and the parameter `arg` reads */
  int pos;                      /* ... which is this one of the required ones */
  char **seen; int nseen, cseen;   /* the paths one value of a call has given it */
  int told, told_long;
  int reach;                    /* the receivers besides self that can be the method's (SP_REQ_ON_*) */
  pm_constant_id_t owner;       /* the name of the method's class or module, in `pp`'s pool; 0 at the top */
  int next;                     /* the next one in the name's chain, plus one */
} SpReqWrap;
enum { SP_REQ_ON_CONST = 1, SP_REQ_ON_NEW = 2, SP_REQ_MIXIN = 4, SP_REQ_OWNED = 8, SP_REQ_NAMES = 1024 };
/* (of a method that calls itself with another path each time; an argument may be longer than the path made of it) */
enum { SP_REQ_WRAP_PATHS = 1024, SP_REQ_WRAP_LONGEST = 65536, SP_REQ_FILE_LONGEST = 1023 };
static struct { SpReqWrap *v; int n, cap, fresh, head[SP_REQ_NAMES], tail[SP_REQ_NAMES]; } g_rw;   /* (a chain for each name, oldest first) */

static unsigned sp_req_name_key(const char *s, size_t n) {
  unsigned h = 2166136261u;
  for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 16777619u;
  return h % SP_REQ_NAMES;
}
/* The first wrapper in the chain of `name`, or -1; the one after `k` is g_rw.v[k].next - 1 */
static int sp_req_wrap_first(const char *name, size_t n) { return g_rw.head[sp_req_name_key(name, n)] - 1; }
/* (the next value gives each wrapper its paths anew: the load path may be another one) */
static void sp_req_wrap_unsee(void) {
  for (int i = 0; i < g_rw.n; i++) {
    for (int k = 0; k < g_rw.v[i].nseen; k++) free(g_rw.v[i].seen[k]);
    g_rw.v[i].nseen = 0;
  }
}
static void sp_req_wrap_reset(void) {
  sp_req_wrap_unsee();
  for (int i = 0; i < g_rw.n; i++) { free(g_rw.v[i].name); free(g_rw.v[i].param); free(g_rw.v[i].to); free(g_rw.v[i].seen); }
  free(g_rw.v);
  memset(&g_rw, 0, sizeof g_rw);
}
/* file f's tree is freed, to be read again */
static void sp_req_wrap_forget(int f) {
  for (int i = 0; i < g_rw.n; i++) if (g_rw.v[i].f == f) g_rw.v[i].dead = 1;
}

/* The scope local `rd` of a node at `x` belongs to, or NULL */
static const pm_node_t *sp_req_scope(const SpReqCtx *x, const pm_local_variable_read_node_t *rd) {
  int hop = 0;
  for (int i = x->depth - 1; i >= 0; i--) {
    pm_node_type_t t = PM_NODE_TYPE(x->stack[i]);
    if (!sp_scope_node(t)) continue;
    if (hop++ == (int)rd->depth) return x->stack[i];
    if (t != PM_BLOCK_NODE && t != PM_LAMBDA_NODE) return NULL;
  }
  return NULL;
}
/* The one expression local `arg` is assigned in its scope, when `arg` is such
   a read of the innermost scope; else `arg` */
static const pm_node_t *sp_req_local_value(const SpReqCtx *x, const pm_node_t *arg) {
  if (PM_NODE_TYPE(arg) != PM_LOCAL_VARIABLE_READ_NODE) return arg;
  const pm_local_variable_read_node_t *rd = (const pm_local_variable_read_node_t *)arg;
  const pm_node_t *s = rd->depth == 0 ? sp_req_scope(x, rd) : NULL, *body = s ? sp_scope_body(s) : NULL;
  if (!body) return arg;
  SpParamScan ps = { rd->name, 0 };
  if (sp_scope_params(s)) pm_visit_node(sp_scope_params(s), sp_param_binds, &ps);
  SpLocalScan sc = { rd->name, 0, 0, 0, 0, NULL, NULL, NULL, NULL };
  pm_visit_node(body, sp_local_scan, &sc);
  return !ps.found && !sc.other && sc.nwrite == 1 && sc.val ? sc.val : arg;
}

/* The last name of constant `n`, or 0 of another node */
static pm_constant_id_t sp_req_const_name(const pm_node_t *n) {
  if (n && PM_NODE_TYPE(n) == PM_CONSTANT_READ_NODE) return ((const pm_constant_read_node_t *)n)->name;
  if (n && PM_NODE_TYPE(n) == PM_CONSTANT_PATH_NODE) return ((const pm_constant_path_node_t *)n)->name;
  return 0;
}

/* 1 for `Class.new { ... }`, 2 for `Module.new { ... }`, 0 otherwise */
static int sp_req_builder_call(const pm_parser_t *p, const pm_node_t *n, const pm_node_t *blk) {
  if (!n || PM_NODE_TYPE(n) != PM_CALL_NODE) return 0;
  const pm_call_node_t *c = (const pm_call_node_t *)n;
  if (c->block != blk || !c->receiver || !sp_pm_name_is(p, c->name, "new")) return 0;
  pm_constant_id_t cid = sp_req_const_name(c->receiver);
  if (!cid) return 0;
  if (PM_NODE_TYPE(c->receiver) == PM_CONSTANT_PATH_NODE &&
      ((const pm_constant_path_node_t *)c->receiver)->parent != NULL) {
    pm_constant_id_t pid = sp_req_const_name(((const pm_constant_path_node_t *)c->receiver)->parent);
    if (!pid || !sp_pm_name_is(p, pid, "Object")) return 0;
  }
  if (sp_pm_name_is(p, cid, "Class")) return 1;
  if (sp_pm_name_is(p, cid, "Module")) return 2;
  return 0;
}

/* Notes the method around `x` as a wrapper, where `arg` reads one local and
   that is a required parameter the method assigns nowhere: of the require of
   edge `edge`, or (-1) of method `to`, given `arg` as its argument to_pos */
static void sp_req_wrap_note(const SpReqCtx *x, int f, const pm_node_t *arg, int edge, const char *to, int to_pos) {
  SpReads rs = { { NULL }, 0, 0 };
  pm_visit_node(arg, sp_reads_visit, &rs);
  if (rs.bad || rs.n != 1) return;
  const pm_node_t *s = sp_req_scope(x, rs.rd[0]);
  if (!s || PM_NODE_TYPE(s) != PM_DEF_NODE) return;
  const pm_def_node_t *d = (const pm_def_node_t *)s;
  int pos = -1;
  for (size_t i = 0; d->parameters && i < d->parameters->requireds.size; i++) {
    const pm_node_t *p = d->parameters->requireds.nodes[i];
    if (PM_NODE_TYPE(p) == PM_REQUIRED_PARAMETER_NODE && ((const pm_required_parameter_node_t *)p)->name == rs.rd[0]->name) pos = (int)i;
  }
  if (pos < 0) return;
  SpLocalScan sc = { rs.rd[0]->name, 0, 0, 0, 0, NULL, NULL, NULL, NULL };
  if (d->body) pm_visit_node(d->body, sp_local_scan, &sc);
  if (sc.nwrite || sc.other) return;
  char *name = sp_pool_str(x->pp, d->name);
  for (int k = sp_req_wrap_first(name, strlen(name)); k >= 0; k = g_rw.v[k].next - 1) {
    const SpReqWrap *q = &g_rw.v[k];
    if (!q->dead && q->arg == arg && q->edge == edge && q->to_pos == to_pos && (edge >= 0 || strcmp(q->to, to) == 0)) { free(name); return; }
  }
  SP_VEC_ENSURE(g_rw.v, g_rw.cap, g_rw.n + 1, 8);
  SpReqWrap *q = &g_rw.v[g_rw.n++];
  /* (a constant reaches a `def self.` and a module's method; `Const.new` an instance's; either, of whatever name, a mixin's) */
  int reach = d->receiver ? (SP_REQ_ON_CONST | SP_REQ_OWNED) : SP_REQ_ON_NEW;
  pm_constant_id_t owner = d->receiver ? sp_req_const_name(d->receiver) : 0;
  int walk = !d->receiver || PM_NODE_TYPE(d->receiver) == PM_SELF_NODE;
  for (int i = x->depth - 1; walk && i >= 0; i--) {
    pm_node_type_t t = PM_NODE_TYPE(x->stack[i]);
    if (t == PM_SINGLETON_CLASS_NODE) {
      const pm_node_t *expr = ((const pm_singleton_class_node_t *)x->stack[i])->expression;
      reach = SP_REQ_ON_CONST | SP_REQ_OWNED;
      if (!owner) owner = sp_req_const_name(expr);
      if (owner || !expr || PM_NODE_TYPE(expr) != PM_SELF_NODE) break;
      continue;
    }
    if (t == PM_BLOCK_NODE && i > 0) {
      int b = sp_req_builder_call(x->pp, x->stack[i - 1], x->stack[i]);
      if (!b) continue;
      reach |= SP_REQ_OWNED;
      if (b == 2) reach |= SP_REQ_ON_CONST | (reach & SP_REQ_ON_NEW ? SP_REQ_MIXIN : 0);
      if (!owner && i >= 2) {
        const pm_node_t *p = x->stack[i - 2];
        if (PM_NODE_TYPE(p) == PM_CONSTANT_WRITE_NODE &&
            ((const pm_constant_write_node_t *)p)->value == x->stack[i - 1])
          owner = ((const pm_constant_write_node_t *)p)->name;
        else if (PM_NODE_TYPE(p) == PM_CONSTANT_PATH_WRITE_NODE &&
                 ((const pm_constant_path_write_node_t *)p)->value == x->stack[i - 1])
          owner = sp_req_const_name((const pm_node_t *)((const pm_constant_path_write_node_t *)p)->target);
      }
      break;
    }
    if (t != PM_CLASS_NODE && t != PM_MODULE_NODE) continue;
    reach |= SP_REQ_OWNED;
    if (t == PM_MODULE_NODE) reach |= SP_REQ_ON_CONST | (reach & SP_REQ_ON_NEW ? SP_REQ_MIXIN : 0);
    if (!owner) owner = sp_req_const_name(t == PM_MODULE_NODE ? ((const pm_module_node_t *)x->stack[i])->constant_path
                                                             : ((const pm_class_node_t *)x->stack[i])->constant_path);
    break;
  }
  *q = (SpReqWrap){ f, 0, edge, to_pos, x->pp, arg, name, sp_pool_str(x->pp, rs.rd[0]->name),
                    edge < 0 ? sp_xstrdup(to) : NULL, pos, NULL, 0, 0, 0, 0, reach, owner, 0 };
  unsigned h = sp_req_name_key(name, strlen(name));
  if (g_rw.tail[h]) g_rw.v[g_rw.tail[h] - 1].next = g_rw.n;
  else g_rw.head[h] = g_rw.n;
  g_rw.tail[h] = g_rw.n;
  g_rw.fresh = 1;
}

/* The values `arg` may take: the paths sp_req_paths knows, or those of each
   arm of a conditional; and the arms no value is known for (`open`). The
   value of a local is walked once, however many arms read it, and one
   written from itself ends */
typedef struct { const pm_node_t **v; int n, cap; const pm_node_t **local; int nlocal, clocal; } SpReqArms;
static void sp_req_values(const SpReqCtx *x, const pm_node_t *arg, SpPaths *out, SpReqArms *open) {
  static SpPaths kv;   /* (empty again before an arm is walked) */
  if (!arg) return;
  memset(&kv, 0, sizeof kv);
  sp_req_paths(x, arg, &kv);
  for (int i = 0; i < kv.n && !kv.open; i++) {
    if (out->n == sp_paths_max) { sp_paths_over = 1; break; }
    sp_paths_add(out, kv.v[i], strlen(kv.v[i]));
  }
  int known = !kv.open;
  sp_paths_free(&kv);
  if (known) return;
  const pm_node_t *v = sp_req_local_value(x, arg);
  if (v != arg) {
    for (int i = 0; i < open->nlocal; i++) if (open->local[i] == v) return;
    SP_VEC_ENSURE(open->local, open->clocal, open->nlocal + 1, 8);
    open->local[open->nlocal++] = v;
    sp_req_values(x, v, out, open);
    return;
  }
  switch (PM_NODE_TYPE(arg)) {
    case PM_PARENTHESES_NODE: sp_req_values(x, ((const pm_parentheses_node_t *)arg)->body, out, open); return;
    case PM_STATEMENTS_NODE: {
      const pm_node_list_t *l = &((const pm_statements_node_t *)arg)->body;
      if (l->size) sp_req_values(x, l->nodes[l->size - 1], out, open);
      return;
    }
    case PM_IF_NODE:
      sp_req_values(x, (const pm_node_t *)((const pm_if_node_t *)arg)->statements, out, open);
      sp_req_values(x, ((const pm_if_node_t *)arg)->subsequent, out, open);
      return;
    case PM_UNLESS_NODE:
      sp_req_values(x, (const pm_node_t *)((const pm_unless_node_t *)arg)->statements, out, open);
      sp_req_values(x, (const pm_node_t *)((const pm_unless_node_t *)arg)->else_clause, out, open);
      return;
    case PM_ELSE_NODE: sp_req_values(x, (const pm_node_t *)((const pm_else_node_t *)arg)->statements, out, open); return;
    case PM_CASE_NODE: {
      const pm_case_node_t *c = (const pm_case_node_t *)arg;
      for (size_t i = 0; i < c->conditions.size; i++)
        if (PM_NODE_TYPE(c->conditions.nodes[i]) == PM_WHEN_NODE)
          sp_req_values(x, (const pm_node_t *)((const pm_when_node_t *)c->conditions.nodes[i])->statements, out, open);
      sp_req_values(x, (const pm_node_t *)c->else_clause, out, open);
      return;
    }
    default:
      SP_VEC_ENSURE(open->v, open->cap, open->n + 1, 8);
      open->v[open->n++] = arg;
      return;
  }
}

/* All the values of `arg`; what is left out is told, once for `told` (a
   method's calls share one, a require written out has its own) */
static void sp_req_all_values(const SpReqCtx *x, const pm_node_t *arg, SpPaths *out, SpReqArms *open, int *told) {
  sp_paths_max = SP_REQ_WORDS;
  sp_paths_over = 0;
  sp_req_values(x, arg, out, open);
  free(open->local);
  sp_paths_max = SP_REQ_MAX;
  if (!sp_paths_over || *told) return;
  *told = 1;
  fprintf(stderr, "spinel: warning: a require is given more than %d paths at one place; the files of the others are not part of the program\n", SP_REQ_WORDS);
}

/* The file the open require of edge `e` loads for `path`, made a file of the
   program and one the require is known to name: no other may name it. Of a
   library without a file, the name */
static void sp_req_file(SpLoadGraph *g, int e, const char *path) {
  int to = -1, f = g->edge[e].from, rel = !g->edge[e].plain || path[0] == '/';
  if (!path[0] || (rel && !sp_beside_file(g, f, path))) return;
  int how = sp_load_target(g, f, rel, path, &to);
  SpLoadEdge *q = &g->edge[e];
  if (how == SP_LOAD_NATIVE || how == SP_LOAD_CORE) {
    size_t n = q->fileless ? strlen(q->fileless) : 0, m = strlen(path) + 3;
    char *line = sp_xmalloc(m);
    snprintf(line, m, "%c%s\n", how == SP_LOAD_NATIVE ? 'n' : 'c', path);
    if (!strchr(path, '\n') && !(n && strstr(q->fileless, line))) {
      q->fileless = sp_xrealloc(q->fileless, n + m);
      memcpy(q->fileless + n, line, m);
    }
    free(line);
  }
  if (how != SP_LOAD_FILE || to <= 0) return;
  for (int i = 0; i < q->ncand; i++) if (q->cand[i] == to) return;
  q->cand = sp_xrealloc(q->cand, sizeof(int) * (size_t)(q->ncand + 1));
  q->cand[q->ncand++] = to;
}

/* The directory of file `f`, as sp_req_paths takes it */
static char *sp_req_dir(const SpLoadGraph *g, int f) {
  char *dir = sp_xstrdup(g->file[f]), *sl = strrchr(dir, '/');
  if (sl) *sl = 0;
  return dir;
}

/* `path` handed to each wrapper named `name` as its argument `pos`, on to the
   requires at the end of their calls: a wrapper takes a path once. One too
   many is told, where it is short enough to name a file */
typedef struct { const char *name; int pos; char *path; int written; } SpReqPass;
static void sp_req_wrap_pass(SpLoadGraph *g, const char *name, int pos, const char *path) {
  SpReqPass *todo = NULL;
  int n = 0, cap = 0, nw = g_rw.n;
  sp_req_wrap_unsee();
  SP_VEC_ENSURE(todo, cap, 1, 8);
  todo[n++] = (SpReqPass){ name, pos, sp_xstrdup(path), 1 };
  while (n) {
    SpReqPass t = todo[--n];
    size_t len = strlen(t.path);
    for (int k = sp_req_wrap_first(t.name, strlen(t.name)); k >= 0 && k < nw; k = g_rw.v[k].next - 1) {
      SpReqWrap *q = &g_rw.v[k];
      if (q->dead || q->pos != t.pos || strcmp(q->name, t.name) != 0) continue;
      if (len > SP_REQ_WRAP_LONGEST) {
        /* (one the program writes: a method may make a long one of its own without an end) */
        if (!q->told_long && t.written) fprintf(stderr, "spinel: warning: method '%s' is given a String of more than %d bytes for a require; the file it names is not part of the program\n",
                                                q->name, SP_REQ_WRAP_LONGEST);
        q->told_long |= t.written;
        continue;
      }
      int seen = 0;
      for (int i = 0; i < q->nseen && !seen; i++) seen = strcmp(q->seen[i], t.path) == 0;
      if (seen) continue;
      if (q->nseen == SP_REQ_WRAP_PATHS) {
        if (q->told || len > SP_REQ_FILE_LONGEST) continue;
        fprintf(stderr, "spinel: warning: method '%s' passes more than %d paths on to a require; the files of the others are not part of the program\n",
                              q->name, SP_REQ_WRAP_PATHS);
        q->told = 1;
        continue;
      }
      SP_VEC_ENSURE(q->seen, q->cseen, q->nseen + 1, 4);
      char *at = q->seen[q->nseen++] = sp_xstrdup(t.path);
      PevVar one[1];
      PevCtx ev;
      memset(&ev, 0, sizeof ev);
      char *dir = sp_req_dir(g, q->f);
      ev.parser = q->pp; ev.dir = dir; ev.loc = one; ev.loc_cap = 1;
      pev_bind(&ev, q->param, mv_str(at, strlen(at), MV_STR));
      Mv v;
      char *to = pev_eval(&ev, (pm_node_t *)q->arg, &v) && v.k == MV_STR ? sp_xstrdup(v.s) : NULL;
      for (int i = 0; i < ev.nloc; i++) free(one[i].name);
      free(dir);
      if (to && q->edge < 0) {
        SP_VEC_ENSURE(todo, cap, n + 1, 8);
        todo[n++] = (SpReqPass){ q->to, q->to_pos, to, 0 };
        continue;
      }
      if (to) sp_req_file(g, q->edge, to);
      free(to);
    }
    free(t.path);
  }
  free(todo);
}

/* Can receiver `r` of a call be wrapper `q`'s? Any object may hold the
   method of a module or class that does the require itself: an instance of
   it, a constant or a local naming one, a class that extends the module. A
   method that only hands the path on is called by no receiver, self or its
   class, or by the name of its module or class, as is or with `new`: by
   name alone, `parse` and the like would take in the whole program. A
   module's instance method may be mixed into what any constant names */
static int sp_req_recv_reaches(const pm_parser_t *p, const pm_node_t *r, const SpReqWrap *q) {
  if (!r || PM_NODE_TYPE(r) == PM_SELF_NODE || (q->edge >= 0 && (q->reach & SP_REQ_OWNED))) return 1;
  int need = SP_REQ_ON_CONST;
  if (PM_NODE_TYPE(r) == PM_CALL_NODE) {
    const pm_call_node_t *c = (const pm_call_node_t *)r;
    if (c->receiver && PM_NODE_TYPE(c->receiver) == PM_SELF_NODE && sp_pm_name_is(p, c->name, "class")) return 1;
    if (!c->receiver || !sp_pm_name_is(p, c->name, "new")) return 0;
    need = SP_REQ_ON_NEW;
    r = c->receiver;
  }
  pm_constant_id_t id = sp_req_const_name(r);
  if (id && (q->reach & SP_REQ_MIXIN)) return 1;
  if (!(q->reach & need) || !id || !q->owner) return 0;
  const pm_constant_t *a = sp_pm_constant(p, id), *b = sp_pm_constant(q->pp, q->owner);
  return a->length == b->length && memcmp(a->start, b->start, a->length) == 0;
}

/* Call `n` of the walk: the paths it hands to the wrappers of its name */
static void sp_req_wrap_call(SpSiteWalk *w, const pm_call_node_t *n) {
  if (!g_rw.n || !n->arguments) return;
  const pm_constant_t *nm = sp_pm_constant(g_parser, n->name);
  int first = sp_req_wrap_first((const char *)nm->start, nm->length);
  if (first < 0) return;
  const pm_node_list_t *args = &n->arguments->arguments;
  char *name = NULL, *dir = NULL;
  int nw = g_rw.n;   /* (the ones this call adds are walked for again) */
  for (int k = first; k >= 0 && k < nw; k = g_rw.v[k].next - 1) {
    int pos = g_rw.v[k].pos, skip = 0, reach = 0;
    if (g_rw.v[k].dead || !sp_pm_name_is(g_parser, n->name, g_rw.v[k].name) || (size_t)pos >= args->size) continue;
    for (int i = first; i < k && !skip; i = g_rw.v[i].next - 1)   /* (the paths of an argument go to every wrapper that takes it) */
      skip = !g_rw.v[i].dead && g_rw.v[i].pos == pos && strcmp(g_rw.v[i].name, g_rw.v[k].name) == 0;
    for (int i = 0; i <= pos; i++) skip |= PM_NODE_TYPE(args->nodes[i]) == PM_SPLAT_NODE;
    if (skip) continue;
    if (!name) { name = cstr(n->name); dir = sp_req_dir(w->g, w->f); }
    SpReqCtx x = { g_parser, w->stack, w->depth, dir, w->pre, w->in_bo };
    SpPaths kv = { { NULL }, 0, 0 };
    SpReqArms open = { 0 };
    sp_req_all_values(&x, args->nodes[pos], &kv, &open, &g_rw.v[k].told);
    for (int i = 0; i < kv.n; i++) sp_req_wrap_pass(w->g, name, pos, kv.v[i]);
    for (int i = k; open.n && !reach && i >= 0 && i < nw; i = g_rw.v[i].next - 1)
      reach = !g_rw.v[i].dead && g_rw.v[i].pos == pos && strcmp(g_rw.v[i].name, name) == 0 &&
              sp_req_recv_reaches(g_parser, n->receiver, &g_rw.v[i]);
    for (int i = 0; i < open.n && reach; i++) sp_req_wrap_note(&x, w->f, open.v[i], -1, name, pos);
    free(open.v);
    sp_paths_free(&kv);
  }
  free(name);
  free(dir);
}

static int sp_graph_computed(SpSiteWalk *w, const pm_call_node_t *n, const char *method, int line) {
  SpLoadGraph *g = w->g;
  char *dir = strdup(g->file[w->f]), *sl = dir ? strrchr(dir, '/') : NULL;
  if (!dir) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  if (sl) *sl = 0;
  SpReqCtx x = { g_parser, w->stack, w->depth, dir, w->pre, w->in_bo };
  int auto_load = sp_pm_name_is(g_parser, n->name, "autoload");
  const pm_node_t *arg = n->arguments->arguments.nodes[auto_load ? 1 : 0];
  SpPaths kv = { { NULL }, 0, 0 };
  int plain = auto_load || strcmp(method, "require") == 0, beside = 0, e;
  if (!auto_load && plain && PM_NODE_TYPE(arg) == PM_LOCAL_VARIABLE_READ_NODE) {   /* a plugin RubyGems finds */
    SpLoadEdge pe;
    memset(&pe, 0, sizeof pe);
    if (sp_gem_glob_pattern(&x, (const pm_local_variable_read_node_t *)arg, &pe)) {
      free(dir);
      sp_load_edge(&g->edge, &g->nedge, &g->edgecap, w->f, line, plain, "(computed)", SP_LOAD_SET, -1);
      e = g->nedge - 1;
      g->edge[e].open = 1;
      g->edge[e].pat_pre = pe.pat_pre;
      g->edge[e].pat_suf = pe.pat_suf;
      g->edge[e].gem_glob = 1;
      return e;
    }
  }
  sp_req_paths(&x, arg, &kv);
  SpPaths was = { { NULL }, 0, 0 };
  for (; was.n < kv.nwas; was.n++) was.v[was.n] = kv.was[was.n];
  kv.nwas = 0;
  if (kv.open && plain) {
    sp_paths_free(&kv); kv.open = 0; beside = 1;
    sp_req_beside(&x, arg, &kv);
  }
  free(dir);
  /* an autoload's file is read here, ahead of its edge: one that does not
     parse is no file of the graph (the call may be the program's own
     method, sp_autoload_settle, which loads none) */
  SpGraphFile *pre = NULL;
  int nfile = 0, to[SP_REQ_MAX], rel = 0, bad = kv.open || (auto_load && kv.unsure) || (auto_load && !beside && kv.n == 1 && !sp_load_parses(g, w->f, kv.v[0], &pre));   /* (unsure: a local the path reads may hold another value where the autoload runs) */
  int every = 1;   /* (each path names a file of the program) */
  const char *one = NULL;
  for (int i = 0; i < kv.n && !bad; i++) {
    const char *p = kv.v[i];
    rel = beside || !plain || p[0] == '/';
    int f = -1, how = SP_LOAD_NONE;
    /* (a path beside the file is looked up only where the file is: the
       features a require names are noted as it resolves) */
    if (!rel || sp_beside_file(g, w->f, p)) how = sp_load_target(g, w->f, rel, p, &f);
    if (pre) { sp_graph_attach_parsed(g, how == SP_LOAD_FILE ? f : -1, pre); pre = NULL; }
    one = p;
    if (how != SP_LOAD_FILE) { every = 0; continue; }
    int dup = 0;
    for (int k = 0; k < nfile; k++) dup |= to[k] == f;
    if (!dup) to[nfile++] = f;
  }
  if (pre) { sp_graph_attach_parsed(g, -1, pre); pre = NULL; }
  if (!bad && !(beside && !nfile) && !beside && kv.n == 1 && (!kv.derived || (auto_load && !kv.unsure))) {   /* one path is known: that literal */
    e = sp_load_resolve(g, w->f, auto_load ? "require" : method, one, line, rel);
  }
  else {
    sp_load_edge(&g->edge, &g->nedge, &g->edgecap, w->f, line, plain, "(computed)", SP_LOAD_SET, -1);
    e = g->nedge - 1;
    g->edge[e].open = bad || (beside && !nfile);
    if (g->edge[e].open && !auto_load) sp_req_pattern(arg, plain ? NULL : g->file[w->f], &g->edge[e]);
    g->edge[e].ncand = g->edge[e].open ? 0 : nfile;
    g->edge[e].cand = g->edge[e].ncand ? sp_xmalloc(sizeof(int) * (size_t)nfile) : NULL;
    for (int k = 0; k < g->edge[e].ncand; k++) g->edge[e].cand[k] = to[k];
    g->edge[e].per_word = !g->edge[e].open && !auto_load && kv.per_word && every;
    if (g->edge[e].open && !auto_load && !w->builtin) {   /* (the files its values name, or its method's callers do) */
      SpPaths may = { { NULL }, 0, 0 };
      x.dir = dir = sp_req_dir(g, w->f);
      SpReqArms arms = { 0 };
      int told = 0;
      sp_req_all_values(&x, arg, &may, &arms, &told);
      for (int i = 0; i < may.n; i++) sp_req_file(g, e, may.v[i]);
      for (int i = 0; i < arms.n; i++) sp_req_wrap_note(&x, w->f, arms.v[i], e, NULL, -1);
      free(arms.v);
      sp_paths_free(&may);
      free(dir);
    }
  }
  if (auto_load) {
    SpPaths names = { { NULL }, 0, 0 };
    const pm_node_t *name = n->arguments->arguments.nodes[0];
    if (PM_NODE_TYPE(name) == PM_SYMBOL_NODE) {
      const pm_string_t *u = &((const pm_symbol_node_t *)name)->unescaped;
      sp_paths_add(&names, (const char *)pm_string_source(u), pm_string_length(u));
    }
    else sp_req_paths(&x, name, &names);
    SpLoadEdge *edge = &g->edge[e];
    /* (a local the path or the name reads may hold another value where the
       registration runs: nil past a write that did not run, the String a
       call left; the registration stays open) */
    edge->nauto = names.open || bad || beside || kv.n != 1 || nfile != 1 || kv.unsure || names.unsure ? 0 : names.n;
    edge->autoload = edge->nauto ? calloc((size_t)edge->nauto, sizeof(char *)) : NULL;
    edge->auto_path = edge->nauto ? calloc((size_t)edge->nauto, sizeof(char *)) : NULL;
    edge->auto_file = edge->nauto ? calloc((size_t)edge->nauto, sizeof(int)) : NULL;
    if (edge->nauto && (!edge->autoload || !edge->auto_path || !edge->auto_file)) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    for (int k = 0; k < edge->nauto; k++) {
      edge->autoload[k] = names.v[k];
      names.v[k] = NULL;
      const char *path = kv.v[0];   /* (one path is known, or there is no registration) */
      edge->auto_file[k] = -1;
      sp_load_target(g, w->f, path[0] == '/', path, &edge->auto_file[k]);
      edge->auto_path[k] = strdup(path);
      if (!edge->auto_path[k]) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    }
    kv.uses |= names.uses;
    sp_paths_free(&names);
  }
  sp_paths_free(&kv);
  for (int i = 0; i < was.n && g->edge[e].how == SP_LOAD_SET && g->edge[e].open; i++) sp_req_file(g, e, was.v[i]);
  sp_paths_free(&was);
  g->edge[e].uses = kv.uses;
  g->edge[e].gen = g->pre_gen;
  if (kv.uses) sp_graph_rec(g, w->f)->had_pre_fold = 1;
  return e;
}

static void sp_site_walk_push(SpSiteWalk *w, const pm_node_t *node) {
  SP_VEC_ENSURE(w->stack, w->cap, w->depth + 1, 32);
  w->stack[w->depth++] = node;
}

/* The path of the require `n`, edge `e`, computed again where it reads a constant the target fixes: a constant that is
   assigned before the call runs (sp_graph_const_order) is the run time's, as is a method the path calls that a file
   read since defines. The edge keeps its place, and an open one the file of the path it had. */
static void sp_graph_site_again(SpSiteWalk *w, const pm_call_node_t *n, int e) {
  SpLoadGraph *g = w->g;
  if (!g->edge[e].uses || (g->edge[e].uses & PRE_USES_OTHER) || (!g->edge[e].redo && g->edge[e].gen == g->pre_gen)) return;
  const SpPreFileCtx *pre = w->pre;
  SpPreFileCtx now = *pre;
  int sure = g->edge[e].sure;
  now.allow_engine = !(sure & PRE_USES_ENGINE);
  now.allow_platform = !(sure & PRE_USES_PLATFORM);
  now.allow_version = !(sure & PRE_USES_VERSION);
  now.core_ops_reopened = 0;
  w->pre = &now;
  char *method = cstr(n->name);
  int at = sp_graph_computed(w, n, method, g->edge[e].line);
  free(method);
  w->pre = pre;
  SpLoadEdge *q = &g->edge[at], old = g->edge[e];
  q->stmt = old.stmt; q->top = old.top; q->begin_block = old.begin_block; q->sure = sure;
  if (q->how == SP_LOAD_SET && q->open) {
    if (old.how != SP_LOAD_SET) sp_req_file(g, at, old.name);
    else if (!q->ncand) { q->ncand = old.ncand; q->cand = old.cand; old.cand = NULL; }
  }
  g->edge[e] = g->edge[at];
  g->nedge--;
  sp_load_edge_free(&old);
  for (int i = 0; i < g_rw.n; i++) if (g_rw.v[i].edge == at) g_rw.v[i].edge = e;
}

/* The constants the target fixes that the top level of file `f` assigns in a statement of its own */
static int sp_graph_assigns(SpLoadGraph *g, int f) {
  const SpGraphFile *r = sp_graph_rec(g, f);
  const pm_node_t *root = r->src.root;
  const pm_statements_node_t *st = root && PM_NODE_TYPE(root) == PM_PROGRAM_NODE ? ((const pm_program_node_t *)root)->statements : NULL;
  int m = 0;
  for (size_t i = 0; st && i < st->body.size; i++) {
    const pm_node_t *n = st->body.nodes[i];
    const char *nm = NULL; size_t len = 0;
    if (PM_NODE_TYPE(n) == PM_CONSTANT_WRITE_NODE) {
      const pm_constant_t *cn = sp_pm_constant(&r->src.parser, ((const pm_constant_write_node_t *)n)->name);
      nm = (const char *)cn->start; len = cn->length;
    }
    else if (PM_NODE_TYPE(n) != PM_CONSTANT_PATH_WRITE_NODE ||
             !sp_pre_pm_const_name(&r->src.parser, (const pm_node_t *)((const pm_constant_path_write_node_t *)n)->target, &nm, &len, 1)) continue;
    m |= sp_pre_uses(nm, len) & ~PRE_USES_OTHER;
  }
  return m;
}
/* The files in the order the program loads them, through the requires that are statements of a top level: `set` holds the
   constants assigned so far, `seen` the files entered (1), and those another require may load ahead of its turn (2),
   whose sites keep the path they have. */
typedef struct { SpLoadGraph *g; unsigned char *seen; int set, all, any; } SpConstOrder;
static void sp_const_order_file(SpConstOrder *o, int f, int early) {
  SpLoadGraph *g = o->g;
  early |= o->all || o->seen[f] == 2;
  o->seen[f] = 1;
  for (int i = 0; i < sp_graph_rec(g, f)->nsite; i++) {
    const SpGraphSite *s = &sp_graph_rec(g, f)->site[i];
    SpLoadEdge *e = &g->edge[s->edge];
    int sure = early || e->begin_block ? 0 : e->uses & o->set & ~e->sure;
    if (sure) { e->sure |= sure; e->redo = 1; o->any = 1; }
    if (e->how == SP_LOAD_FILE && !o->seen[e->to] && e->top && !s->au && !e->begin_block) sp_const_order_file(o, e->to, early);
    else if (e->how == SP_LOAD_FILE && !o->seen[e->to]) o->seen[e->to] = 2;
    else if (e->how == SP_LOAD_FILE && o->seen[e->to] == 2 && e->top && !s->au) sp_const_order_file(o, e->to, 1);
    else if (e->how == SP_LOAD_SET) {
      o->all |= e->open;
      for (int k = 0; k < e->ncand; k++) if (!o->seen[e->cand[k]]) o->seen[e->cand[k]] = 2;
    }
  }
  o->set |= sp_graph_assigns(g, f);
}
/* Mark each require whose path reads a constant assigned before the call runs; 1 when there is a new one */
static int sp_graph_const_order(SpLoadGraph *g) {
  int uses = 0;
  for (int e = 0; e < g->nedge; e++) uses |= g->edge[e].uses;
  if (!((uses & PRE_USES_ENGINE && !g->pre_inherit.allow_engine) || (uses & PRE_USES_PLATFORM && !g->pre_inherit.allow_platform) ||
        (uses & PRE_USES_VERSION && !g->pre_inherit.allow_version))) return 0;
  SpConstOrder o = { g, sp_xcalloc((size_t)g->nfile + 1, 1), 0, 0, 0 };
  sp_const_order_file(&o, 0, 0);
  free(o.seen);
  return o.any;
}

/* Does a file of the program, not builtins/, open a class or module Gem of its own? Its find_files
   is then the program's, which may name any file: a plugin loader's require stays open. */
static int sp_gem_own;
static bool sp_retry_visit(const pm_node_t *node, void *data) {
  if (PM_NODE_TYPE(node) == PM_RETRY_NODE) *(int *)data = 1;
  return true;
}
/* Is `n` a Symbol or String that spells `word`? */
static int sp_load_word(const pm_node_t *n, const char *word) {
  const pm_string_t *u = n && PM_NODE_TYPE(n) == PM_SYMBOL_NODE ? &((const pm_symbol_node_t *)n)->unescaped :
                         n && PM_NODE_TYPE(n) == PM_STRING_NODE ? &((const pm_string_node_t *)n)->unescaped : NULL;
  return u && pm_string_length(u) == strlen(word) && !memcmp(pm_string_source(u), word, strlen(word));
}
/* Is constant `n` a class every object, main too, takes methods from? */
static int sp_load_shared_class(const pm_node_t *n) {
  pm_constant_id_t id = sp_req_const_name(n);
  return id && (sp_pm_name_is(g_parser, id, "Object") || sp_pm_name_is(g_parser, id, "Kernel") || sp_pm_name_is(g_parser, id, "BasicObject"));
}
/* Does `node` give the program a `load` of its own that a receiverless call
   may reach: a def other than a class's, or the name written as a Symbol or
   String (alias, define_method, attr_*, send and the like take it so)? An
   `autoload` is noted too, called or named so. */
static void sp_load_own_note(const SpSiteWalk *w, const pm_node_t *node) {
  g_lo.au |= sp_load_word(node, "autoload") || (PM_NODE_TYPE(node) == PM_CALL_NODE && sp_pm_name_is(g_parser, ((const pm_call_node_t *)node)->name, "autoload"));
  if (PM_NODE_TYPE(node) != PM_DEF_NODE) {
    g_lo.own |= sp_load_word(node, "load");
    return;
  }
  const pm_def_node_t *def = (const pm_def_node_t *)node;
  if (!sp_pm_name_is(g_parser, def->name, "load")) return;
  if (def->receiver && sp_req_const_name(def->receiver) && !sp_load_shared_class(def->receiver)) return;
  int inside = 0;   /* (in a class or module body) */
  for (int i = 0; i < w->depth; i++) {
    int t = PM_NODE_TYPE(w->stack[i]);
    if (t == PM_SINGLETON_CLASS_NODE && inside) return;
    if (t == PM_CLASS_NODE && !sp_load_shared_class(((const pm_class_node_t *)w->stack[i])->constant_path)) return;
    if (t == PM_MODULE_NODE && def->receiver) return;
    inside |= t == PM_CLASS_NODE || t == PM_MODULE_NODE;
  }
  g_lo.own = 1;
}
/* (the compiler's own libraries are not the program's: what they define and add is not looked at) */
static int sp_load_of_program(SpLoadGraph *g, int f) {
  int tier = sp_load_tier(g, f);
  return tier != SP_LIB_LIB && tier != SP_LIB_PACKAGE;
}
static void sp_load_dir_add(char *dir, char *home, const pm_node_t *at, const pm_node_t *call, const pm_node_t *arg, int f, int first) {
  SP_VEC_ENSURE(g_lo.d, g_lo.dcap, g_lo.nd + 1, 8);
  g_lo.d[g_lo.nd++] = (SpLoadDir){ dir, home, at->location.start, call->location.end, arg->location.start, f, first };
}
/* What `node` of the walk puts on the load path: the directories of a write, and one that is not known for a use of
   the path's global that may change it. */
static void sp_load_dir_note(SpSiteWalk *w, const pm_node_t *node) {
  if (PM_NODE_TYPE(node) == PM_GLOBAL_VARIABLE_READ_NODE) {
    /* (those that hand out neither the Array nor a String of it, which the program could change) */
    static const char *const reads[] = { "include?", "member?", "size", "length", "empty?", "any?", "index", "inspect", "to_s", "join" };
    char name[24];
    if (!sp_name_buf(g_parser, ((const pm_global_variable_read_node_t *)node)->name, name, sizeof name) || !is_load_path_global(name)) return;
    const pm_node_t *up = w->stack[w->depth - 1];
    if (PM_NODE_TYPE(up) == PM_EMBEDDED_VARIABLE_NODE || sp_load_path_write(g_parser, up)) return;
    if (PM_NODE_TYPE(up) == PM_ARGUMENTS_NODE && w->depth > 1 && PM_NODE_TYPE(w->stack[w->depth - 2]) == PM_CALL_NODE) {
      const pm_call_node_t *c = (const pm_call_node_t *)w->stack[w->depth - 2];
      if (!c->receiver && (sp_pm_name_is(g_parser, c->name, "puts") || (sp_pm_name_is(g_parser, c->name, "p") && &c->base == w->top))) return;
    }
    if (PM_NODE_TYPE(up) == PM_CALL_NODE && ((const pm_call_node_t *)up)->receiver == node && !((const pm_call_node_t *)up)->block)
      for (size_t i = 0; i < sizeof reads / sizeof *reads; i++)
        if (sp_pm_name_is(g_parser, ((const pm_call_node_t *)up)->name, reads[i])) return;
    sp_load_dir_add(NULL, NULL, node, node, node, -1, 0);
    return;
  }
  if (!sp_load_path_write(g_parser, node)) return;
  const pm_call_node_t *c = (const pm_call_node_t *)node;
  const pm_node_t *top = w->top;   /* (a statement of the top level, or a link of its chain) */
  while (top != node && sp_load_path_write(g_parser, top)) top = ((const pm_call_node_t *)top)->receiver;
  int f = top == node ? w->f : -1;
  char name[16];
  int first = sp_name_buf(g_parser, c->name, name, sizeof name) && is_prepend_alias(name);   /* (this link's own) */
  char *dir = sp_req_dir(w->g, w->f);
  for (size_t i = 0; c->arguments && i < c->arguments->arguments.size; i++) {
    const pm_node_t *arg = c->arguments->arguments.nodes[i];
    const pm_node_list_t one = { 1, 1, (pm_node_t **)&arg };
    const pm_node_list_t *l = PM_NODE_TYPE(arg) == PM_ARRAY_NODE ? &((const pm_array_node_t *)arg)->elements : &one;
    for (size_t k = 0; k < l->size; k++) {
      char *real, *home = NULL;
      int known = sp_load_dir_arg(g_parser, l->nodes[k], dir, &real, &home);
      if (!known || real || home) sp_load_dir_add(known && !real ? sp_xstrdup("") : real, home, w->top, node, l->nodes[k], f, first);
    }
  }
  free(dir);
}
static int sp_load_in_dir(const char *dir, const char *name) {
  char full[4096];
  return (size_t)snprintf(full, sizeof full, "%s/%s", dir, name) < sizeof full && sp_lib_file(full);
}
/* Is the file `name` in directory `dir` the one at `found` (NULL: none), by its own path or by a link? */
static int sp_load_same_file(const char *dir, const char *name, const char *found) {
  char full[4096];
  struct stat a, b;
  return found && (size_t)snprintf(full, sizeof full, "%s/%s", dir, name) < sizeof full && stat(full, &a) == 0 && stat(found, &b) == 0 &&
         a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}
/* Does load `o` take another file than the one it has here from the home directory `h`: it has one, and no directory ahead
   of it on the path has? A later write at the front goes ahead, the arguments of one write stand in their order, and the
   roots from -I are between what is added at the front and at the end. */
static int sp_load_home_first(const SpLoadGraph *g, const SpLoadOnce *o, const SpLoadDir *h) {
  const uint8_t *load = o->call->location.start;
  const char *nm = o->name;
  if (!h->home || !*h->home || !nm || nm[0] == '/' || !strncmp(nm, "./", 2) || !strncmp(nm, "../", 3) || h->f != o->f || h->at >= load || !sp_load_in_dir(h->home, nm) ||
      sp_load_same_file(h->home, nm, o->found)) return 0;
  for (int i = 0; !h->first && i < g->niroots; i++) if (sp_load_in_dir(g->iroots[i], nm)) return 0;
  for (int i = 0; i < g_lo.nd; i++) {
    const SpLoadDir *d = &g_lo.d[i];
    const char *dir = d->home ? d->home : d->dir;
    if (d == h || !dir || d->f != o->f || d->at >= load) continue;
    if (d->home && !*d->home) return 0;   /* (an unknown user's raises ahead of the load) */
    if (!*dir) continue;
    int ahead = d->first != h->first ? d->first : d->call == h->call ? d->arg < h->arg : d->first ? d->call > h->call : d->call < h->call;
    if (ahead && sp_load_in_dir(dir, nm)) return 0;
  }
  return 1;
}
/* Is the load path at load `o`, for the search and for the file it loads, another than the one it has here? A known
   directory that a statement ahead of `o` adds is on it, and one that the file itself adds comes after it. */
static int sp_load_dir_hides(const SpLoadGraph *g, const SpLoadOnce *o) {
  for (int i = 0; i < g_lo.nd; i++) {
    const SpLoadDir *d = &g_lo.d[i];
    if (!d->dir || (*d->dir && (d->f < 0 || !(d->f == o->f ? d->at < o->call->location.start : d->f == g->edge[o->edge].to)))) return 1;
    if (sp_load_home_first(g, o, d)) return 1;
  }
  return 0;
}
/* Does file `f` run at most once: the entry file, which nothing requires, or one that a single call names, a statement
   of the top level (outside a begin, whose rescue may run it again) of a file that runs at most once? */
static int sp_load_file_once(SpLoadGraph *g, int f) {
  for (int hops = 0; hops <= g->nfile; hops++) {
    int by = -1;
    for (int e = 0; e < g->nedge; e++) {
      const SpLoadEdge *x = &g->edge[e];
      int hit = x->to == f || (x->how == SP_LOAD_SET && x->open && !(*sp_load_flags(g, x->from) & SP_FILE_BUILTIN));
      for (int k = 0; k < x->ncand; k++) hit |= x->cand[k] == f;
      if (!hit) continue;
      if (by >= 0 || !f || !x->top || x->to != f) return 0;
      by = e;
    }
    if (!f) return 1;
    if (by < 0) return 0;
    f = g->edge[by].from;
  }
  return 0;
}
static void sp_roots_set(const SpLoadGraph *g, char *const *dirs, int n);
/* The class whose methods statement `n` of the top level defines, and *l its defs: a class that makes paths, or Object for
   a def of main ("File." for File's own methods, in `def File.x`, `def self.x` or `class << self`). NULL when the
   statement is, or has, anything but such defs. */
static const char *sp_load_def_class(const pm_node_t *n, const pm_node_list_t *in, pm_node_list_t *l) {
  static const char *const of[] = { "String", "Array", "Symbol", "Integer", "Object", "File" };
  *l = *in;
  if (PM_NODE_TYPE(n) == PM_DEF_NODE) {
    const pm_def_node_t *d = (const pm_def_node_t *)n;
    return !d->receiver ? "Object" : sp_pm_const_is(g_parser, d->receiver, "File") ? "File." : NULL;
  }
  const pm_class_node_t *c = (const pm_class_node_t *)n;
  if (PM_NODE_TYPE(n) != PM_CLASS_NODE || c->superclass || !c->body || PM_NODE_TYPE(c->body) != PM_STATEMENTS_NODE) return NULL;
  const char *cls = NULL;
  for (size_t i = 0; i < sizeof of / sizeof *of; i++) if (sp_pm_const_is(g_parser, c->constant_path, of[i])) cls = of[i];
  *l = ((const pm_statements_node_t *)c->body)->body;
  int self = 0, file = cls && sp_streq(cls, "File");
  if (file && l->size == 1 && PM_NODE_TYPE(l->nodes[0]) == PM_SINGLETON_CLASS_NODE) {
    const pm_singleton_class_node_t *s = (const pm_singleton_class_node_t *)l->nodes[0];
    if (PM_NODE_TYPE(s->expression) != PM_SELF_NODE || !s->body || PM_NODE_TYPE(s->body) != PM_STATEMENTS_NODE) return NULL;
    *l = ((const pm_statements_node_t *)s->body)->body;
    self = 1;
  }
  for (size_t i = 0; cls && i < l->size; i++) {
    const pm_def_node_t *d = (const pm_def_node_t *)l->nodes[i];
    if (PM_NODE_TYPE(l->nodes[i]) != PM_DEF_NODE || (file && !self ? !d->receiver || PM_NODE_TYPE(d->receiver) != PM_SELF_NODE : d->receiver != NULL)) return NULL;
  }
  return file ? "File." : cls;
}
/* A String with nothing computed in it but, where *data is 2, `__dir__`? *data is cleared for another node. */
static bool sp_load_plain_visit(const pm_node_t *n, void *data) {
  int t = PM_NODE_TYPE(n);
  if (t == PM_CALL_NODE && (*(int *)data < 2 || ((const pm_call_node_t *)n)->receiver || sp_pm_path_call(g_parser, (const pm_call_node_t *)n) != SP_PM_PATH_DIR)) *(int *)data = 0;
  if (t != PM_CALL_NODE && t != PM_STRING_NODE && t != PM_INTERPOLATED_STRING_NODE && t != PM_EMBEDDED_STATEMENTS_NODE && t != PM_STATEMENTS_NODE) *(int *)data = 0;
  return true;
}
/* The answer of the program's own method at a load that only defs are ahead of (PevCtx.own): the last def's, where its
   body is empty, nil or a plain String. *unknown is set for another one. */
typedef struct { const pm_node_list_t *ahead; size_t n; int unknown; } SpLoadAhead;
static int sp_load_own_answer(const PevCtx *c, const char *cls, const pm_constant_t *name, Mv *out) {
  SpLoadAhead *a = c->user;
  const pm_def_node_t *d = NULL;
  int dir = 0;   /* (a `__dir__` of the program's, which a body would call) */
  for (size_t i = 0; i < a->n; i++) {
    const pm_node_list_t one = { 1, 1, &a->ahead->nodes[i] };
    pm_node_list_t l;
    const char *of = sp_load_def_class(a->ahead->nodes[i], &one, &l);
    for (size_t k = 0; k < l.size; k++) {
      const pm_def_node_t *q = (const pm_def_node_t *)l.nodes[k];
      const pm_constant_t *nm = sp_pm_constant(c->parser, q->name);
      dir |= sp_pm_name_is(c->parser, q->name, "__dir__");
      if (sp_streq(of, cls) && nm->length == name->length && !memcmp(nm->start, name->start, name->length)) d = q;
    }
  }
  if (!d) return 0;
  const pm_node_t *b = d->body && PM_NODE_TYPE(d->body) == PM_STATEMENTS_NODE && ((const pm_statements_node_t *)d->body)->body.size == 1 ? ((const pm_statements_node_t *)d->body)->body.nodes[0] : NULL;
  int plain = d->parameters && (d->parameters->optionals.size || d->parameters->keywords.size) ? 0 : dir ? 1 : 2;
  *out = mv_nil();
  if (d->body && !(b && PM_NODE_TYPE(b) == PM_NIL_NODE)) {
    if (b) pm_visit_node(b, sp_load_plain_visit, &plain);
    PevCtx ev = *c;
    ev.own = NULL;
    plain = plain && b && pev_eval(&ev, (pm_node_t *)b, out) && out->k == MV_STR;
  }
  a->unknown |= !plain;
  return 1;
}
static bool sp_load_begin_visit(const pm_node_t *n, void *data) {
  if (PM_NODE_TYPE(n) == PM_PRE_EXECUTION_NODE) *(int *)data = 1;
  return true;
}
/* Does load `n`, whose path is `o->name`, surely name another file with the program's own methods than with the builtin
   ones? Asked of a statement of the entry file that only defs are ahead of: they surely run, and nothing else does. */
static int sp_load_own_path(const SpSiteWalk *w, const pm_call_node_t *n, const SpLoadOnce *o, const PevCtx *known) {
  static const char *const hooks[] = { "method_added", "singleton_method_added", "method_missing", "to_s", "to_str", "to_path", "inspect", "freeze", "dirname" };
  if (w->f || w->top != (const pm_node_t *)n || w->depth < 1 || PM_NODE_TYPE(w->stack[0]) != PM_PROGRAM_NODE || !w->stmt) return 0;
  const pm_node_list_t *l = &((const pm_program_node_t *)w->stack[0])->statements->body;
  SpLoadAhead a = { l, (size_t)w->stmt, 0 };
  for (size_t i = 0; i < a.n; i++) {
    const pm_node_list_t one = { 1, 1, &l->nodes[i] };
    pm_node_list_t defs;
    if (!sp_load_def_class(l->nodes[i], &one, &defs)) return 0;
    for (size_t k = 0; k < defs.size; k++)
      for (size_t h = 0; h < sizeof hooks / sizeof *hooks; h++)
        if (sp_pm_name_is(g_parser, ((const pm_def_node_t *)defs.nodes[k])->name, hooks[h])) return 0;
  }
  int begin = 0;
  pm_visit_node(w->stack[0], sp_load_begin_visit, &begin);
  PevCtx ev = *known;
  ev.own = sp_load_own_answer;
  ev.user = &a;
  Mv v;
  int ok = !begin && pev_eval(&ev, n->arguments->arguments.nodes[0], &v);
  if (begin || a.unknown) return 0;
  if (ok ? v.k == MV_NIL : ev.raises) return 1;   /* (TypeError, or NoMethodError, in place of a load) */
  if (!ok || v.k != MV_STR) return 0;
  struct stat to, was;
  int there = v.s[0] == '/' && stat(v.s, &to) == 0, had = o->found && stat(o->found, &was) == 0;
  return v.s[0] == '/' && (there != had || (there && (to.st_dev != was.st_dev || to.st_ino != was.st_ino)));   /* (a relative path may be the current directory's) */
}
/* A `load` call of the walk: may it run again, and which file does CRuby
   load for its path? */
static void sp_load_once_note(SpSiteWalk *w, const pm_call_node_t *n) {
  const pm_node_t *node = (const pm_node_t *)n;
  for (int i = 0; i < g_lo.n; i++) if (g_lo.v[i].call == node) return;
  SP_VEC_ENSURE(g_lo.v, g_lo.cap, g_lo.n + 1, 8);
  SpLoadOnce *o = &g_lo.v[g_lo.n++];
  *o = (SpLoadOnce){ node, NULL, NULL, NULL, 0, w->f, -1, 0, sp_graph_rec(w->g, w->f)->nsite, NULL, NULL };
  for (int i = 0; i < w->depth; i++) {
    int t = PM_NODE_TYPE(w->stack[i]), again = 0;
    if (t == PM_BEGIN_NODE && ((const pm_begin_node_t *)w->stack[i])->rescue_clause)
      pm_visit_node((const pm_node_t *)((const pm_begin_node_t *)w->stack[i])->rescue_clause, sp_retry_visit, &again);
    if (again || t == PM_DEF_NODE || t == PM_BLOCK_NODE || t == PM_LAMBDA_NODE || t == PM_WHILE_NODE || t == PM_UNTIL_NODE ||
        t == PM_FOR_NODE || t == PM_CLASS_NODE || t == PM_MODULE_NODE || t == PM_SINGLETON_CLASS_NODE) {
      o->why = "only a load that runs at most once is compiled: in top-level code, outside a loop, block, method or class body";
      return;
    }
  }
  if (n->block || n->arguments->arguments.size != 1) { o->why = "a second argument or a block is not compiled"; return; }
  PevCtx ev;
  memset(&ev, 0, sizeof ev);
  char *dir = sp_req_dir(w->g, w->f);
  ev.parser = g_parser;
  ev.dir = dir;
  ev.expand = sp_normalize_dots;
  ev.null_byte = 1;
  Mv v;
  int known = pev_eval(&ev, n->arguments->arguments.nodes[0], &v) && v.k == MV_STR;
  if (ev.null_byte == 2) { free(dir); o->why = "a path with a null byte is not compiled"; return; }
  if (!known) { free(dir); o->why = "the compiler cannot tell the path, which may be computed when the program runs"; return; }
  /* (CRuby adds no ".rb": the path, or a load path directory and the path) */
  char full[8192];   /* (longer than a path the system opens) */
  snprintf(full, sizeof full, "%s", v.s);
  int dotted = !strncmp(v.s, "./", 2) || !strncmp(v.s, "../", 3), found = v.s[0] == '/' && sp_lib_file(full);
  for (int i = 0; i < sp_feature_roots_n && !found && !dotted && v.s[0] != '/'; i++) {
    if (strcmp(sp_feature_roots[i], SP_ROOT_UNKNOWN) == 0) { free(dir); o->why = sp_load_dir_why; return; }
    snprintf(full, sizeof full, "%s/%s", sp_feature_roots[i], v.s);
    found = sp_lib_file(full);
  }
  size_t len = strlen(v.s);
  int rb = len > 3 && !strcmp(v.s + len - 3, ".rb");
  char lib[1024];
  if (found && !rb) o->why = "a file whose name does not end in .rb is not compiled";
  else if (!found && v.s[0] != '/' && (dotted || sp_lib_file(v.s) || sp_beside_file(w->g, w->f, v.s))) o->why = "a relative path is read from the current directory, which is known only when the program runs";
  else if (!found && rb && v.s[0] != '/' && len < sizeof lib) {
    snprintf(lib, sizeof lib, "%.*s", (int)len - 3, v.s);
    if (sp_lib_lookup(w->g->lib_dir, lib, full, sizeof full, 1)) o->why = "loading a library of the compiler's is not compiled";
  }
  if (o->why) { free(dir); return; }
  o->name = sp_xstrdup(v.s);
  char cwd[1024];
  if (found && full[0] != '/' && getcwd(cwd, sizeof cwd)) {   /* (a root of `-Ilib` is the current directory's, not the file's) */
    o->path = malloc(strlen(cwd) + strlen(full) + 2);
    if (o->path) sprintf(o->path, "%s/%s", cwd, full);
  }
  else if (found) o->path = strdup(full);
  if (found && !o->path) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  if (o->path) o->found = sp_xstrdup(o->path);
  int own = sp_load_own_path(w, n, o, &ev);
  free(dir);
  if (own || (found && strlen(o->path) >= 1024)) {   /* (sp_load_target's) */
    o->why = own ? "the program defines a method that makes the path itself, in String, Array, Symbol, Integer or File, or as __dir__"
                 : "a path of 1,024 bytes or more is not compiled";
    free(o->path);
    o->path = NULL;
    return;
  }
  o->roots = sp_xmalloc(sizeof *o->roots * (size_t)(sp_feature_roots_n + 1));
  for (; o->nroots < sp_feature_roots_n; o->nroots++) o->roots[o->nroots] = sp_xstrdup(sp_feature_roots[o->nroots]);
  sp_load_edge(&w->g->edge, &w->g->nedge, &w->g->edgecap, w->f,
               pm_newline_list_line(&g_parser->newline_list, node->location.start, g_parser->start_line), 1, v.s, SP_LOAD_NONE, -1);
  o->edge = w->g->nedge - 1;
  o->deferred = !sp_req_always_runs(w->stack, w->depth, node, &w->ret);
  w->g->edge[o->edge].stmt = w->stmt;
  w->g->edge[o->edge].top = node == w->top;
}
/* Every file named so far is read and none gives the program a `load` of its
   own: the next load's file becomes one of the graph. 0 when there is none.
   (One at a time: that file may define a `load`, which the next call is then.) */
static int sp_load_once_next(SpLoadGraph *g) {
  for (int i = 0; i < g_lo.n && !g_lo.own; i++) {
    SpLoadOnce *o = &g_lo.v[i];
    if (!o->path) continue;
    if (sp_load_dir_hides(g, o)) {
      o->why = sp_load_dir_why;
      free(o->path);
      o->path = NULL;
      continue;
    }
    sp_roots_set(g, o->roots, o->nroots);
    int to, how = sp_load_target(g, o->f, 1, o->path, &to);
    free(o->path);
    o->path = NULL;
    if (how == SP_LOAD_FILE && (*sp_load_flags(g, to) & SP_FILE_BUILTIN)) o->why = "loading a library of the compiler's is not compiled";
    else { g->edge[o->edge].how = how; g->edge[o->edge].to = to; }
    return 1;
  }
  return 0;
}
static void sp_load_once_reset(void) {
  for (int i = 0; i < g_lo.n; i++) {
    for (int k = 0; k < g_lo.v[i].nroots; k++) free(g_lo.v[i].roots[k]);
    free(g_lo.v[i].path); free(g_lo.v[i].roots); free(g_lo.v[i].name); free(g_lo.v[i].found);
  }
  for (int i = 0; i < g_lo.nd; i++) { free(g_lo.d[i].dir); free(g_lo.d[i].home); }
  g_lo.n = g_lo.own = g_lo.au = g_lo.nd = 0;
}
/* Once every file is read: a `load` of a file another call loads or
   requires would run it again, and stays a call. */
static void sp_load_once_settle(SpLoadGraph *g) {
  for (int i = 0; i < g_lo.n; i++) {
    SpLoadOnce *o = &g_lo.v[i];
    if (o->why || g_lo.own) continue;
    if (sp_load_dir_hides(g, o)) o->why = sp_load_dir_why;
    else if (g_lo.au) o->why = "a load in a program that calls autoload is not compiled: the file may be what reaches the constant first";
    else if (!sp_load_file_once(g, o->f)) o->why = "the file of the call may run again: only the entry file's, or one's that a single statement of the top level requires, is compiled";
    if (o->why) continue;
    int to = g->edge[o->edge].to;
    for (int e = 0; e < g->nedge && to >= 0 && !o->why; e++) {
      const SpLoadEdge *x = &g->edge[e];
      int hit = !to || (e != o->edge && (x->to == to || (x->how == SP_LOAD_SET && x->open && !(*sp_load_flags(g, x->from) & SP_FILE_BUILTIN))));
      for (int k = 0; k < x->ncand; k++) hit |= x->cand[k] == to;
      if (hit) o->why = "the file may be loaded or required by another call too, and a file that runs again is not compiled";
    }
    if (o->why) continue;
    SpGraphFile *r = sp_graph_rec(g, o->f);
    SP_VEC_ENSURE(r->site, r->sitecap, r->nsite + 1, 8);
    int at = o->at;   /* (the sites are in the order of the walk, as the program runs them) */
    for (int k = 0; k < i; k++) at += g_lo.v[k].f == o->f && !g_lo.v[k].why;
    memmove(r->site + at + 1, r->site + at, sizeof *r->site * (size_t)(r->nsite - at));
    r->site[at] = (SpGraphSite){ o->edge, o->call, 0, o->deferred, 0 };
    r->nsite++;
  }
}

static bool sp_graph_site_visit(const pm_node_t *node, void *data) {
  SpSiteWalk *w = data;
  /* (the compiler's own libraries give main no `load`: json's is its module's) */
  if (!w->builtin && sp_load_of_program(w->g, w->f)) {
    sp_load_own_note(w, node);
    sp_load_dir_note(w, node);
  }
  if (!w->builtin && PM_NODE_TYPE(node) == PM_CALL_NODE) {
    const pm_call_node_t *n = (const pm_call_node_t *)node;
    if (!n->receiver && n->arguments && sp_pm_name_is(g_parser, n->name, "load")) sp_load_once_note(w, n);
  }
  if (!w->builtin) sp_au_note(w->f, w->stack, w->depth, node);
  if (!w->builtin && (PM_NODE_TYPE(node) == PM_MODULE_NODE || PM_NODE_TYPE(node) == PM_CLASS_NODE)) {
    const pm_node_t *cp = PM_NODE_TYPE(node) == PM_MODULE_NODE ? ((const pm_module_node_t *)node)->constant_path
                                                               : ((const pm_class_node_t *)node)->constant_path;
    pm_constant_id_t cn = !cp ? 0 : PM_NODE_TYPE(cp) == PM_CONSTANT_READ_NODE ? ((const pm_constant_read_node_t *)cp)->name
                        : PM_NODE_TYPE(cp) == PM_CONSTANT_PATH_NODE && !((const pm_constant_path_node_t *)cp)->parent
                          ? ((const pm_constant_path_node_t *)cp)->name : 0;
    if (cn && sp_pm_name_is(g_parser, cn, "Gem")) sp_gem_own = 1;
  }
  if (PM_NODE_TYPE(node) == PM_CLASS_NODE) {
    const pm_class_node_t *n = (const pm_class_node_t *)node;
    sp_site_walk_push(w, node);
    if (n->constant_path) pm_visit_node(n->constant_path, sp_graph_site_visit, w);
    if (n->superclass) pm_visit_node(n->superclass, sp_graph_site_visit, w);
    int is_bo = sp_pm_enters_basic_object(g_parser, node);
    w->in_bo += is_bo;
    if (n->body) pm_visit_node(n->body, sp_graph_site_visit, w);
    w->in_bo -= is_bo;
    w->depth--;
    return false;
  }
  pm_node_type_t nt = PM_NODE_TYPE(node);
  if (nt == PM_IN_NODE || nt == PM_PINNED_EXPRESSION_NODE || nt == PM_CASE_NODE || nt == PM_IF_NODE || nt == PM_UNLESS_NODE) {
    int folded = 0;
    sp_site_walk_push(w, node);
    int handled = sp_pm_visit_branch(g_parser, node, w->pre, &w->in_pattern, !w->in_bo, 0, &folded, sp_graph_site_visit, w);
    w->depth--;
    if (folded) sp_graph_rec(w->g, w->f)->had_pre_fold = 1;
    if (handled) return false;
  }
  if (PM_NODE_TYPE(node) == PM_CALL_NODE && !w->builtin && sp_pm_name_is(g_parser, ((const pm_call_node_t *)node)->name, "autoload") &&
      !sp_load_call((const pm_call_node_t *)node)) {
    /* an autoload call of another shape than a registration's: one the program's wrapper takes names no path */
    const pm_call_node_t *n = (const pm_call_node_t *)node;
    int seen = 0;
    for (int i = 0; i < g_au.ncall && !seen; i++) seen = g_au.call[i].call == node;
    if (!seen && (!n->receiver || PM_NODE_TYPE(n->receiver) == PM_SELF_NODE || sp_au_is_const(n->receiver))) {
      SP_VEC_ENSURE(g_au.call, g_au.ccall, g_au.ncall + 1, 8);
      g_au.call[g_au.ncall++] = (SpAuCall){ w->f, node, sp_au_call_self(w->stack, w->depth, n), AU_OUT_REG };
    }
  }
  if (PM_NODE_TYPE(node) == PM_CALL_NODE && !w->builtin && !sp_load_call((const pm_call_node_t *)node))
    sp_req_wrap_call(w, (const pm_call_node_t *)node);
  if (PM_NODE_TYPE(node) == PM_CALL_NODE && sp_load_call((const pm_call_node_t *)node)) {
    SpGraphFile *rf = sp_graph_rec(w->g, w->f);
    for (int si = 0; si < rf->nsite; si++)
      if (rf->site[si].call == node) { sp_graph_site_again(w, (const pm_call_node_t *)node, rf->site[si].edge); goto visit_children; }
    const pm_call_node_t *n = (const pm_call_node_t *)node;
    int auto_load = sp_pm_name_is(g_parser, n->name, "autoload");
    const pm_node_t *arg = n->arguments->arguments.nodes[auto_load ? 1 : 0];
    char *method = cstr(n->name), *path = NULL;
    int line = pm_newline_list_line(&g_parser->newline_list, node->location.start, g_parser->start_line), e;
    if (!auto_load && PM_NODE_TYPE(arg) == PM_STRING_NODE) {
      const pm_string_t *u = &((const pm_string_node_t *)arg)->unescaped;
      size_t ulen = pm_string_length(u);
      path = sp_xmalloc(ulen + 1);
      if (ulen) memcpy(path, pm_string_source(u), ulen);
      path[ulen] = '\0';
      e = sp_load_resolve(w->g, w->f, method, path, line, 0);
    }
    else e = sp_graph_computed(w, n, method, line);
    w->g->edge[e].stmt = w->stmt;
    /* an autoload whose receiver or name runs code is a statement of its own around the load (sp_flatten_call_as) */
    int au_bare = auto_load && node == w->top && (!n->receiver || PM_NODE_TYPE(n->receiver) == PM_SELF_NODE) &&
                  (PM_NODE_TYPE(n->arguments->arguments.nodes[0]) == PM_SYMBOL_NODE || PM_NODE_TYPE(n->arguments->arguments.nodes[0]) == PM_STRING_NODE);
    w->g->edge[e].top = node == w->top && (!auto_load || au_bare);
    w->g->edge[e].begin_block = PM_NODE_TYPE(w->top) == PM_PRE_EXECUTION_NODE;
    SpGraphFile *r = sp_graph_rec(w->g, w->f);
    SP_VEC_ENSURE(r->site, r->sitecap, r->nsite + 1, 8);
    r->site[r->nsite++] = (SpGraphSite){ e, node, 0, !sp_req_always_runs(w->stack, w->depth, node, &w->ret), 0 };
    if (!auto_load) r->site[r->nsite - 1].guard = sp_req_defined_guard(w->stack, w->depth, node);
    if (auto_load) {
      r->site[r->nsite - 1].au = 1;
      r->site[r->nsite - 1].au_bare = (unsigned char)au_bare;
      r->site[r->nsite - 1].au_self = sp_au_call_self(w->stack, w->depth, n);
      /* (for its load's place, sp_au_place_sites: the name it registers, and where it stands) */
      SpGraphSite *as = &r->site[r->nsite - 1];
      const pm_node_t *nm = n->arguments->arguments.nodes[0];
      const pm_string_t *u = PM_NODE_TYPE(nm) == PM_SYMBOL_NODE ? &((const pm_symbol_node_t *)nm)->unescaped :
                             PM_NODE_TYPE(nm) == PM_STRING_NODE ? &((const pm_string_node_t *)nm)->unescaped : NULL;
      if (u) {
        as->au_name = sp_xmalloc(pm_string_length(u) + 1);
        memcpy(as->au_name, pm_string_source(u), pm_string_length(u));
        as->au_name[pm_string_length(u)] = '\0';
      }
      as->au_stmt = w->stmt;
      as->au_depth = w->depth;
      as->au_stack = sp_xmalloc(sizeof *as->au_stack * (size_t)(w->depth + 1));
      memcpy(as->au_stack, w->stack, sizeof *as->au_stack * (size_t)w->depth);
    }
    free(method);
    free(path);
  }
visit_children:
  sp_site_walk_push(w, node);
  pm_visit_child_nodes(node, sp_graph_site_visit, w);
  w->depth--;
  return false;
}

/* The load path as the program has made it by the statement the walk is at:
   all of it, in order (`dirs`: the roots from -I with the directories its
   statements have put before and after them), which a file loaded from there
   starts with; NULL for the roots from -I alone. */
static void sp_roots_set(const SpLoadGraph *g, char *const *dirs, int n) {
  for (int i = 0; i < sp_feature_roots_n; i++) free(sp_feature_roots[i]);
  sp_feature_roots_n = 0;
  if (!dirs) { dirs = g->iroots; n = g->niroots; }
  for (int i = 0; i < n; i++) sp_feature_root_at(dirs[i], 0);
}
/* File `f`, named just now by a require of the file being read: it starts
   with the load path as that file has it. */
static void sp_graph_inherit(SpLoadGraph *g, int f) {
  SpGraphFile *r = sp_graph_rec(g, f);
  int n = sp_feature_roots_n;
  r->dirs = n > 0 ? malloc(sizeof *r->dirs * (size_t)n) : NULL;
  if (n > 0 && !r->dirs) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (int i = 0; i < n; i++) {
    r->dirs[i] = strdup(sp_feature_roots[i]);
    if (!r->dirs[i]) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  }
  r->ndirs = n;
}
/* The parse errors of a file. On stderr, formatted as CRuby with Prism prints
   them (sp_errors_format_path): a `file:line: syntax errors found` line, then
   each error under its source line, the same message at the same place once
   (falling back to `file:line:col: message` if the buffer could not be
   formatted). Under --emit-types the JSON is written too, with no types and
   the errors as its diagnostics, Prism's list as it is, the column 0-based as
   Prism gives it: a buffer is unparseable most of the time it is being typed
   into, and its marker belongs on the token, not on line 1. */
static void sp_report_parse_errors(pm_parser_t *parser, const char *file) {
  int formatted = 0;
  pm_buffer_t buf;
  if (pm_buffer_init(&buf)) {
    sp_errors_format_path(parser, file, strlen(file), &buf, sp_stderr_errors_format_type());
    fwrite(pm_buffer_value(&buf), 1, pm_buffer_length(&buf), stderr);
    formatted = pm_buffer_length(&buf) > 0;
    pm_buffer_free(&buf);
  }
  if (!formatted) fprintf(stderr, "Parse errors in '%s':\n", file);
  const char *types_out = g_opt_emit_types;
  FILE *jf = types_out ? fopen(types_out, "w") : NULL;
  if (types_out && !jf) fprintf(stderr, "spinel: cannot write '%s'\n", types_out);
  if (!jf && formatted) return;
  if (jf) fputs("{\n  \"types\": [\n\n  ],\n  \"diagnostics\": [\n", jf);
  int nd = 0;
  pm_diagnostic_t *diag;
  for (diag = (pm_diagnostic_t *)parser->error_list.head; diag; diag = (pm_diagnostic_t *)diag->node.next) {
    pm_line_column_t lc = pm_newline_list_line_column(&parser->newline_list, diag->location.start, parser->start_line);
    pm_line_column_t le = pm_newline_list_line_column(&parser->newline_list, diag->location.end, parser->start_line);
    int line = lc.line, end_line = le.line;
    if (!formatted) fprintf(stderr, "  %s:%d:%d: %s\n", file, line, lc.column + 1, diag->message);
    if (jf) {
      if (nd++) fputs(",\n", jf);
      fputs("    {\"file\":\"", jf);
      json_fputs(file, jf);
      fprintf(jf, "\",\"line\":%d,\"col\":%d,\"end_line\":%d,\"end_col\":%d,\"severity\":\"error\",\"message\":\"",
              line, lc.column, end_line, le.column);
      json_fputs(diag->message, jf);
      fputs("\"}", jf);
    }
  }
  if (jf) {
    fputs("\n  ],\n  \"codegen\": [\n\n  ]\n}\n", jf);
    fclose(jf);
    fprintf(stderr, "Wrote %s\n", types_out);
  }
}

/* Each warning of the parse of a file of the program's own, as CRuby
   writes it when it reads the file: the ones of the default level always,
   the ones ruby -w adds (an unused local, a statement not reached, ...)
   under -w. A compiled binary reads no source when it runs, so the compile
   is where a slip such as a duplicated Hash key can be told. The text of
   -e is named -e, as CRuby names it. */
static void sp_report_parse_warnings(const SpSrcFile *f) {
  const pm_parser_t *parser = &f->parser;
  const char *file = f->shown ? f->shown : f->path;
  if (g_opt_eval_path && strcmp(f->path, g_opt_eval_path) == 0) file = "-e";
  for (const pm_diagnostic_t *d = (const pm_diagnostic_t *)parser->warning_list.head; d;
       d = (const pm_diagnostic_t *)d->node.next) {
    if (d->level == PM_WARNING_LEVEL_VERBOSE && !g_opt_warn_verbose) continue;
    int32_t line = pm_newline_list_line(&parser->newline_list, d->location.start, parser->start_line);
    fprintf(stderr, "spinel: %s:%d: warning: %s\n", file, (int)line, d->message);
  }
}

static void sp_graph_scan_sites(SpLoadGraph *g, int f, const char *path, SpNames *facts, const SpPreFileCtx *pre) {
  SpGraphFile *r = sp_graph_rec(g, f);
  r->had_pre_fold = 0;
  r->has_gvar_alias = 0;
  sp_names_program_file = sp_load_tier(g, f) == SP_LIB_NONE;
  sp_au_forget(f);
  sp_roots_set(g, r->dirs, r->ndirs);
  if (r->has_data_src) {
    g_parser = &r->data_src.parser;
    const pm_node_t *droot = r->data_src.root;
    const pm_statements_node_t *dst = PM_NODE_TYPE_P(droot, PM_PROGRAM_NODE) ? ((const pm_program_node_t *)droot)->statements : NULL;
    SpSiteWalk dw = { g, f, 0, NULL, NULL, 0, 0, { NULL, 0 }, pre, 0, 0, (*sp_load_flags(g, f) & SP_FILE_BUILTIN) != 0 };
    if (dst) {
      dw.stack = malloc(sizeof *dw.stack * (size_t)(dw.cap = 8));
      if (!dw.stack) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
      dw.stack[dw.depth++] = droot;
      for (size_t i = 0; i < dst->body.size; i++) {
        dw.stmt = (int)i; dw.top = dst->body.nodes[i];
        pm_visit_node(dst->body.nodes[i], sp_graph_site_visit, &dw);
      }
      free(dw.stack);
    }
    sp_names_of(facts, &r->data_src.parser, droot, pre, NULL, &r->had_pre_fold);
  }
  g_parser = &r->src.parser;
  const pm_node_t *root = r->src.root;
  const pm_statements_node_t *st = PM_NODE_TYPE_P(root, PM_PROGRAM_NODE) ? ((const pm_program_node_t *)root)->statements : NULL;
  SpSiteWalk w = { g, f, 0, NULL, NULL, 0, 0, { NULL, 0 }, pre, 0, 0, (*sp_load_flags(g, f) & SP_FILE_BUILTIN) != 0 };
  if (st) {
    w.stack = malloc(sizeof *w.stack * (size_t)(w.cap = 32));
    if (!w.stack) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    w.stack[w.depth++] = root;
  }
  char *dir = sp_file_real_dir(path);
  int builtin = (*sp_load_flags(g, f) & SP_FILE_BUILTIN) != 0;
  for (size_t i = 0; st && i < st->body.size; i++) {
    w.stmt = (int)i; w.top = st->body.nodes[i];
    pm_visit_node(st->body.nodes[i], sp_graph_site_visit, &w);
    /* a directory the statement puts on the load path is one for the statements after it */
    if (dir && !builtin && sp_load_path_stmt(&r->src.parser, st->body.nodes[i], dir, 0))
      sp_load_path_stmt(&r->src.parser, st->body.nodes[i], dir, 1);
    else if (!builtin && sp_load_of_program(g, f)) {
      int at = sp_load_path_write(&r->src.parser, st->body.nodes[i]);
      if (at) sp_feature_root_at(SP_ROOT_UNKNOWN, at == 2);
    }
  }
  free(dir);
  free(w.stack);
  sp_names_of(facts, &r->src.parser, r->src.root, pre, &r->has_gvar_alias, &r->had_pre_fold);
}

/* DATA, in an entry file with an `__END__` line whose code names it: the
   code is kept and the data section becomes `BEGIN { require "stringio";
   DATA = StringIO.new(<the whole file>); DATA.pos = <after __END__> }`, so
   DATA reads the data, its pos counts from the file's start and rewind
   reads the program, as CRuby's File does. Another text is returned as
   it is. */
typedef struct { const pm_parser_t *p; int named; } SpDataRef;
/* a read of the constant DATA, bare or `::DATA` */
/* `::DATA`, `Object::DATA` or `::Object::DATA` */
static int sp_data_path_is(const pm_parser_t *p, const pm_node_t *node) {
  const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)node;
  if (!sp_pm_name_is(p, cp->name, "DATA")) return 0;
  const pm_node_t *up = cp->parent;
  if (!up) return 1;
  if (PM_NODE_TYPE(up) == PM_CONSTANT_READ_NODE) return sp_pm_name_is(p, ((const pm_constant_read_node_t *)up)->name, "Object");
  return PM_NODE_TYPE(up) == PM_CONSTANT_PATH_NODE && !((const pm_constant_path_node_t *)up)->parent &&
         sp_pm_name_is(p, ((const pm_constant_path_node_t *)up)->name, "Object");
}
static bool sp_data_ref_visit(const pm_node_t *node, void *data) {
  SpDataRef *r = data;
  if (r->named) return false;
  pm_node_type_t t = PM_NODE_TYPE(node);
  if (t == PM_CONSTANT_READ_NODE)
    r->named = sp_pm_name_is(r->p, ((const pm_constant_read_node_t *)node)->name, "DATA");
  /* (`DATA ||= x`, `&&=` and `+=` read it first) */
  else if (t == PM_CONSTANT_OR_WRITE_NODE || t == PM_CONSTANT_AND_WRITE_NODE || t == PM_CONSTANT_OPERATOR_WRITE_NODE)
    r->named = sp_pm_name_is(r->p, t == PM_CONSTANT_OR_WRITE_NODE ? ((const pm_constant_or_write_node_t *)node)->name
                                   : t == PM_CONSTANT_AND_WRITE_NODE ? ((const pm_constant_and_write_node_t *)node)->name
                                   : ((const pm_constant_operator_write_node_t *)node)->name, "DATA");
  else if (t == PM_CONSTANT_PATH_NODE) r->named = sp_data_path_is(r->p, node);
  /* (a plain `::DATA = x` writes it: the receiver and the value are read) */
  else if (t == PM_CONSTANT_PATH_WRITE_NODE) {
    const pm_constant_path_node_t *tg = ((const pm_constant_path_write_node_t *)node)->target;
    if (tg && tg->parent) pm_visit_node(tg->parent, sp_data_ref_visit, r);
    if (!r->named) pm_visit_node(((const pm_constant_path_write_node_t *)node)->value, sp_data_ref_visit, r);
    return false;
  }
  return !r->named;
}
typedef struct { const char *bytes; size_t len; int done; } SpDataPayload;
static bool sp_data_payload_visit(const pm_node_t *node, void *data) {
  SpDataPayload *p = data;
  if (p->done) return false;
  if (PM_NODE_TYPE(node) == PM_STRING_NODE) {
    pm_string_node_t *sn = (pm_string_node_t *)node;
    if (pm_string_length(&sn->unescaped) == 0) {
      pm_string_free(&sn->unescaped);
      pm_string_shared_init(&sn->unescaped, (const uint8_t *)p->bytes, (const uint8_t *)p->bytes + p->len);
      p->done = 1;
      return false;
    }
  }
  return true;
}

/* Attach a tiny synthetic `BEGIN { require "stringio"; DATA = StringIO.new("");
   DATA.pos = <after __END__> }` prelude to the already-parsed entry file `r`
   when its code reads DATA. Avoids re-parsing or re-escaping the entry file;
   the StringNode's unescaped buffer points directly at r->text[0..n). */
static void sp_entry_data_attach(SpGraphFile *r, size_t n, const char *path) {
  const uint8_t *d = r->src.parser.data_loc.start;
  if (!d || !r->src.root) return;
  SpDataRef dr = { &r->src.parser, 0 };
  pm_visit_node(r->src.root, sp_data_ref_visit, &dr);
  if (!dr.named) return;
  size_t code = (size_t)(d - r->src.parser.start);
  const char *nl = code < n ? memchr(r->text + code, '\n', n - code) : NULL;
  size_t pos = nl ? (size_t)(nl + 1 - r->text) : n;
  /* Anchor line numbers at the first BEGIN (or the __END__ line if none). */
  const uint8_t *at = d;
  pm_statements_node_t *top = ((pm_program_node_t *)r->src.root)->statements;
  for (size_t i = 0; top && i < top->body.size; i++)
    if (PM_NODE_TYPE(top->body.nodes[i]) == PM_PRE_EXECUTION_NODE) {
      at = top->body.nodes[i]->location.start;
      break;
    }
  int32_t line = pm_newline_list_line(&r->src.parser.newline_list, at, r->src.parser.start_line);
  char *prelude = malloc(128);
  if (!prelude) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  int plen = snprintf(prelude, 128, "BEGIN { require \"stringio\"; DATA = StringIO.new(\"\"); DATA.pos = %zu }\n", pos);
  r->data_text = prelude;
  r->data_src.path = path;
  r->data_src.shown = NULL;
  sp_pm_parser_init_at(&r->data_src.parser, prelude, (size_t)plen, path, line);
  r->data_src.root = pm_parse(&r->data_src.parser);
  SpDataPayload pl = { r->text, n, 0 };
  if (r->data_src.root) pm_visit_node(r->data_src.root, sp_data_payload_visit, &pl);
  r->has_data_src = 1;
}

/* ---- the files a glob of the source tree requires ----
 *
 * `Dir[File.expand_path("versions/*.rb", __dir__)].sort.each { |f| require_relative f }`
 * as a statement of a file's top level: a program loads the files that are
 * there when it is compiled, so the statement is read as their requires, in
 * the order of their names, which is the order both Dir and sort give them.
 * A glob of one `*`, in the last segment of a path under the file's own
 * directory (`__dir__`, `__FILE__`) that the evaluator knows; any other, or
 * one that names no file, is left to the run. */

/* The file's directory while such a path is evaluated: a path that does not
   begin with it is a place of the machine, which the compiler does not read */
#define SP_GLOB_DIR "/\001"

/* The one plain argument of `n`, which has no block, else NULL */
static pm_node_t *sp_one_arg(const pm_call_node_t *n) {
  if (n->block || !n->arguments || n->arguments->arguments.size != 1) return NULL;
  pm_node_t *a = n->arguments->arguments.nodes[0];
  return PM_NODE_TYPE(a) == PM_SPLAT_NODE || PM_NODE_TYPE(a) == PM_KEYWORD_HASH_NODE ? NULL : a;
}

/* The glob of statement `stmt` when it is such a loop, and in *req the
   require of its block; else NULL */
static pm_node_t *sp_glob_loop(const pm_parser_t *pp, const pm_node_t *stmt, const pm_call_node_t **req) {
  if (PM_NODE_TYPE(stmt) != PM_CALL_NODE) return NULL;
  const pm_call_node_t *each = (const pm_call_node_t *)stmt;
  if (!sp_pm_name_is(pp, each->name, "each") || each->arguments || !each->block || !each->receiver ||
      PM_NODE_TYPE(each->block) != PM_BLOCK_NODE || PM_NODE_TYPE(each->receiver) != PM_CALL_NODE) return NULL;
  const pm_call_node_t *l = (const pm_call_node_t *)each->receiver;
  if (sp_pm_name_is(pp, l->name, "sort") && !l->arguments && !l->block && l->receiver && PM_NODE_TYPE(l->receiver) == PM_CALL_NODE)
    l = (const pm_call_node_t *)l->receiver;
  const pm_node_t *d = l->receiver;
  if (!d || !(sp_pm_name_is(pp, l->name, "[]") || sp_pm_name_is(pp, l->name, "glob"))) return NULL;
  pm_constant_id_t did = PM_NODE_TYPE(d) == PM_CONSTANT_READ_NODE ? ((const pm_constant_read_node_t *)d)->name
                       : PM_NODE_TYPE(d) == PM_CONSTANT_PATH_NODE && !((const pm_constant_path_node_t *)d)->parent
                         ? ((const pm_constant_path_node_t *)d)->name : 0;
  if (!did || !sp_pm_name_is(pp, did, "Dir")) return NULL;
  /* the block: one parameter, and the require of it alone */
  const pm_block_node_t *bk = (const pm_block_node_t *)each->block;
  if (!bk->parameters || PM_NODE_TYPE(bk->parameters) != PM_BLOCK_PARAMETERS_NODE || !bk->body ||
      PM_NODE_TYPE(bk->body) != PM_STATEMENTS_NODE || ((const pm_statements_node_t *)bk->body)->body.size != 1) return NULL;
  const pm_block_parameters_node_t *bp = (const pm_block_parameters_node_t *)bk->parameters;
  const pm_parameters_node_t *pa = bp->parameters;
  const pm_node_t *r = ((const pm_statements_node_t *)bk->body)->body.nodes[0];
  if (!pa || bp->locals.size || pa->requireds.size != 1 || pa->optionals.size || pa->rest || pa->posts.size ||
      pa->keywords.size || pa->keyword_rest || pa->block || PM_NODE_TYPE(pa->requireds.nodes[0]) != PM_REQUIRED_PARAMETER_NODE ||
      PM_NODE_TYPE(r) != PM_CALL_NODE) return NULL;
  const pm_call_node_t *q = (const pm_call_node_t *)r;
  const pm_node_t *a = sp_one_arg(q);
  if (q->receiver || !a || PM_NODE_TYPE(a) != PM_LOCAL_VARIABLE_READ_NODE ||
      ((const pm_local_variable_read_node_t *)a)->name != ((const pm_required_parameter_node_t *)pa->requireds.nodes[0])->name ||
      !(sp_pm_name_is(pp, q->name, "require") || sp_pm_name_is(pp, q->name, "require_relative"))) return NULL;
  *req = q;
  return sp_one_arg(l);
}

/* The files the glob `pat` (an absolute path) names, sorted; 0 for none or
   a glob of another form */
static int sp_glob_files(char *pat, char ***out) {
  char *seg = strrchr(pat, '/'), *star = strchr(pat, '*');
  if (pat[0] != '/' || !star || star < seg || strchr(star + 1, '*') || strpbrk(pat, "?[]{}\\")) return 0;
  *seg++ = 0;
  *star++ = 0;
  size_t pl = strlen(seg), sl = strlen(star);
  if (sl < 3 || strcmp(star + sl - 3, ".rb") != 0) return 0;
  DIR *d = opendir(*pat ? pat : "/");
  struct dirent *de;
  int n = 0, cap = 0;
  char **v = NULL;
  while (d && (de = readdir(d)) != NULL) {
    size_t l = strlen(de->d_name);
    if ((!pl && de->d_name[0] == '.') || l < pl + sl || strncmp(de->d_name, seg, pl) != 0 || strcmp(de->d_name + l - sl, star) != 0) continue;
    size_t need = strlen(pat) + l + 2;
    char *p = sp_xmalloc(need);
    snprintf(p, need, "%s/%s", pat, de->d_name);
    if (!sp_lib_file(p)) { free(p); continue; }
    v = sp_grow_strs(v, n, &cap, 16);
    v[n++] = p;
  }
  if (d) closedir(d);
  if (n) qsort(v, (size_t)n, sizeof *v, sp_names_cmp);
  *out = v;
  return n;
}

/* Call `q` of the string `path`, at `loc` */
static pm_node_t *sp_syn_require(pm_parser_t *pp, const pm_call_node_t *q, pm_location_t loc, const char *path) {
  pm_arguments_node_t *a = sp_xcalloc(1, sizeof *a);
  a->base.type = PM_ARGUMENTS_NODE;
  a->base.node_id = ++pp->node_id;
  a->base.location = loc;
  pm_node_list_append(&a->arguments, sp_syn_str(pp, loc, path, strlen(path)));
  pm_call_node_t *n = sp_xcalloc(1, sizeof *n);
  n->base.type = PM_CALL_NODE;
  n->base.flags = q->base.flags;
  n->base.node_id = ++pp->node_id;
  n->base.location = loc;
  n->message_loc = q->message_loc;
  n->name = q->name;
  n->arguments = a;
  return (pm_node_t *)n;
}

/* The top level of file `f`, just parsed, with each such loop replaced */
static void sp_expand_glob_requires(const SpLoadGraph *g, int f, SpSrcFile *src) {
  pm_statements_node_t *top = src->root ? ((pm_program_node_t *)src->root)->statements : NULL;
  for (size_t i = 0; top && i < top->body.size; i++) {
    const pm_call_node_t *q = NULL;
    pm_node_t *stmt = top->body.nodes[i], *glob = sp_glob_loop(&src->parser, stmt, &q);
    if (!glob) continue;
    char *dir = sp_req_dir(g, f), pat[1024], **v = NULL;
    const size_t mark = strlen(SP_GLOB_DIR);
    PevCtx ev;
    memset(&ev, 0, sizeof ev);
    ev.parser = &src->parser;
    ev.dir = SP_GLOB_DIR;
    Mv p;
    int n = 0;
    if (pev_eval(&ev, glob, &p) && p.k == MV_STR && strncmp(p.s, SP_GLOB_DIR "/", mark + 1) == 0 &&
        strlen(dir) + strlen(p.s + mark) < sizeof pat) {
      snprintf(pat, sizeof pat, "%s%s", dir, p.s + mark);
      sp_normalize_dots(pat);
      n = sp_glob_files(pat, &v);
    }
    free(dir);
    /* (the entry file is no feature yet: the loop would run it again) */
    int entry = 0;
    for (int k = 0; k < n && !entry; k++) {
      char *real = sp_canonical_path(v[k]);
      entry = real && strcmp(real, g->file[0]) == 0;
      free(real);
    }
    if (n && !entry) {
      pm_location_t loc = stmt->location;
      for (int k = 0; k < n; k++) pm_node_list_append(&top->body, sp_syn_require(&src->parser, q, loc, v[k]));
      /* the new ones, at the end, to the loop's place */
      size_t old = top->body.size - (size_t)n;
      pm_node_t **made = sp_xmalloc(sizeof *made * (size_t)n);
      memcpy(made, top->body.nodes + old, sizeof *made * (size_t)n);
      memmove(top->body.nodes + i + (size_t)n, top->body.nodes + i + 1, sizeof *made * (old - i - 1));
      memcpy(top->body.nodes + i, made, sizeof *made * (size_t)n);
      top->body.size--;
      free(made);
      pm_node_destroy(&src->parser, stmt);
      i += (size_t)n - 1;
    }
    for (int k = 0; k < n; k++) free(v[k]);
    free(v);
  }
}

/* file `f` of graph `g` read and parsed, before any
   file is flattened: its requires resolved (each target file a file of the
   graph, read in its turn) and the names it uses added to `facts`. 0 when it
   could not be read or parsed (reported). */
static int sp_graph_read(SpLoadGraph *g, int f, const char *source_file, SpNames *facts) {
  const char *path = f ? g->file[f] : source_file;
  if (!f) sp_main_path = source_file;
  SpGraphFile *r = sp_graph_rec(g, f);
  size_t tlen = r->text_len;
  int tier = sp_load_tier(g, f);
  if (!r->read || (r->read_tier < SP_LIB_BUILTIN && tier >= SP_LIB_BUILTIN)) {
    if (r->read) {
      sp_req_wrap_forget(f);
      sp_src_file_free(&r->src);
      free(r->text);
      free(r->owned_path);
      r->owned_path = NULL;
      r->read = 0;
    }
    /* (a library of the compiler's has its declarations appended, by the
       tier the require that found the file gave it, and beside the path the
       require found it at: a package file that is a symlink has its
       declarations beside the link) */
    tlen = 0;
    char *text = sp_lib_text_appended(read_file_len(path, &tlen), &tlen, f ? g->found[f] : source_file, tier);
    if (!text) { fprintf(stderr, "spinel_parse: cannot open '%s'\n", path); return 0; }
    r->text = text;
    r->text_len = tlen;
    r->read_tier = tier;
    sp_src_file_parse(&r->src, text, tlen, path);
    r->read = 1;
  }
  if (f && sp_load_tier(g, f) == SP_LIB_NONE) r->src.shown = sp_shown_path(path, source_file);   /* (the entry is named as given) */
  sp_src_file_note_defers(&r->src);
  sp_src_file_warn_encoding(&r->src);
  if (r->src.parser.error_list.size) {
    sp_report_parse_errors(&r->src.parser, r->src.shown ? r->src.shown : path);
    return 0;
  }
  if (tier == SP_LIB_NONE || tier == SP_LIB_ROOT) sp_expand_glob_requires(g, f, &r->src);
  if (!f && r->src.parser.data_loc.start) sp_entry_data_attach(r, tlen, path);
  sp_src_file_fsl(&r->src);   /* (its pragma's warning; every literal is frozen) */
  if (sp_load_tier(g, f) == SP_LIB_NONE && !(*sp_load_flags(g, f) & SP_FILE_BUILTIN))
    sp_report_parse_warnings(&r->src);
  if (!(*sp_load_flags(g, f) & SP_FILE_BUILTIN)) {
    sp_pre_scan_file(&r->src.parser, r->src.root, g->has_pre_inherit ? &g->pre_inherit : NULL, &r->pre);
    r->has_pre = 1;
    if (sp_pre_ctx_merge(&g->pre_inherit, &r->pre)) { g->pre_tightened = 1; g->pre_gen++; }
    g->has_pre_inherit = 1;
  }
  sp_graph_scan_sites(g, f, path, facts, g->has_pre_inherit ? &g->pre_inherit : NULL);
  return 1;
}

/* LoadNode `id`, flattened from require `call` of the
   file being flattened, carries what the call's site resolved to. The site
   is found by its call node, not by its place: flatten meets a file's
   requires in its own order, which is not the tree's everywhere (a begin's
   ensure comes before its else), and two requires on one line differ only
   by their node. The search starts at the site after the last one taken,
   where the next one nearly always is. 1 when the path is computed when
   the require runs (its LoadNode keeps the expression). */
static int sp_graph_site_take(int id, const pm_node_t *call) {
  static const char *const how_name[] = { "file", "native", "core", "none", "set" };   /* (SP_LOAD_*) */
  SpGraphFile *r = g_flat_sites.r;
  for (int i = 0; r && i < r->nsite; i++) {
    int k = (g_flat_sites.next + i) % r->nsite;
    if (r->site[k].call != call) continue;
    r->site[k].taken++;
    g_flat_sites.next = k + 1;
    SpLoadEdge *e = &g_flat_sites.g->edge[r->site[k].edge];
    e->node = id;
    int auto_load = sp_pm_name_is(g_parser, ((const pm_call_node_t *)call)->name, "autoload");
    if (r->site[k].deferred) emit_int(id, "req_deferred", 1);
    emit_str(id, "how", how_name[e->how]);
    if (e->to >= 0) emit_int(id, "target_file", e->to);
    /* the path a computed expression names, when it names one */
    if (e->how != SP_LOAD_SET &&
        PM_NODE_TYPE(((const pm_call_node_t *)call)->arguments->arguments.nodes[auto_load ? 1 : 0]) != PM_STRING_NODE)
      emit_str(id, "path", e->name);
    /* a set: the files it may name (prog_load_cand), or any (open) */
    /* (a plugin loader's: not with a Gem of the program's own, and never the entry or a builtins/ file, which
       Gem.find_files does not answer: desugar_gem_find_files) */
    /* (nor one that may name a library without a file, which only the run's table has) */
    if (e->how == SP_LOAD_SET && e->open && e->pat_pre && !e->fileless && !(e->gem_glob && sp_gem_own)) {
      SpLoadGraph *g = g_flat_sites.g;
      free(e->cand);
      e->cand = malloc(sizeof(int) * (size_t)(g->nfile + 1));
      if (!e->cand) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
      e->ncand = 0;
      for (int f = 0; f < g->nfile; f++)
        if ((!e->gem_glob || (f > 0 && !(*sp_load_flags(g, f) & SP_FILE_BUILTIN))) &&
            sp_req_pattern_names(e->pat_pre, e->pat_suf, g->file[f])) e->cand[e->ncand++] = f;
      e->open = 0;
    }
    if (e->how == SP_LOAD_SET) {
      if (e->open) emit_int(id, "open", 1);
      if (e->per_word) emit_int(id, "per_word", 1);
      char *dir = strdup(g_flat_sites.g->file[e->from]), *sl = dir ? strrchr(dir, '/') : NULL;   /* the requiring file's directory */
      if (!dir) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
      if (sl) *sl = 0;
      emit_str(id, "dir", dir);
      free(dir);
      if (e->ncand > 0) nt_add_load_cands(out_nt, id, e->cand, e->ncand);
      if (e->fileless) emit_str(id, "fileless", e->fileless);
    }
    /* one that names no file: the feature its LoadError names, the path
       as written for a require, from the file's directory for a
       require_relative */
    if (e->how == SP_LOAD_NONE) {
      if (!g_flat_builtin) g_require_unread = 1;
      char feature[1024];
      if (e->plain) snprintf(feature, sizeof feature, "%s", e->name);
      else sp_load_rel_path(g_flat_sites.g, e->from, e->name, feature, sizeof feature);
      emit_str(id, "feature", feature);
    }
    return e->how == SP_LOAD_SET;
  }
  return 0;
}

/* file `f` of graph `g`, read before (sp_graph_read),
   flattened into the table as a root of its own (its ProgramNode carries
   its graph id, `load_file`; the entry's is the table's root), each of its
   requires a LoadNode carrying what it loads, and its inline RBS read from
   its own comments. 0 on an error in an annotation or an internal error
   (reported). */
static int sp_graph_flatten(SpLoadGraph *g, int f, const char *source_file) {
  SpGraphFile *r = sp_graph_rec(g, f);
  /* the file in the table's file list, in graph order: flatten stamps a
     node's position from this parse, and a builtins/ root's nodes as
     builtin ones; a file is named as a message names it (sp_shown_path),
     its #line directives too */
  /* sp_file_table[0..g->nfile-1] is pre-seeded in lockstep with g->file[] so
     every graph file f has table id f (display-only `#<SPINEL_SOURCE>` names
     append at >= g->nfile). */
  g_flat_file = f;
  g_flat_builtin = (*sp_load_flags(g, f) & SP_FILE_BUILTIN) != 0;
  g_bi_base = -1;
  g_parser = &r->src.parser;
  g_source_file = source_file;
  g_flat.top_stmts = NULL;
  /* inline RBS over the file's own comment list, its facts stamped on the
     file's own nodes as flatten makes them */
  if (!g_flat_builtin &&
      sp_inline_rbs_run(&r->src.parser, r->src.root, sp_file_table[g_flat_file], g_flat_file, g_flat_builtin) > 0) {
    sp_inline_rbs_failed = 1;
    sp_inline_rbs_free();
    return 0;
  }
  /* a `#<SPINEL_SOURCE>file:line` marker in the file pins the positions
     after it: compact sorted spans built from Prism's comment_list */
  g_flat.disp = NULL; g_flat.ndisp = 0;
  sp_build_disp_spans(&r->src.parser, g_flat_file);
  g_flat_sites = (SpGraphFlat){ g, r, 0 };
  g_flat_pre = g->has_pre_inherit ? &g->pre_inherit : (r->has_pre ? &r->pre : NULL);
  g_in_pattern = 0;
  g_in_basic_object = 0;
  size_t saved_sym_cap = 0;
  SpSymId *saved_sym_map = sp_pm_sym_push(g_parser, &saved_sym_cap);
  int start = node_counter, root = flatten(r->src.root);
  sp_pm_sym_pop(saved_sym_map, saved_sym_cap);
  if (r->has_data_src) {
    g_parser = &r->data_src.parser;
    pm_statements_node_t *dst = ((pm_program_node_t *)r->data_src.root)->statements;
    if (dst && dst->body.size == 1) {
      size_t dsym_cap = 0;
      SpSymId *dsym_map = sp_pm_sym_push(g_parser, &dsym_cap);
      int pre_id = flatten(dst->body.nodes[0]);
      sp_pm_sym_pop(dsym_map, dsym_cap);
      int st = nt_ref(out_nt, root, "statements"), n = 0;
      if (st >= 0) {
        const int *v = nt_arr(out_nt, st, "body", &n);
        int at = n;
        for (int i = 0; i < n; i++)
          if (nt_kind(out_nt, v[i]) == NK_PreExecutionNode) { at = i; break; }
        int *nv = malloc(sizeof(int) * (size_t)(n + 1));
        if (!nv) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
        if (at) memcpy(nv, v, sizeof(int) * (size_t)at);
        nv[at] = pre_id;
        if (n > at) memcpy(nv + at + 1, v + at, sizeof(int) * (size_t)(n - at));
        nt_node_set_arr(out_nt, st, "body", nv, n + 1);
        free(nv);
      }
    }
    g_parser = &r->src.parser;
  }
  g_flat_pre = NULL;
  g_in_pattern = 0;
  g_in_basic_object = 0;
  g_flat.top_stmts = NULL;
  g_flat_sites = (SpGraphFlat){ NULL, NULL, 0 };
  free(g_flat.disp);
  g_flat.disp = NULL; g_flat.ndisp = 0;
  sp_inline_rbs_done();
  sp_inline_rbs_free();
  if (!f) out_nt->root_id = root;
  r->root = root;
  emit_int(root, "load_file", f);
  emit_str(root, "file_path", g->file[f]);
  if (f > 0) {   /* the bare features a computed require may name it by (prog_load_cand / sp_require_search) */
    char *bare = sp_bare_features(g, f);
    if (bare) emit_str(root, "bare_features", bare);
    free(bare);
  }
  if (!f) {   /* the run-time $LOAD_PATH as CRuby's starts: -I's directories, then the compiler's feature root */
    char *dirs = sp_seed_dirs(g);
    /* the library directory, as sp_lib_lookup finds lib/: <exe dir>/lib, or one level up
       when the compiler binary is in bin/ or build/ (then <exe dir>/lib is no directory) */
    char root_dir[1100];
    char *lib = realpath(g->lib_dir, NULL);
    if (!lib) {
      snprintf(root_dir, sizeof root_dir, "%.*s/../lib", strlen(g->lib_dir) > 4 ? (int)(strlen(g->lib_dir) - 4) : 0, g->lib_dir);
      lib = realpath(root_dir, NULL);
    }
    snprintf(root_dir, sizeof root_dir, "%s", lib ? lib : g->lib_dir);
    free(lib);
    if (dirs) emit_str(root, "load_dirs", dirs);
    emit_str(root, "load_root", root_dir);
    free(dirs);
  }
  /* each site made one LoadNode, and each LoadNode took a site */
  int loads = 0, once = 1;
  for (int id = start; id < node_counter; id++) loads += nt_kind(out_nt, id) == NK_LoadNode;
  for (int i = 0; i < r->nsite; i++)
    loads += r->site[i].is_autoload;
  for (int i = 0; i < r->nsite; i++) once &= r->site[i].taken == 1;
  if (!once || loads != r->nsite) {
    fprintf(stderr, "spinel_parse: internal error: the requires of '%s' and its LoadNodes do not pair one to one\n",
            f ? g->file[f] : source_file);
    return 0;
  }
  return 1;
}

/* Boot library `b` loads at the program's start: its file a file of the
   graph, loaded by an edge of the entry's ahead of its statements (CRuby's
   core is loaded before any of them). Its edge; the LoadNode is made once
   the entry is flattened (sp_graph_boot_node). */
static int sp_graph_boot_load(SpLoadGraph *g, const SpBootLib *b) {
  sp_feature_mark(b->lib);
  int to = sp_load_file(g, b->path);
  *sp_load_flags(g, to) |= SP_FILE_BOOT;
  /* (builtins/ostruct.rb's class is Ruby as a library's: its method_missing answers calls on the program's objects,
     which the analysis does not ask a builtin's) */
  int tier = b->tier == SP_LIB_BUILTIN && !strcmp(b->lib, "builtins/ostruct") ? SP_LIB_LIB : b->tier;
  if (tier == SP_LIB_BUILTIN) *sp_load_flags(g, to) |= SP_FILE_BUILTIN;
  sp_load_set_tier(g, to, tier);
  sp_load_edge(&g->edge, &g->nedge, &g->edgecap, 0, 0, 1, b->lib, SP_LOAD_FILE, to);
  g->edge[g->nedge - 1].top = 1;
  return g->nedge - 1;
}

/* Emit a boot library LoadNode for `target_file` (`lib`) at statement index
   `at` of the entry root's body, returning the new LoadNode id. */
static int sp_boot_emit_load_node(int target_file, const char *lib, int at) {
  int id = node_counter++;
  nt_put_kind(out_nt, id, NK_LoadNode);
  emit_str(id, "method", "require");
  emit_str(id, "path", lib);
  emit_str(id, "how", "file");
  emit_int(id, "target_file", target_file);
  emit_int(id, "boot", 1);
  int st = nt_ref(out_nt, out_nt->root_id, "statements"), n = 0;
  const int *v = nt_arr(out_nt, st, "body", &n);
  int *nv = malloc(sizeof(int) * (size_t)(n + 1));
  if (!nv) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  if (at) memcpy(nv, v, sizeof(int) * (size_t)at);
  nv[at] = id;
  if (n > at) memcpy(nv + at + 1, v + at, sizeof(int) * (size_t)(n - at));
  nt_node_set_arr(out_nt, st, "body", nv, n + 1);
  free(nv);
  return id;
}

/* Boot library edge `e`'s LoadNode, statement `at` of the entry's body: the
   boot libraries ahead of the entry's statements in the order they load,
   as their statement indices (`b - nboot`, sp_graph_boot) say. */
static void sp_graph_boot_node(SpLoadGraph *g, int e, int at) {
  g->edge[e].node = sp_boot_emit_load_node(g->edge[e].to, g->edge[e].name, at);
}

/* Is edge `e` a require of `feature` the runtime answers natively? */
static int sp_edge_native_require(const SpLoadEdge *e, const char *feature) {
  size_t fl = strlen(feature);
  for (const char *l = e->fileless; l && *l; l = strchr(l, '\n') + 1)   /* (or may name it: sp_req_file) */
    if (*l == 'n' && strncmp(l + 1, feature, fl) == 0 && (l[1 + fl] == '\n' || strncmp(l + 1 + fl, ".rb\n", 4) == 0)) return 1;
  return e->how == SP_LOAD_NATIVE && strncmp(e->name, feature, fl) == 0 &&
         (!e->name[fl] || strcmp(e->name + fl, ".rb") == 0);
}

/* Is edge `e` a plain require of `feature` that a pre-installed package's
   file answers ("psych")? Its file, or -1. */
static int sp_edge_package_require(SpLoadGraph *g, const SpLoadEdge *e, const char *feature) {
  size_t fl = strlen(feature);
  for (int i = 0; e->how == SP_LOAD_SET && e->open && i < e->ncand; i++) {
    const char *p = g->file[e->cand[i]];
    size_t pl = strlen(p);
    if (sp_load_tier(g, e->cand[i]) == SP_LIB_PACKAGE && pl > fl + 4 && p[pl - fl - 4] == '/' &&
        strncmp(p + pl - fl - 3, feature, fl) == 0 && strcmp(p + pl - 3, ".rb") == 0) return e->cand[i];
  }
  if (e->how != SP_LOAD_FILE || !e->plain || e->to < 0 || strncmp(e->name, feature, fl) != 0 ||
      (e->name[fl] && strcmp(e->name + fl, ".rb") != 0) || sp_load_tier(g, e->to) != SP_LIB_PACKAGE)
    return -1;
  return e->to;
}

/* Add-on `b` loads with the require that makes it available: each
   `require "<rides>"` edge, the runtime's native one until now, resolves to
   the add-on's file instead, and its LoadNode takes that when its file is
   flattened. Where a package's file answers the require, every edge to
   that file takes the add-on's instead, which requires the file itself
   (the add-on's own edges are read after this). */
static void sp_graph_addon_load(SpLoadGraph *g, const SpBootLib *b) {
  int ridden = -1;
  char rp[1024];
  if (b->package && sp_package_file(g->lib_dir, b->package, b->rides, rp, sizeof rp)) {
    /* (the package's own file: another add-on of it may already stand
       between the requires and the file, and then this one goes between
       that add-on and the file) */
    char *canon = sp_canonical_path(rp);
    for (int i = 0; i < g->nfile && ridden < 0; i++) if (!strcmp(g->file[i], canon)) ridden = i;
    free(canon);
  }
  int to = sp_load_file(g, b->path);
  sp_load_set_tier(g, to, b->tier);
  /* (a path only the run knows names it by the feature: sp_bare_features) */
  int k = 0;
  while (k < g->naddon && strcmp(g->addon[k].rides, b->rides) != 0) k++;
  SP_VEC_ENSURE(g->addon, g->addoncap, k + 1, 4);
  g->addon[k].to = to;
  g->addon[k].rides = b->rides;
  if (k == g->naddon) g->naddon++;
  for (int i = 0; i < g->nedge; i++)
    if (g->edge[i].how == SP_LOAD_SET) {
      SpLoadEdge *q = &g->edge[i];
      int may = sp_edge_native_require(q, b->rides);
      for (int j = 0; j < q->ncand; j++) {
        may |= ridden >= 0 && q->cand[j] == ridden;
        if (q->cand[j] == to) { may = 0; break; }
      }
      if (!may) continue;
      q->cand = sp_xrealloc(q->cand, sizeof(int) * (size_t)(q->ncand + 1));
      q->cand[q->ncand++] = to;
    }
    else if (sp_edge_native_require(&g->edge[i], b->rides) ||
        (ridden >= 0 && g->edge[i].how == SP_LOAD_FILE && g->edge[i].to == ridden)) {
      g->edge[i].how = SP_LOAD_FILE;
      g->edge[i].to = to;
    }
}

/* Do two String or Symbol literals of the program spell name when joined (a head and a tail, each one literal)? */
static int sp_names_split_spelled(SpNames *facts, const char *name) {
  size_t n = strlen(name);
  char k[300];
  if (n < 2 || n + 3 > sizeof k) return 0;
  /* Not a piece of one or two characters: a large program holds most of those as literals, and "G" with "em" loaded
     builtins/gem, whose Gem::Specification.include? then took every class value's include? */
  for (size_t i = 3; i + 3 <= n; i++) {
    snprintf(k, sizeof k, "s:%.*s", (int)i, name);
    if (!sp_names_has(facts, k)) continue;
    snprintf(k, sizeof k, "s:%s", name + i);
    if (sp_names_has(facts, k)) return 1;
  }
  return 0;
}

/* ...or by the other name Enumerable has for a definition of library `b` (LR_ENUM_NAME: detect is find), as a String or
   a Symbol that a send may take for its name? The arm of such a send is the definition's call. */
static int sp_boot_lib_alias_spelled(SpNames *facts, const SpBootLib *b) {
  const LowerRow *r;
  for (int i = 0; (r = lower_row_at(i)) != NULL; i++) {
    if (r->family != LR_ENUM_NAME || !r->lib || strcmp(r->lib, b->lib)) continue;
    char k[300];
    for (int t = 0; t < 2; t++) {
      snprintf(k, sizeof k, "%c:%s", "sm"[t], r->name);
      if (sp_names_has(facts, k)) return 1;
    }
  }
  return 0;
}

/* Does the program name what library `b` defines? `facts` are the names of
   every file read so far; `dyn` says its literals count as names too. */
static int sp_boot_lib_named(SpNames *facts, SpBootLib *b, int dyn) {
  const char *const *ev = b->static_entry ? b->static_entry : (const char *const *)b->entry.v;
  int en = b->static_entry ? b->static_entry_n : b->entry.n;
  /* a "!" name keeps it out when the program has that fact (sp_bundled_parts) */
  for (int i = 0; i < en; i++) if (ev[i][0] == '!' && sp_names_has(facts, ev[i] + 1)) return 0;
  for (int i = 0; i < en; i++) {
    const char *e = ev[i];
    if (e[0] == '!') continue;
    if (sp_names_has(facts, e)) return 1;
    if (!strcmp(e, "u:Queue") && sp_names_queue_alias_subclassed(facts)) return 1;
    /* (a call on a constant, by a name the run knows: both its constant and its method spelled as literals) */
    if (dyn && e[0] == 'r') {
      const char *dot = strrchr(e + 2, '.');
      char k[300];
      if (!dot || (size_t)(dot - (e + 2)) + 3 > sizeof k) continue;
      snprintf(k, sizeof k, "s:%.*s", (int)(dot - (e + 2)), e + 2);
      if (!sp_names_has(facts, k)) continue;
      snprintf(k, sizeof k, "s:%s", dot + 1);
      if (sp_names_has(facts, k)) return 1;
    }
    if (dyn && e[0] != 'l') {
      char k[300];
      snprintf(k, sizeof k, "s:%s", e + 2);
      if (sp_names_has(facts, k)) return 1;
      if (e[0] == 'c') { snprintf(k, sizeof k, "m:%s", e + 2); if (sp_names_has(facts, k)) return 1; }
      /* (or two literals that spell it joined, `("group" + by).to_sym` with by "_by") */
      if (sp_names_split_spelled(facts, e + 2)) return 1;
    }
  }
  return dyn && sp_boot_lib_alias_spelled(facts, b);
}

/* ---- The parts of the bundled packages a program gets by what it writes ----
 * A file of a pre-installed package that loads when the program writes one
 * of its names (the facts of sp_names_visit). With `rides`, it is an add-on
 * of that require, which the package's own file answers: it loads only in a
 * program that makes the require, between the require and the file. Without,
 * it loads as the libraries CRuby has at boot do. A name that begins with
 * "!" keeps it out when the program has that fact. The table is the
 * compiler's, for its own packages: a package a user writes has no row. */
static const char *const sp_part_psych_nodes[] = {
  "c:Psych::Nodes", "c:Psych::TreeBuilder", "c:Psych::Handler", "c:Psych::Handlers", "c:Psych::Parser",
  "c:YAML::Nodes", "c:YAML::TreeBuilder", "c:YAML::Handler", "c:YAML::Handlers", "c:YAML::Parser",
  "r:Psych.parse", "r:Psych.parse_stream", "r:Psych.parse_file", "r:Psych.parser",
  "r:YAML.parse", "r:YAML.parse_stream", "r:YAML.parse_file", "r:YAML.parser",
  /* (and what may reach them by a name only the run knows, or through the module held) */
  "r:Psych.send", "r:Psych.public_send", "r:Psych.__send__", "r:Psych.method", "r:Psych.public_method",
  "r:Psych.singleton_method", "r:Psych.respond_to?", "r:Psych.const_get", "r:Psych.constants",
  "r:Psych.methods", "r:Psych.singleton_methods", "v:Psych",
  "r:YAML.send", "r:YAML.public_send", "r:YAML.__send__", "r:YAML.method", "r:YAML.public_method",
  "r:YAML.singleton_method", "r:YAML.respond_to?", "r:YAML.const_get", "r:YAML.constants", "r:YAML.methods",
  "r:YAML.singleton_methods", "v:YAML",
  NULL
};
/* (tokenize's Date needs the date package, which is large: apart from the rest) */
static const char *const sp_part_psych_scalar_scanner[] = {
  "c:Psych::ScalarScanner", "c:Psych::ClassLoader", "c:YAML::ScalarScanner", "c:YAML::ClassLoader",
  /* (and what may reach them by a name only the run knows, or through the module held) */
  "r:Psych.send", "r:Psych.public_send", "r:Psych.__send__", "r:Psych.method", "r:Psych.public_method",
  "r:Psych.singleton_method", "r:Psych.respond_to?", "r:Psych.const_get", "r:Psych.constants",
  "r:Psych.methods", "r:Psych.singleton_methods", "v:Psych",
  "r:YAML.send", "r:YAML.public_send", "r:YAML.__send__", "r:YAML.method", "r:YAML.public_method",
  "r:YAML.singleton_method", "r:YAML.respond_to?", "r:YAML.const_get", "r:YAML.constants", "r:YAML.methods",
  "r:YAML.singleton_methods", "v:YAML",
  NULL
};
/* Kernel#pp, which CRuby defines at boot to require pp and call it again:
   a program that calls pp gets the package without the require, unless it
   defines a pp of its own */
static const char *const sp_part_pp[] = { "f:pp", "!d:pp", NULL };
typedef struct {
  const char *lib;      /* its file, packages/<package>/<lib>.rb */
  const char *package;
  const char *rides;    /* the require it is an add-on of, or NULL */
  const char *const *names;
} SpBundledPart;
static const SpBundledPart sp_bundled_parts[] = {
  { "psych_nodes", "psych", "psych", sp_part_psych_nodes },
  { "psych_scalar_scanner", "psych", "psych", sp_part_psych_scalar_scanner },
  { "pp", "pp", NULL, sp_part_pp },
};
#define SP_BUNDLED_PARTS_N ((int)(sizeof sp_bundled_parts / sizeof sp_bundled_parts[0]))

/* Part p's slot in libs, its names the table's */
static int sp_bundled_part_slot(SpLoadGraph *g, const SpBundledPart *p, SpBootLib *b) {
  memset(b, 0, sizeof *b);
  snprintf(b->lib, sizeof b->lib, "%s", p->lib);
  b->rides = p->rides;
  b->package = p->package;
  b->tier = SP_LIB_PACKAGE;
  b->static_entry = p->names;
  while (p->names[b->static_entry_n]) b->static_entry_n++;
  return sp_package_file(g->lib_dir, p->package, p->lib, b->path, sizeof b->path);
}

/* The libraries the program uses that CRuby has loaded before it starts
   (builtins/, and the packages whose manifests say `boot`), and the add-ons
   its requires make available (the packages whose manifests say `rides`):
   a library loads when the names the files read so far use meet the names
   it defines, until no more does. Each loaded library's files are read
   (sp_graph_read), so their names count for the rest. */
/* Collect every `builtins/*.rb` file in sorted name order into `*libs`. */
static void sp_boot_collect_builtins(const char *lib_dir, SpBootLib **libs, int *nlib, int *cap, int *have_enum) {
  char dir[1024];
  if (!sp_builtins_dir(lib_dir, dir, sizeof dir)) return;
  DIR *d = opendir(dir);
  struct dirent *de;
  char **names = NULL;
  int nn = 0, ncap = 0;
  while (d && (de = readdir(d)) != NULL) {
    size_t l = strlen(de->d_name);
    if (l < 4 || strcmp(de->d_name + l - 3, ".rb") != 0) continue;
    names = sp_grow_strs(names, nn, &ncap, 16);
    names[nn] = malloc(l + 7);
    if (!names[nn]) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    snprintf(names[nn], l + 7, "builtins/%.*s", (int)(l - 3), de->d_name);
    nn++;
  }
  if (d) closedir(d);
  if (nn > 1) qsort(names, (size_t)nn, sizeof *names, sp_names_cmp);
  for (int i = 0; i < nn; i++) {
    SpBootLib *b = sp_boot_lib_slot(libs, *nlib, cap);
    if (sp_boot_lib_find(lib_dir, names[i], b) && sp_boot_lib_read(b)) {
      if (have_enum && !strcmp(names[i], "builtins/enumerable")) *have_enum = 1;
      (*nlib)++;
    }
    else sp_names_free(&b->entry);
    free(names[i]);
  }
  free(names);
}

static int sp_graph_boot(SpLoadGraph *g, const char *source_file, SpNames *facts) {
  SpBootLib *libs = NULL;
  int nlib = 0, cap = 0;
  int no_builtins = getenv("SPINEL_NO_BUILTINS") != NULL, have_enum = 0;
  /* builtins/: every file, in name order */
  if (!no_builtins) sp_boot_collect_builtins(g->lib_dir, &libs, &nlib, &cap, &have_enum);
  if (!no_builtins && !have_enum) {
    /* the core methods written in Ruby ship beside the compiler */
    fprintf(stderr, "spinel: builtins/enumerable.rb not found beside the compiler (looked under %s);\n"
                    "        the toolchain is incomplete -- it ships with `make install`. SPINEL_NO_BUILTINS=1 compiles without it.\n",
            g->lib_dir);
    for (int i = 0; i < nlib; i++) sp_names_free(&libs[i].entry);
    free(libs);
    return 0;
  }
  const PackageFact *pf;
  for (int i = 0; (pf = package_fact_at(i)) != NULL; i++) {
    if (!pf->boot) continue;
    SpBootLib *b = sp_boot_lib_slot(&libs, nlib, &cap);
    if (sp_boot_lib_find(g->lib_dir, pf->feature, b) && sp_boot_lib_read(b)) nlib++;
    else sp_names_free(&b->entry);
  }
  for (int i = 0; i < SP_BUNDLED_PARTS_N; i++) {
    if (sp_bundled_parts[i].rides) continue;
    if (sp_bundled_part_slot(g, &sp_bundled_parts[i], sp_boot_lib_slot(&libs, nlib, &cap))) nlib++;
  }
  int ok = 1;
  for (int changed = 1; changed && ok; ) {
    changed = 0;
    /* an add-on is available once a require of what it rides is written,
       by the program or by a library loaded in the round before */
    for (int i = 0; (pf = package_fact_at(i)) != NULL; i++) {
      if (!pf->rides) continue;
      int offered = 0, required = 0;
      for (int k = 0; k < nlib && !offered; k++) offered = libs[k].rides == pf->rides;
      for (int e = 0; e < g->nedge && !offered && !required; e++) required = sp_edge_native_require(&g->edge[e], pf->rides);
      if (offered || !required) continue;
      SpBootLib *b = sp_boot_lib_slot(&libs, nlib, &cap);
      memset(b, 0, sizeof *b);
      snprintf(b->lib, sizeof b->lib, "%s", pf->feature);
      b->rides = pf->rides;
      b->tier = SP_LIB_PACKAGE;
      if (sp_package_file(g->lib_dir, pf->package, pf->feature, b->path, sizeof b->path) && sp_boot_lib_read(b)) nlib++;
      else sp_names_free(&b->entry);
    }
    for (int i = 0; i < SP_BUNDLED_PARTS_N; i++) {
      const SpBundledPart *p = &sp_bundled_parts[i];
      if (!p->rides) continue;
      int offered = 0, required = 0;
      for (int k = 0; k < nlib && !offered; k++) offered = !strcmp(libs[k].lib, p->lib);
      for (int e = 0; e < g->nedge && !offered && !required; e++) required = sp_edge_package_require(g, &g->edge[e], p->rides) >= 0;
      if (offered || !required) continue;
      if (sp_bundled_part_slot(g, p, sp_boot_lib_slot(&libs, nlib, &cap))) nlib++;
    }
    int dyn = sp_names_has(facts, "dyn");
    for (int i = 0; i < nlib && ok; i++) {
      SpBootLib *b = &libs[i];
      if (b->loaded) continue;
      if (!strcmp(b->lib, "builtins/enumerator_lazy") ? !g_lazy_values : !sp_boot_lib_named(facts, b, dyn)) continue;
      if (sp_names_has(facts, "w:Ruby") && !strcmp(b->lib, "builtins/ruby_module")) continue;
      if (sp_names_has(facts, "x:original_message") && !strcmp(b->lib, "builtins/did_you_mean")) continue;
      /* (its names are a socket's: a file read by now, or a library loaded on a later round, requires that) */
      if ((!strcmp(b->lib, "builtins/socket_ancillary_data") || !strcmp(b->lib, "builtins/socket_open") ||
           !strcmp(b->lib, "builtins/socket_server")) && !sp_feature_required("socket")) continue;
      b->loaded = changed = 1;
      int from = g->nfile;
      if (b->rides) sp_graph_addon_load(g, b);
      else {
        if (g->nboot == g->bootcap) {
          g->bootcap = g->bootcap ? g->bootcap * 2 : 8;
          g->boot = realloc(g->boot, sizeof *g->boot * (size_t)g->bootcap);
          if (!g->boot) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
        }
        g->boot[g->nboot++] = sp_graph_boot_load(g, b);
      }
      for (int f = from; f < g->nfile && ok; f++) ok = sp_graph_read(g, f, source_file, facts);
    }
  }
  /* each boot library's statement ahead of the entry's first, in order */
  for (int b = 0; b < g->nboot; b++) g->edge[g->boot[b]].stmt = b - g->nboot;
  for (int i = 0; i < nlib; i++) sp_names_free(&libs[i].entry);
  free(libs);
  return ok;
}

/* Mark each file reachable from a boot file as SP_FILE_BOOT. When the program
   requires a boot library's dependency before sp_graph_boot runs, the
   dependency's own requires resolved while SP_FILE_BOOT was clear. */
static void sp_graph_propagate_boot(SpLoadGraph *g) {
  int nf = g->nfile, ne = g->nedge;
  if (nf <= 1 || ne <= 0) return;
  int *off = calloc((size_t)(nf + 1), sizeof(int));
  int *adj = malloc(sizeof(int) * (size_t)ne);
  int *cur = malloc(sizeof(int) * (size_t)nf);
  int *q = malloc(sizeof(int) * (size_t)nf);
  if (!off || !adj || !cur || !q) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (int e = 0; e < ne; e++) {
    int from = g->edge[e].from;
    if (from > 0 && from < nf) off[from + 1]++;
  }
  for (int f = 0; f < nf; f++) off[f + 1] += off[f];
  memcpy(cur, off, sizeof(int) * (size_t)nf);
  for (int e = 0; e < ne; e++) {
    int from = g->edge[e].from;
    if (from > 0 && from < nf) adj[cur[from]++] = e;
  }
  int qh = 0, qt = 0;
  for (int f = 1; f < nf; f++)
    if (*sp_load_flags(g, f) & SP_FILE_BOOT) q[qt++] = f;
  while (qh < qt) {
    int f = q[qh++];
    for (int i = off[f]; i < off[f + 1]; i++) {
      const SpLoadEdge *x = &g->edge[adj[i]];
      if (x->how == SP_LOAD_FILE && x->to > 0 && x->to < nf && !(*sp_load_flags(g, x->to) & SP_FILE_BOOT)) {
        *sp_load_flags(g, x->to) |= SP_FILE_BOOT;
        q[qt++] = x->to;
      }
      else if (x->how == SP_LOAD_SET && !x->open) {
        for (int k = 0; k < x->ncand; k++) {
          int t = x->cand[k];
          if (t > 0 && t < nf && !(*sp_load_flags(g, t) & SP_FILE_BOOT)) {
            *sp_load_flags(g, t) |= SP_FILE_BOOT;
            q[qt++] = t;
          }
        }
      }
      for (int k = 0; k < x->nauto; k++) {
        int t = x->auto_file[k];
        if (t > 0 && t < nf && !(*sp_load_flags(g, t) & SP_FILE_BOOT)) {
          *sp_load_flags(g, t) |= SP_FILE_BOOT;
          q[qt++] = t;
        }
      }
    }
  }
  free(q);
  free(cur);
  free(adj);
  free(off);
}

/* ---- Load order ----
 *
 * When each file's top level runs, as CRuby runs it: the entry's statements
 * in order, the libraries CRuby has at boot ahead of them, and a file loaded
 * by a require that is itself a top-level statement of a file placed so,
 * run inside that statement the first time one reaches it. `entered[f]` is
 * that require's edge (-2 for the entry). Every other file is not placed:
 * a require under a condition, in a method, block or class body, or in a
 * value may run it at another time. (A file a computed path may name is
 * placed here as a literal require places it; the program module takes it
 * out of that place where the computed require may run first,
 * prog_settle_files.) */
static void sp_load_enter(SpLoadGraph *g, int e) {
  const SpLoadEdge *x = &g->edge[e];
  if (!x->top || x->how != SP_LOAD_FILE || g->entered[x->to] != -1) return;
  g->entered[x->to] = e;
  /* its own top-level requires, statement by statement (as its sites are) */
  const SpGraphFile *r = g->gf[x->to];
  for (int i = 0; i < r->nsite; i++) sp_load_enter(g, r->site[i].edge);
}
/* Does a boot library's load run file `f`'s top level (an edge of g->boot,
   or the top-level requires of a file one runs)? It runs before the entry's
   first statement, so no other require runs it first. */
static int sp_load_by_boot(const SpLoadGraph *g, int f) {
  while (g->entered[f] >= 0) {
    int e = g->entered[f];
    for (int b = 0; b < g->nboot; b++) if (g->boot[b] == e) return 1;
    f = g->edge[e].from;
  }
  return 0;
}
static int sp_load_path(const SpLoadGraph *g, int f, int s, int *fs, int *ss, int cap);
static int sp_au_container(const pm_node_t *n);
/* Does a require that is no statement of a top level, x, run after the
   top-level require that places its file? It stands in a top-level
   statement of a placed file, and nothing under that statement runs
   before the statement does (a method it defines is called, a block it
   makes runs, once it has; not a `BEGIN`, which runs ahead of the file's
   other statements): when that statement comes after the placing
   require's in the load order, the file is loaded by then, and x loads
   nothing. */
/* Does require x, standing in a top-level statement of a placed file,
   run only after the require `by` (an edge)? When x's statement comes
   after by's in the load order: nothing under a statement runs before the
   statement does. Or when x runs inside the file by loads, at any depth
   (`class Late; require_relative "msg"; end` in the file by runs): by has
   begun by then, and its file is in the loaded features. */
static int sp_load_edge_after(const SpLoadGraph *g, const SpLoadEdge *x, int by) {
  if (by < 0 || g->entered[x->from] == -1 || x->stmt < 0 || x->begin_block) return 0;
  const SpLoadEdge *e = &g->edge[by];
  enum { CAP = 64 };
  int xf[CAP], xs[CAP], ef[CAP], es[CAP];
  int nx = sp_load_path(g, x->from, x->stmt, xf, xs, CAP), ne = sp_load_path(g, e->from, e->stmt, ef, es, CAP);
  if (!nx || !ne || nx == CAP || ne == CAP) return 0;
  for (int i = 0; i < nx && i < ne; i++) {
    if (xf[i] != ef[i]) return 0;
    if (xs[i] != es[i]) return xs[i] > es[i];
  }
  return nx > ne && g->entered[xf[ne]] == by;
}
static int sp_load_nested_after(const SpLoadGraph *g, const SpLoadEdge *x) {
  return sp_load_edge_after(g, x, g->entered[x->to]);
}
/* Does the point at statement sa of file fa run before the one at sb of
   fb, in the load order? Where their statements differ in a file both
   points run under; no where it cannot tell (a point in an unplaced file,
   or one inside the statement the other stands in). */
static int sp_load_point_before(const SpLoadGraph *g, int fa, int sa, int fb, int sb) {
  enum { CAP = 64 };
  int af[CAP], as[CAP], bf[CAP], bs[CAP];
  int na = sp_load_path(g, fa, sa, af, as, CAP), nb = sp_load_path(g, fb, sb, bf, bs, CAP);
  if (!na || !nb || na == CAP || nb == CAP) return 0;
  for (int i = 0; i < na && i < nb; i++) {
    if (af[i] != bf[i]) return 0;
    if (as[i] != bs[i]) return as[i] < bs[i];
  }
  return 0;
}
/* The constant an autoload registration site names in full ("A::B::C"):
   its name under the modules and classes it stands in. NULL where self is
   no such module (a receiver, or a body that is no container). */
static char *sp_au_reg_name(const SpGraphSite *st) {
  const pm_call_node_t *n = (const pm_call_node_t *)st->call;
  if (!st->au_name || (n->receiver && PM_NODE_TYPE(n->receiver) != PM_SELF_NODE)) return NULL;
  char *full = sp_xstrdup("");
  for (int k = 1; k < st->au_depth; k++) {
    const pm_node_t *a = st->au_stack[k], *path = NULL;
    if (!sp_au_container(a)) { free(full); return NULL; }
    if (PM_NODE_TYPE(a) == PM_MODULE_NODE) path = ((const pm_module_node_t *)a)->constant_path;
    else if (PM_NODE_TYPE(a) == PM_CLASS_NODE) path = ((const pm_class_node_t *)a)->constant_path;
    else if (PM_NODE_TYPE(a) == PM_SINGLETON_CLASS_NODE) { free(full); return NULL; }
    if (!path) continue;
    /* (`module ::A::B` names A::B from Object; a relative `module A::B`
       nested in another reads A lexically, which the name cannot tell) */
    const pm_node_t *lead = path;
    while (PM_NODE_TYPE(lead) == PM_CONSTANT_PATH_NODE && ((const pm_constant_path_node_t *)lead)->parent)
      lead = ((const pm_constant_path_node_t *)lead)->parent;
    int abs = PM_NODE_TYPE(lead) == PM_CONSTANT_PATH_NODE;
    if (!abs && *full && PM_NODE_TYPE(path) == PM_CONSTANT_PATH_NODE) { free(full); return NULL; }
    char *t = sp_const_path_text(path);
    if (!t) { free(full); return NULL; }
    size_t fl = abs ? 0 : strlen(full), sl = fl ? 2 : 0, tl = strlen(t);
    char *nx = sp_xmalloc(fl + sl + tl + 1);
    if (fl) memcpy(nx, full, fl);
    if (sl) { nx[fl] = ':'; nx[fl + 1] = ':'; }
    memcpy(nx + fl + sl, t, tl + 1);
    free(full); free(t);
    full = nx;
  }
  size_t fl = strlen(full), sl = fl ? 2 : 0, al = strlen(st->au_name);
  char *nx = sp_xmalloc(fl + sl + al + 1);
  if (fl) memcpy(nx, full, fl);
  if (sl) { nx[fl] = ':'; nx[fl + 1] = ':'; }
  memcpy(nx + fl + sl, st->au_name, al + 1);
  free(full);
  return nx;
}
/* Is file t the file of an autoload registration of constant `name`, or
   of one whose name the analysis cannot tell? (While t loads, by that
   autoload, another of the same file or a plain require, `defined?` of
   the constant answers nil.) */
static int sp_au_file_of(const SpLoadGraph *g, int t, const char *name) {
  for (int f = 0; f < g->nfile; f++) {
    const SpGraphFile *r = g->gf[f];
    for (int i = 0; r && i < r->nsite; i++) {
      const SpGraphSite *st = &r->site[i];
      if (!st->au || st->edge < 0 || g->edge[st->edge].to != t) continue;
      const pm_parser_t *saved = g_parser;
      g_parser = &r->src.parser;
      char *nm = sp_au_reg_name(st);
      g_parser = saved;
      int hit = !nm || strcmp(nm, name) == 0;
      free(nm);
      if (hit) return 1;
    }
  }
  return 0;
}
/* Does statement s of file f run inside the load of a file an autoload of
   constant `name` registers (where `defined?` of it answers nil)? Yes
   where it cannot tell. */
static int sp_load_in_autoload_of(const SpLoadGraph *g, int f, int s, const char *name) {
  enum { CAP = 64 };
  int fs[CAP], ss[CAP];
  int n = sp_load_path(g, f, s, fs, ss, CAP);
  if (!n || n == CAP) return 1;
  for (int i = 0; i < n; i++) if (sp_au_file_of(g, fs[i], name)) return 1;
  return 0;
}
/* Does require edge e, a `require ... unless defined?(C)`, never run:
   an autoload registration of C runs before it (C is defined from then
   on, as an autoload's constant is before its file loads), and it runs
   inside the load of no file an autoload of C registers (where C is not
   yet defined)? Not where the program may remove a constant. */
static int sp_load_guard_skips(const SpLoadGraph *g, int e) {
  const SpLoadEdge *x = &g->edge[e];
  const SpGraphFile *xr = g->gf[x->from];
  const char *guard = NULL;
  for (int i = 0; xr && i < xr->nsite && !guard; i++) if (xr->site[i].edge == e) guard = xr->site[i].guard;
  if (!guard || x->stmt < 0) return 0;
  for (int f = 0; f < g->nfile; f++) if (g->gf[f] && g->gf[f]->has_pre && g->gf[f]->pre.has_remove_const) return 0;
  for (int f = 0; f < g->nfile; f++) {
    const SpGraphFile *r = g->gf[f];
    for (int i = 0; r && i < r->nsite; i++) {
      const SpGraphSite *st = &r->site[i];
      if (!st->au || st->deferred || st->au_out != AU_OUT_REG || g->edge[st->edge].begin_block) continue;
      const pm_parser_t *saved = g_parser;
      g_parser = &r->src.parser;
      char *nm = sp_au_reg_name(st);
      g_parser = saved;
      int hit = nm && strcmp(nm, guard) == 0;
      free(nm);
      if (hit && sp_load_point_before(g, f, r->stmt_x2 ? st->au_stmt * 2 + 1 : st->au_stmt, x->from, x->stmt))
        return !sp_load_in_autoload_of(g, x->from, x->stmt, guard);
    }
  }
  return 0;
}
/* Does unplaced file f run only after the require `by`? Each require that
   may run it stands in a top-level statement of a placed file after by's
   (sp_load_edge_after), or in an unplaced file that runs only after by in
   turn: a file `later.rb` that only a method defined after by's statement
   requires runs after it, and a require in it of by's file loads nothing.
   A requirer the walk is already asking about (a cycle of requires) adds
   no way in: the files of the cycle run only once one of them is entered
   from outside it, and those requires are asked. No for the entry, or past
   a depth of files. */
/* CSR incoming-edge index per target file `to`, built once per
   sp_load_order_build so sp_load_file_after_in scans only edges targeting `f`
   instead of all `g->nedge` edges on every recursive call. */
typedef struct { int *off, *edge; } SpLoadInAdj;

static int sp_load_file_after_in(const SpLoadGraph *g, const SpLoadInAdj *adj, int f, int by, int *asking, int depth) {
  enum { DEPTH = 32 };
  if (f <= 0 || f >= g->nfile || depth >= DEPTH) return 0;
  asking[depth] = f;
  int any = 0;
  for (int i = adj->off[f]; i < adj->off[f + 1]; i++) {
    const SpLoadEdge *y = &g->edge[adj->edge[i]];
    if (!y->top && sp_load_guard_skips(g, adj->edge[i])) continue;   /* (it never runs) */
    if (y->how != SP_LOAD_FILE) return 0;
    any = 1;
    if (g->entered[y->from] != -1) {
      if (!sp_load_edge_after(g, y, by)) return 0;
      continue;
    }
    int cyc = 0;
    for (int k = 0; k <= depth && !cyc; k++) cyc = asking[k] == y->from;
    if (!cyc && !sp_load_file_after_in(g, adj, y->from, by, asking, depth + 1)) return 0;
  }
  return any;
}
static int sp_load_file_after(const SpLoadGraph *g, const SpLoadInAdj *adj, int f, int by) {
  int asking[32];
  return sp_load_file_after_in(g, adj, f, by, asking, 0);
}
static void sp_load_order_build(SpLoadGraph *g) {
  g->entered = malloc(sizeof(int) * (size_t)(g->nfile + 1));
  if (!g->entered) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (int f = 0; f < g->nfile; f++) g->entered[f] = -1;
  g->entered[0] = -2;
  for (int b = 0; b < g->nboot; b++) sp_load_enter(g, g->boot[b]);
  for (int i = 0; i < g->gf[0]->nsite; i++) sp_load_enter(g, g->gf[0]->site[i].edge);
  SpLoadInAdj adj = { calloc((size_t)(g->nfile + 1), sizeof(int)), NULL };
  if (!adj.off) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (int e = 0; e < g->nedge; e++) {
    int to = g->edge[e].to;
    if (to >= 0 && to < g->nfile) adj.off[to + 1]++;
  }
  for (int f = 0; f < g->nfile; f++) adj.off[f + 1] += adj.off[f];
  if (adj.off[g->nfile] > 0) {
    adj.edge = malloc(sizeof(int) * (size_t)adj.off[g->nfile]);
    int *cur = malloc(sizeof(int) * (size_t)g->nfile);
    if (!adj.edge || !cur) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    memcpy(cur, adj.off, sizeof(int) * (size_t)g->nfile);
    for (int e = 0; e < g->nedge; e++) {
      int to = g->edge[e].to;
      if (to >= 0 && to < g->nfile) adj.edge[cur[to]++] = e;
    }
    free(cur);
  }
  /* a file another require may run first is not placed, nor is any file
     only such a file places (not a boot library's: nothing runs before it);
     a require in an unplaced file that runs only after the placing require
     loads nothing (sp_load_file_after) */
  for (int changed = 1; changed; ) {
    changed = 0;
    for (int e = 0; e < g->nedge; e++) {
      const SpLoadEdge *x = &g->edge[e];
      if (x->how != SP_LOAD_FILE || x->to <= 0 || g->entered[x->to] == -1 || sp_load_by_boot(g, x->to)) continue;
      if (!x->top && sp_load_guard_skips(g, e)) continue;   /* (it never runs) */
      int by = g->entered[x->to];
      int from_after = g->entered[x->from] == -1 && sp_load_file_after(g, &adj, x->from, by);
      if ((!from_after && ((!x->top && !sp_load_nested_after(g, x)) || g->entered[x->from] == -1)) ||
          (by >= 0 && g->entered[g->edge[by].from] == -1)) {
        g->entered[x->to] = -1;
        changed = 1;
      }
    }
  }
  free(adj.edge);
  free(adj.off);
}

/* The places of top-level statement `s` of file `f`, outermost first: each
   file's statement that runs it, from the entry's down to `s` itself. The
   count, 0 when the file is not placed. */
static int sp_load_path(const SpLoadGraph *g, int f, int s, int *fs, int *ss, int cap) {
  int n = 0;
  while (n < cap) {
    if (g->entered[f] == -1) return 0;
    fs[n] = f; ss[n] = s; n++;
    if (g->entered[f] == -2) break;
    const SpLoadEdge *x = &g->edge[g->entered[f]];
    f = x->from; s = x->stmt;
  }
  for (int i = 0; i < n / 2; i++) {
    int t = fs[i]; fs[i] = fs[n - 1 - i]; fs[n - 1 - i] = t;
    t = ss[i]; ss[i] = ss[n - 1 - i]; ss[n - 1 - i] = t;
  }
  return n;
}

/* --dump-load-graph: where each file's top level runs, as the statements
   that run it (file:statement, outermost first), or `unplaced`. */
static void sp_load_order_dump(const SpLoadGraph *g) {
  int n = g->nfile + 1;
  int *fs = malloc(sizeof(int) * (size_t)n * 2);
  if (!fs) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (int f = 0; f < g->nfile; f++) {
    int k = sp_load_path(g, f, 0, fs, fs + n, n);
    printf("order %d:", f);
    if (!k) printf(" unplaced");
    for (int i = 0; i + 1 < k; i++) printf(" %d:%d", fs[i], fs[n + i]);
    printf("\n");
  }
  free(fs);
}

/* The names builtins/enumerable.rb and the scalar containers' files
   define, which the analysis rewrites calls onto (desugar_builtins,
   desugar_builtin_scalar_defs), read whether the program loads the files
   or not. */
static void sp_graph_builtin_names(const char *lib_dir) {
  if (getenv("SPINEL_NO_BUILTINS")) return;
  char found[1024];
  if (sp_builtin_enum_names_n == 0 &&
      sp_lib_lookup(lib_dir, "builtins/enumerable", found, sizeof found, 1) == SP_LIB_BUILTIN) {
    sp_builtin_enum_names = (char **)sp_xmalloc(sizeof(char *) * (size_t)SP_GEN_BUILTIN_DEFS_ENUM_N);
    for (int i = 0; i < SP_GEN_BUILTIN_DEFS_ENUM_N; i++)
      sp_builtin_enum_names[i] = sp_xstrdup(sp_gen_builtin_defs_enum[i]);
    sp_builtin_enum_names_n = SP_GEN_BUILTIN_DEFS_ENUM_N;
  }
  for (int i = 0; i < SP_BUILTIN_EXTRA_N; i++) {
    SpBuiltinExtra *bf = &sp_builtin_extras[i];
    if (bf->scanned) continue;
    bf->scanned = 1;
    if (sp_lib_lookup(lib_dir, bf->req, found, sizeof found, 1) != SP_LIB_BUILTIN) continue;
    bf->names = bf->gen_names;
    bf->names_n = bf->gen_names_n;
  }
}

/* the load order handed to the analysis, as data in the
   node table: each placed file's root carries `load_by`, the LoadNode whose
   edge first runs its top level (entered[]); an unplaced file's root has
   none. The analysis orders two files' nodes from it (elab_order), at the
   LoadNodes' places in the table as they stand after any rewriting. */
static void sp_load_order_export(const SpLoadGraph *g) {
  for (int f = 1; f < g->nfile; f++) {
    int e = g->entered[f];
    if (e >= 0) emit_int(g->gf[f]->root, "load_by", g->edge[e].node);
  }
}

/* the program as the files it loads, the libraries
   CRuby has loaded before it starts among them (sp_graph_boot): every file
   read and parsed first (sp_graph_read), then each flattened as a root of
   its own (sp_graph_flatten), each file's root in the table's file_roots,
   and the load order exported onto the roots (sp_load_order_export). */
/* ---- where an autoload's file loads ----
 *
 * A file-level `autoload :X, path` of file F loads its file just before
 * the first statement after it that reaches X, or at the end of F's body
 * when none does: the definitions F makes between the two are there for
 * the file (a superclass, a module it includes), and X is there for the
 * statement. The statements after it are those of its own body, then of
 * each body around it (a class or module body runs where its statement
 * stands), out to F's top level.
 *
 * A statement reaches X when, outside a method body, it reads or assigns
 * X, calls a method that reaches X, or loads a file whose top level
 * reaches X. A call is followed by its name: any method of the program of
 * that name, and through the calls of its body in turn. A call a builtin
 * makes by itself is followed where the statement shows it (an
 * interpolation calls to_s, a `case` ===, `sort` <=>, an Enumerable method
 * each, ...: sp_au_implied). A call whose name is computed counts when any
 * method reaches X, and so does any call when a method_missing or another
 * hook the runtime calls unasked reaches X. Loading early is safe for the
 * statement; only the definitions between the two matter to the file.
 *
 * A call on self or a def in the body of a class or module C of the program
 * counts against the methods C itself can have (sp_au_may_have): those of a
 * `def self.` or a `class << self` of C or a class above it, a reopened
 * builtin's, and those of a module a mixin may give C. A mixin whose
 * receiver or module the trees do not name counts for every one.
 *
 * A placed load that another one's file needs at its top level moves ahead
 * of it, under its registration's flag.
 *
 * All of it is read from the trees once every file is parsed, and only in
 * a program with such an autoload: one walk of each file notes, for each
 * method and each file's top level, the calls it makes and which
 * registered names it reads; each name is then spread over the callers
 * until nothing changes, and each site's following statements are walked
 * up to the first that reaches its name.
 *
 * The other autoloads load where the call runs: one in a method body, a
 * block, a lambda or a loop, one whose name or path the trees do not give,
 * one whose own statement reaches the name, one in a file with a `return`
 * of its own. A registration under a condition sets a flag its load reads. */
enum { AU_OWN_ANY, AU_OWN_SING, AU_OWN_CLASS, AU_OWN_MODULE };   /* whose method: the class or module `own` itself, its instances', or not told */
typedef struct { SpSymId name, cls; } SpAuOwnCall;   /* a call on self (name 0: a def) in the body of cls */
typedef struct {
  SpSymId name;                       /* 0: one the trees do not name */
  SpSymId own; unsigned char ok;      /* its owner (AU_OWN_*) */
  SpAuOwnCall *self; int nself, cself;
  SpSymId *call; int ncall, ccall;
  int *target; int ntarget, ctarget;  /* the registered names it reads (indexes) */
  unsigned char dynamic, all, any;    /* a call of a computed name; code or a constant by a name it computes; any call or def */
} SpAuBody;
/* A statement's own code, and the file's sites in it (indexes) */
typedef struct { const pm_node_t *at; SpAuBody b; int *site, nsite, csite; } SpAuStmt;
typedef struct { const pm_statements_node_t *list; int before; int file, site; } SpAuPlace;   /* (those of one place, in the order they load) */
/* Per registered name: does each method reach it (reach[m]), is a method
   of each name one that does (sym[s]), does each file's top level (file[f]:
   1 no, 2 yes), and does a method the trees do not name, or a hook the
   runtime calls unasked, reach it. */
typedef struct { int t; unsigned char *reach, *sym, *file; size_t nsym; int any, wild, hook; } SpAuReachOf;
/* A mixin: module `mod` (0: any) into `to` (0: any), or, with hook, into
   what mixes in or inherits `to` (`base.extend M` in to's own `included`) */
typedef struct { SpSymId to, mod; unsigned char hook; } SpAuMix;
typedef struct { SpSymId name; int sup; unsigned char *in; int busy; } SpAuCls;   /* sup: -1 none of the program's, -2 not told; in[k]: may class k have this module's methods (in[ncls]: any may) */
static struct {
  SpAuBody *meth; int nmeth, cmeth;
  SpAuMix *mix; int nmix, cmix;
  SpAuCls *cls; int ncls;                  /* the program's class and module names, by symbol */
  int *head, *next, nhead;                 /* the methods of each name */
  int *hook, nhook;                        /* the hooks, and the methods the trees do not name */
  int loose, hook_any;                     /* a mixin may be anywhere; a hook is called by the program */
  int text_open, text_mix;                 /* an evaluated text takes a statement from a value; a literal holds one that mixes in */
  SpAuBody *top; int ntop;                 /* each file's top-level code */
  SpSymId *target; int ntarget, ctarget;   /* the names registered at file level */
  SpSymId *target_owner; int ctarget_owner;   /* ... SP_AU_OWNER_ANY where a registration's module is not known */
  struct { int t; SpSymId owner; } *owner; int nowner, cowner;   /* the modules each is registered on, by their last
                                                                    names ("Object" on main) */
  SpAuReachOf *ro;
  SpAuPlace *place; int nplace, cplace;
  unsigned char *known;   /* registrations with a resolved path, by Prism node id in the current file */
  SpAuStmt *stmt; int nstmt, cstmt;        /* the statements asked so far in the file at hand, by address (sp_au_stmt_kept) */
  int nflag;
} g_aur;
typedef struct { SpAuBody *into; int meth; const pm_node_t *skip; int probe; int closed; /* in a class or module of the program's own */
  SpSymId self, own; unsigned char ok;   /* the class or module self is, 0 not told; the owner of a def here, or in a def the def's */
  const pm_def_node_t *def;
  int nest; } SpAuWalk;   /* nest: the class and module bodies around, in the file (a header at 0 opens Object's constant) */
#define SP_AU_OWNER_ANY ((SpSymId)-1)

static SpSymId sp_au_sym(pm_constant_id_t id) {
  const pm_constant_t *c = sp_pm_constant(g_parser, id);
  return nt_sym_intern(out_nt, (const char *)c->start, c->length);
}
static SpSymId sp_au_sym_s(const char *s) { return nt_sym_intern(out_nt, s, strlen(s)); }
static void sp_au_body_call(SpAuBody *b, SpSymId s) {
  for (int i = 0; i < b->ncall; i++) if (b->call[i] == s) return;
  SP_VEC_ENSURE(b->call, b->ccall, b->ncall + 1, 8);
  b->call[b->ncall++] = s;
}
static void sp_au_body_add(SpAuBody *b, SpSymId s) {
  b->any = 1;
  sp_au_body_call(b, s);
}
/* A call on self, or a def, where self is w->self */
static void sp_au_body_own(SpAuBody *b, SpSymId s, SpSymId cls) {
  for (int i = b->nself; i-- > 0 && b->self[i].cls == cls; ) if (b->self[i].name == s) return;
  SP_VEC_ENSURE(b->self, b->cself, b->nself + 1, 8);
  b->self[b->nself++] = (SpAuOwnCall){ s, cls };
}
static void sp_au_body_def(SpAuBody *b, const SpAuWalk *w) {
  if (w->self) sp_au_body_own(b, 0, w->self);
  else b->any = 1;
}
static void sp_au_body_adds(SpAuBody *b, const char *const *names) {
  for (int i = 0; names[i]; i++) sp_au_body_add(b, sp_au_sym_s(names[i]));
}
static const char *const sp_au_shows[] = { "to_s", "inspect", "to_str", "message", "exception", "full_message", NULL };
static const char *const sp_au_orders[] = { "<=>", "coerce", NULL };
static const char *const sp_au_equals[] = { "==", "===", "eql?", "hash", "coerce", NULL };
static const char *const sp_au_eachs[] = { "each", "to_a", "to_ary", "size", "length", NULL };
static const char *const sp_au_calls[] = { "call", "to_proc", NULL };
static const char *const sp_au_copies[] = { "initialize_copy", "initialize_dup", "initialize_clone", NULL };
/* The methods of the program a builtin of this name may call by itself */
static void sp_au_implied(SpAuBody *b, const char *name) {
  static const char *const show[] = { "puts", "print", "p", "pp", "warn", "inspect", "to_s", "String", "format", "sprintf", "printf",
    "join", "raise", "fail", "abort", "display", "<<", "write", "concat", "to_str", NULL };
  static const char *const order[] = { "sort", "sort!", "sort_by", "min", "max", "minmax", "min_by", "max_by", "between?", "clamp",
    "<", "<=", ">", ">=", "bsearch", NULL };
  static const char *const equal[] = { "==", "!=", "eql?", "equal?", "include?", "member?", "index", "find_index", "rindex", "delete",
    "uniq", "uniq!", "-", "&", "|", "difference", "union", "intersection", "tally", "group_by", "to_h", "to_set", "key?", "has_key?",
    "fetch", "dig", "[]", "[]=", "store", "assoc", "count", "===", "=~", "add", "add?", NULL };
  static const char *const arith[] = { "+", "-", "*", "/", "**", "%", "div", "fdiv", "modulo", "divmod", "quo", NULL };
  static const char *const each[] = { "each", "each_with_index", "each_with_object", "each_entry", "each_slice", "each_cons", "map",
    "flat_map", "collect", "collect_concat", "select", "filter", "filter_map", "reject", "find", "detect", "find_all", "inject",
    "reduce", "sum", "any?", "all?", "none?", "one?", "first", "take", "take_while", "drop", "drop_while", "to_a", "entries", "zip",
    "partition", "lazy", "cycle", "chunk_while", "slice_when", "each_index", "to_set", "Array", "flatten", "concat", "reverse_each", NULL };
  static const char *const call[] = { "call", "yield", "instance_exec", "class_exec", "module_exec", "then", "tap", "yield_self", NULL };
  static const char *const copy[] = { "dup", "clone", NULL };
  if (sp_au_name_in(name, show)) sp_au_body_adds(b, sp_au_shows);
  if (sp_au_name_in(name, order)) sp_au_body_adds(b, sp_au_orders);
  if (sp_au_name_in(name, equal)) sp_au_body_adds(b, sp_au_equals);
  if (sp_au_name_in(name, arith)) sp_au_body_add(b, sp_au_sym_s("coerce"));
  if (sp_au_name_in(name, each)) { sp_au_body_adds(b, sp_au_eachs); sp_au_body_adds(b, sp_au_equals); sp_au_body_adds(b, sp_au_orders); }
  if (sp_au_name_in(name, call)) sp_au_body_adds(b, sp_au_calls);
  if (sp_au_name_in(name, copy)) sp_au_body_adds(b, sp_au_copies);
}
static void sp_au_body_name(SpAuBody *b, SpSymId s) {
  for (int t = 0; t < g_aur.ntarget; t++) {
    if (g_aur.target[t] != s) continue;
    for (int i = 0; i < b->ntarget; i++) if (b->target[i] == t) return;
    SP_VEC_ENSURE(b->target, b->ctarget, b->ntarget + 1, 4);
    b->target[b->ntarget++] = t;
    return;
  }
}
static void sp_au_body_const(SpAuBody *b, pm_constant_id_t id) { sp_au_body_name(b, sp_au_sym(id)); }
/* Name s as a class or module header in module `in` (its last name) opens
   it: a target registered on that module, or on one not known */
static void sp_au_body_header_name(SpAuBody *b, SpSymId s, SpSymId in) {
  for (int t = 0; t < g_aur.ntarget; t++)
    if (g_aur.target[t] == s) {
      int on = g_aur.target_owner[t] == SP_AU_OWNER_ANY;
      for (int i = 0; i < g_aur.nowner && !on; i++) on = g_aur.owner[i].t == t && g_aur.owner[i].owner == in;
      if (on) sp_au_body_name(b, s);
      return;
    }
}
static SpSymId sp_au_lit_sym(const pm_node_t *n) {
  const pm_string_t *u = NULL;
  if (n && PM_NODE_TYPE(n) == PM_SYMBOL_NODE) u = &((const pm_symbol_node_t *)n)->unescaped;
  else if (n && PM_NODE_TYPE(n) == PM_STRING_NODE) u = &((const pm_string_node_t *)n)->unescaped;
  return u ? nt_sym_intern(out_nt, (const char *)pm_string_source(u), pm_string_length(u)) : 0;
}
static int sp_au_new_meth(SpSymId name) {
  SP_VEC_ENSURE(g_aur.meth, g_aur.cmeth, g_aur.nmeth + 1, 64);
  memset(&g_aur.meth[g_aur.nmeth], 0, sizeof *g_aur.meth);
  g_aur.meth[g_aur.nmeth].name = name;
  return g_aur.nmeth++;
}
/* Is n a literal Symbol or String naming one constant, no path? */
static int sp_au_bare_name(const pm_node_t *n) {
  SpSymId s = sp_au_lit_sym(n);
  return s && !strchr(nt_sym_cstr(out_nt, s), ':');
}
/* The name a call on a literal goes by: a builtin's method, or one the
   program gives every object or a builtin class (sp_au_note_meth). */
static SpSymId sp_au_lit_call(SpSymId name) {
  const char *s = nt_sym_cstr(out_nt, name);
  size_t n = strlen(s);
  char *buf = sp_xmalloc(n + 8);
  memcpy(buf, "\001lit:", 5);
  memcpy(buf + 5, s, n + 1);
  SpSymId id = nt_sym_intern(out_nt, buf, n + 5);
  free(buf);
  return id;
}
/* Is n a literal: a scalar one, or with `any` a collection or a string with parts too? */
static int sp_au_literal(const pm_node_t *n, int any) {
  switch (PM_NODE_TYPE(n)) {
    case PM_STRING_NODE: case PM_SYMBOL_NODE: case PM_INTEGER_NODE: case PM_FLOAT_NODE: case PM_NIL_NODE: case PM_TRUE_NODE:
    case PM_FALSE_NODE: case PM_REGULAR_EXPRESSION_NODE: return 1;
    case PM_HASH_NODE: case PM_ARRAY_NODE: case PM_INTERPOLATED_STRING_NODE: case PM_RANGE_NODE: return any;
    default: return 0;
  }
}
static int sp_au_builtin_owner(const pm_node_t *path) {
  static const char *const names[] = { "Object", "BasicObject", "Kernel", "Comparable", "Enumerable", "Hash", "Array", "String",
    "Symbol", "Integer", "Float", "Numeric", "Range", "NilClass", "TrueClass", "FalseClass", "Regexp", "Proc", "Module", "Class",
    "Rational", "Complex", "Struct", "Exception", NULL };
  char *leaf = sp_au_leaf(path);
  int yes = !leaf || sp_au_name_in(leaf, names);
  free(leaf);
  return yes;
}
/* The method whose body is `body` (and `params`), named `name`; closed: of
   a class or module of the program's own, which no literal is. */
static void sp_au_note_meth(SpSymId name, const pm_node_t *params, const pm_node_t *body, int closed, int ok, SpSymId own, const pm_def_node_t *def) {
  if (name && !closed) {
    int l = sp_au_new_meth(sp_au_lit_call(name));
    sp_au_body_add(&g_aur.meth[l], name);
  }
  int m = sp_au_new_meth(name);
  /* (g_aur.meth may move while the body is walked: the body is filled apart) */
  SpAuBody b; memset(&b, 0, sizeof b);
  SpAuWalk in = { &b, m, NULL, 0, closed, 0, own, (unsigned char)ok, def };
  if (params) pm_visit_node(params, sp_au_reach_visit, &in);
  if (body) pm_visit_node(body, sp_au_reach_visit, &in);
  b.name = name; b.own = own; b.ok = (unsigned char)ok;
  g_aur.meth[m] = b;
}
/* w in the body of class or module header n, or of `class << expr` */
static void sp_au_enter(SpAuWalk *w, const pm_node_t *n) {
  const pm_node_t *c = NULL;
  int ok = AU_OWN_SING;
  if (PM_NODE_TYPE(n) == PM_CLASS_NODE) { c = ((const pm_class_node_t *)n)->constant_path; ok = AU_OWN_CLASS; }
  else if (PM_NODE_TYPE(n) == PM_MODULE_NODE) { c = ((const pm_module_node_t *)n)->constant_path; ok = AU_OWN_MODULE; }
  else {
    c = ((const pm_singleton_class_node_t *)n)->expression;
    if (PM_NODE_TYPE(c) == PM_SELF_NODE && w->self) { w->ok = AU_OWN_SING; return; }
  }
  if (!sp_au_is_const(c) || sp_au_builtin_owner(c)) { w->self = w->own = 0; w->ok = AU_OWN_ANY; return; }
  char *leaf = sp_au_leaf(c);
  w->self = w->own = sp_au_sym_s(leaf);
  w->ok = (unsigned char)ok;
  free(leaf);
}
static const char *const sp_au_mixers[] = { "include", "extend", "prepend", "append_features", "prepend_features", "extend_object", NULL };
static const char *const sp_au_mix_hooks[] = { "included", "extended", "prepended", "inherited", "append_features", "prepend_features", "extend_object", NULL };
typedef struct { pm_constant_id_t name; int hit; } SpAuWrote;
static bool sp_au_wrote_visit(const pm_node_t *n, void *data) {
  SpAuWrote *w = data;
  switch (PM_NODE_TYPE(n)) {
    case PM_LOCAL_VARIABLE_WRITE_NODE: w->hit |= ((const pm_local_variable_write_node_t *)n)->name == w->name; break;
    case PM_LOCAL_VARIABLE_TARGET_NODE: w->hit |= ((const pm_local_variable_target_node_t *)n)->name == w->name; break;
    case PM_LOCAL_VARIABLE_OR_WRITE_NODE: w->hit |= ((const pm_local_variable_or_write_node_t *)n)->name == w->name; break;
    case PM_LOCAL_VARIABLE_AND_WRITE_NODE: w->hit |= ((const pm_local_variable_and_write_node_t *)n)->name == w->name; break;
    case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE: w->hit |= ((const pm_local_variable_operator_write_node_t *)n)->name == w->name; break;
    /* (a block's own of the name) */
    case PM_REQUIRED_PARAMETER_NODE: w->hit |= ((const pm_required_parameter_node_t *)n)->name == w->name; break;
    case PM_BLOCK_LOCAL_VARIABLE_NODE: w->hit |= ((const pm_block_local_variable_node_t *)n)->name == w->name; break;
    default: break;
  }
  return !w->hit;
}
/* Is n the class or module the mixin hook w walks was called with? */
static int sp_au_hook_base(const SpAuWalk *w, const pm_node_t *n) {
  const pm_def_node_t *d = w->def;
  char name[40];
  if (!d || w->own == 0 || PM_NODE_TYPE(n) != PM_LOCAL_VARIABLE_READ_NODE || !d->parameters || d->parameters->requireds.size != 1 || !d->body) return 0;
  const pm_node_t *q = d->parameters->requireds.nodes[0];
  if (PM_NODE_TYPE(q) != PM_REQUIRED_PARAMETER_NODE || !sp_name_buf(g_parser, d->name, name, sizeof name) || !sp_au_name_in(name, sp_au_mix_hooks)) return 0;
  SpAuWrote wr = { ((const pm_required_parameter_node_t *)q)->name, 0 };
  if (((const pm_local_variable_read_node_t *)n)->name != wr.name) return 0;
  pm_visit_node(d->body, sp_au_wrote_visit, &wr);
  return !wr.hit;
}
static void sp_au_mix_add(SpSymId to, int hook, SpSymId mod) {
  SP_VEC_ENSURE(g_aur.mix, g_aur.cmix, g_aur.nmix + 1, 16);
  g_aur.mix[g_aur.nmix++] = (SpAuMix){ to, mod, (unsigned char)hook };
}
/* The mixin of arguments `from`.. of call n, seen in w */
static void sp_au_mix_note(const SpAuWalk *w, const pm_call_node_t *n, size_t from) {
  SpSymId to = 0;
  int hook = 0;
  size_t argc = n->arguments ? n->arguments->arguments.size : 0;
  if (!n->receiver || PM_NODE_TYPE(n->receiver) == PM_SELF_NODE) {
    if (w->def && w->ok == AU_OWN_CLASS) return;   /* (an instance's own) */
    to = w->self ? w->self : w->ok == AU_OWN_SING ? w->own : 0;
  }
  else if (sp_au_is_const(n->receiver) && !sp_au_builtin_owner(n->receiver)) {
    char *leaf = sp_au_leaf(n->receiver);
    to = sp_au_sym_s(leaf);
    free(leaf);
  }
  else if (w->ok == AU_OWN_SING && sp_au_hook_base(w, n->receiver)) { to = w->own; hook = 1; }
  for (size_t i = from; i < argc; i++) {
    const pm_node_t *a = n->arguments->arguments.nodes[i];
    SpSymId mod = 0;
    if (sp_au_is_const(a)) { char *leaf = sp_au_leaf(a); mod = sp_au_sym_s(leaf); free(leaf); }
    else if (PM_NODE_TYPE(a) == PM_SELF_NODE) mod = w->self;
    sp_au_mix_add(to, hook, mod);
  }
}
/* Can a call start at t[i]? Not after a word that is no keyword (prose: "cannot include CR") */
static int sp_au_call_starts(const char *t, size_t i) {
  static const char *const kw[] = { "then", "else", "do", "begin", "ensure", "and", "or", "not", "if", "unless", "send", NULL };
  size_t e = i;
  while (e && (t[e - 1] == ' ' || t[e - 1] == '\t')) e--;
  size_t b = e;
  while (b && (isalnum((unsigned char)t[b - 1]) || t[b - 1] == '_')) b--;
  if (b == e) return 1;
  for (int k = 0; e != i && kw[k]; k++) if (strlen(kw[k]) == e - b && memcmp(t + b, kw[k], e - b) == 0) return 1;
  return 0;
}
/* Does a literal hold a mixer's name with something after it (`extend M`, `send :include, M`)? */
static int sp_au_lit_mixes(const pm_node_t *n) {
  const pm_string_t *u = PM_NODE_TYPE(n) == PM_SYMBOL_NODE ? &((const pm_symbol_node_t *)n)->unescaped : &((const pm_string_node_t *)n)->unescaped;
  const char *t = (const char *)pm_string_source(u);
  size_t len = pm_string_length(u);
  for (int k = 0; sp_au_mixers[k]; k++) {
    size_t l = strlen(sp_au_mixers[k]);
    for (size_t i = 0; i + l < len; i++)
      if (t[i] == sp_au_mixers[k][0] && memcmp(t + i, sp_au_mixers[k], l) == 0 && strchr(" \t(,\"'", t[i + l]) && sp_au_call_starts(t, i)) return 1;
  }
  return 0;
}
/* Do the parts from i on start with an argument a mixer could take: a constant, self or an interpolated one, after a space
   or a parenthesis (`#{w} M`) */
static int sp_au_part_given(const pm_node_t *const *part, size_t i, size_t n) {
  if (i >= n || PM_NODE_TYPE(part[i]) != PM_STRING_NODE) return 0;
  const pm_string_t *u = &((const pm_string_node_t *)part[i])->unescaped;
  const char *t = (const char *)pm_string_source(u);
  size_t len = pm_string_length(u), k = 0;
  while (k < len && (t[k] == ' ' || t[k] == '\t' || t[k] == '(')) k++;
  if (!k) return 0;
  if (k == len) return i + 1 < n;
  return (t[k] >= 'A' && t[k] <= 'Z') || t[k] == ':' || (len - k >= 4 && memcmp(t + k, "self", 4) == 0);
}
/* May code of the text `a` mix a module in? (an embedded part where a statement could start is text_open: its value is
   made of the program's literals, or the compiler refuses the text) */
static int sp_au_text_mixes(const pm_node_t *a) {
  static const char *const words[] = { "extend", "include", "prepend", "append_features", "module_function", "send", NULL };
  const pm_node_t *const *part = &a;
  size_t n = 1;
  int start = 1;
  if (PM_NODE_TYPE(a) == PM_INTERPOLATED_STRING_NODE) {
    part = (const pm_node_t *const *)((const pm_interpolated_string_node_t *)a)->parts.nodes;
    n = ((const pm_interpolated_string_node_t *)a)->parts.size;
  }
  else if (PM_NODE_TYPE(a) != PM_STRING_NODE) return 0;   /* (a text of the run time: refused, or raises) */
  for (size_t i = 0; i < n; i++) {
    if (PM_NODE_TYPE(part[i]) != PM_STRING_NODE) { if (sp_au_part_given(part, i + 1, n)) return 1; g_aur.text_open |= start; continue; }
    const pm_string_t *u = &((const pm_string_node_t *)part[i])->unescaped;
    size_t len = pm_string_length(u);
    char *t = sp_xmalloc(len + 1);
    memcpy(t, pm_string_source(u), len);
    t[len] = 0;
    int hit = strlen(t) != len;
    for (int k = 0; words[k]; k++) hit |= strstr(t, words[k]) != NULL;
    for (size_t k = 0; k < len; k++) {
      if (t[k] == '\n' || t[k] == ';') start = 1;
      else if (t[k] != ' ' && t[k] != '\t') start = 0;
    }
    free(t);
    if (hit) return 1;
  }
  return 0;
}
/* Is n a path of literals, `__dir__` and File's own methods (`File.expand_path("x", __dir__)`), or one of them? */
static int sp_au_path_only(const pm_node_t *n) {
  if (sp_au_literal(n, 0) || PM_NODE_TYPE(n) == PM_SOURCE_FILE_NODE) return 1;
  if (PM_NODE_TYPE(n) != PM_CALL_NODE) return 0;
  const pm_call_node_t *q = (const pm_call_node_t *)n;
  size_t argc = q->arguments ? q->arguments->arguments.size : 0;
  if (q->block) return 0;
  if (!q->receiver) return !argc && sp_pm_name_is(g_parser, q->name, "__dir__");
  if (PM_NODE_TYPE(q->receiver) != PM_CONSTANT_READ_NODE || !sp_pm_name_is(g_parser, ((const pm_constant_read_node_t *)q->receiver)->name, "File")) return 0;
  if (!sp_pm_name_is(g_parser, q->name, "expand_path") && !sp_pm_name_is(g_parser, q->name, "join") && !sp_pm_name_is(g_parser, q->name, "dirname")) return 0;
  for (size_t i = 0; i < argc; i++) if (!sp_au_path_only(q->arguments->arguments.nodes[i])) return 0;
  return 1;
}
/* The load graph resolved this path. Keep calls to the named methods
   visible without treating a String or File call as a missing method. */
static int sp_au_known_path(SpAuBody *b, const pm_node_t *n) {
  if (PM_NODE_TYPE(n) == PM_LOCAL_VARIABLE_READ_NODE || PM_NODE_TYPE(n) == PM_STRING_NODE ||
      PM_NODE_TYPE(n) == PM_SOURCE_FILE_NODE) return 1;
  if (PM_NODE_TYPE(n) != PM_CALL_NODE) return 0;
  const pm_call_node_t *q = (const pm_call_node_t *)n;
  if (q->block) return 0;
  if (sp_pm_name_is(g_parser, q->name, "+")) {
    if (!q->receiver || !sp_au_known_path(b, q->receiver)) return 0;
  }
  else {
    SpPmPathCall kind = sp_pm_path_call(g_parser, q);
    if (kind == SP_PM_PATH_NONE || kind == SP_PM_PATH_FREEZE) return 0;
  }
  sp_au_body_call(b, sp_au_sym(q->name));
  size_t argc = q->arguments ? q->arguments->arguments.size : 0;
  for (size_t i = 0; i < argc; i++)
    if (!sp_au_known_path(b, q->arguments->arguments.nodes[i])) return 0;
  return 1;
}
/* Can the arguments of a call on self be asked anything by a builtin? */
static int sp_au_args_quiet(const pm_call_node_t *n, int mixer) {
  size_t argc = n->arguments ? n->arguments->arguments.size : 0;
  for (size_t i = 0; i < argc; i++) {
    const pm_node_t *a = n->arguments->arguments.nodes[i];
    if (!sp_au_path_only(a) && PM_NODE_TYPE(a) != PM_DEF_NODE && !(mixer && sp_au_is_const(a))) return 0;
  }
  return 1;
}
/* What the code under `node` reads and calls, into w->into (a method's
   body, a file's top level, or a statement's own code: a def's body is its
   method's, noted when the files are read and skipped when a statement is
   asked). */
static bool sp_au_reach_visit(const pm_node_t *node, void *data) {
  static const char *const by_name[] = { "send", "__send__", "public_send", "method", "public_method", "instance_method",
    "public_instance_method", "singleton_method", "try", NULL };
  static const char *const code[] = { "eval", "instance_eval", "class_eval", "module_eval", "const_get", "const_defined?",
    "constants", "const_source_location", "binding", NULL };
  static const char *const makers[] = { "define_method", "define_singleton_method", NULL };
  static const char *const senders[] = { "send", "__send__", "public_send", NULL };
  static const char *const evals[] = { "eval", "instance_eval", "class_eval", "module_eval", NULL };
  SpAuWalk *w = data;
  if (node == w->skip) return false;
  SpAuBody *b = w->into;
  switch (PM_NODE_TYPE(node)) {
    case PM_DEF_NODE: {
      const pm_def_node_t *d = (const pm_def_node_t *)node;
      sp_au_body_def(b, w);   /* (a def calls method_added) */
      if (w->probe) return false;
      SpAuWalk o = *w;
      if (w->def) { o.ok = AU_OWN_ANY; o.own = 0; }   /* (a def in a def) */
      else if (d->receiver && PM_NODE_TYPE(d->receiver) == PM_SELF_NODE) { if (o.own) o.ok = AU_OWN_SING; }
      else if (d->receiver && sp_au_is_const(d->receiver) && !sp_au_builtin_owner(d->receiver)) {
        char *leaf = sp_au_leaf(d->receiver);
        o.own = sp_au_sym_s(leaf); o.ok = AU_OWN_SING;
        free(leaf);
      }
      else if (d->receiver) { o.ok = AU_OWN_ANY; o.own = 0; }
      sp_au_note_meth(sp_au_sym(d->name), (const pm_node_t *)d->parameters, d->body, w->closed, o.ok, o.own, d);
      return false;
    }
    case PM_BLOCK_NODE: case PM_LAMBDA_NODE: {
      /* (its self may be another object's) */
      if (!w->self && !w->own) return true;
      SpAuWalk in = *w;
      in.self = in.own = 0; in.ok = AU_OWN_ANY;
      pm_visit_child_nodes(node, sp_au_reach_visit, &in);
      return false;
    }
    case PM_SINGLETON_CLASS_NODE: {
      const pm_singleton_class_node_t *sc = (const pm_singleton_class_node_t *)node;
      SpAuWalk in = *w;
      if (w->def) { in.self = in.own = 0; in.ok = AU_OWN_ANY; in.def = NULL; }
      else sp_au_enter(&in, node);
      in.nest++;
      pm_visit_node(sc->expression, sp_au_reach_visit, w);
      if (sc->body && sc->body != w->skip) pm_visit_node(sc->body, sp_au_reach_visit, &in);
      return false;
    }
    case PM_SYMBOL_NODE: case PM_STRING_NODE:
      if (!w->probe && !g_aur.text_mix) g_aur.text_mix = sp_au_lit_mixes(node);
      return true;
    case PM_CONSTANT_READ_NODE:
      sp_au_body_const(b, ((const pm_constant_read_node_t *)node)->name);
      if (w->self) sp_au_body_own(b, sp_au_sym_s("const_missing"), w->self);
      return true;
    case PM_CONSTANT_PATH_NODE: sp_au_body_const(b, ((const pm_constant_path_node_t *)node)->name); return true;
    /* (an assignment of the name comes after the load, as it does where the file loads at the call) */
    case PM_CONSTANT_WRITE_NODE: sp_au_body_const(b, ((const pm_constant_write_node_t *)node)->name); return true;
    case PM_CONSTANT_OR_WRITE_NODE: sp_au_body_const(b, ((const pm_constant_or_write_node_t *)node)->name); return true;
    case PM_CONSTANT_AND_WRITE_NODE: sp_au_body_const(b, ((const pm_constant_and_write_node_t *)node)->name); return true;
    case PM_CONSTANT_OPERATOR_WRITE_NODE: sp_au_body_const(b, ((const pm_constant_operator_write_node_t *)node)->name); return true;
    case PM_CONSTANT_TARGET_NODE: sp_au_body_const(b, ((const pm_constant_target_node_t *)node)->name); return true;
    case PM_CONSTANT_PATH_TARGET_NODE: sp_au_body_const(b, ((const pm_constant_path_target_node_t *)node)->name); return true;
    case PM_SUPER_NODE: case PM_FORWARDING_SUPER_NODE:
      if (w->meth >= 0 && g_aur.meth[w->meth].name) sp_au_body_add(b, g_aur.meth[w->meth].name);
      else b->dynamic = b->any = 1;
      return true;
    case PM_INTERPOLATED_STRING_NODE: case PM_INTERPOLATED_SYMBOL_NODE: case PM_INTERPOLATED_REGULAR_EXPRESSION_NODE:
    case PM_INTERPOLATED_X_STRING_NODE: sp_au_body_adds(b, sp_au_shows); return true;
    case PM_CASE_NODE: case PM_CASE_MATCH_NODE: case PM_MATCH_PREDICATE_NODE: case PM_MATCH_REQUIRED_NODE:
      sp_au_body_adds(b, sp_au_equals); sp_au_body_adds(b, sp_au_eachs); return true;
    case PM_FOR_NODE: case PM_SPLAT_NODE: case PM_MULTI_WRITE_NODE: sp_au_body_adds(b, sp_au_eachs); return true;
    case PM_YIELD_NODE: case PM_BLOCK_ARGUMENT_NODE: sp_au_body_adds(b, sp_au_calls); return true;
    case PM_CLASS_NODE: case PM_MODULE_NODE: {
      /* (the body apart: its methods are the program's own class's, unless it opens a builtin one) */
      const pm_node_t *path, *sup = NULL, *body;
      if (PM_NODE_TYPE(node) == PM_CLASS_NODE) {
        const pm_class_node_t *c = (const pm_class_node_t *)node;
        path = c->constant_path; sup = c->superclass; body = c->body;
        if (sup) sp_au_body_call(b, sp_au_sym_s("inherited"));   /* (Class has one: no method_missing takes it) */
      }
      else { path = ((const pm_module_node_t *)node)->constant_path; body = ((const pm_module_node_t *)node)->body; }
      /* (a bare name opens the constant of the module the header stands in,
         Object's at a file's top level: it reaches no autoload another
         module registered for its own constant of the name) */
      if (PM_NODE_TYPE(path) == PM_CONSTANT_READ_NODE && (!w->nest || w->self))
        sp_au_body_header_name(b, sp_au_sym(((const pm_constant_read_node_t *)path)->name), w->nest ? w->self : sp_au_sym_s("Object"));
      else pm_visit_node(path, sp_au_reach_visit, w);
      if (sup) pm_visit_node(sup, sp_au_reach_visit, w);
      if (body && body != w->skip) {
        SpAuWalk in = *w;
        in.nest++;
        in.closed = !sp_au_builtin_owner(path);
        sp_au_enter(&in, node);
        in.def = NULL;
        pm_visit_node(body, sp_au_reach_visit, &in);
      }
      return false;
    }
    case PM_ALIAS_METHOD_NODE: {
      /* a method of the new name that calls the old one */
      const pm_alias_method_node_t *al = (const pm_alias_method_node_t *)node;
      SpSymId to = sp_au_lit_sym(al->new_name), from = sp_au_lit_sym(al->old_name);
      sp_au_body_def(b, w);
      if (!w->probe) {
        int m = sp_au_new_meth(to);
        if (from) sp_au_body_add(&g_aur.meth[m], from);
        else g_aur.meth[m].dynamic = 1;
      }
      return true;
    }
    case PM_CALL_NODE: {
      const pm_call_node_t *n = (const pm_call_node_t *)node;
      char name[40];
      size_t argc = n->arguments ? n->arguments->arguments.size : 0;
      const pm_node_t *a0 = argc ? n->arguments->arguments.nodes[0] : NULL;
      int named = sp_name_buf(g_parser, n->name, name, sizeof name);
      int lit = n->receiver && sp_au_literal(n->receiver, 1);
      /* (a builtin given only scalar literals calls no method of the program) */
      int plain = !n->block && (!n->receiver || sp_au_literal(n->receiver, 0));
      for (size_t i = 0; plain && i < argc; i++) plain = sp_au_path_only(n->arguments->arguments.nodes[i]);
      /* (an autoload's own registration runs Module#autoload, which no
         hook stands in for: it counts only where the program defines a
         method of the name) */
      if (named && !n->receiver && strcmp(name, "autoload") == 0 &&
          (plain || (g_aur.known && node->node_id <= g_parser->node_id && g_aur.known[node->node_id] &&
                     !n->block && argc == 2 && sp_au_known_path(b, n->arguments->arguments.nodes[1])))) {
        sp_au_body_call(b, sp_au_sym(n->name));
        return plain;
      }
      if (sp_au_path_only(node)) { sp_au_body_call(b, sp_au_sym(n->name)); return true; }   /* (methods of a builtin's: no hook takes them) */
      int mixer = named && sp_au_name_in(name, sp_au_mixers);
      if (w->self && (!n->receiver || PM_NODE_TYPE(n->receiver) == PM_SELF_NODE)) {
        sp_au_body_own(b, sp_au_sym(n->name), w->self);
        if (!sp_au_args_quiet(n, mixer)) b->any = 1;
      }
      else sp_au_body_add(b, lit ? sp_au_lit_call(sp_au_sym(n->name)) : sp_au_sym(n->name));
      if (named && !w->probe) {
        if (mixer) sp_au_mix_note(w, n, 0);
        else if (argc && sp_au_name_in(name, senders)) {
          SpSymId s = sp_au_lit_sym(a0);
          if (s && sp_au_name_in(nt_sym_cstr(out_nt, s), sp_au_mixers)) sp_au_mix_note(w, n, 1);
          else if (s && strcmp(nt_sym_cstr(out_nt, s), "module_function") == 0) g_aur.loose = 1;
          else for (size_t i = 1; !s && i < argc; i++)   /* (a computed name given a module) */
            if (sp_au_is_const(n->arguments->arguments.nodes[i])) g_aur.loose = 1;
        }
        else if (strcmp(name, "module_function") == 0) sp_au_mix_add(w->self, 0, w->self);
        else if (!n->block && argc && sp_au_name_in(name, evals)) g_aur.loose |= sp_au_text_mixes(a0);
        else if (sp_au_name_in(name, makers) && argc > 1) g_aur.loose = 1;   /* (a method taken from anywhere) */
        if (argc && sp_au_name_in(name, sp_au_mix_hooks)) g_aur.hook_any = 1;
      }
      if (named && sp_au_name_in(name, makers) && n->block && PM_NODE_TYPE(n->block) == PM_BLOCK_NODE) {
        /* its block is the body of a method of that name */
        if (n->receiver) pm_visit_node(n->receiver, sp_au_reach_visit, w);
        if (!w->probe) sp_au_note_meth(sp_au_lit_sym(a0), NULL, n->block, 0, AU_OWN_ANY, 0, NULL);
        return false;
      }
      if (!named) return true;
      if (strcmp(name, "alias_method") == 0 && argc == 2 && !w->probe) {
        SpSymId from = sp_au_lit_sym(n->arguments->arguments.nodes[1]);
        int m = sp_au_new_meth(sp_au_lit_sym(a0));
        if (from) sp_au_body_add(&g_aur.meth[m], from);
        else g_aur.meth[m].dynamic = 1;
      }
      if (!plain) sp_au_implied(b, name);
      if (strcmp(name, "new") == 0) sp_au_body_add(b, sp_au_sym_s("initialize"));
      else if (strcmp(name, "include") == 0) sp_au_body_call(b, sp_au_sym_s("included"));
      else if (strcmp(name, "extend") == 0) sp_au_body_call(b, sp_au_sym_s("extended"));
      else if (strcmp(name, "prepend") == 0) sp_au_body_call(b, sp_au_sym_s("prepended"));
      else if (sp_au_name_in(name, by_name)) {
        SpSymId s = sp_au_lit_sym(a0);
        if (s) sp_au_body_add(b, s);
        else b->dynamic = 1;
      }
      else if (argc && (strcmp(name, "const_get") == 0 || strcmp(name, "const_defined?") == 0) && sp_au_bare_name(a0))
        sp_au_body_name(b, sp_au_lit_sym(a0));   /* (`const_get(:X)` reads X alone) */
      else if (sp_au_name_in(name, code) && (argc || strcmp(name, "constants") == 0 || strcmp(name, "binding") == 0)) b->all = b->dynamic = 1;
      return true;
    }
    default: return true;
  }
}
static void sp_au_body_free(SpAuBody *b) { free(b->call); free(b->target); free(b->self); }

static int sp_au_hook_name(SpSymId s) {
  static const char *const names[] = { "method_missing", "respond_to_missing?", "respond_to?", "const_missing", "method_added",
    "singleton_method_added", NULL };
  static SpSymId ids[8];
  static const NodeTable *of;
  static int n;
  if (of != out_nt) { for (n = 0; names[n]; n++) ids[n] = sp_au_sym_s(names[n]); of = out_nt; }
  for (int i = 0; i < n; i++) if (ids[i] == s) return 1;
  return 0;
}
static int sp_au_sym_cmp(const void *a, const void *b) { SpSymId x = *(const SpSymId *)a, y = *(const SpSymId *)b; return (x > y) - (x < y); }
static int sp_au_cls_cmp(const void *a, const void *b) {
  SpSymId x = ((const SpAuCls *)a)->name, y = ((const SpAuCls *)b)->name;
  return (x > y) - (x < y);
}
/* The class or module of the program the name s stands for, -1 when it is
   none or may be another */
static int sp_au_cls_of(SpSymId s) {
  SpAuCls key = { s, 0, NULL, 0 };
  SpAuCls *k = s && g_aur.ncls ? bsearch(&key, g_aur.cls, (size_t)g_aur.ncls, sizeof key, sp_au_cls_cmp) : NULL;
  return k && k->sup != -3 ? (int)(k - g_aur.cls) : -1;
}
/* The classes and their superclasses, and the methods of each name */
static void sp_au_index(void) {
  g_aur.loose |= g_aur.text_open && g_aur.text_mix;
  g_aur.cls = sp_xcalloc((size_t)g_au.nhdr + 1, sizeof *g_aur.cls);
  int n = 0;
  for (int i = 0; i < g_au.nhdr; i++) g_aur.cls[n++] = (SpAuCls){ sp_au_sym_s(g_au.hdr[i].name), -1, NULL, 0 };
  qsort(g_aur.cls, (size_t)n, sizeof *g_aur.cls, sp_au_cls_cmp);
  for (int i = 0; i < n; i++) if (!g_aur.ncls || g_aur.cls[g_aur.ncls - 1].name != g_aur.cls[i].name) g_aur.cls[g_aur.ncls++] = g_aur.cls[i];
  /* (-3: a name the program also assigns) */
  for (int i = 0; i < g_au.ncw; i++) { int k = sp_au_cls_of(sp_au_sym_s(g_au.cw[i].name)); if (k >= 0) g_aur.cls[k].sup = -3; }
  SpSymId *cw = sp_xmalloc(sizeof *cw * (size_t)(g_au.ncw + 1));
  for (int i = 0; i < g_au.ncw; i++) cw[i] = sp_au_sym_s(g_au.cw[i].name);
  qsort(cw, (size_t)g_au.ncw, sizeof *cw, sp_au_sym_cmp);
  for (int i = 0; i < g_au.nhdr; i++) {
    const SpAuHeader *h = &g_au.hdr[i];
    int k = sp_au_cls_of(sp_au_sym_s(h->name)), sup = -1;
    if (k < 0 || (!h->sup && !h->sup_open)) continue;
    SpSymId s = h->sup ? sp_au_sym_s(h->sup) : 0;
    if (h->sup_open || (g_au.ncw && bsearch(&s, cw, (size_t)g_au.ncw, sizeof s, sp_au_sym_cmp))) sup = -2;
    else sup = sp_au_cls_of(s);
    if (g_aur.cls[k].sup >= 0 && g_aur.cls[k].sup != sup) sup = -2;
    if (g_aur.cls[k].sup != -2) g_aur.cls[k].sup = sup;
  }
  free(cw);
  for (int m = 0; m < g_aur.nmeth; m++) if ((int)g_aur.meth[m].name >= g_aur.nhead) g_aur.nhead = (int)g_aur.meth[m].name + 1;
  g_aur.head = sp_xmalloc(sizeof(int) * (size_t)(g_aur.nhead + 1));
  g_aur.next = sp_xmalloc(sizeof(int) * (size_t)(g_aur.nmeth + 1));
  g_aur.hook = sp_xmalloc(sizeof(int) * (size_t)(g_aur.nmeth + 1));
  for (int i = 0; i < g_aur.nhead; i++) g_aur.head[i] = -1;
  for (int m = g_aur.nmeth; m-- > 0; ) {
    SpSymId s = g_aur.meth[m].name;
    g_aur.next[m] = g_aur.head[s];
    g_aur.head[s] = m;
    if (!s || sp_au_hook_name(s)) g_aur.hook[g_aur.nhook++] = m;
  }
}
/* Is module k the one mixin e brings, or one that `in` says mixes it in? */
static int sp_au_mix_brings(const SpAuMix *e, int k, const unsigned char *in) {
  if (!e->mod) return 1;
  int m = sp_au_cls_of(e->mod);
  if (m >= 0) return m == k || in[m];
  static const char *const own[] = { "Comparable", "Enumerable", "Kernel", "Forwardable", "Singleton", "MonitorMixin", NULL };
  return !sp_au_name_in(nt_sym_cstr(out_nt, e->mod), own);
}
/* The classes and modules that may have module k's methods, or whose
   instances may: a mixin of k, or of one that mixes k in, and the classes
   below one that has them. in[ncls]: any class or module may. */
static const unsigned char *sp_au_mixed_in(int k) {
  SpAuCls *kc = &g_aur.cls[k];
  int n = g_aur.ncls;
  if (kc->in) return kc->in;
  unsigned char *in = sp_xcalloc((size_t)n + 1, 1);
  kc->in = in;
  kc->busy = 1;
  for (int changed = 1; changed && !in[n]; ) {
    changed = 0;
    for (int i = 0; i < g_aur.nmix && !in[n]; i++) {
      const SpAuMix *e = &g_aur.mix[i];
      if (!sp_au_mix_brings(e, k, in)) continue;
      int to = sp_au_cls_of(e->to);
      if (to < 0 || (e->hook && g_aur.hook_any)) { in[n] = 1; break; }
      if (!e->hook) { if (!in[to]) in[to] = changed = 1; continue; }
      const unsigned char *of = sp_au_mixed_in(to);
      if (of[n] || (to != k && g_aur.cls[to].busy)) { in[n] = 1; break; }
      for (int j = 0; j < n; j++) if (!in[j] && (of[j] || g_aur.cls[j].sup == to)) in[j] = changed = 1;
    }
    for (int j = 0; j < n; j++) {
      int s = g_aur.cls[j].sup;
      if (!in[j] && (s == -2 || (s >= 0 && in[s]))) in[j] = changed = 1;
    }
  }
  kc->busy = 0;
  return in;
}
/* May the class or module cls itself have method m of the program? */
static int sp_au_may_have(SpSymId cls, const SpAuBody *m) {
  if (g_aur.loose || m->ok == AU_OWN_ANY) return 1;
  int c = sp_au_cls_of(cls), o = sp_au_cls_of(m->own);
  if (c < 0 || o < 0) return 1;
  if (m->ok == AU_OWN_CLASS) return 0;   /* (a class or module is no instance of a class of the program) */
  if (m->ok == AU_OWN_MODULE) { const unsigned char *in = sp_au_mixed_in(o); return in[g_aur.ncls] || in[c]; }
  for (int hop = 0; hop <= g_aur.ncls; hop++) {
    if (c == o || c == -2) return 1;
    if (c < 0) return 0;
    c = g_aur.cls[c].sup;
  }
  return 1;
}
/* Does a call on self or a def that b notes run a method that reaches r's name? */
static int sp_au_own_reaches(const SpAuReachOf *r, const SpAuBody *b) {
  SpSymId miss = sp_au_sym_s("const_missing"), asked = 0;
  for (int i = 0; i < b->nself; i++) {
    SpSymId s = b->self[i].name, cls = b->self[i].cls;
    if ((r->wild || r->hook) && asked != cls && s != miss && (asked = cls))
      for (int h = 0; h < g_aur.nhook; h++)
        if (r->reach[g_aur.hook[h]] && sp_au_may_have(cls, &g_aur.meth[g_aur.hook[h]])) return 1;
    if (!s || (size_t)s >= r->nsym || !r->sym[s]) continue;
    for (int m = g_aur.head[s]; m >= 0; m = g_aur.next[m])
      if (r->reach[m] && sp_au_may_have(cls, &g_aur.meth[m])) return 1;
  }
  return 0;
}
/* Does code that reads and calls what b notes reach r's name? */
static int sp_au_body_reaches(const SpAuReachOf *r, const SpAuBody *b) {
  if (b->all) return 1;
  for (int i = 0; i < b->ntarget; i++) if (b->target[i] == r->t) return 1;
  if (!r->any) return 0;
  if (b->dynamic || (b->any && (r->wild || r->hook))) return 1;
  for (int i = 0; i < b->ncall; i++) if ((size_t)b->call[i] < r->nsym && r->sym[b->call[i]]) return 1;
  return sp_au_own_reaches(r, b);
}
/* The reach of registered name t, made once. */
static SpAuReachOf *sp_au_reach_of(const SpLoadGraph *g, int t) {
  SpAuReachOf *r = &g_aur.ro[t];
  if (r->reach) return r;
  r->t = t;
  for (int m = 0; m < g_aur.nmeth; m++) {
    const SpAuBody *b = &g_aur.meth[m];
    if ((size_t)b->name >= r->nsym) r->nsym = (size_t)b->name + 1;
  }
  r->reach = sp_xcalloc((size_t)g_aur.nmeth + 1, 1);
  r->sym = sp_xcalloc(r->nsym + 1, 1);
  r->file = sp_xcalloc((size_t)g->nfile + 1, 1);
  for (int changed = 1; changed; ) {
    changed = 0;
    for (int m = 0; m < g_aur.nmeth; m++) {
      const SpAuBody *b = &g_aur.meth[m];
      if (r->reach[m] || !sp_au_body_reaches(r, b)) continue;
      r->reach[m] = 1;
      r->any = changed = 1;
      if (!b->name) r->wild = 1;
      else { r->sym[b->name] = 1; if (sp_au_hook_name(b->name)) r->hook = 1; }
    }
  }
  return r;
}
/* Does file f's top level reach r's name: its own code, or a file it loads? */
static int sp_au_file_reaches(const SpLoadGraph *g, SpAuReachOf *r, int f) {
  if (f < 0 || f >= g->nfile || f >= g_aur.ntop) return 0;
  if (r->file[f]) return r->file[f] == 2;
  r->file[f] = 1;   /* (a file asked again while it is: a cycle of requires adds nothing) */
  int yes = sp_au_body_reaches(r, &g_aur.top[f]);
  const SpGraphFile *gf = g->gf[f];
  for (int i = 0; gf && !yes && i < gf->nsite; i++) {
    const SpLoadEdge *e = &g->edge[gf->site[i].edge];
    if (e->how == SP_LOAD_FILE && e->to != f) yes = sp_au_file_reaches(g, r, e->to);
  }
  if (yes) r->file[f] = 2;
  return yes;
}
static int sp_au_within(const pm_node_t *n, const pm_node_t *of) {
  return of && n->location.start >= of->location.start && n->location.start < of->location.end;
}
static void sp_au_stmt_read(SpAuBody *b, const pm_node_t *stmt, const pm_node_t *skip, const pm_node_t *const *stack, int depth) {
  SpAuWalk w = { b, -1, skip, 1, 0, 0, 0, AU_OWN_ANY, NULL };
  for (int k = 0; k < depth; k++) {
    pm_node_type_t t = PM_NODE_TYPE(stack[k]);
    if (t == PM_CLASS_NODE || t == PM_MODULE_NODE || t == PM_SINGLETON_CLASS_NODE) { sp_au_enter(&w, stack[k]); w.nest++; }
    else if (t == PM_BLOCK_NODE || t == PM_LAMBDA_NODE || t == PM_DEF_NODE) { w.self = w.own = 0; w.ok = AU_OWN_ANY; }
  }
  pm_visit_node(stmt, sp_au_reach_visit, &w);
}
static size_t sp_au_stmt_slot(const SpAuStmt *t, int cap, const pm_node_t *at) {
  size_t m = (size_t)cap - 1, h = (((uintptr_t)at >> 4) * 0x9E3779B1u) & m;
  while (t[h].at && t[h].at != at) h = (h + 1) & m;
  return h;
}
/* A whole statement's code and sites, read once for the names whose place is looked for: n names registered ahead of n
   statements read n * n of them */
static const SpAuStmt *sp_au_stmt_kept(const SpGraphFile *gf, const pm_node_t *stmt, const pm_node_t *const *stack, int depth) {
  if (g_aur.nstmt * 2 >= g_aur.cstmt) {
    int cap = g_aur.cstmt ? g_aur.cstmt * 2 : 64;
    SpAuStmt *t = sp_xcalloc((size_t)cap, sizeof *t);
    for (int i = 0; i < g_aur.cstmt; i++) if (g_aur.stmt[i].at) t[sp_au_stmt_slot(t, cap, g_aur.stmt[i].at)] = g_aur.stmt[i];
    free(g_aur.stmt);
    g_aur.stmt = t; g_aur.cstmt = cap;
  }
  SpAuStmt *k = &g_aur.stmt[sp_au_stmt_slot(g_aur.stmt, g_aur.cstmt, stmt)];
  if (k->at) return k;
  k->at = stmt; g_aur.nstmt++;
  sp_au_stmt_read(&k->b, stmt, NULL, stack, depth);
  for (int i = 0; i < gf->nsite; i++)
    if (sp_au_within(gf->site[i].call, stmt)) { SP_VEC_ENSURE(k->site, k->csite, k->nsite + 1, 4); k->site[k->nsite++] = i; }
  return k;
}
static void sp_au_stmts_free(void) {
  for (int i = 0; i < g_aur.cstmt; i++) if (g_aur.stmt[i].at) { sp_au_body_free(&g_aur.stmt[i].b); free(g_aur.stmt[i].site); }
  free(g_aur.stmt);
  g_aur.stmt = NULL; g_aur.nstmt = g_aur.cstmt = 0;
}
/* Does statement `stmt` of file f (less the code under `skip`) reach r's
   name? By its own code, or by a file it loads where it stands: a
   require's, and an autoload's whose load stays at its call. The
   statement stands in the bodies stack[0..depth). */
static int sp_au_stmt_reaches(const SpLoadGraph *g, SpAuReachOf *r, int f, const pm_node_t *stmt, const pm_node_t *skip,
                              const pm_node_t *const *stack, int depth) {
  const SpGraphFile *gf = g->gf[f];
  const SpAuStmt *kept = skip ? NULL : sp_au_stmt_kept(gf, stmt, stack, depth);
  int yes;
  if (kept) yes = sp_au_body_reaches(r, &kept->b);
  else {
    SpAuBody b; memset(&b, 0, sizeof b);
    sp_au_stmt_read(&b, stmt, skip, stack, depth);
    yes = sp_au_body_reaches(r, &b);
    sp_au_body_free(&b);
  }
  for (int i = 0; !yes && i < (kept ? kept->nsite : gf->nsite); i++) {
    const SpGraphSite *st = &gf->site[kept ? kept->site[i] : i];
    const SpLoadEdge *e = &g->edge[st->edge];
    if (st->au_place || st->is_autoload || e->how != SP_LOAD_FILE || !sp_au_within(st->call, stmt) || sp_au_within(st->call, skip)) continue;
    yes = sp_au_file_reaches(g, r, e->to);
  }
  return yes;
}
/* Is `n` a node that runs the statements under it once, where it stands? */
static int sp_au_container(const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
    /* (as sp_req_always_runs has it: a load there is one the file always runs) */
    case PM_STATEMENTS_NODE: case PM_CLASS_NODE: case PM_MODULE_NODE: case PM_SINGLETON_CLASS_NODE: case PM_PROGRAM_NODE: return 1;
    case PM_BEGIN_NODE: {
      const pm_begin_node_t *b = (const pm_begin_node_t *)n;
      return !b->rescue_clause && !b->else_clause && !b->ensure_clause;
    }
    default: return 0;
  }
}
static int sp_au_target_of(const SpGraphSite *st) {
  SpSymId s = nt_sym_intern(out_nt, st->au_name, strlen(st->au_name));
  int t = 0;
  while (t < g_aur.ntarget && g_aur.target[t] != s) t++;
  return t;
}
/* Where a placement stands in its file's text (twice the offset; a load
   before a statement ahead of what starts there). */
static long sp_au_place_pos(const SpAuPlace *pl, const pm_parser_t *p) {
  int end = pl->before == (int)pl->list->body.size;
  const pm_node_t *at = pl->list->body.nodes[end ? pl->before - 1 : pl->before];
  return (long)((end ? at->location.end : at->location.start) - p->start) * 2 + (end ? 1 : 0);
}
/* The statement list the load of site st (of file f, a candidate) stands
   in and the statement it stands before, 0 when it stays at the call;
   *cond: it runs only where the registration ran. */
static int sp_au_place_of(const SpLoadGraph *g, int f, const SpGraphSite *st, const pm_statements_node_t *prog,
                          const pm_statements_node_t **listp, int *beforep, int *condp) {
  SpAuReachOf *ro = sp_au_reach_of(g, sp_au_target_of(st));
  /* the statement lists around the call, innermost first: the program's is
     not on the walk's stack (its statements are walked one by one) */
  const pm_node_t *child = st->call, *skip = st->call;
  int cond = 0, k = st->au_depth - 1;
  for (;;) {
    /* up to the next list: what stands between is the statement's own code */
    const pm_node_t *stmt = child;
    int cond0 = cond;
    for (; k >= 1 && PM_NODE_TYPE(st->au_stack[k]) != PM_STATEMENTS_NODE; k--) {
      if (!sp_au_container(st->au_stack[k])) cond = 1;
      stmt = st->au_stack[k];
    }
    const pm_statements_node_t *list = k >= 1 ? (const pm_statements_node_t *)st->au_stack[k] : prog;
    /* the rest of the statement the lower list (or the call) stands in */
    if (stmt != skip && sp_au_stmt_reaches(g, ro, f, stmt, skip, st->au_stack, k < 0 ? 0 : k)) {
      if (skip == st->call) return 0;   /* (the call's own statement) */
      *listp = (const pm_statements_node_t *)skip; *beforep = (int)(*listp)->body.size; *condp = cond0;
      return 1;
    }
    size_t at = 0;
    while (at < list->body.size && list->body.nodes[at] != stmt) at++;
    if (at == list->body.size) return 0;   /* (not a statement of the list: a pattern's, a folded branch's) */
    for (size_t j = at + 1; j < list->body.size; j++)
      if (sp_au_stmt_reaches(g, ro, f, list->body.nodes[j], NULL, st->au_stack, k < 0 ? 0 : k)) { *listp = list; *beforep = (int)j; *condp = cond; return 1; }
    if (list == prog) { *listp = list; *beforep = (int)list->body.size; *condp = cond; return 1; }
    skip = child = (const pm_node_t *)list;
    k--;
  }
}
/* The place of each file-level registration's load (g_aur.place), and the
   file's sites in the order they then run. */
/* Which of the names that sites (n indices into r's sites) register does a file open a class under or mix in, in its
   own statement list or that of a class or module in it, where it surely runs? It cannot load without them: need[b]
   is set for each, but where of[b] is 0. */
typedef struct { const SpGraphFile *r; const int *sites; int n; const unsigned char *of; unsigned char *need; } SpAuNeeds;
static int sp_au_names_leaf(const pm_node_t *n, const char *name) {
  pm_constant_id_t id;
  if (PM_NODE_TYPE_P(n, PM_CONSTANT_READ_NODE)) id = ((const pm_constant_read_node_t *)n)->name;
  else if (PM_NODE_TYPE_P(n, PM_CONSTANT_PATH_NODE)) id = ((const pm_constant_path_node_t *)n)->name;
  else return 0;
  const pm_constant_t *k = id ? sp_pm_constant(g_parser, id) : NULL;
  return k && k->length == strlen(name) && memcmp(k->start, name, k->length) == 0;
}
static void sp_au_needs_note(const SpAuNeeds *w, const pm_node_t *k) {
  for (int b = 0; b < w->n; b++) if (w->of[b] && sp_au_names_leaf(k, w->r->site[w->sites[b]].au_name)) w->need[b] = 1;
}
static bool sp_au_needs_visit(const pm_node_t *node, void *data) {
  SpAuNeeds *w = data;
  switch (PM_NODE_TYPE(node)) {
  case PM_PROGRAM_NODE: case PM_STATEMENTS_NODE: case PM_MODULE_NODE: return true;
  case PM_CLASS_NODE: {
    const pm_node_t *sup = ((const pm_class_node_t *)node)->superclass;
    if (sup) sp_au_needs_note(w, sup);
    return true;
  }
  case PM_CALL_NODE: {
    const pm_call_node_t *c = (const pm_call_node_t *)node;
    const pm_constant_t *k = sp_pm_constant(g_parser, c->name);
    if (c->receiver || !c->arguments || !((k->length == 7 && (!memcmp(k->start, "include", 7) || !memcmp(k->start, "prepend", 7))) ||
                                          (k->length == 6 && !memcmp(k->start, "extend", 6)))) return false;
    for (size_t i = 0; i < c->arguments->arguments.size; i++) sp_au_needs_note(w, c->arguments->arguments.nodes[i]);
    return false;
  }
  default: return false;
  }
}
static void sp_au_close(unsigned char *m, int n) {
  for (int k = 0; k < n; k++)
    for (int a = 0; a < n; a++)
      for (int b = 0; b < n && m[a * n + k]; b++) m[a * n + b] |= m[k * n + b];
}
/* Which of file r's placed loads, g_aur.place[first..), need which: cyc[a * n + b], a and b indices into sites (the
   sites placed there, n of them), when a's file reaches the name b registers and b's file, through the others'
   perhaps, the name a does. No order gives each of the two the other's constant. rank[a] is a's place in the order such
   loads run: the one registered first, but after those whose constant its file opens a class under or mixes in, and
   after those that these need in turn. */
static unsigned char *sp_au_place_cycles(const SpLoadGraph *g, const SpGraphFile *r, const int *sites, int n, int *rank) {
  unsigned char *m = sp_xcalloc((size_t)n * (size_t)n + 1, 1);
  for (int a = 0; a < n; a++) {
    const SpLoadEdge *ea = &g->edge[r->site[sites[a]].edge];
    for (int b = 0; b < n && ea->how == SP_LOAD_FILE; b++) {
      const SpGraphSite *sb = &r->site[sites[b]];
      if (a == b || (g->edge[sb->edge].how == SP_LOAD_FILE && g->edge[sb->edge].to == ea->to)) continue;
      m[a * n + b] = sp_au_file_reaches(g, sp_au_reach_of(g, sp_au_target_of(sb)), ea->to) != 0;
    }
  }
  sp_au_close(m, n);
  for (int a = 0; a < n; a++)
    for (int b = a; b < n; b++) m[a * n + b] = m[b * n + a] = m[a * n + b] && m[b * n + a];
  unsigned char *need = sp_xcalloc((size_t)n * (size_t)n + 1, 1);
  const pm_parser_t *saved = g_parser;
  for (int a = 0; a < n; a++) {
    const SpLoadEdge *ea = &g->edge[r->site[sites[a]].edge];
    const SpGraphFile *fa = ea->how == SP_LOAD_FILE && ea->to >= 0 && ea->to < g->nfile ? g->gf[ea->to] : NULL;
    if (!fa || !fa->read || !fa->src.root) continue;
    SpAuNeeds w = { r, sites, n, m + a * n, need + a * n };
    g_parser = &fa->src.parser;
    pm_visit_node(fa->src.root, sp_au_needs_visit, &w);
  }
  g_parser = saved;
  sp_au_close(need, n);
  for (int a = 0; a < n; a++) rank[a] = -1;
  for (int at = 0; at < n; at++) {
    int next = -1;
    for (int a = 0; a < n; a++) {
      int ok = rank[a] < 0 && (next < 0 || r->site[sites[a]].call->location.start < r->site[sites[next]].call->location.start);
      /* (two that need each other wait for neither) */
      for (int b = 0; b < n && ok; b++) ok = rank[b] >= 0 || !need[a * n + b] || need[b * n + a];
      if (ok) next = a;
    }
    rank[next] = at;
  }
  free(need);
  return m;
}
/* Where the load of a name registered at `call` goes to run ahead of the load placed at pq, after it in the same file:
   there, or, where pq's list runs under a condition the call does not stand under, ahead of the statement that holds
   it, in the innermost list that holds both. */
typedef struct { const pm_node_t *call; const pm_statements_node_t *to, *in; int cond; } SpAuAhead;
static int sp_au_holds(const pm_node_t *n, const pm_node_t *in) {
  return n->location.start <= in->location.start && in->location.end <= n->location.end;
}
static bool sp_au_ahead_visit(const pm_node_t *n, void *data) {
  SpAuAhead *w = data;
  if (!sp_au_holds(n, (const pm_node_t *)w->to)) return false;
  if (n == (const pm_node_t *)w->to || PM_NODE_TYPE_P(n, PM_STATEMENTS_NODE)) {
    if (sp_au_holds(n, w->call)) { w->in = (const pm_statements_node_t *)n; w->cond = 0; }
    return n != (const pm_node_t *)w->to;
  }
  if (!sp_au_container(n)) w->cond = 1;
  return true;
}
static void sp_au_place_ahead(const pm_node_t *root, const pm_node_t *call, const SpAuPlace *pq, SpAuPlace *mv) {
  SpAuAhead w = { call, pq->list, NULL, 0 };
  pm_visit_node(root, sp_au_ahead_visit, &w);
  mv->list = pq->list; mv->before = pq->before;
  if (!w.in || !w.cond) return;
  for (size_t j = 0; j < w.in->body.size; j++)
    if (sp_au_holds(w.in->body.nodes[j], (const pm_node_t *)pq->list)) {
      if (!sp_au_holds(w.in->body.nodes[j], call)) { mv->list = w.in; mv->before = (int)j; }
      return;
    }
}
static void sp_au_known_paths(const SpLoadGraph *g, const SpGraphFile *r) {
  free(g_aur.known);
  g_aur.known = NULL;
  for (int i = 0; i < r->nsite; i++) {
    const SpGraphSite *st = &r->site[i];
    if (!st->au || !g->edge[st->edge].nauto || st->call->node_id > r->src.parser.node_id) continue;
    const pm_call_node_t *call = (const pm_call_node_t *)st->call;
    if (PM_NODE_TYPE(call->arguments->arguments.nodes[0]) != PM_SYMBOL_NODE) continue;
    if (!g_aur.known) g_aur.known = sp_xcalloc((size_t)r->src.parser.node_id + 1, 1);
    g_aur.known[st->call->node_id] = 1;
  }
}
static void sp_au_place_sites(SpLoadGraph *g) {
  const pm_parser_t *saved = g_parser;
  /* the names registered at file level */
  for (int f = 0; f < g->nfile; f++) {
    SpGraphFile *r = g->gf[f];
    for (int i = 0; r && i < r->nsite; i++) {
      SpGraphSite *st = &r->site[i];
      if (!st->au || st->is_autoload || !st->au_name) continue;
      int how = g->edge[st->edge].how, late = g->edge[st->edge].begin_block;
      for (int k = 1; k < st->au_depth && !late; k++) {
        pm_node_type_t t = PM_NODE_TYPE(st->au_stack[k]);
        late = t == PM_DEF_NODE || t == PM_LAMBDA_NODE || t == PM_BLOCK_NODE || t == PM_WHILE_NODE || t == PM_UNTIL_NODE ||
               t == PM_FOR_NODE || t == PM_PRE_EXECUTION_NODE || t == PM_POST_EXECUTION_NODE;
      }
      if (late || how != SP_LOAD_FILE) continue;   /* (a path that names no one file: where the call runs) */
      st->au_place = 1;   /* (a candidate: settled below) */
      SpSymId s = nt_sym_intern(out_nt, st->au_name, strlen(st->au_name));
      int t = 0;
      while (t < g_aur.ntarget && g_aur.target[t] != s) t++;
      /* (the module it is registered on: main's is Object's, a module's own in its body or on its constant) */
      const SpAuSelf *o = &st->au_self;
      SpSymId owner = o->kind == AU_SELF_MAIN ? sp_au_sym_s("Object")
                    : (o->kind == AU_SELF_MOD || o->kind == AU_SELF_CONST) && o->name ? sp_au_sym_s(o->name) : SP_AU_OWNER_ANY;
      if (t == g_aur.ntarget) {
        SP_VEC_ENSURE(g_aur.target, g_aur.ctarget, g_aur.ntarget + 1, 8);
        SP_VEC_ENSURE(g_aur.target_owner, g_aur.ctarget_owner, g_aur.ntarget + 1, 8);
        g_aur.target_owner[g_aur.ntarget] = 0;
        g_aur.target[g_aur.ntarget++] = s;
      }
      if (owner == SP_AU_OWNER_ANY) g_aur.target_owner[t] = SP_AU_OWNER_ANY;
      else {
        SP_VEC_ENSURE(g_aur.owner, g_aur.cowner, g_aur.nowner + 1, 8);
        g_aur.owner[g_aur.nowner].t = t;
        g_aur.owner[g_aur.nowner++].owner = owner;
      }
    }
  }
  if (!g_aur.ntarget) return;
  /* each method's reads and calls, and each file's top level's */
  g_aur.ntop = g->nfile;
  g_aur.top = sp_xcalloc((size_t)g->nfile + 1, sizeof *g_aur.top);
  g_aur.ro = sp_xcalloc((size_t)g_aur.ntarget + 1, sizeof *g_aur.ro);
  for (int f = 0; f < g->nfile; f++) {
    SpGraphFile *r = g->gf[f];
    if (!r || !r->read || !r->src.root) continue;
    g_parser = &r->src.parser;
    sp_au_known_paths(g, r);
    SpAuWalk w = { &g_aur.top[f], -1, NULL, 0, 0, 0, 0, AU_OWN_ANY, NULL };
    pm_visit_node(r->src.root, sp_au_reach_visit, &w);
  }
  sp_au_index();
  for (int f = 0; f < g->nfile; f++) {
    SpGraphFile *r = g->gf[f];
    int cands = 0;
    for (int i = 0; r && i < r->nsite; i++) cands |= r->site[i].au_place;
    if (!cands) continue;
    g_parser = &r->src.parser;
    sp_au_known_paths(g, r);
    const pm_node_t *root = r->src.root;
    const pm_statements_node_t *prog = PM_NODE_TYPE_P(root, PM_PROGRAM_NODE) ? ((const pm_program_node_t *)root)->statements : NULL;
    /* (a `return` of the file's own may end the file before a later place: its loads stay at the calls) */
    const uint8_t *ret = NULL;
    pm_visit_node(root, sp_first_return_visit, &ret);
    /* the candidates whose load stays at the call, first: such a load counts for the others' statements */
    for (int i = 0; i < r->nsite; i++) {
      SpGraphSite *st = &r->site[i];
      if (!st->au_place) continue;
      if (!prog || st->au_depth < 1 || st->au_stack[0] != root || ret) { st->au_place = 0; continue; }
      const pm_node_t *stmt = st->call;
      int k = st->au_depth - 1;
      for (; k >= 1 && PM_NODE_TYPE(st->au_stack[k]) != PM_STATEMENTS_NODE; k--) stmt = st->au_stack[k];
      if (stmt != st->call && sp_au_stmt_reaches(g, sp_au_reach_of(g, sp_au_target_of(st)), f, stmt, st->call, st->au_stack, k)) st->au_place = 0;
    }
    int first = g_aur.nplace;
    for (int i = 0; i < r->nsite; i++) {
      SpGraphSite *st = &r->site[i];
      const pm_statements_node_t *list = NULL; int before = 0, cond = 0;
      if (!st->au_place) continue;
      if (!sp_au_place_of(g, f, st, prog, &list, &before, &cond)) { st->au_place = 0; continue; }
      st->au_place = cond ? 2 : 1;
      SP_VEC_ENSURE(g_aur.place, g_aur.cplace, g_aur.nplace + 1, 8);
      g_aur.place[g_aur.nplace++] = (SpAuPlace){ list, before, f, i };
    }
    /* a load whose file's top level reaches a name registered before it and
       loaded after it: that name's load moves ahead of it, under its flag where its call stands under a condition
       (of two that reach each other, the one sp_au_place_cycles ranks first) */
    int nsw = g_aur.nplace - first, *swsite = sp_xmalloc(sizeof(int) * (size_t)(nsw + 1)), *swrank = sp_xmalloc(sizeof(int) * (size_t)(nsw + 1));
    unsigned char *cyc = NULL;
    for (int q = 0; q < nsw; q++) swsite[q] = g_aur.place[first + q].site;
    for (int moved = 1, round = 0; moved && round < 64 + nsw; round++) {   /* (a load moves once, but for those under a condition) */
      moved = 0;
      for (int q = first; q < g_aur.nplace; q++) {
        SpAuPlace *pq = &g_aur.place[q];
        const SpLoadEdge *eq = &g->edge[r->site[pq->site].edge];
        if (eq->how != SP_LOAD_FILE) continue;
        long posq = sp_au_place_pos(pq, &r->src.parser);
        for (int x = first; x < g_aur.nplace; x++) {
          SpAuPlace *px = &g_aur.place[x];
          SpGraphSite *sx = &r->site[px->site];
          long posx = sp_au_place_pos(px, &r->src.parser);
          if (x == q || posx < posq || (posx == posq && x < q)) continue;
          if (g->edge[sx->edge].how == SP_LOAD_FILE && g->edge[sx->edge].to == eq->to) continue;   /* (the file itself) */
          if ((long)(sx->call->location.start - r->src.parser.start) * 2 >= posq) continue;   /* (not registered by then) */
          if (!sp_au_file_reaches(g, sp_au_reach_of(g, sp_au_target_of(sx)), eq->to)) continue;
          if (!cyc) cyc = sp_au_place_cycles(g, r, swsite, nsw, swrank);
          int a = 0, b = 0;
          while (swsite[a] != pq->site) a++;
          while (swsite[b] != px->site) b++;
          if (cyc[a * nsw + b] && swrank[b] > swrank[a]) continue;
          /* (x > q here, or it stood later: it goes just ahead of q) */
          SpAuPlace mv = { NULL, 0, px->file, px->site };
          sp_au_place_ahead(root, sx->call, pq, &mv);
          if (x > q) { memmove(&g_aur.place[q + 1], &g_aur.place[q], sizeof mv * (size_t)(x - q)); g_aur.place[q] = mv; }
          else { memmove(&g_aur.place[x], &g_aur.place[x + 1], sizeof mv * (size_t)(q - 1 - x)); g_aur.place[q - 1] = mv; }
          moved = 1;
          break;
        }
        if (moved) break;
      }
    }
    free(swsite); free(swrank); free(cyc);
    for (int q = first; q < g_aur.nplace; q++) {
      SpGraphSite *st = &r->site[g_aur.place[q].site];
      st->deferred = st->au_place == 2;
      if (st->au_place == 2) st->au_flag = ++g_aur.nflag;
    }
    /* the file's sites in the order they run: a placed load where it stands
       now. Its edge is a top-level statement's when it stands in the
       program's list with no flag; the statements are numbered apart
       (2s + 1) so that a load before statement s has a number of its own. */
    int n = r->nsite;
    long *pos = sp_xmalloc(sizeof(long) * (size_t)n);
    int *rank = sp_xmalloc(sizeof(int) * (size_t)n), *ord = sp_xmalloc(sizeof(int) * (size_t)n), *inv = sp_xmalloc(sizeof(int) * (size_t)n);
    for (int i = 0; i < n; i++) {
      SpGraphSite *st = &r->site[i];
      SpLoadEdge *e = &g->edge[st->edge];
      pos[i] = (long)(st->call->location.start - r->src.parser.start) * 2 + 1;
      rank[i] = 0;
      if (e->stmt >= 0) e->stmt = e->stmt * 2 + 1;
      r->stmt_x2 = 1;
      for (int q = first; q < g_aur.nplace; q++) {
        const SpAuPlace *pl = &g_aur.place[q];
        if (pl->site != i) continue;
        pos[i] = sp_au_place_pos(pl, &r->src.parser);
        rank[i] = q;
        if (pl->list == prog) { e->stmt = pl->before * 2; e->top = st->au_place == 1; }
        else e->top = 0;
      }
      ord[i] = i;
    }
    for (int i = 1; i < n; i++) {
      int v = ord[i], j = i;
      for (; j > 0 && (pos[ord[j - 1]] > pos[v] || (pos[ord[j - 1]] == pos[v] && rank[ord[j - 1]] > rank[v])); j--) ord[j] = ord[j - 1];
      ord[j] = v;
    }
    SpGraphSite *sorted = sp_xmalloc(sizeof *sorted * (size_t)(n + 1));
    for (int i = 0; i < n; i++) { sorted[i] = r->site[ord[i]]; inv[ord[i]] = i; }
    memcpy(r->site, sorted, sizeof *sorted * (size_t)n);
    for (int q = first; q < g_aur.nplace; q++) g_aur.place[q].site = inv[g_aur.place[q].site];
    free(sorted); free(pos); free(rank); free(ord); free(inv);
    sp_au_stmts_free();
  }
  for (int t = 0; t < g_aur.ntarget; t++) { free(g_aur.ro[t].reach); free(g_aur.ro[t].sym); free(g_aur.ro[t].file); }
  for (int m = 0; m < g_aur.nmeth; m++) sp_au_body_free(&g_aur.meth[m]);
  for (int f = 0; f < g_aur.ntop; f++) sp_au_body_free(&g_aur.top[f]);
  for (int k = 0; k < g_aur.ncls; k++) free(g_aur.cls[k].in);
  free(g_aur.known);
  g_aur.known = NULL;
  free(g_aur.cls); free(g_aur.mix); free(g_aur.head); free(g_aur.next); free(g_aur.hook);
  g_aur.cls = NULL; g_aur.mix = NULL; g_aur.head = g_aur.next = g_aur.hook = NULL;
  g_aur.ncls = g_aur.nmix = g_aur.cmix = g_aur.nhead = g_aur.nhook = 0;
  free(g_aur.ro); free(g_aur.meth); free(g_aur.top);
  g_aur.ro = NULL; g_aur.meth = NULL; g_aur.top = NULL; g_aur.nmeth = g_aur.cmeth = g_aur.ntop = 0;
  g_parser = saved;
}
static void sp_au_place_reset(void) {
  free(g_aur.target); free(g_aur.target_owner); free(g_aur.owner); free(g_aur.place);
  memset(&g_aur, 0, sizeof g_aur);
}

/* The load placed at g_aur.place[q], a statement of list node `list_id`:
   the LoadNode, or under the registration's flag `if $flag; require; end`. */
/* ...and the module it registers the name on, by its last name ("Object" on main), where it is known */
static void sp_au_emit_owner(int lid, const SpGraphSite *st) {
  if (st->au_self.kind == AU_SELF_MAIN) emit_str(lid, "au_owner", "Object");
  else if ((st->au_self.kind == AU_SELF_MOD || st->au_self.kind == AU_SELF_CONST) && st->au_self.name) emit_str(lid, "au_owner", st->au_self.name);
}
static int sp_flatten_placed(int q, int list_id) {
  SpGraphSite *st = &g_flat_sites.r->site[g_aur.place[q].site];
  pm_call_node_t *n = (pm_call_node_t *)st->call;
  int lid = node_counter++, ids[4], nids = 0, top = lid;
  long long bi = nt_int(out_nt, list_id, "node_bi", -1);
  int line = (int)pm_newline_list_line(&g_parser->newline_list, st->call->location.start, g_parser->start_line);
  ids[nids++] = lid;
  sp_flatten_load(lid, n, 1);
  sp_au_emit_owner(lid, st);
  if (st->au_place == 2) {
    char flag[48];
    int iid = node_counter++, gid = node_counter++, sid = node_counter++;
    int *body = malloc(sizeof(int));
    if (!body) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    snprintf(flag, sizeof flag, "$__spinel_autoload_%d", st->au_flag);
    nt_put_kind(out_nt, iid, NK_IfNode);
    nt_put_kind(out_nt, gid, NK_GlobalVariableReadNode);
    emit_str(gid, "name", flag);
    nt_put_kind(out_nt, sid, NK_StatementsNode);
    body[0] = lid;
    nt_put_arr(out_nt, sid, "body", body, 1);
    nt_put_ref(out_nt, iid, "predicate", gid);
    nt_put_ref(out_nt, iid, "statements", sid);
    nt_put_ref(out_nt, iid, "subsequent", -1);
    ids[nids++] = iid; ids[nids++] = gid; ids[nids++] = sid;
    top = iid;
  }
  for (int k = 0; k < nids; k++) {
    emit_int(ids[k], "node_line", line);
    emit_int(ids[k], "node_file", g_flat_file);
    emit_int(ids[k], "node_col", 0);
    if (bi >= 0) emit_int(ids[k], "node_bi", bi);
  }
  return top;
}
/* Statement list `node` as node id's body with the loads placed in it; 0 when none is. */
static int sp_flatten_statements_placed(int id, const pm_node_t *node) {
  const pm_statements_node_t *sn = (const pm_statements_node_t *)node;
  int n = 0, c = 0;
  if (!g_flat_sites.r) return 0;
  for (int q = 0; q < g_aur.nplace; q++) n += g_aur.place[q].list == sn;
  if (!n) return 0;
  int *ids = malloc(sizeof(int) * (sn->body.size + (size_t)n));
  if (!ids) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (size_t i = 0; i <= sn->body.size; i++) {
    for (int q = 0; q < g_aur.nplace; q++)
      if (g_aur.place[q].list == sn && g_aur.place[q].before == (int)i) ids[c++] = sp_flatten_placed(q, id);
    if (i < sn->body.size) ids[c++] = flatten(sn->body.nodes[i]);
  }
  nt_put_arr(out_nt, id, "body", ids, c);
  return 1;
}

/* `autoload?(name)` on self or a constant, where the program names no
   method autoload? of its own: every autoload has loaded its file where it
   ran, so none is pending and the answer is nil, `(receiver; name; nil)`. */
static int sp_flatten_autoload_query(int id, pm_call_node_t *n) {
  static const char *const stamps[] = { "node_line", "node_file", "node_col", "node_src_file", "node_bi" };
  size_t argc = n->arguments ? n->arguments->arguments.size : 0;
  if (g_flat_builtin || !g_flat_sites.g || g_au.query_named || n->block || argc < 1 || argc > 2) return 0;
  if (n->receiver && PM_NODE_TYPE(n->receiver) != PM_SELF_NODE && !sp_au_is_const(n->receiver)) return 0;
  for (size_t i = 0; i < argc; i++) {
    pm_node_type_t t = PM_NODE_TYPE(n->arguments->arguments.nodes[i]);
    if (t == PM_SPLAT_NODE || t == PM_KEYWORD_HASH_NODE || t == PM_BLOCK_ARGUMENT_NODE) return 0;
  }
  int sid = node_counter++, nid, cnt = 0;
  int *body = malloc(sizeof(int) * 4);
  if (!body) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  if (n->receiver && PM_NODE_TYPE(n->receiver) != PM_SELF_NODE) body[cnt++] = flatten(n->receiver);
  for (size_t i = 0; i < argc; i++) {
    pm_node_type_t t = PM_NODE_TYPE(n->arguments->arguments.nodes[i]);
    if (t != PM_SYMBOL_NODE && t != PM_STRING_NODE && t != PM_TRUE_NODE && t != PM_FALSE_NODE) body[cnt++] = flatten(n->arguments->arguments.nodes[i]);
  }
  body[cnt++] = nid = node_counter++;
  nt_put_kind(out_nt, id, NK_ParenthesesNode);
  nt_put_kind(out_nt, sid, NK_StatementsNode);
  nt_put_kind(out_nt, nid, NK_NilNode);
  for (size_t k = 0; k < sizeof stamps / sizeof *stamps; k++) {
    long long v = nt_int(out_nt, id, stamps[k], -1);
    if (v < 0) continue;
    emit_int(sid, stamps[k], v); emit_int(nid, stamps[k], v);
  }
  nt_put_arr(out_nt, sid, "body", body, cnt);
  nt_put_ref(out_nt, id, "body", sid);
  return 1;
}

/* An autoload call flattened at `id`: 0 when it stays a CallNode, else 1
   with *lid the node its LoadNode is to be. */
static int sp_flatten_autoload(int id, pm_call_node_t *n, int *lidp) {
  pm_node_t *node = (pm_node_t *)n;
  int lid = id;
  if (!sp_load_call(n)) {
    for (int i = 0; i < g_au.ncall; i++)
      if (g_au.call[i].call == node && g_au.call[i].out >= AU_OUT_AMBIG)
        emit_int(id, "autoload_refuse", g_au.call[i].out == AU_OUT_AMBIG ? 1 : 2);
    return 0;
  }
  {
    /* a call of the program's own autoload stays a call, and one the trees
       do not settle is refused (sp_autoload_settle); a registration is a
       require of its path where it stands, which answers nil: with a
       receiver or a name that runs code, `(receiver; name; require path;
       nil)`, and at a file's top level, where no one reads its value, the
       LoadNode alone */
    SpGraphFile *r = g_flat_sites.r;
    SpGraphSite *st = NULL;
    for (int i = 0; r && i < r->nsite && !st; i++) if (r->site[i].call == node) st = &r->site[i];
    if (!st) return 0;   /* (a text read with no graph: the call stays one) */
    if (st->is_autoload) {
      st->taken++;
      g_flat_sites.g->edge[st->edge].node = id;
      if (st->au_out >= AU_OUT_AMBIG) emit_int(id, "autoload_refuse", st->au_out == AU_OUT_AMBIG ? 1 : 2);
      if (st->au_out == AU_OUT_CALL) emit_int(id, "autoload_own", 1);
      return 0;
    }
    if (st->au_place || !st->au_bare) {
      static const char *const stamps[] = { "node_line", "node_file", "node_col", "node_src_file", "node_bi" };
      const pm_node_t *nm = n->arguments->arguments.nodes[0];
      int sid = node_counter++, nid, cnt = 0;
      int *body = malloc(sizeof(int) * 4);
      if (!body) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
      if (n->receiver && PM_NODE_TYPE(n->receiver) != PM_SELF_NODE) body[cnt++] = flatten(n->receiver);
      if (PM_NODE_TYPE(nm) != PM_SYMBOL_NODE && PM_NODE_TYPE(nm) != PM_STRING_NODE) body[cnt++] = flatten(nm);
      /* a load placed later (sp_au_place_sites) leaves the call's own effects here: under a condition, the flag it reads */
      if (!st->au_place) body[cnt++] = lid = node_counter++;
      else if (st->au_place == 2) {
        char flag[48];
        int wid = body[cnt++] = node_counter++, tid = node_counter++;
        snprintf(flag, sizeof flag, "$__spinel_autoload_%d", st->au_flag);
        nt_put_kind(out_nt, wid, NK_GlobalVariableWriteNode);
        emit_str(wid, "name", flag);
        emit_int(wid, "autoload", 1);   /* (for a body the compiler does not run: prog_refuse_loads) */
        nt_put_kind(out_nt, tid, NK_TrueNode);
        nt_put_ref(out_nt, wid, "value", tid);
        for (size_t k = 0; k < sizeof stamps / sizeof *stamps; k++) {
          long long v = nt_int(out_nt, id, stamps[k], -1);
          if (v >= 0) { emit_int(wid, stamps[k], v); emit_int(tid, stamps[k], v); }
        }
      }
      body[cnt++] = nid = node_counter++;
      nt_put_kind(out_nt, id, NK_ParenthesesNode);
      nt_put_kind(out_nt, sid, NK_StatementsNode);
      nt_put_kind(out_nt, nid, NK_NilNode);
      for (size_t k = 0; k < sizeof stamps / sizeof *stamps; k++) {
        long long v = nt_int(out_nt, id, stamps[k], -1);
        if (v < 0) continue;
        emit_int(sid, stamps[k], v); emit_int(nid, stamps[k], v);
        if (lid != id) emit_int(lid, stamps[k], v);
      }
      nt_put_arr(out_nt, sid, "body", body, cnt);
      nt_put_ref(out_nt, id, "body", sid);
      if (st->au_place) return 2;   /* (its LoadNode is the list's: sp_flatten_placed_loads) */
    }
    sp_au_emit_owner(lid, st);
  }
  *lidp = lid;
  return 1;
}

/* Each autoload call's outcome, once every file is read: a registration
   loads its file where it stands (its edge is a require's), a call of the
   program's own method loads none. */
static void sp_autoload_settle(SpLoadGraph *g) {
  for (int f = 0; f < g->nfile; f++) {
    SpGraphFile *r = g->gf[f];
    for (int i = 0; r && i < r->nsite; i++) {
      SpGraphSite *st = &r->site[i];
      if (!st->au) continue;
      SpLoadEdge *e = &g->edge[st->edge];
      int out = sp_au_outcome(&st->au_self);
      /* a wrapper computes the path it registers: the call's own is taken where it names one file */
      if (out == AU_OUT_WRAP && (e->how == SP_LOAD_SET || e->how == SP_LOAD_NONE)) out = AU_OUT_NOPATH;
      st->au_out = (unsigned char)out;
      st->is_autoload = out >= AU_OUT_CALL;
      if (st->is_autoload) e->top = 0;
    }
  }
  for (int i = 0; i < g_au.ncall; i++) {
    int out = sp_au_outcome(&g_au.call[i].self);
    g_au.call[i].out = out == AU_OUT_WRAP ? AU_OUT_NOPATH : out;
  }
  sp_au_place_sites(g);
}

/* Program-level boot-gating facts recorded during sp_parse_graph so
   sp_splice_lazy_boot applies the exact same boot guards without re-scanning. */
static struct { int w_ruby, x_orig_msg, dyn; } sp_boot_prog;

static NodeTable *sp_parse_graph(const char *source_file, const char *argv0) {
  SpLoadGraph g;
  memset(&g, 0, sizeof g);
  sp_file_table_reset();
  sp_feature_reset();
  sp_defer_paths_reset();
  sp_other_encoding = 0;
  sp_gem_own = 0;
  sp_load_once_reset();
  sp_inline_rbs_failed = 0;
  sp_parse_reported = 0;
  g_require_unread = 0;
  sp_has_non_boot_feature = 0;
  sp_has_fileless_feature = 0;
  sp_lib_dir(argv0, g.lib_dir, sizeof g.lib_dir);
  sp_graph_builtin_names(g.lib_dir);
  out_nt = nt_new_table();
  node_counter = 0;
  sp_au_reset();
  sp_au_place_reset();
  sp_req_wrap_reset();
  sp_load_file(&g, source_file);
  g.niroots = sp_feature_roots_n;
  g.iroots = malloc(sizeof *g.iroots * (size_t)(g.niroots + 1));
  if (!g.iroots) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  for (int i = 0; i < g.niroots; i++)
    if (!(g.iroots[i] = strdup(sp_feature_roots[i]))) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
  SpNames facts = { NULL, 0, 0, 0 };
  int ok = 1;
  /* every file of the program read first, the libraries CRuby has at boot
     among them, then each flattened: what a pass over the whole program
     asks of the trees is known before any file becomes nodes */
  for (int read_to = 0; ok; ) {
    while (read_to < g.nfile && ok) ok = sp_graph_read(&g, read_to++, source_file, &facts);
    if (!ok || (!g.pre_tightened && !g_rw.fresh && !sp_graph_const_order(&g) && !sp_load_once_next(&g))) break;
    int wrap = g_rw.fresh;   /* (a method that hands a path to a require: its callers' files) */
    g.pre_tightened = g_rw.fresh = 0;
    for (int f = 0; f < read_to; f++)
      if (g.gf[f]->had_pre_fold || (wrap && !(*sp_load_flags(&g, f) & SP_FILE_BUILTIN)))
        sp_graph_scan_sites(&g, f, f ? g.file[f] : source_file, &facts, &g.pre_inherit);
  }
  sp_roots_set(&g, NULL, 0);   /* (the libraries CRuby has at boot are found as the program starts) */
  if (ok) ok = sp_graph_boot(&g, source_file, &facts);
  if (ok && (g.pre_tightened || g_rw.fresh)) {
    for (int read_to = g.nfile; ok; ) {
      int wrap = g_rw.fresh;
      g.pre_tightened = g_rw.fresh = 0;
      for (int f = 0; f < read_to; f++)
        if (g.gf[f]->had_pre_fold || (wrap && !(*sp_load_flags(&g, f) & SP_FILE_BUILTIN)))
          sp_graph_scan_sites(&g, f, f ? g.file[f] : source_file, &facts, &g.pre_inherit);
      while (read_to < g.nfile && ok) ok = sp_graph_read(&g, read_to++, source_file, &facts);
      if (!g.pre_tightened && !g_rw.fresh && !(ok && sp_load_once_next(&g))) break;
    }
  }
  sp_boot_prog.w_ruby = sp_names_has(&facts, "w:Ruby");
  sp_boot_prog.x_orig_msg = sp_names_has(&facts, "x:original_message");
  sp_boot_prog.dyn = sp_names_has(&facts, "dyn");
  sp_names_free(&facts);
  if (ok) sp_autoload_settle(&g);
  if (ok) sp_load_once_settle(&g);
  if (ok) sp_load_order_build(&g);
  /* inline RBS resolves a type name against every declaration of the
     program, as RBS does, whichever file declares it: each file's classes
     and modules are known before any file's annotations are read */
  int rbs = 0;
  for (int f = 0; f < g.nfile && ok && !rbs; f++)
    rbs = !(*sp_load_flags(&g, f) & SP_FILE_BUILTIN) && sp_inline_rbs_any(&g.gf[f]->src.parser);
  for (int f = 0; f < g.nfile && ok && rbs; f++) {
    sp_inline_rbs_declare(&g.gf[f]->src.parser, g.gf[f]->src.root,
                          (*sp_load_flags(&g, f) & SP_FILE_BUILTIN) != 0);
  }
  sp_gvar_alias_reset();
  for (int f = 0; f < g.nfile && ok; f++) {
    SpGraphFile *r = sp_graph_rec(&g, f);
    if (r->has_gvar_alias)
      sp_gvar_alias_collect(&r->src.parser, r->src.root, g.has_pre_inherit ? &g.pre_inherit : (r->has_pre ? &r->pre : NULL));
  }
  /* Pre-seed sp_file_table[0..g.nfile-1] in lockstep with g.file[] before
     flattening so `#<SPINEL_SOURCE>` display-only entries always land at
     ids >= g.nfile and node_src_file == graph file id f. */
  for (int f = 0; f < g.nfile && ok; f++) {
    SpGraphFile *r = g.gf[f];
    sp_new_file(f ? (r->src.shown ? r->src.shown : g.file[f]) : source_file,
                f ? sp_load_tier(&g, f) : SP_LIB_NONE);
  }
  for (int f = 0; f < g.nfile && ok; f++) ok = sp_graph_flatten(&g, f, source_file);
  for (int b = 0; b < g.nboot && ok; b++) sp_graph_boot_node(&g, g.boot[b], b);
  if (ok) sp_pre_emit_cli_defines(out_nt->root_id, g.nboot);
  if (ok) {
    sp_load_order_export(&g);
    sp_graph_propagate_boot(&g);
    sp_has_non_boot_feature = sp_has_fileless_feature = g.has_native_or_core;
    for (int f = 1; f < g.nfile && !sp_has_non_boot_feature; f++)
      if (!(*sp_load_flags(&g, f) & (SP_FILE_BOOT | SP_FILE_BUILTIN)))
        sp_has_non_boot_feature = 1;
  }
  NodeTable *nt = out_nt;
  out_nt = NULL;
  if (!ok) {   /* a file that could not be read or parsed, reported above */
    nt_free(nt);
    nt = NULL;
    sp_parse_reported = 1;
  }
  else {
    nt_put_source_file(nt, source_file);
    nt->other_encoding = sp_other_encoding;
    for (int i = 0; i < sp_file_count; i++) nt_put_file(nt, i, sp_file_table[i]);
    sp_defer_paths_mark(nt);
    sp_file_tiers_mark(nt);
    nt->file_roots = calloc((size_t)g.nfile, sizeof(int));
    if (!nt->file_roots) { fprintf(stderr, "spinel_parse: out of memory\n"); exit(1); }
    nt->nfile_roots = g.nfile;
    for (int f = 0; f < g.nfile; f++) nt->file_roots[f] = g.gf[f]->root;
    if (g_dump_load_graph) { sp_load_graph_dump(&g); sp_load_order_dump(&g); }
  }
  sp_roots_set(&g, NULL, 0);
  sp_load_graph_free(&g);
  sp_load_once_reset();   /* (a call parsed later may stand where one of the graph's stood) */
  sp_au_reset();
  sp_au_place_reset();
  return nt;
}

SpCliOpts g_opt;

/* In-process entry for the single-binary C compiler: parse `source_file`
   into a node table (the caller frees it with nt_free), or NULL on error.
   `argv0` locates the stdlib for plain requires. */
NodeTable *sp_parse_file(const char *source_file, const char *argv0) {
  g_emit_end = (g_opt_emit_types || g_opt_warn_widen || g_opt_warn_boxed_builtin || g_opt_warn_conditional_def) ? 1 : 0;
  /* `--strict-require` is the flag spelling of SPINEL_STRICT_REQUIRE. An env
     assignment cannot ride inside a flag string, and `spin flags` has to hand
     a caller's Makefile the same gate `spin build` compiles under. */
  g_strict_require = (g_strict_require_cli || getenv("SPINEL_STRICT_REQUIRE")) ? 1 : 0;
  return sp_parse_graph(source_file, argv0);
}

static int sp_nt_has_file_path(const NodeTable *nt, const char *canon) {
  if (!nt || !canon) return 0;
  int nr = nt_nroots(nt);
  for (int f = 0; f < nr; f++) {
    const char *fp = nt_str(nt, nt_root(nt, f), "file_path");
    if (fp && strcmp(fp, canon) == 0) return 1;
  }
  return 0;
}

/* Splice `builtins/enumerator_lazy.rb` (and any unloaded `builtins/*.rb` it
   references) directly into an already-parsed `NodeTable`, so `lazy_retry`
   does not re-read or re-parse the user's program. Builtin boot libraries
   under `builtins/` contain no `require`/`autoload` sites and need no package
   add-ons. Returns 1 on success, -1 if a selected boot library resolves to a
   non-builtin `-I` override (caller should fall back to `sp_parse_file` so
   load sites and graph resolution run in full), or 0 on I/O or parse error. */
int sp_splice_lazy_boot(NodeTable *nt, const char *argv0) {
  if (!nt || !g_lazy_values || getenv("SPINEL_NO_BUILTINS") != NULL) return 1;
  if (sp_feature_required("builtins/enumerator_lazy")) return 1;
  char lib_dir[1024];
  sp_lib_dir(argv0, lib_dir, sizeof lib_dir);
  SpBootLib *libs = NULL;
  int nlib = 0, cap = 0;
  sp_boot_collect_builtins(lib_dir, &libs, &nlib, &cap, NULL);
  if (!nlib) { free(libs); return 1; }
  SpSrcFile *srcs = sp_xcalloc((size_t)nlib, sizeof *srcs);
  char **texts = sp_xcalloc((size_t)nlib, sizeof *texts);
  char **canons = sp_xcalloc((size_t)nlib, sizeof *canons);
  for (int i = 0; i < nlib; i++) {
    canons[i] = sp_canonical_path(libs[i].path);
    libs[i].loaded = (sp_feature_required(libs[i].lib) || sp_nt_has_file_path(nt, canons[i])) ? 1 : 0;
  }
  int *order = sp_xmalloc(sizeof(int) * (size_t)nlib);
  SpNames facts = { NULL, 0, 0, 0 };
  int added = 0, ok = 1, fallback = 0;
  for (int changed = 1; changed && ok && !fallback; ) {
    changed = 0;
    int dyn = sp_boot_prog.dyn || sp_names_has(&facts, "dyn");
    for (int i = 0; i < nlib && ok && !fallback; i++) {
      SpBootLib *b = &libs[i];
      if (b->loaded) continue;
      if (!strcmp(b->lib, "builtins/enumerator_lazy") ? 0 : !sp_boot_lib_named(&facts, b, dyn)) continue;
      if ((sp_boot_prog.w_ruby || sp_names_has(&facts, "w:Ruby")) && !strcmp(b->lib, "builtins/ruby_module")) continue;
      if ((sp_boot_prog.x_orig_msg || sp_names_has(&facts, "x:original_message")) && !strcmp(b->lib, "builtins/did_you_mean")) continue;
      if ((!strcmp(b->lib, "builtins/socket_ancillary_data") || !strcmp(b->lib, "builtins/socket_open") ||
           !strcmp(b->lib, "builtins/socket_server")) && !sp_feature_required("socket")) continue;
      /* A `-I` feature-root override may contain `require`/`require_relative`,
         `autoload`, or inline RBS that require full graph loading. */
      if (b->tier != SP_LIB_BUILTIN) {
        fallback = 1;
        break;
      }
      size_t tlen = 0;
      char *text = sp_lib_text_appended(read_file_len(b->path, &tlen), &tlen, b->path, b->tier);
      if (!text) {
        fprintf(stderr, "spinel_parse: cannot open '%s'\n", b->path);
        sp_parse_reported = 1;
        ok = 0;
        break;
      }
      texts[i] = text;
      sp_src_file_parse(&srcs[i], text, tlen, canons[i]);
      if (srcs[i].parser.error_list.size) {
        sp_report_parse_errors(&srcs[i].parser, canons[i]);
        sp_parse_reported = 1;
        ok = 0;
        break;
      }
      int saved_prog = sp_names_program_file;
      sp_names_program_file = 0;
      sp_names_of(&facts, &srcs[i].parser, srcs[i].root, NULL, NULL, NULL);
      sp_names_program_file = saved_prog;
      b->loaded = 2;
      order[added++] = i;
      changed = 1;
    }
  }
  if (ok && !fallback && added > 0) {
    int old_nroots = nt->nfile_roots ? nt->nfile_roots : 1;
    nt_insert_file_slots(nt, old_nroots, added);
    sp_insert_file_slots(old_nroots, added);
    for (int j = 0; j < added; j++) {
      int i = order[j];
      int fid = old_nroots + j;
      sp_file_table[fid] = sp_xstrdup(canons[i]);
      sp_file_tier[fid] = (unsigned char)libs[i].tier;
      sp_file_defer_force[fid] = 0;
      nt_put_file(nt, fid, canons[i]);
      nt_put_file_tier(nt, fid, libs[i].tier);
      sp_feature_mark(libs[i].lib);
    }
    int *roots = sp_xrealloc(nt->file_roots, sizeof(int) * (size_t)(old_nroots + added));
    if (!nt->file_roots) roots[0] = nt->root_id;
    nt->file_roots = roots;
    int st = nt_ref(nt, nt->root_id, "statements"), n = 0;
    const int *v = st >= 0 ? nt_arr(nt, st, "body", &n) : NULL;
    int boot_at = 0;
    while (boot_at < n && nt_kind(nt, v[boot_at]) == NK_LoadNode && nt_int(nt, v[boot_at], "boot", 0)) boot_at++;
    SpFlatCtx saved = g_flat;
    g_flat = (SpFlatCtx){
      .nt = nt,
      .next_id = nt->count,
      .source_file = nt->source_file ? nt->source_file : "",
      .emit_end = saved.emit_end,
      .builtin = 1,
      .bi_base = -1,
    };
    int disp_before = sp_file_count;
    for (int j = 0; j < added; j++) {
      int i = order[j];
      int fid = old_nroots + j;
      g_flat_file = fid;
      g_parser = &srcs[i].parser;
      g_in_pattern = 0;
      g_in_basic_object = 0;
      g_flat.top_stmts = NULL;
      g_flat.disp = NULL;
      g_flat.ndisp = 0;
      int df0 = sp_file_count;
      sp_build_disp_spans(g_parser, fid);
      for (int df = df0; df < sp_file_count; df++) nt_put_file(nt, df, sp_file_table[df]);
      size_t ssym_cap = 0;
      SpSymId *ssym_map = sp_pm_sym_push(g_parser, &ssym_cap);
      int boot_root = flatten(srcs[i].root);
      sp_pm_sym_pop(ssym_map, ssym_cap);
      free(g_flat.disp);
      g_flat.disp = NULL;
      g_flat.ndisp = 0;
      emit_int(boot_root, "load_file", fid);
      emit_str(boot_root, "file_path", canons[i]);
      char *bare = sp_bare_features_path(lib_dir, canons[i], NULL, -1);
      if (bare) emit_str(boot_root, "bare_features", bare);
      free(bare);
      nt->file_roots[fid] = boot_root;
      if (st >= 0) {
        int ld_id = sp_boot_emit_load_node(fid, libs[i].lib, boot_at++);
        emit_int(boot_root, "load_by", ld_id);
      }
    }
    if (sp_file_count > disp_before) {
      sp_defer_paths_mark(nt);
      sp_file_tiers_mark(nt);
    }
    g_flat = saved;
    nt->nfile_roots = old_nroots + added;
    nt->version++;
    nt->const_ver++;
    nt->lvw_ver++;
    nt->par_ver++;
  }
  for (int i = 0; i < nlib; i++) {
    if (texts[i]) sp_src_file_free(&srcs[i]);
    free(texts[i]);
    free(canons[i]);
    sp_names_free(&libs[i].entry);
  }
  free(order);
  free(canons);
  free(srcs);
  free(texts);
  sp_names_free(&facts);
  free(libs);
  return fallback ? -1 : ok;
}

/* Parse a Ruby snippet -- compiler-written text, or a class_eval string a
   desugar can read at compile time -- into a node table of its own, as the
   entry program is. NULL when it does not parse. All flattener state is
   saved and restored around the call via g_flat.
   With no frame the text is parsed as a file of its own: no locals around
   it, a node's line its line in the text, and NULL for text that does not
   read the same spliced into a body (sp_snippet_graftable). With a frame
   it is parsed as CRuby parses an eval's text: the frame's locals are
   Prism's scopes, so a name the frame holds reads that local; `__LINE__`
   counts from the frame's line and `__FILE__` answers its path,
   "(eval at FILE:LINE)" by default, FILE being what `__FILE__` answers at
   the site; each node's display line/file maps to the site's line and file.
   The table's source_file is the path. */
static NodeTable *sp_parse_snippet_impl(const char *src, const SnipFrame *f, int check_graftable) {
  if (!src || (f && (f->line < 1 || f->line > INT32_MAX))) return NULL;
  SpFlatCtx saved = g_flat;
  g_flat = (SpFlatCtx){
    .source_file = saved.source_file,
    .bi_base = -1,
  };
  char *path = NULL;
  pm_options_t opts;
  sp_pm_options_init(&opts, NULL);
  if (f) {
    if (f->path) path = sp_xstrdup(f->path);
    else {
      char *site = f->site_file > 0 && f->site_file < sp_file_count && sp_file_table[f->site_file]
                   ? sp_required_file_path(sp_file_table[f->site_file]) : sp_xstrdup(g_source_file);
      size_t cap = strlen(site) + 48;
      path = sp_xmalloc(cap);
      snprintf(path, cap, "(eval at %s:%lld)", site, f->site_line);
      free(site);
    }
    if (path) pm_options_filepath_set(&opts, path);
    pm_options_line_set(&opts, (int32_t)f->line);
    /* the frame's scopes, then the text's own, which Prism parses the
       text's top level in: a local the frame holds reads at depth 1 or more */
    if (f->nscopes > 0 && pm_options_scopes_init(&opts, (size_t)f->nscopes + 1))
      for (int i = 0; i <= f->nscopes; i++) {
        int n = i < f->nscopes ? f->scopes[i].n : 0;
        pm_options_scope_t *sc = &opts.scopes[i];
        if (!pm_options_scope_init(sc, (size_t)n)) continue;
        for (int j = 0; j < n; j++)
          pm_string_constant_init(&sc->locals[j], f->scopes[i].names[j], strlen(f->scopes[i].names[j]));
      }
    g_source_file = path ? path : "";
    g_flat_file = 0;
  }
  NodeTable *res = NULL;
  pm_parser_t parser;
  pm_parser_init(&parser, (const uint8_t *)src, strlen(src), &opts);
  pm_node_t *root = pm_parse(&parser);
  sp_kw_names_scan(&parser, root);
  if (parser.error_list.size == 0 && (!check_graftable || sp_snippet_graftable(&parser, root))) {
    g_parser = &parser;
    out_nt = nt_new_table(); node_counter = 0;
    for (int i = 0; f && i < f->nscopes; i++) decl_push(-1);   /* the host's scopes: no decl */
    /* a snippet (a class_eval / eval String) sees the program's aliases,
       collected when it was parsed, and adds its own */
    sp_gvar_alias_collect(&parser, root, NULL);
    size_t ssym_cap = 0;
    SpSymId *ssym_map = sp_pm_sym_push(g_parser, &ssym_cap);
    out_nt->root_id = flatten(root);
    sp_pm_sym_pop(ssym_map, ssym_cap);
    /* Display each snippet node at f->site_line + (line - parser.start_line)
       in f->site_file while keeping __LINE__ and warn at Prism's start_line. */
    if (f && f->site_line > 0) {
      long long delta = f->site_line - (long long)parser.start_line;
      for (int id = 0; id < out_nt->count; id++) {
        long long ln = nt_int(out_nt, id, "node_line", 0);
        if (ln > 0) nt_node_set_int(out_nt, id, "node_line", ln + delta);
        if (f->site_file != 0) nt_node_set_int(out_nt, id, "node_src_file", 0);
        nt_node_set_int(out_nt, id, "node_file", (long long)f->site_file);
      }
    }
    if (path) nt_put_source_file(out_nt, path);
    res = out_nt;
  }
  pm_node_destroy(&parser, root);
  pm_parser_free(&parser);
  pm_options_free(&opts);
  free(path);
  g_flat = saved;
  return res;
}
NodeTable *sp_parse_snippet(const char *src) {
  return sp_parse_snippet_impl(src, NULL, 1);
}
NodeTable *sp_parse_snippet_in(const char *src, const SnipFrame *f) {
  return sp_parse_snippet_impl(src, f, 0);
}
