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
   them (sp_File_gets_sep). */
static void emit_io_readlines_args(Compiler *c, const char *r, const int *pos, int np, const char *chomp, Buf *b) {
  int tf = ++g_tmp, ta = ++g_tmp, tb = ++g_tmp, tc = ++g_tmp, ts = ++g_tmp, tl = ++g_tmp, tr = ++g_tmp, tn = ++g_tmp;
  buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); ", tf, r, tf);
  for (int k = 0; k < np; k++) {
    buf_printf(b, "sp_RbVal _t%d = ", k ? tb : ta); emit_boxed(c, pos[k], b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", k ? tb : ta);
  }
  /* nil answers Kernel#readlines, which is private */
  buf_printf(b, "sp_bool _t%d = %s; if (!_t%d) sp_raise_cls(\"NoMethodError\", "
                "\"private method 'readlines' called for nil\"); const char *_t%d = %s; sp_int _t%d = 0; ",
             tc, chomp, tf, ts, g_writes_rs ? "sp_rs_default()" : "\"\\n\"", tl);
  if (np == 1)
    buf_printf(b, "if (sp_poly_nil_p(_t%d)) _t%d = NULL;\n"
                  "else if (sp_rbval_is_string(_t%d) || sp_poly_is_strbuf(_t%d)) _t%d = sp_poly_arg_str_chk(_t%d);\n"
                  "else if ((_t%d = sp_poly_arg_int_chk(_t%d)) == 0) "
                  "sp_raise_cls(\"ArgumentError\", \"invalid limit: 0 for readlines\"); ",
               ta, ts, ta, ta, ts, ta, tl, ta);
  else
    buf_printf(b, "_t%d = sp_poly_nil_p(_t%d) ? NULL : sp_poly_arg_str_chk(_t%d); "
                  "if (!sp_poly_nil_p(_t%d) && (_t%d = sp_poly_arg_int_chk(_t%d)) == 0) "
                  "sp_raise_cls(\"ArgumentError\", \"invalid limit: 0 for readlines\"); ",
               ts, ta, ta, tb, tl, tb);
  buf_printf(b, "SP_GC_ROOT_STR(_t%d); sp_StrArray *_t%d = sp_StrArray_new(); SP_GC_ROOT(_t%d); const char *_t%d; "
                "while ((_t%d = sp_File_gets_sep(_t%d, _t%d, _t%d < 0 ? 0 : _t%d, _t%d)) != NULL) ",
             ts, tr, tr, tn, tn, tf, ts, tl, tl, tc);
  { char ln[24]; snprintf(ln, sizeof ln, "_t%d", tn); emit_kind_push(c, b, "Str", tr, ln); buf_printf(b, "; _t%d; })", tr); }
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
static void emit_io_loop_body(Compiler *c, int blk, const char *pname, const int *stmts, int n, Buf *b) {
  if (pname) emit_param_cell_publish(c, blk, pname, b, 0);
  /* (a long pass polls first, as a builtin iterator's step does) */
  emit_step_polls(c, blk >= 0 ? nt_ref(c->nt, blk, "body") : -1, b, 0);
  CgLoopState sv_loop = cg_loop_enter();
  g_ie_next_var = NULL;
  for (int k = 0; k < n; k++) emit_stmt(c, stmts[k], b, 0);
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
  buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); ", file, r, file);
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
   (class_to_io_dispatched). */
static int reopen_arg_may_be_io(Compiler *c, int arg) {
  if (yield_site_type(c, arg) == TY_POLY) return 1;
  TyKind t = repr_of(c, arg).as_ty;
  int cid = ty_is_object(t) ? ty_object_class(t) : -1;
  return cid >= 0 && !c->classes[cid].is_native_class && class_to_io_dispatched(c, ic_operand_host(c, arg), arg, cid);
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
   splat or a `**` carries (io_line_args_spread), into _t<ls>, _t<ll> and
   _t<lc>: the positional ones are gathered into a list and read as CRuby
   reads them (sp_io_line_args), and `chomp:` is looked up in the call's
   keywords merged in order. A limit of 0 is ArgumentError naming `who`;
   with no `who` (gets, readline) _t<ll> is an sp_oint, nil for no limit. */
static void emit_io_line_args_spread(Compiler *c, const int *argv, int argc, int ls, int ll, int lc,
                                     const char *who, Buf *b) {
  const NodeTable *nt = c->nt;
  int tpa = ++g_tmp, kwh = -1;
  buf_printf(b, "sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ", tpa, tpa);
  if (nt_argv_kwh(nt, argv, argc) >= 0) kwh = argv[argc - 1];
  emit_push_arg_list(c, argv, kwh >= 0 ? argc - 1 : argc, tpa, b);
  /* every argument is evaluated before any of them is checked */
  int th = ++g_tmp, any = kwh >= 0 ? poly_kw_any_key(c, kwh) : 0;
  if (kwh >= 0) emit_poly_kw_all(c, kwh, th, any, 1, b);
  buf_printf(b, "const char *_t%d = NULL; SP_GC_ROOT_STR(_t%d); ", ls, ls);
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

static int emit_io_read_outbuf(Compiler *c, int id, const char *name, const char *r, const int *argv,
                               int nint, int ob, int rest, Buf *b) {
  TyKind bt = repr_of(c, ob).as_ty;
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
  return g_poly_builtin_arm || cplan_targets(c, id, targets, CPT_MAX) == 0;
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
  if (rr.kind == RK_BOXED && !g_poly_builtin_arm && cplan_boxed_own_arm(c, name, argc)) return -1;
  return g_poly_builtin_arm || cplan_targets(c, id, targets, CPT_MAX) == 0 ? ob : -1;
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
  int tr = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b), marks[3], views[3];
  int held[3];
  for (int i = 0; i < argc; i++)
    held[i] = hold_operand(c, argv[i], TY_POLY, 1, ++g_tmp, 1, " ", b);
  g_pre = saved_pre;
  for (int i = 0; i < argc; i++) {
    marks[i] = view_bind_temp(argv[i], held[i]);
    views[i] = view_push(c, argv[i], TY_POLY);
  }
  char r[128];
  snprintf(r, sizeof r, "sp_poly_as_io(_t%d, \"%s\")", tr, name);
  emit_io_read_buffer(c, name, r, argv, ob, argv[ob], rest, 1, b);
  for (int i = argc - 1; i >= 0; i--) { view_pop(c, views[i]); view_unbind(marks[i]); }
  buf_puts(b, "; })");
  return 1;
}

static void emit_io_read_overcount(Compiler *c, const char *name, const char *r, const int *argv, int argc,
                                   const char *expected, Buf *b);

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
    buf_printf(b, "; SP_GC_ROOT_STR(_t%d); const char *_t%d = ", tsd, tsa); emit_str_expr_nilable(c, argv[2], b);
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

/* send as a socket writes: at the typed arm's arities, with a flags argument
   that is an Integer literal or a constant path, and no Symbol payload (a
   method's name for Object#send) */
static int socket_send_call(const NodeTable *nt, const char *name, int argc, const int *argv) {
  if (!sp_streq(name, "send") || !is_socket_send_argc(argc) || nt_argv_has_splat(nt, argv, argc)) return 0;
  NodeKind flags = nt_kind(nt, argv[1]);
  return (flags == NK_IntegerNode || flags == NK_ConstantPathNode) && nt_kind(nt, argv[0]) != NK_SymbolNode;
}

/* The socket calls emit_io_socket_opt_call answers, at the arities it does */
static int boxed_socket_opt(const NodeTable *nt, const char *name, int argc, const int *argv) {
  /* (keywords alone, `tls.connect_nonblock(exception: false)`, are an
     SSLSocket's call or a computed send's arm: no address to connect to) */
  int pos = argc - (nt_argv_kwh(nt, argv, argc) >= 0);
  return (sp_streq(name, "connect_nonblock") && pos >= 1 && argc <= 3) ||
         (sp_streq(name, "setsockopt") && argc == 3) || (sp_streq(name, "getsockopt") && argc == 2);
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
   (conv[i]: 'i' an Integer, 's' a String, 'w' write_nonblock's data) and the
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
    else buf_printf(pre, "const char *_t%d = sp_poly_arg_str_chk(_t%d); SP_GC_ROOT(_t%d); ", t, held[i], t);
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
  if (repr_of(c, node).as_ty == TY_INT) { emit_int_expr(c, node, b); return; }
  buf_puts(b, "sp_sock_level_arg("); emit_boxed(c, node, b); buf_puts(b, ")");
}
/* An option name at the level in temp tl: an Integer as given, a Symbol or
   String name through sp_sock_optname_arg */
static void emit_sockopt_optname(Compiler *c, int tl, int node, Buf *b) {
  if (repr_of(c, node).as_ty == TY_INT) { emit_int_expr(c, node, b); return; }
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
static int emit_io_socket_opt_call(Compiler *c, const NodeTable *nt, const char *name, const char *r,
                                   int argc, const int *argv, Buf *b) {
  if (sp_streq(name, "connect_nonblock")) {
    int kwh9 = nt_argv_kwh(nt, argv, argc);
    int pos9 = kwh9 >= 0 ? argc - 1 : argc;
    Buf x = {0}, pre = {0};
    char op[2][32];
    int no_exc = (pos9 == 1 || pos9 == 2) &&
                 emit_nonblock_exc(c, nt, name, argv, argc, pos9 == 1 ? "s" : "si", op, &pre, &x);
    if (sp_streq(name, "connect_nonblock") && pos9 == 1) {
      /* 1-arg form: a packed sockaddr String. Mirror the 2-arg
         shape: `exception: false` swaps the IO::WaitWritable raise
         for the :wait_writable symbol so polling loops can stay
         non-raising. */
      int ts = ++g_tmp;
      if (no_exc) {
        int tn = ++g_tmp;
        buf_printf(b, "({ %sconst char *_t%d = ", pre.p ? pre.p : "", ts);
        emit_nonblock_operand(c, op[0], argv[0], 's', b);
        buf_printf(b, "; sp_oint _n%d = sp_sock_connect_nb_sa(%s, _t%d,", tn, r, ts);
        buf_printf(b, " (sp_int)sp_str_byte_len(_t%d), %s);", ts, x.p);
        buf_printf(b, " _n%d.nil", tn);
        buf_printf(b, " ? sp_box_sym(sp_sym_intern(\"wait_writable\"))");
        buf_printf(b, " : sp_box_int(_n%d.v); })", tn);
      }
      else {
        buf_printf(b, "({ const char *_t%d = ", ts);
        emit_str_expr(c, argv[0], b);
        buf_printf(b, "; sp_sock_connect_nb_sa(%s, _t%d,"
                      " (sp_int)sp_str_byte_len(_t%d), 1).v; })",   /* exception: true never answers nil */
                      r, ts, ts);
      }
      free(x.p); free(pre.p);
      return 1;
    }
    if (sp_streq(name, "connect_nonblock") && pos9 == 2) {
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
  }
  /* the receiver first, held rooted: a Symbol or String level or option
     name converts through a call that can allocate */
  if (sp_streq(name, "setsockopt") && argc == 3) {
    int tl = ++g_tmp, tf = ++g_tmp;
    buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_int _t%d = ", tf, r, tf, tl); emit_sockopt_level(c, argv[0], b);
    buf_printf(b, "; sp_sock_setsockopt(_t%d, _t%d, ", tf, tl);
    emit_sockopt_optname(c, tl, argv[1], b); buf_puts(b, ", ");
    /* the value is an Integer, true/false (1/0) or the option's packed
       bytes, as CRuby takes it; only an Integer converts directly */
    TyKind vty = repr_of(c, argv[2]).as_ty;
    if (vty == TY_INT) emit_int_expr(c, argv[2], b);
    else {
      buf_puts(b, "sp_sock_optval(");
      emit_boxed(c, argv[2], b);
      buf_puts(b, ")");
    }
    buf_puts(b, "); })");
    return 1;
  }
  if (sp_streq(name, "getsockopt") && argc == 2) {
    int tl = ++g_tmp, tf = ++g_tmp;
    buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_int _t%d = ", tf, r, tf, tl); emit_sockopt_level(c, argv[0], b);
    buf_printf(b, "; sp_sock_getsockopt(_t%d, _t%d, ", tf, tl);
    emit_sockopt_optname(c, tl, argv[1], b); buf_puts(b, "); })");
    return 1;
  }
  return 0;
}

/* The socket reads emit_io_socket_recv_call answers, at the arities it
   does: a length, and optionally recvfrom(2)'s flags */
static int socket_recv_call(const char *name, int argc) {
  return (sp_streq(name, "recv") || sp_streq(name, "recvfrom")) && (argc == 1 || argc == 2);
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
static int socket_handle_call(const NodeTable *nt, const char *name, int argc, const int *argv) {
  if (sp_streq(name, "bind") || sp_streq(name, "connect")) return argc == 2;
  if (sp_streq(name, "listen")) return argc == 1;
  if (sp_streq(name, "recv_nonblock")) return argc - (nt_argv_kwh(nt, argv, argc) >= 0) == 1;
  return argc == 0 && (sp_streq(name, "local_address") || sp_streq(name, "remote_address") ||
                       sp_streq(name, "getsockname") || sp_streq(name, "getpeername"));
}

/* bind, connect, listen, recv_nonblock and the two ends' addresses of the
   socket in C expression r: the typed arm's, and a socket a block or a
   thread takes as its parameter, or one read back out of a container (a
   boxed handle), answers the same way. */
static void emit_io_socket_call(Compiler *c, const NodeTable *nt, const char *name, const char *r,
                                int argc, const int *argv, Buf *b) {
  if (sp_streq(name, "bind") || sp_streq(name, "connect")) {
    buf_printf(b, "sp_sock_%s(%s, ", name, r);
    emit_str_expr(c, argv[0], b); buf_puts(b, ", ");
    emit_int_expr(c, argv[1], b); buf_puts(b, ")");
  }
  else if (sp_streq(name, "listen")) {
    buf_printf(b, "sp_sock_listen(%s, ", r); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
  }
  else if (sp_streq(name, "recv_nonblock")) {
    Buf x = {0}, pre = {0};
    char op[1][32];
    if (emit_nonblock_exc(c, nt, name, argv, argc, "i", op, &pre, &x)) {
      /* NULL is nil at EOF (Ruby 3.3 and later) and would-block
         otherwise, which the eof out-parameter tells apart, as for
         read_nonblock */
      int tw = ++g_tmp, te = ++g_tmp;
      buf_printf(b, "({ %ssp_bool _e%d; const char *_t%d = sp_sock_read_nb(%s, ", pre.p ? pre.p : "", te, tw, r);
      emit_nonblock_operand(c, op[0], argv[0], 'i', b);
      buf_printf(b, ", %s, 1, &_e%d); _t%d ? sp_box_str_new(_t%d)"
                    " : (_e%d ? sp_box_nil() : sp_box_sym(sp_sym_intern(\"wait_readable\"))); })",
                 x.p, te, tw, tw, te);
    }
    else {
      buf_printf(b, "sp_sock_read_nb(%s, ", r); emit_int_expr(c, argv[0], b);
      buf_puts(b, ", 1, 1, NULL)");
    }
    free(x.p); free(pre.p);
  }
  else if (sp_streq(name, "local_address") || sp_streq(name, "remote_address"))
    buf_printf(b, "sp_sock_address(%s, %d)", r, sp_streq(name, "remote_address") ? 1 : 0);
  else if (sp_streq(name, "getsockname") || sp_streq(name, "getpeername"))
    buf_printf(b, "sp_sock_getname(%s, %d)", r, sp_streq(name, "getpeername") ? 1 : 0);
}

/* accept_nonblock as the boxed arm takes it: bare, or with `exception:`
   alone; any other keyword stays with the general dispatch, which words it */
static int boxed_accept_nb_ok(const NodeTable *nt, const char *name, int argc, const int *argv) {
  if (!sp_streq(name, "accept_nonblock")) return 0;
  if (argc == 0) return 1;
  if (argc != 1 || nt_kind(nt, argv[0]) != NK_KeywordHashNode) return 0;
  int ne = 0; nt_arr(nt, argv[0], "elements", &ne);
  return ne == 1 && kwh_lookup(nt, argv[0], "exception") >= 0;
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
    else if (node_is_oint(c, id)) emit_unbox_nilable_text(c, result.as_ty, arg, b);
    else emit_unbox_bytes_text(c, result.as_ty, arg, b);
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
/* A library's IO method (io/console's winsize, winsize=) on a boxed handle:
   a row of the library emits the call, or CRuby refuses its count, which
   the stream check of emit_call_poly_io_arms raises as ArgumentError. An
   operand no row takes (`winsize = "x"`) is left to the general dispatch. */
static int boxed_io_library_call(Compiler *c, int id, const char *name) {
  const BuiltinOp *op = cplan_builtin_op_row(c, id, TY_IO, name, 0, NULL);
  return bop_io_library_row(op) || io_library_count_refused(c, id, op, name);
}

/* The argumentless readers and predicates the boxed IO arm calls through
   one runtime function each, as the TY_IO arm does */
static const char *boxed_io_reader_fn(const char *name) {
  static const char *const map[][2] = {
    { "getc", "sp_File_getc" }, { "readchar", "sp_File_readchar" }, { "readbyte", "sp_File_readbyte" },
    { "lineno", "sp_File_lineno" }, { "eof", "sp_File_eof_p" }, { "autoclose?", "sp_File_autoclose_p" },
    { "binmode?", "sp_File_binmode_p" }, { "close_on_exec?", "sp_File_close_on_exec_p" } };
  for (size_t i = 0; i < sizeof map / sizeof map[0]; i++) if (sp_streq(name, map[i][0])) return map[i][1];
  return NULL;
}

/* getbyte, binmode, set_encoding and the half closes, at the arities the
   TY_IO arm takes them */
static int boxed_io_byte_mode(const NodeTable *nt, const char *name, int argc, const int *argv) {
  if (argc == 0 && (sp_streq(name, "getbyte") || sp_streq(name, "binmode") ||
                    sp_streq(name, "close_read") || sp_streq(name, "close_write"))) return 1;
  if (argc == 0 && boxed_io_reader_fn(name)) return 1;
  if (argc == 1 && (sp_streq(name, "ungetbyte") || sp_streq(name, "ungetc")) && !nt_argv_has_splat(nt, argv, argc)) return 1;
  return sp_streq(name, "set_encoding") && (argc == 1 || argc == 2) &&
         !nt_argv_has_splat(nt, argv, argc) && nt_argv_kwh(nt, argv, argc) < 0;
}

/* The send of a Kernel function IO has too, on a boxed receiver (cplan_send_kernel_io_split): the receiver and then
   the arguments held, IO's method where the value is an IO, Kernel's function for every other value. Both arms
   read the held temps, so each operand runs once. 0 and nothing written where either arm declines. */
static int g_io_split_skip = -1;
static int emit_kernel_io_split(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc,
                                const int *argv) {
  /* (the output family, whose value both methods agree on: nil, or putc's argument) */
  int putc = sp_streq(name, "putc");
  if (!(putc || sp_streq(name, "puts") || sp_streq(name, "print") || sp_streq(name, "printf"))) return 0;
  if (argc > 8 || (putc && argc != 1) || nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS))
    return 0;
  Buf hb; memset(&hb, 0, sizeof hb);
  Buf *saved_pre = g_pre;
  g_pre = &hb;
  int vmark = view_mark();
  int tr = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", &hb), held[8], marks[8], views[8];
  /* (an argument is held as its own kind, which both arms read it as; one that may be nil as its oint is held
     boxed and read boxed) */
  int boxed[8];
  for (int i = 0; i < argc; i++) {
    TyKind at = repr_of(c, argv[i]).as_ty;
    boxed[i] = at == TY_POLY || (oint_kind(at) && repr_has_opt(c, argv[i]));
    held[i] = hold_operand(c, argv[i], boxed[i] ? TY_POLY : at, boxed[i], ++g_tmp, 1, " ", &hb);
  }
  g_pre = saved_pre;
  int rmark = view_bind_temp(recv, tr), rview = view_push(c, recv, TY_POLY);
  for (int i = 0; i < argc; i++) {
    marks[i] = view_bind_temp(argv[i], held[i]);
    views[i] = boxed[i] ? view_push(c, argv[i], TY_POLY) : -1;
  }
  Buf iob, kb; memset(&iob, 0, sizeof iob); memset(&kb, 0, sizeof kb);
  int sv = g_io_split_skip; g_io_split_skip = id;
  int ok = emit_call_poly_io_arms(c, id, &iob, nt, name, recv, argc, argv);
  g_io_split_skip = sv;
  int sk = g_kernel_send_arm; g_kernel_send_arm = id;
  if (ok) ok = emit_call_kernel_arms(c, id, &kb, nt, name, recv, argc, argv);
  g_kernel_send_arm = sk;
  for (int i = argc - 1; i >= 0; i--) { if (views[i] >= 0) view_pop(c, views[i]); view_unbind(marks[i]); }
  view_pop(c, rview); view_unbind(rmark);
  if (!ok) view_unwind(vmark);
  if (ok) {
    buf_printf(b, "({ %sif (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO && _t%d.v.p) (void)(%s); else (void)(%s); ",
               hb.p ? hb.p : "", tr, tr, tr, iob.p ? iob.p : "0", kb.p ? kb.p : "0");
    Repr r = repr_of(c, id);
    char held0[24]; snprintf(held0, sizeof held0, "_t%d", putc ? held[0] : 0);
    TyKind at0 = putc ? repr_of(c, argv[0]).as_ty : TY_UNKNOWN;
    if (putc && boxed[0] && r.kind == RK_BOXED) buf_puts(b, held0);
    else if (putc && boxed[0]) emit_unbox_bytes_text(c, r.as_ty, held0, b);
    else if (putc && r.kind == RK_BOXED) emit_boxed_text_h(c, at0, at0 == TY_STRING, held0, b);
    else if (putc && at0 == TY_STRING && !native_handle_wanted(c, id) && !call_lifted_reads_bytes(c, id))
      buf_printf(b, "sp_strbuf_read(%s)", held0);
    else if (putc) buf_puts(b, held0);
    else buf_puts(b, r.kind == RK_BOXED || r.as_ty == TY_POLY ? "sp_box_nil()" : default_value_from_compiler(c, r.as_ty));
    buf_puts(b, "; })");
  }
  free(hb.p); free(iob.p); free(kb.p);
  return ok;
}

/* the IO methods on a poly receiver that may hold a stream (write, read, gets, puts, print, ...) */
int emit_call_poly_io_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* (a send whose target is Kernel's function, a dispatch's default arm among them: Kernel's arms, cplan_send_kernel_fn) */
  if (recv >= 0 && cplan_send_kernel_fn(c, id)) return 0;
  /* (a send of a Kernel function IO has too: IO's for an IO, Kernel's for every other value) */
  if (recv >= 0 && g_io_split_skip != id && cplan_send_kernel_io_split(c, id) &&
      emit_kernel_io_split(c, id, b, nt, name, recv, argc, argv))
    return 1;
  if (emit_io_read_nonblock_outbuf(c, id, b)) return 1;
  /* IO instance methods on a poly-carried handle (an IO.pipe element): unbox
     and dispatch, unless a user class defines the name (then the general poly
     dispatch owns it). */
  if (recv >= 0 && repr_of(c, recv).as_ty == TY_POLY &&
      (is_io_write(name) || sp_streq(name, "read") || sp_streq(name, "gets") ||
       sp_streq(name, "readline") || sp_streq(name, "close") || sp_streq(name, "flush") ||
       sp_streq(name, "fileno") ||
       /* the output family and the cheap predicates: a stream read back out of
          a container (`[$stdout, $stderr][0].puts`) answered NoMethodError
          naming IO, which is what it was. Names with a non-IO meaning on a
          poly value -- `size`, `<<`, `each` -- stay off this list; they have
          their own arms. */
       sp_streq(name, "puts") || sp_streq(name, "print") || sp_streq(name, "putc") ||
       (is_printf_name(name) && boxed_printf_list_ok(c, argv, argc)) ||
       sp_streq(name, "eof?") || sp_streq(name, "closed?") || sp_streq(name, "path") ||
       sp_streq(name, "to_path") ||
       boxed_io_byte_mode(nt, name, argc, argv) ||
       sp_streq(name, "tty?") || sp_streq(name, "isatty") ||
       (sp_streq(name, "external_encoding") && argc == 0) ||
       /* a library's methods (io/console's winsize, winsize=) */
       boxed_io_library_call(c, id, name) ||
       ((sp_streq(name, "__sp_tty_mode") || sp_streq(name, "__sp_tty_restore")) && (argc == 1 || argc == 4)) ||
       (sp_streq(name, "__sp_tty_set") && argc == 4) ||
       sp_streq(name, "readlines") || sp_streq(name, "rewind") ||
       poly_io_codepoint_enum(c, id) ||
       sp_streq(name, "readpartial") || sp_streq(name, "sysread") ||
       /* a socket read back out of a container: its non-blocking connect and
          its options, as the typed socket arms answer them */
       (boxed_socket_opt(nt, name, argc, argv) && sp_feature_required("socket")) ||
       /* a socket's addresses: a connection passed into a Thread arrives
          boxed, and a server reads REMOTE_ADDR from it */
       ((is_socket_address(name)) && argc <= 1 && !nt_argv_has_splat(nt, argv, argc) &&
        sp_feature_required("socket")) ||
       /* and its reverse-lookup flag, set on every connection WEBrick accepts */
       (sp_feature_required("socket") &&
        ((sp_streq(name, "do_not_reverse_lookup") && argc == 0) ||
         (sp_streq(name, "do_not_reverse_lookup=") && argc == 1))) ||
       /* the descriptor flags: a Socket out of Socket.tcp_server_sockets is
          an Array element, and WEBrick sets autoclose = false on each before
          wrapping its fd as a TCPServer */
       ((sp_streq(name, "autoclose=") || sp_streq(name, "close_on_exec=")) && argc == 1 &&
        !attr_writer_named(c, id, -1, name)) ||
       /* the descriptor controls, at CRuby's arities, unless a splat carries
          the arguments, the advice is not a Symbol, or a class method or an
          attribute writer of that name may be the receiver's */
       (boxed_desc_control_arity(name, argc) && !nt_argv_has_splat(nt, argv, argc) &&
        !(sp_streq(name, "advise") && repr_of(c, argv[0]).as_ty != TY_SYMBOL) &&
        !comp_name_answered(c, name, 1) && !attr_writer_named(c, id, -1, name)) ||
       /* the descriptor surface a boxed handle needs as much as a typed one:
          an fd table is a mixed Hash (0/1/2 an IO, the rest Files), so every
          one of these reached the unresolved-call gate (#4611) */
       /* File::Stat's mode and numeric fields: a stat read out of a
          container is the same boxed handle. Not where a class method may
          own the name (an OpenStruct's member read takes the poly dispatch
          ahead of here, poly_ostruct_member_call). */
       (argc == 0 && boxed_stat_name(name) && !comp_name_answered(c, name, 1)) ||
       sp_streq(name, "stat") || sp_streq(name, "seek") || sp_streq(name, "tell") ||
       sp_streq(name, "pos") || sp_streq(name, "pread") || sp_streq(name, "pwrite") ||
       sp_streq(name, "fsync") || sp_streq(name, "fdatasync") ||
       sp_streq(name, "sync") || sp_streq(name, "sync=") ||
       (sp_streq(name, "timeout") && argc == 0) ||
       (sp_streq(name, "timeout=") && argc == 1) ||
       /* the non-blocking pair: a Socket destructured out of Socket.pair, or
          read back out of a container, is a poly value like any other, and
          without an arm here `w.read_nonblock(n, exception: false)` had no
          emitter at all (#4236/#4237) */
       is_nonblock_io(name) ||
       /* a listening socket read back out of an IO.select result, or out of
          an Array built around it, and the to_io an event loop calls on
          whatever it waited on (WEBrick's accept loop) */
       (sp_streq(name, "to_io") && argc == 0) ||
       /* and reopen, on $stdout once a StringIO was put there too: the
          IO's own arm, after its argument is boxed (sp_File_reopen_poly) */
       (argc == 1 && sp_streq(name, "reopen") && !nt_argv_has_splat(nt, argv, argc)) ||
       (sp_feature_required("socket") &&
        ((sp_streq(name, "accept") && argc == 0) || boxed_accept_nb_ok(nt, name, argc, argv))) ||
       /* and its shutdown, which WEBrick calls on each listener it kept in
          an Array when a signal stops the server */
       (sp_feature_required("socket") && sp_streq(name, "shutdown") && argc <= 1 &&
        !nt_argv_has_splat(nt, argv, argc)) ||
       /* and its send, where the receiver is typed after the send-family
          passes (a thread's parameter) and so no dispatch was lowered for
          it: one that was is emit_dynamic_send's */
       (sp_feature_required("socket") && socket_send_call(nt, name, argc, argv)) ||
       /* and its reads: a socket a block or Thread.new takes as its parameter
          is a boxed handle, as an Array element is */
       (sp_feature_required("socket") && socket_recv_call(name, argc) &&
        !nt_argv_has_splat(nt, argv, argc)) ||
       /* and the rest of what the typed arm answers on a socket: binding,
          connecting, listening, the non-blocking read and the addresses */
       (sp_feature_required("socket") && socket_handle_call(nt, name, argc, argv) &&
        !nt_argv_has_splat(nt, argv, argc)) ||
       /* the readiness family: a lambda's parameter is boxed, so a handle
          passed through one reached `wait_readable` with no emitter, and in
          a condition it was refused as non-bool. IO#wait stays off the list,
          ConditionVariable#wait shares the name. */
       ((is_io_wait(name)) && argc <= 1) ||
       /* File::Stat's predicates: a stat read out of a container is the
          same boxed handle. Not where a class method may own the name. */
       (argc == 0 && boxed_stat_pred(name) >= 0 && !comp_name_answered(c, name, 1)))) {
    /* (nor a class method in the arm of a class-method dispatch for a value
       that is not a Class, g_cls_tag_skip: no Class value reaches it) */
    int iocand = !g_poly_builtin_arm && g_cls_tag_skip != id && cplan_boxed_cmethod(c, id, name);
    /* Inside the builtin default arm of a class-id switch (the call
       re-entered by emit_poly_builtin_default) the value is none of the
       classes that own the name, so none is a candidate: counting them
       declined the arm, and a socket beside an SSLSocket that owns the
       same name (write_nonblock, addr) raised NoMethodError. */
    for (int k = 0; k < c->nclasses && !iocand && !g_poly_builtin_arm; k++) {
      /* Count the same native bindings and Ruby overrides as the boxed
         dispatch, only for this name and argument count. */
      if (c->classes[k].is_native_class) {
        if (comp_poly_arm_defines_n(c, k, name, argc)) iocand = 1;
        continue;
      }
      if (call_target(c, id, k, name, 0, NULL) >= 0 ||
          call_attr_target(c, id, k, name, CT_ATTR, NULL))
        iocand = 1;
      /* an attr writer answers `x.sync = v` as a reader answers `x.sync` */
      char base[256];
      if (setter_base_name(name, base, sizeof base) && call_attr_target(c, id, k, base, CT_ATTR | CT_WRITER, NULL)) iocand = 1;
    }
    if (!iocand && is_io_syswrite(name)) {
      int ts = ++g_tmp;
      buf_puts(b, "({ ");
      int tr = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
      if (argc == 1 && !nt_argv_has_splat(nt, argv, argc)) {
        int ta = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
        buf_printf(b, "sp_int _t%d = sp_File_syswrite_poly(sp_poly_as_io(_t%d, \"syswrite\"), _t%d); ", ts, tr, ta);
      }
      else {
        int tp = ++g_tmp, tf = ++g_tmp;
        buf_printf(b, "sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ", tp, tp);
        emit_push_arg_list(c, argv, argc, tp, b);
        buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"syswrite\"); sp_arity_check(_t%d->len, 1, 1, NULL); "
                      "sp_int _t%d = sp_File_syswrite_poly(_t%d, sp_PolyArray_get(_t%d, 0)); ",
                   tf, tr, tp, ts, tf, tp);
      }
      Repr result = repr_of(c, id);
      if (result.kind == RK_BOXED) buf_printf(b, "sp_box_int(_t%d); })", ts);
      else if (result.kind == RK_OPT) buf_printf(b, "sp_oint_of(_t%d); })", ts);
      else buf_printf(b, "_t%d; })", ts);
      return 1;
    }
    /* each_codepoint: the runtime answers a box, read back at the call's
       representation (an Enumerator where it is kept) */
    if (!iocand && poly_io_codepoint_enum(c, id)) {
      Repr r = repr_of(c, id);
      Buf eb; memset(&eb, 0, sizeof eb);
      buf_puts(&eb, "sp_poly_io_codepoint_enum("); emit_boxed(c, recv, &eb);
      buf_printf(&eb, ", %d)", poly_str_iter_enum(c, id));
      if (r.kind == RK_BOXED) buf_puts(b, eb.p);
      else emit_unbox_bytes_text(c, r.as_ty, eb.p, b);
      free(eb.p);
      c->args_in_call = recv;
      return 1;
    }
    /* printf: the receiver and every argument, the format included, are
       evaluated and rooted before the handle is unboxed, so a receiver that
       is no IO raises NoMethodError after them, as in CRuby. The format
       then comes off the front of the list (a splat may supply it) and the
       rest are formatted and written as the typed arm does. */
    if (!iocand && is_printf_name(name)) {
      int trv = ++g_tmp, tpa = ++g_tmp, tio3 = ++g_tmp, tfv = ++g_tmp, tfs = ++g_tmp;
      buf_puts(b, "({ "); trv = hold_operand(c, recv, TY_POLY, 1, trv, 1, " ", b);
      buf_printf(b, "sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ", tpa, tpa);
      emit_push_arg_list(c, argv, argc, tpa, b);
      buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"printf\"); ", tio3, trv);
      buf_printf(b, "if (_t%d->len == 0) sp_raise_cls(\"ArgumentError\", \"too few arguments\"); ", tpa);
      buf_printf(b, "sp_RbVal _t%d = sp_PolyArray_shift(_t%d); SP_GC_ROOT_RBVAL(_t%d); ", tfv, tpa, tfv);
      buf_printf(b, "const char *_t%d = sp_poly_arg_str_chk(_t%d); SP_GC_ROOT_STR(_t%d); ", tfs, tfv, tfs);
      buf_printf(b, "sp_File_write_bin(_t%d, sp_str_format_polyarr(_t%d, _t%d)); sp_box_nil(); })",
                 tio3, tfs, tpa);
      c->args_in_call = recv;
      return 1;
    }
    /* A stream method that takes no argument, given some (close, flush,
       path, rewind, ...): CRuby raises ArgumentError for a stream and for
       any other builtin that owns the name at that count (a Dir's close,
       a Queue's closed?, an Enumerator's rewind), by the instance arity
       table, and NoMethodError for any other receiver, once the arguments
       have run. The stream arms below dropped the arguments and ran the
       method (`o.close(1)` closed the file). A keyword hash counts as
       the call plan says the stream's method takes it
       (cplan_builtin_hash_positionals): the full branch of a `**` split
       is one more argument (`h.winsize(**f)`), and a `**` the split left
       open is the run time's, as a `*` splat's count is, and stays with
       those arms. */
    int given = io_given_count(c, id, name);
    if (!iocand && given > 0 && builtin_arity_admits("File", name, 0) && !builtin_arity_admits("File", name, 1)) {
      static const struct { const char *cls, *id; } owners[] = {
        { "Dir", "SP_BUILTIN_DIR" }, { "Queue", "SP_BUILTIN_QUEUE" },
        { "Enumerator", "SP_BUILTIN_ENUMERATOR" } };
      int tv = ++g_tmp;
      char msg[96]; arity_message(msg, sizeof msg, given, 0, 0, NULL);
      buf_puts(b, "({ "); tv = hold_operand(c, recv, TY_POLY, 1, tv, 1, " ", b);
      for (int k = 0; k < argc; k++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[k], b); buf_puts(b, "); "); }
      buf_printf(b, "if (!(_t%d.tag == SP_TAG_OBJ && (0", tv);
      for (size_t o = 0; o < sizeof owners / sizeof owners[0]; o++)
        if (!builtin_arity_admits(owners[o].cls, name, given)) buf_printf(b, " || _t%d.cls_id == %s", tv, owners[o].id);
      buf_printf(b, "))) (void)sp_poly_as_io(_t%d, \"%s\"); sp_raise_cls(\"ArgumentError\", \"%s\"); %s; })",
                 tv, name, msg, raise_tail_value(repr_of(c, id).as_ty));
      return 1;
    }
    /* rewind on a boxed value: an Enumerator rewinds and answers itself,
       a stream answers its 0. It took the stream arm alone, and an
       Enumerator read back out of a container raised NoMethodError. */
    if (!iocand && is_rewind_name(name) && argc == 0) {
      int tv = ++g_tmp;
      int boxed = repr_of(c, id).kind == RK_BOXED;
      buf_puts(b, "({ "); tv = hold_operand(c, recv, TY_POLY, 1, tv, 1, " ", b);
      buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_ENUMERATOR) ? ", tv, tv);
      if (boxed) buf_printf(b, "(sp_Enumerator_rewind((sp_Enumerator *)_t%d.v.p), _t%d)", tv, tv);
      else buf_printf(b, "(sp_Enumerator_rewind((sp_Enumerator *)_t%d.v.p), (sp_int)0)", tv);
      /* a Dir rewinds and answers itself, where the program can make one */
      if (an_program_makes_dir(c)) {
        buf_printf(b, " : (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_DIR) ? ", tv, tv);
        if (boxed) buf_printf(b, "(sp_Dir_rewind((sp_Dir *)_t%d.v.p), _t%d)", tv, tv);
        else buf_printf(b, "(sp_Dir_rewind((sp_Dir *)_t%d.v.p), (sp_int)0)", tv);
      }
      buf_printf(b, " : %ssp_File_rewind(sp_poly_as_io(_t%d, \"rewind\"))%s; })",
                 boxed ? "sp_box_int(" : "", tv, boxed ? ")" : "");
      return 1;
    }
    /* seek(pos) on a boxed value, where the program can make a Dir: a Dir
       seeks and answers itself, a stream answers IO#seek's 0. Without a
       Dir the stream arm below takes it. */
    if (!iocand && sp_streq(name, "seek") && argc == 1 && !nt_argv_has_splat(nt, argv, argc) &&
        an_program_makes_dir(c)) {
      int tv = ++g_tmp, tio3 = ++g_tmp, tp = ++g_tmp;
      int boxed = repr_of(c, id).kind == RK_BOXED;
      buf_puts(b, "({ "); tv = hold_operand(c, recv, TY_POLY, 1, tv, 1, " ", b);
      buf_printf(b, "sp_File *_t%d = (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_DIR)"
                    " ? NULL : sp_poly_as_io(_t%d, \"seek\"); sp_int _t%d = ", tio3, tv, tv, tv, tp);
      emit_int_expr_offt(c, argv[0], b);
      buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_DIR ? ", tv, tv);
      if (boxed) buf_printf(b, "sp_box_obj(sp_Dir_seek((sp_Dir *)_t%d.v.p, _t%d), SP_BUILTIN_DIR)", tv, tp);
      else buf_printf(b, "(sp_Dir_seek((sp_Dir *)_t%d.v.p, _t%d), (sp_int)0)", tv, tp);
      buf_printf(b, " : %ssp_File_seek(_t%d, _t%d, 0)%s; })", boxed ? "sp_box_int(" : "", tio3, tp, boxed ? ")" : "");
      return 1;
    }
    if (!iocand) {
      if (sp_streq(name, "timeout=") && argc == 1) {
        return emit_io_timeout_set(c, id, recv, argv[0], b);
      }
      /* write with an argument list (boxed_write_takes_list): the receiver
         and then the arguments are evaluated (a splat contributes its
         elements), the receiver and the list rooted, then the handle is
         unboxed and checked open and each argument converted and written
         in turn, answering the total byte count. The branch below writes
         one argument. */
      if (sp_streq(name, "write") && boxed_write_takes_list(c, id, argv, argc)) {
        int trv = ++g_tmp, tpa = ++g_tmp, tio3 = ++g_tmp, tn = ++g_tmp;
        buf_puts(b, "({ "); trv = hold_operand(c, recv, TY_POLY, 1, trv, 1, " ", b);
        buf_printf(b, "sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ", tpa, tpa);
        emit_push_arg_list(c, argv, argc, tpa, b);
        buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"write\"); if (_t%d->len != 1) sp_io_check_writable(_t%d); sp_int _t%d = 0; ",
                   tio3, trv, tpa, tio3, tn);
        buf_printf(b, "for (sp_int _i = 0; _i < _t%d->len; _i++) _t%d += sp_File_write_poly(_t%d, _t%d->data[_i]); _t%d; })",
                   tpa, tn, tio3, tpa, tn);
        c->args_in_call = recv;
        return 1;
      }
      int sockcall = socket_handle_call(nt, name, argc, argv);
      if (boxed_socket_opt(nt, name, argc, argv) || sockcall) {
        /* the receiver first, then the typed arm's call on the unboxed handle */
        int trv = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = ", trv);
        emit_boxed(c, recv, b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", trv);
        char rsock[64];
        snprintf(rsock, sizeof rsock, "sp_poly_as_io(_t%d, \"%s\")", trv, name);
        if (sockcall) emit_io_socket_call(c, nt, name, rsock, argc, argv, b);
        else emit_io_socket_opt_call(c, nt, name, rsock, argc, argv, b);
        buf_puts(b, "; })");
        return 1;
      }
      if (socket_send_call(nt, name, argc, argv)) {
        /* the receiver first, then the typed arm's write on the unboxed handle */
        int trv = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = ", trv);
        emit_boxed(c, recv, b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", trv);
        char rsock[64];
        snprintf(rsock, sizeof rsock, "sp_poly_as_io(_t%d, \"send\")", trv);
        emit_io_socket_send_call(c, rsock, argc, argv, b);
        buf_puts(b, "; })");
        return 1;
      }
      int tio2 = ++g_tmp;
      char tio[32]; snprintf(tio, sizeof tio, "_t%d", tio2);
      /* winsize=: the receiver, then the size, then the handle, as the
         typed arm sets it; a PTY master returned through a lambda is boxed */
      const BuiltinOp *lop = cplan_builtin_op_row(c, id, TY_IO, name, 0, NULL);
      if (lop && lop->emit == BOPE_IO_SET_WINSIZE) {
        int trv = ++g_tmp, tsz = ++g_tmp;
        buf_puts(b, "({ "); trv = hold_operand(c, recv, TY_POLY, 1, trv, 1, " ", b);
        buf_printf(b, "sp_IntArray *_t%d = ", tsz);
        emit_expr(c, argv[0], b);
        buf_printf(b, "; SP_GC_ROOT(_t%d); ", tsz);
        buf_printf(b, "sp_File_set_winsize(sp_poly_as_io(_t%d, \"winsize=\"), _t%d); })", trv, tsz);
        c->args_in_call = recv;
        return 1;
      }
      /* pos=, sysseek, flock, fcntl and advise, answering what the typed
         arms answer: the offset pos= set, sysseek's and fcntl's integers,
         flock's status, nil from advise. The receiver and then the
         arguments are evaluated before the handle is unboxed, so a receiver
         that is no IO raises NoMethodError after them, as in CRuby, and so
         does a File::Stat, which rides in the same boxed handle. An integer
         argument the compiler cannot type Integer or Float is held and
         converted once the handle is known, with the typed arms'
         sp_poly_arg_int_chk. */
      if (emit_boxed_positional_io(c, recv, name, argc, argv, tio2, b)) { c->args_in_call = recv; return 1; }
      if (boxed_desc_control_arity(name, argc)) {
        int trv = ++g_tmp, first_int = sp_streq(name, "advise") ? 1 : 0, tadv = 0;
        /* an offset's nil is worded by NUM2OFFT (emit_int_expr_offt) */
        int offt = is_io_offset_move(name);
        int targ[3] = {0, 0, 0}, theld[3] = {0, 0, 0};
        buf_puts(b, "({ "); trv = hold_operand(c, recv, TY_POLY, 1, trv, 1, " ", b);
        if (first_int) {
          /* the advice is a Symbol (:normal, :sequential, ...); read its name */
          tadv = ++g_tmp;
          buf_printf(b, "const char *_t%d = sp_sym_to_s(", tadv);
          emit_expr(c, argv[0], b);
          buf_printf(b, "); SP_GC_ROOT_STR(_t%d); ", tadv);
        }
        for (int ai = first_int; ai < argc; ai++) {
          TyKind ak = repr_of(c, argv[ai]).as_ty;
          targ[ai] = ++g_tmp;
          if (ty_is_int_or_float(ak)) {
            buf_printf(b, "sp_int _t%d = ", targ[ai]);
            if (ai == 0 && offt) emit_int_expr_offt(c, argv[ai], b);
            else emit_int_expr(c, argv[ai], b);
            buf_puts(b, "; ");
          }
          else {
            theld[ai] = ++g_tmp;
            buf_printf(b, "sp_RbVal _t%d = ", theld[ai]);
            emit_boxed(c, argv[ai], b);
            buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", theld[ai]);
          }
        }
        buf_printf(b, "sp_File *_t%d = sp_poly_as_io(_t%d, \"%s\"); ", tio2, trv, name);
        emit_stat_handle_nomethod(tio2, trv, name, b);
        /* flock is File's alone: a pipe, a standard stream or a socket
           raises CRuby's NoMethodError */
        if (sp_streq(name, "flock"))
          buf_printf(b, "if (strcmp(sp_io_kind_name(_t%d), \"File\") != 0) "
                        "sp_raise_poly_nomethod(\"flock\", _t%d); ", tio2, trv);
        for (int ai = first_int; ai < argc; ai++)
          if (theld[ai] && ai == 0 && offt)
            buf_printf(b, "sp_int _t%d = sp_poly_arg_int_chk_w(_t%d, 2); ", targ[ai], theld[ai]);
          else if (theld[ai])
            buf_printf(b, "sp_int _t%d = sp_poly_arg_int_chk(_t%d); ", targ[ai], theld[ai]);
        if (sp_streq(name, "pos=")) {
          /* the assigned offset, never nil: lifted where an oint is wanted */
          int po = node_is_oint(c, id);
          buf_printf(b, "sp_File_seek(_t%d, _t%d, 0); %s_t%d%s; })", tio2, targ[0],
                     po ? "sp_oint_of(" : "", targ[0], po ? ")" : "");
        }
        else if (sp_streq(name, "flock")) {
          buf_printf(b, "sp_File_flock(_t%d, _t%d); })", tio2, targ[0]);
        }
        else if (sp_streq(name, "advise")) {
          buf_printf(b, "sp_File_advise(_t%d, _t%d, ", tio2, tadv);
          if (argc >= 2) buf_printf(b, "_t%d", targ[1]); else buf_puts(b, "0");
          buf_puts(b, ", ");
          if (argc >= 3) buf_printf(b, "_t%d", targ[2]); else buf_puts(b, "0");
          buf_puts(b, "); sp_box_nil(); })");
        }
        else {
          buf_printf(b, "sp_File_%s(_t%d, _t%d, ", name, tio2, targ[0]);
          if (argc >= 2) buf_printf(b, "_t%d", targ[1]); else buf_puts(b, "0");
          buf_puts(b, "); })");
        }
        return 1;
      }
      /* a Dir read out of a container reaches this arm by name: path,
         to_path, read, tell (and pos), fileno and close are its own methods
         too, so a Dir answers them through the typed Dir arm's helpers, and
         anything else goes on to the IO handle */
      const char *dirfn = NULL;
      if (argc == 0) {
        if (is_path_reader(name)) dirfn = "sp_Dir_path_copy";
        else if (sp_streq(name, "read")) dirfn = "sp_Dir_read";
        else if (is_io_position(name)) dirfn = "sp_Dir_tell";
        else if (sp_streq(name, "fileno")) dirfn = "sp_Dir_fileno";
        else if (sp_streq(name, "close")) dirfn = "sp_Dir_close";
      }
      /* and a boxed Queue closes and answers closed? itself */
      int qname = argc == 0 && (sp_streq(name, "close") || sp_streq(name, "closed?"));
      /* and a boxed Mutex answers owned? itself, where a stat answers its own */
      int mname = argc == 0 && sp_streq(name, "owned?");
      /* and a boxed Regexp answers timeout with nil (no per-instance timeout) */
      int rx_timeout = argc == 0 && sp_streq(name, "timeout");
      /* A path read into a boxed slot (beside a class's reader of the name,
         whose answer the slot holds too) goes in boxed, as rewind's 0 does
         below: bare, the String stored into the sp_RbVal did not build. */
      int boxed_path = argc == 0 && is_path_reader(name) && repr_of(c, id).kind == RK_BOXED;
      int tdr = 0;
      if (dirfn || qname || mname || rx_timeout) {
        tdr = ++g_tmp;
        buf_puts(b, "({ "); tdr = hold_operand(c, recv, TY_POLY, 1, tdr, 1, " ", b);
        if (rx_timeout)
          buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_REGEX && _t%d.v.p ? sp_box_nil() : ", tdr, tdr, tdr);
        if (qname) {
          buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_QUEUE ? ", tdr, tdr);
          if (sp_streq(name, "close")) buf_printf(b, "((void)sp_Queue_close((sp_queue *)_t%d.v.p), _t%d) : ", tdr, tdr);
          else buf_printf(b, "sp_Queue_closed((sp_queue *)_t%d.v.p) : ", tdr);
        }
        if (mname)
          buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_MUTEX ? "
                        "sp_Mutex_owned((sp_mutex *)_t%d.v.p) : ", tdr, tdr, tdr);
        if (dirfn) {
          buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_DIR ? ", tdr, tdr);
          if (sp_streq(name, "close")) buf_printf(b, "((void)sp_Dir_close((sp_Dir *)_t%d.v.p), sp_box_nil()) : ", tdr);
          else if (boxed_path) {
            char dp[64];
            snprintf(dp, sizeof dp, "%s((sp_Dir *)_t%d.v.p)", dirfn, tdr);
            emit_boxed_text(c, TY_STRING, dp, b);
            buf_puts(b, " : ");
          }
          else buf_printf(b, "%s((sp_Dir *)_t%d.v.p) : ", dirfn, tdr);
        }
      }
      /* puts and print take the receiver boxed: an object of the program's
         whose class has a write takes the lines through it (sp_poly_puts_to) */
      int tp = is_text_print(name), trv = tp ? ++g_tmp : 0;
      if (tp) buf_printf(b, "({ sp_RbVal _t%d = ", trv);
      else buf_printf(b, "({ sp_File *_t%d = sp_poly_as_io(", tio2);
      if (tdr) buf_printf(b, "_t%d", tdr);
      else emit_boxed(c, recv, b);
      if (tp) buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", trv);
      else buf_printf(b, ", \"%s\"); ", name);
      if (sp_streq(name, "timeout") && argc == 0) {
        buf_printf(b, "sp_File_timeout(_t%d); })", tio2);
      }
      else if (sp_streq(name, "write") && argc >= 1) {
        /* Same split as the TY_IO arm: a String knows its own byte count, a
           stringified value may be an unmarked static name, and an operand
           whose class is only known at run time picks the entry by its tag.
           Chosen statically, a poly String took the plain entry and stopped
           at its first NUL. */
        Repr wk2r = repr_of(c, argv[0]);
        TyKind wk2 = wk2r.as_ty;
        if (wk2r.kind == RK_BOXED) {
          buf_printf(b, "sp_File_write_poly(_t%d, ", tio2);
          emit_boxed(c, argv[0], b);
        }
        else {
          buf_printf(b, "%s(_t%d, ", wk2 == TY_STRING ? "sp_File_write_bin" : "sp_File_write", tio2);
          emit_to_s_expr(c, argv[0], b);
        }
        buf_puts(b, "); })");
      }
      else if (tp) {
        /* each argument through the stream: an IO as IO#puts and IO#write
           take it, an object with a write through that (sp_poly_puts_to) */
        int is_puts2 = sp_streq(name, "puts");
        /* every argument is read before the first write, as CRuby reads
           them: a write of the program's may change what a later one reads */
        int ta0 = g_tmp + 1;
        g_tmp += argc;
        for (int k2 = 0; k2 < argc; k2++) {
          buf_printf(b, "sp_RbVal _t%d = ", ta0 + k2);
          emit_boxed(c, argv[k2], b);
          buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", ta0 + k2);
        }
        for (int k2 = 0; k2 < argc; k2++)
          buf_printf(b, "%s(_t%d, _t%d); ", is_puts2 ? "sp_poly_puts_to" : "sp_poly_print_to", trv, ta0 + k2);
        if (is_puts2 && argc == 0) buf_printf(b, "sp_poly_puts_nl_to(_t%d); ", trv);
        buf_puts(b, repr_of(c, id).kind == RK_BOXED ? "sp_box_nil(); })" : "((sp_int)0); })");   /* (a boxed answer is nil, not the int a nil statement stands for) */
      }
      else if (sp_streq(name, "putc") && argc == 1) {
        buf_printf(b, "sp_File_putc(_t%d, ", tio2); emit_boxed(c, argv[0], b); buf_puts(b, "); })");
      }
      /* putc of another count: the arity error CRuby raises after the arguments run, answering the value the
         call is typed as (its argument, boxed), where the fileno below is an Integer */
      else if (sp_streq(name, "putc") && !nt_argv_has_splat(nt, argv, argc)) {
        buf_printf(b, "(void)_t%d; ", tio2);
        for (int a = 0; a < argc; a++) { buf_puts(b, "(void)("); emit_boxed(c, argv[a], b); buf_puts(b, "); "); }
        buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected 1)\"); %s; })",
                   argc, raise_tail_value_node(c, id));
      }
      else if (sp_streq(name, "eof?")) buf_printf(b, "sp_File_eof_p(_t%d); })", tio2);
      else if (sp_streq(name, "closed?")) buf_printf(b, "sp_File_closed_p(_t%d); })", tio2);
      else if (boxed_io_byte_mode(nt, name, argc, argv)) {
        Repr res = repr_of(c, id);
        const char *rfn = argc == 0 ? boxed_io_reader_fn(name) : NULL;
        if (rfn && sp_streq(name, "getc")) {
          int tg = ++g_tmp;
          buf_printf(b, "const char *_t%d = sp_File_getc(_t%d); ", tg, tio2);
          if (res.kind == RK_BOXED) buf_printf(b, "_t%d ? sp_box_str_new(_t%d) : sp_box_nil(); })", tg, tg);
          else buf_printf(b, "_t%d; })", tg);
        }
        else if (rfn) {
          char call[96];
          snprintf(call, sizeof call, "%s(_t%d)", rfn, tio2);
          TyKind k = sp_streq(name, "readchar") ? TY_STRING
                   : sp_streq(name, "readbyte") || sp_streq(name, "lineno") ? TY_INT : TY_BOOL;
          if (res.kind == RK_BOXED) emit_boxed_text(c, k, call, b); else buf_puts(b, call);
          buf_puts(b, "; })");
        }
        else if (sp_streq(name, "ungetbyte") || sp_streq(name, "ungetc")) {
          int ta = ++g_tmp;
          buf_printf(b, "SP_GC_ROOT(_t%d); ", tio2);
          if (sp_streq(name, "ungetbyte") && repr_of(c, argv[0]).as_ty == TY_INT && repr_of(c, argv[0]).kind != RK_BOXED) {
            buf_printf(b, "sp_int _t%d = ", ta); emit_int_expr(c, argv[0], b);
            buf_printf(b, "; sp_File_ungetbyte(_t%d, _t%d); ", tio2, ta);
          }
          else if (sp_streq(name, "ungetbyte")) {
            /* an Integer pushes back one byte, a String its bytes (as ungetc does) */
            buf_printf(b, "sp_RbVal _t%d = ", ta); emit_boxed(c, argv[0], b);
            buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); if (_t%d.tag == SP_TAG_INT) sp_File_ungetbyte(_t%d, _t%d.v.i);"
                          " else sp_File_ungetc(_t%d, _t%d); ", ta, ta, tio2, ta, tio2, ta);
          }
          else {
            buf_printf(b, "sp_RbVal _t%d = ", ta); emit_boxed(c, argv[0], b);
            buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_File_ungetc(_t%d, _t%d); ", ta, tio2, ta);
          }
          buf_puts(b, res.kind == RK_BOXED ? "sp_box_nil(); })" : "((sp_int)0); })");
        }
        else if (sp_streq(name, "getbyte")) {
          int tg = ++g_tmp;
          buf_printf(b, "sp_oint _t%d = sp_File_getbyte(_t%d); ", tg, tio2);
          if (res.kind == RK_OPT) buf_printf(b, "_t%d; })", tg);
          else buf_printf(b, "_t%d.nil ? sp_box_nil() : sp_box_int(_t%d.v); })", tg, tg);
        }
        else if (sp_streq(name, "close_read") || sp_streq(name, "close_write")) {
          buf_printf(b, "sp_File_close_half(_t%d, %d); ", tio2, sp_streq(name, "close_read"));
          buf_puts(b, res.kind == RK_BOXED ? "sp_box_nil(); })" : "((sp_int)0); })");
        }
        else {
          char h[32];
          snprintf(h, sizeof h, "_t%d", tio2);
          if (sp_streq(name, "binmode")) buf_printf(b, "sp_File_set_binmode(_t%d); ", tio2);
          else {
            int ta = ++g_tmp, tb = ++g_tmp;
            buf_printf(b, "SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tio2, ta);
            emit_boxed(c, argv[0], b);
            buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", ta, tb);
            if (argc == 2) emit_boxed(c, argv[1], b); else buf_puts(b, "sp_box_nil()");
            buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_File_set_encoding(_t%d, _t%d, _t%d); ", tb, tio2, ta, tb);
          }
          if (res.kind == RK_BOXED) emit_boxed_text(c, TY_IO, h, b); else buf_puts(b, h);
          buf_puts(b, "; })");
        }
      }
      else if (sp_streq(name, "tty?") || sp_streq(name, "isatty"))
        buf_printf(b, "sp_File_tty_p(_t%d); })", tio2);
      else if (sp_streq(name, "external_encoding"))
        buf_printf(b, "sp_File_external_encoding(_t%d); })", tio2);
      /* a library's reader (io/console's winsize), through its row */
      else if (bop_io_library_row(lop) && emit_builtin_op_arm_text(c, id, recv, TY_IO, name, tio, 0, b)) buf_puts(b, "; })");
      else if (sp_streq(name, "__sp_tty_mode") || sp_streq(name, "__sp_tty_restore") || sp_streq(name, "__sp_tty_set")) {
        buf_printf(b, "%s(_t%d, ", sp_streq(name, "__sp_tty_set") ? "sp_File_tty_set" : argc == 4 ? "sp_File_tty_mode_opts" : sp_streq(name, "__sp_tty_mode") ? "sp_File_tty_mode" : "sp_File_tty_restore", tio2);
        for (int k = 0; k < argc; k++) { if (k) buf_puts(b, ", "); emit_int_expr(c, argv[k], b); }
        buf_puts(b, "); })");
      }
      else if (is_socket_address(name) && argc == 1) {
        buf_printf(b, "SP_GC_ROOT(_t%d); sp_sock_addr_rl(_t%d, %d, sp_sock_rl_flag(", tio2, tio2,
                   sp_streq(name, "peeraddr") ? 1 : 0);
        emit_boxed(c, argv[0], b);
        buf_puts(b, ")); })");
      }
      else if (is_socket_address(name))
        buf_printf(b, "sp_sock_addr(_t%d, %d); })", tio2, sp_streq(name, "peeraddr") ? 1 : 0);
      else if (sp_streq(name, "to_io")) buf_printf(b, "_t%d; })", tio2);
      else if (sp_streq(name, "reopen")) { emit_io_reopen_poly(c, tio, argv[0], b); buf_puts(b, "; })"); }
      /* a Socket server's [Socket, Addrinfo] where one can meet another
         server (program_makes_socket_class) */
      else if (sp_streq(name, "accept") && program_makes_socket_class(c))
        buf_printf(b, "SP_GC_ROOT(_t%d); sp_sock_accept_answer(_t%d, sp_sock_accept(_t%d)); })",
                   tio2, tio2, tio2);
      else if (sp_streq(name, "accept")) buf_printf(b, "sp_sock_accept(_t%d); })", tio2);
      else if (sp_streq(name, "shutdown")) {
        buf_printf(b, "SP_GC_ROOT(_t%d); sp_sock_shutdown(_t%d, ", tio2, tio2);
        if (argc == 1) emit_shutdown_how(c, argv[0], b); else buf_puts(b, "2");
        buf_puts(b, "); })");
      }
      else if (socket_recv_call(name, argc)) {
        buf_printf(b, "SP_GC_ROOT(_t%d); ", tio2);
        emit_io_socket_recv_call(c, name, tio, argc, argv, b);
        buf_puts(b, "; })");
      }
      /* the same answers the typed arm gives: `exception: false` swaps
         IO::EAGAINWaitReadable for the :wait_readable marker */
      else if (sp_streq(name, "accept_nonblock")) {
        Buf x; memset(&x, 0, sizeof x);
        if (emit_nonblock_exc(c, nt, name, argv, argc, "", NULL, NULL, &x)) {
          int tw = ++g_tmp;
          if (program_makes_socket_class(c))
            buf_printf(b, "SP_GC_ROOT(_t%d); sp_File *_t%d = sp_sock_accept_nb(_t%d, %s);"
                          " _t%d ? sp_sock_accept_answer(_t%d, _t%d)"
                          " : sp_box_sym(sp_sym_intern(\"wait_readable\")); })",
                       tio2, tw, tio2, x.p, tw, tio2, tw);
          else
            buf_printf(b, "sp_File *_t%d = sp_sock_accept_nb(_t%d, %s);"
                          " _t%d ? sp_box_obj(_t%d, SP_BUILTIN_IO)"
                          " : sp_box_sym(sp_sym_intern(\"wait_readable\")); })", tw, tio2, x.p, tw, tw);
        }
        else if (program_makes_socket_class(c))
          buf_printf(b, "SP_GC_ROOT(_t%d); sp_sock_accept_answer(_t%d, sp_sock_accept_nb(_t%d, 1)); })",
                     tio2, tio2, tio2);
        else buf_printf(b, "sp_sock_accept_nb(_t%d, 1); })", tio2);
        free(x.p);
      }
      else if (sp_streq(name, "do_not_reverse_lookup")) buf_printf(b, "sp_sock_dnrl(_t%d); })", tio2);
      else if (sp_streq(name, "do_not_reverse_lookup=")) {
        /* answers its argument; only its truth sets the flag */
        int ts3 = ++g_tmp;
        buf_printf(b, "SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tio2, ts3);
        emit_boxed(c, argv[0], b);
        buf_printf(b, "; sp_sock_set_dnrl(_t%d, sp_poly_truthy(_t%d)); ", tio2, ts3);
        emit_unbox_or_keep(c, repr_of(c, id).as_ty, ts3, b);
        buf_puts(b, "; })");
      }
      else if (sp_streq(name, "autoclose=") || sp_streq(name, "close_on_exec=")) {
        /* answers its argument; only its truth sets the flag */
        int ts3 = ++g_tmp;
        buf_printf(b, "SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tio2, ts3);
        emit_boxed(c, argv[0], b);
        buf_printf(b, "; sp_File_set_%s(_t%d, sp_poly_truthy(_t%d)); ",
                   sp_streq(name, "autoclose=") ? "autoclose" : "close_on_exec", tio2, ts3);
        emit_unbox_or_keep(c, repr_of(c, id).as_ty, ts3, b);
        buf_puts(b, "; })");
      }
      /* a stat's mode and fields, answered as the TY_IO arms answer them,
         for a stat's handle only */
      else if (sp_streq(name, "mode")) {
        emit_stat_handle_only(tio2, name, b);
        /* sp_stat_mode answers an sp_int; a call whose value is an oint
           (a user class's nil-able `mode` in the same dispatch) takes it
           wrapped, as sp_stat_field's answers already are */
        if (node_is_oint(c, id)) buf_printf(b, "sp_oint_of(sp_stat_mode(_t%d)); })", tio2);
        else buf_printf(b, "sp_stat_mode(_t%d); })", tio2);
      }
      else if (boxed_stat_name(name)) {
        int k = stat_field_slot(name);
        emit_stat_handle_only(tio2, name, b);
        /* the field's nil (a failed stat) beside it, in the call's form */
        if (node_is_oint(c, id)) buf_printf(b, "sp_stat_field(_t%d, %d); })", tio2, k);
        else buf_printf(b, "sp_oint_arg(sp_stat_field(_t%d, %d)); })", tio2, k);
      }
      else if (boxed_path) {
        char fp[48];
        snprintf(fp, sizeof fp, "sp_File_path(_t%d)", tio2);
        emit_boxed_text(c, TY_STRING, fp, b);
        buf_puts(b, "; })");
      }
      else if (is_path_reader(name))
        buf_printf(b, "sp_File_path(_t%d); })", tio2);
      /* the limit and separator as the typed arm reads them, where they
         were dropped and the whole stream read by lines */
      else if (sp_streq(name, "readlines") && argc > 0 && !io_line_args_spread(nt, argv, argc)) {
        int pos[2], np = 0;
        Buf kc; memset(&kc, 0, sizeof kc);
        for (int k = 0; k < argc; k++) {
          if (nt_kind(nt, argv[k]) == NK_KeywordHashNode) emit_kw_flag(c, struct_kwarg_value(c, argv[k], "chomp"), &kc);
          else if (np++ < 2) pos[np - 1] = argv[k];
        }
        if (np > 2) {
          for (int k = 0; k < argc; k++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[k], b); buf_puts(b, "); "); }
          buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected 0..2)\"); "
                        "(sp_StrArray *)0", np);
        }
        else if (np) emit_io_readlines_args(c, tio, pos, np, kc.p ? kc.p : "0", b);
        else buf_printf(b, "sp_File_readlines_sep(_t%d, %s, %s)", tio2, g_writes_rs ? "sp_rs_default()" : "\"\\n\"", kc.p ? kc.p : "0");
        buf_puts(b, "; })");
        free(kc.p);
      }
      else if (sp_streq(name, "readlines")) buf_printf(b, "sp_File_readlines(_t%d); })", tio2);
      /* rewind reaches this arm with an argument only a splat supplies (a
         forwarded `**kwargs`, as Active Support's `try` hands every call
         on). A poly receiver's rewind is typed as a box, since an
         Enumerator answers itself (analyze: `rewind` on a TY_POLY
         receiver), so the stream's 0 goes into the call's slot boxed, as
         the zero-argument arm above boxes it: bare, the sp_int stored into
         the sp_RbVal the dispatch answers into did not build. */
      else if (sp_streq(name, "rewind")) {
        int boxed = repr_of(c, id).kind == RK_BOXED;
        buf_printf(b, "%ssp_File_rewind(_t%d)%s; })", boxed ? "sp_box_int(" : "", tio2, boxed ? ")" : "");
      }
      /* a stat's predicates, answered as the TY_IO arms answer them, for a
         stat's handle only */
      else if (argc == 0 && boxed_stat_pred(name) >= 100) {
        emit_stat_handle_only(tio2, name, b);
        buf_printf(b, "sp_stat_type_pred(_t%d, %d); })", tio2, boxed_stat_pred(name) - 100);
      }
      /* size?: nil for a failed stat or an empty file (sp_stat_size_q) */
      else if (argc == 0 && sp_streq(name, "size?")) {
        emit_stat_handle_only(tio2, name, b);
        if (node_is_oint(c, id)) buf_printf(b, "sp_stat_size_q(_t%d); })", tio2);
        else buf_printf(b, "sp_oint_arg(sp_stat_size_q(_t%d)); })", tio2);
      }
      else if (argc == 0 && boxed_stat_pred(name) >= 0) {
        emit_stat_handle_only(tio2, name, b);
        buf_printf(b, "sp_stat_pred(_t%d, %d); })", tio2, boxed_stat_pred(name));
      }
      /* the same answers the typed-receiver arms give (#2792 semantics):
         sync reads the handle kind, sync= flushes on a truthy value and
         answers it (#4229) */
      else if (sp_streq(name, "sync") && argc == 0)
        buf_printf(b, "sp_File_sync_p(_t%d); })", tio2);
      else if (sp_streq(name, "sync=") && argc >= 1) {
        /* answers its argument; only its truth sets the mode */
        int ts3 = ++g_tmp;
        buf_printf(b, "sp_RbVal _t%d = ", ts3);
        emit_boxed(c, argv[0], b);
        buf_printf(b, "; sp_File_set_sync(_t%d, sp_poly_truthy(_t%d)); ", tio2, ts3);
        emit_unbox_or_keep(c, repr_of(c, id).as_ty, ts3, b);
        buf_puts(b, "; })");
      }
      /* read_nonblock / write_nonblock, the same answers the typed-receiver
         arms give: `exception: false` answers the wait symbol (read) or nil
         (write) instead of raising, so those shapes are poly (#4236/#4237). */
      else if ((is_nonblock_io(name)) &&
               argc >= 1) {
        Buf x9 = {0}, pre9 = {0};
        char op9[1][32];
        int rd9 = sp_streq(name, "read_nonblock");
        int no_exc9 = emit_nonblock_exc(c, nt, name, argv, argc, rd9 ? "i" : "w", op9, &pre9, &x9);
        /* pre allocates (an operand's to_s, an interpolated String) while
           the handle is only in _t(tio2): a receiver nothing else holds,
           such as a method's answer, is rooted first, or a collection there
           closes it under the call */
        if (pre9.p) { buf_printf(b, "SP_GC_ROOT(_t%d); ", tio2); buf_puts(b, pre9.p); }
        if (rd9) {
          if (no_exc9) {
            int tw9 = ++g_tmp, te9 = ++g_tmp;
            buf_printf(b, "sp_bool _e%d; const char *_t%d = sp_sock_read_nb(_t%d, ", te9, tw9, tio2);
            emit_nonblock_operand(c, op9[0], argv[0], 'i', b);
            buf_printf(b, ", %s, 0, &_e%d); _t%d ? sp_box_str_new(_t%d)"
                          " : (_e%d ? sp_box_nil() : sp_box_sym(sp_sym_intern(\"wait_readable\"))); })",
                         x9.p, te9, tw9, tw9, te9);
          }
          else {
            buf_printf(b, "sp_sock_read_nb(_t%d, ", tio2);
            emit_int_expr(c, argv[0], b);
            buf_puts(b, ", 1, 0, NULL); })");
          }
        }
        else {
          int tw9 = ++g_tmp;
          char io9[32];
          snprintf(io9, sizeof io9, "_t%d", tio2);
          /* the runtime answers an sp_oint: nil where the write would block
             (exception: false), which CRuby answers :wait_writable */
          buf_printf(b, "sp_oint _t%d = ", tw9);
          emit_write_nb_head(c, io9, op9[0], argv[0], b);
          if (no_exc9)
            buf_printf(b, ", %s); _t%d.nil ? sp_box_sym(sp_sym_intern(\"wait_writable\")) : sp_box_int(_t%d.v); })",
                       x9.p, tw9, tw9);
          else
            buf_printf(b, ", 1); _t%d.v; })", tw9);
        }
        free(x9.p); free(pre9.p);
      }
      /* read takes (len, buf): a third argument was dropped and the read
         went ahead, where CRuby raises ArgumentError */
      else if (sp_streq(name, "read") && argc > 2) {
        emit_io_read_overcount(c, name, tio, argv, argc, "0..2", b);
        buf_puts(b, "; })");
      }
      /* read(n) reads UP TO n bytes; dropping the count read to EOF, which on
         a socket with a live peer never comes -- `r.read(5)` hung forever. */
      else if (sp_streq(name, "read") && argc == 1) {
        /* a length that may be nil reads to the end when it is */
        char rn[24]; snprintf(rn, sizeof rn, "_t%d", tio2);
        emit_io_read_len_call(c, rn, argv[0], b);
        buf_puts(b, "; })");
      }
      else if (sp_streq(name, "read") && argc >= 1) {
        buf_printf(b, "sp_File_read_n(_t%d, ", tio2);
        emit_int_expr(c, argv[0], b);
        buf_puts(b, "); })");
      }
      else if (sp_streq(name, "read")) buf_printf(b, "sp_File_read(_t%d); })", tio2);
      /* the same answers the typed arms give for these names */
      else if (sp_streq(name, "stat") && argc == 0)
        buf_printf(b, "sp_io_stat_handle(_t%d); })", tio2);
      else if (sp_streq(name, "seek") && argc >= 1) {
        buf_printf(b, "sp_File_seek(_t%d, ", tio2);
        emit_int_expr_offt(c, argv[0], b); buf_puts(b, ", ");
        if (argc >= 2) emit_int_expr(c, argv[1], b); else buf_puts(b, "0");
        buf_puts(b, "); })");
      }
      else if (is_io_position(name))
        buf_printf(b, "sp_File_tell(_t%d); })", tio2);
      else if (sp_streq(name, "pread") && argc >= 1) {
        buf_printf(b, "%s(_t%d, ", io_pread_entry(argc), tio2);
        /* (the length's nil is worded as NUM2LONG words it, "from nil to
           integer", since CRuby 4.0.10; rb_convert_type's wording before) */
        emit_int_expr(c, argv[0], b); buf_puts(b, ", ");
        if (argc >= 2) emit_int_expr_offt(c, argv[1], b); else buf_puts(b, "0");
        buf_puts(b, "); })");
      }
      else if (sp_streq(name, "pwrite") && argc >= 1) {
        buf_printf(b, "%s(_t%d, ", repr_of(c, argv[0]).as_ty == TY_STRING
                                   ? "sp_File_pwrite_bin" : "sp_File_pwrite", tio2);
        emit_to_s_expr(c, argv[0], b); buf_puts(b, ", ");
        if (argc >= 2) emit_int_expr_offt(c, argv[1], b); else buf_puts(b, "0");
        buf_puts(b, "); })");
      }
      else if (sp_streq(name, "fsync") || sp_streq(name, "fdatasync"))
        buf_printf(b, "sp_File_fsync(_t%d); })", tio2);
      else if (sp_streq(name, "gets") && argc == 0) buf_printf(b, "sp_File_gets(_t%d); })", tio2);
      /* and through a splat or a `**`, read at run time as the typed arm
         reads them: the fixed reader below passed the list itself as the
         separator, and the C did not build */
      else if (is_line_read(name) && io_line_args_spread(nt, argv, argc)) {
        emit_io_line_read_spread(c, name, tio2, argv, argc, b);
        buf_puts(b, "; })");
      }
      /* the separator, limit and `chomp:` a typed handle takes: dropping
         them read `f.gets("o")` and `f.gets(3)` as a whole line. The handle
         is rooted across the arguments, which are evaluated after it. */
      else if (is_line_read(name)) {
        char hv[24]; snprintf(hv, sizeof hv, "_t%d", tio2);
        buf_printf(b, "SP_GC_ROOT(_t%d); ", tio2);
        emit_io_line_read(c, name, hv, argv, argc, b);
        buf_puts(b, "; })");
      }
      /* readpartial takes a count and an optional buffer, nothing else:
         count-less, the arm below was skipped and the fallback answered
         fileno; over-long, the extras were read and dropped. CRuby refuses
         both with ArgumentError before touching the stream. */
      else if ((sp_streq(name, "readpartial") || sp_streq(name, "sysread")) && (argc == 0 || argc > 2)) {
        buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments "
                      "(given %d, expected 1..2)\"); (const char *)0; })", argc);
      }
      /* the same (len, outbuf) rebind the typed arm makes (#3336) */
      else if ((sp_streq(name, "readpartial") || sp_streq(name, "sysread")) && argc >= 1) {
        Buf sh; memset(&sh, 0, sizeof sh);
        if (argc == 2 && emit_io_read_outbuf(c, id, name, tio, argv, 1, argv[1], 0, b))
          buf_puts(b, "; })");
        /* a buffer held in a String handle slot -- a local or an instance
           variable -- is checked for a freeze and read into in place: the
           handle took sp_str_check_mutable's const char * and the C did not
           build, and only a local was rebound to the bytes */
        else if (argc == 2 && strbuf_slot_text(c, argv[1], &sh)) {
          int tn = ++g_tmp, th = ++g_tmp, tsp = ++g_tmp;
          buf_printf(b, "sp_int _t%d = ", tn);
          emit_int_expr(c, argv[0], b);
          buf_printf(b, "; sp_String *_t%d = %s; SP_GC_ROOT(_t%d); ", th, sh.p, th);
          /* a frozen literal's handle carries the freeze in its bytes */
          buf_printf(b, "if (_t%d) { if (sp_String_is_frozen(_t%d)) sp_raise_frozen_str(_t%d->data); "
                        "sp_str_check_mutable(_t%d->data); } ", th, th, th, th);
          buf_printf(b, "const char *_t%d = _t%d ? sp_File_readpartial_into(_t%d, _t%d, _t%d)"
                        " : sp_File_readpartial_or_nil(_t%d, _t%d); ", tsp, th, tio2, tn, th, tio2, tn);
          buf_printf(b, "if (!_t%d) sp_raise_cls(\"EOFError\", \"end of file reached\"); _t%d; })", tsp, tsp);
        }
        else {
          const char *sbp = NULL;
          if (argc >= 2 &&
              nt_kind(nt, argv[1]) == NK_LocalVariableReadNode)
            sbp = nt_str(nt, argv[1], "name");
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
      else if (is_io_wait(name)) {
        char tr[32]; snprintf(tr, sizeof tr, "_t%d", tio2);
        emit_io_wait(c, name, argc, argv, tr, b);
        buf_puts(b, "; })");
      }
      else if (sp_streq(name, "close")) buf_printf(b, "(void)sp_File_close(_t%d); sp_box_nil(); })", tio2);
      else if (sp_streq(name, "flush")) buf_printf(b, "sp_File_flush(_t%d); })", tio2);
      /* read_nonblock or write_nonblock with nothing to read into or write:
         the arity error CRuby raises, answering the type the call is typed
         as (a String, an Integer), where the fileno below did not compile
         as the String (a `method(name)` wrapper over a poly receiver) */
      else if (is_nonblock_io(name) && argc == 0)
        buf_printf(b, "(void)_t%d; sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given 0, expected %s)\"); %s; })",
                   tio2, sp_streq(name, "read_nonblock") ? "1..2" : "1",
                   sp_streq(name, "read_nonblock") ? "(const char *)NULL" : "(sp_int)0");
      else buf_printf(b, "sp_File_fileno(_t%d); })", tio2);
      if (tdr) buf_puts(b, "; })");
      return 1;
    }
  }
  return 0;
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
  buf_printf(g_pre, "sp_File *_t%d = %s; SP_GC_ROOT(_t%d);\n", th, rb->p ? rb->p : "NULL", th);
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
    buf_printf(b, "sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ", args, args);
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

int emit_call_io_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  if (emit_io_read_nonblock_outbuf(c, id, b)) return 1;
  if (strbuf_io_outbuf(c, id) >= 0) {
    int handle = native_handle_wanted(c, id);
    if (!handle) buf_puts(b, "sp_strbuf_read(");
    emit_strbuf_io_read(c, id, b);
    if (!handle) buf_puts(b, ")");
    return 1;
  }
  if (recv >= 0 && repr_of(c, recv).as_ty == TY_IO) {
    if (sp_streq(name, "timeout=") && argc == 1)
      return emit_io_timeout_set(c, id, recv, argv[0], b);
    if (argc >= 1 && is_positional_io(name) && name[1] == 'w' && nt_argv_has_splat(nt, argv, argc) &&
        emit_boxed_positional_io(c, recv, name, argc, argv, ++g_tmp, b))
      return 1;
    const char *r = NULL;
    Buf rb = {0};
    emit_expr(c, recv, &rb);
    io_hold_effectful_recv(c, name, recv, argc, &rb);
    r = rb.p ? rb.p : "NULL";
    /* metadata via the handle's path (#2790) */
    /* f.chown(uid, gid): fchown(2) of the descriptor; a nil id leaves it
       unchanged and the instance form evaluates to 0, not the path count (#3104) */
    if (sp_streq(name, "chown") && argc == 2) {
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
      char icq[192];
      const char *icn = isa_match_name(nt, argv[0], icq, sizeof icq);
      if (icn) {
        buf_printf(b, "%s(%s, \"%s\")",
                   sp_streq(name, "instance_of?") ? "sp_io_instance_of" : "sp_io_is_a", r, icn);
        free(rb.p); return 1;
      }
      /* ...or a Class value the call forwards (`f.is_a?(klass)` through a
         bound Method's `*a`), by the name it carries; a value that is no
         Class or Module is CRuby's TypeError */
      TyKind kt = repr_of(c, argv[0]).as_ty;
      if (kt == TY_CLASS || kt == TY_POLY) {
        buf_printf(b, "%s(%s, sp_class_to_s(sp_isa_class_arg(",
                   sp_streq(name, "instance_of?") ? "sp_io_instance_of" : "sp_io_is_a", r);
        if (kt == TY_CLASS) buf_puts(b, "sp_box_class(");
        emit_expr(c, argv[0], b);
        buf_puts(b, kt == TY_CLASS ? "))))" : ")))");
        free(rb.p); return 1;
      }
    }
    if ((sp_streq(name, "wait_readable") || sp_streq(name, "wait_writable") ||
         sp_streq(name, "wait_priority") || sp_streq(name, "wait")) && argc <= 2) {
      emit_io_wait(c, name, argc, argv, r, b);
      free(rb.p); return 1;
    }
    /* socket methods on the IO handle (#2922). The handle kind decides at run
       time whether the receiver actually owns them: a plain File answers
       NoMethodError, as CRuby does. */
    if (sp_feature_required("socket") && argc == 0 && sp_streq(name, "accept")) {
      /* a Socket server's [Socket, Addrinfo] where one can meet another
         server (program_makes_socket_class), decided by the receiver */
      if (program_makes_socket_class(c)) {
        int ts = ++g_tmp;
        buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_sock_accept_answer(_t%d, sp_sock_accept(_t%d)); })",
                   ts, r, ts, ts, ts);
      }
      else buf_printf(b, "sp_sock_accept(%s)", r);
      free(rb.p); return 1;
    }
    if (sp_feature_required("socket") && argc == 0 &&
        (is_socket_address(name))) {
      buf_printf(b, "sp_sock_addr(%s, %d)", r, sp_streq(name, "peeraddr") ? 1 : 0);
      free(rb.p); return 1;
    }
    /* addr(flag) / peeraddr(flag): true or :hostname looks the host name
       up, false or :numeric does not, nil follows the socket's flag */
    if (sp_feature_required("socket") && argc == 1 && is_socket_address(name) &&
        !nt_argv_has_splat(nt, argv, argc)) {
      int tf = ++g_tmp;
      buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_sock_addr_rl(_t%d, %d, sp_sock_rl_flag(",
                 tf, r, tf, tf, sp_streq(name, "peeraddr") ? 1 : 0);
      emit_boxed(c, argv[0], b);
      buf_puts(b, ")); })");
      free(rb.p); return 1;
    }
    /* BasicSocket#do_not_reverse_lookup and its writer, which answers its
       argument; only its truth sets the flag */
    if (sp_feature_required("socket") && argc == 0 && sp_streq(name, "do_not_reverse_lookup")) {
      buf_printf(b, "sp_sock_dnrl(%s)", r);
      free(rb.p); return 1;
    }
    if (sp_feature_required("socket") && argc == 1 && sp_streq(name, "do_not_reverse_lookup=")) {
      int tf = ++g_tmp, ts2 = ++g_tmp;
      buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tf, r, tf, ts2);
      emit_boxed(c, argv[0], b);
      buf_printf(b, "; sp_sock_set_dnrl(_t%d, sp_poly_truthy(_t%d)); ", tf, ts2);
      emit_unbox_or_keep(c, repr_of(c, id).as_ty, ts2, b);
      buf_puts(b, "; })");
      free(rb.p); return 1;
    }
    /* The non-blocking family. `exception: false` swaps the IO::*Wait*
       exception for the :wait_readable / :wait_writable marker, which changes
       the result type, so the two forms take different arms. */
    if (sp_feature_required("socket") &&
        (sp_streq(name, "accept_nonblock") || sp_streq(name, "connect_nonblock"))) {
      int kwh9 = nt_argv_kwh(nt, argv, argc);
      int pos9 = kwh9 >= 0 ? argc - 1 : argc;
      if (sp_streq(name, "accept_nonblock") && pos9 == 0) {
        Buf x; memset(&x, 0, sizeof x);
        if (emit_nonblock_exc(c, nt, name, argv, argc, "", NULL, NULL, &x)) {
          int tw = ++g_tmp;
          if (program_makes_socket_class(c)) {
            int ts = ++g_tmp;
            buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_File *_t%d = sp_sock_accept_nb(_t%d, %s);"
                          " _t%d ? sp_sock_accept_answer(_t%d, _t%d)"
                          " : sp_box_sym(sp_sym_intern(\"wait_readable\")); })",
                       ts, r, ts, tw, ts, x.p, tw, ts, tw);
          }
          else
            buf_printf(b, "({ sp_File *_t%d = sp_sock_accept_nb(%s, %s);"
                          " _t%d ? sp_box_obj(_t%d, SP_BUILTIN_IO)"
                          " : sp_box_sym(sp_sym_intern(\"wait_readable\")); })", tw, r, x.p, tw, tw);
        }
        else if (program_makes_socket_class(c)) {
          int ts = ++g_tmp;
          buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_sock_accept_answer(_t%d, sp_sock_accept_nb(_t%d, 1)); })",
                     ts, r, ts, ts, ts);
        }
        else buf_printf(b, "sp_sock_accept_nb(%s, 1)", r);
        free(x.p);
        free(rb.p); return 1;
      }
      if (sp_streq(name, "connect_nonblock") && (pos9 == 1 || pos9 == 2)) {
        emit_io_socket_opt_call(c, nt, name, r, argc, argv, b);
        free(rb.p); return 1;
      }
    }
    if (sp_feature_required("socket") && socket_handle_call(nt, name, argc, argv)) {
      emit_io_socket_call(c, nt, name, r, argc, argv, b);
      free(rb.p); return 1;
    }
    if (sp_feature_required("socket")) {
      /* send's 2-arg form goes to the connected peer, the 3-arg form to a
         packed sockaddr, UDPSocket's 4-arg form to a host and port */
      if (sp_streq(name, "send") && is_socket_send_argc(argc)) {
        emit_io_socket_send_call(c, r, argc, argv, b);
        free(rb.p); return 1;
      }
      if (socket_recv_call(name, argc)) {
        emit_io_socket_recv_call(c, name, r, argc, argv, b);
        free(rb.p); return 1;
      }
      if (sp_streq(name, "shutdown") && argc <= 1) {
        /* a converted direction may allocate: the receiver is held rooted first */
        if (argc == 1 && shutdown_how_converts(c, argv[0])) {
          int th = ++g_tmp;
          buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_sock_shutdown(_t%d, ", th, r, th, th);
          emit_shutdown_how(c, argv[0], b);
          buf_puts(b, "); })");
          free(rb.p); return 1;
        }
        buf_printf(b, "sp_sock_shutdown(%s, ", r);
        if (argc == 1) emit_shutdown_how(c, argv[0], b); else buf_puts(b, "2");
        buf_puts(b, ")");
        free(rb.p); return 1;
      }
      if ((sp_streq(name, "setsockopt") && argc == 3) || (sp_streq(name, "getsockopt") && argc == 2)) {
        emit_io_socket_opt_call(c, nt, name, r, argc, argv, b);
        free(rb.p); return 1;
      }
      /* Socket#bind and #connect take the address packed (Socket.sockaddr_in,
         Addrinfo#to_sockaddr): a byte String, which may hold NUL */
      if ((sp_streq(name, "bind") || sp_streq(name, "connect")) && argc == 1 &&
          !nt_argv_has_splat(nt, argv, argc)) {
        int ts = ++g_tmp;
        buf_printf(b, "({ const char *_t%d = ", ts);
        emit_str_expr(c, argv[0], b);
        buf_printf(b, "; sp_sock_%s_sa(%s, _t%d, (sp_int)sp_str_byte_len(_t%d)); })", name, r, ts, ts);
        free(rb.p); return 1;
      }
    }
    if (sp_streq(name, "read") && nt_argv_has_splat(nt, argv, argc)) {
      /* read(*args), a wrapper handing its own arguments on: counted and
         read at run time, where the arms below took the list as the length */
      int tf = ++g_tmp, tpa = ++g_tmp;
      buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ",
                 tf, r, tf, tpa, tpa);
      emit_push_arg_list(c, argv, argc, tpa, b);
      buf_printf(b, "sp_io_read_splat(_t%d, _t%d); })", tf, tpa);
      free(rb.p); return 1;
    }
    if (sp_streq(name, "read")) {
      if (argc > 2) emit_io_read_overcount(c, name, r, argv, argc, "0..2", b);
      else if (argc == 2 && emit_io_read_outbuf(c, id, name, r, argv, 1, argv[1], 1, b)) {}
      else if (argc >= 2 &&
               nt_kind(nt, argv[1]) == NK_LocalVariableReadNode) {
        /* read(len, buffer): rebind the buffer local to the bytes read (#2811) */
        const char *bnm = nt_str(nt, argv[1], "name");
        int trd = ++g_tmp;
        /* CRuby raises FrozenError on the output buffer BEFORE reading (#3335) */
        buf_puts(b, "({ sp_str_check_mutable("); emit_expr(c, argv[1], b); buf_puts(b, "); ");
        buf_printf(b, "const char *_t%d = ", trd);
        emit_io_read_len_call(c, r, argv[0], b);
        buf_puts(b, "; ");
        emit_local_ref(c, argv[1], bnm, b);
        buf_printf(b, " = _t%d ? _t%d : sp_str_empty; _t%d; })", trd, trd, trd);
      }
      else emit_io_read_len_call(c, r, argv[0], b);
      free(rb.p); return 1;
    }
    if (is_line_read(name) && io_line_args_spread(nt, argv, argc)) {
      /* gets(*args, **opts), a wrapper handing its own arguments on: read
         at run time, where gets_sep_arg_texts saw one Array argument */
      int rf = ++g_tmp;
      buf_printf(b, "({ sp_File *_t%d = %s; ", rf, r);
      emit_io_line_read_spread(c, name, rf, argv, argc, b);
      buf_puts(b, "; })");
      free(rb.p); return 1;
    }
    if (is_line_read(name)) {
      emit_io_line_read(c, name, r, argv, argc, b);
      free(rb.p); return 1;
    }
    if ((sp_streq(name, "close_on_exec=") || sp_streq(name, "autoclose=")) && argc == 1) {
      int tv = ++g_tmp;
      buf_printf(b, "({ sp_bool _t%d = ", tv); emit_cond(c, argv[0], b);
      buf_printf(b, "; ");
      /* the GC-owned handle closes at collection either way; the flag only
         has to drive #autoclose? (#3131) */
      if (sp_streq(name, "close_on_exec="))
        buf_printf(b, "sp_File_set_close_on_exec(%s, _t%d); ", r, tv);
      else buf_printf(b, "sp_File_set_autoclose(%s, _t%d); ", r, tv);
      buf_printf(b, "_t%d; })", tv);
      free(rb.p); return 1;
    }
    if (sp_streq(name, "pread") && argc >= 1) {
      if (argc > 3) { emit_io_read_overcount(c, name, r, argv, argc, "2..3", b); free(rb.p); return 1; }
      if (argc == 3) {
        emit_io_read_buffer(c, name, r, argv, 2, argv[2], 0, 0, b);
        free(rb.p); return 1;
      }
      buf_printf(b, "%s(%s, ", io_pread_entry(argc), r); emit_int_expr(c, argv[0], b); buf_puts(b, ", ");   /* (NUM2LONG's wording, as above) */
      if (argc >= 2) emit_int_expr_offt(c, argv[1], b); else buf_puts(b, "0");
      buf_puts(b, ")");
      free(rb.p); return 1;
    }
    if (sp_streq(name, "pwrite") && argc >= 1) {
      Repr operand = repr_of(c, argv[0]);
      if (argc == 2 && (operand.kind == RK_BOXED || operand.as_ty == TY_STRING)) {
        int tf = ++g_tmp;
        buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); ", tf, r, tf);
        int value = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
        int offset = hold_operand(c, argv[1], TY_POLY, 1, ++g_tmp, 1, " ", b);
        buf_printf(b, "sp_File_pwrite_poly(_t%d, _t%d, _t%d); })", tf, value, offset);
      } else {
        buf_printf(b, "%s(%s, ", operand.as_ty == TY_STRING
                                 ? "sp_File_pwrite_bin" : "sp_File_pwrite", r);
        emit_to_s_expr(c, argv[0], b); buf_puts(b, ", ");
        if (argc >= 2) emit_int_expr_offt(c, argv[1], b); else buf_puts(b, "0");
        buf_puts(b, ")");
      }
      free(rb.p); return 1;
    }
    if (sp_streq(name, "reopen") && argc == 1 && reopen_arg_may_be_io(c, argv[0])) {
      /* an object answering #to_io, or a box that may hold an IO */
      emit_io_reopen_poly(c, r, argv[0], b); free(rb.p); return 1;
    }
    if (sp_streq(name, "reopen") && argc >= 1) {
      buf_printf(b, "sp_File_reopen(%s, ", r); emit_path_expr(c, argv[0], b); buf_puts(b, ", ");
      if (argc >= 2) emit_str_expr(c, argv[1], b); else buf_puts(b, "NULL");
      buf_puts(b, ")"); free(rb.p); return 1;
    }
    /* read_nonblock / write_nonblock: a real non-blocking try. `exception:
       false` answers nil instead of raising IO::*Wait* / EOFError. */
    if ((is_nonblock_io(name)) && argc >= 1) {
      int kwh8 = nt_argv_kwh(nt, argv, argc);
      Buf x8 = {0}, pre8 = {0};
      char op8[1][32];
      int rd8 = sp_streq(name, "read_nonblock");
      int no_exc8 = emit_nonblock_exc(c, nt, name, argv, argc, rd8 ? "i" : "w", op8, &pre8, &x8);
      if (rd8) {
        /* (len, outbuf): the buffer takes the bytes read, as readpartial's
           does; the argument was read past and the buffer left as it was */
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
      else {
        if (no_exc8) {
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
      }
      free(x8.p); free(pre8.p);
      free(rb.p); return 1;
    }
    if ((sp_streq(name, "readpartial") || sp_streq(name, "sysread")) && argc >= 1) {
      if (argc > 2) { emit_io_read_overcount(c, name, r, argv, argc, "1..2", b); free(rb.p); return 1; }
      if (argc == 2 && emit_io_read_outbuf(c, id, name, r, argv, 1, argv[1], 0, b)) {
        free(rb.p); return 1;
      }
      /* (len, outbuf): CRuby fills the buffer and RETURNS it; when the buffer
         is a plain local, rebind it to the bytes read so the caller sees them
         and `r.equal?(b)` holds (#3336). A frozen buffer raises first. */
      const char *sbn = NULL;
      if (argc >= 2 &&
          nt_kind(nt, argv[1]) == NK_LocalVariableReadNode)
        sbn = nt_str(nt, argv[1], "name");
      int tsr = ++g_tmp;
      if (argc >= 2) {
        buf_puts(b, "({ sp_str_check_mutable("); emit_expr(c, argv[1], b); buf_puts(b, "); ");
        buf_printf(b, "const char *_t%d = ", tsr);
      }
      buf_printf(b, "%s(%s, ", argc >= 2 ? "sp_File_readpartial_or_nil" : io_readpartial_entry(name), r); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
      if (argc >= 2) {
        { Buf hr; memset(&hr, 0, sizeof hr);
          /* a buffer that is also appended to is a mutable String handle:
             replace its contents, where assigning the bytes to the handle
             did not compile (#7314) */
          if (sbn && strbuf_slot_text(c, argv[1], &hr)) buf_printf(b, "; sp_String_set_read_bytes(%s, _t%d ? _t%d : sp_str_empty)", hr.p, tsr, tsr);
          else if (sbn) { buf_puts(b, "; "); emit_local_ref(c, argv[1], sbn, b); buf_printf(b, " = _t%d ? _t%d : sp_str_empty", tsr, tsr); }
          free(hr.p); }
        buf_printf(b, "; if (!_t%d) sp_raise_cls(\"EOFError\", \"end of file reached\"); _t%d; })", tsr, tsr);
      }
      free(rb.p); return 1;
    }
    if (is_printf_name(name) && argc >= 1) {
      /* format into a string, then write it (#2796) */
      int tfp = ++g_tmp, tfa = ++g_tmp;
      /* the format goes in a String slot, and is emitted before its
         declaration is opened, as in Kernel#format */
      Buf ffb; memset(&ffb, 0, sizeof ffb);
      emit_str_expr(c, argv[0], &ffb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "const char *_t%d = %s; SP_GC_ROOT_STR(_t%d);\n", tfp, ffb.p ? ffb.p : "\"\"", tfp);
      free(ffb.p);
      emit_pre_format_args(c, argv, argc, tfa);
      /* the formatted value is a spinel String, so it sizes by its header */
      buf_printf(b, "({ sp_File_write_bin(%s, %s(_t%d, _t%d)); sp_box_nil(); })", r, str_format_fn(c, argv[0]), tfp, tfa);
      free(rb.p); return 1;
    }
    /* each_char, each_byte, each_codepoint, each_line and each without a
       block or an argument: an Enumerator that reads the handle as it is
       walked (sp_io_each_enumerator), as the boxed arm answers */
    if ((sp_streq(name, "each_char") || sp_streq(name, "each_byte") || sp_streq(name, "each_codepoint") ||
         sp_streq(name, "each_line") || sp_streq(name, "each")) &&
        argc == 0 && nt_ref(nt, id, "block") < 0) {
      const char *meth = sp_streq(name, "each") ? "each_line" : name;
      int boxed = repr_of(c, id).kind == RK_BOXED;
      if (boxed) buf_puts(b, "sp_box_obj(");
      buf_printf(b, "sp_io_each_enumerator(%s, SPL(\"%s\"))", r, meth);
      if (boxed) buf_puts(b, ", SP_BUILTIN_ENUMERATOR)");
      free(rb.p); return 1;
    }
    /* each_char / each_byte (#2794) / each_codepoint (#3038) */
    if ((sp_streq(name, "each_char") || sp_streq(name, "each_byte") ||
         sp_streq(name, "each_codepoint")) &&
        nt_ref(nt, id, "block") >= 0) {
      int blk2 = nt_ref(nt, id, "block");
      /* the loop runs a literal block's body in place; a `&callable` the
         forward desugar left (desugar_value_callable_forwards) has none, and
         the loop would run with nothing in it */
      if (nt_kind(nt, blk2) == NK_BlockArgumentNode) unsupported(c, id, "&-argument form here");
      const char *bp2 = block_param_name(c, blk2, 0);
      const char *bpn2 = bp2 ? rename_local(bp2) : NULL;
      int bdy2 = nt_ref(nt, blk2, "body");
      int bbn2 = 0; const int *bbb2 = bdy2 >= 0 ? nt_arr(nt, bdy2, "body", &bbn2) : NULL;
      int is_byte = sp_streq(name, "each_byte");
      int is_cp = sp_streq(name, "each_codepoint");
      int rf2 = ++g_tmp, lt2 = ++g_tmp;
      buf_puts(b, "({ ");
      buf_printf(b, "sp_File *_t%d = %s; SP_GC_ROOT(_t%d); ", rf2, r, rf2);
      if (is_byte)
        /* getbyte answers nil at EOF: the oint read into its own temp, the
           byte handed on as the plain Integer the block takes */
        buf_printf(b, "sp_int _t%d; sp_oint _t%db; while (!(_t%db = sp_File_getbyte(_t%d)).nil && (_t%d = _t%db.v, 1)) {", lt2, lt2, lt2, rf2, lt2, lt2);
      else if (is_cp)
        /* each_codepoint yields the ordinal of each character, so read a
           whole UTF-8 character and decode it (#3038) */
        buf_printf(b, "const char *_t%dc; sp_int _t%d; while ((_t%dc = sp_File_getc(_t%d)) != NULL"
                      " && (_t%d = sp_str_ord(_t%dc), 1)) {", lt2, lt2, lt2, rf2, lt2, lt2);
      else
        /* the character is a fresh string, rooted -- slot and block parameter
           -- like the line in each_line below. each_byte and each_codepoint
           hand the block an sp_int instead; each_codepoint's own string is
           read by the loop condition and never again, so it needs no root */
        buf_printf(b, "const char *_t%d = NULL; SP_GC_ROOT_STR(_t%d);"
                      " while ((_t%d = sp_File_getc(_t%d)) != NULL) {", lt2, lt2, lt2, rf2);
      if (bpn2 && file_block_param_poly(c, id, bpn2))
        buf_printf(b, " sp_RbVal lv_%s = %s(_t%d); SP_GC_ROOT_RBVAL(lv_%s);", bpn2,
                   (is_byte || is_cp) ? "sp_box_int" : "sp_box_str_new", lt2, bpn2);
      /* A character is a fresh String, bound just as a fresh line is. */
      else if (bpn2 && !is_byte && !is_cp && repr_of_slot(c, scope_local(comp_scope_of(c, blk2), bp2)).handle)
        emit_line_param_decl(c, id, bpn2, lt2, b);
      else if (bpn2) {
        LocalVar *blv2 = (is_byte || is_cp) ? scope_local(comp_scope_of(c, blk2), bp2) : NULL;
        /* (a slot that holds its nil takes the Integer as its oint) */
        if (blv2 && slot_is_oint(blv2)) buf_printf(b, " sp_oint lv_%s = sp_oint_of(_t%d);", bpn2, lt2);
        else buf_printf(b, " %s lv_%s = _t%d;", (is_byte || is_cp) ? "sp_int" : "const char *", bpn2, lt2);
        if (!is_byte && !is_cp) buf_printf(b, " SP_GC_ROOT_STR(lv_%s);", bpn2);
      }
      emit_io_loop_body(c, blk2, bp2, bbb2, bbn2, b);
      buf_printf(b, " } (sp_File *)_t%d; })", rf2);
      free(rb.p); return 1;
    }
    if (sp_streq(name, "readlines") && io_line_args_spread(nt, argv, argc)) {
      int rf = ++g_tmp, ls = ++g_tmp, ll = ++g_tmp, lc = ++g_tmp, tr = ++g_tmp, tn = ++g_tmp;
      buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); ", rf, r, rf);
      emit_io_line_args_spread(c, argv, argc, ls, ll, lc, "readlines", b);
      buf_printf(b, "sp_StrArray *_t%d = sp_StrArray_new(); SP_GC_ROOT(_t%d); const char *_t%d; "
                    "while ((_t%d = sp_File_gets_sep(_t%d, _t%d, _t%d, _t%d)) != NULL) ",
                 tr, tr, tn, tn, rf, ls, ll, lc);
      { char ln[24]; snprintf(ln, sizeof ln, "_t%d", tn); emit_kind_push(c, b, "Str", tr, ln); buf_printf(b, "; _t%d; })", tr); }
      free(rb.p); return 1;
    }
    if (sp_streq(name, "readlines")) {
      int rsep = -1;
      Buf rchomp; memset(&rchomp, 0, sizeof rchomp);
      for (int k = 0; k < argc; k++) {
        NodeKind kk = nt_kind(nt, argv[k]);
        if (kk == NK_KeywordHashNode) {
          int cv = struct_kwarg_value(c, argv[k], "chomp");
          emit_kw_flag(c, cv, &rchomp);
        }
        else rsep = argv[k];
      }
      int pos[2], np = 0;
      for (int k = 0; k < argc; k++)
        if (nt_kind(nt, argv[k]) != NK_KeywordHashNode && np < 2) pos[np++] = argv[k];
      TyKind st = np == 1 ? repr_of(c, pos[0]).as_ty : TY_UNKNOWN;
      if (np == 2 || (np == 1 && ((!ty_is_string(st)) || repr_of(c, pos[0]).kind == RK_BOXED)))
        emit_io_readlines_args(c, r, pos, np, rchomp.p ? rchomp.p : "0", b);
      else if (rsep < 0 && (!rchomp.p || sp_streq(rchomp.p, "0"))) buf_printf(b, "sp_File_readlines(%s)", r);
      else {
        buf_printf(b, "sp_File_readlines_sep(%s, ", r);
        if (rsep >= 0) emit_expr(c, rsep, b); else buf_puts(b, g_writes_rs ? "sp_rs_default()" : "\"\\n\"");
        buf_printf(b, ", %s)", rchomp.p ? rchomp.p : "0");
      }
      free(rchomp.p); free(rb.p); return 1;
    }
    if (is_io_write(name)) {
      /* Hold the arguments before their conversions. Each write then uses
         the byte count of that String or of its to_s result. */
      int is_sw = is_io_syswrite(name);
      if (is_sw && emit_io_syswrite_count(c, r, argv, argc, b)) { free(rb.p); return 1; }
      /* write(*parts): a splat contributes its elements, each converted and
         written in turn, as the boxed receiver's arm does. The arms below
         read a splat as one operand and wrote the Array's inspect (#7313). */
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
          buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); ", tf, r, tf);
          int value = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
          buf_printf(b, "sp_File_%s_poly(_t%d, _t%d); })", is_sw ? "syswrite" : "write", tf, value);
        }
        else {
          if (is_sw) {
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
      }
      else if (argc >= 2) {
        int tf = ++g_tmp, tw = ++g_tmp;
        int values[argc];
        buf_printf(b, "({ sp_File *_t%d = %s; SP_GC_ROOT(_t%d); ", tf, r, tf);
        /* An operand can emit setup before its expression. Keep that
           setup beside its own hold and after the preceding operands. */
        Buf *saved_pre = g_pre;
        g_pre = b;
        for (int k = 0; k < argc; k++)
          values[k] = hold_operand(c, argv[k], TY_POLY, 1, ++g_tmp, 1, " ", b);
        g_pre = saved_pre;
        /* (a frozen, closed or read-only handle raises for two empty Strings too) */
        buf_printf(b, "sp_io_check_writable(_t%d); sp_int _t%d = 0;", tf, tw);
        for (int k = 0; k < argc; k++)
          buf_printf(b, " _t%d += sp_File_write_poly(_t%d, _t%d);", tw, tf, values[k]);
        buf_printf(b, " _t%d; })", tw);
      }
      else if (is_sw) buf_puts(b, "0");
      else buf_printf(b, "({ sp_io_check_writable(%s); (sp_int)0; })", r);
      free(rb.p); return 1;
    }
    if (sp_streq(name, "<<") && argc == 1) {
      /* IO#<< writes the (stringified) operand and returns self, so it chains
         (`io << a << b`). Hold the handle in a temp, write, yield the handle. */
      int t = ++g_tmp;
      int sk = repr_of(c, argv[0]).as_ty == TY_STRING;
      int pk = repr_of(c, argv[0]).kind == RK_BOXED;
      buf_printf(b, "({ sp_File *_t%d = %s; %s(_t%d, ", t, r,
                 pk ? "sp_File_write_poly" : sk ? "sp_File_write_bin" : "sp_File_write", t);
      if (pk) emit_boxed(c, argv[0], b);
      else emit_to_s_expr(c, argv[0], b);
      buf_printf(b, "); _t%d; })", t);
      free(rb.p); return 1;
    }
    /* IO#raw / IO#noecho's mode switch and restore (desugar_io_console_modes) */
    if (((sp_streq(name, "__sp_tty_mode") || sp_streq(name, "__sp_tty_restore")) && (argc == 1 || argc == 4)) ||
        (sp_streq(name, "__sp_tty_set") && argc == 4)) {
      buf_printf(b, "%s(%s, ", sp_streq(name, "__sp_tty_set") ? "sp_File_tty_set" : argc == 4 ? "sp_File_tty_mode_opts" : sp_streq(name, "__sp_tty_mode") ? "sp_File_tty_mode" : "sp_File_tty_restore", r);
      for (int k = 0; k < argc; k++) { if (k) buf_puts(b, ", "); emit_int_expr(c, argv[k], b); }
      buf_puts(b, ")"); free(rb.p); return 1;
    }
    if (is_text_print(name)) {
      /* emit as a statement-like expression: print each arg, return nil.
         Non-string args are stringified via sp_poly_to_s (sp_File_write wants
         a char *), matching Kernel#puts/#print coercion.

         Render each arg into a local buffer first: a compound arg
         (format/sprintf/join, array/hash literal) pushes its temp decls to
         g_pre, which must land as whole statements before this block, not
         inside the half-built sp_File_write(...) call. Same class of bug as
         the format/sprintf codegen below (#1498 / #1508). */
      Buf *abs = (Buf *)sp_xcalloc(argc > 0 ? (size_t)argc : 1, sizeof(Buf));
      int *aarr = (int *)sp_xcalloc(argc > 0 ? (size_t)argc : 1, sizeof(int));
      /* a String operand carries its own byte count, so the write can be the
         binary-safe entry and an embedded NUL survives (#4629) */
      int *abin = (int *)sp_xcalloc(argc > 0 ? (size_t)argc : 1, sizeof(int));
      for (int k = 0; k < argc; k++) {
        Repr aktr = repr_of(c, argv[k]);
        TyKind akt = aktr.as_ty;
        abin[k] = (akt == TY_STRING);
        if (is_puts_name(name) && (ty_is_array(akt) || akt == TY_POLY_ARRAY || aktr.kind == RK_BOXED ||
                                       nt_kind(nt, argv[k]) == NK_ArrayNode)) {
          /* an Array argument prints one element per line (#2813); an empty
             literal, which has no element type, prints nothing */
          aarr[k] = 1;
          emit_boxed(c, argv[k], &abs[k]);
        }
        /* print(*parts): each element is written in turn; the splat's array
           was written as one operand, its inspect (#7313) */
        else if (!sp_streq(name, "puts") && nt_kind(nt, argv[k]) == NK_SplatNode) {
          aarr[k] = 2;
          emit_boxed(c, argv[k], &abs[k]);
        }
        /* an object that may answer to_ary prints that Array's elements
           (sp_File_puts_val asks, as CRuby's puts does) */
        else if (is_puts_name(name) && ty_is_object(akt) && class_puts_to_ary(c, id, argv[k], ty_object_class(akt))) {
          aarr[k] = 1;
          emit_boxed(c, argv[k], &abs[k]);
        }
        else if (akt == TY_STRING) emit_expr(c, argv[k], &abs[k]);
        /* a boxed operand is written by its runtime tag: a String keeps its
           byte count, as the write arm does */
        else if (aktr.kind == RK_BOXED) { aarr[k] = 1; emit_boxed(c, argv[k], &abs[k]); }
        else { buf_puts(&abs[k], "sp_poly_to_s("); emit_boxed(c, argv[k], &abs[k]); buf_puts(&abs[k], ")"); }
      }
      /* puts uses sp_File_puts, which appends a newline per argument (and only
         when the arg isn't already newline-terminated), matching CRuby's
         `puts a, b` -> "a\nb\n" and `puts "x\n"` -> "x\n". A nullable string
         arg can be NULL (nil); sp_File_puts is a no-op on NULL, so coalesce it
         to "" first so `puts nil` still prints the blank line. print writes the
         raw arg (a NULL write is correctly a no-op). Array flattening
         (puts [1,2] -> one line each) is not yet modelled here -- a non-string
         arg is stringified via sp_poly_to_s above. */
      int is_puts = sp_streq(name, "puts");
      /* An empty `print` (argc == 0, not puts) would emit an empty `({ })`,
         which is not a valid statement-expression; skip the block entirely. */
      if (argc > 0 || is_puts || g_uses_ors) {
        emit_indent(g_pre, g_indent);
        buf_puts(g_pre, "({ ");
        for (int k = 0; k < argc; k++) {
          const char *at = abs[k].p ? abs[k].p : "\"\"";
          if (is_puts && aarr[k])
            buf_printf(g_pre, "sp_File_puts_val(%s, %s); ", r, at);
          else if (is_puts) {
            /* a nil String is a NULL, which the binary entry answers with the
               bare newline itself; the "" stand-in has no header to read */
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
        if (!is_puts && g_uses_ors) buf_printf(g_pre, "sp_File_print_ors(%s); ", r);
        buf_puts(g_pre, "});\n");
      }
      else for (int k = 0; k < argc; k++) free(abs[k].p);
      free(abs);
      free(aarr);
      free(abin);
      buf_puts(b, repr_of(c, id).kind == RK_BOXED ? "sp_box_nil()" : "((sp_int)0)");
      free(rb.p); return 1;
    }
    if (sp_streq(name, "sync=") && argc >= 1) {
      /* answers its argument; only its truth sets the mode */
      int ts2 = ++g_tmp;
      buf_puts(b, "({ sp_RbVal ");
      buf_printf(b, "_t%d = ", ts2); emit_boxed(c, argv[0], b);
      buf_printf(b, "; sp_File_set_sync(%s, sp_poly_truthy(_t%d)); ", r, ts2);
      emit_unbox_or_keep(c, repr_of(c, id).as_ty, ts2, b);
      buf_puts(b, "; })");
      free(rb.p); return 1;
    }
    if ((sp_streq(name, "each_line") || sp_streq(name, "each")) &&
        nt_ref(nt, id, "block") >= 0) {
      int blk = nt_ref(nt, id, "block");
      /* a literal block only, as each_char's arm above */
      if (nt_kind(nt, blk) == NK_BlockArgumentNode) unsupported(c, id, "&-argument form here");
      const char *bp = block_param_name(c, blk, 0);
      const char *bpn = bp ? rename_local(bp) : NULL;
      int bdy = nt_ref(nt, blk, "body");
      int bbn = 0; const int *bbb = bdy >= 0 ? nt_arr(nt, bdy, "body", &bbn) : NULL;
      int lt = ++g_tmp, rf = ++g_tmp;
      buf_puts(b, "({ ");
      /* rooted as the File.open block form roots its handle (below): a
         temporary receiver -- File.open(p).each_line -- is otherwise swept by
         a GC inside the body and the loop ends early */
      buf_printf(b, "sp_File *_t%d = %s; SP_GC_ROOT(_t%d); ", rf, r, rf);
      free(rb.p); r = NULL;
      /* Each iteration yields a FRESH heap line string, matching CRuby --
         a stored reference must keep its own line, not a mutated shared
         buffer (#2803). That string is held in this C temporary and nowhere
         else, so the slot is rooted for the block: a block that allocates
         otherwise collects the line it was just handed and reads it back
         empty. NULL first, because the mark walker reads the slot as it
         stands. The block's own parameter is rooted for the same reason
         emit_hash_filter_loop roots its key and value (codegen_iter.c): a
         block that REBINDS it -- line = line.upcase -- holds the new string
         in that slot alone. */
      /* the separator, the limit and `chomp:` (#2810) are evaluated once,
         ahead of the loop, as CRuby evaluates them */
      int ls = ++g_tmp, ll = ++g_tmp, lc = ++g_tmp;
      if (io_line_args_spread(nt, argv, argc)) emit_io_line_args_spread(c, argv, argc, ls, ll, lc, "each_line", b);
      else {
        Buf esep, elim, echomp; memset(&esep, 0, sizeof esep); memset(&elim, 0, sizeof elim); memset(&echomp, 0, sizeof echomp);
        gets_sep_arg_texts(c, argv, argc, 1, &esep, &elim, &echomp);
        buf_printf(b, "const char *_t%d = sp_strface_bc_bytes(%s); SP_GC_ROOT_STR(_t%d); sp_int _t%d = %s; sp_bool _t%d = %s;",
                   ls, esep.p, ls, ll, elim.p, lc, echomp.p);
        free(esep.p); free(elim.p); free(echomp.p);
        /* an Integer argument is the limit (gets_sep_arg_texts), and 0 is
           CRuby's ArgumentError, where sp_File_gets_sep reads it as none */
        for (int k = 0; k < argc; k++)
          if (repr_of(c, argv[k]).as_ty == TY_INT) {
            buf_printf(b, " if (_t%d == 0) sp_raise_cls(\"ArgumentError\", \"invalid limit: 0 for each_line\");", ll);
            break;
          }
          /* a boxed variable read is the limit when it holds an Integer (an
             Integer local under --int-overflow=promote): its 0 raises too */
          else if (repr_of(c, argv[k]).kind == RK_BOXED && nt_kind(c->nt, argv[k]) == NK_LocalVariableReadNode) {
            int tz = ++g_tmp;
            buf_printf(b, " { sp_RbVal _t%d = ", tz);
            emit_expr(c, argv[k], b);
            buf_printf(b, "; if (_t%d.tag == SP_TAG_INT && _t%d.v.i == 0) sp_raise_cls(\"ArgumentError\", \"invalid limit: 0 for each_line\"); }", tz, tz);
            break;
          }
      }
      buf_printf(b, "const char *_t%d = NULL; SP_GC_ROOT_STR(_t%d);"
                    " while ((_t%d = sp_File_gets_sep(_t%d, _t%d, _t%d, _t%d)) != NULL) {",
                 lt, lt, lt, rf, ls, ll, lc);
      if (bpn && file_block_param_poly(c, id, bpn))
        buf_printf(b, " sp_RbVal lv_%s = sp_box_str_new(_t%d); SP_GC_ROOT_RBVAL(lv_%s);", bpn, lt, bpn);
      else if (bpn) emit_line_param_decl(c, id, bpn, lt, b);
      emit_io_loop_body(c, blk, bp, bbb, bbn, b);
      buf_printf(b, " } (sp_File *)_t%d; })", rf);
      return 1;
    }
    free(rb.p);
  }
  return 0;
}

/* ARGF's pseudo-IO methods, the Socket::Option and Addrinfo readers, and a Dir handle's methods */
int emit_call_handle_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* ARGF pseudo-IO methods: read the ARGV files (or stdin) in sequence. */
  if (recv >= 0 && repr_of(c, recv).as_ty == TY_ARGF) {
    if (sp_streq(name, "read")) { buf_puts(b, "sp_argf_read()"); return 1; }
    /* `chomp:` read as IO#gets reads it (emit_io_line_read): the flag
       first, then the line, whose ending "\n" or "\r\n" goes when the flag
       holds (a last line without "\n" keeps its "\r") */
    int chomp_kw = argc == 1 && nt_kind(nt, argv[0]) == NK_KeywordHashNode
                   ? struct_kwarg_value(c, argv[0], "chomp") : -1;
    if ((is_line_read(name)) && chomp_kw >= 0) {
      int tf = ++g_tmp, tl = ++g_tmp;
      buf_printf(b, "({ int _t%d = ", tf);
      emit_kw_flag(c, chomp_kw, b);
      if (g_writes_rs)   /* (the separator it read by, an assigned `$/`) */
        buf_printf(b, "; const char *_t%d = sp_argf_gets(); SP_GC_ROOT_STR(_t%d); _t%d ? sp_gets_chomp_rs(_t%d) : _t%d; })",
                   tl, tl, tf, tl, tl);
      else
        buf_printf(b, "; const char *_t%d = sp_argf_gets(); SP_GC_ROOT_STR(_t%d);"
                      " _t%d && _t%d && sp_str_byte_len(_t%d) > 0 && _t%d[sp_str_byte_len(_t%d) - 1] == '\\n'"
                      " ? sp_str_chomp(_t%d) : _t%d; })", tl, tl, tl, tf, tl, tl, tl, tl, tl);
      return 1;
    }
    if (is_line_read(name)) { buf_puts(b, "sp_argf_gets()"); return 1; }
    if (sp_streq(name, "readlines") || sp_streq(name, "to_a")) { buf_puts(b, "sp_argf_readlines()"); return 1; }
    if (sp_streq(name, "filename") || sp_streq(name, "path")) { buf_puts(b, "sp_argf_filename()"); return 1; }
    if (sp_streq(name, "eof?") || sp_streq(name, "eof")) { buf_puts(b, "sp_argf_eof()"); return 1; }
    if (sp_streq(name, "to_s")) { buf_puts(b, "SPL(\"ARGF\")"); return 1; }
    if ((sp_streq(name, "each_line") || sp_streq(name, "each_string") || sp_streq(name, "each")) &&
        nt_ref(nt, id, "block") >= 0) {
      int blk = nt_ref(nt, id, "block");
      const char *bp = block_param_name(c, blk, 0);
      const char *bpn = bp ? rename_local(bp) : NULL;
      int bdy = nt_ref(nt, blk, "body");
      int bbn = 0; const int *bbb = bdy >= 0 ? nt_arr(nt, bdy, "body", &bbn) : NULL;
      int lt = ++g_tmp;
      buf_puts(b, "({ ");
      /* the line ARGF yields is a fresh string held in this C temporary and
         nowhere else: root the slot, and the block's parameter with it, the
         way IO#each_line below does */
      buf_printf(b, "const char *_t%d = NULL; SP_GC_ROOT_STR(_t%d);"
                    " while ((_t%d = sp_argf_gets()) != NULL) {", lt, lt, lt);
      if (bpn) emit_line_param_decl(c, id, bpn, lt, b);
      emit_io_loop_body(c, blk, bp, bbb, bbn, b);
      buf_puts(b, " } (&sp_argf_obj); })");
      return 1;
    }
  }

  /* Socket::Option and Addrinfo readers: builtin-op rows (builtin_ops.c) */
  if (recv >= 0 && (repr_of(c, recv).as_ty == TY_SOCKOPT || repr_of(c, recv).as_ty == TY_ADDRINFO) &&
      emit_builtin_op(c, id, recv, repr_of(c, recv).as_ty, name, b)) return 1;
  /* TY_IO (File/IO handle) instance methods */
  /* Dir handle instance methods (#2821) */
  if (recv >= 0 && repr_of(c, recv).as_ty == TY_DIR) {
    Buf drb = {0};
    emit_expr(c, recv, &drb);
    const char *dr = drb.p ? drb.p : "NULL";
    if (sp_streq(name, "read") && argc == 0) { buf_printf(b, "sp_Dir_read(%s)", dr); free(drb.p); return 1; }
    if ((is_path_reader(name)) && argc == 0) {
      buf_printf(b, "sp_Dir_path_copy(%s)", dr); free(drb.p); return 1;
    }
    /* Dir#inspect renders as #<Dir:PATH> (#3250). */
    if (sp_streq(name, "inspect") && argc == 0) {
      buf_printf(b, "({ const char *_dp = sp_Dir_path(%s);"
                    " sp_sprintf(\"#<Dir:%%s>\", _dp ? _dp : \"\"); })", dr);
      free(drb.p); return 1;
    }
    if (sp_streq(name, "close") && argc == 0) { buf_printf(b, "sp_Dir_close(%s)", dr); free(drb.p); return 1; }
    if (sp_streq(name, "rewind") && argc == 0) { buf_printf(b, "sp_Dir_rewind(%s)", dr); free(drb.p); return 1; }
    if ((is_io_position(name)) && argc == 0) {
      buf_printf(b, "sp_Dir_tell(%s)", dr); free(drb.p); return 1;
    }
    if (sp_streq(name, "seek") && argc == 1) {  /* Dir#seek(pos) -> self (#2967) */
      buf_printf(b, "sp_Dir_seek(%s, ", dr); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
      free(drb.p); return 1;
    }
    if (sp_streq(name, "fileno") && argc == 0) { buf_printf(b, "sp_Dir_fileno(%s)", dr); free(drb.p); return 1; }
    if (sp_streq(name, "pos=") && argc == 1) {  /* Dir#pos= -> the assigned value (#2968) */
      int tp = ++g_tmp;
      buf_printf(b, "({ sp_int _t%d = ", tp); emit_int_expr(c, argv[0], b);
      buf_printf(b, "; sp_Dir_seek(%s, _t%d); _t%d; })", dr, tp, tp);
      free(drb.p); return 1;
    }
    if ((is_directory_entries(name)) && argc == 0) {
      buf_printf(b, "sp_Dir_entries_h(%s, %d)", dr, sp_streq(name, "children") ? 1 : 0);
      free(drb.p); return 1;
    }
    /* each_entry is Enumerable's, and on a Dir it walks exactly what #each
       walks -- same entries, dots included, receiver as the value (#3395). */
    if ((sp_streq(name, "each") || sp_streq(name, "each_child") ||
         sp_streq(name, "each_entry")) &&
        nt_ref(nt, id, "block") >= 0) {
      int dblk2 = nt_ref(nt, id, "block");
      const char *dbp = block_param_name(c, dblk2, 0);
      const char *dbpn = dbp ? rename_local(dbp) : NULL;
      int dbdy = nt_ref(nt, dblk2, "body");
      int dbbn = 0; const int *dbbb = dbdy >= 0 ? nt_arr(nt, dbdy, "body", &dbbn) : NULL;
      int tdh = ++g_tmp, tdn = ++g_tmp;
      int skip_dots = sp_streq(name, "each_child");
      buf_puts(b, "({ ");
      /* rooted for the block's duration: a temporary receiver (Dir.open(d).each)
         has no other reference, and a body that allocates would let the
         collector close it mid-loop (the File loops below root theirs too).
         The entry string the loop yields is a fresh allocation held in a C
         temporary just the same, so it and the block's parameter take roots
         of their own. */
      buf_printf(b, "sp_Dir *_t%d = %s; SP_GC_ROOT(_t%d); const char *_t%d = NULL; SP_GC_ROOT_STR(_t%d); ",
                 tdh, dr, tdh, tdn, tdn);
      buf_printf(b, "while ((_t%d = sp_Dir_read(_t%d)) != NULL) {", tdn, tdh);
      if (skip_dots)
        buf_printf(b, " if (sp_str_eq(_t%d, (&(\"\\xff\" \".\")[1])) ||"
                      " sp_str_eq(_t%d, (&(\"\\xff\" \"..\")[1]))) continue;", tdn, tdn);
      if (dbpn) emit_line_param_decl(c, id, dbpn, tdn, b);
      emit_io_loop_body(c, dblk2, dbp, dbbb, dbbn, b);
      buf_printf(b, " } (sp_Dir *)_t%d; })", tdh);
      return 1;
    }
    free(drb.p);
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
  if (argc >= 2 && argv[1] != kwh && repr_of(c, argv[1]).as_ty == TY_STRING)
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

/* IO.copy_stream(src, dst): read the whole source, write it to the dest,
   returning the byte count. sp_io_copy_stream takes two path strings, so
   a StringIO (#3216) or an IO/socket (#3217, an sp_File*) endpoint passed
   straight in was an incompatible-pointer error. When both endpoints are
   stream objects (StringIO or IO), read/write them by kind; two path
   strings keep the filename copy. */
int emit_op_io_copy_stream(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int a0_sio = node_is_stringio(c, argv[0]), a0_io = repr_of(c, argv[0]).as_ty == TY_IO;
  int a1_sio = node_is_stringio(c, argv[1]), a1_io = repr_of(c, argv[1]).as_ty == TY_IO;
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
      buf_printf(b, "(sp_rbval_is_string(_t%d) || sp_poly_is_strbuf(_t%d))"
                    " ? sp_file_read(sp_poly_unbox_s(_t%d)) : ", ts, ts, ts);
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
      buf_printf(b, "(sp_rbval_is_string(_t%d) || sp_poly_is_strbuf(_t%d))"
                    " ? sp_file_write(sp_poly_unbox_s(_t%d), _t%d) : ", tdd, tdd, tdd, td);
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

/* IO#winsize= [rows, cols(, xpixel, ypixel)] (io/console): an Integer
   Array, the shape every caller writes (the row's guard). A handle read
   back out of a container is set by the boxed dispatch, which takes the
   receiver, then the size, then the handle (emit_call_poly_io_arms). */
int emit_op_io_set_winsize(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  Buf ab = {0};
  emit_expr(c, argv[0], &ab);
  buf_printf(b, "sp_File_set_winsize(%s, %s)", x->rtext ? x->rtext : "NULL", ab.p ? ab.p : "NULL");
  free(ab.p);
  return 1;
}
