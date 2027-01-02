/* load.c -- the source files of a program: parsing, require_relative,
   __FILE__ and __dir__.

   spinel splices a required file into one source at compile time. Fluxpinel
   loads it at run time, as CRuby does: the file runs once, at the first
   require, as a top-level program of its own (self is main, and its locals
   are its own).

   Each file has a prism parser of its own, and all the parsers share one
   constant pool (L.pool), so that a constant id names the same Symbol in
   any file. The pool only grows, so an id stays valid. */

#include "fluxpinel.h"
#include <dirent.h>
#include <limits.h>
#include <sys/stat.h>
#ifdef __APPLE__
#include <sys/utsname.h>
#endif

/* the bundled packages of spinel (set, json, ...), from the Makefile */
#ifndef FX_PACKAGES_DIR
#define FX_PACKAGES_DIR "packages"
#endif
#ifndef FX_BUILTINS_DIR
#define FX_BUILTINS_DIR "builtins"
#endif
#ifndef FX_LIB_DIR
#define FX_LIB_DIR "lib"
#endif

#define FX_IS(s) (!strcmp(name, (s)))

/* The libraries in the binary (make EMBED=1). The Ruby files of the three
   directories are a table of the build (tools/embed_gen.rb), under paths
   that no file system has: FX_PACKAGES_DIR, FX_BUILTINS_DIR and FX_LIB_DIR
   start with FX_EMBED_ROOT then. A path under the root is a file of the
   table and never a file of the disk, so the binary reads the same
   libraries on each machine. */
#define FX_EMBED_ROOT "/@fluxpinel/"
#ifdef FX_EMBED
#include "embed.inc"
#endif

static int fx_path_embedded(const char *path) {
#ifdef FX_EMBED
  return !strncmp(path, FX_EMBED_ROOT, sizeof FX_EMBED_ROOT - 1);
#else
  (void)path;
  return 0;
#endif
}

/* The row of path in the table, or -1. */
static int fx_embed_find(const char *path) {
#ifdef FX_EMBED
  int lo = 0, hi = fx_embed_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2, c = strcmp(path, fx_embed_files[mid].path);
    if (!c) return mid;
    if (c < 0) hi = mid - 1; else lo = mid + 1;
  }
#else
  (void)path;
#endif
  return -1;
}

static const char *fx_path_clean(const char *path);

/* A path of the table is a directory when a file of the table is below
   it. path has no "." and ".." (fx_path_clean). */
static int fx_embed_dir(const char *path) {
#ifdef FX_EMBED
  size_t n = strlen(path);
  /* the first row after path: the rows below a directory follow it */
  int lo = 0, hi = fx_embed_count;
  while (lo < hi) {
    int mid = (lo + hi) / 2;
    if (strcmp(fx_embed_files[mid].path, path) <= 0) lo = mid + 1; else hi = mid;
  }
  for (; lo < fx_embed_count && !strncmp(fx_embed_files[lo].path, path, n); lo++)
    if (fx_embed_files[lo].path[n] == '/') return 1;
#else
  (void)path;
#endif
  return 0;
}

/* The rows of the table, for a listing (Dir.glob and Dir.children,
   file.c): their count, and the path of one. The rows are in the order
   of strcmp, so the rows below a directory are next to each other. */
static int fx_embed_rows(void) {
#ifdef FX_EMBED
  return fx_embed_count;
#else
  return 0;
#endif
}

static const char *fx_embed_row(int i) {
#ifdef FX_EMBED
  return fx_embed_files[i].path;
#else
  (void)i;
  return "";
#endif
}

/* The bytes of a file of the table, for a method of File that reads a
   path (file.c): NULL when the table has no such file. The bytes are
   those of the table, and they stay. */
static const char *fx_embed_bytes(const char *path, size_t *len) {
#ifdef FX_EMBED
  int i = fx_embed_find(fx_path_clean(path));
  if (i < 0) return NULL;
  *len = fx_embed_files[i].len;
  return (const char *)fx_embed_files[i].src;
#else
  (void)path;
  (void)len;
  return NULL;
#endif
}

/* realpath(path, NULL): for a path of the libraries in the binary, the
   path with no "." and ".." when the table has it. A search asks for many
   paths that do not exist, and access finds that in one system call. */
static char *fx_real_path(const char *path) {
  if (!fx_path_embedded(path)) return access(path, F_OK) ? NULL : realpath(path, NULL);
  const char *clean = fx_path_clean(path);
  /* a directory of the table is a directory, as realpath answers for the disk */
  return (fx_embed_find(clean) >= 0 || fx_embed_dir(clean)) ? strdup(clean) : NULL;
}

#ifdef FX_RELOCATABLE
/* The tree this binary is in, when that is not FX_ROOT: the real path of
   the binary less FX_ROOT_EXE. NULL for the binary of FX_ROOT itself, and
   for a binary that is not at FX_ROOT_EXE of a tree. */
static const char *fx_moved_root(void) {
  static int done;
  static char *root;
  if (done || !fx_exe_real) return root;
  done = 1;
  const char *tail = "/" FX_ROOT_EXE;
  size_t n = strlen(fx_exe_real), k = strlen(tail);
  if (n <= k || strcmp(fx_exe_real + n - k, tail)) return NULL;
  root = strndup(fx_exe_real, n - k);
  char *built = realpath(FX_ROOT, NULL);
  if (built && !strcmp(built, root)) {
    free(root);
    root = NULL;
  }
  free(built);
  return root;
}

/* path, a path of the Makefile, as the same path under the tree of a
   binary that moved, when the file is there; else path. Answers the same
   string for the same path. */
static const char *fx_relocated(const char *path) {
  static const char *from[4], *to[4];
  for (int i = 0; i < 4 && from[i]; i++)
    if (from[i] == path) return to[i];
  const char *r = path, *root = fx_moved_root();
  size_t n = strlen(FX_ROOT);
  if (root && !strncmp(path, FX_ROOT, n) && path[n] == '/') {
    size_t len = strlen(root) + strlen(path + n) + 1;
    char *moved = malloc(len);
    struct stat st;
    snprintf(moved, len, "%s%s", root, path + n);
    if (!stat(moved, &st)) r = moved;
    else free(moved);
  }
  if (!fx_exe_real) return r;   /* (before main names the binary: not kept) */
  for (int i = 0; i < 4; i++)
    if (!from[i] || from[i] == path) {
      to[i] = r;
      from[i] = path;
      break;
    }
  return r;
}
#endif

/* The bytes of a file, or NULL when it cannot be read. */
static char *fx_read_file(const char *path, size_t *len) {
#ifdef FX_EMBED
  if (fx_path_embedded(path)) {
    /* the path as a load or Fluxpinel.load gives it can have "." and ".." */
    int i = fx_embed_find(fx_path_clean(path));
    if (i < 0) return NULL;
    char *copy = malloc(fx_embed_files[i].len + 1);
    if (!copy) return NULL;
    memcpy(copy, fx_embed_files[i].src, fx_embed_files[i].len + 1);
    *len = fx_embed_files[i].len;
    return copy;
  }
#endif
  FILE *fp = fopen(path, "rb");
  if (!fp) return NULL;
  /* a directory opens on Linux, and its ftell is 0 on some file systems:
     it read as an empty file, and load(".") ran nothing in the place of
     CRuby's LoadError */
  struct stat st;
  if (!fstat(fileno(fp), &st) && S_ISDIR(st.st_mode)) {
    fclose(fp);
    errno = EISDIR;
    return NULL;
  }
  fseek(fp, 0, SEEK_END);
  long n = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  char *buf = n >= 0 ? malloc((size_t)n + 1) : NULL;
  if (!buf || fread(buf, 1, (size_t)n, fp) != (size_t)n) {
    fclose(fp);
    free(buf);
    return NULL;
  }
  fclose(fp);
  buf[n] = 0;
  *len = (size_t)n;
  return buf;
}

/* Gives prism the locals of the scopes around the code, outermost first,
   so that it parses each of these names as a local of an outer scope.
   prism takes the last scope of the option as the top level of the code,
   so an empty scope follows them. */
static void fx_options_scopes(pm_options_t *o, const pm_constant_id_list_t *const *scopes, int n) {
  if (!n) return;
  pm_options_scopes_init(o, (size_t)n + 1);
  pm_options_scope_init((pm_options_scope_t *)pm_options_scope_get(o, (size_t)n), 0);
  for (int i = 0; i < n; i++) {
    pm_options_scope_t *sc = (pm_options_scope_t *)pm_options_scope_get(o, (size_t)i);
    pm_options_scope_init(sc, scopes[i]->size);
    for (size_t j = 0; j < scopes[i]->size; j++) {
      const pm_constant_t *c = pm_constant_pool_id_to_constant(&L.pool, scopes[i]->ids[j]);
      pm_string_constant_init(&sc->locals[j], (const char *)c->start, c->length);
    }
  }
}

/* pm_locals_hash of prism.c, which is static there */
static uint32_t fx_locals_hash(pm_constant_id_t name) {
  name = ((name >> 16) ^ name) * 0x45d9f3b;
  name = ((name >> 16) ^ name) * 0x45d9f3b;
  return (name >> 16) ^ name;
}

/* pm_parser_init adds the locals of the scopes option to the constant pool
   of the parser, which fx_parse_in then replaces with the shared pool. So
   each local gets its id in the shared pool here: the scopes hold their
   locals in the order of the option (pm_local_t.index). A table of the hash
   kind (pm_locals_write in prism.c) takes its locals again by the new ids. */
static void fx_scopes_rebind(pm_parser_t *p, const pm_constant_id_list_t *const *scopes, int n) {
  if (!n) return;
  pm_scope_t *sc = p->current_scope->previous;   /* past the empty top level */
  for (int i = n - 1; i >= 0 && sc; i--, sc = sc->previous) {
    pm_locals_t *ls = &sc->locals;
    if (ls->capacity < 9) {   /* PM_LOCALS_HASH_THRESHOLD: a plain list */
      for (uint32_t j = 0; j < ls->size; j++) ls->locals[j].name = scopes[i]->ids[ls->locals[j].index];
      continue;
    }
    pm_local_t *old = malloc(sizeof *old * ls->capacity);
    memcpy(old, ls->locals, sizeof *old * ls->capacity);
    memset(ls->locals, 0, sizeof *old * ls->capacity);
    uint32_t mask = ls->capacity - 1;
    for (uint32_t j = 0; j < ls->capacity; j++) {
      if (old[j].name == PM_CONSTANT_ID_UNSET) continue;
      pm_local_t l = old[j];
      l.name = scopes[i]->ids[l.index];
      l.hash = fx_locals_hash(l.name);
      uint32_t h = l.hash;
      while (ls->locals[h & mask].name != PM_CONSTANT_ID_UNSET) h++;
      ls->locals[h & mask] = l;
    }
    free(old);
  }
}

static void fx_side_broken(uint32_t id) {
  fprintf(stderr, "fluxpinel: internal error: node id %u is out of the side table\n", id);
  fflush(stdout);
  _exit(2);
}

/* Grows the side table to hold the node ids up to last. */
static void fx_side_grow(uint32_t last) {
  uint32_t need = (last >> FX_SIDE_BITS) + 1;
  if (need <= L.side_chunks) return;
  uint32_t cap = L.side_chunks + L.side_chunks / 4;
  if (cap < need) cap = need;
  L.side = realloc(L.side, sizeof *L.side * cap);
  if (!L.side) sp_oom_die();
  memset(L.side + L.side_chunks, 0, sizeof *L.side * (cap - L.side_chunks));
  L.side_chunks = cap;
}

/* Unused records start at zero. */
static __attribute__((noinline)) FxSide *fx_side_chunk(uint32_t i) {
  L.side[i] = calloc(FX_SIDE_CHUNK, sizeof(FxSide));
  if (!L.side[i]) sp_oom_die();
  return L.side[i];
}

/* ---- the message of a SyntaxError, as prism's formatter writes it for CRuby
   (src/errors_format.c of prism, in its plain form) ---- */

/* The bytes of the line li (from 0) of the source, with its newline when it
   has one, in *len; the end of the source for a line past the last. */
static const uint8_t *fx_source_line(const FxSource *s, int li, size_t *len) {
  const uint8_t *p = s->start;
  for (int i = 0; i < li; i++) {
    const uint8_t *nl = memchr(p, '\n', (size_t)(s->end - p));
    if (!nl) { *len = 0; return s->end; }
    p = nl + 1;
  }
  const uint8_t *nl = memchr(p, '\n', (size_t)(s->end - p));
  *len = (size_t)((nl ? nl + 1 : s->end) - p);
  return p;
}

/* The columns of the bytes [from, to) of a line: a character of several
   bytes is one column, as prism counts them. */
static int fx_cols(const uint8_t *p, size_t from, size_t to) {
  int n = 0;
  for (size_t i = from; i < to; i++) if ((p[i] & 0xC0) != 0x80) n++;
  return n;
}

typedef struct { char *s; size_t len, cap; } FxMsgBuf;
static void fx_msg_add(FxMsgBuf *b, const char *s, size_t n) {
  if (b->len + n + 1 > b->cap) {
    b->cap = (b->len + n + 1) * 2;
    b->s = realloc(b->s, b->cap);
  }
  memcpy(b->s + b->len, s, n);
  b->len += n;
  b->s[b->len] = 0;
}
static void fx_msg_append(FxMsgBuf *b, const char *s) { fx_msg_add(b, s, strlen(s)); }
static void fx_msg_repeat(FxMsgBuf *b, char c, int n) { for (int i = 0; i < n; i++) fx_msg_add(b, &c, 1); }

/* One error: its line (from 0), the byte columns of its start and of its end
   on that line (at least one column), and its place in the parse order. */
typedef struct { const pm_diagnostic_t *d; int li, cs, ce, idx; } FxRichErr;

/* The order the errors are shown in: by line and column, and the later
   recorded first among those at one place, as prism sorts them. */
static int fx_rich_err_cmp(const void *a, const void *b) {
  const FxRichErr *l = a, *r = b;
  if (l->li != r->li) return l->li < r->li ? -1 : 1;
  if (l->cs != r->cs) return l->cs < r->cs ? -1 : 1;
  if (l->idx != r->idx) return l->idx < r->idx ? 1 : -1;
  return 0;
}

/* A line of the source, after its gutter: the text with its newline, or a
   newline after a last line that has none; nothing for the empty line after
   a trailing newline, whose newline the caller adds. */
static void fx_msg_source_line(FxMsgBuf *b, const FxSource *s, int li) {
  size_t len;
  const uint8_t *p = fx_source_line(s, li, &len);
  fx_msg_add(b, (const char *)p, len);
  if (len && p[len - 1] != '\n') fx_msg_add(b, "\n", 1);
}

/* The message of a SyntaxError, as CRuby's is: the path and the line of
   the first error parsed, with "syntax error(s) found"; then the lines of
   the source: up to two of context before and after each error, a divider
   where more are left out, the lines with an error marked ">", and under
   each a caret at the error's column with a tilde for each further column
   of its span and the error's words. */
static const char *fx_syntax_error_message(const FxSource *s, const pm_parser_t *pr, const char *path) {
  int n = (int)pr->error_list.size, m = 0;
  FxRichErr *e = malloc(sizeof *e * (size_t)(n > 0 ? n : 1));
  for (const pm_diagnostic_t *d = (const pm_diagnostic_t *)pr->error_list.head; d && m < n;
       d = (const pm_diagnostic_t *)d->node.next, m++) {
    pm_line_column_t a = pm_newline_list_line_column(&pr->newline_list, d->location.start, 0);
    pm_line_column_t z = pm_newline_list_line_column(&pr->newline_list, d->location.end, 0);
    size_t len;
    const uint8_t *lp = fx_source_line(s, a.line, &len);
    size_t text = len && lp[len - 1] == '\n' ? len - 1 : len;
    int cs = (int)a.column, ce = z.line == a.line ? (int)z.column : (int)text;
    if (ce <= cs) ce = cs + 1;
    e[m] = (FxRichErr){ d, a.line, cs, ce, m };
  }
  n = m;
  FxMsgBuf b = { NULL, 0, 0 };
  int head_line = n ? e[0].li : 0;
  fx_msg_append(&b, sp_sprintf("%s:%d: syntax error%s found\n", path, head_line + pr->start_line, n > 1 ? "s" : ""));
  if (!n) { free(e); const char *r0 = sp_sprintf("%s", b.s); free(b.s); return r0; }
  qsort(e, (size_t)n, sizeof *e, fx_rich_err_cmp);
  /* the last line that is shown as context: the empty line after a
     trailing newline is not, though an error's own line always is */
  int final_line = 0;
  for (const uint8_t *p = s->start; p < s->end; p++) if (*p == '\n') final_line++;
  if (final_line > 0 && s->end > s->start && s->end[-1] == '\n') final_line--;
  int first_disp = e[0].li > 2 ? e[0].li - 2 : 0;
  int last_disp = e[n - 1].li + 2 < final_line ? e[n - 1].li + 2 : final_line;
  if (last_disp < e[n - 1].li) last_disp = e[n - 1].li;
  int width = 1;
  for (int v = last_disp + pr->start_line; v >= 10; v /= 10) width++;
  for (int v = first_disp + pr->start_line, w = 1; v >= 10; v /= 10) if (++w > width) width = w;
  int last_line = 0, window_end = 0;
  for (int idx = 0; idx < n; idx++) {
    int li = e[idx].li;
    int first_context = li > 2 ? li - 2 : 0;
    if (idx) {
      if (li > last_line && li - last_line > 3) { fx_msg_append(&b, "  "); fx_msg_repeat(&b, '~', width + 4); fx_msg_append(&b, "\n"); }
      if (last_line >= li) first_context = li;
      else if (first_context <= last_line) first_context = last_line + 1;
    }
    for (int l = first_context; l < li; l++) {
      fx_msg_append(&b, sp_sprintf("  %*d | ", width, l + pr->start_line));
      fx_msg_source_line(&b, s, l);
    }
    if (idx == window_end) {
      fx_msg_append(&b, sp_sprintf("> %*d | ", width, li + pr->start_line));
      fx_msg_source_line(&b, s, li);
      for (window_end = idx + 1; window_end < n && e[window_end].li == li; window_end++) {}
    }
    size_t len;
    const uint8_t *lp = fx_source_line(s, li, &len);
    if (lp == s->end) fx_msg_append(&b, "\n");   /* the empty line at the end has no newline of its own */
    fx_msg_append(&b, "  ");
    fx_msg_repeat(&b, ' ', width + 1);
    fx_msg_append(&b, "| ");
    fx_msg_repeat(&b, ' ', fx_cols(lp, 0, (size_t)e[idx].cs));
    fx_msg_append(&b, "^");
    fx_msg_repeat(&b, '~', fx_cols(lp, (size_t)e[idx].cs, (size_t)e[idx].ce) - 1);
    fx_msg_append(&b, " ");
    fx_msg_append(&b, e[idx].d->message);
    fx_msg_append(&b, "\n");
    last_line = li;
    int last_context = final_line;
    if (idx + 1 < n) { int next = e[idx + 1].li; last_context = next > last_line ? next - 1 : last_line; }
    for (int count = 0; count < 2 && last_line < last_context; count++) {
      ++last_line;
      fx_msg_append(&b, sp_sprintf("  %*d | ", width, last_line + pr->start_line));
      fx_msg_source_line(&b, s, last_line);
    }
  }
  free(e);
  const char *r = sp_sprintf("%s", b.s);
  free(b.s);
  return r;
}

/* The warnings of the parser for a source with no error, as CRuby gives
   them: each one goes to Warning.warn as "path:line: warning: message\n",
   so a program that defines Warning.warn gets them, and the Warning of
   Fluxpinel writes them to $stderr (lib/fluxpinel/warning.rb). prism
   tells which ones are for -w only: $VERBOSE false leaves those out, and
   $VERBOSE nil leaves all of them out. A source of Fluxpinel itself (the
   prelude) gives none. A Warning.warn that raises ends the load of the
   file, as in CRuby. */
static sp_PolyArray *fx_parse_warnings(const pm_parser_t *p, const char *path) {
  if (!p->warning_list.size || !L.object || path[0] == '<') return NULL;
  sp_RbVal verbose = fx_gvar_get("$VERBOSE");
  if (verbose.tag == SP_TAG_NIL) return NULL;
  int all = sp_poly_truthy(verbose);
  SP_GC_SAVE();
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (const pm_diagnostic_t *d = (const pm_diagnostic_t *)p->warning_list.head; d;
       d = (const pm_diagnostic_t *)d->node.next) {
    if (d->level == PM_WARNING_LEVEL_VERBOSE && !all) continue;
    int line = (int)pm_newline_list_line_column(&p->newline_list, d->location.start, p->start_line).line;
    const char *text = sp_sprintf("%s:%d: warning: %s\n", path, line, d->message);
    SP_GC_ROOT_STR(text);
    sp_PolyArray_push(a, fx_new_string((const uint8_t *)text, strlen(text)));
  }
  return a;
}

/* A Warning.warn that raises ends the load of the file, as in CRuby. */
static void fx_parse_warn(sp_PolyArray *texts) {
  SP_GC_SAVE();
  SP_GC_ROOT(texts);
  sp_RbVal warning = sp_box_nil();
  SP_GC_ROOT_RBVAL(warning);
  if (!texts->len || !fx_const_lookup(L.object, sp_sym_intern("Warning"), &warning)) return;
  for (sp_int i = 0; i < texts->len; i++) {
    sp_RbVal msg = texts->data[i];
    fx_send_v(warning, "warn", 1, &msg, NULL, 0, NULL);
    if (L.ctl != FX_CTL_NONE) return;
  }
}

/* Parses the bytes of a file into a new source, which starts at the line
   line, inside the scopes scopes (a piece of the console). Answers the
   message of the first syntax error, or NULL. */
static const char *fx_parse_in(const char *path, const char *real, char *buf, size_t len, int line,
                               const pm_constant_id_list_t *const *scopes, int nscopes, FxSource **out) {
  FxSource *s = calloc(1, sizeof *s);
  s->path = path;
  s->real = real;
  s->start = (const uint8_t *)buf;
  s->end = (const uint8_t *)buf + len;
  pm_options_t options = {0};
  pm_parser_t parser;
  pm_options_filepath_set(&options, path);
  pm_options_line_set(&options, line);
  /* The default, and --enable=frozen-string-literal: prism marks each
     plain literal frozen, as the magic comment does, in every file and
     eval */
  if (fx_frozen_literals) pm_options_frozen_string_literal_set(&options, true);
  fx_options_scopes(&options, scopes, nscopes);
  pm_parser_init(&parser, (const uint8_t *)buf, len, &options);
  /* the parser takes the shared pool, and gives it back grown */
  if (L.nsources > 0) {
    pm_constant_pool_free(&parser.constant_pool);
    parser.constant_pool = L.pool;
    fx_scopes_rebind(&parser, scopes, nscopes);
  }
  /* the nodes continue the count of the parses before, so that a node id
     selects one record of the side table. pm_parser_init sets the count
     to 0, so the start goes in after it */
  parser.node_id = L.node_ids;
  s->root = pm_parse(&parser);
  if (parser.encoding != PM_ENCODING_UTF_8_ENTRY) fx_other_encodings = sp_re_any_encoding = 1;
  /* the start depends on a field of the parser of prism: stop if a new
     prism counts in another way */
  if (s->root->node_id <= L.node_ids || s->root->node_id > parser.node_id) fx_side_broken(s->root->node_id);
  L.node_ids = parser.node_id;
  fx_side_grow(L.node_ids);
  L.pool = parser.constant_pool;
  parser.constant_pool = (pm_constant_pool_t){0};
  s->encoding = parser.encoding;
  s->start_line = parser.start_line;
  s->warned = parser.warning_list.size != 0;
  s->newline_list = parser.newline_list;
  if (L.nsources == L.sources_cap) {
    L.sources_cap = L.sources_cap ? L.sources_cap * 2 : 8;
    L.sources = realloc(L.sources, sizeof *L.sources * (size_t)L.sources_cap);
  }
  L.sources[L.nsources++] = s;
  fx_source_index(s);
  *out = s;
  /* Copy diagnostics before Warning.warn can run code or raise. */
  const char *err = parser.error_list.size ? fx_syntax_error_message(s, &parser, path) : NULL;
  sp_PolyArray *warnings = err ? NULL : fx_parse_warnings(&parser, path);
  parser.newline_list = (pm_newline_list_t){0};
  pm_parser_free(&parser);
  pm_options_free(&options);
  if (warnings) fx_parse_warn(warnings);
  return err;
}

static const char *fx_parse(const char *path, const char *real, char *buf, size_t len, FxSource **out) {
  return fx_parse_in(path, real, buf, len, 1, NULL, 0, out);
}

/* Gives the new frame top the context of the frame ctx: the lexical
   scopes, the def target, the default visibility, the method (for super)
   and its block. */
static void fx_frame_context(FxFrame *top, const FxFrame *ctx) {
  top->nest = ctx->nest;
  top->definee = ctx->definee;
  top->singleton_defs = ctx->singleton_defs;
  top->vis = ctx->vis;
  top->vis_scope = ctx->vis_scope;   /* a scope of its own (a String of instance_eval), or the caller's */
  top->method = ctx->method;
  top->entry = ctx->entry;
  top->gen = ctx->gen;
  top->block = ctx->block;
}

/* The parse of an eval, kept for the next eval of the same text: a source
   lives to the end (methods keep its nodes), so a loop of evals would keep
   one each. The key is the text, the path, the line and the names of the
   scopes around the code, which the parse reads. Not kept: code that
   defines a method or a class (a block runs again as one in a loop does),
   has a regexp literal whose object is kept by node (one with no
   interpolation, or with /o: each eval has its own), a flip-flop, BEGIN or
   END, or calls using, and a parse with a warning, which the next one
   repeats. */
typedef struct {
  FxSource *s;
  char *key;
  size_t len;
  uint64_t hash;
} FxEvalSrc;

static FxEvalSrc *fx_evals;
static size_t fx_evals_cap, fx_evals_n;

static bool fx_eval_keeps_state(const pm_node_t *n, void *data) {
  int *no = data;
  switch (PM_NODE_TYPE(n)) {
  case PM_DEF_NODE: case PM_CLASS_NODE: case PM_MODULE_NODE: case PM_SINGLETON_CLASS_NODE: case PM_FLIP_FLOP_NODE:
  case PM_PRE_EXECUTION_NODE: case PM_POST_EXECUTION_NODE: case PM_REGULAR_EXPRESSION_NODE: case PM_MATCH_LAST_LINE_NODE:
    *no = 1;
    break;
  case PM_INTERPOLATED_REGULAR_EXPRESSION_NODE:
  case PM_INTERPOLATED_MATCH_LAST_LINE_NODE:
    if (PM_NODE_FLAG_P(n, PM_REGULAR_EXPRESSION_FLAGS_ONCE)) *no = 1;
    break;
  /* Proc#ruby2_keywords flags the block of one run */
  case PM_BLOCK_NODE: case PM_LAMBDA_NODE:
    if (fx_r2k_block(n)) *no = 1;
    break;
  case PM_CALL_NODE:
    if (!strcmp(sp_sym_to_s(fx_sym(((const pm_call_node_t *)n)->name)), "using")) *no = 1;
    break;
  default:
    break;
  }
  return !*no;
}

/* The key of an eval in a buffer of its own, *len bytes */
static char *fx_eval_key(const char *src, size_t srclen, const char *path, int line,
                         const pm_constant_id_list_t *const *scopes, int n, size_t *len) {
  size_t plen = strlen(path), words = 3;
  for (int i = 0; i < n; i++) words += 1 + scopes[i]->size;
  *len = words * sizeof(uint32_t) + plen + 1 + srclen;
  char *key = malloc(*len), *at = key;
  uint32_t w[3] = { (uint32_t)line, (uint32_t)n, (uint32_t)srclen };
  memcpy(at, w, sizeof w), at += sizeof w;
  for (int i = 0; i < n; i++) {
    uint32_t size = (uint32_t)scopes[i]->size;
    memcpy(at, &size, sizeof size), at += sizeof size;
    if (size) memcpy(at, scopes[i]->ids, size * sizeof(uint32_t)), at += size * sizeof(uint32_t);
  }
  memcpy(at, path, plen + 1), at += plen + 1;
  memcpy(at, src, srclen);
  return key;
}

static uint64_t fx_eval_hash(const char *key, size_t len) {
  uint64_t h = 14695981039346656037ULL;
  for (size_t i = 0; i < len; i++) h = (h ^ (unsigned char)key[i]) * 1099511628211ULL;
  return h;
}

/* The slot of the key in a table of cap slots: its own, or an empty one */
static FxEvalSrc *fx_eval_slot(FxEvalSrc *t, size_t cap, const char *key, size_t len, uint64_t hash) {
  size_t i = hash & (cap - 1);
  while (t[i].s && (t[i].hash != hash || t[i].len != len || memcmp(t[i].key, key, len))) i = (i + 1) & (cap - 1);
  return &t[i];
}

/* Takes key over */
static void fx_eval_keep(FxSource *s, char *key, size_t len, uint64_t hash) {
  if (2 * (fx_evals_n + 1) > fx_evals_cap) {
    size_t cap = fx_evals_cap ? fx_evals_cap * 2 : 64;
    FxEvalSrc *t = calloc(cap, sizeof *t);
    for (size_t i = 0; i < fx_evals_cap; i++)
      if (fx_evals[i].s) *fx_eval_slot(t, cap, fx_evals[i].key, fx_evals[i].len, fx_evals[i].hash) = fx_evals[i];
    free(fx_evals);
    fx_evals = t;
    fx_evals_cap = cap;
  }
  *fx_eval_slot(fx_evals, fx_evals_cap, key, len, hash) = (FxEvalSrc){ s, key, len, hash };
  fx_evals_n++;
}

/* A yield in the body of a class or a module, with no def between: prism
   refuses it in a file, and leaves it to the compiler of CRuby in an eval. */
typedef struct { int in_class; const pm_node_t *at; } FxYieldScan;

/* The branches that a condition can reach, as CRuby's compiler finds them: it leaves the other one out. */
enum { FX_COND_THEN = 1, FX_COND_ELSE = 2, FX_COND_BOTH = 3 };

/* The same for a value that is computed ahead of the branch, as in parentheses: only one literal, with literals alone
   before it. nil is not one there. A String is one only when it is frozen, so it counts as none. */
static int fx_value_cond(const pm_node_t *n) {
  const pm_statements_node_t *body = NULL;
  switch (PM_NODE_TYPE(n)) {
    case PM_FALSE_NODE: return FX_COND_ELSE;
    case PM_TRUE_NODE: case PM_INTEGER_NODE: case PM_FLOAT_NODE: case PM_SYMBOL_NODE: case PM_RATIONAL_NODE:
    case PM_IMAGINARY_NODE: case PM_SOURCE_LINE_NODE: case PM_SOURCE_ENCODING_NODE: return FX_COND_THEN;
    case PM_BEGIN_NODE: {
      const pm_begin_node_t *b = (const pm_begin_node_t *)n;
      if (!b->rescue_clause && !b->else_clause && !b->ensure_clause) body = b->statements;
      break;
    }
    case PM_PARENTHESES_NODE: {
      const pm_node_t *b = ((const pm_parentheses_node_t *)n)->body;
      if (b && PM_NODE_TYPE_P(b, PM_STATEMENTS_NODE)) body = (const pm_statements_node_t *)b;
      break;
    }
    default: break;
  }
  if (!body || !body->body.size) return FX_COND_BOTH;
  for (size_t i = 0; i + 1 < body->body.size; i++)
    if (!PM_NODE_TYPE_P(body->body.nodes[i], PM_NIL_NODE) && fx_value_cond(body->body.nodes[i]) == FX_COND_BOTH) return FX_COND_BOTH;
  return fx_value_cond(body->body.nodes[body->body.size - 1]);
}

static int fx_static_cond(const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
    case PM_NIL_NODE: return FX_COND_ELSE;
    case PM_STRING_NODE: case PM_LAMBDA_NODE: return FX_COND_THEN;
    /* (both sides are compiled, whatever the left one is) */
    case PM_AND_NODE:
      return (fx_static_cond(((const pm_and_node_t *)n)->left) & FX_COND_ELSE) | fx_static_cond(((const pm_and_node_t *)n)->right);
    case PM_OR_NODE:
      return (fx_static_cond(((const pm_or_node_t *)n)->left) & FX_COND_THEN) | fx_static_cond(((const pm_or_node_t *)n)->right);
    default: return fx_value_cond(n);
  }
}

static bool fx_class_yield(const pm_node_t *n, void *data);
/* A yield in the condition itself: the body of a lambda that is one side of it is left out. */
static void fx_cond_yield(const pm_node_t *n, FxYieldScan *y) {
  if (PM_NODE_TYPE_P(n, PM_LAMBDA_NODE)) return;
  if (PM_NODE_TYPE_P(n, PM_AND_NODE)) {
    fx_cond_yield(((const pm_and_node_t *)n)->left, y);
    fx_cond_yield(((const pm_and_node_t *)n)->right, y);
  } else if (PM_NODE_TYPE_P(n, PM_OR_NODE)) {
    fx_cond_yield(((const pm_or_node_t *)n)->left, y);
    fx_cond_yield(((const pm_or_node_t *)n)->right, y);
  } else pm_visit_node(n, fx_class_yield, y);
}

static bool fx_class_yield(const pm_node_t *n, void *data) {
  FxYieldScan *y = (FxYieldScan *)data;
  if (y->at || PM_NODE_TYPE_P(n, PM_DEFINED_NODE)) return false;
  if (PM_NODE_TYPE_P(n, PM_YIELD_NODE)) {
    if (y->in_class) y->at = n;
    return true;
  }
  if (PM_NODE_TYPE_P(n, PM_IF_NODE) || PM_NODE_TYPE_P(n, PM_UNLESS_NODE)) {
    const int is_if = PM_NODE_TYPE_P(n, PM_IF_NODE);
    const pm_if_node_t *i = (const pm_if_node_t *)n;
    const pm_unless_node_t *u = (const pm_unless_node_t *)n;
    const pm_node_t *cond = is_if ? i->predicate : u->predicate;
    const int c = fx_static_cond(cond);
    const pm_node_t *then = (const pm_node_t *)(is_if ? i->statements : u->statements);
    const pm_node_t *other = is_if ? i->subsequent : (const pm_node_t *)u->else_clause;
    fx_cond_yield(cond, y);
    if (then && (c & (is_if ? FX_COND_THEN : FX_COND_ELSE))) pm_visit_node(then, fx_class_yield, y);
    if (other && (c & (is_if ? FX_COND_ELSE : FX_COND_THEN))) pm_visit_node(other, fx_class_yield, y);
    return false;
  }
  /* the superclass, the path and the object of the class are outside of it */
  const pm_node_t *outer[2] = { NULL, NULL }, *body;
  int in = 1;
  switch (PM_NODE_TYPE(n)) {
    case PM_CLASS_NODE:
      outer[0] = ((const pm_class_node_t *)n)->constant_path;
      outer[1] = ((const pm_class_node_t *)n)->superclass;
      body = ((const pm_class_node_t *)n)->body;
      break;
    case PM_MODULE_NODE:
      outer[0] = ((const pm_module_node_t *)n)->constant_path;
      body = ((const pm_module_node_t *)n)->body;
      break;
    case PM_SINGLETON_CLASS_NODE:
      outer[0] = ((const pm_singleton_class_node_t *)n)->expression;
      body = ((const pm_singleton_class_node_t *)n)->body;
      break;
    case PM_DEF_NODE:
      in = 0;
      outer[0] = ((const pm_def_node_t *)n)->receiver;
      body = NULL;
      break;
    default: return true;
  }
  for (int i = 0; i < 2; i++)
    if (outer[i]) pm_visit_node(outer[i], fx_class_yield, y);
  const int was = y->in_class;
  y->in_class = in;
  if (!in) {
    const pm_def_node_t *d = (const pm_def_node_t *)n;
    if (d->parameters) pm_visit_node((const pm_node_t *)d->parameters, fx_class_yield, y);
    body = d->body;
  }
  if (body) pm_visit_node(body, fx_class_yield, y);
  y->in_class = was;
  return false;
}

/* The SyntaxError of code from path, which SyntaxError#path answers */
static SP_NORETURN void fx_raise_syntax(const char *err, const char *path) {
  SP_GC_ROOT_STR(err);
  SP_GC_ROOT_STR(path);
  sp_exc_stage_key(sp_box_str_new(sp_str_dup(path)));
  sp_raise_cls("SyntaxError", err);
}

/* The same for a load, whose path CRuby has whole, with no "." and "..", unless it is a bare name */
static SP_NORETURN void fx_raise_load_syntax(const char *err, const char *path) {
  SP_GC_ROOT_STR(err);
  if (fx_path_abs(path) || path[0] == '~' || fx_path_explicit_rel(path)) path = sp_file_expand_path(path, NULL);
  fx_raise_syntax(err, path);
}

/* Runs the code src in a new scope under the frame under, as a block
   does: it reads and writes the locals of that frame and of the scopes
   around it, and its own new locals stay in it. self, the lexical class
   and the context are those of the frame ctx. prism gets the names of the
   frames as the scopes around the code. With kept, a new scope that has
   locals moves to the heap after the run, into *kept, so that a later run
   under it sees them (Binding#eval); with none, *kept is under, and the
   chain of the scopes does not grow. */
static int fx_eval_of_kernel;   /* the next text is the kernel's own (fx_api_eval_with_run) */
static sp_RbVal fx_eval_in(FxFrame *under, const FxFrame *ctx, const char *src, const char *path, int line,
                           FxFrame **kept) {
  const int of_kernel = fx_eval_of_kernel;   /* (an eval inside the text is its own) */
  fx_eval_of_kernel = 0;
  SP_GC_ROOT_STR(src);
  SP_GC_ROOT_STR(path);   /* (a warning of the parser can collect) */
  int n = 0;
  for (FxFrame *p = under; p; p = p->parent) n++;
  const pm_constant_id_list_t **scopes = malloc(sizeof *scopes * (size_t)n);
  int i = n;
  for (FxFrame *p = under; p; p = p->parent) scopes[--i] = p->names;
  size_t len = sp_str_byte_len(src), klen;
  char *key = fx_eval_key(src, len, path, line, scopes, n, &klen);
  const uint64_t hash = fx_eval_hash(key, klen);
  FxSource *s = fx_evals_cap ? fx_eval_slot(fx_evals, fx_evals_cap, key, klen, hash)->s : NULL;
  if (s) {
    free(scopes);
    free(key);
  } else {
    char *buf = malloc(len + 1);
    memcpy(buf, src, len);
    buf[len] = 0;
    const char *err = fx_parse_in(strdup(path), strdup(path), buf, len, line, scopes, n, &s);
    free(scopes);
    if (err) {
      free(key);
      fx_raise_syntax(err, path);
    }
    if (strstr(src, "yield")) {
      FxYieldScan y = { 0, NULL };
      pm_visit_node(s->root, fx_class_yield, &y);
      if (y.at) {
        free(key);
        /* its backtrace is the name of the source alone */
        const char *msg = sp_sprintf("%s:%d: Invalid yield", path, fx_line(y.at));
        SP_GC_ROOT_STR(msg);
        sp_PolyArray *bt = sp_PolyArray_new();
        SP_GC_ROOT(bt);
        sp_PolyArray_push(bt, sp_box_str_new(sp_str_dup(path)));
        sp_RbVal av[3] = { fx_class_box(fx_builtin("SyntaxError")), sp_box_str_new(sp_str_dup(msg)), sp_box_poly_array(bt) }, out;
        SP_GC_ROOT_RBVAL(av[1]);
        fx_exc_kernel("raise", 3, av, &out);
      }
    }
    int no = s->warned;
    if (!no) pm_visit_node(s->root, fx_eval_keeps_state, &no);
    if (no) free(key);
    else fx_eval_keep(s, key, klen, hash);
  }
  s->of_kernel = of_kernel ? 1 : 3;
  SP_GC_SAVE();
  const pm_program_node_t *prog = (const pm_program_node_t *)s->root;
  FX_FRAME(top, &prog->locals, ctx->self, ctx->cref);
  fx_frame_context(&top, ctx);
  top.parent = under;
  top.eval_top = 1;
  /* a backtrace names the frame of an eval after its method, as CRuby does */
  fx_frame_tag(&top, top.method ? FX_TR_METHOD : FX_TR_TOP, top.method, NULL, NULL, top.self.tag == SP_TAG_CLASS, 0);
  sp_RbVal v = fx_eval_stmts(&top, prog->statements);
  if (kept) {
    SP_GC_ROOT_RBVAL(v);
    *kept = prog->locals.size ? fx_frame_heap(&top) : under;
  }
  return v;
}

/* Kernel#eval(src, binding = nil, file = "(eval at FILE:LINE)", line = 1):
   the default file names the call (fx_eval_source_name). With no
   binding, the code runs under the frame of the call, with its self, its
   lexical class and the block of its method, as in CRuby. With a Binding,
   it runs under the frames of the Binding (binding.c). */
static sp_RbVal fx_eval_string(FxFrame *f, int argc, sp_RbVal *argv) {
  if (argc > 4) fx_arity_error(argc, 1, 3, 0);
  const char *src = sp_poly_arg_str_chk(argv[0]);
  const char *path = argc >= 3 && argv[2].tag != SP_TAG_NIL ? sp_poly_arg_str_chk(argv[2]) : NULL;
  int line = argc >= 4 && argv[3].tag != SP_TAG_NIL ? (int)sp_poly_arg_int_chk(argv[3]) : 1;
  if (argc >= 2 && argv[1].tag != SP_TAG_NIL) {
    if (!fx_is_binding(argv[1]))
      sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected binding)", sp_poly_class_name(argv[1])));
    return fx_binding_eval(argv[1], src, path, line);
  }
  /* a change of the default visibility inside the code stays in it, and the code starts with the caller's */
  FxFrame ctx = *f;
  ctx.vis = fx_scope_vis(f);
  ctx.vis_scope = 1;
  return fx_eval_in(f, &ctx, src, path ? path : fx_eval_source_name(f), line, NULL);
}

/* The BEGIN blocks of a top level run first, in their order, in the scope
   of the top level. The walk of the statements then passes them over
   (PM_PRE_EXECUTION_NODE). */
static void fx_run_begin_blocks(FxFrame *top, const pm_statements_node_t *stmts) {
  for (size_t i = 0; stmts && i < stmts->body.size; i++) {
    const pm_node_t *n = stmts->body.nodes[i];
    if (!PM_NODE_TYPE_P(n, PM_PRE_EXECUTION_NODE)) continue;
    const pm_pre_execution_node_t *b = (const pm_pre_execution_node_t *)n;
    if (b->statements) fx_eval_stmts(top, b->statements);
  }
}

/* Runs the top level of a source, as a program of its own. A return at
   its top level ends the file. The first main program sets
   TOPLEVEL_BINDING to its scope. */
#ifdef FX_KERNEL_SOURCES
static void fx_fill_run(const FxSource *s) {
  SP_GC_SAVE();
  const pm_program_node_t *prog = (const pm_program_node_t *)s->root;
  FX_FRAME(top, &prog->locals, L.main, L.object);
  top.vis = FX_VIS_PRIVATE;   /* a top-level def is a private method of Object */
  fx_frame_tag(&top, FX_TR_TOP, NULL, NULL, NULL, 0, 1);
  fx_eval_stmts(&top, prog->statements);
}

/* The fill of the kernel (walk.c): each source file of the kernel runs
   once in fill mode, before the main program. A file that is not there,
   or that does not parse, is left out: the methods that the table does
   not have stay undefined. With FLUXPINEL_FILLS in the environment, the
   binary prints the list of the fill and exits; `xpin build` reads it
   (lib/fluxpinel/xpin/build.rb). A line is
   KIND WRITES CLASS NAME FILE LINE, with tabs: KIND is i (an instance
   method), s (a method of the class) or n (an initialize of a class that
   the interpreter cannot make), and WRITES is 1 for a method that writes
   an ivar. */
static void fx_fill_kernel(void) {
  static int done;
  if (done) return;
  done = 1;
  for (const char *const *f = fx_kernel_sources; *f; f++) {
    size_t len;
    char *buf = fx_read_file(*f, &len);
    if (!buf) continue;
    FxSource *s;
    if (fx_parse(*f, *f, buf, len, &s)) continue;
    s->file = 1;
    const int depth = fx_fs()->depth;
    fx_fill = 1;
    FX_TRY_PUSH();
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      fx_fill_run(s);
      sp_exc_top--;
      fx_fill = 0;
    } else {
      fx_fill = 0;
      FX_TRY_LANDED(depth);
      if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
      (void)fx_caught();
      fprintf(stderr, "fluxpinel: the fill of %s stopped at an exception\n", *f);
    }
    L.ctl = FX_CTL_NONE;
  }
  if (getenv("FLUXPINEL_FILLS")) {
    for (int i = 0; i < fx_nfills; i++)
      printf("%c\t%d\t%s\t%s\t%s\t%d\n", fx_fills[i].kind, fx_fills[i].writes, fx_fills[i].cls, fx_fills[i].name,
             fx_fills[i].file, fx_fills[i].line);
    fflush(stdout);
    _exit(0);
  }
}
#endif

/* What runs before the first statement of the main program, in its frame:
   the libraries of -r (fx_run_main sets it). TOPLEVEL_BINDING is there
   before them, as in CRuby, so a library can read it. One run takes it. */
static void (*fx_before_main)(void);

static sp_RbVal fx_run_source_in(const FxSource *s, int main, sp_RbVal self, FxClass *cref);

/* The source s run under the wrap module: self is a copy of main that the
   module extends, and the module is the scope of its constants and defs. */
static sp_RbVal fx_run_wrapped(const FxSource *s, FxClass *wrap) {
  sp_RbVal wself = fx_new_object(L.object);
  SP_GC_ROOT_RBVAL(wself);
  /* (a clone of main has main's instance variables) */
  const FxObject *m = (const FxObject *)L.main.v.p;
  if (m->iv) {
    sp_PolyArray *iv = sp_PolyArray_dup(m->iv);
    sp_gc_wb(wself.v.p);
    ((FxObject *)wself.v.p)->iv = iv;
    if (m->iv_order) {
      sp_IntArray *ord = sp_IntArray_dup(m->iv_order);
      sp_gc_wb(wself.v.p);
      ((FxObject *)wself.v.p)->iv_order = ord;
    }
  }
  FxClass *sc = fx_singleton_of(wself, 1);
  sc->wrapof = wrap;
  fx_include_module(sc, wrap);
  return fx_run_source_in(s, 0, wself, wrap);
}

static sp_RbVal fx_run_source_as(const FxSource *s, int main) {
  return fx_run_source_in(s, main, L.main, L.object);
}

/* The source s with self and the cref of its top level: the main object and
   Object, or the clone of main and the module of a load with a wrap. */
static sp_RbVal fx_run_source_in(const FxSource *s, int main, sp_RbVal self, FxClass *cref) {
  static int toplevel;
#ifdef FX_KERNEL_SOURCES
  if (main) fx_fill_kernel();
#endif
  SP_GC_SAVE();
  const pm_program_node_t *prog = (const pm_program_node_t *)s->root;
  FX_FRAME(top, &prog->locals, self, cref);
  top.vis = FX_VIS_PRIVATE;   /* a top-level def is a private method of Object */
  if (cref != L.object) top.nest = fx_nest(cref, NULL);   /* a wrapped load: the wrap is the scope */
  /* a backtrace names the top level of a file that a require or a load
     runs "<top (required)>" (levels of a FX_TR_TOP entry, fx_bt_label) */
  if (!main) fx_frame_tag(&top, FX_TR_TOP, NULL, NULL, NULL, 0, 1);
  /* the main program only: a source of the API can run before it (a call
     from the top level of the kernel), and takes neither */
  if (main == FX_RUN_MAIN && !toplevel) {
    toplevel = 1;
    fx_const_set(L.object, sp_sym_intern("TOPLEVEL_BINDING"), fx_binding_new(&top, NULL, "<main>", 0));
  }
  if (main == FX_RUN_MAIN && fx_before_main) {
    void (*before)(void) = fx_before_main;
    fx_before_main = NULL;
    before();
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
  fx_run_begin_blocks(&top, prog->statements);
  sp_RbVal v = fx_eval_stmts(&top, prog->statements);
  if (L.ctl == FX_CTL_RETURN && L.ctl_target == &top) L.ctl = FX_CTL_NONE;
  return v;
}

static sp_RbVal fx_run_source(const FxSource *s) {
  return fx_run_source_as(s, 0);
}

/* Parses the main program from the source buf. A syntax error ends
   Fluxpinel, as it ends ruby. */
static FxSource *fx_parse_main(const char *path, const char *real, char *buf, size_t len) {
  FxSource *s;
  const char *err = fx_parse(path, real, buf, len, &s);
  if (err) {
    /* as ruby reports it: the path, the first line of the message with the
       class, then the lines of the source */
    const char *nl = strchr(err, '\n');
    fprintf(stderr, "%s: %.*s (SyntaxError)\n%s\n", path, (int)(nl ? nl - err : (long)strlen(err)), err, nl ? nl + 1 : "");
    exit(1);
  }
  return s;
}

/* Runs the main program. An exception that reaches its top gets the
   backtrace of its frames at the landing (fx_bt_land) and goes on, as the
   same object, to the report of the runtime, which prints the backtrace
   of the exception when sp_bt_enabled is set (as a debug build of spinel
   sets it). The report then reads as CRuby's: the frame of the raise, the
   message and the class, then the callers. */
static void fx_run_source_top(const FxSource *s, int main) {
  SP_GC_SAVE();
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    fx_run_source_as(s, main);
    sp_exc_top--;
    return;
  }
  FX_TRY_LANDED(depth);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  FxCaught c = fx_caught();
  fx_caught_obj(&c);
  sp_bt_enabled = 1;
  fx_reraise(c);
}

static void fx_run_main_source(const FxSource *s) {
  fx_run_source_top(s, 1);
}

static void fx_load_main_src(const char *path, const char *real, char *buf, size_t len) {
  fx_run_main_source(fx_parse_main(path, real, buf, len));
}

/* The directory of a path, as a new C string. The root stays: the
   directory of "C:/a.rb" is "C:/", and that of "//server/share/a.rb" is
   "//server/share", as File.dirname answers. */
static char *fx_dirname(const char *path) {
  size_t rl = fx_path_root_len(path);
  const char *slash = NULL;
  for (const char *p = path + rl; *p; p++)
    if (FX_IS_DIR_SEP(*p)) slash = p;
  if (!slash) return rl ? strndup(path, fx_path_root_shown(path, rl)) : strdup(".");
  return strndup(path, (size_t)(slash - path));
}

/* path with its "." and ".." segments taken out by their text, as
   File.expand_path does, so that "a/b/.." is "a". path can be a string
   with no root (a new sp_sprintf string, a literal, a string of libc), so
   the allocation of the answer does not collect: a collection there
   takes an unrooted path away before the copy. */
static const char *fx_path_clean(const char *path) {
  /* the segments that stay, as (start, length) pairs */
  size_t n = strlen(path), nseg = 0;
  const char *seg[n / 2 + 1];
  size_t len[n / 2 + 1];
  size_t rl = fx_path_root_len(path);   /* "/", "C:/" or "//server/share/": kept, and ".." stops there */
  for (const char *p = path + rl; *p;) {
    while (FX_IS_DIR_SEP(*p)) p++;
    const char *s = p;
    while (*p && !FX_IS_DIR_SEP(*p)) p++;
    size_t l = (size_t)(p - s);
    if (l == 0 || (l == 1 && s[0] == '.')) continue;
    if (l == 2 && s[0] == '.' && s[1] == '.') {
      int top_up = nseg > 0 && len[nseg - 1] == 2 && !strncmp(seg[nseg - 1], "..", 2);
      if (nseg > 0 && !top_up) { nseg--; continue; }
      if (rl) continue;   /* "/.." is "/" */
    }
    seg[nseg] = s;
    len[nseg++] = l;
  }
  char *out = sp_str_alloc_nogc(n + 1);
  /* the root with slashes ("C:\" as "C:/"): the segments join with "/" too.
     A root alone is as File.expand_path spells it ("//server/share"). */
  for (size_t i = 0; i < rl; i++) out[i] = FX_IS_DIR_SEP(path[i]) ? '/' : path[i];
  size_t o = nseg ? rl : fx_path_root_shown(out, rl);
  for (size_t i = 0; i < nseg; i++) {
    if (i) out[o++] = '/';
    memcpy(out + o, seg[i], len[i]);
    o += len[i];
  }
  if (o == 0) out[o++] = '.';
  out[o] = 0;
  sp_str_set_len(out, o);
  return out;
}

/* Runs the file at real (an absolute path from realpath, which the source
   keeps) once, with the text of the file extra after it when extra is not
   NULL. Answers 0, and runs nothing, for a file that is loaded already, or
   that is loading now (a require of the file from inside it). A file whose
   run raised, or that a throw (or another jump of the runtime) left, is
   not loaded, as in CRuby: the next require parses and runs it again, and
   $LOADED_FEATURES does not name it. The landing goes on with the jump
   first, as the other landings do. */
/* Whether a require of real runs nothing: the file runs now (a require of
   it from inside it), or it ran and $LOADED_FEATURES names it. A path that
   a program deletes from $LOADED_FEATURES loads again, as in CRuby. */
static int fx_feature_listed(sp_StrArray *feats, const char *real) {
  for (sp_int j = 0; feats && j < feats->len; j++) {
    const char *f = sp_StrArray_get(feats, j);
    if (f && !strcmp(f, real)) return 1;
  }
  return 0;
}
/* Whether $LOADED_FEATURES has path, as it is or with the extension of a
   feature when it has none: a program can add a file that is not there. In a
   directory of $LOAD_PATH, another extension does not count (exact is 0). */
static int fx_feature_given(const char *path, int exact) {
#ifdef __APPLE__
  static const char *const exts[] = { ".rb", ".so", ".o", ".bundle" };   /* (the last is DLEXT) */
#else
  static const char *const exts[] = { ".rb", ".so", ".o" };
#endif
  const size_t n = sizeof exts / sizeof exts[0];
  sp_StrArray *feats = sp_get_loaded_features();
  const int listed = fx_feature_listed(feats, path);
  if (listed && exact) return 1;
  const char *dot = strrchr(path, '.');
  for (size_t i = 0; i < n; i++) if (dot && !strcmp(dot, exts[i])) return listed;
  for (size_t i = 0; i < n; i++)
    if (fx_feature_listed(feats, sp_sprintf("%s%s", path, exts[i]))) return 1;
  return 0;
}
/* The same for the name of a library, also in a directory of $LOAD_PATH */
static int fx_feature_given_lib(const char *name) {
  if (fx_feature_given(name, 1)) return 1;
  sp_StrArray *lp = fx_load_path_strings();
  SP_GC_ROOT(lp);
  for (sp_int i = 0; lp && i < lp->len; i++) {
    const char *file = sp_StrArray_get(lp, i) ? sp_sprintf("%s/%s", sp_StrArray_get(lp, i), name) : NULL;
    SP_GC_ROOT_STR(file);
    if (file && fx_feature_given(file, 0)) return 1;
  }
  return 0;
}
/* The list as the last lookup read it: its length and its elements. CRuby
   rebuilds its index of the features at a lookup that finds the list
   changed, and on a frozen list the rebuild raises FrozenError. */
static sp_int fx_feats_seen_len = -1;
static uintptr_t fx_feats_seen_sum;
static uintptr_t fx_feats_sum(const sp_StrArray *feats) {
  uintptr_t h = 0;
  for (sp_int j = 0; j < feats->len; j++) h = h * 31 + (uintptr_t)feats->data[j];
  return h;
}
static void fx_feats_seen(sp_StrArray *feats) {
  if (feats->frozen && fx_feats_seen_len >= 0 &&
      (feats->len != fx_feats_seen_len || fx_feats_sum(feats) != fx_feats_seen_sum))
    sp_raise_frozen_array_at(feats, SP_BUILTIN_STR_ARRAY);
  fx_feats_seen_len = feats->len;
  fx_feats_seen_sum = fx_feats_sum(feats);
}
/* A real path can have several sources after a deletion from
   $LOADED_FEATURES. Keep the sources in chains by path, newest first.
   Indices start at one so a zero bucket ends the chain. */
static struct {
  struct { FxSource *s; size_t next; } *entries;
  size_t *heads;
  size_t n, cap;
} fx_required;

static size_t fx_required_bucket(const char *real) {
  return fx_eval_hash(real, strlen(real)) & (fx_required.cap - 1);
}

static void fx_required_link(size_t i) {
  size_t b = fx_required_bucket(fx_required.entries[i].s->real);
  fx_required.entries[i].next = fx_required.heads[b];
  fx_required.heads[b] = i;
}

static void fx_required_add(FxSource *s) {
  if (fx_required.n >= fx_required.cap / 2) {
    fx_required.cap = fx_required.cap ? fx_required.cap * 2 : 256;
    free(fx_required.heads);
    fx_required.heads = calloc(fx_required.cap, sizeof *fx_required.heads);
    fx_required.entries = realloc(fx_required.entries, (fx_required.cap / 2 + 1) * sizeof *fx_required.entries);
    if (!fx_required.heads || !fx_required.entries) sp_oom_die();
    for (size_t i = 1; i <= fx_required.n; i++) fx_required_link(i);
  }
  fx_required.entries[++fx_required.n].s = s;
  fx_required_link(fx_required.n);
}

static const FxSource *fx_source_held(const char *real) {
  sp_StrArray *feats = sp_get_loaded_features();
  if (feats) fx_feats_seen(feats);
  if (!fx_required.n) return NULL;
  for (size_t i = fx_required.heads[fx_required_bucket(real)]; i; i = fx_required.entries[i].next) {
    const FxSource *s = fx_required.entries[i].s;
    if (!s->loaded || strcmp(s->real, real)) continue;
    if (s->loaded != 2 || fx_feature_listed(feats, s->path)) return s;
  }
  return NULL;
}

/* Set where the last require waited for the thread that ran its file */
static int fx_load_waited;

/* Waits while another thread, or another fiber, runs the file: the require
   that asks then finds it loaded, or runs it where it raised. Answers
   whether the file is held. A raise in the wait frees real and feature. */
static int fx_source_wait(char *real, char *feature) {
  const FxSource *s;
  int waited = 0;
  while ((s = fx_source_held(real)) && s->lock && !fx_load_mine(s->fiber)) {
    const int depth = fx_fs()->depth;
    FX_TRY_PUSH();
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      fx_load_wait(s->lock);
      sp_exc_top--;
    } else {
      FX_TRY_LANDED(depth);
      free(feature);
      free(real);
      if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
      fx_reraise(fx_caught());
    }
    waited = 1;
  }
  fx_load_waited = waited;
  return s != NULL;
}

/* Gives up the lock of a source that has run, or raised */
static void fx_source_unlock(FxSource *s) {
  /* Two threads can finish their files in the order they started. */
  FxSource **at = &L.running;
  while (*at != s) at = &(*at)->running_next;
  *at = s->running_next;
  s->running_next = NULL;
  sp_mutex *m = s->lock;
  s->lock = NULL;
  sp_Mutex_unlock(m);
}

/* In the child of a fork, the files and autoloads that the threads it does
   not have were loading: a require or a read runs them again, as in CRuby */
static void fx_load_forked(void) {
  const sp_thread *self = sp_Thread_current();
  for (FxSource **at = &L.running, *s; (s = *at);) {
    if (s->lock->owner == self) { at = &s->running_next; continue; }
    *at = s->running_next;
    s->running_next = NULL;
    s->lock = NULL;
    s->loaded = 0;
  }
  for (FxLoading **at = &fx_loadings, *p; (p = *at);) {
    if (p->lock->owner == self) { at = &p->next; continue; }
    FxConst *k = fx_const_own(p->of, p->c.name);
    if (k && k->loading == p) k->loading = NULL;
    fx_loading_clear_copies(p);
    *at = p->next;
    free(p->real);
    free(p);
  }
}

/* Set while the file of a library CRuby has before the program (fx_require_lib's preloaded) loads */
static int fx_load_preloaded;
/* The Ruby side of a C extension that spinel compiles into a package
   (racc/cparse, sqlite3) is declarations for the compiler. Fluxpinel
   loads no C extension, so a require or a load of them is a LoadError,
   which racc rescues for its parser in Ruby. */
static int fx_cext_declarations(const char *buf) {
  static const char mark[] = "# Generated C extension declarations";
  return !strncmp(buf, mark, sizeof mark - 1);
}

/* The LoadError of declarations read into buf from real, both freed. Its
   path is the name that the require or the load gave (required), as for a
   missing file (sp_raise_load_error), and real for NULL. */
static SP_NORETURN void fx_raise_cext(char *real, char *buf, const char *required) {
  const char *path = sp_sprintf("%s", required ? required : real);
  SP_GC_ROOT_STR(path);
  const char *msg = sp_sprintf("cannot load the C extension %s -- Fluxpinel loads no C extension", real);
  SP_GC_ROOT_STR(msg);
  free(buf);
  free(real);
  sp_exc_stage_key(sp_box_str_new(path));
  sp_raise_cls("LoadError", msg);
}

/* Whether two names of a require are one but for the .rb at the end */
static int fx_same_feature(const char *a, const char *b) {
  size_t n = strlen(a), m = strlen(b);
  if (n > 3 && !strcmp(a + n - 3, ".rb")) n -= 3;
  if (m > 3 && !strcmp(b + m - 3, ".rb")) m -= 3;
  return n == m && !strncmp(a, b, n);
}

/* required: the name of the require that runs the file, or NULL */
static int fx_load_once_as(char *real, char *feature, const char *extra, const char *required) {
  const int preloaded = fx_load_preloaded;   /* (a require inside the file is its own) */
  fx_load_preloaded = 0;
#ifdef FX_KERNEL_SOURCES
  /* A file of the project or of one of its packages that the kernel has
     as native code is loaded from the start: a require of it runs
     nothing, so the same program runs with and with no native part.
     `xpin build` writes the list
     (lib/fluxpinel/xpin/build.rb). */
  for (const char *const *f = fx_kernel_sources; *f; f++)
    if (!strcmp(*f, real)) {
      free(feature);
      free(real);
      return 0;
    }
#endif
  /* the file of the autoload whose require this is (fx_autoload_running_here) */
  for (FxLoading *p = fx_loadings; p; p = p->next)
    if (fx_load_mine(p->fiber)) {
      if (!p->real && (!required || fx_same_feature(required, p->path))) p->real = strdup(real);
      break;
    }
  /* a listed feature path answers false whatever file it names now (a link retargeted since) */
  if (fx_source_wait(real, feature) || (feature && fx_feature_listed(sp_get_loaded_features(), feature))) {
    free(feature);
    free(real);
    return 0;
  }
  size_t len, xlen = 0;
  char *buf = fx_read_file(real, &len);
  if (!buf) {
    free(feature);
    sp_raise_load_error(real);
  }
  if (fx_cext_declarations(buf)) {
    free(feature);
    fx_raise_cext(real, buf, required);
  }
  char *xbuf = extra ? fx_read_file(extra, &xlen) : NULL;
  if (xbuf) {
    buf = realloc(buf, len + 1 + xlen + 1);
    buf[len++] = '\n';
    memcpy(buf + len, xbuf, xlen + 1);
    len += xlen;
    free(xbuf);
  }
  FxSource *s;
  const char *err = fx_parse(feature ? feature : real, real, buf, len, &s);
  if (err) {
    SP_GC_ROOT_STR(err);
    fx_raise_syntax(err, sp_str_dup_external(feature ? feature : real));
  }
  s->file = 1;
  fx_required_add(s);
  s->loaded = 1;
  s->lock = sp_Mutex_new();
  s->running_next = L.running;
  L.running = s;
  s->fiber = sp_fiber_current_uid();
  (void)sp_Mutex_try_lock(s->lock);   /* (a new mutex: taken at once) */
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    fx_run_source(s);
    sp_exc_top--;
    fx_source_unlock(s);   /* (the waiters run at this thread's next wait, after the lines below) */
  } else {
    FX_TRY_LANDED(depth);
    s->loaded = 0;
    fx_source_unlock(s);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  /* $LOADED_FEATURES names the file that a require ran. The first call
     allocates the Array, so the Array comes before the copy of the path:
     a collection in between would free a copy that nothing holds yet.
     s->path is memory of malloc, with no marker byte of a String of spinel
     before it: sp_str_dup reads that byte, sp_str_dup_external does not. */
  sp_StrArray *feats = sp_get_loaded_features();
  /* a library CRuby has before the program (set) is loaded with no entry when the list is frozen */
  if (feats->frozen && preloaded) {
    s->loaded = 3;
    return 1;
  }
  /* the file ran, and a frozen list takes no feature: the next require runs it again, as in CRuby */
  if (feats->frozen) {
    s->loaded = 0;
    sp_raise_cls("RuntimeError", "$LOADED_FEATURES is frozen; cannot append feature");
  }
  fx_strs_push(feats, sp_str_dup_external(s->path));
  fx_feats_seen(feats);
  s->loaded = 2;
  /* A link can be retargeted or replaced by a regular file. Until a
     feature has a path different from its real path, no earlier source
     can have the same feature path and a different real path. */
  static int linked;
  if (s->path != s->real && strcmp(s->path, s->real)) linked = 1;
  for (int i = 0; linked && i < L.nsources; i++) {
    FxSource *o = L.sources[i];
    if (o != s && o->loaded == 2 && o->file && !strcmp(o->path, s->path) && strcmp(o->real, s->real)) o->loaded = 0;
  }
  return 1;
}

static int fx_load_once(char *real, const char *extra) {
  return fx_load_once_as(real, NULL, extra, NULL);
}

/* require_relative "x", and require "./x" or require "/x". Answers true
   after it runs the file, and false for a file that is loaded already. */
/* Whether s is the source of an eval with no file of its own, named
   "(eval at FILE:LINE)" (fx_eval_source_name): it has no directory, so
   __dir__ is nil in it and require_relative cannot infer a base path. */
static int fx_source_is_eval(const FxSource *s) { return s->real && !strncmp(s->real, "(eval", 5); }

static sp_RbVal fx_require(const pm_node_t *n, const char *arg, int rel) {
  const char *path = arg, *file = NULL, *shown = NULL;
  SP_GC_ROOT_STR(path);
  SP_GC_ROOT_STR(file);
  SP_GC_ROOT_STR(shown);
  /* an absolute path names the file itself */
  if (rel && !fx_path_abs(arg)) {
    /* an eval with no file has no directory, as in CRuby */
    if (fx_source_is_eval(fx_source_of(n))) sp_raise_cls("LoadError", "cannot infer basepath");
    char *dir = fx_dirname(fx_source_of(n)->real);
    path = sp_sprintf("%s/%s", dir, arg);
    free(dir);
  }
  /* `require_relative ".."` names the parent directory, plus .rb */
  path = fx_path_clean(path);
  size_t plen = strlen(path);
  file = plen > 3 && !strcmp(path + plen - 3, ".rb") ? path : sp_sprintf("%s.rb", path);
  char *real = fx_real_path(file);
  if (!real && fx_feature_given(path, 1)) return sp_box_bool(0);
  if (!real) {
    /* the message names the path that it tried, with no .rb: as given for
       require, and absolute for require_relative */
    shown = arg;
    if (rel) {
      char *dir = fx_dirname(path), *abs = realpath(dir, NULL);
      const char *name = path + strlen(dir);   /* (a root's dir, "C:/", has its separator) */
      if (FX_IS_DIR_SEP(*name)) name++;
      size_t al = abs ? strlen(abs) : 0;
      shown = abs ? sp_sprintf(al && FX_IS_DIR_SEP(abs[al - 1]) ? "%s%s" : "%s/%s", abs, name) : path;
      free(dir);
      free(abs);
    }
    size_t sl = strlen(shown);
    if (sl > 3 && !strcmp(shown + sl - 3, ".rb")) shown = sp_sprintf("%.*s", (int)(sl - 3), shown);
    sp_raise_load_error(shown);
  }
  /* the path that $LOADED_FEATURES lists: a relative path from the real
     path of the working directory, a link in it kept */
  char *feature = NULL;
  if (fx_path_abs(file)) feature = strdup(file);
  else {
    char *cwd = realpath(".", NULL);
    if (cwd) feature = strdup(fx_path_clean(sp_sprintf("%s/%s", cwd, file)));
    free(cwd);
  }
  if (feature && !strcmp(feature, real)) {
    free(feature);
    feature = NULL;
  }
  /* the name as the message of a missing file has it, with no .rb */
  const char *name = rel ? path : arg;
  size_t nlen = strlen(name);
  if (nlen > 3 && !strcmp(name + nlen - 3, ".rb")) name = sp_sprintf("%.*s", (int)(nlen - 3), name);
  SP_GC_ROOT_STR(name);
  if (!fx_load_once_as(real, feature, NULL, name)) return sp_box_bool(0);
  return L.ctl == FX_CTL_NONE ? sp_box_bool(1) : sp_box_nil();
}

static int fx_lib_in(const char *name, const char *const *list) {
  for (int i = 0; list[i]; i++)
    if (!strcmp(list[i], name)) return 1;
  return 0;
}

/* $LOAD_PATH for the feature name. For one that is in Ruby itself a bad entry does not raise. */
static sp_StrArray *fx_load_path_for(const char *name) {
  static const char *const own[] = { "set", "set.rb", "thread", "thread.rb", "enumerator.so", "rational.so", "complex.so",
                                     "fiber.so", "ruby2_keywords.rb", NULL };
  for (int i = 0; own[i]; i++)
    if (!strcmp(name, own[i])) return fx_load_path_strings();
  return fx_load_path();
}

/* The file of require "name" in a directory of $LOAD_PATH (-I, or a push
   of the program), as a new realpath; NULL for none. A directory can be
   one of the binary: an executable of xpin build has the directories of
   its packages in the table. */
static char *fx_load_path_find_as(const char *name, char **feature);
static char *fx_load_path_find(const char *name) { return fx_load_path_find_as(name, NULL); }

/* With feature, also the path that $LOADED_FEATURES lists for the file:
   the real path of its directory of $LOAD_PATH and the name, a link in
   the name kept (a malloc copy) */
static char *fx_load_path_find_as(const char *name, char **feature) {
  sp_StrArray *lp = fx_load_path_for(name);
  SP_GC_ROOT(lp);
  size_t nl = strlen(name);
  int rb = nl > 3 && !strcmp(name + nl - 3, ".rb");
  for (sp_int i = 0; i < lp->len; i++) {
    const char *dir = sp_StrArray_get(lp, i);
    if (!dir) continue;
    const char *cand = sp_sprintf("%s/%s%s", dir, name, rb ? "" : ".rb");
    SP_GC_ROOT_STR(cand);
    char *real = fx_real_path(cand);
    if (real) {
      if (feature) {
        char *rd = fx_real_path(dir);
        *feature = rd ? strdup(sp_sprintf("%s/%s%s", rd, name, rb ? "" : ".rb")) : strdup(real);
        free(rd);
      }
      return real;
    }
  }
  return NULL;
}

/* Whether load can read the file: a directory of the name is passed over. */
static int fx_load_readable(const char *path) {
  struct stat st;
  return !stat(path, &st) && S_ISREG(st.st_mode) && !access(path, R_OK);
}

/* The file of load(path): a path with no / or ./ at its start is one of a
   directory of $LOAD_PATH, else of the working directory. The extension is
   written in it. */
static const char *fx_load_path_file(const char *path) {
  if (strlen(path) != sp_str_byte_len(path)) sp_raise_cls("ArgumentError", "string contains null byte");
  if (fx_path_abs(path) || fx_path_explicit_rel(path)) return path;
  SP_GC_ROOT_STR(path);
  sp_StrArray *lp = fx_load_path();
  size_t len = strlen(path);
  while (len > 1 && path[len - 1] == '/') len--;   /* (as File.expand_path has it) */
  for (sp_int i = 0; i < lp->len; i++) {
    const char *dir = sp_StrArray_get(lp, i);
    char *real = dir ? fx_real_path(sp_sprintf("%s/%.*s", dir, (int)len, path)) : NULL;
    if (!real) continue;
    if (!fx_load_readable(real)) {
      free(real);
      continue;
    }
    const char *found = sp_str_dup_external(real);
    free(real);
    return found;
  }
  return path;
}

/* The version at the end of the name of a gem directory
   ("terminal-table-4.0.0", "ffi-1.17.0-arm64-darwin-23"): what follows
   the first "-" before a digit. A platform after it can have a number. */
static const char *fx_gem_version(const char *base) {
  for (const char *p = base; *p; p++)
    if (*p == '-' && p[1] >= '0' && p[1] <= '9') return p + 1;
  return "";
}

/* Compares the versions of two gem directories by their numbers. A part
   that is no number (a prerelease) is below each number. */
static int fx_gem_version_cmp(const char *a, const char *b) {
  a = fx_gem_version(a);
  b = fx_gem_version(b);
  while (*a || *b) {
    long x = -1, y = -1;
    if (*a >= '0' && *a <= '9') x = strtol(a, NULL, 10);
    if (*b >= '0' && *b <= '9') y = strtol(b, NULL, 10);
    if (!*a) x = 0;
    if (!*b) y = 0;
    if (x != y) return x < y ? -1 : 1;
    a += strcspn(a, ".-");
    b += strcspn(b, ".-");
    if (*a == '-' || *b == '-') break;
    if (*a) a++;
    if (*b) b++;
  }
  return 0;
}

static const char *fx_gem_roots(void);

/* The gems whose require paths are not lib alone, from the second line of
   each gemspec, which RubyGems writes on install:
     # stub: concurrent-ruby 1.3.5 ruby lib/concurrent-ruby
   A NUL separates the paths. Read once, at the first name that no lib
   directory has. */
typedef struct { char *dir, *path; } FxGemPath;   /* ROOT/gems/NAME-VERSION, lib/concurrent-ruby */
static FxGemPath *fx_gem_paths;
static int fx_ngem_paths = -1;

static void fx_gem_paths_read(const char *root, int rn, const char *sub) {
  char specs[PATH_MAX], file[PATH_MAX];
  if ((size_t)snprintf(specs, sizeof specs, "%.*s/specifications%s", rn, root, sub) >= sizeof specs) return;
  DIR *d = opendir(specs);
  for (struct dirent *e; d && (e = readdir(d));) {
    size_t en = strlen(e->d_name);
    if (en <= 8 || strcmp(e->d_name + en - 8, ".gemspec")) continue;
    if ((size_t)snprintf(file, sizeof file, "%s/%s", specs, e->d_name) >= sizeof file) continue;
    FILE *f = fopen(file, "r");
    if (!f) continue;
    char *line = NULL;
    size_t cap = 0;
    ssize_t n = getline(&line, &cap, f);
    if (n > 0) n = getline(&line, &cap, f);
    fclose(f);
    if (n > 0 && line[n - 1] == '\n') line[--n] = 0;
    /* past the name, the version and the platform */
    char *p = n > 8 && !strncmp(line, "# stub: ", 8) ? line + 8 : NULL;
    for (int i = 0; p && i < 3; i++) if ((p = strchr(p, ' '))) p++;
    for (; p && p < line + n; p += strlen(p) + 1) {
      if (!*p || !strcmp(p, "lib")) continue;
      if ((size_t)snprintf(file, sizeof file, "%.*s/gems/%.*s", rn, root, (int)en - 8, e->d_name) >= sizeof file) break;
      fx_gem_paths = realloc(fx_gem_paths, sizeof *fx_gem_paths * (size_t)(fx_ngem_paths + 1));
      fx_gem_paths[fx_ngem_paths++] = (FxGemPath){ strdup(file), strdup(p) };
    }
    free(line);
  }
  if (d) closedir(d);
}

/* The require path, other than lib, of the newest gem that has the file
   name (with ext after it), into best. */
static void fx_gem_path_find(const char *name, const char *ext, char *best, size_t size) {
  if (fx_ngem_paths < 0) {
    fx_ngem_paths = 0;
    for (const char *r = fx_gem_roots(); *r;) {
      size_t n = strcspn(r, FX_PATH_SEP_S);
      if (n) {
        fx_gem_paths_read(r, (int)n, "");
        fx_gem_paths_read(r, (int)n, "/default");
      }
      r += n + (r[n] ? 1 : 0);
    }
  }
  const char *base = NULL;
  for (int i = 0; i < fx_ngem_paths; i++) {
    const FxGemPath *g = &fx_gem_paths[i];
    const char *b = strrchr(g->dir, '/') + 1;
    char file[PATH_MAX];
    struct stat st;
    if ((size_t)snprintf(file, sizeof file, "%s/%s/%s%s", g->dir, g->path, name, ext) >= sizeof file) continue;
    if (stat(file, &st) || !S_ISREG(st.st_mode)) continue;
    if (base && fx_gem_version_cmp(b, base) <= 0) continue;
    snprintf(best, size, "%s/%s", g->dir, g->path);
    base = b;
  }
}

/* The directories of the gems of RubyGems, as a list ("a:b"). GEM_HOME
   and GEM_PATH name them. With neither, the ruby of PATH tells its own,
   once: a program that runs under that ruby then finds the same gems
   here. With no such ruby the list is empty. */
static const char *fx_gem_default;
static const char *fx_gem_roots(void) {
  static char *roots;
  if (roots) return roots;
  char *home = sp_env_dup("GEM_HOME"), *path = sp_env_dup("GEM_PATH");
  if ((home && *home) || (path && *path)) {
    size_t n = (home ? strlen(home) : 0) + (path ? strlen(path) : 0) + 2;
    roots = malloc(n);
    snprintf(roots, n, "%s" FX_PATH_SEP_S "%s", home ? home : "", path ? path : "");
    free(home);
    free(path);
    return roots;
  }
  free(home);
  free(path);
  char buf[4096];
  size_t n = 0;
  FILE *p = popen("ruby -e \"print Gem.default_dir, 0.chr, Gem.path.join(File::PATH_SEPARATOR)\" 2>/dev/null", "r");
  if (p) {
    n = fread(buf, 1, sizeof buf - 1, p);
    if (pclose(p)) n = 0;
  }
  buf[n] = 0;
  /* Read the installation directory with the search path. The last
     search directory need not be the installation directory. */
  char *sep = memchr(buf, 0, n);
  if (sep) fx_gem_default = strdup(buf);
  roots = strdup(sep ? sep + 1 : "");
  return roots;
}

/* Gem.__fx_gem_roots__ of lib/fluxpinel/gem.rb: the gem directories that a
   require reads. A binary of `xpin compile` reads none, and
   --disable=gems turns the gems off. */
static const char *fx_gem_roots_read(int default_dir) {
#ifdef FX_PROGRAM_NAME
  return "";
#else
  if (!fx_gems) return "";
  const char *roots = fx_gem_roots();
  if (default_dir) return fx_gem_default ? fx_gem_default : "";
  return roots;
#endif
}

/* The gems of Gemfile.lock after a require of bundler/setup: the lib
   directories of the installed ones, a line for each, and the names of
   the others ("a-1.0, b-2.1"). NULL with no lock, with --disable=gems and
   in a binary of `xpin compile`. */
static char *fx_lock_dirs, *fx_lock_missing;
static void fx_gem_lock(const char *dirs, const char *missing) {
#ifndef FX_PROGRAM_NAME
  if (!fx_gems) return;
  free(fx_lock_dirs);
  free(fx_lock_missing);
  fx_lock_dirs = strdup(dirs);
  fx_lock_missing = strdup(missing);
#else
  (void)dirs;
  (void)missing;
#endif
}

/* The platform of this machine as RubyGems writes it: RUBY_PLATFORM of
   spinel has aarch64 for the arm64 of an Apple computer, no version of
   macOS, and no musl. */
static const char *fx_gem_platform(void) {
#if defined(__APPLE__)
  static char buf[64];
  struct utsname u;
  snprintf(buf, sizeof buf, "%s-darwin%d", strcmp(SP_RUBY_ARCH, "aarch64") ? SP_RUBY_ARCH : "arm64",
           uname(&u) ? 0 : atoi(u.release));
  return buf;
#elif defined(__linux__) && !defined(__GLIBC__) && !defined(__ANDROID__)
  return SP_RUBY_ARCH "-" SP_RUBY_OS "-musl";
#else
  return SP_RUBY_ARCH "-" SP_RUBY_OS;
#endif
}

/* The lib directory of the gem of RubyGems that has the file of require
   "name", as a String of the runtime; NULL for none. With the file in two
   versions of a gem, the directory is that of the newer one. After
   bundler/setup the gems are those of the lock. A binary of `xpin compile`
   reads no file of the machine, and --disable=gems turns the gems off. */
static const char *fx_gem_lib_find(const char *name) {
#ifdef FX_PROGRAM_NAME
  (void)name;
  return NULL;
#else
  if (!fx_gems || fx_path_abs(name) || name[0] == '.') return NULL;
  size_t nl = strlen(name);
  int rb = nl > 3 && !strcmp(name + nl - 3, ".rb");
  char best[PATH_MAX] = "", base[NAME_MAX + 1] = "", file[PATH_MAX];
  if (fx_lock_dirs) {
    for (const char *d = fx_lock_dirs; *d;) {
      int n = (int)strcspn(d, "\n");
      struct stat st;
      if ((size_t)snprintf(file, sizeof file, "%.*s/%s%s", n, d, name, rb ? "" : ".rb") < sizeof file &&
          !stat(file, &st) && S_ISREG(st.st_mode))
        return sp_str_dup(sp_sprintf("%.*s", n, d));
      d += n + (d[n] ? 1 : 0);
    }
    return NULL;
  }
  for (const char *r = fx_gem_roots(); *r;) {
    size_t n = strcspn(r, FX_PATH_SEP_S);
    char gems[PATH_MAX];
    DIR *d = n && (size_t)snprintf(gems, sizeof gems, "%.*s/gems", (int)n, r) < sizeof gems ? opendir(gems) : NULL;
    for (struct dirent *e; d && (e = readdir(d));) {
      struct stat st;
      if (e->d_name[0] == '.') continue;
      if ((size_t)snprintf(file, sizeof file, "%s/%s/lib/%s%s", gems, e->d_name, name, rb ? "" : ".rb") >= sizeof file)
        continue;
      if (stat(file, &st) || !S_ISREG(st.st_mode)) continue;
      if (best[0] && fx_gem_version_cmp(e->d_name, base) <= 0) continue;
      snprintf(best, sizeof best, "%s/%s/lib", gems, e->d_name);
      snprintf(base, sizeof base, "%s", e->d_name);
    }
    if (d) closedir(d);
    r += n + (r[n] ? 1 : 0);
  }
  if (!best[0]) fx_gem_path_find(name, rb ? "" : ".rb", best, sizeof best);
  return best[0] ? sp_str_dup(sp_sprintf("%s", best)) : NULL;
#endif
}

/* The classes of mod_name::names[i] that the runtime has (lib/sp_exc.c), set
   as constants of the module of the package, which a program reads
   (`rescue JSON::ParserError`). The module of the program is left alone. */
static void fx_pkg_exc_consts(const char *mod_name, const char *const *names) {
  sp_RbVal mv;
  if (!fx_const_scoped_peek(L.object, sp_sym_intern(mod_name), &mv) || mv.tag != SP_TAG_CLASS) return;
  FxClass *mod = fx_class_value(mv);
  for (int i = 0; mod && names[i]; i++) {
    sp_sym sym = sp_sym_intern(names[i]);
    if (fx_const_find(mod, sym, 0)) continue;
    FxClass *b = fx_builtin(sp_sprintf("%s::%s", mod_name, names[i]));
    if (b) fx_const_set(mod, sym, fx_class_box(b));
  }
}

/* require "name" of a library: first a file in $LOAD_PATH, as ruby finds
   it, then as spinel_parse.c resolves it:
   - packages/<first>/<name>.rb, the package of the first segment of the
     name, runs once, with <name>.share.rb after it when that exists.
   - A feature of the runtime (socket, ostruct, ...) and a core capability
     (thread, fiber, ...) load nothing, and the require answers false;
     fcntl makes the Fcntl module, and its first require answers true.
   - A file of a gem of RubyGems runs, and the lib directory of the gem
     joins $LOAD_PATH, as RubyGems activates a gem at a require.
   - Any other name is a LoadError. (spinel refuses it at compile time.)
   A require of set answers false, as Set is loaded before the program in
   CRuby. */
/* The gems of CRuby 4.0: its default gems and its bundled gems, by gem name (io-console, not io/console;
   there is no gem of set, which is core). Kernel#gem answers by these names, as RubyGems does, and a gem is
   activated once: the first gem or require of one that gem names is true, a later gem of it false. CRuby has
   activated error_highlight, did_you_mean and syntax_suggest before the program. */
static const char *const fx_gem_names[] = {
  "abbrev", "base64", "benchmark", "bigdecimal", "bundler", "csv", "date", "debug", "delegate", "did_you_mean",
  "digest", "drb", "english", "erb", "error_highlight", "etc", "fcntl", "fiddle", "fileutils", "find", "forwardable",
  "getoptlong", "io-console", "io-nonblock", "io-wait", "ipaddr", "irb", "json", "logger", "matrix", "minitest",
  "mutex_m", "net-ftp", "net-http", "net-imap", "net-pop", "net-protocol", "net-smtp", "nkf", "observer",
  "open-uri", "open3", "openssl", "optparse", "ostruct", "power_assert", "pp", "prettyprint", "prime", "prism",
  "pstore", "psych", "racc", "rake", "rbs", "rdoc", "readline", "reline", "repl_type_completor", "resolv",
  "resolv-replace", "rexml", "rinda", "rss", "ruby2_keywords", "rubygems-update", "securerandom", "shellwords",
  "singleton", "stringio", "strscan", "syntax_suggest", "syslog", "tempfile", "test-unit", "time", "timeout",
  "tmpdir", "tsort", "typeprof", "un", "uri", "weakref", "yaml", "zlib", NULL };
static char **fx_gem_active;
static int fx_gem_active_n, fx_gem_active_init;
static int fx_gem_known(const char *name) {
  for (int i = 0; fx_gem_names[i]; i++)
    if (!strcmp(fx_gem_names[i], name)) return 1;
  /* the package that Fluxpinel has in place of the gem (lib/sqlite3) */
  if (!strcmp(name, "sqlite3")) return 1;
  /* a gem that is on $LOAD_PATH already, from its directory gems/NAME-VERSION */
  size_t n = strlen(name);
  sp_StrArray *lp = fx_load_path_strings();   /* (a require that is done asks it too: a bad entry is not its error) */
  SP_GC_ROOT(lp);
  for (sp_int i = 0; n && lp && i < lp->len; i++)
    for (const char *p = sp_StrArray_get(lp, i); p && (p = strstr(p, "/gems/")) != NULL; p++)
      if (!strncmp(p + 6, name, n) && p[6 + n] == '-' && isdigit((unsigned char)p[7 + n])) return 1;
  return 0;
}
/* Kernel#gem can name an installed gem before require adds its lib
   directory. Check the name in the stub without running the gemspec. */
static int fx_gem_installed(const char *name) {
  size_t n = strlen(name);
  for (const char *r = n ? fx_gem_roots_read(0) : ""; *r;) {
    size_t rn = strcspn(r, FX_PATH_SEP_S);
    char dir[PATH_MAX], file[PATH_MAX];
    DIR *d = rn && (size_t)snprintf(dir, sizeof dir, "%.*s/specifications", (int)rn, r) < sizeof dir ? opendir(dir) : NULL;
    int found = 0;
    for (struct dirent *e; d && !found && (e = readdir(d));) {
      const char *base = e->d_name;
      size_t len = strlen(base);
      if (len < n + 10 || strncmp(base, name, n) || base[n] != '-' || !isdigit((unsigned char)base[n + 1]) ||
          strcmp(base + len - 8, ".gemspec")) continue;
      if ((size_t)snprintf(file, sizeof file, "%s/%s", dir, base) >= sizeof file) continue;
      FILE *f = fopen(file, "r");
      if (!f) continue;
      char *line = NULL;
      size_t cap = 0;
      if (getline(&line, &cap, f) > 0 && getline(&line, &cap, f) > (ssize_t)(8 + n))
        found = !strncmp(line, "# stub: ", 8) && !strncmp(line + 8, name, n) && line[8 + n] == ' ';
      free(line);
      fclose(f);
    }
    if (d) closedir(d);
    if (found) return 1;
    r += rn + (r[rn] ? 1 : 0);
  }
  return 0;
}

/* Activates the gem of the name: 1 when it was not active, 0 when it was */
static int fx_gem_activate(const char *name) {
  if (!fx_gem_active_init) {
    static const char *const boot[] = { "error_highlight", "did_you_mean", "syntax_suggest" };
    fx_gem_active_init = 1;
    for (int i = 0; i < 3; i++) {
      fx_gem_active = realloc(fx_gem_active, sizeof(char *) * (size_t)(fx_gem_active_n + 1));
      fx_gem_active[fx_gem_active_n++] = strdup(boot[i]);
    }
  }
  for (int i = 0; i < fx_gem_active_n; i++)
    if (!strcmp(fx_gem_active[i], name)) return 0;
  fx_gem_active = realloc(fx_gem_active, sizeof(char *) * (size_t)(fx_gem_active_n + 1));
  fx_gem_active[fx_gem_active_n++] = strdup(name);
  return 1;
}
/* A require of a feature of a default gem activates that gem: the feature with its slashes as hyphens
   (io/console is io-console), or its first segment (json/add/core is json) */
static void fx_gem_of_feature(const char *feature) {
  size_t n = strlen(feature);
  if (n > 3 && !strcmp(feature + n - 3, ".rb")) n -= 3;
  char *buf = strndup(feature, n);
  for (char *q = buf; *q; q++) if (*q == '/') *q = '-';
  if (fx_gem_known(buf)) fx_gem_activate(buf);
  else {
    size_t first = strcspn(feature, "/");
    if (first > n) first = n;
    buf[first] = 0;
    if (fx_gem_known(buf)) fx_gem_activate(buf);
  }
  free(buf);
}
static sp_RbVal fx_require_lib_run(const char *name);
static sp_RbVal fx_require_lib(const char *name) {
  sp_RbVal r = fx_require_lib_run(name);
  fx_gem_of_feature(name);
  return r;
}

/* The features of the runtime */
static const char *const fx_runtime_libs[] = { "io/console", "monitor", "time", "socket", "ostruct",
                                               "thread", "enumerator", "fiber", "ffi", "rational", "complex",
                                               "io/wait", "rbconfig", "rubygems", "fcntl", NULL };

/* Whether a require of the name finds a library with no gem: a file of
   $LOAD_PATH, of Fluxpinel or of a package, or a feature of the runtime
   (fx_require_lib_run). A gem of the lock with such a name is not missing. */
static int fx_library_known(const char *name) {
  char *file = fx_load_path_find(name);
  if (!file) file = fx_real_path(sp_sprintf("%s/%s.rb", FX_LIB_DIR, name));
  if (!file) file = fx_real_path(sp_sprintf("%s/%.*s/%s.rb", FX_PACKAGES_DIR, (int)strcspn(name, "/"), name, name));
  const int found = file != NULL;
  free(file);
  return found || fx_lib_in(name, fx_runtime_libs);
}

/* io/console is a feature of the runtime (IO.console, winsize, raw, ...)
   and a package file beside it (getpass, echo=, the cursor methods): the
   runtime's part goes on before the file loads over it, under the name the
   generated table's winsize row asks for, however the require spelled it */
static void fx_io_console_on(void) {
  fx_feature_loaded = 1;
  fx_console_loaded = 1;
  fx_feature_add("io/console");
  fx_methods_gen++;
}
/* Is the file a require found the package's io/console.rb (reached through
   $LOAD_PATH, a directory of it naming packages/io)? */
static int fx_is_io_console_pkg(const char *found) {
  char *pkg = fx_real_path(sp_sprintf("%s/io/io/console.rb", FX_PACKAGES_DIR));
  char *real = pkg ? fx_real_path(found) : NULL;
  int same = pkg && real && !strcmp(pkg, real);
  free(pkg);
  free(real);
  return same;
}

static sp_RbVal fx_require_lib_run(const char *name) {
  static const char *const preloaded[] = { "set", NULL };
  if (fx_autoload_provided(name)) return sp_box_bool(0);
  char *feature = NULL;
  char *found = fx_load_path_find_as(name, &feature);
  if (found) {
    if (fx_is_io_console_pkg(found)) fx_io_console_on();
    if (!fx_load_once_as(found, feature, NULL, name)) return sp_box_bool(0);
    return L.ctl == FX_CTL_NONE ? sp_box_bool(1) : sp_box_nil();
  }
  size_t nl = strlen(name), first = strcspn(name, "/");
  if (nl > 3 && !strcmp(name + nl - 3, ".rb")) nl -= 3;
  if (first > nl) first = nl;
  /* lib/<name>.rb of Fluxpinel: a feature that spinel writes at compile
     time, whose package is a stub (forwardable) */
  char *own = fx_real_path(sp_sprintf("%s/%.*s.rb", FX_LIB_DIR, (int)nl, name));
  if (own) {
    if (!fx_load_once(own, NULL)) return sp_box_bool(0);
    return L.ctl == FX_CTL_NONE ? sp_box_bool(1) : sp_box_nil();
  }
  const char *path = NULL, *extra = NULL;
  SP_GC_ROOT_STR(path);
  SP_GC_ROOT_STR(extra);
  /* the ffi package and fiddle over it need libffi, as in spinel */
  int pkg = FX_FFI || !((first == 3 && !strncmp(name, "ffi", 3)) || (first == 6 && !strncmp(name, "fiddle", 6)));
  path = sp_sprintf("%s/%.*s/%.*s", FX_PACKAGES_DIR, (int)first, name, (int)nl, name);
  char *real = pkg ? fx_real_path(sp_sprintf("%s.rb", path)) : NULL;
  if (real) {
    struct stat st;
    if (nl == 10 && !strncmp(name, "io/console", 10)) fx_io_console_on();   /* (io/console.rb too) */
    extra = sp_sprintf("%s.share.rb", path);
    int has_extra = fx_path_embedded(extra) ? fx_embed_find(extra) >= 0 : !stat(extra, &st);
    /* (set and set.rb are one library) */
    const int pre = fx_lib_in(sp_sprintf("%.*s", (int)nl, name), preloaded);
    fx_load_preloaded = pre;
    /* random/formatter: the interpreter wires the package's module into Random itself (lib/fluxpinel/random) */
    const int formatter = !strcmp(name, "random/formatter");
    if (formatter) fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/random/formatter.rb")), NULL);
    int ran = fx_load_once_as(real, NULL, has_extra ? extra : NULL, name);
    if (formatter) fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/random/formatter_class.rb")), NULL);
    /* (a require that waited for the package waits for the add-on below as well) */
    const int after = ran || fx_load_waited;
    /* pty: PTY.open and the block form of PTY.spawn, which the package
       leaves out for the typing of a compiled program (lib/fluxpinel/pty.rb) */
    if (after && !strcmp(name, "pty")) fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/pty.rb")), NULL);
    /* erb: the methods that need eval, as result with a binding (lib/fluxpinel/erb.rb) */
    if (after && nl == 3 && !strncmp(name, "erb", 3)) fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/erb.rb")), NULL);
    /* etc: Etc.nprocessors, which the package does not have (lib/fluxpinel/etc.rb) */
    if (after && !strcmp(name, "etc")) fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/etc.rb")), NULL);
    /* pp: #pretty_print on the core classes and Object (lib/fluxpinel/pp.rb) */
    if (after && nl == 2 && !strncmp(name, "pp", 2)) fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/pp.rb")), NULL);
    /* strscan: StringScanner::Version and Id (lib/fluxpinel/strscan.rb) */
    if (after && !strcmp(name, "strscan")) fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/strscan.rb")), NULL);
    /* openssl: OpenSSL::KDF.pbkdf2_hmac with its loop in C (lib/fluxpinel/openssl.rb) */
    if (after && !strcmp(name, "openssl")) fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/openssl.rb")), NULL);
    /* json, strscan: the error classes the runtime raises by name, as constants of the package's module */
    if (after && nl == 4 && !strncmp(name, "json", 4)) fx_pkg_exc_consts("JSON", (const char *const[]){ "JSONError", "ParserError", "GeneratorError", "NestingError", NULL });
    if (after && nl == 7 && !strncmp(name, "strscan", 7)) fx_pkg_exc_consts("StringScanner", (const char *const[]){ "Error", NULL });
    /* json: #to_json on the core classes and Object, which AOT rewrites to the walk (lib/fluxpinel/json.rb) */
    if (nl == 4 && !strncmp(name, "json", 4)) fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/json.rb")), NULL);
    /* psych: load and dump objects of the program after the package loads;
       a require after one that raised in them runs them again */
    if (nl == 5 && !strncmp(name, "psych", 5) && fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/psych.rb")), NULL)) ran = 1;
    /* psych: the node/event API and the scalar scanner are files of the
       package beside psych.rb. The compiler chooses them by the names the
       program writes (sp_bundled_parts in src/spinel_parse.c); the
       interpreter has no compile-time names, so they ride require "psych"
       as CRuby's Psych loads its own parts. A require after a part raised
       runs it again, as psych.rb does. */
    if (nl == 5 && !strncmp(name, "psych", 5)) {
      char *part = fx_real_path(fx_dir_path(FX_PACKAGES_DIR, "/psych/psych_nodes.rb"));
      if (part && fx_load_once(part, NULL)) ran = 1;
      part = fx_real_path(fx_dir_path(FX_PACKAGES_DIR, "/psych/psych_scalar_scanner.rb"));
      if (part && fx_load_once(part, NULL)) ran = 1;
    }
    /* did_you_mean: DidYouMean::Correctable, which the package leaves out (lib/fluxpinel/did_you_mean.rb) */
    if (after && nl == 12 && !strncmp(name, "did_you_mean", 12)) fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/did_you_mean.rb")), NULL);
    if (!ran || pre) return sp_box_bool(0);
    return L.ctl == FX_CTL_NONE ? sp_box_bool(1) : sp_box_nil();
  }
  if (fx_lib_in(name, fx_runtime_libs)) {
    fx_feature_loaded = 1;
    fx_feature_add(name);
    fx_methods_gen++;
    /* rbconfig and rubygems: CRuby has RbConfig and Gem before the program,
       so a require answers false, and the autoloads of fx_global_init
       define them at the first read. With --disable-gems it has neither,
       and the first require loads the builtins of spinel and answers true:
       rbconfig.rb, and gem.rb after it for rubygems, as the rubygems of
       CRuby requires rbconfig, so a later require of either answers false.
       RbConfig.ruby is this binary after the load, as after the autoload
       (fx_autoload_ran, which fx_const_load calls). */
    if (!fx_gems && (!strcmp(name, "rbconfig") || !strcmp(name, "rubygems"))) {
      char *real = fx_real_path(fx_dir_path(FX_BUILTINS_DIR, "/rbconfig.rb"));
      if (!real) sp_raise_load_error(name);
      int ran = fx_load_once(real, NULL);
      if (ran) fx_autoload_ran(fx_dir_path(FX_BUILTINS_DIR, "/rbconfig.rb"));
      if (name[1] == 'u') {
        real = fx_real_path(fx_dir_path(FX_BUILTINS_DIR, "/gem.rb"));
        if (!real) sp_raise_load_error(name);
        ran = fx_load_once(real, NULL);
        if (ran) fx_autoload_ran(fx_dir_path(FX_BUILTINS_DIR, "/gem.rb"));
      }
      if (!ran) return sp_box_bool(0);
      return L.ctl == FX_CTL_NONE ? sp_box_bool(1) : sp_box_nil();
    }
    if (!strcmp(name, "io/console")) fx_console_loaded = 1;
    if (!strcmp(name, "ostruct")) fx_ostruct_loaded = 1;
    /* fcntl is the one feature a require makes here (the Fcntl module,
       fx_builtin), so its first require answers true, as CRuby's does */
    if (!strcmp(name, "fcntl")) {
      int first = !fx_fcntl_loaded;
      fx_fcntl_loaded = 1;
      return sp_box_bool(first);
    }
    return sp_box_bool(0);
  }
  if (fx_feature_given_lib(name)) return sp_box_bool(0);
  const char *gem = fx_gem_lib_find(name);
  if (gem) {
    fx_load_path_put(gem, -1);
    found = fx_load_path_find(name);
    if (found) {
      if (!fx_load_once_as(found, NULL, NULL, name)) return sp_box_bool(0);
      return L.ctl == FX_CTL_NONE ? sp_box_bool(1) : sp_box_nil();
    }
  }
  if (fx_lock_missing && *fx_lock_missing) {
    SP_GC_ROOT_STR(name);
    sp_exc_stage_key(sp_box_str_new(sp_sprintf("%s", name)));
    sp_raise_cls("LoadError", sp_sprintf("cannot load such file -- %s\nGems of the lockfile that are not installed: %s",
                                         name, fx_lock_missing));
  }
  sp_raise_load_error(name);
}

/* Whether a require of the running fiber runs the file of the feature now. */
static int fx_feature_running(const char *feat) {
  for (const FxSource *s = L.running; s; s = s->running_next) {
    if (fx_load_mine(s->fiber) && (!strcmp(s->path, feat) || !strcmp(s->real, feat))) return 1;
  }
  return 0;
}

/* The real path of entry i of $LOAD_PATH, or NULL for a directory that does
   not exist. As CRuby does, the paths are kept until $LOAD_PATH changes; a
   relative or missing directory is read each time. */
static const char *fx_load_path_real(sp_StrArray *lp, sp_int i) {
  static struct { char *dir, *real; } *kept;
  static sp_int nkept;
  const char *dir = sp_StrArray_get(lp, i);
  if (nkept != lp->len || (kept[i].dir && strcmp(kept[i].dir, dir))) {
    for (sp_int j = 0; j < nkept; j++) { free(kept[j].dir); free(kept[j].real); }
    free(kept);
    kept = calloc((size_t)lp->len, sizeof *kept);
    nkept = lp->len;
  }
  if (kept[i].dir && kept[i].real && fx_path_abs(dir)) return kept[i].real;
  free(kept[i].dir);
  free(kept[i].real);
  kept[i].dir = strdup(dir);
  return kept[i].real = fx_real_path(dir);
}

/* After $LOAD_PATH, require checks Fluxpinel's libraries and spinel's
   packages. A file there can open a module while its autoload is pending. */
static char *fx_autoload_bundled(const char *path, size_t n) {
  char *real = fx_real_path(sp_sprintf("%s/%.*s.rb", FX_LIB_DIR, (int)n, path));
  if (real) return real;
  size_t first = strcspn(path, "/");
  if (first > n) first = n;
  return fx_real_path(sp_sprintf("%s/%.*s/%.*s.rb", FX_PACKAGES_DIR, (int)first, path, (int)n, path));
}

static int fx_bundled_part_provided(sp_StrArray *feats, const char *part) {
  if ((feats && fx_feature_listed(feats, part)) || fx_feature_running(part)) return 1;
  char *real = fx_real_path(part);
  if (!real) return 1;
  const int ok = (feats && fx_feature_listed(feats, real)) || fx_feature_running(real);
  free(real);
  return ok;
}

/* Companion files that fx_require_lib_run loads after a bundled package
   (and retries if an earlier require raised in them). */
static int fx_bundled_addons_provided(sp_StrArray *feats, const char *path, size_t n) {
  if (n == 4 && !strncmp(path, "json", 4))
    return fx_bundled_part_provided(feats, fx_dir_path(FX_LIB_DIR, "/fluxpinel/json.rb"));
  if (n == 5 && !strncmp(path, "psych", 5))
    return fx_bundled_part_provided(feats, fx_dir_path(FX_LIB_DIR, "/fluxpinel/psych.rb")) &&
           fx_bundled_part_provided(feats, fx_dir_path(FX_PACKAGES_DIR, "/psych/psych_nodes.rb")) &&
           fx_bundled_part_provided(feats, fx_dir_path(FX_PACKAGES_DIR, "/psych/psych_scalar_scanner.rb"));
  return 1;
}

/* Whether the file that an autoload names has run, or runs now: its source is loaded.
   A path that is absolute or begins with ./ or ../ names the file; any
   other name is found as require finds it, in $LOAD_PATH. running: only a
   file that a require of the running fiber runs counts. */
static int fx_autoload_provided_in(const char *path, int quiet, int running) {
  path = sp_sprintf("%s", path);   /* (a to_path of $LOAD_PATH can take the autoload away) */
  SP_GC_ROOT_STR(path);
  sp_StrArray *feats = running ? NULL : sp_get_loaded_features();
  if (fx_path_abs(path) || fx_path_explicit_rel(path)) {
    size_t n = strlen(path);
    const char *file = n > 3 && !strcmp(path + n - 3, ".rb") ? path : sp_sprintf("%s.rb", path);
    SP_GC_ROOT_STR(file);
    if (feats) fx_feats_seen(feats);
    /* the path as it is written: a ".." or a symlink in it is no feature that a require listed */
    return (feats && fx_feature_listed(feats, file)) || fx_feature_running(file);
  }
  if (feats) fx_feats_seen(feats);
  size_t nl = strlen(path);
  int rb = nl > 3 && !strcmp(path + nl - 3, ".rb");
  sp_StrArray *lp = quiet ? fx_load_path_strings() : fx_load_path_for(path);
  SP_GC_ROOT(lp);
  for (sp_int i = 0; lp && i < lp->len; i++) {
    if (!sp_StrArray_get(lp, i)) continue;
    /* a directory of $LOAD_PATH is read by its real path, as CRuby does */
    const char *rd = fx_load_path_real(lp, i);
    if (!rd) continue;
    const char *feat = sp_sprintf("%s/%s%s", rd, path, rb ? "" : ".rb");
    SP_GC_ROOT_STR(feat);
    if ((feats && fx_feature_listed(feats, feat)) || fx_feature_running(feat)) return 1;
  }
  /* A library that ran still provides the feature after a directory
     containing another copy is added to $LOAD_PATH. */
  const size_t bn = rb ? nl - 3 : nl;
  char *real = fx_autoload_bundled(path, bn);
  if (!real) return 0;
  const int provided = fx_feature_running(real) ||
                       (feats && fx_feature_listed(feats, real) &&
                        fx_bundled_addons_provided(feats, path, bn));
  free(real);
  return provided;
}
static int fx_autoload_provided(const char *path) { return fx_autoload_provided_in(path, 0, 0); }
/* ...as the autoload is defined: CRuby calls no to_path of $LOAD_PATH there, and a bad entry does not raise */
static int fx_autoload_provided_quiet(const char *path) { return fx_autoload_provided_in(path, 1, 0); }

/* Whether path names the file that the autoload runs, however it is written:
   "./x" and "x" for /dir/x.rb. (No to_path of $LOAD_PATH is called.) Where a
   require of the program gave the file another name, p->real is not known,
   and a file that the loading fiber runs counts. */
static int fx_autoload_same(const FxLoading *p, const char *path) {
  SP_GC_SAVE();
  SP_GC_ROOT_STR(path);
  const size_t n = strlen(path);
  const char *ext = n > 3 && !strcmp(path + n - 3, ".rb") ? "" : ".rb";
  char *real = NULL;
  if (fx_path_abs(path) || fx_path_explicit_rel(path)) real = fx_real_path(sp_sprintf("%s%s", path, ext));
  else {
    sp_StrArray *lp = fx_load_path_strings();
    SP_GC_ROOT(lp);
    for (sp_int i = 0; lp && i < lp->len && !real; i++) {
      const char *rd = sp_StrArray_get(lp, i) ? fx_load_path_real(lp, i) : NULL;
      if (rd) real = fx_real_path(sp_sprintf("%s/%s%s", rd, path, ext));
    }
    if (!real) real = fx_autoload_bundled(path, *ext ? n : n - 3);
  }
  int same = real && p->real && !strcmp(real, p->real);
  for (const FxSource *s = L.running; real && !p->real && !same && s; s = s->running_next)
    same = s->fiber == p->fiber && !strcmp(s->real, real);
  free(real);
  return same;
}

/* Whether a require of the running fiber runs the file that the autoload of
   path loads in another fiber: the file that the require there found, or
   before that a file that path names under $LOAD_PATH */
static int fx_autoload_running_here(const FxLoading *p, const char *path) {
  if (!p->real) return fx_autoload_provided_in(path, 1, 1);
  for (const FxSource *s = L.running; s; s = s->running_next) {
    if (fx_load_mine(s->fiber) && !strcmp(s->real, p->real)) return 1;
  }
  return 0;
}

/* After the file of an autoload ran (fx_const_load). RbConfig of spinel's
   builtins describes a compiled program, which has no Ruby of its own: its
   RbConfig.ruby is "ruby", and the directories of CONFIG are a conventional
   prefix, by design. Fluxpinel is the Ruby of its programs, so its
   RbConfig.ruby is the real path of the binary: a program that starts it to
   run Ruby runs this Fluxpinel. The definition runs as a source of its own,
   "(rbconfig)", with the path as a string literal; CONFIG stays as it is. */
static void fx_autoload_ran(const char *path) {
  /* ObjectSpace::WeakMap is a file of the builtins of spinel, and
     ObjectSpace::WeakKeyMap a file of Fluxpinel; each loads at its first read.
     each_object is in a file of Fluxpinel too, as spinel has none */
  if (!strcmp(path, fx_dir_path(FX_BUILTINS_DIR, "/object_space.rb"))) {
    sp_RbVal os;
    FxClass *k = fx_const_lookup(L.object, sp_sym_intern("ObjectSpace"), &os) ? fx_class_value(os) : NULL;
    if (k) {
      fx_autoload_builtin(k, sp_sym_intern("WeakMap"), fx_dir_path(FX_BUILTINS_DIR, "/weak_map.rb"));
      fx_autoload_builtin(k, sp_sym_intern("WeakKeyMap"), fx_dir_path(FX_LIB_DIR, "/fluxpinel/weak_key_map.rb"));
      fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/object_space.rb")), NULL);
    }
    return;
  }
  /* Gem.find_files over the gems on the disk (lib/fluxpinel/gem.rb) */
  if (!strcmp(path, fx_dir_path(FX_BUILTINS_DIR, "/gem.rb"))) {
    fx_load_once(strdup(fx_dir_path(FX_LIB_DIR, "/fluxpinel/gem.rb")), NULL);
    return;
  }
  if (!strcmp(path, fx_dir_path(FX_LIB_DIR, "/fluxpinel/warning.rb"))) {
    sp_RbVal w;
    if (!fx_const_lookup(L.object, sp_sym_intern("Warning"), &w)) return;
    for (int i = 0; i < FX_WARN_N; i++)
      if (fx_warn_cats[i] >= 0)
        fx_send(w, "[]=", 2, (sp_RbVal[]){ sp_box_sym(sp_sym_intern(fx_warn_names[i])), sp_box_bool(fx_warn_cats[i]) });
    return;
  }
  if (strcmp(path, fx_dir_path(FX_BUILTINS_DIR, "/rbconfig.rb")) || !fx_exe_real) return;
  sp_RbVal mod;
  if (!fx_const_lookup(L.object, sp_sym_intern("RbConfig"), &mod) || !fx_class_value(mod)) return;
  /* the path as a literal: \, " and # escaped */
  size_t n = strlen(fx_exe_real);
  char *lit = malloc(2 * n + 1), *q = lit;
  for (const char *p = fx_exe_real; *p; p++) {
    if (*p == '\\' || *p == '"' || *p == '#') *q++ = '\\';
    *q++ = *p;
  }
  *q = 0;
  const char *src = sp_sprintf("module RbConfig\n  def self.ruby = \"%s\"\nend\n", lit);
  free(lit);
  FxSource *s;
  const char *err = fx_parse("(rbconfig)", "(rbconfig)", strdup(src), strlen(src), &s);
  if (err) sp_raise_cls("SyntaxError", err);
  fx_run_source(s);
}

/* require_relative, require of a path, and __dir__: the calls that answer
   from the file of the call node n, unless the program defines a method of
   the name for self. on_kernel is set for `Kernel.load(path)` and its kin,
   which a method of self does not shadow. Answers 1 and sets *out when it
   handles the call. */
static int fx_load_call(const pm_node_t *n, sp_RbVal self, int on_kernel, const char *name, int argc,
                          sp_RbVal *argv, sp_RbVal *out) {
  /* the first letter turns away most calls, before a strcmp */
  if (name[0] != '_' && name[0] != 'r' && name[0] != 'l') return 0;
  if (!FX_IS("__dir__") && !FX_IS("require_relative") && !FX_IS("require") && !FX_IS("load")) return 0;
  const FxClass *k = on_kernel ? NULL : fx_class_value(self);   /* (a class has its own methods first) */
  if (k && fx_find_smethod(k, sp_sym_intern(name))) return 0;
  if (!on_kernel && (fx_undef_hides(self, sp_sym_intern(name)) || fx_find_method(fx_lookup_class(self), sp_sym_intern(name))))
    return 0;
  /* the file runs under a frame of the call, as in a backtrace of CRuby
     ("in 'Kernel#load'" above "in '<top (required)>'") */
  int bt __attribute__((cleanup(fx_bt_builtin_exit))) = FX_IS("__dir__") ? -1 : fx_bt_builtin_enter("Kernel", name, 0);
  /* load(path): the file runs at each call, from the path as given, which
     is relative to the current directory. */
  if (FX_IS("load") && argc == 2 && sp_poly_truthy(argv[1])) {
    const char *path = fx_load_path_file(sp_poly_arg_path(argv[0]));
    SP_GC_ROOT_STR(path);
    if (strlen(path) != sp_str_byte_len(path)) sp_raise_cls("ArgumentError", "string contains null byte");
    size_t len;
    char *buf = fx_read_file(path, &len);
    if (!buf) sp_raise_load_error(path);
    char *real = fx_real_path(path);
    FxSource *s;
    const char *err = fx_parse(strdup(path), real ? real : strdup(path), buf, len, &s);
    if (err) fx_raise_load_syntax(err, path);
    s->file = 1;
    /* the wrap is the module given, else a module of its own; self is a copy
       of main that the wrap extends, so a def of the file is callable there */
    FxClass *wrap = fx_class_value(argv[1]);
    if (!wrap || !wrap->is_module) wrap = fx_class_anon(1, NULL, NULL);
    fx_run_wrapped(s, wrap);
    *out = L.ctl == FX_CTL_NONE ? sp_box_bool(1) : sp_box_nil();
    return 1;
  }
  if (FX_IS("load") && (argc == 1 || (argc == 2 && !sp_poly_truthy(argv[1])))) {
    const char *path = fx_load_path_file(sp_poly_arg_path(argv[0]));
    SP_GC_ROOT_STR(path);
    if (strlen(path) != sp_str_byte_len(path)) sp_raise_cls("ArgumentError", "string contains null byte");
    size_t len;
    char *buf = fx_read_file(path, &len);
    if (!buf) sp_raise_load_error(path);
    char *real = fx_real_path(path);
    if (fx_cext_declarations(buf)) fx_raise_cext(real ? real : strdup(path), buf, path);
    FxSource *s;
    const char *err = fx_parse(strdup(path), real ? real : strdup(path), buf, len, &s);
    if (err) fx_raise_load_syntax(err, path);
    s->file = 1;
    /* a load inside a wrapped load keeps the wrap and its self */
    FxClass *inner = fx_wrap_of(self);
    if (inner) fx_run_source_in(s, 0, self, inner);
    else fx_run_source(s);
    *out = L.ctl == FX_CTL_NONE ? sp_box_bool(1) : sp_box_nil();
    return 1;
  }
  if (FX_IS("load")) return 0;
  if (FX_IS("__dir__") && argc == 0) {
    if (fx_source_is_eval(fx_source_of(n))) { *out = sp_box_nil(); return 1; }   /* nil, as in CRuby */
    char *dir = fx_dirname(fx_source_of(n)->real);
    *out = fx_new_string((const uint8_t *)dir, strlen(dir));
    free(dir);
    return 1;
  }
  int rel = FX_IS("require_relative");
  if (!(rel || FX_IS("require")) || argc != 1) return 0;
  const char *arg = sp_poly_arg_path(argv[0]);
  SP_GC_ROOT_STR(arg);
  if (strlen(arg) != sp_str_byte_len(arg)) sp_raise_cls("ArgumentError", "path name contains null byte");
  if (!rel && !(fx_path_abs(arg) || fx_path_explicit_rel(arg)))
    *out = fx_require_lib(arg);
  else
    *out = fx_require(n, arg, rel);
  return 1;
}

/* -r lib of the command line: require "lib" before the main program. */
static void fx_require_option(const char *lib) {
  if (fx_path_abs(lib) || fx_path_explicit_rel(lib)) fx_require(NULL, lib, 0);
  else fx_require_lib(lib);
}

/* The file at path itself, once, as a require runs a file: no .rb joins
   the path. --irb of a binary with IRB loads its main file so, whose name
   can end with no .rb (main.c). */
static void fx_require_exact(const char *path) {
  char *real = fx_real_path(path);
  if (!real) sp_raise_load_error(path);
  fx_load_once(real, NULL);
}

#undef FX_IS

/* Whether n is code of a package of spinel or of lib/ of Fluxpinel. */
static int fx_library_code(const pm_node_t *n) {
  /* (the directories as this binary reads them, made once: a moved binary's are under its tree, fx_relocated) */
  static char *dirs[3];
  if (!dirs[0]) {
    dirs[0] = strdup(fx_dir_path(FX_PACKAGES_DIR, "/"));
    dirs[1] = strdup(fx_dir_path(FX_BUILTINS_DIR, "/"));
    dirs[2] = strdup(fx_dir_path(FX_LIB_DIR, "/"));
  }
  const char *path = fx_source_of(n)->real;
  for (int d = 0; path && d < 3; d++)
    if (!strncmp(path, dirs[d], strlen(dirs[d]))) return 1;
  return 0;
}

/* Whether the class or module k is one of those files: a native class, or
   one with a method from there. */
static int fx_library_class(const FxClass *k) {
  if (k->native) return 1;
  const FxMethodTable *tables[] = { &k->methods, &k->smethods };
  for (int t = 0; t < 2; t++)
    for (int i = 0; i < tables[t]->n; i++) {
      const FxMethod *m = tables[t]->items[i];
      if (m->kind == FX_M_DEF && m->def && fx_library_code(&m->def->base)) return 1;
    }
  return 0;
}
