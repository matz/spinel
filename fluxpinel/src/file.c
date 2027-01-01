/* file.c -- the class methods of File on paths.

   spinel's codegen calls a function of the runtime for each one
   (emit_call_file_dir_time_arms of spinel). Fluxpinel calls the same functions
   here. A path argument takes the protocol of sp_poly_arg_path: a String,
   or an object with to_path or to_str (fx_hook_to_path).

   File.open and File.new make a File (an IO of the runtime). With a block,
   File.open closes it when the block ends. The methods of an open File
   are the wrappers of the runtime, and the prelude writes the ones with a
   block (IO#each_line and its kin). */

#include "fluxpinel.h"
#include <sys/stat.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif

#define FX_IS(s) (!strcmp(name, (s)))

static int fx_is_kwargs(sp_RbVal v) { return fx_is_hash(v) && v.v.p == L.kwhash; }
static int64_t fx_utime_arg(sp_RbVal v, int32_t *nsec);

/* The String of a keyword argument, or NULL when the call does not give
   it. */
static const char *fx_kwarg_str(sp_RbVal kw, const char *key, sp_RbVal *v) {
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(kw);
  sp_RbVal k = sp_box_sym(sp_sym_intern(key));
  if (!sp_PolyPolyHash_has_key(h, k)) return NULL;
  *v = sp_PolyPolyHash_get(h, k);
  return v->tag == SP_TAG_NIL ? NULL : sp_poly_arg_str_chk(*v);
}

/* Each key of the keyword arguments is one of keys. */
static int fx_kwargs_only(sp_RbVal kw, const char *const *keys) {
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(kw);
  for (sp_int i = 0; i < SP_HLEN(h); i++) {
    sp_RbVal k = h->keys[h->order[i]];
    int ok = 0;
    for (int j = 0; k.tag == SP_TAG_SYM && keys[j]; j++)
      if (!strcmp(sp_sym_to_s((sp_sym)k.v.i), keys[j])) ok = 1;
    if (!ok) return 0;
  }
  return 1;
}

/* An open IO: a File::Stat is an IO handle too, and has no path that CRuby takes */
static int fx_is_stream(sp_RbVal v) { return fx_is_io(v) && !sp_poly_io_is_stat(v); }

/* Unwrap an open IO or convert via to_io; returns nil when to_io is absent
   or returns nil, and raises TypeError for a non-nil non-IO result. */
static sp_RbVal fx_as_stream(sp_RbVal v) {
  return fx_try_convert_by(v, "to_io", "IO", fx_is_stream);
}

/* The path that v names, for a method of File, Dir or IO: a String, or an object with to_path, and an open File or
   Dir by the path that it was opened with (sp_poly_arg_path). One with a NUL raises, as the system would read it up to
   the NUL. Returns a fresh copy so a later conversion cannot mutate the String or slip a NUL past the check. */
static const char *fx_path_arg(sp_RbVal v) {
  const char *path = sp_poly_arg_path(v);
  if (!path) return NULL;
  if (strlen(path) != sp_str_byte_len(path)) sp_raise_cls("ArgumentError", "path name contains null byte");
  return sp_str_dup(path);
}

/* A copy of each path of argv, as CRuby converts and checks them all before it changes a file: a later conversion can
   change the String of an earlier one, and one that raises leaves each file as it was. */
static sp_PolyArray *fx_path_args(int argc, sp_RbVal *argv) {
  sp_PolyArray *paths = sp_PolyArray_new();
  SP_GC_ROOT(paths);
  for (int i = 0; i < argc; i++) {
    const char *path = fx_path_arg(argv[i]);
    SP_GC_ROOT_STR(path);
    sp_PolyArray_push(paths, sp_box_str_new(path));
  }
  return paths;
}
/* The parts of File.join in one Array, each String in a nested Array too: one with a NUL raises. */
static void fx_join_parts(sp_RbVal v, sp_PolyArray *parts, int depth) {
  v = sp_arr_res(v);
  SP_GC_ROOT_RBVAL(v);
  if (fx_is_array(v)) {
    if (depth >= 64) sp_raise_cls("ArgumentError", "recursive array");
    for (sp_int i = 0; i < sp_poly_length(v); i++) fx_join_parts(sp_poly_arr_get(v, i), parts, depth + 1);
    return;
  }
  if (fx_is_string(v) && memchr(sp_rbval_string_bytes(v), 0, sp_str_byte_len(sp_rbval_string_bytes(v))))
    sp_raise_cls("ArgumentError", "string contains null byte");
  const char *part = fx_is_string(v) ? sp_str_dup(sp_rbval_string_bytes(v)) : fx_path_arg(v);
  SP_GC_ROOT_STR(part);
  sp_PolyArray_push(parts, sp_box_str_new(part));
}

/* The stat of an argument that CRuby takes by its descriptor when it is an open IO, or an object with to_io, and by its
   path otherwise. Answers 0 for a file that is not there. */
static int fx_file_stat_of(sp_RbVal v, struct stat *st) {
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal io = fx_as_stream(v);
  SP_GC_ROOT_RBVAL(io);
  if (io.tag != SP_TAG_NIL) return fstat((int)sp_poly_arg_int_chk(fx_send(io, "fileno", 0, NULL)), st) == 0;
  const char *path = fx_path_arg(v);
  SP_GC_ROOT_STR(path);
  return stat(path, st) == 0;
}

/* The same encodings the compiler accepts for a write without conversion. */
static int fx_write_options(sp_RbVal kw, int positional) {
  static const char *const keys[] = { "mode", "perm", "encoding", "external_encoding", "internal_encoding", NULL };
  if (!fx_kwargs_only(kw, keys + (positional ? 2 : 0))) return 0;
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(kw);
  for (int i = 2; keys[i]; i++) {
    sp_RbVal enc = sp_PolyPolyHash_get(h, sp_box_sym(sp_sym_intern(keys[i])));
    if (enc.tag == SP_TAG_NIL) continue;
    if (enc.tag != SP_TAG_ENCODING && !fx_is_string(enc)) return 0;
    const char *name = sp_poly_to_s(enc);
    if (strcasecmp(name, "UTF-8") && strcasecmp(name, "BINARY") && strcasecmp(name, "ASCII-8BIT")) return 0;
  }
  return 1;
}

static int fx_file_write(int argc, sp_RbVal *argv, sp_RbVal *out) {
  int options = argc >= 3 && fx_is_kwargs(argv[argc - 1]);
  if (argc == 4 && !options) return 0;
  sp_RbVal kw = options ? argv[--argc] : sp_box_nil();
  int positional = argc == 3 && argv[2].tag != SP_TAG_NIL;
  if (options && !fx_write_options(kw, positional)) return 0;
  const char *path = fx_path_arg(argv[0]);
  SP_GC_ROOT_STR(path);
  const char *data = sp_poly_to_s(argv[1]);
  SP_GC_ROOT_STR(data);
  if (!positional && !options) {
    sp_int n;
    FX_UNLOCKED(n = sp_file_write(path, data));   /* an open of a FIFO waits */
    *out = sp_box_int(n);
    return 1;
  }
  if (positional) {
    sp_int off = sp_poly_arg_int_chk(argv[2]), n;
    FX_UNLOCKED(n = sp_file_write_at(path, data, off));   /* an open of a FIFO waits */
    *out = sp_box_int(n);
    return 1;
  }
  sp_RbVal mv = sp_box_nil(), pv = sp_box_nil();
  SP_GC_ROOT_RBVAL(mv);
  SP_GC_ROOT_RBVAL(pv);
  const char *mode = fx_kwarg_str(kw, "mode", &mv);
  SP_GC_ROOT_STR(mode);
  sp_PolyPolyHash *opts = sp_poly_as_poly_poly_hash(kw);
  sp_RbVal pk = sp_box_sym(sp_sym_intern("perm"));
  if (sp_PolyPolyHash_has_key(opts, pk)) {
    pv = sp_PolyPolyHash_get(opts, pk);
    sp_oint perm = sp_poly_arg_perm(pv);
    sp_int n;
    FX_UNLOCKED(n = sp_file_write_perm(path, data, mode ? mode : SPL("w"), perm));   /* an open of a FIFO waits */
    *out = sp_box_int(n);
  } else {
    sp_int n;
    FX_UNLOCKED(n = mode ? sp_file_write_mode(path, data, mode) : sp_file_write(path, data));   /* as above */
    *out = sp_box_int(n);
  }
  return 1;
}

/* The text of a file in the binary (the table of FX_EMBED, load.c), as a
   String: NULL for a path of the disk, and for a path that the table does
   not have. Such a path then goes to the runtime, which raises
   Errno::ENOENT for it. */
static const char *fx_embed_text(const char *path) {
  size_t len;
  const char *bytes = fx_path_embedded(path) ? fx_embed_bytes(path, &len) : NULL;
  return bytes ? sp_str_from_bytes(bytes, len) : NULL;
}

/* The lines of a file in the binary, for File.readlines and File.foreach:
   NULL for a path that fx_embed_text does not answer. sep and limit are
   the arguments after the path, as sp_io_line_args converts them: a NULL
   sep is nil, which makes one record of the text. An empty file has no
   record, also with a nil sep, as a read of an open File answers. An
   empty sep is the paragraph mode: the newlines at the start of the text
   are in no record, as a File reads them (String#lines keeps them). bin
   is a binary mode: each record is a binary String. A limit needs an open
   File, which a file in the binary does not have. */
static sp_StrArray *fx_embed_lines(const char *path, const char *sep, sp_int limit, int chomp, int bin,
                                   const char *name) {
  const char *text = fx_embed_text(path);
  if (!text) return NULL;
  SP_GC_ROOT_STR(text);
  if (limit) fx_gap(sp_sprintf("File.%s with a limit, on a file in the binary", name));
  sp_StrArray *lines = sp_StrArray_new();
  SP_GC_ROOT(lines);
  size_t len = sp_str_byte_len(text);
  if (!len) return lines;
  if (bin) sp_str_mark_binary((char *)text);   /* the records take the encoding of the text */
  if (!sep) {
    fx_strs_push(lines, text);
    return lines;
  }
  size_t offset = 0;
  if (!sp_str_byte_len(sep))
    while (offset < len && text[offset] == '\n') offset++;
  for (sp_String *line; (line = sp_str_line_next(text, sep, &offset, chomp));) sp_StrArray_push_e(lines, line);
  return lines;
}

/* File.read(path[, length[, offset]]): a nil length reads to the end. */
static sp_RbVal fx_file_read(int bin, int argc, sp_RbVal *argv) {
  const char *path = fx_path_arg(argv[0]);
  SP_GC_ROOT_STR(path);
  const char *s;
  size_t elen;
  const char *bytes = fx_path_embedded(path) ? fx_embed_bytes(path, &elen) : NULL;
  if (bytes) {
    /* a file in the binary: the bytes from offset, length of them at the
       most; nil when a length asks for bytes after the end, as a read of
       an open File answers. A read with a length is bytes, as CRuby's. */
    sp_oint n = argc >= 2 ? sp_poly_arg_perm(argv[1]) : sp_oint_nil();
    sp_int off = (argc == 3 && argv[2].tag != SP_TAG_NIL) ? sp_poly_arg_int_chk(argv[2]) : 0;
    if (!n.nil && n.v < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)n.v));
    if (off < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative offset %lld given", (long long)off));
    size_t at = (size_t)off < elen ? (size_t)off : elen, rest = elen - at;
    if (!n.nil && n.v > 0 && rest == 0) return sp_box_nil();
    s = sp_str_from_bytes(bytes + at, !n.nil && (size_t)n.v < rest ? (size_t)n.v : rest);
    if (!n.nil) sp_str_mark_binary((char *)s);
  } else if (argc == 1) {
    FX_UNLOCKED_ROOT(s = sp_file_read(path), SP_GC_ROOT_STR(s));   /* an open of a FIFO waits */
  } else {
    sp_oint n = sp_poly_arg_perm(argv[1]);
    int has_off = argc == 3 && argv[2].tag != SP_TAG_NIL;
    sp_int at = has_off ? sp_poly_arg_int_chk(argv[2]) : 0;
    FX_UNLOCKED_ROOT(s = has_off ? sp_file_read_at_o(path, n, at) : sp_file_read_o(path, n), SP_GC_ROOT_STR(s));
  }
  return sp_box_str_new(bin ? sp_str_as_binary(s) : s);
}

/* File.delete(*paths): each path converts and is checked before the first
   unlink, as CRuby converts them all first (fx_path_args). Answers the
   count. */
static sp_RbVal fx_file_delete(int argc, sp_RbVal *argv) {
  sp_PolyArray *paths = fx_path_args(argc, argv);
  SP_GC_ROOT(paths);
  return sp_box_int(sp_file_delete_splat(sp_box_poly_array(paths)));
}

/* The stat of an argument of File.identical?: a path, or an open IO,
   which CRuby takes by its descriptor (fstat). The path /dev/fd/N named
   the file on Linux, but on macOS its stat carries the device of the
   fdesc filesystem, not the file's. Answers 0 for a path that is not
   there, as a stat of it fails. */
static int fx_identical_stat(sp_RbVal v, struct stat *st) { return fx_file_stat_of(v, st); }

/* The size of the file that File.size?, File.zero? and File.empty? ask
   about: a path, or an open IO taken by its descriptor (fstat), or a path
   in the binary (FX_EMBED). Answers -1 for a file that is not there. */
static long long fx_file_size_of(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  struct stat st;
  sp_RbVal io = fx_as_stream(v);
  SP_GC_ROOT_RBVAL(io);
  if (io.tag != SP_TAG_NIL) return fstat((int)sp_poly_arg_int_chk(fx_send(io, "fileno", 0, NULL)), &st) == 0 ? (long long)st.st_size : -1;
  const char *path = fx_path_arg(v);
  SP_GC_ROOT_STR(path);
  sp_file_path_check(path);
  if (fx_path_embedded(path)) {
    /* the binary answers for its own paths, and never the disk */
    const char *clean = fx_path_clean(path);
    size_t len = 0;
    if (fx_embed_bytes(clean, &len) != NULL) return (long long)len;
    if (fx_embed_dir(clean)) return 0;
    return -1;
  }
  return stat(path, &st) == 0 ? (long long)st.st_size : -1;
}

/* 1 when the keywords of File.read or File.readlines ask for binary text:
   a mode with b, binmode, or a BINARY encoding */
static int fx_read_kwargs_bin(sp_RbVal kwargs) {
  int bin = 0;
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(kwargs);
  sp_RbVal mode = sp_PolyPolyHash_get(h, sp_box_sym(sp_sym_intern("mode")));
  sp_RbVal enc = sp_PolyPolyHash_get(h, sp_box_sym(sp_sym_intern("external_encoding")));
  if (enc.tag == SP_TAG_NIL) enc = sp_PolyPolyHash_get(h, sp_box_sym(sp_sym_intern("encoding")));
  SP_GC_ROOT_RBVAL(mode);
  SP_GC_ROOT_RBVAL(enc);
  if (mode.tag != SP_TAG_NIL && strchr(sp_poly_arg_str_chk(mode), 'b')) bin = 1;
  if (sp_poly_truthy(sp_PolyPolyHash_get(h, sp_box_sym(sp_sym_intern("binmode"))))) bin = 1;
  if (enc.tag != SP_TAG_NIL) {
    const char *e = fx_is_string(enc) ? sp_poly_arg_str_chk(enc) : sp_poly_to_s(enc);
    if (!strncasecmp(e, "BINARY", 6) || !strncasecmp(e, "ASCII-8BIT", 10)) bin = 1;
  }
  return bin;
}

static int fx_file_fn(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (FX_IS("join")) {
    sp_PolyArray *parts = sp_PolyArray_new();
    SP_GC_ROOT(parts);
    for (int i = 0; i < argc; i++) fx_join_parts(argv[i], parts, 0);
    *out = sp_box_str_new(sp_file_join_vals(parts->data, (int)parts->len));
    return 1;
  }
  /* File.readlines(path[, sep[, limit]], chomp:, mode:, encoding:, ...): the
     lines as IO#readlines reads them (sp_io_line_args), and the keywords of
     the encoding as File.read takes them */
  if (FX_IS("readlines") && argc >= 1) {
    static const char *const keys[] = { "chomp", "mode", "encoding", "external_encoding", "internal_encoding",
                                        "binmode", NULL };
    int chomp = 0, bin = 0;
    if (argc >= 2 && fx_is_kwargs(argv[argc - 1])) {
      if (!fx_kwargs_only(argv[argc - 1], keys)) return 0;
      chomp = sp_poly_truthy(sp_PolyPolyHash_get(sp_poly_as_poly_poly_hash(argv[argc - 1]),
                                                 sp_box_sym(sp_sym_intern("chomp"))));
      bin = fx_read_kwargs_bin(argv[argc - 1]);
      argc--;
    }
    sp_PolyArray *rest = sp_PolyArray_new();
    SP_GC_ROOT(rest);
    for (int i = 1; i < argc; i++) sp_PolyArray_push(rest, argv[i]);
    const char *sep;
    sp_int limit;
    sp_io_line_args(rest, &sep, &limit, "readlines");
    SP_GC_ROOT_STR(sep);
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    sp_StrArray *lines = fx_embed_lines(path, sep, limit, chomp, bin, "readlines");
    if (lines) {
      *out = fx_box_poly_arr(sp_box_nullable_obj((void *)lines, SP_BUILTIN_STR_ARRAY));
      return 1;
    }
    sp_File *f;
    FX_UNLOCKED_ROOT(f = sp_File_open(path, bin ? SPL("rb") : SPL("r")), SP_GC_ROOT(f));   /* an open of a FIFO waits for its peer */
    SP_GC_ROOT(f);
    sp_StrArray *a = sp_StrArray_new();
    SP_GC_ROOT(a);
    for (const char *s;;) {
      FX_UNLOCKED_ROOT(s = sp_File_gets_sep(f, sep, limit, chomp), SP_GC_ROOT_STR(s));
      if (!s) break;
      fx_strs_push(a, s);
    }
    FX_UNLOCKED(sp_File_close(f));
    *out = fx_box_poly_arr(sp_box_nullable_obj((void *)a, SP_BUILTIN_STR_ARRAY));
    return 1;
  }
  if (FX_IS("delete") || FX_IS("unlink")) { *out = fx_file_delete(argc, argv); return 1; }
  if ((FX_IS("write") || FX_IS("binwrite")) && argc >= 2 && argc <= 4) return fx_file_write(argc, argv, out);
  /* File.read(path[, length[, offset]], mode:, encoding:, ...): a binary
     mode, or a BINARY encoding, reads as binread does; the other keywords
     of the encoding do nothing (UTF-8 is the text) */
  if ((FX_IS("read") || FX_IS("binread")) && argc >= 1 && argc <= 4) {
    static const char *const keys[] = { "mode", "encoding", "external_encoding", "internal_encoding", "binmode",
                                        NULL };
    int bin = name[0] == 'b';
    if (fx_is_kwargs(argv[argc - 1])) {
      if (!fx_kwargs_only(argv[argc - 1], keys)) return 0;
      if (fx_read_kwargs_bin(argv[argc - 1])) bin = 1;
      argc--;
    }
    if (argc > 3) return 0;
    *out = fx_file_read(bin, argc, argv);
    return 1;
  }
  /* the class methods that change a file or the process, through the
     runtime: umask, symlink and link, readlink, mkfifo, chmod and chown
     over every path (the count), utime and lutime (a Time or seconds),
     truncate */
  if (FX_IS("umask") && argc <= 1) {
    *out = sp_box_int(sp_file_umask(argc ? sp_poly_arg_int_chk(argv[0]) : 0, argc));
    return 1;
  }
  /* File.identical?(a, b): the same file by the device and inode, through
     the links, as the runtime's sp_file_identical compares two paths;
     File.fnmatch(pat, path, flags): the runtime matches by CRuby's rules
     (sp_file_fnmatch); the flags are the FNM_ constants of the runtime */
  if (FX_IS("identical?")) {
    if (argc != 2) fx_arity_error(argc, 2, 0, 0);
    struct stat sa, sb;
    *out = sp_box_bool(fx_identical_stat(argv[0], &sa) && fx_identical_stat(argv[1], &sb) &&
                       sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino);
    return 1;
  }
  if (FX_IS("fnmatch") || FX_IS("fnmatch?")) {
    if (argc < 2 || argc > 3) fx_arity_error(argc, 2, 1, 0);
    const char *pat = sp_poly_arg_str_chk(argv[0]);
    if (strlen(pat) != sp_str_byte_len(pat)) sp_raise_cls("ArgumentError", "string contains null byte");
    pat = sp_str_dup(pat);
    SP_GC_ROOT_STR(pat);
    const char *path = fx_path_arg(argv[1]);
    SP_GC_ROOT_STR(path);
    *out = sp_box_bool(sp_file_fnmatch(pat, path, argc == 3 ? sp_poly_arg_int_chk(argv[2]) : 0));
    return 1;
  }
  if ((FX_IS("symlink") || FX_IS("link")) && argc == 2) {
    const char *from = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(from);
    const char *to = fx_path_arg(argv[1]);
    SP_GC_ROOT_STR(to);
    *out = sp_box_int(name[0] == 's' ? sp_file_do_symlink(from, to) : sp_file_do_link(from, to));
    return 1;
  }
  if ((FX_IS("readlink") || FX_IS("mkfifo")) && argc >= 1 && argc <= (FX_IS("mkfifo") ? 2 : 1)) {
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    if (FX_IS("readlink")) *out = sp_box_str_new(sp_file_readlink(path));
    else *out = sp_box_int(sp_file_mkfifo(path, argc == 2 ? sp_poly_arg_int_chk(argv[1]) : 0666));
    return 1;
  }
  if ((FX_IS("chmod") && argc >= 1) || (FX_IS("chown") && argc >= 2)) {
    int np = FX_IS("chmod") ? 1 : 2;
    sp_int a = argv[0].tag == SP_TAG_NIL ? -1 : sp_poly_arg_int_chk(argv[0]);
    sp_int b = np == 2 && argv[1].tag != SP_TAG_NIL ? sp_poly_arg_int_chk(argv[1]) : -1;
    sp_PolyArray *paths = fx_path_args(argc - np, argv + np);
    SP_GC_ROOT(paths);
    for (sp_int i = 0; i < paths->len; i++) {
      const char *path = sp_rbval_string_bytes(paths->data[i]);
      if (np == 1) sp_file_chmod(a, path);
      else sp_file_chown(path, a, b);
    }
    *out = sp_box_int(argc - np);
    return 1;
  }
  if ((FX_IS("utime") || FX_IS("lutime")) && argc >= 2) {
    int32_t an = 0, mn = 0;
    int64_t as, ms;
    /* two nils are the time of the call; one nil is no time */
    if (argv[0].tag == SP_TAG_NIL && argv[1].tag == SP_TAG_NIL) {
      struct timespec now;
      clock_gettime(CLOCK_REALTIME, &now);
      as = ms = now.tv_sec;
      an = mn = (int32_t)now.tv_nsec;
    } else {
      if (argv[0].tag == SP_TAG_NIL || argv[1].tag == SP_TAG_NIL)
        sp_raise_cls("TypeError", "can't convert NilClass into time");
      as = fx_utime_arg(argv[0], &an);
      ms = fx_utime_arg(argv[1], &mn);
    }
    sp_PolyArray *paths = fx_path_args(argc - 2, argv + 2);
    SP_GC_ROOT(paths);
    for (sp_int i = 0; i < paths->len; i++) {
      const char *path = sp_rbval_string_bytes(paths->data[i]);
      if (name[0] == 'l') sp_file_lutime_ns(as, an, ms, mn, path);
      else sp_file_utime_ns(as, an, ms, mn, path);
    }
    *out = sp_box_int(argc - 2);
    return 1;
  }
  if (FX_IS("truncate") && argc == 2) {
    sp_int len = sp_poly_arg_int_chk(argv[1]);
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    *out = sp_box_int(sp_file_truncate(path, len));
    return 1;
  }
  if (FX_IS("size?") || FX_IS("zero?") || FX_IS("empty?")) {
    if (argc != 1) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 1)", argc));
    long long n = fx_file_size_of(argv[0]);
    if (FX_IS("size?")) *out = n > 0 ? sp_box_int((sp_int)n) : sp_box_nil();
    else *out = sp_box_bool(n == 0);
    return 1;
  }
  /* the mode and the owner of the file, by its stat */
  static const char *const modes[] = { "owned?", "grpowned?", "setuid?", "setgid?", "sticky?", "world_readable?",
                                       "world_writable?", NULL };
  int is_mode = 0;
  for (int i = 0; modes[i]; i++) is_mode |= FX_IS(modes[i]);
  if (is_mode) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    struct stat st;
    const int ok = fx_file_stat_of(argv[0], &st);
    if (name[0] == 'w') {
      const mode_t bit = FX_IS("world_readable?") ? S_IROTH : S_IWOTH;
      *out = ok && (st.st_mode & bit) ? sp_box_int((sp_int)(st.st_mode & 0777)) : sp_box_nil();
    } else {
      int yes = ok && (FX_IS("owned?") ? st.st_uid == geteuid() : FX_IS("setuid?") ? (st.st_mode & S_ISUID) != 0
                       : FX_IS("setgid?") ? (st.st_mode & S_ISGID) != 0 : FX_IS("sticky?") ? (st.st_mode & S_ISVTX) != 0
                                                                                          : st.st_gid == getegid());
      if (ok && !yes && FX_IS("grpowned?")) {
        const int n = getgroups(0, NULL);
        gid_t *g = n > 0 ? malloc(sizeof *g * (size_t)n) : NULL;
        const int got = g ? getgroups(n, g) : 0;
        for (int i = 0; i < got; i++) yes |= g[i] == st.st_gid;
        free(g);
      }
      *out = sp_box_bool(yes);
    }
    return 1;
  }
  if ((FX_IS("readable_real?") || FX_IS("writable_real?") || FX_IS("executable_real?")) && argc == 1) {
    const char *path = fx_path_arg(argv[0]);
    *out = sp_box_bool(access(path, name[0] == 'r' ? R_OK : name[0] == 'w' ? W_OK : X_OK) == 0);
    return 1;
  }
  static const char *const one[] = { "exist?", "directory?", "file?", "symlink?", "size", "basename", "dirname",
                                     "extname", "readable?", "writable?", "executable?", "mtime", "atime", "ctime",
                                     "path", "stat", "lstat", "ftype", "chardev?", "blockdev?", "pipe?", "socket?", "split",
                                     NULL };
  int is_one = 0;
  for (int i = 0; argc == 1 && one[i]; i++)
    if (FX_IS(one[i])) is_one = 1;
  if (FX_IS("split") && argc != 1) fx_arity_error(argc, 1, 0, 0);
  /* an open IO (or an object with to_io) is asked by its descriptor, as CRuby does: its path may be another file's by now */
  static const char *const by_fd[] = { "exist?", "directory?", "file?", "size", "mtime", "atime", "ctime", "chardev?",
                                       "blockdev?", "pipe?", "socket?", NULL };
  int is_by_fd = 0;
  for (int i = 0; is_one && by_fd[i]; i++)
    if (FX_IS(by_fd[i])) is_by_fd = 1;
  if (is_by_fd) {
    sp_RbVal io = fx_as_stream(argv[0]);
    SP_GC_ROOT_RBVAL(io);
    if (io.tag != SP_TAG_NIL) {
      struct stat st;
      const int fd = (int)sp_poly_arg_int_chk(fx_send(io, "fileno", 0, NULL));
      if (fstat(fd, &st) != 0) sp_raise_cls("Errno::EBADF", "Bad file descriptor");
      const mode_t m = st.st_mode;
      if (FX_IS("size")) *out = sp_box_int((sp_int)st.st_size);
      else if (strstr(name, "time")) {
        const char *path = sp_io_fd_path((sp_File *)io.v.p);
        SP_GC_ROOT_STR(path);
        *out = sp_box_timev(FX_IS("mtime") ? sp_filev_mtime(path) : FX_IS("atime") ? sp_filev_atime(path) : sp_filev_ctime(path));
      } else {
        *out = sp_box_bool(FX_IS("exist?") || (FX_IS("directory?") ? S_ISDIR(m) : FX_IS("file?") ? S_ISREG(m) : FX_IS("chardev?") ? S_ISCHR(m)
                           : FX_IS("blockdev?") ? S_ISBLK(m) : FX_IS("pipe?") ? S_ISFIFO(m) : S_ISSOCK(m)));
      }
      return 1;
    }
  }
  if (is_one) {
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    /* A path in the binary (the table of FX_EMBED, load.c): the table
       answers, and never the disk. A directory is a path with a file
       below it. The binary reads its files and writes none. A method
       that is not here asks the disk, which has no such path. */
    if (fx_path_embedded(path) && (FX_IS("exist?") || FX_IS("file?") || FX_IS("directory?") || FX_IS("readable?") ||
                                   FX_IS("writable?") || FX_IS("size"))) {
      const char *clean = fx_path_clean(path);
      size_t len = 0;
      int file = fx_embed_bytes(clean, &len) != NULL, dir = !file && fx_embed_dir(clean);
      if (FX_IS("size")) {
        if (file) { *out = sp_box_int((sp_int)len); return 1; }
      } else {
        *out = sp_box_bool(FX_IS("file?") ? file : FX_IS("directory?") ? dir : FX_IS("writable?") ? 0 : file || dir);
        return 1;
      }
    }
    if (FX_IS("exist?")) { *out = sp_box_bool(sp_file_exist(path)); return 1; }
    if (FX_IS("directory?")) { *out = sp_box_bool(sp_file_directory(path)); return 1; }
    /* the kind of the file, by its mode, as CRuby's predicates answer it: a
       device, a FIFO and a socket are no file; a missing path is none */
    if (FX_IS("file?") || FX_IS("chardev?") || FX_IS("blockdev?") || FX_IS("pipe?") || FX_IS("socket?")) {
      struct stat st;
      int ok = stat(path, &st) == 0;
      mode_t m = ok ? st.st_mode : 0;
      *out = sp_box_bool(ok && (FX_IS("file?") ? S_ISREG(m) : FX_IS("chardev?") ? S_ISCHR(m) : FX_IS("blockdev?") ? S_ISBLK(m)
                                                : FX_IS("pipe?") ? S_ISFIFO(m) : S_ISSOCK(m)));
      return 1;
    }
    if (FX_IS("symlink?")) { *out = sp_box_bool(sp_file_symlink(path)); return 1; }
    if (FX_IS("ftype")) { *out = sp_box_str_new(sp_file_ftype(path)); return 1; }
    if (FX_IS("size")) { *out = sp_box_int(sp_file_size(path)); return 1; }
    if (FX_IS("basename")) { *out = sp_box_str_new(sp_file_basename(path)); return 1; }
    if (FX_IS("dirname")) { *out = sp_box_str_new(sp_file_dirname(path)); return 1; }
    if (FX_IS("split")) { *out = fx_box_poly_arr(sp_box_nullable_obj((void *)sp_file_split(path), SP_BUILTIN_STR_ARRAY)); return 1; }
    if (FX_IS("extname")) { *out = sp_box_str_new(sp_file_extname(path)); return 1; }
    /* File.path: the path of a String or of a value with to_path, as a new String */
    if (FX_IS("path")) { *out = sp_box_str_new(path); return 1; }
    /* the times of a stat of the path (Errno::ENOENT for no file) */
    if (FX_IS("mtime")) { *out = sp_box_timev(sp_filev_mtime(path)); return 1; }
    if (FX_IS("atime")) { *out = sp_box_timev(sp_filev_atime(path)); return 1; }
    if (FX_IS("ctime")) { *out = sp_box_timev(sp_filev_ctime(path)); return 1; }
    /* File.stat and File.lstat: a handle of the runtime whose readers are
       in fx_stat_core (global.c) */
    if (FX_IS("stat")) { *out = sp_box_obj(sp_file_stat_handle(path), SP_BUILTIN_IO); return 1; }
    if (FX_IS("lstat")) { *out = sp_box_obj(sp_file_lstat_handle(path), SP_BUILTIN_IO); return 1; }
    /* the access of the process, as CRuby asks with access(2) */
    int mode = name[0] == 'r' ? R_OK : name[0] == 'w' ? W_OK : X_OK;
    *out = sp_box_bool(access(path, mode) == 0);
    return 1;
  }
  /* File.rename(from, to): 0, or the Errno of rename(2) */
  if (FX_IS("rename")) {
    if (argc != 2) fx_arity_error(argc, 2, 0, 0);
    const char *from = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(from);
    const char *to = fx_path_arg(argv[1]);
    SP_GC_ROOT_STR(to);
    sp_file_rename(from, to);
    *out = sp_box_int(0);
    return 1;
  }
  if (FX_IS("basename") && argc == 2) {
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    const char *suf = sp_poly_arg_str_chk(argv[1]);
    SP_GC_ROOT_STR(suf);
    *out = sp_box_str_new(sp_file_basename2(path, suf));
    return 1;
  }
  if ((FX_IS("expand_path") || FX_IS("absolute_path")) && (argc == 1 || argc == 2)) {
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    const char *dir = argc == 2 && argv[1].tag != SP_TAG_NIL ? fx_path_arg(argv[1]) : NULL;
    SP_GC_ROOT_STR(dir);
    *out = sp_box_str_new(sp_file_expand_path(path, dir));
    return 1;
  }
  if (FX_IS("absolute_path?") && argc == 1) {
    *out = sp_box_bool(sp_file_absolute_path_p(fx_path_arg(argv[0])));
    return 1;
  }
  /* File.realpath(path, dir) and File.realdirpath: the path with the links
     and the dots resolved (the runtime, lib/sp_cold.c), a relative one
     from dir; realdirpath lets the last part be missing */
  if ((FX_IS("realpath") || FX_IS("realdirpath")) && (argc == 1 || argc == 2)) {
    extern const char *sp_file_realdirpath(const char *path);
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    if (argc == 2 && argv[1].tag != SP_TAG_NIL && !fx_path_abs(path)) {   /* (a root, "/x" on Windows too) */
      const char *dir = fx_path_arg(argv[1]);
      SP_GC_ROOT_STR(dir);
      path = sp_sprintf("%s/%s", dir, path);
    }
    *out = sp_box_str_new(name[4] == 'p' ? sp_file_realpath(path) : sp_file_realdirpath(path));
    return 1;
  }
  return 0;
}

/* File.open(path[, mode[, perm]]) and File.new: mode is a String, an
   Integer of flags or nil, and the keywords mode: and perm: can give
   them. The keywords of the encoding go to the handle as set_encoding
   takes them (fx_io_encoding_kw): the runtime converts nothing, and
   external_encoding answers the choice. Answers NULL for a keyword that
   this does not take. */
static void fx_io_encoding_kw(sp_File *f, sp_RbVal kw);
static sp_File *fx_file_open(int argc, sp_RbVal *argv) {
  static const char *const keys[] = { "mode", "perm", "encoding", "external_encoding", "internal_encoding",
                                       "binmode", "textmode", NULL };
  sp_RbVal kw = sp_box_nil();
  SP_GC_ROOT_RBVAL(kw);
  if (argc >= 2 && fx_is_kwargs(argv[argc - 1])) {
    kw = argv[--argc];
    if (!fx_kwargs_only(kw, keys)) return NULL;
  }
  const char *path = fx_path_arg(argv[0]);
  SP_GC_ROOT_STR(path);
  sp_RbVal mode = argc >= 2 ? argv[1] : sp_box_nil(), perm = argc >= 3 ? argv[2] : sp_box_nil();
  if (kw.tag != SP_TAG_NIL) {
    sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(kw);
    sp_RbVal km = sp_box_sym(sp_sym_intern("mode")), kp = sp_box_sym(sp_sym_intern("perm"));
    if (sp_PolyPolyHash_has_key(h, km)) mode = sp_PolyPolyHash_get(h, km);
    if (sp_PolyPolyHash_has_key(h, kp)) perm = sp_PolyPolyHash_get(h, kp);
  }
  sp_oint p = sp_poly_arg_perm(perm);
  /* the File has a root to the end: what follows the open allocates */
  sp_File *f = NULL;
  SP_GC_ROOT(f);
  /* A file in the binary (the table of FX_EMBED), for a read: a gem opens
     a data file of its own by a path from __dir__. The File reads a copy
     of the bytes, in a file of the memory or of the temporary directory,
     which has no name after the open. The runtime opens the copy, so the mode, its
     encoding and the flags of the descriptor are those of an open of
     the disk. The mode is a String or an Integer of flags
     (File::RDONLY). Any other mode, and a mode that the runtime
     refuses, go to the runtime with the path of the table: it raises
     ArgumentError for the mode, or Errno::ENOENT for the path. */
  size_t elen;
  const char *bytes = fx_path_embedded(path) ? fx_embed_bytes(path, &elen) : NULL;
  const char *m = mode.tag == SP_TAG_NIL ? "r" : sp_rbval_is_string(mode) ? sp_poly_arg_str_chk(mode) : NULL;
  int fl = !bytes ? -1 : mode.tag == SP_TAG_INT ? (int)sp_poly_to_i(mode) : m ? sp_io_mode_open_flags(m) : -1;
  if (fl >= 0 && (fl & O_ACCMODE) == O_RDONLY && !(fl & (O_CREAT | O_TRUNC | O_APPEND))) {
    /* On Linux the copy is a file of the memory (memfd_create), which
       the runtime opens by its path under /proc: no file system takes a
       write. Where that is not there, the copy goes in TMPDIR, or in
       /tmp when TMPDIR takes no file. */
    const char *env = getenv("TMPDIR");
    const char *const dirs[] = { env && *env ? env : "/tmp", "/tmp" };
    const char *dir = dirs[0];
    char tmp[PATH_MAX];
    int fd = -1, mem = 0;
#if defined(__linux__) && defined(SYS_memfd_create)
    /* by its number: the headers declare memfd_create for _GNU_SOURCE
       only; 1 is MFD_CLOEXEC */
    fd = (int)syscall(SYS_memfd_create, "fluxpinel", 1U);
    if (fd >= 0) {
      snprintf(tmp, sizeof tmp, "/proc/self/fd/%d", fd);
      if (access(tmp, R_OK) == 0) mem = 1;
      else { close(fd); fd = -1; }
    }
#endif
    for (int i = 0; fd < 0 && i < 2 && (i == 0 || strcmp(dirs[0], dirs[1])); i++) {
      dir = dirs[i];
      if ((size_t)snprintf(tmp, sizeof tmp, "%s/fluxpinel-XXXXXX", dir) < sizeof tmp) fd = mkstemp(tmp);
      else errno = ENAMETOOLONG;
    }
    int failed = fd < 0 ? errno : 0;
    size_t done = 0;
    while (!failed && done < elen) {
      ssize_t n = write(fd, bytes + done, elen - done);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) failed = errno ? errno : EIO;
      else done += (size_t)n;
    }
    /* the file of the memory stays open until the runtime has it */
    if (fd >= 0 && (!mem || failed)) close(fd);
    if (failed) {
      /* the error of the copy: the message names the directory of the
         copy, because the file of the table is there */
      if (fd >= 0 && !mem) unlink(tmp);
      sp_raise_cls(sp_errno_class_name(failed),
                   sp_sprintf("%s - the copy of %s in %s", strerror(failed), path, sp_str_dup_external(dir)));
    }
    const char *copy = sp_str_dup_external(tmp);
    SP_GC_ROOT_STR(copy);
    FX_UNLOCKED_ROOT(f = sp_File_open_val(copy, mode, p), SP_GC_ROOT(f));
    if (mem) close(fd);
    else unlink(tmp);
    if (f) f->path = sp_str_keep(path);
    if (f && kw.tag != SP_TAG_NIL) fx_io_encoding_kw(f, kw);
    return f;
  }
  FX_UNLOCKED_ROOT(f = sp_File_open_val(path, mode, p), SP_GC_ROOT(f));   /* an open of a FIFO waits for its peer */
  if (f && kw.tag != SP_TAG_NIL) fx_io_encoding_kw(f, kw);
  return f;
}

/* File.open with a block: the block takes the File, and the File closes
   when the block ends, also by a raise or a jump. Answers the value of the
   block. */
static sp_RbVal fx_file_with(sp_File *f, const FxBlock *blk) {
  SP_GC_SAVE();
  SP_GC_ROOT(f);
  sp_RbVal v = sp_box_nil(), io = sp_box_obj(f, SP_BUILTIN_IO);
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(io);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_y1(blk, io);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    if (!sp_File_closed_p(f)) FX_UNLOCKED(sp_File_close(f));
    /* a throw or a proc return goes on to its target */
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  if (!sp_File_closed_p(f)) FX_UNLOCKED(sp_File_close(f));
  return v;
}

/* File.foreach(path[, sep[, limit]]) and IO.foreach with a block: each
   line of the file, read as it goes. The separator and the limit read as
   CRuby reads them (sp_io_line_args), and chomp: takes off the separator.
   mode: opens the file in that mode, and the keywords of the encoding do
   nothing. */
static int fx_file_foreach(int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  static const char *const keys[] = { "chomp", "mode", "encoding", "external_encoding", "internal_encoding",
                                      NULL };
  int chomp = 0;
  sp_RbVal mode = sp_box_nil();
  if (argc >= 2 && fx_is_kwargs(argv[argc - 1])) {
    if (!fx_kwargs_only(argv[argc - 1], keys)) return 0;
    sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
    sp_RbVal kc = sp_box_sym(sp_sym_intern("chomp")), km = sp_box_sym(sp_sym_intern("mode"));
    chomp = sp_PolyPolyHash_has_key(h, kc) && sp_poly_truthy(sp_PolyPolyHash_get(h, kc));
    if (sp_PolyPolyHash_has_key(h, km)) mode = sp_PolyPolyHash_get(h, km);
    argc--;
  }
  if (argc < 1) return 0;
  SP_GC_ROOT_RBVAL(mode);
  sp_PolyArray *rest = sp_PolyArray_new();
  SP_GC_ROOT(rest);
  for (int i = 1; i < argc; i++) sp_PolyArray_push(rest, argv[i]);
  const char *sep;
  sp_int limit;
  sp_io_line_args(rest, &sep, &limit, "foreach");
  SP_GC_ROOT_STR(sep);
  const char *path = fx_path_arg(argv[0]);
  SP_GC_ROOT_STR(path);
  /* a file in the binary: its lines are there before the first call of
     the block. A mode with "b" makes them binary, as the open of a file
     of the disk in that mode does. */
  int bin = fx_is_string(mode) && strchr(sp_poly_arg_str_chk(mode), 'b');
  sp_StrArray *lines = fx_embed_lines(path, sep, limit, chomp, bin, "foreach");
  if (lines) {
    SP_GC_ROOT(lines);
    sp_RbVal each = sp_box_nil();
    SP_GC_ROOT_RBVAL(each);
    for (sp_int i = 0; i < lines->len && L.ctl == FX_CTL_NONE; i++) {
      each = sp_box_str_new(sp_StrArray_get(lines, i));
      fx_y1(blk, each);
    }
    *out = sp_box_nil();
    return 1;
  }
  sp_File *f;
  FX_UNLOCKED_ROOT(f = sp_File_open_val(path, mode, sp_oint_nil()), SP_GC_ROOT(f));   /* an open of a FIFO waits for its peer */
  SP_GC_SAVE();
  SP_GC_ROOT(f);
  sp_RbVal line = sp_box_nil();
  SP_GC_ROOT_RBVAL(line);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    for (const char *s;;) {
      FX_UNLOCKED_ROOT(s = sp_File_gets_sep(f, sep, limit, chomp), SP_GC_ROOT_STR(s));
      if (!s) break;
      line = sp_box_str_new(s);
      fx_y1(blk, line);
      if (L.ctl != FX_CTL_NONE) break;
    }
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    FX_UNLOCKED(sp_File_close(f));
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  FX_UNLOCKED(sp_File_close(f));
  *out = sp_box_nil();
  return 1;
}

/* IO.pipe with a block: the block takes the reader and the writer, and
   both close when the block ends, also by a raise or a jump. */
static sp_RbVal fx_io_pipe_with(const FxBlock *blk) {
  SP_GC_SAVE();
  sp_PolyArray *ends = sp_io_pipe();
  SP_GC_ROOT(ends);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_yield(blk, 2, ends->data);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    for (int i = 0; i < 2; i++)
      if (!sp_File_closed_p((sp_File *)ends->data[i].v.p)) FX_UNLOCKED(sp_File_close((sp_File *)ends->data[i].v.p));
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  for (int i = 0; i < 2; i++)
    if (!sp_File_closed_p((sp_File *)ends->data[i].v.p)) FX_UNLOCKED(sp_File_close((sp_File *)ends->data[i].v.p));
  return v;
}

/* Whether v names a path for IO.copy_stream: a String, or an object with
   to_path, as CRuby asks. */
static int fx_copy_path(sp_RbVal v) {
  return fx_is_string(v) || (!fx_is_io(v) && fx_builtin_responds(v, "to_path")) ||
         (fx_is_fx_object(v) && fx_find_method(fx_lookup_class(v), sp_sym_intern("to_path")));
}

/* An end of IO.copy_stream that is neither a path nor an IO (a StringIO, an
   object of the program) goes to the runtime in an Array of one element,
   and the copy asks the two functions below to read or write it. */
static sp_RbVal fx_copy_end(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (fx_copy_path(v)) return sp_box_str_new(fx_path_arg(v));
  if (fx_is_io(v)) return v;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, v);
  return sp_box_poly_array(a);
}

/* Up to n bytes of the source, by its readpartial or its read, or nil at the
   end. CRuby asks for 16384 at most, and passes a String that the method
   fills: an object of the program gets one, and its bytes are the answer. */
static sp_RbVal fx_copy_read_from(sp_RbVal src, sp_RbVal n) {
  SP_GC_ROOT_RBVAL(src);
  const int own = fx_is_fx_object(src);
  const int part = fx_builtin_responds(src, "readpartial") ||
                   (own && fx_find_method(fx_lookup_class(src), sp_sym_intern("readpartial")));
  if (n.v.i > 16384) n = sp_box_int(16384);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *args = sp_PolyArray_new();
  SP_GC_ROOT(args);
  sp_PolyArray_push(args, n);
  if (own) sp_PolyArray_push(args, sp_box_obj(sp_String_new(""), SP_BUILTIN_STRBUF));
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_send(src, part ? "readpartial" : "read", (int)args->len, args->data);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    if (!sp_exc_cls_matches(fx_caught().cls, "EOFError")) fx_reraise(fx_caught());
  }
  return own && v.tag != SP_TAG_NIL ? args->data[1] : v;
}

static const char *fx_copy_read(struct sp_StringIO_s *end, sp_RbVal n) {
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  FX_LOCKED(v = fx_copy_read_from(((sp_PolyArray *)end)->data[0], n));
  return v.tag == SP_TAG_NIL ? NULL : sp_poly_arg_str_chk(v);
}

static sp_int fx_copy_write(struct sp_StringIO_s *end, const char *s) {
  sp_RbVal v = sp_box_str_new(s);
  SP_GC_ROOT_RBVAL(v);
  FX_LOCKED(v = fx_send(((sp_PolyArray *)end)->data[0], "write", 1, &v));
  return sp_poly_arg_int_chk(v);
}

/* IO.copy_stream(src, dst, length = nil, offset = nil): each side is a path,
   an IO, or an object that reads or writes. The copy of the runtime runs
   without the walker lock, as a read or a write of it can wait for another
   thread. Answers the count of the bytes. */
static sp_int fx_io_copy_stream(int argc, sp_RbVal *argv) {
  sp_RbVal src = fx_copy_end(argv[0]);
  SP_GC_ROOT_RBVAL(src);
  sp_RbVal dst = fx_copy_end(argv[1]);
  SP_GC_ROOT_RBVAL(dst);
  sp_RbVal length = argc > 2 ? argv[2] : sp_box_nil(), offset = argc > 3 ? argv[3] : sp_box_nil();
  sp_int n;
  FX_UNLOCKED(n = sp_io_copy_stream_range(src, dst, length, offset, SP_BUILTIN_POLY_ARRAY, fx_copy_read, fx_copy_write));
  return n;
}

/* The order of a listing of the table: the order of the bytes with "/"
   below each other byte, so what is in a directory follows it. */
static int fx_embed_path_cmp(const void *a, const void *b) {
  const unsigned char *x = *(const unsigned char *const *)a, *y = *(const unsigned char *const *)b;
  while (*x && *x == *y) { x++; y++; }
  int rx = *x == '/' ? 1 : *x ? *x + 1 : 0, ry = *y == '/' ? 1 : *y ? *y + 1 : 0;
  return rx - ry;
}

/* The paths of the table that a test takes, in the order of a listing:
   each file, and each directory above a file once. The test answers the
   text to keep (a string of malloc), or NULL. */
static sp_StrArray *fx_embed_each(char *(*take)(const char *path, size_t len, void *arg), void *arg) {
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  int rows = fx_embed_rows(), n = 0, cap = 0;
  char **found = NULL;
  for (int i = 0; i < rows; i++) {
    const char *row = fx_embed_row(i), *prev = i ? fx_embed_row(i - 1) : "";
    for (size_t k = sizeof FX_EMBED_ROOT - 1; k == sizeof FX_EMBED_ROOT - 1 || row[k - 1]; k++) {
      if (row[k] && row[k] != '/') continue;
      /* a directory that the row before has is not new */
      if (row[k] && !strncmp(prev, row, k) && prev[k] == '/') continue;
      char *s = take(row, k, arg);
      if (!s) continue;
      if (n == cap) found = realloc(found, sizeof *found * (size_t)(cap = cap ? cap * 2 : 16));
      found[n++] = s;
    }
  }
  if (n) qsort(found, (size_t)n, sizeof *found, fx_embed_path_cmp);
  for (int i = 0; i < n; i++) {
    fx_strs_push(a, sp_str_dup_external(found[i]));
    free(found[i]);
  }
  free(found);
  return a;
}

/* Dir.glob of the table: the pattern is below the root of the table, or
   base is and the pattern is relative. A match is a path that
   File.fnmatch takes with FNM_PATHNAME and the braces, and with the
   flags of the call. With base, a match is relative to it. */
/* A match is the head of the pattern as the program wrote it (the
   segments before the first one with a wildcard, so a ".." stays), then
   the path below the directory of the head. A pattern with "/" at its
   end takes the directories only, and a match has the "/" too. */
typedef struct { const char *pat; sp_int flags; const char *head; size_t skip; int dirs; } FxEmbedGlob;

static char *fx_embed_glob_take(const char *path, size_t len, void *arg) {
  const FxEmbedGlob *g = arg;
  if (len <= g->skip || len >= PATH_MAX || (g->dirs && path[len] != '/')) return NULL;
  char text[PATH_MAX];
  memcpy(text, path, len);
  text[len] = 0;
  const char *cand = sp_str_dup_external(text);
  SP_GC_ROOT_STR(cand);
  if (!sp_file_fnmatch(g->pat, cand, g->flags)) return NULL;
  size_t h = strlen(g->head), t = len - g->skip;
  char *s = malloc(h + t + 2);
  memcpy(s, g->head, h);
  memcpy(s + h, path + g->skip, t);
  if (g->dirs) s[h + t++] = '/';
  s[h + t] = 0;
  return s;
}

static sp_StrArray *fx_embed_glob(const char *pat, const char *base, sp_int flags) {
  FxEmbedGlob g = { NULL, SP_FNM_PATHNAME | SP_FNM_EXTGLOB | (flags & (SP_FNM_DOTMATCH | SP_FNM_CASEFOLD | SP_FNM_NOESCAPE)),
                    NULL, 0, 0 };
  size_t n = strlen(pat);
  char head[PATH_MAX];
  if (n == 0 || n >= sizeof head) return sp_StrArray_new();
  g.dirs = pat[n - 1] == '/';
  while (n > 1 && pat[n - 1] == '/') n--;
  /* the head ends before the first segment with a wildcard, or before
     the last segment */
  size_t cut = 0;
  for (size_t i = 0; i < n; i++) {
    if (strchr("*?[{\\", pat[i])) break;
    if (pat[i] == '/') cut = i + 1;
  }
  memcpy(head, pat, cut);
  head[cut] = 0;
  g.head = head;
  const char *dir = fx_path_clean(base && cut ? sp_sprintf("%s/%s", base, head) : base ? base : head);
  SP_GC_ROOT_STR(dir);
  g.skip = strlen(dir) + 1;
  g.pat = sp_sprintf("%s/%.*s", dir, (int)(n - cut), pat + cut);
  SP_GC_ROOT_STR(g.pat);
  return fx_embed_each(fx_embed_glob_take, &g);
}

/* Dir.children and Dir.entries of a directory of the table: the names
   of what is in it. */
static char *fx_embed_child_take(const char *path, size_t len, void *arg) {
  const char *dir = arg;
  size_t n = strlen(dir);
  if (len <= n + 1 || strncmp(path, dir, n) || path[n] != '/' || memchr(path + n + 1, '/', len - n - 1)) return NULL;
  return strndup(path + n + 1, len - n - 1);
}

static sp_StrArray *fx_embed_children(const char *dir, int children) {
  sp_StrArray *a = fx_embed_each(fx_embed_child_take, (void *)dir);
  if (children) return a;
  SP_GC_ROOT(a);
  sp_StrArray *all = sp_StrArray_new();
  SP_GC_ROOT(all);
  fx_strs_push(all, SPL("."));
  fx_strs_push(all, SPL(".."));
  for (sp_int i = 0; i < a->len; i++) fx_strs_push(all, sp_StrArray_get(a, i));
  return all;
}

/* A class method of File on paths, or one that opens a File. Answers 1
   and sets *out when it handles the call. */
/* Dir.glob(pattern | [patterns], base:, flags:, sort:) { } and
   Dir[pattern, ...]: the matches of each pattern, in order, through the
   glob of the runtime (sp_dir_glob_keywords, which takes the keywords).
   A pattern of the table (FX_EMBED, load.c) reads the table and never
   the disk. With a block, each match goes to it and the answer is
   nil. */
static int fx_dir_glob(const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  int kw = argc > 0 && fx_is_kwargs(argv[argc - 1]);
  /* Dir.glob(pattern, flags): the flags as a second argument, which the
     runtime converts as it does flags: (a Float truncates, any other
     non-Integer is TypeError) */
  int pos_flags = FX_IS("glob") && argc - kw == 2;
  if (FX_IS("[]") ? kw || argc < 1 : argc - kw != 1 + pos_flags) return 0;
  static const char *const keys[] = { "base", "flags", "sort", NULL };
  sp_RbVal base = sp_box_nil(), flags = pos_flags ? argv[1] : sp_box_nil(), sort = sp_box_nil();
  int fg = pos_flags, sg = 0;
  if (pos_flags) { argv[1] = argv[argc - 1]; argc--; }
  if (kw) {
    if (!fx_kwargs_only(argv[argc - 1], keys)) return 0;
    sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
    sp_RbVal kb = sp_box_sym(sp_sym_intern("base")), kf = sp_box_sym(sp_sym_intern("flags"));
    sp_RbVal ks = sp_box_sym(sp_sym_intern("sort"));
    if (sp_PolyPolyHash_has_key(h, kb)) base = sp_PolyPolyHash_get(h, kb);
    if (sp_PolyPolyHash_has_key(h, kf)) { fg = 1; flags = sp_PolyPolyHash_get(h, kf); }
    if ((sg = sp_PolyPolyHash_has_key(h, ks))) sort = sp_PolyPolyHash_get(h, ks);
    argc--;
  }
  if (base.tag != SP_TAG_NIL) base = sp_box_str_new(fx_path_arg(base));
  SP_GC_ROOT_RBVAL(base);
  SP_GC_ROOT_RBVAL(flags);
  SP_GC_ROOT_RBVAL(sort);
  /* the patterns: the arguments of Dir[], or the one argument of glob,
     which can be an Array */
  sp_RbVal pats = argc == 1 && fx_is_array(argv[0]) ? argv[0] : sp_box_nil();
  SP_GC_ROOT_RBVAL(pats);
  sp_int n = pats.tag == SP_TAG_NIL ? argc : sp_poly_length(pats);
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal p = pats.tag == SP_TAG_NIL ? argv[i] : sp_poly_arr_get(pats, i);
    sp_StrArray *one = NULL;
    SP_GC_ROOT(one);
    const char *ps = sp_rbval_is_string(p) ? sp_poly_arg_str_chk(p) : NULL;
    const char *bs = sp_rbval_is_string(base) ? sp_poly_arg_str_chk(base) : NULL;
    if (ps && memchr(ps, 0, sp_str_byte_len(ps))) sp_raise_cls("ArgumentError", "nul-separated glob pattern is deprecated");
    if (ps && (base.tag == SP_TAG_NIL || bs) &&
        (fx_path_embedded(ps) || (bs && fx_path_embedded(bs) && !fx_path_abs(ps))))
      one = fx_embed_glob(ps, fx_path_abs(ps) ? NULL : bs, flags.tag == SP_TAG_INT ? sp_poly_to_i(flags) : 0);
    else
      one = sp_dir_glob_keywords(p, base, flags, fg, sort, sg);
    for (sp_int j = 0; one && j < one->len; j++) fx_strs_push(a, sp_StrArray_get(one, j));
  }
  if (!blk) { *out = fx_box_poly_arr(sp_box_nullable_obj((void *)a, SP_BUILTIN_STR_ARRAY)); return 1; }
  for (sp_int i = 0; i < a->len; i++) {
    fx_y1(blk, sp_box_str_new(sp_str_dup(sp_StrArray_get(a, i))));
    if (L.ctl != FX_CTL_NONE) break;
  }
  *out = sp_box_nil();
  return 1;
}

/* A time of File.utime: a Time's seconds and nanoseconds, or a number of
   seconds (a Float or a Rational carries a fraction). */
static int64_t fx_utime_arg(sp_RbVal v, int32_t *nsec) {
  fx_timesub_check(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p) {
    const sp_Time *t = (const sp_Time *)v.v.p;
    *nsec = t->tv_nsec;
    return t->tv_sec;
  }
  /* a file time has nanoseconds: what is below them drops */
  sp_TimeFrac fr = { 0, 0, 0 };
  int64_t sec = sp_poly_time_sec_split(v, &fr);
  *nsec = fr.ns;
  return sec;
}

/* A Dir handle as a value: nil for none. */
static sp_RbVal fx_dir_box(sp_Dir *d) { return sp_box_nullable_obj((void *)d, SP_BUILTIN_DIR); }

/* Dir.open with a block: the block takes the Dir, which closes when the
   block ends, also by a raise or a jump. Answers the value of the block. */
static sp_RbVal fx_dir_with(sp_Dir *d, const FxBlock *blk) {
  SP_GC_SAVE();
  SP_GC_ROOT(d);
  sp_RbVal v = sp_box_nil(), dir = fx_dir_box(d);
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(dir);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_y1(blk, dir);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    if (d->dp) sp_Dir_close(d);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  if (d->dp) sp_Dir_close(d);
  return v;
}

/* Dir.chdir(path) with a block: the block runs in the directory, which
   takes the path as its argument, and the working directory comes back
   when the block ends, also by a raise or a jump. Answers the value of the
   block. */
static sp_RbVal fx_dir_chdir_with(const char *path, const FxBlock *blk) {
  SP_GC_SAVE();
  const char *back = sp_dir_pwd();
  SP_GC_ROOT_STR(back);
  sp_RbVal v = sp_box_nil(), arg = sp_box_str_new(sp_str_dup(path));
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(arg);
  sp_dir_chdir0(path);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_y1(blk, arg);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    sp_dir_chdir(back);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  sp_dir_chdir(back);
  return v;
}

/* The methods of a Dir handle, as the runtime has them: read, the lists,
   the position, the path, close, dup, and each with a block; the methods
   of Enumerable go over the entries. */
static int fx_dir_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_DIR || !r.v.p) return 0;
  sp_Dir *d = (sp_Dir *)r.v.p;
  SP_GC_ROOT(d);
  int each = FX_IS("each") || FX_IS("each_entry") || FX_IS("each_child");
  if (blk && each && argc == 0) {
    const char *s = NULL;
    SP_GC_ROOT_STR(s);
    int children = name[5] == 'c';
    /* from the first entry, wherever a read left the stream, as CRuby's
       each rewinds first */
    sp_Dir_rewind(d);
    while ((s = sp_Dir_read(d)) != NULL) {
      if (children && (!strcmp(s, ".") || !strcmp(s, ".."))) continue;
      fx_y1(blk, sp_box_str_new(s));
      if (L.ctl != FX_CTL_NONE) break;
    }
    *out = r;
    return 1;
  }
  if (!blk && argc == 0) {
    if (FX_IS("read")) {
      const char *s = sp_Dir_read(d);
      *out = s ? sp_box_str_new(s) : sp_box_nil();
      return 1;
    }
    /* a new String each time, as CRuby answers it; nil for a Dir of for_fd */
    if (FX_IS("path") || FX_IS("to_path")) {
      const char *s = sp_Dir_path_copy(d);
      *out = s ? sp_box_str_new(s) : sp_box_nil();
      return 1;
    }
    if (FX_IS("inspect")) {
      const char *p = sp_Dir_path(d);
      *out = sp_box_str_new(sp_sprintf("#<Dir:%s>", p ? p : ""));
      return 1;
    }
    if (FX_IS("to_s")) { *out = sp_box_str_new(sp_Dir_to_s(d)); return 1; }
    if (FX_IS("close")) { *out = sp_Dir_close(d); return 1; }
    if (FX_IS("rewind")) { sp_Dir_rewind(d); *out = r; return 1; }
    if (FX_IS("tell") || FX_IS("pos")) { *out = sp_box_int(sp_Dir_tell(d)); return 1; }
    if (FX_IS("fileno")) { *out = sp_box_int(sp_Dir_fileno(d)); return 1; }
    if (FX_IS("children") || FX_IS("entries")) {
      *out = fx_box_poly_arr(sp_box_nullable_obj((void *)sp_Dir_entries_h(d, name[0] == 'c'), SP_BUILTIN_STR_ARRAY));
      return 1;
    }
    if (FX_IS("dup") || FX_IS("clone")) { *out = fx_dir_box(sp_dir_dup_handle(d)); return 1; }
    if (each) {
      sp_RbVal items = sp_box_nullable_obj((void *)sp_Dir_entries_h(d, name[5] == 'c'), SP_BUILTIN_STR_ARRAY);
      SP_GC_ROOT_RBVAL(items);
      *out = sp_box_obj(sp_Enumerator_new_from_items(sp_poly_to_poly_array(items)), SP_BUILTIN_ENUMERATOR);
      return 1;
    }
  }
  if (!blk && argc == 1 && FX_IS("seek")) { sp_Dir_seek(d, sp_poly_arg_int_chk(argv[0])); *out = r; return 1; }
  if (!blk && argc == 1 && FX_IS("pos=")) { sp_Dir_seek(d, sp_poly_arg_int_chk(argv[0])); *out = argv[0]; return 1; }
  /* count, include?, map, sort and the other methods of Enumerable: over
     the entries, from the start, as the runtime's count and include? read
     them */
  if (fx_enumerable_name(name)) {
    sp_RbVal items = fx_box_poly_arr(sp_box_nullable_obj((void *)sp_Dir_entries_h(d, 0), SP_BUILTIN_STR_ARRAY));
    SP_GC_ROOT_RBVAL(items);
    *out = fx_send_b(items, name, argc, argv, blk);
    return 1;
  }
  return 0;
}

static sp_RbVal fx_dir_scan(const char *path, int encoding, const FxBlock *blk) {
  SP_GC_SAVE();
  sp_Dir *dir = sp_Dir_new(path);
  SP_GC_ROOT(dir);
  sp_PolyArray *entries = NULL;
  SP_GC_ROOT(entries);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    if (!blk) entries = sp_PolyArray_new();
    const char *name = NULL, *type;
    SP_GC_ROOT_STR(name);
    while ((name = sp_Dir_scan_entry(dir, encoding, &type)) != NULL) {
      sp_RbVal entry = sp_box_str_new(name);
      SP_GC_ROOT_RBVAL(entry);
      sp_RbVal kind = sp_box_sym(sp_sym_intern(type));
      if (blk) {
        fx_y2(blk, entry, kind);
        if (L.ctl != FX_CTL_NONE) break;
      } else {
        sp_PolyArray *pair = sp_PolyArray_new_cap(2);
        SP_GC_ROOT(pair);
        sp_PolyArray_push(pair, entry);
        sp_PolyArray_push(pair, kind);
        sp_PolyArray_push(entries, sp_box_poly_array(pair));
      }
    }
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    sp_Dir_close(dir);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  sp_Dir_close(dir);
  return entries ? sp_box_poly_array(entries) : sp_box_nil();
}

/* The class methods of Dir on paths, through the runtime: the lists
   (children, entries, glob), the tests (exist?, empty?) and mkdir, rmdir
   and chdir; new, open and for_fd answer a handle. each_child and foreach
   yield the names (with no block, fx_file_foreach_enum). */
/* The class methods of Dir that fx_dir_class calls, for respond_to?. */
static const char *const fx_dir_names[] = { "glob", "[]", "pwd", "getwd", "home", "chdir", "for_fd", "fchdir", "new",
                                            "open", "exist?", "empty?", "mkdir", "rmdir", "delete", "unlink",
                                            "children", "entries", "each_child", "foreach", "scan", NULL };

static int fx_dir_class(const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  int known = 0;
  for (int i = 0; fx_dir_names[i]; i++)
    if (FX_IS(fx_dir_names[i])) known = 1;
  if (!known) return 0;
  if (FX_IS("scan")) {
    sp_RbVal enc = sp_box_nil();
    const int kw = argc && fx_is_kwargs(argv[argc - 1]);
    if (argc - kw != 1) fx_arity_error(argc - kw, 1, 0, 0);
    if (kw) {
      sp_RbVal options = argv[1];
      const char *unknown = NULL;
      SP_GC_ROOT_STR(unknown);
      sp_int count = 0;
      for (sp_int i = 0; i < sp_poly_length(options); i++) {
        sp_RbVal key, value;
        sp_poly_hash_pair(options, i, &key, &value);
        if (key.tag == SP_TAG_SYM && key.v.i == (sp_int)sp_sym_intern("encoding")) { enc = value; continue; }
        const char *shown = sp_poly_inspect(key);
        SP_GC_ROOT_STR(shown);
        unknown = count++ ? sp_sprintf("%s, %s", unknown, shown) : shown;
      }
      if (count) sp_raise_kw_error("unknown", count, unknown);
    }
    SP_GC_ROOT_RBVAL(enc);
    sp_RbVal encoding = enc.tag == SP_TAG_NIL ? sp_encoding_default_external() : sp_encoding_find(enc);
    const int mode = sp_force_encoding_mode(encoding);
    if (mode < 0 && enc.tag != SP_TAG_NIL)
      sp_raise_cls("NotImplementedError", sp_sprintf("Dir.scan with encoding %s: spinel has UTF-8, ASCII-8BIT and "
                                                     "US-ASCII only", encoding.v.s));
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    *out = fx_dir_scan(path, mode, blk);
    return 1;
  }
  if (argc == 0 && (FX_IS("new") || FX_IS("open"))) fx_arity_error(0, 1, 0, 0);
  if (FX_IS("glob") || FX_IS("[]")) return fx_dir_glob(name, argc, argv, blk, out);
  if (argc == 0 && !blk) {
    if (FX_IS("pwd") || FX_IS("getwd")) { *out = sp_box_str_new(sp_dir_pwd()); return 1; }
    if (FX_IS("home")) { *out = sp_box_str_new(sp_dir_home()); return 1; }
    /* Dir.chdir with no path: the home directory */
    if (FX_IS("chdir")) { *out = sp_box_int(sp_dir_chdir(sp_dir_home())); return 1; }
    return 0;
  }
  if (argc == 1 && !blk && (FX_IS("for_fd") || FX_IS("fchdir"))) {
    sp_int fd = sp_poly_arg_int_chk(argv[0]);
    *out = name[1] == 'o' ? fx_dir_box(sp_Dir_for_fd(fd)) : sp_box_int(sp_Dir_fchdir(fd));
    return 1;
  }
  /* the lists take encoding: (nil, an Encoding or a name), as the runtime
     reads it */
  static const char *const enc_keys[] = { "encoding", NULL };
  sp_RbVal enc = sp_box_nil();
  int has_enc = 0;
  int each = FX_IS("each_child") || FX_IS("foreach");
  if (argc == 2 && (each || FX_IS("children") || FX_IS("entries")) && fx_is_kwargs(argv[1]) &&
      fx_kwargs_only(argv[1], enc_keys)) {
    has_enc = 1;
    enc = sp_PolyPolyHash_get(sp_poly_as_poly_poly_hash(argv[1]), sp_box_sym(sp_sym_intern("encoding")));
    argc--;
  }
  SP_GC_ROOT_RBVAL(enc);
  if (argc < 1 || argc > 2 || (argc == 2 && !FX_IS("mkdir"))) return 0;
  if (blk && !each && !FX_IS("open") && !FX_IS("chdir")) return 0;
  /* an open IO (or an object with to_io) is asked by its descriptor, as in File.directory? */
  if (FX_IS("exist?")) {
    sp_RbVal io = fx_as_stream(argv[0]);
    SP_GC_ROOT_RBVAL(io);
    if (io.tag != SP_TAG_NIL) {
      struct stat st;
      *out = sp_box_bool(fstat((int)sp_poly_arg_int_chk(fx_send(io, "fileno", 0, NULL)), &st) == 0 && S_ISDIR(st.st_mode));
      return 1;
    }
  }
  const char *path = fx_path_arg(argv[0]);
  SP_GC_ROOT_STR(path);
  /* Dir.new and Dir.open: a handle; open with a block closes it after */
  if (FX_IS("new") || FX_IS("open")) {
    sp_Dir *d = sp_Dir_new(path);
    SP_GC_ROOT(d);
    *out = blk ? fx_dir_with(d, blk) : fx_dir_box(d);
    return 1;
  }
  if (FX_IS("chdir") && blk) { *out = fx_dir_chdir_with(path, blk); return 1; }
  /* a directory of the table (FX_EMBED, load.c): a path with a file of
     the table below it */
  const char *table = fx_path_embedded(path) ? fx_path_clean(path) : NULL;
  SP_GC_ROOT_STR(table);
  if (table && !fx_embed_dir(table)) table = NULL;
  if (FX_IS("exist?")) { *out = sp_box_bool(table || sp_file_directory(path)); return 1; }
  if (FX_IS("empty?")) { *out = sp_box_bool(!table && sp_dir_empty(path)); return 1; }
  if (FX_IS("home")) { *out = sp_box_str_new(sp_dir_home_user(path)); return 1; }
  if (FX_IS("mkdir")) {
    *out = sp_box_int(argc == 2 ? sp_dir_mkdir_mode(path, sp_poly_arg_int_chk(argv[1])) : sp_dir_mkdir(path));
    return 1;
  }
  if (FX_IS("rmdir") || FX_IS("delete") || FX_IS("unlink")) { *out = sp_box_int(sp_dir_rmdir(path)); return 1; }
  if (FX_IS("chdir")) { *out = sp_box_int(sp_dir_chdir(path)); return 1; }
  if (!FX_IS("children") && !FX_IS("entries") && !each) return 0;
  int children = FX_IS("children") || FX_IS("each_child");
  sp_StrArray *a = table ? fx_embed_children(table, children)
                   : has_enc ? sp_dir_entries_enc(path, children, enc)
                   : children ? sp_dir_children(path) : sp_dir_entries(path);
  SP_GC_ROOT(a);
  sp_RbVal list = fx_box_poly_arr(sp_box_nullable_obj((void *)a, SP_BUILTIN_STR_ARRAY));
  SP_GC_ROOT_RBVAL(list);
  if (!each) { *out = list; return 1; }
  for (sp_int i = 0; i < a->len; i++) {
    fx_y1(blk, sp_box_str_new(sp_str_dup(sp_StrArray_get(a, i))));
    if (L.ctl != FX_CTL_NONE) break;
  }
  *out = sp_box_nil();
  return 1;
}

/* The block form of IO.popen: the block takes the IO; the IO closes and
   the child is waited for when the block ends, also by a raise or a jump;
   the block's value is the answer. */
static sp_RbVal fx_popen_with(sp_RbVal io, const FxBlock *blk) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(io);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_y1(blk, io);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    fx_popen_close(io);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  fx_popen_close(io);
  return v;
}

/* A stream or an option of IO.popen named twice, between the options of
   the command Array and the keywords, or with the stream the pipe takes:
   CRuby's ArgumentError. The key is one fx_spawn_opts_keys answers. */
static void fx_popen_option_twice(sp_RbVal key) {
  if (key.tag == SP_TAG_INT) sp_raise_cls("ArgumentError", sp_sprintf("fd %lld specified twice", (long long)key.v.i));
  const char *k = key.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)key.v.i) : "that";
  int fd = !strcmp(k, "in") ? 0 : !strcmp(k, "out") ? 1 : !strcmp(k, "err") ? 2 : -1;
  if (fd >= 0) sp_raise_cls("ArgumentError", sp_sprintf("fd %d specified twice", fd));
  sp_raise_cls("ArgumentError", sp_sprintf("%s option specified twice", k));
}

/* The pairs of an options Hash into h, each key once. opts can be a Hash
   that fx_spawn_opts_keys made, which nothing else holds: rooted here, as
   the sets allocate. */
static void fx_popen_opts_into(sp_PolyPolyHash *h, sp_RbVal hv, sp_RbVal opts) {
  SP_GC_ROOT_RBVAL(opts);
  for (sp_int j = 0, n = sp_poly_length(opts); j < n; j++) {
    sp_RbVal key, value;
    sp_poly_hash_pair(opts, j, &key, &value);
    sp_bool found;
    sp_poly_hash_get_pair_val(hv, key, &found);
    if (found) fx_popen_option_twice(key);
    sp_PolyPolyHash_set(h, key, value);
  }
}

/* IO.popen(env, cmd, mode = "r", **opts): a child with a pipe to its stdout
   (mode "r") or from its stdin ("w"), through spawn with the options given
   and the pipe's end for the child's stream (fx_spawn). The command is an
   argv Array, each element an argument, or a command line. The Array can
   hold an environment Hash at its head, which a leading Hash argument
   replaces, and an options Hash at its end, which the keywords join; a
   stream or option named in both, or the stream of the pipe, is an
   ArgumentError, as CRuby raises. The IO of the parent's end goes into
   L.popens with the pid (fx_popen_pid): close waits for the child and sets
   $?. The mode is that of CRuby (fx_io_mode). The command "-" stops as
   a gap. */
/* The mode of an open descriptor, for an IO made on it with no mode: its
   access mode, and "a" for O_APPEND, as CRuby reads the flags of the
   descriptor (rb_io_oflags_fmode). A marked literal, as the handle keeps
   the mode. */
/* The keywords of the encoding of IO.new, IO.for_fd and IO.open, as
   set_encoding takes them (sp_File_set_encoding): encoding: or
   external_encoding:, with internal_encoding: ("-" is none, as CRuby reads
   it); binmode: true is BINARY. The runtime converts nothing, so the choice
   is what external_encoding answers (global.c): a writable handle with
   none answers nil, as CRuby does, and irb opens its input on the
   descriptor of stdin with external_encoding: and reads it back. */
static void fx_io_encoding_kw(sp_File *f, sp_RbVal kw) {
  sp_bool found;
  SP_GC_ROOT(f);
  SP_GC_ROOT_RBVAL(kw);
  sp_RbVal ext = sp_poly_hash_get_pair_val(kw, sp_box_sym(sp_sym_intern("external_encoding")), &found);
  if (!found || ext.tag == SP_TAG_NIL) ext = sp_poly_hash_get_pair_val(kw, sp_box_sym(sp_sym_intern("encoding")), &found);
  if (!found || ext.tag == SP_TAG_NIL) {
    sp_RbVal bin = sp_poly_hash_get_pair_val(kw, sp_box_sym(sp_sym_intern("binmode")), &found);
    if (found && sp_poly_truthy(bin)) sp_File_set_encoding(f, sp_box_encoding(sp_encoding_binary()), sp_box_nil());
    return;
  }
  sp_RbVal in = sp_poly_hash_get_pair_val(kw, sp_box_sym(sp_sym_intern("internal_encoding")), &found);
  if (!found || (fx_is_string(in) && !strcmp(sp_poly_to_s(in), "-"))) in = sp_box_nil();
  sp_File_set_encoding(f, ext, in);
}

static const char *fx_fd_mode(int fl) {
  int acc = fl & O_ACCMODE, app = fl >= 0 && (fl & O_APPEND);
  if (acc == O_RDONLY) return SPL("r");
  if (acc == O_WRONLY) return app ? SPL("a") : SPL("w");
  return app ? SPL("a+") : SPL("r+");
}

/* The mode of IO.popen or a descriptor, as CRuby reads it: "r", "w" or "a", then "b" or
   "t" and "+" in any order and any number of times, then an encoding
   after ":". *write is 1 for the stdin of the child, *bin is 1 for "b",
   *plus is 1 for "+". A mode that CRuby does not know, or one with both
   "b" and "t", is its ArgumentError, with the whole mode in the message,
   before anything is opened; so is "x" of a "w" mode, which a pipe does
   not take. The answer is the name of the encoding, or NULL for none. */
static const char *fx_io_mode(const char *mode, int popen, int *write, int *bin, int *plus) {
  int text = 0, excl = 0, ok = mode[0] == 'r' || mode[0] == 'w' || mode[0] == 'a';
  const char *q = mode + (ok ? 1 : 0);
  *write = mode[0] != 'r';
  *bin = *plus = 0;
  for (; ok && *q && *q != ':'; q++) {
    if (*q == 'b') *bin = 1;
    else if (*q == 't') text = 1;
    else if (*q == '+') *plus = 1;
    else if (*q == 'x' && mode[0] == 'w') excl = 1;
    else ok = 0;
  }
  if (!ok || (*bin && text)) sp_raise_cls("ArgumentError", sp_sprintf("invalid access mode %s", mode));
  if (popen && excl) sp_raise_cls("ArgumentError", "exclusive access mode is not supported");
  return *q == ':' ? q + 1 : NULL;
}

const char *sp_encoding_canon_name(const char *n);   /* lib/sp_cold.c */

/* The mode of IO.popen on the handle f of the pipe. "b" is the binary
   mode of the handle, and an encoding after it is still that of the
   handle ("rb:UTF-8"). The encoding goes as set_encoding takes it
   ("ext:int" too), and one that the runtime refuses raises. A name that
   no encoding has is the warning of CRuby, and the handle keeps what it
   has with no encoding: a read has the default external encoding of the
   runtime, and external_encoding of a handle that writes is nil. With
   an internal encoding after such a name ("r:NOSUCH:ASCII-8BIT"), a read
   has the internal one, as in CRuby: the runtime takes the two names
   apart, warns, and reads the internal one as it is. */
static void fx_popen_mode_apply(sp_File *f, const char *enc, int write, int bin) {
  SP_GC_ROOT(f);
  if (bin) sp_File_set_binmode(f);
  if (!enc) return;
  char ext[64];
  const size_t extlen = strcspn(enc, ":");
  snprintf(ext, sizeof ext, "%.*s", (int)extlen, enc);
  if (strncasecmp(ext, "BOM|", 4) && !sp_encoding_canon_name(ext)) {
    const char *in = enc[extlen] == ':' ? enc + extlen + 1 : NULL;
    if (in && sp_encoding_canon_name(in)) {
      sp_RbVal ev = sp_box_str_new(sp_str_dup_external(ext));
      SP_GC_ROOT_RBVAL(ev);
      sp_RbVal iv = sp_box_str_new(sp_str_dup_external(in));
      SP_GC_ROOT_RBVAL(iv);
      sp_File_set_encoding(f, ev, iv);
      return;
    }
    fprintf(stderr, "warning: Unsupported encoding %s ignored\n", ext);
    /* the binary mode reads the default external encoding then, as CRuby does */
    if (bin && !write) sp_File_set_encoding(f, sp_box_nil(), sp_box_nil());
    return;
  }
  sp_File_set_encoding(f, sp_box_str_new(sp_str_dup_external(enc)), sp_box_nil());
}

static int fx_io_popen(int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  SP_GC_SAVE();
  sp_RbVal env = sp_box_nil(), opts = sp_box_nil(), inner = sp_box_nil();
  SP_GC_ROOT_RBVAL(env);
  SP_GC_ROOT_RBVAL(opts);
  SP_GC_ROOT_RBVAL(inner);
  if (argc >= 2 && fx_is_kwargs(argv[argc - 1])) opts = argv[--argc];
  if (argc >= 2 && fx_is_hash(argv[0])) { env = argv[0]; argv++; argc--; }
  if (argc < 1 || argc > 2) fx_arity_error(argc, 1, 2, 0);
  sp_RbVal cmd = argv[0];
  SP_GC_ROOT_RBVAL(cmd);
  sp_int first = 0, last = fx_is_array(cmd) ? sp_poly_length(cmd) : 0;
  if (last > 0 && fx_is_hash(sp_poly_arr_get(cmd, 0))) {
    if (env.tag == SP_TAG_NIL) env = sp_poly_arr_get(cmd, 0);
    first = 1;
  }
  if (last > first && fx_is_hash(sp_poly_arr_get(cmd, last - 1))) inner = sp_poly_arr_get(cmd, --last);
  /* a nil mode is the default, as in CRuby */
  const char *mode = argc == 2 && argv[1].tag != SP_TAG_NIL ? sp_poly_arg_str_chk(argv[1])
                                                           : SPL("r");   /* rooted: a marked literal */
  SP_GC_ROOT_STR(mode);
  int write, bin, plus;
  const char *enc = fx_io_mode(mode, 1, &write, &bin, &plus);
  if (fx_is_string(cmd) && !strcmp(sp_poly_recv_s(cmd, "popen"), "-")) fx_gap("IO.popen(\"-\"), a fork");
  /* the options of spawn, plus the child's stream on the pipe. The pipe
     opens after the checks of the options, so an ArgumentError of theirs
     leaves no descriptor open. */
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  sp_RbVal hv = sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
  SP_GC_ROOT_RBVAL(hv);
  if (inner.tag != SP_TAG_NIL) fx_popen_opts_into(h, hv, fx_spawn_opts_keys(inner));
  if (opts.tag != SP_TAG_NIL) fx_popen_opts_into(h, hv, fx_spawn_opts_keys(opts));
  sp_RbVal stream = sp_box_sym(sp_sym_intern(write ? "in" : "out"));
  sp_bool found;
  sp_poly_hash_get_pair_val(hv, stream, &found);
  if (found) fx_popen_option_twice(stream);
  sp_RbVal child_end = sp_box_nil(), ours = sp_box_nil();
  SP_GC_ROOT_RBVAL(child_end);
  SP_GC_ROOT_RBVAL(ours);
  if (plus) {
    /* a mode of both sides: one stream pair for the child's stdin and
       stdout, whose close_write gives the child its end of file */
    sp_RbVal other = sp_box_sym(sp_sym_intern(write ? "out" : "in"));
    sp_poly_hash_get_pair_val(hv, other, &found);
    if (found) fx_popen_option_twice(other);
    int fds[2];
    sp_io_popen_duplex_pair(fds);
    ours = sp_box_obj(sp_io_popen_duplex_end(fds, 0), SP_BUILTIN_IO);
    child_end = sp_box_obj(sp_io_popen_duplex_end(fds, 1), SP_BUILTIN_IO);
    sp_PolyPolyHash_set(h, other, child_end);
  } else {
    sp_PolyArray *ends = sp_io_pipe();
    child_end = ends->data[write ? 0 : 1];
    ours = ends->data[write ? 1 : 0];
  }
  sp_PolyPolyHash_set(h, stream, child_end);
  /* the arguments of spawn: the environment, the command, the options */
  sp_PolyArray *sa = sp_PolyArray_new();
  SP_GC_ROOT(sa);
  if (env.tag != SP_TAG_NIL) sp_PolyArray_push(sa, env);
  if (fx_is_array(cmd)) {
    for (sp_int i = first; i < last; i++) sp_PolyArray_push(sa, sp_poly_arr_get(cmd, i));
  } else {
    sp_PolyArray_push(sa, cmd);
  }
  sp_PolyArray_push(sa, hv);
  sp_int pid;
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    /* an encoding that the runtime refuses raises ahead of the child */
    fx_popen_mode_apply((sp_File *)ours.v.p, enc, write, bin);
    pid = fx_spawn((int)sa->len, sa->data);
    sp_exc_top--;
  } else {
    /* an encoding that the runtime refuses, or a spawn that fails
       (Errno::ENOENT), leaves no pipe behind */
    FX_TRY_LANDED(depth);
    FX_UNLOCKED(sp_File_close((sp_File *)child_end.v.p));
    FX_UNLOCKED(sp_File_close((sp_File *)ours.v.p));
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  FX_UNLOCKED(sp_File_close((sp_File *)child_end.v.p));
  if (L.popens.tag == SP_TAG_NIL) L.popens = sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH);
  sp_PolyPolyHash_set((sp_PolyPolyHash *)L.popens.v.p, ours, sp_box_int(pid));
  *out = blk ? fx_popen_with(ours, blk) : ours;
  return 1;
}

/* foreach of File, IO, Dir or a subclass, and each_child of Dir, with no block: an Enumerator that opens the file or
   the directory when it is walked, inspecting its arguments lazily in fx_to_enum_b. */
static int fx_file_foreach_enum(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  const FxClass *b = k->cls_id < 0 ? k : fx_builtin_base(k);
  if (argc < 1 || !b || (strcmp(b->name, "Dir") && (name[0] == 'e' || (strcmp(b->name, "File") && strcmp(b->name, "IO"))))) return 0;
  sp_RbVal recv = fx_class_box(k);
  SP_GC_ROOT_RBVAL(recv);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_sym(sp_sym_intern(name)));
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  *out = fx_to_enum_b(recv, (int)a->len, a->data, NULL);
  return 1;
}

/* Kernel#open(path, mode = "r", perm = 0666, **opts): the to_open of the
   first argument when it has one, else File.open. The block takes the
   value. */
static sp_RbVal fx_kernel_open(int argc, sp_RbVal *argv, const FxBlock *blk) {
  if (argc == 0) fx_arity_error(argc, 1, 2, 0);
  if (!fx_is_string(argv[0])) {
    if (sp_poly_truthy(fx_respond_to(argv[0], sp_box_sym(sp_sym_intern("to_open")), sp_box_bool(1)))) {
      sp_RbVal v = fx_send(argv[0], "to_open", argc - 1, argv + 1);
      return blk ? fx_yield(blk, 1, &v) : v;
    }
    if (fx_is_integer(argv[0])) sp_raise_cls("TypeError", "no implicit conversion of Integer into String");
  }
  return fx_send_b(fx_class_box(fx_builtin("File")), "open", argc, argv, blk);
}

/* IO.open(fd[, mode], **opts), IO.new and IO.for_fd, and those of File: an IO
   on the descriptor. The path of a File is that of path:, or nil; an IO with
   a path would be a File for the runtime, so it has none. The standard
   descriptors stay open when it closes, and so does any descriptor under
   autoclose: false, which the runtime's maker wraps in a dup(2) of its own
   (sp_io_for_fd), so neither a close nor the collector touches the
   caller's. The keywords of the encoding set it (fx_io_encoding_kw). */
static int fx_io_on_fd(const FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (!(FX_IS("open") || FX_IS("new") || FX_IS("for_fd")) || argc < 1 || argc > 3 || argv[0].tag != SP_TAG_INT) return 0;
  int n = argc, autoclose = 1;
  sp_RbVal kw = sp_box_nil();
  SP_GC_ROOT_RBVAL(kw);
  if (fx_is_kwargs(argv[n - 1])) {
    sp_bool found;
    kw = argv[n - 1];
    sp_RbVal ac = sp_poly_hash_get_pair_val(argv[n - 1], sp_box_sym(sp_sym_intern("autoclose")), &found);
    /* only false clears the flag: autoclose: nil keeps it, as in CRuby */
    if (found && ac.tag == SP_TAG_BOOL && !ac.v.b) autoclose = 0;
    n--;
  }
  if (n > 2) return 0;
  int fd = (int)argv[0].v.i;
  /* a descriptor that is not open is CRuby's Errno::EBADF, before the
     stream is made (the runtime's fdopen would say IOError) */
  int fl = fd < 0 ? -1 : fcntl(fd, F_GETFL);
  if (fl < 0) sp_raise_cls("Errno::EBADF", "Bad file descriptor");
  sp_io_check_fd(fd);
  /* with no mode, the descriptor's own (fx_fd_mode), as CRuby: "r" on a
     write-only descriptor would fail to open */
  const char *mode = n == 2 ? sp_poly_arg_str_chk(argv[1]) : fx_fd_mode(fl);
  SP_GC_ROOT_STR(mode);
  /* path: is read before the descriptor is taken, so one that is no String
     leaves the caller's descriptor alone, as in CRuby */
  const int file = !strcmp(k->name, "File");
  const char *path = NULL;
  SP_GC_ROOT_STR(path);
  if (file && kw.tag != SP_TAG_NIL) {
    sp_bool found;
    sp_RbVal pv = sp_poly_hash_get_pair_val(kw, sp_box_sym(sp_sym_intern("path")), &found);
    if (found && pv.tag != SP_TAG_NIL) path = sp_str_dup(sp_poly_arg_str_chk(pv));
  }
  /* a mode the descriptor cannot serve is CRuby's Errno::EINVAL, and the
     descriptor stays the caller's (fdopen would refuse it, and the
     runtime's helper would close it) */
  int write, bin, plus, acc = fl & O_ACCMODE;
  fx_io_mode(mode, 0, &write, &bin, &plus);
  if (((write || plus) && acc == O_RDONLY) || ((!write || plus) && acc == O_WRONLY))
    sp_raise_cls("Errno::EINVAL", "Invalid argument");
  sp_File *f;
  if (!autoclose) f = sp_io_for_fd(fd, mode, 0);
  else {
    f = sp_io_fdopen_ex(fd, mode, 0);
    if (fd <= 2) f->no_autoclose = 1;   /* a close, or the collector, flushes and leaves the descriptor */
  }
  SP_GC_ROOT(f);
  f->is_file = file;
  if (kw.tag != SP_TAG_NIL) fx_io_encoding_kw(f, kw);
  if (path) {
    sp_gc_wb(f);
    f->path = path;
    if (!path[0]) f->is_file = 2;   /* (an empty path is one, and not none) */
  }
  /* a terminal sees each write at once, as CRuby's IO flushes a write to
     a tty and as the runtime keeps stdout: stdio would hold the bytes of
     a line until its newline (Reline's rendering of IRB has none) */
  if (isatty(fd)) setvbuf(f->fp, NULL, _IONBF, 0);
  *out = blk && FX_IS("open") ? fx_file_with(f, blk) : sp_box_obj(f, SP_BUILTIN_IO);
  return 1;
}

static int fx_file_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out) {
  if (!blk && (FX_IS("foreach") || FX_IS("each_child")) && fx_file_foreach_enum(k, name, argc, argv, out)) return 1;
  if (k->cls_id >= 0) return 0;
  if (!strcmp(k->name, "Dir")) return fx_dir_class(name, argc, argv, blk, out);
  /* File::Stat.new(path) is File.stat(path) */
  if (!strcmp(k->name, "File::Stat")) {
    if (!FX_IS("new")) return 0;
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    *out = sp_box_obj(sp_file_stat_handle(path), SP_BUILTIN_IO);
    return 1;
  }
  /* File inherits IO's try_convert */
  if (!strcmp(k->name, "File") && FX_IS("try_convert")) return fx_try_convert_call(argc, argv, "to_io", "IO", fx_is_io_conv, out);
  if (!strcmp(k->name, "IO")) {
    if (FX_IS("try_convert")) return fx_try_convert_call(argc, argv, "to_io", "IO", fx_is_io_conv, out);
    /* IO.foreach, read, binread, readlines, write, binwrite: File inherits these from IO */
    if (FX_IS("foreach")) return blk && fx_file_foreach(argc, argv, blk, out);
    if (!blk && (FX_IS("read") || FX_IS("binread") || FX_IS("readlines") || FX_IS("write") || FX_IS("binwrite")))
      return fx_file_fn(name, argc, argv, out);
    if (FX_IS("popen") && argc >= 1) return fx_io_popen(argc, argv, blk, out);
    /* IO.console (io/console): the terminal of the process, /dev/tty opened
       once and rooted by libspinel_rt's sp_io_console(), or nil when the
       process has none. IO.console(name, *args) sends name to it. */
    if (fx_console_loaded && FX_IS("console")) {
      sp_File *f = sp_io_console();
      if (!f) { *out = sp_box_nil(); return 1; }
      sp_RbVal con = sp_box_obj(f, SP_BUILTIN_IO);
      SP_GC_ROOT_RBVAL(con);
      *out = argc == 0 ? con : fx_send(con, fx_name_arg(argv[0]), argc - 1, argv + 1);
      return 1;
    }
  }
  if (strcmp(k->name, "File") && strcmp(k->name, "IO")) return 0;
  if (fx_io_on_fd(k, name, argc, argv, blk, out)) return 1;
  if (FX_IS("pipe") && argc == 0) {
    *out = blk ? fx_io_pipe_with(blk) : sp_box_poly_array(sp_io_pipe());
    return 1;
  }
  if (FX_IS("sysopen") && argc >= 1 && argc <= 3 && !blk) {
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    sp_RbVal m = argc >= 2 ? argv[1] : sp_box_nil(), perm = argc == 3 ? argv[2] : sp_box_nil();
    sp_int fl = m.tag == SP_TAG_NIL ? O_RDONLY : m.tag == SP_TAG_INT ? m.v.i : sp_io_mode_open_flags(sp_poly_arg_str_chk(m));
    sp_oint p = sp_poly_arg_perm(perm);
    *out = sp_box_int(sp_io_sysopen(path, fl, p.nil ? 0666 : p.v));
    return 1;
  }
  if (FX_IS("select") && argc >= 1 && argc <= 4 && !blk) {
    *out = fx_io_select(argc, argv);
    return 1;
  }
  if (FX_IS("copy_stream") && argc >= 2 && argc <= 4 && !blk) {
    *out = sp_box_int(fx_io_copy_stream(argc, argv));
    return 1;
  }
  if ((FX_IS("open") || FX_IS("new")) && argc == 0) fx_arity_error(0, 1, k->name[0] == 'I' ? 1 : 2, 0);
  if (k->name[0] == 'I') return 0;
  if ((FX_IS("open") || FX_IS("new")) && argc >= 1 && argc <= 4) {
    sp_File *f = fx_file_open(argc, argv);
    if (!f) return 0;
    /* File.new takes no block, as CRuby only warns about one */
    *out = blk && FX_IS("open") ? fx_file_with(f, blk) : sp_box_obj(f, SP_BUILTIN_IO);
    return 1;
  }
  if (FX_IS("foreach") && blk) return fx_file_foreach(argc, argv, blk, out);
  if (blk) return 0;
  return fx_file_fn(name, argc, argv, out);
}

/* respond_to? on File and Dir: the methods above. */
static int fx_file_responds(sp_RbVal r, const char *name) {
  static const char *const names[] = { "open", "new", "foreach", "readlines", "join", "delete", "unlink",
                                       "write", "binwrite", "read", "binread",
                                       "exist?", "directory?", "file?", "symlink?", "chardev?", "blockdev?", "pipe?",
                                       "socket?", "size", "size?", "zero?", "empty?", "basename", "dirname", "split",
                                       "extname", "readable?", "writable?", "executable?", "mtime", "atime",
                                       "ctime", "path", "stat", "lstat", "expand_path", "absolute_path",
                                       "absolute_path?", "pipe", "select", "copy_stream", "owned?", "grpowned?", "setuid?",
                                       "setgid?", "sticky?", "world_readable?", "world_writable?", "readable_real?",
                                       "writable_real?", "executable_real?", NULL };
  FxClass *k = fx_class_value(r);
  if (!k || k->cls_id >= 0) return 0;
  const char *const *list = !strcmp(k->name, "File") ? names : !strcmp(k->name, "Dir") ? fx_dir_names : NULL;
  for (int i = 0; list && list[i]; i++)
    if (FX_IS(list[i])) return 1;
  return 0;
}
