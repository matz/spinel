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

/* Process.spawn's in/out/err slots, pushed onto _t<topts> in order. The
   runtime finds each slot's value under its own key or a group key such as
   [:out, :err]; a later slot of a group reuses the descriptor its first slot
   resolved, so a grouped filename is opened once and the slots share one
   file offset. */
static void emit_spawn_fd_options(Compiler *c, Buf *b, int tkv, int tfd, int tth, int topts, int town) {
  for (int i = 0; i < 3; i++) {
    buf_printf(b,
      "{ sp_RbVal _t%d; sp_bool _t%d; int _prior; "
      "_t%d = sp_process_redirect_value(_t%d, %d, &_t%d, &_prior); "
      "if (_t%d) { if (_prior >= 0) sp_PolyArray_push(_t%d, _t%d->data[_prior]);\nelse { "
      "  sp_RbVal _v = _t%d; "
      "  if (_v.tag == SP_TAG_NIL) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(-1)); "
      "  }\nelse if (_v.tag == SP_TAG_BOOL && !_v.v.i) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(-1)); "
      "  }\nelse if (_v.tag == SP_TAG_INT) { "
      "    sp_PolyArray_push(_t%d, _v); "
      "  }\nelse if (_v.tag == SP_TAG_OBJ && _v.cls_id == SP_BUILTIN_IO && _v.v.p) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(sp_File_fileno((sp_File*)_v.v.p))); "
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
      "          sp_PolyArray_push(_t%d, sp_box_int(1)); "
      "        }\nelse if (_fdv.v.i == sp_sym_intern(\"err\")) { "
      "          sp_PolyArray_push(_t%d, sp_box_int(2)); "
      "        }\nelse { "
      "          sp_process_spawn_fail(_t%d, \"ArgumentError\", \"bad redirect value\"); "
      "        } "
      "      }\nelse if (_fdv.tag == SP_TAG_INT) { "
      "        sp_PolyArray_push(_t%d, sp_box_int((int)_fdv.v.i)); "
      "      }\nelse { "
      "        sp_process_spawn_fail(_t%d, \"ArgumentError\", \"bad redirect value\"); "
      "      } "
      "    }\nelse { "
      "      sp_process_spawn_fail(_t%d, \"ArgumentError\", \"bad child-array shape\"); "
      "    } "
      "  }\nelse if (_v.tag == SP_TAG_SYM && _v.v.i == sp_sym_intern(\"close\")) { "
      "    sp_PolyArray_push(_t%d, sp_box_int(-2)); "   /* :close: the child's descriptor is closed (SP_SPAWN_FD_CLOSE) */
      "  }\nelse { "
      "    sp_process_fd_range_box(_v); "   /* (a Bignum, past a C int: RangeError, where sp_int is 32 bits too) */
      "    sp_process_spawn_fail(_t%d, \"ArgumentError\", \"bad redirect type\"); "
      "  } "
      "}}\nelse { sp_PolyArray_push(_t%d, sp_box_int(-1)); } }",
      tkv, tfd, tkv, tth, i, tfd,
      tfd, topts, topts, tkv,
      topts,
      topts,
      topts,
      topts,
      topts, i, town,
      topts, i, town,
      topts,
      topts,
      town,
      topts,
      town,
      town,
      topts,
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
                                 boxed ? "sp_RbVal" : "const char *",
                                 boxed ? "SP_GC_ROOT_RBVAL" : "SP_GC_ROOT_STR",
                                 boxed ? emit_boxed : emit_path_expr, NULL, b);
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
  int many = ty_is_array(repr_of(c, pattern).as_ty) || nt_kind(nt, pattern) == NK_ArrayNode ||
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
  int first = emit_rooted_arg_list(c, nodes, n, "sp_RbVal", "SP_GC_ROOT_RBVAL", emit_boxed, NULL, b);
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
  int first = emit_rooted_arg_list(c, argv, 2, "const char *", "SP_GC_ROOT_STR", emit_path_expr, NULL, b);
  buf_printf(b, "sp_file_realdirpath(sp_file_join((const char *[]){_t%d, _t%d}, 2)); })",
             first + 1, first);
}

/* DOTMATCH applies to each pattern when the argument is an Array. */
static void emit_dir_glob_dot(Compiler *c, int pattern, Buf *b) {
  if (nt_kind(c->nt, pattern) == NK_ArrayNode || ty_is_array(repr_of(c, pattern).as_ty)) {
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
        !sp_streq(nt_str(nt, par, "name"), "Encoding")) return KWH_ENC_NONE;
    if (sp_streq(cn, "UTF_8")) return KWH_ENC_UTF8;
    if (sp_streq(cn, "BINARY") || sp_streq(cn, "ASCII_8BIT"))
      return KWH_ENC_BINARY;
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
  if (yield_site_type(c, n) == TY_POLY) { buf_puts(b, "sp_poly_arg_perm("); emit_expr(c, n, b); buf_puts(b, ")"); }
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

int emit_call_file_dir_time_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  int rcore = const_recv_core_class(c, recv);
  /* File class methods -> runtime helpers (the runtime has long carried
     these; only the dispatch was missing). FileTest shares File's predicate
     surface (#2819). */
  if (rcore == CORE_FILE || rcore == CORE_FILETEST) {
    if ((sp_streq(name, "basename") || sp_streq(name, "dirname") || sp_streq(name, "extname")) && argc == 1) {
      /* the path argument must reach sp_file_* as a const char*; emit_path_expr
         coerces a poly / nullable-string path so it does not pass an sp_RbVal
         into the char* slot (a C type error) (#3262), and asks a user object
         for its #to_path */
      buf_printf(b, "sp_file_%s(", name); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "basename") && argc == 2) {
      buf_puts(b, "sp_file_basename2("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
      emit_str_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
    }
    int read_bin = 0, read_utf8 = 0;
    if (sp_streq(name, "read") && argc >= 2 &&
        nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode) {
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
    if ((sp_streq(name, "read") || sp_streq(name, "binread")) && argc == 1) {
      /* binread answers BYTES (CRuby names them ASCII-8BIT); read answers text */
      int bin_r = sp_streq(name, "binread") || read_bin;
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
    if ((sp_streq(name, "read") || sp_streq(name, "binread")) && (argc == 2 || argc == 3)) {
      int bin_r = sp_streq(name, "binread") || read_bin;
      int tp = ++g_tmp, tl = ++g_tmp, to = ++g_tmp, tr = ++g_tmp;
      if (bin_r) buf_puts(b, "sp_str_as_binary(");
      buf_printf(b, "({ const char *_t%d = ", tp); emit_path_expr(c, argv[0], b);
      /* a length of a kind no Integer converts from (a String buffer handed
         to IO.read, as an `io.read(n, buf)` on a receiver that may be the
         class IO compiles) raises as the Integer slot does, where CRuby
         converts it: after the offset and after the file is opened */
      TyKind lt = repr_of(c, argv[1]).as_ty;
      const char *lbad = conv_wrong_cls_name(lt);
      if (lt == TY_BOOL || (lbad && !ty_is_numeric(lt))) {
        /* read converts and checks the offset, then opens; binread opens,
           then converts the offset and seeks to it (EINVAL for a negative
           one); both convert the length last */
        int bin_m = sp_streq(name, "binread");
        buf_printf(b, "; SP_GC_ROOT_STR(_t%d); ", tp);
        if (bin_m) buf_printf(b, "sp_file_read_open_check(_t%d); ", tp);
        if (argc == 3) {
          buf_printf(b, "sp_int _t%d = ", to);
          TyKind ot = repr_of(c, argv[2]).as_ty;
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
      if (lt == TY_POLY) {
        /* a boxed length: nil reads the rest, an Integer is the length, and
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
      if (argc == 3) {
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
    /* the stat/predicate family (#2775) */
    if (sp_streq(name, "ftype") && argc == 1) {
      buf_puts(b, "sp_file_ftype("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "writable?") && argc == 1) {
      buf_puts(b, "sp_file_writable("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "executable?") && argc == 1) {
      buf_puts(b, "sp_file_executable("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "size?") && argc == 1) {
      buf_puts(b, "sp_file_size_q("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "pipe?") && argc == 1) {
      /* an IO value is tested by its descriptor, as CRuby's rb_stat does once
         #to_io has given it one (an object with #to_io is not converted here) */
      TyKind pt = repr_of(c, argv[0]).as_ty;
      if (pt == TY_IO) {
        buf_puts(b, "sp_file_pipe_io("); emit_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
      }
      if (pt == TY_POLY || yield_site_type(c, argv[0]) == TY_POLY) {
        int tv = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, argv[0], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO"
                      " ? sp_file_pipe_io((sp_File *)_t%d.v.p) : sp_file_pipe(sp_poly_arg_path(_t%d)); })",
                   tv, tv, tv, tv, tv);
        return 1;
      }
      buf_puts(b, "sp_file_pipe("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "identical?") && argc == 2) {
      buf_puts(b, "sp_file_identical("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
      emit_path_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
    }
    if ((sp_streq(name, "atime") || sp_streq(name, "ctime") || sp_streq(name, "birthtime")) && argc == 1) {
      buf_printf(b, "sp_file_%s(", name); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "realpath") && argc == 1) {
      buf_puts(b, "sp_file_realpath("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "realdirpath") && (argc == 1 || argc == 2)) {
      if (argc == 2) emit_file_realdirpath2(c, argv, b);
      else {
        buf_puts(b, "sp_file_realdirpath("); emit_path_expr(c, argv[0], b); buf_puts(b, ")");
      }
      return 1;
    }

    if (sp_streq(name, "stat") && argc == 1) {
      buf_puts(b, "sp_file_stat_handle("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "lstat") && argc == 1) {
      buf_puts(b, "sp_file_lstat_handle("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    /* the path-manipulation family (#2774, #2787) */
    if (sp_streq(name, "split") && argc == 1) {
      buf_puts(b, "sp_file_split("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "path") && argc == 1) {
      /* the identity is only for path-like values: File.path(nil) raises */
      emit_path_expr(c, argv[0], b); return 1;
    }
    if ((sp_streq(name, "absolute_path") || sp_streq(name, "expand_path")) && (argc == 1 || argc == 2)) {
      buf_puts(b, "sp_file_expand_path("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
      if (argc == 2) emit_path_expr(c, argv[1], b); else buf_puts(b, "(const char *)0");
      buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "absolute_path?") && argc == 1) {  /* (#2988) */
      buf_puts(b, "sp_file_absolute_path_p("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "chown") && argc == 3) {  /* File.chown(uid, gid, path); nil id -> -1 (#2987) */
      buf_puts(b, "sp_file_chown("); emit_path_expr(c, argv[2], b); buf_puts(b, ", ");
      for (int ci = 0; ci < 2; ci++) {
        if (ci) buf_puts(b, ", ");
        emit_chown_id(c, argv[ci], b);
      }
      buf_puts(b, ")"); return 1;
    }
    if ((sp_streq(name, "fnmatch") || sp_streq(name, "fnmatch?")) && argc >= 2) {
      buf_puts(b, "sp_file_fnmatch("); emit_str_expr(c, argv[0], b); buf_puts(b, ", ");
      emit_path_expr(c, argv[1], b); buf_puts(b, ", ");
      if (argc >= 3) emit_int_expr(c, argv[2], b); else buf_puts(b, "0");
      buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "dirname") && argc == 2) {
      /* File.dirname(path, level): apply dirname `level` times (#2787) */
      int td = ++g_tmp, ti2 = ++g_tmp;
      buf_printf(b, "({ const char *_t%d = ", td); emit_path_expr(c, argv[0], b);
      buf_printf(b, "; sp_int _tl%d = ", td); emit_int_expr(c, argv[1], b);
      buf_printf(b, "; for (sp_int _t%d = 0; _t%d < _tl%d; _t%d++) _t%d = sp_file_dirname(_t%d); _t%d; })",
                 ti2, ti2, td, ti2, td, td, td);
      return 1;
    }
    /* chmod / truncate (#2778) */
    if (sp_streq(name, "chmod") && argc == 2) {
      buf_puts(b, "sp_file_chmod("); emit_int_expr(c, argv[0], b); buf_puts(b, ", ");
      emit_path_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "truncate") && argc == 2) {
      buf_puts(b, "sp_file_truncate("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
      emit_int_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
    }
    /* File.write(path, str, [offset,] mode: "a", perm: 0o600, encoding: "UTF-8")
       (#2782). An encoding the text already has (UTF-8, or BINARY, which
       writes the same bytes) changes nothing, so the options hash is only
       mode and perm. */
    if ((sp_streq(name, "write") || sp_streq(name, "binwrite")) && (argc == 3 || argc == 4) &&
        nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode) {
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
      int nil_off = argc == 4 && repr_of(c, argv[2]).as_ty == TY_NIL;
      if (argc == 4 && !nil_off) {
        if (mv >= 0 || pv >= 0)
          unsupported_feature(c, id, "File.write with an offset and mode: or perm: is not supported");
        buf_puts(b, "sp_file_write_at("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        emit_to_s_expr(c, argv[1], b); buf_puts(b, ", ");
        emit_int_expr(c, argv[2], b); buf_puts(b, ")");
        return 1;
      }
      if (nil_off) { buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[2], b); buf_puts(b, "); "); }
      if (pv >= 0) {
        buf_puts(b, "sp_file_write_perm("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        emit_to_s_expr(c, argv[1], b); buf_puts(b, ", ");
        if (mv >= 0) emit_str_expr(c, mv, b); else buf_puts(b, "\"w\"");
        buf_puts(b, ", ");
        if (repr_of(c, pv).as_ty == TY_NIL) { buf_puts(b, "({ (void)("); emit_expr_for_effect(c, pv, b); buf_puts(b, "); sp_oint_nil(); })"); }
        else if (yield_site_type(c, pv) == TY_POLY) { buf_puts(b, "sp_poly_arg_perm("); emit_expr(c, pv, b); buf_puts(b, ")"); }
        else emit_oint_expr(c, pv, TY_INT, b);
        buf_puts(b, ")");
      } else if (mv >= 0) {
        buf_puts(b, "sp_file_write_mode("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        emit_to_s_expr(c, argv[1], b); buf_puts(b, ", ");
        emit_str_expr(c, mv, b); buf_puts(b, ")");
      } else {
        buf_puts(b, "sp_file_write("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        emit_to_s_expr(c, argv[1], b); buf_puts(b, ")");
      }
      if (nil_off) buf_puts(b, "; })");
      return 1;
    }
    if ((sp_streq(name, "write") || sp_streq(name, "binwrite")) && argc == 3) {
      if (repr_of(c, argv[2]).as_ty == TY_NIL) {
        /* a nil OFFSET is "no offset" -- a plain truncating write, not a
           write at position 0 (which would keep the file's tail) */
        buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[2], b);
        buf_puts(b, "); sp_file_write("); emit_path_expr(c, argv[0], b);
        buf_puts(b, ", "); emit_to_s_expr(c, argv[1], b); buf_puts(b, "); })");
        return 1;
      }
      else {
        buf_puts(b, "sp_file_write_at("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        emit_to_s_expr(c, argv[1], b); buf_puts(b, ", ");
        emit_int_expr(c, argv[2], b); buf_puts(b, ")");
        return 1;
      }
    }
    if ((sp_streq(name, "write") || sp_streq(name, "binwrite")) && argc == 2) {
      /* the runtime answers the byte count it wrote */
      buf_puts(b, "sp_file_write("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
      emit_to_s_expr(c, argv[1], b); buf_puts(b, ")");
      return 1;
    }
    /* File.exists? was removed in Ruby 4.0: NoMethodError at the call (#2780) */
    if (sp_streq(name, "exists?") && argc == 1) {
      buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[0], b);
      buf_puts(b, "); sp_raise_cls(\"NoMethodError\", \"undefined method 'exists?' for class File\"); (sp_bool)0; })");
      return 1;
    }
    if (sp_streq(name, "exist?") && argc == 1) {
      buf_puts(b, "sp_file_exist("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "readable?") && argc == 1) {
      buf_puts(b, "sp_file_readable("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if ((sp_streq(name, "readable_real?") || sp_streq(name, "writable_real?") ||
         sp_streq(name, "executable_real?")) && argc == 1) {
      buf_printf(b, "sp_file_%.*s_real(", (int)(strlen(name) - 6), name);
      emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "directory?") && argc == 1) {
      buf_puts(b, "sp_file_directory("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    /* zero-length non-directory, not the directory test it aliased to (#2783) */
    if ((sp_streq(name, "zero?") || sp_streq(name, "empty?")) && argc == 1) {
      buf_puts(b, "sp_file_zero("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "symlink?") && argc == 1) {
      buf_puts(b, "sp_file_symlink("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    /* POSIX ownership / type predicates and helpers (#3005) */
    {
      static const struct { const char *m; const char *fn; } fpred[] = {
        {"owned?", "sp_file_owned"}, {"grpowned?", "sp_file_grpowned"},
        {"setuid?", "sp_file_setuid"}, {"setgid?", "sp_file_setgid"},
        {"sticky?", "sp_file_sticky"}, {"socket?", "sp_file_socket"},
        {"blockdev?", "sp_file_blockdev"}, {"chardev?", "sp_file_chardev"},
        {"world_readable?", "sp_file_world_readable"},
        {"world_writable?", "sp_file_world_writable"},
      };
      for (size_t fi = 0; fi < sizeof(fpred)/sizeof(fpred[0]); fi++) {
        if (sp_streq(name, fpred[fi].m) && argc == 1) {
          buf_printf(b, "%s(", fpred[fi].fn); emit_path_expr(c, argv[0], b); buf_puts(b, ")");
          return 1;
        }
      }
    }
    if ((sp_streq(name, "symlink") || sp_streq(name, "link")) && argc == 2) {
      buf_printf(b, "sp_file_do_%s(", name); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
      emit_path_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "readlink") && argc == 1) {
      buf_puts(b, "sp_file_readlink("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "mkfifo") && (argc == 1 || argc == 2)) {
      buf_puts(b, "sp_file_mkfifo("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
      if (argc == 2) emit_int_expr(c, argv[1], b); else buf_puts(b, "0666");
      buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "umask") && (argc == 0 || argc == 1)) {
      buf_puts(b, "sp_file_umask(");
      if (argc == 1) { emit_int_expr(c, argv[0], b); buf_puts(b, ", 1)"); }
      else buf_puts(b, "0, 0)");
      return 1;
    }
    if ((sp_streq(name, "utime") || sp_streq(name, "lutime")) && argc >= 3) {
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
        buf_printf(b, "sp_file_%sutime_ns(%s, %s, %s, %s, ", sp_streq(name, "lutime") ? "l" : "",
                   uas, uan, ums, umn);
        emit_path_expr(c, argv[k], b); buf_puts(b, "); ");
      }
      buf_printf(b, "(sp_int)%d; })", argc - 2); return 1;
    }
    if (sp_streq(name, "file?") && argc == 1) {
      /* the path is named once: a #to_path behind it runs once */
      int tfp = ++g_tmp;
      buf_printf(b, "({ const char *_t%d = ", tfp); emit_path_expr(c, argv[0], b);
      buf_printf(b, "; !sp_file_directory(_t%d) && sp_file_exist(_t%d); })", tfp, tfp); return 1;
    }
    if ((sp_streq(name, "delete") || sp_streq(name, "unlink")) &&
        (argc >= 1 || rcore == CORE_FILE)) {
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
    if (sp_streq(name, "rename") && argc == 2) {
      buf_puts(b, "({ sp_file_rename("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
      emit_path_expr(c, argv[1], b); buf_puts(b, "); (sp_int)0; })"); return 1;
    }
    if (sp_streq(name, "mtime") && argc == 1) {
      buf_puts(b, "sp_file_mtime("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "size") && argc == 1) {
      buf_puts(b, "sp_file_size("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "join")) {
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

    if (sp_streq(name, "readlines") && argc >= 1) {
      /* File.readlines(path[, sep][, chomp: true]) (#2820) */
      int csep = -1;
      Buf chomp; memset(&chomp, 0, sizeof chomp);
      for (int ki = 1; ki < argc; ki++) {
        NodeKind kk = nt_kind(nt, argv[ki]);
        if (kk == NK_KeywordHashNode) {
          int cv = struct_kwarg_value(c, argv[ki], "chomp");
          emit_kw_flag(c, cv, &chomp);
        }
        else csep = argv[ki];
      }
      /* a flag decided at run time takes the separator form, which carries it */
      if (csep >= 0 || (chomp.p && !sp_streq(chomp.p, "0") && !sp_streq(chomp.p, "1"))) {
        buf_puts(b, "sp_file_readlines_sep(");
        emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        if (csep >= 0) emit_str_expr(c, csep, b); else buf_puts(b, g_writes_rs ? "sp_rs_default()" : "\"\\n\"");
        buf_printf(b, ", %s)", chomp.p ? chomp.p : "0");
        free(chomp.p); return 1;
      }
      if (chomp.p && sp_streq(chomp.p, "1")) buf_puts(b, "sp_file_readlines_chomp(");
      else buf_puts(b, "sp_file_readlines(");
      free(chomp.p);
      emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    /* File.open(path, mode) / File.new(path, mode) without block -> TY_IO
       handle. The mode may be a string, an integer flag word (#2788), or a
       trailing `mode:` keyword (#2789). */
    if (is_open_constructor(name)) {
      int block = nt_ref(nt, id, "block");
      int kw_mode = -1;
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
                    (repr_of(c, mnode).as_ty == TY_INT ||
                     obj_conv_method(c, mnode, repr_of(c, mnode).as_ty, "to_int", TY_INT, NULL) >= 0);
      int perm = -1;
      if (nt_argv_kwh(nt, argv, argc) >= 0)
        perm = struct_kwarg_value(c, argv[argc - 1], "perm");
      if (perm < 0 && kw_mode < 0 && argc >= 3 &&
          nt_kind(nt, argv[2]) != NK_KeywordHashNode)
        perm = argv[2];
      /* a nil perm is CRuby's default; the runtime reads a nil sp_oint as 0666 */
      if (perm >= 0 && repr_of(c, perm).as_ty == TY_NIL) perm = -1;
      fo.perm = perm;
      /* A mode the analysis cannot classify (a boxed read, a computed flags
         word in a poly slot) is decided at run time rather than assumed to be
         a mode string -- assumed, `File.open(path, h[:mode])` reached
         sp_poly_arg_str_chk and raised "no implicit conversion of Integer
         into String" for the flag word CRuby accepts (#4596). */
      fo.poly_mode = mnode >= 0 && !fo.int_mode && repr_of(c, mnode).kind == RK_BOXED;
      if (block < 0) {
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
      int wrap = ie_body_has_break_next(c, bbody);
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
        g_ie_next_var = g_loop_break_var = scalar ? result : NULL;
        g_ie_res_poly = rr.kind == RK_BOXED; g_ie_next_ty = res; g_ie_next_oint = 0;
        g_brk_ser_var = NULL;
        sv_pre = cg_pre_enter(b, 0);
        buf_puts(b, "do { ");
      }
      for (int k = 0; k < bn - 1; k++) emit_stmt(c, bb[k], b, 0);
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
          else emit_expr(c, bb[bn-1], &fval);
          cg_pre_leave(sv_fp);
          buf_drain_to(&fpre, b);
          if (!wrap) emit_ctype(c, res, b);
          buf_printf(b, " _t%d = ", rv);
          buf_puts(b, fval.p ? fval.p : "0");
          buf_puts(b, "; ");
          free(fval.p);
        }
        else {
          emit_stmt(c, bb[bn-1], b, 0);
          if (scalar && !wrap) {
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
  /* Path arguments throughout the File / Dir / IO surface go through
     emit_path_expr rather than emit_expr: they land in `const char *` slots,
     and a String reached through a poly binding -- a widened String ivar, an
     untyped accessor, an element read -- would otherwise be handed over as a
     raw sp_RbVal (#3256, #3330, #3385 are three sightings of the same shape),
     and a user object is asked for its #to_path. The emitter is the identity
     for a value already typed String, so it costs nothing where inference
     succeeded. */
  if (rcore == CORE_DIR) {
    if (sp_streq(name, "for_fd") && argc == 1) {
      buf_puts(b, "sp_Dir_for_fd("); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "fchdir") && argc == 1) {
      buf_puts(b, "sp_Dir_fchdir("); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    /* Dir.new / Dir.open -> a directory handle; the block form closes on
       exit and returns the block's value (#2821) */
    if ((is_open_constructor(name)) && argc >= 1) {
      int dblk = nt_ref(nt, id, "block");
      if (dblk < 0) {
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
      for (int k = 0; k < dbn - 1; k++) emit_stmt(c, dbb[k], b, 0);
      if (dbn > 0 && dscalar) {
        emit_ctype(c, dres, b); buf_printf(b, " _t%d = ", tdv);
        if (dresr.kind == RK_BOXED && repr_of(c, dbb[dbn - 1]).kind != RK_BOXED) emit_boxed(c, dbb[dbn - 1], b);
        else emit_expr(c, dbb[dbn - 1], b);
        buf_puts(b, "; ");
      }
      else if (dbn > 0) emit_stmt(c, dbb[dbn - 1], b, 0);
      buf_printf(b, "sp_Dir_close(_t%d); ", td);
      if (dscalar && dbn > 0) buf_printf(b, "_t%d; })", tdv);
      else buf_puts(b, "0; })");
      return 1;
    }
    if (sp_streq(name, "pwd") && argc == 0) { buf_puts(b, "sp_dir_pwd()"); return 1; }
    if (sp_streq(name, "home") && argc == 0) { buf_puts(b, "sp_dir_home()"); return 1; }
    if (sp_streq(name, "empty?") && argc == 1) {
      buf_puts(b, "sp_dir_empty("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "home") && argc == 1) {
      buf_puts(b, "sp_dir_home_user("); emit_str_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "glob") && argc == 2 &&
        nt_kind(nt, argv[1]) == NK_ConstantPathNode &&
        nt_str(nt, argv[1], "name") && sp_streq(nt_str(nt, argv[1], "name"), "FNM_DOTMATCH")) {
      emit_dir_glob_dot(c, argv[0], b); return 1;
    }
    /* Dir.glob(pattern, base: dir): a lone base: keyword; nil is the current directory */
    if (sp_streq(name, "glob") && argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode &&
        !ty_is_array(repr_of(c, argv[0]).as_ty) && nt_kind(nt, argv[0]) != NK_ArrayNode &&
        repr_of(c, argv[0]).kind != RK_BOXED) {
      int en = 0; (void)nt_arr(nt, argv[1], "elements", &en);
      int bv = kwh_lookup(nt, argv[1], "base");
      if (en == 1 && bv >= 0) {
        buf_puts(b, "sp_dir_glob_base("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
        if (repr_of(c, bv).as_ty != TY_NIL) emit_path_expr(c, bv, b);
        else if (subtree_is_pure_read(c, bv)) buf_puts(b, "NULL");
        else { buf_puts(b, "({ (void)("); emit_expr_for_effect(c, bv, b); buf_puts(b, "); NULL; })"); }
        buf_puts(b, ")"); return 1;
      }
    }
    /* Dir.glob(pattern, base:, sort:, flags:) */
    if (sp_streq(name, "glob") && argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode &&
        emit_dir_glob_options(c, argv[0], argv[1], -1, b)) return 1;
    /* Dir.glob(pattern, flags, base:, sort:): the positional flags beside the keywords */
    if (sp_streq(name, "glob") && argc == 3 && nt_kind(nt, argv[2]) == NK_KeywordHashNode &&
        nt_kind(nt, argv[1]) != NK_KeywordHashNode &&
        !nt_pass_flag(nt, id, NT_PF_DIR_AREF) &&
        emit_dir_glob_options(c, argv[0], argv[2], argv[1], b)) return 1;
    /* Dir.glob(pattern, flags): a positional flag word with no keyword, which
       sp_dir_glob_keywords reads as flags: does, over a pattern or an Array
       of them. Dir[] (NT_PF_DIR_AREF) keeps its multiple-pattern route. */
    if (sp_streq(name, "glob") && argc == 2 && nt_kind(nt, argv[1]) != NK_KeywordHashNode &&
        nt_kind(nt, argv[1]) != NK_SplatNode && nt_kind(nt, argv[0]) != NK_SplatNode &&
        !nt_pass_flag(nt, id, NT_PF_DIR_AREF)) {
      buf_puts(b, "({ ");
      int first = emit_rooted_arg_list(c, argv, 2, "sp_RbVal", "SP_GC_ROOT_RBVAL", emit_boxed, NULL, b);
      buf_printf(b, "sp_dir_glob_keywords(_t%d, sp_box_nil(), _t%d, 1, sp_box_nil(), 0); })", first, first + 1);
      return 1;
    }
    /* Dir[*pats] / Dir.glob(*pats), and Dir[a, b]: every pattern a splat
       holds or an argument names, gathered into one list for the union.
       Dir[a, b, base:, sort:] (NT_PF_DIR_AREF) hands the list and its
       keywords to sp_dir_glob_keywords, the keyword values evaluated after
       the patterns, in source order. */
    if (sp_streq(name, "glob") && argc >= 1 &&
        (argc > 1 || nt_kind(nt, argv[0]) == NK_SplatNode)) {
      int pats = 1, kwh = -1, npat = argc;
      if (argc > 1 && nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode && nt_pass_flag(nt, id, NT_PF_DIR_AREF)) {
        kwh = argv[argc - 1]; npat = argc - 1;
      }
      for (int ai = 0; ai < npat; ai++) {
        if (nt_kind(nt, argv[ai]) == NK_KeywordHashNode || repr_of(c, argv[ai]).as_ty == TY_INT ||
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
        buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", tl, tl);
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
            buf_printf(b, " sp_RbVal _t%d = ", kt[k]); emit_boxed(c, kvals[k], b);
            buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);", kt[k]);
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
    if (sp_streq(name, "glob") && argc == 1 && ty_is_array(repr_of(c, argv[0]).as_ty)) {
      buf_puts(b, "sp_dir_glob_multi("); emit_boxed(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "glob") && argc == 1) {
      buf_puts(b, "sp_dir_glob("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    /* Blockless foreach and each_child retain their arguments for a lazy
       generator run; each_child's leaves out "." and "..". */
    int children = sp_streq(name, "each_child");
    if (is_dir_blockless_iter(name) && nt_ref(nt, id, "block") < 0) {
      /* a splat's length is only known when it runs: refused, not guessed */
      if (nt_argv_has_splat(nt, argv, argc)) {
        unsupported_feature(c, id, children ? "Dir.each_child with a splatted argument and no block"
                                             : "Dir.foreach with a splatted argument and no block");
        buf_puts(b, "NULL");
        return 1;
      }
      int ev = -1;
      if (argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode) {
        int en = 0; (void)nt_arr(nt, argv[1], "elements", &en);
        if (en == 1) ev = kwh_lookup(nt, argv[1], "encoding");
      }
      if (argc == 1 || (argc == 2 && ev >= 0)) {
        int tp = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = ", tp); emit_boxed(c, argv[0], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_dir_foreach_enum(_t%d, ", tp, tp);
        if (ev >= 0) emit_boxed(c, ev, b); else buf_puts(b, "sp_box_nil()");
        buf_printf(b, ", sp_poly_arg_path, %d); })", children); return 1;
      }
    }
    if ((is_directory_entries(name)) && argc == 1) {
      buf_printf(b, "sp_dir_%s(", name); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    /* Dir.entries / Dir.children(path, encoding: e), and the foreach /
       each_child forms desugared onto them: Find.find lists a directory so.
       The keyword was counted as a second argument, and the call fell through
       to the run-time NoMethodError. Only a lone encoding: is taken; another
       keyword keeps the old path. */
    if (is_directory_entries(name) && argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode) {
      int en = 0; (void)nt_arr(nt, argv[1], "elements", &en);
      int ev = kwh_lookup(nt, argv[1], "encoding");
      if (en == 1 && ev >= 0) {
        buf_puts(b, "sp_dir_entries_enc("); emit_path_expr(c, argv[0], b);
        buf_printf(b, ", %d, ", sp_streq(name, "children") ? 1 : 0);
        emit_boxed(c, ev, b); buf_puts(b, ")");
        return 1;
      }
    }
    if ((sp_streq(name, "mkdir") || sp_streq(name, "rmdir") || sp_streq(name, "chdir")) && argc >= 1) {
      if (sp_streq(name, "mkdir") && argc == 2) {
        /* Convert the permission mode before creating the directory. The
           conversion can run a #to_int that allocates, so the path is
           rooted across it. */
        int tp = ++g_tmp;
        buf_printf(b, "({ const char *_t%d = ", tp); emit_path_expr(c, argv[0], b);
        buf_printf(b, "; SP_GC_ROOT_STR(_t%d); sp_int _tm%d = ", tp, tp); emit_int_expr_conv(c, argv[1], b);
        buf_printf(b, "; sp_dir_mkdir_mode(_t%d, _tm%d); })", tp, tp);
        return 1;
      }
      /* the block form's switch and restore, spliced in by desugar_dir_surface,
         carry CRuby's label for that form (dir_chdir0, not chdir_path) */
      if (sp_streq(name, "chdir") && nt_str(c->nt, id, "chdir_label"))
        buf_puts(b, "sp_dir_chdir0(");
      else buf_printf(b, "sp_dir_%s(", name);
      emit_path_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
  }

  /* Time class constructors */
  if (rcore == CORE_TIME) {
    if ((sp_streq(name, "now") || sp_streq(name, "new")) && argc == 0) { buf_puts(b, "sp_time_now()"); return 1; }
    /* Time._load(str): the Time Marshal's 8 bytes hold (sp_time_mload) */
    if (sp_streq(name, "_load") && argc == 1 && repr_of(c, argv[0]).as_ty == TY_STRING) {
      buf_puts(b, "sp_time_mload("); emit_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    /* Time.now(in: zone): the current instant in the zone the keyword names,
       read as Time.at's `in:` is. With no arm here the call fell through to
       the run-time NoMethodError. */
    if (sp_streq(name, "now") && argc == 1 &&
        nt_kind(nt, argv[0]) == NK_KeywordHashNode &&
        struct_kwarg_value(c, argv[0], "in") >= 0) {
      int ts = ++g_tmp;
      buf_printf(b, "({ SP_TIME_TMP(_t%d) = sp_time_now();", ts);
      emit_time_in_zone(c, ts, struct_kwarg_value(c, argv[0], "in"), b);
      return 1;
    }
    /* Time.at(x, *rest) and any other spread: every argument into one list,
       which the runtime reads as Time.at's arguments, as for a lone splat */
    if (sp_streq(name, "at") && argc >= 2) {
      int any_splat = nt_argv_has_splat(nt, argv, argc);
      if (any_splat) {
        buf_puts(b, "({ ");
        int tf = emit_bm_flat_args(c, argv, argc, b);
        buf_printf(b, " sp_time_at_args(sp_box_poly_array(_t%d)); })", tf);
        return 1;
      }
    }
    /* Time.at(*args): the runtime reads the list as Time.at's arguments */
    if (sp_streq(name, "at") && argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode &&
        nt_ref(nt, argv[0], "expression") >= 0) {
      buf_puts(b, "sp_time_at_args(");
      emit_boxed(c, nt_ref(nt, argv[0], "expression"), b);
      buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "at") && argc == 1) {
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
      if (ar.kind == RK_BOXED) {
        buf_puts(b, "sp_time_at_poly("); emit_expr(c, argv[0], b);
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
      buf_printf(b, "sp_time_at_%s(", at == TY_FLOAT ? "float" : "int");
      emit_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    /* Time.at(sec, in: "+HH:MM"): the epoch instant carried with a fixed UTC
       offset (is_utc == 2), so #utc_offset returns it. (#2681) */
    /* Time.at(..., in: zone): build the time from the positional arguments,
       then re-read it in the zone the keyword names -- a name, an Integer
       offset or an offset string, whatever their types (#3696, #3698). */
    if (sp_streq(name, "at") && argc >= 2 &&
        nt_argv_kwh(nt, argv, argc) >= 0 &&
        struct_kwarg_value(c, argv[argc - 1], "in") >= 0) {
      int inv = struct_kwarg_value(c, argv[argc - 1], "in");
      int ts = ++g_tmp;
      Repr sr = repr_of(c, argv[0]);
      TyKind st = sr.as_ty;
      buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", ts);
      if (st == TY_TIME) emit_expr(c, argv[0], b);
      else if (st == TY_FLOAT) { buf_puts(b, "sp_time_at_float("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      else if (st == TY_RATIONAL) {
        int trq = ++g_tmp;
        buf_printf(b, "({ sp_Rational _t%d = ", trq); emit_expr(c, argv[0], b);
        buf_printf(b, "; sp_time_at_div(_t%d.num, _t%d.den); })", trq, trq);
      }
      else if (sr.kind == RK_BOXED || st == TY_UNKNOWN) {
        buf_puts(b, "sp_time_at_poly("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      }
      else { buf_puts(b, "sp_time_at_int("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); }
      buf_puts(b, ";");
      /* a second positional argument is microseconds */
      if (argc >= 3) {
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
    if (sp_streq(name, "at") && argc == 3 &&
        nt_kind(nt, argv[2]) == NK_SymbolNode) {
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
        TyKind st = repr_of(c, argv[0]).as_ty;
        int ts = ++g_tmp;
        buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", ts);
        if (st == TY_FLOAT) { buf_puts(b, "sp_time_at_float("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
        else { buf_puts(b, "sp_time_at_int("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); }
        buf_printf(b, "; _t%d = sp_time_add_nsec(_t%d, (int64_t)(", ts, ts);
        TyKind ut = repr_of(c, argv[1]).as_ty;
        if (ut == TY_FLOAT) { buf_puts(b, "("); emit_expr(c, argv[1], b); buf_printf(b, ") * %ld.0", mult); }
        else if (ut == TY_RATIONAL) { buf_puts(b, "sp_rational_to_f("); emit_expr(c, argv[1], b); buf_printf(b, ") * %ld.0", mult); }
        else { buf_puts(b, "((int64_t)("); emit_int_expr(c, argv[1], b); buf_printf(b, ")) * %ld", mult); }
        /* a whole unit or more carries into the seconds field (#3704) */
        buf_printf(b, ")); _t%d; })", ts);
        return 1;
      }
    }
    /* ...and a unit known only at run time (a Symbol read out of a value
       of more than one type): its scale is the run time's, which raises
       CRuby's ArgumentError for any other value. The three arguments run
       in order before it. */
    if (sp_streq(name, "at") && argc == 3 && nt_kind(nt, argv[2]) != NK_SymbolNode &&
        !nt_is_hash_kind(nt_kind(nt, argv[2])) && nt_argv_kwh(nt, argv, argc) < 0 &&
        !nt_argv_has_splat(nt, argv, argc)) {
      Repr sr = repr_of(c, argv[0]), ur = repr_of(c, argv[1]);
      int ts = ++g_tmp, tn = ++g_tmp, tm = ++g_tmp;
      int num_f = ur.as_ty == TY_FLOAT || ur.as_ty == TY_RATIONAL || ur.kind == RK_BOXED || ur.as_ty == TY_UNKNOWN;
      buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", ts);
      if (sr.as_ty == TY_FLOAT) { buf_puts(b, "sp_time_at_float("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      else if (sr.kind == RK_BOXED || sr.as_ty == TY_UNKNOWN) { buf_puts(b, "sp_time_at_float(sp_poly_to_f("); emit_boxed(c, argv[0], b); buf_puts(b, "))"); }
      else { buf_puts(b, "sp_time_at_int("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); }
      buf_printf(b, "; %s _t%d = ", num_f ? "double" : "int64_t", tn);
      if (ur.as_ty == TY_FLOAT && ur.kind != RK_BOXED) emit_expr(c, argv[1], b);
      else if (ur.as_ty == TY_RATIONAL && ur.kind != RK_BOXED) { buf_puts(b, "sp_rational_to_f("); emit_expr(c, argv[1], b); buf_puts(b, ")"); }
      else if (num_f) { buf_puts(b, "sp_poly_to_f("); emit_boxed(c, argv[1], b); buf_puts(b, ")"); }
      else { buf_puts(b, "(int64_t)("); emit_int_expr(c, argv[1], b); buf_puts(b, ")"); }
      buf_printf(b, "; int64_t _t%d = sp_time_unit_nsec(", tm);
      emit_boxed(c, argv[2], b);
      buf_printf(b, "); _t%d = sp_time_add_nsec(_t%d, (int64_t)(_t%d * %s_t%d)); _t%d; })",
                 ts, ts, tn, num_f ? "(double)" : "", tm, ts);
      return 1;
    }
    /* Time.at(sec, usec): the second positional argument is microseconds
       (no unit keyword). tv_nsec = usec * 1000. (#2646) */
    if (sp_streq(name, "at") && argc == 2 &&
        !(nt_is_hash_kind(nt_kind(nt, argv[1])))) {
      Repr st_repr = repr_of(c, argv[0]);
      TyKind st = st_repr.as_ty;
      int ts = ++g_tmp;
      buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", ts);
      if (st == TY_FLOAT) { buf_puts(b, "sp_time_at_float("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      else if (st_repr.kind == RK_BOXED || st == TY_UNKNOWN) { buf_puts(b, "sp_time_at_poly("); emit_boxed(c, argv[0], b); buf_puts(b, ")"); }
      else { buf_puts(b, "sp_time_at_int("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); }
      buf_printf(b, "; _t%d = sp_time_add_nsec(_t%d, (int64_t)(", ts, ts);
      TyKind ut = repr_of(c, argv[1]).as_ty;
      if (ut == TY_FLOAT) { emit_expr(c, argv[1], b); buf_puts(b, " * 1000.0"); }
      else if (ut == TY_RATIONAL) { buf_puts(b, "sp_rational_to_f("); emit_expr(c, argv[1], b); buf_puts(b, ") * 1000.0"); }
      else { buf_puts(b, "((int64_t)("); emit_int_expr(c, argv[1], b); buf_puts(b, ")) * 1000"); }
      /* a whole second or more carries into the seconds field (#3704) */
      buf_printf(b, ")); _t%d; })", ts);
      return 1;
    }
    if ((sp_streq(name, "local") || sp_streq(name, "mktime") ||
         sp_streq(name, "utc") || sp_streq(name, "gm") || sp_streq(name, "new")) && argc >= 1) {
      int is_utc = (sp_streq(name, "utc") || sp_streq(name, "gm"));
      if (emit_time_civil_ctor(c, id, is_utc, sp_streq(name, "new"), b)) return 1;
      unsupported(c, id, "Time constructor argument form");
      return 1;
    }
  }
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
  int dump = sp_streq(name, "dump");
  if (!dump && !sp_streq(name, "load") && !sp_streq(name, "restore")) return 0;
  NodeKind rk = nt_kind(nt, recv);
  if (nt_is_const_ref_kind(rk)) return 0;
  TyKind rt = repr_of(c, recv).as_ty;
  if ((rt != TY_POLY && rt != TY_CLASS) || nt_kind(nt, argv[0]) == NK_SplatNode) return 0;
  if (repr_of(c, id).kind != RK_BOXED || recv_user_defines(c, name)) return 0;
  int tr = ++g_tmp, ta = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _t%d = ", tr);
  emit_boxed(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", tr, ta);
  emit_boxed(c, argv[0], b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); "
                "sp_Class _c%d = _t%d.tag == SP_TAG_CLASS ? sp_unbox_class(_t%d) : (sp_Class){0, NULL}; "
                "if (!(_t%d.tag == SP_TAG_CLASS && _c%d.cls_id < 0 && _c%d.name && !strcmp(_c%d.name, \"Marshal\"))) "
                "sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); ",
             ta, tr, tr, tr, tr, tr, tr, tr, name, tr);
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
  return repr_of(c, arg).as_ty == TY_SYMBOL ? WCAT_SYM : WCAT_BOXED;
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
  return nt_kind(c->nt, node) == NK_NilNode || repr_of(c, node).as_ty == TY_POLY_ARRAY;
}
/* a timeout that is a number and never nil: one that can be nil goes
   through its box, where nil waits */
static int io_select_timeout_numeric(Compiler *c, int node) {
  Repr r = repr_of(c, node);
  if (r.big) return 1;
  if (r.may_nil) return 0;
  return ty_is_numeric(r.as_ty) || r.as_ty == TY_RATIONAL || r.as_ty == TY_UNKNOWN;
}
int emit_io_select(Compiler *c, int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  int direct = 1;
  for (int k = 0; k < 3 && k < argc; k++)
    if (!io_select_arg_direct(c, argv[k])) direct = 0;
  if (argc >= 4 && nt_kind(nt, argv[3]) != NK_NilNode && !io_select_timeout_numeric(c, argv[3])) direct = 0;
  if (direct) {
    buf_puts(b, "sp_io_select(");
    for (int k = 0; k < 3; k++) {
      if (k) buf_puts(b, ", ");
      if (k >= argc || nt_kind(nt, argv[k]) == NK_NilNode) buf_puts(b, "NULL");
      else emit_expr(c, argv[k], b);
    }
    buf_puts(b, ", ");
    if (argc >= 4 && nt_kind(nt, argv[3]) != NK_NilNode) emit_float_expr(c, argv[3], b);
    else buf_puts(b, "-1.0");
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
  buf_printf(b, "double _t%d = ", timeout);
  if (argc < 4) buf_puts(b, "-1.0");
  else if (io_select_timeout_numeric(c, argv[3])) emit_float_expr(c, argv[3], b);
  else if (repr_of(c, argv[3]).as_ty == TY_NIL) {
    buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[3], b); buf_puts(b, "), -1.0)");
  }
  else {
    int tv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv);
    emit_boxed(c, argv[3], b);
    buf_printf(b, "; _t%d.tag == SP_TAG_NIL ? -1.0 : sp_poly_time_interval(_t%d); })", tv, tv);
  }
  buf_puts(b, "; ");
  for (int k = 0; k < 3; k++) {
    arrays[k] = ++g_tmp;
    buf_printf(b, "sp_PolyArray *_t%d = _t%d.tag == SP_TAG_NIL ? NULL : "
                  "_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id) ? sp_poly_to_poly_array(_t%d) : "
                  "(sp_bm_arg_mismatch(_t%d, \"Array\"), (sp_PolyArray *)NULL); SP_GC_ROOT(_t%d); ",
               arrays[k], vals[k], vals[k], vals[k], vals[k], vals[k], arrays[k]);
  }
  buf_printf(b, "sp_io_select(_t%d, _t%d, _t%d, _t%d); })", arrays[0], arrays[1], arrays[2], timeout);
  return 1;
}

int emit_call_module_fn_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* StringIO is a native-bound package class; .open is Ruby in the package. */
  int rcore = const_recv_core_class(c, recv);

  /* Encoding.find(name) with a name known only at run time (a literal one is
     the constant it names, desugar_encoding_queries) */
  if (rcore == CORE_ENCODING && argc == 1 && sp_streq(name, "find")) {
    buf_puts(b, "sp_encoding_find("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
    return 1;
  }
  /* Encoding.default_external / default_internal in a program that assigns
     one (desugar_encoding_queries folds the others), and the assignments */
  if (rcore == CORE_ENCODING) {
    int ext = !strncmp(name, "default_external", 16), in = !strncmp(name, "default_internal", 16);
    if ((ext || in) && argc == 0 && !name[16]) {
      buf_printf(b, "sp_encoding_default_%s()", ext ? "external" : "internal");
      return 1;
    }
    if ((ext || in) && argc == 1 && sp_streq(name + 16, "=")) {
      buf_printf(b, "sp_encoding_set_default_%s(", ext ? "external" : "internal");
      emit_boxed(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
  }
  /* Encoding.compatible?(a, b): the encoding their concatenation would take,
     or nil (sp_encoding_compatible) */
  if (rcore == CORE_ENCODING && argc == 2 &&
      sp_streq(name, "compatible?") && !nt_argv_has_splat(nt, argv, argc)) {
    buf_puts(b, "sp_encoding_compatible("); emit_boxed(c, argv[0], b); buf_puts(b, ", "); emit_boxed(c, argv[1], b); buf_puts(b, ")");
    return 1;
  }
  if (rcore == CORE_ENCODING && argc == 0 && sp_streq(name, "list")) {
    buf_puts(b, "sp_encoding_list()");
    return 1;
  }
  if (recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode && argc == 0 &&
      (sp_streq(name, "name_list") || sp_streq(name, "aliases")) &&
      nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "Encoding")) {
    buf_puts(b, sp_streq(name, "aliases") ? "sp_encoding_aliases()" : "sp_encoding_name_list()");
    return 1;
  }

  /* GC module methods */
  if (rcore == CORE_GC) {
    if (sp_streq(name, "start") && argc == 0) { buf_puts(b, "(sp_gc_collect_request(), (sp_int)0)"); return 1; }
    /* GC.start(full_mark:, immediate_mark:, immediate_sweep:): one collector,
       one kind of collection -- the options are hints, their values
       evaluated for what they do */
    if (sp_streq(name, "start") && argc == 1 && nt_kind(nt, argv[0]) == NK_KeywordHashNode) {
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
    if (sp_streq(name, "compact") && argc == 0) { buf_puts(b, "(sp_gc_collect_request(), (sp_int)0)"); return 1; }
    if (sp_streq(name, "stat") && argc == 0) { buf_puts(b, "sp_gc_stat()"); return 1; }
    /* the time every collection so far took (sp_gc_stat_seconds), in
       nanoseconds as CRuby answers it */
    if (sp_streq(name, "total_time") && argc == 0) { buf_puts(b, "((sp_int)(sp_gc_stat_seconds * 1e9))"); return 1; }
    /* the collections so far, minor and full alike, as CRuby counts them
       (sp_gc_cycle, which GC.stat reports as "cycle") */
    if (sp_streq(name, "count") && argc == 0) { buf_puts(b, "((sp_int)sp_gc_cycle)"); return 1; }
    /* GC.stat(key): the one statistic, ArgumentError for a key not kept */
    if (sp_streq(name, "stat") && argc == 1 && nt_kind(nt, argv[0]) != NK_KeywordHashNode) {
      buf_puts(b, "sp_gc_stat_key("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
  }

  /* Fiber class methods: Fiber.yield(val) and Fiber.current */
  if (recv_is_const(c, nt, recv, "Fiber")) {
    if (sp_streq(name, "yield")) {
      /* Fiber.yield(a, b) hands the resumer [a, b] */
      emit_fiber_pass_call(c, "sp_Fiber_yield", NULL, argc, argv, b);
      return 1;
    }
    if (sp_streq(name, "current") && argc == 0) {
      buf_puts(b, "sp_fiber_current");
      return 1;
    }
    /* Fiber.blocking? is 1 in a blocking fiber, false otherwise (CRuby) */
    if (sp_streq(name, "blocking?") && argc == 0) {
      buf_puts(b, "(sp_Fiber_blocking_p(sp_fiber_current) ? sp_box_int(1) : sp_box_bool(0))");
      return 1;
    }
    if (sp_streq(name, "blocking") && argc == 0 && nt_ref(nt, id, "block") >= 0) {
      int cblk = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
      int bt = cblk >= 0 ? hoist_block_proc(c, cblk) : -1;
      if (bt < 0) unsupported(c, id, "Fiber.blocking block form");
      buf_printf(b, "sp_Fiber_blocking_proc(_t%d)", bt);
      return 1;
    }
    /* there is no fiber scheduler to set, so there is never one to answer */
    if ((sp_streq(name, "scheduler") || sp_streq(name, "current_scheduler")) && argc == 0) {
      buf_puts(b, "sp_box_nil()");
      return 1;
    }
  }

  /* Process module methods */
  if (rcore == CORE_PROCESS) {
    if (sp_streq(name, "__sp_fork_pid") && argc == 0) { buf_puts(b, "((sp_int)sp_kernel_fork_pid())"); return 1; }
    if (sp_streq(name, "__sp_fork_result") && argc == 2) {
      buf_puts(b, "sp_kernel_fork_result("); emit_boxed(c, argv[0], b);
      buf_puts(b, ", "); emit_expr(c, argv[1], b); buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "pid") && argc == 0) { buf_puts(b, "((sp_int)getpid())"); return 1; }
    if (sp_streq(name, "times") && argc == 0) { buf_puts(b, "sp_process_times()"); return 1; }
    if (sp_streq(name, "ppid") && argc == 0) { buf_puts(b, "sp_process_ppid()"); return 1; }
    /* real/effective user & group ids (#3043) */
    if (sp_streq(name, "uid") && argc == 0) { buf_puts(b, "((sp_int)getuid())"); return 1; }
    if (sp_streq(name, "gid") && argc == 0) { buf_puts(b, "((sp_int)getgid())"); return 1; }
    if (sp_streq(name, "euid") && argc == 0) { buf_puts(b, "((sp_int)geteuid())"); return 1; }
    if (sp_streq(name, "egid") && argc == 0) { buf_puts(b, "((sp_int)getegid())"); return 1; }
    if (sp_streq(name, "getpgrp") && argc == 0) { buf_puts(b, "((sp_int)getpgrp())"); return 1; }
    /* the process group calls and the title (lib/sp_cold.c) */
    if (sp_streq(name, "getpgid") && argc == 1) {
      buf_puts(b, "sp_process_getpgid("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "setpgid") && argc == 2) {
      buf_puts(b, "sp_process_setpgid("); emit_int_expr(c, argv[0], b); buf_puts(b, ", ");
      emit_int_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
    }
    if (sp_streq(name, "setsid") && argc == 0) { buf_puts(b, "sp_process_setsid()"); return 1; }
    if (sp_streq(name, "setproctitle") && argc == 1) {
      buf_puts(b, "sp_process_setproctitle(sp_poly_arg_str_handle("); emit_boxed(c, argv[0], b); buf_puts(b, "))"); return 1;
    }
    if (sp_streq(name, "argv0") && argc == 0) { buf_puts(b, "sp_process_argv0()"); return 1; }
    if (sp_streq(name, "getsid") && argc <= 1) {
      buf_puts(b, "((sp_int)getsid(");
      if (argc == 1) emit_int_expr(c, argv[0], b); else buf_puts(b, "0");
      buf_puts(b, "))"); return 1;
    }
    if ((sp_streq(name, "clock_gettime") || sp_streq(name, "clock_getres")) && argc >= 1) {
      /* honor the clock id, and the unit (default :float_second). An integer
         unit yields an Integer; the float units and the default yield a Float.
         clock_getres (#3045) differs only in the runtime call. */
      const char *unit = NULL;
      if (argc >= 2 && nt_kind(nt, argv[1]) == NK_SymbolNode)
        unit = nt_str(nt, argv[1], "value");
      /* a unit that is not a Symbol literal (a local, a keyword hash, a
         String) is judged at run time: the clock id runs first, then the
         unit; the result is boxed, an Integer or a Float by the unit */
      if (argc == 2 && !unit && nt_kind(nt, argv[1]) != NK_NilNode) {
        int t = ++g_tmp;
        buf_printf(b, "({ sp_int _clk%d = ", t);
        if (!emit_clock_id(c, argv[0], b)) emit_int_expr(c, argv[0], b);
        buf_printf(b, "; sp_RbVal _clu%d = ", t);
        emit_boxed(c, argv[1], b);
        buf_printf(b, "; sp_process_clock_dyn(_clk%d, _clu%d, %d); })", t, t,
                   sp_streq(name, "clock_getres") ? 1 : 0);
        return 1;
      }
      /* an unknown literal unit is CRuby's ArgumentError, not a silent
         float_second (#2727) */
      if (unit && !sp_streq(unit, "nanosecond") && !sp_streq(unit, "microsecond") &&
          !sp_streq(unit, "millisecond") && !sp_streq(unit, "second") &&
          !sp_streq(unit, "float_microsecond") && !sp_streq(unit, "float_millisecond") &&
          !sp_streq(unit, "float_second")) {
        buf_printf(b, "({ sp_raise_cls(\"ArgumentError\", (&(\"\\xff\" \"unexpected unit: %s\")[1])); 0.0; })", unit);
        return 1;
      }
      int div = !unit ? 0 : sp_streq(unit, "microsecond") ? 1000 : sp_streq(unit, "millisecond") ? 1000000 : sp_streq(unit, "second") ? 1000000000 : 0;
      int ns_per_unit = sp_streq(name, "clock_gettime") && div && div < 1000000000 ? div : 1;
      /* an integer unit on a 32-bit target: the 64-bit count is boxed, a
         Bignum past sp_int (epoch milliseconds are 41 bits) */
      int wide = sp_target_int_bits == 32 && unit && (div || sp_streq(unit, "nanosecond"));
      if (wide) buf_puts(b, "sp_box_i64(");
      buf_puts(b, div ? "({ int64_t _clock_ticks = " : "(");
      buf_puts(b, sp_streq(name, "clock_getres") ? "sp_process_clock_res_ns(" : "sp_process_clock_units(");
      if (!emit_clock_id(c, argv[0], b)) emit_int_expr(c, argv[0], b);
      if (sp_streq(name, "clock_gettime")) buf_printf(b, ", %d", ns_per_unit);
      buf_puts(b, ")");
      if (div) buf_printf(b, "; _clock_ticks / %d - (_clock_ticks %% %d < 0); })", div / ns_per_unit, div / ns_per_unit);
      else if (unit && sp_streq(unit, "nanosecond")) buf_puts(b, ")");
      else if (unit && sp_streq(unit, "float_microsecond")) buf_puts(b, " / 1e3)");
      else if (unit && sp_streq(unit, "float_millisecond")) buf_puts(b, " / 1e6)");
      else buf_puts(b, " / 1e9)");  /* float_second (default) */
      if (wide) buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "getpriority") && argc == 2) {  /* (#3046) */
      buf_puts(b, "sp_process_getpriority("); emit_int_expr(c, argv[0], b);
      buf_puts(b, ", "); emit_int_expr(c, argv[1], b); buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "groups") && argc == 0) {  /* (#3046) */
      buf_puts(b, "sp_process_groups()"); return 1;
    }
    if ((sp_streq(name, "getrlimit") && argc == 1) ||
        (sp_streq(name, "setrlimit") && (argc == 2 || argc == 3))) {
      if (nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK))
        unsupported(c, id, "Process.getrlimit or Process.setrlimit with a splat, keyword or block argument");
      buf_puts(b, "({ ");
      int first = emit_rooted_arg_list(c, argv, argc, "sp_RbVal", "SP_GC_ROOT_RBVAL", emit_boxed, NULL, b);
      if (argc == 1) buf_printf(b, "sp_process_getrlimit(_t%d); })", first);
      else buf_printf(b, "sp_process_setrlimit(_t%d, _t%d, _t%d); })", first, first + 1, first + argc - 1);
      return 1;
    }
    /* Process.daemon(nochdir = nil, noclose = nil): every argument is
       evaluated first; then, as CRuby goes, a platform with no fork raises
       NotImplementedError, the count is checked, and the flags are checked
       noclose first */
    if (sp_streq(name, "daemon")) {
      if (nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK))
        unsupported(c, id, "Process.daemon with a splat, keyword or block argument");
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
  }

  /* Integer.sqrt(n) -> integer square root (exact, Newton's method) */
  if (rcore == CORE_INTEGER && sp_streq(name, "sqrt") && argc == 1) {
    if (repr_of(c, argv[0]).big) {
      buf_puts(b, "sp_bigint_isqrt("); emit_expr(c, argv[0], b); buf_puts(b, ")");  /* (#2420) */
      return 1;
    }
    if (repr_of(c, argv[0]).kind == RK_BOXED) {
      buf_puts(b, "sp_poly_isqrt("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (repr_of(c, argv[0]).as_ty == TY_FLOAT && !nt_argv_has_splat(nt, argv, argc)) {
      buf_puts(b, "sp_float_isqrt("); emit_scalar_operand(c, argv[0], "0.0", b); buf_puts(b, ")");
      return 1;
    }
    buf_puts(b, "sp_int_sqrt("); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
    return 1;
  }

  /* Marshal (Phase 1): dump a value to a binary String, load one back as poly */
  if (rcore == CORE_MARSHAL) {
    if (sp_streq(name, "dump") && argc == 1) {
      buf_puts(b, "sp_marshal_dump("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    /* Marshal.dump(obj, io): the bytes go to the stream and the stream comes
       back. Written binary -- a dump is full of NULs, so the length has to
       come from the header rather than from strlen. */
    if (sp_streq(name, "dump") && argc == 2 && repr_of(c, argv[1]).as_ty == TY_IO) {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_File *_t%d = ", t); emit_expr(c, argv[1], b);
      buf_printf(b, "; sp_File_write_bin(_t%d, sp_marshal_dump(", t);
      emit_boxed(c, argv[0], b);
      buf_printf(b, ")); _t%d; })", t);
      return 1;
    }
    if (sp_streq(name, "load") && argc == 1) {
      int t = ++g_tmp;
      buf_printf(b, "({ const char *_t%d = ", t);
      /* Marshal.load takes either the bytes or an IO to read them from. The
         stream form used to reach emit_str_expr, which handed the sp_File*
         over as though the handle itself were the bytes (#4112). */
      if (repr_of(c, argv[0]).as_ty == TY_IO) {
        buf_puts(b, "sp_File_read("); emit_expr(c, argv[0], b); buf_puts(b, ")");
      }
else {
        emit_str_expr(c, argv[0], b);
      }
      buf_printf(b, "; sp_marshal_load(_t%d, (sp_int)sp_str_byte_len(_t%d)); })", t, t);
      return 1;
    }
  }

  /* Warning[category] / Warning[category] = flag / Warning.warn(msg) /
     Warning.categories: the category flags live in the runtime
     (sp_warning_*, lib/sp_cold.c), so a program can silence or re-enable
     a category at run time and Kernel#warn's `category:` gate reads the
     same flags. */
  if (rcore == CORE_WARNING) {
    /* the category argument as a C string: a literal symbol becomes a string
       literal; a symbol-typed expression resolves through the symbol table;
       another expression is boxed and read by sp_warning_cat_name, which
       raises TypeError for a value other than a Symbol */
    int cat_ok = argc >= 1 && nt_type(nt, argv[0]);
    if (sp_streq(name, "[]") && argc == 1 && cat_ok) {
      buf_puts(b, "sp_warning_aref(");
      emit_warning_cat(c, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "[]=") && argc == 2 && cat_ok) {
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
      else { buf_printf(b, "({ sp_RbVal _t%d = ", tc); emit_boxed(c, argv[0], b); buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", tc); }
      buf_printf(b, "sp_RbVal _t%d = ", tv);
      emit_boxed(c, argv[1], b);
      buf_printf(b, "; sp_warning_aset(%s(_t%d), sp_poly_truthy(_t%d)); _t%d; })",
                 kind == WCAT_SYM ? "sp_warning_sym_name" : "sp_warning_cat_name", tc, tv, tv);
      return 1;
    }
    if (sp_streq(name, "warn") && argc >= 1) {
      buf_puts(b, "sp_warning_warn(");
      emit_str_expr(c, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "categories") && argc == 0) {
      buf_puts(b, "sp_warning_categories()");
      return 1;
    }
  }

  /* Math module functions -> C math.h equivalents */
  if (rcore == CORE_MATH) {
    /* 1-arg functions */
    /* Domain-restricted functions route through sp_math_* wrappers that
       raise Math::DomainError on out-of-domain input (CRuby parity); the
       rest call libc directly (all reals are in domain). */
    const char *cfn = NULL;
    if      (sp_streq(name, "sin"))   cfn = "sin";
    else if (sp_streq(name, "cos"))   cfn = "cos";
    else if (sp_streq(name, "tan"))   cfn = "tan";
    else if (sp_streq(name, "asin"))  cfn = "sp_math_asin";
    else if (sp_streq(name, "acos"))  cfn = "sp_math_acos";
    else if (sp_streq(name, "atan"))  cfn = "atan";
    else if (sp_streq(name, "sinh"))  cfn = "sinh";
    else if (sp_streq(name, "cosh"))  cfn = "cosh";
    else if (sp_streq(name, "tanh"))  cfn = "tanh";
    else if (sp_streq(name, "asinh")) cfn = "asinh";
    else if (sp_streq(name, "acosh")) cfn = "sp_math_acosh";
    else if (sp_streq(name, "atanh")) cfn = "sp_math_atanh";
    else if (sp_streq(name, "exp"))   cfn = "exp";
    else if (sp_streq(name, "sqrt"))  cfn = "sp_math_sqrt";
    else if (sp_streq(name, "cbrt"))  cfn = "sp_math_cbrt";
    /* expm1/log1p keep their precision near zero, where exp(x)-1 and log(1+x)
       cancel away most of the significant digits */
    else if (sp_streq(name, "expm1")) cfn = "expm1";
    else if (sp_streq(name, "log1p")) cfn = "sp_math_log1p";
    else if (sp_streq(name, "erf"))   cfn = "erf";
    else if (sp_streq(name, "erfc"))  cfn = "erfc";
    else if (sp_streq(name, "gamma")) cfn = "sp_math_gamma";
    if (cfn && argc == 1 && sp_streq(name, "sqrt")) {
      if (repr_of(c, argv[0]).as_ty == TY_COMPLEX) {
        buf_puts(b, "sp_complex_math_sqrt("); emit_expr(c, argv[0], b); buf_puts(b, ")");
        return 1;
      }
      if (repr_of(c, id).as_ty == TY_POLY) {
        buf_puts(b, "sp_poly_math_sqrt("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
        return 1;
      }
    }
    if (cfn && argc == 1) {
      /* emit_math_arg casts a plain int and coerces a poly value alike -- a
         bare `if (a0t==TY_INT) "(double)"` cast left a poly-typed arg (e.g.
         `Math.sqrt(dx*dx + dy*dy)` over locals that unify to Integer|Float)
         passed straight through as an unconvertible sp_RbVal -- and raises
         TypeError on a nil / String / non-numeric operand. */
      buf_printf(b, "%s(", cfn);
      emit_math_arg(c, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "lgamma") && argc == 1) {
      /* Math.lgamma(x) -> [log(|gamma(x)|), sign] as a poly array */
      buf_puts(b, "sp_math_lgamma("); emit_math_arg(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    /* Math.frexp(x) -> [fraction, exponent] as a poly array */
    if (sp_streq(name, "frexp") && argc == 1) {
      int te = ++g_tmp, tf = ++g_tmp, o = ++g_tmp;
      buf_printf(b, "({ int _t%d; sp_float _t%d = frexp(", te, tf);
      emit_math_arg(c, argv[0], b);
      buf_printf(b, ", &_t%d); sp_PolyArray *_t%d = sp_PolyArray_new();"
                    " sp_PolyArray_push(_t%d, sp_box_float(_t%d));"
                    " sp_PolyArray_push(_t%d, sp_box_int(_t%d)); _t%d; })",
                 te, o, o, tf, o, te, o);
      return 1;
    }
    /* Math.log(x) or Math.log(x, base) */
    if (sp_streq(name, "log") && (argc == 1 || argc == 2)) {
      if (argc == 1) {
        buf_puts(b, "sp_math_log(");
        emit_math_arg(c, argv[0], b);
        buf_puts(b, ")");
      }
      else {
        int t0 = ++g_tmp, t1 = ++g_tmp;
        /* the argument value is captured into a scratch buffer so a
           sub-expression that hoists (an array-literal builder for `[..].max`)
           writes to g_pre AHEAD of this declaration rather than inline into
           the middle of it (#2453). */
        Buf a0; memset(&a0, 0, sizeof a0); emit_math_arg(c, argv[0], &a0);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "double _t%d = %s;\n", t0, a0.p ? a0.p : "0"); free(a0.p);
        Buf a1; memset(&a1, 0, sizeof a1); emit_math_arg(c, argv[1], &a1);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "double _t%d = %s;\n", t1, a1.p ? a1.p : "0"); free(a1.p);
        /* computed as CRuby computes it (sp_math_log_base) */
        buf_printf(b, "sp_math_log_base(_t%d, _t%d)", t0, t1);
      }
      return 1;
    }
    /* Math.log2(x), Math.log10(x) */
    if (sp_streq(name, "log2") && argc == 1) {
      buf_puts(b, "sp_math_log2(");
      emit_math_arg(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "log10") && argc == 1) {
      buf_puts(b, "sp_math_log10(");
      emit_math_arg(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    /* Math.atan2(y, x), Math.hypot(x, y), Math.ldexp(x, e) */
    if ((sp_streq(name, "atan2") || sp_streq(name, "hypot")) && argc == 2) {
      buf_printf(b, "%s(", name);
      emit_math_arg(c, argv[0], b); buf_puts(b, ", ");
      emit_math_arg(c, argv[1], b); buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "ldexp") && argc == 2) {
      /* a Bignum exponent overflows a C long -> RangeError (CRuby), not a
         pointer-to-int cast that silently truncates to Infinity (#2616);
         one whose value fits (`z.bit_length - 100` under promote, a Bignum
         by its type) is that value */
      if (repr_of(c, argv[1]).big) {
        buf_puts(b, "({ sp_float _sp_lx = "); emit_math_arg(c, argv[0], b);
        buf_puts(b, "; sp_Bigint *_sp_le = "); emit_expr(c, argv[1], b);
        buf_puts(b, "; if (!sp_bigint_fits_int(_sp_le)) sp_raise_cls(\"RangeError\", \"bignum too big to convert into `long'\");"
                    " int64_t _sp_li = sp_bigint_to_int(_sp_le);"
                    " ldexp(_sp_lx, _sp_li > 2147483647 ? 2147483647 : _sp_li < -2147483647 ? -2147483647 : (int)_sp_li); })");
        return 1;
      }
      buf_puts(b, "ldexp(");
      emit_math_arg(c, argv[0], b); buf_puts(b, ", (int)");
      /* the exponent may be a poly array element (`Math.ldexp(f[0], f[1])`):
         emit_int_expr coerces it to sp_int instead of casting a struct (#2592) */
      emit_int_expr(c, argv[1], b); buf_puts(b, ")");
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
  if (recv >= 0 && sp_streq(name, "to_json") && nt_ref(nt, id, "block") < 0 &&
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
      g_conv_emitted++;
      int t = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_boxed(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_json_generate_options(_t%d, ", t, t); emit_boxed(c, argv[0], b);
      buf_puts(b, ", 2); })");
      return 1;
    }
    buf_puts(b, "sp_json_val("); emit_boxed(c, recv, b); buf_puts(b, ")");
    return 1;
  }

  /* Dir.exist? -> directory test; Dir.exists? was removed in Ruby 4.0 (#2780) */
  if (rcore == CORE_DIR && (is_exist_alias(name)) && argc == 1) {
    if (sp_streq(name, "exists?")) {
      buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[0], b);
      buf_puts(b, "); sp_raise_cls(\"NoMethodError\", \"undefined method 'exists?' for class Dir\"); (sp_bool)0; })");
      return 1;
    }
    buf_puts(b, "sp_file_directory("); emit_path_expr(c, argv[0], b); buf_puts(b, ")");
    return 1;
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
  TyKind t = repr_of(c, arg).as_ty;
  if (t != TY_STRING && t != TY_SYMBOL && t != TY_POLY) {
    emit_int_expr(c, arg, b);
    return;
  }
  buf_puts(b, "sp_sock_family_arg(");
  emit_boxed(c, arg, b);
  buf_printf(b, ", %d)", is_family);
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
  buf_printf(b, "({ const char *_t%d = ", th); emit_str_expr(c, argv[0], b);
  buf_printf(b, "; SP_GC_ROOT_STR(_t%d); sp_int _t%d = ", th, tp); emit_int_expr(c, argv[1], b);
  buf_printf(b, "; sp_RbVal _t%d = ", tt); emit_boxed(c, tv, b);
  buf_printf(b, "; sp_sock_tcp_connect_timeout(_t%d, _t%d, _t%d.tag == SP_TAG_NIL ? -1.0 : sp_io_wait_interval(_t%d)); })",
             th, tp, tt, tt);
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
        TyKind at = repr_of(c, argv[0]).as_ty;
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
            buf_printf(b, "(!sp_rbval_is_string(_t%d) && !sp_poly_is_strbuf(_t%d))"
                          " ? (sp_raise_nomethod(sp_nomethod_msg(\"match?\", _t%d)), (const char *)0) : ", tv, tv, tv);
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
      int is_unix = sp_streq(name, "unix");
      if ((sp_streq(name, "tcp") || sp_streq(name, "udp")) && argc == 2) {
        buf_puts(b, "sp_addrinfo_new("); emit_str_expr(c, argv[0], b); buf_puts(b, ", ");
        emit_int_expr(c, argv[1], b);
        buf_printf(b, ", sp_sock_const(\"%s\"), 0)", sp_streq(name, "udp") ? "SOCK_DGRAM" : "SOCK_STREAM");
        return 1;
      }
      if (sp_streq(name, "ip") && argc == 1) {
        buf_puts(b, "sp_addrinfo_new("); emit_str_expr(c, argv[0], b); buf_puts(b, ", 0, 0, 0)");
        return 1;
      }
      if (is_unix && argc == 1) {
        buf_puts(b, "sp_addrinfo_new("); emit_str_expr(c, argv[0], b);
        buf_puts(b, ", 0, sp_sock_const(\"SOCK_STREAM\"), 1)");
        return 1;
      }
      /* Addrinfo.unix(path, socktype): a Symbol, a String or an Integer
         names the type, as Socket.new reads it; nil is SOCK_STREAM. The
         path is evaluated first, as Ruby does. */
      if (is_unix && argc == 2) {
        int tp = ++g_tmp, tt = ++g_tmp;
        buf_printf(b, "({ const char *_t%d = ", tp); emit_str_expr(c, argv[0], b);
        buf_printf(b, "; SP_GC_ROOT_STR(_t%d); sp_int _t%d = ", tp, tt);
        if (repr_of(c, argv[1]).as_ty == TY_NIL) buf_puts(b, "sp_sock_const(\"SOCK_STREAM\")");
        else emit_sock_family_arg(c, argv[1], 0, b);
        buf_printf(b, "; sp_addrinfo_new(_t%d, 0, _t%d, 1); })", tp, tt);
        return 1;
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
    /* BasicSocket.do_not_reverse_lookup and its writer, on any socket class:
       one setting they share, which each new socket takes. The writer
       answers its argument; only its truth sets the default. */
    if (tcn && sp_feature_required("socket") && io_family_name(tcn) && !is_io_class_name(tcn) &&
        ((sp_streq(name, "do_not_reverse_lookup") && argc == 0) ||
         (sp_streq(name, "do_not_reverse_lookup=") && argc == 1))) {
      int skc = comp_core_class(c, builtin_core_class_slot(tcn));
      if (skc < 0 || cplan_cmethod_target(c, id, skc, name, 0) < 0) {
        if (argc == 0) { buf_puts(b, "sp_sock_dnrl_default"); return 1; }
        int tv = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = ", tv);
        emit_boxed(c, argv[0], b);
        buf_printf(b, "; sp_sock_dnrl_default = sp_poly_truthy(_t%d); ", tv);
        emit_unbox_or_keep(c, repr_of(c, id).as_ty, tv, b);
        buf_puts(b, "; })");
        return 1;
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
      if (sp_streq(name, "gethostname") && argc == 0) {
        buf_puts(b, "sp_sock_gethostname()"); return 1;
      }
      /* Socket.unix(path) / Socket.tcp(host, port): the connection
         UNIXSocket.new / TCPSocket.new make, as a Socket (#9934). The block
         form, a local address and the timeout options are not served. */
      if (sp_streq(name, "unix") || sp_streq(name, "tcp")) {
        int tcp = sp_streq(name, "tcp");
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
      /* Socket.pair / .socketpair -> [end0, end1] */
      if ((is_socket_pair_alias(name)) && argc >= 2) {
        emit_sock_pair(c, argv[0], argv[1], argc >= 3 ? argv[2] : -1, 0, b);
        return 1;
      }
      /* Socket.getaddrinfo(host, port) ->
         [[family, port, host, ip, pfamily, socktype, protocol], ...].
         The rows are built in the runtime: the family constants are
         platform-dependent and the walk is a plain loop, neither of which
         belongs in emitted C. */
      /* Socket.sockaddr_in(port, host) and its documented alias
         pack_sockaddr_in -> the packed sockaddr String. The layouts and the
         AF_* values are platform-dependent, so the packing is a runtime call
         rather than emitted C (#4137). */
      if ((sp_streq(name, "sockaddr_in") || sp_streq(name, "pack_sockaddr_in")) && argc == 2) {
        buf_puts(b, "sp_sock_pack_sockaddr_in(");
        emit_int_expr(c, argv[0], b);
        buf_puts(b, ", ");
        emit_str_expr(c, argv[1], b);
        buf_puts(b, ")");
        return 1;
      }
      if ((sp_streq(name, "sockaddr_un") || sp_streq(name, "pack_sockaddr_un")) && argc == 1) {
        buf_puts(b, "sp_sock_pack_sockaddr_un(");
        emit_str_expr(c, argv[0], b);
        buf_puts(b, ")");
        return 1;
      }
      if (sp_streq(name, "unpack_sockaddr_in") && argc == 1) {
        buf_puts(b, "sp_sock_unpack_sockaddr_in(");
        emit_str_expr(c, argv[0], b);
        buf_puts(b, ")");
        return 1;
      }
      if (sp_streq(name, "unpack_sockaddr_un") && argc == 1) {
        buf_puts(b, "sp_sock_unpack_sockaddr_un(");
        emit_str_expr(c, argv[0], b);
        buf_puts(b, ")");
        return 1;
      }
      /* Socket.tcp_server_sockets([host,] port) -> [Socket, ...]. The block
         form, which yields the Sockets and closes them after, is refused. */
      if (sp_streq(name, "tcp_server_sockets") && (argc == 1 || argc == 2) &&
          nt_ref(nt, id, "block") >= 0) {
        unsupported_feature(c, id, "Socket.tcp_server_sockets with a block is not supported: call it without one and close the Sockets in an ensure");
      }
      if (sp_streq(name, "tcp_server_sockets") && (argc == 1 || argc == 2)) {
        buf_puts(b, "sp_sock_tcp_server_sockets(");
        if (argc == 2 && nt_kind(nt, argv[0]) != NK_NilNode)
          emit_str_expr(c, argv[0], b);
        else buf_puts(b, "NULL");
        buf_puts(b, ", ");
        emit_int_expr(c, argv[argc - 1], b);
        buf_puts(b, ")");
        return 1;
      }
      if (sp_streq(name, "getaddrinfo") && argc >= 2) {
        buf_puts(b, "sp_sock_getaddrinfo(");
        emit_str_expr(c, argv[0], b);
        buf_puts(b, ", ");
        if (nt_kind(nt, argv[1]) == NK_NilNode) buf_puts(b, "0");
        else emit_int_expr(c, argv[1], b);
        /* the family and socktype restrict the answer, as in CRuby */
        buf_puts(b, ", ");
        emit_getaddrinfo_hint(c, argc > 2 ? argv[2] : -1, 1, b);
        buf_puts(b, ", ");
        emit_getaddrinfo_hint(c, argc > 3 ? argv[3] : -1, 0, b);
        buf_puts(b, ")");
        return 1;
      }
    }
    /* a builtin class's own methods (IO.pipe, IO.select, #2815): its
       class-side rows */
    if (emit_builtin_class_op(c, id, tcn, name, b)) return 1;
    /* Signal module queries (#2735) */
    if (tcn && sp_streq(tcn, "Signal") && sp_streq(name, "list") && argc == 0) {
      buf_puts(b, "sp_signal_list()"); return 1;
    }
    if (tcn && sp_streq(tcn, "Signal") && sp_streq(name, "signame") && argc == 1) {
      /* signame takes an Integer; a statically non-Integer argument is a
         TypeError, not a bogus name or a compile abort (#3075, #3076) */
      TyKind sa0 = repr_of(c, argv[0]).as_ty;
      if (!ty_is_numeric(sa0) &&
          !ty_is_untyped(sa0)) {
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
    /* Process.kill(sig, *pids): per-pid sends, counting successes (#2750) */
    if (tcn && sp_streq(tcn, "Process") && sp_streq(name, "kill") && argc >= 2) {
      g_uses_symbols = 1;   /* :USR1 designators resolve through the sym table */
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
    /* Process.spawn(cmd, *args, opts) -- CRuby-compatible: cmd is the
       first arg; remaining args are flattened into a positional array;
       the LAST arg is treated as opts only if it is a Hash literal.
       The opts hash is unpacked at the call site: for each known key
       (:in, :out, :err, :pgroup, :rlimit_cpu, :rlimit_as, :chdir, :unsetenv_others) we
       emit a sp_poly_hash_get_pair_val call, resolve the value to a
       primitive (Integer fd, true, Integer, String), and push it into
       a flat PolyArray. The runtime (sp_process_spawn) takes the
       8-element flat array positionally -- this keeps the runtime
       TU out of spinel_rt.h's static-inline family entirely. The
       [:child, :out|:err|Integer] redirect is recognized inline. */
    if (tcn && sp_streq(tcn, "Process") && (sp_streq(name, "spawn") || sp_streq(name, "exec")) && argc >= 1) {
      int is_exec = sp_streq(name, "exec");
      g_uses_symbols = 1;
      int tcmd = ++g_tmp;
      int targs = ++g_tmp;
      int topts = ++g_tmp;
      int extra = argc - 1;
      /* Detect if the last positional arg is a Hash (opts). A splat is the
         argument list, not the options. */
      int last_is_opts = 0;
      if (extra >= 1 && nt_kind(nt, argv[argc - 1]) != NK_SplatNode) {
        TyKind ltk = repr_of(c, argv[argc - 1]).as_ty;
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
        buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", tall, tall);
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
        buf_printf(b, " sp_RbVal _t%d = _t%d->data[0]; SP_GC_ROOT_RBVAL(_t%d);", tcmd, tall, tcmd);
        buf_printf(b, " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", targs, targs);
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
      /* a leading Hash is the child's environment and the command follows
         it; through a splat or a boxed value it is told apart only at run
         time, so the test is made there */
      int tenv = 0;
      TyKind tfirst = nt_kind(nt, argv[0]) == NK_SplatNode ? TY_POLY : repr_of(c, argv[0]).as_ty;
      if (ty_is_hash(tfirst) || ty_is_untyped(tfirst)) {
        tenv = ++g_tmp;
        buf_printf(b, " sp_RbVal _t%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_t%d);", tenv, tenv);
        buf_printf(b, " if (sp_json_kind(_t%d) == 2) { if (_t%d->len == 0) sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given 0, expected 1+)\");"
                      " _t%d = _t%d; _t%d = sp_PolyArray_shift(_t%d); }",
                   tcmd, targs, tenv, tcmd, tcmd, targs);
      }
      /* a [program, argv0] pair of Strings arrives as a String array: the
         runtime reads it as a general one */
      buf_printf(b, " if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id != SP_BUILTIN_POLY_ARRAY && sp_rbval_is_array(_t%d))"
                    " _t%d = sp_box_poly_array(sp_poly_to_poly_array(_t%d));", tcmd, tcmd, tcmd, tcmd, tcmd);
      /* opts: build an 8-element flat PolyArray
         [in_fd, out_fd, err_fd, pgroup, rlimit_cpu, rlimit_as, chdir, owned].
         If last_is_opts, each entry is a hash lookup result resolved
         to a primitive. If not, all entries are nil/0. */
      buf_printf(b, " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", topts, topts);
      int town = ++g_tmp;
      buf_printf(b, " int _t%d[3] = { -1, -1, -1 };", town);
      int tunset = ++g_tmp;
      buf_printf(b, " sp_RbVal _t%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_t%d);", tunset, tunset);
      int tpast = ++g_tmp;
      buf_printf(b, " sp_RbVal _t%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_t%d);", tpast, tpast);
      if (last_is_opts) {
        int tth = ++g_tmp;
        int tkv = ++g_tmp;
        int tfd = ++g_tmp;
        buf_printf(b, " sp_RbVal _t%d = ", tth);
        emit_boxed(c, argv[argc - 1], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);", tth);
        /* The descriptors past 2 (`3 => w`), read from the options at run
           time, before a slot below opens a file: a raise here leaves none
           open. */
        buf_printf(b, " _t%d = sp_process_redirect_past_std(_t%d);", tpast, tth);
        buf_printf(b, " { sp_bool _t%d; _t%d = sp_poly_hash_get_pair_val(_t%d, "
                      "sp_box_sym(sp_sym_intern(\"unsetenv_others\")), &_t%d); }", tfd, tunset, tth, tfd);
        /* For the three fd slots (in/out/err): look up the value and
           resolve it (emit_spawn_fd_options). The C block is emitted
           three times with the slot changed -- a top-level static
           helper would be cleaner but cannot be declared inside a
           statement expression. A filename is opened by the runtime, read-only
           for :in and write-truncate for :out and :err, and the fds
           it opened are recorded in _town so the runtime can close
           the parent's copies once the child has its own; a caller's
           IO is never closed. */
        emit_spawn_fd_options(c, b, tkv, tfd, tth, topts, town);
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
        for (int i = 0; i < 3; i++)
          buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_int(-1));", topts);
        buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_nil());", topts);
        buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_nil());", topts);
        buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_nil());", topts);
        buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_nil());", topts);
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
      if (is_exec)   /* Kernel#exec: the process becomes the command, with the options applied to it, or raises its Errno */
        buf_printf(b, " sp_process_exec(_t%d, sp_box_poly_array(_t%d), sp_box_poly_array(_t%d)); sp_int _r = 0;", tcmd, targs, topts);
      else
        buf_printf(b, " sp_int _r = sp_process_spawn(_t%d, sp_box_poly_array(_t%d), sp_box_poly_array(_t%d));", tcmd, targs, topts);
      buf_printf(b, " _r; })\n");
      return 1;
    }
    /* Process.last_status is $? (#7196) */
    if (tcn && sp_streq(tcn, "Process") && sp_streq(name, "last_status") && argc == 0) {
      buf_puts(b, "sp_last_process_status()");
      return 1;
    }
    /* Process.waitpid2(pid) -> [pid, raw_status]: the runtime hands back a
       2-element PolyArray, unboxed. The call's own type comes from
       infer_call, like every other arm here -- g_ret_type is the enclosing
       FUNCTION's return type, and writing it at a call site leaked into
       every later `return` in that function. */
    /* Process.wait2 is the same call; with no pid, either waits for any
       child (-1) */
    if (tcn && sp_streq(tcn, "Process") &&
        (sp_streq(name, "waitpid2") || sp_streq(name, "wait2")) && argc <= 1) {
      buf_puts(b, "sp_process_waitpid2(");
      if (argc == 1) emit_int_expr(c, argv[0], b);
      else buf_puts(b, "-1");
      buf_puts(b, ")");
      return 1;
    }
    /* Process.wait / waitpid: the pid reaped, its status left in $? */
    if (tcn && sp_streq(tcn, "Process") &&
        (sp_streq(name, "wait") || sp_streq(name, "waitpid")) && argc <= 1) {
      buf_puts(b, "sp_process_waitpid(");
      if (argc == 1) emit_int_expr(c, argv[0], b);
      else buf_puts(b, "-1");
      buf_puts(b, ")");
      return 1;
    }
    /* The four with the flags of waitpid(2): the answer is boxed, as WNOHANG
       answers nil for a child still running */
    if (tcn && sp_streq(tcn, "Process") && argc == 2 &&
        (sp_streq(name, "wait") || sp_streq(name, "waitpid") || sp_streq(name, "wait2") || sp_streq(name, "waitpid2"))) {
      int pair = sp_streq(name, "wait2") || sp_streq(name, "waitpid2");
      buf_puts(b, "sp_process_wait_flags(");
      emit_int_expr(c, argv[0], b);
      buf_puts(b, ", ");
      emit_int_expr(c, argv[1], b);
      buf_printf(b, ", %d)", pair);
      return 1;
    }
    /* Process::Status.new(status_int) is handled earlier in
       emit_call_body (the ConstantPathNode arm above); the
       ConstantReadNode-scoped block here does not see it. */
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "current") && argc == 0) {
      buf_puts(b, "sp_Thread_current()"); return 1;
    }
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "main") && argc == 0) {
      buf_puts(b, "sp_Thread_main()"); return 1;
    }
    /* Thread.exit is Thread.current.exit, and Thread.kill(t) is t.kill
       (Thread#kill): the thread ends, its ensure clauses run, and the call
       answers the thread. Kernel#exit, which a bare Thread.exit fell to, is
       private there. A non-thread is CRuby's TypeError, which names nil, true
       and false by their inspect form and other values by their class. */
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "exit") && argc == 0) {
      buf_puts(b, "sp_Thread_kill_m(sp_Thread_current())"); return 1;
    }
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "kill") && argc == 1) {
      int tv = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); if (!(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_THREAD && _t%d.v.p))"
                    " sp_raise_cls(\"TypeError\", sp_sprintf(\"wrong argument type %%s (expected VM/thread)\","
                    " _t%d.tag == SP_TAG_NIL || _t%d.tag == SP_TAG_BOOL ? sp_poly_inspect(_t%d) : sp_poly_class_name(_t%d)));"
                    " sp_Thread_kill_m((sp_thread *)_t%d.v.p); })", tv, tv, tv, tv, tv, tv, tv, tv, tv);
      return 1;
    }
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "list") && argc == 0) {
      /* build a poly array of the live threads (the TU owns sp_PolyArray) */
      int ta = ++g_tmp, ti = ++g_tmp, tn = ++g_tmp;
      buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", ta, ta);
      buf_printf(b, " sp_int _t%d = sp_Thread_list_count();", tn);
      buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++)"
                    " sp_PolyArray_push(_t%d, sp_box_obj((void *)sp_Thread_list_at(_t%d), SP_BUILTIN_THREAD));",
                 ti, ti, tn, ti, ta, ti);
      buf_printf(b, " _t%d; })", ta);
      return 1;
    }
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "pass") && argc == 0) {
      /* Thread.pass yields the scheduler and evaluates to nil. */
      buf_puts(b, "(sp_Thread_pass(), sp_box_nil())"); return 1;
    }
    /* Thread.handle_interrupt(mask) { }: the block, lifted, runs with the
       mask held on the running fiber (sp_Thread_handle_interrupt_proc) */
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "handle_interrupt") && argc == 1 && nt_ref(nt, id, "block") >= 0) {
      int cblk = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
      int bt = cblk >= 0 ? hoist_block_proc(c, cblk) : -1;
      if (bt < 0) unsupported(c, id, "Thread.handle_interrupt block form");
      buf_puts(b, "sp_Thread_handle_interrupt_proc("); emit_boxed(c, argv[0], b);
      buf_printf(b, ", _t%d)", bt);
      return 1;
    }
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "pending_interrupt?") && argc <= 1) {
      if (argc == 0) { buf_puts(b, "sp_Thread_pending_interrupt_p(0, sp_box_nil())"); return 1; }
      buf_puts(b, "sp_Thread_pending_interrupt_p(1, "); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "stop") && argc == 0) {
      /* Thread.stop sleeps until #wakeup and evaluates to nil. */
      buf_puts(b, "(sp_Thread_stop(), sp_box_nil())"); return 1;
    }
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "report_on_exception=") && argc == 1) {
      /* the flag from the argument's truth, and the argument as the value */
      int tv = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_Thread_set_report_default(sp_poly_truthy(_t%d)); _t%d; })", tv, tv, tv); return 1;
    }
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "report_on_exception") && argc == 0) {
      buf_puts(b, "sp_Thread_get_report_default()"); return 1;
    }
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "abort_on_exception=") && argc == 1) {
      /* the flag from the argument's truth, and the argument as the value */
      int tv = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_Thread_set_abort_default(sp_poly_truthy(_t%d)); _t%d; })", tv, tv, tv); return 1;
    }
    if (tcn && sp_streq(tcn, "Thread") && sp_streq(name, "abort_on_exception") && argc == 0) {
      buf_puts(b, "sp_Thread_get_abort_default()"); return 1;
    }
  }
  return 0;
}

/* Enumerator and Random: an Enumerator's methods, Random's class methods, Enumerator.product, and a Random instance's methods */
int emit_call_enum_random_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* Enumerator instance methods: #next / #peek (raise StopIteration past the
     end), #rewind (reset, returns self), #size. */
  if (recv >= 0 && repr_of(c, recv).as_ty == TY_ENUMERATOR) {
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
      int as_int = repr_of(c, id).as_ty == TY_INT;
      if (as_int && !node_is_oint(c, id)) buf_puts(b, "sp_oint_arg(");
      buf_printf(b, "({ sp_oint _t%d = sp_enum_find_index_val(sp_box_obj(", t);
      emit_expr(c, recv, b);
      buf_puts(b, ", SP_BUILTIN_ENUMERATOR), ");
      emit_boxed(c, argv[0], b);
      if (as_int) buf_printf(b, "); _t%d; })%s", t, node_is_oint(c, id) ? "" : ")");
      else buf_printf(b, "); sp_box_oint(_t%d); })", t);
      return 1;
    }
    /* Enumerator#+ chains two enumerators (#2481): the concatenation of their
       element sequences, materialized. */
    if (sp_streq(name, "+") && argc == 1 && repr_of(c, argv[0]).as_ty == TY_ENUMERATOR) {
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
    if (sp_streq(name, "rand")) {
      if (argc >= 1 && repr_of(c, argv[0]).as_ty == TY_FLOAT) {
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
      else if (argc >= 1 && repr_of(c, argv[0]).as_ty == TY_NIL) {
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
    }
    if (sp_streq(name, "bytes") && argc == 1) {
      buf_puts(b, "sp_Random_bytes(sp_random_default_get(), ");
      emit_to_int_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "new_seed") && argc == 0) {   /* #2523 */
      buf_puts(b, "sp_Random_new_seed()");
      return 1;
    }
    if (sp_streq(name, "urandom") && argc == 1) {     /* #2543 */
      buf_puts(b, "sp_Random_urandom("); emit_int_expr_conv(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "srand")) {                    /* #2525 (returns previous seed) */
      if (argc == 0) { buf_puts(b, "sp_kernel_srand(sp_Random_new_seed())"); return 1; }
      buf_puts(b, "sp_kernel_srand("); emit_seed_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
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
    buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", tf, tf);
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
  if (recv >= 0 && repr_of(c, recv).as_ty == TY_RANDOM) {
    /* state is private: a send reaches it, an explicit receiver's call
       raises CRuby's NoMethodError, after the receiver is read */
    if (sp_streq(name, "state") && argc == 0 && !nt_str(nt, id, "send_blind") && nt_kind(nt, recv) != NK_SelfNode) {
      int tv = ++g_tmp;
      buf_printf(b, "({ sp_Random *_t%d = ", tv); emit_expr(c, recv, b);
      buf_printf(b, "; (void)_t%d; sp_raise_nomethod(\"private method 'state' called for an instance of Random\"); (sp_int)0; })", tv);
      return 1;
    }
    if (emit_builtin_op(c, id, recv, TY_RANDOM, name, b)) return 1;
    if (sp_streq(name, "rand")) {
      if (argc >= 1 && repr_of(c, argv[0]).as_ty == TY_FLOAT) {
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
        int is_float = (lo >= 0 && repr_of(c, lo).as_ty == TY_FLOAT) || (hi >= 0 && repr_of(c, hi).as_ty == TY_FLOAT);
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
      else if (argc >= 1 && repr_of(c, argv[0]).as_ty == TY_NIL) {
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
    }
    if ((is_text_conversion(name)) && argc == 0) {
      buf_puts(b, "sp_Random_inspect("); emit_expr(c, recv, b); buf_puts(b, ")");
      return 1;
    }
    /* a Random instance is an opaque object: #class, and identity #==/#equal? (#2524) */
    if (sp_streq(name, "class") && argc == 0) {
      if (!node_may_be_null_nil(c, recv)) {
        buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), "); emit_builtin_class_value(c, "Random", b); buf_puts(b, ")");
        return 1;
      }
      /* a NULL slot is nil, whose class is NilClass */
      int tr = ++g_tmp;
      buf_printf(b, "({ sp_Random *_t%d = ", tr); emit_expr(c, recv, b);
      buf_printf(b, "; _t%d ? ", tr); emit_builtin_class_value(c, "Random", b);
      buf_puts(b, " : "); emit_builtin_class_value(c, "NilClass", b); buf_puts(b, "; })");
      return 1;
    }
    /* equal? and eql? are identity; == compares by internal PRNG state
       (#2524). Random defines no eql? of its own, so Object's applies:
       Random.new(1).eql?(Random.new(1)) is false where == is true. */
    if ((is_eql_or_equal(name)) && argc == 1) {
      buf_puts(b, "((void *)("); emit_expr(c, recv, b); buf_puts(b, ") == (void *)(");
      if (repr_of(c, argv[0]).as_ty == TY_RANDOM) emit_expr(c, argv[0], b);
      else buf_puts(b, "0");
      buf_puts(b, "))");
      return 1;
    }
    /* dup / clone copy the generator: the same state, a distinct object */
    if (is_object_copy(name) && argc == 0) {
      if (sp_streq(name, "clone")) {
        /* clone keeps a frozen receiver's frozen bit; dup does not */
        int ro = ++g_tmp, rd = ++g_tmp;
        buf_printf(b, "({ sp_Random *_t%d = ", ro); emit_expr(c, recv, b);
        buf_printf(b, "; sp_Random *_t%d = sp_Random_dup(_t%d);"
                      " if (_t%d && sp_gc_is_frozen(_t%d)) sp_gc_freeze(_t%d); _t%d; })",
                   rd, ro, ro, ro, rd, rd);
      }
      else { buf_puts(b, "sp_Random_dup("); emit_expr(c, recv, b); buf_puts(b, ")"); }
      return 1;
    }
    if (sp_streq(name, "==") && argc == 1) {
      if (repr_of(c, argv[0]).as_ty == TY_RANDOM) {
        buf_puts(b, "sp_Random_eq("); emit_expr(c, recv, b); buf_puts(b, ", "); emit_expr(c, argv[0], b); buf_puts(b, ")");
      }
      else if (repr_of(c, argv[0]).as_ty == TY_NIL) {
        /* `r == nil`: a NULL slot is nil. The receiver is evaluated first,
           then the argument, as Ruby orders them. */
        int tr = ++g_tmp;
        buf_printf(b, "({ sp_Random *_t%d = ", tr); emit_expr(c, recv, b);
        buf_puts(b, "; (void)("); emit_expr_for_effect(c, argv[0], b);
        buf_printf(b, "); _t%d == NULL; })", tr);
      }
      else {
        buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), FALSE)");
      }
      return 1;
    }
  }
  return 0;
}
