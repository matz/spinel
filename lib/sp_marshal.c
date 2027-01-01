/* sp_marshal.c -- Marshal.dump / Marshal.load, split out of spinel_rt.h.

   A standalone translation unit. The read side uses the generic sp_json_* hooks
   (sp_gc.h); the construction side uses the sp_marshal_v vtable the generated TU
   installs at startup (sp_tu_init). Result containers are built through vtable
   wrappers and rooted with SP_GC_ROOT (now shared via sp_gc.h) so a nested
   allocation during the parse can't free a partially-built value. CRuby 4.8 wire
   format; see sp_marshal.h. */
#include "sp_marshal.h"   /* sp_gc.h: sp_RbVal, hooks, SP_GC_ROOT, cls_ids */
#include "sp_alloc.h"     /* sp_str_alloc_raw, sp_str_set_len, sp_str_byte_len, sp_float_to_s */
#include "sp_dtoa.h"      /* sp_format_float / sp_read_float (locale-independent) */
#include "sp_string.h"    /* sp_String: a shared String handle in a box */
#include "sp_str.h"       /* sp_utf8_valid_len */
#include "sp_range.h"     /* the three Range kinds, their boxes and constructors */
#include "sp_fiber.h"     /* sp_fiber_current */
#include "sp_exc.h"       /* sp_Exception: an exception's message and backtrace */
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>   /* strcasecmp: an encoding name is matched ignoring case */
#include "sp_setjmp.h"
#include <math.h>

/* Bignum codec lives in lib/sp_bigint.c. */
typedef struct sp_Bigint sp_Bigint;
int sp_bigint_sign(sp_Bigint *b);
size_t sp_bigint_byte_len(sp_Bigint *b);
size_t sp_bigint_to_le_bytes(sp_Bigint *b, unsigned char *out, size_t cap);
sp_Bigint *sp_bigint_from_le_bytes(int negative, const unsigned char *bytes, size_t n);
int sp_bigint_mag_u64(sp_Bigint *b, uint64_t *out);

/* Pre-sized Hash constructor lives in lib/sp_poly_cold.c (always archived
   alongside sp_marshal.o in RT_MEMBERS). */
typedef struct sp_PolyPolyHash sp_PolyPolyHash;
sp_PolyPolyHash *sp_PolyPolyHash_new_cap(sp_int n);
sp_bool sp_poly_hash_ident(sp_RbVal v);            /* lib/sp_poly_cold.c */
sp_RbVal sp_poly_compare_by_identity(sp_RbVal v);

/* Inline sp_RbVal constructors (state-free; avoid pulling spinel_rt.h). Heap
   value types (array/hash/complex/rational) go through the vtable instead. */
static sp_RbVal mk_nil(void)        { sp_RbVal r; r.tag = SP_TAG_NIL;  r.cls_id = 0; r.v.i = 0; return r; }
static sp_RbVal mk_bool(sp_bool b) { sp_RbVal r; r.tag = SP_TAG_BOOL; r.cls_id = 0; r.v.i = (b != 0); return r; }  /* full union word: bool equality reads v.i */
static sp_RbVal mk_int(sp_int n)   { sp_RbVal r; r.tag = SP_TAG_INT;  r.cls_id = 0; r.v.i = n; return r; }
static sp_RbVal mk_float(sp_float f){ sp_RbVal r; r.tag = SP_TAG_FLT;  r.cls_id = 0; r.v.f = f; return r; }
/* A Complex part as Marshal writes it, its own kind: an Integer, a Float,
   or a Rational (a new boxed one, which the caller roots) */
static sp_RbVal sp_mar_cplx_part(const sp_Complex *c, int im) {
  unsigned fbit = im ? SP_CPLX_IM_F : SP_CPLX_RE_F, rbit = im ? SP_CPLX_IM_R : SP_CPLX_RE_R;
  sp_CplxPart p = im ? sp_complex_im_part(*c) : sp_complex_re_part(*c);
  if (c->fl & fbit) return mk_float(p.f);
  if (c->fl & rbit) return sp_marshal_v.box_rational(p.r.num, p.r.den);
  return mk_int(p.i);
}
static sp_RbVal mk_sym(sp_sym s)    { sp_RbVal r; r.tag = SP_TAG_SYM;  r.cls_id = 0; r.v.i = (sp_int)s; return r; }
static sp_RbVal mk_strbuf(void *h)  { sp_RbVal r; r.tag = SP_TAG_OBJ; r.cls_id = SP_BUILTIN_STRBUF; r.v.p = h; return r; }
static sp_RbVal mk_bigint(void *p)  { sp_RbVal r; r.tag = SP_TAG_BIGINT; r.cls_id = 0; r.v.p = p; return r; }
static sp_float poly_f(sp_RbVal v) { return v.tag == SP_TAG_FLT ? v.v.f : (sp_float)v.v.i; }
static sp_int   poly_i(sp_RbVal v) { return v.tag == SP_TAG_INT ? v.v.i : (sp_int)v.v.f; }
const char *sp_poly_class_name(sp_RbVal v);  /* sp_poly.c: a builtin's own class name */

static void mar_raise(const char *cls, const char *msg) {
  if (sp_marshal_v.raise) sp_marshal_v.raise(cls, msg);
}
/* The exception hooks the generated unit defines (lib/spinel_rt.h). */
void sp_exc_arm(jmp_buf b);
void sp_exc_disarm(void);
const char *sp_exc_cur_cls(void);
const char *sp_exc_cur_msg(void);
void *sp_exc_cur_obj(void);
void sp_fiber_reraise(const char *cls, const char *msg, void *obj);

/* ---- dump ---- */
static void sp_mar_reserve(sp_mar_buf *b, size_t extra) {
  if (extra > SIZE_MAX - b->len) sp_oom_die();
  size_t need = b->len + extra;
  if (need <= b->cap) return;
  size_t cap = b->cap ? b->cap : 64;
  while (cap < need) {
    if (cap > SIZE_MAX / 2) { cap = need; break; }
    cap *= 2;
  }
  char *np = (char *)realloc(b->p, cap);
  if (!np) sp_oom_die();
  b->p = np;
  b->cap = cap;
}
static void sp_mar_raw(sp_mar_buf *b, const char *s, size_t n) {
  if (n == 0) return;
  sp_mar_reserve(b, n);
  memcpy(b->p + b->len, s, n);
  b->len += n;
}
void sp_mar_b(sp_mar_buf *b, unsigned char c) {
  if (b->len >= b->cap) sp_mar_reserve(b, 1);
  b->p[b->len++] = (char)c;
}
/* CRuby's variable-length signed long encoding (Fixnums + every length/count). */
void sp_mar_long(sp_mar_buf *b, long n) {
  if (n == 0) { sp_mar_b(b, 0); return; }
  if (0 < n && n < 123) { sp_mar_b(b, (unsigned char)(n + 5)); return; }
  if (-124 < n && n < 0) { sp_mar_b(b, (unsigned char)((n - 5) & 0xff)); return; }
  unsigned char buf[1 + sizeof(long)];
  long v = n; int i;
  for (i = 1; i <= (int)sizeof(long); i++) {
    buf[i] = (unsigned char)(v & 0xff);
    v >>= 8;
    if (v == 0) { buf[0] = (unsigned char)i; break; }
    if (v == -1) { buf[0] = (unsigned char)(256 - i); break; }
  }
  sp_mar_raw(b, (char *)buf, (size_t)i + 1);
}
static void sp_mar_bytes(sp_mar_buf *b, const char *s, size_t n) { sp_mar_long(b, (long)n); sp_mar_raw(b, s, n); }
static uint32_t sp_mar_str_hash(const char *s, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 16777619u;
  return h;
}
static void sp_mar_wsyms_grow(sp_mar_buf *b) {
  size_t ncap = b->cws ? b->cws * 2 : 16;
  if (ncap < b->cws || ncap > SIZE_MAX / sizeof(sp_mar_wsym)) sp_oom_die();
  sp_mar_wsym *nt = (sp_mar_wsym *)calloc(ncap, sizeof(sp_mar_wsym));
  if (!nt) sp_oom_die();
  size_t mask = ncap - 1;
  for (size_t i = 0; i < b->cws; i++) {
    if (!b->wsyms[i].id_plus1) continue;
    size_t j = b->wsyms[i].hash & mask;
    while (nt[j].id_plus1) j = (j + 1) & mask;
    nt[j] = b->wsyms[i];
  }
  free(b->wsyms);
  b->wsyms = nt;
  b->cws = ncap;
}
static size_t sp_mar_sym_pool_add(sp_mar_buf *b, const char *s, size_t len) {
  size_t off = b->sym_pool_len;
  if (len == 0) return off;
  if (len > SIZE_MAX - b->sym_pool_len) sp_oom_die();
  size_t need = b->sym_pool_len + len;
  if (need > b->sym_pool_cap) {
    size_t cap = b->sym_pool_cap ? b->sym_pool_cap : 256;
    while (cap < need) {
      if (cap > SIZE_MAX / 2) { cap = need; break; }
      cap *= 2;
    }
    char *np = (char *)realloc(b->sym_pool, cap);
    if (!np) sp_oom_die();
    b->sym_pool = np;
    b->sym_pool_cap = cap;
  }
  memcpy(b->sym_pool + off, s, len);
  b->sym_pool_len = need;
  return off;
}
static inline void sp_mar_sym_e(sp_mar_buf *b);
/* A Symbol CRuby dumps as UTF-8 text: non-ASCII, and valid UTF-8 (its
   loader refuses :E true on any other bytes, which stay binary). */
static int sp_mar_sym_utf8(const char *s, size_t len) {
  int hi = 0;
  for (size_t i = 0; i < len;) {
    if ((unsigned char)s[i] < 0x80) { i++; continue; }
    int n = sp_utf8_valid_len((const unsigned char *)s + i, len - i);
    if (!n) return 0;
    hi = 1;
    i += (size_t)n;
  }
  return hi;
}
static int sp_mar_sym_n(sp_mar_buf *b, const char *name, size_t len) {
  if (!name) { name = ""; len = 0; }
  uint32_t h = sp_mar_str_hash(name, len);
  size_t slot = 0;
  if (b->cws) {
    size_t mask = b->cws - 1;
    slot = h & mask;
    for (; b->wsyms[slot].id_plus1; slot = (slot + 1) & mask) {
      sp_mar_wsym *e = &b->wsyms[slot];
      if (e->hash == h && e->len == len &&
          (len == 0 || memcmp(b->sym_pool + e->off, name, len) == 0)) {
        sp_mar_b(b, ';');
        sp_mar_long(b, e->id_plus1 - 1);
        return e->id_plus1;
      }
    }
  }
  if (b->nws >= (size_t)INT_MAX) sp_oom_die();
  if (!b->cws || b->nws >= b->cws / 2) {
    sp_mar_wsyms_grow(b);
    size_t mask = b->cws - 1;
    slot = h & mask;
    while (b->wsyms[slot].id_plus1) slot = (slot + 1) & mask;
  }
  size_t off = sp_mar_sym_pool_add(b, name, len);
  int id_plus1 = (int)b->nws + 1;
  b->wsyms[slot].off = off;
  b->wsyms[slot].len = len;
  b->wsyms[slot].hash = h;
  b->wsyms[slot].id_plus1 = id_plus1;
  b->nws++;
  int text = sp_mar_sym_utf8(name, len);
  if (text) sp_mar_b(b, 'I');
  sp_mar_b(b, ':');
  sp_mar_bytes(b, name, len);
  if (text) { sp_mar_long(b, 1); sp_mar_sym_e(b); sp_mar_b(b, 'T'); }
  return id_plus1;
}
void sp_mar_sym(sp_mar_buf *b, const char *name) {
  (void)sp_mar_sym_n(b, name, name ? strlen(name) : 0);
}
static inline void sp_mar_sym_e(sp_mar_buf *b) {
  if (b->e_sym_id_plus1) {
    sp_mar_b(b, ';');
    sp_mar_long(b, b->e_sym_id_plus1 - 1);
  } else {
    b->e_sym_id_plus1 = sp_mar_sym_n(b, "E", 1);
  }
}
/* CRuby's Marshal 4.8 float text: shortest round-trip decimal matching CRuby's
   w_float output ("0", "-0", "inf", "-inf", "nan"; fixed when -4 <= exp < nd,
   else scientific with no '+' and no leading exponent zeros). Writes NUL-
   terminated text into buf (>= 64 bytes) and returns its byte length. */
static size_t sp_mar_float_str(sp_float f, char *buf) {
  if (isnan(f)) { memcpy(buf, "nan", 4); return 3; }
  if (isinf(f)) {
    if (f < 0) { memcpy(buf, "-inf", 5); return 4; }
    memcpy(buf, "inf", 4); return 3;
  }
  if (f == 0.0) {
    if (signbit(f)) { memcpy(buf, "-0", 3); return 2; }
    memcpy(buf, "0", 2); return 1;
  }
  char *p = buf;
  if (signbit(f)) { *p++ = '-'; f = -f; }
  char digs[32]; int nd = 0;
  int exp = sp_float_shortest(f, digs, &nd);
  if (exp < -4 || exp >= nd) {
    *p++ = digs[0];
    if (nd > 1) {
      *p++ = '.';
      memcpy(p, digs + 1, (size_t)(nd - 1));
      p += nd - 1;
    }
    *p++ = 'e';
    int e = exp;
    if (e < 0) { *p++ = '-'; e = -e; }
    if (e >= 100) {
      *p++ = (char)('0' + e / 100);
      e %= 100;
      *p++ = (char)('0' + e / 10);
      *p++ = (char)('0' + e % 10);
    } else if (e >= 10) {
      *p++ = (char)('0' + e / 10);
      *p++ = (char)('0' + e % 10);
    } else {
      *p++ = (char)('0' + e);
    }
  } else if (exp < 0) {
    *p++ = '0'; *p++ = '.';
    for (int i = 0; i < -exp - 1; i++) *p++ = '0';
    memcpy(p, digs, (size_t)nd);
    p += nd;
  } else {
    int ip = exp + 1;
    memcpy(p, digs, (size_t)ip);
    p += ip;
    if (ip < nd) {
      *p++ = '.';
      memcpy(p, digs + ip, (size_t)(nd - ip));
      p += nd - ip;
    }
  }
  *p = '\0';
  return (size_t)(p - buf);
}
static size_t sp_mar_ptr_hash(void *ptr) {
  uint64_t h = (uint64_t)(uintptr_t)ptr;
  h = (h ^ (h >> 3)) * 11400714819323198485ULL;
  h ^= h >> 32;
  return (size_t)h;
}
static void sp_mar_links_grow(sp_mar_buf *b) {
  size_t ncap = b->cl ? b->cl * 2 : 32;
  if (ncap < b->cl || ncap > SIZE_MAX / sizeof(sp_mar_link)) sp_oom_die();
  sp_mar_link *nt = (sp_mar_link *)calloc(ncap, sizeof(sp_mar_link));
  if (!nt) sp_oom_die();
  size_t mask = ncap - 1;
  for (size_t i = 0; i < b->cl; i++) {
    if (!b->links[i].ptr) continue;
    size_t j = sp_mar_ptr_hash(b->links[i].ptr) & mask;
    while (nt[j].ptr) j = (j + 1) & mask;
    nt[j] = b->links[i];
  }
  free(b->links);
  b->links = nt;
  b->cl = ncap;
}
/* If `ptr` (object identity; NULL for an identity-less linkable like Float) was
   already written, emit `@id` and return 1; else reserve the next id, return 0. */
static int sp_mar_seen(sp_mar_buf *b, void *ptr) {
  if (!ptr) { b->link_next++; return 0; }
  size_t h = sp_mar_ptr_hash(ptr);
  size_t slot = 0;
  if (b->cl) {
    size_t mask = b->cl - 1;
    slot = h & mask;
    for (; b->links[slot].ptr; slot = (slot + 1) & mask) {
      if (b->links[slot].ptr == ptr) {
        sp_mar_b(b, '@'); sp_mar_long(b, b->links[slot].id);
        return 1;
      }
    }
  }
  int id = b->link_next++;
  if (!b->cl || b->nl >= b->cl / 2) {
    sp_mar_links_grow(b);
    size_t mask = b->cl - 1;
    slot = h & mask;
    while (b->links[slot].ptr) slot = (slot + 1) & mask;
  }
  b->links[slot].ptr = ptr;
  b->links[slot].id = id;
  b->nl++;
  return 0;
}
/* Keep v until the dump ends. */
static void sp_mar_keep(sp_mar_buf *b, sp_RbVal v) {
  if (b->nk == b->ck) {
    size_t nc = b->ck * 2;
    if (nc < b->ck || nc > SIZE_MAX / sizeof(sp_RbVal)) sp_oom_die();
    int first = b->kept == b->kept0;
    sp_RbVal *nv = (sp_RbVal *)realloc(first ? NULL : b->kept, nc * sizeof(sp_RbVal));
    if (!nv) sp_oom_die();
    if (first) memcpy(nv, b->kept0, sizeof b->kept0);
    b->kept = nv;
    b->ck = nc;
  }
  b->kept[b->nk++] = v;
}
/* sp_mar_seen of an object, which the writer keeps. */
static int sp_mar_seen_obj(sp_mar_buf *b, sp_RbVal v) {
  if (sp_mar_seen(b, v.v.p)) return 1;
  if (v.v.p) sp_mar_keep(b, v);
  return 0;
}
static void sp_mar_w_string(sp_mar_buf *b, const char *bytes, size_t len, int binary, void *identity);
/* Is `ptr` written already (sp_mar_seen, without taking an id)? */
static int sp_mar_written(sp_mar_buf *b, void *ptr) {
  if (!ptr || !b->cl) return 0;
  size_t mask = b->cl - 1;
  for (size_t slot = sp_mar_ptr_hash(ptr) & mask; b->links[slot].ptr; slot = (slot + 1) & mask)
    if (b->links[slot].ptr == ptr) return 1;
  return 0;
}
void sp_mar_remember(sp_mar_buf *b, void *ptr) { sp_mar_seen(b, ptr); }
/* A Time, as CRuby's _dump writes it: `Iu:Time`, the record of its UTC civil
   fields (sp_time_mar_parts) with the years past them after it, and the
   instance variables beside the record (nano_num, nano_den, submicro,
   offset, zone). The Time takes its link id after them, as CRuby's does.
   A Time subclass instance's is the same under its class's name, with its
   own instance variables ahead of the Time's (niv of them, which the
   caller writes between the head and the tail). */
static void sp_mar_w_time_head(sp_mar_buf *b, sp_RbVal v, const char *cls, long niv) {
  sp_TimeMar m;
  sp_time_mar_parts(*(const sp_Time *)v.v.p, &m);
  sp_mar_b(b, 'I'); sp_mar_b(b, 'u'); sp_mar_sym(b, cls);
  unsigned char ext[8];
  int ny = 0;
  for (uint64_t y = (uint64_t)m.yext; y; y >>= 8) ext[ny++] = (unsigned char)(y & 0xff);
  sp_mar_long(b, 8 + (ny ? 1 + ny : 0));
  sp_mar_raw(b, (const char *)m.head, 8);
  if (ny) { sp_mar_long(b, ny); sp_mar_raw(b, (const char *)ext, (size_t)ny); }
  sp_mar_long(b, niv + (m.has_nano ? 2 : 0) + (m.nsub ? 1 : 0) + (m.has_off ? 1 : 0) + 1);
}
static void sp_mar_w_time_tail(sp_mar_buf *b, sp_RbVal v) {
  sp_TimeMar m;
  sp_time_mar_parts(*(const sp_Time *)v.v.p, &m);
  if (m.has_nano) {
    sp_mar_sym(b, "nano_num"); sp_mar_w(b, mk_int((sp_int)m.nano_num));
    sp_mar_sym(b, "nano_den"); sp_mar_w(b, mk_int((sp_int)m.nano_den));
  }
  if (m.nsub) { sp_mar_sym(b, "submicro"); sp_mar_w_string(b, (const char *)m.sub, (size_t)m.nsub, 1, NULL); }
  if (m.has_off) { sp_mar_sym(b, "offset"); sp_mar_w(b, mk_int((sp_int)m.off)); }
  sp_mar_sym(b, "zone");
  if (m.zone_nil) sp_mar_b(b, '0');
  else {
    /* (a name in ASCII is US-ASCII, `E` false) */
    size_t zl = strlen(m.zone);
    int ascii = 1;
    for (size_t i = 0; i < zl; i++) if ((unsigned char)m.zone[i] >= 0x80) ascii = 0;
    if (sp_mar_seen(b, (void *)m.zkey)) goto zoned;
    sp_mar_b(b, 'I'); sp_mar_b(b, '"'); sp_mar_bytes(b, m.zone, zl);
    sp_mar_long(b, 1); sp_mar_sym_e(b); sp_mar_b(b, ascii ? 'F' : 'T');
  }
zoned:
  sp_mar_seen(b, v.v.p);
}
static void sp_mar_w_time(sp_mar_buf *b, sp_RbVal v) {
  if (sp_mar_written(b, v.v.p)) { sp_mar_seen(b, v.v.p); return; }
  sp_mar_w_time_head(b, v, "Time", 0);
  sp_mar_w_time_tail(b, v);
}
/* See sp_marshal.h: a builtin subclass instance's record after its own instance variables, the Time's
   (sp_mar_w_time_tail) for a Time subclass's, nothing for any other */
void sp_mar_w_bsub_end(sp_mar_buf *b, sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p) sp_mar_w_time_tail(b, v);
}
/* A Hash: `{` and its pairs, or, with a default value, `}`, the pairs and
   the default after them, as CRuby writes it; a default proc cannot be
   written (CRuby's TypeError). */
/* a Hash's record alone, with no wrapper */
static void sp_mar_w_hash_rec(sp_mar_buf *b, sp_RbVal v) {
  int has_proc = 0;
  sp_RbVal d = sp_marshal_v.hash_default ? sp_marshal_v.hash_default(v, &has_proc) : mk_nil();
  if (has_proc) mar_raise("TypeError", "can't dump hash with default proc");
  SP_GC_ROOT_RBVAL(d);
  sp_mar_b(b, d.tag == SP_TAG_NIL ? '{' : '}');
  sp_int n = sp_json_len_fn(v);
  sp_mar_long(b, n);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal k, val; sp_json_hpair_fn(v, i, &k, &val);
    sp_mar_w(b, k); sp_mar_w(b, val);
  }
  if (d.tag != SP_TAG_NIL) sp_mar_w(b, d);
}
/* the flag of Hash.ruby2_keywords_hash is the ivar :K, as in CRuby */
static int sp_mar_kwflagged(sp_RbVal v) {
  return sp_marshal_v.hash_kwflagged && sp_json_kind_fn(v) == 2 && sp_marshal_v.hash_kwflagged(v);
}
static void sp_mar_w_kwflag(sp_mar_buf *b) { sp_mar_sym(b, "K"); sp_mar_b(b, 'T'); }
/* (a Hash in the identity mode is the record of Hash as a user class, `C:Hash`, as CRuby writes it) */
static void sp_mar_w_hash(sp_mar_buf *b, sp_RbVal v) {
  int kw = sp_mar_kwflagged(v);
  if (kw) sp_mar_b(b, 'I');
  if (sp_poly_hash_ident(v)) { sp_mar_b(b, 'C'); sp_mar_sym(b, "Hash"); }
  sp_mar_w_hash_rec(b, v);
  if (kw) { sp_mar_long(b, 1); sp_mar_w_kwflag(b); }
}
static void sp_mar_w_string(sp_mar_buf *b, const char *bytes, size_t len, int binary, void *identity);

static void sp_mar_w_range_bound(sp_mar_buf *b, sp_RbVal end, int symbol_name) {
  if (symbol_name && end.tag != SP_TAG_NIL) {
    /* A Symbol bound is written as a String record. Its spelling shares no
       object link with the String returned by Symbol#name. */
    sp_String *name = end.v.p;
    sp_mar_w_string(b, name->data, (size_t)name->len, name->binary, NULL);
    return;
  }
  sp_mar_w(b, end);
}

/* A Range (Integer, Float or String), as CRuby writes one: an `o` record of
   class Range with its exclude-end flag and its two ends, in that order. An
   absent end (beginless, endless) is nil. Each kind reads its own layout:
   an Integer Range flags an absent end (nobeg / noend) and keeps a
   Float end beside an Integer begin in fend; a Float Range records which
   ends it was written without, or as Integers (sp_types.h); a String Range
   writes its endpoint handles and holds NULL for an absent end. */
static void sp_mar_w_range_as(sp_mar_buf *b, sp_RbVal v, const char *nm);
static void sp_mar_w_range(sp_mar_buf *b, sp_RbVal v) { sp_mar_w_range_as(b, v, "Range"); }
/* (nm: the class the record names, Range or a subclass of it the program's) */
static void sp_mar_w_range_as(sp_mar_buf *b, sp_RbVal v, const char *nm) {
  sp_RbVal bg = mk_nil(), ed = mk_nil();
  int excl, symbol_names = 0;
  SP_GC_ROOT_RBVAL(bg); SP_GC_ROOT_RBVAL(ed);
  if (v.cls_id == SP_BUILTIN_STR_RANGE) {
    sp_StrRange s = sp_srange_value(v.v.p);
    if (s.first) bg = mk_strbuf(s.first);
    if (s.last) ed = mk_strbuf(s.last);
    excl = s.excl != 0;
    symbol_names = s.sym;
  }
  else if (v.cls_id == SP_BUILTIN_TIME_RANGE) {
    const sp_TimeRange *t = (const sp_TimeRange *)v.v.p;
    bg = sp_trange_begin_v(t);
    ed = sp_trange_end_v(t);
    excl = t->excl != 0;
  }
  else if (v.cls_id == SP_BUILTIN_FLOAT_RANGE) {
    sp_FloatRange *f = (sp_FloatRange *)v.v.p;
    if (!(f->omitted & 1)) bg = (f->omitted & SP_FRANGE_INT_BEGIN) ? mk_int((sp_int)f->first) : mk_float(f->first);
    if (!(f->omitted & 2)) ed = (f->omitted & SP_FRANGE_INT_END) ? mk_int((sp_int)f->last) : mk_float(f->last);
    excl = f->excl != 0;
  }
  else {
    sp_Range *q = (sp_Range *)v.v.p;
    if (!q->nobeg) bg = mk_int(q->first);
    if (q->fe) ed = mk_float(q->fend);
    else if (!q->noend) ed = mk_int(q->last);
    excl = sp_range_excl_end(*q) != 0;
  }
  sp_mar_b(b, 'o'); sp_mar_sym(b, nm); sp_mar_long(b, 3);
  sp_mar_sym(b, "excl"); sp_mar_w(b, mk_bool(excl));
  sp_mar_sym(b, "begin"); sp_mar_w_range_bound(b, bg, symbol_names);
  sp_mar_sym(b, "end"); sp_mar_w_range_bound(b, ed, symbol_names);
}
/* An Integer: a Fixnum record `i` while it fits CRuby's 31-bit marshal
   Fixnum (-2**30 ... 2**30 - 1), else the Bignum record `l` -- a sign, a
   count of 16-bit words and the magnitude's bytes, least significant first --
   as CRuby writes a Fixnum past that range. The value takes a link id, as
   the loader gives one to every `l` it reads. */
static void sp_mar_w_int(sp_mar_buf *b, sp_int n) {
  int64_t w = (int64_t)n;
  if (w >= -((int64_t)1 << 30) && w < ((int64_t)1 << 30)) { sp_mar_b(b, 'i'); sp_mar_long(b, (long)n); return; }
  sp_mar_seen(b, NULL);
  uint64_t m = w < 0 ? (uint64_t)0 - (uint64_t)w : (uint64_t)w;
  size_t nbytes = 0;
  for (uint64_t t = m; t; t >>= 8) nbytes++;
  size_t nwords = (nbytes + 1) / 2;
  sp_mar_b(b, 'l'); sp_mar_b(b, w < 0 ? '-' : '+'); sp_mar_long(b, (long)nwords);
  for (size_t i = 0; i < nwords * 2; i++) sp_mar_b(b, (unsigned char)(i < 8 ? m >> (8 * i) : 0));
}
static void sp_mar_w_string(sp_mar_buf *b, const char *bytes, size_t len, int binary, void *identity) {
  if (sp_mar_seen(b, identity)) return;
  if (!binary) sp_mar_b(b, 'I');
  sp_mar_b(b, '"'); sp_mar_bytes(b, bytes, len);
  if (!binary) { sp_mar_long(b, 1); sp_mar_sym_e(b); sp_mar_b(b, 'T'); }
}
/* An exception, as CRuby writes one: `o`, its class, then `mesg` (the
   message, nil when none was given) and `bt` (the backtrace set on it, else
   nil). `nivar` more ivars follow: a user subclass's own, written by its
   sp_marshal_obj_dump arm. */
void sp_mar_w_exc_head(sp_mar_buf *b, const char *cls, void *p, long nivar) {
  sp_Exception *e = (sp_Exception *)p;
  const char *m = sp_exc_msg_text(e);
  sp_mar_b(b, 'o'); sp_mar_sym(b, cls); sp_mar_long(b, 2 + nivar);
  sp_mar_sym(b, "mesg");
  if (m) sp_mar_w_string(b, m, sp_str_byte_len(m), sp_str_is_binary(m), e->msg_h ? e->msg_h : m == e->msg ? (void *)m : NULL);
  else sp_mar_b(b, '0');
  sp_mar_sym(b, "bt"); { sp_StrArray *bt = sp_exc_backtrace(e); sp_mar_w(b, bt ? sp_box_str_array(bt) : mk_nil()); }
}
void sp_mar_w_userdef(sp_mar_buf *b, const char *cls, sp_RbVal str) {
  if (str.tag != SP_TAG_OBJ || str.cls_id != SP_BUILTIN_STRBUF) mar_raise("TypeError", "_dump() must return string");
  sp_String *h = (sp_String *)str.v.p;
  int bin = h && h->binary;
  if (!bin) sp_mar_b(b, 'I');
  sp_mar_b(b, 'u'); sp_mar_sym(b, cls);
  sp_mar_bytes(b, h ? h->data : "", h ? (size_t)h->len : 0);
  if (!bin) { sp_mar_long(b, 1); sp_mar_sym_e(b); sp_mar_b(b, h && h->ascii_name ? 'F' : 'T'); }
}
void sp_mar_w_link(sp_mar_buf *b, void *p) {
  if (!sp_mar_written(b, p)) sp_mar_seen(b, p);
}
void sp_mar_w_body(sp_mar_buf *b, sp_RbVal v) {
  if (sp_json_kind_fn(v) == 2) { sp_mar_w_hash(b, v); return; }
  sp_mar_b(b, '['); sp_int n = sp_json_len_fn(v); sp_mar_long(b, n);
  for (sp_int i = 0; i < n; i++) sp_mar_w(b, sp_json_aref_fn(v, i));
}
/* The head of a builtin subclass instance's record, as CRuby writes it:
   `I` when ivars follow, `C`, the class, the builtin's body, and the count
   of the ivars after it, which the caller writes. A String's body is its
   bytes (`"`), and its encoding is one more ivar, `:E` true, written first
   unless the String is binary; an Array's or a Hash's is its elements. */
void sp_mar_w_bsub(sp_mar_buf *b, const char *nm, sp_RbVal v, long niv) {
  /* a Range subclass instance is an `o` record of its class, as CRuby
     writes it: the Range's three ends, and its instance variables around
     it (`I`), which the caller writes */
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE)) {
    if (niv) sp_mar_b(b, 'I');
    sp_mar_w_range_as(b, v, nm);
    if (niv) sp_mar_long(b, niv);
    return;
  }
  /* a Time subclass instance is the `u` record of its class (sp_mar_w_time_head), its ivars ahead of the
     Time's, which sp_mar_w_bsub_end writes after them */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p) {
    sp_mar_w_time_head(b, v, nm, niv);
    return;
  }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF) {
    sp_String *h = (sp_String *)v.v.p;
    int bin = h && h->binary;
    long tot = niv + (bin ? 0 : 1);
    if (tot) sp_mar_b(b, 'I');
    sp_mar_b(b, 'C'); sp_mar_sym(b, nm);
    sp_mar_b(b, '"'); sp_mar_bytes(b, h ? h->data : "", h ? (size_t)h->len : 0);
    if (tot) sp_mar_long(b, tot);
    if (!bin) { sp_mar_sym_e(b); sp_mar_b(b, 'T'); }
    return;
  }
  /* (the flag is one more ivar, ahead of those the caller writes, under the one `I`) */
  int kw = sp_mar_kwflagged(v);
  if (niv + kw) sp_mar_b(b, 'I');
  sp_mar_b(b, 'C'); sp_mar_sym(b, nm);
  if (kw) sp_mar_w_hash_rec(b, v);
  else sp_mar_w_body(b, v);
  if (niv + kw) sp_mar_long(b, niv + kw);
  if (kw) sp_mar_w_kwflag(b);
}
/* `/`, the source and the options byte, in an `I` with the encoding as a String's: none for a BINARY one */
void sp_mar_w_regexp(sp_mar_buf *b, const char *src, size_t len, int opts, int enc) {
  if (enc != 2) sp_mar_b(b, 'I');
  sp_mar_b(b, '/'); sp_mar_bytes(b, src, len);
  sp_mar_b(b, (unsigned char)opts);
  if (enc != 2) sp_mar_long(b, 1);
  if (enc < 2) { sp_mar_sym_e(b); sp_mar_b(b, enc == 1 ? 'T' : 'F'); }
  else if (enc > 2) {
    const char *name = enc == 3 ? "EUC-JP" : "Windows-31J";
    sp_mar_sym(b, "encoding");
    sp_mar_w_string(b, name, strlen(name), 1, (void *)name);
  }
}
void sp_mar_w_plain_head(sp_mar_buf *b, const char *cls, long nivar) {
  sp_mar_b(b, 'o'); sp_mar_sym(b, cls); sp_mar_long(b, nivar);
}
static void sp_mar_w_value(sp_mar_buf *b, sp_RbVal v);
void sp_mar_w(sp_mar_buf *b, sp_RbVal v) {
  sp_int left = b->left;
  if (left == 0) mar_raise("ArgumentError", "exceed depth limit");
  if (left > 0) b->left = left - 1;
  sp_mar_w_value(b, v);
  b->left = left;
}
static void sp_mar_w_value(sp_mar_buf *b, sp_RbVal v) {
  /* an Array or Hash subclass instance, boxed as its builtin (#7449): its
     class's own record, `C` with the class, the builtin's body and the ivars
     (sp_marshal_v.obj_dump), so it loads back as an instance of the class */
  if (v.tag == SP_TAG_OBJ && sp_bsub_cls_fn) {
    int k = sp_bsub_cls_fn(v);
    if (k >= 0) {
      /* (a Time subclass instance takes its link id after its record, sp_mar_w_time_tail) */
      if (v.cls_id == SP_BUILTIN_TIME ? sp_mar_written(b, v.v.p) && sp_mar_seen(b, v.v.p) : sp_mar_seen_obj(b, v)) return;
      if (v.cls_id == SP_BUILTIN_TIME) sp_mar_keep(b, v);
      if (!sp_marshal_v.obj_dump || !sp_marshal_v.obj_dump(b, k, v.v.p))
        mar_raise("TypeError", "no marshal_dump is defined for this object");
      return;
    }
  }
  switch (v.tag) {
    case SP_TAG_NIL:  sp_mar_b(b, '0'); break;
    case SP_TAG_BOOL: sp_mar_b(b, v.v.b ? 'T' : 'F'); break;
    case SP_TAG_INT:  sp_mar_w_int(b, v.v.i); break;
    case SP_TAG_FLT: {
      /* a Float CRuby keeps as a flonum (its bits' 62..60 field 3 or 4, or
         +0.0) is one object per value, so a repeat of it is a link; any other
         Float is its own heap object. +0.0 keys as the one pattern in that
         range that is no flonum. */
      uint64_t fb; double fd = (double)v.v.f; memcpy(&fb, &fd, sizeof fb);
      unsigned fe = (unsigned)(fb >> 60) & 7;
      int flonum = fb == 0 || ((fe == 3 || fe == 4) && fb != 0x3000000000000000ull);
      if (sp_mar_seen(b, flonum ? (void *)(uintptr_t)(fb ? fb : 0x3000000000000000ull) : NULL)) break;
      sp_mar_b(b, 'f');
      char fbuf[64];
      size_t flen = sp_mar_float_str((sp_float)v.v.f, fbuf);
      sp_mar_bytes(b, fbuf, flen);
      break;
    }
    case SP_TAG_SYM: {
      if (sp_sym_name_fn) {
        const char *sn = sp_sym_name_fn((sp_sym)v.v.i);
        sp_mar_sym_n(b, sn, sp_str_byte_len(sn));
      } else {
        sp_mar_sym_n(b, "", 0);
      }
      break;
    }
    case SP_TAG_OBJ:
      if (v.cls_id == SP_BUILTIN_STRBUF) {
        sp_String *h = (sp_String *)v.v.p;
        if (h) sp_mar_keep(b, v);
        sp_mar_w_string(b, h ? h->data : "", h ? (size_t)h->len : 0, h && h->binary, h);
      }
      else if (v.cls_id == SP_BUILTIN_COMPLEX) {
        if (sp_mar_seen_obj(b, v)) break;
        const sp_Complex *c = (const sp_Complex *)v.v.p;
        sp_mar_b(b, 'U'); sp_mar_sym(b, "Complex");
        sp_mar_seen(b, NULL);
        sp_mar_b(b, '['); sp_mar_long(b, 2);
        /* each part as its own kind, as CRuby writes it: an Integer part as
           an Integer, so Complex(1, 2) loads back as (1+2i), eql? to it */
        sp_RbVal re = sp_mar_cplx_part(c, 0); SP_GC_ROOT_RBVAL(re);
        sp_mar_w(b, re);
        sp_RbVal im = sp_mar_cplx_part(c, 1); SP_GC_ROOT_RBVAL(im);
        sp_mar_w(b, im);
      }
      else if (v.cls_id == SP_BUILTIN_RATIONAL) {
        if (sp_mar_seen_obj(b, v)) break;
        sp_int *q = (sp_int *)v.v.p;  /* sp_Rational = {num, den} */
        sp_mar_b(b, 'U'); sp_mar_sym(b, "Rational");
        sp_mar_seen(b, NULL);
        sp_mar_b(b, '['); sp_mar_long(b, 2);
        sp_mar_w(b, mk_int(q[0])); sp_mar_w(b, mk_int(q[1]));
      }
      else if (v.cls_id == SP_BUILTIN_ADDRINFO && sp_marshal_v.addrinfo_dump) {
        if (sp_mar_seen_obj(b, v)) break;
        /* (made for this dump: the link table has its Array and Strings by address) */
        sp_RbVal d = sp_marshal_v.addrinfo_dump(v); sp_mar_keep(b, d);
        sp_mar_b(b, 'U'); sp_mar_sym(b, "Addrinfo");
        sp_mar_w(b, d);
      }
      else if (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE ||
               v.cls_id == SP_BUILTIN_TIME_RANGE) {
        if (sp_mar_seen_obj(b, v)) break;
        sp_mar_w_range(b, v);
      }
      else if (v.cls_id == SP_BUILTIN_TIME && v.v.p) { sp_mar_keep(b, v); sp_mar_w_time(b, v); }
      else {
        int kind = sp_json_kind_fn ? sp_json_kind_fn(v) : 0;
        if (kind == 1) {  /* array */
          if (sp_mar_seen_obj(b, v)) break;
          sp_mar_w_body(b, v);
        }
        else if (kind == 2) {  /* hash */
          if (sp_mar_seen_obj(b, v)) break;
          sp_mar_w_hash(b, v);
        }
        else if (v.cls_id == SP_BUILTIN_EXCEPTION) {
          if (sp_mar_seen_obj(b, v)) break;
          if (sp_marshal_v.exceptions && sp_marshal_v.obj_dump && sp_marshal_v.obj_dump(b, v.cls_id, v.v.p)) break;
          sp_mar_w_exc_head(b, sp_exc_class_name((sp_Exception *)v.v.p), v.v.p, 0);
        }
        else if (v.cls_id >= 0) {  /* user object */
          if (sp_mar_seen_obj(b, v)) break;
          if (!sp_marshal_v.obj_dump || !sp_marshal_v.obj_dump(b, v.cls_id, v.v.p))
            mar_raise("TypeError", "no marshal_dump is defined for this object");
        }
        else if (sp_marshal_v.plain_dump && v.v.p &&
                 (v.cls_id == SP_BUILTIN_REGEX || v.cls_id == SP_BUILTIN_OBJECT || v.cls_id == SP_BUILTIN_BASIC_OBJECT)) {
          if (sp_mar_seen(b, v.v.p)) break;
          sp_marshal_v.plain_dump(b, v);
        }
        /* (a builtin the format has no record for: CRuby's words, naming its class) */
        else mar_raise("TypeError", sp_sprintf("no _dump_data is defined for class %s", sp_poly_class_name(v)));
      }
      break;
    case SP_TAG_BIGINT: {
      if (sp_mar_seen_obj(b, v)) break;
      sp_Bigint *bg = (sp_Bigint *)v.v.p;
      size_t blen = sp_bigint_byte_len(bg);
      if (blen > SIZE_MAX - 2) sp_oom_die();
      size_t cap = blen + 1;
      unsigned char sbuf[64];
      unsigned char *buf = cap + 1 <= sizeof sbuf ? sbuf : (unsigned char *)malloc(cap + 1);
      if (!buf) sp_oom_die();
      size_t nbytes = sp_bigint_to_le_bytes(bg, buf, cap);
      size_t nwords = (nbytes + 1) / 2; if (nwords == 0) nwords = 1;
      size_t outbytes = nwords * 2;
      if (outbytes > nbytes) memset(buf + nbytes, 0, outbytes - nbytes);
      sp_mar_b(b, 'l');
      sp_mar_b(b, sp_bigint_sign(bg) < 0 ? '-' : '+');
      sp_mar_long(b, (long)nwords);
      sp_mar_raw(b, (const char *)buf, outbytes);  /* LE, padded */
      if (buf != sbuf) free(buf);
      break;
    }
    case SP_TAG_CLASS: {
      /* (an id is no heap address: odd, so no object's link takes it) */
      void *key = v.cls_id == SP_CLASS_BY_NAME ? (void *)v.v.s : (void *)(uintptr_t)(((uint64_t)(uint32_t)v.v.i << 3) | 1);
      if (sp_mar_seen(b, key)) break;
      sp_mar_keep(b, v);
      if (!sp_marshal_v.cls_name) mar_raise("TypeError", "unsupported value for Marshal.dump");
      int mod = 0;
      const char *shown = "";
      const char *cn = sp_marshal_v.cls_name(v, &mod, &shown);
      if (!cn) mar_raise("TypeError", sp_sprintf("can't dump anonymous %s %s", mod ? "module" : "class", shown));
      sp_mar_b(b, mod ? 'm' : 'c');
      sp_mar_bytes(b, cn, sp_str_byte_len(cn));
      break;
    }
    default:
      mar_raise("TypeError", "unsupported value for Marshal.dump");
  }
}
/* The writers at work, in each thread, as sp_mar_active has the readers;
   the lock is for both lists. */
static sp_mar_buf *sp_mar_writers = NULL;
#ifdef SP_THREADS
static pthread_mutex_t sp_mar_lock = PTHREAD_MUTEX_INITIALIZER;
#define SP_MAR_LOCK()   sp_mutex_rt_lock(&sp_mar_lock)
#define SP_MAR_UNLOCK() sp_mutex_rt_unlock(&sp_mar_lock)
#else
#define SP_MAR_LOCK()   ((void)0)
#define SP_MAR_UNLOCK() ((void)0)
#endif
/* Free a writer's heap buffers (output bytes, symbol table, object-link table)
   and the writer struct itself. */
static void sp_mar_buf_done(sp_mar_buf *b) {
  SP_MAR_LOCK();
  for (sp_mar_buf **pp = &sp_mar_writers; *pp; pp = &(*pp)->prev)
    if (*pp == b) { *pp = b->prev; break; }
  SP_MAR_UNLOCK();
  if (b->kept != b->kept0) free(b->kept);
  free(b->wsyms);
  free(b->sym_pool);
  free(b->p);
  free(b->links);
  free(b);
}
const char *sp_marshal_dump(sp_RbVal v) { return sp_marshal_dump_limit(v, mk_nil()); }
const char *sp_marshal_dump_limit(sp_RbVal v, sp_RbVal limit) {
  sp_int left = limit.tag == SP_TAG_INT ? limit.v.i : -1;
  SP_GC_ROOT_RBVAL(v);   /* obj_dump / hash_default / final string allocation may GC */
  /* A raise inside the dump (unsupported object, default-proc Hash, singleton,
     anonymous class) longjmps past normal cleanup. Heap-allocate the writer
     after sp_exc_arm through a volatile pointer so its fields have allocated
     storage duration across setjmp/longjmp, -O2 cannot clobber the pointer,
     and a SystemStackError from sp_exc_arm leaks nothing. */
  sp_mar_buf *volatile b = NULL;
  int nroots = sp_gc_nroots;
  jmp_buf jb;
  if (setjmp(jb) == 0) {
    sp_exc_arm(jb);
    sp_mar_buf *w = (sp_mar_buf *)calloc(1, sizeof *w);
    if (!w) sp_oom_die();
    w->kept = w->kept0; w->ck = sizeof w->kept0 / sizeof *w->kept0;
    SP_MAR_LOCK();
    w->prev = sp_mar_writers; sp_mar_writers = w;
    SP_MAR_UNLOCK();
    b = w;
    w->left = left;
    sp_mar_b(w, 4); sp_mar_b(w, 8);  /* major.minor = 4.8 */
    sp_mar_w(w, v);
    char *out = sp_str_alloc_raw(w->len + 1);
    memcpy(out, w->p, w->len); out[w->len] = 0;
    sp_str_set_len(out, w->len);
    /* a marshalled stream is bytes, and CRuby names it ASCII-8BIT: without the
       tag #length counts UTF-8 units over binary data and [] slices by them */
    sp_str_mark_binary(out);
    sp_exc_disarm();
    sp_mar_buf_done(w);
    return out;
  }
  const char *cls = sp_exc_cur_cls(), *msg = sp_exc_cur_msg();
  void *obj = sp_exc_cur_obj();
  sp_exc_disarm();
  sp_gc_nroots = nroots;   /* the dump's own roots unwound with it */
  if (b) sp_mar_buf_done(b);
  sp_fiber_reraise(cls, msg, obj);
  return "";
}

/* ---- load ---- */
/* the objects whose records are being read, the innermost first */
typedef struct sp_mar_open_s { long id; struct sp_mar_open_s *prev; } sp_mar_open;
typedef struct sp_mar_rd_s {
  const char *s; size_t pos, len;
  sp_sym *syms; int nsym, csym;       /* symbol-link table (`;`) */
  sp_RbVal *objs; int nobj, cobj;     /* object-link table (`@`) */
  /* typed copies made of a loaded container (sp_mar_memo_get) */
  void **mk_src, **mk_dst; int *mk_kind, *mk_id, *mk_uses; int nmk, cmk;
  sp_mar_boxfn *mk_bx;                /* each copy's boxer (sp_mar_memo_put) */
  int fixing;                         /* sp_mar_memo_fix runs: the copies are made */
  /* each user object the load set ivars of, with the name/value pairs it
     set them from (sp_mar_memo_fix sets a pair of the container again) */
  sp_RbVal *ob_v, *ob_iv; const char **ob_cn; char *ob_rec; int nob, cob;   /* ob_rec: a Struct's record, whose names have no `@` */
  int *mk_tab; int mk_tabsz;          /* open-addressed index into mk_*, -1 empty */
  int *nlink;                         /* `@` links read to each object */
  sp_mar_each_fn each; void *each_ctx;  /* sp_marshal_load_each */
  /* a stream's reader (sp_marshal_load_io): `s` is then buf, the bytes read so far, and fill reads on */
  sp_mar_fill_fn fill; void *io; char *buf; size_t cbuf;
  sp_mar_open *open;
  sp_mar_open *filling;               /* the containers whose elements are being read, the innermost first */
  int ident_next;                     /* the next Hash record is of a `C:Hash`: made in the identity mode before its pairs */
  int *mk_part, npart;                /* copies made of such a Hash (sp_mar_memo_refill) */
  const void **part_src;              /* ... and those Hashes, while the refill runs */
  const sp_Fiber *owner;              /* the fiber this load runs in (sp_mar_own) */
  struct sp_mar_rd_s *prev;           /* enclosing load, for a reentrant one */
} sp_mar_rd;
/* The object-link table holds every object built so far, so a `@` back-
   reference can return it -- and it is a malloc array, which the collector
   does not walk. Without this the parse is a long run of allocations with its
   own results reachable from nothing: under a minor mark they are freed and
   the next back-reference reads a corpse. Published here and marked through
   the collector's globals hook, which is the same treatment the regex globals
   get. Reentrant loads chain through `prev`, and so do the loads other
   threads run at the same time: one list for the process, which the
   collector walks whole. A reader is linked and unlinked under this lock,
   and leaves by unlinking itself, not by setting the head back to its
   prev, which dropped (or brought back, freed) another thread's reader
   (#11845). Nothing in the locked regions allocates, so no thread waits
   there on a collection. */
static sp_mar_rd *sp_mar_active = NULL;
void sp_marshal_mark_active(void) {
  for (sp_mar_rd *r = sp_mar_active; r; r = r->prev) {
    if (!r->fill) sp_mark_string(r->s);
    for (int i = 0; i < r->nobj; i++) sp_mark_rbval(r->objs[i]);
    for (int i = 0; i < r->nob; i++) { sp_mark_rbval(r->ob_v[i]); sp_mark_rbval(r->ob_iv[i]); }
  }
  for (sp_mar_buf *b = sp_mar_writers; b; b = b->prev)
    for (size_t i = 0; i < b->nk; i++) sp_mark_rbval(b->kept[i]);
}
/* The bytes left to read, n at least: the record asks for them, and data that ends before raises as in CRuby. A stream
   first reads what it lacks of them, and no more: the byte after the value is the next reader's. */
static size_t sp_mar_need(sp_mar_rd *r, size_t n, int byte) {
  size_t have = r->pos < r->len ? r->len - r->pos : 0;
  if (have >= n) return have;
  if (!r->fill) mar_raise("ArgumentError", "marshal data too short");
  if (byte && have + 1 == n) {
    if (r->len == r->cbuf) {
      size_t nc = r->cbuf ? r->cbuf * 2 : 256;
      char *nb = (char *)realloc(r->buf, nc);
      if (!nb) sp_oom_die();
      r->s = r->buf = nb; r->cbuf = nc;
    }
    if (r->fill(r->io, r->buf + r->len, 1) != 1) mar_raise("EOFError", "end of file reached");
    r->len++;
    return n;
  }
  /* (a piece at a time: the count is the stream's word, which may be wrong) */
  while (have < n) {
    size_t want = n - have < 65536 ? n - have : 65536;
    if (r->cbuf - r->len < want) {
      size_t nc = r->cbuf * 2 > r->len + want ? r->cbuf * 2 : r->len + want;
      char *nb = (char *)realloc(r->buf, nc);
      if (!nb) sp_oom_die();
      r->s = r->buf = nb; r->cbuf = nc;
    }
    sp_int got = r->fill(r->io, r->buf + r->len, (sp_int)want);
    if (got < (sp_int)want) mar_raise("ArgumentError", "marshal data too short");
    r->len += want; have += want;
  }
  return have;
}
/* ... of what a length counts: a stream that ends in it is data too short, where one with no byte of a record is at its
   end */
static size_t sp_mar_avail(sp_mar_rd *r, size_t n) { return sp_mar_need(r, n, 0); }
static unsigned char sp_mar_rb(sp_mar_rd *r) { return sp_mar_need(r, 1, 1) ? (unsigned char)r->s[r->pos++] : 0; }
/* the next byte, left to be read; 0 at the end */
static int sp_mar_peek(sp_mar_rd *r) { return sp_mar_need(r, 1, 1) ? (unsigned char)r->s[r->pos] : 0; }
/* a byte of a count, which must be there */
static unsigned char sp_mar_rb_ck(sp_mar_rd *r) { return sp_mar_rb(r); }
static long sp_mar_rlong(sp_mar_rd *r) {
  int c = (signed char)sp_mar_rb_ck(r);
  if (c == 0) return 0;
  if (c > 0) {
    if (4 < c && c < 128) return (long)c - 5;
    long x = 0;
    for (int i = 0; i < c && i < (int)sizeof(long); i++) x |= (long)sp_mar_rb_ck(r) << (8 * i);
    return x;
  }
  if (-129 < c && c < -4) return (long)c + 5;
  c = -c;
  long x = -1;
  for (int i = 0; i < c && i < (int)sizeof(long); i++) {
    x &= ~((long)0xff << (8 * i));
    x |= (long)sp_mar_rb_ck(r) << (8 * i);
  }
  return x;
}
/* sp_mar_rlong of a count that must be there: CRuby's ArgumentError where the stream ends in it */
static long sp_mar_rcount(sp_mar_rd *r) {
  if (r->fill) return sp_mar_rlong(r);
  int c = r->pos < r->len ? (signed char)r->s[r->pos] : 0;
  size_t more = c >= -4 && c <= 4 ? (size_t)(c < 0 ? -c : c) : 0;
  if (r->pos >= r->len || r->len - r->pos - 1 < more) mar_raise("ArgumentError", "marshal data too short");
  return sp_mar_rlong(r);
}
/* The length of the bytes that follow it, and the count of elements that do */
static long sp_mar_rlen(sp_mar_rd *r) {
  long n = sp_mar_rcount(r);
  if (n < 0 && r->fill) mar_raise("ArgumentError", sp_sprintf("negative length %ld given", n));
  if (n < 0) mar_raise("ArgumentError", "negative string size (or size too big)");
  return n;
}
static long sp_mar_relems(sp_mar_rd *r) {
  long n = sp_mar_rlong(r);
  if (n < 0) mar_raise("ArgumentError", "negative length");
  return n;
}
static char *sp_mar_rstr(sp_mar_rd *r, long n) {
  size_t want = (size_t)n;
  size_t avail = sp_mar_avail(r, want);
  size_t take = want < avail ? want : avail;
  char *out = sp_str_alloc_raw(take + 1);
  if (take > 0) {
    memcpy(out, r->s + r->pos, take);
    r->pos += take;
  }
  out[take] = 0;
  sp_str_set_len(out, take);
  return out;
}
/* Reserve the next object-link id (nil placeholder so a self-ref resolves). */
static int sp_mar_reg(sp_mar_rd *r) {
  if (r->nobj >= r->cobj) {
    size_t nc = r->cobj ? (size_t)r->cobj * 2 : 16;
    if (nc > (size_t)INT_MAX || nc > SIZE_MAX / sizeof(sp_RbVal)) sp_oom_die();
    sp_RbVal *no = (sp_RbVal *)realloc(r->objs, sizeof(sp_RbVal) * nc);
    if (!no) sp_oom_die();
    r->objs = no;
    int *nl = (int *)realloc(r->nlink, sizeof(int) * nc);
    if (!nl) sp_oom_die();
    memset(nl + r->cobj, 0, sizeof(int) * (nc - (size_t)r->cobj));
    r->nlink = nl;
    r->cobj = (int)nc;
  }
  int id = r->nobj; r->objs[r->nobj++] = mk_nil(); return id;
}
static sp_sym mar_intern(const char *name) { return sp_marshal_v.sym_intern ? sp_marshal_v.sym_intern(name) : 0; }
static sp_RbVal sp_mar_r(sp_mar_rd *r);
static sp_RbVal sp_mar_r0(sp_mar_rd *r);
/* An object whose ivars the load set from the pairs iv: kept while the load
   runs, for sp_mar_memo_fix (cn NULL: a bare Object or BasicObject) */
static void sp_mar_ob_note(sp_mar_rd *r, sp_RbVal v, sp_RbVal iv, const char *cn, int rec) {
  if (v.tag != SP_TAG_OBJ || iv.tag != SP_TAG_OBJ) return;
  if (r->nob == r->cob) {
    int nc = r->cob ? r->cob * 2 : 8;
    sp_RbVal *nv = (sp_RbVal *)realloc(r->ob_v, sizeof(sp_RbVal) * (size_t)nc);
    if (nv) r->ob_v = nv;
    sp_RbVal *ni = (sp_RbVal *)realloc(r->ob_iv, sizeof(sp_RbVal) * (size_t)nc);
    if (ni) r->ob_iv = ni;
    const char **nn = (const char **)realloc(r->ob_cn, sizeof(char *) * (size_t)nc);
    if (nn) r->ob_cn = nn;
    char *nr = (char *)realloc(r->ob_rec, (size_t)nc);
    if (nr) r->ob_rec = nr;
    if (!nv || !ni || !nn || !nr) sp_oom_die();
    r->cob = nc;
  }
  r->ob_rec[r->nob] = (char)rec;
  r->ob_v[r->nob] = v; r->ob_iv[r->nob] = iv; r->ob_cn[r->nob] = cn; r->nob++;
}
/* `C`: an instance of a user subclass of Array or Hash (#7449), its class,
   the builtin's record, and with `ivars` (an `I` around it) the ivars after
   it. The class's generated loader (sp_marshal_v.obj_load, as for an `o`
   object) makes the instance, which takes the record's link id before the
   elements are read, so one that holds itself loads holding itself; the
   elements go into its builtin through the kind's own push or store, and
   the loader then sets the ivars by name. */
static sp_RbVal sp_mar_r_bsub(sp_mar_rd *r, int ivars) {
  sp_RbVal clssym = sp_mar_r0(r);
  const char *cn = (clssym.tag == SP_TAG_SYM && sp_sym_name_fn) ? sp_sym_name_fn((sp_sym)clssym.v.i) : "";
  /* `C:Hash` is a Hash in the identity mode (sp_mar_w_hash): its record, made one; of its ivars only the flag
     of Hash.ruby2_keywords_hash is kept, as a plain Hash's */
  if (!strcmp(cn, "Hash") && (sp_mar_peek(r) == '{' || sp_mar_peek(r) == '}')) {
    r->ident_next = 1;
    sp_RbVal h = sp_mar_r(r); SP_GC_ROOT_RBVAL(h);
    long n = ivars ? sp_mar_rlong(r) : 0;
    for (long i = 0; i < n; i++) {
      sp_RbVal k = sp_mar_r0(r); SP_GC_ROOT_RBVAL(k);
      sp_RbVal val = sp_mar_r(r);
      if (sp_marshal_v.hash_kwflag && k.tag == SP_TAG_SYM && sp_sym_name_fn && val.tag == SP_TAG_BOOL && val.v.b &&
          !strcmp(sp_sym_name_fn((sp_sym)k.v.i), "K"))
        sp_marshal_v.hash_kwflag(h);
    }
    return h;
  }
  sp_RbVal iv = sp_marshal_v.arr_new(); SP_GC_ROOT_RBVAL(iv);
  int ok = 0;
  sp_RbVal v = sp_marshal_v.obj_load ? sp_marshal_v.obj_load(cn, mk_nil(), iv, &ok) : mk_nil();
  if (!ok || !sp_bsub_cls_fn || sp_bsub_cls_fn(v) < 0) mar_raise("ArgumentError", "undefined class/module in Marshal.load");
  SP_GC_ROOT_RBVAL(v);
  int kind = sp_json_kind_fn ? sp_json_kind_fn(v) : 0;
  int str = v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF;
  unsigned char t = sp_mar_rb(r);
  if (!((t == '[' && kind == 1) || (t == '{' && kind == 2) || (t == '"' && str)))
    mar_raise("ArgumentError", "dump format error (user class)");
  int id = sp_mar_reg(r);
  r->objs[id] = v;
  long len = str ? sp_mar_rlen(r) : sp_mar_relems(r);
  if (str) {
    /* a String subclass's bytes, binary until an `:E` ivar says text */
    if ((size_t)len > sp_mar_avail(r, (size_t)len)) mar_raise("ArgumentError", "marshal data too short");
    sp_String *h = (sp_String *)v.v.p;
    sp_String_force_encoding(h, 1);
    h->len = 0;
    sp_fd_append_len(h, r->s + r->pos, (int64_t)len);
    r->pos += (size_t)len;
  }
  else {
    sp_mar_open fill = { id, r->filling };
    r->filling = &fill;
    for (long i = 0; i < len; i++) {
      if (kind == 1) sp_marshal_v.any_push(v, sp_mar_r(r));
      else { sp_RbVal k = sp_mar_r(r); SP_GC_ROOT_RBVAL(k); sp_marshal_v.hash_set(v, k, sp_mar_r(r)); }
    }
    r->filling = fill.prev;
  }
  long n = ivars ? sp_mar_rlong(r) : 0;
  for (long i = 0; i < n; i++) {
    sp_RbVal k = sp_mar_r0(r); SP_GC_ROOT_RBVAL(k);
    sp_RbVal val = sp_mar_r(r); SP_GC_ROOT_RBVAL(val);
    const char *kn = str && k.tag == SP_TAG_SYM && sp_sym_name_fn ? sp_sym_name_fn((sp_sym)k.v.i) : NULL;
    if (kind == 2 && sp_marshal_v.hash_kwflag && k.tag == SP_TAG_SYM && sp_sym_name_fn && val.tag == SP_TAG_BOOL &&
        val.v.b && !strcmp(sp_sym_name_fn((sp_sym)k.v.i), "K")) {
      sp_marshal_v.hash_kwflag(v);
      continue;
    }
    /* (a String's encoding is no ivar: :E, or :encoding with its name) */
    if (kn && (!strcmp(kn, "E") || !strcmp(kn, "encoding"))) {
      const char *enc = !strcmp(kn, "encoding") ? sp_rbval_string_bytes(val) : NULL;
      int text = enc ? !(strcasecmp(enc, "ASCII-8BIT") == 0 || strcasecmp(enc, "BINARY") == 0)
                     : (val.tag == SP_TAG_BOOL && val.v.b);
      if (text) sp_String_force_encoding((sp_String *)v.v.p, 0);
      continue;
    }
    sp_marshal_v.arr_push(iv, k);     /* ivar symbol */
    sp_marshal_v.arr_push(iv, val);   /* ivar value  */
  }
  if (n) { sp_marshal_v.obj_load(cn, v, iv, &ok); sp_mar_ob_note(r, v, iv, cn, 0); }
  return v;
}
/* `u`: a class's _dump record; with `ivars` (an `I` around it) the record's
   instance variables after it. A Time's (sp_time_mar_make) is the one class
   here: its loaded value takes the link id after the instance variables, as
   CRuby's does. */
static sp_RbVal sp_mar_r_user(sp_mar_rd *r, int ivars) {
  sp_RbVal clssym = sp_mar_r0(r);
  const char *cn = (clssym.tag == SP_TAG_SYM && sp_sym_name_fn) ? sp_sym_name_fn((sp_sym)clssym.v.i) : "";
  /* a class of the program's with a _load: the String, its encoding from
     the ivars beside it (binary with none), handed to _load; the answer
     takes its link id after, as CRuby registers it */
  if (sp_marshal_v.userdef_has && sp_marshal_v.userdef_has(cn)) {
    long n = sp_mar_rlen(r);
    if ((size_t)n > sp_mar_avail(r, (size_t)n)) mar_raise("ArgumentError", "marshal data too short");
    sp_String *s = sp_String_new_inline_len(r->s + r->pos, n);
    r->pos += (size_t)n;
    sp_RbVal str = mk_strbuf(s); SP_GC_ROOT_RBVAL(str);
    int enc = SP_STR_BINARY;
    long niv = ivars ? sp_mar_rcount(r) : 0;
    for (long i = 0; i < niv; i++) {
      sp_RbVal k = sp_mar_r0(r); SP_GC_ROOT_RBVAL(k);
      sp_RbVal val = sp_mar_r(r);
      const char *kn = k.tag == SP_TAG_SYM && sp_sym_name_fn ? sp_sym_name_fn((sp_sym)k.v.i) : "";
      /* (:E true is UTF-8 and false US-ASCII; :encoding names another) */
      if (!strcmp(kn, "E")) enc = val.tag == SP_TAG_BOOL && !val.v.b ? SP_STR_US_ASCII : SP_STR_UTF8;
      else if (!strcmp(kn, "encoding")) {
        const char *en = sp_rbval_string_bytes(val);
        enc = en && (!strcasecmp(en, "ASCII-8BIT") || !strcasecmp(en, "BINARY")) ? SP_STR_BINARY : SP_STR_UTF8;
      }
    }
    sp_String_force_encoding(s, enc);
    sp_RbVal v = sp_marshal_v.userdef_load(cn, str);
    int id = sp_mar_reg(r);
    return r->objs[id] = v;
  }
  /* (another class's record is a Time subclass's: an instance of the program's class of the name, made
     before the record is read, as CRuby finds the class first, which takes its own ivars (`@`) after it) */
  int sub = strcmp(cn, "Time") != 0;
  sp_RbVal uiv = mk_nil(), sv = mk_nil();
  SP_GC_ROOT_RBVAL(uiv);
  SP_GC_ROOT_RBVAL(sv);
  if (sub) {
    int ok = 0;
    uiv = sp_marshal_v.arr_new();
    sv = sp_marshal_v.obj_load ? sp_marshal_v.obj_load(cn, mk_nil(), uiv, &ok) : mk_nil();
    char em[320];
    if (!ok) { snprintf(em, sizeof em, "undefined class/module %.256s", cn); mar_raise("ArgumentError", em); }
    /* (another class of the program's, one with no _load) */
    if (sv.tag != SP_TAG_OBJ || sv.cls_id != SP_BUILTIN_TIME || !sv.v.p || !sp_bsub_cls_fn || sp_bsub_cls_fn(sv) < 0)
      mar_raise("ArgumentError", "unsupported user class in Marshal.load");
  }
  long n = sp_mar_rlen(r);
  if ((size_t)n > sp_mar_avail(r, (size_t)n)) mar_raise("ArgumentError", "marshal data too short");
  if (n < 8) mar_raise("TypeError", "marshaled time format differ");
  unsigned char head[8];
  memcpy(head, r->s + r->pos, 8);
  sp_TimeMar m;
  memset(&m, 0, sizeof m);
  if (n > 8) {
    /* the years past the record's 16 bits: a count of bytes, then the bytes */
    sp_mar_rd yr = *r;
    yr.fill = NULL;   /* (the record is read: its bytes end at n) */
    yr.pos = r->pos + 8;
    yr.len = r->pos + (size_t)n;
    long ny = sp_mar_rlong(&yr);
    if (ny < 0 || ny > 8 || (size_t)ny > yr.len - yr.pos) mar_raise("TypeError", "marshaled time format differ");
    uint64_t y = 0;
    for (long i = 0; i < ny; i++) y |= (uint64_t)(unsigned char)r->s[yr.pos + (size_t)i] << (8 * i);
    if (y > (uint64_t)INT64_MAX / 2) mar_raise("ArgumentError", "year too big to marshal");
    m.yext = (int64_t)y;
  }
  r->pos += (size_t)n;
  long niv = ivars ? sp_mar_rlong(r) : 0;
  for (long i = 0; i < niv; i++) {
    sp_RbVal k = sp_mar_r0(r); SP_GC_ROOT_RBVAL(k);
    sp_RbVal val = sp_mar_r(r); SP_GC_ROOT_RBVAL(val);
    const char *kn = k.tag == SP_TAG_SYM && sp_sym_name_fn ? sp_sym_name_fn((sp_sym)k.v.i) : "";
    if (sub && kn[0] == '@') { sp_marshal_v.arr_push(uiv, k); sp_marshal_v.arr_push(uiv, val); }
    else if (!strcmp(kn, "nano_num") && val.tag == SP_TAG_INT) { m.nano_num = val.v.i; m.has_nano |= 1; }
    else if (!strcmp(kn, "nano_den") && val.tag == SP_TAG_INT) { m.nano_den = val.v.i; m.has_nano |= 2; }
    else if (!strcmp(kn, "submicro") && val.tag == SP_TAG_OBJ && val.cls_id == SP_BUILTIN_STRBUF && val.v.p) {
      const char *sb = ((sp_String *)val.v.p)->data;
      size_t sl = (size_t)((sp_String *)val.v.p)->len;
      m.nsub = sl > 2 ? 2 : (int)sl;
      memcpy(m.sub, sb, (size_t)m.nsub);
    }
    else if (!strcmp(kn, "offset") && val.tag == SP_TAG_INT) { m.off = val.v.i; m.has_off = 1; }
    else if (!strcmp(kn, "zone")) {
      if (sp_rbval_is_string(val)) snprintf(m.zone, sizeof m.zone, "%s", sp_rbval_string_bytes(val));
      else m.zone_nil = 1;
    }
  }
  m.has_nano = m.has_nano == 3;
  if (sub) {
    int ok = 0;
    if (sp_json_len_fn(uiv) > 0) { sv = sp_marshal_v.obj_load(cn, sv, uiv, &ok); sp_mar_ob_note(r, sv, uiv, cn, 0); }
    *(sp_Time *)sv.v.p = sp_time_mar_make(head, &m);   /* (the Time the instance starts with) */
    int sid = sp_mar_reg(r);   /* (before r->objs is read: the registration may move it) */
    r->objs[sid] = sv;
    return sv;
  }
  int id = sp_mar_reg(r);
  sp_RbVal v = sp_box_timev(sp_time_mar_make(head, &m));
  r->objs[id] = v;
  return v;
}
/* `o:Range`: the Range's ivars (excl, begin, end) read by name, then the Range
   of the kind its ends make: a String Range for a String end, a Float Range
   for a Float end (an Integer begin with a Float end is an Integer Range that
   keeps the Float, as a literal 1..2.5 is), else an Integer Range, nil ends
   standing for an absent one. Any other end class has no Range kind here. */
static sp_RbVal sp_mar_range_of(sp_RbVal bg, sp_RbVal ed, int excl);
static sp_RbVal sp_mar_r_range(sp_mar_rd *r) {
  sp_RbVal bg = mk_nil(), ed = mk_nil();
  int excl = 0;
  SP_GC_ROOT_RBVAL(bg); SP_GC_ROOT_RBVAL(ed);
  long n = sp_mar_rlong(r);
  for (long i = 0; i < n; i++) {
    sp_RbVal k = sp_mar_r0(r);
    const char *kn = (k.tag == SP_TAG_SYM && sp_sym_name_fn) ? sp_sym_name_fn((sp_sym)k.v.i) : "";
    sp_RbVal val = sp_mar_r(r);
    if (!strcmp(kn, "excl")) excl = val.tag == SP_TAG_BOOL && val.v.i != 0;
    else if (!strcmp(kn, "begin")) bg = val;
    else if (!strcmp(kn, "end")) ed = val;
  }
  return sp_mar_range_of(bg, ed, excl);
}
static sp_RbVal sp_mar_range_of(sp_RbVal bg, sp_RbVal ed, int excl) {
  int bs = sp_rbval_is_string(bg), es = sp_rbval_is_string(ed);
  int bf = bg.tag == SP_TAG_FLT, ef = ed.tag == SP_TAG_FLT;
  int bi = bg.tag == SP_TAG_INT, ei = ed.tag == SP_TAG_INT;
  int bn = bg.tag == SP_TAG_NIL, en = ed.tag == SP_TAG_NIL;
  if ((bs || es) && (bs || bn) && (es || en))
    return sp_box_srange(sp_srange_new_box(bg, ed, excl));
  /* (a Time end: a Range of Times) */
  int bt = bg.tag == SP_TAG_OBJ && bg.cls_id == SP_BUILTIN_TIME && bg.v.p, et = ed.tag == SP_TAG_OBJ && ed.cls_id == SP_BUILTIN_TIME && ed.v.p;
  if ((bt || et) && (bt || bn) && (et || en))
    return sp_box_trange(sp_trange_new(bt ? (sp_Time *)bg.v.p : NULL, et ? (sp_Time *)ed.v.p : NULL, excl));
  if (bi && ef) return sp_box_range(sp_range_new_fend(bg.v.i, ed.v.f, excl));
  if ((bf || ef) && (bf || bi || bn) && (ef || ei || en)) {
    int om = (bn ? 1 : bi ? SP_FRANGE_INT_BEGIN : 0) | (en ? 2 : ei ? SP_FRANGE_INT_END : 0);
    return sp_box_frange(sp_frange_new_o(bf ? bg.v.f : bi ? (sp_float)bg.v.i : -HUGE_VAL,
                                         ef ? ed.v.f : ei ? (sp_float)ed.v.i : HUGE_VAL, excl, om));
  }
  if ((bi || bn) && (ei || en))
    return sp_box_range(sp_range_new_o(bi ? sp_oint_of(bg.v.i) : sp_oint_nil(), ei ? sp_oint_of(ed.v.i) : sp_oint_nil(), excl));
  mar_raise("ArgumentError", "unsupported Range ends in Marshal.load");
  return mk_nil();
}
/* A value of the stream, then what the caller of sp_marshal_load_each does
   with it. sp_mar_r0 reads with no such call: a class name, the name of a
   member or an instance variable, and the record inside an `I`. A `;` link
   and a link to an object still being read get no call, as in CRuby. */
static sp_RbVal sp_mar_r(sp_mar_rd *r) {
  if (!r->each) return sp_mar_r0(r);
  int t = sp_mar_peek(r), id = r->nobj;
  if (t == ';') return sp_mar_r0(r);
  if (t == '@') {
    size_t at = r->pos++;
    long to = sp_mar_rlong(r);
    r->pos = at;
    sp_RbVal v = sp_mar_r0(r);
    for (sp_mar_open *o = r->open; o; o = o->prev) if (o->id == to) return v;
    return r->each(r->each_ctx, v, 1, NULL);
  }
  sp_mar_open o = { id, r->open };
  r->open = &o;
  sp_RbVal v = sp_mar_r0(r);
  SP_GC_ROOT_RBVAL(v);
  r->open = o.prev;
  sp_RbVal obj = v;
  SP_GC_ROOT_RBVAL(obj);
  v = r->each(r->each_ctx, v, 0, &obj);
  /* a link to it answers the object the call kept in its place */
  if (r->nobj > id) r->objs[id] = obj;
  return v;
}
/* The name of an instance variable or a member, which must be a Symbol */
static sp_RbVal sp_mar_r_key(sp_mar_rd *r) {
  int t = sp_mar_peek(r);
  if (t == 'I') {   /* a Symbol with its encoding, never a link to one */
    sp_mar_need(r, 2, 1);
    t = (unsigned char)r->s[r->pos + 1];
    if (t == ';') mar_raise("ArgumentError", "dump format error (symlink with encoding)");
  }
  if (t != ':' && t != ';') mar_raise("ArgumentError", sp_sprintf("dump format error for symbol(0x%x)", t));
  return sp_mar_r0(r);
}
/* Is the record's first instance variable, its count at r->pos, `encoding` (one other than US-ASCII and UTF-8)? */
static int sp_mar_names_encoding(sp_mar_rd *r) {
  size_t at = r->pos;
  int yes = 0;
  if (sp_mar_rlong(r) > 0) {
    int t = sp_mar_peek(r);
    /* (its length first: a stream has no byte to spare for a shorter name) */
    if (t == ':') yes = sp_mar_need(r, 2, 1) && r->s[r->pos + 1] == '\x0d' && sp_mar_avail(r, 10) && !memcmp(r->s + r->pos + 2, "encoding", 8);
    else if (t == ';') {
      sp_RbVal k = sp_mar_r0(r);
      yes = k.tag == SP_TAG_SYM && sp_sym_name_fn && !strcmp(sp_sym_name_fn((sp_sym)k.v.i), "encoding");
    }
  }
  r->pos = at;
  return yes;
}
/* A Regexp's record, `/` read; ivars: it is in an `I`, whose instance variables follow */
static sp_RbVal sp_mar_r_regexp(sp_mar_rd *r, int ivars) {
  long n = sp_mar_rlen(r);
  sp_mar_avail(r, (size_t)n);
  int id = sp_mar_reg(r);
  const char *src = sp_str_from_bytes(r->s + r->pos, (size_t)n);   /* (a stream's bytes move as more are read) */
  SP_GC_ROOT_STR(src);
  r->pos += (size_t)n;
  int opts = sp_mar_rb(r);
  /* (told before the source is compiled, which need not be valid in UTF-8) */
  if (ivars && sp_mar_names_encoding(r)) {
    long count = sp_mar_rlong(r);
    sp_mar_r_key(r);
    sp_RbVal e = sp_mar_r(r);
    const char *name = sp_rbval_string_bytes(e);
    size_t len = name ? sp_str_byte_len(name) : 0;
    int enc = len == 6 && !strcasecmp(name, "EUC-JP") ? 3 : len == 11 && !strcasecmp(name, "Windows-31J") ? 4 : 0;
    if (!enc || count != 1 || !sp_marshal_v.regexp_new)
      mar_raise("NotImplementedError", "Marshal.load of a Regexp of another encoding is not supported");
    return r->objs[id] = sp_marshal_v.regexp_new(src, (sp_int)n, opts, enc);
  }
  sp_RbVal v = sp_marshal_v.regexp_new ? sp_marshal_v.regexp_new(src, (sp_int)n, opts, ivars) : mk_nil();
  if (v.tag != SP_TAG_OBJ) mar_raise("ArgumentError", "unsupported type in Marshal.load");
  SP_GC_ROOT_RBVAL(v);
  r->objs[id] = v;
  long m = ivars ? sp_mar_rlong(r) : 0;
  for (long i = 0; i < m; i++) {
    sp_RbVal k = sp_mar_r_key(r), e = sp_mar_r(r);
    const char *kn = k.tag == SP_TAG_SYM && sp_sym_name_fn ? sp_sym_name_fn((sp_sym)k.v.i) : "";
    /* (E false is US-ASCII: the encoding of any Regexp of ASCII alone, unless its options fix one) */
    if (!strcmp(kn, "encoding") || (!strcmp(kn, "E") && e.tag == SP_TAG_BOOL && !e.v.b && (opts & 48) == 16))
      mar_raise("NotImplementedError", "Marshal.load of a Regexp of another encoding is not supported");
    if (strcmp(kn, "E")) mar_raise("NotImplementedError", "Marshal.load of a Regexp with instance variables is not supported");
  }
  return v;
}
static sp_RbVal sp_mar_r0(sp_mar_rd *r) {
  unsigned char t = sp_mar_rb(r);
  switch (t) {
    case '0': return mk_nil();
    case 'T': return mk_bool(TRUE);
    case 'F': return mk_bool(FALSE);
    case 'i': return mk_int((sp_int)sp_mar_rlong(r));
    case 'f': {
      int id = sp_mar_reg(r);
      long n = sp_mar_rlen(r);
      size_t want = n > 0 ? (size_t)n : 0;
      size_t avail = sp_mar_avail(r, want);
      size_t take = want < avail ? want : avail;
      char sbuf[64];
      char *s = take < sizeof sbuf ? sbuf : (char *)malloc(take + 1);
      if (!s) sp_oom_die();
      if (take > 0) {
        memcpy(s, r->s + r->pos, take);
        r->pos += take;
      }
      s[take] = '\0';
      sp_float f;
      if (s[0] == 'i' && !strcmp(s, "inf")) f = (sp_float)INFINITY;
      else if (s[0] == '-' && s[1] == 'i' && !strcmp(s, "-inf")) f = -(sp_float)INFINITY;
      else if (s[0] == 'n' && !strcmp(s, "nan")) f = (sp_float)NAN;
      else if (s == sbuf) { double d = 0.0; sp_read_float(s, NULL, &d); f = (sp_float)d; }
      else f = (sp_float)strtod(s, NULL);
      if (s != sbuf) free(s);
      sp_RbVal v = mk_float(f); r->objs[id] = v; return v;
    }
    case ':': {
      long n = sp_mar_rlen(r);
      size_t want = n > 0 ? (size_t)n : 0;
      size_t avail = sp_mar_avail(r, want);
      size_t take = want <= avail ? want : avail;
      sp_sym sym;
      if (sp_sym_intern_n_fn) {
        sym = sp_sym_intern_n_fn(take ? r->s + r->pos : "", take);
        r->pos += take;
      } else {
        char *name = sp_mar_rstr(r, n); SP_GC_ROOT(name);
        sym = mar_intern(name);
      }
      if (r->nsym >= r->csym) {
        size_t nc = r->csym ? (size_t)r->csym * 2 : 16;
        if (nc > (size_t)INT_MAX || nc > SIZE_MAX / sizeof(sp_sym)) sp_oom_die();
        sp_sym *ns = (sp_sym *)realloc(r->syms, sizeof(sp_sym) * nc);
        if (!ns) sp_oom_die();
        r->syms = ns;
        r->csym = (int)nc;
      }
      r->syms[r->nsym++] = sym;
      return mk_sym(sym);
    }
    case ';': {
      long idx = sp_mar_rlong(r);
      if (idx < 0 || idx >= r->nsym) mar_raise("ArgumentError", "bad symbol");
      return mk_sym(r->syms[idx]);
    }
    case '"': {
      /* a bare String record is ASCII-8BIT: CRuby writes every other
         encoding as an ivar of an `I` around it, which the `I` arm reads */
      long n = sp_mar_rlen(r);
      if ((size_t)n > sp_mar_avail(r, (size_t)n)) {
        mar_raise("ArgumentError", "marshal data too short");
        return mk_nil();
      }
      int id = sp_mar_reg(r);
      sp_String *s = sp_String_new_inline_len(r->s + r->pos, n);
      sp_String_force_encoding(s, 1);
      r->pos += (size_t)n;
      return r->objs[id] = mk_strbuf(s);
    }
    case '/': return sp_mar_r_regexp(r, 0);
    case 'I': {
      if (sp_mar_peek(r) == '/') { r->pos++; return sp_mar_r_regexp(r, 1); }
      if (sp_mar_peek(r) == 'C') { r->pos++; return sp_mar_r_bsub(r, 1); }
      if (sp_mar_peek(r) == 'u') { r->pos++; return sp_mar_r_user(r, 1); }
      int rec = sp_mar_peek(r) == 'S' || sp_mar_peek(r) == 'o';
      sp_RbVal inner = sp_mar_r0(r); SP_GC_ROOT_RBVAL(inner);
      long nivar = sp_mar_rlong(r);
      /* (a Struct with instance variables beside its members: set by the class's loader, by name) */
      if (rec && inner.tag == SP_TAG_OBJ && inner.v.p && inner.cls_id >= 0 && sp_obj_cls_name_fn) {
        sp_RbVal siv = sp_marshal_v.arr_new(); SP_GC_ROOT_RBVAL(siv);
        for (long i = 0; i < nivar; i++) {
          sp_marshal_v.arr_push(siv, sp_mar_r0(r));
          sp_marshal_v.arr_push(siv, sp_mar_r(r));
        }
        int ok = SP_MAR_BESIDE;
        if (nivar) { sp_marshal_v.obj_load(sp_obj_cls_name_fn(inner.cls_id), inner, siv, &ok); sp_mar_ob_note(r, inner, siv, sp_obj_cls_name_fn(inner.cls_id), SP_MAR_BESIDE); }
        return inner;
      }
      /* (an instance of a subclass of Range: the instance variables around
         its record are its own, set by the class's loader) */
      int rk = inner.tag == SP_TAG_OBJ && inner.v.p && sp_bsub_cls_fn && sp_obj_cls_name_fn &&
               (inner.cls_id == SP_BUILTIN_RANGE || inner.cls_id == SP_BUILTIN_FLOAT_RANGE || inner.cls_id == SP_BUILTIN_STR_RANGE ||
                inner.cls_id == SP_BUILTIN_TIME_RANGE || inner.cls_id == SP_BUILTIN_OBJ_RANGE) ? sp_bsub_cls_fn(inner) : -1;
      if (rk >= 0) {
        sp_RbVal riv = sp_marshal_v.arr_new(); SP_GC_ROOT_RBVAL(riv);
        for (long i = 0; i < nivar; i++) {
          sp_marshal_v.arr_push(riv, sp_mar_r0(r));
          sp_marshal_v.arr_push(riv, sp_mar_r(r));
        }
        int ok = 0;
        if (nivar) { sp_marshal_v.obj_load(sp_obj_cls_name_fn(rk), inner, riv, &ok); sp_mar_ob_note(r, inner, riv, sp_obj_cls_name_fn(rk), 0); }
        return inner;
      }
      for (long i = 0; i < nivar; i++) {
        sp_RbVal k = sp_mar_r0(r);
        sp_RbVal val = sp_mar_r(r);
        if (k.tag != SP_TAG_SYM || !sp_sym_name_fn) continue;
        if (!sp_rbval_is_string(inner)) {
          if (sp_marshal_v.hash_kwflag && val.tag == SP_TAG_BOOL && val.v.b && !strcmp(sp_sym_name_fn((sp_sym)k.v.i), "K"))
            sp_marshal_v.hash_kwflag(inner);
          continue;
        }
        /* The encoding ivar is :E for text or :encoding with a name. */
        const char *kn = sp_sym_name_fn((sp_sym)k.v.i);
        if (strcmp(kn, "E")) {
          if (strcmp(kn, "encoding")) continue;
          const char *enc = sp_rbval_string_bytes(val);
          if (enc && (!strcasecmp(enc, "ASCII-8BIT") || !strcasecmp(enc, "BINARY"))) continue;
        }
        if (inner.tag == SP_TAG_OBJ) sp_String_force_encoding((sp_String *)inner.v.p, 0);
        else sp_str_as_text(sp_rbval_string_bytes(inner));
      }
      return inner;
    }
    case 'c': case 'm': case 'M': {
      long n = sp_mar_rlen(r);
      if ((size_t)n > sp_mar_avail(r, (size_t)n)) {
        mar_raise("ArgumentError", "marshal data too short");
        return mk_nil();
      }
      int id = sp_mar_reg(r);
      const char *cn = sp_str_from_bytes(r->s + r->pos, (size_t)n);
      SP_GC_ROOT_STR(cn);
      r->pos += (size_t)n;
      sp_RbVal k = mk_nil();
      int mod = 0;
      if (!sp_marshal_v.cls_of_name || !sp_marshal_v.cls_of_name(cn, &k, &mod)) {
        /* (CRuby names the path up to the first segment that names nothing, with the `::` after it) */
        const char *e = cn;
        while ((e = strstr(e, "::")) != NULL) {
          const char *pre = sp_str_from_bytes(cn, (size_t)(e - cn));
          if (!sp_marshal_v.cls_of_name || !sp_marshal_v.cls_of_name(pre, &k, &mod)) break;
          e += 2;
        }
        mar_raise("ArgumentError", sp_sprintf("undefined class/module %.*s", (int)(e ? e - cn + 2 : (long)strlen(cn)), cn));
      }
      if (t == 'c' && mod) mar_raise("ArgumentError", sp_sprintf("%s does not refer to class", cn));
      if (t == 'm' && !mod) mar_raise("ArgumentError", sp_sprintf("%s does not refer to module", cn));
      return r->objs[id] = k;
    }
    case 'C': return sp_mar_r_bsub(r, 0);
    case 'u': return sp_mar_r_user(r, 0);
    case '@': {
      long id = sp_mar_rlong(r);
      if (id >= 0 && id < r->nobj) { r->nlink[id]++; return r->objs[id]; }
      mar_raise("ArgumentError", "dump format error (unlinked)"); return mk_nil();
    }
    case 'U': {
      int id = sp_mar_reg(r);
      sp_RbVal sym = sp_mar_r0(r);
      const char *cn = (sym.tag == SP_TAG_SYM && sp_sym_name_fn) ? sp_sym_name_fn((sp_sym)sym.v.i) : "";
      if (!strcmp(cn, "Complex") || !strcmp(cn, "Rational")) {
        sp_RbVal data = sp_mar_r(r); SP_GC_ROOT_RBVAL(data);
        sp_RbVal a0 = mk_nil(), a1 = mk_nil();
        if (data.tag == SP_TAG_OBJ) { a0 = sp_json_aref_fn(data, 0); a1 = sp_json_aref_fn(data, 1); }
        sp_RbVal v = !strcmp(cn, "Complex")
          ? sp_marshal_v.box_complex(a0, a1)
          : sp_marshal_v.box_rational(poly_i(a0), poly_i(a1));
        r->objs[id] = v; return v;
      }
      if (sp_marshal_v.addrinfo_load && !strcmp(cn, "Addrinfo")) {
        sp_RbVal data = sp_mar_r(r); SP_GC_ROOT_RBVAL(data);
        sp_RbVal v = sp_marshal_v.addrinfo_load(data);
        r->objs[id] = v; return v;
      }
      if (!sp_marshal_v.user_load) {
        mar_raise("ArgumentError", "unsupported user class in Marshal.load");
        return mk_nil();
      }
      sp_RbVal v = sp_marshal_v.user_load(cn, mk_nil(), mk_nil());
      SP_GC_ROOT_RBVAL(v);
      r->objs[id] = v;
      sp_RbVal data = sp_mar_r(r); SP_GC_ROOT_RBVAL(data);
      sp_marshal_v.user_load(cn, v, data);
      return v;
    }
    case 'S': {
      /* a Struct or Data: the class, then each member's name and value; a host
         that sets sp_marshal_v.records makes the record and sets the members
         by name (no `@`) */
      if (!sp_marshal_v.records) mar_raise("ArgumentError", "unsupported type in Marshal.load");
      int id = sp_mar_reg(r);
      sp_RbVal clssym = sp_mar_r0(r);
      const char *cn = (clssym.tag == SP_TAG_SYM && sp_sym_name_fn) ? sp_sym_name_fn((sp_sym)clssym.v.i) : "";
      sp_RbVal iv = sp_marshal_v.arr_new(); SP_GC_ROOT_RBVAL(iv);
      int ok = 0;
      sp_RbVal v = sp_marshal_v.obj_load(cn, mk_nil(), iv, &ok);
      if (!ok) mar_raise("ArgumentError", sp_sprintf("undefined class/module %s", cn));
      SP_GC_ROOT_RBVAL(v);
      r->objs[id] = v;
      long n = sp_mar_rlong(r);
      for (long i = 0; i < n; i++) {
        sp_marshal_v.arr_push(iv, sp_mar_r0(r));   /* member symbol */
        sp_marshal_v.arr_push(iv, sp_mar_r(r));   /* member value  */
      }
      sp_marshal_v.obj_load(cn, v, iv, &ok);
      sp_mar_ob_note(r, v, iv, cn, 1);
      return v;
    }
    case 'o': {
      /* the object is made and registered first, so an ivar that links back
         to it loads as the object itself; then its ivars are set */
      int id = sp_mar_reg(r);
      sp_RbVal clssym = sp_mar_r0(r);
      const char *cn = (clssym.tag == SP_TAG_SYM && sp_sym_name_fn) ? sp_sym_name_fn((sp_sym)clssym.v.i) : "";
      if (!strcmp(cn, "Range")) { sp_RbVal rv = sp_mar_r_range(r); r->objs[id] = rv; return rv; }
      sp_RbVal iv = sp_marshal_v.arr_new(); SP_GC_ROOT_RBVAL(iv);
      int ok = 0;
      /* (ahead of the program's classes: the one an object's singleton methods make is named Object as well) */
      sp_RbVal v = sp_marshal_v.plain_new ? sp_marshal_v.plain_new(cn) : mk_nil();
      int plain = v.tag == SP_TAG_OBJ;
      if (plain) ok = 1;
      else v = sp_marshal_v.obj_load(cn, mk_nil(), iv, &ok);
      if (!ok) mar_raise("ArgumentError", sp_sprintf("undefined class/module %s", cn));
      SP_GC_ROOT_RBVAL(v);
      r->objs[id] = v;
      long n = sp_mar_rlong(r);
      for (long i = 0; i < n; i++) {
        sp_marshal_v.arr_push(iv, sp_mar_r_key(r));   /* ivar symbol */
        sp_marshal_v.arr_push(iv, sp_mar_r(r));   /* ivar value  */
      }
      if (plain) { if (n) { sp_marshal_v.plain_set(v, iv); sp_mar_ob_note(r, v, iv, NULL, 0); } return v; }
      sp_marshal_v.obj_load(cn, v, iv, &ok);
      if (n) sp_mar_ob_note(r, v, iv, cn, 0);
      /* an instance of a subclass of Range: the record's ends (excl, begin,
         end, read by name among the instance variables) are its Range's.
         The value the loader made said the Range it had before them, so it
         is boxed again, for the link too. */
      if (v.tag == SP_TAG_OBJ && v.v.p && sp_bsub_cls_fn && sp_bsub_cls_fn(v) >= 0 &&
          (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE ||
           v.cls_id == SP_BUILTIN_TIME_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE)) {
        sp_RbVal bg = mk_nil(), ed = mk_nil();
        int excl = 0, have = 0;
        SP_GC_ROOT_RBVAL(bg); SP_GC_ROOT_RBVAL(ed);
        for (long i = 0; i < n; i++) {
          sp_RbVal k = sp_json_aref_fn(iv, 2 * i), val = sp_json_aref_fn(iv, 2 * i + 1);
          const char *kn = (k.tag == SP_TAG_SYM && sp_sym_name_fn) ? sp_sym_name_fn((sp_sym)k.v.i) : "";
          if (!strcmp(kn, "excl")) { excl = val.tag == SP_TAG_BOOL && val.v.i != 0; have |= 1; }
          else if (!strcmp(kn, "begin")) { bg = val; have |= 2; }
          else if (!strcmp(kn, "end")) { ed = val; have |= 4; }
        }
        if (have == 7) {
          sp_RbVal rng = sp_mar_range_of(bg, ed, excl);
          ((sp_RangeSub *)v.v.p)->set &= ~(sp_int)SP_RANGESUB_BOXED;
          sp_rangesub_set(v.v.p, rng);
          v = sp_box_obj(v.v.p, SP_BUILTIN_RANGE_SUB);
          r->objs[id] = v;
        }
      }
      return v;
    }
    case 'l': {
      int id = sp_mar_reg(r);
      char sign = (char)sp_mar_rb(r);
      long nwords = sp_mar_relems(r);
      if (nwords > 0 && (size_t)nwords > SIZE_MAX / 2) sp_oom_die();
      size_t nbytes = (size_t)(nwords > 0 ? nwords : 0) * 2;
      /* (one of up to 64 bits is read a byte at a time, as in CRuby: a stream that ends in it is at its end) */
      for (size_t i = 1; r->fill && nbytes <= 8 && i <= nbytes; i++) sp_mar_need(r, i, 1);
      size_t avail = sp_mar_avail(r, nbytes);
      sp_Bigint *bn;
      if (nbytes <= avail) {
        bn = sp_bigint_from_le_bytes(sign == '-', (const unsigned char *)(r->s + r->pos), nbytes);
        r->pos += nbytes;
      } else {
        unsigned char *buf = (unsigned char *)calloc(nbytes, 1);
        if (!buf) sp_oom_die();
        if (avail > 0) {
          memcpy(buf, r->s + r->pos, avail);
          r->pos += avail;
        }
        bn = sp_bigint_from_le_bytes(sign == '-', buf, nbytes);
        free(buf);
      }
      /* CRuby loads a Bignum record whose value fits a Fixnum as that Fixnum
         (it also writes one past its 31-bit marshal Fixnum), so a value that
         fits an Integer here is an Integer, not a Bignum box */
      uint64_t m;
      if (sp_bigint_mag_u64(bn, &m)) {
        int neg = sign == '-';
        if (neg ? m <= (uint64_t)INT64_MAX + 1 : m <= (uint64_t)INT64_MAX) {
          int64_t w = neg ? (int64_t)(0 - m) : (int64_t)m;
          if ((int64_t)(sp_int)w == w) { sp_RbVal iv = mk_int((sp_int)w); r->objs[id] = iv; return iv; }
        }
      }
      sp_RbVal v = mk_bigint(bn); r->objs[id] = v; return v;
    }
    case '[': {
      int id = sp_mar_reg(r);
      long n = sp_mar_relems(r);
      size_t avail = r->pos < r->len ? r->len - r->pos : 0;
      size_t cap = n > 0 ? ((size_t)n < avail ? (size_t)n : avail) : 0;
      if (cap > (1u << 20)) cap = (1u << 20);
      sp_PolyArray *arr = cap > 0 ? sp_PolyArray_new_cap((sp_int)cap) : sp_PolyArray_new();
      sp_RbVal box = sp_box_poly_array(arr); SP_GC_ROOT_RBVAL(box);
      r->objs[id] = box;
      sp_mar_open fill = { id, r->filling };
      r->filling = &fill;
      for (long i = 0; i < n; i++) sp_PolyArray_push(arr, sp_mar_r(r));
      r->filling = fill.prev;
      return box;
    }
    case '{': case '}': {   /* `}`: the pairs, then the default value */
      int id = sp_mar_reg(r);
      long n = sp_mar_relems(r);
      size_t avail = r->pos < r->len ? r->len - r->pos : 0;
      size_t max_pairs = avail / 2;
      size_t cap = n > 0 ? ((size_t)n < max_pairs ? (size_t)n : max_pairs) : 0;
      if (cap > (1u << 18)) cap = (1u << 18);
      sp_RbVal box = cap > 0
        ? sp_box_obj(sp_PolyPolyHash_new_cap((sp_int)cap), SP_BUILTIN_POLY_POLY_HASH)
        : sp_marshal_v.hash_new();
      SP_GC_ROOT_RBVAL(box);
      if (r->ident_next) { r->ident_next = 0; sp_poly_compare_by_identity(box); }
      r->objs[id] = box;
      sp_mar_open fill = { id, r->filling };
      r->filling = &fill;
      for (long i = 0; i < n; i++) { sp_RbVal k = sp_mar_r(r); sp_RbVal val = sp_mar_r(r); sp_marshal_v.hash_set(box, k, val); }
      if (t == '}') {
        sp_RbVal d = sp_mar_r(r);
        if (sp_marshal_v.hash_set_default) sp_marshal_v.hash_set_default(box, d);
      }
      r->filling = fill.prev;
      return box;
    }
    default:
      if (!t || !strchr("e/d", t)) mar_raise("ArgumentError", sp_sprintf("dump format error(0x%x)", t));
      mar_raise("ArgumentError", "unsupported type in Marshal.load"); return mk_nil();
  }
}
/* A reader leaves the active chain and frees its tables. */
static void sp_mar_rd_done(sp_mar_rd *r) {
  SP_MAR_LOCK();
  for (sp_mar_rd **pp = &sp_mar_active; *pp; pp = &(*pp)->prev)
    if (*pp == r) { *pp = r->prev; break; }
  SP_MAR_UNLOCK();
  free(r->syms); free(r->objs); free(r->mk_src); free(r->mk_dst); free(r->mk_kind); free(r->mk_id); free(r->mk_uses); free(r->mk_tab); free(r->nlink);
  free(r->mk_bx); free(r->mk_part); free(r->part_src); free(r->ob_v); free(r->ob_iv); free(r->ob_cn); free(r->ob_rec); free(r->buf); free(r);
}
/* A container an ivar took a typed copy of is one object in CRuby, which
   every other reference the load made to it (a link from an untyped ivar or
   an element, or the loaded value itself) holds too: each of those is set to
   the copy, boxed, so all of them hold the one object. A reference the load
   cannot set again (a Hash key or default, an element of a container that
   is itself copied, a loader of the program's own, copies of two element
   kinds of one container) leaves two objects where CRuby has one: that is
   refused as a TypeError rather than loaded with the two apart. */
static int sp_mar_is_src(const sp_mar_rd *r, sp_RbVal v, int *e) {
  if (v.tag != SP_TAG_OBJ || !v.v.p) return 0;
  for (int k = 0; k < r->nmk; k++)
    if (r->mk_src[k] == v.v.p && r->mk_bx[k] && r->mk_id[k] >= 0) { *e = k; return 1; }   /* (not one a Proc answered: no object of the load's) */
  return 0;
}
static sp_RbVal sp_mar_dst_box(const sp_mar_rd *r, int e) {
  void *d = r->mk_dst[e];
  return r->mk_bx[e](&d, NULL);
}
static int sp_mar_copied(const sp_mar_rd *r, const void *p) {
  for (int k = 0; k < r->nmk; k++) if (r->mk_src[k] == p) return 1;
  return 0;
}
/* The name k of a pair of object i, to set it alone: a Struct's loader takes one member by its ivar's name */
static sp_RbVal sp_mar_ob_key(const sp_mar_rd *r, int i, sp_RbVal k) {
  if (r->ob_rec[i] != 1 || k.tag != SP_TAG_SYM || !sp_sym_name_fn) return k;
  return mk_sym(mar_intern(sp_sprintf("@%s", sp_sym_name_fn((sp_sym)k.v.i))));
}
static void sp_mar_memo_fix(sp_mar_rd *r, sp_RbVal *top, int *fixed) {
  r->fixing = 1;
  int e;
  if (sp_mar_is_src(r, *top, &e)) { fixed[r->mk_id[e]]++; *top = sp_mar_dst_box(r, e); }
  for (int i = 0; i < r->nobj; i++) {
    sp_RbVal h = r->objs[i];
    if (h.tag != SP_TAG_OBJ || !h.v.p) continue;
    int held = sp_mar_copied(r, h.v.p);   /* (its copy keeps the old element) */
    if (h.cls_id == SP_BUILTIN_POLY_ARRAY) {
      sp_PolyArray *a = (sp_PolyArray *)h.v.p;
      for (sp_int j = 0; j < a->len; j++)
        if (sp_mar_is_src(r, a->data[j], &e) && !held) {
          sp_RbVal bx = sp_mar_dst_box(r, e);
          sp_gc_wb((void *)a);
          a->data[j] = bx;
          fixed[r->mk_id[e]]++;
        }
    }
    else if (h.cls_id == SP_BUILTIN_POLY_POLY_HASH && sp_json_len_fn && sp_json_hpair_fn && !held) {
      /* (the Hash and its keys are the load's: objs is marked) */
      sp_int n = sp_json_len_fn(h);
      for (sp_int j = 0; j < n; j++) {
        sp_RbVal k = mk_nil(), v = mk_nil();
        sp_json_hpair_fn(h, j, &k, &v);
        if (!sp_mar_is_src(r, v, &e)) continue;
        sp_marshal_v.hash_set(h, k, sp_mar_dst_box(r, e));
        fixed[r->mk_id[e]]++;
      }
    }
  }
  /* an object's ivar: the pairs that named the container, set again with
     the copy (a typed ivar's own pair finds its copy: sp_mar_memo_get).
     Every reference is then one of these pairs or a slot set above: the
     typed ivars' uses are pairs too, so the count leaves none out */
  sp_RbVal again = mk_nil();
  SP_GC_ROOT_RBVAL(again);
  for (int i = 0; i < r->nob; i++) {
    sp_RbVal iv = r->ob_iv[i];
    sp_int n = sp_json_len_fn ? sp_json_len_fn(iv) : 0;
    again = mk_nil();
    for (sp_int j = 0; j + 1 < n; j += 2) {
      sp_RbVal v = sp_json_aref_fn(iv, j + 1);
      if (!sp_mar_is_src(r, v, &e)) continue;
      fixed[r->mk_id[e]]++;
      if (again.tag == SP_TAG_NIL) again = sp_marshal_v.arr_new();
      sp_marshal_v.arr_push(again, sp_mar_ob_key(r, i, sp_json_aref_fn(iv, j)));
      sp_marshal_v.arr_push(again, sp_mar_dst_box(r, e));
    }
    if (again.tag == SP_TAG_NIL) continue;
    int ok = r->ob_rec[i] == SP_MAR_BESIDE ? SP_MAR_BESIDE : 0;
    if (!r->ob_cn[i]) sp_marshal_v.plain_set(r->ob_v[i], again);
    else sp_marshal_v.obj_load(r->ob_cn[i], r->ob_v[i], again, &ok);
  }
  r->fixing = 0;
}
static void sp_mar_memo_check(sp_mar_rd *r, sp_RbVal *top) {
  if (!r->nmk) return;
  int *uses = (int *)calloc((size_t)r->nobj + 1, sizeof(int)), *kinds = (int *)calloc((size_t)r->nobj + 1, sizeof(int));
  int *fixed = (int *)calloc((size_t)r->nobj + 1, sizeof(int));
  if (!uses || !kinds || !fixed) sp_oom_die();
  for (int e = 0; e < r->nmk; e++) if (r->mk_id[e] >= 0) { uses[r->mk_id[e]] += r->mk_uses[e]; kinds[r->mk_id[e]]++; }
  int bad = 0, extra = 0;
  for (int e = 0; e < r->nmk && !bad; e++) {
    int id = r->mk_id[e];
    if (id < 0) continue;
    if (kinds[id] > 1 || !r->mk_bx[e]) bad = 1;
    else if (1 + r->nlink[id] > uses[id]) extra = 1;
  }
  if (!bad && extra) {
    sp_mar_memo_fix(r, top, fixed);
    for (int e = 0; e < r->nmk && !bad; e++) {
      int id = r->mk_id[e];
      if (id >= 0 && 1 + r->nlink[id] != fixed[id]) bad = 1;
    }
  }
  free(uses); free(kinds); free(fixed);
  if (bad) mar_raise("TypeError", "Marshal.load: a container held by an ivar of one element type is also held elsewhere");
}
/* An ivar typed as an Array or a Hash of one element kind takes a typed
   copy of the container the load built, and one container two such ivars
   share must come back as one copy, as CRuby's two ivars hold one object:
   the copy made of each loaded container for each kind is kept while the
   load runs. The copy is stored into an ivar of an object the load built
   (reachable from the object-link table) as soon as it is made. */
static size_t sp_mar_memo_slot(const sp_mar_rd *r, const void *p, int kind) {
  uintptr_t h = ((uintptr_t)p >> 4) * 0x9E3779B97F4A7C15ULL ^ (uintptr_t)kind;
  return (size_t)(h ^ (h >> 29)) & (size_t)(r->mk_tabsz - 1);
}
static int sp_mar_memo_find(const sp_mar_rd *r, const void *p, int kind) {
  if (!r->mk_tabsz) return -1;
  for (size_t at = sp_mar_memo_slot(r, p, kind);; at = (at + 1) & (size_t)(r->mk_tabsz - 1)) {
    int e = r->mk_tab[at];
    if (e < 0) return -1;
    if (r->mk_src[e] == p && r->mk_kind[e] == kind) return e;
  }
}
static void sp_mar_memo_index(sp_mar_rd *r, int e) {
  size_t at = sp_mar_memo_slot(r, r->mk_src[e], r->mk_kind[e]);
  while (r->mk_tab[at] >= 0) at = (at + 1) & (size_t)(r->mk_tabsz - 1);
  r->mk_tab[at] = e;
}
/* The load the caller runs in, the innermost: another thread's or fiber's may have begun since, as this one waited for
   its stream. Under SP_MAR_LOCK. */
static sp_mar_rd *sp_mar_own(void) {
  sp_mar_rd *r = sp_mar_active;
  while (r && r->owner != sp_fiber_current) r = r->prev;
  return r;
}
void *sp_mar_memo_get(sp_RbVal v, int kind) {
  if (v.tag != SP_TAG_OBJ || !v.v.p) return NULL;
  void *dst = NULL;
  SP_MAR_LOCK();
  sp_mar_rd *r = sp_mar_own();
  if (r && r->fixing) {   /* (the copy, boxed, given back to its own ivar) */
    for (int k = 0; k < r->nmk && !dst; k++) if (r->mk_dst[k] == v.v.p && r->mk_kind[k] == kind) dst = r->mk_dst[k];
    SP_MAR_UNLOCK();
    return dst;
  }
  int e = r ? sp_mar_memo_find(r, v.v.p, kind) : -1;
  if (e >= 0) { dst = r->mk_dst[e]; r->mk_uses[e]++; }
  SP_MAR_UNLOCK();
  return dst;
}
void *sp_mar_memo_put(sp_RbVal v, int kind, sp_mar_boxfn bx, void *dst) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || !dst) return dst;
  SP_MAR_LOCK();
  sp_mar_rd *r = sp_mar_own();
  if (r && !r->fixing) {
    if (r->nmk == r->cmk) {
      int nc = r->cmk ? r->cmk * 2 : 8;
      void **ns = (void **)realloc(r->mk_src, sizeof(void *) * (size_t)nc);
      if (ns) r->mk_src = ns;
      void **nd = (void **)realloc(r->mk_dst, sizeof(void *) * (size_t)nc);
      if (nd) r->mk_dst = nd;
      int *nk = (int *)realloc(r->mk_kind, sizeof(int) * (size_t)nc);
      if (nk) r->mk_kind = nk;
      int *ni = (int *)realloc(r->mk_id, sizeof(int) * (size_t)nc);
      if (ni) r->mk_id = ni;
      int *nu = (int *)realloc(r->mk_uses, sizeof(int) * (size_t)nc);
      if (nu) r->mk_uses = nu;
      sp_mar_boxfn *nb = (sp_mar_boxfn *)realloc(r->mk_bx, sizeof(sp_mar_boxfn) * (size_t)nc);
      if (nb) r->mk_bx = nb;
      if (!nb) { SP_MAR_UNLOCK(); sp_oom_die(); }
      int *nt = (int *)malloc(sizeof(int) * (size_t)nc * 2);
      if (!ns || !nd || !nk || !ni || !nu || !nt) { SP_MAR_UNLOCK(); sp_oom_die(); }
      free(r->mk_tab); r->mk_tab = nt; r->mk_tabsz = nc * 2;
      for (int t = 0; t < r->mk_tabsz; t++) r->mk_tab[t] = -1;
      r->cmk = nc;
      for (int e = 0; e < r->nmk; e++) sp_mar_memo_index(r, e);
    }
    /* the container's place in the object-link table: it was registered
       before its elements, so the scan back is no longer than its build */
    int id = r->nobj - 1;
    while (id >= 0 && !(r->objs[id].tag == SP_TAG_OBJ && r->objs[id].v.p == v.v.p)) id--;
    int e = r->nmk++;
    r->mk_src[e] = v.v.p; r->mk_dst[e] = dst; r->mk_kind[e] = kind;
    r->mk_id[e] = id; r->mk_uses[e] = 1; r->mk_bx[e] = bx;
    sp_mar_memo_index(r, e);
    for (sp_mar_open *o = r->filling; o; o = o->prev) {
      if (o->id != id) continue;
      int *np = (int *)realloc(r->mk_part, sizeof(int) * ((size_t)r->npart + 1));
      if (!np) { SP_MAR_UNLOCK(); sp_oom_die(); }
      r->mk_part = np; r->mk_part[r->npart++] = e;
      break;
    }
  }
  SP_MAR_UNLOCK();
  return dst;
}
/* An object inside a Hash whose typed ivar is that Hash took its copy of the
   pairs read up to there (or inside an Array, of its elements). With all read, the ivars that hold such a
   copy are set again, from a copy of the whole Hash. */
static void sp_mar_memo_refill(sp_mar_rd *r) {
  int n = r->npart;
  if (!n) return;
  const void **src = (const void **)malloc(sizeof(void *) * (size_t)n);
  if (!src) sp_oom_die();
  r->part_src = src;   /* (the reader's to free: a conversion may raise) */
  SP_MAR_LOCK();
  for (int i = 0; i < n; i++) {
    int e = r->mk_part[i];
    src[i] = r->mk_src[e];
    r->mk_src[e] = NULL; r->mk_id[e] = -1;   /* (no container's copy any more) */
  }
  r->npart = 0;
  SP_MAR_UNLOCK();
  sp_RbVal again = mk_nil();
  SP_GC_ROOT_RBVAL(again);
  for (int i = 0; i < r->nob; i++) {
    if (!r->ob_cn[i]) continue;   /* (a bare Object's ivars are boxed: no copy) */
    sp_RbVal iv = r->ob_iv[i];
    sp_int len = sp_json_len_fn ? sp_json_len_fn(iv) : 0;
    again = mk_nil();
    for (sp_int j = 0; j + 1 < len; j += 2) {
      sp_RbVal v = sp_json_aref_fn(iv, j + 1);
      int k = 0;
      while (k < n && !(v.tag == SP_TAG_OBJ && v.v.p == src[k])) k++;
      if (k == n) continue;
      if (again.tag == SP_TAG_NIL) again = sp_marshal_v.arr_new();
      sp_marshal_v.arr_push(again, sp_mar_ob_key(r, i, sp_json_aref_fn(iv, j)));
      sp_marshal_v.arr_push(again, v);
    }
    int ok = r->ob_rec[i] == SP_MAR_BESIDE ? SP_MAR_BESIDE : 0;
    if (again.tag != SP_TAG_NIL) sp_marshal_v.obj_load(r->ob_cn[i], r->ob_v[i], again, &ok);
  }
}
sp_RbVal sp_marshal_load(const char *s, sp_int len) { return sp_marshal_load_each(s, len, NULL, NULL); }
static sp_RbVal sp_mar_load(const char *s, sp_int len, void *io, sp_mar_fill_fn fill, sp_mar_each_fn each, void *ctx);
sp_RbVal sp_marshal_load_each(const char *s, sp_int len, sp_mar_each_fn each, void *ctx) {
  return sp_mar_load(s, len, NULL, NULL, each, ctx);
}
sp_RbVal sp_marshal_load_io(void *io, sp_mar_fill_fn fill, sp_mar_each_fn each, void *ctx) {
  return sp_mar_load(NULL, 0, io, fill, each, ctx);
}
static sp_RbVal sp_mar_load(const char *s, sp_int len, void *io, sp_mar_fill_fn fill, sp_mar_each_fn each, void *ctx) {
  /* The whole parse reads out of this buffer, and every object it builds
     allocates -- so the source string has to stay rooted for the duration.
     r->s is a plain field, not a root slot; the collector walks registered
     slots, so the parameter is what has to be registered. */
  SP_GC_ROOT_STR(s);
  /* A raise inside the parse (an unknown class, a format error, a value a
     loader cannot convert) longjmps past the return below, and the reader
     stayed on the active chain: the next collection walked its freed
     frame. It is caught here, the reader taken off the chain, and raised
     on to the program's own handler. Allocate and link the reader after
     sp_exc_arm so a SystemStackError from sp_exc_arm leaks nothing and
     leaves no dangling entry on sp_mar_active. */
  sp_mar_rd *volatile rd = NULL;
  int nroots = sp_gc_nroots;
  jmp_buf jb;
  if (setjmp(jb) == 0) {
    sp_exc_arm(jb);
    sp_mar_rd *r = (sp_mar_rd *)calloc(1, sizeof *r);
    if (!r) sp_oom_die();
    r->s = s ? s : ""; r->len = s ? (size_t)len : 0;
    r->each = each; r->each_ctx = ctx;
    r->io = io; r->fill = fill; r->owner = sp_fiber_current;
    SP_MAR_LOCK();
    r->prev = sp_mar_active; sp_mar_active = r;
    SP_MAR_UNLOCK();
    rd = r;
    int major = sp_mar_rb(r), minor = sp_mar_rb(r);
    if (major != 4 || minor > 8)
      mar_raise("TypeError", sp_sprintf("incompatible marshal file format (can't be read)\n\tformat version 4.8 required; %d.%d given", major, minor));
    sp_RbVal v = sp_mar_r(r);
    SP_GC_ROOT_RBVAL(v);
    sp_mar_memo_refill(r);
    sp_mar_memo_check(r, &v);
    sp_exc_disarm();
    sp_mar_rd_done(r);
    return v;
  }
  const char *cls = sp_exc_cur_cls(), *msg = sp_exc_cur_msg();
  void *obj = sp_exc_cur_obj();
  sp_exc_disarm();
  sp_gc_nroots = nroots;   /* the parse's own roots unwound with it */
  if (rd) sp_mar_rd_done(rd);
  sp_fiber_reraise(cls, msg, obj);
  return mk_nil();
}
