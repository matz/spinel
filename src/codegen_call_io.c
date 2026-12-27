/* codegen_call_io.c -- emit_call_body's arms of IO, File, Dir, ARGF and the other handle types.
   Moved from emit_call_body (codegen_call.c) unchanged: each function holds
   a run of its arms, in their order, and answers 1 when one emitted the call
   (codegen_call_arms.h). */

#include "codegen_internal.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "codegen_call_arms.h"
#include "implicit_calls.h"
#include "repr.h"
static int emit_boxed_positional_io(Compiler *c, int recv, const char *name, int argc,
                                    const int *argv, int tio, Buf *b);

/* readlines(sep, limit) and readlines(arg) with anything but a String
   separator: the arm passed any argument as the separator, and a limit, a
   nil or a boxed one did not build. CRuby takes a lone argument as the
   separator when it is nil or a String and as the limit otherwise; given
   both, the separator is nil or converts to a String and the limit is nil
   or converts to an Integer. A limit of 0 is ArgumentError, a negative one
   none. The arguments are held boxed and read at run time, in that order,
   after a nil handle's NoMethodError, and the lines are read as gets reads
   them (sp_File_gets_sep). File.readlines(path, ...) passes the path node:
   the file is opened after the arguments are read, and closed after. */
void emit_io_readlines_args(Compiler *c, const char *r, int path, const int *pos, int np, const char *chomp, Buf *b) {
  int tf = ++g_tmp, ta = ++g_tmp, tb = ++g_tmp, tc = ++g_tmp, ts = ++g_tmp, tl = ++g_tmp, tr = ++g_tmp, tn = ++g_tmp;
  if (path >= 0) {
    buf_printf(b, "({ const char *_t%d_p = ", tf); emit_path_expr(c, path, b);
    buf_printf(b, "; SP_GC_ROOT_STR(_t%d_p); ", tf);
  }
  else buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); ", tf, r, tf);
  for (int k = 0; k < np; k++) {
    emit_root_boxed_node(c, pos[k], k ? tb : ta, " ", b);
  }
  const char *zraise = "sp_raise_cls(\"ArgumentError\", \"invalid limit: 0 for readlines\")";
  char zset[32]; snprintf(zset, sizeof zset, "_t%d_z = 1", tf);
  const char *zr = path >= 0 ? zset : zraise;
  if (path >= 0) buf_printf(b, "sp_bool _t%d_z = 0; ", tf);
  buf_printf(b, "sp_bool _t%d = %s; ", tc, chomp);
  /* nil answers Kernel#readlines, which is private */
  if (path < 0)
    buf_printf(b, "if (!_t%d) sp_raise_cls(\"NoMethodError\", \"private method 'readlines' called for nil\"); ", tf);
  buf_printf(b, "const char *_t%d = %s; sp_int _t%d = 0; ", ts, g_cgp.writes_rs ? "sp_rs_default()" : "\"\\n\"", tl);
  if (np == 1)
    buf_printf(b, "if (sp_poly_nil_p(_t%d)) _t%d = NULL;\n"
                  "else if (sp_rbval_is_string(_t%d)) _t%d = sp_poly_arg_str_chk(_t%d);\n"
                  "else if ((_t%d = sp_poly_arg_int_chk(_t%d)) == 0) %s; ",
               ta, ts, ta, ts, ta, tl, ta, zr);
  else
    buf_printf(b, "_t%d = sp_poly_nil_p(_t%d) ? NULL : sp_poly_arg_str_chk(_t%d); "
                  "if (!sp_poly_nil_p(_t%d) && (_t%d = sp_poly_arg_int_chk(_t%d)) == 0) %s; ",
               ts, ta, ta, tb, tl, tb, zr);
  /* the file is opened before a limit of 0 is refused, as CRuby's */
  if (path >= 0)
    buf_printf(b, "sp_File *_t%d = sp_File_open(_t%d_p, \"r\"); SP_GC_ROOT(_t%d); "
                  "if (_t%d_z) { sp_File_close(_t%d); %s; } ", tf, tf, tf, tf, tf, zraise);
  buf_printf(b, "SP_GC_ROOT_STR(_t%d); sp_StrArray *_t%d = sp_StrArray_new(); SP_GC_ROOT(_t%d); const char *_t%d; "
                "while ((_t%d = sp_File_gets_sep(_t%d, _t%d, _t%d < 0 ? 0 : _t%d, _t%d)) != NULL) ",
             ts, tr, tr, tn, tn, tf, ts, tl, tl, tc);
  { char ln[24]; snprintf(ln, sizeof ln, "_t%d", tn); emit_kind_push(c, b, "Str", tr, ln); }
  if (path >= 0) buf_printf(b, "; sp_File_close(_t%d)", tf);
  buf_printf(b, "; _t%d; })", tr);
}

/* The block body of an IO-style C loop (each_line, each_char/byte, ARGF,
   Dir#each_child): one iteration per pass, so it is where a `next` lands.
   The loop is entered at the current exception-frame and ensure depths, so
   a `next` leaves only the frames and ensures opened inside the body -- not
   a `begin`..`ensure` around the call, which it used to jump to as if the
   whole block were done (`x = parse(line) rescue next` under an ensure
   stopped the loop at the first bad line). The iterator discards the
   block's value, so a `next` value has no slot here either. The block
   parameter `pname` (bound by the caller in its plain slot) is published
   into its cell first when a proc captures it. */
static void emit_io_loop_body(Compiler *c, int blk, const char *pname, int n, Buf *b) {
  if (pname) emit_param_cell_publish(c, blk, pname, b, 0);
  CgLoopState sv_loop = cg_loop_enter();
  g_cg.loop.next_var = NULL;
  /* (a long pass polls first, as a builtin iterator's step does) */
  emit_iter_step_lead(c, blk >= 0 ? nt_ref(c->nt, blk, "body") : -1, n, b, 0);
  cg_loop_leave(sv_loop);
}

/* A line loop's block parameter `pn` of call `id`, declared in the loop and
   bound to the fresh line in _t<lt>: a parameter that is the shared handle wraps it in a handle of its own. */
static void emit_line_param_decl(Compiler *c, int id, const char *pn, int lt, Buf *b) {
  Scope *s = comp_scope_of(c, id);
  LocalVar *lv = s ? scope_local(s, pn) : NULL;
  /* inside a yield spliced into its caller `pn` is the renamed local: the
     slot is the block's own parameter, under its written name */
  int blk = nt_ref(c->nt, id, "block");
  if (!lv && blk >= 0 && nt_kind(c->nt, blk) == NK_BlockNode) {
    Scope *bs = comp_scope_of(c, blk);
    const char *raw = block_param_name(c, blk, 0);
    lv = bs && raw ? scope_local(bs, raw) : NULL;
  }
  /* a buffer, or a parameter held as the shared handle */
  if (repr_of_slot(c, lv).handle)
    buf_printf(b, " sp_String *lv_%s = sp_String_new_shared(_t%d); SP_GC_ROOT(lv_%s);", pn, lt, pn);
  else buf_printf(b, " const char *lv_%s = _t%d; SP_GC_ROOT_STR(lv_%s);", pn, lt, pn);
}

static void emit_pread_buffer_result(int file, int length, int offset,
                                     int buffer, int handle_result, Buf *b) {
  int eof = ++g_tmp, result = ++g_tmp;
  buf_printf(b, "sp_bool _t%d; sp_String *_t%d = sp_io_pread_buffer(_t%d, _t%d, _t%d, _t%d, &_t%d); ",
             eof, result, file, length, offset, buffer, eof);
  buf_printf(b, "if (_t%d) sp_raise_cls(\"EOFError\", \"end of file reached\"); ", eof);
  if (handle_result) buf_printf(b, "_t%d; })", result);
  else buf_printf(b, "sp_String_cstr(_t%d); })", result);
}

/* Hold every operand before conversion. Only length and offset need a
   scalar projection. The supplied String is filled through its handle. */
static void emit_io_read_buffer(Compiler *c, const char *name, const char *r, const int *argv,
                                int nint, int ob, int rest, int handle, Buf *b) {
  int file = ++g_tmp, args[3];
  buf_puts(b, "({ "); emit_root_ptr(b, "sp_File", file, r, " ");
  Buf *saved_pre = g_pre;
  g_pre = b;
  for (int k = 0; k <= nint; k++)
    args[k] = hold_operand(c, k < nint ? argv[k] : ob, TY_POLY, 1, ++g_tmp, 1, " ", b);
  g_pre = saved_pre;
  buf_printf(b, "if (!_t%d) sp_nil_recv(\"%s\"); ", file, name);
  int length = ++g_tmp;
  buf_printf(b, "sp_int _t%d = ", length);
  if (rest) buf_printf(b, "sp_poly_nil_p(_t%d) ? 0 : ", args[0]);
  if (nint == 2) {
    int offset = ++g_tmp;
    buf_printf(b, "sp_poly_arg_int_chk_w(_t%d, 0); sp_int _t%d = sp_poly_arg_int_chk_w(_t%d, 2); ",
               args[0], offset, args[1]);
    emit_pread_buffer_result(file, length, offset, args[2], handle, b);
    return;
  }
  buf_printf(b, "sp_poly_arg_int_chk(_t%d); ", args[0]);
  int result = ++g_tmp;
  buf_printf(b, "sp_String *_t%d = sp_io_read_buffer(_t%d, _t%d, _t%d, ",
             result, file, length, args[1]);
  if (rest) buf_printf(b, "1, sp_poly_nil_p(_t%d), 0); ", args[0]);
  else buf_printf(b, "0, 0, %d); ", is_io_sysread(name));
  if (handle) buf_printf(b, "_t%d; })", result);
  else buf_printf(b, "sp_String_cstr_nil(_t%d); })", result);
}

/* Can IO#reopen's argument be an IO without being one statically? A boxed
   value, or a program object whose #to_io the runtime dispatches
   (cplan_to_io_hook). */
static int reopen_arg_may_be_io(Compiler *c, int arg) {
  if (yield_site_type(c, arg) == TY_POLY) return 1;
  TyKind t = repr_as_ty(c, arg);
  int cid = ty_is_object(t) ? ty_object_class(t) : -1;
  return cid >= 0 && !c->classes[cid].is_native_class && cplan_to_io_hook(c, ic_operand_host(c, arg), arg, cid).mi >= 0;
}

/* reopen(other) on the handle text r: the IO other is or answers, else
   other as a path. With a mode CRuby reads the argument as a path only, so
   that form stays with the path arm. */
static void emit_io_reopen_poly(Compiler *c, const char *r, int arg, Buf *b) {
  buf_printf(b, "sp_File_reopen_poly(%s, ", r); emit_boxed(c, arg, b); buf_puts(b, ")");
}


/* `io.read(len)` on the receiver text r. read(nil) is read with no length:
   the rest of the stream. A length that may be nil -- boxed, or an
   Integer-or-nil (`def read(len = nil)` handing its parameter on) -- picks
   between the two at run time; the strict Integer slot raised TypeError for
   its nil. */
static void emit_io_read_len_call(Compiler *c, const char *r, int len, Buf *b) {
  Repr lt0r = repr_of(c, len);
  TyKind lt0 = lt0r.as_ty;
  if (lt0 == TY_NIL) {
    buf_puts(b, "({ (void)("); emit_expr_for_effect(c, len, b);
    buf_printf(b, "); sp_File_read(%s); })", r);
  }
  else if (lt0r.kind == RK_BOXED) {
    int tl = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tl); emit_boxed(c, len, b);
    buf_printf(b, "; _t%d.tag == SP_TAG_NIL ? sp_File_read(%s) : sp_File_read_n(%s, sp_poly_arg_int_chk(_t%d)); })",
               tl, r, r, tl);
  }
  else if (lt0 == TY_INT && repr_has_opt(c, len)) {
    int tl = ++g_tmp;
    buf_printf(b, "({ sp_oint _t%d = ", tl); emit_oint_expr(c, len, TY_INT, b);
    buf_printf(b, "; _t%d.nil ? sp_File_read(%s) : sp_File_read_n(%s, _t%d.v); })", tl, r, r, tl);
  }
  else { buf_printf(b, "sp_File_read_n(%s, ", r); emit_int_expr(c, len, b); buf_puts(b, ")"); }
}

/* The separator, the limit and `chomp:` of a line reader whose arguments a
   splat or a `**` carries, or that come boxed (io_line_args_spread), into _t<ls>, _t<ll> and
   _t<lc>: the positional ones are gathered into a list and read as CRuby
   reads them (sp_io_line_args), and `chomp:` is looked up in the call's
   keywords merged in order. A limit of 0 is ArgumentError naming `who`;
   with no `who` (gets, readline) _t<ll> is an sp_oint, nil for no limit. */
static void emit_io_line_args_spread(Compiler *c, const int *argv, int argc, int ls, int ll, int lc,
                                     const char *who, Buf *b) {
  const NodeTable *nt = c->nt;
  int tpa = ++g_tmp, kwh = -1;
  emit_root_new(b, "sp_PolyArray", tpa, " ");
  if (nt_argv_kwh(nt, argv, argc) >= 0) kwh = argv[argc - 1];
  emit_push_arg_list(c, argv, kwh >= 0 ? argc - 1 : argc, tpa, b);
  /* every argument is evaluated before any of them is checked */
  int th = ++g_tmp, any = kwh >= 0 ? poly_kw_any_key(c, kwh) : 0;
  if (kwh >= 0) emit_poly_kw_all(c, kwh, th, any, 1, b);
  emit_root_cstr(b, ls, NULL, " ");
  if (who)
    buf_printf(b, "sp_int _t%d = 0; sp_bool _t%dz = sp_io_line_args(_t%d, &_t%d, &_t%d, \"%s\"); _t%d = sp_strface_bc_bytes(_t%d); ",
               ll, ll, tpa, ls, ll, who, ls, ls);
  else
    buf_printf(b, "sp_oint _t%d = sp_io_gets_args(_t%d, &_t%d); ", ll, tpa, ls);
  buf_printf(b, "sp_bool _t%d = 0; ", lc);
  if (kwh >= 0) {
    int chs = comp_sym_intern(c, "chomp");
    if (any)
      buf_printf(b, "if (sp_PolyPolyHash_has_key(_t%d, sp_box_sym((sp_sym)%d))) "
                    "_t%d = sp_poly_truthy(sp_PolyPolyHash_get(_t%d, sp_box_sym((sp_sym)%d))); ",
                 th, chs, lc, th, chs);
    else
      buf_printf(b, "if (sp_SymPolyHash_has_key(_t%d, (sp_sym)%d)) "
                    "_t%d = sp_poly_truthy(sp_SymPolyHash_get(_t%d, (sp_sym)%d)); ",
                 th, chs, lc, th, chs);
  }
}

/* gets / readline on the handle in _t<rf>, rooted across its arguments,
   which a splat or a `**` carries (emit_io_line_args_spread): the limit
   readers take its sp_oint limit, an explicit 0 apart from none. */
static void emit_io_line_read_spread(Compiler *c, const char *name, int rf, const int *argv, int argc, Buf *b) {
  int ls = ++g_tmp, ll = ++g_tmp, lc = ++g_tmp;
  buf_printf(b, "SP_GC_ROOT(_t%d); ", rf);
  emit_io_line_args_spread(c, argv, argc, ls, ll, lc, NULL, b);
  buf_printf(b, "sp_File_%s(_t%d, _t%d, _t%d, _t%d)", io_line_reader(name, 1), rf, ls, ll, lc);
}

/* readlines on the handle in _t<rf>, already rooted, its arguments read the
   same way. */
static void emit_io_readlines_spread(Compiler *c, int rf, const int *argv, int argc, Buf *b) {
  int ls = ++g_tmp, ll = ++g_tmp, lc = ++g_tmp, tr = ++g_tmp, tn = ++g_tmp;
  emit_io_line_args_spread(c, argv, argc, ls, ll, lc, "readlines", b);
  buf_printf(b, "sp_StrArray *_t%d = sp_StrArray_new(); SP_GC_ROOT(_t%d); const char *_t%d; "
                "while ((_t%d = sp_File_gets_sep(_t%d, _t%d, _t%d, _t%d)) != NULL) ",
             tr, tr, tn, tn, rf, ls, ll, lc);
  char ln[24]; snprintf(ln, sizeof ln, "_t%d", tn);
  emit_kind_push(c, b, "Str", tr, ln);
  buf_printf(b, "; _t%d", tr);
}

static int emit_io_read_outbuf(Compiler *c, const char *name, const char *r, const int *argv,
                               int nint, int ob, int rest, Buf *b) {
  TyKind bt = repr_as_ty(c, ob);
  int boxed = repr_of(c, ob).kind == RK_BOXED;
  if (!boxed && (ty_is_string(bt))) return 0;
  emit_io_read_buffer(c, name, r, argv, nint, ob, rest, 0, b);
  return 1;
}

/* The nonblocking fill row, with its optional exception keyword. The
   output buffer occupies the same positional slot in both result forms. */
static int io_read_nonblock_outbuf(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!is_nonblock_io(name) || io_output_buffer_pos(name) != 1) return 0;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (argc < 2 || nt_kind(nt, argv[1]) == NK_KeywordHashNode) return 0;
  if (argc == 3 && nt_kind(nt, argv[2]) == NK_KeywordHashNode) {
    int nk = 0;
    nt_arr(nt, argv[2], "elements", &nk);
    if (nk != 1 || kwh_lookup(nt, argv[2], "exception") < 0) return 0;
  }
  else if (argc != 2) return 0;
  if (recv < 0 || nt_ref(nt, id, "block") >= 0 || nt_argv_has_splat(nt, argv, argc)) return 0;
  Repr rr = repr_of(c, recv);
  if (rr.as_ty != TY_IO && rr.kind != RK_BOXED) return 0;
  /* Native classes can also define this method in Ruby (StringIO).
     Those arms are not included in cplan_targets. */
  if (rr.kind == RK_BOXED && cplan_boxed_own_arm(c, name, argc)) return 0;
  int targets[CPT_MAX];
  return g_arm.builtin_arm || cplan_targets(c, id, targets, CPT_MAX) == 0;
}

/* Evaluate the buffer before the keyword. The runtime fills the held
   String and returns it on success, even when #to_str provided it. */
static void emit_io_read_nonblock_buffer(Compiler *c, int id, int handle, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc = 0, recv = nt_ref(nt, id, "receiver");
  const int *argv = call_args(nt, id, &argc);
  int nodes[] = {recv, argv[0], argv[1], argc == 3 ? kwh_lookup(nt, argv[2], "exception") : -1};
  int held[4];
  buf_puts(b, "({ ");
  Buf *saved_pre = g_pre;
  g_pre = b;
  for (int i = 0; i <= argc; i++)
    held[i] = hold_operand(c, nodes[i], TY_POLY, 1, ++g_tmp, 1, " ", b);
  g_pre = saved_pre;
  int file = ++g_tmp, length = ++g_tmp, result = ++g_tmp, eof = ++g_tmp;
  buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"read_nonblock\"); SP_GC_ROOT(_t%d); "
                "sp_int _t%d = sp_poly_arg_int_chk(_t%d); sp_bool _e%d; "
                "sp_String *_t%d = sp_io_read_nonblock_buffer(_t%d, _t%d, _t%d, ",
             file, held[0], file, length, held[1], eof, result, file, length, held[2]);
  if (argc == 3) buf_printf(b, "&_t%d", held[3]);
  else buf_puts(b, "NULL");
  buf_printf(b, ", &_e%d); ", eof);
  if (handle) buf_printf(b, "_t%d; })", result);
  else if (repr_of(c, id).kind == RK_BOXED)
    buf_printf(b, "_t%d ? sp_strface_box_h(_t%d) : (_e%d ? sp_box_nil() : sp_box_sym(sp_sym_intern(\"wait_readable\"))); })",
               result, result, eof);
  else buf_printf(b, "sp_strbuf_read(_t%d); })", result);
}

/* The runtime entry a one-argument readpartial or sysread reads through:
   each checks its length first, as CRuby does (ArgumentError for a
   negative one, in that method's words); every emitter of the call asks
   here. */
const char *io_readpartial_entry(const char *name) {
  return sp_streq(name, "readpartial") ? "sp_File_readpartial_checked" : "sp_File_sysread_checked";
}

/* The runtime entry pread(len, offset) reads through: the two-argument form
   checks its length first (ArgumentError for a negative one, as CRuby);
   every emitter of a pread without an output buffer asks here. */
static const char *io_pread_entry(int argc) {
  return argc == 2 ? "sp_File_pread_checked" : "sp_File_pread";
}

int emit_io_read_nonblock_outbuf(Compiler *c, int id, Buf *b) {
  if (!io_read_nonblock_outbuf(c, id)) return 0;
  emit_io_read_nonblock_buffer(c, id, native_handle_wanted(c, id), b);
  return 1;
}

/* A native IO fill row answers its supplied String or a new String
   when its buffer argument is nil. */
int strbuf_io_outbuf(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return -1;
  const char *name = nt_str(nt, id, "name");
  int ob = io_output_buffer_pos(name);
  if (ob < 0) return -1;
  if (is_nonblock_io(name)) return io_read_nonblock_outbuf(c, id) ? ob : -1;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (recv < 0 || argc != ob + 1 || nt_ref(nt, id, "block") >= 0 || nt_argv_has_splat(nt, argv, argc)) return -1;
  Repr rr = repr_of(c, recv);
  if (rr.as_ty != TY_IO && rr.kind != RK_BOXED) return -1;
  int targets[CPT_MAX];
  if (rr.kind == RK_BOXED && !g_arm.builtin_arm && cplan_boxed_own_arm(c, name, argc)) return -1;
  return g_arm.builtin_arm || cplan_targets(c, id, targets, CPT_MAX) == 0 ? ob : -1;
}

/* Hold each operand before dispatch, including a boxed receiver. The
   existing read helper fills the buffer and answers its handle here. */
int emit_strbuf_io_read(Compiler *c, int id, Buf *b) {
  if (io_read_nonblock_outbuf(c, id)) {
    emit_io_read_nonblock_buffer(c, id, 1, b);
    return 1;
  }
  int ob = strbuf_io_outbuf(c, id);
  if (ob < 0) return 0;
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  const char *name = nt_str(nt, id, "name");
  int rest = ob == 1 && is_io_read(name);
  buf_puts(b, "({ ");
  Buf *saved_pre = g_pre;
  g_pre = b;
  int tr = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
  int held[3];
  for (int i = 0; i < argc; i++)
    held[i] = hold_operand(c, argv[i], TY_POLY, 1, ++g_tmp, 1, " ", b);
  g_pre = saved_pre;
  ViewMark args = view_mark();
  for (int i = 0; i < argc; i++)
    view_bind_typed_temp(c, argv[i], held[i], TY_POLY);
  char r[128];
  snprintf(r, sizeof r, "sp_poly_as_io(_t%d, \"%s\")", tr, name);
  emit_io_read_buffer(c, name, r, argv, ob, argv[ob], rest, 1, b);
  view_unwind(args);
  buf_puts(b, "; })");
  return 1;
}

static void emit_io_read_overcount(Compiler *c, const char *name, const char *r, const int *argv, int argc,
                                   const char *expected, Buf *b);

/* An address argument as its packed sockaddr: a String, or the bytes of an
   Addrinfo (sp_sock_addr_arg) */
static void emit_sockaddr_expr(Compiler *c, int node, Buf *b) {
  TyKind t = repr_as_ty(c, node);
  if (t != TY_ADDRINFO && t != TY_POLY) { emit_str_expr(c, node, b); return; }
  buf_puts(b, "sp_sock_addr_arg("); emit_boxed(c, node, b); buf_puts(b, ")");
}

/* send(data, flags[, dest_sockaddr | host, port]) of the socket in C
   expression r: the typed arm's, and a boxed receiver's when its value is a
   socket (emit_dynamic_send). The flags reach send(2) / sendto(2). A packed
   sockaddr goes to sendto(2) as it is, with no name to resolve; it is held
   rooted beside the payload, as its expression can allocate. */
void emit_io_socket_send_call(Compiler *c, const char *r, int argc, const int *argv, Buf *b) {
  int tsd = ++g_tmp;
  buf_printf(b, "({ const char *_t%d = ", tsd); emit_str_expr(c, argv[0], b);
  if (argc == 3) {
    int tsa = ++g_tmp;
    buf_printf(b, "; SP_GC_ROOT_STR(_t%d); const char *_t%d = ", tsd, tsa);
    TyKind to = repr_as_ty(c, argv[2]);
    if (to == TY_ADDRINFO) emit_sockaddr_expr(c, argv[2], b);
    else if (to == TY_POLY) {   /* (a nil among the values is no destination) */
      int tv = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, argv[2], b);
      buf_printf(b, "; _t%d.tag == SP_TAG_NIL ? (const char *)0 : sp_sock_addr_arg(_t%d); })", tv, tv);
    }
    else emit_str_expr_nilable(c, argv[2], b);
    buf_printf(b, "; SP_GC_ROOT_STR(_t%d); sp_sock_send_sa(%s, _t%d, (sp_int)sp_str_byte_len(_t%d), ",
               tsa, r, tsd, tsd);
    emit_int_expr(c, argv[1], b);
    buf_printf(b, ", _t%d); })", tsa);
    return;
  }
  buf_printf(b, "; sp_sock_send(%s, _t%d, (sp_int)sp_str_byte_len(_t%d), ", r, tsd, tsd);
  emit_int_expr(c, argv[1], b); buf_puts(b, ", ");
  if (argc == 4) { emit_str_expr(c, argv[2], b); buf_puts(b, ", "); emit_int_expr(c, argv[3], b); }
  else buf_puts(b, "NULL, 0");
  buf_puts(b, "); })");
}

/* IO#raw / IO#noecho's mode switch and restore (desugar_io_console_modes),
   shared by the typed and boxed IO arms. */
static void emit_io_tty_ctl(Compiler *c, const char *fn1, const char *fn4, const char *r,
                            int argc, const int *argv, Buf *b) {
  buf_printf(b, "%s(%s, ", argc == 4 ? fn4 : fn1, r);
  for (int k = 0; k < argc; k++) { if (k) buf_puts(b, ", "); emit_int_expr(c, argv[k], b); }
  buf_puts(b, ")");
}

/* Boolean flag writer (do_not_reverse_lookup=, autoclose=, close_on_exec=,
   sync=): answers its argument; only its truth sets the flag. When root is
   nonzero, r is a temp name rooted before evaluating val. */
static void emit_io_bool_setter(Compiler *c, int id, const char *r, const char *fn, int root, int val, Buf *b) {
  int ts3 = ++g_tmp;
  if (root) buf_printf(b, "SP_GC_ROOT(%s); ", r);
  buf_printf(b, "sp_RbVal _t%d = ", ts3);
  emit_boxed(c, val, b);
  buf_printf(b, "; %s(%s, sp_poly_truthy(_t%d)); ", fn, r, ts3);
  emit_unbox_or_keep(c, repr_as_ty(c, id), ts3, b);
  buf_puts(b, "; })");
}

typedef enum {
  SOCK_OP_BIND, SOCK_OP_CONNECT, SOCK_OP_LISTEN, SOCK_OP_RECV_NB,
  SOCK_OP_ADDR_OBJ, SOCK_OP_GETNAME, SOCK_OP_CONNECT_NB, SOCK_OP_SETSOCKOPT,
  SOCK_OP_GETSOCKOPT, SOCK_OP_RECV, SOCK_OP_SEND, SOCK_OP_ACCEPT,
  SOCK_OP_ACCEPT_NB, SOCK_OP_ADDR_ARR, SOCK_OP_DNRL, SOCK_OP_SET_DNRL,
  SOCK_OP_SHUTDOWN, SOCK_OP_LIST, SOCK_OP_SYSACCEPT,
} SockOp;

typedef struct { const char *name; SockOp op; const char *fn; int flag; } SockArm;

/* A SOCK_OP_LIST row's flag: the keywords its call takes (scm_rights:,
   exception:), and whether it sends, answering a byte count */
enum { SOCK_LIST_RIGHTS = 1, SOCK_LIST_EXC = 2, SOCK_LIST_SEND = 4 };

static const SockArm *sock_arm_find(const char *name) {
  static const SockArm tbl[] = {
    { "bind",                   SOCK_OP_BIND,       "sp_sock_bind",    0 },
    { "connect",                SOCK_OP_CONNECT,    "sp_sock_connect", 0 },
    { "listen",                 SOCK_OP_LISTEN,     "sp_sock_listen",  0 },
    { "recv_nonblock",          SOCK_OP_RECV_NB,    NULL,              0 },
    { "local_address",          SOCK_OP_ADDR_OBJ,   "sp_sock_address", 0 },
    { "remote_address",         SOCK_OP_ADDR_OBJ,   "sp_sock_address", 1 },
    { "connect_address",        SOCK_OP_ADDR_OBJ,   "sp_sock_address", 2 },
    { "getsockname",            SOCK_OP_GETNAME,    "sp_sock_getname", 0 },
    { "getpeername",            SOCK_OP_GETNAME,    "sp_sock_getname", 1 },
    { "connect_nonblock",       SOCK_OP_CONNECT_NB, NULL,              0 },
    { "setsockopt",             SOCK_OP_SETSOCKOPT, NULL,              0 },
    { "getsockopt",             SOCK_OP_GETSOCKOPT, NULL,              0 },
    { "recv",                   SOCK_OP_RECV,       "recv",            0 },
    { "recvfrom",               SOCK_OP_RECV,       "recvfrom",        0 },
    { "send",                   SOCK_OP_SEND,       NULL,              0 },
    { "accept",                 SOCK_OP_ACCEPT,     NULL,              0 },
    { "accept_nonblock",        SOCK_OP_ACCEPT_NB,  NULL,              0 },
    { "sysaccept",              SOCK_OP_SYSACCEPT,  NULL,              0 },
    { "addr",                   SOCK_OP_ADDR_ARR,   NULL,              0 },
    { "peeraddr",               SOCK_OP_ADDR_ARR,   NULL,              1 },
    { "do_not_reverse_lookup",  SOCK_OP_DNRL,       NULL,              0 },
    { "do_not_reverse_lookup=", SOCK_OP_SET_DNRL,   NULL,              0 },
    { "shutdown",               SOCK_OP_SHUTDOWN,   NULL,              0 },
    { "recvfrom_nonblock",      SOCK_OP_LIST,       "sp_sock_recvfrom_nb_args", SOCK_LIST_EXC },
    { "recvmsg",                SOCK_OP_LIST,       "sp_sock_recvmsg_args", SOCK_LIST_RIGHTS },
    { "recvmsg_nonblock",       SOCK_OP_LIST,       "sp_sock_recvmsg_nb_args", SOCK_LIST_RIGHTS | SOCK_LIST_EXC },
    { "sendmsg",                SOCK_OP_LIST,       "sp_sock_sendmsg_args", SOCK_LIST_SEND },
    { "sendmsg_nonblock",       SOCK_OP_LIST,       "sp_sock_sendmsg_nb_args", SOCK_LIST_SEND | SOCK_LIST_EXC },
  };
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
    if (sp_streq(name, tbl[i].name)) return &tbl[i];
  return NULL;
}

/* send as a socket writes: at the typed arm's arities, with a flags argument
   that is an Integer literal or a constant path, and no Symbol payload (a
   method's name for Object#send) */
static int socket_send_call(const NodeTable *nt, const SockArm *sa, int argc, const int *argv) {
  if (!sa || sa->op != SOCK_OP_SEND || !is_socket_send_argc(argc) || nt_argv_has_splat(nt, argv, argc)) return 0;
  NodeKind flags = nt_kind(nt, argv[1]);
  return (flags == NK_IntegerNode || flags == NK_ConstantPathNode) && nt_kind(nt, argv[0]) != NK_SymbolNode;
}

/* The socket calls emit_io_socket_opt_call answers, at the arities it does */
static int boxed_socket_opt(const NodeTable *nt, const SockArm *sa, int argc, const int *argv) {
  if (!sa) return 0;
  /* (keywords alone, `tls.connect_nonblock(exception: false)`, are an
     SSLSocket's call or a computed send's arm: no address to connect to) */
  int pos = argc - (nt_argv_kwh(nt, argv, argc) >= 0);
  switch (sa->op) {
  case SOCK_OP_CONNECT_NB: return pos >= 1 && argc <= 3;
  case SOCK_OP_SETSOCKOPT: return argc == 3 || (argc >= 1 && argc <= 2 && pos == argc && !nt_argv_has_splat(nt, argv, argc));
  case SOCK_OP_GETSOCKOPT: return argc == 2;
  default: return 0;
  }
}

/* The `exception:` switch of a *_nonblock call, as the runtime's exc
   argument, into x: 1 with none or a literal true, 0 for a literal false,
   and otherwise the value read at run time (sp_nonblock_exc), which IO's
   read_nonblock and write_nonblock take as true or false alone and the
   socket calls as false or anything else. Answers whether the call may
   answer the wait marker rather than raise, as an_nonblock_no_exception
   types it: the boxed form.
   A switch read at run time is an argument CRuby evaluates after the
   positional operands and before the call converts any of them, and its
   check comes after theirs. So pre then takes, in that order, the operands'
   values (argv[0..strlen(conv))), the switch's, each operand's conversion
   (conv[i]: 'i' an Integer, 's' a String, 'a' an address, 'w'
   write_nonblock's data) and the
   switch's, and op[i] names the converted operand ('w': its bytes and
   their count, for sp_sock_write_nb_n). With a literal switch
   or none, or no operand to order it after, pre stays empty and op[i] is
   "": the call converts in place. */
static int emit_nonblock_exc(Compiler *c, const NodeTable *nt, const char *name, const int *argv, int argc,
                             const char *conv, char op[][32], Buf *pre, Buf *x) {
  int kwh = nt_argv_kwh(nt, argv, argc);
  int e = kwh >= 0 ? kwh_lookup(nt, kwh, "exception") : -1;
  int npos = (int)strlen(conv), held[2], tsw, tx;
  for (int i = 0; i < npos; i++) op[i][0] = 0;
  if (e < 0 || nt_kind(nt, e) == NK_TrueNode) { buf_puts(x, "1"); return 0; }
  if (nt_kind(nt, e) == NK_FalseNode) { buf_puts(x, "0"); return 1; }
  if (npos == 0) {
    buf_puts(x, "sp_nonblock_exc(");
    emit_boxed(c, e, x);
    buf_printf(x, ", %d)", is_nonblock_io(name));
    return 1;
  }
  for (int i = 0; i < npos; i++) held[i] = hold_operand(c, argv[i], TY_POLY, 1, ++g_tmp, 1, " ", pre);
  tsw = hold_operand(c, e, TY_POLY, 1, ++g_tmp, 1, " ", pre);
  for (int i = 0; i < npos; i++) {
    int t = ++g_tmp;
    if (conv[i] == 'i') buf_printf(pre, "sp_int _t%d = sp_poly_arg_int_chk(_t%d); ", t, held[i]);
    else if (conv[i] == 'w') {
      int tn = ++g_tmp;
      buf_printf(pre, "size_t _t%d; const char *_t%d = sp_poly_to_s_bytes(_t%d, &_t%d); SP_GC_ROOT(_t%d); ",
                 tn, t, held[i], tn, t);
      snprintf(op[i], 32, "_t%d, _t%d", t, tn);
      continue;
    }
    else buf_printf(pre, "const char *_t%d = %s(_t%d); SP_GC_ROOT(_t%d); ", t,
                    conv[i] == 'a' ? "sp_sock_addr_arg" : "sp_poly_arg_str_chk", held[i], t);
    snprintf(op[i], 32, "_t%d", t);
  }
  tx = ++g_tmp;
  buf_printf(pre, "sp_bool _t%d = sp_nonblock_exc(_t%d, %d); ", tx, tsw, is_nonblock_io(name));
  buf_printf(x, "_t%d", tx);
  return 1;
}

/* An operand of a *_nonblock call: the converted temp emit_nonblock_exc
   named, or the conversion in place */
static void emit_nonblock_operand(Compiler *c, const char *op, int node, char conv, Buf *b) {
  if (op[0]) buf_puts(b, op);
  else if (conv == 'i') emit_int_expr(c, node, b);
  else emit_str_expr(c, node, b);
}

/* write_nonblock's entry and data, up to the exc argument: a String keeps its
   byte length, a boxed operand its bytes past a NUL (op names them once
   converted), and anything else goes through to_s, whose static class and
   symbol names carry no marker byte */
static void emit_write_nb_head(Compiler *c, const char *io, const char *op, int node, Buf *b) {
  Repr r = repr_of(c, node);
  if (op[0]) buf_printf(b, "sp_sock_write_nb_n(%s, %s", io, op);
  else if (r.kind == RK_BOXED) {
    buf_printf(b, "sp_sock_write_nb_poly(%s, ", io);
    emit_boxed(c, node, b);
  }
  else {
    int str = ty_is_string(r.as_ty);
    buf_printf(b, "%s(%s, ", str ? "sp_sock_write_nb_bin" : "sp_sock_write_nb", io);
    emit_to_s_expr(c, node, b);
  }
}

/* A setsockopt or getsockopt level: an Integer as given, a Symbol or String
   name through sp_sock_level_arg */
static void emit_sockopt_level(Compiler *c, int node, Buf *b) {
  if (repr_as_ty(c, node) == TY_INT) { emit_int_expr(c, node, b); return; }
  buf_puts(b, "sp_sock_level_arg("); emit_boxed(c, node, b); buf_puts(b, ")");
}
/* An option name at the level in temp tl: an Integer as given, a Symbol or
   String name through sp_sock_optname_arg */
static void emit_sockopt_optname(Compiler *c, int tl, int node, Buf *b) {
  if (repr_as_ty(c, node) == TY_INT) { emit_int_expr(c, node, b); return; }
  buf_printf(b, "sp_sock_optname_arg(_t%d, ", tl); emit_boxed(c, node, b); buf_puts(b, ")");
}
/* Does a shutdown direction convert through sp_sock_shutdown_arg? An
   Integer that cannot be nil is passed as given; a nilable Integer (nil
   is SHUT_RDWR), a Symbol and a String convert. */
static int shutdown_how_converts(Compiler *c, int node) {
  Repr r = repr_of(c, node);
  return !(r.as_ty == TY_INT && r.kind != RK_OPT);
}
/* A shutdown direction: an Integer as given, a nilable Integer, a Symbol
   or a String name through sp_sock_shutdown_arg */
static void emit_shutdown_how(Compiler *c, int node, Buf *b) {
  if (!shutdown_how_converts(c, node)) { emit_int_expr(c, node, b); return; }
  buf_puts(b, "sp_sock_shutdown_arg("); emit_boxed(c, node, b); buf_puts(b, ")");
}

/* connect_nonblock, setsockopt and getsockopt of the socket in C expression
   r: the typed arm's, and a socket read back out of a container (a boxed
   handle) answers the same way. Returns 1 when it emitted the call. */
static int emit_io_socket_opt_call(Compiler *c, const NodeTable *nt, const SockArm *sa, const char *r,
                                   int argc, const int *argv, Buf *b) {
  if (!sa) return 0;
  switch (sa->op) {
  case SOCK_OP_CONNECT_NB: {
    int kwh9 = nt_argv_kwh(nt, argv, argc);
    int pos9 = kwh9 >= 0 ? argc - 1 : argc;
    Buf x = {0}, pre = {0};
    char op[2][32];
    int no_exc = (pos9 == 1 || pos9 == 2) &&
                 emit_nonblock_exc(c, nt, sa->name, argv, argc, pos9 == 1 ? "a" : "si", op, &pre, &x);
    if (pos9 == 1) {
      /* 1-arg form: a packed sockaddr String. Mirror the 2-arg
         shape: `exception: false` swaps the IO::WaitWritable raise
         for the :wait_writable symbol so polling loops can stay
         non-raising. */
      int ts = ++g_tmp;
      if (no_exc) {
        int tn = ++g_tmp;
        buf_printf(b, "({ %sconst char *_t%d = ", pre.p ? pre.p : "", ts);
        if (op[0][0]) buf_puts(b, op[0]); else emit_sockaddr_expr(c, argv[0], b);
        buf_printf(b, "; sp_oint _n%d = sp_sock_connect_nb_sa(%s, _t%d,", tn, r, ts);
        buf_printf(b, " (sp_int)sp_str_byte_len(_t%d), %s);", ts, x.p);
        buf_printf(b, " _n%d.nil", tn);
        buf_printf(b, " ? sp_box_sym(sp_sym_intern(\"wait_writable\"))");
        buf_printf(b, " : sp_box_int(_n%d.v); })", tn);
      }
      else {
        buf_printf(b, "({ const char *_t%d = ", ts);
        emit_sockaddr_expr(c, argv[0], b);
        buf_printf(b, "; sp_sock_connect_nb_sa(%s, _t%d,"
                      " (sp_int)sp_str_byte_len(_t%d), 1).v; })",   /* exception: true never answers nil */
                      r, ts, ts);
      }
      free(x.p); free(pre.p);
      return 1;
    }
    if (pos9 == 2) {
      if (no_exc) {
        int tw = ++g_tmp;
        buf_printf(b, "({ %ssp_oint _t%d = sp_sock_connect_nb(%s, ", pre.p ? pre.p : "", tw, r);
        emit_nonblock_operand(c, op[0], argv[0], 's', b); buf_puts(b, ", ");
        emit_nonblock_operand(c, op[1], argv[1], 'i', b);
        buf_printf(b, ", %s); _t%d.nil"
                      " ? sp_box_sym(sp_sym_intern(\"wait_writable\")) : sp_box_int(_t%d.v); })", x.p, tw, tw);
      }
      else {
        buf_printf(b, "sp_sock_connect_nb(%s, ", r); emit_str_expr(c, argv[0], b);
        buf_puts(b, ", "); emit_int_expr(c, argv[1], b); buf_puts(b, ", 1).v");
      }
      free(x.p); free(pre.p);
      return 1;
    }
    return 0;
  }
  /* the receiver first, held rooted: a Symbol or String level or option
     name converts through a call that can allocate */
  case SOCK_OP_SETSOCKOPT:
  case SOCK_OP_GETSOCKOPT: {
    int is_set = sa->op == SOCK_OP_SETSOCKOPT;
    /* setsockopt(option), a Socket::Option, and the count CRuby refuses */
    if (is_set && boxed_socket_opt(nt, sa, argc, argv) && argc < 3) {
      int file = ++g_tmp, arg[2];
      buf_puts(b, "({ "); emit_root_ptr(b, "sp_File", file, r, " ");
      Buf *saved_pre = g_pre;
      g_pre = b;
      for (int i = 0; i < argc; i++)
        arg[i] = hold_operand(c, argv[i], TY_POLY, 1, ++g_tmp, 1, " ", b);
      g_pre = saved_pre;
      if (argc == 1) buf_printf(b, "sp_sock_setsockopt_option(_t%d, _t%d); })", file, arg[0]);
      else buf_printf(b, "(void)_t%d; (void)_t%d; sp_raise_cls(\"ArgumentError\", "
                         "\"wrong number of arguments (given 2, expected 3)\"); (sp_int)0; })", arg[0], arg[1]);
      return 1;
    }
    if (argc != (is_set ? 3 : 2)) return 0;
    TyKind level = repr_as_ty(c, argv[0]), opt = repr_as_ty(c, argv[1]);
    if (level == TY_POLY || opt == TY_POLY || ty_is_object(level) || ty_is_object(opt) ||
        (is_set && repr_as_ty(c, argv[2]) != TY_INT)) {
      int file = ++g_tmp, arg[3], lv = ++g_tmp, key = ++g_tmp;
      buf_puts(b, "({ "); emit_root_ptr(b, "sp_File", file, r, " ");
      Buf *saved_pre = g_pre;
      g_pre = b;
      for (int i = 0; i < argc; i++)
        arg[i] = hold_operand(c, argv[i], TY_POLY, 1, ++g_tmp, 1, " ", b);
      g_pre = saved_pre;
      buf_printf(b, "SP_IO_OPEN(_t%d); sp_int _t%d = sp_sock_level_arg(_t%d); ", file, lv, arg[0]);
      buf_printf(b, "sp_int _t%d = sp_sock_optname_arg(_t%d, _t%d); ", key, lv, arg[1]);
      if (!is_set) buf_printf(b, "sp_sock_getsockopt(_t%d, _t%d, _t%d); })", file, lv, key);
      else buf_printf(b, "sp_sock_setsockopt_poly(_t%d, _t%d, _t%d, _t%d); })", file, lv, key, arg[2]);
      return 1;
    }
    int tl = ++g_tmp, tf = ++g_tmp;
    buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_int _t%d = ", tf, r, tf, tl);
    emit_sockopt_level(c, argv[0], b);
    buf_printf(b, "; sp_sock_%s(_t%d, _t%d, ", sa->name, tf, tl);
    emit_sockopt_optname(c, tl, argv[1], b);
    if (is_set) {
      buf_puts(b, ", ");
      emit_int_expr(c, argv[2], b);
    }
    buf_puts(b, "); })");
    return 1;
  }
  default: return 0;
  }
}

/* The socket reads emit_io_socket_recv_call answers, at the arities it
   does: a length, and optionally recvfrom(2)'s flags */
static int socket_recv_call(const SockArm *sa, int argc) {
  return sa && sa->op == SOCK_OP_RECV && (argc == 1 || argc == 2);
}

/* recv and recvfrom of the socket in C expression r, up to the length node
   argv[0], with the flags node argv[1] when argc is 2: the typed arm's, and
   a socket a block or a thread takes as its parameter (a boxed handle)
   answers the same way. */
static void emit_io_socket_recv_call(Compiler *c, const char *name, const char *r,
                                     int argc, const int *argv, Buf *b) {
  if (argc == 1) {
    buf_printf(b, "sp_sock_%s(%s, ", name, r);
    emit_int_expr(c, argv[0], b);
    buf_puts(b, ")");
    return;
  }
  /* the length before the flags, as Ruby evaluates them */
  int tl = ++g_tmp, tf = ++g_tmp;
  buf_printf(b, "({ sp_int _t%d = ", tl); emit_int_expr(c, argv[0], b);
  buf_printf(b, "; sp_int _t%d = ", tf); emit_int_expr(c, argv[1], b);
  buf_printf(b, "; sp_sock_%s_flags(%s, _t%d, _t%d); })", name, r, tl, tf);
}

/* The socket calls emit_io_socket_call answers, at the arities it does:
   recv_nonblock takes its length and an `exception:` keyword */
static int socket_handle_call(const NodeTable *nt, const SockArm *sa, int argc, const int *argv) {
  if (!sa) return 0;
  switch (sa->op) {
  case SOCK_OP_BIND:
  case SOCK_OP_CONNECT: return argc == 2;
  case SOCK_OP_LISTEN: return argc == 1;
  case SOCK_OP_RECV_NB: return argc - (nt_argv_kwh(nt, argv, argc) >= 0) == 1;
  case SOCK_OP_ADDR_OBJ:
  case SOCK_OP_GETNAME: return argc == 0;
  default: return 0;
  }
}

/* bind, connect, listen, recv_nonblock and the two ends' addresses of the
   socket in C expression r: the typed arm's, and a socket a block or a
   thread takes as its parameter, or one read back out of a container (a
   boxed handle), answers the same way. */
/* Shared non-blocking read / recv body for both SOCK_OP_RECV_NB (is_recv=1)
   and PIO_NONBLOCK read_nonblock (is_recv=0). */
static void emit_io_read_nb_body(Compiler *c, const char *r, int arg0, const char *op0,
                                 const char *exc_expr, int is_recv, int no_exc, Buf *b) {
  if (no_exc) {
    int tw = ++g_tmp, te = ++g_tmp;
    buf_printf(b, "sp_bool _e%d; const char *_t%d = sp_sock_read_nb(%s, ", te, tw, r);
    emit_nonblock_operand(c, op0, arg0, 'i', b);
    buf_printf(b, ", %s, %d, &_e%d); _t%d ? sp_box_str_new(_t%d)"
                  " : (_e%d ? sp_box_nil() : sp_box_sym(sp_sym_intern(\"wait_readable\")))",
               exc_expr, is_recv, te, tw, tw, te);
  } else {
    buf_printf(b, "sp_sock_read_nb(%s, ", r);
    emit_int_expr(c, arg0, b);
    buf_printf(b, ", 1, %d, NULL)", is_recv);
  }
}

static void emit_io_socket_call(Compiler *c, const NodeTable *nt, const SockArm *sa, const char *r,
                                int argc, const int *argv, Buf *b) {
  switch (sa->op) {
  case SOCK_OP_BIND:
  case SOCK_OP_CONNECT:
    buf_printf(b, "%s(%s, ", sa->fn, r);
    emit_str_expr(c, argv[0], b); buf_puts(b, ", ");
    emit_int_expr(c, argv[1], b); buf_puts(b, ")");
    break;
  case SOCK_OP_LISTEN:
    buf_printf(b, "sp_sock_listen(%s, ", r); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
    break;
  case SOCK_OP_RECV_NB: {
    Buf x = {0}, pre = {0};
    char op[1][32];
    if (emit_nonblock_exc(c, nt, sa->name, argv, argc, "i", op, &pre, &x)) {
      buf_printf(b, "({ %s", pre.p ? pre.p : "");
      emit_io_read_nb_body(c, r, argv[0], op[0], x.p, 1, 1, b);
      buf_puts(b, "; })");
    } else {
      emit_io_read_nb_body(c, r, argv[0], NULL, NULL, 1, 0, b);
    }
    free(x.p); free(pre.p);
    break;
  }
  case SOCK_OP_ADDR_OBJ:
  case SOCK_OP_GETNAME:
    buf_printf(b, "%s(%s, %d)", sa->fn, r, sa->flag);
    break;
  default: break;
  }
}

/* accept_nonblock as the boxed arm takes it: bare, or with `exception:`
   alone; any other keyword stays with the general dispatch, which words it */
static int boxed_accept_nb_ok(const NodeTable *nt, const SockArm *sa, int argc, const int *argv) {
  if (!sa || sa->op != SOCK_OP_ACCEPT_NB) return 0;
  if (argc == 0) return 1;
  if (argc != 1 || nt_kind(nt, argv[0]) != NK_KeywordHashNode) return 0;
  int ne = 0; nt_arr(nt, argv[0], "elements", &ne);
  return ne == 1 && kwh_lookup(nt, argv[0], "exception") >= 0;
}

/* The socket calls whose runtime entry (sa->fn) takes its positional
   arguments as a list, which checks their count and converts them as CRuby
   does: any number of them, a splat among them, and of keywords those the
   method takes, each written as a literal key */
static int socket_list_call(const NodeTable *nt, const SockArm *sa, int argc, const int *argv) {
  if (!sa || sa->op != SOCK_OP_LIST) return 0;
  int kwh = nt_argv_kwh(nt, argv, argc), ne = 0;
  if (kwh < 0) return 1;
  nt_arr(nt, kwh, "elements", &ne);
  int known = (sa->flag & SOCK_LIST_EXC && kwh_lookup(nt, kwh, "exception") >= 0) +
              (sa->flag & SOCK_LIST_RIGHTS && kwh_lookup(nt, kwh, "scm_rights") >= 0);
  return ne > 0 && ne == known;
}

/* Is key a written after key b in the keyword hash? */
static int kw_written_after(const NodeTable *nt, int kwh, const char *a, const char *b) {
  int ne = 0;
  const int *el = nt_arr(nt, kwh, "elements", &ne);
  for (int i = 0; i < ne; i++) {
    const char *k = nt_str(nt, nt_ref(nt, el[i], "key"), "value");
    if (k && sp_streq(k, a)) return 0;
    if (k && sp_streq(k, b)) return 1;
  }
  return 0;
}

/* Such a call of the socket in C expression r. The receiver, the arguments
   and then the keywords' values are evaluated as written, each held rooted.
   A call with `exception:` may answer the wait marker, which the entry's
   flag tells; a send's answer is a count, boxed where the marker can stand
   in its place (an_nonblock_no_exception). */
static void emit_io_socket_list_call(Compiler *c, const NodeTable *nt, const SockArm *sa, const char *r,
                                     int argc, const int *argv, Buf *b) {
  int kwh = nt_argv_kwh(nt, argv, argc);
  int kw[2] = { kwh >= 0 ? kwh_lookup(nt, kwh, "scm_rights") : -1, kwh >= 0 ? kwh_lookup(nt, kwh, "exception") : -1 };
  int ts = ++g_tmp, ta = ++g_tmp, tw = ++g_tmp, tv = ++g_tmp, tk[2] = { -1, -1 };
  int send = sa->flag & SOCK_LIST_SEND, may_wait = kw[1] >= 0 && nt_kind(nt, kw[1]) != NK_TrueNode;
  buf_puts(b, "({ ");
  emit_root_ptr(b, "sp_File", ts, r, " ");
  emit_root_new(b, "sp_PolyArray", ta, " ");
  emit_push_arg_list(c, argv, kwh >= 0 ? argc - 1 : argc, ta, b);
  int swap = kw[0] >= 0 && kw[1] >= 0 && kw_written_after(nt, kwh, "scm_rights", "exception");
  for (int i = 0; i < 2; i++) {
    int k = swap ? 1 - i : i;
    if (kw[k] >= 0) tk[k] = hold_operand(c, kw[k], TY_POLY, 1, ++g_tmp, 1, " ", b);
  }
  if (sa->flag & SOCK_LIST_EXC) buf_printf(b, "sp_bool _t%d; ", tw);
  buf_printf(b, "%s _t%d = %s(_t%d, _t%d", send ? "sp_int" : "sp_RbVal", tv, sa->fn, ts, ta);
  if (sa->flag & SOCK_LIST_RIGHTS) {
    if (tk[0] >= 0) buf_printf(b, ", _t%d", tk[0]);
    else buf_puts(b, ", sp_box_bool(0)");
  }
  if (sa->flag & SOCK_LIST_EXC) {
    if (tk[1] >= 0) buf_printf(b, ", _t%d", tk[1]);
    else buf_puts(b, ", sp_box_bool(1)");
    buf_printf(b, ", &_t%d", tw);
  }
  buf_puts(b, "); ");
  if (may_wait) buf_printf(b, "_t%d ? sp_box_sym(sp_sym_intern(\"wait_%s\")) : ", tw, send ? "writable" : "readable");
  buf_printf(b, may_wait && send ? "sp_box_int(_t%d); })" : "_t%d; })", tv);
}

/* Does a boxed socket call match the poly IO arm's guard? */
static int sock_poly_matches(const NodeTable *nt, const SockArm *sa, int argc, const int *argv) {
  if (!sa || !sp_feature_required("socket")) return 0;
  int nosplat = !nt_argv_has_splat(nt, argv, argc);
  switch (sa->op) {
  case SOCK_OP_CONNECT_NB:
  case SOCK_OP_SETSOCKOPT:
  case SOCK_OP_GETSOCKOPT: return boxed_socket_opt(nt, sa, argc, argv);
  case SOCK_OP_ADDR_ARR:   return argc <= 1 && nosplat;
  case SOCK_OP_DNRL:       return argc == 0;
  case SOCK_OP_SET_DNRL:   return argc == 1;
  case SOCK_OP_ACCEPT:
  case SOCK_OP_SYSACCEPT:  return argc == 0;
  case SOCK_OP_ACCEPT_NB:  return boxed_accept_nb_ok(nt, sa, argc, argv);
  case SOCK_OP_SHUTDOWN:   return argc <= 1 && nosplat;
  case SOCK_OP_SEND:       return socket_send_call(nt, sa, argc, argv);
  case SOCK_OP_RECV:       return socket_recv_call(sa, argc) && nosplat;
  case SOCK_OP_LIST:       return socket_list_call(nt, sa, argc, argv);
  case SOCK_OP_BIND:
  case SOCK_OP_CONNECT:
  case SOCK_OP_LISTEN:
  case SOCK_OP_RECV_NB:
  case SOCK_OP_ADDR_OBJ:
  case SOCK_OP_GETNAME:    return socket_handle_call(nt, sa, argc, argv) && nosplat;
  }
  return 0;
}

/* Shared accept_nonblock emitter for boxed (in_stmt=1, r is a held temp)
   and typed (in_stmt=0, r is an expression) socket receivers. */
static void emit_io_accept_nb(Compiler *c, const NodeTable *nt, const char *name, const char *r,
                              int in_stmt, int argc, const int *argv, Buf *b) {
  Buf x = {0};
  int no_exc = emit_nonblock_exc(c, nt, name, argv, argc, "", NULL, NULL, &x);
  int sock_cls = program_makes_socket_class(c);
  if (no_exc) {
    int tw = ++g_tmp;
    if (sock_cls) {
      int ts = in_stmt ? 0 : ++g_tmp;
      char rs[32];
      if (in_stmt) snprintf(rs, sizeof rs, "%s", r);
      else { snprintf(rs, sizeof rs, "_t%d", ts); buf_printf(b, "({ sp_File *%s = %s; ", rs, r); }
      buf_printf(b, "SP_GC_ROOT(%s); sp_File *_t%d = sp_sock_accept_nb(%s, %s);"
                    " _t%d ? sp_sock_accept_answer(%s, _t%d)"
                    " : sp_box_sym(sp_sym_intern(\"wait_readable\")); })",
                 rs, tw, rs, x.p, tw, rs, tw);
    }
    else
      buf_printf(b, "%ssp_File *_t%d = sp_sock_accept_nb(%s, %s);"
                    " _t%d ? sp_box_obj(_t%d, SP_BUILTIN_IO)"
                    " : sp_box_sym(sp_sym_intern(\"wait_readable\")); })",
                 in_stmt ? "" : "({ ", tw, r, x.p, tw, tw);
  }
  else if (sock_cls) {
    int ts = in_stmt ? 0 : ++g_tmp;
    char rs[32];
    if (in_stmt) snprintf(rs, sizeof rs, "%s", r);
    else { snprintf(rs, sizeof rs, "_t%d", ts); buf_printf(b, "({ sp_File *%s = %s; ", rs, r); }
    buf_printf(b, "SP_GC_ROOT(%s); sp_sock_accept_answer(%s, sp_sock_accept_nb(%s, 1)); })", rs, rs, rs);
  }
  else buf_printf(b, "sp_sock_accept_nb(%s, 1)%s", r, in_stmt ? "; })" : "");
  free(x.p);
}

/* Socket arms emitted inside `sp_poly_as_io` for a boxed handle. */
static int emit_poly_socket_arm(Compiler *c, int id, const NodeTable *nt, const SockArm *sa,
                                int tio2, const char *tio, int argc, const int *argv, Buf *b) {
  if (!sa) return 0;
  switch (sa->op) {
  case SOCK_OP_ADDR_ARR:
    if (argc == 1) {
      buf_printf(b, "SP_GC_ROOT(_t%d); sp_sock_addr_rl(_t%d, %d, sp_sock_rl_flag(", tio2, tio2, sa->flag);
      emit_boxed(c, argv[0], b); buf_puts(b, ")); })");
    }
    else buf_printf(b, "sp_sock_addr(_t%d, %d); })", tio2, sa->flag);
    return 1;
  case SOCK_OP_ACCEPT:
    if (program_makes_socket_class(c))
      buf_printf(b, "SP_GC_ROOT(_t%d); sp_sock_accept_answer(_t%d, sp_sock_accept(_t%d)); })", tio2, tio2, tio2);
    else buf_printf(b, "sp_sock_accept(_t%d); })", tio2);
    return 1;
  case SOCK_OP_SYSACCEPT:
    buf_printf(b, "sp_sock_sysaccept%s(_t%d); })", program_makes_socket_class(c) ? "_answer" : "", tio2);
    return 1;
  case SOCK_OP_SHUTDOWN:
    buf_printf(b, "SP_GC_ROOT(_t%d); sp_sock_shutdown(_t%d, ", tio2, tio2);
    if (argc == 1) emit_shutdown_how(c, argv[0], b); else buf_puts(b, "2");
    buf_puts(b, "); })");
    return 1;
  case SOCK_OP_RECV:
    if (!socket_recv_call(sa, argc)) return 0;
    buf_printf(b, "SP_GC_ROOT(_t%d); ", tio2);
    emit_io_socket_recv_call(c, sa->name, tio, argc, argv, b);
    buf_puts(b, "; })");
    return 1;
  case SOCK_OP_ACCEPT_NB:
    emit_io_accept_nb(c, nt, sa->name, tio, 1, argc, argv, b);
    return 1;
  case SOCK_OP_LIST:
    if (!socket_list_call(nt, sa, argc, argv)) return 0;
    emit_io_socket_list_call(c, nt, sa, tio, argc, argv, b);
    buf_puts(b, "; })");
    return 1;
  case SOCK_OP_DNRL:
    buf_printf(b, "sp_sock_dnrl(_t%d); })", tio2);
    return 1;
  case SOCK_OP_SET_DNRL:
    emit_io_bool_setter(c, id, tio, "sp_sock_set_dnrl", 1, argv[0], b);
    return 1;
  default: return 0;
  }
}

/* Socket methods on a typed IO handle (#2922). */
static int emit_io_socket_typed(Compiler *c, int id, const NodeTable *nt, const SockArm *sa,
                                const char *r, int argc, const int *argv, Buf *b) {
  if (!sa) return 0;
  switch (sa->op) {
  case SOCK_OP_ACCEPT:
    if (argc != 0) return 0;
    if (program_makes_socket_class(c)) {
      int ts = ++g_tmp;
      buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_sock_accept_answer(_t%d, sp_sock_accept(_t%d)); })",
                 ts, r, ts, ts, ts);
    }
    else buf_printf(b, "sp_sock_accept(%s)", r);
    return 1;
  case SOCK_OP_SYSACCEPT:
    if (argc != 0) return 0;
    buf_printf(b, "sp_sock_sysaccept%s(%s)", program_makes_socket_class(c) ? "_answer" : "", r);
    return 1;
  case SOCK_OP_ADDR_ARR:
    if (argc == 0) { buf_printf(b, "sp_sock_addr(%s, %d)", r, sa->flag); return 1; }
    if (argc == 1 && !nt_argv_has_splat(nt, argv, argc)) {
      int tf = ++g_tmp;
      buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_sock_addr_rl(_t%d, %d, sp_sock_rl_flag(",
                 tf, r, tf, tf, sa->flag);
      emit_boxed(c, argv[0], b); buf_puts(b, ")); })");
      return 1;
    }
    return 0;
  case SOCK_OP_DNRL:
    if (argc != 0) return 0;
    buf_printf(b, "sp_sock_dnrl(%s)", r);
    return 1;
  case SOCK_OP_SET_DNRL: {
    if (argc != 1) return 0;
    int tf = ++g_tmp;
    char rs[32]; snprintf(rs, sizeof rs, "_t%d", tf);
    buf_printf(b, "({ sp_File *%s = %s; ", rs, r);
    emit_io_bool_setter(c, id, rs, "sp_sock_set_dnrl", 1, argv[0], b);
    return 1;
  }
  case SOCK_OP_ACCEPT_NB: {
    int pos9 = argc - (nt_argv_kwh(nt, argv, argc) >= 0);
    if (pos9 != 0) return 0;
    emit_io_accept_nb(c, nt, sa->name, r, 0, argc, argv, b);
    return 1;
  }
  case SOCK_OP_CONNECT_NB: {
    int pos9 = argc - (nt_argv_kwh(nt, argv, argc) >= 0);
    return (pos9 == 1 || pos9 == 2) ? emit_io_socket_opt_call(c, nt, sa, r, argc, argv, b) : 0;
  }
  case SOCK_OP_SETSOCKOPT:
  case SOCK_OP_GETSOCKOPT: return emit_io_socket_opt_call(c, nt, sa, r, argc, argv, b);
  case SOCK_OP_BIND:
  case SOCK_OP_CONNECT:
    if (argc == 2) { emit_io_socket_call(c, nt, sa, r, argc, argv, b); return 1; }
    if (argc == 1 && !nt_argv_has_splat(nt, argv, argc)) {
      int ts = ++g_tmp;
      buf_printf(b, "({ const char *_t%d = ", ts);
      emit_sockaddr_expr(c, argv[0], b);
      buf_printf(b, "; %s_sa(%s, _t%d, (sp_int)sp_str_byte_len(_t%d)); })", sa->fn, r, ts, ts);
      return 1;
    }
    return 0;
  case SOCK_OP_LISTEN:
  case SOCK_OP_RECV_NB:
  case SOCK_OP_ADDR_OBJ:
  case SOCK_OP_GETNAME:
    if (!socket_handle_call(nt, sa, argc, argv)) return 0;
    emit_io_socket_call(c, nt, sa, r, argc, argv, b);
    return 1;
  case SOCK_OP_SEND:
    if (!is_socket_send_argc(argc)) return 0;
    emit_io_socket_send_call(c, r, argc, argv, b);
    return 1;
  case SOCK_OP_RECV:
    if (!socket_recv_call(sa, argc)) return 0;
    emit_io_socket_recv_call(c, sa->name, r, argc, argv, b);
    return 1;
  case SOCK_OP_LIST:
    if (!socket_list_call(nt, sa, argc, argv)) return 0;
    emit_io_socket_list_call(c, nt, sa, r, argc, argv, b);
    return 1;
  case SOCK_OP_SHUTDOWN:
    if (argc > 1) return 0;
    if (argc == 1 && shutdown_how_converts(c, argv[0])) {
      int th = ++g_tmp;
      buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_sock_shutdown(_t%d, ", th, r, th, th);
      emit_shutdown_how(c, argv[0], b); buf_puts(b, "); })");
      return 1;
    }
    buf_printf(b, "sp_sock_shutdown(%s, ", r);
    if (argc == 1) emit_shutdown_how(c, argv[0], b); else buf_puts(b, "2");
    buf_puts(b, ")");
    return 1;
  }
  return 0;
}

static int emit_io_timeout_set(Compiler *c, int id, int recv, int value, Buf *b) {
  int tv = ++g_tmp, ta = ++g_tmp, tf = ++g_tmp;
  buf_puts(b, "({ ");
  tv = hold_operand(c, recv, TY_POLY, 1, tv, 1, " ", b);
  ta = hold_operand(c, value, TY_POLY, 1, ta, 1, " ", b);
  buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"timeout=\"); ", tf, tv);
  emit_stat_handle_nomethod(tf, tv, "timeout=", b);
  buf_printf(b, "sp_File_set_timeout(_t%d, _t%d); ", tf, ta);
  Repr result = repr_of(c, id);
  if (call_is_setter_assign(c->nt, id)) {
    char arg[32]; snprintf(arg, sizeof arg, "_t%d", ta);
    if (result.kind == RK_BOXED) buf_puts(b, arg);
    else if (repr_opt_producer(c, id)) emit_unbox_nilable_text(c, result.as_ty, arg, b);
    else emit_unbox_text(c, result.as_ty, arg, b);
  }
  else if (result.kind == RK_BOXED)
    buf_printf(b, "_t%d", tv);
  else
    buf_printf(b, "_t%d", tf);
  buf_puts(b, "; })");
  return 1;
}

/* How many arguments a stream's method `name` is given at call id, a
   keyword hash counted as the call plan says the method takes it
   (cplan_builtin_hash_positionals): the full branch of a `**` split is one
   more argument where the method counts its keywords (`h.winsize(**f)`
   with io/console required), and none where it takes no keywords. -1
   where the run time decides: a `*` splat, or a `**` the split left
   open. */
static int io_given_count(Compiler *c, int id, const char *name) {
  const NodeTable *nt = c->nt;
  int argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (nt_argv_has_splat(nt, argv, argc)) return -1;
  if (nt_argv_kwh(nt, argv, argc) < 0) return argc;
  int hp = cplan_builtin_hash_positionals(c, id, "File", name, 0);
  return hp < 0 ? -1 : argc - 1 + hp;
}
/* See codegen_internal.h. */
int io_library_count_refused(Compiler *c, int id, const BuiltinOp *op, const char *name) {
  if (!op || op->recv != TY_IO || !op->feature) return 0;
  int given = io_given_count(c, id, name);
  return given >= 0 && !builtin_arity_admits(bop_spec_class(op->recv), name, given);
}
static void emit_winsize_answer(Compiler *c, int id, int ta, int ta_boxed, int tf, int tv, Buf *b);
/* A library's IO method (io/console's winsize, winsize=) on a boxed handle:
   a row of the library emits the call, or CRuby refuses its count, which
   the stream check of emit_call_poly_io_arms raises as ArgumentError. An
   operand no row takes (`winsize = "x"`) is left to the general dispatch. */
static int boxed_io_library_call(Compiler *c, int id, const char *name) {
  const BuiltinOp *op = cplan_builtin_op_row(c, id, TY_IO, name, 0, NULL);
  return bop_io_library_row(op) || io_library_count_refused(c, id, op, name);
}

typedef enum { DESC_POS_SET, DESC_LINENO_SET, DESC_FLOCK, DESC_ADVISE, DESC_SYSSEEK, DESC_FCNTL, DESC_IOCTL } DescCtrlOp;
typedef struct { const char *name; DescCtrlOp op; } DescCtrlArm;
static const DescCtrlArm *desc_ctrl_find(const char *name) {
  static const DescCtrlArm tbl[] = {
    { "pos=", DESC_POS_SET }, { "lineno=", DESC_LINENO_SET }, { "flock", DESC_FLOCK }, { "advise", DESC_ADVISE },
    { "sysseek", DESC_SYSSEEK }, { "fcntl", DESC_FCNTL }, { "ioctl", DESC_IOCTL },
  };
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
    if (sp_streq(name, tbl[i].name)) return &tbl[i];
  return NULL;
}

typedef enum {
  PIO_UNARY, PIO_WRITE, PIO_SYSWRITE, PIO_READ, PIO_LINE_READ, PIO_CLOSE,
  PIO_PRINT, PIO_PUTC, PIO_PATH, PIO_BM_GETC, PIO_BM_READER, PIO_BM_GETBYTE,
  PIO_BM_BINMODE, PIO_BM_CLOSE_HALF, PIO_BM_UNGET, PIO_BM_SET_ENC, PIO_TTY_CTL,
  PIO_READLINES, PIO_REWIND, PIO_READPARTIAL, PIO_BOOL_SETTER, PIO_SEEK,
  PIO_PREAD, PIO_PWRITE, PIO_TIMEOUT_SET, PIO_NONBLOCK, PIO_TO_IO, PIO_REOPEN,
} PolyIoOp;

typedef enum {
  PIOG_ANY = 0, PIOG_ARGC0, PIOG_ARGC1, PIOG_ARGC1_NOSPLAT,
  PIOG_ARGC1_NO_ATTRW, PIOG_SET_ENC, PIOG_TTY_1_OR_4, PIOG_TTY_4,
} PolyIoGuard;

enum {
  PIO_ALT_Q_CLOSE   = 1 << 0, PIO_ALT_Q_CLOSED  = 1 << 1, PIO_ALT_RX_TO     = 1 << 2,
  PIO_F_ARGC0_INNER = 1 << 3, PIO_F_ARGC1_INNER = 1 << 4, PIO_F_ROOT_SETTER = 1 << 5,
  PIO_F_IS_PUTS     = 1 << 6, PIO_F_IS_GETS     = 1 << 7, PIO_F_FLAG1       = 1 << 8,
};

typedef struct {
  const char *name; PolyIoOp op; PolyIoGuard guard;
  const char *fn; const char *dir_fn; TyKind ret_ty; unsigned flags;
  const char *count;   /* CRuby's count, which a call the arm cannot serve is told (ArgumentError) */
} PolyIoArm;

static const PolyIoArm *poly_io_arm_find(const char *name) {
  static const PolyIoArm tbl[] = {
    { "write",             PIO_WRITE,         PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "syswrite",          PIO_SYSWRITE,      PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "read",              PIO_READ,          PIOG_ANY,            NULL,                        "sp_Dir_read",      TY_UNKNOWN, 0 },
    { "gets",              PIO_LINE_READ,     PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, PIO_F_IS_GETS },
    { "readline",          PIO_LINE_READ,     PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "close",             PIO_CLOSE,         PIOG_ANY,            NULL,                        "sp_Dir_close",     TY_UNKNOWN, PIO_ALT_Q_CLOSE },
    { "flush",             PIO_UNARY,         PIOG_ANY,            "sp_File_flush",             NULL,               TY_UNKNOWN, 0 },
    { "fileno",            PIO_UNARY,         PIOG_ANY,            "sp_File_fileno",            "sp_Dir_fileno",    TY_UNKNOWN, 0 },
    { "puts",              PIO_PRINT,         PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, PIO_F_IS_PUTS },
    { "print",             PIO_PRINT,         PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "putc",              PIO_PUTC,          PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0, "1" },
    { "eof?",              PIO_UNARY,         PIOG_ANY,            "sp_File_eof_p",             NULL,               TY_UNKNOWN, 0 },
    { "closed?",           PIO_UNARY,         PIOG_ANY,            "sp_File_closed_p",          NULL,               TY_UNKNOWN, PIO_ALT_Q_CLOSED },
    { "path",              PIO_PATH,          PIOG_ANY,            NULL,                        "sp_Dir_path_copy", TY_UNKNOWN, 0 },
    { "to_path",           PIO_PATH,          PIOG_ANY,            NULL,                        "sp_Dir_path_copy", TY_UNKNOWN, 0 },
    { "getc",              PIO_BM_GETC,       PIOG_ARGC0,          "sp_File_getc",              NULL,               TY_STRING,  0 },
    { "readchar",          PIO_BM_READER,     PIOG_ARGC0,          "sp_File_readchar",          NULL,               TY_STRING,  0 },
    { "readbyte",          PIO_BM_READER,     PIOG_ARGC0,          "sp_File_readbyte",          NULL,               TY_INT,     0 },
    { "lineno",            PIO_BM_READER,     PIOG_ARGC0,          "sp_File_lineno",            NULL,               TY_INT,     0 },
    { "eof",               PIO_BM_READER,     PIOG_ARGC0,          "sp_File_eof_p",             NULL,               TY_BOOL,    0 },
    { "autoclose?",        PIO_BM_READER,     PIOG_ARGC0,          "sp_File_autoclose_p",       NULL,               TY_BOOL,    0 },
    { "binmode?",          PIO_BM_READER,     PIOG_ARGC0,          "sp_File_binmode_p",         NULL,               TY_BOOL,    0 },
    { "close_on_exec?",    PIO_BM_READER,     PIOG_ARGC0,          "sp_File_close_on_exec_p",   NULL,               TY_BOOL,    0 },
    { "getbyte",           PIO_BM_GETBYTE,    PIOG_ARGC0,          NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "binmode",           PIO_BM_BINMODE,    PIOG_ARGC0,          NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "close_read",        PIO_BM_CLOSE_HALF, PIOG_ARGC0,          NULL,                        NULL,               TY_UNKNOWN, PIO_F_FLAG1 },
    { "close_write",       PIO_BM_CLOSE_HALF, PIOG_ARGC0,          NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "ungetbyte",         PIO_BM_UNGET,      PIOG_ARGC1_NOSPLAT,  NULL,                        NULL,               TY_UNKNOWN, PIO_F_FLAG1 },
    { "ungetc",            PIO_BM_UNGET,      PIOG_ARGC1_NOSPLAT,  NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "set_encoding",      PIO_BM_SET_ENC,    PIOG_SET_ENC,        NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "tty?",              PIO_UNARY,         PIOG_ANY,            "sp_File_tty_p",             NULL,               TY_UNKNOWN, 0 },
    { "isatty",            PIO_UNARY,         PIOG_ANY,            "sp_File_tty_p",             NULL,               TY_UNKNOWN, 0 },
    { "external_encoding", PIO_UNARY,         PIOG_ARGC0,          "sp_File_external_encoding", NULL,               TY_UNKNOWN, 0 },
    { "__sp_tty_mode",     PIO_TTY_CTL,       PIOG_TTY_1_OR_4,     "sp_File_tty_mode",          NULL,               TY_UNKNOWN, 0 },
    { "__sp_tty_restore",  PIO_TTY_CTL,       PIOG_TTY_1_OR_4,     "sp_File_tty_restore",       NULL,               TY_UNKNOWN, 0 },
    { "__sp_tty_set",      PIO_TTY_CTL,       PIOG_TTY_4,          "sp_File_tty_set",           NULL,               TY_UNKNOWN, PIO_F_FLAG1 },
    { "readlines",         PIO_READLINES,     PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "rewind",            PIO_REWIND,        PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "readpartial",       PIO_READPARTIAL,   PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, PIO_F_FLAG1 },
    { "sysread",           PIO_READPARTIAL,   PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "autoclose=",        PIO_BOOL_SETTER,   PIOG_ARGC1_NO_ATTRW, "sp_File_set_autoclose",     NULL,               TY_UNKNOWN, PIO_F_ROOT_SETTER },
    { "close_on_exec=",    PIO_BOOL_SETTER,   PIOG_ARGC1_NO_ATTRW, "sp_File_set_close_on_exec", NULL,               TY_UNKNOWN, PIO_F_ROOT_SETTER },
    { "stat",              PIO_UNARY,         PIOG_ANY,            "sp_io_stat_handle",         NULL,               TY_UNKNOWN, PIO_F_ARGC0_INNER },
    { "seek",              PIO_SEEK,          PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0, "1..2" },
    { "tell",              PIO_UNARY,         PIOG_ANY,            "sp_File_tell",              "sp_Dir_tell",      TY_UNKNOWN, 0 },
    { "pos",               PIO_UNARY,         PIOG_ANY,            "sp_File_tell",              "sp_Dir_tell",      TY_UNKNOWN, 0 },
    { "pread",             PIO_PREAD,         PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0, "2..3" },
    { "pwrite",            PIO_PWRITE,        PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0, "2" },
    { "fsync",             PIO_UNARY,         PIOG_ANY,            "sp_File_fsync",             NULL,               TY_UNKNOWN, 0 },
    { "fdatasync",         PIO_UNARY,         PIOG_ANY,            "sp_File_fsync",             NULL,               TY_UNKNOWN, 0 },
    { "sync",              PIO_UNARY,         PIOG_ANY,            "sp_File_sync_p",            NULL,               TY_UNKNOWN, PIO_F_ARGC0_INNER },
    { "sync=",             PIO_BOOL_SETTER,   PIOG_ANY,            "sp_File_set_sync",          NULL,               TY_UNKNOWN, PIO_F_ARGC1_INNER },
    { "timeout",           PIO_UNARY,         PIOG_ARGC0,          "sp_File_timeout",           NULL,               TY_UNKNOWN, PIO_ALT_RX_TO | PIO_F_ARGC0_INNER },
    { "timeout=",          PIO_TIMEOUT_SET,   PIOG_ARGC1,          NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "read_nonblock",     PIO_NONBLOCK,      PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, PIO_F_FLAG1 },
    { "write_nonblock",    PIO_NONBLOCK,      PIOG_ANY,            NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "to_io",             PIO_TO_IO,         PIOG_ARGC0,          NULL,                        NULL,               TY_UNKNOWN, 0 },
    { "reopen",            PIO_REOPEN,        PIOG_ARGC1_NOSPLAT,  NULL,                        NULL,               TY_UNKNOWN, 0 },
  };
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
    if (sp_streq(name, tbl[i].name)) return &tbl[i];
  return NULL;
}

int poly_io_arm_name(const char *name) { return poly_io_arm_find(name) != NULL; }
static int poly_io_arm_matches(Compiler *c, int id, const NodeTable *nt, const PolyIoArm *pa,
                               int argc, const int *argv) {
  if (!pa) return 0;
  switch (pa->guard) {
  case PIOG_ANY:            return 1;
  case PIOG_ARGC0:          return argc == 0;
  case PIOG_ARGC1:          return argc == 1;
  case PIOG_ARGC1_NOSPLAT:  return argc == 1 && !nt_argv_has_splat(nt, argv, argc);
  case PIOG_ARGC1_NO_ATTRW: return argc == 1 && !attr_writer_named(c, id, -1, pa->name);
  case PIOG_SET_ENC:        return (argc == 1 || argc == 2) && !nt_argv_has_splat(nt, argv, argc) &&
                                   nt_argv_kwh(nt, argv, argc) < 0;
  case PIOG_TTY_1_OR_4:     return argc == 1 || argc == 4;
  case PIOG_TTY_4:          return argc == 4;
  }
  return 0;
}

/* The send of a Kernel function IO has too, on a boxed receiver (cplan_send_kernel_io_split): the receiver and then
   the arguments held, IO's method where the value is an IO, Kernel's function for every other value. Both arms
   read the held temps, so each operand runs once. 0 and nothing written where either arm declines. */
static int g_io_split_skip = -1;
static int emit_kernel_io_split(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc,
                                const int *argv) {
  /* (the output family, whose value both methods agree on: nil, or putc's argument) */
  const PolyIoArm *pa = poly_io_arm_find(name);
  int putc = pa && pa->op == PIO_PUTC;
  if (!(putc || (pa && pa->op == PIO_PRINT) || is_printf_name(name))) return 0;
  if (argc > 8 || (putc && argc != 1) || nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS))
    return 0;
  Buf hb; memset(&hb, 0, sizeof hb);
  Buf *saved_pre = g_pre;
  g_pre = &hb;
  ViewMark vmark = view_mark();
  int tr = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", &hb), held[8];
  /* (an argument is held as its own kind, which both arms read it as; one that may be nil as its oint is held
     boxed and read boxed) */
  int boxed[8];
  for (int i = 0; i < argc; i++) {
    TyKind at = repr_as_ty(c, argv[i]);
    boxed[i] = at == TY_POLY || (oint_kind(at) && repr_has_opt(c, argv[i]));
    held[i] = hold_operand(c, argv[i], boxed[i] ? TY_POLY : at, boxed[i], ++g_tmp, 1, " ", &hb);
  }
  g_pre = saved_pre;
  ViewMark bindings = view_bind_typed_temp(c, recv, tr, TY_POLY);
  for (int i = 0; i < argc; i++) {
    if (boxed[i]) view_bind_typed_temp(c, argv[i], held[i], TY_POLY);
    else view_bind_temp(argv[i], held[i]);
  }
  Buf iob, kb; memset(&iob, 0, sizeof iob); memset(&kb, 0, sizeof kb);
  int sv = g_io_split_skip; g_io_split_skip = id;
  int ok = emit_call_poly_io_arms(c, id, &iob, nt, name, recv, argc, argv);
  g_io_split_skip = sv;
  int sk = g_kernel_send_arm; g_kernel_send_arm = id;
  if (ok) ok = emit_call_kernel_arms(c, id, &kb, nt, name, recv, argc, argv);
  g_kernel_send_arm = sk;
  /* Drop both arms' bindings. A declined split also discards the views
     opened while holding its operands. */
  view_unwind(ok ? bindings : vmark);
  if (ok) {
    buf_printf(b, "({ %s", hb.p ? hb.p : "");
    /* (an instance of a class without Kernel's function, a blank slate, raises NoMethodError as the call would) */
    int lack[16], nl = cplan_kernel_lacking_classes(c, recv, name, lack, 16);
    for (int k = 0; k < nl; k++)
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d) sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); else ",
                 tr, tr, lack[k], name, tr);
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO && _t%d.v.p) (void)(%s); else (void)(%s); ",
               tr, tr, tr, iob.p ? iob.p : "0", kb.p ? kb.p : "0");
    Repr r = repr_of(c, id);
    char held0[24]; snprintf(held0, sizeof held0, "_t%d", putc ? held[0] : 0);
    TyKind at0 = putc ? repr_as_ty(c, argv[0]) : TY_UNKNOWN;
    if (putc && boxed[0] && r.kind == RK_BOXED) buf_puts(b, held0);
    else if (putc && boxed[0]) emit_unbox_text(c, r.as_ty, held0, b);
    else if (putc && r.kind == RK_BOXED) emit_boxed_repr(c, repr_rendered(c, at0, at0 == TY_STRING), held0, b);
    else if (putc && at0 == TY_STRING && call_handle_read_as_bytes(c, id))
      buf_printf(b, "sp_strbuf_read(%s)", held0);
    else if (putc) buf_puts(b, held0);
    else buf_puts(b, r.kind == RK_BOXED || r.as_ty == TY_POLY ? "sp_box_nil()" : default_value_from_compiler(c, r.as_ty));
    buf_puts(b, "; })");
  }
  free(hb.p); free(iob.p); free(kb.p);
  return ok;
}

/* A call of boxed IO arm pa with a count CRuby refuses: the handle _t<tio> (an IO, or the receiver's NoMethodError
   raised), then the arguments evaluated, then CRuby's ArgumentError, and the call's dead value; closes the arm's
   statement expression */
static void emit_poly_io_wrong_count_of(Compiler *c, int id, const char *count, int tio, int argc, const int *argv,
                                        Buf *b) {
  buf_printf(b, "(void)_t%d; ", tio);
  for (int a = 0; a < argc; a++) { buf_puts(b, "(void)("); emit_boxed(c, argv[a], b); buf_puts(b, "); "); }
  buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected %s)\"); %s; })",
             argc, count, raise_tail_value_node(c, id));
}
static void emit_poly_io_wrong_count(Compiler *c, int id, const PolyIoArm *pa, int tio, int argc, const int *argv,
                                     Buf *b) {
  emit_poly_io_wrong_count_of(c, id, pa->count, tio, argc, argv, b);
}

/* Does any class method, native class, or instantiated user class/attr own
   `name` so the general polymorphic dispatch must take the call instead? */
static int poly_io_has_user_candidate(Compiler *c, int id, const char *name, int argc) {
  if (g_arm.builtin_arm) return 0;
  if (g_cg.fn.cls_tag_skip != id && cplan_boxed_cmethod(c, id, name)) return 1;
  const char *wbase = setter_base(name);
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].is_native_class) {
      if (comp_poly_arm_defines_n(c, k, name, argc)) return 1;
      continue;
    }
    if (!c->classes[k].instantiated && !class_is_prim_reopen(c, k)) continue;
    if (cplan_has_method(c, id, k, name, 0) ||
        call_attr_target(c, id, k, name, CT_ATTR, NULL) ||
        (wbase && call_attr_target(c, id, k, wbase, CT_ATTR | CT_WRITER, NULL)))
      return 1;
  }
  return 0;
}

/* Open a statement expression that holds the boxed receiver, gathers `argv`
   into a rooted `sp_PolyArray` `_t<*tpa_out>`, and unboxes `sp_File *_t<*tf_out>`. */
static void emit_poly_io_list_head(Compiler *c, int recv, const char *name,
                                   const int *argv, int argc, int *tpa_out, int *tf_out, Buf *b) {
  buf_puts(b, "({ ");
  int trv = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
  int tpa = ++g_tmp, tf = ++g_tmp;
  emit_root_new(b, "sp_PolyArray", tpa, " ");
  emit_push_arg_list(c, argv, argc, tpa, b);
  buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"%s\"); ", tf, trv, name);
  *tpa_out = tpa;
  *tf_out = tf;
}

/* ioctl(*a): the arguments gathered, their count checked when it runs. The
   receiver is rtext, or a boxed one read here (rtext NULL). */
static int emit_io_ioctl_list(Compiler *c, int id, int recv, const char *rtext, Buf *b) {
  int argc = 0, tpa, tf;
  const int *argv = call_args(c->nt, id, &argc);
  if (nt_argv_kwh(c->nt, argv, argc) >= 0) return 0;
  if (rtext) {
    tf = ++g_tmp; tpa = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr(b, "sp_File", tf, rtext, " ");
    emit_root_new(b, "sp_PolyArray", tpa, " ");
    emit_push_arg_list(c, argv, argc, tpa, b);
  }
  else emit_poly_io_list_head(c, recv, "ioctl", argv, argc, &tpa, &tf, b);
  buf_printf(b, "sp_File_ioctl_args(_t%d, _t%d); })", tf, tpa);
  return 1;
}

static void emit_poly_io_nil_tail(Compiler *c, int id, Buf *b) {
  buf_puts(b, repr_of(c, id).kind == RK_BOXED ? "sp_box_nil(); })" : "((sp_int)0); })");
}

/* Arms that must hold/inspect the boxed receiver before unboxing it into a
   plain `sp_File *` (syswrite, each_codepoint, printf, 0-arg overcount,
   rewind/seek with Dir/Enumerator, timeout=, list write, socket handle calls,
   winsize=, positional IO). */
static int emit_poly_io_pre_unbox(Compiler *c, int id, Buf *b, const NodeTable *nt,
                                  const char *name, int recv, int argc, const int *argv,
                                  const PolyIoArm *pa, const SockArm *sa, const BuiltinOp *lop, int tio2) {
  if (pa && pa->op == PIO_SYSWRITE) {
    int ts = ++g_tmp;
    if (argc == 1 && !nt_argv_has_splat(nt, argv, argc)) {
      buf_puts(b, "({ ");
      int tr = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
      int ta = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
      buf_printf(b, "sp_int _t%d = sp_File_syswrite_poly(sp_poly_as_io(_t%d, \"syswrite\"), _t%d); ", ts, tr, ta);
    } else {
      int tp, tf;
      emit_poly_io_list_head(c, recv, "syswrite", argv, argc, &tp, &tf, b);
      buf_printf(b, "sp_arity_check(_t%d->len, 1, 1, NULL); "
                    "sp_int _t%d = sp_File_syswrite_poly(_t%d, sp_PolyArray_get(_t%d, 0)); ",
                 tp, ts, tf, tp);
    }
    Repr result = repr_of(c, id);
    if (result.kind == RK_BOXED) buf_printf(b, "sp_box_int(_t%d); })", ts);
    else if (result.kind == RK_OPT) buf_printf(b, "sp_oint_of(_t%d); })", ts);
    else buf_printf(b, "_t%d; })", ts);
    return 1;
  }
  if (poly_io_codepoint_enum(c, id)) {
    Repr r = repr_of(c, id);
    Buf eb = {0};
    buf_puts(&eb, "sp_poly_io_codepoint_enum("); emit_boxed(c, recv, &eb);
    buf_printf(&eb, ", %d)", poly_str_iter_enum(c, id));
    if (r.kind == RK_BOXED) buf_puts(b, eb.p);
    else emit_unbox_text(c, r.as_ty, eb.p, b);
    free(eb.p);
    c->args_in_call = recv;
    return 1;
  }
  if (is_printf_name(name)) {
    int tpa, tio3, tfv = ++g_tmp, tfs = ++g_tmp;
    emit_poly_io_list_head(c, recv, "printf", argv, argc, &tpa, &tio3, b);
    buf_printf(b, "if (_t%d->len == 0) sp_raise_cls(\"ArgumentError\", \"too few arguments\"); ", tpa);
    emit_root_rbvalf(b, tfv, " ", "sp_PolyArray_shift(_t%d)", tpa);
    emit_root_cstrf(b, tfs, " ", "sp_poly_arg_str_chk(_t%d)", tfv);
    buf_printf(b, "sp_File_write_bin(_t%d, %s(_t%d, _t%d)); sp_box_nil(); })",
               tio3, str_format_fn_lit(NULL), tfs, tpa);
    c->args_in_call = recv;
    return 1;
  }
  int given = io_given_count(c, id, name);
  if (given > 0 && builtin_arity_admits("File", name, 0) && !builtin_arity_admits("File", name, 1)) {
    static const struct { const char *cls, *id; } owners[] = {
      { "Dir", "SP_BUILTIN_DIR" }, { "Queue", "SP_BUILTIN_QUEUE" },
      { "Enumerator", "SP_BUILTIN_ENUMERATOR" } };
    char msg[96]; arity_message(msg, sizeof msg, given, 0, 0, NULL);
    buf_puts(b, "({ ");
    int tv = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
    for (int k = 0; k < argc; k++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[k], b); buf_puts(b, "); "); }
    buf_printf(b, "if (!(_t%d.tag == SP_TAG_OBJ && (0", tv);
    for (size_t o = 0; o < sizeof owners / sizeof owners[0]; o++)
      if (!builtin_arity_admits(owners[o].cls, name, given)) buf_printf(b, " || _t%d.cls_id == %s", tv, owners[o].id);
    buf_printf(b, "))) (void)sp_poly_as_io(_t%d, \"%s\"); sp_raise_cls(\"ArgumentError\", \"%s\"); %s; })",
               tv, name, msg, raise_tail_value(repr_as_ty(c, id)));
    return 1;
  }
  if (pa && pa->op == PIO_REWIND && argc == 0) {
    int boxed = repr_of(c, id).kind == RK_BOXED;
    buf_puts(b, "({ ");
    int tv = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
    buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_ENUMERATOR) ? "
                  "(sp_Enumerator_rewind((sp_Enumerator *)_t%d.v.p), ", tv, tv, tv);
    if (boxed) buf_printf(b, "_t%d)", tv); else buf_puts(b, "(sp_int)0)");
    if (an_program_makes_dir(c)) {
      buf_printf(b, " : (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_DIR) ? "
                    "(sp_Dir_rewind((sp_Dir *)_t%d.v.p), ", tv, tv, tv);
      if (boxed) buf_printf(b, "_t%d)", tv); else buf_puts(b, "(sp_int)0)");
    }
    buf_printf(b, " : %ssp_File_rewind(sp_poly_as_io(_t%d, \"rewind\"))%s; })",
               boxed ? "sp_box_int(" : "", tv, boxed ? ")" : "");
    return 1;
  }
  if (pa && pa->op == PIO_SEEK && argc == 1 && !nt_argv_has_splat(nt, argv, argc) && an_program_makes_dir(c)) {
    int tio3 = ++g_tmp, tp = ++g_tmp, boxed = repr_of(c, id).kind == RK_BOXED;
    buf_puts(b, "({ ");
    int tv = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
    buf_printf(b, "sp_File *_t%d = (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_DIR)"
                  " ? NULL : sp_poly_as_io(_t%d, \"seek\"); sp_int _t%d = ", tio3, tv, tv, tv, tp);
    emit_int_expr_offt(c, argv[0], b);
    buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_DIR ? ", tv, tv);
    if (boxed) buf_printf(b, "sp_box_obj(sp_Dir_seek((sp_Dir *)_t%d.v.p, _t%d), SP_BUILTIN_DIR)", tv, tp);
    else buf_printf(b, "(sp_Dir_seek((sp_Dir *)_t%d.v.p, _t%d), (sp_int)0)", tv, tp);
    buf_printf(b, " : %ssp_File_seek(_t%d, _t%d, 0)%s; })", boxed ? "sp_box_int(" : "", tio3, tp, boxed ? ")" : "");
    return 1;
  }
  if (pa && pa->op == PIO_TIMEOUT_SET && argc == 1)
    return emit_io_timeout_set(c, id, recv, argv[0], b);
  if (pa && pa->op == PIO_WRITE && boxed_write_takes_list(c, id, argv, argc)) {
    int tpa, tio3, tn = ++g_tmp;
    emit_poly_io_list_head(c, recv, "write", argv, argc, &tpa, &tio3, b);
    buf_printf(b, "if (_t%d->len != 1) sp_io_check_writable(_t%d); sp_int _t%d = 0; "
                  "for (sp_int _i = 0; _i < _t%d->len; _i++) _t%d += sp_File_write_poly(_t%d, _t%d->data[_i]); _t%d; })",
               tpa, tio3, tn, tpa, tn, tio3, tpa, tn);
    c->args_in_call = recv;
    return 1;
  }
  int sockcall = socket_handle_call(nt, sa, argc, argv);
  int sockopt = !sockcall && boxed_socket_opt(nt, sa, argc, argv);
  int socksend = !sockcall && !sockopt && socket_send_call(nt, sa, argc, argv);
  if (sockcall || sockopt || socksend) {
    int trv = ++g_tmp;
    buf_puts(b, "({ "); emit_root_boxed_node(c, recv, trv, " ", b);
    char rsock[64];
    snprintf(rsock, sizeof rsock, "sp_poly_as_io(_t%d, \"%s\")", trv, name);
    if (sockcall) emit_io_socket_call(c, nt, sa, rsock, argc, argv, b);
    else if (sockopt) emit_io_socket_opt_call(c, nt, sa, rsock, argc, argv, b);
    else emit_io_socket_send_call(c, rsock, argc, argv, b);
    buf_puts(b, "; })");
    return 1;
  }
  if (lop && lop->emit == BOPE_IO_SET_WINSIZE) {
    int tf = ++g_tmp;
    buf_puts(b, "({ ");
    int trv = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
    int tsz = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
    buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"winsize=\"); "
                  "sp_File_set_winsize(_t%d, sp_poly_winsize_arg(_t%d)); ", tf, trv, tf, tsz);
    emit_winsize_answer(c, id, tsz, 1, tf, trv, b);
    buf_puts(b, "; })");
    c->args_in_call = recv;
    return 1;
  }
  if (emit_boxed_positional_io(c, recv, name, argc, argv, tio2, b)) {
    c->args_in_call = recv;
    return 1;
  }
  return 0;
}

/* Descriptor control arms on a boxed IO handle (`pos=`, `lineno=`, `flock`,
   `advise`, `sysseek`, `fcntl`, `ioctl`). */
static void emit_poly_io_desc_ctrl(Compiler *c, int id, const NodeTable *nt, const DescCtrlArm *dc,
                                   const char *name, int recv, int argc, const int *argv, int tio2, Buf *b) {
  int first_int = dc->op == DESC_ADVISE ? 1 : 0, tadv = 0, offt = is_io_offset_move(name);
  int targ[3] = {0, 0, 0}, theld[3] = {0, 0, 0};
  buf_puts(b, "({ ");
  int trv = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
  if (first_int) {
    tadv = ++g_tmp;
    buf_printf(b, "const char *_t%d = sp_sym_to_s(", tadv);
    emit_expr(c, argv[0], b);
    buf_printf(b, "); SP_GC_ROOT_STR(_t%d); ", tadv);
  }
  for (int ai = first_int; ai < argc; ai++) {
    TyKind ak = repr_as_ty(c, argv[ai]);
    targ[ai] = ++g_tmp;
    if (ty_is_int_or_float(ak) && dc->op != DESC_IOCTL) {
      buf_printf(b, "sp_int _t%d = ", targ[ai]);
      if (ai == 0 && offt) emit_int_expr_offt(c, argv[ai], b);
      else emit_int_expr(c, argv[ai], b);
      buf_puts(b, "; ");
    } else {
      theld[ai] = ++g_tmp;
      emit_root_boxed_node(c, argv[ai], theld[ai], " ", b);
    }
  }
  buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"%s\"); ", tio2, trv, name);
  emit_stat_handle_nomethod(tio2, trv, name, b);
  if (dc->op == DESC_FLOCK)
    buf_printf(b, "if (strcmp(sp_io_kind_name(_t%d), \"File\") != 0) "
                  "sp_raise_poly_nomethod(\"flock\", _t%d); ", tio2, trv);
  for (int ai = first_int; ai < argc && dc->op != DESC_IOCTL; ai++)
    if (theld[ai] && ai == 0 && offt)
      buf_printf(b, "sp_int _t%d = sp_poly_arg_int_chk_w(_t%d, 2); ", targ[ai], theld[ai]);
    else if (theld[ai])
      buf_printf(b, "sp_int _t%d = sp_poly_arg_int_chk(_t%d); ", targ[ai], theld[ai]);
  switch (dc->op) {
  case DESC_POS_SET: case DESC_LINENO_SET: {
    int po = repr_opt_producer(c, id);
    Repr pr = repr_of(c, id);
    const char *set = dc->op == DESC_LINENO_SET ? "sp_File_set_lineno(_t%d, _t%d); " : "sp_File_seek(_t%d, _t%d, 0); ";
    buf_printf(b, set, tio2, targ[0]);
    if (theld[0] && call_is_setter_assign(nt, id) && (pr.kind == RK_BOXED || pr.as_ty != TY_INT)) {
      char on[32]; snprintf(on, sizeof on, "_t%d", theld[0]);
      if (pr.kind == RK_BOXED) buf_puts(b, on);
      else if (po) emit_unbox_nilable_text(c, pr.as_ty, on, b);
      else emit_unbox_text(c, pr.as_ty, on, b);
      buf_puts(b, "; })");
    } else {
      buf_printf(b, "%s_t%d%s; })", po ? "sp_oint_of(" : "", targ[0], po ? ")" : "");
    }
    break;
  }
  case DESC_FLOCK:
    buf_printf(b, "sp_File_flock(_t%d, _t%d); })", tio2, targ[0]);
    break;
  case DESC_ADVISE:
    buf_printf(b, "sp_File_advise(_t%d, _t%d, ", tio2, tadv);
    if (argc >= 2) buf_printf(b, "_t%d", targ[1]); else buf_puts(b, "0");
    buf_puts(b, ", ");
    if (argc >= 3) buf_printf(b, "_t%d", targ[2]); else buf_puts(b, "0");
    buf_puts(b, "); sp_box_nil(); })");
    break;
  case DESC_SYSSEEK:
  case DESC_FCNTL:
    buf_printf(b, "sp_File_%s(_t%d, _t%d, ", name, tio2, targ[0]);
    if (argc >= 2) buf_printf(b, "_t%d", targ[1]); else buf_puts(b, "0");
    buf_puts(b, "); })");
    break;
  case DESC_IOCTL:
    buf_printf(b, "sp_File_ioctl(_t%d, _t%d, ", tio2, theld[0]);
    if (argc >= 2) buf_printf(b, "_t%d", theld[1]); else buf_puts(b, "sp_box_nil()");
    buf_puts(b, "); })");
    break;
  }
}

/* Prefix ternary dispatch for 0-arg names shared by Dir, Queue, Mutex, Regexp,
   and Exception#path. Returns the receiver temp ID when emitted, or 0. */
static int emit_poly_io_alt_handle_prefix(Compiler *c, const PolyIoArm *pa, const char *name,
                                          int recv, int argc, int boxed_path, Buf *b) {
  const char *dirfn = (argc == 0 && pa) ? pa->dir_fn : NULL;
  int q_close = argc == 0 && pa && (pa->flags & PIO_ALT_Q_CLOSE);
  int q_closed = argc == 0 && pa && (pa->flags & PIO_ALT_Q_CLOSED);
  int qname = q_close || q_closed;
  int mname = argc == 0 && sp_streq(name, "owned?");
  int rx_timeout = argc == 0 && pa && (pa->flags & PIO_ALT_RX_TO);
  int exc_path = boxed_path && sp_streq(name, "path");
  if (!dirfn && !qname && !mname && !rx_timeout && !exc_path) return 0;
  buf_puts(b, "({ ");
  int tdr = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
  if (rx_timeout)
    buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_REGEX && _t%d.v.p ? sp_box_nil() : ", tdr, tdr, tdr);
  if (qname) {
    buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_QUEUE ? ", tdr, tdr);
    if (q_close) buf_printf(b, "((void)sp_Queue_close((sp_queue *)_t%d.v.p), _t%d) : ", tdr, tdr);
    else buf_printf(b, "sp_Queue_closed((sp_queue *)_t%d.v.p) : ", tdr);
  }
  if (mname)
    buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_MUTEX ? "
                  "sp_Mutex_owned((sp_mutex *)_t%d.v.p) : ", tdr, tdr, tdr);
  if (exc_path)
    buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (_t%d.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(_t%d.cls_id))) "
                  "? sp_poly_exc_acc(_t%d, \"path\") : ", tdr, tdr, tdr, tdr, tdr);
  if (dirfn) {
    buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_DIR ? ", tdr, tdr);
    if (q_close) buf_printf(b, "((void)sp_Dir_close((sp_Dir *)_t%d.v.p), sp_box_nil()) : ", tdr);
    else if (boxed_path) {
      char dp[64];
      snprintf(dp, sizeof dp, "%s((sp_Dir *)_t%d.v.p)", dirfn, tdr);
      emit_boxed_text(c, TY_STRING, dp, b);
      buf_puts(b, " : ");
    } else buf_printf(b, "%s((sp_Dir *)_t%d.v.p) : ", dirfn, tdr);
  }
  return tdr;
}

static void emit_poly_io_print(Compiler *c, int id, const NodeTable *nt, const PolyIoArm *pa,
                               int trv, int argc, const int *argv, Buf *b) {
  int is_puts2 = (pa->flags & PIO_F_IS_PUTS) != 0;
  const char *write = is_puts2 ? "sp_poly_puts_to" : "sp_poly_print_to";
  int list = 0;
  if (nt_argv_has_splat(nt, argv, argc)) {
    list = ++g_tmp;
    emit_root_new(b, "sp_PolyArray", list, " ");
    emit_push_arg_list(c, argv, argc, list, b);
    buf_printf(b, "for (sp_int _i = 0; _i < _t%d->len; _i++) %s(_t%d, sp_PolyArray_get(_t%d, _i)); ",
               list, write, trv, list);
  } else {
    int ta0 = g_tmp + 1;
    g_tmp += argc;
    for (int k = 0; k < argc; k++) emit_root_boxed_node(c, argv[k], ta0 + k, " ", b);
    for (int k = 0; k < argc; k++) buf_printf(b, "%s(_t%d, _t%d); ", write, trv, ta0 + k);
  }
  if (list || argc == 0) {
    if (list) buf_printf(b, "if (!_t%d->len) ", list);
    if (is_puts2) buf_printf(b, "sp_poly_puts_nl_to(_t%d); ", trv);
    else {
      buf_printf(b, "sp_poly_print_to(_t%d, ", trv);
      emit_gvar_lastline_boxed(c, b);
      buf_puts(b, "); ");
    }
  }
  emit_poly_io_nil_tail(c, id, b);
}

static void emit_poly_io_readlines(Compiler *c, const NodeTable *nt, int tio2, const char *tio,
                                   int argc, const int *argv, Buf *b) {
  if (argc > 0 && !io_line_args_spread(c, argv, argc)) {
    int pos[2], np = 0;
    Buf kc = {0};
    for (int k = 0; k < argc; k++) {
      if (nt_kind(nt, argv[k]) == NK_KeywordHashNode) emit_kw_flag(c, struct_kwarg_value(c, argv[k], "chomp"), &kc);
      else if (np++ < 2) pos[np - 1] = argv[k];
    }
    if (np > 2) {
      for (int k = 0; k < argc; k++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[k], b); buf_puts(b, "); "); }
      buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected 0..2)\"); "
                    "(sp_StrArray *)0", np);
    } else if (np) emit_io_readlines_args(c, tio, -1, pos, np, kc.p ? kc.p : "0", b);
    else buf_printf(b, "sp_File_readlines_sep(_t%d, %s, %s)", tio2, g_cgp.writes_rs ? "sp_rs_default()" : "\"\\n\"", kc.p ? kc.p : "0");
    buf_puts(b, "; })");
    free(kc.p);
  } else if (argc > 0) {
    buf_printf(b, "SP_GC_ROOT(_t%d); ", tio2);
    emit_io_readlines_spread(c, tio2, argv, argc, b);
    buf_puts(b, "; })");
  } else {
    buf_printf(b, "sp_File_readlines(_t%d); })", tio2);
  }
}

static void emit_poly_io_nonblock(Compiler *c, const NodeTable *nt, const PolyIoArm *pa,
                                  const char *name, int tio2, const char *tio, int argc, const int *argv, Buf *b) {
  int rd9 = (pa->flags & PIO_F_FLAG1) != 0;
  if (argc == 0) {
    buf_printf(b, "(void)_t%d; sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given 0, expected %s)\"); %s; })",
               tio2, rd9 ? "1..2" : "1", rd9 ? "(const char *)NULL" : "(sp_int)0");
    return;
  }
  Buf x9 = {0}, pre9 = {0};
  char op9[1][32];
  int no_exc9 = emit_nonblock_exc(c, nt, name, argv, argc, rd9 ? "i" : "w", op9, &pre9, &x9);
  if (pre9.p) { buf_printf(b, "SP_GC_ROOT(_t%d); ", tio2); buf_puts(b, pre9.p); }
  if (rd9) {
    emit_io_read_nb_body(c, tio, argv[0], op9[0], x9.p, 0, no_exc9, b);
    buf_puts(b, "; })");
  } else {
    int tw9 = ++g_tmp;
    buf_printf(b, "sp_oint _t%d = ", tw9);
    emit_write_nb_head(c, tio, op9[0], argv[0], b);
    if (no_exc9)
      buf_printf(b, ", %s); _t%d.nil ? sp_box_sym(sp_sym_intern(\"wait_writable\")) : sp_box_int(_t%d.v); })",
                 x9.p, tw9, tw9);
    else
      buf_printf(b, ", 1); _t%d.v; })", tw9);
  }
  free(x9.p); free(pre9.p);
}

static void emit_poly_io_readpartial(Compiler *c, const NodeTable *nt, const char *name,
                                     int tio2, const char *tio, int argc, const int *argv, Buf *b) {
  if (argc == 0 || argc > 2) {
    buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments "
                  "(given %d, expected 1..2)\"); (const char *)0; })", argc);
    return;
  }
  Buf sh = {0};
  if (argc == 2 && emit_io_read_outbuf(c, name, tio, argv, 1, argv[1], 0, b))
    buf_puts(b, "; })");
  else if (argc == 2 && strbuf_slot_text(c, argv[1], &sh)) {
    int tn = ++g_tmp, th = ++g_tmp, tsp = ++g_tmp;
    buf_printf(b, "sp_int _t%d = ", tn);
    emit_int_expr(c, argv[0], b);
    buf_printf(b, "; sp_String *_t%d = %s; SP_GC_ROOT(_t%d); ", th, sh.p, th);
    buf_printf(b, "if (_t%d) { if (sp_String_is_frozen(_t%d)) sp_raise_frozen_str(_t%d->data); "
                  "sp_str_check_mutable(_t%d->data); } ", th, th, th, th);
    buf_printf(b, "const char *_t%d = _t%d ? sp_File_readpartial_into(_t%d, _t%d, _t%d)"
                  " : sp_File_readpartial_or_nil(_t%d, _t%d); ", tsp, th, tio2, tn, th, tio2, tn);
    buf_printf(b, "if (!_t%d) sp_raise_cls(\"EOFError\", \"end of file reached\"); _t%d; })", tsp, tsp);
  } else {
    const char *sbp = argc >= 2 && nt_kind(nt, argv[1]) == NK_LocalVariableReadNode ? nt_str(nt, argv[1], "name") : NULL;
    int tsp = ++g_tmp;
    if (argc >= 2) {
      buf_puts(b, "sp_str_check_mutable("); emit_expr(c, argv[1], b); buf_puts(b, "); ");
      buf_printf(b, "const char *_t%d = ", tsp);
    }
    buf_printf(b, "%s(_t%d, ", argc >= 2 ? "sp_File_readpartial_or_nil" : io_readpartial_entry(name), tio2);
    emit_int_expr(c, argv[0], b);
    buf_puts(b, ")");
    if (argc >= 2) {
      if (sbp) { buf_puts(b, "; "); emit_local_ref(c, argv[1], sbp, b); buf_printf(b, " = _t%d ? _t%d : sp_str_empty", tsp, tsp); }
      buf_printf(b, "; if (!_t%d) sp_raise_cls(\"EOFError\", \"end of file reached\"); _t%d", tsp, tsp);
    }
    buf_puts(b, "; })");
  }
  free(sh.p);
}

/* Emit a table-matched `PolyIoArm` body after `_t<tio2>` (or `_t<trv>` for
   `PIO_PRINT`) has been bound. Returns 0 to fall back to `sp_File_fileno`. */
static int emit_poly_io_table_arm(Compiler *c, int id, const NodeTable *nt, const PolyIoArm *pa,
                                  const char *name, int tio2, const char *tio, int trv,
                                  int boxed_path, int argc, const int *argv, Buf *b) {
  switch (pa->op) {
  case PIO_UNARY:
    if (argc != 0 && !nt_argv_has_splat(nt, argv, argc)) {
      emit_poly_io_wrong_count_of(c, id, "0", tio2, argc, argv, b);
      return 1;
    }
    if ((pa->flags & PIO_F_ARGC0_INNER) && argc != 0) return 0;
    buf_printf(b, "%s(_t%d); })", pa->fn, tio2);
    return 1;
  case PIO_WRITE: {
    if (argc < 1) return 0;
    Repr wk2r = repr_of(c, argv[0]);
    if (wk2r.kind == RK_BOXED) {
      buf_printf(b, "sp_File_write_poly(_t%d, ", tio2);
      emit_boxed(c, argv[0], b);
    } else {
      buf_printf(b, "%s(_t%d, ", wk2r.as_ty == TY_STRING ? "sp_File_write_bin" : "sp_File_write", tio2);
      emit_to_s_expr(c, argv[0], b);
    }
    buf_puts(b, "); })");
    return 1;
  }
  case PIO_PRINT:
    emit_poly_io_print(c, id, nt, pa, trv, argc, argv, b);
    return 1;
  case PIO_PUTC:
    if (argc == 1) {
      buf_printf(b, "sp_File_putc(_t%d, ", tio2); emit_boxed(c, argv[0], b); buf_puts(b, "); })");
      return 1;
    }
    if (!nt_argv_has_splat(nt, argv, argc)) { emit_poly_io_wrong_count(c, id, pa, tio2, argc, argv, b); return 1; }
    return 0;
  case PIO_BM_GETC: {
    int tg = ++g_tmp;
    buf_printf(b, "const char *_t%d = sp_File_getc(_t%d); ", tg, tio2);
    if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "_t%d ? sp_box_str_new(_t%d) : sp_box_nil(); })", tg, tg);
    else buf_printf(b, "_t%d; })", tg);
    return 1;
  }
  case PIO_BM_READER: {
    char call[96];
    snprintf(call, sizeof call, "%s(_t%d)", pa->fn, tio2);
    if (repr_of(c, id).kind == RK_BOXED) emit_boxed_text(c, pa->ret_ty, call, b); else buf_puts(b, call);
    buf_puts(b, "; })");
    return 1;
  }
  case PIO_BM_UNGET: {
    int ta = ++g_tmp, is_byte = (pa->flags & PIO_F_FLAG1) != 0;
    buf_printf(b, "SP_GC_ROOT(_t%d); ", tio2);
    if (is_byte && repr_as_ty(c, argv[0]) == TY_INT && repr_of(c, argv[0]).kind != RK_BOXED) {
      buf_printf(b, "sp_int _t%d = ", ta); emit_int_expr(c, argv[0], b);
      buf_printf(b, "; sp_File_ungetbyte(_t%d, _t%d); ", tio2, ta);
    } else if (is_byte) {
      emit_root_boxed_node(c, argv[0], ta, " ", b);
      buf_printf(b, "if (_t%d.tag == SP_TAG_INT) sp_File_ungetbyte(_t%d, _t%d.v.i); else sp_File_ungetc(_t%d, _t%d); ",
                 ta, tio2, ta, tio2, ta);
    } else {
      emit_root_boxed_node(c, argv[0], ta, " ", b);
      buf_printf(b, "sp_File_ungetc(_t%d, _t%d); ", tio2, ta);
    }
    emit_poly_io_nil_tail(c, id, b);
    return 1;
  }
  case PIO_BM_GETBYTE: {
    int tg = ++g_tmp;
    buf_printf(b, "sp_oint _t%d = sp_File_getbyte(_t%d); ", tg, tio2);
    if (repr_of(c, id).kind == RK_OPT) buf_printf(b, "_t%d; })", tg);
    else buf_printf(b, "_t%d.nil ? sp_box_nil() : sp_box_int(_t%d.v); })", tg, tg);
    return 1;
  }
  case PIO_BM_CLOSE_HALF:
    buf_printf(b, "sp_File_close_half(_t%d, %d); ", tio2, (pa->flags & PIO_F_FLAG1) != 0);
    emit_poly_io_nil_tail(c, id, b);
    return 1;
  case PIO_BM_BINMODE:
  case PIO_BM_SET_ENC:
    if (pa->op == PIO_BM_BINMODE) buf_printf(b, "sp_File_set_binmode(_t%d); ", tio2);
    else {
      int ta = ++g_tmp, tb = ++g_tmp;
      buf_printf(b, "SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tio2, ta);
      emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", ta, tb);
      if (argc == 2) emit_boxed(c, argv[1], b); else buf_puts(b, "sp_box_nil()");
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_File_set_encoding(_t%d, _t%d, _t%d); ", tb, tio2, ta, tb);
    }
    if (repr_of(c, id).kind == RK_BOXED) emit_boxed_text(c, TY_IO, tio, b); else buf_puts(b, tio);
    buf_puts(b, "; })");
    return 1;
  case PIO_TTY_CTL:
    emit_io_tty_ctl(c, pa->fn, (pa->flags & PIO_F_FLAG1) ? "sp_File_tty_set" : "sp_File_tty_mode_opts",
                    tio, argc, argv, b);
    buf_puts(b, "; })");
    return 1;
  case PIO_TO_IO:
    buf_printf(b, "_t%d; })", tio2);
    return 1;
  case PIO_REOPEN:
    emit_io_reopen_poly(c, tio, argv[0], b);
    buf_puts(b, "; })");
    return 1;
  case PIO_BOOL_SETTER:
    if (argc != 1 && !nt_argv_has_splat(nt, argv, argc)) {
      emit_poly_io_wrong_count_of(c, id, "1", tio2, argc, argv, b);
      return 1;
    }
    if ((pa->flags & PIO_F_ARGC1_INNER) && argc < 1) return 0;
    emit_io_bool_setter(c, id, tio, pa->fn, (pa->flags & PIO_F_ROOT_SETTER) != 0, argv[0], b);
    return 1;
  case PIO_PATH:
    if (boxed_path) {
      char fp[48];
      snprintf(fp, sizeof fp, "sp_IO_path(_t%d)", tio2);
      emit_boxed_text(c, TY_STRING, fp, b);
      buf_puts(b, "; })");
    } else buf_printf(b, "sp_IO_path(_t%d); })", tio2);
    return 1;
  case PIO_READLINES:
    emit_poly_io_readlines(c, nt, tio2, tio, argc, argv, b);
    return 1;
  case PIO_REWIND: {
    int boxed = repr_of(c, id).kind == RK_BOXED;
    buf_printf(b, "%ssp_File_rewind(_t%d)%s; })", boxed ? "sp_box_int(" : "", tio2, boxed ? ")" : "");
    return 1;
  }
  case PIO_NONBLOCK:
    emit_poly_io_nonblock(c, nt, pa, name, tio2, tio, argc, argv, b);
    return 1;
  case PIO_READ:
    if (argc > 2) emit_io_read_overcount(c, name, tio, argv, argc, "0..2", b);
    else if (argc == 1) emit_io_read_len_call(c, tio, argv[0], b);
    else if (argc >= 1) { buf_printf(b, "sp_File_read_n(_t%d, ", tio2); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); }
    else buf_printf(b, "sp_File_read(_t%d)", tio2);
    buf_puts(b, "; })");
    return 1;
  case PIO_SEEK:
    if (argc < 1) { emit_poly_io_wrong_count(c, id, pa, tio2, argc, argv, b); return 1; }
    buf_printf(b, "sp_File_seek(_t%d, ", tio2);
    emit_int_expr_offt(c, argv[0], b); buf_puts(b, ", ");
    if (argc >= 2) { buf_puts(b, "sp_io_whence("); emit_boxed(c, argv[1], b); buf_puts(b, ")"); }
    else buf_puts(b, "0");
    buf_puts(b, "); })");
    return 1;
  case PIO_PREAD:
    if (argc < 1) { emit_poly_io_wrong_count(c, id, pa, tio2, argc, argv, b); return 1; }
    buf_printf(b, "%s(_t%d, ", io_pread_entry(argc), tio2);
    emit_int_expr(c, argv[0], b); buf_puts(b, ", ");
    if (argc >= 2) emit_int_expr_offt(c, argv[1], b); else buf_puts(b, "0");
    buf_puts(b, "); })");
    return 1;
  case PIO_PWRITE:
    if (argc < 1) { emit_poly_io_wrong_count(c, id, pa, tio2, argc, argv, b); return 1; }
    buf_printf(b, "%s(_t%d, ", repr_as_ty(c, argv[0]) == TY_STRING ? "sp_File_pwrite_bin" : "sp_File_pwrite", tio2);
    emit_to_s_expr(c, argv[0], b); buf_puts(b, ", ");
    if (argc >= 2) emit_int_expr_offt(c, argv[1], b); else buf_puts(b, "0");
    buf_puts(b, "); })");
    return 1;
  case PIO_LINE_READ:
    if ((pa->flags & PIO_F_IS_GETS) && argc == 0) { buf_printf(b, "sp_File_gets(_t%d); })", tio2); return 1; }
    if (io_line_args_spread(c, argv, argc)) emit_io_line_read_spread(c, name, tio2, argv, argc, b);
    else { buf_printf(b, "SP_GC_ROOT(_t%d); ", tio2); emit_io_line_read(c, name, tio, argv, argc, b); }
    buf_puts(b, "; })");
    return 1;
  case PIO_READPARTIAL:
    emit_poly_io_readpartial(c, nt, name, tio2, tio, argc, argv, b);
    return 1;
  case PIO_CLOSE:
    buf_printf(b, "(void)sp_File_close(_t%d); sp_box_nil(); })", tio2);
    return 1;
  case PIO_SYSWRITE:
  case PIO_TIMEOUT_SET:
    return 0;
  }
  return 0;
}

/* Non-`PolyIoArm` unboxed IO arms: io/console library readers, socket arms,
   File::Stat mode/fields/predicates, readiness wait, or `sp_File_fileno` fallback. */
static void emit_poly_io_other_arm(Compiler *c, int id, const NodeTable *nt, const BuiltinOp *lop,
                                   const SockArm *sa, const char *name, int recv,
                                   int tio2, const char *tio, int argc, const int *argv, Buf *b) {
  if (bop_io_library_row(lop) && emit_builtin_op_arm_text(c, id, recv, TY_IO, name, tio, 0, b))
    buf_puts(b, "; })");
  else if (sa && emit_poly_socket_arm(c, id, nt, sa, tio2, tio, argc, argv, b)) {}
  else if (boxed_stat_name(name)) {
    int k = stat_field_slot(name);
    emit_stat_handle_only(tio2, name, b);
    if (k < 0)
      buf_printf(b, "%ssp_stat_mode(_t%d)%s; })", repr_opt_producer(c, id) ? "sp_oint_of(" : "", tio2,
                 repr_opt_producer(c, id) ? ")" : "");
    else if (repr_opt_producer(c, id)) buf_printf(b, "sp_stat_field(_t%d, %d); })", tio2, k);
    else buf_printf(b, "sp_oint_arg(sp_stat_field(_t%d, %d)); })", tio2, k);
  } else if (argc == 0 && boxed_stat_pred(name) >= 0) {
    int sp = boxed_stat_pred(name);
    emit_stat_handle_only(tio2, name, b);
    if (sp >= 100) buf_printf(b, "sp_stat_type_pred(_t%d, %d); })", tio2, sp - 100);
    else if (sp_streq(name, "size?"))
      buf_printf(b, "%ssp_stat_size_q(_t%d)%s; })", repr_opt_producer(c, id) ? "" : "sp_oint_arg(", tio2,
                 repr_opt_producer(c, id) ? "" : ")");
    else buf_printf(b, "sp_stat_pred(_t%d, %d); })", tio2, sp);
  } else if (is_io_wait(name)) {
    emit_io_wait(c, name, argc, argv, tio, b);
    buf_puts(b, "; })");
  } else {
    buf_printf(b, "sp_File_fileno(_t%d); })", tio2);
  }
}

/* the IO methods on a poly receiver that may hold a stream (write, read, gets, puts, print, ...) */
int emit_call_poly_io_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  if (recv >= 0 && cplan_send_kernel_fn(c, id)) return 0;
  if (recv >= 0 && g_io_split_skip != id && cplan_send_kernel_io_split(c, id) &&
      emit_kernel_io_split(c, id, b, nt, name, recv, argc, argv))
    return 1;
  if (emit_io_read_nonblock_outbuf(c, id, b)) return 1;
  if (recv < 0 || repr_as_ty(c, recv) != TY_POLY) return 0;
  const PolyIoArm *pa = poly_io_arm_find(name);
  const SockArm *sa = sock_arm_find(name);
  const DescCtrlArm *dc = desc_ctrl_find(name);
  if (!(poly_io_arm_matches(c, id, nt, pa, argc, argv) ||
        sock_poly_matches(nt, sa, argc, argv) ||
        (is_printf_name(name) && boxed_printf_list_ok(c, argv, argc)) ||
        boxed_io_library_call(c, id, name) ||
        poly_io_codepoint_enum(c, id) ||
        (((boxed_desc_control_arity(name, argc) && !nt_argv_has_splat(nt, argv, argc)) || (dc && dc->op == DESC_IOCTL)) &&
         !(dc && dc->op == DESC_ADVISE && repr_as_ty(c, argv[0]) != TY_SYMBOL) &&
         !comp_name_answered(c, name, 1) && !attr_writer_named(c, id, -1, name)) ||
        (argc == 0 && boxed_stat_name(name) && !comp_name_answered(c, name, 1)) ||
        (is_io_wait(name) && argc <= 1) ||
        (argc == 0 && boxed_stat_pred(name) >= 0 && !comp_name_answered(c, name, 1))))
    return 0;
  if (poly_io_has_user_candidate(c, id, name, argc)) return 0;
  int tio2 = ++g_tmp;
  char tio[32]; snprintf(tio, sizeof tio, "_t%d", tio2);
  const BuiltinOp *lop = cplan_builtin_op_row(c, id, TY_IO, name, 0, NULL);
  if (emit_poly_io_pre_unbox(c, id, b, nt, name, recv, argc, argv, pa, sa, lop, tio2)) return 1;
  if (dc && dc->op == DESC_IOCTL && (!boxed_desc_control_arity(name, argc) || nt_argv_has_splat(nt, argv, argc))) return emit_io_ioctl_list(c, id, recv, NULL, b);
  if (boxed_desc_control_arity(name, argc) && dc) {
    emit_poly_io_desc_ctrl(c, id, nt, dc, name, recv, argc, argv, tio2, b);
    return 1;
  }
  int boxed_path = argc == 0 && pa && pa->op == PIO_PATH && repr_of(c, id).kind == RK_BOXED;
  int tdr = emit_poly_io_alt_handle_prefix(c, pa, name, recv, argc, boxed_path, b);
  int tp = pa && pa->op == PIO_PRINT, trv = tp ? ++g_tmp : 0;
  if (tp) buf_printf(b, "({ sp_RbVal _t%d = ", trv);
  else buf_printf(b, "({ sp_File *_t%d = sp_poly_as_io(", tio2);
  if (tdr) buf_printf(b, "_t%d", tdr);
  else emit_boxed(c, recv, b);
  if (tp) buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", trv);
  else buf_printf(b, ", \"%s\"); ", name);
  if (pa) {
    if (!emit_poly_io_table_arm(c, id, nt, pa, name, tio2, tio, trv, boxed_path, argc, argv, b))
      buf_printf(b, "sp_File_fileno(_t%d); })", tio2);
  } else {
    emit_poly_io_other_arm(c, id, nt, lop, sa, name, recv, tio2, tio, argc, argv, b);
  }
  if (tdr) buf_puts(b, "; })");
  return 1;
}

/* syswrite takes exactly one argument, where write takes any number: a
   longer list was written as write's, and its statement text did not
   build. CRuby evaluates the arguments, raises NoMethodError for a nil
   handle, then ArgumentError. A splat's count is the run time's: the
   arguments are gathered, checked for exactly one, and that one is written
   as a boxed operand is (it was read as one String operand, and the C did
   not build). */
static int emit_io_syswrite_count(Compiler *c, const char *r, const int *argv, int argc, Buf *b) {
  int splat = nt_argv_has_splat(c->nt, argv, argc);
  if (splat) {
    int tf = ++g_tmp, tp = ++g_tmp;
    buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ",
               tf, r, tf, tp, tp);
    emit_push_arg_list(c, argv, argc, tp, b);
    buf_printf(b, "if (!_t%d) sp_nil_recv(\"syswrite\"); sp_arity_check(_t%d->len, 1, 1, NULL); "
                  "sp_File_syswrite_poly(_t%d, sp_PolyArray_get(_t%d, 0)); })",
               tf, tp, tf, tp);
    return 1;
  }
  if (argc == 1) return 0;
  int tf = ++g_tmp;
  char msg[96]; arity_message(msg, sizeof msg, argc, 1, 1, NULL);
  buf_printf(b, "({ sp_File *_t%d = %s; ", tf, r);
  for (int k = 0; k < argc; k++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[k], b); buf_puts(b, "); "); }
  buf_printf(b, "if (!_t%d) sp_nil_recv(\"syswrite\"); sp_raise_cls(\"ArgumentError\", \"%s\"); (sp_int)0; })",
             tf, msg);
  return 1;
}

/* A write lowered to one call per operand (write, print and puts with
   several, printf, which formats its operands first) names the handle in
   each call: a receiver with an effect ran once per operand, and printf's
   ran after its operands. Such a receiver is held in a rooted temp first,
   ahead of the operands, as CRuby evaluates it; `rb` then names the temp. */
static void io_hold_effectful_recv(Compiler *c, const char *name, int recv, int argc, Buf *rb) {
  if (!((argc >= 2 && (is_io_write(name) || is_text_print(name))) || (argc >= 1 && is_printf_name(name))) ||
      !subtree_has_side_effect(c, recv)) return;
  int th = ++g_tmp;
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_File", th, rb->p, "\n");
  rb->len = 0;
  buf_printf(rb, "_t%d", th);
}

/* read, readpartial and sysread take (len, buf) and pread (len, off, buf);
   a longer list was read as though its last arguments were a buffer, and
   an Integer there did not build. CRuby evaluates the arguments and raises
   ArgumentError before it reads, NoMethodError for a nil handle. `expected`
   is the counts the method takes. */
static void emit_io_read_overcount(Compiler *c, const char *name, const char *r, const int *argv, int argc,
                                   const char *expected, Buf *b) {
  int tf = ++g_tmp;
  buf_printf(b, "({ sp_File *_t%d = %s; ", tf, r);
  for (int k = 0; k < argc; k++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[k], b); buf_puts(b, "); "); }
  buf_printf(b, "if (!_t%d) sp_nil_recv(\"%s\"); ", tf, name);
  buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected %s)\"); "
                "(const char *)0; })", argc, expected);
}

/* the instance methods of an IO / File handle (TY_IO) */
/* pread(len, off[, buf]) and pwrite(str, off) on a boxed receiver: the
   receiver and then every argument run before the handle is unboxed, so a
   receiver that is no IO raises NoMethodError after them, as in CRuby.
   The held arguments convert once the handle is known, the first operand
   ahead of the offset as rb_io_pread and rb_io_pwrite do (pread's length
   with to_int, pwrite's operand with to_s; a nil length is worded as
   NUM2LONG words it, a nil offset as NUM2OFFT does); without an offset
   the handle raises CRuby's ArgumentError. A pread buffer that is a plain local is
   checked mutable and rebound to the read result, as the typed arm does
   (#3131, #3335). Through the general arm, pwrite's string ran ahead of
   the receiver (its to_s went in front of the statement), the offset never
   ran on a nil receiver, and a buffer never ran. */
static int emit_boxed_positional_io(Compiler *c, int recv, const char *name, int argc,
                                    const int *argv, int tio, Buf *b) {
  int is_w = name[1] == 'w';   /* pwrite, beside pread */
  if (!is_positional_io(name)) return 0;
  if (nt_argv_has_splat(c->nt, argv, argc)) {
    if (!is_w) return 0;
    buf_puts(b, "({ ");
    int receiver = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
    int args = ++g_tmp;
    emit_root_new(b, "sp_PolyArray", args, " ");
    emit_push_arg_list(c, argv, argc, args, b);
    buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"pwrite\"); "
                  "sp_arity_check(_t%d->len, 2, 2, NULL); "
                  "sp_File_pwrite_poly(_t%d, sp_PolyArray_get(_t%d, 0), sp_PolyArray_get(_t%d, 1)); })",
               tio, receiver, args, tio, args, args);
    return 1;
  }
  if (argc < 1 || argc > (is_w ? 2 : 3)) return 0;
  int trv = ++g_tmp, th[3] = {0, 0, 0}, toff = ++g_tmp, tfirst = ++g_tmp;
  buf_puts(b, "({ ");
  trv = hold_operand(c, recv, TY_POLY, 1, trv, 1, " ", b);
  for (int i = 0; i < argc; i++) {
    th[i] = hold_operand(c, argv[i], TY_POLY, 1, ++g_tmp, 1, " ", b);
  }
  buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"%s\"); ", tio, trv, name);
  /* both take the offset: one argument is the handle's ArgumentError */
  if (argc < 2)
    buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given 1, expected %s)\"); ",
               is_w ? "2" : "2..3");
  if (is_w) {
    buf_printf(b, "sp_File_pwrite_poly(_t%d, _t%d, ", tio, th[0]);
    if (argc >= 2) buf_printf(b, "_t%d", th[1]);
    else buf_puts(b, "sp_box_nil()");
    buf_puts(b, "); })");
    return 1;
  }
  buf_printf(b, "sp_int _t%d = sp_poly_arg_int_chk_w(_t%d, 0); ", tfirst, th[0]);
  if (argc >= 2) buf_printf(b, "sp_int _t%d = sp_poly_arg_int_chk_w(_t%d, 2); ", toff, th[1]);
  else buf_printf(b, "sp_int _t%d = 0; ", toff);
  if (argc == 3) emit_pread_buffer_result(tio, tfirst, toff, th[2], 0, b);
  else buf_printf(b, "%s(_t%d, _t%d, _t%d); })", io_pread_entry(argc), tio, tfirst, toff);
  return 1;
}

typedef enum {
  IO_TIMEOUT_SET, IO_CHOWN, IO_WAIT, IO_READ, IO_BOOL_FLAG_SET, IO_PREAD,
  IO_PWRITE, IO_REOPEN, IO_NONBLOCK, IO_READPARTIAL, IO_EACH_UNIT,
  IO_EACH_LINE, IO_READLINES, IO_LSHIFT, IO_TTY_CTL, IO_SYNC_SET,
} IoOp;

typedef struct { const char *name; IoOp op; const char *fn; int flag; } IoArm;

static const IoArm *io_arm_find(const char *name) {
  static const IoArm tbl[] = {
    { "timeout=",         IO_TIMEOUT_SET,   NULL,                        0 },
    { "chown",            IO_CHOWN,         NULL,                        0 },
    { "wait_readable",    IO_WAIT,          NULL,                        0 },
    { "wait_writable",    IO_WAIT,          NULL,                        0 },
    { "wait_priority",    IO_WAIT,          NULL,                        0 },
    { "wait",             IO_WAIT,          NULL,                        0 },
    { "read",             IO_READ,          NULL,                        0 },
    { "close_on_exec=",   IO_BOOL_FLAG_SET, "sp_File_set_close_on_exec", 0 },
    { "autoclose=",       IO_BOOL_FLAG_SET, "sp_File_set_autoclose",     0 },
    { "pread",            IO_PREAD,         NULL,                        0 },
    { "pwrite",           IO_PWRITE,        NULL,                        0 },
    { "reopen",           IO_REOPEN,        NULL,                        0 },
    { "read_nonblock",    IO_NONBLOCK,      NULL,                        1 },
    { "write_nonblock",   IO_NONBLOCK,      NULL,                        0 },
    { "readpartial",      IO_READPARTIAL,   NULL,                        1 },
    { "sysread",          IO_READPARTIAL,   NULL,                        0 },
    { "each_char",        IO_EACH_UNIT,     "each_char",                 0 },
    { "each_byte",        IO_EACH_UNIT,     "each_byte",                 1 },
    { "each_codepoint",   IO_EACH_UNIT,     "each_codepoint",            2 },
    { "each_line",        IO_EACH_LINE,     "each_line",                 0 },
    { "each",             IO_EACH_LINE,     "each_line",                 0 },
    { "readlines",        IO_READLINES,     NULL,                        0 },
    { "<<",               IO_LSHIFT,        NULL,                        0 },
    { "__sp_tty_mode",    IO_TTY_CTL,       "sp_File_tty_mode",          0 },
    { "__sp_tty_restore", IO_TTY_CTL,       "sp_File_tty_restore",       0 },
    { "__sp_tty_set",     IO_TTY_CTL,       "sp_File_tty_set",           1 },
    { "sync=",            IO_SYNC_SET,      NULL,                        0 },
  };
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
    if (sp_streq(name, tbl[i].name)) return &tbl[i];
  return NULL;
}

int emit_call_io_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  if (emit_io_read_nonblock_outbuf(c, id, b)) return 1;
  if (strbuf_io_outbuf(c, id) >= 0) {
    int handle = native_handle_wanted(c, id);
    if (!handle) buf_puts(b, "sp_strbuf_read(");
    emit_strbuf_io_read(c, id, b);
    if (!handle) buf_puts(b, ")");
    return 1;
  }
  if (recv >= 0 && repr_as_ty(c, recv) == TY_IO) {
    const IoArm *ia = io_arm_find(name);
    if (ia && ia->op == IO_TIMEOUT_SET && argc == 1)
      return emit_io_timeout_set(c, id, recv, argv[0], b);
    if (ia && ia->op == IO_PWRITE && argc >= 1 && nt_argv_has_splat(nt, argv, argc) &&
        emit_boxed_positional_io(c, recv, name, argc, argv, ++g_tmp, b))
      return 1;
    const char *r = NULL;
    Buf rb = {0};
    emit_expr(c, recv, &rb);
    io_hold_effectful_recv(c, name, recv, argc, &rb);
    if (!argc && sp_streq(name, "size")) guard_io_builtin_recv(c, id, name, 0, &rb);
    /* (nil has none of an IO's methods but Object's and Kernel's private ones: a receiver the nil fact says may
       be nil raises the NoMethodError a call on nil does, where the runtime reads the NULL as a closed stream) */
    if (!recv_never_nil(c, recv) && !nt_safe_nav(nt, id) && !view_nil_tested(c, recv) &&
        core_method_vis("NilClass", name, 1, NULL) != 1) {
      int t = ++g_tmp;
      Buf nb = {0};
      buf_printf(&nb, "({ sp_File *_t%d = %s; if (SP_UNLIKELY(!_t%d)) sp_nil_recv_raise(\"%s\"); _t%d; })",
                 t, rb.p ? rb.p : "NULL", t, name, t);
      free(rb.p);
      rb = nb;
    }
    r = rb.p ? rb.p : "NULL";
    /* f.chown(uid, gid): fchown(2) of the descriptor; a nil id leaves it
       unchanged and the instance form evaluates to 0, not the path count (#3104) */
    if (ia && ia->op == IO_CHOWN && argc == 2) {
      buf_printf(b, "((void)sp_File_chown(%s, ", r);
      for (int ci = 0; ci < 2; ci++) {
        if (ci) buf_puts(b, ", ");
        emit_chown_id(c, argv[ci], b);
      }
      buf_puts(b, "), (sp_int)0)");
      free(rb.p); return 1;
    }
    /* builtin-op rows (builtin_ops.c), over the receiver rendered above */
    if (emit_builtin_op_text(c, id, recv, TY_IO, name, r, b)) { free(rb.p); return 1; }
    /* A handle's class is a runtime property (a socket kind, a path-backed
       File, a bare stream), so the ancestor walk runs on the kind rather than
       on a static class id. */
    if (argc == 1 && is_kind_query(name)) {
      const char *fn = sp_streq(name, "instance_of?") ? "sp_io_instance_of" : "sp_io_is_a";
      char icq[192];
      const char *icn = isa_match_name(nt, argv[0], icq, sizeof icq);
      if (icn) {
        buf_printf(b, "%s(%s, \"%s\")", fn, r, icn);
        free(rb.p); return 1;
      }
      TyKind kt = repr_as_ty(c, argv[0]);
      if (kt == TY_CLASS || kt == TY_POLY) {
        buf_printf(b, "%s(%s, sp_class_to_s(sp_isa_class_arg(", fn, r);
        if (kt == TY_CLASS) buf_puts(b, "sp_box_class(");
        emit_expr(c, argv[0], b);
        buf_puts(b, kt == TY_CLASS ? "))))" : ")))");
        free(rb.p); return 1;
      }
    }
    if (sp_feature_required("socket")) {
      const SockArm *sa = sock_arm_find(name);
      if (sa && emit_io_socket_typed(c, id, nt, sa, r, argc, argv, b)) { free(rb.p); return 1; }
    }
    if (is_line_read(name)) {
      if (io_line_args_spread(c, argv, argc)) {
        int rf = ++g_tmp;
        buf_printf(b, "({ sp_File *_t%d = %s; ", rf, r);
        emit_io_line_read_spread(c, name, rf, argv, argc, b);
        buf_puts(b, "; })");
      }
      else emit_io_line_read(c, name, r, argv, argc, b);
      free(rb.p); return 1;
    }
    /* (the format a splat's first element: as the boxed receiver's printf takes it, below) */
    if (is_printf_name(name) && argc >= 1 && nt_kind(nt, argv[0]) == NK_SplatNode) {
      int tpa = ++g_tmp, tfv = ++g_tmp, tio = ++g_tmp;
      /* (the receiver held ahead of the arguments, which may rebind it) */
      buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); ", tio, r, tio);
      emit_root_new(b, "sp_PolyArray", tpa, " ");
      emit_push_format_arg_list(c, argv, argc, tpa, b);
      buf_printf(b, "if (_t%d->len == 0) sp_raise_cls(\"ArgumentError\", \"too few arguments\"); ", tpa);
      buf_printf(b, "sp_RbVal _t%d = sp_PolyArray_shift(_t%d); SP_GC_ROOT_RBVAL(_t%d); ", tfv, tpa, tfv);
      buf_printf(b, "sp_File_write_bin(_t%d, sp_str_format_polyarr(sp_poly_arg_str_chk(_t%d), _t%d)); sp_box_nil(); })",
                 tio, tfv, tpa);
      free(rb.p); return 1;
    }
    if (is_printf_name(name) && argc >= 1) {
      int tfp = ++g_tmp, tfa = ++g_tmp;
      Buf ffb; memset(&ffb, 0, sizeof ffb);
      emit_str_expr(c, argv[0], &ffb);
      emit_indent(g_pre, g_indent);
      emit_root_cstr(g_pre, tfp, ffb.p ? ffb.p : "\"\"", "\n");
      free(ffb.p);
      emit_pre_format_args(c, argv, argc, tfa);
      buf_printf(b, "({ sp_File_write_bin(%s, %s(_t%d, _t%d)); sp_box_nil(); })", r, str_format_fn(c, argv[0]), tfp, tfa);
      free(rb.p); return 1;
    }
    if (is_io_write(name)) {
      int is_sw = is_io_syswrite(name);
      if (is_sw && emit_io_syswrite_count(c, r, argv, argc, b)) { free(rb.p); return 1; }
      { int has_splat = 0, listable = !is_sw;
        if (nt_safe_nav(nt, id)) listable = 0;
        for (int k = 0; k < argc && listable; k++) {
          if (nt_kind(nt, argv[k]) == NK_KeywordHashNode) listable = 0;
          else if (nt_kind(nt, argv[k]) == NK_SplatNode) {
            int so = nt_ref(nt, argv[k], "expression");
            if (splat_operand_ok(c, so >= 0 ? so : argv[k])) has_splat = 1; else listable = 0;
          }
        }
        if (listable && has_splat) {
          int tio4 = ++g_tmp, tpa4 = ++g_tmp, tn4 = ++g_tmp;
          buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ",
                     tio4, r, tio4, tpa4, tpa4);
          emit_push_arg_list(c, argv, argc, tpa4, b);
          buf_printf(b, "if (_t%d->len != 1) sp_io_check_writable(_t%d); sp_int _t%d = 0; "
                        "for (sp_int _i = 0; _i < _t%d->len; _i++) _t%d += sp_File_write_poly(_t%d, _t%d->data[_i]); _t%d; })",
                     tpa4, tio4, tn4, tpa4, tn4, tio4, tpa4, tn4);
          free(rb.p); return 1;
        }
      }
      if (argc == 1) {
        Repr operand = repr_of(c, argv[0]);
        if (operand.kind == RK_BOXED || operand.as_ty != TY_STRING) {
          int tf = ++g_tmp;
          buf_puts(b, "({ "); emit_root_ptr(b, "sp_File", tf, r, " ");
          int value = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
          buf_printf(b, "sp_File_%s_poly(_t%d, _t%d); })", is_sw ? "syswrite" : "write", tf, value);
        }
        else if (is_sw) {
          int tf = ++g_tmp, ts = ++g_tmp;
          buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); const char *_t%d = ", tf, r, tf, ts);
          emit_str_expr(c, argv[0], b);
          buf_printf(b, "; sp_File_syswrite(_t%d, _t%d, sp_str_byte_len(_t%d)); })", tf, ts, ts);
        }
        else {
          buf_printf(b, "sp_File_write_bin(%s, ", r);
          emit_str_expr(c, argv[0], b);
          buf_puts(b, ")");
        }
      }
      else if (argc >= 2) {
        int tf = ++g_tmp, tw = ++g_tmp;
        int values[argc];
        buf_puts(b, "({ "); emit_root_ptr(b, "sp_File", tf, r, " ");
        Buf *saved_pre = g_pre;
        g_pre = b;
        for (int k = 0; k < argc; k++)
          values[k] = hold_operand(c, argv[k], TY_POLY, 1, ++g_tmp, 1, " ", b);
        g_pre = saved_pre;
        buf_printf(b, "sp_io_check_writable(_t%d); sp_int _t%d = 0;", tf, tw);
        for (int k = 0; k < argc; k++)
          buf_printf(b, " _t%d += sp_File_write_poly(_t%d, _t%d);", tw, tf, values[k]);
        buf_printf(b, " _t%d; })", tw);
      }
      else if (is_sw) buf_puts(b, "0");
      else buf_printf(b, "({ sp_io_check_writable(%s); (sp_int)0; })", r);
      free(rb.p); return 1;
    }
    if (is_text_print(name)) {
      int is_puts = is_puts_name(name);
      Buf *abs = (Buf *)sp_xcalloc(argc > 0 ? (size_t)argc : 1, sizeof(Buf));
      int *aarr = (int *)sp_xcalloc(argc > 0 ? (size_t)argc : 1, sizeof(int));
      int *abin = (int *)sp_xcalloc(argc > 0 ? (size_t)argc : 1, sizeof(int));
      for (int k = 0; k < argc; k++) {
        Repr aktr = repr_of(c, argv[k]);
        TyKind akt = aktr.as_ty;
        abin[k] = (akt == TY_STRING);
        if (nt_kind(nt, argv[k]) == NK_SplatNode) {
          aarr[k] = 2;
          emit_boxed(c, argv[k], &abs[k]);
        }
        else if (is_puts && (ty_is_array(akt) || akt == TY_POLY_ARRAY || aktr.kind == RK_BOXED ||
                        nt_kind(nt, argv[k]) == NK_ArrayNode)) {
          aarr[k] = 1;
          emit_boxed(c, argv[k], &abs[k]);
        }
        else if (is_puts && ty_is_object(akt) && class_puts_to_ary(c, id, argv[k], ty_object_class(akt))) {
          aarr[k] = 1;
          emit_boxed(c, argv[k], &abs[k]);
        }
        else if (akt == TY_STRING) emit_expr(c, argv[k], &abs[k]);
        else if (aktr.kind == RK_BOXED) { aarr[k] = 1; emit_boxed(c, argv[k], &abs[k]); }
        else { buf_puts(&abs[k], "sp_poly_to_s("); emit_boxed(c, argv[k], &abs[k]); buf_puts(&abs[k], ")"); }
      }
      if (argc > 0 || is_puts || g_cgp.uses_ors) {
        emit_indent(g_pre, g_indent);
        buf_puts(g_pre, "({ ");
        /* puts with only splats writes the bare newline when they are all empty */
        int all_splat = is_puts && argc > 0, tsn = 0;
        for (int k = 0; k < argc; k++) if (aarr[k] != 2) all_splat = 0;
        if (all_splat) buf_printf(g_pre, "sp_int _t%d = 0; ", tsn = ++g_tmp);
        for (int k = 0; k < argc; k++) {
          const char *at = abs[k].p ? abs[k].p : "\"\"";
          if (is_puts && aarr[k] == 2) {
            if (all_splat) buf_printf(g_pre, "_t%d += ", tsn);
            buf_printf(g_pre, "sp_File_splat_puts(%s, %s); ", r, at);
          }
          else if (is_puts && aarr[k])
            buf_printf(g_pre, "sp_File_puts_val(%s, %s); ", r, at);
          else if (is_puts) {
            if (abin[k]) buf_printf(g_pre, "sp_File_puts_bin(%s, %s); ", r, at);
            else {
              int ts = ++g_tmp;
              buf_printf(g_pre, "sp_File_puts(%s, ({ const char *_t%d = %s; _t%d ? _t%d : \"\"; })); ",
                         r, ts, at, ts, ts);
            }
          }
          else buf_printf(g_pre, "%s(%s, %s); ",
                          aarr[k] == 2 ? "sp_File_splat_print" : aarr[k] ? "sp_File_write_poly" : abin[k] ? "sp_File_write_bin" : "sp_File_write", r, at);
          free(abs[k].p);
        }
        if (is_puts && argc == 0) buf_printf(g_pre, "sp_File_write(%s, \"\\n\"); ", r);
        if (all_splat) buf_printf(g_pre, "if (!_t%d) sp_File_write(%s, \"\\n\"); ", tsn, r);
        if (!is_puts && g_cgp.uses_ors) buf_printf(g_pre, "sp_File_print_ors(%s); ", r);
        buf_puts(g_pre, "});\n");
      }
      else for (int k = 0; k < argc; k++) free(abs[k].p);
      free(abs); free(aarr); free(abin);
      buf_puts(b, repr_of(c, id).kind == RK_BOXED ? "sp_box_nil()" : "((sp_int)0)");
      free(rb.p); return 1;
    }
    if (ia) {
      if ((ia->op == IO_EACH_UNIT || ia->op == IO_EACH_LINE) && argc == 0 && nt_ref(nt, id, "block") < 0) {
        int boxed = repr_of(c, id).kind == RK_BOXED;
        if (boxed) buf_puts(b, "sp_box_obj(");
        /* (the each an Enumerable method's call on the handle walks, desugar_io_enum_via_each: a stat raises
           NoMethodError for that method) */
        const char *eo = nt_str(nt, id, "io_enum_of");
        if (eo) buf_printf(b, "sp_io_each_enumerator(sp_io_enum_recv(%s, \"%s\"), SPL(\"%s\"))", r, eo, ia->fn);
        else buf_printf(b, "sp_io_each_enumerator(%s, SPL(\"%s\"))", r, ia->fn);
        if (boxed) buf_puts(b, ", SP_BUILTIN_ENUMERATOR)");
        free(rb.p); return 1;
      }
      /* each_line(sep, limit, chomp:) without a block: the line Enumerator, given them */
      if (ia->op == IO_EACH_LINE && argc > 0 && nt_ref(nt, id, "block") < 0 && !io_line_args_spread(c, argv, argc)) {
        int boxed = repr_of(c, id).kind == RK_BOXED, rf = ++g_tmp, ls = ++g_tmp, ll = ++g_tmp, lc = ++g_tmp;
        Buf esep, elim, echomp; memset(&esep, 0, sizeof esep); memset(&elim, 0, sizeof elim); memset(&echomp, 0, sizeof echomp);
        gets_sep_arg_texts(c, argv, argc, 1, &esep, &elim, &echomp);
        buf_puts(b, "({ ");
        emit_root_ptr(b, "sp_File", rf, r, " ");
        buf_printf(b, "const char *_t%d = sp_strface_bc_bytes(%s); SP_GC_ROOT_STR(_t%d); sp_int _t%d = %s; sp_bool _t%d = %s;",
                   ls, esep.p, ls, ll, elim.p, lc, echomp.p);
        free(esep.p); free(elim.p); free(echomp.p);
        for (int k = 0; k < argc; k++)
          if (repr_as_ty(c, argv[k]) == TY_INT) {
            buf_printf(b, " if (_t%d == 0) sp_raise_cls(\"ArgumentError\", \"invalid limit: 0 for each_line\");", ll);
            break;
          }
        buf_printf(b, " %ssp_io_line_enumerator_lim(_t%d, _t%d, _t%d, _t%d)%s; })", boxed ? "sp_box_obj(" : "",
                   rf, ls, ll, lc, boxed ? ", SP_BUILTIN_ENUMERATOR)" : "");
        free(rb.p); return 1;
      }
      switch (ia->op) {
      case IO_WAIT:
        if (argc <= 2 || sp_streq(name, "wait")) { emit_io_wait(c, name, argc, argv, r, b); free(rb.p); return 1; }
        break;
      case IO_READ:
        if (nt_argv_has_splat(nt, argv, argc)) {
          int tf = ++g_tmp, tpa = ++g_tmp;
          buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ",
                     tf, r, tf, tpa, tpa);
          emit_push_arg_list(c, argv, argc, tpa, b);
          buf_printf(b, "sp_io_read_splat(_t%d, _t%d); })", tf, tpa);
        }
        else if (argc > 2) emit_io_read_overcount(c, name, r, argv, argc, "0..2", b);
        else if (argc == 2 && emit_io_read_outbuf(c, name, r, argv, 1, argv[1], 1, b)) {}
        else if (argc >= 2 && nt_kind(nt, argv[1]) == NK_LocalVariableReadNode) {
          const char *bnm = nt_str(nt, argv[1], "name");
          int trd = ++g_tmp;
          buf_puts(b, "({ sp_str_check_mutable("); emit_expr(c, argv[1], b); buf_puts(b, "); ");
          buf_printf(b, "const char *_t%d = ", trd);
          emit_io_read_len_call(c, r, argv[0], b);
          buf_puts(b, "; ");
          emit_local_ref(c, argv[1], bnm, b);
          buf_printf(b, " = _t%d ? _t%d : sp_str_empty; _t%d; })", trd, trd, trd);
        }
        else emit_io_read_len_call(c, r, argv[0], b);
        free(rb.p); return 1;
      case IO_BOOL_FLAG_SET:
        if (argc == 1) {
          int tv = ++g_tmp;
          buf_printf(b, "({ sp_bool _t%d = ", tv); emit_cond(c, argv[0], b);
          buf_printf(b, "; %s(%s, _t%d); _t%d; })", ia->fn, r, tv, tv);
          free(rb.p); return 1;
        }
        break;
      case IO_PREAD:
        if (argc >= 1) {
          if (argc > 3) emit_io_read_overcount(c, name, r, argv, argc, "2..3", b);
          else if (argc == 3) emit_io_read_buffer(c, name, r, argv, 2, argv[2], 0, 0, b);
          else {
            buf_printf(b, "%s(%s, ", io_pread_entry(argc), r); emit_int_expr(c, argv[0], b); buf_puts(b, ", ");
            if (argc >= 2) emit_int_expr_offt(c, argv[1], b); else buf_puts(b, "0");
            buf_puts(b, ")");
          }
          free(rb.p); return 1;
        }
        break;
      case IO_PWRITE:
        if (argc >= 1) {
          Repr operand = repr_of(c, argv[0]);
          if (argc == 2 && (operand.kind == RK_BOXED || operand.as_ty == TY_STRING)) {
            int tf = ++g_tmp;
            buf_puts(b, "({ "); emit_root_ptr(b, "sp_File", tf, r, " ");
            int value = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
            int offset = hold_operand(c, argv[1], TY_POLY, 1, ++g_tmp, 1, " ", b);
            buf_printf(b, "sp_File_pwrite_poly(_t%d, _t%d, _t%d); })", tf, value, offset);
          } else {
            buf_printf(b, "%s(%s, ", operand.as_ty == TY_STRING ? "sp_File_pwrite_bin" : "sp_File_pwrite", r);
            emit_to_s_expr(c, argv[0], b); buf_puts(b, ", ");
            if (argc >= 2) emit_int_expr_offt(c, argv[1], b); else buf_puts(b, "0");
            buf_puts(b, ")");
          }
          free(rb.p); return 1;
        }
        break;
      case IO_REOPEN:
        if (argc == 1 && reopen_arg_may_be_io(c, argv[0])) {
          emit_io_reopen_poly(c, r, argv[0], b); free(rb.p); return 1;
        }
        if (argc >= 1) {
          buf_printf(b, "sp_File_reopen(%s, ", r); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
          if (argc >= 2) emit_str_expr(c, argv[1], b); else buf_puts(b, "NULL");
          buf_puts(b, ")"); free(rb.p); return 1;
        }
        break;
      case IO_NONBLOCK:
        if (argc >= 1) {
          int kwh8 = nt_argv_kwh(nt, argv, argc);
          Buf x8 = {0}, pre8 = {0};
          char op8[1][32];
          int rd8 = ia->flag;
          int no_exc8 = emit_nonblock_exc(c, nt, name, argv, argc, rd8 ? "i" : "w", op8, &pre8, &x8);
          if (rd8) {
            int ob = (argc >= 2 && argv[1] != kwh8 && nt_kind(nt, argv[1]) == NK_LocalVariableReadNode) ? argv[1] : -1;
            Buf obset; memset(&obset, 0, sizeof obset);
            int tob = ++g_tmp;
            if (ob >= 0) {
              Buf hr; memset(&hr, 0, sizeof hr);
              if (strbuf_slot_text(c, ob, &hr)) buf_printf(&obset, "sp_String_set_read_bytes(%s, _t%d); ", hr.p, tob);
              else {
                Buf lb; memset(&lb, 0, sizeof lb);
                emit_local_ref(c, ob, nt_str(nt, ob, "name"), &lb);
                buf_printf(&obset, "%s = _t%d; ", lb.p ? lb.p : "", tob);
                free(lb.p);
              }
              free(hr.p);
            }
            if (no_exc8) {
              int te = ++g_tmp;
              buf_printf(b, "({ %s", pre8.p ? pre8.p : "");
              if (ob >= 0) { buf_puts(b, "sp_str_check_mutable("); emit_expr(c, ob, b); buf_puts(b, "); "); }
              buf_printf(b, "sp_bool _e%d; const char *_t%d = sp_sock_read_nb(%s, ", te, tob, r);
              emit_nonblock_operand(c, op8[0], argv[0], 'i', b);
              buf_printf(b, ", %s, 0, &_e%d); ", x8.p, te);
              if (ob >= 0) buf_printf(b, "if (_t%d) { %s} ", tob, obset.p ? obset.p : "");
              buf_printf(b, "_t%d ? sp_box_str_new(_t%d)"
                            " : (_e%d ? sp_box_nil() : sp_box_sym(sp_sym_intern(\"wait_readable\"))); })",
                         tob, tob, te);
            }
            else if (ob >= 0) {
              buf_puts(b, "({ sp_str_check_mutable("); emit_expr(c, ob, b);
              buf_printf(b, "); const char *_t%d = sp_sock_read_nb(%s, ", tob, r); emit_int_expr(c, argv[0], b);
              buf_printf(b, ", 1, 0, NULL); %s_t%d; })", obset.p ? obset.p : "", tob);
            }
            else {
              buf_printf(b, "sp_sock_read_nb(%s, ", r); emit_int_expr(c, argv[0], b);
              buf_puts(b, ", 1, 0, NULL)");
            }
            free(obset.p);
          }
          else if (no_exc8) {
            int tw = ++g_tmp;
            buf_printf(b, "({ %ssp_oint _t%d = ", pre8.p ? pre8.p : "", tw);
            emit_write_nb_head(c, r, op8[0], argv[0], b);
            buf_printf(b, ", %s); _t%d.nil"
                          " ? sp_box_sym(sp_sym_intern(\"wait_writable\")) : sp_box_int(_t%d.v); })", x8.p, tw, tw);
          }
          else {
            emit_write_nb_head(c, r, "", argv[0], b);
            buf_puts(b, ", 1).v");
          }
          free(x8.p); free(pre8.p);
          free(rb.p); return 1;
        }
        break;
      case IO_READPARTIAL:
        if (argc >= 1) {
          if (argc > 2) { emit_io_read_overcount(c, name, r, argv, argc, "1..2", b); free(rb.p); return 1; }
          if (argc == 2 && emit_io_read_outbuf(c, name, r, argv, 1, argv[1], 0, b)) {
            free(rb.p); return 1;
          }
          const char *sbn = (argc >= 2 && nt_kind(nt, argv[1]) == NK_LocalVariableReadNode)
                            ? nt_str(nt, argv[1], "name") : NULL;
          int tsr = ++g_tmp;
          if (argc >= 2) {
            buf_puts(b, "({ sp_str_check_mutable("); emit_expr(c, argv[1], b); buf_puts(b, "); ");
            buf_printf(b, "const char *_t%d = ", tsr);
          }
          buf_printf(b, "%s(%s, ", argc >= 2 ? "sp_File_readpartial_or_nil" : io_readpartial_entry(name), r);
          emit_int_expr(c, argv[0], b); buf_puts(b, ")");
          if (argc >= 2) {
            Buf hr; memset(&hr, 0, sizeof hr);
            if (sbn && strbuf_slot_text(c, argv[1], &hr)) buf_printf(b, "; sp_String_set_read_bytes(%s, _t%d ? _t%d : sp_str_empty)", hr.p, tsr, tsr);
            else if (sbn) { buf_puts(b, "; "); emit_local_ref(c, argv[1], sbn, b); buf_printf(b, " = _t%d ? _t%d : sp_str_empty", tsr, tsr); }
            free(hr.p);
            buf_printf(b, "; if (!_t%d) sp_raise_cls(\"EOFError\", \"end of file reached\"); _t%d; })", tsr, tsr);
          }
          free(rb.p); return 1;
        }
        break;
      case IO_EACH_UNIT:
        if (nt_ref(nt, id, "block") >= 0) {
          int blk2 = nt_ref(nt, id, "block");
          refuse_from_plan(c, id, CRF_CALL_SHAPE, "refuse-call-shape");
          const char *bp2 = block_param_name(c, blk2, 0);
          const char *bpn2 = bp2 ? rename_local(bp2) : NULL;
          int bdy2 = nt_ref(nt, blk2, "body");
          int bbn2 = 0; if (bdy2 >= 0) nt_arr(nt, bdy2, "body", &bbn2);
          int is_byte = ia->flag == 1, is_cp = ia->flag == 2;
          int rf2 = ++g_tmp, lt2 = ++g_tmp;
          buf_puts(b, "({ ");
          emit_root_ptr(b, "sp_File", rf2, r, " ");
          if (is_byte)
            buf_printf(b, "sp_int _t%d; sp_oint _t%db; while (!(_t%db = sp_File_getbyte(_t%d)).nil && (_t%d = _t%db.v, 1)) {", lt2, lt2, lt2, rf2, lt2, lt2);
          else if (is_cp)
            buf_printf(b, "const char *_t%dc; sp_int _t%d; while ((_t%dc = sp_File_getc(_t%d)) != NULL"
                          " && (_t%d = sp_str_ord(_t%dc), 1)) {", lt2, lt2, lt2, rf2, lt2, lt2);
          else
            buf_printf(b, "const char *_t%d = NULL; SP_GC_ROOT_STR(_t%d);"
                          " while ((_t%d = sp_File_getc(_t%d)) != NULL) {", lt2, lt2, lt2, rf2);
          if (bpn2 && file_block_param_poly(c, id, bpn2))
            buf_printf(b, " sp_RbVal lv_%s = %s(_t%d); SP_GC_ROOT_RBVAL(lv_%s);", bpn2,
                       (is_byte || is_cp) ? "sp_box_int" : "sp_box_str_new", lt2, bpn2);
          else if (bpn2 && !is_byte && !is_cp && repr_of_slot(c, scope_local(comp_scope_of(c, blk2), bp2)).handle)
            emit_line_param_decl(c, id, bpn2, lt2, b);
          else if (bpn2) {
            LocalVar *blv2 = (is_byte || is_cp) ? scope_local(comp_scope_of(c, blk2), bp2) : NULL;
            if (blv2 && slot_is_oint(blv2)) buf_printf(b, " sp_oint lv_%s = sp_oint_of(_t%d);", bpn2, lt2);
            else buf_printf(b, " %s lv_%s = _t%d;", (is_byte || is_cp) ? "sp_int" : "const char *", bpn2, lt2);
            if (!is_byte && !is_cp) buf_printf(b, " SP_GC_ROOT_STR(lv_%s);", bpn2);
          }
          emit_io_loop_body(c, blk2, bp2, bbn2, b);
          buf_printf(b, " } (sp_File *)_t%d; })", rf2);
          free(rb.p); return 1;
        }
        break;
      case IO_EACH_LINE:
        if (nt_ref(nt, id, "block") >= 0) {
          int blk = nt_ref(nt, id, "block");
          refuse_from_plan(c, id, CRF_CALL_SHAPE, "refuse-call-shape");
          const char *bp = block_param_name(c, blk, 0);
          const char *bpn = bp ? rename_local(bp) : NULL;
          int bdy = nt_ref(nt, blk, "body");
          int bbn = 0; if (bdy >= 0) nt_arr(nt, bdy, "body", &bbn);
          int lt = ++g_tmp, rf = ++g_tmp;
          buf_puts(b, "({ ");
          emit_root_ptr(b, "sp_File", rf, r, " ");
          free(rb.p); r = NULL;
          int ls = ++g_tmp, ll = ++g_tmp, lc = ++g_tmp;
          if (io_line_args_spread(c, argv, argc)) emit_io_line_args_spread(c, argv, argc, ls, ll, lc, "each_line", b);
          else {
            Buf esep, elim, echomp; memset(&esep, 0, sizeof esep); memset(&elim, 0, sizeof elim); memset(&echomp, 0, sizeof echomp);
            gets_sep_arg_texts(c, argv, argc, 1, &esep, &elim, &echomp);
            buf_printf(b, "const char *_t%d = sp_strface_bc_bytes(%s); SP_GC_ROOT_STR(_t%d); sp_int _t%d = %s; sp_bool _t%d = %s;",
                       ls, esep.p, ls, ll, elim.p, lc, echomp.p);
            free(esep.p); free(elim.p); free(echomp.p);
            for (int k = 0; k < argc; k++)
              if (repr_as_ty(c, argv[k]) == TY_INT) {
                buf_printf(b, " if (_t%d == 0) sp_raise_cls(\"ArgumentError\", \"invalid limit: 0 for each_line\");", ll);
                break;
              }
          }
          buf_printf(b, "const char *_t%d = NULL; SP_GC_ROOT_STR(_t%d);"
                        " while ((_t%d = sp_File_gets_sep(_t%d, _t%d, _t%d, _t%d)) != NULL) {",
                     lt, lt, lt, rf, ls, ll, lc);
          if (bpn && file_block_param_poly(c, id, bpn))
            buf_printf(b, " sp_RbVal lv_%s = sp_box_str_new(_t%d); SP_GC_ROOT_RBVAL(lv_%s);", bpn, lt, bpn);
          else if (bpn) emit_line_param_decl(c, id, bpn, lt, b);
          emit_io_loop_body(c, blk, bp, bbn, b);
          buf_printf(b, " } (sp_File *)_t%d; })", rf);
          return 1;
        }
        break;
      case IO_READLINES:
        if (io_line_args_spread(c, argv, argc)) {
          int rf = ++g_tmp;
          buf_puts(b, "({ "); emit_root_ptr(b, "sp_File", rf, r, " ");
          emit_io_readlines_spread(c, rf, argv, argc, b);
          buf_puts(b, "; })");
        }
        else {
          int rsep = -1;
          Buf rchomp; memset(&rchomp, 0, sizeof rchomp);
          for (int k = 0; k < argc; k++) {
            if (nt_kind(nt, argv[k]) == NK_KeywordHashNode)
              emit_kw_flag(c, struct_kwarg_value(c, argv[k], "chomp"), &rchomp);
            else rsep = argv[k];
          }
          int pos[2], np = 0;
          for (int k = 0; k < argc; k++)
            if (nt_kind(nt, argv[k]) != NK_KeywordHashNode && np < 2) pos[np++] = argv[k];
          TyKind st = np == 1 ? repr_as_ty(c, pos[0]) : TY_UNKNOWN;
          if (np == 2 || (np == 1 && ((!ty_is_string(st)) || repr_of(c, pos[0]).kind == RK_BOXED)))
            emit_io_readlines_args(c, r, -1, pos, np, rchomp.p ? rchomp.p : "0", b);
          else if (rsep < 0 && (!rchomp.p || sp_streq(rchomp.p, "0"))) buf_printf(b, "sp_File_readlines(%s)", r);
          else {
            buf_printf(b, "sp_File_readlines_sep(%s, ", r);
            if (rsep >= 0) emit_expr(c, rsep, b); else buf_puts(b, g_cgp.writes_rs ? "sp_rs_default()" : "\"\\n\"");
            buf_printf(b, ", %s)", rchomp.p ? rchomp.p : "0");
          }
          free(rchomp.p);
        }
        free(rb.p); return 1;
      case IO_LSHIFT:
        if (argc == 1) {
          int t = ++g_tmp;
          int sk = repr_as_ty(c, argv[0]) == TY_STRING;
          int pk = repr_of(c, argv[0]).kind == RK_BOXED;
          buf_printf(b, "({ sp_File *_t%d = %s; %s(_t%d, ", t, r,
                     pk ? "sp_File_write_poly" : sk ? "sp_File_write_bin" : "sp_File_write", t);
          if (pk) emit_boxed(c, argv[0], b);
          else emit_to_s_expr(c, argv[0], b);
          buf_printf(b, "); _t%d; })", t);
          free(rb.p); return 1;
        }
        break;
      case IO_TTY_CTL:
        if ((ia->flag ? argc == 4 : (argc == 1 || argc == 4))) {
          emit_io_tty_ctl(c, ia->fn, ia->flag ? "sp_File_tty_set" : "sp_File_tty_mode_opts", r, argc, argv, b);
          free(rb.p); return 1;
        }
        break;
      case IO_SYNC_SET:
        if (argc >= 1) {
          buf_puts(b, "({ ");
          emit_io_bool_setter(c, id, r, "sp_File_set_sync", 0, argv[0], b);
          free(rb.p); return 1;
        }
        break;
      case IO_TIMEOUT_SET:
      case IO_CHOWN:
        break;
      }
    }
    free(rb.p);
  }
  return 0;
}


/* ARGF's gets, readline, readlines and to_a given a separator, a limit or
   chomp: (emit_io_line_args_spread), as IO's read them; Kernel#readlines
   is ARGF's */
int emit_argf_line_args(Compiler *c, const char *name, int argc, const int *argv, Buf *b) {
  int many = sp_streq(name, "readlines") || sp_streq(name, "to_a");
  if (argc == 0 || (!many && !is_line_read(name))) return 0;
  int ls = ++g_tmp, ll = ++g_tmp, lc = ++g_tmp, tl = ++g_tmp;
  buf_puts(b, "({ ");
  emit_io_line_args_spread(c, argv, argc, ls, ll, lc, many ? name : NULL, b);
  if (many) buf_printf(b, "sp_argf_readlines_sep(_t%d, _t%d, _t%d); })", ls, ll, lc);
  else if (sp_streq(name, "gets")) buf_printf(b, "sp_argf_gets_limit(_t%d, _t%d, _t%d); })", ls, ll, lc);
  else buf_printf(b, "const char *_t%d = sp_argf_gets_limit(_t%d, _t%d, _t%d);"
                     " if (!_t%d) sp_raise_cls(\"EOFError\", \"end of file reached\"); _t%d; })",
                  tl, ls, ll, lc, tl, tl);
  return 1;
}

typedef enum { ARGF_SIMPLE, ARGF_LINE_READ, ARGF_EACH } ArgfOp;
typedef struct { const char *name; ArgfOp op; const char *expr; } ArgfArm;

static const ArgfArm *argf_arm_find(const char *name) {
  static const ArgfArm tbl[] = {
    { "read", ARGF_SIMPLE, "sp_argf_read()" }, { "gets", ARGF_LINE_READ, "sp_argf_gets()" },
    { "readline", ARGF_LINE_READ, "sp_argf_gets()" }, { "readlines", ARGF_SIMPLE, "sp_argf_readlines()" },
    { "to_a", ARGF_SIMPLE, "sp_argf_readlines()" }, { "filename", ARGF_SIMPLE, "sp_argf_filename()" },
    { "path", ARGF_SIMPLE, "sp_argf_filename()" }, { "eof?", ARGF_SIMPLE, "sp_argf_eof()" },
    { "eof", ARGF_SIMPLE, "sp_argf_eof()" }, { "to_s", ARGF_SIMPLE, "SPL(\"ARGF\")" },
    { "each_line", ARGF_EACH, NULL }, { "each_string", ARGF_EACH, NULL }, { "each", ARGF_EACH, NULL },
  };
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
    if (sp_streq(name, tbl[i].name)) return &tbl[i];
  return NULL;
}

typedef enum { DIR_UNARY, DIR_INSPECT, DIR_SEEK, DIR_POS_SET, DIR_EACH } DirOp;
typedef struct { const char *name; DirOp op; const char *fn; int flag; } DirArm;

static const DirArm *dir_arm_find(const char *name) {
  static const DirArm tbl[] = {
    { "read", DIR_UNARY, "sp_Dir_read", 0 }, { "path", DIR_UNARY, "sp_Dir_path_copy", 0 },
    { "to_path", DIR_UNARY, "sp_Dir_path_copy", 0 }, { "inspect", DIR_INSPECT, NULL, 0 },
    { "close", DIR_UNARY, "sp_Dir_close", 0 }, { "rewind", DIR_UNARY, "sp_Dir_rewind", 0 },
    { "tell", DIR_UNARY, "sp_Dir_tell", 0 }, { "pos", DIR_UNARY, "sp_Dir_tell", 0 },
    { "fileno", DIR_UNARY, "sp_Dir_fileno", 0 }, { "seek", DIR_SEEK, NULL, 0 },
    { "pos=", DIR_POS_SET, NULL, 0 }, { "each", DIR_EACH, NULL, 0 },
    { "each_entry", DIR_EACH, NULL, 0 }, { "each_child", DIR_EACH, NULL, 1 },
  };
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
    if (sp_streq(name, tbl[i].name)) return &tbl[i];
  return NULL;
}

/* ARGF's pseudo-IO methods, the Socket::Option and Addrinfo readers, and a Dir handle's methods */
int emit_call_handle_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* ARGF pseudo-IO methods: read the ARGV files (or stdin) in sequence. */
  if (recv >= 0 && repr_as_ty(c, recv) == TY_ARGF) {
    const ArgfArm *aa = argf_arm_find(name);
    if (aa) {
      switch (aa->op) {
      case ARGF_SIMPLE:
        if (emit_argf_line_args(c, name, argc, argv, b)) return 1;
        buf_puts(b, aa->expr);
        return 1;
      case ARGF_LINE_READ: {
        int chomp_kw = argc == 1 && nt_kind(nt, argv[0]) == NK_KeywordHashNode
                       ? struct_kwarg_value(c, argv[0], "chomp") : -1;
        if (chomp_kw >= 0) {
          int tf = ++g_tmp, tl = ++g_tmp;
          buf_printf(b, "({ int _t%d = ", tf);
          emit_kw_flag(c, chomp_kw, b);
          if (g_cgp.writes_rs)
            buf_printf(b, "; const char *_t%d = sp_argf_gets(); SP_GC_ROOT_STR(_t%d); _t%d ? sp_gets_chomp_rs(_t%d) : _t%d; })",
                       tl, tl, tf, tl, tl);
          else
            buf_printf(b, "; const char *_t%d = sp_argf_gets(); SP_GC_ROOT_STR(_t%d);"
                          " _t%d && _t%d && sp_str_byte_len(_t%d) > 0 && _t%d[sp_str_byte_len(_t%d) - 1] == '\\n'"
                          " ? sp_str_chomp(_t%d) : _t%d; })", tl, tl, tl, tf, tl, tl, tl, tl, tl);
          return 1;
        }
        if (emit_argf_line_args(c, name, argc, argv, b)) return 1;
        buf_puts(b, aa->expr);
        return 1;
      }
      case ARGF_EACH:
        if (nt_ref(nt, id, "block") >= 0) {
          int blk = nt_ref(nt, id, "block");
          const char *bp = block_param_name(c, blk, 0);
          const char *bpn = bp ? rename_local(bp) : NULL;
          int bdy = nt_ref(nt, blk, "body");
          int bbn = 0; if (bdy >= 0) nt_arr(nt, bdy, "body", &bbn);
          int lt = ++g_tmp;
          buf_puts(b, "({ ");
          buf_printf(b, "const char *_t%d = NULL; SP_GC_ROOT_STR(_t%d);"
                        " while ((_t%d = sp_argf_gets()) != NULL) {", lt, lt, lt);
          if (bpn) emit_line_param_decl(c, id, bpn, lt, b);
          emit_io_loop_body(c, blk, bp, bbn, b);
          buf_puts(b, " } (&sp_argf_obj); })");
          return 1;
        }
        break;
      }
    }
  }

  /* Socket::Option and Addrinfo readers, and a Dir handle's: builtin-op rows (builtin_ops.c) */
  if (recv >= 0 && (repr_as_ty(c, recv) == TY_SOCKOPT || repr_as_ty(c, recv) == TY_ADDRINFO ||
                    repr_as_ty(c, recv) == TY_DIR) &&
      emit_builtin_op(c, id, recv, repr_as_ty(c, recv), name, b)) return 1;
  /* Dir handle instance methods (#2821) */
  if (recv >= 0 && repr_as_ty(c, recv) == TY_DIR) {
    const DirArm *da = dir_arm_find(name);
    if (da) {
      Buf drb = {0};
      emit_expr(c, recv, &drb);
      const char *dr = drb.p ? drb.p : "NULL";
      switch (da->op) {
      case DIR_UNARY:
        if (argc == 0) { buf_printf(b, "%s(%s)", da->fn, dr); free(drb.p); return 1; }
        break;
      case DIR_INSPECT:
        if (argc == 0) {
          buf_printf(b, "({ const char *_dp = sp_Dir_path(%s);"
                        " sp_sprintf(\"#<Dir:%%s>\", _dp ? _dp : \"\"); })", dr);
          free(drb.p); return 1;
        }
        break;
      case DIR_SEEK:
        if (argc == 1) {
          buf_printf(b, "sp_Dir_seek(%s, ", dr); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
          free(drb.p); return 1;
        }
        break;
      case DIR_POS_SET:
        if (argc == 1) {
          int tp = ++g_tmp;
          buf_printf(b, "({ sp_int _t%d = ", tp); emit_int_expr(c, argv[0], b);
          buf_printf(b, "; sp_Dir_seek(%s, _t%d); _t%d; })", dr, tp, tp);
          free(drb.p); return 1;
        }
        break;
      case DIR_EACH:
        if (nt_ref(nt, id, "block") >= 0) {
          int dblk2 = nt_ref(nt, id, "block");
          const char *dbp = block_param_name(c, dblk2, 0);
          const char *dbpn = dbp ? rename_local(dbp) : NULL;
          int dbdy = nt_ref(nt, dblk2, "body");
          int dbbn = 0; if (dbdy >= 0) nt_arr(nt, dbdy, "body", &dbbn);
          int tdh = ++g_tmp, tdn = ++g_tmp;
          buf_puts(b, "({ ");
          buf_printf(b, "sp_Dir *_t%d = %s; SP_GC_ROOT(_t%d); const char *_t%d = NULL; SP_GC_ROOT_STR(_t%d); ",
                     tdh, dr, tdh, tdn, tdn);
          buf_printf(b, "while ((_t%d = sp_Dir_read(_t%d)) != NULL) {", tdn, tdh);
          if (da->flag)
            buf_printf(b, " if (sp_str_eq(_t%d, (&(\"\\xff\" \".\")[1])) ||"
                          " sp_str_eq(_t%d, (&(\"\\xff\" \"..\")[1]))) continue;", tdn, tdn);
          if (dbpn) emit_line_param_decl(c, id, dbpn, tdn, b);
          emit_io_loop_body(c, dblk2, dbp, dbbn, b);
          buf_printf(b, " } (sp_Dir *)_t%d; })", tdh);
          free(drb.p); return 1;
        }
        break;
      }
      free(drb.p);
    }
  }
  return 0;
}

/* IO's own methods, its class-side rows' emitters (bop_class_find) */

/* IO.for_fd(fd [, mode] [, autoclose: bool]). IO.new takes the same
   descriptor form -- it is how CRuby spells "wrap this fd", and the way
   to reach a File::Stat from one. */
int emit_op_io_for_fd(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int kwh = nt_argv_kwh(nt, argv, argc);
  int ac = kwh >= 0 ? kwh_lookup(nt, kwh, "autoclose") : -1;
  buf_puts(b, "sp_io_for_fd(");
  emit_int_expr(c, argv[0], b);
  buf_puts(b, ", ");
  /* the positional mode rides through whatever its inferred type: a
     STRING as-is, a widened (poly) one unboxed -- the TY_STRING-only
     guard dropped a mode variable that widened in a larger program
     (PR #4209's observation). argv[1] may also BE the keyword hash. */
  if (argc >= 2 && argv[1] != kwh && repr_as_ty(c, argv[1]) == TY_STRING)
    emit_expr(c, argv[1], b);
  else if (argc >= 2 && argv[1] != kwh && repr_of(c, argv[1]).kind == RK_BOXED) {
    buf_puts(b, "sp_poly_to_s("); emit_expr(c, argv[1], b); buf_puts(b, ")");
  }
  /* no mode: the runtime derives it from the fd's own access mode
     (a fixed "r" made fdopen fail on a write-only fd, #4208) */
  else buf_puts(b, "\"\"");
  buf_puts(b, ", ");
  if (ac >= 0) { buf_puts(b, "("); emit_expr(c, ac, b); buf_puts(b, ")"); }
  else buf_puts(b, "1");
  buf_puts(b, ")");
  return 1;
}

/* IO.select(read, write, error, timeout): a nil array watches nothing */
int emit_op_io_select(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  return emit_io_select(c, argc, argv, b);
}

/* Is this IO.copy_stream endpoint's kind read at run time? A boxed one's
   is; so is one that is neither a stream nor a path (nil, an Integer, a
   Symbol): CRuby asks it for #read or #write, and the boxed check answers
   its NoMethodError. A String is a path, and a user object is one by its
   #to_path or #to_str (emit_path_expr, which refuses a class with
   neither). */
static int copy_stream_end_boxed(Compiler *c, int node) {
  Repr r = repr_of(c, node);
  TyKind t = r.as_ty;
  if (r.kind == RK_BOXED) return 1;
  if (t == TY_IO || t == TY_STRING || ty_is_object(t)) return 0;
  return t == TY_NIL || ty_boxable(t);
}

static void emit_copy_stream_range(Compiler *c, int argc, const int *argv, Buf *b) {
  int args[4], sio = comp_core_class(c, CORE_STRINGIO);
  buf_puts(b, "({ ");
  for (int i = 0; i < argc; i++) {
    if (i < 2 && !copy_stream_end_boxed(c, argv[i]) && !node_is_stringio(c, argv[i])
        && repr_as_ty(c, argv[i]) != TY_IO) {
      args[i] = ++g_tmp;
      buf_printf(b, "sp_RbVal _t%d = sp_box_str_new(", args[i]);
      emit_path_expr(c, argv[i], b);
      buf_printf(b, "); SP_GC_ROOT_RBVAL(_t%d); ", args[i]);
    } else {
      args[i] = hold_operand(c, argv[i], TY_POLY, 1, ++g_tmp, 1, " ", b);
    }
  }
  buf_printf(b, "sp_io_copy_stream_range(_t%d, _t%d, _t%d, ", args[0], args[1], args[2]);
  if (argc == 4) buf_printf(b, "_t%d", args[3]);
  else buf_puts(b, "sp_box_nil()");
  if (sio >= 0) buf_printf(b, ", %d, sp_StringIO_read_opt, sp_StringIO_write); })", sio);
  else buf_puts(b, ", -1, NULL, NULL); })");
}

/* IO.copy_stream(src, dst): read the whole source, write it to the dest,
   returning the byte count. sp_io_copy_stream takes two path strings, so
   a StringIO (#3216) or an IO/socket (#3217, an sp_File*) endpoint passed
   straight in was an incompatible-pointer error. When both endpoints are
   stream objects (StringIO or IO), read/write them by kind; two path
   strings keep the filename copy. */
int emit_op_io_copy_stream(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc > 2) { emit_copy_stream_range(c, argc, argv, b); return 1; }
  int a0_sio = node_is_stringio(c, argv[0]), a0_io = repr_as_ty(c, argv[0]) == TY_IO;
  int a1_sio = node_is_stringio(c, argv[1]), a1_io = repr_as_ty(c, argv[1]) == TY_IO;
  int a0_poly = copy_stream_end_boxed(c, argv[0]);
  int a1_poly = copy_stream_end_boxed(c, argv[1]);
  /* A boxed endpoint may hold a path, including a shared String handle,
     or a stream. Check its kind before reading the payload as sp_File.
     A path beside a stream (`IO.copy_stream(path, io)`) is read or written
     by its kind the same way: the filename copy takes two paths. */
  if (a0_poly || a1_poly || (a0_sio || a0_io) != (a1_sio || a1_io)) {
    int sio_cid = comp_core_class(c, CORE_STRINGIO);
    int td = ++g_tmp;
    buf_printf(b, "({ const char *_t%d = ", td);
    if (a0_poly) {
      int ts = ++g_tmp;
      buf_puts(b, "({ "); ts = hold_operand(c, argv[0], TY_POLY, repr_of(c, argv[0]).kind != RK_BOXED, ts, 1, " ", b);
      buf_printf(b, "sp_rbval_is_string(_t%d)"
                    " ? sp_file_read(sp_poly_unbox_s(_t%d)) : ", ts, ts);
      if (sio_cid >= 0)
        buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d"
                      " ? sp_StringIO_read((sp_StringIO *)_t%d.v.p) : ", ts, ts, sio_cid, ts);
      buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO"
                    " ? sp_io_copy_stream_read((sp_File *)_t%d.v.p)"
                    " : (sp_raise_nomethod(sp_nomethod_msg(\"read\", _t%d)), (const char *)0); })", ts, ts, ts, ts);
    }
    else if (a0_sio) { buf_puts(b, "sp_StringIO_read("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
    else if (a0_io) { buf_puts(b, "sp_io_copy_stream_read("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
    else { buf_puts(b, "sp_file_read("); emit_path_expr(c, argv[0], b); buf_puts(b, ")"); }
    buf_printf(b, "; SP_GC_ROOT(_t%d); ", td);
    if (a1_poly) {
      int tdd = ++g_tmp;
      tdd = hold_operand(c, argv[1], TY_POLY, repr_of(c, argv[1]).kind != RK_BOXED, tdd, 1, " ", b);
      buf_printf(b, "sp_rbval_is_string(_t%d)"
                    " ? sp_file_write(sp_poly_unbox_s(_t%d), _t%d) : ", tdd, tdd, td);
      if (sio_cid >= 0)
        buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d"
                      " ? sp_StringIO_write((sp_StringIO *)_t%d.v.p, _t%d) : ", tdd, tdd, sio_cid, tdd, td);
      buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO"
                    " ? sp_File_write_bin((sp_File *)_t%d.v.p, _t%d)"
                    " : (sp_raise_nomethod(sp_nomethod_msg(\"write\", _t%d)), (sp_int)0); })", tdd, tdd, tdd, td, tdd);
    }
    else if (a1_sio) { buf_puts(b, "sp_StringIO_write("); emit_expr(c, argv[1], b); buf_printf(b, ", _t%d); })", td); }
    else if (a1_io) { buf_puts(b, "sp_File_write_bin("); emit_expr(c, argv[1], b); buf_printf(b, ", _t%d); })", td); }
    else { buf_puts(b, "sp_file_write("); emit_path_expr(c, argv[1], b); buf_printf(b, ", _t%d); })", td); }
    return 1;
  }
  if ((a0_sio || a0_io) && (a1_sio || a1_io)) {
    buf_puts(b, a1_sio ? "sp_StringIO_write(" : "sp_File_write_bin(");
    emit_expr(c, argv[1], b);
    buf_puts(b, a0_sio ? ", sp_StringIO_read(" : ", sp_io_copy_stream_read(");
    emit_expr(c, argv[0], b);
    buf_puts(b, "))"); return 1;
  }
  buf_puts(b, "sp_io_copy_stream("); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
  emit_path_expr(c, argv[1], b); buf_puts(b, ")"); return 1;
}

/* IO.sysopen(path [, mode [, perm]]): the descriptor */
int emit_op_io_sysopen(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  buf_puts(b, "sp_io_sysopen("); emit_path_expr(c, argv[0], b);
  buf_puts(b, ", ");
  if (argc >= 2) emit_int_expr(c, argv[1], b); else buf_puts(b, "0");
  buf_puts(b, ", ");
  if (argc >= 3) emit_int_expr(c, argv[2], b); else buf_puts(b, "0");
  buf_puts(b, ")"); return 1;
}

/* winsize='s answer: an assignment's is its operand, held in _t<ta> (boxed,
   or the Integer Array it was), and a call's (`send(:winsize=, s)`) the IO,
   _t<tf> (or boxed, _t<tv>: -1 when there is none) */
static void emit_winsize_answer(Compiler *c, int id, int ta, int ta_boxed, int tf, int tv, Buf *b) {
  Repr result = repr_of(c, id);
  char t[32];
  if (call_is_setter_assign(c->nt, id)) {
    snprintf(t, sizeof t, "_t%d", ta);
    if (!ta_boxed) { if (result.kind == RK_BOXED) emit_boxed_text(c, TY_INT_ARRAY, t, b); else buf_puts(b, t); }
    else if (result.kind == RK_BOXED) buf_puts(b, t);
    else if (repr_opt_producer(c, id)) emit_unbox_nilable_text(c, result.as_ty, t, b);
    else emit_unbox_text(c, result.as_ty, t, b);
    return;
  }
  if (result.kind == RK_BOXED && tv >= 0) { buf_printf(b, "_t%d", tv); return; }
  snprintf(t, sizeof t, "_t%d", tf);
  if (result.kind == RK_BOXED) emit_boxed_text(c, TY_IO, t, b); else buf_puts(b, t);
}
int emit_op_io_ioctl_list(Compiler *c, const BopCtx *x, Buf *b) {
  return emit_io_ioctl_list(c, x->id, x->recv, x->rtext, b);
}

/* IO#winsize= [rows, cols(, xpixel, ypixel)] (io/console): an Integer
   Array, or any other value, converted when it runs (sp_poly_winsize_arg).
   The receiver is read first, as Ruby does, so a size's to_int that changes
   it resizes the IO it was. A handle read back out of a container is set by
   the boxed dispatch, which takes the receiver, then the size, then the
   handle (emit_call_poly_io_arms). */
int emit_op_io_set_winsize(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int tf = ++g_tmp, ta = ++g_tmp;
  int typed = repr_of(c, argv[0]).as_ty == TY_INT_ARRAY;
  buf_puts(b, "({ "); emit_root_ptr(b, "sp_File", tf, x->rtext, " ");
  if (typed) {
    emit_root_ptr_node(c, "sp_IntArray", argv[0], ta, " ", b);
    buf_printf(b, "sp_File_set_winsize(_t%d, _t%d); ", tf, ta);
  } else {
    ta = hold_operand(c, argv[0], TY_POLY, 1, ta, 1, " ", b);
    buf_printf(b, "sp_File_set_winsize(_t%d, sp_poly_winsize_arg(_t%d)); ", tf, ta);
  }
  emit_winsize_answer(c, x->id, ta, !typed, tf, -1, b);
  buf_puts(b, "; })");
  return 1;
}
