/* sp_str_cold.c -- the cold half of the String helpers in lib/sp_str.c.
 *
 * Case mapping, strip / chomp / chop / succ, delete_prefix / delete_suffix,
 * sub / gsub, inspect / dump / undump and the Symbol name helpers. They are
 * long, called once per String and never inline into anything, so they sit
 * in a unit of their own: with them in lib/sp_str.c, the budget gcc gives a
 * unit for inlining (--param inline-unit-growth, a share of the unit's size)
 * ran out before the concat, plus and allocation helpers, and
 * sp_str_is_binary, sp_str_alloc and sp_str_byte_len became calls there.
 * The declarations are in sp_str.h as before; sp_bytestr is the one helper
 * both files use. */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <stdint.h>
#include "sp_str.h"
#include "sp_re.h"
extern SP_TLS int sp_re_sub_matched;   /* sp_re.h: the bang forms' "a substitution happened" */
/* sp_re.h: what gsub / sub / scan with a String pattern leave in `$~`, when
   the program reads it (sp_re_track_last) */
extern int sp_re_track_last;
int sp_re_char_alnum(uint32_t cp);   /* lib/regexp/re_spinel.c */
void sp_re_clear_last_match(void);
void sp_re_set_lit_match(const char *str, sp_int beg, sp_int end);

/* Does String#inspect spell codepoint cp as \uXXXX? CRuby escapes what
   rb_enc_isprint refuses: a C1 control (Cc), a line or paragraph separator
   (Zl, Zp), a surrogate (Cs) and an unassigned codepoint (Cn). A format
   character (Cf) and a space (Zs) print as they are. */
#ifndef SP_STR_INSPECT_UNICODE
#define SP_STR_INSPECT_UNICODE 1
#endif

#if SP_STR_INSPECT_UNICODE
/* general categories, for what inspect escapes; `spin ext build` vendors
   the runtime flat, lib/regexp/ beside lib/ */
#if defined(__has_include)
#  if __has_include("regexp/re_prop.h")
#    include "regexp/re_prop.h"
#  else
#    include "re_prop.h"
#  endif
#else
#  include "regexp/re_prop.h"
#endif

typedef struct { uint32_t cp; uint32_t off; } sp_gc_chk;
#define SP_GC_NCHK 64
static sp_gc_chk sp_gc_chks[SP_GC_NCHK];
static uint32_t sp_gc_nchk;
static int sp_gc_state;
#ifdef SP_THREADS
static int sp_gc_lock;
#endif

static void sp_gc_init_chks(void) {
  const uint8_t *base = re_prop_gc_runs;
  const uint8_t *p = base;
  const uint8_t *end = base + sizeof(re_prop_gc_runs);
  size_t step = sizeof(re_prop_gc_runs) / SP_GC_NCHK;
  if (step < 1) step = 1;
  size_t next_off = 0;
  uint32_t cur = 0, n = 0;
  while (p < end) {
    size_t off = (size_t)(p - base);
    if (off >= next_off && n < SP_GC_NCHK) {
      sp_gc_chks[n].cp = cur;
      sp_gc_chks[n].off = (uint32_t)off;
      n++;
      next_off = off + step;
    }
    uint8_t h = *p++;
    uint32_t len = h >> RE_PROP_GC_BITS;
    if (len == 0) {
      unsigned shift = 0;
      uint8_t b;
      do {
        b = *p++;
        len |= (uint32_t)(b & 0x7fu) << shift;
        shift += 7;
      } while (b & 0x80u);
    }
    cur += len;
  }
  sp_gc_nchk = n;
}
#endif

static int sp_cp_inspect_escapes(uint32_t cp) {
#if !SP_STR_INSPECT_UNICODE
  /* -DSP_STR_INSPECT_UNICODE=0 (small-flash targets): no category table.
     The classes that do not change between Unicode versions stay
     escaped -- C1 controls, the line and paragraph separators, surrogates,
     noncharacters, past U+10FFFF -- and an unassigned codepoint prints as
     itself, where CRuby escapes it. */
  return (cp >= 0x80 && cp <= 0x9f) || cp == 0x2028 || cp == 0x2029 ||
         (cp >= 0xd800 && cp <= 0xdfff) || (cp >= 0xfdd0 && cp <= 0xfdef) ||
         (cp & 0xfffe) == 0xfffe || cp > 0x10ffff;
#else
  if (cp > 0x10ffff) return 1;
  static SP_TLS struct { uint32_t lo, hi; int esc; } last[2];
  if (cp >= last[0].lo && cp < last[0].hi) return last[0].esc;
  if (cp >= last[1].lo && cp < last[1].hi) {
    uint32_t lo = last[1].lo, hi = last[1].hi;
    int esc = last[1].esc;
    last[1] = last[0];
    last[0].lo = lo;
    last[0].hi = hi;
    last[0].esc = esc;
    return esc;
  }
#ifdef SP_THREADS
  if (SP_ATOMIC_LOAD(&sp_gc_state, __ATOMIC_ACQUIRE) != 1) {
    while (SP_ATOMIC_EXCHANGE(&sp_gc_lock, 1, __ATOMIC_ACQUIRE)) {}
    if (!sp_gc_state) {
      sp_gc_init_chks();
      SP_ATOMIC_STORE(&sp_gc_state, 1, __ATOMIC_RELEASE);
    }
    SP_ATOMIC_STORE(&sp_gc_lock, 0, __ATOMIC_RELEASE);
  }
#else
  if (!sp_gc_state) {
    sp_gc_init_chks();
    sp_gc_state = 1;
  }
#endif
  uint32_t lo = 0, hi = sp_gc_nchk;
  while (lo + 1 < hi) {
    uint32_t mid = lo + (hi - lo) / 2;
    if (sp_gc_chks[mid].cp <= cp) lo = mid;
    else hi = mid;
  }
  uint32_t cur = sp_gc_chks[lo].cp;
  const uint8_t *p = re_prop_gc_runs + sp_gc_chks[lo].off;
  const uint8_t *end = re_prop_gc_runs + sizeof(re_prop_gc_runs);
  while (p < end) {
    uint8_t h = *p++;
    uint32_t cat = h & ((1u << RE_PROP_GC_BITS) - 1);
    uint32_t len = h >> RE_PROP_GC_BITS;
    if (len == 0) {
      unsigned shift = 0;
      uint8_t b;
      do {
        b = *p++;
        len |= (uint32_t)(b & 0x7fu) << shift;
        shift += 7;
      } while (b & 0x80u);
    }
    if (cp < cur + len) {
      int esc = 0;
      if (cat < RE_PROP_GC_COUNT) {
        const char *gc = re_prop_gc_names + cat * 2;
        esc = (gc[0] == 'C' && (gc[1] == 'c' || gc[1] == 's' || gc[1] == 'n')) ||
              (gc[0] == 'Z' && (gc[1] == 'l' || gc[1] == 'p'));
      }
      last[1] = last[0];
      last[0].lo = cur;
      last[0].hi = cur + len;
      last[0].esc = esc;
      return esc;
    }
    cur += len;
  }
  return 1;
#endif
}

static const char SP_HEX_UP[] = "0123456789ABCDEF";

static inline char *sp_w_hex2(char *w, unsigned char c) {
  w[0] = '\\';
  w[1] = 'x';
  w[2] = SP_HEX_UP[c >> 4];
  w[3] = SP_HEX_UP[c & 0x0F];
  return w + 4;
}

static inline char *sp_w_u4(char *w, uint32_t cp) {
  w[0] = '\\';
  w[1] = 'u';
  w[2] = SP_HEX_UP[(cp >> 12) & 0x0F];
  w[3] = SP_HEX_UP[(cp >> 8) & 0x0F];
  w[4] = SP_HEX_UP[(cp >> 4) & 0x0F];
  w[5] = SP_HEX_UP[cp & 0x0F];
  return w + 6;
}

static inline char *sp_w_ubrace(char *w, uint32_t cp) {
  w[0] = '\\';
  w[1] = 'u';
  w[2] = '{';
  w += 3;
  char tmp[8];
  int n = 0;
  uint32_t v = cp;
  do {
    tmp[n++] = SP_HEX_UP[v & 0x0F];
    v >>= 4;
  } while (v);
  while (n > 0) *w++ = tmp[--n];
  *w++ = '}';
  return w;
}

/* Stack-backed, GC-rooted scratch buffer: stays on the stack for short
   outputs (<= 1024 bytes) and spills on demand to a GC-allocated string
   (zero malloc/free, unwind-safe if sp_str_alloc raises SystemStackError). */
typedef struct {
  char *buf;
  size_t len;
  size_t cap;
  char *gbuf;
} sp_sbuf;

static SP_NOINLINE void sp_sbuf_grow(sp_sbuf *b, size_t need) {
  if (need > SIZE_MAX - b->len) sp_oom_die();
  size_t min_cap = b->len + need;
  size_t nc = b->cap;
  while (nc < min_cap) {
    if (nc > SIZE_MAX / 2) { nc = min_cap; break; }
    nc *= 2;
  }
  char *nb = sp_str_alloc(nc);
  if (b->len) memcpy(nb, b->buf, b->len);
  b->buf = nb;
  b->gbuf = nb;
  b->cap = nc;
}

static inline void sp_sbuf_ensure(sp_sbuf *b, size_t need) {
  if (SP_UNLIKELY(need > b->cap - b->len)) sp_sbuf_grow(b, need);
}

static inline int sp_str_inspect_plain_ascii(const char *s, size_t sl) {
  for (size_t i = 0; i < sl; i++) {
    unsigned char c = (unsigned char)s[i];
    if (SP_UNLIKELY((unsigned)(c - 0x20) >= 0x5fu || c == '"' || c == '\\')) return 0;
    if (SP_UNLIKELY(c == '#') && i + 1 < sl) {
      unsigned char nx = (unsigned char)s[i + 1];
      if (nx == '{' || nx == '$' || nx == '@') return 0;
    }
  }
  return 1;
}

/* Hex-digit value, used by sp_str_undump's \xNN / \uNNNN unescape. */
static int _sp_hexval(unsigned char d){return (d<='9')?(d-'0'):(tolower(d)-'a'+10);}

/* gsub/sub replacement backslash expansion (defined near sp_str_gsub). */
static char *sp_str_rep_expand(const char *rep, const char *match, size_t mlen, size_t *olen);
static int sp_str_rep_has_context(const char *rep);
static const char *sp_str_sub_context(const char *s, const char *pat, const char *rep, int once);
/* String#inspect: wrap in double quotes and escape \, ", \n, \t, \r,
   plus any non-printable byte as \xNN / \uNNNN. */
static const char *sp_str_inspect_x(const char *s, int xctl) {
  SP_GC_ROOT_STR(s);
  if (!s) {
    char *r = sp_str_alloc(3);
    r[0] = 'n'; r[1] = 'i'; r[2] = 'l';
    sp_str_mark_ascii7(r);
    return r;
  }
  size_t sl = sp_str_byte_len(s);
  if (sp_str_inspect_plain_ascii(s, sl)) {
    char *r = sp_str_alloc(sl + 2);
    r[0] = '"';
    if (sl) memcpy(r + 1, s, sl);
    r[sl + 1] = '"';
    sp_str_mark_ascii7(r);
    return r;
  }
  int bin = sp_str_is_binary(s);
  int ascii = 1;
  char sb[1024];
  sp_sbuf out = { sb, 0, sizeof(sb), NULL };
  SP_GC_ROOT_STR(out.gbuf);
  out.buf[out.len++] = '"';
  for (size_t i = 0; i < sl; i++) {
    sp_sbuf_ensure(&out, 12);
    char *w = out.buf + out.len;
    unsigned char c = (unsigned char)s[i];
    if (c >= 0x20 && c < 0x7f) {
      if (c == '\\' || c == '"') { *w++ = '\\'; *w++ = (char)c; }
      /* `#` is escaped only where it would start an interpolation (#3558) */
      else if (c == '#' && i + 1 < sl && (s[i + 1] == '{' || s[i + 1] == '$' || s[i + 1] == '@')) {
        *w++ = '\\'; *w++ = '#';
      } else {
        *w++ = (char)c;
      }
    } else if (c < 0x20) {
      switch (c) {
        case '\a': *w++ = '\\'; *w++ = 'a'; break;
        case '\b': *w++ = '\\'; *w++ = 'b'; break;
        case '\t': *w++ = '\\'; *w++ = 't'; break;
        case '\n': *w++ = '\\'; *w++ = 'n'; break;
        case '\v': *w++ = '\\'; *w++ = 'v'; break;
        case '\f': *w++ = '\\'; *w++ = 'f'; break;
        case '\r': *w++ = '\\'; *w++ = 'r'; break;
        case 0x1b: *w++ = '\\'; *w++ = 'e'; break;
        default:
          /* other control bytes render as \uNNNN (UTF-8 default, matching CRuby
             source-literal strings); a BINARY string -- what pack and Random#bytes
             answer -- renders \xNN as CRuby does for ASCII-8BIT (#3553), and so
             does a US-ASCII Symbol name */
          w = xctl ? sp_w_hex2(w, c) : sp_w_u4(w, c);
          break;
      }
    } else if (c == 0x7f) {
      w = xctl ? sp_w_hex2(w, c) : sp_w_u4(w, c);
    } else {
      /* A byte that is not part of a valid UTF-8 sequence escapes as \xNN, the
         way CRuby renders it: `"a\x80b".inspect` is "a\x80b". An overlong form,
         a surrogate half and a code point past U+10FFFF are no character either:
         each of their bytes escapes ("\xED\xB0\x80", not "\uDC00"). A BINARY
         string escapes every high byte. A valid sequence is copied through
         unchanged unless it is non-printable. */
      int extra = bin ? 0 : sp_utf8_valid_len((const unsigned char *)s + i, sl - i) - 1;
      if (extra <= 0) {
        w = sp_w_hex2(w, c);
      } else {
        /* a valid character that does not print is spelled by its codepoint,
           as CRuby does: "\u0080", "\u2028", "\u{E0080}" */
        uint32_t cp = (uint32_t)(c & (extra == 1 ? 0x1F : extra == 2 ? 0x0F : 0x07));
        for (int k = 1; k <= extra; k++)
          cp = (cp << 6) | ((unsigned char)s[i + (size_t)k] & 0x3F);
        if (sp_cp_inspect_escapes(cp)) {
          w = cp > 0xFFFFu ? sp_w_ubrace(w, cp) : sp_w_u4(w, cp);
        } else {
          for (int k = 0; k <= extra; k++) *w++ = s[i + (size_t)k];
          ascii = 0;
        }
        i += (size_t)extra;
      }
    }
    out.len = (size_t)(w - out.buf);
  }
  sp_sbuf_ensure(&out, 1);
  out.buf[out.len++] = '"';
  char *r = sp_str_alloc(out.len);
  memcpy(r, out.buf, out.len);
  if (ascii) sp_str_mark_ascii7(r);
  return r;
}
const char*sp_str_inspect(const char*s){return sp_str_inspect_x(s,s&&sp_str_is_binary(s));}
/* A Symbol with an ASCII name is US-ASCII in CRuby: :"a\x00" */
static const char*sp_sym_name_quote(const char*n){return sp_str_inspect_x(n,n&&(sp_str_is_binary(n)||sp_str_ascii_only(n)));}
static int sp_ident_continue(unsigned char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_' || c >= 0x80;
}

/* The name String#to_sym / #intern interns: a UTF-8 String with bytes that
   are no UTF-8 is CRuby's EncodingError, "invalid symbol in encoding UTF-8
   :\"caf\\xC3\""; a binary String interns any bytes. */
const char *sp_str_sym_name_chk(const char *s) {
  if (SP_UNLIKELY(s && !sp_str_is_binary(s) && !sp_str_valid_encoding(s))) {
    SP_GC_ROOT_STR(s);
    sp_raise_cls("EncodingError", sp_str_concat(SPL("invalid symbol in encoding UTF-8 :"), sp_str_inspect(s)));
  }
  return s;
}
/* A constant identifier must be a valid symbol before its spelling
   is checked. A binary string admits any byte, with ASCII initials. */
sp_bool sp_const_name_p(const char *s) {
  if (!sp_str_valid_encoding(s))
    sp_raise_cls("EncodingError", sp_str_concat(SPL("invalid symbol in encoding UTF-8 :"), sp_str_inspect(s)));
  size_t len = sp_str_byte_len(s);
  if (!len) return FALSE;
  size_t i = 1;
  if ((unsigned char)s[0] < 0x80) {
    if (s[0] < 'A' || s[0] > 'Z') return FALSE;
  } else {
    if (sp_str_is_binary(s)) return FALSE;
    uint32_t cp;
    i = sp_utf8_decode(s, &cp);
    if (!sp_uc_upper_or_title(cp)) return FALSE;
  }
  for (; i < len; i++) if (!sp_ident_continue((unsigned char)s[i])) return FALSE;
  return TRUE;
}
/* Does s begin as a constant's name does: an ASCII capital, or a non-ASCII
   uppercase or titlecase letter (`Ü`)? The rest of the name is not read. */
sp_bool sp_const_initial_p(const char *s) {
  if (!s || !s[0]) return FALSE;
  if ((unsigned char)s[0] < 0x80) return s[0] >= 'A' && s[0] <= 'Z';
  if (sp_str_is_binary(s)) return FALSE;
  uint32_t cp;
  sp_utf8_decode(s, &cp);
  return sp_uc_upper_or_title(cp);
}
/* The constant path s names from Object, without the `::` it may start with. One with a name missing ("::", "::::A",
   "::A::") is left as it is: no constant's. */
const char *sp_const_path_top(const char *s) {
  size_t n = s ? sp_str_byte_len(s) : 0;
  if (n < 3 || s[0] != ':' || s[1] != ':' || s[2] == ':' || s[n - 1] == ':') return s;
  return sp_str_byteslice(s, 2, (sp_int)n - 2);
}

/* A symbol prints without quotes when its name is a plain identifier (an
   @ivar / @@cvar / $gvar, or a bare name optionally ending in ? ! =) or a
   known operator method name; otherwise it is quoted like a string: :"a b". */
sp_bool sp_sym_plain_name_p(const char *p, sp_bool allow_suffix) {
  /* Identifier classification, locale-independent on purpose (no LC_CTYPE):
     ASCII letters/digits/underscore by table, and any byte >= 0x80 counts as
     an identifier character -- CRuby treats non-ASCII codepoints as valid
     unquoted symbol characters (`:café` inspects without quotes). */
  unsigned char c = (unsigned char)*p;
  if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80)) return FALSE;
  for (p++; (c = (unsigned char)*p) != '\0'; p++)
    if (!sp_ident_continue(c)) break;
  if (allow_suffix && (*p == '?' || *p == '!' || *p == '=')) p++;
  return *p == '\0';
}
sp_bool sp_sym_simple_p(const char *n) {SP_GC_ROOT_STR(n);
  if (!n || !*n) return FALSE;
  /* A name holding a NUL is never a plain identifier, and the walks below all
     stop at it -- `:"a\0b"` would read as the plain name "a" and print bare
     (#nul symbols). Quote it, and sp_str_inspect spells the byte. */
  if (sp_str_byte_len(n) != strlen(n)) return FALSE;
  /* a name with bytes that are no UTF-8 (a binary String's Symbol) is
     quoted, each such byte spelled: CRuby's :"foo\xA4" */
  if (!sp_str_valid_encoding(n)) return FALSE;
  if (*n == '$') {
    /* the special globals print bare too, as CRuby's symbol name rule reads
       them: one punctuation byte ($! $~ $0 ...), $- and one identifier
       character ($-w), and the numbered match groups ($1 $12) */
    const char *g = n + 1;
    if (g[0] && !g[1] && strchr("~*$?!@/\\;,.=:<>\"&`'+0", g[0])) return TRUE;
    if (g[0] == '-' && g[1] && !g[2]) {
      unsigned char d = (unsigned char)g[1];
      return (d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z') || (d >= '0' && d <= '9') || d == '_' || d >= 0x80;
    }
    if (g[0] >= '1' && g[0] <= '9') {
      for (g++; *g; g++) if (*g < '0' || *g > '9') return FALSE;
      return TRUE;
    }
    return sp_sym_plain_name_p(n + 1, FALSE);
  }
  if (*n == '@') { const char *p = n + 1; if (*p == '@') p++; return sp_sym_plain_name_p(p, FALSE); }
  if (sp_sym_plain_name_p(n, TRUE)) return TRUE;
  static const char *const ops[] = {
    "+", "-", "*", "/", "%", "**", "==", "===", "!=", "=~", "!~",
    "<", "<=", ">", ">=", "<=>", "<<", ">>", "&", "|", "^", "~",
    "!", "+@", "-@", "[]", "[]=", "`", NULL };
  for (int i = 0; ops[i]; i++) if (!strcmp(n, ops[i])) return TRUE;
  return FALSE;
}
const char *sp_sym_inspect_name(const char *name) {SP_GC_ROOT_STR(name);
  /* Build ":" + body directly rather than sp_str_concat(":", body): a bare
     literal like ":" has no length-marker byte, so sp_str_byte_len would read
     one byte before it (out of bounds of the .rodata constant). `body` is a
     real spinel string (the symbol's name, or its inspected form), so measuring
     it is safe. */
  const char *body = sp_sym_simple_p(name) ? name : sp_sym_name_quote(name);
  SP_GC_ROOT_STR(body);   /* the non-simple branch just allocated body; keep it live across sp_str_alloc's GC */
  size_t bl = sp_str_byte_len(body);
  char *r = sp_str_alloc(1 + bl);
  r[0] = ':';
  memcpy(r + 1, body, bl);
  return r;
}
/* A symbol hash key in the `key: value` short form: a name that can be
   written as a label is bare -- an identifier, with an optional trailing `?`
   or `!` -- and any other is string-quoted (`"k space": ...`, `"+": ...`,
   `"a=": ...`, `"@a": ...`), as CRuby's Hash#inspect writes it; no leading
   colon. */
const char *sp_sym_inspect_key(const char *name) {SP_GC_ROOT_STR(name);
  size_t l = name ? sp_str_byte_len(name) : 0;
  int label = l > 0 && l == strlen(name) && name[l - 1] != '=' && sp_sym_plain_name_p(name, TRUE);
  return label ? name : sp_sym_name_quote(name);
}
/* Map every codepoint of s through fn; ß (U+00DF) upcases to "SS" when
   up is set, so allocate room for a 3x expansion. */
/* byte_len, not strlen: an embedded NUL is a byte of the string, and mapping
   only up to it silently truncated the result (the opportunistic NUL policy --
   fix what is met). U+0000 maps to itself and encodes as the one byte. */
static const char*sp_str_case_bin(const char*s,int mode){size_t l=sp_str_byte_len(s);char*r=sp_str_alloc_raw(l+1);for(size_t i=0;i<l;i++){unsigned char c=(unsigned char)s[i];int lo=c>=0x61&&c<=0x7A,up=c>=0x41&&c<=0x5A;int toup=mode==0||(mode==3&&i==0);int todn=mode==1||(mode==3&&i>0);if(mode==2)c=lo?c-32:up?c+32:c;else if(toup&&lo)c-=32;else if(todn&&up)c+=32;r[i]=(char)c;}r[l]=0;sp_str_set_len(r,l);sp_str_mark_binary(r);return r;}
/* The Unicode case mappings read characters: a UTF-8 String with bytes that
   are none is CRuby's ArgumentError (its :ascii option reads bytes) */
static void sp_str_case_valid(const char*s){if(!sp_str_valid_encoding(s))sp_raise_cls("ArgumentError","input string invalid");}
static uint32_t sp_uc_toupper_tr(uint32_t c);
static uint32_t sp_uc_tolower_tr(uint32_t c);
/* Turkic case mapping of a pure-ASCII string, byte by byte: the only
   mappings that leave ASCII are 0x69 -> U+0130 and 0x49 -> U+0131 (two
   bytes each), counted first (SWAR, like sp_bytes_all_ascii) so the
   result is allocated once at its final size. Mode: 0 up, 1 down,
   2 swap, 3 capitalize. Returns NULL when a byte is non-ASCII, leaving
   the Unicode path (and its invalid-input check) to the caller. The
   cached ASCII7 answer skips the ASCII test. */
/* 0x80 in each byte lane of z that holds 0x00, exact per byte: the
   (z - 0x0101..) & ~z form borrows from a 0x00 lane into a following 0x01
   lane, so its popcount overcounts (an 'i' before an 'h' read as two
   expansions). Adding 0x7f to the low 7 bits cannot carry out of a lane. */
static inline uint64_t sp_swar_zero_bytes(uint64_t z) {
  return ~(((z & 0x7F7F7F7F7F7F7F7FULL) + 0x7F7F7F7F7F7F7F7FULL) | z) & 0x8080808080808080ULL;
}
static const char *sp_str_case_ascii_tr(const char *s, size_t l, int mode) {
  if (!sp_str_is_ascii7(s) && !sp_bytes_all_ascii(s, l)) return NULL;
  size_t e = 0, i = 0;
  if (mode == 3) { e = l && s[0] == 0x69; i = 1; }
  uint64_t bi = (mode == 1 || mode == 3) ? 0x4949494949494949ULL : 0x6969696969696969ULL;
  for (; i + 8 <= l; i += 8) {
    uint64_t w;
    memcpy(&w, s + i, sizeof(w));
    if (mode == 2) {
      uint64_t zi = w ^ 0x6969696969696969ULL, zI = w ^ 0x4949494949494949ULL;
      uint64_t mi = sp_swar_zero_bytes(zi);
      uint64_t mI = sp_swar_zero_bytes(zI);
      e += (size_t)SP_POPCOUNT64(mi | mI);
    } else {
      uint64_t z = w ^ bi;
      e += (size_t)SP_POPCOUNT64(sp_swar_zero_bytes(z));
    }
  }
  for (; i < l; i++)
    e += mode == 2 ? (s[i] == 0x69 || s[i] == 0x49) : (s[i] == (mode == 0 ? 0x69 : 0x49));
  char *r = sp_str_alloc(l + e);
  size_t oi = 0;
  if (mode == 0) {
    for (i = 0; i < l; i++) {
      unsigned char c = (unsigned char)s[i];
      if (c == 0x69) { r[oi++] = (char)0xC4; r[oi++] = (char)0xB0; }
      else r[oi++] = (c >= 0x61 && c <= 0x7A) ? (char)(c - 32) : (char)c;
    }
  } else if (mode == 1) {
    for (i = 0; i < l; i++) {
      unsigned char c = (unsigned char)s[i];
      if (c == 0x49) { r[oi++] = (char)0xC4; r[oi++] = (char)0xB1; }
      else r[oi++] = (c >= 0x41 && c <= 0x5A) ? (char)(c + 32) : (char)c;
    }
  } else if (mode == 2) {
    for (i = 0; i < l; i++) {
      unsigned char c = (unsigned char)s[i];
      if (c == 0x69) { r[oi++] = (char)0xC4; r[oi++] = (char)0xB0; }
      else if (c == 0x49) { r[oi++] = (char)0xC4; r[oi++] = (char)0xB1; }
      else if (c >= 0x61 && c <= 0x7A) r[oi++] = (char)(c - 32);
      else if (c >= 0x41 && c <= 0x5A) r[oi++] = (char)(c + 32);
      else r[oi++] = (char)c;
    }
  } else if (l) {
    unsigned char c0 = (unsigned char)s[0];
    if (c0 == 0x69) { r[oi++] = (char)0xC4; r[oi++] = (char)0xB0; }
    else r[oi++] = (c0 >= 0x61 && c0 <= 0x7A) ? (char)(c0 - 32) : (char)c0;
    for (i = 1; i < l; i++) {
      unsigned char c = (unsigned char)s[i];
      if (c == 0x49) { r[oi++] = (char)0xC4; r[oi++] = (char)0xB1; }
      else r[oi++] = (c >= 0x41 && c <= 0x5A) ? (char)(c + 32) : (char)c;
    }
  }
  if (!e) sp_str_mark_ascii7(r);
  return r;
}
static const char *sp_str_case_map(const char *s, uint32_t (*fn)(uint32_t), int up) {
  SP_GC_ROOT_STR(s);
  if (sp_str_is_binary(s)) return sp_str_case_bin(s, up ? 0 : 1);
  size_t l = sp_str_byte_len(s);
  if ((fn == sp_uc_toupper || fn == sp_uc_tolower) && (sp_str_is_ascii7(s) || sp_bytes_all_ascii(s, l))) {
    char *r = sp_str_alloc(l);
    if (up) {
      for (size_t i = 0; i < l; i++) {
        unsigned char c = (unsigned char)s[i];
        r[i] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : (char)c;
      }
    } else {
      for (size_t i = 0; i < l; i++) {
        unsigned char c = (unsigned char)s[i];
        r[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : (char)c;
      }
    }
    sp_str_mark_ascii7(r);
    return r;
  }
  if (fn == sp_uc_toupper_tr || fn == sp_uc_tolower_tr) {
    const char *r = sp_str_case_ascii_tr(s, l, up ? 0 : 1);
    if (r) return r;
  }
  sp_str_case_valid(s);
  char *r = sp_str_alloc_raw(l * 3 + 1);
  size_t oi = 0;
  for (size_t i = 0; i < l;) {
    uint32_t cp;
    int n = sp_utf8_decode(s + i, &cp);
    i += (size_t)n;
    uint32_t m = fn(cp);
    /* a mapping to more than one codepoint ("ß".upcase is "SS") */
    if (m == cp) {
      uint32_t to[3];
      int k = sp_uc_special_of(up ? SP_UC_UPPER : SP_UC_LOWER, cp, to);
      if (k) {
        for (int j = 0; j < k; j++) oi += (size_t)sp_utf8_encode(to[j], r + oi);
        continue;
      }
    }
    oi += (size_t)sp_utf8_encode(m, r + oi);
  }
  r[oi] = 0;
  sp_str_set_len(r, oi);
  return r;
}
/* casecmp? compares the Unicode case FOLDING of both sides, not bytes under
   ASCII tolower: "\u00c9".casecmp?("\u00e9") is true. Folding here is the
   lowercase mapping above over the same ranges, plus the few sources in them
   whose folding is not their lowercase: sharp s (and capital sharp s) fold to
   "ss", long s to "s", micro sign to Greek mu, and dotted capital I to "i"
   and a combining dot. */
static size_t sp_uc_fold_into(uint32_t cp, char *o) { return sp_uc_fold_utf8(cp, o); }
static char *sp_str_fold_range(const char *s, size_t l, size_t *out) {
  char *r = (char *)malloc(l * 3 + 1);
  if (!r) { perror("malloc"); exit(1); }
  size_t oi = 0;
  for (size_t i = 0; i < l;) {
    uint32_t cp;
    int n = sp_utf8_decode(s + i, &cp);
    i += (size_t)n;
    /* a byte that starts no valid UTF-8 character (a BINARY Symbol's
       name, "\xC3".b.to_sym) is no character to fold: kept as it is */
    if (n == 1 && cp >= 0x80) { r[oi++] = (char)cp; continue; }
    oi += sp_uc_fold_into(cp, r + oi);
  }
  *out = oi;
  return r;
}
sp_bool sp_str_casecmp_p(const char *a, const char *b) {
  if (!a) sp_nil_recv("casecmp?");
  if (!b) return FALSE;
  size_t la = sp_str_byte_len(a), lb = sp_str_byte_len(b);
  /* a BINARY String folds A-Z only: its high bytes are no characters */
  if (sp_str_is_binary(a) || sp_str_is_binary(b))
    return la == lb && sp_str_casecmp(a, b) == 0;
  size_t n = la < lb ? la : lb, i = 0;
  for (; i + 8 <= n; i += 8) {
    uint64_t wa, wb;
    memcpy(&wa, a + i, sizeof(wa));
    memcpy(&wb, b + i, sizeof(wb));
    if ((wa | wb) & 0x8080808080808080ULL) break;
    if (wa != wb && sp_ascii_fold8(wa) != sp_ascii_fold8(wb)) return FALSE;
  }
  for (; i < n; i++) {
    unsigned char ca = (unsigned char)a[i], cb = (unsigned char)b[i];
    if ((ca | cb) >= 0x80) {
      size_t fa, fb;
      char *x = sp_str_fold_range(a + i, la - i, &fa);
      char *y = sp_str_fold_range(b + i, lb - i, &fb);
      sp_bool eq = fa == fb && memcmp(x, y, fa) == 0;
      free(x); free(y);
      return eq;
    }
    if (ca != cb) {
      if (ca >= 'A' && ca <= 'Z') ca += 32;
      if (cb >= 'A' && cb <= 'Z') cb += 32;
      if (ca != cb) return FALSE;
    }
  }
  return la == lb;
}
const char*sp_str_upcase(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("upcase");return sp_str_case_map(s,sp_uc_toupper,1);}
const char*sp_str_downcase(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("downcase");return sp_str_case_map(s,sp_uc_tolower,0);}
static const char *sp_str_swapcase_f(const char *s, uint32_t (*fu)(uint32_t), uint32_t (*fl)(uint32_t)) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("swapcase");
  if (sp_str_is_binary(s)) return sp_str_case_bin(s, 2);
  size_t l = sp_str_byte_len(s);
  if (fu == sp_uc_toupper && fl == sp_uc_tolower && (sp_str_is_ascii7(s) || sp_bytes_all_ascii(s, l))) {
    char *r = sp_str_alloc(l);
    for (size_t i = 0; i < l; i++) {
      unsigned char c = (unsigned char)s[i];
      if (c >= 'a' && c <= 'z') r[i] = (char)(c - 32);
      else if (c >= 'A' && c <= 'Z') r[i] = (char)(c + 32);
      else r[i] = (char)c;
    }
    sp_str_mark_ascii7(r);
    return r;
  }
  if (fu == sp_uc_toupper_tr && fl == sp_uc_tolower_tr) {
    const char *r = sp_str_case_ascii_tr(s, l, 2);
    if (r) return r;
  }
  sp_str_case_valid(s);
  char *r = sp_str_alloc_raw(l * 3 + 1);
  size_t oi = 0;
  for (size_t i = 0; i < l;) {
    uint32_t cp;
    int n = sp_utf8_decode(s + i, &cp);
    i += (size_t)n;
    uint32_t up = fu(cp), lo = fl(cp);
    uint32_t to[3];
    int k;
    /* where CRuby's swapcase is neither ("ǅ" swaps to "dž") */
    if (fu == sp_uc_toupper && (k = sp_uc_special_of(SP_UC_SWAP, cp, to))) {
      for (int j = 0; j < k; j++) oi += (size_t)sp_utf8_encode(to[j], r + oi);
    } else if (up != cp) {
      oi += (size_t)sp_utf8_encode(up, r + oi);
    } else if (lo != cp) {
      oi += (size_t)sp_utf8_encode(lo, r + oi);
    } else if ((k = sp_uc_special_of(SP_UC_UPPER, cp, to)) || (k = sp_uc_special_of(SP_UC_LOWER, cp, to))) {
      for (int j = 0; j < k; j++) oi += (size_t)sp_utf8_encode(to[j], r + oi);
    } else {
      oi += (size_t)sp_utf8_encode(cp, r + oi);
    }
  }
  r[oi] = 0;
  sp_str_set_len(r, oi);
  return r;
}
const char*sp_str_swapcase(const char*s){return sp_str_swapcase_f(s,sp_uc_toupper,sp_uc_tolower);}
/* downcase(:fold): the full Unicode case folding ("ß" folds to "ss"); a
   BINARY String folds A-Z only (#11345) */
const char *sp_str_downcase_fold(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("downcase");
  if (sp_str_is_binary(s)) return sp_str_case_bin(s, 1);
  size_t l = sp_str_byte_len(s);
  if (sp_str_is_ascii7(s) || sp_bytes_all_ascii(s, l)) {
    char *r = sp_str_alloc(l);
    for (size_t i = 0; i < l; i++) {
      unsigned char c = (unsigned char)s[i];
      r[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : (char)c;
    }
    sp_str_mark_ascii7(r);
    return r;
  }
  sp_str_case_valid(s);
  char *r = sp_str_alloc_raw(l * 3 + 1);
  size_t oi = 0;
  for (size_t i = 0; i < l;) {
    uint32_t cp;
    int n = sp_utf8_decode(s + i, &cp);
    i += (size_t)n;
    if (n == 1 && cp >= 0x80) { r[oi++] = (char)cp; continue; }
    oi += sp_uc_fold_utf8(cp, r + oi);
  }
  r[oi] = 0;
  sp_str_set_len(r, oi);
  return r;
}
/* :fold is for downcasing only (CRuby's ArgumentError) */
SP_NORETURN static void sp_str_fold_not_down(void){sp_raise_cls("ArgumentError","option :fold only allowed for downcasing");}
const char*sp_str_upcase_fold(const char*s){(void)s;sp_str_fold_not_down();}
const char*sp_str_capitalize_fold(const char*s){(void)s;sp_str_fold_not_down();}
const char*sp_str_swapcase_fold(const char*s){(void)s;sp_str_fold_not_down();}
/* The `:ascii` option (upcase(:ascii)) restricts folding to A-Z/a-z and leaves
   every non-ASCII byte untouched, so these copy byte-for-byte. */
const char*sp_str_upcase_ascii(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("upcase");size_t l=sp_str_byte_len(s);char*r=sp_str_alloc_raw(l+1);for(size_t i=0;i<l;i++){unsigned char ch=(unsigned char)s[i];r[i]=(ch>='a'&&ch<='z')?(char)(ch-32):(char)ch;}r[l]=0;sp_str_set_len(r,l);return sp_str_bin_like(s,r);}
const char*sp_str_downcase_ascii(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("downcase");size_t l=sp_str_byte_len(s);char*r=sp_str_alloc_raw(l+1);for(size_t i=0;i<l;i++){unsigned char ch=(unsigned char)s[i];r[i]=(ch>='A'&&ch<='Z')?(char)(ch+32):(char)ch;}r[l]=0;sp_str_set_len(r,l);return sp_str_bin_like(s,r);}
const char*sp_str_swapcase_ascii(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("swapcase");size_t l=sp_str_byte_len(s);char*r=sp_str_alloc_raw(l+1);for(size_t i=0;i<l;i++){unsigned char ch=(unsigned char)s[i];if(ch>='a'&&ch<='z')r[i]=(char)(ch-32);else if(ch>='A'&&ch<='Z')r[i]=(char)(ch+32);else r[i]=(char)ch;}r[l]=0;sp_str_set_len(r,l);return sp_str_bin_like(s,r);}
const char*sp_str_capitalize_ascii(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("capitalize");size_t l=sp_str_byte_len(s);if(l==0)return s;char*r=sp_str_alloc_raw(l+1);for(size_t i=0;i<l;i++){unsigned char ch=(unsigned char)s[i];if(i==0)r[i]=(ch>='a'&&ch<='z')?(char)(ch-32):(char)ch;else r[i]=(ch>='A'&&ch<='Z')?(char)(ch+32):(char)ch;}r[l]=0;sp_str_set_len(r,l);return sp_str_bin_like(s,r);}
/* rb_str_quote_unprintable in CRuby's string.c; bin is set for an
   ASCII-8BIT String */
const char *sp_str_quote_unprintable(const char *s, size_t n, int bin) {
  SP_GC_ROOT_STR(s);
  int printable = 1, ascii = 1;
  for (size_t i = 0; i < n && printable; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (ch < 0x20 || ch == 0x7f || (ch >= 0x80 && bin)) printable = 0;
    else if (ch >= 0x80) {
      ascii = 0;
      int len = sp_utf8_valid_len((const unsigned char *)s + i, n - i);
      if (!len) { printable = 0; break; }
      uint32_t cp = len == 2 ? ch & 0x1F : len == 3 ? ch & 0x0F : ch & 0x07;
      for (int j = 1; j < len; j++) cp = (cp << 6) | ((unsigned char)s[i + (size_t)j] & 0x3F);
      /* rb_enc_isprint, which takes U+0085 where String#inspect escapes it */
      if (sp_cp_inspect_escapes(cp) && cp != 0x85) printable = 0;
      i += (size_t)len - 1;
    }
  }
  if (printable) {
    const char *r = sp_str_from_bytes(s, n);
    if (ascii) sp_str_mark_ascii7(r);
    return r;
  }
  char sb[1024];
  sp_sbuf out = { sb, 0, sizeof(sb), NULL };
  SP_GC_ROOT_STR(out.gbuf);
  for (size_t i = 0; i < n; i++) {
    sp_sbuf_ensure(&out, 12);
    char *w = out.buf + out.len;
    unsigned char ch = (unsigned char)s[i];
    if (ch >= 0x20 && ch < 0x7f) {
      *w++ = (char)ch;
    } else if (ch < 0x20) {
      switch (ch) {
        case '\n': *w++ = '\\'; *w++ = 'n'; break;
        case '\r': *w++ = '\\'; *w++ = 'r'; break;
        case '\t': *w++ = '\\'; *w++ = 't'; break;
        case '\f': *w++ = '\\'; *w++ = 'f'; break;
        case '\v': *w++ = '\\'; *w++ = 'v'; break;
        case '\b': *w++ = '\\'; *w++ = 'b'; break;
        case '\a': *w++ = '\\'; *w++ = 'a'; break;
        case 033:  *w++ = '\\'; *w++ = 'e'; break;
        case 0:    *w++ = '\\'; *w++ = '0'; break;
        default:   w = bin ? sp_w_hex2(w, ch) : sp_w_u4(w, ch); break;
      }
    } else if (ch == 0x7f) {
      *w++ = '\\'; *w++ = 'c'; *w++ = '?';
    } else {
      int len = bin ? 0 : sp_utf8_valid_len((const unsigned char *)s + i, n - i);
      if (!len) {
        w = sp_w_hex2(w, ch);
      } else {
        uint32_t cp = (uint32_t)(len == 2 ? (ch & 0x1F) : len == 3 ? (ch & 0x0F) : (ch & 0x07));
        for (int j = 1; j < len; j++) cp = (cp << 6) | ((unsigned char)s[i + (size_t)j] & 0x3F);
        w = cp > 0xFFFFu ? sp_w_ubrace(w, cp) : sp_w_u4(w, cp);
        i += (size_t)len - 1;
      }
    }
    out.len = (size_t)(w - out.buf);
  }
  const char *r = sp_str_from_bytes(out.buf, out.len);
  sp_str_mark_ascii7(r);
  return r;
}

/* String#dump: a double-quoted, escaped form that sp_str_undump reverses. */
const char *sp_str_dump(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("dump");
  size_t n = sp_str_byte_len(s);   /* a NUL is a byte to escape, not the end */
  int bin = sp_str_is_binary(s);
  if (sp_str_inspect_plain_ascii(s, n)) {
    char *r = sp_str_alloc(n + 2);
    r[0] = '"';
    if (n) memcpy(r + 1, s, n);
    r[n + 1] = '"';
    sp_str_mark_ascii7(r);
    if (bin) sp_str_mark_binary(r);
    return r;
  }
  char sb[1024];
  sp_sbuf out = { sb, 0, sizeof(sb), NULL };
  SP_GC_ROOT_STR(out.gbuf);
  out.buf[out.len++] = '"';
  for (size_t i = 0; i < n; i++) {
    sp_sbuf_ensure(&out, 12);
    char *w = out.buf + out.len;
    unsigned char c = (unsigned char)s[i];
    if (c >= 0x20 && c < 0x7f) {
      if (c == '"' || c == '\\') { *w++ = '\\'; *w++ = (char)c; }
      /* `#` is escaped only where it would start an interpolation (#3558) */
      else if (c == '#' && i + 1 < n && (s[i + 1] == '{' || s[i + 1] == '$' || s[i + 1] == '@')) {
        *w++ = '\\'; *w++ = '#';
      } else {
        *w++ = (char)c;
      }
    } else if (c < 0x20) {
      switch (c) {
        case '\n': *w++ = '\\'; *w++ = 'n'; break;
        case '\t': *w++ = '\\'; *w++ = 't'; break;
        case '\r': *w++ = '\\'; *w++ = 'r'; break;
        case '\f': *w++ = '\\'; *w++ = 'f'; break;
        case '\v': *w++ = '\\'; *w++ = 'v'; break;
        case '\a': *w++ = '\\'; *w++ = 'a'; break;
        case '\b': *w++ = '\\'; *w++ = 'b'; break;
        case 27:   *w++ = '\\'; *w++ = 'e'; break;
        /* CRuby dumps a NUL as \x00, never \0: the short form would run into a
           following digit (`"\0" "1"` dumps as "\x001", not "\01") */
        default:   w = sp_w_hex2(w, c); break;
      }
    } else if (c == 0x7f || bin) {
      /* DEL is a control byte (\x7F); a BINARY String's high bytes are bytes, each \xXX */
      w = sp_w_hex2(w, c);
    } else {
      /* #dump promises a pure-ASCII, re-evaluable form: a non-ASCII character
         is written as its \uXXXX escape (#3558); a byte that starts no valid
         character is the byte alone as \xXX. */
      int extra = sp_utf8_valid_len((const unsigned char *)s + i, n - i) - 1;
      if (extra < 1) {
        w = sp_w_hex2(w, c);
      } else {
        uint32_t cp = (uint32_t)(c & (extra == 1 ? 0x1Fu : extra == 2 ? 0x0Fu : 0x07u));
        for (int k = 0; k < extra; k++)
          cp = (cp << 6) | ((unsigned char)s[++i] & 0x3Fu);
        w = cp > 0xFFFFu ? sp_w_ubrace(w, cp) : sp_w_u4(w, cp);
      }
    }
    out.len = (size_t)(w - out.buf);
  }
  sp_sbuf_ensure(&out, 1);
  out.buf[out.len++] = '"';
  char *r = sp_str_alloc(out.len);
  memcpy(r, out.buf, out.len);
  sp_str_mark_ascii7(r);
  if (bin) sp_str_mark_binary(r);
  return r;
}
const char*sp_str_delete_prefix(const char*s,const char*p){SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(p);if(!s)sp_nil_recv("delete_prefix");if(!p)sp_raise_cls("TypeError","no implicit conversion of nil into String");size_t sl=sp_str_byte_len(s),pl=sp_str_byte_len(p);if(pl<=sl&&sp_str_split_at_char(s,pl,sl)&&memcmp(s,p,pl)==0){char*r=sp_str_alloc_raw(sl-pl+1);memcpy(r,s+pl,sl-pl+1);sp_str_set_len(r,sl-pl);if(sl-pl==0||sp_str_is_ascii7(s))sp_str_mark_ascii7(r);return sp_str_bin_like(s,r);}char*r=sp_str_alloc_raw(sl+1);memcpy(r,s,sl+1);sp_str_set_len(r,sl);if(sl==0||sp_str_is_ascii7(s))sp_str_mark_ascii7(r);return sp_str_bin_like(s,r);}
const char*sp_str_delete_suffix(const char*s,const char*p){SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(p);if(!s)sp_nil_recv("delete_suffix");if(!p)sp_raise_cls("TypeError","no implicit conversion of nil into String");size_t sl=sp_str_byte_len(s),pl=sp_str_byte_len(p);if(pl<=sl&&sp_str_split_at_char(s,sl-pl,sl)&&memcmp(s+sl-pl,p,pl)==0){char*r=sp_str_alloc_raw(sl-pl+1);memcpy(r,s,sl-pl);r[sl-pl]=0;sp_str_set_len(r,sl-pl);if(sl-pl==0||sp_str_is_ascii7(s))sp_str_mark_ascii7(r);return sp_str_bin_like(s,r);}char*r=sp_str_alloc_raw(sl+1);memcpy(r,s,sl+1);sp_str_set_len(r,sl);if(sl==0||sp_str_is_ascii7(s))sp_str_mark_ascii7(r);return sp_str_bin_like(s,r);}
/* strip / lstrip / rstrip. CRuby strips the set "\0\t\n\v\f\r " from the
   ends -- i.e. isspace() plus the NUL byte. Use sp_str_byte_len (not
   strlen) so a heap string carrying an embedded NUL (e.g. from pack /
   concat) is measured and stripped correctly; the result is a
   length-tracked heap string so any interior NUL survives. (A frozen
   literal with an embedded NUL is still truncated at the C level -- that
   needs length-tracked literals, out of scope.) */
const char*sp_str_strip(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("strip");size_t len=sp_str_byte_len(s);size_t a=0;while(a<len&&(isspace((unsigned char)s[a])||s[a]=='\0'))a++;sp_str_lstrip_check(s,a,len);sp_str_rstrip_check(s);size_t b=len;while(b>a&&(isspace((unsigned char)s[b-1])||s[b-1]=='\0'))b--;size_t n=b-a;char*r=sp_str_alloc(n);memcpy(r,s+a,n);r[n]=0;if(n==0||sp_str_is_ascii7(s))sp_str_mark_ascii7(r);return sp_str_bin_like(s,r);}
/* chomp of the "\n" separator: a trailing "\r\n", "\n" or "\r" */
static const char*sp_str_chomp_nl(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("chomp");size_t l=sp_str_byte_len(s);if(l>=2&&s[l-2]=='\r'&&s[l-1]=='\n')l-=2;else if(l>0&&s[l-1]=='\n')l--;else if(l>0&&s[l-1]=='\r')l--;char*r=sp_str_alloc_raw(l+1);memcpy(r,s,l);r[l]=0;sp_str_set_len(r,l);if(l==0||sp_str_is_ascii7(s))sp_str_mark_ascii7(r);return sp_str_bin_like(s,r);}
/* chomp with no argument takes `$/`, "\n" until a program assigns another */
const char*sp_str_chomp(const char*s){return sp_rs_set?sp_str_chomp_sep(s,sp_rs):sp_str_chomp_nl(s);}
/* Issue #881: `"hello!".chomp("!")` strips the explicit separator.
   Empty sep strips any trailing newlines (CRuby paragraph mode).
   A NULL sep is nil, which strips nothing: the answer is a copy. */
const char *sp_str_chomp_sep(const char *s, const char *sep) {SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(sep);
  if (!s) sp_nil_recv("chomp");
  size_t l = sp_str_byte_len(s);   /* byte-exact (#4527) */
  /* "\n" is the record separator's own case: it also takes a trailing "\r\n" or "\r" */
  if (sep && sep[0] == '\n' && sp_str_byte_len(sep) == 1) return sp_str_chomp_nl(s);
  if (!sep) {
    /* nil: nothing is removed */
  }
  else if (!sp_str_byte_len(sep)) {
    /* Empty sep = paragraph mode: strip trailing \r\n pairs and
       standalone \n's, but NOT standalone \r's. A trailing \r that
       is not part of a \r\n pair stops the stripping. */
    while (l > 0) {
      if (l >= 2 && s[l-2] == '\r' && s[l-1] == '\n') { l -= 2; continue; }
      if (s[l-1] == '\n') { l--; continue; }
      break;
    }
  }
else {
    size_t sl = sp_str_byte_len(sep);
    if (sl <= l && memcmp(s + l - sl, sep, sl) == 0) l -= sl;
  }
  char *r = sp_str_alloc_raw(l + 1);
  memcpy(r, s, l);
  r[l] = 0;
  sp_str_set_len(r, l);
  if (l == 0 || sp_str_is_ascii7(s)) sp_str_mark_ascii7(r);
  return sp_str_bin_like(s,r);
}
const char*sp_str_chop(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("chop");size_t l=sp_str_byte_len(s);if(l>0){if(l>=2&&s[l-2]=='\r'&&s[l-1]=='\n')l-=2;else{l--;/* back up over any UTF-8 continuation bytes to the char boundary (#3085); a BINARY String's bytes are its characters */if(!sp_str_is_binary(s))while(l>0&&((unsigned char)s[l]&0xC0)==0x80)l--;}}char*r=sp_str_alloc_raw(l+1);memcpy(r,s,l);r[l]=0;sp_str_set_len(r,l);if(l==0||sp_str_is_ascii7(s))sp_str_mark_ascii7(r);return sp_str_bin_like(s,r);}
/* byte-exact search and lengths: strstr/strlen stop at an embedded NUL, so a
   pattern or subject holding one matched the wrong place or not at all (the
   opportunistic NUL policy -- fix what is met). */
/* slice!(str): s without the first occurrence of pat, or s itself when there
   is none. Unlike sub it sets no `$~`, as CRuby's slice! sets none. */
const char*sp_str_remove_first(const char*s,const char*pat){SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(pat);if(!s||!pat)return sp_str_one_answer(s);size_t pl=sp_str_byte_len(pat),sl=sp_str_byte_len(s);const char*f=sp_bytestr(s,sl,pat,pl);if(!f)return sp_str_one_answer(s);size_t n=(size_t)(f-s);char*r=sp_str_alloc_raw(sl-pl+1);memcpy(r,s,n);memcpy(r+n,f+pl,sl-n-pl);r[sl-pl]=0;sp_str_set_len(r,sl-pl);return r;}
const char*sp_str_sub(const char*s,const char*pat,const char*rep){SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(pat);SP_GC_ROOT_STR(rep);if(!s)sp_nil_recv("sub");if(!rep)sp_raise_cls("TypeError","no implicit conversion of nil into String");if(!pat)sp_re_nil_pattern();if(sp_str_rep_has_context(rep))return sp_str_sub_context(s,pat,rep,1);size_t pl0=sp_str_byte_len(pat),sl0=sp_str_byte_len(s);const char*f=sp_bytestr(s,sl0,pat,pl0);if(!f){if(sp_re_track_last)sp_re_clear_last_match();return sp_str_dup(s);}sp_re_sub_matched=1;if(sp_re_track_last)sp_re_set_lit_match(s,(sp_int)(f-s),(sp_int)(f-s+pl0));size_t el=0;char*rep_exp=sp_str_rep_expand(rep,pat,pl0,&el);const char*rp=rep_exp?rep_exp:rep;size_t pl=pl0,rl=rep_exp?el:sp_str_byte_len(rp),sl=sl0;char*r=sp_str_alloc_raw(sl-pl+rl+1);size_t n=f-s;memcpy(r,s,n);memcpy(r+n,rp,rl);memcpy(r+n+rl,f+pl,sl-n-pl);r[sl-pl+rl]=0;sp_str_set_len(r,sl-pl+rl);if(rep_exp)free(rep_exp);return sp_str_bin_cat_like(s,rep,r);}
/* (CRuby's capitalize answers the receiver itself for an empty String, in
   every encoding and option: the bytes come back as they are, so the box of
   the answer is the receiver's String) */
static const char *sp_str_capitalize_f(const char *s, uint32_t (*fu)(uint32_t), uint32_t (*fl)(uint32_t)) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("capitalize");
  size_t l = sp_str_byte_len(s);
  if (l == 0) return s;
  if (sp_str_is_binary(s)) return sp_str_case_bin(s, 3);
  if (fu == sp_uc_toupper && fl == sp_uc_tolower && (sp_str_is_ascii7(s) || sp_bytes_all_ascii(s, l))) {
    char *r = sp_str_alloc(l);
    unsigned char c0 = (unsigned char)s[0];
    r[0] = (c0 >= 'a' && c0 <= 'z') ? (char)(c0 - 32) : (char)c0;
    for (size_t i = 1; i < l; i++) {
      unsigned char c = (unsigned char)s[i];
      r[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : (char)c;
    }
    sp_str_mark_ascii7(r);
    return r;
  }
  if (fu == sp_uc_toupper_tr && fl == sp_uc_tolower_tr) {
    const char *r = sp_str_case_ascii_tr(s, l, 3);
    if (r) return r;
  }
  sp_str_case_valid(s);
  char *r = sp_str_alloc_raw(l * 3 + 1);
  size_t oi = 0;
  int first = 1;
  for (size_t i = 0; i < l;) {
    uint32_t cp;
    int n = sp_utf8_decode(s + i, &cp);
    i += (size_t)n;
    if (first) {
      /* the first character's titlecase ("ǆ" is "ǅ", "ß" is "Ss"); a Turkic
         mapping of i/I first */
      uint32_t u = fu(cp);
      if (u != sp_uc_toupper(cp)) oi += (size_t)sp_utf8_encode(u, r + oi);
      else oi += sp_uc_title_utf8(cp, r + oi);
      first = 0;
    } else {
      uint32_t lo = fl(cp);
      uint32_t to[3];
      int k;
      if (lo == cp && (k = sp_uc_special_of(SP_UC_LOWER, cp, to))) {
        for (int j = 0; j < k; j++) oi += (size_t)sp_utf8_encode(to[j], r + oi);
      } else {
        oi += (size_t)sp_utf8_encode(lo, r + oi);
      }
    }
  }
  r[oi] = 0;
  sp_str_set_len(r, oi);
  return r;
}
const char*sp_str_capitalize(const char*s){return sp_str_capitalize_f(s,sp_uc_toupper,sp_uc_tolower);}
static uint32_t sp_uc_toupper_tr(uint32_t c){return c==0x69?0x130:c==0x131?0x49:sp_uc_toupper(c);}
static uint32_t sp_uc_tolower_tr(uint32_t c){return c==0x49||c==0x131?0x131:c==0x130?0x69:sp_uc_tolower(c);}
const char*sp_str_upcase_turkic(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("upcase");return sp_str_case_map(s,sp_uc_toupper_tr,1);}
const char*sp_str_downcase_turkic(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("downcase");return sp_str_case_map(s,sp_uc_tolower_tr,0);}
const char*sp_str_swapcase_turkic(const char*s){return sp_str_swapcase_f(s,sp_uc_toupper_tr,sp_uc_tolower_tr);}
const char*sp_str_capitalize_turkic(const char*s){return sp_str_capitalize_f(s,sp_uc_toupper_tr,sp_uc_tolower_tr);}
static const char*sp_sym_case_tr(const char*s,const char*(*t)(const char*),const char*(*f)(const char*)){for(const unsigned char*p=(const unsigned char*)s;p&&*p;p++)if(*p>=0x80)return t(s);return f(s);}
const char*sp_str_upcase_turkic_sym(const char*s){return sp_sym_case_tr(s,sp_str_upcase_turkic,sp_str_upcase);}
const char*sp_str_downcase_turkic_sym(const char*s){return sp_sym_case_tr(s,sp_str_downcase_turkic,sp_str_downcase);}
const char*sp_str_swapcase_turkic_sym(const char*s){return sp_sym_case_tr(s,sp_str_swapcase_turkic,sp_str_swapcase);}
const char*sp_str_capitalize_turkic_sym(const char*s){return sp_sym_case_tr(s,sp_str_capitalize_turkic,sp_str_capitalize);}
/* String#undump: reverse of String#dump, as CRuby's str_undump reads it.
   The argument is wrapped in double quotes, optionally followed by
   `.force_encoding("NAME")`; the escapes dump emits (\n \t \r \f \v \b \a
   \e \" \\ \# \xHH \uHHHH \u{H ...}) are decoded back to bytes and any
   other escaped character is kept with its backslash. A malformed dump is
   CRuby's RuntimeError, worded as CRuby words it. The decoded string is
   never longer than the dumped form, so one buffer suffices. */
static int sp_undump_hex(const char *p, const char *pe, int max, uint32_t *v) {
  int k = 0; uint32_t r = 0;
  while (k < max && p + k < pe && isxdigit((unsigned char)p[k])) { r = r * 16 + (uint32_t)_sp_hexval((unsigned char)p[k]); k++; }
  *v = r;
  return k;
}
const char *sp_encoding_canon_name(const char *n);   /* lib/sp_cold.c */
const char*sp_str_undump(const char*s){SP_GC_ROOT_STR(s);
  if(!s)sp_nil_recv("undump");
  static const char not_wrapped[] = "invalid dumped string; not wrapped with '\"' nor '\"...\".force_encoding(\"...\")' form";
  size_t n=sp_str_byte_len(s);
  for(size_t i=0;i<n;i++)if((unsigned char)s[i]>=0x80)sp_raise_cls("RuntimeError","non-ASCII character detected");
  if(memchr(s,0,n))sp_raise_cls("RuntimeError","string contains null byte");
  if(n<2||s[0]!='"')sp_raise_cls("RuntimeError",not_wrapped);
  const char*p=s+1;const char*pe=s+n;
  char*out=sp_str_alloc_raw(n+1);SP_GC_ROOT_STR(out);size_t oi=0;
  int utf8=0,binary=0,mode=-1;   /* mode: the suffix's encoding, 1 ASCII-8BIT, 0 text */
  for(;;){
    if(p>=pe)sp_raise_cls("RuntimeError","unterminated dumped string");
    if(*p=='"'){
      p++;
      if(p==pe)break;
      static const char fe[] = ".force_encoding(\"";
      size_t fl=sizeof fe-1;
      if((size_t)(pe-p)<=fl||memcmp(p,fe,fl))sp_raise_cls("RuntimeError",not_wrapped);
      if(utf8)sp_raise_cls("RuntimeError","dumped string contained Unicode escape but used force_encoding");
      p+=fl;
      const char*q=memchr(p,'"',(size_t)(pe-p));
      if(!q||q==p||pe-q!=2||q[1]!=')')sp_raise_cls("RuntimeError",not_wrapped);
      char nm[64];size_t nl=(size_t)(q-p);
      if(nl>=sizeof nm)sp_raise_cls("RuntimeError","dumped string has unknown encoding name");
      memcpy(nm,p,nl);nm[nl]=0;
      const char*cn=sp_encoding_canon_name(nm);
      if(!cn)sp_raise_cls("RuntimeError","dumped string has unknown encoding name");
      mode=!strcmp(cn,"ASCII-8BIT")?1:0;
      break;
    }
    if(*p!='\\'){out[oi++]=*p++;continue;}
    p++;
    if(p>=pe)sp_raise_cls("RuntimeError","invalid escape");
    char c=*p;
    switch(c){
      case '\\':case '"':case '#':out[oi++]=c;p++;break;
      case 'n':out[oi++]='\n';p++;break;
      case 'r':out[oi++]='\r';p++;break;
      case 't':out[oi++]='\t';p++;break;
      case 'f':out[oi++]='\f';p++;break;
      case 'v':out[oi++]='\v';p++;break;
      case 'b':out[oi++]='\b';p++;break;
      case 'a':out[oi++]='\a';p++;break;
      case 'e':out[oi++]='\033';p++;break;
      case 'u':{
        if(binary)sp_raise_cls("RuntimeError","hex escape and Unicode escape are mixed");
        utf8=1;
        p++;
        if(p>=pe)sp_raise_cls("RuntimeError","invalid Unicode escape");
        uint32_t cp;
        if(*p=='{'){
          p++;
          for(;;){
            if(p>=pe)sp_raise_cls("RuntimeError","unterminated Unicode escape");
            if(*p=='}'){p++;break;}
            if(isspace((unsigned char)*p)){p++;continue;}
            int k=sp_undump_hex(p,pe,7,&cp);
            if(k==0||k>6)sp_raise_cls("RuntimeError","invalid Unicode escape");
            if(cp>0x10ffff)sp_raise_cls("RuntimeError","invalid Unicode codepoint (too large)");
            if(cp>=0xd800&&cp<=0xdfff)sp_raise_cls("RuntimeError","invalid Unicode codepoint");
            oi+=(size_t)sp_utf8_encode(cp,out+oi);
            p+=k;
          }
        }
        else{
          if(sp_undump_hex(p,pe,4,&cp)!=4)sp_raise_cls("RuntimeError","invalid Unicode escape");
          if(cp>=0xd800&&cp<=0xdfff)sp_raise_cls("RuntimeError","invalid Unicode codepoint");
          oi+=(size_t)sp_utf8_encode(cp,out+oi);
          p+=4;
        }
        break;
      }
      case 'x':{
        p++;
        if(p>=pe)sp_raise_cls("RuntimeError","invalid hex escape");
        uint32_t v;
        if(sp_undump_hex(p,pe,2,&v)!=2)sp_raise_cls("RuntimeError","invalid hex escape");
        if(v>=0x80){
          if(utf8)sp_raise_cls("RuntimeError","hex escape and Unicode escape are mixed");
          binary=1;
        }
        out[oi++]=(char)v;
        p+=2;
        break;
      }
      default:out[oi++]='\\';out[oi++]=c;p++;break;
    }
  }
  out[oi]=0;sp_str_set_len(out,oi);
  if(mode==1)sp_str_mark_binary(out);
  else if(mode<0)return sp_str_bin_like(s,out);   /* the dumped String's encoding, as CRuby's undump keeps it */
  return out;
}
/* CRuby's rb_enc_precise_mbclen for UTF-8 over p..e: the length of the
   character there, 0 when the bytes are the start of one cut short, -1 when
   they are no character */
static int sp_succ_mbclen(const unsigned char *p, const unsigned char *e) {
  if (p >= e) return 0;
  unsigned c = p[0];
  if (c < 0x80) return 1;
  int n = (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
  if (!n) return -1;
  for (int i = 1; i < n; i++) {
    if (p + i >= e) return 0;
    unsigned b = p[i];
    unsigned lo = 0x80, hi = 0xBF;
    if (i == 1) {
      if (c == 0xE0) lo = 0xA0;
      else if (c == 0xED) hi = 0x9F;
      else if (c == 0xF0) lo = 0x90;
      else if (c == 0xF4) hi = 0x8F;
    }
    if (b < lo || b > hi) return -1;
  }
  return n;
}
/* CRuby's enc_succ_char: the next byte sequence of the same length that is
   one character; 1 when it was found, 0 when every byte wrapped to 0x00 */
static int sp_succ_char(unsigned char *p, int len) {
  for (;;) {
    int i;
    for (i = len - 1; i >= 0 && p[i] == 0xFF; i--) p[i] = 0;
    if (i < 0) return 0;
    p[i]++;
    int l = sp_succ_mbclen(p, p + len);
    if (l > 0) {
      if (l == len) return 1;
      memset(p + l, 0xFF, (size_t)(len - l));
    }
    if (l < 0 && i < len - 1) {
      int len2;
      for (len2 = len - 1; 0 < len2; len2--)
        if (sp_succ_mbclen(p, p + len2) >= 0) break;
      memset(p + len2 + 1, 0xFF, (size_t)(len - (len2 + 1)));
    }
  }
}
/* String#succ of a UTF-8 String with no alphanumeric, as CRuby's str_succ
   has it: the characters from the right step to the next character of
   their length (bytes that are no character are passed over), a wrap
   carries into the one to the left, and a carry out of the first prepends
   "\x01". `s` holds `l` bytes. */
static char *sp_str_succ_nonalnum(const char *s, size_t l) {
  char *r = sp_str_alloc_raw(l + 2);
  memcpy(r + 1, s, l); r[l + 1] = 0;
  unsigned char *b = (unsigned char *)r + 1, *e = b + l, *q = e;
  size_t carry_pos = 0;
  while (q > b) {
    q--;
    while (q > b && (*q & 0xC0) == 0x80) q--;
    int cl = sp_succ_mbclen(q, e);
    if (cl <= 0) continue;
    unsigned char tmp[4];
    memcpy(tmp, q, (size_t)cl);
    int found = sp_succ_char(tmp, cl);
    memcpy(q, tmp, (size_t)cl);
    if (found) { memmove(r, r + 1, l + 1); sp_str_set_len(r, l); return r; }
    /* wrapped to \0...\0: on to the next character of that length */
    if (sp_succ_mbclen(q, q + cl) != cl) sp_succ_char(q, cl);
    carry_pos = (size_t)(q - b);
  }
  memmove(r, r + 1, carry_pos);
  r[carry_pos] = 1;
  sp_str_set_len(r, l + 1);
  return r;
}
/* What String#succ steps a character as (CRuby's enc_succ_alnum_char):
   2 a digit, 1 a letter, 0 neither. ASCII's are the ASCII ones; above
   ASCII a UTF-8 String's are the Unicode decimal digits and alphabetics,
   as Onigmo's ctype reads them, and a BINARY String's bytes are neither. */
static int sp_succ_ctype(uint32_t cp, int bin) {
  if (cp < 0x80) return (cp >= '0' && cp <= '9') ? 2 : ((cp | 0x20) >= 'a' && (cp | 0x20) <= 'z') ? 1 : 0;
  return bin ? 0 : sp_re_char_alnum(cp);
}
/* The character next to cp (dir +1 or -1) that is as long as it is (CRuby's
   enc_succ_char / enc_pred_char, which keep the byte length): 0 past the
   first or last of that length. A surrogate is no character. */
static int sp_succ_step(uint32_t *cp, int dir, int bin) {
  uint32_t c = *cp;
  uint32_t lo = bin || c < 0x80 ? 0 : c < 0x800 ? 0x80 : c < 0x10000 ? 0x800 : 0x10000;
  uint32_t hi = bin ? 0xFF : c < 0x80 ? 0x7F : c < 0x800 ? 0x7FF : c < 0x10000 ? 0xFFFF : 0x10FFFF;
  do {
    if (dir > 0 ? c == hi : c == lo) return 0;
    c += (uint32_t)dir;
  } while (!bin && c >= 0xD800 && c <= 0xDFFF);
  *cp = c;
  return 1;
}
/* CRuby's enc_succ_alnum_char over the alphanumeric cp: 1 when it stepped to
   the next character of its type (*cp that one), 2 when it wrapped (*cp the
   first of its run, *carry the character carried into the left), 0 when cp
   is no alphanumeric or the only one of its run. The step passes over one
   character of another type (U+03A2 between the Greek capitals). */
static int sp_succ_alnum(uint32_t *cp, int bin, uint32_t *carry) {
  int ct = sp_succ_ctype(*cp, bin);
  if (!ct) return 0;
  uint32_t c = *cp;
  for (int t = 0; t < 2 && sp_succ_step(&c, 1, bin); t++)
    if (sp_succ_ctype(c, bin) == ct) { *cp = c; return 1; }
  c = *cp;
  int range = 1;
  for (uint32_t d = c; sp_succ_step(&d, -1, bin) && sp_succ_ctype(d, bin) == ct; range++) c = d;
  if (range == 1) return 0;
  *cp = c;
  *carry = c;
  if (ct == 2) sp_succ_step(carry, 1, bin);   /* a digit carries its run's second: "9" -> "10" */
  return 2;
}
const char*sp_str_succ_impl(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("succ");size_t l=sp_str_byte_len(s);if(l==0){char*r=sp_str_alloc_raw(1);r[0]=0;sp_str_set_len(r,0);return sp_str_bin_like(s,r);}
int bin=sp_str_is_binary(s);
/* CRuby's str_succ: from the right, the first alphanumeric that steps
   without a wrap ends it; one that wraps carries into the next alphanumeric
   to its left, unless a character that is none lies between them and the
   two are an ASCII letter and an ASCII digit ("a-9" -> "a-10"); a carry out
   of the leftmost is inserted ahead of it. A BINARY String's characters
   are its bytes. */
char*r=sp_str_alloc_raw(l+5);memcpy(r,s,l);r[l]=0;
uint32_t carry=0;size_t carry_pos=0;int carry_len=0,nb=1;size_t last=SIZE_MAX,q=l;
#define SP_SUCC_D(ch) ((ch)>='0'&&(ch)<='9')
#define SP_SUCC_A(ch) (((ch)|0x20)>='a'&&((ch)|0x20)<='z')
while(q>0){
  q--;
  if(!bin)while(q>0&&((unsigned char)r[q]&0xC0)==0x80)q--;
  if(!nb&&last!=SIZE_MAX){unsigned char la=(unsigned char)r[last],c=(unsigned char)r[q];if(SP_SUCC_A(la)?SP_SUCC_D(c):SP_SUCC_D(la)?SP_SUCC_A(c):0)break;}
  int cl=bin?1:sp_succ_mbclen((const unsigned char*)r+q,(const unsigned char*)r+l);
  if(cl<=0)continue;
  uint32_t cp;if(bin)cp=(unsigned char)r[q];else sp_utf8_decode(r+q,&cp);
  nb=sp_succ_alnum(&cp,bin,&carry);
  if(!nb)continue;
  if(bin)r[q]=(char)cp;else sp_utf8_encode(cp,r+q);
  if(nb==1){sp_str_set_len(r,l);return sp_str_bin_like(s,r);}
  last=q;carry_pos=q;carry_len=cl;
}
#undef SP_SUCC_D
#undef SP_SUCC_A
if(carry_len){memmove(r+carry_pos+carry_len,r+carry_pos,l-carry_pos+1);if(bin)r[carry_pos]=(char)carry;else sp_utf8_encode(carry,r+carry_pos);sp_str_set_len(r,l+(size_t)carry_len);return sp_str_bin_like(s,r);}
/* no alphanumeric: the characters themselves step from the right */
if(!bin)return sp_str_bin_like(s,sp_str_succ_nonalnum(s,l));
/* a BINARY String's last byte steps with a carry (0xFF to 0x00, a 0x01 prepended past the first byte), as CRuby's does */
memcpy(r+1,s,l);r[l+1]=0;sp_int i=(sp_int)l;for(;i>=1;i--){if((unsigned char)r[i]!=0xFF){r[i]=(char)((unsigned char)r[i]+1);break;}r[i]=0;}if(i>=1){memmove(r,r+1,l);r[l]=0;sp_str_set_len(r,l);}else{r[0]=1;sp_str_set_len(r,l+1);}return sp_str_bin_like(s,r);
}
/* The ASCII same-length carry paths in succ_impl allocate l+2 bytes (room for
   a prepend) but return a string of length l, leaving the heap header's len
   field one too large. Callers that read sp_str_byte_len (e.g. concat) then
   copy a trailing NUL. This wrapper normalizes the header len to strlen; succ
   never produces an embedded NUL so this is always correct. */
/* succ_impl records the real length on every path now, so the old strlen
   normalisation here would UNDO it for a source holding a NUL. */
const char*sp_str_succ(const char*s){SP_GC_ROOT_STR(s);return sp_str_succ_impl(s);}
/* succ applied n times (n < 1: the string itself): the next member of an
   endless String range walked by step(n) */
const char*sp_str_succ_n(const char*s,sp_int n){SP_GC_ROOT_STR(s);for(sp_int i=0;i<n;i++)s=sp_str_succ_impl(s);return s;}
/* String#gsub(pat, rep) for literal (non-regex) patterns. Issue #827: the
   result must come from sp_str_alloc, not a raw malloc buffer, because the
   GC's sp_mark_string writes the marker byte at offset -1 and would corrupt
   malloc metadata otherwise. Issue #850: an empty pattern inserts the
   replacement between every character (and at both ends). */
/* Expand backslash sequences in a gsub/sub replacement against a fixed matched
   text `match` (mlen bytes). For a String pattern there are no capture groups,
   so \1-\9 expand to nothing; \\ -> \, \& and \0 -> the whole match; any other
   \c keeps both characters. Returns a malloc'd C string the caller frees.
   Returns NULL when the replacement has no backslash (caller uses rep as-is). */
static void sc_buf_reserve(char **buf, size_t *cap, size_t len, size_t add) {
  if (len >= SIZE_MAX || add > SIZE_MAX - 1 - len) sp_oom_die();
  size_t need = len + add + 1;
  if (need <= *cap) return;
  size_t nc = *cap ? *cap : 64;
  while (nc < need) nc = nc <= SIZE_MAX / 2 ? nc * 2 : need;
  char *p = (char *)realloc(*buf, nc);
  if (!p) sp_oom_die();
  *buf = p;
  *cap = nc;
}
static void sc_buf_append(char **buf, size_t *len, size_t *cap, const char *src, size_t n) {
  sc_buf_reserve(buf, cap, *len, n);
  if (n) memcpy(*buf + *len, src, n);
  *len += n;
}
static void sc_buf_push(char **buf, size_t *len, size_t *cap, char c) {
  sc_buf_reserve(buf, cap, *len, 1);
  (*buf)[(*len)++] = c;
}
/* A String pattern has no groups to name: \k<x> in the replacement of a match raises, as CRuby's does */
static void sp_str_rep_names_ck(const char *rep) {
  size_t rl = sp_str_byte_len(rep);
  for (size_t i = 0; i + 1 < rl; i++) {
    if (rep[i] != '\\' || rep[++i] != 'k' || i + 1 >= rl || rep[i + 1] != '<') continue;
    const char *name = rep + i + 2, *end = memchr(name, '>', rl - i - 2);
    if (!end) sp_raise_cls("RuntimeError", "invalid group name reference format");
    sp_raise_cls("IndexError", sp_sprintf("undefined group name reference: %.*s", (int)(end - name), name));
  }
}
/* The bytes an empty pattern steps over at s: a character, or a byte of a binary String */
static size_t sp_str_empty_step(const char *s, size_t left, int binary) {
  int n = binary ? 1 : sp_utf8_advance(s);
  return n < 1 ? 1 : (size_t)n > left ? left : (size_t)n;
}
static char *sp_str_rep_expand(const char *rep, const char *match, size_t mlen, size_t *olen) {
  size_t rl = sp_str_byte_len(rep);
  if (!rep || !memchr(rep, '\\', rl)) return NULL;
  sp_str_rep_names_ck(rep);
  char *out = NULL; size_t ol = 0, cap = 0;
  sc_buf_reserve(&out, &cap, rl, mlen);
  for (size_t i = 0; i < rl; i++) {
    if (rep[i] == '\\' && i + 1 < rl) {
      char d = rep[i + 1]; i++;
      if (d == '\\') sc_buf_push(&out, &ol, &cap, '\\');
      else if (d == '&' || d == '0') sc_buf_append(&out, &ol, &cap, match, mlen);
      else if (d >= '1' && d <= '9') { /* no capture groups: empty */ }
      else { sc_buf_push(&out, &ol, &cap, '\\'); sc_buf_push(&out, &ol, &cap, d); }
    }
    else {
      sc_buf_push(&out, &ol, &cap, rep[i]);
    }
  }
  out[ol] = 0;
  *olen = ol;
  return out;
}
/* Does rep name the text before (\`) or after (\') the match? Its expansion then differs from match to match. */
static int sp_str_rep_has_context(const char *rep) {
  size_t rl = sp_str_byte_len(rep);
  if (!memchr(rep, '\\', rl)) return 0;
  for (size_t i = 0; i + 1 < rl; i++)
    if (rep[i] == '\\' && (rep[++i] == '`' || rep[i] == '\'')) return 1;
  return 0;
}
/* sub (once) or gsub of a String pattern by such a rep: each match, at m of s, is expanded on its own */
static const char *sp_str_sub_context(const char *s, const char *pat, const char *rep, int once) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(pat); SP_GC_ROOT_STR(rep);
  size_t pl = sp_str_byte_len(pat), sl = sp_str_byte_len(s), rl = sp_str_byte_len(rep);
  size_t at = 0, m = 0, last = 0, ol = 0, cap = 0;
  char *out = NULL;
  int hit = 0, binary = sp_str_is_binary(s);
  while (m <= sl) {
    if (pl) {
      const char *f = sp_bytestr(s + m, sl - m, pat, pl);
      if (!f) break;
      m = (size_t)(f - s);
    }
    if (!hit) { sp_str_rep_names_ck(rep); sc_buf_reserve(&out, &cap, 0, sl + 1); }   /* (the check may raise: nothing is held yet) */
    hit = 1; last = m;
    sc_buf_append(&out, &ol, &cap, s + at, m - at);
    for (size_t i = 0; i < rl; i++) {
      if (rep[i] != '\\' || i + 1 >= rl) { sc_buf_push(&out, &ol, &cap, rep[i]); continue; }
      char d = rep[++i];
      if (d == '`') sc_buf_append(&out, &ol, &cap, s, m);
      else if (d == '\'') sc_buf_append(&out, &ol, &cap, s + m + pl, sl - m - pl);
      else if (d == '&' || d == '0') sc_buf_append(&out, &ol, &cap, pat, pl);
      else if (d == '\\') sc_buf_push(&out, &ol, &cap, '\\');
      else if (d < '1' || d > '9') { sc_buf_push(&out, &ol, &cap, '\\'); sc_buf_push(&out, &ol, &cap, d); }
    }
    at = m + pl;
    if (once) break;
    if (pl) m = at;
    else if (m >= sl) break;
    else m += sp_str_empty_step(s + m, sl - m, binary);
  }
  if (!hit) {
    if (sp_re_track_last) sp_re_clear_last_match();
    return sp_str_dup(s);
  }
  sc_buf_append(&out, &ol, &cap, s + at, sl - at);
  sp_re_sub_matched = 1;
  if (sp_re_track_last) sp_re_set_lit_match(s, (sp_int)last, (sp_int)(last + pl));
  char *r = sp_str_alloc(ol);
  memcpy(r, out, ol);
  sp_str_set_len(r, ol);
  free(out);
  return sp_str_bin_cat_like(s, rep, r);
}
const char *sp_str_gsub(const char *s, const char *pat, const char *rep) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(pat); SP_GC_ROOT_STR(rep);
  if (!s) sp_nil_recv("gsub");
  if (!rep) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  if (!pat) sp_re_nil_pattern();
  if (sp_str_rep_has_context(rep)) return sp_str_sub_context(s, pat, rep, 0);
  /* byte lengths and a byte-exact search throughout: strlen/strstr stop at an
     embedded NUL, so a subject or pattern holding one was cut short (the
     opportunistic NUL policy). */
  size_t pl = sp_str_byte_len(pat), sl = sp_str_byte_len(s);
  if (pl == 0) {
    size_t el = 0;
    char *rep_exp = sp_str_rep_expand(rep, pat, 0, &el);
    const char *rp = rep_exp ? rep_exp : rep;
    size_t rl = rep_exp ? el : sp_str_byte_len(rp);
    sp_re_sub_matched = 1;
    /* Empty pattern: insert rep between every codepoint + at start/end.
       Result size: (chars+1) * rl + sl. */
    if (sl >= SIZE_MAX - 1 || (rl > 0 && sl + 1 > (SIZE_MAX - sl - 1) / rl)) sp_oom_die();
    size_t cap = sl + (rl * (sl + 1)) + 1;
    char *out = (char *)malloc(cap);
    if (!out) sp_oom_die();
    size_t ol = 0;
    memcpy(out + ol, rp, rl); ol += rl;
    int binary = sp_str_is_binary(s);
    for (size_t i = 0; i < sl;) {
      size_t n = sp_str_empty_step(s + i, sl - i, binary);
      memcpy(out + ol, s + i, n); ol += n;
      memcpy(out + ol, rp, rl); ol += rl;
      i += n;
    }
    out[ol] = 0;
    if (sp_re_track_last) sp_re_set_lit_match(s, (sp_int)sl, (sp_int)sl);   /* `$~`: the last, empty, match at the end */
    char *r = sp_str_alloc(ol); memcpy(r, out, ol); sp_str_set_len(r, ol); free(out); if (rep_exp) free(rep_exp);
    return sp_str_bin_cat_like(s, rep, r);
  }
  /* Find first match before any scratch malloc or replacement expansion:
     zero matches return a fresh copy directly. */
  const char *se = s + sl;
  const char *f = sp_bytestr(s, sl, pat, pl);
  if (!f) {
    if (sp_re_track_last) sp_re_clear_last_match();
    return sp_str_dup(s);
  }
  sp_re_sub_matched = 1;
  size_t el = 0;
  char *rep_exp = sp_str_rep_expand(rep, pat, pl, &el);
  /* the expansion is malloc'd: it goes in a variable of its own, since `rep`
     is rooted as a String and the collector would read (and mark) the byte
     before a malloc'd block (#827) */
  const char *rp = rep_exp ? rep_exp : rep;
  size_t rl = rep_exp ? el : sp_str_byte_len(rp);
  if (rl == pl) {
    char *r = sp_str_alloc(sl);
    SP_GC_ROOT_STR(r);
    const char *p = s, *last = f;
    for (;;) {
      size_t pre = (size_t)(f - p);
      if (pre) memcpy(r + (size_t)(p - s), p, pre);
      memcpy(r + (size_t)(f - s), rp, rl);
      last = f;
      p = f + pl;
      if (p >= se) break;
      f = sp_bytestr(p, (size_t)(se - p), pat, pl);
      if (!f) {
        memcpy(r + (size_t)(p - s), p, (size_t)(se - p));
        break;
      }
    }
    if (sp_re_track_last) sp_re_set_lit_match(s, (sp_int)(last - s), (sp_int)(last - s + pl));
    if (rep_exp) free(rep_exp);
    return sp_str_bin_cat_like(s, rep, r);
  }
  char *out = NULL; size_t ol = 0, cap = 0;
  sc_buf_reserve(&out, &cap, 0, sl);
  const char *p = s, *last = f;
  for (;;) {
    sc_buf_append(&out, &ol, &cap, p, (size_t)(f - p));
    sc_buf_append(&out, &ol, &cap, rp, rl);
    last = f;
    p = f + pl;
    if (p >= se) break;
    f = sp_bytestr(p, (size_t)(se - p), pat, pl);
    if (!f) {
      sc_buf_append(&out, &ol, &cap, p, (size_t)(se - p));
      break;
    }
  }
  /* `$~` is the last match */
  if (sp_re_track_last) sp_re_set_lit_match(s, (sp_int)(last - s), (sp_int)(last - s + pl));
  out[ol] = 0;
  char *r = sp_str_alloc(ol);
  memcpy(r, out, ol);
  sp_str_set_len(r, ol);
  free(out);
  if (rep_exp) free(rep_exp);
  return sp_str_bin_cat_like(s, rep, r);
}

/* ---- grapheme clusters (String#grapheme_clusters, #each_grapheme_cluster) ----
   Extended grapheme clusters as UAX #29 draws them, with the Unicode tables
   of the CRuby the table generator ran on (lib/sp_grapheme_tab.h). A BINARY
   string's clusters are its bytes, and a byte that starts no UTF-8 character
   is a cluster of its own, as in CRuby. */
#include "sp_grapheme_tab.h"
enum {
  SP_GCB_OTHER, SP_GCB_CR, SP_GCB_LF, SP_GCB_CONTROL, SP_GCB_EXTEND, SP_GCB_ZWJ,
  SP_GCB_RI, SP_GCB_PREPEND, SP_GCB_SPACINGMARK, SP_GCB_L, SP_GCB_V, SP_GCB_T,
  SP_GCB_LV, SP_GCB_LVT
};
#define SP_GCB_KIND(p) ((p) & 0x0f)
#define SP_GCB_PICT(p) (((p) >> 4) & 1)
#define SP_GCB_INCB(p) (((p) >> 5) & 3)

/* The break properties of the character at byte at, and its width in *w. */
static unsigned sp_gcb_at(const char *s, size_t blen, size_t at, size_t *w) {
  unsigned char c = (unsigned char)s[at];
  if (c < 0x80) {
    *w = 1;
    if (c == '\r') return SP_GCB_CR;
    if (c == '\n') return SP_GCB_LF;
    if (c < 0x20 || c == 0x7f) return SP_GCB_CONTROL;
    return SP_GCB_OTHER;
  }
  size_t n = sp_utf8_unit_len(s + at, blen - at);
  *w = n;
  if (n == 1) return SP_GCB_CONTROL;
  uint32_t cp;
  sp_utf8_decode(s + at, &cp);
  size_t lo = 0, hi = SP_GRAPHEME_RUNS;
  while (hi - lo > 1) {
    size_t mid = (lo + hi) / 2;
    if ((sp_grapheme_runs[mid] >> 8) <= cp) lo = mid; else hi = mid;
  }
  return sp_grapheme_runs[lo] & 0xff;
}

/* The width in bytes of the grapheme cluster at byte at of s (blen bytes). */
size_t sp_str_gcluster_width(const char *s, size_t blen, size_t at) {
  if (at >= blen) return 0;
  if (sp_str_is_binary(s)) return 1;
  size_t w;
  unsigned p = sp_gcb_at(s, blen, at, &w);
  size_t end = at + w;
  int ri = SP_GCB_KIND(p) == SP_GCB_RI;          /* regional indicators in a row */
  int pict = SP_GCB_PICT(p);                     /* 1: a pictograph and Extend*, 2: then a ZWJ */
  int incb = SP_GCB_INCB(p) == 1;                /* 1: a consonant and Extend*, 2: a linker among them */
  while (end < blen) {
    size_t w2;
    unsigned q = sp_gcb_at(s, blen, end, &w2);
    unsigned a = SP_GCB_KIND(p), b = SP_GCB_KIND(q);
    int join;
    if (a == SP_GCB_CR && b == SP_GCB_LF) join = 1;
    else if (a == SP_GCB_CR || a == SP_GCB_LF || a == SP_GCB_CONTROL) join = 0;
    else if (b == SP_GCB_CR || b == SP_GCB_LF || b == SP_GCB_CONTROL) join = 0;
    else if (a == SP_GCB_L && (b == SP_GCB_L || b == SP_GCB_V || b == SP_GCB_LV || b == SP_GCB_LVT)) join = 1;
    else if ((a == SP_GCB_LV || a == SP_GCB_V) && (b == SP_GCB_V || b == SP_GCB_T)) join = 1;
    else if ((a == SP_GCB_LVT || a == SP_GCB_T) && b == SP_GCB_T) join = 1;
    else if (b == SP_GCB_EXTEND || b == SP_GCB_ZWJ || b == SP_GCB_SPACINGMARK) join = 1;
    else if (a == SP_GCB_PREPEND) join = 1;
    else if (incb == 2 && SP_GCB_INCB(q) == 1) join = 1;
    else if (pict == 2 && SP_GCB_PICT(q)) join = 1;
    else if (a == SP_GCB_RI && b == SP_GCB_RI && (ri & 1)) join = 1;
    else join = 0;
    if (!join) break;
    ri = b == SP_GCB_RI ? ri + 1 : 0;
    if (SP_GCB_PICT(q)) pict = 1;
    else if (pict == 1 && b == SP_GCB_EXTEND) pict = 1;
    else if (pict == 1 && b == SP_GCB_ZWJ) pict = 2;
    else pict = 0;
    unsigned ic = SP_GCB_INCB(q);
    if (ic == 1) incb = 1;
    else if (incb && ic == 2) incb = 2;
    else if (incb && ic == 3) ;
    else incb = 0;
    p = q;
    end += w2;
  }
  return end - at;
}

/* Where the walk over s's clusters ends: at a character cut off at the end of s ("a\xE3"), which CRuby takes for no
   cluster, else at its last byte. A byte no character can start with, or continue here, is one of its own. */
size_t sp_str_gcluster_end(const char *s, size_t blen) {
  if (sp_str_is_binary(s)) return blen;
  for (size_t k = 1; k <= 3 && k <= blen; k++) {
    const unsigned char *p = (const unsigned char *)s + blen - k;
    if ((*p & 0xC0) == 0x80) continue;
    size_t need = *p >= 0xC2 && *p <= 0xDF ? 2 : *p >= 0xE0 && *p <= 0xEF ? 3 : *p >= 0xF0 && *p <= 0xF4 ? 4 : 0;
    if (need <= k) return blen;
    if (k > 1 && ((*p == 0xE0 && p[1] < 0xA0) || (*p == 0xED && p[1] >= 0xA0) ||
                  (*p == 0xF0 && p[1] < 0x90) || (*p == 0xF4 && p[1] >= 0x90))) return blen;
    return blen - k;
  }
  return blen;
}

/* each_grapheme_cluster's step: the cluster at byte *at of s, *at moved past it. */
const char *sp_str_gcluster_step(const char *s, size_t blen, size_t *at) {
  SP_GC_ROOT_STR(s);
  size_t off = *at, n = sp_str_gcluster_width(s, blen, off);
  if (n <= 1 || sp_str_is_binary(s)) return sp_str_char_step(s, blen, at);
  *at = off + n;
  char *r = sp_str_alloc_raw(n + 1);
  memcpy(r, s + off, n); r[n] = 0;
  sp_str_set_len(r, n);
  int a7 = 1;
  for (size_t i = 0; i < n; i++) if ((unsigned char)r[i] >= 0x80) { a7 = 0; break; }
  if (a7) sp_str_mark_ascii7(r);
  return r;
}

sp_StrArray *sp_str_gclusters(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("grapheme_clusters");
  if (sp_str_is_binary(s)) return sp_str_chars(s);
  size_t bl = sp_str_gcluster_end(s, sp_str_byte_len(s));
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  for (size_t at = 0; at < bl; ) {
    size_t n = sp_str_gcluster_width(s, bl, at);
    sp_String *g = sp_String_new_inline_len(s + at, (int64_t)n);
    sp_StrArray_push_e(a, g);
    at += n;
  }
  return a;
}
