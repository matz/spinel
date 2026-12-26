/* codegen_call_module.c -- emit_call_body's arms of the builtin modules and their class methods (GC, Process, Math, Marshal, File, Dir, Time, ...).
   Moved from emit_call_body (codegen_call.c) unchanged: each function holds
   a run of its arms, in their order, and answers 1 when one emitted the call
   (codegen_call_arms.h). */

#include "codegen_internal.h"
#include "repr.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "codegen_call_arms.h"
#include "value_pos.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

/* Snapshot only the files the caller named, never a path taken from Ruby
   source. Each is read once so repeated uses all see the same bytes. */
typedef struct { const char *path; char *data; size_t size; int used; } EmbedFile;
static EmbedFile *embeds;
static int nembeds;
/* The reads that could have been embedded and were not selected, warned once each (file:line and path) */
static char **embed_warned;
static int nembed_warned;

int codegen_embed_file(const char *path) {
  if (!path || path[0] != '/') return 0;
  for (int i = 0; i < nembeds; i++)
    if (sp_streq(embeds[i].path, path)) return 1;
  int flags = O_RDONLY;
#ifdef O_NONBLOCK
  flags |= O_NONBLOCK;
#endif
#ifdef O_BINARY
  flags |= O_BINARY;
#endif
  int fd = open(path, flags);
  if (fd < 0) return 0;
  struct stat st;
  int regular = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size >= 0 && st.st_size <= 1024 * 1024;
  FILE *f = regular ? fdopen(fd, "rb") : NULL;
  if (!f) { close(fd); return 0; }
  size_t n = (size_t)st.st_size;
  char *bytes = sp_xmalloc(n + 1);
  int ok = fread(bytes, 1, n + 1, f) == n && !ferror(f);
  fclose(f);
  if (!ok) { free(bytes); return 0; }
  embeds = sp_xrealloc(embeds, sizeof *embeds * (size_t)(nembeds + 1));
  embeds[nembeds++] = (EmbedFile){ path, bytes, n, 0 };
  return 1;
}

/* A selected file no embeddable read used: warned after codegen, as the option then changes nothing */
void codegen_embed_report_unused(void) {
  for (int i = 0; i < nembeds; i++)
    if (!embeds[i].used)
      fprintf(stderr, "spinel: warning: --embed-file=%s: no whole-file read in a required library names it; "
                      "it is not embedded\n", embeds[i].path);
}

/* The selected file a whole-file read's path argument names, or NULL. A read in a required library that names
   another absolute path the same way is told once, with the option that would embed it. */
static const EmbedFile *embed_for_read(Compiler *c, int arg) {
  char *rp = an_library_read_path(c, arg);
  if (!rp) return NULL;
  for (int i = 0; i < nembeds; i++)
    if (sp_streq(embeds[i].path, rp)) {
      free(rp);
      if (!g_unsup.probe) embeds[i].used = 1;
      return &embeds[i];
    }
  /* (only a path the option would take: a regular file of at most 1 MiB there at the build, not /proc's) */
  struct stat st;
  int takes = stat(rp, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= 1024 * 1024 &&
              strncmp(rp, "/proc/", 6) != 0;
  /* (told only to a build that gives the option: one without it reads every file at run time, as CRuby does) */
  if (!g_unsup.probe && takes && nembeds > 0) {
    int ln;
    const char *file = unsup_pos(c, arg, &ln);
    size_t len = strlen(file) + strlen(rp) + 32;
    char *key = sp_xmalloc(len);
    snprintf(key, len, "%s:%d %s", file, ln, rp);
    int seen = 0;
    for (int i = 0; i < nembed_warned && !seen; i++) seen = sp_streq(embed_warned[i], key);
    if (!seen) {
      embed_warned = sp_xrealloc(embed_warned, sizeof *embed_warned * (size_t)(nembed_warned + 1));
      embed_warned[nembed_warned++] = key;
      fprintf(stderr, "spinel: warning: %s:%d reads %s at run time; --embed-file=%s would embed it\n", file, ln, rp, rp);
    }
    else free(key);
  }
  free(rp);
  return NULL;
}

/* Table-driven module / class-method arm dispatch. Each table entry binds a
   Ruby method name and arity range [min_argc, max_argc] (max_argc < 0 for
   unbounded) to either a shared simple emission shape (MOD_*) or a per-module
   op handled by a switch. */
enum {
  MOD_LIT0 = 1,   /* buf_puts(b, arm->fn) */
  MOD_PATH1,      /* arm->fn(emit_path_expr(argv[0])) */
  MOD_PATH2,      /* arm->fn(emit_path_expr(argv[0]), emit_path_expr(argv[1])) */
  MOD_IDENTICAL,  /* File.identical?, which takes an open File by its descriptor */
  MOD_STR1,       /* arm->fn(emit_str_expr(argv[0])) */
  MOD_INT1,       /* arm->fn(emit_int_expr(argv[0])) */
  MOD_INT2,       /* arm->fn(emit_int_expr(argv[0]), emit_int_expr(argv[1])) */
  MOD_BOXED1,     /* arm->fn(emit_boxed(argv[0])) */
  MOD_OP_BASE
};

typedef struct {
  const char *method;
  uint8_t op;
  int8_t min_argc;
  int8_t max_argc;
  const char *fn;
  uint8_t flag;
} ModArm;

static const ModArm *mod_arm_find(const ModArm *tbl, size_t n, const char *s, int argc) {
  for (size_t i = 0; i < n; i++) {
    if (argc >= tbl[i].min_argc && (tbl[i].max_argc < 0 || argc <= tbl[i].max_argc) &&
        sp_streq(s, tbl[i].method))
      return &tbl[i];
  }
  return NULL;
}

#define MOD_ARM_FIND(tbl, s, argc) mod_arm_find((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s), (argc))

/* What takes the boxed argument of a file test: CRuby asks the descriptor of an open File, so its path may
   be another file's by now. The mode bits of a descriptor's path are not the file's on macOS, and those
   tests refuse an open File. */
static const char *path1_slot(const char *fn) {
  static const char *const stat[] = { "sp_file_exist", "sp_file_directory", "sp_file_zero", "sp_file_size", "sp_file_size_q",
                                      "sp_file_mtime", "sp_file_atime", "sp_file_ctime", "sp_file_birthtime", "sp_file_socket",
                                      "sp_file_blockdev", "sp_file_chardev", "sp_file_owned", "sp_file_grpowned", NULL };
  static const char *const mode[] = { "sp_file_setuid", "sp_file_setgid", "sp_file_sticky", "sp_file_world_readable",
                                      "sp_file_world_writable", NULL };
  for (int i = 0; stat[i]; i++) if (sp_streq(fn, stat[i])) return "sp_poly_arg_stat_path";
  for (int i = 0; mode[i]; i++) if (sp_streq(fn, mode[i])) return "sp_poly_arg_mode_path";
  return "sp_poly_arg_path";
}

static int emit_mod_simple_arm(Compiler *c, const ModArm *arm, const int *argv, Buf *b) {
  switch (arm->op) {
  case MOD_LIT0:   buf_puts(b, arm->fn); return 1;
  case MOD_PATH1:  buf_printf(b, "%s(", arm->fn); emit_path_expr_slot(c, argv[0], path1_slot(arm->fn), b); buf_puts(b, ")"); return 1;
  case MOD_IDENTICAL: {
    int io = 0;
    for (int k = 0; k < 2; k++) io |= yield_site_type(c, argv[k]) == TY_POLY || repr_as_ty(c, argv[k]) == TY_IO;
    if (!io) { buf_printf(b, "%s(", arm->fn); emit_path_expr(c, argv[0], b); buf_puts(b, ", "); emit_path_expr(c, argv[1], b); buf_puts(b, ")"); return 1; }
    int t = ++g_tmp;
    buf_puts(b, "({ ");
    for (int k = 0; k < 2; k++) {
      Buf x = {0};
      if (yield_site_type(c, argv[k]) == TY_POLY || repr_as_ty(c, argv[k]) == TY_IO) emit_boxed(c, argv[k], &x);
      else { buf_puts(&x, "sp_box_str_new("); emit_path_expr(c, argv[k], &x); buf_puts(&x, ")"); }
      buf_printf(b, "sp_RbVal _id%d_%d = %s; SP_GC_ROOT_RBVAL(_id%d_%d); ", k, t, x.p, k, t);
      free(x.p);
    }
    buf_printf(b, "sp_file_identical_boxed(_id0_%d, _id1_%d); })", t, t);
    return 1;
  }
  case MOD_PATH2:  buf_printf(b, "%s(", arm->fn); emit_path_expr(c, argv[0], b); buf_puts(b, ", "); emit_path_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
  case MOD_STR1:   buf_printf(b, "%s(", arm->fn); emit_str_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
  case MOD_INT1:   buf_printf(b, "%s(", arm->fn); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
  case MOD_INT2:   buf_printf(b, "%s(", arm->fn); emit_int_expr(c, argv[0], b); buf_puts(b, ", "); emit_int_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
  case MOD_BOXED1: buf_printf(b, "%s(", arm->fn); emit_boxed(c, argv[0], b); buf_puts(b, ")"); return 1;
  default: return 0;
  }
}

/* Process.spawn's in/out/err slots, pushed onto _t<topts> in order. The
   runtime finds each slot's value under its own key or a group key such as
   [:out, :err]; a later slot of a group reuses the descriptor its first slot
   resolved, so a grouped filename is opened once and the slots share one
   file offset. */
static void emit_spawn_fd_options(Buf *b, int tkv, int tfd, int tth, int topts, int town) {
  for (int i = 0; i < 3; i++) {
    buf_printf(b,
      "{ sp_RbVal _t%d; sp_bool _t%d; int _prior; sp_RbVal _o = _t%d; int *_ow = _t%d; "
      "_t%d = sp_process_redirect_value(_t%d, %d, &_t%d, &_prior); "
      "if (_t%d) { if (_prior >= 0) sp_PolyArray_push(_t%d, _t%d->data[_prior]);\nelse { "
      "  sp_RbVal _v = _t%d; sp_process_fd_value_check(_v, _t%d); "
      "  if (_v.tag == SP_TAG_NIL) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(-1)); "
      "  }\nelse if (_v.tag == SP_TAG_BOOL && !_v.v.i) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(-1)); "
      "  }\nelse if (_v.tag == SP_TAG_INT) { "
      "    sp_PolyArray_push(_t%d, _v.v.i >= 0 && _v.v.i <= 2 ? sp_box_int(sp_process_dup_std((int)_v.v.i, %d, _t%d)) : _v); "   /* (a descriptor of this process: a copy, as the redirects of the other slots do not reach it) */
      "  }\nelse if (_v.tag == SP_TAG_OBJ && _v.cls_id == SP_BUILTIN_IO && _v.v.p) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(sp_process_io_fileno((sp_File*)_v.v.p, _t%d))); "
      "  }\nelse if (sp_rbval_is_string(_v)) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(sp_process_open_redirect(sp_rbval_string_bytes(_v), %d, _t%d))); "
      "  }\nelse if (sp_rbval_is_array(_v) && sp_poly_length(_v) >= 1 && sp_rbval_is_string(sp_poly_arr_get(_v, 0))) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(sp_process_open_redirect_array(_v, %d, _t%d))); "
      "  }\nelse if (_v.tag == SP_TAG_OBJ && _v.cls_id == SP_BUILTIN_POLY_ARRAY) { "
      "    sp_PolyArray *_a = (sp_PolyArray*)_v.v.p; "
      "    if (_a->len >= 2 && _a->data[0].tag == SP_TAG_SYM "
      "        && _a->data[0].v.i == sp_sym_intern(\"child\")) { "
      "      sp_RbVal _fdv = _a->data[1]; "
      "      if (_fdv.tag == SP_TAG_SYM) { "
      "        if (_fdv.v.i == sp_sym_intern(\"out\")) { "
      "          sp_process_child_fd_check(_o, 1, %d, _ow); sp_PolyArray_push(_t%d, sp_box_int(-101)); "
      "        }\nelse if (_fdv.v.i == sp_sym_intern(\"err\")) { "
      "          sp_process_child_fd_check(_o, 2, %d, _ow); sp_PolyArray_push(_t%d, sp_box_int(-102)); "
      "        }\nelse if (_fdv.v.i == sp_sym_intern(\"in\")) { "
      "          sp_process_child_fd_check(_o, 0, %d, _ow); sp_PolyArray_push(_t%d, sp_box_int(-100)); "
      "        }\nelse { "
      "          sp_process_spawn_fail(_t%d, \"ArgumentError\", \"wrong exec redirect\"); "
      "        } "
      "      }\nelse if (_fdv.tag == SP_TAG_INT) { "
      "        sp_process_fd_past_check(_fdv, _t%d, \"wrong exec redirect\"); "
      "        sp_process_child_fd_check(_o, (int)_fdv.v.i, %d, _ow); sp_PolyArray_push(_t%d, sp_box_int(-100 - (int)_fdv.v.i)); "
      "      }\nelse { "
      "        sp_process_spawn_fail(_t%d, \"ArgumentError\", \"wrong exec redirect\"); "
      "      } "
      "    }\nelse { "
      "      sp_process_spawn_fail(_t%d, \"ArgumentError\", \"bad child-array shape\"); "
      "    } "
      "  }\nelse if (_v.tag == SP_TAG_SYM && _v.v.i == sp_sym_intern(\"close\")) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(-2)); "   /* :close: the child's descriptor is closed (SP_SPAWN_FD_CLOSE) */
      "  }\nelse if (_v.tag == SP_TAG_SYM && (_v.v.i == sp_sym_intern(\"in\") || _v.v.i == sp_sym_intern(\"out\") || _v.v.i == sp_sym_intern(\"err\"))) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(sp_process_dup_std(_v.v.i == sp_sym_intern(\"in\") ? 0 : _v.v.i == sp_sym_intern(\"out\") ? 1 : 2, %d, _t%d))); "   /* :in, :out, :err: the parent's descriptor of that name */
      "  }\nelse { "
      "    { const char *_rs = _v.tag == SP_TAG_SYM ? sp_sym_name_str((sp_sym)_v.v.i) : NULL; "   /* a Symbol names itself, as CRuby's message does; */
      "      sp_process_spawn_fail(_t%d, \"ArgumentError\", !_rs ? \"wrong exec redirect action\" : "   /* a name with a NUL is CRuby's error for that */
      "        sp_str_byte_len(_rs) != (sp_int)strlen(_rs) ? \"string contains null byte\" : "
      "        sp_sprintf(\"wrong exec redirect symbol: %%s\", _rs)); } "
      "  } "
      "}}\nelse { sp_PolyArray_push(_t%d, sp_box_int(-1)); } }",
      tkv,
      tfd,
      tth,
      town,
      tkv,
      tth,
      i,
      tfd,
      tfd,
      topts,
      topts,
      tkv,
      town,
      topts,
      topts,
      topts,
      i,
      town,
      topts,
      town,
      topts,
      i,
      town,
      topts,
      i,
      town,
      i,
      topts,
      i,
      topts,
      i,
      topts,
      town,
      town,
      i,
      topts,
      town,
      town,
      topts,
      topts,
      i,
      town,
      town,
      topts);
  }
}

/* File.join's scalar and flattened routes keep their operands alive
   across every later argument, including argument setup emitted in g_pre. */
static void emit_file_join_args(Compiler *c, const int *argv, int argc, int boxed, Buf *b) {
  int literals = !boxed;
  for (int i = 0; i < argc; i++)
    if (nt_kind(c->nt, argv[i]) != NK_StringNode) literals = 0;
  if (literals) {
    buf_puts(b, "sp_file_join((const char*[]){");
    for (int i = 0; i < argc; i++) { if (i) buf_puts(b, ", "); emit_path_expr(c, argv[i], b); }
    if (!argc) buf_puts(b, "(const char*)0");
    buf_printf(b, "}, %d)", argc);
    return;
  }
  buf_puts(b, "({ ");
  int first = emit_rooted_arg_list(c, argv, argc,
                                    boxed ? ROOT_ARG_BOXED : ROOT_ARG_PATH, NULL, b);
  buf_printf(b, "%s((%s[]){", boxed ? "sp_file_join_vals" : "sp_file_join",
             boxed ? "sp_RbVal" : "const char *");
  for (int i = 0; i < argc; i++) buf_printf(b, "%s_t%d", i ? ", " : "", first + i);
  if (!argc) buf_puts(b, "(const char *)0");
  buf_printf(b, "}, %d); })", argc);
}

/* Dir.glob(pattern, base:, sort:, flags:): a pattern or an Array of them,
   with any of the keywords; one String pattern with a lone base: keeps its
   own route. The pattern and the keyword values are evaluated once, in source
   order, and handed boxed to sp_dir_glob_keywords, which reads them. */
static int emit_dir_glob_options(Compiler *c, int pattern, int kwh, int flags, Buf *b) {
  const NodeTable *nt = c->nt;
  int en = 0; const int *els = nt_arr(nt, kwh, "elements", &en);
  if (en < 1 || en > 3 || nt_kind(nt, pattern) == NK_SplatNode) return 0;
  /* a boxed pattern may hold an Array of patterns, which the runtime reads */
  int many = ty_is_array(repr_as_ty(c, pattern)) || nt_kind(nt, pattern) == NK_ArrayNode ||
             repr_of(c, pattern).kind == RK_BOXED;
  int nodes[5], n = 1, bi = -1, si = -1, fi = -1;
  nodes[0] = pattern;
  if (flags >= 0) { fi = n; nodes[n++] = flags; }
  for (int k = 0; k < en; k++) {
    if (nt_kind(nt, els[k]) != NK_AssocNode) return 0;
    int key = nt_ref(nt, els[k], "key"), val = nt_ref(nt, els[k], "value");
    const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    if (!kn || val < 0) return 0;
    if (sp_streq(kn, "base")) bi = n;
    else if (sp_streq(kn, "sort")) si = n;
    else if (sp_streq(kn, "flags")) fi = n;  /* over a positional flags, as CRuby reads it */
    else return 0;
    nodes[n++] = val;
  }
  if (si < 0 && fi < 0 && !many) return 0;
  buf_puts(b, "({ ");
  int first = emit_rooted_arg_list(c, nodes, n, ROOT_ARG_BOXED, NULL, b);
  buf_printf(b, "sp_dir_glob_keywords(_t%d", first);
  int slot[3] = { bi, fi, si };
  for (int k = 0; k < 3; k++) {
    if (slot[k] >= 0) buf_printf(b, ", _t%d", first + slot[k]);
    else buf_puts(b, ", sp_box_nil()");
    if (k > 0) buf_printf(b, ", %d", slot[k] >= 0);
  }
  buf_puts(b, "); })");
  return 1;
}

/* realdirpath takes (path, base), while join consumes (base, path).
   Hold the values in Ruby's order before reversing the slots. */
static void emit_file_realdirpath2(Compiler *c, const int *argv, Buf *b) {
  buf_puts(b, "({ ");
  int first = emit_rooted_arg_list(c, argv, 2, ROOT_ARG_PATH, NULL, b);
  buf_printf(b, "sp_file_realdirpath(sp_file_join((const char *[]){_t%d, _t%d}, 2)); })",
             first + 1, first);
}

/* DOTMATCH applies to each pattern when the argument is an Array. */
static void emit_dir_glob_dot(Compiler *c, int pattern, Buf *b) {
  if (nt_kind(c->nt, pattern) == NK_ArrayNode || ty_is_array(repr_as_ty(c, pattern))) {
    buf_puts(b, "sp_dir_glob_multi_dot("); emit_boxed(c, pattern, b);
  }
  else if (repr_of(c, pattern).kind == RK_BOXED) {
    buf_puts(b, "sp_dir_glob_dot_boxed("); emit_boxed(c, pattern, b);
  }
  else { buf_puts(b, "sp_dir_glob_dot("); emit_path_expr(c, pattern, b); }
  buf_puts(b, ")");
}

/* the class methods of File / FileTest, Dir and Time */
/* The encoding a `File.read` options hash names, when that is all it
   names (`encoding:`, `external_encoding:`, `internal_encoding:`):
   KWH_ENC_UTF8 for Encoding::UTF_8 or "UTF-8" -- Spinel's text is UTF-8
   already, so it reads as the call without it does -- and KWH_ENC_BINARY
   for an external Encoding::BINARY / ASCII_8BIT or "BINARY" / "ASCII-8BIT",
   which reads as File.binread does. KWH_ENC_NONE for any other hash. */
enum { KWH_ENC_NONE, KWH_ENC_UTF8, KWH_ENC_BINARY, KWH_ENC_DEFAULT };

static int kwh_enc_value(const NodeTable *nt, int v) {
  if (v < 0) return KWH_ENC_NONE;
  NodeKind vk = nt_kind(nt, v);
  if (vk == NK_StringNode) {
    const char *sv = nt_str(nt, v, "content");
    if (!sv) return KWH_ENC_NONE;
    if (strcasecmp(sv, "UTF-8") == 0) return KWH_ENC_UTF8;
    if (strcasecmp(sv, "BINARY") == 0 || strcasecmp(sv, "ASCII-8BIT") == 0)
      return KWH_ENC_BINARY;
    return KWH_ENC_NONE;
  }
  if (vk == NK_ConstantPathNode) {
    int par = nt_ref(nt, v, "parent");
    const char *cn = nt_str(nt, v, "name");
    if (!cn || par < 0 || nt_kind(nt, par) != NK_ConstantReadNode ||
        !nt_name_is(nt, par, SYM_ENCODING_CLS)) return KWH_ENC_NONE;
    static const struct { const char *c; int enc; } enc_consts[] = {
      {"UTF_8", KWH_ENC_UTF8},
      {"BINARY", KWH_ENC_BINARY},
      {"ASCII_8BIT", KWH_ENC_BINARY},
    };
    for (size_t i = 0; i < sizeof(enc_consts) / sizeof(enc_consts[0]); i++)
      if (sp_streq(enc_consts[i].c, cn)) return enc_consts[i].enc;
  }
  return KWH_ENC_NONE;
}

static int kwh_read_encoding(const NodeTable *nt, int kwh) {
  if (kwh < 0 || nt_kind(nt, kwh) != NK_KeywordHashNode) return KWH_ENC_NONE;
  int en = 0; const int *els = nt_arr(nt, kwh, "elements", &en);
  if (en == 0) return KWH_ENC_NONE;
  /* (`encoding:` is ignored beside external_encoding: or internal_encoding:) */
  int enc = KWH_ENC_NONE, ext = KWH_ENC_NONE, dedicated = 0;
  for (int i = 0; i < en; i++) {
    if (nt_kind(nt, els[i]) != NK_AssocNode) return KWH_ENC_NONE;
    int k = nt_ref(nt, els[i], "key"), v = nt_ref(nt, els[i], "value");
    const char *kn = k >= 0 && nt_kind(nt, k) == NK_SymbolNode ? nt_str(nt, k, "value") : NULL;
    if (!kn || (!sp_streq(kn, "encoding") && !sp_streq(kn, "external_encoding") &&
                !sp_streq(kn, "internal_encoding"))) return KWH_ENC_NONE;
    int e = kwh_enc_value(nt, v);
    /* an internal BINARY transcodes; only the external one retags */
    if (e == KWH_ENC_BINARY && sp_streq(kn, "internal_encoding"))
      return KWH_ENC_NONE;
    if (e == KWH_ENC_NONE) return KWH_ENC_NONE;
    /* an internal UTF-8 converts nothing: the external encoding is the
       read's, KWH_ENC_DEFAULT (Encoding.default_external) with none given */
    if (sp_streq(kn, "internal_encoding")) { dedicated = 1; continue; }
    if (sp_streq(kn, "external_encoding")) { dedicated = 1; ext = e; continue; }
    enc = e;
  }
  if (dedicated) return ext != KWH_ENC_NONE ? ext : KWH_ENC_DEFAULT;
  return enc;
}

/* File.open / File.new's operands, as the open arm reads them: the path,
   the mode node (mode: or the second positional), the mode spelled as a
   String (str_mode, -1 for "r"), the permission bits (-1 for none), how the
   mode is decided (int_mode: a flag word; poly_mode: at run time), and the
   encoding: a literal one (enc_lit, KWH_ENC_*) or the node read at run time
   (enc_rt, -1 for none). */
typedef struct {
  int path, mode, str_mode, perm, int_mode, poly_mode, enc_lit, enc_rt;
} FileOpenSite;

/* The permission bits, an sp_oint (nil is CRuby's default) */
static void emit_perm_expr(Compiler *c, int n, Buf *b) {
  TyKind t = yield_site_type(c, n);
  if (t == TY_POLY) { buf_puts(b, "sp_poly_arg_perm("); emit_expr(c, n, b); buf_puts(b, ")"); }
  /* (one of another kind -- a String -- is CRuby's TypeError, as a boxed one's is) */
  else if (t != TY_INT && t != TY_NIL) { buf_puts(b, "sp_poly_arg_perm("); emit_boxed(c, n, b); buf_puts(b, ")"); }
  else emit_oint_expr(c, n, TY_INT, b);
}

/* The open itself, an sp_File * */
static void emit_file_open(Compiler *c, const FileOpenSite *s, Buf *b) {
  if (s->poly_mode) {
    buf_puts(b, "sp_File_open_val(");
    emit_path_expr(c, s->path, b); buf_puts(b, ", ");
    emit_boxed(c, s->mode, b); buf_puts(b, ", ");
    if (s->perm >= 0) emit_perm_expr(c, s->perm, b); else buf_puts(b, "sp_oint_nil()");
    buf_puts(b, ")");
  }
  else if (s->int_mode) {
    buf_puts(b, s->perm >= 0 ? "sp_File_open_flags_perm(" : "sp_File_open_flags(");
    emit_path_expr(c, s->path, b); buf_puts(b, ", ");
    emit_int_expr(c, s->mode, b);
    if (s->perm >= 0) { buf_puts(b, ", "); emit_perm_expr(c, s->perm, b); }
    buf_puts(b, ")");
  }
  else {
    /* the path and mode are const char * slots: a String reached through a
       poly binding -- a String ivar the fixpoint widened, an untyped
       accessor -- would otherwise go in as a raw sp_RbVal (#3385). Identity
       for a real String. */
    buf_puts(b, s->perm >= 0 ? "sp_File_open_perm(" : "sp_File_open(");
    emit_path_expr(c, s->path, b); buf_puts(b, ", ");
    if (s->str_mode >= 0) emit_str_expr(c, s->str_mode, b);
    else buf_puts(b, "\"r\"");
    if (s->perm >= 0) { buf_puts(b, ", "); emit_perm_expr(c, s->perm, b); }
    buf_puts(b, ")");
  }
}

/* The open with its encoding: one read at run time is read after the
   open, which is rooted while boxing the value allocates. */
static void emit_file_open_enc(Compiler *c, const FileOpenSite *s, Buf *b) {
  if (s->enc_rt >= 0) {
    int te = ++g_tmp;
    buf_printf(b, "({ sp_File *_t%d = ", te); emit_file_open(c, s, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_File_with_enc_val(_t%d, ", te, te);
    emit_boxed(c, s->enc_rt, b); buf_puts(b, "); })");
  }
  else {
    if (s->enc_lit) buf_puts(b, "sp_File_with_enc(");
    emit_file_open(c, s, b);
    if (s->enc_lit) buf_printf(b, ", %d)", s->enc_lit);
  }
}

static void emit_file_write_head(Compiler *c, const char *fn, const int *argv, Buf *b) {
  buf_printf(b, "%s(", fn); emit_path_expr(c, argv[0], b); buf_puts(b, ", "); emit_to_s_expr(c, argv[1], b);
}

static int emit_file_class_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int rcore, int argc, const int *argv) {
  enum {
    FOP_BASENAME2 = MOD_OP_BASE, FOP_READ, FOP_PIPE_P, FOP_REALDIRPATH2, FOP_PATH_ID,
    FOP_EXPAND_PATH, FOP_ABSOLUTE_PATH, FOP_CHOWN, FOP_FNMATCH, FOP_DIRNAME2, FOP_CHMOD, FOP_TRUNCATE,
    FOP_WRITE, FOP_EXISTS_REMOVED, FOP_MKFIFO, FOP_UMASK, FOP_UTIME, FOP_FILE_P,
    FOP_DELETE, FOP_RENAME, FOP_JOIN, FOP_READLINES
  };
  static const ModArm k_file_arms[] = {
    /* 1-arg path -> runtime helper (emit_path_expr coerces poly / nullable-string
       paths and invokes #to_path on user objects, #3262, #2775, #2774, #3005) */
    {"basename", MOD_PATH1, 1, 1, "sp_file_basename", 0}, {"dirname", MOD_PATH1, 1, 1, "sp_file_dirname", 0},
    {"extname", MOD_PATH1, 1, 1, "sp_file_extname", 0}, {"ftype", MOD_PATH1, 1, 1, "sp_file_ftype", 0},
    {"writable?", MOD_PATH1, 1, 1, "sp_file_writable", 0}, {"executable?", MOD_PATH1, 1, 1, "sp_file_executable", 0},
    {"size?", MOD_PATH1, 1, 1, "sp_file_size_q", 0}, {"atime", MOD_PATH1, 1, 1, "sp_file_atime", 0},
    {"ctime", MOD_PATH1, 1, 1, "sp_file_ctime", 0}, {"birthtime", MOD_PATH1, 1, 1, "sp_file_birthtime", 0},
    {"realpath", MOD_PATH1, 1, 1, "sp_file_realpath", 0}, {"realdirpath", MOD_PATH1, 1, 1, "sp_file_realdirpath", 0},
    {"stat", MOD_PATH1, 1, 1, "sp_file_stat_handle", 0}, {"lstat", MOD_PATH1, 1, 1, "sp_file_lstat_handle", 0},
    {"split", MOD_PATH1, 1, 1, "sp_file_split", 0}, {"absolute_path?", MOD_PATH1, 1, 1, "sp_file_absolute_path_p", 0},
    {"exist?", MOD_PATH1, 1, 1, "sp_file_exist", 0}, {"readable?", MOD_PATH1, 1, 1, "sp_file_readable", 0},
    {"readable_real?", MOD_PATH1, 1, 1, "sp_file_readable_real", 0}, {"writable_real?", MOD_PATH1, 1, 1, "sp_file_writable_real", 0},
    {"executable_real?", MOD_PATH1, 1, 1, "sp_file_executable_real", 0}, {"directory?", MOD_PATH1, 1, 1, "sp_file_directory", 0},
    {"zero?", MOD_PATH1, 1, 1, "sp_file_zero", 0}, {"empty?", MOD_PATH1, 1, 1, "sp_file_zero", 0},
    {"symlink?", MOD_PATH1, 1, 1, "sp_file_symlink", 0}, {"owned?", MOD_PATH1, 1, 1, "sp_file_owned", 0},
    {"grpowned?", MOD_PATH1, 1, 1, "sp_file_grpowned", 0}, {"setuid?", MOD_PATH1, 1, 1, "sp_file_setuid", 0},
    {"setgid?", MOD_PATH1, 1, 1, "sp_file_setgid", 0}, {"sticky?", MOD_PATH1, 1, 1, "sp_file_sticky", 0},
    {"socket?", MOD_PATH1, 1, 1, "sp_file_socket", 0}, {"blockdev?", MOD_PATH1, 1, 1, "sp_file_blockdev", 0},
    {"chardev?", MOD_PATH1, 1, 1, "sp_file_chardev", 0}, {"world_readable?", MOD_PATH1, 1, 1, "sp_file_world_readable", 0},
    {"world_writable?", MOD_PATH1, 1, 1, "sp_file_world_writable", 0}, {"readlink", MOD_PATH1, 1, 1, "sp_file_readlink", 0},
    {"mtime", MOD_PATH1, 1, 1, "sp_file_mtime", 0}, {"size", MOD_PATH1, 1, 1, "sp_file_size", 0},
    /* 2-arg (path, path) -> runtime helper */
    {"identical?", MOD_IDENTICAL, 2, 2, "sp_file_identical", 0}, {"symlink", MOD_PATH2, 2, 2, "sp_file_do_symlink", 0},
    {"link", MOD_PATH2, 2, 2, "sp_file_do_link", 0},
    /* specialized arms */
    {"basename", FOP_BASENAME2, 2, 2, NULL, 0}, {"read", FOP_READ, 1, -1, NULL, 0},
    {"binread", FOP_READ, 1, 3, NULL, 1}, {"pipe?", FOP_PIPE_P, 1, 1, NULL, 0},
    {"realdirpath", FOP_REALDIRPATH2, 2, 2, NULL, 0}, {"path", FOP_PATH_ID, 1, 1, NULL, 0},
    {"absolute_path", FOP_ABSOLUTE_PATH, 1, 2, NULL, 0}, {"expand_path", FOP_EXPAND_PATH, 1, 2, NULL, 0},
    {"chown", FOP_CHOWN, 2, -1, "sp_file_chown", 0}, {"lchown", FOP_CHOWN, 2, -1, "sp_file_lchown", 0}, {"fnmatch", FOP_FNMATCH, 2, -1, NULL, 0},
    {"fnmatch?", FOP_FNMATCH, 2, -1, NULL, 0}, {"dirname", FOP_DIRNAME2, 2, 2, NULL, 0},
    {"chmod", FOP_CHMOD, 1, -1, "sp_file_chmod", 0}, {"lchmod", FOP_CHMOD, 1, -1, "sp_file_lchmod", 0}, {"truncate", FOP_TRUNCATE, 2, 2, NULL, 0},
    {"write", FOP_WRITE, 2, 4, NULL, 0}, {"binwrite", FOP_WRITE, 2, 4, NULL, 0},
    {"exists?", FOP_EXISTS_REMOVED, 1, 1, NULL, 0}, {"mkfifo", FOP_MKFIFO, 1, 2, NULL, 0},
    {"umask", FOP_UMASK, 0, 1, NULL, 0}, {"utime", FOP_UTIME, 3, -1, NULL, 0},
    {"lutime", FOP_UTIME, 3, -1, NULL, 1}, {"file?", FOP_FILE_P, 1, 1, NULL, 0},
    {"delete", FOP_DELETE, 0, -1, NULL, 0}, {"unlink", FOP_DELETE, 0, -1, NULL, 0},
    {"rename", FOP_RENAME, 2, 2, NULL, 0}, {"join", FOP_JOIN, 0, -1, NULL, 0},
    {"readlines", FOP_READLINES, 1, -1, NULL, 0},
  };
  {
    const ModArm *arm = MOD_ARM_FIND(k_file_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      switch (arm->op) {
      case FOP_BASENAME2:
        buf_puts(b, "sp_file_basename2("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        emit_str_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
      case FOP_READ: {
        int is_bin = arm->flag;
        int read_bin = 0, read_utf8 = 0;
        if (!is_bin && argc >= 2 && nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode) {
          int enc = kwh_read_encoding(nt, argv[argc - 1]);
          if (enc == KWH_ENC_NONE) {
            unsupported_feature(c, id, "File.read with options other than an "
                                "encoding (UTF-8 or BINARY) is not supported");
            buf_puts(b, "\"\"");
            return 1;
          }
          read_bin = enc == KWH_ENC_BINARY;
          read_utf8 = enc == KWH_ENC_UTF8;
          argc--;
        }
        if (argc == 1) {
          /* binread answers BYTES (CRuby names them ASCII-8BIT); read answers text */
          int bin_r = is_bin || read_bin;
          const EmbedFile *emb = embed_for_read(c, argv[0]);
          if (emb) {
            /* Each read returns a fresh String, including for empty files. */
            buf_puts(b, "({ const char *_data = sp_str_from_bytes(\"");
            emit_c_escaped_n(b, emb->data, emb->size);
            buf_printf(b, "\", %zu); ", emb->size);
            if (bin_r) buf_puts(b, "sp_str_as_binary(_data); })");
            else if (read_utf8) buf_puts(b, "_data; })");
            else buf_puts(b, "sp_enc_default_ext_bin ? sp_str_as_binary(_data) : _data; })");
            return 1;
          }
          /* an encoding: of UTF-8 is that whatever Encoding.default_external is */
          if (bin_r) buf_puts(b, "sp_str_as_binary(");
          else if (read_utf8) buf_puts(b, "sp_str_as_text(");
          buf_puts(b, "sp_file_read("); emit_path_expr(c, argv[0], b); buf_puts(b, ")");
          if (bin_r || read_utf8) buf_puts(b, ")");
          return 1;
        }
        /* File.read(path, length) -> the first length bytes (#2776), and
           File.read(path, length, offset) -> length bytes from offset; a nil
           length is "the rest of the file", as CRuby. The arguments are
           evaluated into temporaries in source order: C leaves the order of
           a call's arguments unspecified. */
        if (argc == 2 || argc == 3) {
          int bin_r = is_bin || read_bin;
          int tp = ++g_tmp, tl = ++g_tmp, to = ++g_tmp, tr = ++g_tmp;
          if (bin_r) buf_puts(b, "sp_str_as_binary(");
          buf_printf(b, "({ const char *_t%d = ", tp); emit_path_expr(c, argv[0], b);
          /* a length of a kind no Integer converts from (a String buffer handed
             to IO.read, as an `io.read(n, buf)` on a receiver that may be the
             class IO compiles) raises as the Integer slot does, where CRuby
             converts it: after the offset and after the file is opened */
          TyKind lt = repr_as_ty(c, argv[1]);
          const char *lbad = conv_wrong_cls_name(lt);
          if (lt == TY_BOOL || (lbad && !ty_is_numeric(lt))) {
            /* read converts and checks the offset, then opens; binread opens,
               then converts the offset and seeks to it (EINVAL for a negative
               one); both convert the length last */
            int bin_m = is_bin;
            buf_printf(b, "; SP_GC_ROOT_STR(_t%d); ", tp);
            if (bin_m) buf_printf(b, "sp_file_read_open_check(_t%d); ", tp);
            if (argc == 3) {
              buf_printf(b, "sp_int _t%d = ", to);
              TyKind ot = repr_as_ty(c, argv[2]);
              if (bin_m && (ty_is_string(ot))) {
                buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[2], b);
                buf_puts(b, "); sp_raise_cls(\"TypeError\", \"no implicit conversion from string\"); (sp_int)0; })");
              }
              else if (bin_m) emit_int_expr_offt(c, argv[2], b);
              else emit_int_expr(c, argv[2], b);
              buf_printf(b, "; sp_file_read_offset_check(_t%d, _t%d, %d); ", tp, to, bin_m);
            }
            if (!bin_m) buf_printf(b, "sp_file_read_open_check(_t%d); ", tp);
            buf_printf(b, "sp_oint _t%d = sp_oint_of(", tl);
            emit_int_expr(c, argv[1], b);
            buf_printf(b, "); (void)_t%d; (const char *)0; })", tl);
            if (bin_r) buf_puts(b, ")");
            return 1;
          }
          buf_printf(b, "; SP_GC_ROOT_STR(_t%d); sp_oint _t%d = ", tp, tl);
          if (lt == TY_POLY || ty_is_array(lt) || ty_is_hash(lt) || is_empty_array_lit(c->nt, argv[1])) {
            /* a boxed length, or a list (`one.read(input, [])` on a receiver
               that may be the class File): nil reads the rest, an Integer is the length, and
               anything else raises as the Integer slot does (a numeric String
               too), after the open as CRuby converts it */
            int tv = ++g_tmp;
            buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, argv[1], b);
            /* (a Float converts, so the read itself opens the file once; only a length that will be
               rejected opens it first, for the missing file's error) */
            buf_printf(b, "; _t%d.tag == SP_TAG_NIL ? sp_oint_nil() : _t%d.tag == SP_TAG_INT ? sp_oint_of(_t%d.v.i)"
                          " : _t%d.tag == SP_TAG_FLT ? sp_oint_of(sp_poly_arg_int_chk(_t%d))"
                          " : (sp_file_read_open_check(_t%d), sp_oint_of(sp_poly_arg_int_chk(_t%d))); })",
                       tv, tv, tv, tv, tv, tp, tv);
          }
          else emit_oint_expr(c, argv[1], TY_INT, b);
          TyKind ot = argc == 3 ? repr_as_ty(c, argv[2]) : TY_INT;
          if (argc == 3 && (ot == TY_NIL || ot == TY_POLY || (ot == TY_INT && repr_opt_producer(c, argv[2])))) {
            /* (a nil offset reads from the start, as CRuby's does) */
            buf_printf(b, "; sp_oint _t%d = ", to); emit_oint_expr(c, argv[2], TY_INT, b);
            buf_printf(b, "; const char *_t%d = _t%d.nil ? sp_file_read_o(_t%d, _t%d) : sp_file_read_at_o(_t%d, _t%d, _t%d.v); ",
                       tr, to, tp, tl, tp, tl, to);
          }
          else if (argc == 3) {
            buf_printf(b, "; sp_int _t%d = ", to); emit_int_expr(c, argv[2], b);
            buf_printf(b, "; const char *_t%d = sp_file_read_at_o(_t%d, _t%d, _t%d); ", tr, tp, tl, to);
          }
          else buf_printf(b, "; const char *_t%d = sp_file_read_o(_t%d, _t%d); ", tr, tp, tl);
          /* an encoding: of UTF-8 is a nil length's; a read with a length is bytes */
          if (read_utf8 && !bin_r) buf_printf(b, "_t%d.nil ? sp_str_as_text(_t%d) : _t%d; })", tl, tr, tr);
          else buf_printf(b, "_t%d; })", tr);
          if (bin_r) buf_puts(b, ")");
          return 1;
        }
        break;
      }
      case FOP_PIPE_P: {
        /* an IO value is tested by its descriptor, as CRuby's rb_stat does once
           #to_io has given it one (an object with #to_io is not converted here) */
        TyKind pt = repr_as_ty(c, argv[0]);
        if (pt == TY_IO) {
          buf_puts(b, "sp_file_pipe_io("); emit_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
        }
        if (pt == TY_POLY || yield_site_type(c, argv[0]) == TY_POLY) {
          int tv = ++g_tmp;
          buf_puts(b, "({ "); emit_root_boxed_node(c, argv[0], tv, " ", b);
          buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO ? sp_file_pipe_io((sp_File *)_t%d.v.p) : sp_file_pipe(sp_poly_arg_path(_t%d)); })", tv, tv, tv, tv);
          return 1;
        }
        buf_puts(b, "sp_file_pipe("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
      }
      case FOP_REALDIRPATH2:
        emit_file_realdirpath2(c, argv, b); return 1;
      case FOP_PATH_ID:
        /* the identity is only for path-like values: File.path(nil) raises */
        emit_path_expr(c, argv[0], b); return 1;
      case FOP_EXPAND_PATH: case FOP_ABSOLUTE_PATH:
        buf_puts(b, arm->op == FOP_EXPAND_PATH ? "sp_file_expand_path(" : "sp_file_absolute_path("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        if (argc == 2) emit_path_expr(c, argv[1], b); else buf_puts(b, "(const char *)0");
        buf_puts(b, ")"); return 1;
      case FOP_CHOWN:  /* File.chown(uid, gid, *paths); nil id -> -1 (#2987) */
      case FOP_CHMOD: {  /* File.chmod(mode, *paths) */
        int ids = arm->op == FOP_CHOWN ? 2 : 1, splat = 0;
        for (int k = 0; k < argc; k++) if (nt_kind(nt, argv[k]) == NK_SplatNode) splat = 1;
        if (splat) break;
        int td = ++g_tmp;
        buf_puts(b, "({ ");
        for (int k = 0; k < ids; k++) {
          buf_printf(b, "sp_int _id_%d_%d = ", td, k);
          if (ids == 2) emit_chown_id(c, argv[k], b); else emit_int_expr(c, argv[k], b);
          buf_puts(b, "; ");
        }
        /* every path is evaluated and checked before the first is changed,
           as for File.delete below */
        for (int k = ids; k < argc; k++) {
          buf_printf(b, "const char *_path_%d_%d = ", td, k); emit_path_expr(c, argv[k], b);
          buf_printf(b, "; SP_GC_ROOT_STR(_path_%d_%d); ", td, k);
        }
        for (int k = ids; k < argc; k++) buf_printf(b, "sp_file_path_check(_path_%d_%d); ", td, k);
        for (int k = ids; k < argc; k++) {
          if (ids == 2) buf_printf(b, "%s(_path_%d_%d, _id_%d_0, _id_%d_1); ", arm->fn, td, k, td, td);
          else buf_printf(b, "%s(_id_%d_0, _path_%d_%d); ", arm->fn, td, td, k);
        }
        buf_printf(b, "(sp_int)%d; })", argc - ids); return 1;
      }
      case FOP_FNMATCH:
        buf_puts(b, "sp_file_fnmatch("); emit_str_expr(c, argv[0], b); buf_puts(b, ", ");
        emit_path_expr(c, argv[1], b); buf_puts(b, ", ");
        if (argc >= 3) emit_int_expr(c, argv[2], b); else buf_puts(b, "0");
        buf_puts(b, ")"); return 1;
      case FOP_DIRNAME2: {
        /* File.dirname(path, level): apply dirname `level` times (#2787) */
        int td = ++g_tmp, ti2 = ++g_tmp;
        buf_printf(b, "({ const char *_t%d = ", td); emit_path_expr(c, argv[0], b);
        buf_printf(b, "; sp_int _tl%d = ", td); emit_int_expr(c, argv[1], b);
        buf_printf(b, "; for (sp_int _t%d = 0; _t%d < _tl%d; _t%d++) _t%d = sp_file_dirname(_t%d); _t%d; })",
                   ti2, ti2, td, ti2, td, td, td);
        return 1;
      }
      case FOP_TRUNCATE:
        buf_puts(b, "sp_file_truncate("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        emit_int_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
      case FOP_WRITE:
        /* File.write(path, str, [offset,] mode: "a", perm: 0o600, encoding: "UTF-8")
           (#2782). An encoding the text already has (UTF-8, or BINARY, which
           writes the same bytes) changes nothing, so the options hash is only
           mode and perm. */
        if ((argc == 3 || argc == 4) && nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode) {
          int kwh = argv[argc - 1];
          int en = 0; const int *els = nt_arr(nt, kwh, "elements", &en);
          int mv = -1, pv = -1;
          for (int i = 0; i < en; i++) {
            int k = nt_kind(nt, els[i]) == NK_AssocNode ? nt_ref(nt, els[i], "key") : -1;
            int v = k >= 0 ? nt_ref(nt, els[i], "value") : -1;
            const char *kn = k >= 0 && nt_kind(nt, k) == NK_SymbolNode ? nt_str(nt, k, "value") : NULL;
            if (kn && sp_streq(kn, "mode")) mv = v;
            else if (kn && sp_streq(kn, "perm")) pv = v;
            else if (!kn || !(sp_streq(kn, "encoding") || sp_streq(kn, "external_encoding") ||
                              sp_streq(kn, "internal_encoding")) ||
                     kwh_enc_value(nt, v) == KWH_ENC_NONE) {
              unsupported_feature(c, id, "File.write with options other than mode:, perm: "
                                  "and an encoding (UTF-8 or BINARY) is not supported");
            }
          }
          /* a nil OFFSET is "no offset", as in the three-argument form: the
             options then apply to a plain write */
          int nil_off = argc == 4 && repr_as_ty(c, argv[2]) == TY_NIL;
          if (argc == 4 && !nil_off) {
            if (mv >= 0 || pv >= 0)
              unsupported_feature(c, id, "File.write with an offset and mode: or perm: is not supported");
            emit_file_write_head(c, "sp_file_write_at", argv, b); buf_puts(b, ", ");
            emit_int_expr(c, argv[2], b); buf_puts(b, ")");
            return 1;
          }
          if (nil_off) { buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[2], b); buf_puts(b, "); "); }
          if (pv >= 0) {
            emit_file_write_head(c, "sp_file_write_perm", argv, b); buf_puts(b, ", ");
            if (mv >= 0) emit_str_expr(c, mv, b); else buf_puts(b, "\"w\"");
            buf_puts(b, ", ");
            if (repr_as_ty(c, pv) == TY_NIL) { buf_puts(b, "({ (void)("); emit_expr_for_effect(c, pv, b); buf_puts(b, "); sp_oint_nil(); })"); }
            else if (yield_site_type(c, pv) == TY_POLY) { buf_puts(b, "sp_poly_arg_perm("); emit_expr(c, pv, b); buf_puts(b, ")"); }
            else emit_oint_expr(c, pv, TY_INT, b);
            buf_puts(b, ")");
          } else if (mv >= 0) {
            emit_file_write_head(c, "sp_file_write_mode", argv, b); buf_puts(b, ", ");
            emit_str_expr(c, mv, b); buf_puts(b, ")");
          } else {
            emit_file_write_head(c, "sp_file_write", argv, b); buf_puts(b, ")");
          }
          if (nil_off) buf_puts(b, "; })");
          return 1;
        }
        if (argc == 3) {
          if (repr_as_ty(c, argv[2]) == TY_NIL) {
            /* a nil OFFSET is "no offset" -- a plain truncating write, not a
               write at position 0 (which would keep the file's tail) */
            buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[2], b);
            buf_puts(b, "); "); emit_file_write_head(c, "sp_file_write", argv, b); buf_puts(b, "); })");
            return 1;
          }
          emit_file_write_head(c, "sp_file_write_at", argv, b); buf_puts(b, ", ");
          emit_int_expr(c, argv[2], b); buf_puts(b, ")");
          return 1;
        }
        if (argc == 2) {
          /* the runtime answers the byte count it wrote */
          emit_file_write_head(c, "sp_file_write", argv, b); buf_puts(b, ")");
          return 1;
        }
        break;
      case FOP_EXISTS_REMOVED:
        /* File.exists? was removed in Ruby 4.0: NoMethodError at the call (#2780) */
        buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[0], b);
        buf_puts(b, "); sp_raise_cls(\"NoMethodError\", \"undefined method 'exists?' for class File\"); (sp_bool)0; })");
        return 1;
      case FOP_MKFIFO:
        buf_puts(b, "sp_file_mkfifo("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        if (argc == 2) emit_int_expr(c, argv[1], b); else buf_puts(b, "0666");
        buf_puts(b, ")"); return 1;
      case FOP_UMASK:
        buf_puts(b, "sp_file_umask(");
        if (argc == 1) { emit_int_expr(c, argv[0], b); buf_puts(b, ", 1)"); }
        else buf_puts(b, "0, 0)");
        return 1;
      case FOP_UTIME: {
        /* File.utime(atime, mtime, *paths): set the times on every path, return
           the count. Time args carry .tv_sec; numeric args are seconds. */
        int ua = ++g_tmp, um = ++g_tmp;
        char uas[24], uan[24], ums[24], umn[24];
        snprintf(uas, sizeof uas, "_t%ds", ua); snprintf(uan, sizeof uan, "_t%dn", ua);
        snprintf(ums, sizeof ums, "_t%ds", um); snprintf(umn, sizeof umn, "_t%dn", um);
        buf_printf(b, "({ int64_t %s = 0; int32_t %s = 0; int64_t %s = 0; int32_t %s = 0; ",
                   uas, uan, ums, umn);
        emit_utime_arg_ns(c, argv[0], uas, uan, b);
        emit_utime_arg_ns(c, argv[1], ums, umn, b);
        for (int k = 2; k < argc; k++) {
          /* lutime is the same call on the LINK itself (#4616) */
          buf_printf(b, "sp_file_%sutime_ns(%s, %s, %s, %s, ", arm->flag ? "l" : "",
                     uas, uan, ums, umn);
          emit_path_expr(c, argv[k], b); buf_puts(b, "); ");
        }
        buf_printf(b, "(sp_int)%d; })", argc - 2); return 1;
      }
      case FOP_FILE_P:
        buf_puts(b, "sp_file_file("); emit_path_expr_slot(c, argv[0], "sp_poly_arg_stat_path", b); buf_puts(b, ")"); return 1;
      case FOP_DELETE:
        if (argc == 0 && rcore != CORE_FILE) break;
        if (argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode) {
          buf_puts(b, "sp_file_delete_splat("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
          return 1;
        }
        if (argc == 1) {
          buf_puts(b, "({ sp_file_delete("); emit_path_expr(c, argv[0], b);
          buf_puts(b, "); (sp_int)1; })"); return 1;
        }
        /* several paths: every one is evaluated, rooted and checked for nil
           before the first unlink, as CRuby converts them all first -- now
           that a failing path raises, it must not skip a later argument's
           effects, and a nil among them must not cost the earlier files.
           `File.delete` with no path deletes nothing and answers 0; the
           guard keeps FileTest out of that form. */
        {
          int td = ++g_tmp;
          buf_puts(b, "({ ");
          for (int k = 0; k < argc; k++) {
            buf_printf(b, "const char *_del_%d_%d = ", td, k); emit_path_expr(c, argv[k], b);
            buf_printf(b, "; SP_GC_ROOT_STR(_del_%d_%d); ", td, k);
          }
          for (int k = 0; k < argc; k++) buf_printf(b, "sp_file_path_check(_del_%d_%d); ", td, k);
          for (int k = 0; k < argc; k++) buf_printf(b, "sp_file_delete(_del_%d_%d); ", td, k);
          buf_printf(b, "(sp_int)%d; })", argc); return 1;
        }
      case FOP_RENAME:
        buf_puts(b, "({ sp_file_rename("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        emit_path_expr(c, argv[1], b); buf_puts(b, "); (sp_int)0; })"); return 1;
      case FOP_JOIN: {
        int has_dyn = 0;
        for (int k = 0; k < argc; k++) {
          Repr jr = repr_of(c, argv[k]);
          TyKind jt = jr.as_ty;
          if (ty_is_array(jt) || jt == TY_POLY_ARRAY || jr.kind == RK_BOXED ||
              nt_kind(c->nt, argv[k]) == NK_SplatNode) has_dyn = 1;
        }
        emit_file_join_args(c, argv, argc, has_dyn, b);
        return 1;
      }
      case FOP_READLINES: {
        /* File.readlines(path[, sep][, chomp: true]) (#2820) */
        int csep = -1, pos[2], np = 0;
        Buf chomp; memset(&chomp, 0, sizeof chomp);
        for (int ki = 1; ki < argc; ki++) {
          NodeKind kk = nt_kind(nt, argv[ki]);
          if (kk == NK_KeywordHashNode) {
            int cv = struct_kwarg_value(c, argv[ki], "chomp");
            emit_kw_flag(c, cv, &chomp);
          }
          else { csep = argv[ki]; if (np < 2) pos[np++] = argv[ki]; }
        }
        /* a limit, a nil separator or a boxed argument is read as IO#readlines reads it */
        if (np == 2 || (np == 1 && (!ty_is_string(repr_as_ty(c, csep)) || repr_of(c, csep).kind == RK_BOXED))) {
          emit_io_readlines_args(c, NULL, argv[0], pos, np, chomp.p ? chomp.p : "0", b);
          free(chomp.p); return 1;
        }
        /* a flag decided at run time takes the separator form, which carries it */
        if (csep >= 0 || (chomp.p && !sp_streq(chomp.p, "0") && !sp_streq(chomp.p, "1"))) {
          buf_puts(b, "sp_file_readlines_sep(");
          emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
          if (csep >= 0) emit_str_expr(c, csep, b); else buf_puts(b, g_cgp.writes_rs ? "sp_rs_default()" : "\"\\n\"");
          buf_printf(b, ", %s)", chomp.p ? chomp.p : "0");
          free(chomp.p); return 1;
        }
        if (chomp.p && sp_streq(chomp.p, "1")) buf_puts(b, "sp_file_readlines_chomp(");
        else buf_puts(b, "sp_file_readlines(");
        free(chomp.p);
        emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
      }
      default: break;
      }
    }
    /* File.open(path, mode) / File.new(path, mode) without block -> TY_IO
       handle. The mode may be a string, an integer flag word (#2788), or a
       trailing `mode:` keyword (#2789). */
    if (is_open_constructor(name)) {
      int block = nt_ref(nt, id, "block");
      int kw_mode = -1;
      /* File.new(fd [, mode] [, path:, autoclose:]): the descriptor's handle,
         as IO.new's, named by path: (sp_File_for_fd_path) */
      if (sp_streq(name, "new") && block < 0 && argc >= 1 && repr_as_ty(c, argv[0]) == TY_INT) {
        int kwh = nt_argv_kwh(nt, argv, argc);
        int pk = kwh >= 0 ? kwh_lookup(nt, kwh, "path") : -1, ak = kwh >= 0 ? kwh_lookup(nt, kwh, "autoclose") : -1;
        int mk = kwh >= 0 ? kwh_lookup(nt, kwh, "mode") : -1;
        buf_puts(b, "sp_File_for_fd_path(");
        emit_int_expr(c, argv[0], b);
        buf_puts(b, ", ");
        if (argc >= 2 && argv[1] != kwh) emit_str_expr(c, argv[1], b);
        else if (mk >= 0) emit_str_expr(c, mk, b);
        else buf_puts(b, "\"\"");
        buf_puts(b, ", ");
        if (ak >= 0) emit_kw_flag(c, ak, b);
        else buf_puts(b, "1");
        buf_puts(b, ", ");
        if (pk >= 0) emit_str_expr(c, pk, b);
        else buf_puts(b, "NULL");
        buf_puts(b, ")");
        return 1;
      }
      /* a literal `encoding:` or `external_encoding:` of UTF-8 or BINARY is
         the handle's, whatever Encoding.default_external is */
      FileOpenSite fo = { .path = argv[0], .enc_lit = KWH_ENC_NONE, .enc_rt = -1 };
      if (argc >= 2 && nt_argv_kwh(nt, argv, argc) >= 0) {
        int ev = kwh_lookup(nt, argv[argc - 1], "external_encoding");
        if (ev < 0 && kwh_lookup(nt, argv[argc - 1], "internal_encoding") < 0) ev = kwh_lookup(nt, argv[argc - 1], "encoding");
        fo.enc_lit = kwh_enc_value(nt, ev);
        /* a variable, a constant or another literal is read at run time
           (sp_File_with_enc_val); reading one runs no code, so the order of
           the open and the read does not show (a read that raises, an unset
           class variable's, runs code, so the call's operand order raises
           it before the open: operand_raises) */
        NodeKind evk = ev >= 0 ? nt_kind(nt, ev) : NK_ProgramNode;
        if (!fo.enc_lit && (repr_var_read_kind(evk) || evk == NK_StringNode)) fo.enc_rt = ev;
      }
      if (argc >= 2 && nt_argv_kwh(nt, argv, argc) >= 0)
        kw_mode = struct_kwarg_value(c, argv[argc - 1], "mode");
      /* the mode is the `mode:` keyword's value or the second positional;
         an Integer flag word, or an object answering #to_int (CRuby asks it
         before #to_str), takes the flags entry; a third positional is the
         permission bits, which reach open(2) for either mode form */
      int mnode = kw_mode >= 0 ? kw_mode : argc >= 2 ? argv[1] : -1;
      fo.mode = mnode;
      fo.str_mode = kw_mode >= 0 ? kw_mode : argc >= 2 && nt_kind(nt, argv[1]) != NK_KeywordHashNode ? argv[1] : -1;
      fo.int_mode = mnode >= 0 &&
                    (repr_as_ty(c, mnode) == TY_INT ||
                     obj_conv_method(c, mnode, repr_as_ty(c, mnode), "to_int", TY_INT, NULL) >= 0);
      int perm = -1;
      if (nt_argv_kwh(nt, argv, argc) >= 0)
        perm = struct_kwarg_value(c, argv[argc - 1], "perm");
      if (perm < 0 && kw_mode < 0 && argc >= 3 &&
          nt_kind(nt, argv[2]) != NK_KeywordHashNode)
        perm = argv[2];
      /* a nil perm is CRuby's default; the runtime reads a nil sp_oint as 0666 */
      if (perm >= 0 && repr_as_ty(c, perm) == TY_NIL) perm = -1;
      fo.perm = perm;
      /* A mode the analysis cannot classify (a boxed read, a computed flags
         word in a poly slot) is decided at run time rather than assumed to be
         a mode string -- assumed, `File.open(path, h[:mode])` reached
         sp_poly_arg_str_chk and raised "no implicit conversion of Integer
         into String" for the flag word CRuby accepts (#4596). */
      fo.poly_mode = mnode >= 0 && !fo.int_mode && repr_of(c, mnode).kind == RK_BOXED;
      /* (File.new takes no block: one given is left unused) */
      if (block < 0 || is_new_name(name)) {
        emit_file_open_enc(c, &fo, b);
        return 1;
      }
      /* File.open(path, mode) { |f| body } -> open, run body, close, return body value */
      const char *fp = block_param_name(c, block, 0);
      const char *frn = fp ? rename_local(fp) : NULL;
      int bbody = nt_ref(nt, block, "body");
      int bn = 0; const int *bb = bbody >= 0 ? nt_arr(nt, bbody, "body", &bn) : NULL;
      Repr rr = repr_of(c, id);
      TyKind res = rr.as_ty;
      int rv = ++g_tmp, tf = ++g_tmp;
      int scalar = is_scalar_ret(res) && !ty_is_nil_void_or_unknown(res);
      /* (the block's tail can be nil: the result is its oint, as Mutex#synchronize's) */
      int fo_ro = scalar && oint_kind(res) && repr_opt_producer(c, id);
      buf_puts(b, "({ ");
      buf_printf(b, "sp_File *_t%d = ", tf);
      emit_file_open_enc(c, &fo, b);
      buf_puts(b, "; ");
      /* Root the handle for the block's duration: the body may allocate and
         trigger a GC, and an unrooted sp_File would be swept (its finalizer
         fcloses mid-iteration, silently truncating each_line loops). */
      buf_printf(b, "SP_GC_ROOT(_t%d); ", tf);
      if (frn) {
        /* Declare the file param as a local: look it up in the enclosing scope.
           Since it's the block param, just use the sp_File * type directly. */
        buf_printf(b, "sp_File *lv_%s = _t%d; ", frn, tf);
        emit_param_cell_publish(c, block, fp, b, 0);
      }
      int wrap = vp_first_jump(c->nt, bbody, VJ_BREAK | VJ_NEXT) >= 0;
      CgLoopState sv_loop = g_cg.loop;
      CgPre sv_pre = { g_pre, g_indent };
      char result[32];
      if (wrap) {
        snprintf(result, sizeof result, "_t%d", rv);
        if (scalar) {
          emit_ctype(c, res, b); buf_printf(b, " %s = ", result);
          buf_puts(b, rr.kind == RK_BOXED ? "sp_box_nil()" : default_value_from_compiler(c, res));
          buf_puts(b, "; ");
          emit_gc_root_tmp_refs(c, res, rv, b);
        }
        sv_loop = cg_loop_enter();
        g_cg.loop.next_var = g_cg.loop.break_var = scalar ? result : NULL;
        g_cg.loop.break_ty = res;
        g_cg.loop.res_poly = rr.kind == RK_BOXED; g_cg.loop.next_ty = res; g_cg.loop.next_oint = 0;
        g_cg.loop.brk_ser_var = NULL;
        sv_pre = cg_pre_enter(b, 0);
        buf_puts(b, "do { ");
      }
      emit_block_lead(c, bbody, bn - 1, b, 0);
      if (bn > 0) {
        Repr ltyr = repr_of(c, bb[bn-1]);
        TyKind lty = ltyr.as_ty;
        /* Emit last stmt as expression when it has a usable non-void value.
           For void/nil/unknown side-effecting calls (e.g. f.print), emit_stmt
           handles g_pre correctly; then synthesize a return value. */
        int can_expr = (!ty_is_unknown_or_void(lty) &&
                        (lty != TY_NIL ||
                         (nt_kind(nt, bb[bn-1]) == NK_NilNode)));
        if (scalar && can_expr) {
          /* Catch the tail expression's statement-shaped setup in a local
             buffer: g_pre here is the buffer for the whole `File.open(...) {
             ... }` line, so anything routed there runs BEFORE the file is
             opened. `h[k] += f.read.length` put its read-modify-write out
             there and read the file before it existed (same shape as #3387). */
          Buf fpre = {0}, fval = {0};
          CgPre sv_fp = cg_pre_enter(&fpre, 0);
          if (rr.kind == RK_BOXED && ltyr.kind != RK_BOXED) emit_boxed(c, bb[bn-1], &fval);
          else if (fo_ro) emit_oint_expr(c, bb[bn-1], res, &fval);
          else emit_expr(c, bb[bn-1], &fval);
          cg_pre_leave(sv_fp);
          buf_drain_to(&fpre, b);
          if (fo_ro && !wrap) emit_res_ctype(c, res, 1, b);
          else if (!wrap) emit_ctype(c, res, b);
          buf_printf(b, " _t%d = ", rv);
          buf_puts(b, fval.p ? fval.p : "0");
          buf_puts(b, "; ");
          free(fval.p);
        }
        else {
          emit_stmt(c, bb[bn-1], b, 0);
          if (fo_ro && !wrap) { emit_res_ctype(c, res, 1, b); buf_printf(b, " _t%d = %s; ", rv, oint_nil(res)); }
          else if (scalar && !wrap) {
            emit_ctype(c, res, b); buf_printf(b, " _t%d = ", rv);
            if (rr.kind == RK_BOXED) buf_puts(b, "sp_box_nil()");
            else buf_puts(b, default_value_from_compiler(c, res));
            buf_puts(b, "; ");
          }
        }
      }
      if (wrap) {
        buf_puts(b, "} while (0); ");
        cg_loop_leave(sv_loop);
        cg_pre_leave(sv_pre);
      }
      buf_printf(b, "sp_File_close(_t%d); ", tf);
      /* The value of the whole statement-expression has to fit the slot the
         call was typed into. A bare `0` fits an int slot only, so an EMPTY
         block (`File.open(p, "a") { |f| }`) in a poly-returning method emitted
         an int where an sp_RbVal was expected (#3385). */
      if (scalar && bn > 0) buf_printf(b, "_t%d; })", rv);
      else if (scalar && rr.kind == RK_BOXED) buf_puts(b, "sp_box_nil(); })");
      else if (scalar) { buf_puts(b, default_value_from_compiler(c, res)); buf_puts(b, "; })"); }
      else buf_puts(b, "0; })");
      return 1;
    }
  }
  return 0;
}

/* Path arguments throughout the File / Dir / IO surface go through
   emit_path_expr rather than emit_expr: they land in `const char *` slots,
   and a String reached through a poly binding -- a widened String ivar, an
   untyped accessor, an element read -- would otherwise be handed over as a
   raw sp_RbVal (#3256, #3330, #3385 are three sightings of the same shape),
   and a user object is asked for its #to_path. The emitter is the identity
   for a value already typed String, so it costs nothing where inference
   succeeded. */
static int emit_dir_class_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int argc, const int *argv) {
  enum { DOP_GLOB = MOD_OP_BASE, DOP_FOREACH, DOP_ENTRIES, DOP_MKDIR, DOP_CHDIR };
  static const ModArm k_dir_arms[] = {
    {"for_fd", MOD_INT1, 1, 1, "sp_Dir_for_fd", 0}, {"fchdir", MOD_INT1, 1, 1, "sp_Dir_fchdir", 0},
    {"pwd", MOD_LIT0, 0, 0, "sp_dir_pwd()", 0}, {"home", MOD_LIT0, 0, 0, "sp_dir_home()", 0},
    {"empty?", MOD_PATH1, 1, 1, "sp_dir_empty", 0}, {"home", MOD_STR1, 1, 1, "sp_dir_home_user", 0},
    {"rmdir", MOD_PATH1, 1, -1, "sp_dir_rmdir", 0}, {"glob", DOP_GLOB, 1, -1, NULL, 0},
    {"foreach", DOP_FOREACH, 0, -1, NULL, 0}, {"each_child", DOP_FOREACH, 0, -1, NULL, 1},
    {"entries", DOP_ENTRIES, 1, 2, "sp_dir_entries", 0}, {"children", DOP_ENTRIES, 1, 2, "sp_dir_children", 1},
    {"mkdir", DOP_MKDIR, 1, -1, NULL, 0}, {"chdir", DOP_CHDIR, 1, -1, NULL, 0},
  };
  {
    /* Dir.new / Dir.open -> a directory handle; the block form closes on
       exit and returns the block's value (#2821) */
    if ((is_open_constructor(name)) && argc >= 1) {
      int dblk = nt_ref(nt, id, "block");
      /* (Dir.new takes no block: one given is left unused) */
      if (dblk < 0 || is_new_name(name)) {
        buf_puts(b, "sp_Dir_new("); emit_path_expr(c, argv[0], b); buf_puts(b, ")");
        return 1;
      }
      const char *dp0 = block_param_name(c, dblk, 0);
      const char *dpn = dp0 ? rename_local(dp0) : NULL;
      int dbody = nt_ref(nt, dblk, "body");
      int dbn = 0; const int *dbb = dbody >= 0 ? nt_arr(nt, dbody, "body", &dbn) : NULL;
      Repr dresr = repr_of(c, id);
      TyKind dres = dresr.as_ty;
      int dscalar = is_scalar_ret(dres) && !ty_is_nil_void_or_unknown(dres);
      int td = ++g_tmp, tdv = ++g_tmp;
      buf_puts(b, "({ ");
      buf_printf(b, "sp_Dir *_t%d = sp_Dir_new(", td); emit_path_expr(c, argv[0], b); buf_puts(b, "); ");
      buf_printf(b, "SP_GC_ROOT(_t%d); ", td);
      if (dpn) buf_printf(b, "sp_Dir *lv_%s = _t%d; ", dpn, td);
      emit_block_lead(c, dbody, dbn - 1, b, 0);
      if (dbn > 0 && dscalar) {
        Buf dpre = {0}, dval = {0};
        CgPre sv_dp = cg_pre_enter(&dpre, 0);
        if (dresr.kind == RK_BOXED && repr_of(c, dbb[dbn - 1]).kind != RK_BOXED) emit_boxed(c, dbb[dbn - 1], &dval);
        else emit_expr(c, dbb[dbn - 1], &dval);
        cg_pre_leave(sv_dp);
        buf_drain_to(&dpre, b);
        emit_ctype(c, dres, b); buf_printf(b, " _t%d = %s; ", tdv, dval.p ? dval.p : "0");
        free(dval.p);
      }
      else if (dbn > 0) emit_stmt(c, dbb[dbn - 1], b, 0);
      buf_printf(b, "sp_Dir_close(_t%d); ", td);
      if (dscalar && dbn > 0) buf_printf(b, "_t%d; })", tdv);
      else buf_puts(b, "0; })");
      return 1;
    }
    const ModArm *arm = MOD_ARM_FIND(k_dir_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      switch (arm->op) {
      case DOP_GLOB:
        if (argc == 2 && nt_kind(nt, argv[1]) == NK_ConstantPathNode &&
            nt_str(nt, argv[1], "name") && sp_streq(nt_str(nt, argv[1], "name"), "FNM_DOTMATCH")) {
          emit_dir_glob_dot(c, argv[0], b); return 1;
        }
        /* Dir.glob(pattern, base: dir): a lone base: keyword; nil is the current directory */
        if (argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode &&
            !ty_is_array(repr_as_ty(c, argv[0])) && nt_kind(nt, argv[0]) != NK_ArrayNode &&
            repr_of(c, argv[0]).kind != RK_BOXED) {
          int en = 0; (void)nt_arr(nt, argv[1], "elements", &en);
          int bv = kwh_lookup(nt, argv[1], "base");
          if (en == 1 && bv >= 0) {
            buf_puts(b, "sp_dir_glob_base("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
            if (repr_as_ty(c, bv) != TY_NIL) emit_path_expr(c, bv, b);
            else if (subtree_is_pure_read(c, bv)) buf_puts(b, "NULL");
            else { buf_puts(b, "({ (void)("); emit_expr_for_effect(c, bv, b); buf_puts(b, "); NULL; })"); }
            buf_puts(b, ")"); return 1;
          }
        }
        /* Dir.glob(pattern, base:, sort:, flags:) */
        if (argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode &&
            emit_dir_glob_options(c, argv[0], argv[1], -1, b)) return 1;
        /* Dir.glob(pattern, flags, base:, sort:): the positional flags beside the keywords */
        if (argc == 3 && nt_kind(nt, argv[2]) == NK_KeywordHashNode &&
            nt_kind(nt, argv[1]) != NK_KeywordHashNode &&
            !nt_pass_flag(nt, id, NT_PF_DIR_AREF) &&
            emit_dir_glob_options(c, argv[0], argv[2], argv[1], b)) return 1;
        /* Dir.glob(pattern, flags): a positional flag word with no keyword, which
           sp_dir_glob_keywords reads as flags: does, over a pattern or an Array
           of them. Dir[] (NT_PF_DIR_AREF) keeps its multiple-pattern route. */
        if (argc == 2 && nt_kind(nt, argv[1]) != NK_KeywordHashNode &&
            nt_kind(nt, argv[1]) != NK_SplatNode && nt_kind(nt, argv[0]) != NK_SplatNode &&
            !nt_pass_flag(nt, id, NT_PF_DIR_AREF)) {
          buf_puts(b, "({ ");
          int first = emit_rooted_arg_list(c, argv, 2, ROOT_ARG_BOXED, NULL, b);
          buf_printf(b, "sp_dir_glob_keywords(_t%d, sp_box_nil(), _t%d, 1, sp_box_nil(), 0); })", first, first + 1);
          return 1;
        }
        /* Dir[*pats] / Dir.glob(*pats), and Dir[a, b]: every pattern a splat
           holds or an argument names, gathered into one list for the union.
           Dir[a, b, base:, sort:] (NT_PF_DIR_AREF) hands the list and its
           keywords to sp_dir_glob_keywords, the keyword values evaluated after
           the patterns, in source order. */
        if (argc > 1 || nt_kind(nt, argv[0]) == NK_SplatNode) {
          int pats = 1, kwh = -1, npat = argc;
          if (argc > 1 && nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode && nt_pass_flag(nt, id, NT_PF_DIR_AREF)) {
            kwh = argv[argc - 1]; npat = argc - 1;
          }
          for (int ai = 0; ai < npat; ai++) {
            if (nt_kind(nt, argv[ai]) == NK_KeywordHashNode || repr_as_ty(c, argv[ai]) == TY_INT ||
                nt_kind(nt, argv[ai]) == NK_ConstantPathNode) pats = 0;
          }
          int kvals[2], kn = 0, bi = -1, si = -1;
          if (kwh >= 0) {
            int en = 0; const int *els = nt_arr(nt, kwh, "elements", &en);
            if (en < 1 || en > 2) pats = 0;
            for (int k = 0; pats && k < en; k++) {
              int key = nt_kind(nt, els[k]) == NK_AssocNode ? nt_ref(nt, els[k], "key") : -1;
              int val = key >= 0 ? nt_ref(nt, els[k], "value") : -1;
              const char *kname = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
              if (!kname || val < 0) pats = 0;
              else if (sp_streq(kname, "base") && bi < 0) { bi = kn; kvals[kn++] = val; }
              else if (sp_streq(kname, "sort") && si < 0) { si = kn; kvals[kn++] = val; }
              else pats = 0;
            }
          }
          if (pats) {
            int tl = ++g_tmp;
            buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", tl, "");
            for (int ai = 0; ai < npat; ai++) {
              if (nt_kind(nt, argv[ai]) == NK_SplatNode) {
                int ts = ++g_tmp, ti = ++g_tmp;
                buf_printf(b, " { sp_PolyArray *_t%d = sp_poly_to_poly_array(sp_splat_to_array(", ts);
                emit_boxed(c, nt_ref(nt, argv[ai], "expression"), b);
                buf_printf(b, ")); SP_GC_ROOT(_t%d); for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++)"
                              " sp_PolyArray_push(_t%d, _t%d->data[_t%d]); }",
                           ts, ti, ti, ts, ti, tl, ts, ti);
              }
              else {
                buf_printf(b, " sp_PolyArray_push(_t%d, ", tl); emit_boxed(c, argv[ai], b); buf_puts(b, ");");
              }
            }
            if (kwh >= 0) {
              int kt[2];
              for (int k = 0; k < kn; k++) {
                kt[k] = ++g_tmp;
                buf_puts(b, " "); emit_root_boxed_node(c, kvals[k], kt[k], "", b);
              }
              buf_printf(b, " sp_dir_glob_keywords(sp_box_poly_array(_t%d), ", tl);
              if (bi >= 0) buf_printf(b, "_t%d", kt[bi]); else buf_puts(b, "sp_box_nil()");
              buf_puts(b, ", sp_box_nil(), 0, ");
              if (si >= 0) buf_printf(b, "_t%d, 1); })", kt[si]); else buf_puts(b, "sp_box_nil(), 0); })");
              return 1;
            }
            buf_printf(b, " sp_dir_glob_multi(sp_box_poly_array(_t%d)); })", tl);
            return 1;
          }
        }
        if (argc == 1 && ty_is_array(repr_as_ty(c, argv[0]))) {
          buf_puts(b, "sp_dir_glob_multi("); emit_boxed(c, argv[0], b); buf_puts(b, ")"); return 1;
        }
        if (argc == 1) {
          buf_puts(b, "sp_dir_glob("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
        }
        break;
      case DOP_FOREACH:
        /* Blockless foreach and each_child retain their arguments for a lazy
           generator run; each_child's leaves out "." and "..". */
        if (nt_ref(nt, id, "block") >= 0) break;
        /* a splat's length is only known when it runs: refused, not guessed */
        if (nt_argv_has_splat(nt, argv, argc)) {
          unsupported_feature(c, id, arm->flag ? "Dir.each_child with a splatted argument and no block"
                                               : "Dir.foreach with a splatted argument and no block");
          buf_puts(b, "NULL");
          return 1;
        }
        {
          int ev = -1;
          if (argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode) {
            int en = 0; (void)nt_arr(nt, argv[1], "elements", &en);
            if (en == 1) ev = kwh_lookup(nt, argv[1], "encoding");
          }
          if (argc == 1 || (argc == 2 && ev >= 0)) {
            int tp = ++g_tmp;
            buf_puts(b, "({ "); emit_root_boxed_node(c, argv[0], tp, " ", b);
            buf_printf(b, "sp_dir_foreach_enum(_t%d, ", tp);
            if (ev >= 0) emit_boxed(c, ev, b); else buf_puts(b, "sp_box_nil()");
            buf_printf(b, ", sp_poly_arg_path, %d); })", arm->flag); return 1;
          }
        }
        break;
      case DOP_ENTRIES:
        if (argc == 1) {
          buf_printf(b, "%s(", arm->fn); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
        }
        /* Dir.entries / Dir.children(path, encoding: e), and the foreach /
           each_child forms desugared onto them: Find.find lists a directory so.
           The keyword was counted as a second argument, and the call fell through
           to the run-time NoMethodError. Only a lone encoding: is taken; another
           keyword keeps the old path. */
        if (argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode) {
          int en = 0; (void)nt_arr(nt, argv[1], "elements", &en);
          int ev = kwh_lookup(nt, argv[1], "encoding");
          if (en == 1 && ev >= 0) {
            buf_puts(b, "sp_dir_entries_enc("); emit_path_expr(c, argv[0], b);
            buf_printf(b, ", %d, ", arm->flag);
            emit_boxed(c, ev, b); buf_puts(b, ")");
            return 1;
          }
        }
        break;
      case DOP_MKDIR:
        if (argc == 2) {
          /* Convert the permission mode before creating the directory. The
             conversion can run a #to_int that allocates, so the path is
             rooted across it. */
          int tp = ++g_tmp;
          buf_puts(b, "({ "); emit_root_str_node(c, argv[0], 1, tp, " ", b);
          buf_printf(b, "sp_int _tm%d = ", tp); emit_int_expr_conv(c, argv[1], b);
          buf_printf(b, "; sp_dir_mkdir_mode(_t%d, _tm%d); })", tp, tp);
          return 1;
        }
        buf_puts(b, "sp_dir_mkdir("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
      case DOP_CHDIR:
        /* the block form's switch and restore, spliced in by desugar_dir_surface,
           carry CRuby's label for that form (dir_chdir0, not chdir_path) */
        if (nt_str(c->nt, id, "chdir_label")) buf_puts(b, "sp_dir_chdir0(");
        else buf_puts(b, "sp_dir_chdir(");
        emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
      default: break;
      }
    }
  }
  return 0;
}

/* Time class constructors */
static int emit_time_class_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int argc, const int *argv) {
  enum { TOP_MLOAD = MOD_OP_BASE, TOP_NOW_IN, TOP_AT, TOP_CIVIL };
  static const ModArm k_time_arms[] = {
    {"now", MOD_LIT0, 0, 0, "sp_time_now()", 0}, {"new", MOD_LIT0, 0, 0, "sp_time_now()", 0},
    {"_load", TOP_MLOAD, 1, 1, NULL, 0}, {"now", TOP_NOW_IN, 1, 1, NULL, 0},
    {"at", TOP_AT, 1, -1, NULL, 0}, {"local", TOP_CIVIL, 1, -1, NULL, 0},
    {"mktime", TOP_CIVIL, 1, -1, NULL, 0}, {"utc", TOP_CIVIL, 1, -1, NULL, 1},
    {"gm", TOP_CIVIL, 1, -1, NULL, 1}, {"new", TOP_CIVIL, 1, -1, NULL, 2},
  };
  {
    const ModArm *arm = MOD_ARM_FIND(k_time_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      switch (arm->op) {
      case TOP_MLOAD:
        /* Time._load(str): the Time Marshal's 8 bytes hold (sp_time_mload) */
        if (repr_as_ty(c, argv[0]) == TY_STRING) {
          buf_puts(b, "sp_time_mload("); emit_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
        }
        break;
      case TOP_NOW_IN:
        /* Time.now(in: zone): the current instant in the zone the keyword names,
           read as Time.at's `in:` is. With no arm here the call fell through to
           the run-time NoMethodError. */
        if (nt_kind(nt, argv[0]) == NK_KeywordHashNode &&
            struct_kwarg_value(c, argv[0], "in") >= 0) {
          int ts = ++g_tmp;
          buf_printf(b, "({ SP_TIME_TMP(_t%d) = sp_time_now();", ts);
          emit_time_in_zone(c, ts, struct_kwarg_value(c, argv[0], "in"), b);
          return 1;
        }
        break;
      case TOP_AT:
        /* Time.at(x, *rest) and any other spread: every argument into one list,
           which the runtime reads as Time.at's arguments, as for a lone splat.
           Boxed seconds with a subsecond argument too: they may be refused, which
           waits for the arguments after them (an object among them is read as a
           number below, where the program has one that converts) */
        if (argc >= 2 && (nt_argv_has_splat(nt, argv, argc) ||
                          (argc - (nt_argv_kwh(nt, argv, argc) >= 0) >= 2 && repr_of(c, argv[0]).kind == RK_BOXED && !c->uses_time_conv))) {
          buf_puts(b, "({ ");
          /* (keywords, a `**` among them, go beside the list: empty, they pass nothing) */
          int kh = nt_argv_kwh(nt, argv, argc);
          int tf = emit_bm_flat_args(c, argv, kh >= 0 ? argc - 1 : argc, b);
          if (kh >= 0) {
            buf_printf(b, " sp_time_at_args_kw(sp_box_poly_array(_t%d), ", tf);
            emit_boxed(c, kh, b); buf_puts(b, "); })");
          }
          else buf_printf(b, " sp_time_at_args(sp_box_poly_array(_t%d)); })", tf);
          return 1;
        }
        /* Time.at(*args): the runtime reads the list as Time.at's arguments */
        if (argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode &&
            nt_ref(nt, argv[0], "expression") >= 0) {
          buf_puts(b, "sp_time_at_args(");
          emit_boxed(c, nt_ref(nt, argv[0], "expression"), b);
          buf_puts(b, ")");
          return 1;
        }
        if (argc == 1) {
          Repr ar = repr_of(c, argv[0]);
          TyKind at = ar.as_ty;
          if (at == TY_TIME) { buf_puts(b, "sp_time_dup("); emit_expr(c, argv[0], b); buf_puts(b, ")"); return 1; }  /* a new Time */
          if (at == TY_RATIONAL) {
            int tr = ++g_tmp;
            buf_printf(b, "({ sp_Rational _t%d = ", tr);
            emit_expr(c, argv[0], b);
            buf_printf(b, "; sp_time_at_div(_t%d.num, _t%d.den); })", tr, tr);
            return 1;
          }
          /* a non-numeric argument raises CRuby's TypeError; the expression
             still needs the arm's sp_Time type for downstream emitters */
          const char *atc = at == TY_STRING ? "String" : at == TY_SYMBOL ? "Symbol" :
                            at == TY_NIL ? "NilClass" : NULL;
          if (atc) {
            buf_printf(b, "({ sp_raise_cls(\"TypeError\", "
                          "\"can't convert %s into an exact number\"); (sp_Time *)NULL; })", atc);
            return 1;
          }
          /* a poly argument (`Time.at(x)` where x is a heterogeneous/nullable
             numeric) is read by what it holds: an Integer and a Rational
             exactly, which a Float would not keep past 2**53 or to the
             nanosecond */
          if (time_num_boxed(c, argv[0])) {
            buf_puts(b, "sp_time_at_poly("); emit_time_num_boxed(c, argv[0], b);
            buf_puts(b, ")");
            return 1;
          }
          if (at != TY_INT && at != TY_FLOAT && at != TY_BIGINT && at != TY_UNKNOWN) {
            /* an object answering #to_int is its Integer; any other class is
               CRuby's "can't convert X into an exact number" */
            if (ty_is_object(at) && obj_conv_method(c, argv[0], at, "to_int", TY_INT, NULL) >= 0) {
              buf_puts(b, "sp_time_at_int("); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
              return 1;
            }
            const char *ocn = conv_cls_name_of(c, at);
            if (ocn) {
              buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[0], b);
              buf_printf(b, "); sp_raise_cls(\"TypeError\", \"can't convert %s into an exact number\"); (sp_Time *)NULL; })", ocn);
              return 1;
            }
          }
          /* a Bignum past the word is the RangeError of the other Time.at forms */
          if (at == TY_BIGINT) {
            buf_puts(b, "sp_time_at_int("); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
            return 1;
          }
          /* (a class, a true or false, or a value of no type, such as the raise an undefined constant leaves) */
          if (at != TY_INT && at != TY_FLOAT) {
            buf_puts(b, "sp_time_at_poly("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
            return 1;
          }
          buf_printf(b, "sp_time_at_%s(", at == TY_FLOAT ? "float" : "int");
          emit_expr(c, argv[0], b); buf_puts(b, ")");
          return 1;
        }
        /* Time.at(t, sub, ..) with t a Time: refused once the arguments have run, and the unit is one */
        int at_kh = nt_argv_kwh(nt, argv, argc), at_pos = at_kh >= 0 ? argc - 1 : argc;
        if (at_pos >= 2 && at_pos <= 3 && repr_as_ty(c, argv[0]) == TY_TIME && repr_of(c, argv[0]).kind != RK_BOXED &&
            !nt_is_hash_kind(nt_kind(nt, argv[at_pos - 1])) && (at_kh < 0 || struct_kwarg_value(c, at_kh, "in") >= 0)) {
          int tv = ++g_tmp, tu = at_pos == 3 ? ++g_tmp : 0;
          buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, argv[0], b);
          buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); (void)(", tv); emit_expr_for_effect(c, argv[1], b); buf_puts(b, "); ");
          if (tu) { buf_printf(b, "sp_RbVal _t%d = ", tu); emit_boxed(c, argv[2], b); buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", tu); }
          if (at_kh >= 0) { buf_puts(b, "(void)("); emit_expr_for_effect(c, struct_kwarg_value(c, at_kh, "in"), b); buf_puts(b, "); "); }
          if (tu) buf_printf(b, "(void)sp_time_unit_nsec(_t%d); ", tu);
          buf_printf(b, "sp_time_at_num(_t%d); })", tv);
          return 1;
        }
        /* Time.at(sec, n, unit, in: zone): every argument runs, in order, and
           then, as CRuby has it, the unit is checked, the seconds and the
           count convert, and the zone is read */
        if (at_kh >= 0 && at_pos == 3 && struct_kwarg_value(c, at_kh, "in") >= 0) {
          int av[4] = { argv[0], argv[1], argv[2], struct_kwarg_value(c, at_kh, "in") }, t[4];
          int ts = ++g_tmp, tm = ++g_tmp;
          const char *num = c->uses_time_conv ? "sp_time_num_v" : "";
          buf_puts(b, "({ ");
          for (int i = 0; i < 4; i++) {
            t[i] = ++g_tmp;
            buf_printf(b, "sp_RbVal _t%d = ", t[i]); emit_boxed(c, av[i], b);
            buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", t[i]);
          }
          buf_printf(b, "int64_t _t%d = sp_time_unit_nsec(_t%d); SP_TIME_TMP(_t%d) = sp_time_at_num(%s(_t%d)); ",
                     tm, t[2], ts, num, t[0]);
          buf_printf(b, "_t%d = sp_time_add_sub_unit(_t%d, %s(_t%d), 1000000000LL / _t%d); sp_time_in_zone_v(_t%d, _t%d, 0); })",
                     ts, ts, num, t[1], tm, ts, t[3]);
          return 1;
        }
        /* Time.at(sec, in: "+HH:MM") / Time.at(..., in: zone): build the time
           from the positional arguments, then re-read it in the zone the keyword
           names -- a name, an Integer offset or an offset string (#2681, #3696, #3698). */
        if (argc >= 2 && nt_argv_kwh(nt, argv, argc) >= 0 &&
            struct_kwarg_value(c, argv[argc - 1], "in") >= 0) {
          int inv = struct_kwarg_value(c, argv[argc - 1], "in");
          int ts = ++g_tmp;
          buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", ts);
          emit_time_at_sec(c, argv[0], argc >= 3, b);
          buf_puts(b, ";");
          /* a second positional argument is microseconds */
          if (argc >= 3 && time_num_boxed(c, argv[1])) {
            buf_printf(b, " _t%d = sp_time_add_sub_unit(_t%d, ", ts, ts);
            emit_time_num_boxed(c, argv[1], b);
            buf_puts(b, ", 1000000LL);");
          }
          else if (argc >= 3) {
            buf_printf(b, " _t%d = sp_time_add_nsec(_t%d, (int64_t)((", ts, ts);
            emit_int_expr(c, argv[1], b);
            buf_puts(b, ")) * 1000);");
          }
          emit_time_in_zone(c, ts, inv, b);
          return 1;
        }
        /* Time.at(sec, num, :unit): the third argument names the second one's
           unit -- :millisecond / :usec / :microsecond / :nanosecond (and their
           plurals/aliases), scaled to tv_nsec. Only a literal symbol resolves the
           scale at compile time; anything else falls through. (#2714) */
        if (argc == 3 && nt_kind(nt, argv[2]) == NK_SymbolNode) {
          const char *un = nt_str(nt, argv[2], "value");
          long mult = 0;
          /* CRuby's exact unit set -- no plurals; an unknown symbol is its
             runtime ArgumentError */
          if (un && sp_streq(un, "millisecond")) mult = 1000000;
          else if (un && (sp_streq(un, "usec") || sp_streq(un, "microsecond"))) mult = 1000;
          else if (un && (sp_streq(un, "nsec") || sp_streq(un, "nanosecond"))) mult = 1;
          else if (un) {
            buf_printf(b, "({ sp_raise_cls(\"ArgumentError\", \"unexpected unit: %s\"); (sp_Time *)NULL; })", un);
            return 1;
          }
          if (mult > 0) {
            int ts = ++g_tmp;
            buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", ts);
            emit_time_at_sec(c, argv[0], 1, b);
            TyKind ut = repr_as_ty(c, argv[1]);
            if (ut == TY_FLOAT || ut == TY_RATIONAL || time_num_boxed(c, argv[1])) {
              /* a Float, Rational or boxed count of the unit, exactly (sp_timev_add_sub_unit) */
              buf_printf(b, "; _t%d = sp_time_add_sub_unit(_t%d, ", ts, ts);
              emit_time_num_boxed(c, argv[1], b);
              buf_printf(b, ", %ldLL); _t%d; })", 1000000000L / mult, ts);
              return 1;
            }
            buf_printf(b, "; _t%d = sp_time_add_nsec(_t%d, (int64_t)(", ts, ts);
            { buf_puts(b, "((int64_t)("); emit_int_expr(c, argv[1], b); buf_printf(b, ")) * %ld", mult); }
            /* a whole unit or more carries into the seconds field (#3704) */
            buf_printf(b, ")); _t%d; })", ts);
            return 1;
          }
        }
        /* ...and a unit known only at run time (a Symbol read out of a value
           of more than one type): its scale is the run time's, which raises
           CRuby's ArgumentError for any other value. The three arguments run
           in order before it. */
        if (argc == 3 && nt_kind(nt, argv[2]) != NK_SymbolNode &&
            !nt_is_hash_kind(nt_kind(nt, argv[2])) && nt_argv_kwh(nt, argv, argc) < 0 &&
            !nt_argv_has_splat(nt, argv, argc)) {
          Repr ur = repr_of(c, argv[1]);
          int ts = ++g_tmp, tn = ++g_tmp, tm = ++g_tmp, tv = ++g_tmp;
          int num_f = ur.as_ty == TY_FLOAT || ur.as_ty == TY_RATIONAL || ur.kind == RK_BOXED || ur.as_ty == TY_UNKNOWN;
          /* (the unit is checked ahead of the seconds, which are converted last) */
          buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, argv[0], b);
          buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d)", tv);
          buf_printf(b, "; %s _t%d = ", num_f ? "sp_float" : "int64_t", tn);
          if (ur.as_ty == TY_FLOAT && ur.kind != RK_BOXED) emit_expr(c, argv[1], b);
          else if (ur.as_ty == TY_RATIONAL && ur.kind != RK_BOXED) { buf_puts(b, "sp_rational_to_f("); emit_expr(c, argv[1], b); buf_puts(b, ")"); }
          else if (num_f) { buf_puts(b, "sp_poly_to_f("); emit_boxed(c, argv[1], b); buf_puts(b, ")"); }
          else { buf_puts(b, "(int64_t)("); emit_int_expr(c, argv[1], b); buf_puts(b, ")"); }
          buf_printf(b, "; int64_t _t%d = sp_time_unit_nsec(", tm);
          emit_boxed(c, argv[2], b);
          buf_printf(b, c->uses_time_conv ? "); SP_TIME_TMP(_t%d) = sp_time_at_num(sp_time_num_v(_t%d))" : "); SP_TIME_TMP(_t%d) = sp_time_at_num(_t%d)", ts, tv);
          buf_printf(b, "; _t%d = sp_time_add_nsec(_t%d, (int64_t)(_t%d * %s_t%d)); _t%d; })",
                     ts, ts, tn, num_f ? "(sp_float)" : "", tm, ts);
          return 1;
        }
        /* Time.at(sec, usec): the second positional argument is microseconds
           (no unit keyword). tv_nsec = usec * 1000. (#2646) */
        if (argc == 2 && !(nt_is_hash_kind(nt_kind(nt, argv[1])))) {
          int ts = ++g_tmp;
          buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", ts);
          emit_time_at_sec(c, argv[0], 1, b);
          TyKind ut = repr_as_ty(c, argv[1]);
          if (ut == TY_FLOAT || ut == TY_RATIONAL || time_num_boxed(c, argv[1])) {
            buf_printf(b, "; _t%d = sp_time_add_sub_unit(_t%d, ", ts, ts);
            emit_time_num_boxed(c, argv[1], b);
            buf_printf(b, ", 1000000LL); _t%d; })", ts);
            return 1;
          }
          buf_printf(b, "; _t%d = sp_time_add_nsec(_t%d, (int64_t)(", ts, ts);
          { buf_puts(b, "((int64_t)("); emit_int_expr(c, argv[1], b); buf_puts(b, ")) * 1000"); }
          /* a whole second or more carries into the seconds field (#3704) */
          buf_printf(b, ")); _t%d; })", ts);
          return 1;
        }
        break;
      case TOP_CIVIL:
        if (emit_time_civil_ctor(c, id, arm->flag == 1, arm->flag == 2, b)) return 1;
        unsupported(c, id, "Time constructor argument form");
        return 1;
      default: break;
      }
    }
  }
  return 0;
}

int emit_call_file_dir_time_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  int rcore = const_recv_core_class(c, recv);
  /* (a File or Dir class method that runs its block splices a literal one: a `&` argument the forward left
     (desugar_value_callable_forwards: one not a Proc, a Method or nil, whose conversion CRuby makes at run time)
     would go unrun. One the method the program called ignores (Dir[]) is converted ahead of the call, as CRuby
     converts it after the arguments, where they run nothing) */
  int blk = nt_ref(nt, id, "block");
  /* (a `&` argument leaves the count to the callee, emit_builtin_arity_guard: with no path it is the plain call's
     ArgumentError) */
  if (rcore == CORE_FILE && argc == 0 && is_new_name(name) && blk >= 0) {
    Buf pb = {0};
    emit_ignored_block_arg(c, id, &pb);
    emit_wrong_count(c, id, "1..3", 0, 0, pb.p, b);
    free(pb.p);
    return 1;
  }
  if ((rcore == CORE_FILE || rcore == CORE_DIR) && blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) {
    Buf pb = {0}, ab = {0};
    int use = builtin_cmethod_block_use(core_class_name(rcore), cplan_call_name(nt, id), NULL, NULL);
    int ign = use == BU_IGNORES || use == BU_IGNORES_WARNS;
    if (!ign ? builtin_cmethod_block_use(core_class_name(rcore), name, NULL, NULL) == BU_RUNS : !emit_ignored_block_arg(c, id, &pb))
      unsupported_feature(c, id, "a File or Dir class method given a `&` argument that is not a Proc, a Method or "
                                 "nil, or one Dir[] ignores after arguments that act");
    int r = ign && (rcore == CORE_FILE ? emit_file_class_arms(c, id, &ab, nt, name, rcore, argc, argv)
                                       : emit_dir_class_arms(c, id, &ab, nt, name, argc, argv));
    if (r) buf_printf(b, pb.p ? "({ %s%s; })" : "%s%s", pb.p ? pb.p : "", ab.p ? ab.p : "");
    free(pb.p); free(ab.p);
    if (r || ign) return r;
  }
  if (rcore == CORE_FILE || rcore == CORE_FILETEST)
    return emit_file_class_arms(c, id, b, nt, name, rcore, argc, argv);
  if (rcore == CORE_DIR)
    return emit_dir_class_arms(c, id, b, nt, name, argc, argv);
  if (rcore == CORE_TIME)
    return emit_time_class_arms(c, id, b, nt, name, argc, argv);
  return 0;
}

/* the module functions of GC, Fiber, Process, Marshal and Math, Integer.sqrt, to_json and Dir.exist? */
/* Marshal.dump / load / restore through the module as a value (`m =
   Marshal; m.dump(x)`): a class value that is Marshal at run time takes the
   module's own, and any other has no such method. Only where no class of
   the program defines the name and the call answers a box. */
int emit_marshal_value_call(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (!name || recv < 0 || argc != 1 || nt_ref(nt, id, "block") >= 0) return 0;
  static const ModArm k_marshal_val_arms[] = {
    {"dump",    1, 1, 1, NULL, 0},
    {"load",    0, 1, 1, NULL, 0},
    {"restore", 0, 1, 1, NULL, 0},
  };
  const ModArm *marm = MOD_ARM_FIND(k_marshal_val_arms, name, argc);
  if (!marm) return 0;
  int dump = marm->op;
  NodeKind rk = nt_kind(nt, recv);
  if (nt_is_const_ref_kind(rk)) return 0;
  TyKind rt = repr_as_ty(c, recv);
  if ((rt != TY_POLY && rt != TY_CLASS) || nt_kind(nt, argv[0]) == NK_SplatNode) return 0;
  if (repr_of(c, id).kind != RK_BOXED || cplan_recv_user_defines(c, name)) return 0;
  int tr = ++g_tmp, ta = ++g_tmp;
  buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tr, " ", b);
  emit_root_boxed_node(c, argv[0], ta, " ", b);
  buf_printf(b, "sp_Class _c%d = _t%d.tag == SP_TAG_CLASS ? sp_unbox_class(_t%d) : (sp_Class){0, NULL}; if (!(_t%d.tag == SP_TAG_CLASS && _c%d.cls_id < 0 && _c%d.name && !strcmp(_c%d.name, \"Marshal\"))) sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); ", tr, tr, tr, tr, tr, tr, tr, name, tr);
  if (dump) buf_printf(b, "sp_box_str_new(sp_marshal_dump(_t%d)); })", ta);
  else buf_printf(b, "const char *_s%d = sp_poly_arg_str_chk(_t%d); "
                     "sp_marshal_load(_s%d, (sp_int)sp_str_byte_len(_s%d)); })", ta, ta, ta, ta);
  return 1;
}

/* How the Warning arm below reads a category argument, decided once for
   [] and []=: a literal Symbol as a C string literal, as written; a literal
   whose name has a NUL byte (`:"deprecated\0x"`, which the C string would
   end at) or a Symbol-typed expression through sp_warning_sym_name; any
   other value boxed, through sp_warning_cat_name */
enum { WCAT_LITERAL, WCAT_SYM, WCAT_BOXED };
static int warning_cat_kind(Compiler *c, int arg) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, arg) == NK_SymbolNode) {
    const char *v = nt_str(nt, arg, "value");
    return v && strlen(v) == nt_str_len(nt, arg, "value") ? WCAT_LITERAL : WCAT_SYM;
  }
  return repr_as_ty(c, arg) == TY_SYMBOL ? WCAT_SYM : WCAT_BOXED;
}
/* The category argument as a C string, for Warning[] */
static void emit_warning_cat(Compiler *c, int arg, Buf *b) {
  switch (warning_cat_kind(c, arg)) {
  case WCAT_LITERAL: emit_str_literal(b, nt_str(c->nt, arg, "value")); break;   /* escapes " and \ */
  case WCAT_SYM: buf_puts(b, "sp_warning_sym_name("); emit_expr(c, arg, b); buf_puts(b, ")"); break;
  default: buf_puts(b, "sp_warning_cat_name("); emit_boxed(c, arg, b); buf_puts(b, ")"); break;
  }
}

/* IO.select(read, write, error, timeout), and Kernel#select, which is the
   same call. Arrays of boxed values and literal nils go straight to
   sp_io_select; any other array argument (an untyped empty [] is an Integer
   array) goes through its box, each argument rooted while the rest are
   evaluated and converted (an Array, else CRuby's "wrong argument type";
   select takes no #to_ary).
   A nil array watches nothing. A timeout that is a number and never nil
   converts as a Float; any other, a number that can be nil included, goes
   through its box: nil waits, and anything but a number is
   sp_poly_time_interval's "can't convert X into time interval". */
static int io_select_arg_direct(Compiler *c, int node) {
  return nt_kind(c->nt, node) == NK_NilNode || repr_as_ty(c, node) == TY_POLY_ARRAY;
}
/* a timeout that is a number and never nil: one that can be nil goes
   through its box, where nil waits */
static int io_select_timeout_numeric(Compiler *c, int node) {
  Repr r = repr_of(c, node);
  /* a bignum does not convert to a double the way a timeout does: its box raises RangeError */
  if (r.big) return 0;
  if (r.may_nil) return 0;
  return ty_is_numeric(r.as_ty) || r.as_ty == TY_RATIONAL || r.as_ty == TY_UNKNOWN;
}
int emit_io_select(Compiler *c, int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  /* `select(*rest)`: the arguments are the elements of the splatted Array, up to four */
  if (argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode) {
    int sa = ++g_tmp, tm = ++g_tmp, ar[3], vl[3];
    buf_printf(b, "({ sp_PolyArray *_t%d = sp_poly_to_poly_array(", sa);
    emit_boxed(c, argv[0], b);
    buf_printf(b, "); SP_GC_ROOT(_t%d); if (_t%d->len < 1 || _t%d->len > 4) sp_raise_arity(_t%d->len, 1, 4, 0); ", sa, sa, sa, sa);
    /* the timeout is checked ahead of the arrays, as in the boxed branch below */
    buf_printf(b, "double _t%d = _t%d->len > 3 && _t%d->data[3].tag != SP_TAG_NIL ? sp_io_select_interval(_t%d->data[3]) : -1.0; ",
               tm, sa, sa, sa);
    for (int k = 0; k < 3; k++) {
      vl[k] = ++g_tmp; ar[k] = ++g_tmp;
      buf_printf(b, "sp_RbVal _t%d = _t%d->len > %d ? _t%d->data[%d] : sp_box_nil(); "
                    "sp_PolyArray *_t%d = _t%d.tag == SP_TAG_NIL ? NULL : "
                    "_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id) ? sp_poly_to_poly_array(_t%d) : "
                    "(sp_bm_arg_mismatch(_t%d, \"Array\"), (sp_PolyArray *)NULL); SP_GC_ROOT(_t%d); ",
                 vl[k], sa, k, sa, k, ar[k], vl[k], vl[k], vl[k], vl[k], vl[k], ar[k]);
    }
    buf_printf(b, "sp_io_select(_t%d, _t%d, _t%d, _t%d); })", ar[0], ar[1], ar[2], tm);
    return 1;
  }
  int direct = 1;
  for (int k = 0; k < 3 && k < argc; k++)
    if (!io_select_arg_direct(c, argv[k])) direct = 0;
  if (argc >= 4 && nt_kind(nt, argv[3]) != NK_NilNode && !io_select_timeout_numeric(c, argv[3])) direct = 0;
  /* the timeout is checked in the same C call as the arrays, whose order C leaves open: an earlier argument with
     a side effect is evaluated first only in the boxed branch */
  if (argc >= 4 && nt_kind(nt, argv[3]) != NK_NilNode)
    for (int k = 0; k < 3 && k < argc; k++)
      if (subtree_has_side_effect(c, argv[k])) direct = 0;
  if (direct) {
    buf_puts(b, "sp_io_select(");
    for (int k = 0; k < 3; k++) {
      if (k) buf_puts(b, ", ");
      if (k >= argc || nt_kind(nt, argv[k]) == NK_NilNode) buf_puts(b, "NULL");
      else emit_expr(c, argv[k], b);
    }
    buf_puts(b, ", ");
    if (argc >= 4 && nt_kind(nt, argv[3]) != NK_NilNode) {
      buf_puts(b, "sp_io_select_timeout(");
      emit_float_expr(c, argv[3], b);
      buf_puts(b, ")");
    } else buf_puts(b, "-SP_FLT(1.0)");
    buf_puts(b, ")");
    return 1;
  }
  int vals[3], arrays[3];
  buf_puts(b, "({ ");
  for (int k = 0; k < 3; k++) {
    vals[k] = ++g_tmp;
    buf_printf(b, "sp_RbVal _t%d = ", vals[k]);
    if (k < argc) emit_boxed(c, argv[k], b); else buf_puts(b, "sp_box_nil()");
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", vals[k]);
  }
  int timeout = ++g_tmp;
  buf_printf(b, "sp_float _t%d = ", timeout);
  if (argc < 4) buf_puts(b, "-SP_FLT(1.0)");
  else if (io_select_timeout_numeric(c, argv[3])) {
    buf_puts(b, "sp_io_select_timeout(");
    emit_float_expr(c, argv[3], b);
    buf_puts(b, ")");
  }
  else if (repr_as_ty(c, argv[3]) == TY_NIL) {
    buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[3], b); buf_puts(b, "), -SP_FLT(1.0))");
  }
  else {
    int tv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv);
    emit_boxed(c, argv[3], b);
    buf_printf(b, "; _t%d.tag == SP_TAG_NIL ? -SP_FLT(1.0) : sp_io_select_interval(_t%d); })", tv, tv);
  }
  buf_puts(b, "; ");
  for (int k = 0; k < 3; k++) {
    arrays[k] = ++g_tmp;
    emit_root_ptrf(b, "sp_PolyArray", arrays[k], " ", "_t%d.tag == SP_TAG_NIL ? NULL : _t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id) ? sp_poly_to_poly_array(_t%d) : (sp_bm_arg_mismatch(_t%d, \"Array\"), (sp_PolyArray *)NULL)", vals[k], vals[k], vals[k], vals[k], vals[k]);
  }
  buf_printf(b, "sp_io_select(_t%d, _t%d, _t%d, _t%d); })", arrays[0], arrays[1], arrays[2], timeout);
  return 1;
}
/* May a Math argument be a Bignum at run time? An Integer slot, a Float and
   a Rational convert to a double in range; a Bignum or a boxed value may be
   past it. */
static int math_arg_may_be_big(Compiler *c, int node) {
  Repr r = repr_of(c, node);
  return r.big || r.as_ty == TY_POLY;
}

int emit_call_module_fn_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* StringIO is a native-bound package class; .open is Ruby in the package. */
  int rcore = const_recv_core_class(c, recv);

  /* Encoding class methods: find, default_external/internal (+ writers),
     compatible?, list (and bare Encoding.name_list / aliases). */
  if (rcore == CORE_ENCODING) {
    enum { EOP_COMPAT = MOD_OP_BASE };
    static const ModArm k_encoding_arms[] = {
      {"find", MOD_BOXED1, 1, 1, "sp_encoding_find", 0}, {"list", MOD_LIT0, 0, 0, "sp_encoding_list()", 0},
      {"default_external", MOD_LIT0, 0, 0, "sp_encoding_default_external()", 0},
      {"default_internal", MOD_LIT0, 0, 0, "sp_encoding_default_internal()", 0},
      {"default_external=", MOD_BOXED1, 1, 1, "sp_encoding_set_default_external", 0},
      {"default_internal=", MOD_BOXED1, 1, 1, "sp_encoding_set_default_internal", 0},
      {"compatible?", EOP_COMPAT, 2, 2, NULL, 0},
    };
    const ModArm *arm = MOD_ARM_FIND(k_encoding_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      if (arm->op == EOP_COMPAT && !nt_argv_has_splat(nt, argv, argc)) {
        buf_puts(b, "sp_encoding_compatible("); emit_boxed(c, argv[0], b); buf_puts(b, ", "); emit_boxed(c, argv[1], b); buf_puts(b, ")");
        return 1;
      }
    }
  }
  if (recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode && argc == 0 &&
      nt_name_is(nt, recv, SYM_ENCODING_CLS)) {
    static const ModArm k_encoding_const_arms[] = {
      {"name_list", MOD_LIT0, 0, 0, "sp_encoding_name_list()", 0}, {"aliases", MOD_LIT0, 0, 0, "sp_encoding_aliases()", 0},
    };
    const ModArm *arm = MOD_ARM_FIND(k_encoding_const_arms, name, argc);
    if (arm && emit_mod_simple_arm(c, arm, argv, b)) return 1;
  }

  /* GC module methods */
  if (rcore == CORE_GC) {
    enum { GCOP_START_KW = MOD_OP_BASE, GCOP_STAT_KEY };
    static const ModArm k_gc_arms[] = {
      {"start", MOD_LIT0, 0, 0, "(sp_gc_collect_request(), (sp_int)0)", 0}, {"compact", MOD_LIT0, 0, 0, "(sp_gc_collect_request(), (sp_int)0)", 0},
      {"stat", MOD_LIT0, 0, 0, "sp_gc_stat()", 0}, {"total_time", MOD_LIT0, 0, 0, "((sp_int)(sp_gc_stat_seconds * 1e9))", 0},
      {"count", MOD_LIT0, 0, 0, "((sp_int)sp_gc_cycle)", 0}, {"start", GCOP_START_KW, 1, 1, NULL, 0},
      {"stat", GCOP_STAT_KEY, 1, 1, NULL, 0},
      {"enable", MOD_LIT0, 0, 0, "((sp_bool)sp_gc_set_disabled(0))", 0}, {"disable", MOD_LIT0, 0, 0, "((sp_bool)sp_gc_set_disabled(1))", 0},
    };
    const ModArm *arm = MOD_ARM_FIND(k_gc_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      switch (arm->op) {
      case GCOP_START_KW:
        /* GC.start(full_mark:, immediate_mark:, immediate_sweep:): one collector,
           one kind of collection -- the options are hints, their values
           evaluated for what they do */
        if (nt_kind(nt, argv[0]) == NK_KeywordHashNode) {
          int en = 0; const int *els = nt_arr(nt, argv[0], "elements", &en);
          int ok = 1;
          for (int e = 0; e < en && ok; e++) {
            int key = nt_kind(nt, els[e]) == NK_AssocNode ? nt_ref(nt, els[e], "key") : -1;
            const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
            ok = kn && (sp_streq(kn, "full_mark") || sp_streq(kn, "immediate_mark") ||
                        sp_streq(kn, "immediate_sweep"));
          }
          if (ok) {
            buf_puts(b, "(");
            for (int e = 0; e < en; e++) {
              buf_puts(b, "(void)("); emit_expr_for_effect(c, nt_ref(nt, els[e], "value"), b); buf_puts(b, "), ");
            }
            buf_puts(b, "sp_gc_collect_request(), (sp_int)0)");
            return 1;
          }
        }
        break;
      case GCOP_STAT_KEY:
        /* GC.stat(key): the one statistic, ArgumentError for a key not kept */
        if (nt_kind(nt, argv[0]) != NK_KeywordHashNode) {
          buf_puts(b, "sp_gc_stat_key("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
          return 1;
        }
        break;
      default: break;
      }
    }
  }

  /* Fiber class methods: Fiber.yield(val), Fiber.current, blocking(?), scheduler */
  if (recv_is_const(c, nt, recv, "Fiber")) {
    enum { FIBOP_YIELD = MOD_OP_BASE, FIBOP_BLOCKING };
    static const ModArm k_fiber_arms[] = {
      {"current", MOD_LIT0, 0, 0, "sp_fiber_current", 0},
      {"blocking?", MOD_LIT0, 0, 0, "(sp_Fiber_blocking_p(sp_fiber_current) ? sp_box_int(1) : sp_box_bool(0))", 0},
      {"scheduler", MOD_LIT0, 0, 0, "sp_box_nil()", 0}, {"current_scheduler", MOD_LIT0, 0, 0, "sp_box_nil()", 0},
      {"yield", FIBOP_YIELD, 0, -1, NULL, 0}, {"blocking", FIBOP_BLOCKING, 0, 0, NULL, 0},
    };
    const ModArm *arm = MOD_ARM_FIND(k_fiber_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      switch (arm->op) {
      case FIBOP_YIELD:
        /* Fiber.yield(a, b) hands the resumer [a, b] */
        emit_fiber_pass_call(c, "sp_Fiber_yield", NULL, argc, argv, b);
        return 1;
      case FIBOP_BLOCKING:
        if (nt_ref(nt, id, "block") >= 0) {
          int cblk = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
          int bt = cblk >= 0 ? hoist_block_proc(c, cblk) : -1;
          if (bt < 0) unsupported(c, id, "Fiber.blocking block form");
          buf_printf(b, "sp_Fiber_blocking_proc(_t%d)", bt);
          return 1;
        }
        break;
      default: break;
      }
    }
  }

  /* Process module methods */
  if (rcore == CORE_PROCESS) {
    enum {
      PROCOP_FORK_RESULT = MOD_OP_BASE, PROCOP_SETPROCTITLE, PROCOP_GETSID,
      PROCOP_CLOCK, PROCOP_RLIMIT, PROCOP_DAEMON, PROCOP_POPEN_ATTACH, PROCOP_POPEN_DUPLEX
    };
    static const ModArm k_process_mod_arms[] = {
      {"__sp_fork_pid", MOD_LIT0, 0, 0, "((sp_int)sp_kernel_fork_pid())", 0}, {"pid", MOD_LIT0, 0, 0, "((sp_int)getpid())", 0},
      {"times", MOD_LIT0, 0, 0, "sp_process_times()", 0}, {"ppid", MOD_LIT0, 0, 0, "sp_process_ppid()", 0},
      {"uid", MOD_LIT0, 0, 0, "((sp_int)getuid())", 0}, {"gid", MOD_LIT0, 0, 0, "((sp_int)getgid())", 0},
      {"euid", MOD_LIT0, 0, 0, "((sp_int)geteuid())", 0}, {"egid", MOD_LIT0, 0, 0, "((sp_int)getegid())", 0},
      {"getpgrp", MOD_LIT0, 0, 0, "((sp_int)getpgrp())", 0}, {"setsid", MOD_LIT0, 0, 0, "sp_process_setsid()", 0},
      {"argv0", MOD_LIT0, 0, 0, "sp_process_argv0()", 0}, {"groups", MOD_LIT0, 0, 0, "sp_process_groups()", 0},
      {"getpgid", MOD_INT1, 1, 1, "sp_process_getpgid", 0}, {"setpgid", MOD_INT2, 2, 2, "sp_process_setpgid", 0},
      {"getpriority", MOD_INT2, 2, 2, "sp_process_getpriority", 0}, {"__sp_fork_result", PROCOP_FORK_RESULT, 2, 2, NULL, 0},
      {"setproctitle", PROCOP_SETPROCTITLE, 1, 1, NULL, 0}, {"getsid", PROCOP_GETSID, 0, 1, NULL, 0},
      {"clock_gettime", PROCOP_CLOCK, 1, -1, NULL, 0}, {"clock_getres", PROCOP_CLOCK, 1, -1, NULL, 1},
      {"getrlimit", PROCOP_RLIMIT, 1, 1, NULL, 0}, {"setrlimit", PROCOP_RLIMIT, 2, 3, NULL, 0},
      {"daemon", PROCOP_DAEMON, 0, -1, NULL, 0},
      {"__sp_popen_attach", PROCOP_POPEN_ATTACH, 2, 2, NULL, 0}, {"__sp_popen_duplex", PROCOP_POPEN_DUPLEX, 0, 0, NULL, 0},
    };
    const ModArm *arm = MOD_ARM_FIND(k_process_mod_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      switch (arm->op) {
      case PROCOP_FORK_RESULT:
        buf_puts(b, "sp_kernel_fork_result("); emit_boxed(c, argv[0], b);
        buf_puts(b, ", "); emit_expr(c, argv[1], b); buf_puts(b, ")");
        return 1;
      /* IO.popen without a block (builtins/io_popen.rb): the child the
         handle's close reaps (the handle answered, an IO), and the pair a mode of both reads and writes
         talks to the child through */
      case PROCOP_POPEN_ATTACH:
        buf_puts(b, "sp_io_popen_attach(sp_poly_as_io("); emit_boxed(c, argv[0], b);
        buf_puts(b, ", \"__sp_popen_attach\"), "); emit_int_expr(c, argv[1], b); buf_puts(b, ")");
        return 1;
      case PROCOP_POPEN_DUPLEX: {
        int tf = ++g_tmp, ta = ++g_tmp, tb = ++g_tmp, tp = ++g_tmp;
        buf_printf(b, "({ int _t%d[2]; sp_io_popen_duplex_pair(_t%d);"
                      " sp_File *_t%d = sp_io_popen_duplex_end(_t%d, 0); SP_GC_ROOT(_t%d);"
                      " sp_File *_t%d = sp_io_popen_duplex_end(_t%d, 1); SP_GC_ROOT(_t%d);"
                      " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                      " sp_PolyArray_push(_t%d, sp_box_obj(_t%d, SP_BUILTIN_IO));"
                      " sp_PolyArray_push(_t%d, sp_box_obj(_t%d, SP_BUILTIN_IO)); _t%d; })",
                   tf, tf, ta, tf, ta, tb, tf, tb, tp, tp, tp, ta, tp, tb, tp);
        return 1;
      }
      case PROCOP_SETPROCTITLE:
        buf_puts(b, "sp_process_setproctitle(sp_poly_arg_str_handle("); emit_boxed(c, argv[0], b); buf_puts(b, "))");
        return 1;
      case PROCOP_GETSID:
        buf_puts(b, "((sp_int)getsid(");
        if (argc == 1) emit_int_expr(c, argv[0], b); else buf_puts(b, "0");
        buf_puts(b, "))"); return 1;
      case PROCOP_CLOCK: {
        /* honor the clock id, and the unit (default :float_second). An integer
           unit yields an Integer; the float units and the default yield a Float.
           clock_getres (#3045) differs only in the runtime call. */
        int is_res = arm->flag;
        const char *unit = NULL;
        if (argc >= 2 && nt_kind(nt, argv[1]) == NK_SymbolNode)
          unit = nt_str(nt, argv[1], "value");
        /* a unit that is not a Symbol literal (a local, a keyword hash, a
           String) is judged at run time: the clock id runs first, then the
           unit; the result is boxed, an Integer or a Float by the unit */
        if (argc == 2 && !unit && nt_kind(nt, argv[1]) != NK_NilNode) {
          int t = ++g_tmp;
          buf_printf(b, "({ sp_int _clk%d = ", t);
          if (!emit_clock_id(c, argv[0], is_res, b)) emit_int_expr(c, argv[0], b);
          buf_printf(b, "; sp_RbVal _clu%d = ", t);
          emit_boxed(c, argv[1], b);
          buf_printf(b, "; sp_process_clock_dyn(_clk%d, _clu%d, %d); })", t, t, is_res);
          return 1;
        }
        /* an unknown literal unit is CRuby's ArgumentError, not a silent
           float_second (#2727) */
        static const struct { const char *u; int div; uint8_t is_int; const char *scale; } clock_units[] = {
          {"nanosecond", 0, 1, ""}, {"microsecond", 1000, 1, NULL},
          {"millisecond", 1000000, 1, NULL}, {"second", 1000000000, 1, NULL},
          {"float_microsecond", 0, 0, " / 1e3"}, {"float_millisecond", 0, 0, " / 1e6"},
          {"float_second", 0, 0, " / 1e9"},
        };
        int div = 0, is_int = 0;
        const char *scale = " / 1e9";
        if (unit) {
          int found = 0;
          for (size_t ui = 0; ui < sizeof(clock_units) / sizeof(clock_units[0]); ui++) {
            if (sp_streq(unit, clock_units[ui].u)) {
              div = clock_units[ui].div;
              is_int = clock_units[ui].is_int;
              scale = clock_units[ui].scale;
              found = 1;
              break;
            }
          }
          if (!found) {
            buf_printf(b, "({ sp_raise_cls(\"ArgumentError\", (&(\"\\xff\" \"unexpected unit: %s\")[1])); 0.0; })", unit);
            return 1;
          }
        }
        int ns_per_unit = !is_res && div && div < 1000000000 ? div : 1;
        /* an integer unit on a 32-bit target: the 64-bit count is boxed, a
           Bignum past sp_int (epoch milliseconds are 41 bits) */
        int wide = sp_target_int_bits == 32 && is_int;
        if (wide) buf_puts(b, "sp_box_i64(");
        buf_puts(b, div ? "({ int64_t _clock_ticks = " : "(");
        buf_puts(b, is_res ? "sp_process_clock_res_ns(" : "sp_process_clock_units(");
        if (!emit_clock_id(c, argv[0], is_res, b)) emit_int_expr(c, argv[0], b);
        if (!is_res) buf_printf(b, ", %d", ns_per_unit);
        buf_puts(b, ")");
        if (div) buf_printf(b, "; _clock_ticks / %d - (_clock_ticks %% %d < 0); })", div / ns_per_unit, div / ns_per_unit);
        else buf_printf(b, "%s)", scale);
        if (wide) buf_puts(b, ")");
        return 1;
      }
      case PROCOP_RLIMIT: {
        refuse_from_plan(c, id, CRF_CALL_SHAPE, "refuse-call-shape");
        buf_puts(b, "({ ");
        int first = emit_rooted_arg_list(c, argv, argc, ROOT_ARG_BOXED, NULL, b);
        if (argc == 1) buf_printf(b, "sp_process_getrlimit(_t%d); })", first);
        else buf_printf(b, "sp_process_setrlimit(_t%d, _t%d, _t%d); })", first, first + 1, first + argc - 1);
        return 1;
      }
      case PROCOP_DAEMON: {
        /* Process.daemon(nochdir = nil, noclose = nil): every argument is
           evaluated first; then, as CRuby goes, a platform with no fork raises
           NotImplementedError, the count is checked, and the flags are checked
           noclose first */
        refuse_from_plan(c, id, CRF_CALL_SHAPE, "refuse-call-shape");
        int t = ++g_tmp;
        buf_puts(b, "({ ");
        for (int k = 0; k < 2 || k < argc; k++) {
          buf_printf(b, "sp_RbVal _t%d_%d = ", t, k);
          if (k < argc) emit_boxed(c, argv[k], b); else buf_puts(b, "sp_box_nil()");
          buf_puts(b, "; ");
        }
        buf_puts(b, "sp_process_daemon_available(); ");
        if (argc > 2)
          buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected 0..2)\"); (sp_int)0; })", argc);
        else
          buf_printf(b, "int _t%d_cl = sp_process_daemon_flag(_t%d_1, \"noclose\"); "
                        "sp_process_daemon(sp_process_daemon_flag(_t%d_0, \"nochdir\"), _t%d_cl); })", t, t, t, t);
        return 1;
      }
      default: break;
      }
    }
  }

  /* Integer.sqrt(n) -> integer square root (exact, Newton's method) */
  if (rcore == CORE_INTEGER && sp_streq(name, "sqrt") && argc == 1) {
    if (repr_of(c, argv[0]).big) {
      buf_puts(b, "sp_bigint_isqrt("); emit_expr(c, argv[0], b); buf_puts(b, ")");  /* (#2420) */
      return 1;
    }
    if (repr_of(c, argv[0]).kind == RK_BOXED) {
      buf_puts(b, repr_of(c, id).kind == RK_BOXED ? "sp_poly_isqrt_v(" : "sp_poly_isqrt(");
      emit_boxed(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (repr_as_ty(c, argv[0]) == TY_FLOAT && !nt_argv_has_splat(nt, argv, argc)) {
      buf_puts(b, "sp_float_isqrt("); emit_scalar_operand(c, argv[0], "SP_FLT(0.0)", b); buf_puts(b, ")");
      return 1;
    }
    if (node_num_own_to_int(c, argv[0])) { buf_puts(b, "sp_int_sqrt_arg("); emit_boxed(c, argv[0], b); }
    else { buf_puts(b, "sp_int_sqrt("); emit_int_expr(c, argv[0], b); }
    buf_puts(b, ")");
    return 1;
  }

  /* Marshal: dump a value to a binary String, load one back as poly */
  if (rcore == CORE_MARSHAL) {
    enum { MAROP_DUMP2 = MOD_OP_BASE, MAROP_LOAD };
    static const ModArm k_marshal_arms[] = {
      {"dump", MOD_BOXED1, 1, 1, "sp_marshal_dump", 0}, {"dump", MAROP_DUMP2, 2, 2, NULL, 0},
      {"load", MAROP_LOAD, 1, 3, NULL, 0},
    };
    const ModArm *arm = MOD_ARM_FIND(k_marshal_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      switch (arm->op) {
      case MAROP_DUMP2:
        /* Marshal.dump(obj, io): the bytes go to the stream and the stream comes
           back. Written binary -- a dump is full of NULs, so the length has to
           come from the header rather than from strlen. */
        if (repr_as_ty(c, argv[1]) == TY_IO) {
          int t = ++g_tmp;
          buf_printf(b, "({ sp_File *_t%d = ", t); emit_expr(c, argv[1], b);
          buf_printf(b, "; sp_File_write_bin(_t%d, sp_marshal_dump(", t);
          emit_boxed(c, argv[0], b);
          buf_printf(b, ")); _t%d; })", t);
          return 1;
        }
        break;
      case MAROP_LOAD: {
        /* (source, proc = nil, freeze: false) */
        int kw = argc > 1 && nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode ? argv[argc - 1] : -1, kn = 0;
        int fz = kw >= 0 ? struct_kwarg_value(c, kw, "freeze") : -1, pr = argc - (kw >= 0) == 2 ? argv[1] : -1;
        if (kw >= 0) nt_arr(nt, kw, "elements", &kn);
        if (argc - (kw >= 0) > 2 || nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_FORWARDING) ||
            (kw >= 0 && (fz < 0 || kn != 1))) break;
        /* Marshal.load takes either the bytes or an IO to read them from. The
           stream form used to reach emit_str_expr, which handed the sp_File*
           over as though the handle itself were the bytes (#4112). A value
           that may be either is asked when it runs, and an IO beside other
           arguments is read once they are evaluated. */
        int t = ++g_tmp, io = repr_as_ty(c, argv[0]) == TY_IO, box = !io && repr_of(c, argv[0]).kind == RK_BOXED;
        if (io || box) {
          buf_printf(b, io ? "({ sp_File *_s%d = " : "({ sp_RbVal _s%d = ", t);
          if (io) emit_expr(c, argv[0], b); else emit_boxed(c, argv[0], b);
          buf_printf(b, "; %s(_s%d); const char *_t%d = NULL", io ? "SP_GC_ROOT" : "SP_GC_ROOT_RBVAL", t, t);
        }
        else { buf_printf(b, "({ const char *_t%d = ", t); emit_str_expr(c, argv[0], b); }
        buf_printf(b, "; SP_GC_ROOT_STR(_t%d);", t);
        if (argc > 1) {
          buf_printf(b, " sp_marshal_each _e%d = { sp_box_nil(), 0, sp_str_uminus_val }; SP_GC_ROOT_RBVAL(_e%d.proc);", t, t);
          if (pr >= 0) { buf_printf(b, " _e%d.proc = ", t); emit_boxed(c, pr, b); buf_puts(b, ";"); }
          if (fz >= 0) { buf_printf(b, " _e%d.freeze = ", t); emit_cond(c, fz, b); buf_puts(b, ";"); }
          if (pr >= 0) buf_printf(b, " sp_marshal_proc_arg(_e%d.proc);", t);
        }
        if (io || box) buf_printf(b, " _t%d = %s(_s%d);", t, io ? "sp_File_read" : "sp_marshal_src", t);
        if (argc > 1) {
          buf_printf(b, " sp_marshal_load_each(_t%d, (sp_int)sp_str_byte_len(_t%d), sp_marshal_each_value, &_e%d); })", t, t, t);
          return 1;
        }
        buf_printf(b, " sp_marshal_load(_t%d, (sp_int)sp_str_byte_len(_t%d)); })", t, t);
        return 1;
      }
      default: break;
      }
    }
  }

  /* Warning[category] / Warning[category] = flag / Warning.warn(msg) /
     Warning.categories: the category flags live in the runtime
     (sp_warning_*, lib/sp_cold.c), so a program can silence or re-enable
     a category at run time and Kernel#warn's `category:` gate reads the
     same flags. */
  if (rcore == CORE_WARNING) {
    enum { WOP_AREF = MOD_OP_BASE, WOP_ASET };
    static const ModArm k_warning_arms[] = {
      {"categories", MOD_LIT0, 0, 0, "sp_warning_categories()", 0}, {"warn", MOD_STR1, 1, -1, "sp_warning_warn", 0},
      {"[]", WOP_AREF, 1, 1, NULL, 0}, {"[]=", WOP_ASET, 2, 2, NULL, 0},
    };
    const ModArm *arm = MOD_ARM_FIND(k_warning_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      int cat_ok = argc >= 1 && nt_type(nt, argv[0]);
      switch (arm->op) {
      case WOP_AREF:
        if (!cat_ok) break;
        buf_puts(b, "sp_warning_aref(");
        emit_warning_cat(c, argv[0], b);
        buf_puts(b, ")");
        return 1;
      case WOP_ASET:
        if (!cat_ok) break;
        {
          int kind = warning_cat_kind(c, argv[0]);
          if (kind == WCAT_LITERAL) {
            int tv = ++g_tmp;
            buf_printf(b, "({ sp_RbVal _t%d = ", tv);
            emit_boxed(c, argv[1], b);
            buf_puts(b, "; sp_warning_aset(");
            emit_warning_cat(c, argv[0], b);
            buf_printf(b, ", sp_poly_truthy(_t%d)); _t%d; })", tv, tv);
            return 1;
          }
          /* the category is evaluated first and checked after the value, as
             CRuby's []= takes both; a boxed one is rooted across the value */
          int tc = ++g_tmp, tv = ++g_tmp;
          if (kind == WCAT_SYM) { buf_printf(b, "({ sp_sym _t%d = ", tc); emit_expr(c, argv[0], b); buf_puts(b, "; "); }
          else { buf_puts(b, "({ "); emit_root_boxed_node(c, argv[0], tc, " ", b); }
          buf_printf(b, "sp_RbVal _t%d = ", tv);
          emit_boxed(c, argv[1], b);
          buf_printf(b, "; sp_warning_aset(%s(_t%d), sp_poly_truthy(_t%d)); _t%d; })",
                     kind == WCAT_SYM ? "sp_warning_sym_name" : "sp_warning_cat_name", tc, tv, tv);
          return 1;
        }
      default: break;
      }
    }
  }

  /* Math module functions -> C math.h equivalents (shared catalog in builtin_ops.c
     for plain 1/2-arg float functions; special arms for sqrt/lgamma/frexp/log(x, base)/ldexp). */
  if (rcore == CORE_MATH) {
    enum { MOP_SQRT = MOD_OP_BASE, MOP_LGAMMA, MOP_FREXP, MOP_LOG2, MOP_LDEXP };
    static const ModArm k_math_arms[] = {
      {"lgamma", MOP_LGAMMA, 1, 1, "sp_math_lgamma", 0},
      {"sqrt",   MOP_SQRT,   1, 1, NULL,             0},
      {"frexp",  MOP_FREXP,  1, 1, NULL,             0},
      {"log",    MOP_LOG2,   2, 2, NULL,             0},
      {"ldexp",  MOP_LDEXP,  2, 2, NULL,             0},
    };
    const ModArm *arm = MOD_ARM_FIND(k_math_arms, name, argc);
    if (arm) {
      switch (arm->op) {
      case MOP_LGAMMA:
        buf_printf(b, "%s(", arm->fn); emit_math_arg(c, argv[0], b); buf_puts(b, ")");
        return 1;
      case MOP_SQRT:
        if (repr_as_ty(c, argv[0]) == TY_COMPLEX) {
          buf_puts(b, "sp_complex_math_sqrt("); emit_expr(c, argv[0], b); buf_puts(b, ")");
          return 1;
        }
        if (repr_as_ty(c, id) == TY_POLY) {
          buf_puts(b, "sp_poly_math_sqrt("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
          return 1;
        }
        break;
      case MOP_FREXP: {
        /* Math.frexp(x) -> [fraction, exponent] as a poly array */
        int te = ++g_tmp, tf = ++g_tmp, o = ++g_tmp;
        buf_printf(b, "({ int _t%d; sp_float _t%d = frexp(", te, tf);
        emit_math_arg(c, argv[0], b);
        buf_printf(b, ", &_t%d); sp_PolyArray *_t%d = sp_PolyArray_new();"
                      " sp_PolyArray_push(_t%d, sp_box_float(_t%d));"
                      " sp_PolyArray_push(_t%d, sp_box_int(_t%d)); _t%d; })",
                   te, o, o, tf, o, te, o);
        return 1;
      }
      case MOP_LOG2: {
        int t0 = ++g_tmp, t1 = ++g_tmp;
        /* the argument value is captured into a scratch buffer so a
           sub-expression that hoists (an array-literal builder for `[..].max`)
           writes to g_pre AHEAD of this declaration rather than inline into
           the middle of it (#2453). */
        if (math_arg_may_be_big(c, argv[0]) || math_arg_may_be_big(c, argv[1])) {
          /* a Bignum past a Float's range is split, not read as Infinity */
          for (int i = 0; i < 2; i++) {
            Buf av; memset(&av, 0, sizeof av); emit_boxed(c, argv[i], &av);
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "sp_RbVal _t%d = %s; ", i ? t1 : t0, av.p ? av.p : "sp_box_nil()"); free(av.p);
            emit_gc_root_tmp(c, TY_POLY, i ? t1 : t0, g_pre);
            buf_puts(g_pre, "\n");
          }
          buf_printf(b, "sp_poly_math_log_base(_t%d, _t%d)", t0, t1);
          return 1;
        }
        Buf a0; memset(&a0, 0, sizeof a0); emit_math_arg(c, argv[0], &a0);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_float _t%d = %s;\n", t0, a0.p ? a0.p : "0"); free(a0.p);
        Buf a1; memset(&a1, 0, sizeof a1); emit_math_arg(c, argv[1], &a1);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_float _t%d = %s;\n", t1, a1.p ? a1.p : "0"); free(a1.p);
        /* computed as CRuby computes it (sp_math_log_base) */
        buf_printf(b, "%s(_t%d, _t%d)", bop_math_c_fn(BMATH_LOG_BASE), t0, t1);
        return 1;
      }
      case MOP_LDEXP:
        /* the exponent converts as CRuby's NUM2INT: a Bignum past a C long
           raises RangeError (#2616), and so does a value past a C int, which
           a cast would silently wrap (`Math.ldexp(1.0, 2**32)` is not 1.0);
           one whose value fits (`z.bit_length - 100` under promote, a Bignum
           by its type) is that value */
        if (repr_of(c, argv[1]).big) {
          buf_puts(b, "({ sp_float _sp_lx = "); emit_math_arg(c, argv[0], b);
          buf_puts(b, "; sp_Bigint *_sp_le = "); emit_expr(c, argv[1], b);
          buf_puts(b, "; if (!sp_bigint_fits_int(_sp_le)) sp_raise_cls(\"RangeError\", \"bignum too big to convert into 'long'\");"
                      " ldexp(_sp_lx, sp_int_to_cint(sp_bigint_to_int(_sp_le))); })");
          return 1;
        }
        buf_puts(b, "ldexp(");
        emit_math_arg(c, argv[0], b); buf_puts(b, ", sp_int_to_cint(");
        /* the exponent may be a poly array element (`Math.ldexp(f[0], f[1])`):
           emit_int_expr coerces it to sp_int instead of casting a struct (#2592) */
        emit_int_expr(c, argv[1], b); buf_puts(b, "))");
        return 1;
      default: break;
      }
    }
    BopMathOp mop = bop_math_lookup(name, argc);
    const char *mfn = mop != BMATH_NONE ? bop_math_c_fn(mop) : NULL;
    if ((mop == BMATH_LOG || mop == BMATH_LOG2 || mop == BMATH_LOG10) && math_arg_may_be_big(c, argv[0])) {
      buf_printf(b, "sp_poly_math_%s(", name); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (mfn) {
      buf_printf(b, "%s(", mfn);
      emit_math_arg(c, argv[0], b);
      if (argc == 2) { buf_puts(b, ", "); emit_math_arg(c, argv[1], b); }
      buf_puts(b, ")");
      return 1;
    }
  }

  /* JSON.generate(x) / JSON.dump(x) -> serialize a boxed value */
  /* JSON.generate/dump have NO special-case here: they flow through the native
     binding (packages/json -> sp_json_val). A Struct arg serializes via the
     generic sp_obj_to_hash reflection hook (codegen.c), reached from
     sp_json_val, which then serializes the resulting hash. */

  /* `x.to_json` -- CRuby's json defines it on every core class, so the idiom
     `{...}.to_json` inside a user #to_json is ordinary. A user class that
     defines its own to_json keeps the dispatch (this arm declines then). */
  if (recv >= 0 && sp_streq(name, "to_json") && (nt_ref(nt, id, "block") < 0 || json_to_json_drops_block(c, id)) &&
      sp_feature_required("json") && json_to_json_is_builtin(c, id, recv)) {
    /* every builtin's #to_json takes an optional state and nothing more
       (a boxed one, whose class the arity guard cannot name, included) */
    if (argc > 1) {
      buf_puts(b, "({ (void)("); emit_boxed(c, recv, b); buf_puts(b, "); ");
      for (int a = 0; a < argc; a++) { buf_puts(b, "(void)("); emit_boxed(c, argv[a], b); buf_puts(b, "); "); }
      buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected 0..1)\");"
                    " (const char *)0; })", argc);
      return 1;
    }
    /* a state given is read as generate's options (sp_json_generate_options),
       the receiver evaluated first */
    if (argc == 1) {
      g_conv.emitted++;
      int t = ++g_tmp;
      buf_puts(b, "({ "); emit_root_boxed_node(c, recv, t, " ", b);
      buf_printf(b, "sp_json_generate_options(_t%d, ", t); emit_boxed(c, argv[0], b);
      buf_puts(b, ", 2); })");
      return 1;
    }
    buf_puts(b, "sp_json_val("); emit_boxed(c, recv, b); buf_puts(b, ")");
    return 1;
  }

  /* Dir.exist? -> directory test; Dir.exists? was removed in Ruby 4.0 (#2780) */
  if (rcore == CORE_DIR && is_exist_alias(name) && argc == 1) {
    static const ModArm k_dir_exist_arms[] = {
      {"exist?",  MOD_PATH1, 1, 1, "sp_file_directory", 0},
      {"exists?", MOD_OP_BASE, 1, 1, NULL, 0},
    };
    const ModArm *arm = MOD_ARM_FIND(k_dir_exist_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[0], b);
      buf_puts(b, "); sp_raise_cls(\"NoMethodError\", \"undefined method 'exists?' for class Dir\"); (sp_bool)0; })");
      return 1;
    }
  }
  return 0;
}

/* the class methods of the builtin classes named by a constant (Thread, an exception class, ...), ahead of the Class.new dispatch */
/* A family (or socktype) argument of Socket.getaddrinfo: nil or absent is 0
   (unrestricted), anything else goes to sp_sock_addrinfo_hint, which reads an
   Integer, or a String or Symbol name, as CRuby does. */
static void emit_getaddrinfo_hint(Compiler *c, int arg, int is_family, Buf *b) {
  if (arg < 0 || nt_kind(c->nt, arg) == NK_NilNode) {
    buf_puts(b, "0");
    return;
  }
  buf_puts(b, "sp_sock_addrinfo_hint(");
  emit_boxed(c, arg, b);
  buf_printf(b, ", %d)", is_family);
}

/* A domain or socket type argument of Socket.new, Socket.pair or
   UDPSocket.new: an Integer as it is, and a value that may be a String or a
   Symbol naming the constant through sp_sock_family_arg, as CRuby reads it */
void emit_sock_family_arg(Compiler *c, int arg, int is_family, Buf *b) {
  TyKind t = repr_as_ty(c, arg);
  if (t != TY_STRING && t != TY_SYMBOL && t != TY_POLY) {
    emit_int_expr(c, arg, b);
    return;
  }
  buf_puts(b, "sp_sock_family_arg(");
  emit_boxed(c, arg, b);
  buf_printf(b, ", %d)", is_family);
}

/* A port argument: an Integer as it is, and a String (a number, or a
   service name such as "http" that getservbyname(3) knows) through
   sp_sock_port_arg, as CRuby takes either wherever a port goes */
void emit_sock_port_arg(Compiler *c, int arg, Buf *b) {
  TyKind t = repr_as_ty(c, arg);
  if (t != TY_STRING && t != TY_POLY) {
    emit_int_expr(c, arg, b);
    return;
  }
  buf_puts(b, "sp_sock_port_arg(");
  emit_boxed(c, arg, b);
  buf_puts(b, ")");
}

/* [end0, end1] of a socket pair: Socket.pair(domain, type[, protocol]), or
   UNIXSocket.pair([type[, protocol]]) with AF_UNIX and SOCK_STREAM for an
   argument it leaves out (`dom` / `type` -1). The two descriptors stay in
   the call's own array until both handles exist. */
static void emit_sock_pair(Compiler *c, int dom, int type, int proto, int is_unix, Buf *b) {
  int tf = ++g_tmp, ta = ++g_tmp, tb = ++g_tmp, tp = ++g_tmp;
  buf_printf(b, "({ int _t%d[2]; sp_sock_socketpair(", tf);
  if (dom >= 0) emit_sock_family_arg(c, dom, 1, b); else buf_puts(b, "sp_sock_const(\"AF_UNIX\")");
  buf_puts(b, ", ");
  if (type >= 0) emit_sock_family_arg(c, type, 0, b); else buf_puts(b, "sp_sock_const(\"SOCK_STREAM\")");
  buf_puts(b, ", ");
  if (proto >= 0) emit_int_expr(c, proto, b); else buf_puts(b, "0");
  buf_printf(b, ", _t%d); sp_File *_t%d = sp_sock_pair_handle(_t%d, 0, %d); SP_GC_ROOT(_t%d);"
                " sp_File *_t%d = sp_sock_pair_handle(_t%d, 1, %d); SP_GC_ROOT(_t%d);"
                " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                " sp_PolyArray_push(_t%d, sp_box_obj(_t%d, SP_BUILTIN_IO));"
                " sp_PolyArray_push(_t%d, sp_box_obj(_t%d, SP_BUILTIN_IO)); _t%d; })",
             tf, ta, tf, is_unix, ta, tb, tf, is_unix, tb, tp, tp, tp, ta, tp, tb, tp);
}

/* TCPSocket.new(host, port, connect_timeout: t): the connect that gives up
   after t seconds. Host, port and t are evaluated once each, in the order
   CRuby evaluates the arguments. t goes through its box: nil is no limit,
   and anything else converts as a time interval does (a negative number,
   or a value that is not a number, raises as CRuby's does). Returns 0 for
   a call without the keyword, which emits nothing. */
int emit_tcp_connect_timeout(Compiler *c, int argc, const int *argv, Buf *b) {
  int kwh = argc >= 3 ? nt_argv_kwh(c->nt, argv, argc) : -1;
  int tv = kwh >= 0 ? struct_kwarg_value(c, kwh, "connect_timeout") : -1;
  if (tv < 0) return 0;
  int th = ++g_tmp, tp = ++g_tmp, tt = ++g_tmp;
  buf_puts(b, "({ "); emit_root_str_node(c, argv[0], 0, th, " ", b);
  buf_printf(b, "sp_int _t%d = ", tp); emit_int_expr(c, argv[1], b);
  buf_printf(b, "; sp_RbVal _t%d = ", tt); emit_boxed(c, tv, b);
  buf_printf(b, "; sp_sock_tcp_connect_timeout(_t%d, _t%d, _t%d.tag == SP_TAG_NIL ? -SP_FLT(1.0) : sp_io_wait_interval(_t%d)); })",
             th, tp, tt, tt);
  return 1;
}

/* Socket::Option.new(family, level, optname, data) / .int / .bool /
   .linger(onoff, secs): each argument boxed and read as CRuby's option.c
   reads it (lib/sp_io.c), left to right. Ahead of the other call arms,
   which read Socket::Option as a Socket constant. */
int emit_socket_option_cmethod(Compiler *c, Buf *b, const char *name, int recv, int argc, const int *argv) {
  if (recv < 0 || !sp_feature_required("socket")) return 0;
  /* opt.instance_of? / is_a? / kind_of?(Socket::Option) */
  if (argc == 1 && is_socket_option_const(c->nt, argv[0]) &&
      (sp_streq(name, "instance_of?") || sp_streq(name, "is_a?") || sp_streq(name, "kind_of?"))) {
    if (repr_as_ty(c, recv) == TY_SOCKOPT) {
      buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") != NULL)");
      return 1;
    }
    int t = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_boxed(c, recv, b);
    buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_SOCKOPT && _t%d.v.p; })", t, t, t);
    return 1;
  }
  /* a boxed value's, against Addrinfo: the sender #recvfrom pairs a payload
     with (a program's class of that name is asked as its own) */
  if (argc == 1 && repr_of(c, recv).kind == RK_BOXED && nt_kind(c->nt, argv[0]) == NK_ConstantReadNode &&
      sp_streq(nt_str(c->nt, argv[0], "name"), "Addrinfo") && const_node_class_index(c, argv[0]) < 0 &&
      (sp_streq(name, "instance_of?") || sp_streq(name, "is_a?") || sp_streq(name, "kind_of?"))) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_boxed(c, recv, b);
    buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_ADDRINFO && _t%d.v.p; })", t, t, t);
    return 1;
  }
  /* and of a typed option or Addrinfo against another constant: each is its
     own class, whose ancestors are Object, Kernel and BasicObject */
  TyKind rt = repr_as_ty(c, recv);
  if (argc == 1 && (rt == TY_SOCKOPT || rt == TY_ADDRINFO) && nt_kind(c->nt, argv[0]) == NK_ConstantReadNode &&
      (sp_streq(name, "instance_of?") || sp_streq(name, "is_a?") || sp_streq(name, "kind_of?"))) {
    const char *an = nt_str(c->nt, argv[0], "name");
    if (an && const_node_class_index(c, argv[0]) < 0) {
      int own = rt == TY_ADDRINFO && sp_streq(an, "Addrinfo");
      int anc = sp_streq(an, "Object") || sp_streq(an, "Kernel") || sp_streq(an, "BasicObject");
      buf_puts(b, "(("); emit_expr(c, recv, b);
      buf_printf(b, ") != NULL && %d)", own || (!sp_streq(name, "instance_of?") && anc));
      return 1;
    }
  }
  if (!is_socket_option_const(c->nt, recv)) return 0;
  static const ModArm k_sockopt_arms[] = {
    {"new", MOD_OP_BASE, 4, 4, "sp_sockopt_make", 0}, {"int", MOD_OP_BASE, 4, 4, "sp_sockopt_int_new", 0},
    {"bool", MOD_OP_BASE, 4, 4, "sp_sockopt_bool_new", 0}, {"linger", MOD_OP_BASE, 2, 2, "sp_sockopt_linger_new", 0},
  };
  const ModArm *arm = MOD_ARM_FIND(k_sockopt_arms, name, argc);
  if (!arm) return 0;
  int tv[4];
  buf_puts(b, "({ ");
  for (int k = 0; k < argc; k++) {
    tv[k] = ++g_tmp;
    buf_printf(b, "sp_RbVal _t%d = ", tv[k]);
    emit_boxed(c, argv[k], b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", tv[k]);
  }
  buf_printf(b, "%s(", arm->fn);
  for (int k = 0; k < argc; k++) buf_printf(b, "%s_t%d", k ? ", " : "", tv[k]);
  buf_puts(b, "); })");
  return 1;
}

int emit_call_builtin_cmethod_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* Thread class methods: Thread.current / Thread.pass (recv is the Thread
     constant). Handled before the Class.new dispatch since they are not `new`. */
  const char *tcn = recv >= 0 ? const_recv_builtin_name(c, recv) : NULL;
  if (tcn) {
    /* IO.popen is not implemented: refused at compile time, as an
       unsupported API is, rather than a NoMethodError the first time the
       line runs (#7199). A program's own IO.popen is its own. */
    /* Time.httpdate / rfc2822 / xmlschema / parse: the runtime parser of
       that format. A nil argument reaches it as NULL, which it answers as
       CRuby does (time.rb matches a regexp against it, Date._parse wants a
       String). The fixed-format parsers match their regexp against a Symbol
       too, so they read its name; any other non-String is CRuby's
       TypeError, or for httpdate, whose regexp is matched with
       String#match?, its NoMethodError. */
    { const char *tfn = time_strict_parser_call(c, id);
      if (tfn) {
        TyKind at = repr_as_ty(c, argv[0]);
        int sym_ok = !sp_streq(tfn, "sp_time_s_parse");
        if (at == TY_STRING || at == TY_NIL) {
          buf_printf(b, "%s(", tfn);
          if (at == TY_STRING) emit_expr(c, argv[0], b);
          else buf_puts(b, "(const char *)0");
          buf_puts(b, ")");
        }
        else {
          int tv = ++g_tmp;
          buf_printf(b, "({ sp_RbVal _t%d = ", tv);
          emit_boxed(c, argv[0], b);
          buf_puts(b, "; ");
          if (sym_ok) buf_printf(b, "_t%d.tag == SP_TAG_SYM ? sp_time_s_parse_sym(%s, sp_sym_to_s((sp_sym)_t%d.v.i)) : ", tv, tfn, tv);
          buf_printf(b, "%s(_t%d.tag == SP_TAG_NIL ? (const char *)0 : ", tfn, tv);
          if (sp_streq(tfn, "sp_time_s_httpdate"))
            buf_printf(b, "!sp_rbval_is_string(_t%d)"
                          " ? (sp_raise_nomethod(sp_nomethod_msg(\"match?\", _t%d)), (const char *)0) : ", tv, tv);
          buf_printf(b, "sp_poly_arg_str_chk(_t%d)); })", tv);
        }
        return 1;
      } }
    /* Time.strptime, and a Time.parse the parser above does not take,
       refused here under --defer-refusals (the pass ahead of emission
       refuses them otherwise; see reject_time_parse) */
    { char tpm[320];
      if (defer_refusals_at(c, id) && time_parse_refusal(c, id, tpm, sizeof tpm)) {
        unsupported_feature(c, id, tpm);
        buf_puts(b, "sp_box_nil()");
        return 1;
      } }
    if (tcn && (sp_streq(tcn, "IO") || sp_streq(tcn, "File")) && sp_streq(name, "popen")) {
      int ioc = comp_core_class(c, builtin_core_class_slot(tcn));
      if (ioc < 0 || cplan_cmethod_target(c, id, ioc, name, 0) < 0) {
        unsupported_feature(c, id, "IO.popen is not supported (Open3.capture2 / capture3 or Process.spawn cover its uses)");
        buf_puts(b, "sp_box_nil()");
        return 1;
      }
    }
    /* Exception.to_tty? reports whether stderr is a terminal (#2757). */
    if (tcn && is_exc_name(tcn) && sp_streq(name, "to_tty?") && argc == 0) {
      buf_puts(b, "(isatty(2) != 0)"); return 1;
    }
    /* Addrinfo.tcp(host, port) / .udp(host, port) / .ip(host) / .unix(path) */
    if (tcn && sp_streq(tcn, "Addrinfo") && sp_feature_required("socket")) {
      enum { AIOP_TCP_UDP = MOD_OP_BASE, AIOP_IP, AIOP_UNIX1, AIOP_UNIX2, AIOP_NEW, AIOP_GAI };
      static const ModArm k_addrinfo_arms[] = {
        {"tcp", AIOP_TCP_UDP, 2, 2, "SOCK_STREAM", 0}, {"udp", AIOP_TCP_UDP, 2, 2, "SOCK_DGRAM", 0},
        {"ip", AIOP_IP, 1, 1, NULL, 0}, {"unix", AIOP_UNIX1, 1, 1, NULL, 0}, {"unix", AIOP_UNIX2, 2, 2, NULL, 0},
        {"new", AIOP_NEW, 1, 4, NULL, 0}, {"getaddrinfo", AIOP_GAI, 2, 6, NULL, 0},
      };
      const ModArm *arm = MOD_ARM_FIND(k_addrinfo_arms, name, argc);
      if (arm) {
        switch (arm->op) {
        case AIOP_TCP_UDP:
          buf_puts(b, "sp_addrinfo_resolve("); emit_str_expr(c, argv[0], b); buf_puts(b, ", ");
          emit_int_expr(c, argv[1], b);
          buf_printf(b, ", sp_sock_const(\"%s\"))", arm->fn);
          return 1;
        case AIOP_IP:
          buf_puts(b, "sp_addrinfo_resolve("); emit_str_expr(c, argv[0], b); buf_puts(b, ", 0, 0)");
          return 1;
        case AIOP_UNIX1:
          buf_puts(b, "sp_addrinfo_unix("); emit_str_expr(c, argv[0], b);
          buf_puts(b, ", sp_sock_const(\"SOCK_STREAM\"))");
          return 1;
        case AIOP_UNIX2: {
          /* Addrinfo.unix(path, socktype): a Symbol, a String or an Integer
             names the type, as Socket.new reads it; nil is SOCK_STREAM. The
             path is evaluated first, as Ruby does. */
          int tp = ++g_tmp, tt = ++g_tmp;
          buf_puts(b, "({ "); emit_root_str_node(c, argv[0], 0, tp, " ", b);
          buf_printf(b, "sp_int _t%d = ", tt);
          if (repr_as_ty(c, argv[1]) == TY_NIL) buf_puts(b, "sp_sock_const(\"SOCK_STREAM\")");
          else emit_sock_family_arg(c, argv[1], 0, b);
          buf_printf(b, "; sp_addrinfo_unix(_t%d, _t%d); })", tp, tt);
          return 1;
        }
        case AIOP_GAI: {
          /* Addrinfo.getaddrinfo(host, port, family, socktype, protocol,
             flags): a nil host is the loopback without AI_PASSIVE and the
             wildcard with it, as getaddrinfo(3) reads them */
          int th = ++g_tmp, tp = ++g_tmp, tv[4];
          buf_printf(b, "({ const char *_t%d = ", th);
          emit_native_value_arg(c, "string?", argv[0], b);
          buf_printf(b, "; SP_GC_ROOT_STR(_t%d); sp_int _t%d = ", th, tp);
          if (nt_kind(c->nt, argv[1]) == NK_NilNode) buf_puts(b, "0"); else emit_sock_port_arg(c, argv[1], b);
          buf_puts(b, "; ");
          for (int k = 0; k < 4; k++) {
            tv[k] = ++g_tmp;
            buf_printf(b, "sp_RbVal _t%d = ", tv[k]);
            if (k + 2 < argc) emit_boxed(c, argv[k + 2], b); else buf_puts(b, "sp_box_nil()");
            buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", tv[k]);
          }
          buf_printf(b, "sp_addrinfo_getaddrinfo(_t%d, _t%d, _t%d, _t%d, _t%d, _t%d); })", th, tp, tv[0], tv[1], tv[2], tv[3]);
          return 1;
        }
        case AIOP_NEW: {
          /* Addrinfo.new(sockaddr[, family[, socktype[, protocol]]]): a
             packed sockaddr or an address array, each argument boxed and
             read as CRuby's addrinfo_initialize reads it (lib/sp_io.c),
             left to right */
          int tv[4];
          buf_puts(b, "({ ");
          for (int k = 0; k < 4; k++) {
            tv[k] = ++g_tmp;
            buf_printf(b, "sp_RbVal _t%d = ", tv[k]);
            if (k < argc) emit_boxed(c, argv[k], b); else buf_puts(b, "sp_box_nil()");
            buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", tv[k]);
          }
          buf_printf(b, "sp_addrinfo_from(_t%d, _t%d, _t%d, _t%d); })", tv[0], tv[1], tv[2], tv[3]);
          return 1;
        }
        default: break;
        }
      }
    }
    /* IPSocket.getaddress(host), and on the IPSocket classes below it: the
       first address the name resolves to */
    if (tcn && sp_feature_required("socket") && sp_streq(name, "getaddress") && argc == 1 &&
        (sp_streq(tcn, "IPSocket") || sp_streq(tcn, "TCPSocket") || sp_streq(tcn, "UDPSocket"))) {
      int skc = comp_core_class(c, builtin_core_class_slot(tcn));
      if (skc < 0 || cplan_cmethod_target(c, id, skc, name, 0) < 0) {
        buf_puts(b, "sp_sock_getaddress(");
        emit_str_expr(c, argv[0], b);
        buf_puts(b, ")");
        return 1;
      }
    }
    /* TCPSocket.gethostbyname(host): Socket's, with the addresses as text */
    if (tcn && sp_feature_required("socket") && sp_streq(tcn, "TCPSocket") &&
        sp_streq(name, "gethostbyname") && argc == 1) {
      int skc = comp_core_class(c, builtin_core_class_slot(tcn));
      if (skc < 0 || cplan_cmethod_target(c, id, skc, name, 0) < 0) {
        buf_puts(b, "sp_sock_gethostbyname(");
        emit_boxed(c, argv[0], b);
        buf_puts(b, ", 1)");
        return 1;
      }
    }
    /* BasicSocket.do_not_reverse_lookup and its writer, on any socket class:
       one setting they share, which each new socket takes. The writer
       answers its argument; only its truth sets the default. */
    if (tcn && sp_feature_required("socket") && io_family_name(tcn) && !is_io_class_name(tcn)) {
      static const ModArm k_dnrl_arms[] = {
        {"do_not_reverse_lookup",  MOD_LIT0,    0, 0, "sp_sock_dnrl_default", 0},
        {"do_not_reverse_lookup=", MOD_OP_BASE, 1, 1, NULL,                   0},
      };
      const ModArm *darm = MOD_ARM_FIND(k_dnrl_arms, name, argc);
      if (darm) {
        int skc = comp_core_class(c, builtin_core_class_slot(tcn));
        if (skc < 0 || cplan_cmethod_target(c, id, skc, name, 0) < 0) {
          if (emit_mod_simple_arm(c, darm, argv, b)) return 1;
          int tv = ++g_tmp;
          buf_printf(b, "({ sp_RbVal _t%d = ", tv);
          emit_boxed(c, argv[0], b);
          buf_printf(b, "; sp_sock_dnrl_default = sp_poly_truthy(_t%d); ", tv);
          emit_unbox_or_keep(c, repr_as_ty(c, id), tv, b);
          buf_puts(b, "; })");
          return 1;
        }
      }
    }
    /* TCPServer.for_fd(fd) and the other socket classes': the descriptor
       wrapped as that class (BasicSocket.for_fd answers a Socket). */
    if (tcn && sp_feature_required("socket") && io_family_name(tcn) && !is_io_class_name(tcn) &&
        sp_streq(name, "for_fd") && argc == 1) {
      int skc = comp_core_class(c, builtin_core_class_slot(tcn));
      if (skc < 0 || cplan_cmethod_target(c, id, skc, name, 0) < 0) {
        int kind = sp_streq(tcn, "TCPServer") ? 1 : sp_streq(tcn, "TCPSocket") ? 2 :
                   sp_streq(tcn, "UDPSocket") ? 3 : sp_streq(tcn, "UNIXServer") ? 4 :
                   sp_streq(tcn, "UNIXSocket") ? 5 : 0;
        buf_puts(b, "sp_sock_for_fd(");
        emit_int_expr(c, argv[0], b);
        buf_printf(b, ", %d)", kind);
        return 1;
      }
    }
    /* UNIXSocket.pair / .socketpair([type[, protocol]]) -> two connected
       UNIXSockets, as Socket.pair makes them with AF_UNIX */
    if (tcn && sp_streq(tcn, "UNIXSocket") && sp_feature_required("socket") &&
        is_socket_pair_alias(name) && argc <= 2 && nt_ref(nt, id, "block") < 0) {
      int skc = comp_core_class(c, builtin_core_class_slot(tcn));
      if (skc < 0 || cplan_cmethod_target(c, id, skc, name, 0) < 0) {
        emit_sock_pair(c, -1, argc >= 1 ? argv[0] : -1, argc >= 2 ? argv[1] : -1, 1, b);
        return 1;
      }
    }
    /* Socket class methods (#2922) */
    if (tcn && sp_streq(tcn, "Socket") && sp_feature_required("socket")) {
      enum { SOCKOP_CONNECT = MOD_OP_BASE, SOCKOP_PAIR, SOCKOP_PACK_IN, SOCKOP_TCP_SERVER_SOCKETS, SOCKOP_GETADDRINFO,
             SOCKOP_GETSERV, SOCKOP_GETNAMEINFO, SOCKOP_GETHOSTBYNAME, SOCKOP_GETHOSTBYADDR };
      static const ModArm k_socket_arms[] = {
        {"gethostname", MOD_LIT0, 0, 0, "sp_sock_gethostname()", 0}, {"sockaddr_un", MOD_STR1, 1, 1, "sp_sock_pack_sockaddr_un", 0},
        {"pack_sockaddr_un", MOD_STR1, 1, 1, "sp_sock_pack_sockaddr_un", 0}, {"unpack_sockaddr_in", MOD_STR1, 1, 1, "sp_sock_unpack_sockaddr_in", 0},
        {"unpack_sockaddr_un", MOD_STR1, 1, 1, "sp_sock_unpack_sockaddr_un", 0}, {"unix", SOCKOP_CONNECT, 0, -1, NULL, 0},
        {"tcp", SOCKOP_CONNECT, 0, -1, NULL, 1}, {"pair", SOCKOP_PAIR, 2, -1, NULL, 0},
        {"socketpair", SOCKOP_PAIR, 2, -1, NULL, 0}, {"sockaddr_in", SOCKOP_PACK_IN, 2, 2, NULL, 0},
        {"pack_sockaddr_in", SOCKOP_PACK_IN, 2, 2, NULL, 0}, {"tcp_server_sockets", SOCKOP_TCP_SERVER_SOCKETS, 1, 2, NULL, 0},
        {"getaddrinfo", SOCKOP_GETADDRINFO, 2, -1, NULL, 0},
        {"gethostbyname", SOCKOP_GETHOSTBYNAME, 1, 1, NULL, 0}, {"gethostbyaddr", SOCKOP_GETHOSTBYADDR, 1, 2, NULL, 0},
        {"getservbyname", SOCKOP_GETSERV, 1, 2, NULL, 0},
        {"ip_address_list", MOD_LIT0, 0, 0, "sp_sock_ip_address_list()", 0},
        /* (builtins/socket_ifaddr.rb's rows for Socket.getifaddrs) */
        {"__sp_ifaddr_rows", MOD_LIT0, 0, 0, "sp_sock_ifaddr_rows()", 0},
        {"getnameinfo", SOCKOP_GETNAMEINFO, 1, 2, NULL, 0},
      };
      const ModArm *arm = MOD_ARM_FIND(k_socket_arms, name, argc);
      if (arm) {
        if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
        switch (arm->op) {
        case SOCKOP_CONNECT: {
          /* Socket.unix(path) / Socket.tcp(host, port): the connection
             UNIXSocket.new / TCPSocket.new make, as a Socket (#9934). The block
             form, a local address and the timeout options are not served. */
          int tcp = arm->flag;
          if (argc != (tcp ? 2 : 1) || nt_ref(nt, id, "block") >= 0) {
            unsupported_feature(c, id, tcp ? "Socket.tcp with a block, a local address or options; "
                                              "use TCPSocket.new(host, port)"
                                            : "Socket.unix with a block; use UNIXSocket.new(path)");
            buf_puts(b, "NULL");
            return 1;
          }
          buf_puts(b, tcp ? "sp_sock_tcp_socket(" : "sp_sock_unix_socket(");
          emit_str_expr(c, argv[0], b);
          if (tcp) { buf_puts(b, ", "); emit_int_expr(c, argv[1], b); }
          buf_puts(b, ")");
          return 1;
        }
        case SOCKOP_PAIR:
          /* Socket.pair / .socketpair -> [end0, end1] */
          emit_sock_pair(c, argv[0], argv[1], argc >= 3 ? argv[2] : -1, 0, b);
          return 1;
        case SOCKOP_PACK_IN:
          /* Socket.sockaddr_in(port, host) / pack_sockaddr_in (#4137) */
          buf_puts(b, "sp_sock_pack_sockaddr_in(");
          emit_sock_port_arg(c, argv[0], b);
          buf_puts(b, ", ");
          /* a nil host is the loopback, as getaddrinfo(3) takes NULL */
          emit_native_value_arg(c, "string?", argv[1], b);
          buf_puts(b, ")");
          return 1;
        case SOCKOP_TCP_SERVER_SOCKETS:
          /* Socket.tcp_server_sockets([host,] port) -> [Socket, ...]. The block
             form, which yields the Sockets and closes them after, is refused. */
          if (nt_ref(nt, id, "block") >= 0) {
            unsupported_feature(c, id, "Socket.tcp_server_sockets with a block is not supported: call it without one and close the Sockets in an ensure");
          }
          buf_puts(b, "sp_sock_tcp_server_sockets(");
          if (argc == 2 && nt_kind(nt, argv[0]) != NK_NilNode)
            emit_str_expr(c, argv[0], b);
          else buf_puts(b, "NULL");
          buf_puts(b, ", ");
          emit_int_expr(c, argv[argc - 1], b);
          buf_puts(b, ")");
          return 1;
        case SOCKOP_GETSERV:
          /* Socket.getservbyname(service, protocol = "tcp") */
          buf_puts(b, "sp_sock_getservbyname(");
          emit_str_expr(c, argv[0], b);
          buf_puts(b, ", ");
          if (argc > 1) emit_native_value_arg(c, "string?", argv[1], b); else buf_puts(b, "NULL");
          buf_puts(b, ")");
          return 1;
        case SOCKOP_GETHOSTBYNAME:
          buf_puts(b, "sp_sock_gethostbyname(");
          emit_boxed(c, argv[0], b);
          buf_puts(b, ", 0)");
          return 1;
        case SOCKOP_GETHOSTBYADDR:
        case SOCKOP_GETNAMEINFO: {
          /* Socket.getnameinfo(sockaddr, flags = 0) and .gethostbyaddr(address,
             family = nil): both boxed, left to right */
          int ts = ++g_tmp, tf = ++g_tmp;
          buf_printf(b, "({ sp_RbVal _t%d = ", ts); emit_boxed(c, argv[0], b);
          buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", ts, tf);
          if (argc > 1) emit_boxed(c, argv[1], b); else buf_puts(b, "sp_box_nil()");
          buf_printf(b, "; sp_sock_%s(_t%d, _t%d); })", name, ts, tf);
          return 1;
        }
        case SOCKOP_GETADDRINFO:
          buf_puts(b, "sp_sock_getaddrinfo(");
          emit_native_value_arg(c, "string?", argv[0], b);
          buf_puts(b, ", ");
          if (nt_kind(nt, argv[1]) == NK_NilNode) buf_puts(b, "0");
          else emit_sock_port_arg(c, argv[1], b);
          /* the family and socktype restrict the answer, as in CRuby */
          buf_puts(b, ", ");
          emit_getaddrinfo_hint(c, argc > 2 ? argv[2] : -1, 1, b);
          buf_puts(b, ", ");
          emit_getaddrinfo_hint(c, argc > 3 ? argv[3] : -1, 0, b);
          /* reverse_lookup: nil or absent is BasicSocket's setting */
          if (argc > 6) {
            buf_puts(b, ", sp_sock_rl_flag(");
            emit_boxed(c, argv[6], b);
            buf_puts(b, "))");
          }
          else buf_puts(b, ", -1)");
          return 1;
        default: break;
        }
      }
    }
    /* a builtin class's own methods (IO.pipe, IO.select, #2815): its
       class-side rows */
    if (emit_builtin_class_op(c, id, tcn, name, b)) return 1;
    /* Signal module queries (#2735) */
    if (tcn && sp_streq(tcn, "Signal")) {
      enum { SIGOP_SIGNAME = MOD_OP_BASE };
      static const ModArm k_signal_arms[] = {
        {"list", MOD_LIT0, 0, 0, "sp_signal_list()", 0}, {"signame", SIGOP_SIGNAME, 1, 1, NULL, 0},
      };
      const ModArm *arm = MOD_ARM_FIND(k_signal_arms, name, argc);
      if (arm) {
        if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
        if (arm->op == SIGOP_SIGNAME) {
          /* signame takes an Integer; a statically non-Integer argument is a
             TypeError, not a bogus name or a compile abort (#3075, #3076) */
          TyKind sa0 = repr_as_ty(c, argv[0]);
          if (!ty_is_numeric(sa0) && !ty_is_untyped(sa0)) {
            buf_puts(b, "((void)("); emit_boxed(c, argv[0], b);
            buf_puts(b, "), (sp_raise_cls(\"TypeError\", \"no implicit conversion to integer\"), (const char *)0))");
            return 1;
          }
          buf_puts(b, "sp_signal_signame(");
          /* a Float argument truncates toward zero, as CRuby's to_int does (#3105) */
          if (sa0 == TY_FLOAT) { buf_puts(b, "sp_float_arg_i("); emit_float_expr(c, argv[0], b); buf_puts(b, ")"); }
          else emit_int_expr(c, argv[0], b);
          buf_puts(b, ")");
          return 1;
        }
      }
    }
    /* Process.kill, Process.spawn / exec, Process.last_status, Process.wait* */
    if (tcn && sp_streq(tcn, "Process")) {
      enum { BPROCOP_KILL = MOD_OP_BASE, BPROCOP_SPAWN, BPROCOP_WAIT1, BPROCOP_WAIT2 };
      static const ModArm k_process_cmethod_arms[] = {
        {"last_status", MOD_LIT0, 0, 0, "sp_last_process_status()", 0},
        {"waitall", MOD_LIT0, 0, 0, "sp_process_waitall()", 0}, {"kill", BPROCOP_KILL, 2, -1, NULL, 0},
        {"spawn", BPROCOP_SPAWN, 1, -1, NULL, 0}, {"exec", BPROCOP_SPAWN, 1, -1, NULL, 1},
        {"waitpid2", BPROCOP_WAIT1, 0, 1, "sp_process_waitpid2", 0}, {"wait2", BPROCOP_WAIT1, 0, 1, "sp_process_waitpid2", 0},
        {"wait", BPROCOP_WAIT1, 0, 1, "sp_process_waitpid", 0}, {"waitpid", BPROCOP_WAIT1, 0, 1, "sp_process_waitpid", 0},
        {"wait", BPROCOP_WAIT2, 2, 2, NULL, 0}, {"waitpid", BPROCOP_WAIT2, 2, 2, NULL, 0},
        {"wait2", BPROCOP_WAIT2, 2, 2, NULL, 1}, {"waitpid2", BPROCOP_WAIT2, 2, 2, NULL, 1},
      };
      const ModArm *arm = MOD_ARM_FIND(k_process_cmethod_arms, name, argc);
      if (arm) {
        if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
        switch (arm->op) {
        case BPROCOP_KILL: {
          /* Process.kill(sig, *pids): per-pid sends, counting successes (#2750) */
          g_cgp.uses_symbols = 1;   /* :USR1 designators resolve through the sym table */
          int tk5 = ++g_tmp;
          buf_printf(b, "({ sp_int _t%d = 0;", tk5);
          for (int k = 1; k < argc; k++) {
            buf_printf(b, " _t%d += sp_process_kill1(", tk5);
            emit_boxed(c, argv[0], b);
            buf_puts(b, ", ");
            emit_int_expr(c, argv[k], b);
            buf_puts(b, ");");
          }
          buf_printf(b, " _t%d; })", tk5);
          return 1;
        }
        case BPROCOP_SPAWN: {
          /* Process.spawn(cmd, *args, opts) -- CRuby-compatible: cmd is the
             first arg; remaining args are flattened into a positional array;
             the LAST arg is treated as opts only if it is a Hash literal.
             The opts hash is unpacked at the call site: for each known key
             (:in, :out, :err, :pgroup, :rlimit_cpu, :rlimit_as, :chdir,
             :unsetenv_others, :close_others, :umask) we
             emit a sp_poly_hash_get_pair_val call, resolve the value to a
             primitive (Integer fd, true, Integer, String), and push it into
             a flat PolyArray. The runtime (sp_process_spawn) takes the
             flat array positionally -- this keeps the runtime
             TU out of spinel_rt.h's static-inline family entirely. The
             [:child, :out|:err|Integer] redirect is recognized inline. */
          int is_exec = arm->flag;
          g_cgp.uses_symbols = 1;
          int tcmd = ++g_tmp;
          int targs = ++g_tmp;
          int topts = ++g_tmp;
          int extra = argc - 1;
          /* Detect if the last positional arg is a Hash (opts). A splat is the
             argument list, not the options. */
          int last_is_opts = 0;
          if (extra >= 1 && nt_kind(nt, argv[argc - 1]) != NK_SplatNode) {
            TyKind ltk = repr_as_ty(c, argv[argc - 1]);
            /* (a Hash of any typing: `7 => w.fileno` is one of Integers) */
            if (ty_is_hash(ltk) || ty_is_untyped(ltk)) {
              last_is_opts = 1;
            }
          }
          int n_args = extra - (last_is_opts ? 1 : 0);
          int has_splat = nt_argv_has_splat(nt, argv, n_args + 1);
          if (has_splat) {
            /* `spawn(*args)`: the command and its arguments are spread at run
               time, then split, as the literal list is (#7192) */
            int tall = ++g_tmp;
            buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", tall, "");
            for (int k = 0; k <= n_args; k++) {
              if (nt_kind(nt, argv[k]) == NK_SplatNode) {
                int se = nt_ref(nt, argv[k], "expression");
                int ts = ++g_tmp;
                buf_printf(b, " { sp_PolyArray *_t%d = sp_poly_to_poly_array(", ts);
                if (se >= 0) emit_boxed(c, se, b); else buf_puts(b, "sp_box_nil()");
                buf_printf(b, "); for (sp_int _i = 0; _i < _t%d->len; _i++) sp_PolyArray_push(_t%d, _t%d->data[_i]); }",
                           ts, tall, ts);
              }
              else {
                buf_printf(b, " sp_PolyArray_push(_t%d, ", tall);
                emit_boxed(c, argv[k], b);
                buf_puts(b, ");");
              }
            }
            buf_printf(b, " if (_t%d->len == 0) sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given 0, expected 1+)\");", tall);
            buf_puts(b, " "); emit_root_rbvalf(b, tcmd, "", "_t%d->data[0]", tall);
            buf_puts(b, " "); emit_root_new(b, "sp_PolyArray", targs, "");
            buf_printf(b, " for (sp_int _i = 1; _i < _t%d->len; _i++) sp_PolyArray_push(_t%d, _t%d->data[_i]);",
                       tall, targs, tall);
          }
          else {
            /* cmd = argv[0] (boxed, so it can be String or Array) */
            /* (held: a String made for it, `"cmd #{x}"`, is freed by the
               arguments' Array made next, and the env shift below takes the
               command out of the Array that held it) */
            buf_printf(b, "({ sp_RbVal _t%d = ", tcmd);
            emit_boxed(c, argv[0], b);
            buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);", tcmd);
            /* args: collect argv[1..argc-2] (or empty if argc==1) into a
               PolyArray. Skip the last arg if it's a Hash (the opts). */
            buf_printf(b, " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", targs, targs);
            for (int k = 1; k <= n_args; k++) {
              buf_printf(b, " sp_PolyArray_push(_t%d, ", targs);
              emit_boxed(c, argv[k], b);
              buf_puts(b, ");");
            }
          }
          /* the options, read after the arguments: a boxed last argument is
             the options only where it is a Hash when it runs, and any other
             value, a String, is one more argument, ahead of the environment's
             shift below */
          int tlast = 0;
          if (last_is_opts) {
            tlast = ++g_tmp;
            buf_puts(b, " "); emit_root_boxed_node(c, argv[argc - 1], tlast, "", b);
            if (!ty_is_hash(repr_as_ty(c, argv[argc - 1])))
              buf_printf(b, " if (sp_json_kind(_t%d) != 2) { sp_PolyArray_push(_t%d, _t%d);"
                            " _t%d = sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH); }",
                         tlast, targs, tlast, tlast);
          }
          /* a leading Hash is the child's environment and the command follows
             it; through a splat or a boxed value it is told apart only at run
             time, so the test is made there */
          int tenv = 0;
          TyKind tfirst = nt_kind(nt, argv[0]) == NK_SplatNode ? TY_POLY : repr_as_ty(c, argv[0]);
          if (ty_is_hash(tfirst) || ty_is_untyped(tfirst)) {
            tenv = ++g_tmp;
            buf_puts(b, " "); emit_root_rbval(b, tenv, NULL, "");
            buf_printf(b, " if (sp_json_kind(_t%d) == 2) { if (_t%d->len == 0) sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given 0, expected 1+)\");"
                          " _t%d = _t%d; _t%d = sp_PolyArray_shift(_t%d); }",
                       tcmd, targs, tenv, tcmd, tcmd, targs);
          }
          /* a [program, argv0] pair of Strings arrives as a String array: the
             runtime reads it as a general one */
          buf_printf(b, " if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id != SP_BUILTIN_POLY_ARRAY && sp_rbval_is_array(_t%d))"
                        " _t%d = sp_box_poly_array(sp_poly_to_poly_array(_t%d));", tcmd, tcmd, tcmd, tcmd, tcmd);
          /* Option slots in the order read by spawn_opts_read. */
          buf_printf(b, " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", topts, topts);
          int town = ++g_tmp;
          buf_printf(b, " int _t%d[3] = { -1, -1, -1 };", town);
          int tunset = ++g_tmp;
          buf_puts(b, " "); emit_root_rbval(b, tunset, NULL, "");
          int tpast = ++g_tmp;
          buf_puts(b, " "); emit_root_rbval(b, tpast, NULL, "");
          if (last_is_opts) {
            int tth = ++g_tmp;
            int tkv = ++g_tmp;
            int tfd = ++g_tmp;
            buf_puts(b, " "); emit_root_rbvalf(b, tth, "", "_t%d", tlast);
            /* The descriptors past 2 (`3 => w`), read from the options at run
               time, before a slot below opens a file: a raise here leaves none
               open. */
            buf_printf(b, " _t%d = sp_process_redirect_past_std(_t%d);", tpast, tth);
            buf_printf(b, " { sp_bool _t%d; _t%d = sp_poly_hash_get_pair_val(_t%d, "
                          "sp_box_sym(sp_sym_intern(\"unsetenv_others\")), &_t%d); }", tfd, tunset, tth, tfd);
            /* For the three fd slots (in/out/err): look up the value and
               resolve it (emit_spawn_fd_options). */
            emit_spawn_fd_options(b, tkv, tfd, tth, topts, town);
            /* pgroup: look up, accept true / 0 / Integer, or 0. */
            buf_printf(b,
              " { sp_RbVal _t%d; sp_bool _t%d; "
              "_t%d = sp_poly_hash_get_pair_val(_t%d, "
              "sp_box_sym(sp_sym_intern(\"pgroup\")), &_t%d); "
              "if (_t%d && _t%d.tag == SP_TAG_BOOL && _t%d.v.i) "
              "{ sp_PolyArray_push(_t%d, sp_box_int(1)); } "
              "\nelse if (_t%d && _t%d.tag == SP_TAG_INT) "
              "{ sp_PolyArray_push(_t%d, _t%d); } "
              "\nelse { sp_PolyArray_push(_t%d, sp_box_nil()); } }",
              tkv, tfd, tkv, tth, tfd,
              tfd, tkv, tkv, topts,
              tfd, tkv, topts, tkv,
              topts);
            /* rlimit_cpu, rlimit_as: look up, must be Integer, or nil. */
            const char *rlim_keys[] = { "rlimit_cpu", "rlimit_as" };
            for (int i = 0; i < 2; i++) {
              buf_printf(b,
                " { sp_RbVal _t%d; sp_bool _t%d; "
                "_t%d = sp_poly_hash_get_pair_val(_t%d, "
                "sp_box_sym(sp_sym_intern(\"%s\")), &_t%d); "
                "if (_t%d && _t%d.tag == SP_TAG_INT) "
                "{ sp_PolyArray_push(_t%d, _t%d); } "
                "\nelse { sp_PolyArray_push(_t%d, sp_box_nil()); } }",
                tkv, tfd, tkv, tth, rlim_keys[i], tfd,
                tfd, tkv, topts, tkv,
                topts);
            }
            /* Pass the original String box through to spawn's directory reader. */
            buf_printf(b,
              " { sp_RbVal _t%d; sp_bool _t%d; "
              "_t%d = sp_poly_hash_get_pair_val(_t%d, "
              "sp_box_sym(sp_sym_intern(\"chdir\")), &_t%d); ",
              tkv, tfd, tkv, tth, tfd);
            buf_printf(b,
              "if (_t%d && sp_rbval_is_string(_t%d)) "
              "{ sp_PolyArray_push(_t%d, _t%d); } "
              "\nelse { sp_PolyArray_push(_t%d, sp_box_nil()); } }",
              tfd, tkv, topts, tkv,
              topts);
          }
          else {
            /* No opts: push defaults (nils / 0). */
            for (int i = 0; i < 3; i++) buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_int(-1));", topts);
            for (int i = 0; i < 4; i++) buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_nil());", topts);
          }
          /* Slot 7: which of in/out/err the runtime opened itself, a bit per
             slot, so it closes the parent's copies and never a caller's IO. */
          buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_int((_t%d[0] >= 0) | ((_t%d[1] >= 0) << 1) | ((_t%d[2] >= 0) << 2)));",
                     topts, town, town, town);
          /* Slots 8 and 9: the environment Hash and unsetenv_others option. */
          if (tenv) buf_printf(b, " sp_PolyArray_push(_t%d, _t%d);", topts, tenv);
          else buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_nil());", topts);
          buf_printf(b, " sp_PolyArray_push(_t%d, _t%d);", topts, tunset);
          /* Slot 10: the redirections of the descriptors past 2 (`3 => w`) */
          buf_printf(b, " sp_PolyArray_push(_t%d, _t%d);", topts, tpast);
          /* Slot 11: close_others, absent without an options Hash. */
          if (last_is_opts) {
            int found = ++g_tmp;
            buf_printf(b, " { sp_bool _t%d; sp_PolyArray_push(_t%d, sp_poly_hash_get_pair_val(_t%d, "
                          "sp_box_sym(sp_sym_intern(\"close_others\")), &_t%d)); }", found, topts, tlast, found);
            /* Slot 12: umask, absent the same way. */
            buf_printf(b, " { sp_bool _t%d; sp_PolyArray_push(_t%d, sp_poly_hash_get_pair_val(_t%d, "
                          "sp_box_sym(sp_sym_intern(\"umask\")), &_t%d)); }", found, topts, tlast, found);
          }
          if (is_exec)   /* Kernel#exec: the process becomes the command, with the options applied to it, or raises its Errno */
            buf_printf(b, " sp_process_exec(_t%d, sp_box_poly_array(_t%d), sp_box_poly_array(_t%d)); sp_int _r = 0;", tcmd, targs, topts);
          else
            buf_printf(b, " sp_int _r = sp_process_spawn(_t%d, sp_box_poly_array(_t%d), sp_box_poly_array(_t%d));", tcmd, targs, topts);
          buf_printf(b, " _r; })\n");
          return 1;
        }
        case BPROCOP_WAIT1:
          /* Process.wait / waitpid / wait2 / waitpid2 with 0 or 1 arg (default -1) */
          buf_printf(b, "%s(", arm->fn);
          if (argc == 1) emit_int_expr(c, argv[0], b);
          else buf_puts(b, "-1");
          buf_puts(b, ")");
          return 1;
        case BPROCOP_WAIT2:
          /* The four with the flags of waitpid(2): the answer is boxed, as WNOHANG
             answers nil for a child still running */
          buf_puts(b, "sp_process_wait_flags(");
          emit_int_expr(c, argv[0], b);
          buf_puts(b, ", ");
          emit_int_expr(c, argv[1], b);
          buf_printf(b, ", %d)", arm->flag);
          return 1;
        default: break;
        }
      }
    }
    /* Process::Status.new(status_int) is handled earlier in
       emit_call_body (the ConstantPathNode arm above); the
       ConstantReadNode-scoped block here does not see it. */
    if (tcn && sp_streq(tcn, "Thread")) {
      enum { THROP_SET_FLAG = MOD_OP_BASE, THROP_KILL, THROP_LIST, THROP_HANDLE_INTERRUPT, THROP_PENDING_INTERRUPT };
      static const ModArm k_thread_arms[] = {
        {"current", MOD_LIT0, 0, 0, "sp_Thread_current()", 0}, {"main", MOD_LIT0, 0, 0, "sp_Thread_main()", 0},
        {"exit", MOD_LIT0, 0, 0, "sp_Thread_kill_m(sp_Thread_current())", 0}, {"pass", MOD_LIT0, 0, 0, "(sp_Thread_pass(), sp_box_nil())", 0},
        {"stop", MOD_LIT0, 0, 0, "(sp_Thread_stop(), sp_box_nil())", 0}, {"report_on_exception", MOD_LIT0, 0, 0, "sp_Thread_get_report_default()", 0},
        {"abort_on_exception", MOD_LIT0, 0, 0, "sp_Thread_get_abort_default()", 0}, {"report_on_exception=", THROP_SET_FLAG, 1, 1, "sp_Thread_set_report_default", 0},
        {"abort_on_exception=", THROP_SET_FLAG, 1, 1, "sp_Thread_set_abort_default", 0}, {"kill", THROP_KILL, 1, 1, NULL, 0},
        {"list", THROP_LIST, 0, 0, NULL, 0}, {"handle_interrupt", THROP_HANDLE_INTERRUPT, 1, 1, NULL, 0},
        {"pending_interrupt?", THROP_PENDING_INTERRUPT, 0, 1, NULL, 0},
      };
      const ModArm *arm = MOD_ARM_FIND(k_thread_arms, name, argc);
      if (arm) {
        if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
        switch (arm->op) {
        case THROP_SET_FLAG: {
          /* the flag from the argument's truth, and the argument as the value */
          int tv = ++g_tmp;
          buf_puts(b, "({ "); emit_root_boxed_node(c, argv[0], tv, " ", b);
          buf_printf(b, "%s(sp_poly_truthy(_t%d)); _t%d; })", arm->fn, tv, tv);
          return 1;
        }
        case THROP_KILL: {
          int tv = ++g_tmp;
          buf_puts(b, "({ "); emit_root_boxed_node(c, argv[0], tv, " ", b);
          buf_printf(b, "if (!(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_THREAD && _t%d.v.p)) sp_raise_cls(\"TypeError\", sp_sprintf(\"wrong argument type %%s (expected VM/thread)\", _t%d.tag == SP_TAG_NIL || _t%d.tag == SP_TAG_BOOL ? sp_poly_inspect(_t%d) : sp_poly_class_name(_t%d))); sp_Thread_kill_m((sp_thread *)_t%d.v.p); })", tv, tv, tv, tv, tv, tv, tv, tv);
          return 1;
        }
        case THROP_LIST: {
          /* build a poly array of the live threads (the TU owns sp_PolyArray) */
          int ta = ++g_tmp, ti = ++g_tmp, tn = ++g_tmp;
          buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", ta, "");
          buf_printf(b, " sp_int _t%d = sp_Thread_list_count();", tn);
          buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++)"
                        " sp_PolyArray_push(_t%d, sp_box_obj((void *)sp_Thread_list_at(_t%d), SP_BUILTIN_THREAD));",
                     ti, ti, tn, ti, ta, ti);
          buf_printf(b, " _t%d; })", ta);
          return 1;
        }
        case THROP_HANDLE_INTERRUPT:
          /* Thread.handle_interrupt(mask) { }: the block, lifted, runs with the
             mask held on the running fiber (sp_Thread_handle_interrupt_proc) */
          if (nt_ref(nt, id, "block") >= 0) {
            int cblk = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
            int bt = cblk >= 0 ? hoist_block_proc(c, cblk) : -1;
            if (bt < 0) unsupported(c, id, "Thread.handle_interrupt block form");
            buf_puts(b, "sp_Thread_handle_interrupt_proc("); emit_boxed(c, argv[0], b);
            buf_printf(b, ", _t%d)", bt);
            return 1;
          }
          break;
        case THROP_PENDING_INTERRUPT:
          if (argc == 0) { buf_puts(b, "sp_Thread_pending_interrupt_p(0, sp_box_nil())"); return 1; }
          buf_puts(b, "sp_Thread_pending_interrupt_p(1, "); emit_boxed(c, argv[0], b); buf_puts(b, ")");
          return 1;
        default: break;
        }
      }
    }
  }
  return 0;
}

/* Enumerator and Random: an Enumerator's methods, Random's class methods, Enumerator.product, and a Random instance's methods */
int emit_call_enum_random_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* Enumerator instance methods: #next / #peek (raise StopIteration past the
     end), #rewind (reset, returns self), #size. */
  if (recv >= 0 && repr_as_ty(c, recv) == TY_ENUMERATOR) {
    /* a method the program defines on Enumerator answers first */
    if (emit_call_reopen_arms(c, id, b, nt, name, recv, TY_ENUMERATOR)) return 1;
    /* find_index(v) { } where an Enumerable reopen of the program defines
       find_index: that method answers for the Enumerator, not a value row */
    if (sp_streq(name, "find_index") && argc >= 1 && nt_ref(nt, id, "block") >= 0 &&
        an_enum_own_find_index(c, id)) return 0;
    /* the readers that render the receiver and the arguments: builtin-op rows */
    if (emit_builtin_op(c, id, recv, TY_ENUMERATOR, name, b)) return 1;
    /* find_index(v) walks it only as far as the hit, so an endless one
       answers too; a block beside the value is not used */
    if (sp_streq(name, "find_index") && argc == 1) {
      int t = ++g_tmp;
      int as_int = repr_as_ty(c, id) == TY_INT;
      if (as_int && !repr_opt_producer(c, id)) buf_puts(b, "sp_oint_arg(");
      buf_printf(b, "({ sp_oint _t%d = sp_enum_find_index_val(sp_box_obj(", t);
      emit_expr(c, recv, b);
      buf_puts(b, ", SP_BUILTIN_ENUMERATOR), ");
      emit_boxed(c, argv[0], b);
      if (as_int) buf_printf(b, "); _t%d; })%s", t, repr_opt_producer(c, id) ? "" : ")");
      else buf_printf(b, "); sp_box_oint(_t%d); })", t);
      return 1;
    }
    /* Enumerator#+ chains two enumerators (#2481): the concatenation of their
       element sequences, materialized. */
    if (sp_streq(name, "+") && argc == 1 && repr_as_ty(c, argv[0]) == TY_ENUMERATOR) {
      /* Both sides materialize before the concat, and materializing the second
         allocates: the first array has to be rooted across it. */
      { int t = ++g_tmp;
        buf_printf(b, "({ sp_PolyArray *_t%d = sp_Enumerator_to_a(", t);
        emit_expr(c, recv, b);
        buf_printf(b, "); SP_GC_ROOT(_t%d);", t);
        buf_printf(b, " sp_Enumerator_new_from(sp_box_poly_array(sp_PolyArray_concat(_t%d, sp_Enumerator_to_a(", t);
        emit_expr(c, argv[0], b); buf_puts(b, ")))); })"); }
      return 1;
    }
    if ((is_to_array_alias(name)) && argc == 0) {
      /* the hop a block of map and its kin reads (desugar_enum_block_yield_view) */
      const char *view = nt_str(nt, id, "enum_yield_view");
      if (view) {
        buf_puts(b, "sp_Enumerator_to_a_yielded("); emit_expr(c, recv, b);
        buf_printf(b, ", %d)", sp_streq(view, "args")); return 1;
      }
      buf_puts(b, "sp_Enumerator_to_a("); emit_expr(c, recv, b); buf_puts(b, ")"); return 1;
    }
  }

  /* Random class methods: Random.rand(n) / Random.rand / Random.bytes(n)
     share a lazily-seeded default instance. */
  int ercore = const_recv_core_class(c, recv);
  if (ercore == CORE_RANDOM) {
    enum { RNDCOP_RAND = MOD_OP_BASE, RNDCOP_BYTES, RNDCOP_URANDOM, RNDCOP_SRAND, RNDCOP_NUMBER };
    static const ModArm k_random_cls_arms[] = {
      {"new_seed", MOD_LIT0, 0, 0, "sp_Random_new_seed()", 0}, {"rand", RNDCOP_RAND, 0, -1, NULL, 0},
      {"bytes", RNDCOP_BYTES, 1, 1, NULL, 0}, {"urandom", RNDCOP_URANDOM, 1, 1, NULL, 0},
      {"srand", RNDCOP_SRAND, 0, -1, NULL, 0}, {"random_number", RNDCOP_NUMBER, 1, 1, NULL, 0},
    };
    const ModArm *arm = MOD_ARM_FIND(k_random_cls_arms, name, argc);
    if (arm) {
      if (emit_mod_simple_arm(c, arm, argv, b)) return 1;
      switch (arm->op) {
      case RNDCOP_RAND:
        /* Random.rand(*a): none or one, by the list's length (the reopened class's call kept the splat) */
        if (argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode) {
          buf_puts(b, "({ ");
          int tf = emit_bm_flat_args(c, argv, argc, b);
          Buf rv; memset(&rv, 0, sizeof rv);
          buf_printf(&rv, "(_t%d->len > 1 ? (sp_raise_cls(\"ArgumentError\", sp_sprintf(\"wrong number of arguments "
                          "(given %%lld, expected 0..1)\", (long long)_t%d->len)), sp_box_nil()) : "
                          "_t%d->len ? sp_rand_poly(sp_random_default_get(), sp_PolyArray_get(_t%d, 0), 0) : "
                          "sp_box_float(sp_Random_rand_float(sp_random_default_get())))", tf, tf, tf, tf);
          Repr rkr = repr_of(c, id);
          buf_puts(b, " ");
          if (rkr.kind == RK_BOXED || rkr.as_ty == TY_UNKNOWN) buf_puts(b, rv.p);
          else emit_unbox_text(c, rkr.as_ty, rv.p, b);
          buf_puts(b, "; })");
          free(rv.p);
        }
        else if (argc >= 1 && repr_as_ty(c, argv[0]) == TY_FLOAT) {
          buf_puts(b, "sp_Random_rand_float_bound(sp_random_default_get(), ");
          emit_expr(c, argv[0], b); buf_puts(b, ")");
        }
        else if (argc >= 1 && repr_of(c, argv[0]).big) {
          /* Random.rand(Bignum bound): a uniform Bigint in [0, bound) (#3058) */
          buf_puts(b, "sp_bigint_rand(sp_random_default_get(), ");
          emit_expr(c, argv[0], b); buf_puts(b, ")");
        }
        /* a Range of either kind, or a boxed argument, draws as Random#rand
           does (sp_rand_poly), answered in the call's own type */
        else if (argc >= 1 && (repr_of(c, argv[0]).range == TY_INT || repr_of(c, argv[0]).range == TY_FLOAT ||
                               repr_of(c, argv[0]).kind == RK_BOXED)) {
          Buf rv; memset(&rv, 0, sizeof rv);
          buf_puts(&rv, "sp_rand_poly(sp_random_default_get(), "); emit_boxed(c, argv[0], &rv); buf_puts(&rv, ", 0)");
          Repr rkr = repr_of(c, id);
          TyKind rk = rkr.as_ty;
          if (rkr.kind == RK_BOXED || rk == TY_UNKNOWN) buf_puts(b, rv.p);
          else emit_unbox_text(c, rk, rv.p, b);
          free(rv.p);
        }
        else if (argc >= 1 && repr_as_ty(c, argv[0]) == TY_NIL) {
          /* rand(nil) is CRuby's ArgumentError, not the int slot's TypeError */
          buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[0], b);
          buf_puts(b, "); sp_raise_cls(\"ArgumentError\", \"invalid argument - \"); (sp_int)0; })");
        }
        else if (argc >= 1) {
          buf_puts(b, "sp_Random_rand_int(sp_random_default_get(), ");
          emit_int_expr(c, argv[0], b); buf_puts(b, ")");
        }
        else buf_puts(b, "sp_Random_rand_float(sp_random_default_get())");
        return 1;
      case RNDCOP_BYTES:
        buf_puts(b, "sp_Random_bytes(sp_random_default_get(), ");
        emit_to_int_expr(c, argv[0], b); buf_puts(b, ")");
        return 1;
      case RNDCOP_NUMBER:
        buf_puts(b, "sp_random_number(sp_random_default_get(), "); emit_boxed(c, argv[0], b); buf_puts(b, ")");
        return 1;
      case RNDCOP_URANDOM: /* #2543 */
        buf_puts(b, "sp_Random_urandom("); emit_int_expr_conv(c, argv[0], b); buf_puts(b, ")");
        return 1;
      case RNDCOP_SRAND:   /* #2525 (returns previous seed) */
        if (argc == 0) { buf_puts(b, "sp_kernel_srand(sp_Random_new_seed())"); return 1; }
        buf_puts(b, "sp_kernel_srand("); emit_seed_expr(c, argv[0], b); buf_puts(b, ")");
        return 1;
      default: break;
      }
    }
  }

  /* Enumerator.product(*enums) (and Enumerator::Product.new, desugared to
     it) -> an Enumerator::Product over the cartesian product of any number
     of factors (sp_enum_product_new). The factors are boxed into one rooted
     array in order, a splat contributing its elements. Product takes no
     keywords: the keyword hash, the last argument, is checked at run time
     (sp_enum_product_kw_check), so a `**h` and a String key are named as
     CRuby names them. */
  if (ercore == CORE_ENUMERATOR && sp_streq(name, "product")) {
    int tf = ++g_tmp;
    buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", tf, "");
    for (int i = 0; i < argc; i++) {
      if (nt_kind(nt, argv[i]) == NK_KeywordHashNode) {
        buf_puts(b, " sp_enum_product_kw_check("); emit_boxed(c, argv[i], b); buf_puts(b, ");");
      }
      else if (nt_kind(nt, argv[i]) == NK_SplatNode) {
        int sx = nt_ref(nt, argv[i], "expression");
        int tsp = ++g_tmp, tsi = ++g_tmp;
        buf_printf(b, " { sp_PolyArray *_t%d = sp_enum_items_from(", tsp);
        if (sx >= 0) emit_boxed(c, sx, b); else buf_puts(b, "sp_box_nil()");
        buf_printf(b, "); SP_GC_ROOT(_t%d);"
                      " for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++)"
                      " sp_PolyArray_push(_t%d, _t%d->data[_t%d]); }",
                   tsp, tsi, tsi, tsp, tsi, tf, tsp, tsi);
      }
      else {
        buf_printf(b, " sp_PolyArray_push(_t%d, ", tf);
        emit_boxed(c, argv[i], b);
        buf_puts(b, ");");
      }
    }
    buf_printf(b, " sp_enum_product_new(_t%d); })", tf);
    return 1;
  }

  /* Random instance methods */
  if (recv >= 0 && repr_as_ty(c, recv) == TY_RANDOM) {
    /* state is private: a send reaches it, an explicit receiver's call
       raises CRuby's NoMethodError, after the receiver is read */
    if (sp_streq(name, "state") && argc == 0 && !nt_str(nt, id, "send_blind") && nt_kind(nt, recv) != NK_SelfNode) {
      int tv = ++g_tmp;
      buf_printf(b, "({ sp_Random *_t%d = ", tv); emit_expr(c, recv, b);
      buf_printf(b, "; (void)_t%d; sp_raise_nomethod(\"private method 'state' called for an instance of Random\"); (sp_int)0; })", tv);
      return 1;
    }
    if (emit_builtin_op(c, id, recv, TY_RANDOM, name, b)) return 1;
    if ((is_text_conversion(name)) && argc == 0) {
      /* (nil.to_s is "" where nil.inspect is "nil": a nil slot of a Random) */
      if (sp_streq(name, "to_s") && repr_of(c, recv).may_nil) {
        int tv = ++g_tmp;
        buf_printf(b, "({ sp_Random *_t%d = ", tv); emit_expr(c, recv, b);
        buf_printf(b, "; _t%d ? sp_Random_inspect(_t%d) : sp_str_frozen_empty; })", tv, tv);
        return 1;
      }
      buf_puts(b, "sp_Random_inspect("); emit_expr(c, recv, b); buf_puts(b, ")");
      return 1;
    }
    /* equal? and eql? are identity; == compares by internal PRNG state
       (#2524). Random defines no eql? of its own, so Object's applies:
       Random.new(1).eql?(Random.new(1)) is false where == is true. */
    if ((is_eql_or_equal(name)) && argc == 1) {
      buf_puts(b, "((void *)("); emit_expr(c, recv, b); buf_puts(b, ") == (void *)(");
      if (repr_as_ty(c, argv[0]) == TY_RANDOM) emit_expr(c, argv[0], b);
      else buf_puts(b, "0");
      buf_puts(b, "))");
      return 1;
    }
    enum { RNDIOP_RAND = MOD_OP_BASE, RNDIOP_CLASS, RNDIOP_COPY, RNDIOP_EQ };
    static const ModArm k_random_inst_arms[] = {
      {"rand", RNDIOP_RAND, 0, -1, NULL, 0}, {"class", RNDIOP_CLASS, 0, 0, NULL, 0},
      {"dup", RNDIOP_COPY, 0, 0, NULL, 0}, {"clone", RNDIOP_COPY, 0, 0, NULL, 1},
      {"==", RNDIOP_EQ, 1, 1, NULL, 0},
    };
    const ModArm *rarm = MOD_ARM_FIND(k_random_inst_arms, name, argc);
    if (rarm) {
      switch (rarm->op) {
      case RNDIOP_RAND:
        if (argc >= 1 && repr_as_ty(c, argv[0]) == TY_FLOAT) {
          buf_puts(b, "sp_Random_rand_float_bound("); emit_expr(c, recv, b); buf_puts(b, ", ");
          emit_expr(c, argv[0], b); buf_puts(b, ")");
        }
        else if (argc >= 1 && repr_of(c, argv[0]).range == TY_FLOAT) {
          /* Random#rand(1.0..2.0) -> a Float in [first, last), exact endpoints. */
          int tr = ++g_tmp;
          buf_printf(b, "({ sp_FloatRange _t%d = ", tr); emit_expr(c, argv[0], b);
          buf_puts(b, "; sp_random_rand_frange("); emit_expr(c, recv, b);
          buf_printf(b, ", _t%d); })", tr);
        }
        else if (argc >= 1 && repr_of(c, argv[0]).range == TY_INT) {
          /* a Float-endpoint range yields a Float (#2521); an int range an Int. */
          NodeKind atype_k = nt_kind(nt, argv[0]);
          int islit = atype_k == NK_RangeNode;
          int lo = islit ? nt_ref(nt, argv[0], "left") : -1;
          int hi = islit ? nt_ref(nt, argv[0], "right") : -1;
          /* an endless/beginless range has no finite span -> Errno::EDOM (#2550) */
          if (islit && (lo < 0 || hi < 0)) {
            buf_puts(b, "(sp_raise_cls(\"Errno::EDOM\", \"Domain error - rand\"), (sp_int)0)");
            return 1;
          }
          /* either bound a Float draws a Float, up to the end as written */
          int is_float = (lo >= 0 && repr_as_ty(c, lo) == TY_FLOAT) || (hi >= 0 && repr_as_ty(c, hi) == TY_FLOAT);
          if (is_float) {
            int tr = ++g_tmp;
            buf_printf(b, "({ sp_Range _t%d = ", tr); emit_expr(c, argv[0], b);
            buf_puts(b, "; sp_random_rand_fend(");
            emit_expr(c, recv, b);
            buf_printf(b, ", _t%d); })", tr);
          }
          else {
            buf_puts(b, "sp_Random_rand_range("); emit_expr(c, recv, b); buf_puts(b, ", ");
            emit_expr(c, argv[0], b); buf_puts(b, ")");
          }
        }
        else if (argc >= 1 && repr_of(c, argv[0]).kind == RK_BOXED) {
          /* a boxed argument draws by its run-time kind (sp_rand_poly): a Range
             in a mixed slot was converted to an Integer bound and raised */
          buf_puts(b, "sp_rand_poly("); emit_expr(c, recv, b); buf_puts(b, ", ");
          emit_boxed(c, argv[0], b); buf_puts(b, ", 0)");
        }
        else if (argc >= 1 && repr_of(c, argv[0]).big) {
          /* rand(Bignum bound): a uniform Bigint in [0, bound) (#3058) */
          buf_puts(b, "sp_bigint_rand("); emit_expr(c, recv, b); buf_puts(b, ", ");
          emit_expr(c, argv[0], b); buf_puts(b, ")");
        }
        else if (argc >= 1 && repr_as_ty(c, argv[0]) == TY_NIL) {
          buf_puts(b, "({ (void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "); (void)("); emit_expr_for_effect(c, argv[0], b);
          buf_puts(b, "); sp_raise_cls(\"ArgumentError\", \"invalid argument - \"); (sp_int)0; })");
        }
        else if (argc >= 1) {
          buf_puts(b, "sp_Random_rand_int("); emit_expr(c, recv, b); buf_puts(b, ", ");
          emit_int_expr(c, argv[0], b); buf_puts(b, ")");
        }
        else {
          buf_puts(b, "sp_Random_rand_float("); emit_expr(c, recv, b); buf_puts(b, ")");
        }
        return 1;
      case RNDIOP_CLASS:
        /* a Random instance is an opaque object: #class, and identity #==/#equal? (#2524) */
        if (!node_may_be_null_nil(c, recv)) {
          buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), "); emit_builtin_class_value(c, "Random", b); buf_puts(b, ")");
          return 1;
        }
        /* a NULL slot is nil, whose class is NilClass */
        {
          int tr = ++g_tmp;
          buf_printf(b, "({ sp_Random *_t%d = ", tr); emit_expr(c, recv, b);
          buf_printf(b, "; _t%d ? ", tr); emit_builtin_class_value(c, "Random", b);
          buf_puts(b, " : "); emit_builtin_class_value(c, "NilClass", b); buf_puts(b, "; })");
          return 1;
        }
      case RNDIOP_COPY:
        /* dup / clone copy the generator: the same state, a distinct object */
        if (rarm->flag) {
          /* clone keeps a frozen receiver's frozen bit; dup does not */
          int ro = ++g_tmp, rd = ++g_tmp;
          buf_printf(b, "({ sp_Random *_t%d = ", ro); emit_expr(c, recv, b);
          buf_printf(b, "; sp_Random *_t%d = sp_Random_dup(_t%d);"
                        " if (_t%d && sp_gc_is_frozen(_t%d)) sp_gc_freeze(_t%d); _t%d; })",
                     rd, ro, ro, ro, rd, rd);
        }
        else { buf_puts(b, "sp_Random_dup("); emit_expr(c, recv, b); buf_puts(b, ")"); }
        return 1;
      case RNDIOP_EQ:
        if (repr_as_ty(c, argv[0]) == TY_RANDOM) {
          buf_puts(b, "sp_Random_eq("); emit_expr(c, recv, b); buf_puts(b, ", "); emit_expr(c, argv[0], b); buf_puts(b, ")");
        }
        else if (repr_as_ty(c, argv[0]) == TY_NIL) {
          /* `r == nil`: a NULL slot is nil. The receiver is evaluated first,
             then the argument, as Ruby orders them. */
          int tr = ++g_tmp;
          buf_printf(b, "({ sp_Random *_t%d = ", tr); emit_expr(c, recv, b);
          buf_puts(b, "; (void)("); emit_expr_for_effect(c, argv[0], b);
          buf_printf(b, "); _t%d == NULL; })", tr);
        }
        else if (repr_as_ty(c, argv[0]) == TY_POLY) {
          /* a boxed operand may hold a Random (`{ k: Random.new(1), j: 2.5 }[:k]`): its state decides */
          int tr = ++g_tmp, ta = ++g_tmp;
          buf_printf(b, "({ sp_Random *_t%d = ", tr); emit_expr(c, recv, b);
          buf_printf(b, "; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tr, ta); emit_boxed(c, argv[0], b);
          buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_RANDOM && sp_Random_eq(_t%d, (sp_Random *)_t%d.v.p); })",
                     ta, ta, tr, ta);
        }
        else {
          buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), FALSE)");
        }
        return 1;
      default: break;
      }
    }
  }
  return 0;
}
