/* sp_stringio.c -- StringIO methods, a carried-C spin package (Path B), linked
   on demand when `require "stringio"` appears. The bytes are a String
   handle's; readers hand back GC strings via the shared allocator. Compiles
   against the stable package ABI; the struct + prototypes stay in lib's
   sp_stringio.h, the interface the compiler's StringIO dispatch emits calls to. */
#include "sp_stringio.h"      /* the StringIO struct + this unit's prototypes */
#include "sp_string.h"        /* sp_String, for a boxed shared-mutable String */
#include "sp_inspect.h"       /* sp_poly_recur_*: puts of an Array that holds itself */
#include "sp_sched.h"         /* sp_native_enter / sp_native_leave: no-ops without threads */
#include <stdlib.h>
#include <string.h>
#include <strings.h>         /* strcasecmp: a mode's encoding name */
#include <fcntl.h>          /* O_WRONLY / O_RDWR / O_TRUNC / O_APPEND: IO::* mode flags */
#ifdef SP_THREADS
#include <sched.h>
#endif

const char *sp_poly_class_name(sp_RbVal v);   /* the runtime's: a boxed object's class name */
static SP_NORETURN void sio_raise_frozen(sp_StringIO *s) {
  const char *cn = sp_poly_class_name(sp_box_obj(s, (int)s->cls_id));
  char msg[160];
  snprintf(msg, sizeof msg, "can't modify frozen %s: #<%s:0x%016lx>", cn, cn, (unsigned long)(uintptr_t)s);
  sp_raise_cls("FrozenError", msg);
  __builtin_unreachable();
}
/* The core of an initialized StringIO. A subclass's instance has none until
   its initialize calls super: CRuby raises IOError on its use. A frozen one
   takes no call that asks for it, a read of its position included, as
   CRuby's get_strio refuses it. */
static inline sp_StringIO_core *sio_sh(sp_StringIO *s) {
  if (sp_gc_is_frozen(s)) sio_raise_frozen(s);
  if (!s->sh) sp_raise_cls("IOError", "uninitialized stream");
  return s->sh;
}
/* the sides s does not take: its own, and those the shared mode leaves out */
static inline int sio_shut(sp_StringIO *s) { return s->closed | (sio_sh(s)->mode & 3); }
/* A StringIO over a shared handle (sio->sh->str) reads its bytes through the
   handle, whose payload moves when the String grows through another name:
   the mirror fields are read again on each entry (sio_sync), and a write is
   published back to it (sio_publish). */
static void sio_sync(sp_StringIO *sio) {
  if (sio_sh(sio)->none) { sio->buf = NULL; sio->len = sio->cap = 0; sio->borrowed = 0; return; }
  if (!sio_sh(sio)->str) return;
  sio->buf = sio_sh(sio)->str->data; sio->len = sio_sh(sio)->str->len; sio->cap = sio_sh(sio)->str->cap;
}
static void sio_publish(sp_StringIO *sio) {
  if (!sio_sh(sio)->str) return;
  sio_sh(sio)->str->len = sio->len;
  sio->buf[sio->len] = '\0';
  sp_fd_publish(sio_sh(sio)->str);
}
/* A StringIO opened on a frozen String, or handed one by #string=, takes no
   write, as CRuby's (run with frozen string literals); nor one whose String
   was frozen since, in CRuby's other words */
#define SIO_NO_READ  1
#define SIO_NO_WRITE 2
#define SIO_SIDES (SIO_NO_READ | SIO_NO_WRITE)
/* opened to append ("a", IO::APPEND): each write goes to the end, wherever
   the position is, as CRuby's strio_write; the position starts at 0 */
#define SIO_APPEND 16
/* sp_StringIO.enc */
#define SIO_ENC_BINARY 1
#define SIO_ENC_UTF8   2
static void sio_check_writable(sp_StringIO *sio) {
  if ((sio_shut(sio) & SIO_NO_WRITE) || sio_sh(sio)->ro) sp_raise_cls("IOError", "not opened for writing");
}
static void sio_check_write(sp_StringIO *sio) {
  sio_check_writable(sio);
  if (sio_sh(sio)->str ? sp_String_is_frozen(sio_sh(sio)->str) : sio->borrowed && sp_str_is_frozen_val(sio->buf))
    sp_raise_cls("IOError", "not modifiable string");
}
/* A closed StringIO, or one opened for output only, reads nothing: CRuby
   asks before it looks at the arguments */
static void sio_check_read(sp_StringIO *sio) {
  if (sio_shut(sio) & SIO_NO_READ) sp_raise_cls("IOError", "not opened for reading");
}
/* the sides a mode leaves closed: "r" takes no write, "w" and "a" no read,
   and a "+" takes both */
static int sio_mode_sides(const char *mode) {
  if (!mode || !mode[0] || strchr(mode, '+')) return 0;
  return mode[0] == 'r' ? SIO_NO_WRITE : mode[0] == 'w' || mode[0] == 'a' ? SIO_NO_READ : 0;
}
/* CRuby's rb_io_modestr_fmode: r, w or a, then b or t, + and (after w) x, up
   to an encoding part; ArgumentError for any other */
void sp_StringIO_check_mode(sp_StringIO *s, const char *mode) {
  (void)s;
  int ok = mode && (mode[0] == 'r' || mode[0] == 'w' || mode[0] == 'a'), b = 0, t = 0;
  for (const char *p = mode + 1; ok && *p && *p != ':'; p++) {
    if (*p == 'b') b = 1;
    else if (*p == 't') t = 1;
    else ok = *p == '+' || (*p == 'x' && mode[0] == 'w');
  }
  if (ok && !(b && t)) return;
  char msg[160];
  snprintf(msg, sizeof msg, "invalid access mode %s", mode ? mode : "");
  sp_raise_cls("ArgumentError", msg);
}
/* a frozen String opened for writing ("w", "a", "r+") is EACCES, as CRuby's */
static void sio_mode_check(int frozen, const char *mode) {
  if (mode) sp_StringIO_check_mode(NULL, mode);
  if (frozen && mode && (mode[0] == 'w' || mode[0] == 'a' || strchr(mode, '+')))
    sp_raise_cls("Errno::EACCES", "Permission denied");
}
/* One write at a time on a StringIO, as under CRuby's GVL: a write that
   grows the buffer reallocates it, and another thread's write into the old
   one, or its own realloc of it, corrupts the heap. The section takes no
   safepoint and raises nothing (sio_write checks first), so a worker waiting
   for it leaves the world, as for the ivar tables' lock, and a collection
   does not wait on it. */
#ifdef SP_THREADS
static int sio_trylock(sp_StringIO *sio) {
  int z = 0;
  return SP_ATOMIC_CAS(&sio_sh(sio)->lock, &z, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}
/* after a failed sio_trylock */
static void sio_lock_wait(sp_StringIO *sio) {
  int z;
  sp_native_enter();
  for (;;) {
    z = 0;
    if (SP_ATOMIC_LOAD(&sio_sh(sio)->lock, __ATOMIC_RELAXED) == 0 &&
        SP_ATOMIC_CAS(&sio_sh(sio)->lock, &z, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) break;
    sched_yield();
  }
  sp_native_leave();
}
static void sio_unlock(sp_StringIO *sio) { SP_ATOMIC_STORE(&sio_sh(sio)->lock, 0, __ATOMIC_RELEASE); }
#else
static int sio_trylock(sp_StringIO *sio) { (void)sio; return 1; }
static void sio_lock_wait(sp_StringIO *sio) { (void)sio; }
static void sio_unlock(sp_StringIO *sio) { (void)sio; }
#endif
/* under the StringIO's lock; sio_write has checked the stream takes the write */
static void sio_grow(sp_StringIO *sio, int64_t need) {SP_GC_ROOT(sio);
  if (sio_sh(sio)->str) {
    if (!sp_fd_grow(sio_sh(sio)->str, sio_sh(sio)->pos + need)) sp_oom_die();
    sio_sync(sio);
    return;
  }
  sp_StringIO_string_h(sio);
  sio_grow(sio, need);
}
/* The bytes, and for puts (line) the newline they do not end with, as one
   write: another thread's line does not fall between them, as under CRuby.
   A worker waiting for the lock lets a collection run, and the bytes may be
   a String nothing roots (or a stack buffer in sio_write_val), a literal or
   a byte on the stack, which no root takes: a write that has to wait writes
   a copy of them. */
static const char *sio_wide_enc_name(int e) {
  return e == 3 ? "UTF-16LE" : e == 4 ? "UTF-16BE" : e == 5 ? "UTF-32LE" : "UTF-32BE";
}
static int sio_has_high(const char *d, int64_t n) {
  for (int64_t i = 0; i < n; i++) if ((unsigned char)d[i] >= 0x80) return 1;
  return 0;
}
/* A US-ASCII or BINARY operand leaves a US-ASCII String's name as it is. */
static int sio_keeps_name(const char *str) { return sp_str_ascii_name(str) || sp_str_is_binary(str); }
static int64_t sio_write_enc(sp_StringIO *sio, const char *d, int64_t dl, int line, int keeps) {SP_GC_ROOT(sio);
  /* an empty write is 0 once the stream takes writes, as CRuby's strio_write
     answers before it asks for a modifiable String: no "\0" up to a position
     past the end, no move to the end in append mode */
  if (dl == 0 && !line) { sio_check_writable(sio); return 0; }
  /* (one that holds no String writes nothing, as CRuby's: 0) */
  if (sio_sh(sio)->none) { sio_check_writable(sio); return 0; }
  sio_check_write(sio);
  /* CRuby transcodes what it writes into a UTF-16/32 StringIO (one
     #set_encoding_by_bom found the mark of); spinel's Strings are UTF-8 or
     BINARY, so such a write raises rather than store the UTF-8 bytes */
  if (sio_sh(sio)->enc > SIO_ENC_UTF8 && (dl > 0 || line)) {
    char msg[96];
    snprintf(msg, sizeof msg, "StringIO#write in %s: spinel's Strings are UTF-8 or ASCII-8BIT", sio_wide_enc_name(sio_sh(sio)->enc));
    sp_raise_cls("NotImplementedError", msg);
  }
  /* a BINARY stream's write at the end of its String (CRuby's strio_write
     appends with rb_enc_str_buf_cat in the stream's encoding): bytes past
     ASCII make an ASCII-only UTF-8 String BINARY, and do not go with one
     that holds UTF-8 characters */
  int retag = 0;
  if (sio_sh(sio)->enc == SIO_ENC_BINARY && sio_sh(sio)->str && !sio_sh(sio)->str->binary && dl > 0 && sio_has_high(d, dl) &&
      ((sio_sh(sio)->mode & SIO_APPEND) || sio_sh(sio)->pos == sio_sh(sio)->str->len)) {
    if (sio_has_high(sio_sh(sio)->str->data, sio_sh(sio)->str->len))
      sp_raise_cls("Encoding::CompatibilityError", "incompatible character encodings: UTF-8 and BINARY (ASCII-8BIT)");
    retag = 1;
  }
  /* a US-ASCII String of ASCII that takes bytes above it is no longer one */
  int plain = sio_sh(sio)->str && sio_sh(sio)->str->ascii_name && !keeps && sio_has_high(d, dl) &&
              ((sio_sh(sio)->mode & SIO_APPEND) || sio_sh(sio)->pos == sio_sh(sio)->str->len) &&
              !sio_has_high(sio_sh(sio)->str->data, sio_sh(sio)->str->len);
  char *copy = NULL;
  if (!sio_trylock(sio)) {
    if (dl > 0) {
      copy = (char *)malloc((size_t)dl);
      if (!copy) sp_oom_die();
      memcpy(copy, d, (size_t)dl);
      d = copy;
    }
    sio_lock_wait(sio);
  }
  sio_sync(sio);
  if (sio_sh(sio)->mode & SIO_APPEND) sio_sh(sio)->pos = sio->len;
  int add_nl = line && (dl == 0 || d[dl - 1] != '\n');
  int64_t total = dl + add_nl;
  /* A to_s result can be the stream's own String. Growth can move it,
     and writes can overlap it even when its capacity is sufficient. */
  uintptr_t offset = (uintptr_t)d - (uintptr_t)sio->buf;
  sp_bool aliases = dl > 0 && !copy && offset < (uintptr_t)sio->len;
  sio_grow(sio, total);
  if (aliases) d = sio->buf + offset;
  if (sio_sh(sio)->pos > sio->len) memset(sio->buf + sio->len, 0, (size_t)(sio_sh(sio)->pos - sio->len));
  if (dl > 0) memmove(sio->buf + sio_sh(sio)->pos, d, (size_t)dl);
  if (add_nl) sio->buf[sio_sh(sio)->pos + dl] = '\n';
  sio_sh(sio)->pos += total;
  if (sio_sh(sio)->pos > sio->len) sio->len = sio_sh(sio)->pos;
  sio->buf[sio->len] = '\0';
  if (retag) sio_sh(sio)->str->binary = 1;
  if (plain) sio_sh(sio)->str->ascii_name = 0;
  sio_publish(sio);
  sio_unlock(sio);
  free(copy);
  return total;
}
static int64_t sio_write_ln(sp_StringIO *sio, const char *d, int64_t dl, int line) { return sio_write_enc(sio, d, dl, line, 0); }
static int64_t sio_write(sp_StringIO *sio, const char *d, int64_t dl) { return sio_write_ln(sio, d, dl, 0); }
/* ...the bytes of the String str, in its encoding */
static int64_t sio_write_str(sp_StringIO *sio, const char *str, int64_t dl, int line) { return sio_write_enc(sio, str, dl, line, sio_keeps_name(str)); }

/* the bytes of a shared handle (sio_sh(s)->str) are the handle's: it keeps them
   alive and frees them */
void sp_StringIO_scan_gc(void *p) { sp_StringIO *s = (sp_StringIO *)p; if (s->borrowed && s->buf) sp_mark_string(s->buf); if (s->sh) sp_gc_mark((void *)s->sh); }
static void sio_core_scan(void *p) { sp_StringIO_core *h = (sp_StringIO_core *)p; if (h->str) sp_gc_mark((void *)h->str); }
static sp_StringIO_core *sio_core_new(void) { return (sp_StringIO_core *)sp_gc_alloc(sizeof(sp_StringIO_core), NULL, sio_core_scan); }
sp_StringIO *sp_StringIO_new(sp_int cls_id) {
  return sp_StringIO_new_hn(cls_id);
}
sp_StringIO *sp_StringIO_new_s(sp_int cls_id, const char *init) {
  SP_GC_ROOT_STR(init);
  return sp_StringIO_new_h(cls_id, sp_String_new_shared(init));
}
sp_StringIO *sp_StringIO_new_sm(sp_int cls_id, const char *init, const char *mode) {
  SP_GC_ROOT_STR(init);
  SP_GC_ROOT_STR(mode);
  return sp_StringIO_new_hm(cls_id, sp_String_new_shared(init), mode);
}
/* StringIO.new(string, IO::* flags), CRuby's strio_init with an Integer
   mode: the access mode's sides, IO::TRUNC and IO::APPEND, set up as
   #reopen's (sp_StringIO_restart, below); a mode known only at run time
   (`_sa`) is a String, flags or nil. */
static void sio_open_flags(sp_StringIO *s, const char *init, sp_int m) {
  int acc = (int)(m & O_ACCMODE);
  int sides = acc == O_WRONLY ? SIO_NO_READ : acc == O_RDWR ? 0 : SIO_NO_WRITE;
  sp_StringIO_restart(s, init, sides, (m & O_TRUNC) != 0, (m & O_APPEND) != 0);
}
sp_StringIO *sp_StringIO_new_si(sp_int cls_id, const char *init, sp_int flags) {
  SP_GC_ROOT_STR(init);
  sp_StringIO *s = sp_StringIO_new(cls_id);
  SP_GC_ROOT(s);
  sio_open_flags(s, init, flags);
  return s;
}
static const char *sio_src_name(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return "nil";
  if (v.tag == SP_TAG_BOOL) return v.v.b ? "true" : "false";
  return sp_poly_class_name(v);
}
static SP_NORETURN void sio_type_error(sp_RbVal v, const char *into) {
  char msg[160];
  snprintf(msg, sizeof msg, "no implicit conversion of %s into %s", sio_src_name(v), into);
  sp_raise_cls("TypeError", msg);
}
static SP_NORETURN void sio_mode_type_error(sp_RbVal mode) {
  sio_type_error(mode, "String");
}
static int sio_is_hash(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && strcmp(sio_src_name(v), "Hash") == 0;
}
/* The mode StringIO.new opens with, from its positional mode and its keyword
   options, as CRuby's strio_init reads them (rb_io_extract_modeenc): kind 0
   the String's own default, 1 the access letters in m, 2 the IO::* flags in
   fl; bin, BINARY after. Keyword mode: (a String's access letters, or
   flags) and flags: (added) give the mode where no positional one does;
   with one, mode: is CRuby's "mode specified twice" and binmode: true opens
   it BINARY. A keyword mode's encoding part and 'b', and the other keys
   (encoding:, external_encoding:, textmode:), leave the StringIO as CRuby's
   does: UTF-8. */
typedef struct { int kind; char m[64]; sp_int fl; int bin; } SioMode;
static sp_int sio_letters_flags(const char *m) {
  int plus = strchr(m, '+') != NULL;
  switch (m[0]) {
  case 'w': return (plus ? O_RDWR : O_WRONLY) | O_CREAT | O_TRUNC;
  case 'a': return (plus ? O_RDWR : O_WRONLY) | O_CREAT | O_APPEND;
  default:  return plus ? O_RDWR : O_RDONLY;
  }
}
sp_RbVal sp_poly_hash_probe(sp_RbVal h, sp_RbVal k, sp_bool *found);   /* the runtime's */
static sp_RbVal sio_kw(sp_RbVal kw, const char *key) {
  sp_bool found = FALSE;
  /* (the interner the program installs where it has boxed values, as a keyword Hash is) */
  sp_RbVal v = sp_sym_intern_n_fn ? sp_poly_hash_probe(kw, sp_box_sym(sp_sym_intern_n_fn(key, strlen(key))), &found)
                                  : sp_box_nil();
  return found ? v : sp_box_nil();
}
static int sio_kw_true(sp_RbVal v) { return v.tag != SP_TAG_NIL && !(v.tag == SP_TAG_BOOL && !v.v.b); }
/* The options that say again, or against, what the mode string said: CRuby's
   extract_binmode, then an encoding given in both places */
static void sio_check_options(sp_RbVal kw, const char *mode) {
  sp_RbVal kt = sio_kw(kw, "textmode"), kb = sio_kw(kw, "binmode");
  const char *colon = mode ? strchr(mode, ':') : NULL;
  size_t n = !mode ? 0 : colon ? (size_t)(colon - mode) : strlen(mode);
  int bin = n && memchr(mode, 'b', n), text = n && memchr(mode, 't', n);
  const char *both = "both textmode and binmode specified";
  if (kt.tag != SP_TAG_NIL) {
    if (text) sp_raise_cls("ArgumentError", "textmode specified twice");
    if (bin) sp_raise_cls("ArgumentError", both);
    text = sio_kw_true(kt);
  }
  if (kb.tag != SP_TAG_NIL) {
    if (bin) sp_raise_cls("ArgumentError", "binmode specified twice");
    if (text) sp_raise_cls("ArgumentError", both);
  }
  if (colon && (sio_kw(kw, "encoding").tag != SP_TAG_NIL || sio_kw(kw, "external_encoding").tag != SP_TAG_NIL ||
                sio_kw(kw, "internal_encoding").tag != SP_TAG_NIL))
    sp_raise_cls("ArgumentError", "encoding specified twice");
}
static SioMode sio_mode_of(sp_RbVal pos, sp_RbVal kw) {
  SioMode r; memset(&r, 0, sizeof r);
  sp_RbVal km = sio_kw(kw, "mode"), kf = sio_kw(kw, "flags"), kb = sio_kw(kw, "binmode");
  if (kf.tag != SP_TAG_NIL && kf.tag != SP_TAG_INT) sio_type_error(kf, "Integer");
  if (pos.tag != SP_TAG_NIL) {
    if (km.tag != SP_TAG_NIL) sp_raise_cls("ArgumentError", "mode specified twice");
    if (sp_rbval_is_string(pos)) {
      r.kind = 1;
      sp_StringIO_check_mode(NULL, sp_rbval_string_bytes(pos));
      snprintf(r.m, sizeof r.m, "%s", sp_rbval_string_bytes(pos));
    }
    else if (pos.tag == SP_TAG_INT) r.kind = 2, r.fl = pos.v.i;
    else sio_mode_type_error(pos);
    sio_check_options(kw, r.kind == 1 ? sp_rbval_string_bytes(pos) : NULL);
    r.bin = sio_kw_true(kb);
  }
  else if (sp_rbval_is_string(km)) {
    /* (the access letters alone: r, w or a, and a +) */
    const char *m = sp_rbval_string_bytes(km);
    sp_StringIO_check_mode(NULL, m);
    sio_check_options(kw, m);
    size_t o = 0;
    for (const char *p = m; *p && *p != ':' && o + 1 < sizeof r.m; p++)
      if (*p != 'b' && *p != 't') r.m[o++] = *p;
    r.m[o] = 0;
    r.kind = 1;
  }
  else if (km.tag == SP_TAG_INT) r.kind = 2, r.fl = km.v.i;
  else if (km.tag != SP_TAG_NIL) sio_mode_type_error(km);
  if (pos.tag == SP_TAG_NIL && r.kind != 1) sio_check_options(kw, NULL);
  if (kf.tag == SP_TAG_INT) {
    if (r.kind == 1) r.fl = sio_letters_flags(r.m), r.bin |= strchr(r.m, 'b') != NULL;
    r.fl |= kf.v.i;
    r.kind = 2;
  }
  /* (binmode with letters: the 'b' of the letters, ahead of an encoding part) */
  if (r.bin && r.kind == 1 && !strchr(r.m, 'b')) {
    char *colon = strchr(r.m, ':');
    size_t at = colon ? (size_t)(colon - r.m) : strlen(r.m);
    if (strlen(r.m) + 1 < sizeof r.m) {
      memmove(r.m + at + 1, r.m + at, strlen(r.m) - at + 1);
      r.m[at] = 'b';
    }
    r.bin = 0;
  }
  return r;
}
/* (binmode: true reads BINARY, as a binary mode's letters do: the String keeps its tag) */
static sp_StringIO *sio_new_mode(sp_int cls_id, const char *init, SioMode m) {
  sp_StringIO *s = m.kind == 1 ? sp_StringIO_new_sm(cls_id, init, m.m)
                 : m.kind == 2 ? sp_StringIO_new_si(cls_id, init, m.fl) : sp_StringIO_new_s(cls_id, init);
  if (m.bin) sio_sh(s)->enc = SIO_ENC_BINARY;
  return s;
}
static void sio_init_mode(sp_StringIO *s, sp_int cls_id, const char *init, SioMode m) {
  if (m.kind == 1) sp_StringIO_init_sm(s, cls_id, init, m.m);
  else if (m.kind == 2) sp_StringIO_init_si(s, cls_id, init, m.fl);
  else sp_StringIO_init_s(s, cls_id, init);
  if (m.bin) sio_sh(s)->enc = SIO_ENC_BINARY;
}
sp_StringIO *sp_StringIO_new_sa(sp_int cls_id, const char *init, sp_RbVal mode) {
  SP_GC_ROOT_STR(init);
  SP_GC_ROOT_RBVAL(mode);
  if (sp_rbval_is_string(mode)) return sp_StringIO_new_sm(cls_id, init, sp_rbval_string_bytes(mode));
  if (mode.tag == SP_TAG_INT) return sp_StringIO_new_si(cls_id, init, mode.v.i);
  if (mode.tag == SP_TAG_NIL) return sp_StringIO_new_s(cls_id, init);
  /* new(string, mode: "r", ...): the keyword options alone */
  if (sio_is_hash(mode)) return sio_new_mode(cls_id, init, sio_mode_of(sp_box_nil(), mode));
  sio_mode_type_error(mode);
  return NULL;
}
/* new(string, mode, **options) */
sp_StringIO *sp_StringIO_new_saa(sp_int cls_id, const char *init, sp_RbVal mode, sp_RbVal opts) {
  SP_GC_ROOT_STR(init);
  SP_GC_ROOT_RBVAL(mode);
  SP_GC_ROOT_RBVAL(opts);
  if (!sio_is_hash(opts)) sp_raise_cls("ArgumentError", "wrong number of arguments (given 3, expected 0..2)");
  return sio_new_mode(cls_id, init, sio_mode_of(mode, opts));
}
/* The in-place twins of the constructors (`_new` -> `_init`), for a
   subclass of StringIO (`class Buffer < StringIO`), whose instance the
   program allocates with its own instance variables after the StringIO:
   its initialize's `super(...)` sets the StringIO part up here. A second
   initialize starts over. The
   object may be old by then, so the barrier records what it now holds. */
static void sio_init_clear(sp_StringIO *s, sp_int cls_id) {
  sp_StringIO_core *sh = s->sh;
  memset(s, 0, sizeof *s);
  s->cls_id = cls_id;
  if (sh) {
    s->sh = sh;
    memset(sh, 0, sizeof *sh);
  }
  else {
    s->sh = sio_core_new();
    sp_gc_wb(s);
  }
}
void sp_StringIO_init(sp_StringIO *s, sp_int cls_id) {
  sp_StringIO_init_hn(s, cls_id);
}
void sp_StringIO_init_s(sp_StringIO *s, sp_int cls_id, const char *init) {
  SP_GC_ROOT(s);
  SP_GC_ROOT_STR(init);
  sp_StringIO_init_h(s, cls_id, sp_String_new_shared(init));
}
void sp_StringIO_init_sm(sp_StringIO *s, sp_int cls_id, const char *init, const char *mode) {
  SP_GC_ROOT(s);
  SP_GC_ROOT_STR(init);
  SP_GC_ROOT_STR(mode);
  sp_StringIO_init_hm(s, cls_id, sp_String_new_shared(init), mode);
}
void sp_StringIO_init_si(sp_StringIO *s, sp_int cls_id, const char *init, sp_int flags) {
  SP_GC_ROOT(s);
  SP_GC_ROOT_STR(init);
  sp_StringIO_init(s, cls_id);
  sio_open_flags(s, init, flags);
}
void sp_StringIO_init_sa(sp_StringIO *s, sp_int cls_id, const char *init, sp_RbVal mode) {
  SP_GC_ROOT(s);
  SP_GC_ROOT_STR(init);
  SP_GC_ROOT_RBVAL(mode);
  if (sp_rbval_is_string(mode)) sp_StringIO_init_sm(s, cls_id, init, sp_rbval_string_bytes(mode));
  else if (mode.tag == SP_TAG_INT) sp_StringIO_init_si(s, cls_id, init, mode.v.i);
  else if (mode.tag == SP_TAG_NIL) sp_StringIO_init_s(s, cls_id, init);
  else if (sio_is_hash(mode)) sio_init_mode(s, cls_id, init, sio_mode_of(sp_box_nil(), mode));
  else sio_mode_type_error(mode);
}
void sp_StringIO_init_saa(sp_StringIO *s, sp_int cls_id, const char *init, sp_RbVal mode, sp_RbVal opts) {
  SP_GC_ROOT(s);
  SP_GC_ROOT_STR(init);
  SP_GC_ROOT_RBVAL(mode);
  SP_GC_ROOT_RBVAL(opts);
  if (!sio_is_hash(opts)) sp_raise_cls("ArgumentError", "wrong number of arguments (given 3, expected 0..2)");
  sio_init_mode(s, cls_id, init, sio_mode_of(mode, opts));
}
const char *sp_StringIO_string(sp_StringIO *s) {
  SP_GC_ROOT(s);
  if (sio_sh(s)->none) return NULL;
  if (sio_sh(s)->str) return sp_String_cstr(sio_sh(s)->str);
  if (!s->buf) return sp_str_empty;
  if (s->borrowed) return s->buf;
  return sp_str_from_bytes(s->buf, (size_t)s->len);
}
sp_int sp_StringIO_pos(sp_StringIO *s) { return sio_sh(s)->pos; }
sp_int sp_StringIO_size(sp_StringIO *s) { sio_sync(s); return s->len; }
/* Binary-safe: a Ruby String may carry an embedded NUL (`[0].pack("C")`),
   so the operand is measured with its recorded length, not strlen. */
/* A class with a write of the program's (a subclass's own, or one a reopened
   StringIO defines): CRuby's StringIO#puts, #print and #<< hand each line,
   or each argument, to the object's write (rb_io_puts, rb_io_print,
   rb_io_addstr) and never write the bytes past it. The compiler answers
   which classes have one (sp_native_write_through) and calls their write
   (sp_user_write_hook); a write that cannot take the value raises, as
   Kernel#puts's does (the compiler keeps such a write off this path). */
extern sp_bool (*sp_native_write_through)(sp_int cls_id);
extern sp_bool (*sp_user_write_hook)(sp_RbVal recv, int argc, sp_RbVal *argv);
SP_NORETURN SP_COLD void sp_raise_poly_nomethod(const char *m, sp_RbVal v);
void sp_poly_puts_to(sp_RbVal recv, sp_RbVal v);
static int64_t sio_write_val(sp_StringIO *s, sp_RbVal v, int is_puts);
static inline int sio_through(sp_StringIO *s) {
  return SP_UNLIKELY(sp_native_write_through != NULL) && sp_user_write_hook && sp_native_write_through(s->cls_id);
}
/* one value handed to the object's write, as print hands it; a write that
   declines the value raises, as puts's does (sp_poly_write_through), m
   names the method that wrote */
static void sio_thru_write(sp_StringIO *s, sp_RbVal v, const char *m) {SP_GC_ROOT(s); SP_GC_ROOT_RBVAL(v);
  sp_RbVal recv = sp_box_obj(s, (int)s->cls_id);
  if (!sp_user_write_hook(recv, 1, &v)) sp_raise_poly_nomethod(m, recv);
}
/* one argument of puts: its lines, each with its newline, through write */
static void sio_thru_puts(sp_StringIO *s, sp_RbVal v) {SP_GC_ROOT(s); SP_GC_ROOT_RBVAL(v);
  sp_poly_puts_to(sp_box_obj(s, (int)s->cls_id), v);
}
static void sio_thru_vals(sp_StringIO *s, sp_int n, sp_RbVal *v, int is_puts) {SP_GC_ROOT(s);
  SP_GC_SAVE();
  for (sp_int i = 0; i < n; i++) _sp_gc_root_push((void **)((uintptr_t)&v[i] | (uintptr_t)1));
  for (sp_int i = 0; i < n; i++) { if (is_puts) sio_thru_puts(s, v[i]); else sio_thru_write(s, v[i], "print"); }
}
static void sio_thru_ors(sp_StringIO *s) {SP_GC_ROOT(s); if (sp_ors) sio_thru_write(s, sp_box_str_new(sp_ors), "print"); }
sp_int sp_StringIO_write(sp_StringIO *s, const char *str) { return sio_write_str(s, str, (int64_t)sp_str_byte_len(str), 0); }
void sp_StringIO_puts(sp_StringIO *s, const char *str) {SP_GC_ROOT(s); if (sio_through(s)) { sio_thru_puts(s, sp_box_str_new(str)); return; } sio_write_str(s, str, (int64_t)sp_str_byte_len(str), 1); }
void sp_StringIO_puts_empty(sp_StringIO *s) {SP_GC_ROOT(s); if (sio_through(s)) { sio_thru_write(s, sp_box_str_new(SPL("\n")), "puts"); return; } sio_write(s, "\n", 1); }
/* what #print writes last: `$\`, when the program assigned one */
static void sio_print_ors(sp_StringIO *s) { if (sp_ors) sio_write(s, sp_ors, (int64_t)sp_str_byte_len(sp_ors)); }
void sp_StringIO_print(sp_StringIO *s, const char *str) {SP_GC_ROOT(s); if (sio_through(s)) { sio_thru_write(s, sp_box_str_new(str), "print"); sio_thru_ors(s); return; } sio_write_str(s, str, (int64_t)sp_str_byte_len(str), 0); sio_print_ors(s); }
sp_int sp_StringIO_putc(sp_StringIO *s, sp_int ch) { char c = (char)(ch & 0xFF); sio_write_enc(s, &c, 1, 0, 1); return ch; }
/* Is the buffer binary: the shared handle's own mark, or a borrowed
   String's header */
static int sio_is_binary(sp_StringIO *s) {
  if (sio_sh(s)->enc) return sio_sh(s)->enc != SIO_ENC_UTF8;   /* BINARY, or a UTF-16/32 byte order mark's */
  return sio_sh(s)->str ? (int)sio_sh(s)->str->binary : s->borrowed && sp_str_is_binary(s->buf);
}
/* A new String of n bytes from p, BINARY when bin (CRuby: read with a
   length answers ASCII-8BIT, read and gets the buffer's own encoding, #11344) */
static char *sio_take(const char *p, int64_t n, int bin) {
  char *r = sp_str_alloc_raw(n + 1); if (n > 0) memcpy(r, p, (size_t)n); r[n] = '\0'; sp_str_set_len(r, (size_t)n);
  if (bin) sp_str_mark_binary(r);
  return r;
}
/* The stream has already passed its readability check. Conversion can
   change the backing String or the position before this operation runs. */
static const char *sio_read_chunk(sp_StringIO *s, sp_int count, int rest, sp_String *out) {
  sio_sync(s);
  /* (no String: nil, as CRuby's, but for a read of no bytes) */
  if (sio_sh(s)->none && !out) return !rest && count == 0 ? sio_take("", 0, 1) : NULL;
  int64_t available = sio_sh(s)->pos < s->len ? s->len - sio_sh(s)->pos : 0;
  int64_t length = rest || count > available ? available : count;
  int binary = rest ? sio_is_binary(s) : 1;
  if (!out) {
    if (!rest && count > 0 && !available) return NULL;
    const char *result = sio_take(length ? s->buf + sio_sh(s)->pos : "", length, binary);
    sio_sh(s)->pos += length;
    return result;
  }

  /* The length conversion could have frozen the destination. Resize it
     before copying. If it is the backing object, the new terminator is
     visible to the current read. */
  if (sp_String_is_immutable(out)) sp_raise_frozen_str(out->data);
  if (!sp_fd_grow(out, length)) sp_oom_die();
  const char *source = sio_sh(s)->str == out ? out->data : s->buf;
  out->len = length;
  out->data[length] = '\0';
  if (length) memmove(out->data, source + sio_sh(s)->pos, (size_t)length);
  if (rest) sp_String_force_encoding(out, binary);
  sp_fd_publish(out);
  sio_sync(s);
  sio_sh(s)->pos += length;
  if (!rest && !available) return count ? NULL : sio_take("", 0, 1);
  return sp_String_cstr(out);
}
const char *sp_StringIO_read(sp_StringIO *s) {
  SP_GC_ROOT(s);
  sio_check_read(s);
  return sio_read_chunk(s, 0, 1, NULL);
}
const char *sp_StringIO_read_n(sp_StringIO *s, sp_int n) {
  SP_GC_ROOT(s);
  sio_check_read(s);
  if (n < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)n));
  return sio_read_chunk(s, n, 0, NULL);
}
static const char *sio_getline(sp_StringIO *s, const char *sep, sp_int limit, sp_bool chomp);
/* gets with no separator: $/'s, once a program assigns it (sp_rs_default) */
const char *sp_StringIO_gets(sp_StringIO *s) {SP_GC_ROOT(s); sio_check_read(s); if (sp_rs_set) return sio_getline(s, sp_rs, -1, 0); sio_sync(s); if (sio_sh(s)->pos >= s->len) return NULL; const char *st = s->buf + sio_sh(s)->pos; const char *nl = memchr(st, '\n', s->len - sio_sh(s)->pos); int64_t ll = nl ? (nl - st) + 1 : s->len - sio_sh(s)->pos; char *r = sio_take(st, ll, sio_is_binary(s)); sio_sh(s)->pos += ll; sio_sh(s)->lineno++; return r; }
/* The byte length of the character at p, n bytes available: a whole UTF-8
   sequence, or one byte where the sequence is malformed or cut short (CRuby
   hands those out a byte at a time). A binary buffer is bytes only. */
static int64_t sio_char_len(const char *p, int64_t n, int binary) {
  unsigned char c = (unsigned char)p[0];
  int64_t cl = binary ? 1 : c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 1;
  if (cl > n) return 1;
  for (int64_t i = 1; i < cl; i++)
    if (((unsigned char)p[i] & 0xC0) != 0x80) return 1;
  /* an overlong form, a surrogate or a code point past U+10FFFF */
  if (cl >= 3) {
    unsigned char c2 = (unsigned char)p[1];
    if ((c == 0xE0 && c2 < 0xA0) || (c == 0xED && c2 > 0x9F) ||
        (c == 0xF0 && c2 < 0x90) || (c == 0xF4 && c2 > 0x8F)) return 1;
  }
  return cl;
}
const char *sp_StringIO_getc(sp_StringIO *s) {SP_GC_ROOT(s); sio_check_read(s); sio_sync(s); if (sio_sh(s)->pos >= s->len) return NULL;
  /* a binary String is read a byte at a time: the shared handle's own
     mark, or a borrowed String's header */
  int binary = sio_is_binary(s);
  int64_t cl = sio_char_len(s->buf + sio_sh(s)->pos, s->len - sio_sh(s)->pos, binary);
  char *gc = sio_take(s->buf + sio_sh(s)->pos, cl, binary);
  sio_sh(s)->pos += cl;
  return gc;
}
sp_RbVal sp_StringIO_getbyte(sp_StringIO *s) { sio_check_read(s); sio_sync(s); if (sio_sh(s)->pos >= s->len) return sp_box_nil(); return sp_box_int((int64_t)(unsigned char)s->buf[sio_sh(s)->pos++]); }
/* readbyte and readchar: getbyte and getc that raise EOFError at the end */
sp_int sp_StringIO_readbyte(sp_StringIO *s) { sio_check_read(s); sio_sync(s); if (sio_sh(s)->pos >= s->len) sp_raise_cls("EOFError", "end of file reached"); return (int64_t)(unsigned char)s->buf[sio_sh(s)->pos++]; }
const char *sp_StringIO_readchar(sp_StringIO *s) {SP_GC_ROOT(s); const char *r = sp_StringIO_getc(s); if (!r) sp_raise_cls("EOFError", "end of file reached"); return r; }
sp_int sp_StringIO_rewind(sp_StringIO *s) { sio_sh(s)->pos = 0; sio_sh(s)->lineno = 0; return 0; }
/* seek(offset): from the start, as seek(offset, IO::SEEK_SET); a negative
   offset is CRuby's Errno::EINVAL */
sp_int sp_StringIO_seek2(sp_StringIO *s, sp_int off, sp_int whence);
sp_int sp_StringIO_seek(sp_StringIO *s, sp_int off) { return sp_StringIO_seek2(s, off, 0); }
sp_int sp_StringIO_tell(sp_StringIO *s) { return sio_sh(s)->pos; }
/* pos= moves to any offset at or past 0 (past the end reads nothing); a
   negative one is CRuby's Errno::EINVAL */
sp_int sp_StringIO_set_pos(sp_StringIO *s, sp_int p) { if (p < 0) sp_raise_cls("Errno::EINVAL", "Invalid argument"); sio_sh(s)->pos = p; return p; }
sp_bool sp_StringIO_eof_p(sp_StringIO *s) { sio_check_read(s); sio_sync(s); return sio_sh(s)->pos >= s->len; }
/* truncate(n): cut to n, or extend with NUL bytes to n, as CRuby's does
   (File#truncate's shape); a negative n is CRuby's Errno::EINVAL */
sp_int sp_StringIO_truncate(sp_StringIO *s, sp_int l) {
  SP_GC_ROOT(s);
  if (l < 0) sp_raise_cls("Errno::EINVAL", "Invalid argument - negative length");
  sio_check_write(s);
  if (sio_sh(s)->none) return 0;
  if (!sio_trylock(s)) sio_lock_wait(s);
  sio_sync(s);
  if (l < s->len) { s->len = l; s->buf[l] = '\0'; sio_publish(s); }
  else if (l > s->len) {
    int64_t pos = sio_sh(s)->pos;
    sio_sh(s)->pos = s->len;
    sio_grow(s, l - s->len);
    memset(s->buf + s->len, 0, (size_t)(l - s->len));
    s->len = l; s->buf[l] = '\0';
    sio_sh(s)->pos = pos;
    sio_publish(s);
  }
  sio_unlock(s);
  return 0;
}
void sp_StringIO_close(sp_StringIO *s) { (void)sio_sh(s); s->closed |= SIO_SIDES; }
sp_bool sp_StringIO_closed_p(sp_StringIO *s) { (void)sio_sh(s); return (s->closed & SIO_SIDES) == SIO_SIDES; }
/* #close_read / #close_write: CRuby's strio_close_read / _write -- an
   IOError for a side the open mode never had, nil otherwise (again too) */
void sp_StringIO_close_read(sp_StringIO *s) { (void)sio_sh(s);
  if (sio_sh(s)->mode & SIO_NO_READ) sp_raise_cls("IOError", "closing non-duplex IO for reading");
  s->closed |= SIO_NO_READ;
}
void sp_StringIO_close_write(sp_StringIO *s) { (void)sio_sh(s);
  if ((sio_sh(s)->mode & SIO_NO_WRITE) || sio_sh(s)->ro) sp_raise_cls("IOError", "closing non-duplex IO for writing");
  s->closed |= SIO_NO_WRITE;
}
sp_bool sp_StringIO_closed_read_p(sp_StringIO *s) { return (sio_shut(s) & SIO_NO_READ) != 0; }
sp_bool sp_StringIO_closed_write_p(sp_StringIO *s) { return sio_sh(s)->ro || (sio_shut(s) & SIO_NO_WRITE) != 0; }
sp_int sp_StringIO_set_lineno(sp_StringIO *s, sp_int n) { sio_sh(s)->lineno = n; return n; }
sp_StringIO *sp_StringIO_flush(sp_StringIO *s) { (void)sio_sh(s); return s; }
sp_bool sp_StringIO_sync(sp_StringIO *s) { (void)sio_sh(s); return 1; }
sp_bool sp_StringIO_isatty(sp_StringIO *s) { (void)sio_sh(s); return 0; }

/* Normalized helpers so the binding stays a plain method->symbol map:
   putc with a string arg writes its first byte; lineno is a field read;
   fsync/fileno/pid are always 0 on an in-memory stream. */
/* putc(String) writes the string's first character, all of its bytes; a
   String-or-nil argument that is nil takes CRuby's path for a non-String,
   the Integer conversion, as the [:int] binding's nil does -- after the
   stream's own write check, which CRuby's putc makes first */
const char *sp_StringIO_putc_s(sp_StringIO *s, const char *str) {SP_GC_ROOT(s);SP_GC_ROOT_STR(str);
  if (!str) { sio_check_write(s); sp_raise_nil_to_int(0); }
  int64_t l = (int64_t)sp_str_byte_len(str);
  if (l > 0) sio_write_str(s, str, sio_char_len(str, l, sp_str_is_binary(str)), 0);
  else sio_check_write(s);   /* putc("") writes nothing, but asks first */
  return str; }
sp_int sp_StringIO_lineno(sp_StringIO *s) { return sio_sh(s)->lineno; }
sp_int sp_StringIO_zero(sp_StringIO *s) { (void)sio_sh(s); return 0; }

/* << writes and returns the receiver (chainable), unlike write's byte count. */
sp_StringIO *sp_StringIO_shl(sp_StringIO *s, const char *str) {SP_GC_ROOT(s); if (sio_through(s)) { sio_thru_write(s, sp_box_str_new(str), "<<"); return s; } sio_write_str(s, str, (int64_t)sp_str_byte_len(str), 0); return s; }

/* One line from the stream, read as CRuby's strio_getline reads it. `sep` NULL
   is nil (read to the end); "" is paragraph mode; a `limit` above zero ends
   the line at that many bytes, rounded up to the end of the character it
   falls in. `chomp` takes the separator off the end. nil at EOF. */
static const char *sio_getline(sp_StringIO *s, const char *sep, sp_int limit, sp_bool chomp) {SP_GC_ROOT(s);SP_GC_ROOT_STR(sep);
  sio_sync(s);
  if (sio_sh(s)->pos >= s->len) return NULL;
  int binary = sio_is_binary(s);
  const char *st = s->buf + sio_sh(s)->pos, *e = s->buf + s->len, *p;
  int64_t w = 0;
  if (limit > 0 && (size_t)limit < (size_t)(e - st)) {
    const char *le = st + limit;
    if (!binary && ((unsigned char)*le & 0xC0) == 0x80) {
      const char *b = le;
      while (b > st && le - b < 3 && ((unsigned char)b[-1] & 0xC0) == 0x80) b--;
      if (b > st) {
        b--;
        int64_t cl = sio_char_len(b, e - b, 0);
        if (b + cl > le) le = b + cl;
      }
    }
    e = le;
  }
  int64_t n = sep ? (int64_t)sp_str_byte_len(sep) : 0;
  if (!sep) {
    /* nil reads up to the limit, and chomp leaves it as read */
  }
  else if (n == 0) {
    /* paragraph mode: blank lines ahead of it are skipped, and it ends after
       the run of blank lines that follows its first one, all of which it
       keeps (a "\r\n" counts as a newline there); chomp takes that run off */
    const char *pend = NULL;
    p = st;
    while (*p == '\n') { if (++p == e) return NULL; }
    st = p;
    while ((p = memchr(p, '\n', (size_t)(e - p))) != NULL && p != e) {
      p++;
      if (!((p < e && *p == '\n') || (p + 1 < e && *p == '\r' && p[1] == '\n'))) continue;
      pend = p - ((p[-2] == '\r') ? 2 : 1);
      while ((p < e && *p == '\n') || (p + 1 < e && *p == '\r' && p[1] == '\n')) p += (*p == '\r') ? 2 : 1;
      e = p;
      break;
    }
    if (chomp && pend) w = e - pend;
  }
  else if (n == 1) {
    if ((p = memchr(st, (unsigned char)sep[0], (size_t)(e - st))) != NULL) {
      e = p + 1;
      if (chomp) w = (p > st && p[-1] == '\r') + 1;
    }
  }
  else if (n < (e - st) + (chomp ? 1 : 0)) {
    /* unless chomping, a separator that would end the stream anyway does not matter */
    const char *last = e - n;
    unsigned char s0 = (unsigned char)sep[0];
    p = st;
    while (p <= last && (p = (const char *)memchr(p, s0, (size_t)(last - p) + 1)) != NULL) {
      if (memcmp(p + 1, sep + 1, (size_t)(n - 1)) == 0) { e = p + n; if (chomp) w = n; break; }
      p++;
    }
  }
  int64_t ll = (e - st) - w;
  char *r = sio_take(st, ll, binary);
  sio_sh(s)->pos = e - s->buf;
  sio_sh(s)->lineno++;
  return r;
}

/* gets(sep): a String separator, with no limit and no chomp. */
const char *sp_StringIO_gets_sep(sp_StringIO *s, const char *sep) {SP_GC_ROOT(s);SP_GC_ROOT_STR(sep);
  sio_check_read(s);
  return sio_getline(s, sep, -1, 0);
}

/* A limit as the caller wrote it: an Integer or a Float (truncated), nil for
   none; anything else has no Integer form. */
static sp_int sio_limit_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  if (v.tag == SP_TAG_FLT) return (sp_int)v.v.f;
  if (v.tag == SP_TAG_NIL) return -1;
  sio_type_error(v, "Integer");
  return -1;
}

/* putc(Integer), the [:int] binding: its low byte, but one past a C int is
   CRuby's RangeError (NUM2CHR), raised after the stream's own write check */
sp_int sp_StringIO_putc_i(sp_StringIO *s, sp_int ch) {
  if (ch > INT32_MAX || ch < INT32_MIN) {
    sio_check_write(s);
    sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'", (long long)ch, ch > 0 ? "big" : "small"));
  }
  return sp_StringIO_putc(s, ch);
}
/* putc(any): an argument only the run time knows -- a boxed value, nil, a
   Float. The stream's write check comes first, as CRuby's putc makes it; a
   String then writes its first character, and anything else converts as an
   Integer argument does (sp_poly_arg_int: #to_int, Rational, Complex, and
   CRuby's errors). It answers its argument, not what it wrote. */
sp_RbVal sp_StringIO_putc_v(sp_StringIO *s, sp_RbVal v) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(v);
  sio_check_write(s);
  if (sp_rbval_is_string(v)) {
    sp_StringIO_putc_s(s, sp_rbval_string_bytes(v));
    return v;
  }
  sp_StringIO_putc_i(s, sp_poly_arg_int(v));
  return v;
}

/* The arguments of gets, readline and readlines: ([sep,] [limit,] [chomp: b]).
   With one, a String or nil is the separator (nil reads to the end) and
   anything else is the limit. With two, the first is the separator and the
   second the limit (nil for none). A trailing Hash is the keywords; `chomp:`
   is the one this reader takes. */
static void sio_line_args(const sp_RbVal *a, int n0, const char **sep, sp_int *limit, sp_bool *chomp) {
  *sep = SPL("\n"); *limit = -1; *chomp = 0;
  int n = n0 < 8 ? n0 : 8, given = n0;
  if (n > 0 && a[n - 1].tag == SP_TAG_OBJ && !sp_rbval_is_string(a[n - 1]) &&
      sp_json_kind_fn && sp_json_kind_fn(a[n - 1]) == 2) {
    sp_RbVal h = a[n - 1];
    sp_int hn = sp_json_len_fn(h);
    char unk[160]; int nunk = 0; size_t ul = 0;
    unk[0] = 0;
    for (sp_int i = 0; i < hn; i++) {
      sp_RbVal k, v;
      sp_json_hpair_fn(h, i, &k, &v);
      if (k.tag == SP_TAG_SYM && sp_sym_name_fn && strcmp(sp_sym_name_fn((sp_sym)k.v.i), "chomp") == 0) {
        *chomp = !(v.tag == SP_TAG_NIL || (v.tag == SP_TAG_BOOL && !v.v.b));
        continue;
      }
      if (k.tag == SP_TAG_SYM && sp_sym_name_fn && ul < sizeof unk - 64)
        ul += (size_t)snprintf(unk + ul, sizeof unk - ul, "%s:%s", nunk ? ", " : "", sp_sym_name_fn((sp_sym)k.v.i));
      nunk++;
    }
    if (nunk) {
      char msg[240];
      snprintf(msg, sizeof msg, "unknown keyword%s: %s", nunk > 1 ? "s" : "", unk);
      sp_raise_cls("ArgumentError", msg);
    }
    n--; given--;
  }
  if (given > 2) {
    char msg[80];
    snprintf(msg, sizeof msg, "wrong number of arguments (given %d, expected 0..2)", given);
    sp_raise_cls("ArgumentError", msg);
  }
  if (n == 1) {
    if (a[0].tag == SP_TAG_NIL) *sep = NULL;
    else if (sp_rbval_is_string(a[0])) {
      const char *bytes = sp_rbval_string_bytes(a[0]);
      *sep = bytes ? bytes : SPL("");
    }
    else *limit = sio_limit_arg(a[0]);
    return;
  }
  if (n == 2) {
    if (a[0].tag == SP_TAG_NIL) *sep = NULL;
    else if (sp_rbval_is_string(a[0])) {
      const char *bytes = sp_rbval_string_bytes(a[0]);
      *sep = bytes ? bytes : SPL("");
    }
    else sio_type_error(a[0], "String");
    *limit = sio_limit_arg(a[1]);
  }
}

/* gets(...), which answers "" for a zero limit and nil at the end. */
static const char *sio_gets_n(sp_StringIO *s, const sp_RbVal *a, int n) {SP_GC_ROOT(s);
  sio_check_read(s);
  const char *sep; sp_int limit; sp_bool chomp;
  sio_line_args(a, n, &sep, &limit, &chomp);
  if (limit == 0) return sio_take("", 0, sio_is_binary(s));
  return sio_getline(s, sep, limit, chomp);
}
const char *sp_StringIO_gets_a1(sp_StringIO *s, sp_RbVal a) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(a); return sio_gets_n(s, &a, 1); }
const char *sp_StringIO_gets_a2(sp_StringIO *s, sp_RbVal a, sp_RbVal b) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b); sp_RbVal v[2] = {a, b}; return sio_gets_n(s, v, 2); }
const char *sp_StringIO_gets_a3(sp_StringIO *s, sp_RbVal a, sp_RbVal b, sp_RbVal c) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b);SP_GC_ROOT_RBVAL(c); sp_RbVal v[3] = {a, b, c}; return sio_gets_n(s, v, 3); }

static const char *sio_readline_n(sp_StringIO *s, const sp_RbVal *a, int n) {SP_GC_ROOT(s);
  const char *r = sio_gets_n(s, a, n);
  if (!r) sp_raise_cls("EOFError", "end of file reached");
  return r;
}
const char *sp_StringIO_readline_a1(sp_StringIO *s, sp_RbVal a) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(a); return sio_readline_n(s, &a, 1); }
const char *sp_StringIO_readline_a2(sp_StringIO *s, sp_RbVal a, sp_RbVal b) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b); sp_RbVal v[2] = {a, b}; return sio_readline_n(s, v, 2); }
const char *sp_StringIO_readline_a3(sp_StringIO *s, sp_RbVal a, sp_RbVal b, sp_RbVal c) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b);SP_GC_ROOT_RBVAL(c); sp_RbVal v[3] = {a, b, c}; return sio_readline_n(s, v, 3); }

static sp_RbVal sio_readlines_n(sp_StringIO *s, const sp_RbVal *a, int n) {SP_GC_ROOT(s);
  sio_check_read(s);
  const char *sep; sp_int limit; sp_bool chomp;
  sio_line_args(a, n, &sep, &limit, &chomp);
  if (limit == 0) sp_raise_cls("ArgumentError", "invalid limit: 0 for readlines");
  sp_PolyArray *r = sp_PolyArray_new();
  SP_GC_ROOT(r);
  const char *l;
  while ((l = sio_getline(s, sep, limit, chomp)) != NULL) sp_PolyArray_push(r, sp_box_str_new(l));
  return sp_box_poly_array(r);
}
sp_RbVal sp_StringIO_readlines_a1(sp_StringIO *s, sp_RbVal a) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(a); return sio_readlines_n(s, &a, 1); }
sp_RbVal sp_StringIO_readlines_a2(sp_StringIO *s, sp_RbVal a, sp_RbVal b) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b); sp_RbVal v[2] = {a, b}; return sio_readlines_n(s, v, 2); }
sp_RbVal sp_StringIO_readlines_a3(sp_StringIO *s, sp_RbVal a, sp_RbVal b, sp_RbVal c) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b);SP_GC_ROOT_RBVAL(c); sp_RbVal v[3] = {a, b, c}; return sio_readlines_n(s, v, 3); }

/* seek(off, whence): 0=SET, 1=CUR, 2=END; a negative result is EINVAL. */
sp_int sp_StringIO_seek2(sp_StringIO *s, sp_int off, sp_int whence) {SP_GC_ROOT(s);
  /* closed both ways, and a whence other than SET/CUR/END, as CRuby's */
  if ((s->closed & SIO_SIDES) == SIO_SIDES) sp_raise_cls("IOError", "closed stream");
  if (whence < 0 || whence > 2) sp_raise_cls("Errno::EINVAL", "Invalid argument - invalid whence");
  sio_sync(s);
  int64_t base = whence == 1 ? sio_sh(s)->pos : whence == 2 ? s->len : 0;
  int64_t np = base + off;
  if (np < 0) sp_raise_cls("Errno::EINVAL", "Invalid argument");
  sio_sh(s)->pos = np;
  return 0;
}

/* readline: gets that raises EOFError at end of stream (CRuby IO#readline). */
const char *sp_StringIO_readline(sp_StringIO *s) {SP_GC_ROOT(s);
  const char *r = sp_StringIO_gets(s);
  if (!r) sp_raise_cls("EOFError", "end of file reached");
  return r;
}

sp_RbVal sp_StringIO_readlines(sp_StringIO *s) {SP_GC_ROOT(s);
  /* $/'s separator, once a program assigns it */
  if (sp_rs_set) { sp_RbVal a = sp_box_nullable_str_new(sp_rs); SP_GC_ROOT_RBVAL(a); return sio_readlines_n(s, &a, 1); }
#ifdef SP_THREADS
  /* Snapshot the remaining bytes and advance pos/lineno atomically under the
     stream lock so a concurrent write/string= cannot invalidate s->buf mid-scan,
     then build the GC String array after unlocking (never hold lock across GC). */
  char stk[4096];
  char *snap = NULL;
  int64_t rem = 0;
  int binary = 0;
  if (!sio_trylock(s)) sio_lock_wait(s);
  if (sio_shut(s) & SIO_NO_READ) {
    sio_unlock(s);
    sp_raise_cls("IOError", "not opened for reading");
  }
  sio_sync(s);
  int64_t pos = sio_sh(s)->pos, len = s->len;
  if (pos < len) {
    rem = len - pos;
    binary = sio_is_binary(s);
    snap = (size_t)rem <= sizeof(stk) ? stk : (char *)malloc((size_t)rem);
    if (!snap) { sio_unlock(s); sp_oom_die(); }
    memcpy(snap, s->buf + pos, (size_t)rem);
    int64_t lines = 0;
    const char *p = snap, *end = snap + rem;
    while (p < end) {
      const char *nl = (const char *)memchr(p, '\n', (size_t)(end - p));
      p = nl ? nl + 1 : end;
      lines++;
    }
    sio_sh(s)->pos = len;
    sio_sh(s)->lineno += lines;
  }
  sio_unlock(s);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  if (rem > 0) {
    const char *p = snap, *end = snap + rem;
    while (p < end) {
      const char *nl = (const char *)memchr(p, '\n', (size_t)(end - p));
      int64_t ll = nl ? (nl - p) + 1 : (end - p);
      char *r = sio_take(p, ll, binary);
      sp_PolyArray_push(a, sp_box_str_new(r));
      p += ll;
    }
    if (snap != stk) free(snap);
  }
  return sp_box_poly_array(a);
#else
  sio_check_read(s);
  sio_sync(s);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  int64_t pos = sio_sh(s)->pos, len = s->len;
  if (pos >= len) return sp_box_poly_array(a);
  int binary = sio_is_binary(s);
  int64_t lineno = sio_sh(s)->lineno;
  while (pos < len) {
    const char *st = s->buf + pos;
    const char *nl = (const char *)memchr(st, '\n', (size_t)(len - pos));
    int64_t ll = nl ? (nl - st) + 1 : (len - pos);
    char *r = sio_take(st, ll, binary);
    pos += ll;
    lineno++;
    sio_sh(s)->pos = pos;
    sio_sh(s)->lineno = lineno;
    sp_PolyArray_push(a, sp_box_str_new(r));
  }
  return sp_box_poly_array(a);
#endif
}

/* Boxed-value writer behind the variadic print/puts arms. print writes the
   value's to_s; puts additionally flattens arrays (each element on its own
   line, via the generic container hooks) and terminates lines. A value kind
   this in-memory stream can't render raises rather than writing garbage. */
extern sp_RbVal (*sp_builtin_display_fn)(sp_RbVal v, int inspect, int *found);   /* the runtime's */
extern sp_bool sp_display_to_s_first;
extern const char *sp_obj_to_s_fallback(sp_RbVal v);   /* the runtime's default #<Object:0x...> text */
/* ary_asked: puts already asked this value for to_ary (once, as CRuby) */
static int64_t sio_write_val_a(sp_StringIO *s, sp_RbVal v, int is_puts, int ary_asked) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(v);
  /* a builtin class's to_s the program reopens (Integer's), as Kernel#puts
     asks it (sp_poly_puts); an Array's elements are written each */
  if (SP_UNLIKELY(sp_builtin_display_fn != NULL) && sp_display_to_s_first && !sp_rbval_is_string(v) && !(is_puts && sp_json_kind_fn && sp_json_kind_fn(v) == 1)) {
    /* (puts asks an object for to_ary first, also an instance of a
       subclass of the program's: CRuby writes that Array's lines) */
    if (is_puts && v.tag == SP_TAG_OBJ && v.v.p) { sp_RbVal a = sp_poly_puts_operand(v); if (a.v.p != v.v.p) return sio_write_val_a(s, a, 1, 0); ary_asked = 1; }
    int found = 0;
    sp_RbVal r = sp_builtin_display_fn(v, 0, &found);
    const char *rt = found ? sp_rbval_string_bytes(r) : NULL;
    if (rt) { SP_GC_ROOT_RBVAL(r); return sio_write_str(s, rt, (int64_t)sp_str_byte_len(rt), is_puts); }
    /* (a bare Object's #to_s of the program's that gave no String has run once: Object's text, as
       Kernel#puts writes it, without a second call through sp_poly_to_s_bytes) */
    if (found && v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJECT) {
      const char *ft = sp_obj_to_s_fallback(v);
      return sio_write_ln(s, ft, (int64_t)sp_str_byte_len(ft), is_puts);
    }
  }
  char ibuf[24];
  const char *t = NULL;
  size_t n = 0;
  int keeps = 0;
  if (sp_rbval_is_string(v)) {
    t = sp_rbval_string_bytes(v);
    if (t) { n = sp_str_byte_len(t); keeps = sio_keeps_name(t); }
  }
  else switch (v.tag) {
    case SP_TAG_INT: {
      int64_t val = v.v.i;
      uint64_t u = val < 0 ? (uint64_t)0 - (uint64_t)val : (uint64_t)val;
      char *p = ibuf + sizeof(ibuf);
      do {
        *--p = (char)('0' + (u % 10));
        u /= 10;
      } while (u != 0);
      if (val < 0) *--p = '-';
      t = p;
      n = (size_t)((ibuf + sizeof(ibuf)) - p);
      break;
    }
    case SP_TAG_FLT: t = sp_float_to_s(v.v.f); n = strlen(t); break;
    case SP_TAG_BOOL: t = v.v.b ? "true" : "false"; n = v.v.b ? 4 : 5; break;
    case SP_TAG_NIL: break;  /* puts nil -> bare newline; print nil -> nothing */
    default:
      /* puts asks an object of the program's for to_ary first, as CRuby's does */
      if (is_puts && !ary_asked) { sp_RbVal a = sp_poly_puts_operand(v); if (a.v.p != v.v.p) return sio_write_val_a(s, a, 1, 0); }
      if (is_puts && sp_json_kind_fn && sp_json_kind_fn(v) == 1) {
        /* an Array that holds itself is one "[...]" line, as Kernel#puts
           writes it (sp_poly_puts), not an endless flattening */
        if (sp_poly_recur_seen(SP_POLY_RECUR_PUTS, v.v.p, NULL)) return sio_write_ln(s, "[...]", 5, 1);
        int pm = sp_poly_recur_push(SP_POLY_RECUR_PUTS, v.v.p, NULL);
        int64_t w = 0;
        sp_int len = sp_json_len_fn(v);
        for (sp_int i = 0; i < len; i++) w += sio_write_val_a(s, sp_json_aref_fn(v, i), 1, 0);
        sp_poly_recur_pop(pm);
        return w;  /* elements each terminated their own line */
      }
      /* Write the selected display result and its byte length. */
      t = sp_poly_to_s_bytes(v, &n);
      break;
  }
  /* terminated unless THIS value's bytes already end with a newline */
  if (!t) { t = ""; n = 0; }
  return sio_write_enc(s, t, (int64_t)n, is_puts, keeps);
}

static int64_t sio_write_val(sp_StringIO *s, sp_RbVal v, int is_puts) { return sio_write_val_a(s, v, is_puts, 0); }

/* print asks for the write side before its values, which may write
   nothing (print(nil)), as CRuby's does; puts does not ask for an empty one */
void sp_StringIO_print_v1(sp_StringIO *s, sp_RbVal a) {SP_GC_ROOT(s); if (sio_through(s)) { sio_thru_vals(s, 1, &a, 0); sio_thru_ors(s); return; } sio_check_writable(s); sio_write_val(s, a, 0); sio_print_ors(s); }
/* the later values stay rooted while an earlier one's write waits */
void sp_StringIO_print_v2(sp_StringIO *s, sp_RbVal a, sp_RbVal b) {SP_GC_ROOT(s);SP_GC_ROOT_RBVAL(b); if (sio_through(s)) { sp_RbVal v[2] = { a, b }; sio_thru_vals(s, 2, v, 0); sio_thru_ors(s); return; } sio_check_writable(s); sio_write_val(s, a, 0); sio_write_val(s, b, 0); sio_print_ors(s); }
void sp_StringIO_print_v3(sp_StringIO *s, sp_RbVal a, sp_RbVal b, sp_RbVal c2) {SP_GC_ROOT_RBVAL(b);SP_GC_ROOT_RBVAL(c2);SP_GC_ROOT(s); if (sio_through(s)) { sp_RbVal v[3] = { a, b, c2 }; sio_thru_vals(s, 3, v, 0); sio_thru_ors(s); return; } sio_check_writable(s); sio_write_val(s, a, 0); sio_write_val(s, b, 0); sio_write_val(s, c2, 0); sio_print_ors(s); }
void sp_StringIO_puts_v1(sp_StringIO *s, sp_RbVal a) { if (sio_through(s)) { sio_thru_vals(s, 1, &a, 1); return; } sio_write_val(s, a, 1); }
void sp_StringIO_puts_v2(sp_StringIO *s, sp_RbVal a, sp_RbVal b) {SP_GC_ROOT_RBVAL(b); if (sio_through(s)) { sp_RbVal v[2] = { a, b }; sio_thru_vals(s, 2, v, 1); return; } sio_write_val(s, a, 1); sio_write_val(s, b, 1); }
void sp_StringIO_puts_v3(sp_StringIO *s, sp_RbVal a, sp_RbVal b, sp_RbVal c2) {SP_GC_ROOT_RBVAL(b);SP_GC_ROOT_RBVAL(c2); if (sio_through(s)) { sp_RbVal v[3] = { a, b, c2 }; sio_thru_vals(s, 3, v, 1); return; } sio_write_val(s, a, 1); sio_write_val(s, b, 1); sio_write_val(s, c2, 1); }
/* print and puts past three arguments: the :rest binding hands over a count
   and the boxed arguments, each rooted while the ones before it are written */
static int64_t sio_write_vals(sp_StringIO *s, sp_int n, sp_RbVal *v, int is_puts) {SP_GC_ROOT(s);
  SP_GC_SAVE();
  for (sp_int i = 0; i < n; i++) _sp_gc_root_push((void **)((uintptr_t)&v[i] | (uintptr_t)1));
  int64_t w = 0;
  for (sp_int i = 0; i < n; i++) w += sio_write_val(s, v[i], is_puts);
  return w;
}
void sp_StringIO_print_va(sp_StringIO *s, sp_int n, sp_RbVal *v) {SP_GC_ROOT(s);
  /* (print with no argument hands $_ to write, as CRuby's does: here nil) */
  if (sio_through(s)) { sp_RbVal nil = sp_box_nil(); if (n == 0) sio_thru_vals(s, 1, &nil, 0); else sio_thru_vals(s, n, v, 0); sio_thru_ors(s); return; } sio_check_writable(s); sio_write_vals(s, n, v, 0); sio_print_ors(s); }
void sp_StringIO_puts_va(sp_StringIO *s, sp_int n, sp_RbVal *v) { if (n == 0) sp_StringIO_puts_empty(s); else if (sio_through(s)) sio_thru_vals(s, n, v, 1); else sio_write_vals(s, n, v, 1); }  /* (puts(*[]) writes a newline, as puts does) */
sp_int sp_StringIO_write_va(sp_StringIO *s, sp_int n, sp_RbVal *v) { if (n > 0) sio_check_writable(s); return sio_write_vals(s, n, v, 0); }  /* write(nil) writes nothing, but asks first */
/* read(len, buffer) and argument lists use the same read operation. */
const char *sp_StringIO_read_va(sp_StringIO *s, sp_int n, sp_RbVal *v) {
  SP_GC_ROOT(s);
  sio_check_read(s);
  if (n > 2) {
    char message[80];
    snprintf(message, sizeof message, "wrong number of arguments (given %lld, expected 0..2)", (long long)n);
    sp_raise_cls("ArgumentError", message);
  }

  sp_RbVal length = n ? v[0] : sp_box_nil();
  sp_RbVal buffer = n == 2 ? v[1] : sp_box_nil();
  SP_GC_ROOT_RBVAL(length);
  SP_GC_ROOT_RBVAL(buffer);
  sp_String *out = buffer.tag == SP_TAG_NIL ? NULL : sp_poly_arg_string(buffer);
  SP_GC_ROOT(out);
  if (out && sp_String_is_immutable(out)) sp_raise_frozen_str(out->data);

  int rest = length.tag == SP_TAG_NIL;
  sp_int count = rest ? 0 : sp_poly_arg_int(length);
  if (count < 0)
    sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)count));
  return sio_read_chunk(s, count, rest, out);
}
const char *sp_StringIO_read_opt(sp_StringIO *s, sp_RbVal n) {
  SP_GC_ROOT(s); SP_GC_ROOT_RBVAL(n);
  return sp_StringIO_read_va(s, 1, &n);
}

/* the sides a new open leaves out, for the object and in the shared mode */
static void sio_set_mode(sp_StringIO *s, int sides, int append) {
  s->closed = sides;
  sio_sh(s)->mode = sides | (append ? SIO_APPEND : 0);
}

/* A StringIO over the String it is opened on, as CRuby's:
   the shared handle holds the bytes (sio_sync), so a write changes that
   String and a change to it through another name shows in the next read.
   The StringIO's scan keeps the handle alive, and its finalizer leaves the
   handle's bytes alone. */
sp_StringIO *sp_StringIO_new_h(sp_int cls_id, sp_String *str) {SP_GC_ROOT(str);
  sp_StringIO *s = (sp_StringIO *)sp_gc_alloc(sizeof(sp_StringIO), NULL, sp_StringIO_scan_gc);
  SP_GC_ROOT(s);
  memset(s, 0, sizeof *s);
  s->cls_id = cls_id;
  s->sh = sio_core_new();
  sp_gc_wb(s);
  /* nil: a StringIO that holds no String, as CRuby's */
  if (!str) { sio_sh(s)->none = 1; return s; }
  sio_sh(s)->str = str;
  sp_gc_wb(s->sh);
  sio_sh(s)->ro = sp_String_is_frozen(str);
  sio_set_mode(s, sio_sh(s)->ro ? SIO_NO_WRITE : 0, 0);
  sio_sync(s);
  return s;
}
static void sio_apply_mode(sp_StringIO *s, const char *mode) {
  SP_GC_ROOT(s); SP_GC_ROOT_STR(mode);
  char m0 = mode ? mode[0] : 0;
  if (m0 == 'w') sp_StringIO_truncate(s, 0);
  sio_set_mode(s, sio_mode_sides(mode), m0 == 'a');
  /* a binary mode ("rb", "w+b", "r:BINARY") reads BINARY, as CRuby's
     strio_init sets its own encoding: the String keeps its tag */
  if (mode) {
    const char *colon = strchr(mode, ':');
    size_t al = colon ? (size_t)(colon - mode) : strlen(mode);
    int bin = memchr(mode, 'b', al) != NULL;
    if (colon) {
      char enc[32];
      size_t el = strcspn(colon + 1, ":");
      snprintf(enc, sizeof enc, "%.*s", (int)(el < sizeof enc - 1 ? el : sizeof enc - 1), colon + 1);
      bin |= strcasecmp(enc, "ASCII-8BIT") == 0 || strcasecmp(enc, "BINARY") == 0;
    }
    if (bin) sio_sh(s)->enc = SIO_ENC_BINARY;
  }
}
/* with a mode: "w" truncates the String, "a" writes at its end */
sp_StringIO *sp_StringIO_new_hm(sp_int cls_id, sp_String *str, const char *mode) {SP_GC_ROOT(str);SP_GC_ROOT_STR(mode);
  sio_mode_check(str && sp_String_is_frozen(str), mode);
  sp_StringIO *s = sp_StringIO_new_h(cls_id, str);
  SP_GC_ROOT(s);
  sio_apply_mode(s, mode);
  return s;
}
/* StringIO.new: over a String of its own, which #string answers */
sp_StringIO *sp_StringIO_new_hn(sp_int cls_id) {
  return sp_StringIO_new_h(cls_id, sp_String_new_fresh(sp_str_empty));
}
/* the in-place twins of the three above, for a subclass (sp_StringIO_init) */
void sp_StringIO_init_h(sp_StringIO *s, sp_int cls_id, sp_String *str) {SP_GC_ROOT(s);SP_GC_ROOT(str);
  sio_init_clear(s, cls_id);
  if (!str) { sio_sh(s)->none = 1; sp_gc_wb(s); return; }
  sio_sh(s)->str = str;
  sp_gc_wb(s->sh);
  sio_sh(s)->ro = sp_String_is_frozen(str);
  sio_set_mode(s, sio_sh(s)->ro ? SIO_NO_WRITE : 0, 0);
  sio_sync(s);
  sp_gc_wb(s);
}
void sp_StringIO_init_hm(sp_StringIO *s, sp_int cls_id, sp_String *str, const char *mode) {SP_GC_ROOT(s);SP_GC_ROOT(str);SP_GC_ROOT_STR(mode);
  sio_mode_check(str && sp_String_is_frozen(str), mode);
  sp_StringIO_init_h(s, cls_id, str);
  sio_apply_mode(s, mode);
}
void sp_StringIO_init_hn(sp_StringIO *s, sp_int cls_id) {SP_GC_ROOT(s);
  sp_StringIO_init_h(s, cls_id, sp_String_new_fresh(sp_str_empty));
}
/* #string=: the StringIO keeps that String from now on, read from its start
   (a frozen one takes no write, nor one opened on a frozen String); the
   String it kept is no longer its own. The value is the String. */
static void sio_reopen(sp_StringIO *s) {
  sio_sh(s)->none = 0;
  s->buf = NULL; s->len = s->cap = sio_sh(s)->pos = sio_sh(s)->lineno = 0; s->borrowed = 0;
  sp_gc_wb(s);
}
const char *sp_StringIO_set_string(sp_StringIO *s, const char *str) {SP_GC_ROOT(s);SP_GC_ROOT_STR(str);
  return sp_String_cstr(sp_StringIO_set_string_h(s, sp_String_new_shared(str)));
}
sp_String *sp_StringIO_set_string_h(sp_StringIO *s, sp_String *str) {SP_GC_ROOT(s);SP_GC_ROOT(str);
  if (!str) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  int ro = sp_String_is_frozen(str);
  if (!sio_trylock(s)) sio_lock_wait(s);
  sio_reopen(s);
  sio_sh(s)->str = str;
  sp_gc_wb(s->sh);
  sio_sh(s)->ro = ro;
  sio_sh(s)->mode = ro ? SIO_NO_WRITE : 0;
  sio_sync(s);
  sio_unlock(s);
  return str;
}
/* #string as the shared handle itself. One opened on no handle takes one
   over its bytes now, which then holds them; over a frozen String it is
   frozen, as #string answers that String itself, and takes no write. */
sp_String *sp_StringIO_string_h(sp_StringIO *s) {SP_GC_ROOT(s);
  if (sio_sh(s)->none) return NULL;
  if (!sio_sh(s)->str) {
    sp_String *h = sp_String_new_len(s->buf ? s->buf : "", s->buf ? s->len : 0);
    if (s->borrowed && sp_str_is_frozen_val(s->buf)) sp_String_freeze(h);
    s->borrowed = 0;
    /* (s can be old by now: the barrier keeps the new handle it holds) */
    sp_gc_wb(s->sh);
    sio_sh(s)->str = h;
    sio_sync(s);
  }
  return sio_sh(s)->str;
}
/* #dup and #clone: the copy has the receiver's core, so the String, the
   position, the line number and the encoding are shared, and its own closed
   sides, taken from the receiver as they are now. A StringIO with no handle
   takes one first, so that the bytes are shared too. */
sp_StringIO *sp_StringIO_dup(sp_StringIO *s) {SP_GC_ROOT(s);
  /* CRuby's initialize_copy checks the frozen state, so a frozen StringIO has no copy */
  if (sp_gc_is_frozen(s)) sio_raise_frozen(s);
  sp_StringIO_string_h(s);
  sio_sync(s);
  sp_StringIO *d = (sp_StringIO *)sp_gc_alloc(sizeof(sp_StringIO), NULL, sp_StringIO_scan_gc);
  *d = *s;
  d->borrowed = 0;
  return d;
}

/* #ungetc / #ungetbyte, the bytes (stringio.rb turns an Integer into them):
   CRuby's strio_unget_bytes. They go back in front of pos, over the bytes
   read last; more of them than pos push the rest of the buffer right, and
   a pos past the end pads it with NULs first. A closed-for-reading stream
   raises, a frozen String does too (it cannot change). */
void sp_StringIO_ungetbytes(sp_StringIO *s, const char *d) {SP_GC_ROOT(s);SP_GC_ROOT_STR(d);
  sio_check_read(s);
  if (sio_sh(s)->none) return;
  int64_t dl = (int64_t)sp_str_byte_len(d);
  if (dl == 0) return;
  if (sio_sh(s)->str ? sp_String_is_frozen(sio_sh(s)->str) : s->borrowed && sp_str_is_frozen_val(s->buf))
    sp_raise_cls("IOError", "not modifiable string");
  /* the bytes may be the stream's own (s.ungetc(s.string)): copy them
     before the buffer moves */
  char stk[64];
  char *copy = (size_t)dl <= sizeof(stk) ? stk : (char *)malloc((size_t)dl);
  if (!copy) sp_oom_die();
  memcpy(copy, d, (size_t)dl);
  if (!sio_trylock(s)) sio_lock_wait(s);
  sio_sync(s);
  int64_t pos = sio_sh(s)->pos, len = s->len, rest = pos - len;
  int64_t newlen = len;
  if (dl > pos) newlen = len + (dl - (rest < 0 ? pos : len));
  else if (rest > 0) newlen = len + rest;
  /* grow to newlen: sio_grow reserves pos + need */
  sio_sh(s)->pos = 0;
  sio_grow(s, newlen);
  sio_sh(s)->pos = pos;
  char *b = s->buf;
  if (dl > pos) {
    if (rest < 0) memmove(b + dl, b + pos, (size_t)(-rest));
    pos = 0;
  } else {
    if (rest > 0) memset(b + len, 0, (size_t)rest);
    pos -= dl;
  }
  memcpy(b + pos, copy, (size_t)dl);
  sio_sh(s)->pos = pos;
  s->len = newlen;
  b[s->len] = '\0';
  sio_publish(s);
  sio_unlock(s);
  if (copy != stk) free(copy);
}

/* #reopen(stringio): as CRuby's strio_init_copy, the receiver attaches to the
   argument's core and takes its closed sides; the core it shared stays as it
   was for its other copies. With nil (StringIO.__open_none, once its block
   has ended) it holds no String from then on, as CRuby's, it and the copies
   #dup made, which share its core. */
void sp_StringIO_attach(sp_StringIO *s, sp_RbVal other) {SP_GC_ROOT(s);
  if (other.tag == SP_TAG_NIL) {
    sio_sh(s)->str = NULL;
    sio_sh(s)->none = 1;
    sio_sync(s);
    return;
  }
  sp_StringIO *o = (sp_StringIO *)other.v.p;   /* (stringio.rb has checked its class) */
  SP_GC_ROOT(o);
  (void)sio_sh(s);
  sp_StringIO_string_h(o);
  if (s == o) return;
  s->sh = o->sh;
  sp_gc_wb(s);
  s->closed = o->closed;
  s->borrowed = 0;
  sio_sync(s);
}

/* #binmode / #set_encoding: CRuby's strio_binmode / strio_set_encoding -- the
   StringIO reads in that encoding from now on, and its String is re-tagged
   too when the StringIO can write it (a frozen one keeps its own). Spinel's
   Strings are UTF-8 or BINARY: stringio.rb refuses the others. */
sp_StringIO *sp_StringIO_set_enc(sp_StringIO *s, sp_int e) {
  sio_sh(s)->enc = (int)e;
  if (sio_sh(s)->str && !(sio_shut(s) & SIO_NO_WRITE) && !sio_sh(s)->ro && !sp_String_is_frozen(sio_sh(s)->str)) {
    /* the tag is the handle's, stamped into the payload header by
       sp_fd_publish, which only ever sets it: a UTF-8 String clears it */
    sio_sh(s)->str->binary = e != SIO_ENC_UTF8;
    if (!sio_sh(s)->str->binary) ((sp_str_hdr *)sp_fd_base(sio_sh(s)->str->data))->size &= ~SP_STR_SIZE_BINARY;
    sp_fd_publish(sio_sh(s)->str);
  }
  return s;
}
sp_int sp_StringIO_enc(sp_StringIO *s) { return sio_sh(s)->enc; }
sp_StringIO *sp_StringIO_binmode(sp_StringIO *s) { return sp_StringIO_set_enc(s, SIO_ENC_BINARY); }

/* #reopen(string, ...) (named _restart: a Ruby method of StringIO compiles
   to sp_StringIO_<name>, and #reopen is one): the StringIO starts over on that String, in place
   (its class id kept), as CRuby's strio_reopen -> strio_init: position and
   line number 0, its own encoding cleared. `sides` are the closed bits the
   mode leaves (SIO_NO_READ / SIO_NO_WRITE), `trunc` empties the String and
   `append` writes at its end. A frozen String opened for writing is EACCES
   and one to truncate a FrozenError, CRuby's order. stringio.rb turns the
   mode (a String or IO::* flags) and the argument forms into these. */
void sp_StringIO_restart(sp_StringIO *s, const char *str, sp_int sides, sp_int trunc, sp_int append) {SP_GC_ROOT(s);SP_GC_ROOT_STR(str);
  (void)sio_sh(s);
  /* (a reopen opens the object's sides its mode has, and closes none) */
  int own = s->closed;
  sp_String *h = sp_String_new_shared(str);
  SP_GC_ROOT(h);
  int frozen = sp_String_is_frozen(h);
  if (frozen && !(sides & SIO_NO_WRITE)) sp_raise_cls("Errno::EACCES", "Permission denied");
  if (frozen && trunc) sp_raise_frozen_str(h->data);
  sp_StringIO_init_h(s, s->cls_id, h);
  /* truncate before the mode's closed sides go on: a read-only mode with
     IO::TRUNC still empties the String, as CRuby's */
  if (trunc) sp_StringIO_truncate(s, 0);
  sio_set_mode(s, (int)sides & SIO_SIDES, append != 0);
  s->closed &= own;
}
/* initialize, called again or after StringIO.allocate: the constructors' argument
   forms, into the same object */
extern const char *sp_poly_arg_str_chk_slow(sp_RbVal v);   /* the runtime's */
void sp_StringIO_initialize_va(sp_StringIO *s, sp_int n, sp_RbVal *v) {SP_GC_ROOT(s);
  SP_GC_SAVE();
  for (sp_int i = 0; i < n; i++) _sp_gc_root_push((void **)((uintptr_t)&v[i] | (uintptr_t)1));
  if (n > 0 && sio_is_hash(v[n - 1])) {
    /* (the options with no String: an empty one of its own) */
    sp_String *own = NULL;
    SP_GC_ROOT(own);
    if (n == 1) own = sp_String_new_fresh(sp_str_empty);
    if (n > 3) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 0..2)", (long long)n - 1));
    const char *str = n == 1 ? sp_String_cstr(own) : sp_poly_arg_str_chk_slow(v[0]);
    SP_GC_ROOT_STR(str);
    sio_init_mode(s, s->cls_id, str, sio_mode_of(n == 3 ? v[1] : sp_box_nil(), v[n - 1]));
    return;
  }
  if (n > 2) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 0..2)", (long long)n));
  if (n == 0) { sp_StringIO_init(s, s->cls_id); return; }
  const char *str = sp_poly_arg_str_chk_slow(v[0]);
  SP_GC_ROOT_STR(str);
  if (n == 1) { sp_StringIO_init_s(s, s->cls_id, str); return; }
  if (v[1].tag == SP_TAG_INT || v[1].tag == SP_TAG_NIL) { sp_StringIO_init_sa(s, s->cls_id, str, v[1]); return; }
  const char *mode = sp_poly_arg_str_chk_slow(v[1]);
  SP_GC_ROOT_STR(mode);
  sp_StringIO_init_sm(s, s->cls_id, str, mode);
}
