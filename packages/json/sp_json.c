/* sp_json.c -- JSON.generate serialization, split out of spinel_rt.h.

   This is a standalone translation unit: it owns no typed-array/hash structs.
   It reaches the generated program's containers only through the generic hooks
   in sp_gc.h (sp_json_kind/len/aref/hpair + sp_sym_name_fn), which the generated
   TU installs at startup. Result strings are built in an off-heap scratch buffer
   and finalized onto the shared GC string heap (sp_alloc.h), so a nested
   allocation can't free a piece already copied in. */
#include "spinel/runtime.h"  /* sp_RbVal, SP_TAG_*, hooks, sp_str_alloc, sp_int_to_s */
#include "sp_json.h"          /* this package's sp_json_str / sp_json_val API */
#include <string.h>
#include <stdlib.h>           /* strtoll, strtod */
#include <errno.h>            /* ERANGE past int64 */
#include <limits.h>           /* INT_MAX (jp_raise) */
#include <math.h>             /* isinf, isnan */
#include <float.h>            /* FLT_EVAL_METHOD (jp_float_exact) */
#include <stdio.h>            /* snprintf (sp_json_float) */
sp_Bigint *sp_bigint_new_str(const char *s, int base);   /* the runtime archive (sp_bigint.c) */
const char *sp_poly_to_s(sp_RbVal v);                   /* the runtime archive (sp_poly_cold.c) */
const char *sp_str_inspect(const char *s);              /* the runtime archive (sp_str_cold.c) */
typedef struct sp_SymPolyHash sp_SymPolyHash;
sp_SymPolyHash *sp_SymPolyHash_new(void);               /* the runtime archive (sp_poly_cold.c) */
sp_RbVal sp_poly_set_poly(sp_RbVal v, sp_RbVal key, sp_RbVal val); /* the runtime archive (sp_poly_cold.c) */

/* A 0xff-marked rodata literal, so sp_str_byte_len reads its length correctly
   (matches spinel_rt.h's SPL). Used for the fixed tokens true/false/null. */
#define JSPL(s) (&("\xff" s)[1])

/* Growable buffer, finalized into a right-sized GC string at the end.

   It starts off the GC heap -- in the caller's stack array (JB_ON_STACK),
   which holds a short document such as an object's own #to_json with no
   allocation at all, and in a malloc'd block once it outgrows that -- and it
   has to: the escaper below reads an unrooted source through it -- one that
   may be a rodata literal, whose [-1] is not a marker byte for the collector
   to read -- and that is only safe while nothing in here can collect.

   A document walk, though, does not always return through its frame. A user
   #to_json can raise, throw, or return from a proc, and every one of those
   longjmps over the frame, leaving a malloc'd block owned by nothing at all.
   So a walk MOVES its buffer onto the GC string heap before it calls user code
   (jb_to_heap), into a slot it has rooted, and from then on the collector owns
   it: the landing frame drops that root along with every other root the walk
   was holding, whichever way the walk was left. Once moved, growing the buffer
   allocates -- so an append whose source is a GC string roots that source too
   (jb_gcs). The move happens at most once per walk, and not at all for a
   document with no user objects in it, which is why it costs nothing to
   measure. */
typedef struct {
  char *p; size_t len, cap;
  char *heap;   /* NULL while p is malloc'd; == p once moved, and the rooted slot */
  /* JSON.dump's options, zero for generate: a nesting limit of the
     caller's (0: none) in place of generate's 100, and NaN / Infinity
     written out rather than refused */
  int dump, dump_limit;
  int stk;      /* p is the caller's stack array: grown by a copy, never freed */
  /* the walk is laying out a user #to_json's own document again (the pretty
     printer's re-read), whose text CRuby writes as it is: its Strings are
     not checked as UTF-8 */
  int raw;
  /* JSON.generate's and pretty_generate's options, zero without them:
     ascii_only and script_safe as JB_ESC_* bits (jb_strn_esc), allow_nan,
     and a max_nesting of the caller's (limit_set; 0 for none) in place of
     the 100 levels */
  int esc, allow_nan, limit_set;
  long limit;
  /* the JSON::State the generated hook passes a program's #to_json, made at
     its first call in the walk (sp_json_hook_state in the generated C), and
     the depth of the value being written, the State's depth. The jbuf is on
     the walk's own stack, so a nested walk and another Thread's walk have
     their own State. */
  void *hook_state;
  int hook_depth;
} jbuf;
#define JB_ESC_ASCII  1   /* ascii_only: every character past ASCII as \uXXXX */
#define JB_ESC_SCRIPT 2   /* script_safe: "/", U+2028 and U+2029 escaped too */
#define JB_STACK_N 512
#define JB_ON_STACK(b, arr) do { memset(&(b), 0, sizeof (b)); (b).p = (arr); (b).cap = sizeof (arr); (b).stk = 1; } while (0)
/* what a walk that ends early, or the end of one, gives back: a malloc'd
   block; the stack array is the caller's, and a moved one the collector's */
static inline void jb_release(jbuf *b) { if (!b->heap && !b->stk) free(b->p); }
/* A moved buffer's grow, out of line: jb_add is inlined into loops that append
   a byte at a time, and a second allocator inside its body stops that. With
   the grow written inline, nm gives jb_add a symbol of its own and the
   generate benchmark goes from 1.98 s to 2.58 s. */
SP_COLD static SP_NOINLINE void jb_grow_heap(jbuf *b, size_t cap) {
  char *q = sp_str_alloc(cap);   /* collects; b->heap is the walk's root */
  if (b->len) memcpy(q, b->p, b->len);
  b->p = b->heap = q;
  b->cap = cap;
}
SP_COLD static SP_NOINLINE void jb_grow(jbuf *b, size_t n) {
  if (n > SIZE_MAX - b->len - 1) sp_oom_die();
  size_t need = b->len + n + 1;
  size_t cap;
  if (need < 1024) cap = 4096;
  else if (need < 65536) cap = need * 4;
  else cap = need > SIZE_MAX / 2 ? need : need * 2;
  if (b->heap) jb_grow_heap(b, cap);
  else if (b->stk) {
    char *q = (char *)malloc(cap);
    if (!q) sp_oom_die();
    if (b->len) memcpy(q, b->p, b->len);
    b->p = q; b->stk = 0;
    b->cap = cap;
  } else {
    b->p = (char *)realloc(b->p, cap);
    if (!b->p) sp_oom_die();
    b->cap = cap;
  }
}
static SP_ALWAYS_INLINE inline void jb_add(jbuf *b, const char *s, size_t n) {
  if (SP_UNLIKELY(n >= b->cap - b->len)) jb_grow(b, n);
  memcpy(b->p + b->len, s, n);
  b->len += n;
}
/* one byte, the walk's punctuation: stored directly while it fits (with
   jb_add's room for a terminator), where a one-byte copy through jb_add was a
   call and a memcpy per comma and colon */
static inline void jb_c(jbuf *b, char c) {
  if (SP_UNLIKELY(b->cap - b->len < 2)) jb_grow(b, 1);
  b->p[b->len++] = c;
}
/* Hand the buffer to the collector before running code that may not come back.
   The allocation here can collect, and that is safe at exactly this moment:
   b->heap is still NULL, so the walk's root marks nothing, and what it is
   copying out of is a malloc'd block the collector cannot touch. */
static void jb_to_heap(jbuf *b) {
  if (b->heap) return;
  size_t cap = b->cap ? b->cap : 1;
  char *q = sp_str_alloc(cap);
  if (b->len) memcpy(q, b->p, b->len);
  if (!b->stk) free(b->p);
  b->stk = 0;
  b->p = b->heap = q;
  b->cap = cap;
}
/* Append a GC string to a buffer that has moved: growing it allocates now, and
   the source is held in nothing but this argument slot -- the same reason
   sp_json_parse roots its input. A source with no marker byte in front of it must not come through
   here: the collector reads that byte. Every caller's does -- a fresh heap
   string, sp_str_empty, or a JSPL literal. */
static void jb_gcs_rooted(jbuf *b, const char *s, size_t n) {
  SP_GC_ROOT_STR(s);
  jb_add(b, s, n);
}
/* Every GC string a walk appends comes through here, once per scalar and once
   per key. Before the buffer moves nothing in jb_add can collect, so no root
   is pushed; the push is in its own function above to keep the cleanup it
   declares out of the path that runs when there is nothing to root. */
static inline void jb_gcs(jbuf *b, const char *s, size_t n) {
  if (b->heap) { jb_gcs_rooted(b, s, n); return; }
  jb_add(b, s, n);
}
static const char *jb_finish(jbuf *b) {
  char *r = sp_str_alloc(b->len);
  if (b->len) memcpy(r, b->p, b->len);
  sp_str_set_len(r, b->len);
  jb_release(b);
  return r;
}

/* The escape a byte takes in a JSON string: 0 for none, 'u' for \u00XX, and
   otherwise the letter after the backslash. */
static const char jb_esc[256] = {
  'u','u','u','u','u','u','u','u','b','t','n','u','f','r','u','u',
  'u','u','u','u','u','u','u','u','u','u','u','u','u','u','u','u',
  0, 0, '"', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  ['\\'] = '\\',
};
/* The length of the well-formed UTF-8 character at P, whose first byte is
   0x80 or above, or 0 when the bytes there are not one: a stray continuation
   byte, a sequence cut short, an overlong form, a surrogate half, or a code
   point past U+10FFFF (RFC 3629, as String#valid_encoding? reads it). Each
   of those is told by the lead byte and the range of the byte after it
   (RFC 3629's table), so no code point is put together. */
static inline size_t jb_utf8_len(const unsigned char *p, const unsigned char *end) {
  unsigned c = p[0];
  size_t left = (size_t)(end - p);
  if (c < 0xC2) return 0;                       /* a continuation byte, or C0/C1 (overlong) */
  if (c < 0xE0) return left >= 2 && (p[1] & 0xC0) == 0x80 ? 2 : 0;
  if (c < 0xF0) {
    if (left < 3) return 0;
    unsigned lo = c == 0xE0 ? 0xA0 : 0x80;      /* E0 80..9F is overlong */
    unsigned hi = c == 0xED ? 0x9F : 0xBF;      /* ED A0..BF is a surrogate half */
    return p[1] >= lo && p[1] <= hi && (p[2] & 0xC0) == 0x80 ? 3 : 0;
  }
  if (c < 0xF5) {
    if (left < 4) return 0;
    unsigned lo = c == 0xF0 ? 0x90 : 0x80;      /* F0 80..8F is overlong */
    unsigned hi = c == 0xF4 ? 0x8F : 0xBF;      /* F4 90.. is past U+10FFFF */
    return p[1] >= lo && p[1] <= hi && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80 ? 4 : 0;
  }
  return 0;                                     /* F5..FF start nothing */
}
/* CRuby's json refuses a String that is not valid UTF-8 rather than write
   bytes no JSON parser reads back. A text String gets the generator's own
   message. A binary one is taken when its bytes happen to be UTF-8 (CRuby
   warns that json 3.x will raise there; Spinel prints nothing), and otherwise
   fails converting to UTF-8, which names its first byte past ASCII, as
   ASCII-8BIT gives no such byte a character in UTF-8. */
SP_COLD static SP_NOINLINE SP_NORETURN void jb_bad_utf8(jbuf *b, const char *s, size_t n) {
  jb_release(b);
  if (sp_str_is_binary(s)) {
    unsigned char c = 0;
    for (size_t i = 0; i < n; i++)
      if ((unsigned char)s[i] >= 0x80) { c = (unsigned char)s[i]; break; }
    sp_raise_cls("JSON::GeneratorError", sp_sprintf("\"\\x%02X\" from ASCII-8BIT to UTF-8", c));
  }
  sp_raise_cls("JSON::GeneratorError", "source sequence is illegal/malformed utf-8");
}
/* Skip blocks of plain ASCII at the start of a run. The fixed-size scan
   lets the C compiler check the bytes together. Leave the first block that
   needs escaping or UTF-8 validation to the scalar loop. */
enum { JB_SCAN_BYTES = 16 };
static const char *jb_plain_prefix(const char *p, const char *end) {
  while (end - p >= JB_SCAN_BYTES) {
    unsigned char special = 0;
    for (int i = 0; i < JB_SCAN_BYTES; i++) {
      unsigned char c = (unsigned char)p[i];
      special |= (c < 0x20) | (c >= 0x80) | (c == '"') | (c == '\\');
    }
    if (special) break;
    p += JB_SCAN_BYTES;
  }
  return p;
}
/* A String quoted and escaped straight into the buffer, the bytes between two
   escapes copied as one run. S is read while the buffer grows, and a moved
   buffer's growth can collect: every caller's S is held by the document the
   walk has rooted (a value, a key, a Symbol's name) or is not on the GC heap,
   and the collector moves nothing, so it is still there to read. A byte past
   ASCII has to start a well-formed UTF-8 character, which is copied with its
   run; anything else raises (jb_bad_utf8). */
static void jb_strn_esc(jbuf *b, const char *s, size_t n);
SP_COLD static SP_NOINLINE void jb_strn_slow(jbuf *b, const char *s, size_t n, const char *p) {
  b->p[b->len++] = '"';
  const char *run = s, *end = s + n;
  const char *next_scan = end - p >= JB_SCAN_BYTES ? p + JB_SCAN_BYTES : end;
  unsigned char c;
  while (p < end) {
    c = (unsigned char)*p;
    char e = jb_esc[c];
    if (!e) {
      if (c < 0x80) {
        if (p >= next_scan) {
          p = jb_plain_prefix(p, end);
          /* Read the mixed block one byte at a time before scanning again. */
          next_scan = end - p >= JB_SCAN_BYTES ? p + JB_SCAN_BYTES : end;
          continue;
        }
        p++;
        continue;
      }
      /* a byte past ASCII: the characters from here to the next ASCII
         byte stay in the run, each checked as UTF-8 */
      const unsigned char *q = (const unsigned char *)p, *qe = (const unsigned char *)end;
      do {
        unsigned lead = *q;
        /* the common three-byte lead first: E1..EC and EE..EF take any
           continuation bytes */
        if (lead - 0xE1u < 0x0Fu && lead != 0xEDu && qe - q >= 3 &&
            ((q[1] & 0xC0u) | ((q[2] & 0xC0u) >> 2)) == 0xA0u) { q += 3; continue; }
        size_t k = jb_utf8_len(q, qe);
        if (!k) { if (!b->raw) jb_bad_utf8(b, s, n); k = 1; }
        q += k;
      } while (q < qe && *q >= 0x80);
      p = (const char *)q;
      continue;
    }
    if (p > run) jb_add(b, run, (size_t)(p - run));
    if (e == 'u') {
      char u[6] = { '\\', 'u', '0', '0', "0123456789abcdef"[c >> 4], "0123456789abcdef"[c & 15] };
      jb_add(b, u, 6);
    }
    else { char t[2] = { '\\', e }; jb_add(b, t, 2); }
    run = ++p;
  }
  if (p > run) jb_add(b, run, (size_t)(p - run));
  jb_c(b, '"');
}
static inline void jb_strn(jbuf *b, const char *s, size_t n) {
  if (SP_UNLIKELY(b->esc)) { jb_strn_esc(b, s, n); return; }
  if (SP_UNLIKELY(n > SIZE_MAX - 2)) sp_oom_die();
  if (SP_UNLIKELY(n + 2 >= b->cap - b->len)) jb_grow(b, n + 2);
  if (SP_UNLIKELY(!s || n == 0)) {
    char *out = b->p + b->len;
    out[0] = '"'; out[1] = '"';
    b->len += 2;
    return;
  }
  const char *p = s, *end = s + n;
  char *out = b->p + b->len;
  out[0] = '"';
  if (n < JB_SCAN_BYTES) {
    for (size_t i = 0; i < n; i++) {
      unsigned char c = (unsigned char)s[i];
      if (SP_UNLIKELY((c < 0x20) | (c >= 0x80) | (c == '"') | (c == '\\'))) {
        jb_strn_slow(b, s, n, s + i);
        return;
      }
      out[1 + i] = (char)c;
    }
    out[1 + n] = '"';
    b->len += n + 2;
    return;
  }
  char *dst = out + 1;
  while (end - p >= JB_SCAN_BYTES) {
    unsigned char special = 0;
    for (int i = 0; i < JB_SCAN_BYTES; i++) {
      unsigned char c = (unsigned char)p[i];
      special |= (c < 0x20) | (c >= 0x80) | (c == '"') | (c == '\\');
      dst[i] = (char)c;
    }
    if (SP_UNLIKELY(special)) { jb_strn_slow(b, s, n, p); return; }
    p += JB_SCAN_BYTES;
    dst += JB_SCAN_BYTES;
  }
  if (p < end) {
    const char *tail = end - JB_SCAN_BYTES;
    char *tdst = out + 1 + n - JB_SCAN_BYTES;
    unsigned char special = 0;
    for (int i = 0; i < JB_SCAN_BYTES; i++) {
      unsigned char c = (unsigned char)tail[i];
      special |= (c < 0x20) | (c >= 0x80) | (c == '"') | (c == '\\');
      tdst[i] = (char)c;
    }
    if (SP_UNLIKELY(special)) { jb_strn_slow(b, s, n, p); return; }
  }
  out[1 + n] = '"';
  b->len += n + 2;
}
/* jb_strn under ascii_only or script_safe, out of the common path. A
   character past ASCII is checked as UTF-8 as there, then written as
   \uXXXX under ascii_only (a surrogate pair past U+FFFF), and U+2028 and
   U+2029 as theirs under script_safe, which writes "/" as "\/" too, as
   CRuby's json does. */
static void jb_u16(jbuf *b, unsigned u) {
  char t[6] = { '\\', 'u', "0123456789abcdef"[(u >> 12) & 15], "0123456789abcdef"[(u >> 8) & 15],
                "0123456789abcdef"[(u >> 4) & 15], "0123456789abcdef"[u & 15] };
  jb_add(b, t, 6);
}
static const char *jb_plain_prefix_script(const char *p, const char *end) {
  while (end - p >= JB_SCAN_BYTES) {
    unsigned char special = 0;
    for (int i = 0; i < JB_SCAN_BYTES; i++) {
      unsigned char c = (unsigned char)p[i];
      special |= (c < 0x20) | (c >= 0x80) | (c == '"') | (c == '\\') | (c == '/');
    }
    if (special) break;
    p += JB_SCAN_BYTES;
  }
  return p;
}
static SP_NOINLINE void jb_strn_esc(jbuf *b, const char *s, size_t n) {
  jb_c(b, '"');
  if (s) {
    const unsigned char *run = (const unsigned char *)s;
    const unsigned char *p = run, *end = run + n;
    const unsigned char *next_scan = n >= JB_SCAN_BYTES ? p : end;
    int ascii = (b->esc & JB_ESC_ASCII) != 0;
    int script = (b->esc & JB_ESC_SCRIPT) != 0;
    while (p < end) {
      unsigned c = *p;
      if (c < 0x80) {
        char e = jb_esc[c];
        if (!e && c == '/' && script) e = '/';
        if (!e) {
          if (p >= next_scan) {
            p = (const unsigned char *)(script
                  ? jb_plain_prefix_script((const char *)p, (const char *)end)
                  : jb_plain_prefix((const char *)p, (const char *)end));
            next_scan = end - p >= JB_SCAN_BYTES ? p + JB_SCAN_BYTES : end;
            continue;
          }
          p++;
          continue;
        }
        if (p > run) jb_add(b, (const char *)run, (size_t)(p - run));
        if (e == 'u') jb_u16(b, c);
        else { char t[2] = { '\\', e }; jb_add(b, t, 2); }
        run = ++p;
        continue;
      }
      size_t k = jb_utf8_len(p, end);
      if (!k) {
        if (!b->raw) jb_bad_utf8(b, s, n);
        p++;   /* a re-read user document's byte, kept as is in the run */
        continue;
      }
      if (ascii) {
        if (p > run) jb_add(b, (const char *)run, (size_t)(p - run));
        unsigned cp = k == 2 ? (c & 0x1Fu) : k == 3 ? (c & 0x0Fu) : (c & 0x07u);
        for (size_t i = 1; i < k; i++) cp = (cp << 6) | (p[i] & 0x3Fu);
        if (cp >= 0x10000) { cp -= 0x10000; jb_u16(b, 0xD800 + (cp >> 10)); jb_u16(b, 0xDC00 + (cp & 0x3FF)); }
        else jb_u16(b, cp);
        p += k;
        run = p;
      } else if (script && k == 3 && c == 0xE2 && p[1] == 0x80 && (p[2] == 0xA8 || p[2] == 0xA9)) {
        /* U+2028 (E2 80 A8) and U+2029 (E2 80 A9) under script_safe */
        if (p > run) jb_add(b, (const char *)run, (size_t)(p - run));
        jb_u16(b, p[2] == 0xA8 ? 0x2028u : 0x2029u);
        p += 3;
        run = p;
      } else {
        p += k;
      }
    }
    if (p > run) jb_add(b, (const char *)run, (size_t)(p - run));
  }
  jb_c(b, '"');
}
/* A C string with no header to read a length from: a bare literal, an
   Integer's digits. It ends at its NUL. */
static void jb_str(jbuf *b, const char *s) { jb_strn(b, s, s ? strlen(s) : 0); }
/* A Spinel String, which may hold a NUL: its bytes run to its own length, and
   a NUL among them is written as \u0000, as CRuby's json writes it. */
static void jb_rstr(jbuf *b, const char *s) { jb_strn(b, s, sp_str_byte_len(s)); }
/* A Symbol's name. The symbol table's entries carry their length (see
   sp_sym_to_s), so a name may hold a NUL as a String does: `:"s\0t"` is
   written "s\u0000t", where strlen ended it at "s". */
static void jb_sym(jbuf *b, sp_sym id) {
  if (sp_sym_name_fn) jb_rstr(b, sp_sym_name_fn(id));
  else jb_strn(b, "", 0);
}
static const char *sp_json_sym(sp_sym id) {
  char stk[JB_STACK_N]; jbuf b; JB_ON_STACK(b, stk);
  jb_sym(&b, id);
  return jb_finish(&b);
}
const char *sp_json_str(const char *s) {
  char stk[JB_STACK_N]; jbuf b; JB_ON_STACK(b, stk);
  jb_str(&b, s);
  return jb_finish(&b);
}
static const char *sp_json_rstr(const char *s) {
  char stk[JB_STACK_N]; jbuf b; JB_ON_STACK(b, stk);
  jb_rstr(&b, s);
  return jb_finish(&b);
}
/* An Integer's digits into the buffer, as sp_int_to_s writes them */
static void jb_int(jbuf *b, sp_int n) {
  uint64_t u = n < 0 ? (uint64_t)(-(n + 1)) + 1 : (uint64_t)n;
  char t[24]; size_t len = (size_t)sp_u64_ndigits(u) + (n < 0);
  sp_u64_write_back(t + len, u);
  if (n < 0) t[0] = '-';
  jb_add(b, t, len);
}

/* A key that is an object may run a #to_s of the program's own, which may
   raise, throw, or return past the walk: the buffer moves to the heap first,
   as before any user code. */
static int sp_json_key_user_b(jbuf *b, sp_RbVal k);
static void sp_json_key_b(jbuf *b, sp_RbVal k) {
  if (SP_LIKELY(k.tag == SP_TAG_OBJ && k.cls_id == SP_BUILTIN_STRBUF && k.v.p && !sp_bsub_cls_fn)) {
    const struct sp_String_s *st = (const struct sp_String_s *)k.v.p;
    jb_strn(b, st->data, st->data ? (size_t)st->len : 0);
    return;
  }
  /* an object of the program's, or a String, Array or Hash subclass
     instance, is its class's #to_s, as json_object_i converts it */
  if (k.tag == SP_TAG_OBJ && k.v.p && sp_obj_to_s_fn && sp_json_key_user_b(b, k)) return;
  /* the usual keys straight into the buffer, without calling #to_s */
  if (sp_rbval_is_string(k)) {
    const struct sp_String_s *st = (const struct sp_String_s *)k.v.p;
    jb_strn(b, st->data, st->data ? (size_t)st->len : 0);
    return;
  }
  switch (k.tag) {
    case SP_TAG_SYM: jb_sym(b, (sp_sym)k.v.i); return;
    case SP_TAG_INT: jb_c(b, '"'); jb_int(b, k.v.i); jb_c(b, '"'); return;
    default: break;
  }
  if (k.tag == SP_TAG_BOOL) { jb_str(b, k.v.b ? "true" : "false"); return; }
  /* any other key is its #to_s, as CRuby's json generates it: a Float, nil,
     an Array, an object of the program's own. It is written through this
     buffer, so the walk's options escape it too, and rooted while the buffer
     grows. */
  if (k.tag == SP_TAG_OBJ || k.tag == SP_TAG_CLASS) jb_to_heap(b);
  const char *kt = sp_poly_to_s_fn ? sp_poly_to_s_fn(k) : "";
  SP_GC_ROOT_STR(kt);
  jb_rstr(b, kt);
}

/* A String held as its handle (SP_BUILTIN_STRBUF): a String the program
   changes in place, or an instance of a String subclass, which is boxed as
   its String (#7449). */
static int sp_json_is_strbuf(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF && v.v.p;
}
/* The value the user #to_json arm dispatches on: an instance of a String,
   Array or Hash subclass (boxed under the builtin's id) under its own class,
   read back through the generated program's hook, so the subclass's
   #to_json is called as CRuby's json calls it. */
static sp_RbVal sp_json_user_view(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id < 0 && v.v.p && sp_bsub_cls_fn) {
    int k = sp_bsub_cls_fn(v);
    if (k >= 0) v.cls_id = k;
  }
  return v;
}
/* An Array or Hash subclass instance's own #to_json, which CRuby's json
   calls where it writes a plain Array or Hash itself: its text, or NULL for
   a plain one or a subclass with none. */
static const char *sp_json_bsub_json(jbuf *b, sp_RbVal v) {
  if (!sp_obj_to_json_fn || !sp_bsub_cls_fn || v.cls_id >= 0 || !v.v.p) return NULL;
  int k = sp_bsub_cls_fn(v);
  if (k < 0) return NULL;
  jb_to_heap(b);   /* the user's method may raise, throw, or return past us */
  v.cls_id = k;
  return sp_obj_to_json_fn(v, b);
}

/* The name of a value's class, for the TypeError below */
static const char *sp_json_cls_name(sp_RbVal r) {
  if (r.tag == SP_TAG_NIL) return "NilClass";
  if (r.tag == SP_TAG_BOOL) return r.v.b ? "TrueClass" : "FalseClass";
  if (r.tag == SP_TAG_INT || r.tag == SP_TAG_BIGINT) return "Integer";
  if (r.tag == SP_TAG_FLT) return "Float";
  if (r.tag == SP_TAG_SYM) return "Symbol";
  r = sp_json_user_view(r);
  if (r.tag == SP_TAG_OBJ && r.cls_id >= 0 && sp_obj_cls_name_fn) return sp_obj_cls_name_fn(r.cls_id);
  int kind = r.tag == SP_TAG_OBJ && sp_json_kind_fn ? sp_json_kind_fn(r) : 0;
  return kind == 1 ? "Array" : kind == 2 ? "Hash" : "Object";
}
/* A key that is an object of the program's or a builtin subclass's
   instance: its class's #to_s, which must answer a String (CRuby's
   rb_convert_type and convert_string_subclass raise TypeError otherwise);
   an answer that is itself a String subclass instance is generated as a
   value, so its own #to_json writes the key. 0 where the class has no
   #to_s of its own to call, for the arms below. */
static int sp_json_key_user_b(jbuf *b, sp_RbVal k) {
  int ck = k.cls_id >= 0 ? k.cls_id : sp_bsub_cls_fn ? sp_bsub_cls_fn(k) : -1;
  if (ck < 0) return 0;
  jb_to_heap(b);   /* the class's own #to_s may raise, throw, or return past us */
  SP_GC_ROOT_RBVAL(k);
  int found = 0;
  sp_RbVal r = sp_obj_to_s_fn(ck, k.v.p, &found);
  if (!found) return 0;
  SP_GC_ROOT_RBVAL(r);
  if (!sp_rbval_is_string(r)) {
    const char *cn = sp_json_cls_name(k);
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to String (%s#to_s gives %s)", cn, cn, sp_json_cls_name(r)));
  }
  const char *uj = sp_json_is_strbuf(r) && sp_obj_to_json_fn && sp_bsub_cls_fn && sp_bsub_cls_fn(r) >= 0
                   ? sp_obj_to_json_fn(sp_json_user_view(r), b) : NULL;
  if (uj) { jb_gcs(b, uj, (size_t)sp_str_byte_len(uj)); return 1; }
  const char *us = sp_rbval_string_bytes(r);
  SP_GC_ROOT_STR(us);
  jb_rstr(b, us);
  return 1;
}

/* The generated hook's view of the walk w (a jbuf *): its State, the
   value's depth, and whether it is a JSON.dump walk, whose State has
   max_nesting of the dump's limit (0 for none). */
void *sp_json_walk_state(void *w) { return ((jbuf *)w)->hook_state; }
void sp_json_walk_keep(void *w, void *st) { ((jbuf *)w)->hook_state = st; }
int sp_json_walk_depth(void *w) { return ((jbuf *)w)->hook_depth; }
int sp_json_walk_dump(void *w) { return ((jbuf *)w)->dump; }
int sp_json_walk_limit(void *w) { return ((jbuf *)w)->dump_limit; }
int sp_json_walk_esc(void *w) { return ((jbuf *)w)->esc; }

static sp_RbVal sp_json_user_hook(sp_RbVal v, sp_RbVal st, sp_int depth) {
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(st);
  jbuf w; memset(&w, 0, sizeof w);
  w.hook_state = st.tag == SP_TAG_OBJ && st.cls_id >= 0 ? st.v.p : NULL;
  w.hook_depth = (int)depth;
  SP_GC_ROOT(w.hook_state);
  const char *t = sp_obj_to_json_fn(sp_json_user_view(v), &w);
  return t ? sp_box_str_new(t) : sp_box_nil();
}

/* JSON.__user_call: a program object's own #to_json called through the
   generated hook with the State walk's State st, at its depth, as json's
   generator calls obj.to_json(state): its String, CRuby's TypeError for an
   answer of another class, or nil where the hook has no arm for the class
   (the State walk calls the method itself) */
sp_RbVal sp_json_user_call(sp_RbVal v, sp_RbVal st, sp_int depth) {
  if (!sp_obj_to_json_fn || v.tag != SP_TAG_OBJ || !v.v.p) return sp_box_nil();
  return sp_json_user_hook(v, st, depth);
}

/* JSON.__user_json: what an object's or a Symbol's own #to_json answers --
   a String subclass's, a reopened builtin's (Symbol, Time) -- through the
   generated program's hook, as the C walk asks it, or nil where the program
   gives it none, for the Ruby layer's State walk. The hook is handed that
   walk's State st at its depth, as json's generator calls obj.to_json(state). */
sp_RbVal sp_json_user_text(sp_RbVal v, sp_RbVal st, sp_int depth) {
  if (!sp_obj_to_json_fn || !((v.tag == SP_TAG_OBJ && v.v.p) || v.tag == SP_TAG_SYM || v.tag == SP_TAG_CLASS)) return sp_box_nil();
  return sp_json_user_hook(v, st, depth);
}

/* A program #to_json whose answer may be of any class, as the generated
   hook (sp_obj_to_json) passes it back: a String's bytes, as the generator
   writes them; anything else CRuby's TypeError (generate_json's
   Check_Type). */
const char *sp_json_obj_text(sp_RbVal r) {
  if (sp_rbval_is_string(r)) return sp_rbval_string_bytes(r);
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected String)", sp_json_cls_name(r)));
  return NULL;
}

/* JSON.__user_to_s: the #to_s of a String, Array or Hash subclass
   instance's class, or of a program object's, as its answer is (of any
   class) in a one-element Array; nil where the class has none of its own,
   for the Ruby layer's key conversion (json_object_i) */
sp_RbVal sp_json_user_to_s(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || !sp_obj_to_s_fn) return sp_box_nil();
  int ck = v.cls_id >= 0 ? v.cls_id : sp_bsub_cls_fn ? sp_bsub_cls_fn(v) : -1;
  if (ck < 0) return sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  int found = 0;
  sp_RbVal r = sp_obj_to_s_fn(ck, v.v.p, &found);
  if (!found) return sp_box_nil();
  SP_GC_ROOT_RBVAL(r);
  sp_PolyArray *a = sp_PolyArray_new();
  sp_PolyArray_push(a, r);
  return sp_box_poly_array(a);
}

/* What an object with no #to_json of its own generates: a String held as
   its handle is a JSON string of its bytes, as a String literal is (CRuby's
   json reads a String subclass instance's bytes, not its #to_s); any other
   object is its #to_s, as Object#to_json is. */
/* (the runtime's class name of a boxed value, lib/sp_poly_cold.c: a builtin's
   -- Array, Hash, String -- or a program class's; not in the package header) */
extern const char *sp_poly_class_name(sp_RbVal v);
/* The name of r's class, as CRuby's TypeError spells it */
static const char *sp_json_type_name(sp_RbVal r) {
  return r.tag == SP_TAG_NIL ? "nil" : r.tag == SP_TAG_BOOL ? (r.v.b ? "true" : "false")
       : r.tag == SP_TAG_INT || r.tag == SP_TAG_BIGINT ? "Integer" : r.tag == SP_TAG_FLT ? "Float"
       : r.tag == SP_TAG_SYM ? "Symbol"
       : r.tag == SP_TAG_OBJ ? sp_poly_class_name(r) : "Object";   /* (a builtin's too: Array, Hash, String) */
}
/* The bytes of r, the answer of a program's #to_s or #to_json the generator
   called, which must be a String: anything else is CRuby's TypeError (its
   Check_Type). */
static const char *sp_json_string_answer(sp_RbVal r) {
  const char *s = sp_rbval_is_string(r) ? sp_rbval_string_bytes(r) : NULL;
  if (!s) sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected String)", sp_json_type_name(r)));
  return s;
}
/* The answer of a program's #to_json the generated hook (sp_obj_to_json)
   dispatched whose type the analysis left boxed -- a Struct's member, an
   attribute that may be nil, a poly slot: its String's bytes, or the
   TypeError, as the walk takes a #to_s answer above. */
const char *sp_json_user_answer(sp_RbVal r) {
  return sp_json_string_answer(r);
}
/* The text Object#to_json writes for v: a class's own #to_s, whose answer
   must be a String, as the generator takes it (`to_s.to_json`); anything
   else is CRuby's TypeError, where an interpolation (sp_poly_to_s) falls
   back to the default text. A super that is Object#to_json reads it too. */
const char *sp_json_object_text(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_obj_to_s_fn) {
    SP_GC_ROOT_RBVAL(v);
    int found = 0;
    sp_RbVal r = sp_obj_to_s_fn(v.cls_id, v.v.p, &found);
    if (found) return sp_json_string_answer(r);
  }
  return sp_poly_to_s(v);
}
static void sp_json_obj_text_b(jbuf *b, sp_RbVal v) {
  const char *t = sp_json_object_text(v);
  SP_GC_ROOT_STR(t);
  jb_rstr(b, t);
}

/* CRuby's json refuses to serialize past 100 levels of nesting, which is how
   it answers a structure that contains itself: `a << a; JSON.generate(a)` is a
   JSON::NestingError, not an endless document. The limit is on DEPTH, not on
   identity -- 100 levels of distinct arrays serialize and the 101st raises,
   whether or not anything repeats. */
#define SP_JSON_MAX_NESTING 100
/* For a dump with no limit (and a generate with max_nesting 0), a guard on
   the C stack, past which CRuby's own recursion overflows too (see
   sp_json_max_depth). */
#define SP_JSON_DUMP_GUARD 10000
SP_COLD static SP_NOINLINE SP_NORETURN void sp_json_too_deep(jbuf *b) {
  /* The walk's own raise, so the walk can hand it the buffer to release (#4355).
     One it has already moved onto the GC heap needs nothing: the collector
     takes that with the root the landing frame drops. */
  jb_release(b);
  if (b->dump && b->dump_limit > 0) sp_raise_cls("ArgumentError", "exceed depth limit");
  if (b->dump || (b->limit_set && (b->limit == 0 || b->limit > SP_JSON_DUMP_GUARD)))
    sp_raise_cls("SystemStackError", "stack level too deep");
  /* a max_nesting of N is passed by the container N levels down, and a
     negative one by the first, which CRuby counts as 0 */
  long lim = !b->limit_set ? SP_JSON_MAX_NESTING : b->limit < 0 ? 0 : b->limit;
  sp_raise_cls("JSON::NestingError",
               sp_sprintf("nesting of %ld is too deep. Did you try to serialize objects with circular references?", lim));
}
/* The deepest container a walk enters: generate's 100, a JSON.dump limit,
   or for a dump with none a guard on the C stack, past which CRuby's own
   recursion overflows too. Parsing with max_nesting disabled shares it. */
static int sp_json_max_depth(const jbuf *b) {
  if (b->limit_set)   /* a max_nesting of 0 is none, as dump's 0 */
    return b->limit == 0 ? SP_JSON_DUMP_GUARD : b->limit > SP_JSON_DUMP_GUARD ? SP_JSON_DUMP_GUARD :
           b->limit < 0 ? 0 : (int)b->limit;
  if (!b->dump) return SP_JSON_MAX_NESTING;
  return b->dump_limit > 0 ? b->dump_limit : SP_JSON_DUMP_GUARD;
}
/* ---- A Float's digits as the json generator writes them ----

   CRuby's json generator does not write a Float with Float#to_s. It prints
   the digits with Grisu2 (Florian Loitsch, "Printing Floating-Point Numbers
   Quickly and Accurately with Integers", PLDI 2010), which works in 64-bit
   integers with a one-unit margin for their rounding error. Its digits
   always read back as the value, but they are not always Float#to_s's: some
   are one digit longer than the shortest form, some last digits are not the
   closest, and a tie rounds up, not to even -- 93.677764892578125 is
   "93.67776489257813" here and "93.67776489257812" from Float#to_s. So this
   is Grisu2 with the generator's own choices, which fix every digit: the
   cached powers below, the least of them that scales the upper boundary to a
   binary exponent of at least -60, and a lower boundary a quarter ulp down
   whenever the fraction bits are zero. */

/* 10^k for k = -348, -340, ..., 340 as f * 2^e, f the 64-bit significand
   rounded to nearest. Printed by
     ruby -e '(-348..340).step(8) { |k| x = 10r**k
       e = x.numerator.bit_length - x.denominator.bit_length - 64
       e += 1 while x >= 2r**(e + 64); e -= 1 while x < 2r**(e + 63)
       f = (x / 2r**e).round; f, e = f / 2, e + 1 if f == 2**64
       printf("{0x%016xULL, %5d}, ", f, e) }' */
#define JG_POW10_N  87
#define JG_POW10_K0 (-348)
#define JG_POW10_DK 8
static const struct { uint64_t f; int e; } jg_pow10[JG_POW10_N] = {
  {0xfa8fd5a0081c0288ULL, -1220}, {0xbaaee17fa23ebf76ULL, -1193},
  {0x8b16fb203055ac76ULL, -1166}, {0xcf42894a5dce35eaULL, -1140},
  {0x9a6bb0aa55653b2dULL, -1113}, {0xe61acf033d1a45dfULL, -1087},
  {0xab70fe17c79ac6caULL, -1060}, {0xff77b1fcbebcdc4fULL, -1034},
  {0xbe5691ef416bd60cULL, -1007}, {0x8dd01fad907ffc3cULL,  -980},
  {0xd3515c2831559a83ULL,  -954}, {0x9d71ac8fada6c9b5ULL,  -927},
  {0xea9c227723ee8bcbULL,  -901}, {0xaecc49914078536dULL,  -874},
  {0x823c12795db6ce57ULL,  -847}, {0xc21094364dfb5637ULL,  -821},
  {0x9096ea6f3848984fULL,  -794}, {0xd77485cb25823ac7ULL,  -768},
  {0xa086cfcd97bf97f4ULL,  -741}, {0xef340a98172aace5ULL,  -715},
  {0xb23867fb2a35b28eULL,  -688}, {0x84c8d4dfd2c63f3bULL,  -661},
  {0xc5dd44271ad3cdbaULL,  -635}, {0x936b9fcebb25c996ULL,  -608},
  {0xdbac6c247d62a584ULL,  -582}, {0xa3ab66580d5fdaf6ULL,  -555},
  {0xf3e2f893dec3f126ULL,  -529}, {0xb5b5ada8aaff80b8ULL,  -502},
  {0x87625f056c7c4a8bULL,  -475}, {0xc9bcff6034c13053ULL,  -449},
  {0x964e858c91ba2655ULL,  -422}, {0xdff9772470297ebdULL,  -396},
  {0xa6dfbd9fb8e5b88fULL,  -369}, {0xf8a95fcf88747d94ULL,  -343},
  {0xb94470938fa89bcfULL,  -316}, {0x8a08f0f8bf0f156bULL,  -289},
  {0xcdb02555653131b6ULL,  -263}, {0x993fe2c6d07b7facULL,  -236},
  {0xe45c10c42a2b3b06ULL,  -210}, {0xaa242499697392d3ULL,  -183},
  {0xfd87b5f28300ca0eULL,  -157}, {0xbce5086492111aebULL,  -130},
  {0x8cbccc096f5088ccULL,  -103}, {0xd1b71758e219652cULL,   -77},
  {0x9c40000000000000ULL,   -50}, {0xe8d4a51000000000ULL,   -24},
  {0xad78ebc5ac620000ULL,     3}, {0x813f3978f8940984ULL,    30},
  {0xc097ce7bc90715b3ULL,    56}, {0x8f7e32ce7bea5c70ULL,    83},
  {0xd5d238a4abe98068ULL,   109}, {0x9f4f2726179a2245ULL,   136},
  {0xed63a231d4c4fb27ULL,   162}, {0xb0de65388cc8ada8ULL,   189},
  {0x83c7088e1aab65dbULL,   216}, {0xc45d1df942711d9aULL,   242},
  {0x924d692ca61be758ULL,   269}, {0xda01ee641a708deaULL,   295},
  {0xa26da3999aef774aULL,   322}, {0xf209787bb47d6b85ULL,   348},
  {0xb454e4a179dd1877ULL,   375}, {0x865b86925b9bc5c2ULL,   402},
  {0xc83553c5c8965d3dULL,   428}, {0x952ab45cfa97a0b3ULL,   455},
  {0xde469fbd99a05fe3ULL,   481}, {0xa59bc234db398c25ULL,   508},
  {0xf6c69a72a3989f5cULL,   534}, {0xb7dcbf5354e9beceULL,   561},
  {0x88fcf317f22241e2ULL,   588}, {0xcc20ce9bd35c78a5ULL,   614},
  {0x98165af37b2153dfULL,   641}, {0xe2a0b5dc971f303aULL,   667},
  {0xa8d9d1535ce3b396ULL,   694}, {0xfb9b7cd9a4a7443cULL,   720},
  {0xbb764c4ca7a44410ULL,   747}, {0x8bab8eefb6409c1aULL,   774},
  {0xd01fef10a657842cULL,   800}, {0x9b10a4e5e9913129ULL,   827},
  {0xe7109bfba19c0c9dULL,   853}, {0xac2820d9623bf429ULL,   880},
  {0x80444b5e7aa7cf85ULL,   907}, {0xbf21e44003acdd2dULL,   933},
  {0x8e679c2f5e44ff8fULL,   960}, {0xd433179d9c8cb841ULL,   986},
  {0x9e19db92b4e31ba9ULL,  1013}, {0xeb96bf6ebadf77d9ULL,  1039},
  {0xaf87023b9bf0ee6bULL,  1066},};

static int jg_clz64(uint64_t x) {   /* x != 0 */
#if defined(__GNUC__) || defined(__clang__)
  return __builtin_clzll(x);
#else
  int n = 0;
  while (!(x >> 63)) { x <<= 1; n++; }
  return n;
#endif
}

/* The high 64 bits of a * b, rounded half up. */
static uint64_t jg_mul_hi(uint64_t a, uint64_t b) {
#if defined(__SIZEOF_INT128__)
  return (uint64_t)(((__uint128_t)a * b + ((__uint128_t)1 << 63)) >> 64);
#else
  uint64_t a1 = a >> 32, a0 = (uint32_t)a, b1 = b >> 32, b0 = (uint32_t)b;
  uint64_t lo = a0 * b0, m1 = a0 * b1, m2 = a1 * b0;
  uint64_t carry = (lo >> 32) + (uint32_t)m1 + (uint32_t)m2 + (1ULL << 31);
  return a1 * b1 + (m1 >> 32) + (m2 >> 32) + (carry >> 32);
#endif
}

/* The last digit is one unit of `unit` (scaled) too high or right: step it
   down while the result stays inside the interval (rest + unit <= delta)
   and comes nearer to the value, which is `wdist` below the upper boundary
   that `rest` is also measured from. */
static void jg_weed(char *digs, int n, uint64_t delta, uint64_t rest, uint64_t unit, uint64_t wdist) {
  while (rest < wdist && delta - rest >= unit &&
         (rest + unit < wdist || wdist - rest > rest + unit - wdist)) {
    digs[n - 1]--;
    rest += unit;
  }
}

/* The digits of the scaled upper boundary `up` (binary point `s` bits up,
   32 <= s <= 60), stopping at the first that lands within `delta` of it;
   `wdist` is the value's own distance below it. Adds the power of ten of
   the last digit to *k and answers the count. */
static int jg_digits(uint64_t up, uint64_t delta, uint64_t wdist, int s, char *digs, int *k) {
  static const uint64_t p10[20] = {
    1ULL, 10ULL, 100ULL, 1000ULL, 10000ULL, 100000ULL, 1000000ULL, 10000000ULL,
    100000000ULL, 1000000000ULL, 10000000000ULL, 100000000000ULL,
    1000000000000ULL, 10000000000000ULL, 100000000000000ULL,
    1000000000000000ULL, 10000000000000000ULL, 100000000000000000ULL,
    1000000000000000000ULL, 10000000000000000000ULL };
  uint64_t mask = ((uint64_t)1 << s) - 1, frac = up & mask;
  /* up >= 2^62 - 1, so 3 <= whole < 2^32 */
  uint32_t whole = (uint32_t)(up >> s);
  /* from the whole part's first digit: a leading zero is not written, and
     cannot end the walk, as all of up is still left above it */
  int n = 0, kappa = 1;
  while (kappa < 10 && whole >= p10[kappa]) kappa++;
  while (kappa > 0) {
    uint32_t pow = (uint32_t)p10[--kappa];
    uint32_t d = whole / pow;
    whole -= d * pow;
    digs[n++] = (char)('0' + d);
    uint64_t rest = ((uint64_t)whole << s) + frac;
    if (rest <= delta) {
      *k += kappa;
      jg_weed(digs, n, delta, rest, (uint64_t)pow << s, wdist);
      return n;
    }
  }
  for (;;) {   /* ends within 17 digits: delta grows tenfold a step */
    frac *= 10; delta *= 10; kappa--;
    unsigned d = (unsigned)(frac >> s);
    frac &= mask;
    if (d || n) digs[n++] = (char)('0' + d);
    if (frac < delta) {
      *k += kappa;
      jg_weed(digs, n, delta, frac, mask + 1, wdist * p10[-kappa]);
      return n;
    }
  }
}

/* The json generator's digits of a finite, non-zero |v| into `digs` (no
   NUL, at most 17): answers their count, with *k set so that |v| reads back
   from digs * 10^*k. */
static int jg_grisu2(double v, char *digs, int *k) {
  uint64_t bits;
  memcpy(&bits, &v, sizeof bits);
  uint64_t m = bits & ((1ULL << 52) - 1);
  int be = (int)((bits >> 52) & 0x7ff), e = -1074;
  if (be) { m |= 1ULL << 52; e = be - 1075; }
  /* v = m * 2^e. Its boundaries lie halfway to its neighbours: the upper one
     (2m + 1) * 2^(e-1), the lower one (2m - 1) * 2^(e-1), or (4m - 1) *
     2^(e-2) when the fraction bits are zero -- as the generator takes it
     even for the least normal, whose lower neighbour is no nearer. All
     three are scaled to the upper one's normalized exponent. */
  int us = jg_clz64(2 * m + 1);
  uint64_t up = (2 * m + 1) << us;
  int ue = e - 1 - us;
  int ls = m == 1ULL << 52 ? 2 : 1;
  uint64_t lo = ((m << ls) - 1) << (us + 1 - ls);
  uint64_t w = m << (us + 1);   /* = m << jg_clz64(m) */
  /* the least cached power that scales the upper boundary to a binary
     exponent of at least -60 (the next would pass -32): from an estimate,
     stepped to it */
  int i = (int)(((-61 - ue) * 0.30102999566398114 + 348) / JG_POW10_DK);
  if (i < 0) i = 0;
  if (i > JG_POW10_N - 1) i = JG_POW10_N - 1;
  while (i < JG_POW10_N - 1 && ue + jg_pow10[i].e + 64 < -60) i++;
  while (i > 0 && ue + jg_pow10[i - 1].e + 64 >= -60) i--;
  uint64_t c = jg_pow10[i].f;
  int s = -(ue + jg_pow10[i].e + 64);
  w = jg_mul_hi(w, c);
  up = jg_mul_hi(up, c) - 1;   /* a unit inside each boundary, for the */
  lo = jg_mul_hi(lo, c) + 1;   /* rounding of the products */
  *k = -(JG_POW10_K0 + JG_POW10_DK * i);
  return jg_digits(up, up - lo, up - w, s, digs, k);
}

/* A Float as the json generator writes it: its Grisu2 digits (jg_grisu2,
   above), then a whole number with a ".0" while the exponent is under 15, a
   plain decimal for a fraction down to 1e-7 (or one whose exponent is under
   10), and scientific notation otherwise, the exponent unpadded -- "1e+20",
   "0.00000015", "1e-10". Float#to_s writes some of these differently
   ("1.0e+20", "1.5e-07"), and some digits too. */
static int sp_json_float_fmt(double d, char out[64]) {
  int neg = signbit(d) != 0;
  char digits[32]; int nd = 1, K = 0;   /* value = digits * 10^K */
  digits[0] = '0';
  if (d != 0.0) nd = jg_grisu2(d, digits, &K);
  int ex = K + nd - 1; if (ex < 0) ex = -ex;
  int o = 0;
  if (neg) out[o++] = '-';
  if (K >= 0 && ex < 15) {
    memcpy(out + o, digits, nd); o += nd;
    for (int i = 0; i < K; i++) out[o++] = '0';
    out[o++] = '.'; out[o++] = '0';
  }
  else if (K < 0 && (K > -7 || ex < 10)) {
    int off = nd + K;
    if (off <= 0) {
      out[o++] = '0'; out[o++] = '.';
      for (int i = 0; i < -off; i++) out[o++] = '0';
      memcpy(out + o, digits, nd); o += nd;
    }
    else {
      memcpy(out + o, digits, off); o += off;
      out[o++] = '.';
      memcpy(out + o, digits + off, nd - off); o += nd - off;
    }
  }
  else {
    out[o++] = digits[0];
    if (nd > 1) { out[o++] = '.'; memcpy(out + o, digits + 1, nd - 1); o += nd - 1; }
    o += snprintf(out + o, (size_t)(64 - o), "e%c%d", K + nd - 1 < 0 ? '-' : '+', ex);
  }
  return o;
}
static const char *sp_json_float(double d) {
  char out[64]; int o = sp_json_float_fmt(d, out);
  char *r = sp_str_alloc((size_t)o);
  memcpy(r, out, (size_t)o);
  sp_str_set_len(r, (size_t)o);
  return r;
}

/* Everything but a container: the leaf arms, answering one GC string. */
static const char *sp_json_scalar_o(sp_RbVal v, int allow_nan) {
  if (sp_rbval_is_string(v)) return sp_json_rstr(sp_rbval_string_bytes(v));
  switch (v.tag) {
    case SP_TAG_INT:  return sp_int_to_s(v.v.i);
    case SP_TAG_BIGINT: return sp_bigint_to_s((sp_Bigint *)v.v.p);
    case SP_TAG_FLT:
      /* Infinity and NaN are not JSON: CRuby refuses them rather than write
         a document no parser reads back -- except JSON.dump, which writes
         them (its allow_nan) */
      if (allow_nan && isnan(v.v.f)) return JSPL("NaN");
      if (allow_nan && isinf(v.v.f)) return v.v.f > 0 ? JSPL("Infinity") : JSPL("-Infinity");
      if (isinf(v.v.f))
        sp_raise_cls("JSON::GeneratorError", v.v.f > 0 ? "Infinity not allowed in JSON" : "-Infinity not allowed in JSON");
      if (isnan(v.v.f)) sp_raise_cls("JSON::GeneratorError", "NaN not allowed in JSON");
      return sp_json_float(v.v.f);
    case SP_TAG_BOOL: return v.v.b ? JSPL("true") : JSPL("false");
    case SP_TAG_NIL:  return JSPL("null");
    case SP_TAG_SYM:  return sp_json_sym((sp_sym)v.v.i);
    default: return JSPL("null");
  }
}
static const char *sp_json_scalar(sp_RbVal v) { return sp_json_scalar_o(v, 0); }
static void sp_json_val_b(jbuf *b, sp_RbVal v, int depth);
/* A compact document is appended into ONE buffer for the whole walk, as the
   pretty form below already does, so the walk has exactly one allocation to
   account for.

   That buffer is released whichever way the walk is left. Its own nesting
   error is handed it to free. The raises it cannot be handed -- a user
   #to_json that raises, throws or returns from a proc, and a #to_json answer
   that does not parse -- leave this frame without coming back to it, so the
   walk moves the buffer to the collector before it calls any of that code. */
const char *sp_json_val(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ && v.tag != SP_TAG_CLASS && !(v.tag == SP_TAG_SYM && sp_obj_to_json_fn)) return sp_json_scalar(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF && v.v.p && SP_LIKELY(!sp_bsub_cls_fn)) {
    const struct sp_String_s *st = (const struct sp_String_s *)v.v.p;
    char stk[JB_STACK_N]; jbuf b; JB_ON_STACK(b, stk);
    jb_strn(&b, st->data, st->data ? (size_t)st->len : 0);
    return jb_finish(&b);
  }
  SP_GC_ROOT_RBVAL(v);   /* see sp_json_pretty below */
  char stk[JB_STACK_N]; jbuf b; JB_ON_STACK(b, stk);
  SP_GC_ROOT_STR(b.heap);
  SP_GC_ROOT(b.hook_state);
  sp_json_val_b(&b, v, 0);
  return jb_finish(&b);
}
/* JSON.dump(obj[, limit]): generate with dump's options -- no nesting cap
   but the caller's LIMIT (0 for none; past it, ArgumentError "exceed depth
   limit"), and NaN / Infinity written out */
const char *sp_json_dump(sp_RbVal v, sp_int limit) {
  if (v.tag != SP_TAG_OBJ && v.tag != SP_TAG_CLASS && !(v.tag == SP_TAG_SYM && sp_obj_to_json_fn)) return sp_json_scalar_o(v, 1);
  SP_GC_ROOT_RBVAL(v);
  char stk[JB_STACK_N]; jbuf b; JB_ON_STACK(b, stk);
  b.dump = 1;
  b.dump_limit = limit > 0 ? (int)(limit > SP_JSON_DUMP_GUARD ? SP_JSON_DUMP_GUARD : limit) : 0;
  SP_GC_ROOT_STR(b.heap);
  SP_GC_ROOT(b.hook_state);
  sp_json_val_b(&b, v, 0);
  return jb_finish(&b);
}
/* A leaf in the walk: the common ones written into the buffer, where each
   used to be a GC string of its own (sp_json_scalar_o's) copied in and left
   for the collector -- a dozen per small object; the rest (a Bigint,
   NaN and the Infinities, which raise or are dump's) as before. */
static void sp_json_leaf_b(jbuf *b, sp_RbVal v) {
  if (sp_rbval_is_string(v)) { jb_rstr(b, sp_rbval_string_bytes(v)); return; }
  switch (v.tag) {
    case SP_TAG_INT: jb_int(b, v.v.i); return;
    case SP_TAG_FLT:
      if (isfinite(v.v.f)) { char out[64]; jb_add(b, out, (size_t)sp_json_float_fmt(v.v.f, out)); return; }
      /* NaN and the Infinities raise below unless this is dump's walk: the
         walk's buffer is released first, as for its other raises */
      if (!b->dump && !b->allow_nan) jb_release(b);
      break;
    case SP_TAG_SYM:
      /* a reopened Symbol's own #to_json, which CRuby's json calls (it
         writes only Integer, Float, String, nil, true and false itself);
         the hook answers NULL where the program has none */
      if (sp_obj_to_json_fn) {
        jb_to_heap(b);   /* the user's method may raise, throw, or return past us */
        const char *uj = sp_obj_to_json_fn(v, b);
        if (uj) { jb_gcs(b, uj, (size_t)sp_str_byte_len(uj)); return; }
      }
      jb_sym(b, (sp_sym)v.v.i); return;
    case SP_TAG_CLASS:
      if (sp_obj_to_json_fn) {
        jb_to_heap(b);   /* the user's method may raise, throw, or return past us */
        const char *uj = sp_obj_to_json_fn(v, b);
        if (uj) { jb_gcs(b, uj, (size_t)sp_str_byte_len(uj)); return; }
      }
      jb_to_heap(b);
      sp_json_obj_text_b(b, v);
      return;
    case SP_TAG_BOOL: if (v.v.b) jb_add(b, "true", 4); else jb_add(b, "false", 5); return;
    case SP_TAG_NIL: jb_add(b, "null", 4); return;
    default: break;
  }
  const char *sc = sp_json_scalar_o(v, b->dump || b->allow_nan);
  jb_gcs(b, sc, strlen(sc));
}
/* `depth` counts the containers already entered, so a container reached at
   depth 100 would be the 101st level. */
static void sp_json_val_b(jbuf *b, sp_RbVal v, int depth) {
  b->hook_depth = depth;
  if (v.tag != SP_TAG_OBJ) { sp_json_leaf_b(b, v); return; }
  if (v.cls_id == SP_BUILTIN_STRBUF && v.v.p) {
    if (SP_UNLIKELY(sp_bsub_cls_fn != NULL)) {
      const char *uj = sp_json_bsub_json(b, v);
      if (uj) { jb_gcs(b, uj, (size_t)sp_str_byte_len(uj)); return; }
    }
    const struct sp_String_s *st = (const struct sp_String_s *)v.v.p;
    jb_strn(b, st->data, st->data ? (size_t)st->len : 0);
    return;
  }
  int kind = sp_json_kind_fn ? sp_json_kind_fn(v) : 0;
  if (kind == 1 || kind == 2) {
    SP_GC_ROOT_RBVAL(v);
    const char *uj = sp_json_bsub_json(b, v);
    if (uj) { jb_gcs(b, uj, (size_t)sp_str_byte_len(uj)); return; }
    if (kind == 1) {  /* array */
      if (depth >= sp_json_max_depth(b)) sp_json_too_deep(b);
      sp_int n = sp_json_len_fn(v);
      if (n == 0) { jb_add(b, "[]", 2); return; }
      jb_c(b, '[');
      for (sp_int i = 0; i < n; i++) {
        /* an element's own #to_json may have shortened the Array */
        if (i && b->heap && i >= sp_json_len_fn(v)) break;
        if (i) jb_c(b, ',');
        sp_json_val_b(b, sp_json_aref_fn(v, i), depth + 1);
      }
      jb_c(b, ']');
      return;
    }
    /* kind == 2: hash */
    if (depth >= sp_json_max_depth(b)) sp_json_too_deep(b);
    sp_int n = sp_json_len_fn(v);
    if (n == 0) { jb_add(b, "{}", 2); return; }
    jb_c(b, '{');
    /* the pair outlives the Hash slot it came from while the key's #to_s
       runs, should that #to_s take it out of the Hash; hoisted out of the
       loop so each entry avoids pushing and popping two GC roots */
    sp_RbVal k = sp_box_nil(), val = sp_box_nil();
    SP_GC_ROOT_RBVAL(k);
    SP_GC_ROOT_RBVAL(val);
    for (sp_int i = 0; i < n; i++) {
      /* a key's own #to_s may have emptied the Hash (only after user code
         moves the buffer onto the heap) */
      if (i && b->heap && i >= sp_json_len_fn(v)) break;
      if (i) jb_c(b, ',');
      sp_json_hpair_fn(v, i, &k, &val);
      b->hook_depth = depth + 1;   /* (a key's own hook runs inside the Hash, as the State's depth is there) */
      sp_json_key_b(b, k);
      jb_c(b, ':');
      sp_json_val_b(b, val, depth + 1);
    }
    jb_c(b, '}');
    return;
  }
  /* An object serializes the way CRuby's json does, and CRuby's json is method
     dispatch: `require "json"` mixes #to_json into Object and into each core
     class, and JSON.generate calls it. So a class with its own #to_json wins,
     and everything else lands on Object#to_json -- which is `to_s.to_json`, a
     JSON *string*. Struct has no override of its own there (the method's owner
     for a Struct is the Object module), which is why a Struct reads as
     "#<struct S x=1>" rather than as its members.

     Spinel reaches the same two answers by a different road, since it has no
     runtime method table to mix a module into: the user arm is the
     sp_obj_to_json_fn hook the generated program installs, and the fallback is
     sp_poly_to_s, which dispatches the class's own #to_s and otherwise renders
     the default #<Name:0x..>. The observable result is CRuby's for both.

     It used to reflect an object into a hash of its members here instead, so
     JSON.generate(Struct.new(:x).new(1)) answered {"x":1} where CRuby answers
     "#<struct S x=1>" -- and a plain object with no reflection answered null,
     which is not any Ruby's answer (#4387). */
  /* the answer is a Ruby String, appended by its own length: a NUL inside it
     is the user's to keep */
  if (sp_obj_to_json_fn) {
    jb_to_heap(b);   /* the user's method may raise, throw, or return past us */
    const char *uj = sp_obj_to_json_fn(sp_json_user_view(v), b);
    if (uj) { jb_gcs(b, uj, (size_t)sp_str_byte_len(uj)); return; }
  }
  { jb_to_heap(b);   /* the class's own #to_s can raise or allocate */
    sp_json_obj_text_b(b, v); }
}

/* ---------- JSON.pretty_generate ----------
   CRuby's pretty format: two-space indent per level, ": " key separator,
   containers multiline with the closer at the parent's indent; empty
   containers stay "{}" / "[]". Scalars delegate to the flat serializer. */

static const char sp_json_indent_buf[67] =
  ",\n"
  "        " "        " "        " "        "
  "        " "        " "        " "        ";
SP_COLD static SP_NOINLINE void sp_json_indent_deep(jbuf *b, int comma, int depth) {
  const char *src = comma ? sp_json_indent_buf : sp_json_indent_buf + 1;
  size_t pfx = comma ? 2 : 1;
  jb_add(b, src, pfx + 64);
  int rem = depth - 32;
  while (rem > 32) {
    jb_add(b, sp_json_indent_buf + 2, 64);
    rem -= 32;
  }
  jb_add(b, sp_json_indent_buf + 2, (size_t)rem * 2);
}
static inline void sp_json_indent_line(jbuf *b, int comma, int depth) {
  if (SP_LIKELY(depth <= 32)) {
    const char *src = comma ? sp_json_indent_buf : sp_json_indent_buf + 1;
    size_t n = (comma ? 2u : 1u) + (size_t)depth * 2u;
    if (SP_LIKELY(n <= 16 && b->cap - b->len > 16)) {
      /* Fixed 16-byte copy: compiles to a single vector load/store with no
         libc memcpy call; both src (>= 65 bytes) and dst (> 16 bytes free)
         are strictly in bounds, and b->len advances by the exact length n. */
      memcpy(b->p + b->len, src, 16);
      b->len += n;
      return;
    }
    jb_add(b, src, n);
    return;
  }
  sp_json_indent_deep(b, comma, depth);
}

static void sp_json_pretty_val(jbuf *b, sp_RbVal v, int depth);
/* the user's #to_json answers a compact document; re-read so it lays out
   with the surrounding indentation instead of on one line */
static void sp_json_pretty_user(jbuf *b, const char *uj, int depth) {
  /* the re-parsed document is this walk's only reference to it */
  sp_RbVal d = sp_json_parse(uj);
  SP_GC_ROOT_RBVAL(d);
  /* written as the user's text has it: neither checked as UTF-8 nor
     escaped for ascii_only or script_safe */
  int raw = b->raw, esc = b->esc;
  b->raw = 1;
  b->esc = 0;
  sp_json_pretty_val(b, d, depth);
  b->raw = raw;
  b->esc = esc;
}

static void sp_json_pretty_val(jbuf *b, sp_RbVal v, int depth) {
  b->hook_depth = depth;
  if (b->raw && sp_rbval_is_string(v)) {
    /* A String of a re-read document goes straight into the buffer. */
    jb_rstr(b, sp_rbval_string_bytes(v));
    return;
  }
  if (v.tag == SP_TAG_OBJ) {
    if (v.cls_id == SP_BUILTIN_STRBUF && v.v.p) {
      if (SP_UNLIKELY(sp_bsub_cls_fn != NULL)) {
        const char *uj = sp_json_bsub_json(b, v);
        if (uj) { sp_json_pretty_user(b, uj, depth); return; }
      }
      const struct sp_String_s *st = (const struct sp_String_s *)v.v.p;
      jb_strn(b, st->data, st->data ? (size_t)st->len : 0);
      return;
    }
    int kind = sp_json_kind_fn ? sp_json_kind_fn(v) : 0;
    if (kind == 1 || kind == 2) {   /* (an Array or Hash subclass's own #to_json) */
      SP_GC_ROOT_RBVAL(v);
      const char *uj = sp_json_bsub_json(b, v);
      if (uj) { sp_json_pretty_user(b, uj, depth); return; }
      if (kind == 1) {  /* array */
        if (depth >= sp_json_max_depth(b)) sp_json_too_deep(b);
        sp_int n = sp_json_len_fn(v);
        if (n == 0) { jb_add(b, "[]", 2); return; }
        jb_c(b, '[');
        for (sp_int i = 0; i < n; i++) {
          if (i && b->heap && i >= sp_json_len_fn(v)) break;
          sp_json_indent_line(b, i != 0, depth + 1);
          sp_json_pretty_val(b, sp_json_aref_fn(v, i), depth + 1);
        }
        sp_json_indent_line(b, 0, depth);
        jb_c(b, ']');
        return;
      }
      /* kind == 2: hash */
      if (depth >= sp_json_max_depth(b)) sp_json_too_deep(b);
      sp_int n = sp_json_len_fn(v);
      if (n == 0) { jb_add(b, "{}", 2); return; }
      jb_c(b, '{');
      sp_RbVal k = sp_box_nil(), val = sp_box_nil();
      SP_GC_ROOT_RBVAL(k);
      SP_GC_ROOT_RBVAL(val);
      for (sp_int i = 0; i < n; i++) {
        if (i && b->heap && i >= sp_json_len_fn(v)) break;   /* as in the compact walk */
        sp_json_indent_line(b, i != 0, depth + 1);
        sp_json_hpair_fn(v, i, &k, &val);
        b->hook_depth = depth + 1;   /* (as in the compact walk) */
        sp_json_key_b(b, k);
        jb_add(b, ": ", 2);
        sp_json_pretty_val(b, val, depth + 1);
      }
      sp_json_indent_line(b, 0, depth);
      jb_c(b, '}');
      return;
    }
    /* the user's own #to_json, laid out by sp_json_pretty_user */
    if (sp_obj_to_json_fn) {
      jb_to_heap(b);   /* the user's method may raise, throw, or return past us */
      const char *uj = sp_obj_to_json_fn(sp_json_user_view(v), b);
      if (uj) { sp_json_pretty_user(b, uj, depth); return; }
    }
    /* Same fallback as the flat walk: Object#to_json is to_s.to_json, and a
       JSON string has no interior structure for the pretty printer to lay out,
       so it renders identically either way. */
    { jb_to_heap(b);
      sp_json_obj_text_b(b, v); }
    return;
  }
  if (v.tag == SP_TAG_CLASS) {
    if (sp_obj_to_json_fn) {
      jb_to_heap(b);   /* the user's method may raise, throw, or return past us */
      const char *uj = sp_obj_to_json_fn(v, b);
      if (uj) { sp_json_pretty_user(b, uj, depth); return; }
    }
    jb_to_heap(b);
    sp_json_obj_text_b(b, v);
    return;
  }
  /* a leaf into this buffer, as the compact walk writes it, so a String
     that is not UTF-8 or a NaN raises with this walk's buffer released */
  sp_json_leaf_b(b, v);
}

/* The document is rooted for the walk, for the reason sp_json_parse roots its
   input and the reflection arms root theirs: a caller that hands over an
   expression -- JSON.generate(Foo.new) -- holds it in nothing but the C
   argument slot, and everything the walk reaches is reached through it. The
   walk allocates from its first escaped string onward, and moving the buffer
   to the heap allocates too, so an unrooted document is read after it is
   freed. */
const char *sp_json_pretty(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  char stk[JB_STACK_N]; jbuf b; JB_ON_STACK(b, stk);
  SP_GC_ROOT_STR(b.heap);
  SP_GC_ROOT(b.hook_state);
  sp_json_pretty_val(&b, v, 0);
  return jb_finish(&b);
}
/* JSON.generate(obj, opts) and JSON.pretty_generate(obj, opts), once the
   generated program has read the options (sp_json_generate_options in
   spinel_rt.h): ESC is JB_ESC_* bits, and LIMIT_SET says MAX_NESTING was
   given (0 for none). A leaf goes through the buffer too, so the options
   reach a document that is a single String. */
const char *sp_json_generate_with(sp_RbVal v, int esc, int allow_nan, int limit_set, sp_int max_nesting, int pretty) {
  SP_GC_ROOT_RBVAL(v);
  char stk[JB_STACK_N]; jbuf b; JB_ON_STACK(b, stk);
  b.esc = esc;
  b.allow_nan = allow_nan;
  b.limit_set = limit_set;
  b.limit = (long)max_nesting;
  SP_GC_ROOT_STR(b.heap);
  SP_GC_ROOT(b.hook_state);
  if (pretty) sp_json_pretty_val(&b, v, 0);
  else sp_json_val_b(&b, v, 0);
  return jb_finish(&b);
}

/* ---------- JSON.parse ----------
   A recursive-descent parser producing boxed poly values: scalars and arrays
   are built directly from the package ABI (sp_box_*, sp_PolyArray); objects use
   the installed hash-builder hooks (the generated TU owns the hash type). Each
   in-progress container is GC-rooted so a nested allocation can't collect it. */

/* An object's keys repeat across the objects of an array (`[{"x": ..}, {"x": ..}]`):
   a key read inside an array is kept, as the frozen key a Hash stores as is
   (sp_hash_key_from_bytes), and handed out again for the same bytes. It is
   ruby/json's per-parse name cache: a sorted array searched by length and
   bytes, for keys of at most JP_KEY_MAX bytes that begin with a letter (an
   identifier, where an id or a number key would only fill it), with no
   eviction once it is full. It lives for one parse, in the reader, and
   nothing in the parse runs the program's code. A Hash need not keep a key
   the cache hands it (one with the same bytes written with an escape came
   first; symbolize_names: makes a Symbol of it), so the cache holds its keys
   itself: `held`, an array the parse roots, made at the first key cached. */
#define JP_KEYS 63
#define JP_KEY_MAX 55
typedef struct { const char *key; size_t len; sp_sym sym; } jkey;
typedef struct {
  const char *p, *end;
  const char *start;
  int allow_duplicate_key;
  /* JSON.parse's allow_nan, allow_trailing_comma,
     allow_control_characters, and symbolize_names */
  int allow_nan, allow_trailing_comma, allow_control_characters, symbolize, poly_sym;
  sp_int max_nesting;           /* zero disables the nesting check */
  int in_array;                 /* arrays open around the read */
  int nkeys; jkey keys[JP_KEYS];   /* by length, then bytes */
  sp_RbVal *held;               /* the cached keys, kept alive for the parse */
  /* decimal_class: a float is answered as its text, a String also pushed
     here (a PolyArray the parse roots), so JSON::Parser can tell it from a
     JSON string by identity; NULL otherwise */
  sp_RbVal *dec;
} jrd;

/* A parse error says what json 2.18.0's parser (the gate's reference, Ruby
   4.0.9) says, at the place it says it (raise_parse_error there): the
   message, then with `frag` the input from `at` (below), then the line and
   column of `at`, which the error's #line and #column answer too.
   - The column counts the bytes back from `at`, itself included, to the
     newline before it; the line counts the newlines before that one. So the
     line is one short past the first line, and an error on a newline is at
     column 0. `at` may be the end, or one past it (a string ending in a
     backslash), and counts as a byte there that is not a newline.
   - The input is "EOF" at the end. Elsewhere it is up to 32 bytes, up to
     the first NUL, newline, space, tab or CR, quoted, less a last character
     past ASCII (complete or not, as json 2.18.0 cuts it). When the byte at
     `at` is itself one of those five, it is the rest of the input up to its
     first NUL, unquoted. */
static SP_NORETURN void jp_raise(jrd *j, const char *at, const char *msg, int frag) {
  ptrdiff_t i = at - j->start, n = j->end - j->start;
  long column = 0, line = 1;
  while (i >= 0) {
    int nl = i < n && j->start[i] == '\n';
    i--;
    if (nl) break;
    column++;
  }
  for (; i >= 0; i--) if (j->start[i] == '\n') line++;
  /* the fragment is written into the message itself, by its length: the
     unquoted rest of a long input is not copied once more on the way */
  const char *body = "", *quote = "";
  size_t len = 0;
  if (frag) {
    if (at >= j->end) { body = "EOF"; len = 3; }
    else {
      size_t left = (size_t)(j->end - at);
      while (len < 32 && len < left) {
        char c = at[len];
        if (!c || c == '\n' || c == ' ' || c == '\t' || c == '\r') break;
        len++;
      }
      if (len) {
        /* at[len - 1] is json 2.18.0's buffer[len] */
        while (len && (unsigned char)at[len - 1] >= 0x80 && (unsigned char)at[len - 1] < 0xC0) len--;
        if (len && (unsigned char)at[len - 1] >= 0xC0) len--;
        quote = "'";
      }
      else {
        const char *z = memchr(at, 0, left);
        len = z ? (size_t)(z - at) : left;
      }
      body = at;
    }
  }
  if (len > INT_MAX) len = INT_MAX;
  const char *m = sp_sprintf("%s%s%.*s%s at line %ld column %ld", msg, quote, (int)len, body, quote, line, column);
  sp_raise_parse_error("JSON::ParserError", m, line, column);
}
/* Whitespace, and the comments json 2.18.0 takes by default between tokens
   (`// ...` to the end of the line, `/ * ... * /`). Comments are rare so
   keep them out-of-line and inline the whitespace fast path. */
SP_COLD static SP_NOINLINE void jp_ws_comment(jrd *j) {
  const char *start = j->p++;
  if (j->p < j->end && *j->p == '/') {
    const char *nl = (const char *)memchr(j->p, '\n', (size_t)(j->end - j->p));
    j->p = nl ? nl + 1 : j->end;
  } else if (j->p < j->end && *j->p == '*') {
    j->p++;
    for (;;) {
      const char *star = (const char *)memchr(j->p, '*', (size_t)(j->end - j->p));
      if (!star) jp_raise(j, start, "unterminated comment, expected closing '*/'", 0);
      j->p = star + 1;
      if (j->p < j->end && *j->p == '/') { j->p++; break; }
    }
  } else {
    jp_raise(j, start, "unexpected token ", 1);
  }
}
static inline void jp_ws(jrd *j) {
  const char *p = j->p, *end = j->end;
  while (p < end) {
    unsigned char c = (unsigned char)*p;
    if (c > ' ') {
      if (SP_LIKELY(c != '/')) break;
      j->p = p;
      jp_ws_comment(j);
      p = j->p;
      continue;
    }
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { p++; continue; }
    break;
  }
  j->p = p;
}
static sp_RbVal jp_value(jrd *j, int depth);

/* A configured limit answers first; past the guard, whatever the limit, the
   parse raises as CRuby's recursive parser does rather than run off the C stack. */
static void jp_check_nesting(jrd *j, int depth) {
  if (j->max_nesting && depth >= j->max_nesting)
    sp_raise_cls("JSON::NestingError", sp_sprintf("nesting of %d is too deep", depth + 1));
  if (depth >= SP_JSON_DUMP_GUARD)
    sp_raise_cls("SystemStackError", "stack level too deep");
}

/* The four hex digits at `h` (the input holds them), or -1. */
static const signed char jp_hex_val[256] = {
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
   0, 1, 2, 3, 4, 5, 6, 7, 8, 9,-1,-1,-1,-1,-1,-1,
  -1,10,11,12,13,14,15,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,10,11,12,13,14,15,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
};
static inline long jp_hex4(const char *h) {
  int a = jp_hex_val[(unsigned char)h[0]];
  int b = jp_hex_val[(unsigned char)h[1]];
  int c = jp_hex_val[(unsigned char)h[2]];
  int d = jp_hex_val[(unsigned char)h[3]];
  if ((a | b | c | d) < 0) return -1;
  return (long)((a << 12) | (b << 8) | (c << 4) | d);
}
/* Advance P over plain JSON string bytes (not '"', not '\\', and not < 0x20),
   ORing bit 7 of all skipped bytes into *hi_out. Returns the first special
   byte or end. Uses 8-byte SWAR for leading/trailing short spans (so short
   keys land directly on '"' with no scalar re-scan) and 16-byte vectorizable
   blocks across long runs. */
/* Out-of-line continuation of jp_scan_plain for runs >= 8 bytes: 16-byte
   compiler-vectorizable blocks followed by 8-byte SWAR and scalar tail. */
static SP_NOINLINE const char *jp_scan_plain_long(const char *p, const char *end, unsigned char *hi_out) {
  unsigned char hi = *hi_out;
  while (end - p >= JB_SCAN_BYTES) {
    unsigned char special = 0, b_or = 0;
    for (int i = 0; i < JB_SCAN_BYTES; i++) {
      unsigned char c = (unsigned char)p[i];
      b_or |= c;
      special |= (c < 0x20) | (c == '"') | (c == '\\');
    }
    if (special) break;
    hi |= b_or;
    p += JB_SCAN_BYTES;
  }
#if !defined(SP_PORTABLE) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ && (defined(__GNUC__) || defined(__clang__))
  while (end - p >= 8) {
    uint64_t w;
    memcpy(&w, p, 8);
    uint64_t xq = w ^ 0x2222222222222222ULL;
    uint64_t xb = w ^ 0x5c5c5c5c5c5c5c5cULL;
    uint64_t m = ((~((w | 0x8080808080808080ULL) - 0x2020202020202020ULL) & ~w)
                | ((xq - 0x0101010101010101ULL) & ~xq)
                | ((xb - 0x0101010101010101ULL) & ~xb))
               & 0x8080808080808080ULL;
    if (m) {
      unsigned idx = (unsigned)SP_CTZ64(m) >> 3;
      if (idx && ((w & ((1ULL << (idx * 8)) - 1)) & 0x8080808080808080ULL)) hi |= 0x80;
      *hi_out = hi;
      return p + idx;
    }
    if (w & 0x8080808080808080ULL) hi |= 0x80;
    p += 8;
  }
#endif
  while (p < end) {
    unsigned char c = (unsigned char)*p;
    if (c < 0x20 || c == '"' || c == '\\') break;
    hi |= c;
    p++;
  }
  *hi_out = hi;
  return p;
}
static inline const char *jp_scan_plain(const char *p, const char *end, unsigned char *hi_out) {
#if !defined(SP_PORTABLE) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ && (defined(__GNUC__) || defined(__clang__))
  if (SP_LIKELY(end - p >= 8)) {
    uint64_t w;
    memcpy(&w, p, 8);
    uint64_t xq = w ^ 0x2222222222222222ULL;
    uint64_t xb = w ^ 0x5c5c5c5c5c5c5c5cULL;
    uint64_t m = ((~((w | 0x8080808080808080ULL) - 0x2020202020202020ULL) & ~w)
                | ((xq - 0x0101010101010101ULL) & ~xq)
                | ((xb - 0x0101010101010101ULL) & ~xb))
               & 0x8080808080808080ULL;
    if (m) {
      unsigned idx = (unsigned)SP_CTZ64(m) >> 3;
      if (idx && ((w & ((1ULL << (idx * 8)) - 1)) & 0x8080808080808080ULL)) *hi_out |= 0x80;
      return p + idx;
    }
    if (w & 0x8080808080808080ULL) *hi_out |= 0x80;
    return jp_scan_plain_long(p + 8, end, hi_out);
  }
#else
  if (end - p >= JB_SCAN_BYTES) return jp_scan_plain_long(p, end, hi_out);
#endif
  unsigned char hi = *hi_out;
  while (p < end) {
    unsigned char c = (unsigned char)*p;
    if (c < 0x20 || c == '"' || c == '\\') break;
    hi |= c;
    p++;
  }
  *hi_out = hi;
  return p;
}
/* Same scan with allow_control_characters: only '"' and '\\' stop the scan. */
static SP_NOINLINE const char *jp_scan_plain_ctrl(const char *p, const char *end, unsigned char *hi_out) {
#if !defined(SP_PORTABLE) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ && (defined(__GNUC__) || defined(__clang__))
  uint64_t hi_w = 0;
  while (end - p >= 8) {
    uint64_t w;
    memcpy(&w, p, 8);
    uint64_t xq = w ^ 0x2222222222222222ULL;
    uint64_t xb = w ^ 0x5c5c5c5c5c5c5c5cULL;
    uint64_t m = (((xq - 0x0101010101010101ULL) & ~xq)
                | ((xb - 0x0101010101010101ULL) & ~xb))
               & 0x8080808080808080ULL;
    if (m) {
      unsigned idx = (unsigned)SP_CTZ64(m) >> 3;
      if (idx) hi_w |= w & ((1ULL << (idx * 8)) - 1);
      if (hi_w & 0x8080808080808080ULL) *hi_out |= 0x80;
      return p + idx;
    }
    hi_w |= w;
    p += 8;
  }
  if (hi_w & 0x8080808080808080ULL) *hi_out |= 0x80;
#else
  while (end - p >= JB_SCAN_BYTES) {
    unsigned char special = 0, b_or = 0;
    for (int i = 0; i < JB_SCAN_BYTES; i++) {
      unsigned char c = (unsigned char)p[i];
      b_or |= c;
      special |= (c == '"') | (c == '\\');
    }
    if (special) break;
    *hi_out |= b_or;
    p += JB_SCAN_BYTES;
  }
#endif
  unsigned char hi = *hi_out;
  while (p < end) {
    unsigned char c = (unsigned char)*p;
    if (c == '"' || c == '\\') break;
    hi |= c;
    p++;
  }
  *hi_out = hi;
  return p;
}
/* Parse a "..." string (cursor at the opening quote) into a GC string.
   As in json 2.18.0, the string's end is found first (a backslash skips the
   byte after it; a control character or the end of the input is the error
   there), and only then are its escapes read, so a bad escape before an
   unterminated string is not the error. An error in an escape is placed
   where json 2.18.0 places it: a \u cut short by the string's end, and a
   high surrogate without its low one, at the start of the run of plain
   bytes before it (`seg`); a bad hex digit and anything else at its
   backslash.
   allow_control_characters takes a raw control character as itself. A
   backslash before one is still an error: json 2.18.0 answers the run before
   it twice there (`"a\<TAB>"` reads as `aa\<TAB>`), which json 2.19 fixed by
   raising an invalid escape; this follows 2.19. */
static const char *jp_string(jrd *j) {
  const char *s = j->p + 1, *q = s, *end = j->end;
  int escaped = 0;
  unsigned char hi = 0;
  int allow_ctrl = j->allow_control_characters;
  for (;;) {
    q = allow_ctrl ? jp_scan_plain_ctrl(q, end, &hi) : jp_scan_plain(q, end, &hi);
    if (q >= end) jp_raise(j, q, "unexpected end of input, expected closing \"", 0);
    unsigned char c = (unsigned char)*q;
    if (c == '"') break;
    if (c == '\\') { escaped = 1; q += 2; continue; }
    jp_raise(j, q, "invalid ASCII control character in string: ", 1);
  }
  j->p = q + 1;
  size_t raw_len = (size_t)(q - s);
  /* the common string has no escape: its bytes are the input's, copied once
     into a string of their length */
  if (!escaped) {
    char *r = sp_str_alloc(raw_len);
    if (raw_len) memcpy(r, s, raw_len);
    sp_str_set_len(r, raw_len);
    if (!(hi & 0x80)) sp_str_mark_ascii7(r);
    return r;
  }
  /* Unescaped UTF-8 length is always <= raw_len (every escape shrinks: \n is
     2->1, \uXXXX is 6->1..3, surrogate pair is 12->4), so allocate one GC
     string directly with no scratch buffer, no realloc, and no second copy.
     Any jp_raise longjmp leaves r for the collector with nothing to free. */
  char *r = sp_str_alloc_raw(raw_len + 1);
  size_t out = 0;
  unsigned char out_hi = hi;
  const char *seg = s, *e = s;
  while (e < q) {
    const char *bs = (const char *)memchr(e, '\\', (size_t)(q - e));
    if (!bs) {
      size_t rem = (size_t)(q - e);
      memcpy(r + out, e, rem);
      out += rem;
      break;
    }
    if (bs > e) {
      size_t span = (size_t)(bs - e);
      memcpy(r + out, e, span);
      out += span;
      e = bs;
    }
    char x = e[1];   /* the scan above skipped it, so it is before q */
    switch (x) {
      /* json 2.18.0 copies a '"' or '/' as the start of the next run */
      case '"': case '/': r[out++] = x; seg = e + 1; e += 2; continue;
      case '\\': r[out++] = '\\'; break;
      case 'n':  r[out++] = '\n'; break;  case 't': r[out++] = '\t'; break;
      case 'r':  r[out++] = '\r'; break;  case 'b': r[out++] = '\b'; break;
      case 'f':  r[out++] = '\f'; break;
      case 'u': {
        if (q - e < 6) jp_raise(j, seg, "incomplete unicode character escape sequence at ", 1);
        long cp = jp_hex4(e + 2);
        if (cp < 0) jp_raise(j, e, "incomplete unicode character escape sequence at ", 1);
        /* a high surrogate needs a low one after it, as CRuby's parser has
           it ("\ud800x" and "\ud800A" raise); a lone low surrogate is
           written as its bytes, as there */
        if (cp >= 0xD800 && cp <= 0xDBFF) {
          if (q - e < 12 || e[6] != '\\' || e[7] != 'u') jp_raise(j, seg, "incomplete surrogate pair at ", 1);
          long lo = jp_hex4(e + 8);
          if (lo < 0) jp_raise(j, e + 6, "incomplete unicode character escape sequence at ", 1);
          if (lo < 0xDC00 || lo > 0xDFFF) jp_raise(j, seg, "invalid surrogate pair at ", 1);
          cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          e += 6;
        }
        unsigned u = (unsigned)cp;
        if (u < 0x80) {
          r[out++] = (char)u;
        } else {
          out_hi |= 0x80;
          if (u < 0x800) {
            r[out++] = (char)(0xC0 | (u >> 6));
            r[out++] = (char)(0x80 | (u & 0x3F));
          } else if (u < 0x10000) {
            r[out++] = (char)(0xE0 | (u >> 12));
            r[out++] = (char)(0x80 | ((u >> 6) & 0x3F));
            r[out++] = (char)(0x80 | (u & 0x3F));
          } else {
            r[out++] = (char)(0xF0 | (u >> 18));
            r[out++] = (char)(0x80 | ((u >> 12) & 0x3F));
            r[out++] = (char)(0x80 | ((u >> 6) & 0x3F));
            r[out++] = (char)(0x80 | (u & 0x3F));
          }
        }
        e += 4;
        break;
      }
      default:
        if (j->allow_control_characters) jp_raise(j, e, "invalid escape character in string: ", 1);
        if (x == '\n') jp_raise(j, e, "Invalid unescaped newline character (\\n) in string: ", 1);
        if ((unsigned char)x < 0x20) jp_raise(j, e, "invalid ASCII control character in string: ", 1);
        jp_raise(j, e, "invalid escape character in string: ", 1);
    }
    e += 2;
    seg = e;
  }
  r[out] = '\0';
  sp_str_set_len(r, out);
  if (!(out_hi & 0x80)) sp_str_mark_ascii7(r);
  return r;
}
/* An object's key: the frozen key the Hash stores as is, made from the
   input's bytes in one allocation where a String read for it was copied
   again by the Hash, and shared through the reader's cache (jrd) inside an
   array. A key with an escape or a control character is read as a String,
   which the Hash copies. */
static const char *jp_key(jrd *j) {
  const char *s = j->p + 1;
  unsigned char hi = 0;
  const char *q = jp_scan_plain(s, j->end, &hi);
  if (q >= j->end || *q != '"') return jp_string(j);
  size_t n = (size_t)(q - s);
  j->p = q + 1;
  int lead = n ? (unsigned char)s[0] : 0;
  if (!j->in_array || n > JP_KEY_MAX || !((lead >= 'a' && lead <= 'z') || (lead >= 'A' && lead <= 'Z'))) {
    const char *k = sp_hash_key_from_bytes(s, n, 0);
    if (!(hi & 0x80)) sp_str_mark_ascii7(k);
    return k;
  }
  int lo = 0, hi_i = j->nkeys;
  while (lo < hi_i) {
    int mid = (lo + hi_i) / 2;
    const jkey *e = &j->keys[mid];
    int c = e->len < n ? -1 : e->len > n ? 1 : memcmp(e->key, s, n);
    if (c == 0) return e->key;
    if (c < 0) lo = mid + 1; else hi_i = mid;
  }
  if (j->nkeys < JP_KEYS && j->held->tag == SP_TAG_NIL) *j->held = sp_box_poly_array(sp_PolyArray_new());
  const char *k = sp_hash_key_from_bytes(s, n, 0);
  if (!(hi & 0x80)) sp_str_mark_ascii7(k);
  if (j->nkeys < JP_KEYS) {
    sp_String *owner = sp_str_fd_owner(k);
    SP_GC_ROOT(owner);
    sp_PolyArray_push((sp_PolyArray *)j->held->v.p, sp_box_obj(owner, SP_BUILTIN_STRBUF));
    memmove(&j->keys[lo + 1], &j->keys[lo], sizeof(jkey) * (size_t)(j->nkeys - lo));
    j->keys[lo].key = k; j->keys[lo].len = n; j->keys[lo].sym = 0;
    j->nkeys++;
  }
  return k;
}
/* An object's key under symbolize_names: intern directly to sp_sym without
   allocating an intermediate frozen String or StrPolyHash, caching
   (input_bytes, len) -> sp_sym in j->keys[] inside arrays. The input string
   is rooted for the whole parse, so cached slices stay valid with no `held`
   array needed. */
static sp_sym jp_sym_key(jrd *j) {
  const char *s = j->p + 1;
  unsigned char hi = 0;
  const char *q = jp_scan_plain(s, j->end, &hi);
  if (q >= j->end || *q != '"') {
    const char *ks = jp_string(j);
    SP_GC_ROOT_STR(ks);
    return sp_sym_intern_n_fn(ks, sp_str_byte_len(ks));
  }
  size_t n = (size_t)(q - s);
  j->p = q + 1;
  int lead = n ? (unsigned char)s[0] : 0;
  if (!j->in_array || n > JP_KEY_MAX || !((lead >= 'a' && lead <= 'z') || (lead >= 'A' && lead <= 'Z')))
    return sp_sym_intern_n_fn(s, n);
  int lo = 0, hi_i = j->nkeys;
  while (lo < hi_i) {
    int mid = (lo + hi_i) / 2;
    const jkey *e = &j->keys[mid];
    int c = e->len < n ? -1 : e->len > n ? 1 : memcmp(e->key, s, n);
    if (c == 0) return e->sym;
    if (c < 0) lo = mid + 1; else hi_i = mid;
  }
  sp_sym sym = sp_sym_intern_n_fn(s, n);
  if (j->nkeys < JP_KEYS) {
    memmove(&j->keys[lo + 1], &j->keys[lo], sizeof(jkey) * (size_t)(j->nkeys - lo));
    j->keys[lo].key = s; j->keys[lo].len = n; j->keys[lo].sym = sym;
    j->nkeys++;
  }
  return sym;
}
/* A decimal of at most 15 significant digits (an integer below 2^53, so an
   exact double) scaled by a power of ten within 10^22 (each an exact double)
   is one IEEE division or product of two exact doubles, which is correctly
   rounded: the value strtod answers, without its general multi-precision
   path (Clinger's fast path, "How to Read Floating Point Numbers
   Accurately", 1990; Go's strconv tries the same test first). Arithmetic
   carried in a wider type rounds twice, so a build that does not evaluate
   doubles as doubles (x87, FLT_EVAL_METHOD != 0) leaves every number to
   strtod. The digits come as jp_number found them: the integer part, the
   fraction (empty without one) and the exponent's (empty without one), so
   a number with too many digits is turned away by its lengths alone. */
static int jp_float_exact(int neg, const char *ip, const char *ie, const char *fp, const char *fe,
                          int xneg, const char *xp, const char *xe, double *out) {
#if defined(FLT_EVAL_METHOD) && FLT_EVAL_METHOD == 0
  static const double p10[] = { 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
                                1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22 };
  const char *f0 = fp;
  /* a zero integer part and the zeros that follow it are not significant:
     0.000123 holds three digits */
  if (ie - ip == 1 && *ip == '0') { ip = ie; while (f0 < fe && *f0 == '0') f0++; }
  if ((ie - ip) + (fe - f0) > 15 || xe - xp > 3) return 0;
  uint64_t m = 0;
  for (; ip < ie; ip++) m = m * 10 + (uint64_t)(*ip - '0');
  for (; f0 < fe; f0++) m = m * 10 + (uint64_t)(*f0 - '0');
  int x = 0;
  for (; xp < xe; xp++) x = x * 10 + (*xp - '0');
  ptrdiff_t k = (ptrdiff_t)(xneg ? -x : x) - (fe - fp);
  if (k < -22 || k > 22) return 0;
  /* the sign goes on first, so a directed rounding mode (fesetround through
     FFI) rounds the signed value, as strtod does */
  double r = neg ? -(double)m : (double)m;
  *out = k < 0 ? r / p10[-k] : r * p10[k];
  return 1;
#else
  (void)neg; (void)ip; (void)ie; (void)fp; (void)fe; (void)xneg; (void)xp; (void)xe; (void)out;
  return 0;
#endif
}
static sp_RbVal jp_number(jrd *j) {
  const char *p = j->p, *end = j->end, *start = p;
  int neg = 0, is_float = 0;
  if (p < end && *p == '-') { neg = 1; p++; }
  const char *ds = p;
  /* integer part (RFC 8259 s6): a lone 0, or 1-9 then digits -- no leading
     zeros. Every malformed number is json 2.18.0's "invalid number" at its
     start, its sign included. Accumulate unsigned digits in the same pass so
     integers of <= 18 digits return directly without a second loop. */
  uint64_t uv = 0;
  while (p < end && (unsigned char)(*p - '0') <= 9u) {
    uv = uv * 10u + (uint64_t)(*p - '0');
    p++;
  }
  if (p == ds || (*ds == '0' && p - ds > 1)) { j->p = p; jp_raise(j, start, "invalid number: ", 1); }
  if (p >= end || (*p != '.' && *p != 'e' && *p != 'E')) {
    j->p = p;
    if (p - ds <= 18) return sp_box_i64(neg ? -(int64_t)uv : (int64_t)uv);
  }
  /* the integer digits end at de; the fraction's and the exponent's are
     empty (at de) without one */
  const char *de = p, *fs = de, *fe = de, *es = de, *ee = de;
  int xneg = 0;
  /* fraction: '.' then at least one digit */
  if (p < end && *p == '.') {
    is_float = 1; p++;
    fs = p;
    while (p < end && (unsigned char)(*p - '0') <= 9u) p++;
    if (p == fs) { j->p = p; jp_raise(j, start, "invalid number: ", 1); }
    fe = p;
  }
  /* exponent: e/E, optional sign, then at least one digit */
  if (p < end && (*p == 'e' || *p == 'E')) {
    is_float = 1; p++;
    if (p < end && (*p == '+' || *p == '-')) xneg = *p++ == '-';
    es = p;
    while (p < end && (unsigned char)(*p - '0') <= 9u) p++;
    if (p == es) { j->p = p; jp_raise(j, start, "invalid number: ", 1); }
    ee = p;
  }
  j->p = p;
  size_t n = (size_t)(p - start);
  if (is_float && j->dec) {
    char *t = sp_str_alloc(n);
    memcpy(t, start, n);
    sp_str_set_len(t, n);
    sp_str_mark_ascii7(t);
    sp_RbVal str = sp_box_str_new(t);
    SP_GC_ROOT_RBVAL(str);
    sp_PolyArray_push((sp_PolyArray *)j->dec->v.p, str);
    return str;
  }
  if (is_float) {
    double f;
    if (jp_float_exact(neg, ds, de, fs, fe, xneg, es, ee, &f))
      return sp_box_float(f);
  }
  /* the digits as a C string: a stack buffer for the usual width, the heap
     for an integer longer than that, which is a Bignum and has no limit */
  char stk[64];
  char *tmp = n < sizeof stk ? stk : (char *)malloc(n + 1);
  if (!tmp) sp_raise_cls("NoMemoryError", "failed to allocate memory");
  memcpy(tmp, start, n); tmp[n] = 0;
  sp_RbVal r;
  if (is_float) r = sp_box_float(strtod(tmp, NULL));
  else {
    /* past int64 strtoll clamps with ERANGE and the value was answered
       clamped (9223372036854775808 read back as ...807); the digits
       themselves make the Bignum instead */
    errno = 0;
    long long v = strtoll(tmp, NULL, 10);
    if (errno == ERANGE) r = sp_box_bigint(sp_bigint_new_str(tmp, 10));
    else r = sp_box_i64((int64_t)v);   /* a Bignum past a 32-bit sp_int */
  }
  if (tmp != stk) free(tmp);
  return r;
}
static sp_RbVal jp_array(jrd *j, int depth) {
  j->p++;  /* '[' */
  sp_RbVal box = sp_box_poly_array(sp_PolyArray_new());
  SP_GC_ROOT_RBVAL(box);
  jp_ws(j);
  if (j->p < j->end && *j->p == ']') { j->p++; return box; }
  jp_check_nesting(j, depth);
  for (;;) {
    j->in_array++;
    sp_RbVal v = jp_value(j, depth + 1);
    j->in_array--;
    sp_PolyArray_push((sp_PolyArray *)box.v.p, v);
    jp_ws(j);
    if (j->p < j->end && *j->p == ',') {
      j->p++;
      if (j->allow_trailing_comma) {
        jp_ws(j);
        if (j->p < j->end && *j->p == ']') { j->p++; break; }
      }
      continue;
    }
    if (j->p < j->end && *j->p == ']') { j->p++; break; }
    jp_raise(j, j->p, "expected ',' or ']' after array value", 0);
  }
  return box;
}
static void jp_duplicate(jrd *j, const char *at, const char *key) {
  const char *name = sp_str_inspect(key); SP_GC_ROOT_STR(name);
  const char *msg = sp_sprintf("duplicate key %s", name); SP_GC_ROOT_STR(msg);
  jp_raise(j, at, msg, 0);
}
static sp_RbVal jp_object_sym(jrd *j, int depth) {
  const char *start = j->p;
  j->p++;  /* '{' */
  sp_RbVal box;
  if (j->poly_sym < 0 && sp_json_mk_hash_fn) {
    sp_RbVal probe = sp_json_mk_hash_fn();
    if (probe.tag == SP_TAG_OBJ && probe.cls_id == SP_BUILTIN_POLY_POLY_HASH) {
      j->poly_sym = 1;
      box = probe;
    } else {
      j->poly_sym = 0;
      box = sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH);
    }
  } else {
    box = j->poly_sym > 0 ? sp_json_mk_hash_fn() : sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH);
  }
  SP_GC_ROOT_RBVAL(box);
  const char *duplicate = NULL; SP_GC_ROOT_STR(duplicate);
  jp_ws(j);
  if (j->p < j->end && *j->p == '}') { j->p++; return box; }
  jp_check_nesting(j, depth);
  for (int first = 1;; first = 0) {
    if (j->p >= j->end || *j->p != '"')
      jp_raise(j, j->p, first ? "expected object key, got " : "expected object key, got: ", 1);
    sp_sym skey = jp_sym_key(j);
    jp_ws(j);
    if (j->p >= j->end || *j->p != ':') {
      if (first) jp_raise(j, j->p, "expected ':' after object key", 0);
      jp_raise(j, j->p, "expected ':' after object key, got: ", 1);
    }
    j->p++;
    sp_RbVal v = jp_value(j, depth + 1);
    int check_duplicate = !j->allow_duplicate_key && !duplicate;
    sp_int before = check_duplicate ? sp_json_len_fn(box) : 0;
    sp_poly_set_poly(box, sp_box_sym(skey), v);
    if (check_duplicate && before == sp_json_len_fn(box))
      duplicate = sp_sym_name_fn ? sp_sym_name_fn(skey) : sp_str_empty;
    jp_ws(j);
    if (j->p < j->end && *j->p == ',') {
      j->p++; jp_ws(j);
      if (j->allow_trailing_comma && j->p < j->end && *j->p == '}') { j->p++; break; }
      continue;
    }
    if (j->p < j->end && *j->p == '}') { j->p++; break; }
    jp_raise(j, j->p, "expected ',' or '}' after object value, got: ", 1);
  }
  if (duplicate) jp_duplicate(j, start, duplicate);
  return box;
}
static sp_RbVal jp_object(jrd *j, int depth) {
  if (j->symbolize) return jp_object_sym(j, depth);
  const char *start = j->p;
  j->p++;  /* '{' */
  sp_RbVal box = sp_json_mk_hash_fn();
  SP_GC_ROOT_RBVAL(box);
  const char *duplicate = NULL; SP_GC_ROOT_STR(duplicate);
  jp_ws(j);
  if (j->p < j->end && *j->p == '}') { j->p++; return box; }
  jp_check_nesting(j, depth);
  /* json 2.18.0 words the first key's errors without the colon after "got" */
  const char *key = NULL;
  SP_GC_ROOT_STR(key);   /* survive the value parse; hoisted out of the loop */
  for (int first = 1;; first = 0) {
    if (j->p >= j->end || *j->p != '"')
      jp_raise(j, j->p, first ? "expected object key, got " : "expected object key, got: ", 1);
    key = jp_key(j);
    jp_ws(j);
    if (j->p >= j->end || *j->p != ':') {
      if (first) jp_raise(j, j->p, "expected ':' after object key", 0);
      jp_raise(j, j->p, "expected ':' after object key, got: ", 1);
    }
    j->p++;
    sp_RbVal v = jp_value(j, depth + 1);
    int check_duplicate = !j->allow_duplicate_key && !duplicate;
    sp_int before = check_duplicate ? sp_json_len_fn(box) : 0;
    sp_json_hash_set_fn(box, key, v);
    if (check_duplicate && before == sp_json_len_fn(box)) duplicate = key;
    jp_ws(j);
    if (j->p < j->end && *j->p == ',') {
      j->p++; jp_ws(j);
      if (j->allow_trailing_comma && j->p < j->end && *j->p == '}') { j->p++; break; }
      continue;
    }
    if (j->p < j->end && *j->p == '}') { j->p++; break; }
    jp_raise(j, j->p, "expected ',' or '}' after object value, got: ", 1);
  }
  if (duplicate) jp_duplicate(j, start, duplicate);
  return box;
}
static sp_RbVal jp_value(jrd *j, int depth) {
  jp_ws(j);
  /* where a value is expected, json 2.18.0 reads a NUL byte as the end */
  if (j->p >= j->end || !*j->p) jp_raise(j, j->p, "unexpected end of input", 0);
  char c = *j->p;
  if (c == '{') return jp_object(j, depth);
  if (c == '[') return jp_array(j, depth);
  if (c == '"') return sp_box_str_new(jp_string(j));
  if (c == 't') { if (j->end - j->p >= 4 && !memcmp(j->p, "true", 4))  { j->p += 4; return sp_box_bool(1); } jp_raise(j, j->p, "unexpected token ", 1); }
  if (c == 'f') { if (j->end - j->p >= 5 && !memcmp(j->p, "false", 5)) { j->p += 5; return sp_box_bool(0); } jp_raise(j, j->p, "unexpected token ", 1); }
  if (c == 'n') { if (j->end - j->p >= 4 && !memcmp(j->p, "null", 4))  { j->p += 4; return sp_box_nil(); } jp_raise(j, j->p, "unexpected token ", 1); }
  /* NaN and the infinities are words of their own: refused as tokens, or
     with allow_nan the Floats, read as a whole word only ("NaNx" leaves the
     x to what follows) */
  if (c == 'N') {
    if (j->allow_nan && j->end - j->p >= 3 && !memcmp(j->p, "NaN", 3)) { j->p += 3; return sp_box_float(NAN); }
    jp_raise(j, j->p, "unexpected token ", 1);
  }
  if (c == 'I') {
    if (j->allow_nan && j->end - j->p >= 8 && !memcmp(j->p, "Infinity", 8)) { j->p += 8; return sp_box_float(INFINITY); }
    jp_raise(j, j->p, "unexpected token ", 1);
  }
  if (c == '-' && j->end - j->p >= 9 && !memcmp(j->p + 1, "Infinity", 8)) {
    if (j->allow_nan) { j->p += 9; return sp_box_float(-INFINITY); }
    jp_raise(j, j->p, "unexpected token ", 1);
  }
  if (c == '-' || (c >= '0' && c <= '9')) return jp_number(j);
  jp_raise(j, j->p, "unexpected character: ", 1);
}

static sp_RbVal jp_parse(const char *s, sp_int max_nesting, int allow_duplicate_key,
                         int allow_nan, int allow_trailing_comma, int allow_control_characters,
                         int symbolize, sp_RbVal *dec);
sp_RbVal sp_json_parse_with(const char *s, sp_int max_nesting, int allow_duplicate_key,
                            int allow_nan, int allow_trailing_comma, int allow_control_characters) {
  return jp_parse(s, max_nesting, allow_duplicate_key, allow_nan, allow_trailing_comma, allow_control_characters, 0, NULL);
}
static sp_RbVal jp_parse(const char *s, sp_int max_nesting, int allow_duplicate_key,
                         int allow_nan, int allow_trailing_comma, int allow_control_characters,
                         int symbolize, sp_RbVal *dec) {
  /* The reader walks `s` in place while the parse allocates every container
     and string it builds, so the input has to stay rooted for the whole walk:
     a caller passing it straight in (`JSON.parse File.read path`) holds it in
     nothing but the C argument slot, and the first collection under it leaves
     the cursor reading freed memory -- a parse error whose message varies by
     run on a small document, a segfault on a large one. */
  SP_GC_ROOT_STR(s);
  sp_RbVal held = sp_box_nil();
  SP_GC_ROOT_RBVAL(held);
  jrd j;
  j.max_nesting = max_nesting;
  j.allow_duplicate_key = allow_duplicate_key;
  j.allow_nan = allow_nan;
  j.allow_trailing_comma = allow_trailing_comma;
  j.allow_control_characters = allow_control_characters;
  j.symbolize = symbolize;
  j.poly_sym = -1;
  j.in_array = 0; j.nkeys = 0; j.held = &held; j.dec = dec;
  j.p = s ? s : "";
  j.start = j.p;
  j.end = j.p + (s ? sp_str_byte_len(s) : 0);
  sp_RbVal v = jp_value(&j, 0);
  jp_ws(&j);
  if (j.p != j.end) jp_raise(&j, j.p, "unexpected token at end of stream ", 1);
  return v;
}
sp_RbVal sp_json_parse_limit(const char *s, sp_int max_nesting) {
  return sp_json_parse_with(s, max_nesting, 1, 0, 0, 0);
}

sp_RbVal sp_json_parse(const char *s) { return sp_json_parse_limit(s, SP_JSON_MAX_NESTING); }

/* JSON::Parser#parse (json.rb): the options read in Ruby, passed down as the
   flags the C parser acts on by itself. Everything that calls the program's
   code (on_load, object_class, array_class, create_additions) stays in Ruby,
   which walks this answer afterwards. */
#define SP_JSON_PF_DUPLICATES 1
#define SP_JSON_PF_NAN        2
#define SP_JSON_PF_TRAILING   4
#define SP_JSON_PF_CONTROL    8
#define SP_JSON_PF_SYMBOLIZE 16
#define SP_JSON_PF_DECIMAL   32
/* With SP_JSON_PF_DECIMAL the answer is [tree, floats]: each float of the
   document is its text, a String in the tree that is also in `floats`. */
sp_RbVal sp_json_parse_flags(const char *s, sp_int max_nesting, sp_int flags) {
  SP_GC_ROOT_STR(s);
  sp_RbVal dec = sp_box_nil();
  SP_GC_ROOT_RBVAL(dec);
  if (flags & SP_JSON_PF_DECIMAL) dec = sp_box_poly_array(sp_PolyArray_new());
  int direct_sym = (flags & SP_JSON_PF_SYMBOLIZE) && sp_json_symbolize_fn && sp_sym_intern_n_fn;
  sp_RbVal v = jp_parse(s, max_nesting, (flags & SP_JSON_PF_DUPLICATES) != 0, (flags & SP_JSON_PF_NAN) != 0,
                        (flags & SP_JSON_PF_TRAILING) != 0, (flags & SP_JSON_PF_CONTROL) != 0,
                        direct_sym, (flags & SP_JSON_PF_DECIMAL) ? &dec : NULL);
  SP_GC_ROOT_RBVAL(v);
  if ((flags & SP_JSON_PF_SYMBOLIZE) && !direct_sym && sp_json_symbolize_fn) v = sp_json_symbolize_fn(v);
  if (!(flags & SP_JSON_PF_DECIMAL)) return v;
  sp_RbVal pair = sp_box_poly_array(sp_PolyArray_new());
  SP_GC_ROOT_RBVAL(pair);
  sp_PolyArray_push((sp_PolyArray *)pair.v.p, v);
  sp_PolyArray_push((sp_PolyArray *)pair.v.p, dec);
  return pair;
}

/* JSON::State's Ruby walk (json.rb) hands its leaves here: a String as a
   JSON string, under the State's ascii_only / script_safe (JB_ESC_* bits),
   checked as UTF-8 as the C walk checks it; a Float as json writes it, or
   NaN / Infinity only with allow_nan. */
const char *sp_json_escape(const char *s, sp_int esc) {
  SP_GC_ROOT_STR(s);
  char stk[JB_STACK_N]; jbuf b; JB_ON_STACK(b, stk);
  b.esc = (int)esc;
  jb_rstr(&b, s ? s : "");
  return jb_finish(&b);
}
const char *sp_json_float_text(double d, sp_int allow_nan) {
  return sp_json_scalar_o(sp_box_float(d), allow_nan != 0);
}

