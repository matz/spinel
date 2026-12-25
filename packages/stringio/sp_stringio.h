#ifndef SP_STRINGIO_H
#define SP_STRINGIO_H
/* StringIO -- a carried-C spin package (Path B typed object).

   The struct lives HERE, owned by the package; the generated TU sees only a
   forward declaration and holds pointers. cls_id is the first field (the
   object-header convention shared with user classes) and is stamped by the
   compiler-passed constructor argument, which lets a StringIO flow through
   poly values, arrays, and cls_id dispatch like any object. Instances are
   GC-allocated, with no finalizer: the bytes are the String handle's. */
#include "spinel/runtime.h"   /* sp_int, sp_bool, sp_gc_alloc, sp_str_* */
#include "sp_string.h"        /* sp_String, the shared handle a StringIO may hold */

/* What a StringIO and the copies #dup and #clone make share, as CRuby
   shares one rb_strio_t among them. */
typedef struct sp_StringIO_core {
  /* The String the StringIO is opened on, as its shared handle
     (sp_StringIO_new_h): the handle holds the bytes, and buf, len and cap
     of each StringIO mirror it, read again on each entry since a change to
     the String through another name moves them. */
  sp_String *str;
  int64_t pos, lineno;
  int ro;              /* no write: its String is a frozen one */
  int mode;            /* the latest open, #reopen or #string='s: the sides
                          it leaves out (SIO_NO_READ / SIO_NO_WRITE), for the
                          copies too, and SIO_APPEND */
  int lock;            /* 1 while a thread writes (sio_lock, threaded build) */
  int enc;             /* the StringIO's own encoding, set by #binmode /
                          #set_encoding: 0 none (its String's), SIO_ENC_BINARY,
                          SIO_ENC_UTF8; 3..6 the UTF-16LE/16BE/32LE/32BE
                          #set_encoding_by_bom found, read as BINARY */
  int none;            /* it holds no String, as CRuby's StringIO.new(nil) and one
                          StringIO.open's block has ended: #string and #read
                          answer nil, a write writes nothing, and its size is 0 */
} sp_StringIO_core;

typedef struct sp_StringIO_s {
  sp_int cls_id;      /* object header: runtime class id, compiler-stamped */
  char *buf;           /* the String handle's bytes; or, while `borrowed`, the
                          constructor's GC string shared read-only so #string
                          keeps identity (the first mutation copies it
                          private) */
  int64_t len, cap;    /* mirrors of the String handle, read again on each entry */
  int closed;          /* the object's own closed sides: SIO_NO_READ (1),
                          SIO_NO_WRITE (2). The ones its open mode lacks and
                          the ones #close, #close_read and #close_write close;
                          #reopen opens those its mode has. #dup copies them */
  int borrowed;
  sp_StringIO_core *sh;   /* shared with the copies #dup and #clone make */
} sp_StringIO;

sp_StringIO *sp_StringIO_new(sp_int cls_id);
sp_StringIO *sp_StringIO_dup(sp_StringIO *s);   /* #dup and #clone */
sp_StringIO *sp_StringIO_new_s(sp_int cls_id, const char *init);
sp_StringIO *sp_StringIO_new_sm(sp_int cls_id, const char *init, const char *mode);
sp_StringIO *sp_StringIO_new_si(sp_int cls_id, const char *init, sp_int flags);
sp_StringIO *sp_StringIO_new_sa(sp_int cls_id, const char *init, sp_RbVal mode);
sp_StringIO *sp_StringIO_new_saa(sp_int cls_id, const char *init, sp_RbVal mode, sp_RbVal opts);
const char *sp_StringIO_string(sp_StringIO *s);
sp_int sp_StringIO_pos(sp_StringIO *s);
sp_int sp_StringIO_set_pos(sp_StringIO *s, sp_int p);
sp_int sp_StringIO_size(sp_StringIO *s);
sp_int sp_StringIO_lineno(sp_StringIO *s);
sp_int sp_StringIO_write(sp_StringIO *s, const char *str);
void sp_StringIO_puts(sp_StringIO *s, const char *str);
void sp_StringIO_puts_empty(sp_StringIO *s);
void sp_StringIO_print(sp_StringIO *s, const char *str);
sp_int sp_StringIO_putc(sp_StringIO *s, sp_int ch);
const char *sp_StringIO_putc_s(sp_StringIO *s, const char *str);   /* answers its argument */
sp_int sp_StringIO_putc_i(sp_StringIO *s, sp_int ch);                 /* the [:int] binding: within a C int */
sp_RbVal sp_StringIO_putc_v(sp_StringIO *s, sp_RbVal v);             /* a run-time value; answers it */
const char *sp_StringIO_read(sp_StringIO *s);
const char *sp_StringIO_read_n(sp_StringIO *s, sp_int n);
/* read(length): to the end for a nil length, as read with none */
const char *sp_StringIO_read_opt(sp_StringIO *s, sp_RbVal n);
const char *sp_StringIO_gets(sp_StringIO *s);
const char *sp_StringIO_getc(sp_StringIO *s);
sp_RbVal sp_StringIO_getbyte(sp_StringIO *s);   /* nil at the end */
sp_int sp_StringIO_readbyte(sp_StringIO *s);
const char *sp_StringIO_readchar(sp_StringIO *s);
sp_int sp_StringIO_rewind(sp_StringIO *s);
sp_int sp_StringIO_seek(sp_StringIO *s, sp_int off);
sp_int sp_StringIO_tell(sp_StringIO *s);
void sp_StringIO_close_read(sp_StringIO *s);
void sp_StringIO_close_write(sp_StringIO *s);
sp_bool sp_StringIO_closed_read_p(sp_StringIO *s);
sp_bool sp_StringIO_closed_write_p(sp_StringIO *s);
sp_int sp_StringIO_set_lineno(sp_StringIO *s, sp_int n);
void sp_StringIO_ungetbytes(sp_StringIO *s, const char *d);
sp_StringIO *sp_StringIO_set_enc(sp_StringIO *s, sp_int e);
sp_int sp_StringIO_enc(sp_StringIO *s);
sp_StringIO *sp_StringIO_binmode(sp_StringIO *s);
void sp_StringIO_attach(sp_StringIO *s, sp_RbVal other);
void sp_StringIO_restart(sp_StringIO *s, const char *str, sp_int sides, sp_int trunc, sp_int append);
sp_bool sp_StringIO_eof_p(sp_StringIO *s);
sp_int sp_StringIO_truncate(sp_StringIO *s, sp_int l);
void sp_StringIO_close(sp_StringIO *s);
sp_bool sp_StringIO_closed_p(sp_StringIO *s);
sp_StringIO *sp_StringIO_flush(sp_StringIO *s);
sp_bool sp_StringIO_sync(sp_StringIO *s);
sp_bool sp_StringIO_isatty(sp_StringIO *s);
sp_int sp_StringIO_zero(sp_StringIO *s);   /* fsync/fileno/pid: always 0 */
sp_StringIO *sp_StringIO_shl(sp_StringIO *s, const char *str);   /* << returns self */
const char *sp_StringIO_gets_sep(sp_StringIO *s, const char *sep);
sp_int sp_StringIO_seek2(sp_StringIO *s, sp_int off, sp_int whence);
const char *sp_StringIO_readline(sp_StringIO *s);
sp_RbVal sp_StringIO_readlines(sp_StringIO *s);
const char *sp_StringIO_gets_a1(sp_StringIO *s, sp_RbVal a);
const char *sp_StringIO_gets_a2(sp_StringIO *s, sp_RbVal a, sp_RbVal b);
const char *sp_StringIO_gets_a3(sp_StringIO *s, sp_RbVal a, sp_RbVal b, sp_RbVal c);
const char *sp_StringIO_readline_a1(sp_StringIO *s, sp_RbVal a);
const char *sp_StringIO_readline_a2(sp_StringIO *s, sp_RbVal a, sp_RbVal b);
const char *sp_StringIO_readline_a3(sp_StringIO *s, sp_RbVal a, sp_RbVal b, sp_RbVal c);
sp_RbVal sp_StringIO_readlines_a1(sp_StringIO *s, sp_RbVal a);
sp_RbVal sp_StringIO_readlines_a2(sp_StringIO *s, sp_RbVal a, sp_RbVal b);
sp_RbVal sp_StringIO_readlines_a3(sp_StringIO *s, sp_RbVal a, sp_RbVal b, sp_RbVal c);
void sp_StringIO_print_v1(sp_StringIO *s, sp_RbVal a);
void sp_StringIO_print_v2(sp_StringIO *s, sp_RbVal a, sp_RbVal b);
void sp_StringIO_print_v3(sp_StringIO *s, sp_RbVal a, sp_RbVal b, sp_RbVal c2);
void sp_StringIO_puts_v1(sp_StringIO *s, sp_RbVal a);
void sp_StringIO_puts_v2(sp_StringIO *s, sp_RbVal a, sp_RbVal b);
void sp_StringIO_puts_v3(sp_StringIO *s, sp_RbVal a, sp_RbVal b, sp_RbVal c2);
void sp_StringIO_print_va(sp_StringIO *s, sp_int n, sp_RbVal *v);
void sp_StringIO_initialize_va(sp_StringIO *s, sp_int n, sp_RbVal *v);
void sp_StringIO_puts_va(sp_StringIO *s, sp_int n, sp_RbVal *v);
sp_int sp_StringIO_write_va(sp_StringIO *s, sp_int n, sp_RbVal *v);
const char *sp_StringIO_read_va(sp_StringIO *s, sp_int n, sp_RbVal *v);
void sp_StringIO_scan_gc(void *p);          /* GC scan: what a subclass's scan marks first */
/* a subclass's `super(...)` in initialize: the constructors' in-place twins */
void sp_StringIO_init(sp_StringIO *s, sp_int cls_id);
void sp_StringIO_init_s(sp_StringIO *s, sp_int cls_id, const char *init);
void sp_StringIO_init_sm(sp_StringIO *s, sp_int cls_id, const char *init, const char *mode);
void sp_StringIO_init_si(sp_StringIO *s, sp_int cls_id, const char *init, sp_int flags);
void sp_StringIO_init_sa(sp_StringIO *s, sp_int cls_id, const char *init, sp_RbVal mode);
void sp_StringIO_init_saa(sp_StringIO *s, sp_int cls_id, const char *init, sp_RbVal mode, sp_RbVal opts);
/* The handle forms over the String as its shared handle (the binding's
   `native_share`): opened on it, with a mode, or on a String of its own;
   and #string answering that handle itself */
sp_StringIO *sp_StringIO_new_h(sp_int cls_id, sp_String *str);
sp_StringIO *sp_StringIO_new_hm(sp_int cls_id, sp_String *str, const char *mode);
sp_StringIO *sp_StringIO_new_hn(sp_int cls_id);
void sp_StringIO_init_h(sp_StringIO *s, sp_int cls_id, sp_String *str);
void sp_StringIO_init_hm(sp_StringIO *s, sp_int cls_id, sp_String *str, const char *mode);
void sp_StringIO_init_hn(sp_StringIO *s, sp_int cls_id);
sp_String *sp_StringIO_string_h(sp_StringIO *s);
const char *sp_StringIO_set_string(sp_StringIO *s, const char *str);
sp_String *sp_StringIO_set_string_h(sp_StringIO *s, sp_String *str);
#endif /* SP_STRINGIO_H */
