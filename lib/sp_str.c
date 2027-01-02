/* sp_str.c -- cold String transforms (see sp_str.h).
 *
 * Leaf `const char*` operations moved out of spinel_rt.h so they compile
 * once into libspinel_rt.a instead of into every generated TU. They reach
 * the GC string heap via sp_alloc.h and the typed arrays via sp_array.h;
 * sp_str_crypt is in lib/sp_str_crypt.c; sp_sprintf / sp_raise_* resolve
 * at the final link against the generated TU.
 *
 * The cold half (case mapping, strip / chomp / chop / succ, delete_prefix /
 * delete_suffix, sub / gsub, inspect / dump / undump and the Symbol name
 * helpers) is in lib/sp_str_cold.c. A unit's inlining budget is a share of
 * its size (--param inline-unit-growth), and with those bodies here gcc ran
 * out of it before the concat, plus and allocation helpers: sp_str_is_binary,
 * sp_str_alloc and sp_str_byte_len stopped inlining into them. */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <stdint.h>
#include "sp_str.h"
/* sp_re.h: what gsub / sub / scan with a String pattern leave in `$~`, when
   the program reads it (sp_re_track_last) */
extern int sp_re_track_last;
void sp_re_clear_last_match(void);
void sp_re_set_lit_match(const char *str, sp_int beg, sp_int end);


/* Single-char substring cache (sub_range fast path); per-process, only
   used by the sub_range helpers that live in this file. */
/* -DSP_STR_CHAR_CACHE=0 (small-RAM targets): no tables (16.8 KB of .bss on
   a 32-bit part); a one-character String is allocated like any other. */
#ifndef SP_STR_CHAR_CACHE
#define SP_STR_CHAR_CACHE 1
#endif
#if SP_STR_CHAR_CACHE
static char sp_char_cache[256][3];
#endif
/* The same table for a BINARY receiver, where the slice has to keep the tag.
   The tag lives in an sp_str_hdr, and the 0xff entries above have none -- so
   these entries carry one, under the 0xfb marker (static storage WITH a
   header). The header also gives a real length, so byte 0 is representable
   here where strlen makes it the empty string above. Built once; never
   allocated, never swept, never mutated in place (0xfb is not in the
   heap-string group any of those paths test for). */
typedef struct { sp_str_hdr h; char m; char d[2]; } sp_hdr_char_ent;
/* [0] plain (whatever the default encoding is -- spinel names one), [1] BINARY.
   Two tables rather than one because the tag is the only thing that differs and
   it has to be in the header the entry carries. */
#if !SP_STR_CHAR_CACHE
static const char *sp_hdr_char(unsigned char c, int binary) {
  char *r = sp_str_alloc_raw(2);
  r[0] = (char)c; r[1] = 0; sp_str_set_len(r, 1);
  if (binary) sp_str_mark_binary(r);
  if (c < 0x80) sp_str_mark_ascii7(r);
  return r;
}
#else
static sp_hdr_char_ent sp_hdr_char_cache[2][256];
/* Both tables are filled before main, while there is one thread: filled on
   first use, a thread could see the flag another had set before the bytes
   it wrote, and two threads wrote the same table at once. (Filled here
   rather than initialized, which would put them in every binary's data.) */
SP_CONSTRUCTOR static void sp_char_cache_fill(void) {
  for (int i = 0; i < 256; i++) { sp_char_cache[i][0] = (char)SP_STR_MARKER_STATIC; sp_char_cache[i][1] = (char)i; sp_char_cache[i][2] = 0; }
  for (int k = 0; k < 2; k++)
    for (int i = 0; i < 256; i++) {
      sp_hdr_char_cache[k][i].h.next = NULL;
      sp_hdr_char_cache[k][i].h.size = (k ? SP_STR_SIZE_BINARY : 0u) | (i < 0x80 ? SP_STR_SIZE_ASCII7 : 0u);
      sp_hdr_char_cache[k][i].h.len = 1;
      sp_hdr_char_cache[k][i].h.hash = 0;
      sp_hdr_char_cache[k][i].m = (char)SP_STR_MARKER_STATIC_HDR;
      sp_hdr_char_cache[k][i].d[0] = (char)i;
      sp_hdr_char_cache[k][i].d[1] = 0;
    }
}
static const char *sp_hdr_char(unsigned char c, int binary) {
  return sp_hdr_char_cache[binary ? 1 : 0][c].d;
}
#endif
/* Pre-scan header snapshot for lazy ASCII7 / lcache commits under SP_THREADS.
   On weak memory models (ARM64), an acquire fence after the payload scan
   orders all byte loads before the post-scan CAS or epoch validation. */
typedef struct {
  unsigned char mk;
  int ext_w;
  uint32_t hdr_sz;
  uint32_t hdr_tag;
  uintptr_t mut_ep;
} sp_str_scan_snap;

static inline sp_str_scan_snap sp_str_scan_begin(const char *s) {
  sp_str_scan_snap sn = { 0, 0, 0, 0, 0 };
  if (!s) return sn;
  sn.mk = sp_str_marker_load(s);
#ifdef SP_THREADS
  if (sn.mk == SP_STR_MARKER_PAYLOAD) {
    const sp_str_hdr *hd = ((const sp_str_hdr *)(s - 1)) - 1;
    uint32_t sz = sp_str_hdr_size_load_acq(hd);
    sn.hdr_sz = sz;
    sn.ext_w = (sz & SP_STR_SIZE_EXT_WRITABLE) != 0;
    sn.hdr_tag = sz & (SP_STR_SIZE_BINARY | SP_STR_SIZE_GEN_MASK);
  } else if (sn.mk == SP_STR_MARKER_HEAP) {
    const sp_str_hdr *hd = ((const sp_str_hdr *)(s - 1)) - 1;
    sn.mut_ep = SP_ATOMIC_LOAD(&sp_str_fe_mut_epoch, __ATOMIC_ACQUIRE);
    sn.hdr_tag = sp_str_hdr_size_load_acq(hd) & SP_STR_SIZE_BINARY;
  }
#endif
  return sn;
}

static inline void sp_str_scan_commit_ascii7(const char *s, const sp_str_scan_snap *sn, size_t scanned_bl) {
  if (!s || !sp_str_has_hdr(s) || sp_str_valid_nonascii(s)) return;
#ifdef SP_THREADS
  if (sn->mk == SP_STR_MARKER_PAYLOAD) {
    if (sn->ext_w) return;
    SP_ATOMIC_FENCE(__ATOMIC_ACQUIRE);
    if (sp_str_marker_load(s) != SP_STR_MARKER_PAYLOAD) return;
    sp_str_hdr *hd = ((sp_str_hdr *)(s - 1)) - 1;
    size_t cur_len = SP_ATOMIC_LOAD(&hd->len, __ATOMIC_RELAXED);
    if (cur_len == SP_STR_LEN_UNSET || cur_len != scanned_bl) return;
    uint32_t expected = sn->hdr_sz;
    if (expected & (SP_STR_SIZE_ASCII7 | SP_STR_SIZE_EXT_WRITABLE)) return;
    SP_ATOMIC_CAS(&hd->size, &expected, expected | SP_STR_SIZE_ASCII7, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
    return;
  }
  /* 0xfe's mutation epoch lives outside hd->size, so no single-word CAS can
     atomically validate it; rely on allocation-time stamping and TLS lcache.
     0xf9 is a retired view. */
  if (sn->mk == SP_STR_MARKER_HEAP || sn->mk == SP_STR_MARKER_RETIRED) return;
  sp_str_mark_ascii7(s);
#else
  (void)sn;
  (void)scanned_bl;
  sp_str_mark_ascii7(s);
#endif
}

/* Check whether s[0..bl) is all 7-bit ASCII, hitting the O(1) header bit
   first and caching the proof on writable heap strings. */
static inline int sp_str_check_ascii(const char *s, size_t bl) {
  if (sp_str_is_ascii7(s)) return 1;
  if (sp_str_valid_nonascii(s)) return 0;
  sp_str_scan_snap sn = sp_str_scan_begin(s);
  if (!sp_bytes_all_ascii(s, bl)) return 0;
  sp_str_scan_commit_ascii7(s, &sn, bl);
  return 1;
}
/* Integer#chr: a 1-byte string, no allocation. spinel does not let a program
   name an encoding, so nothing but pack and String#b asks for BYTES -- and a
   chr result is not one of those. It stays on the plain table, which is what
   it has always reported; CRuby would say US-ASCII (or ASCII-8BIT above 0x7F),
   a divergence spinel already accepts for want of a third encoding. */
const char *sp_plain_char(unsigned char c) { return sp_hdr_char(c, 0); }
const char *sp_bin_char(unsigned char c) { return sp_hdr_char(c, 1); }

/* Byte-oriented substring search (NUL-transparent). spinel Strings can carry
   embedded NULs (pack, socket reads), so the search family must use the header
   byte length rather than strstr's C-string scan, which stops at the first NUL
   and diverges from CRuby's byte-based #include?/#index (issue #1778). Returns
   a pointer into `hay`, or NULL. An empty needle matches at the start. */
/* Multi-byte forward search, kept out-of-line so sp_bytestr stays small enough
   to inline into callers like sp_str_split_into without spilling callee-saved
   registers on the 1-byte path. */
static SP_NOINLINE const char *sp_bytestr_multi(const char *hay, size_t hn, const char *need, size_t nn) {
  unsigned char first = (unsigned char)need[0];
  char last = need[nn - 1];
  const char *p = hay, *limit = hay + (hn - nn + 1);
  while (p < limit) {
    if ((unsigned char)*p != first) {
      if (++p == limit) return NULL;
      p = memchr(p, first, (size_t)(limit - p));
      if (!p) return NULL;
    }
    if (p[nn - 1] == last && (nn == 2 || memcmp(p + 1, need + 1, nn - 2) == 0))
      return p;
    p++;
  }
  return NULL;
}

const char *sp_bytestr(const char *hay, size_t hn, const char *need, size_t nn) {
  if (nn == 0) return hay;
  if (nn > hn) return NULL;
  if (nn == 1) {
    unsigned char first = (unsigned char)need[0];
    size_t head = hn < 16 ? hn : 16;
    for (size_t i = 0; i < head; i++)
      if ((unsigned char)hay[i] == first) return hay + i;
    return hn > 16 ? memchr(hay + 16, first, hn - 16) : NULL;
  }
  return sp_bytestr_multi(hay, hn, need, nn);
}

/* Rightmost byte match of a single byte (8-byte SWAR backward scan). */
static const char *sp_rmemchr(const char *hay, size_t hn, unsigned char c) {
  const char *p = hay + hn;
  uint64_t mask = (uint64_t)c * 0x0101010101010101ULL;
  while ((size_t)(p - hay) >= 8) {
    p -= 8;
    uint64_t w;
    memcpy(&w, p, sizeof(w));
    uint64_t x = w ^ mask;
    if ((x - 0x0101010101010101ULL) & ~x & 0x8080808080808080ULL) {
      for (size_t j = 8; j > 0; j--)
        if ((unsigned char)p[j - 1] == c) return p + j - 1;
    }
  }
  while (p > hay) {
    p--;
    if ((unsigned char)*p == c) return p;
  }
  return NULL;
}

/* Rightmost byte match. An empty needle matches at the end. */
static const char *sp_rbytestr(const char *hay, size_t hn, const char *need, size_t nn) {
  if (nn == 0) return hay + hn;
  if (nn > hn) return NULL;
  unsigned char first = (unsigned char)need[0];
  if (nn == 1) return sp_rmemchr(hay, hn, first);
  unsigned char last = (unsigned char)need[nn - 1];
  size_t rem = hn - nn + 1;
  if (rem >= 8) {
    const uint64_t ones = 0x0101010101010101ULL, high = 0x8080808080808080ULL;
    uint64_t mfirst = (uint64_t)first * ones;
    uint64_t mlast = (uint64_t)last * ones;
    do {
      rem -= 8;
      const char *p = hay + rem;
      uint64_t w0, w1;
      memcpy(&w0, p, sizeof(w0));
      memcpy(&w1, p + nn - 1, sizeof(w1));
      uint64_t x0 = w0 ^ mfirst, x1 = w1 ^ mlast;
      if (((x0 - ones) & ~x0 & high) & ((x1 - ones) & ~x1 & high)) {
        for (size_t j = 8; j > 0; j--) {
          const char *q = p + j - 1;
          if ((unsigned char)q[0] == first && (unsigned char)q[nn - 1] == last &&
              (nn == 2 || memcmp(q + 1, need + 1, nn - 2) == 0))
            return q;
        }
      }
    } while (rem >= 8);
  }
  for (size_t i = rem; i > 0; i--) {
    const char *p = hay + i - 1;
    if ((unsigned char)p[0] == first && (unsigned char)p[nn - 1] == last &&
        (nn == 2 || memcmp(p + 1, need + 1, nn - 2) == 0))
      return p;
  }
  return NULL;
}
int sp_utf8_set_has(const uint32_t*cps,size_t n,uint32_t cp){for(size_t i=0;i<n;i++)if(cps[i]==cp)return 1;return 0;}
/* Case-insensitive byte comparison over the REAL lengths: stopping at the
   first NUL made two strings differing only after one compare equal (#3471).
   Eight bytes at a time while their folded words agree, the bytes of the
   first word that differs one by one for the order. */
sp_int sp_str_casecmp(const char*a,const char*b){if(!a)sp_nil_recv("casecmp");if(!b)return 1;
  size_t la=sp_str_byte_len(a),lb=sp_str_byte_len(b),n=la<lb?la:lb,i=0;
  for(;i+8<=n;i+=8){uint64_t wa,wb;memcpy(&wa,a+i,8);memcpy(&wb,b+i,8);if(wa!=wb&&sp_ascii_fold8(wa)!=sp_ascii_fold8(wb))break;}
  for(;i<n;i++){int ca=tolower((unsigned char)a[i]),cb=tolower((unsigned char)b[i]);if(ca!=cb)return ca<cb?-1:1;}
  return la==lb?0:(la<lb?-1:1);}
/* Extract the n-th field (0-based) from s split by sep, without
   allocating a full StrArray.  Returns a newly allocated string.
   If the field doesn't exist, returns "". */
const char*sp_str_field(const char*s,const char*sep,sp_int n){SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(sep);
  size_t sl=strlen(sep);sp_int cur=0;const char*p=s;
  if(sl==0)return sp_str_empty;
  while(cur<n){const char*f=strstr(p,sep);if(!f)return sp_str_empty;p=f+sl;cur++;}
  const char*end=strstr(p,sep);size_t len=end?((size_t)(end-p)):strlen(p);
  char*r=sp_str_alloc_raw(len+1);memcpy(r,p,len);r[len]=0;sp_str_set_len(r,len);return r;}
/* Count fields in s split by sep (without allocating). */
sp_int sp_str_field_count(const char*s,const char*sep){
  if(*s==0)return 0;
  size_t sl=strlen(sep);if(sl==0)return(sp_int)strlen(s);
  sp_int c=1;const char*p=s;while((p=strstr(p,sep))!=NULL){c++;p+=sl;}return c;}
/* The BINARY tag survives every operation that cannot change what the bytes
   are: a concatenation, a join, a repeat, a slice. CRuby's rule is that an
   ASCII-only operand adopts the other operand's encoding, so a result with any
   binary input is binary -- "hdr" + digest is ASCII-8BIT there, and a slice of
   a binary string is binary because a slice of bytes is bytes.

   Two operands that BOTH carry bytes >= 0x80 in different encodings cannot
   be joined: that raises Encoding::CompatibilityError, as CRuby's
   rb_enc_check does (sp_str_enc_incompatible), so appending a socket's
   non-ASCII bytes to a UTF-8 String with non-ASCII text is the error it is
   under CRuby rather than a binary result.

   Only freshly allocated results are marked. The shared empty string and other
   static returns are never touched: marking one would tag it for every other
   holder of the same pointer. */
static inline char *sp_str_bin_from(char *r, const char *a) {
  if (a && sp_str_is_binary(a)) sp_str_mark_binary(r);
  else if (sp_str_ascii_name(a)) sp_str_apply_encoding(r, SP_STR_US_ASCII);
  return r;
}

static const char *sp_str_empty_slice(const char *s) {
  if (sp_str_is_binary(s)) return sp_str_empty_binary();
  return sp_str_ascii_name(s) ? sp_str_substr(s, 0, 0) : sp_str_empty;
}

/* The error two Strings with high bytes in different encodings raise when
   joined; `recv_bin` is the encoding of the left (receiver) side. */
void sp_str_enc_incompatible(int recv_bin) {
  sp_raise_cls("Encoding::CompatibilityError", recv_bin
    ? "incompatible character encodings: BINARY (ASCII-8BIT) and UTF-8"
    : "incompatible character encodings: UTF-8 and BINARY (ASCII-8BIT)");
}
void sp_str_enc_mismatch(int left, int right) {
  static const char *const names[] = {"UTF-8", "BINARY (ASCII-8BIT)", "US-ASCII"};
  sp_raise_cls("Encoding::CompatibilityError",
               sp_sprintf("incompatible character encodings: %s and %s", names[left], names[right]));
}
/* One step of the encoding rule over an interpolation. `state` is the
   encoding so far, -1 while only
   US-ASCII parts (an Integer's to_s, nothing yet) have gone in, 0 UTF-8, 1
   binary, 2 explicit US-ASCII; `acc` holds the `acc_len` bytes already joined. A part in the same
   encoding, or an ASCII-only one, keeps it; one whose high bytes meet an
   ASCII-only run so far takes the run over. High bytes in two different
   encodings are incompatible, but UTF-8 beside US-ASCII is UTF-8 (a String
   method may have dropped a US-ASCII name). */
int sp_str_enc_step(int state, const char *acc, size_t acc_len, const char *part, size_t part_len, int mode) {
  if (state < 0) return part_len ? mode : -1;
  if (mode == state || part_len == 0) return state;
  for (size_t i = 0; i < part_len; i++)
    if ((unsigned char)part[i] >= 0x80) {
      for (size_t j = 0; j < acc_len; j++)
        if ((unsigned char)acc[j] >= 0x80) {
          if (state != SP_STR_BINARY && mode != SP_STR_BINARY) return SP_STR_UTF8;
          sp_str_enc_mismatch(state, mode);
        }
      return mode;
    }
  return state;
}
/* The encoding of a + b, as CRuby's compatibility rule picks it: the
   operands' shared encoding, else the one an ASCII-only operand gives way
   to -- `String.new + "\u00e9"` is UTF-8 -- else neither gives way and the
   two cannot be joined (see above). UTF-8 beside US-ASCII, both with high
   bytes, is UTF-8, as sp_str_enc_step has it. */
static int sp_str_cat_mode(const char *a, const char *b) {
  int am = sp_str_encoding_mode_of(a);
  if (sp_str_is_ascii7(b)) return am;
  int bm = sp_str_encoding_mode_of(b);
  if (SP_LIKELY(am == bm)) return am;
  if (sp_str_ascii_only(b)) return am;
  if (sp_str_ascii_only(a)) return bm;
  if (am == SP_STR_BINARY || bm == SP_STR_BINARY) sp_str_enc_mismatch(am, bm);
  return SP_STR_UTF8;
}
/* ...put on the fresh r, which holds their bytes */
static inline void sp_str_cat_mark(char *r, int mode) {
  if (SP_UNLIKELY(mode != SP_STR_UTF8)) {
    if (mode == SP_STR_BINARY) sp_str_mark_binary(r);
    else sp_str_apply_encoding(r, mode);
  }
}
/* The result r of a substitution of rep into s: binary as s + rep is, since
   CRuby gives a substitution the encoding its receiver and replacement
   share (sp_re_gsub, sp_str_gsub and their kin). Where both hold high bytes
   in different encodings it answers binary: CRuby judges that case by the
   bytes of s the substitution kept, not by the whole of s, so
   `"é".sub("é", "\xff".b)` is a binary "\xFF" there. */
char *sp_str_bin_cat_like(const char *s, const char *rep, char *r) {
  int sb = sp_str_is_binary(s), rb = sp_str_is_binary(rep);
  if (sb == rb ? sb : sp_str_ascii_only(rep) ? sb : sp_str_ascii_only(s) ? rb : 1)
    sp_str_mark_binary(r);
  else if (sp_str_ascii_name(s) && (sp_str_ascii_name(rep) || sp_str_ascii_only(rep)))
    sp_str_apply_encoding(r, SP_STR_US_ASCII);
  return r;
}
/* The same rule folded over a run of parts: `bin` is the encoding of the
   `pl` bytes of r already joined, s the next part. The prefix is scanned only
   when the two encodings differ. */
static int sp_str_bin_fold(const char *r, size_t pl, int bin, const char *s) {
  int sb = sp_str_is_binary(s);
  if (sb == bin || sp_str_ascii_only(s)) return bin;
  for (size_t i = 0; i < pl; i++) if ((unsigned char)r[i] >= 0x80) sp_str_enc_incompatible(bin);
  return sb;
}
static void sp_str_join_marks(char *r, const char *a, size_t la, const char *b, size_t lb) {
  int range = sp_str_join_start(a, !la || sp_str_is_ascii7(a));
  range = sp_str_join_next(range, a, b, !lb || sp_str_is_ascii7(b), 0);
  if (range == SP_JOIN_ASCII) sp_str_mark_ascii7(r);
  else if (range == SP_JOIN_VALID) sp_str_born_owner(r)->valid_nonascii = 1;
}
static inline const char *sp_str_concat_bytes(const char *a, size_t la, const char *b, size_t lb) {
  char *r = sp_str_alloc(la + lb);
  memcpy(r, a, la); memcpy(r + la, b, lb);
  sp_str_cat_mark(r, sp_str_cat_mode(a, b));
  sp_str_join_marks(r, a, la, b, lb);
  return r;
}
const char *sp_str_concat(const char *a, const char *b) {
  SP_GC_ROOT_STR(a); SP_GC_ROOT_STR(b);
  if (!a) a = sp_str_empty;
  if (!b) b = sp_str_empty;
  size_t la = sp_str_byte_len(a), lb = sp_str_byte_len(b);
  return sp_str_concat_bytes(a, la, b, lb);
}
/* String#prepend's text: a + b, where b is the receiver. An incompatible
   pair raises with the receiver's encoding first, as CRuby's message is. */
const char *sp_str_prepend_concat(const char *a, const char *b) {
  SP_GC_ROOT_STR(a); SP_GC_ROOT_STR(b);
  if (!a) a = sp_str_empty;
  if (!b) b = sp_str_empty;
  int mode = sp_str_cat_mode(b, a);
  size_t la = sp_str_byte_len(a), lb = sp_str_byte_len(b);
  char *r = sp_str_alloc(la + lb);
  memcpy(r, a, la); memcpy(r + la, b, lb);
  sp_str_cat_mark(r, mode);
  sp_str_join_marks(r, a, la, b, lb);
  return r;
}
/* Issue #760: NULL src to memcpy is UB. Treat NULL as empty string. */
const char*sp_str_concat3(const char*a,const char*b,const char*c){SP_GC_ROOT_STR(a);SP_GC_ROOT_STR(b);SP_GC_ROOT_STR(c);if(!a)a=sp_str_empty;if(!b)b=sp_str_empty;if(!c)c=sp_str_empty;size_t la=sp_str_byte_len(a),lb=sp_str_byte_len(b),lc=sp_str_byte_len(c);char*r=sp_str_alloc(la+lb+lc);memcpy(r,a,la);memcpy(r+la,b,lb);memcpy(r+la+lb,c,lc);{int rb=sp_str_is_binary(a);rb=sp_str_bin_fold(r,la,rb,b);rb=sp_str_bin_fold(r,la+lb,rb,c);if(rb)sp_str_mark_binary(r);}if((la==0||sp_str_is_ascii7(a))&&(lb==0||sp_str_is_ascii7(b))&&(lc==0||sp_str_is_ascii7(c)))sp_str_mark_ascii7(r);return r;}
const char*sp_str_concat4(const char*a,const char*b,const char*c,const char*d){SP_GC_ROOT_STR(a);SP_GC_ROOT_STR(b);SP_GC_ROOT_STR(c);SP_GC_ROOT_STR(d);if(!a)a=sp_str_empty;if(!b)b=sp_str_empty;if(!c)c=sp_str_empty;if(!d)d=sp_str_empty;size_t la=sp_str_byte_len(a),lb=sp_str_byte_len(b),lc=sp_str_byte_len(c),ld=sp_str_byte_len(d);char*r=sp_str_alloc(la+lb+lc+ld);memcpy(r,a,la);memcpy(r+la,b,lb);memcpy(r+la+lb,c,lc);memcpy(r+la+lb+lc,d,ld);{int rb=sp_str_is_binary(a);rb=sp_str_bin_fold(r,la,rb,b);rb=sp_str_bin_fold(r,la+lb,rb,c);rb=sp_str_bin_fold(r,la+lb+lc,rb,d);if(rb)sp_str_mark_binary(r);}if((la==0||sp_str_is_ascii7(a))&&(lb==0||sp_str_is_ascii7(b))&&(lc==0||sp_str_is_ascii7(c))&&(ld==0||sp_str_is_ascii7(d)))sp_str_mark_ascii7(r);return r;}
/* Concatenate N strings into a single GC-managed buffer. */
/* Issue #760: NULL entries treated as empty strings. */
const char*sp_str_concat_arr(const char *const *parts,int n){size_t total=0;for(int i=0;i<n;i++)total+=sp_str_byte_len(parts[i]?parts[i]:sp_str_empty);char*r=sp_str_alloc(total);char*p=r;int rb=-1,all_a7=1;for(int i=0;i<n;i++){const char*s=parts[i]?parts[i]:sp_str_empty;size_t sl=sp_str_byte_len(s);rb=rb<0?sp_str_is_binary(s):sp_str_bin_fold(r,(size_t)(p-r),rb,s);if(sl>0&&!sp_str_is_ascii7(s))all_a7=0;memcpy(p,s,sl);p+=sl;}if(rb>0)sp_str_mark_binary(r);if(all_a7)sp_str_mark_ascii7(r);return r;}
/* The unresolved-call gate's raise. Deliberately NOT declared noreturn
   (spinel_rt.h): gate arms sit inside hot dispatch functions and a noreturn
   call restructures their CFG; as a plain value-returning extern call the
   arm keeps the sp_box_nil() shape it replaced. sp_raise_cls longjmps, so
   the return never executes. */
sp_RbVal sp_raise_nomethod(const char *msg) {SP_GC_ROOT_STR(msg);
  sp_raise_cls("NoMethodError", msg);
  return sp_box_nil();
}
/* The raise of a call CRuby answers that no route of the compiler took (see
   spinel_rt.h). */
sp_RbVal sp_raise_unrouted(const char *cls, const char *msg) {
  sp_raise_cls(cls, msg);
  return sp_box_nil();
}
/* NoMethodError for a String method reaching a nil (NULL) receiver,
   matching CRuby's "undefined method 'upcase' for nil" message shape. */
void sp_nil_recv(const char*meth){SP_GC_ROOT_STR(meth);
  size_t cap=strlen(meth)+32;
  char*msg=sp_str_alloc_raw(cap);
  snprintf(msg,cap,"undefined method '%s' for nil",meth);
  SP_GC_ROOT_STR(msg);
  /* (NoMethodError#receiver is nil and #args an empty list; the list is
     made before the staging, which an allocation that raises would leave) */
  sp_PolyArray *args=sp_PolyArray_new();
  SP_GC_ROOT(args);
  sp_exc_stage_recv(sp_box_nil());
  sp_exc_stage_key(sp_box_poly_array(args));
  sp_raise_cls("NoMethodError",msg);
}
sp_int sp_str_length_m(const char*s){if(!s)sp_nil_recv("length");return sp_str_length(s);}
sp_int sp_str_bytesize_m(const char*s){if(!s)sp_nil_recv("bytesize");return (sp_int)sp_str_byte_len(s);}
/* A NUL is a byte, not a terminator: "\0abc" is four bytes long and not
   empty, and a binary string starting with one is ordinary. The first-byte
   test still decides every non-empty string in one load; only a leading NUL
   pays for the header read that knows the real length. */
sp_bool sp_str_empty_p(const char*s){if(!s)sp_nil_recv("empty?");return *s==0&&sp_str_byte_len(s)==0;}
const char*sp_str_plus(const char*a,const char*b){SP_GC_ROOT_STR(a);SP_GC_ROOT_STR(b);
  if(!a)sp_nil_recv("+");
  if(!b)sp_raise_cls("TypeError","no implicit conversion of nil into String");
  return sp_str_concat(a,b);
}
/* The compiler supplies a marked literal and its byte length. */
const char *sp_str_plus_lit(const char *a, const char *lit, size_t ll) {
  if (!a) sp_nil_recv("+");
  SP_GC_ROOT_STR(a);
  return sp_str_concat_bytes(a, sp_str_byte_len(a), lit, ll);
}
/* FrozenError naming the receiver, matching CRuby's
   "can't modify frozen String: \"abc\"" message shape. */
void sp_exc_stage_recv(sp_RbVal v);   /* generated TU: stages FrozenError#receiver */
void sp_raise_locked_str(void) {
  sp_raise_cls("RuntimeError", "can't modify string; temporarily locked");
}
void sp_raise_frozen_str(const char*s){if(sp_str_is_locked(s))sp_raise_locked_str();SP_GC_ROOT_STR(s);
  /* an instance of a program's String subclass is named by its class, as CRuby's message names it (sp_frozen_what) */
  sp_String*own=sp_str_fd_owner(s);SP_GC_ROOT(own);
  const char*what=own?sp_frozen_what(sp_box_obj(own,SP_BUILTIN_STRBUF),&("\xff" "can't modify frozen String")[1]):&("\xff" "can't modify frozen String")[1];SP_GC_ROOT_STR(what);
  const char*ins=sp_str_inspect(s);SP_GC_ROOT_STR(ins);const char*msg=sp_str_concat3(what,&("\xff" ": ")[1],ins);SP_GC_ROOT_STR(msg);sp_exc_stage_recv(sp_box_str_new(s));sp_raise_cls("FrozenError",msg);}
/* Unicode case mapping, CRuby's (#11345): the tables are generated from CRuby
   by tools/gen_unicase_map.rb. A one-codepoint mapping is a range lookup, a
   run of codepoints that map by one delta (every one of them, or every other
   one); a mapping to more codepoints ("ß".upcase is "SS") is a special.
   Static const data only these functions read, so a program that maps no
   case links none of it (--gc-sections / -dead_strip). */
typedef struct { uint32_t lo, hi; int32_t d; uint8_t step; } sp_uc_range;
typedef struct { uint32_t cp; uint32_t to[3]; } sp_uc_special;
#include "sp_unicase_map.inc"
/* cp's mapping by table t into *out: 1 when the table maps cp (perhaps to
   itself, a titlecase that is the letter), 0 when it does not */
static int sp_uc_range_find(const sp_uc_range *t, int n, uint32_t cp, uint32_t *out) {
  int lo = 0, hi = n - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (t[mid].hi < cp) lo = mid + 1;
    else if (t[mid].lo > cp) hi = mid - 1;
    else if (t[mid].step == 1 || ((cp - t[mid].lo) & 1) == 0) { *out = (uint32_t)((int64_t)cp + t[mid].d); return 1; }
    else return 0;
  }
  return 0;
}
static uint32_t sp_uc_range_map(const sp_uc_range *t, int n, uint32_t cp) {
  uint32_t m;
  return sp_uc_range_find(t, n, cp, &m) ? m : cp;
}
static const sp_uc_special *sp_uc_special_find(const sp_uc_special *t, int n, uint32_t cp) {
  int lo = 0, hi = n - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (t[mid].cp < cp) lo = mid + 1;
    else if (t[mid].cp > cp) hi = mid - 1;
    else return &t[mid];
  }
  return NULL;
}
uint32_t sp_uc_toupper(uint32_t cp){
  if(cp<0x80)return (uint32_t)toupper((int)cp);
  return sp_uc_range_map(sp_uc_upper_ranges, SP_UC_UPPER_NR, cp);
}
uint32_t sp_uc_tolower(uint32_t cp){
  if(cp<0x80)return (uint32_t)tolower((int)cp);
  return sp_uc_range_map(sp_uc_lower_ranges, SP_UC_LOWER_NR, cp);
}
/* Unicode uppercase and titlecase, independent of regexp table options.
   The simple lowercase map covers all but the generated extra ranges. */
sp_bool sp_uc_upper_or_title(uint32_t cp) {
  uint32_t ignored;
  return sp_uc_range_find(sp_uc_lower_ranges, SP_UC_LOWER_NR, cp, &ignored) ||
         sp_uc_range_find(sp_uc_upper_extra_ranges, SP_UC_UPPER_EXTRA_NR, cp, &ignored);
}
/* The codepoints a mapping of kind k (SP_UC_UPPER .. SP_UC_TITLE) gives cp
   when it gives more than one ("ß" upcases to "SS"), into to[]: their
   number, 0 when cp maps to one codepoint (sp_uc_toupper and the rest). */
int sp_uc_special_of(int k, uint32_t cp, uint32_t to[3]) {
  if (cp < 0x80) return 0;
  const sp_uc_special *e = k == SP_UC_UPPER ? sp_uc_special_find(sp_uc_upper_special, SP_UC_UPPER_NS, cp)
                         : k == SP_UC_LOWER ? sp_uc_special_find(sp_uc_lower_special, SP_UC_LOWER_NS, cp)
                         : k == SP_UC_FOLD  ? sp_uc_special_find(sp_uc_fold_special, SP_UC_FOLD_NS, cp)
                         : k == SP_UC_SWAP  ? sp_uc_special_find(sp_uc_swap_special, SP_UC_SWAP_NS, cp)
                         : sp_uc_special_find(sp_uc_title_special, SP_UC_TITLE_NS, cp);
  if (!e) return 0;
  int n = 0;
  while (n < 3 && e->to[n]) { to[n] = e->to[n]; n++; }
  return n;
}
/* cp's case folding (casecmp?, downcase(:fold)), as UTF-8 into o: its
   byte length */
size_t sp_uc_fold_utf8(uint32_t cp, char *o) {
  uint32_t to[3];
  int n = sp_uc_special_of(SP_UC_FOLD, cp, to);
  if (n) { size_t w = 0; for (int i = 0; i < n; i++) w += (size_t)sp_utf8_encode(to[i], o + w); return w; }
  uint32_t f = cp < 0x80 ? (uint32_t)tolower((int)cp) : sp_uc_range_map(sp_uc_fold_ranges, SP_UC_FOLD_NR, cp);
  return (size_t)sp_utf8_encode(f, o);
}
/* cp's titlecase (capitalize's first character), as UTF-8 into o: the
   titlecase mapping where it differs from the uppercase one, else that */
size_t sp_uc_title_utf8(uint32_t cp, char *o) {
  uint32_t to[3], t;
  /* the titlecase tables first (a special, then a range: "ᾀ" titlecases to
     the one letter "ᾈ" where it upcases to two), then the uppercase ones */
  int n = sp_uc_special_of(SP_UC_TITLE, cp, to);
  if (!n && cp >= 0x80 && sp_uc_range_find(sp_uc_title_ranges, SP_UC_TITLE_NR, cp, &t)) return (size_t)sp_utf8_encode(t, o);
  if (!n) n = sp_uc_special_of(SP_UC_UPPER, cp, to);
  if (n) { size_t w = 0; for (int i = 0; i < n; i++) w += (size_t)sp_utf8_encode(to[i], o + w); return w; }
  return (size_t)sp_utf8_encode(sp_uc_toupper(cp), o);
}
const char*sp_str_substr(const char*s,sp_int start,sp_int len){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("[]");if(len<=0){char*r=sp_str_alloc_raw(1);r[0]=0;sp_str_set_len(r,0);sp_str_mark_ascii7(r);return sp_str_bin_from(r,s);}if(start<0)start=0;char*r=sp_str_alloc_raw(len+1);memcpy(r,s+start,len);r[len]=0;sp_str_set_len(r,(size_t)len);if(sp_str_is_ascii7(s))sp_str_mark_ascii7(r);return sp_str_bin_from(r,s);}
/* String#chr: the first character (a whole UTF-8 char, not a byte), "" for "" (#3083). */
const char *sp_str_chr(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("chr");
  size_t len = sp_str_byte_len(s);
  size_t width = len ? sp_str_char_width(s, len, 0) : 0;
  char *r = (char *)sp_str_from_bytes(s, width);
  if (width == 0 || (width == 1 && (unsigned char)s[0] < 0x80)) sp_str_mark_ascii7(r);
  return sp_str_bin_like(s, r);   /* (a String of its own: its bytes are the answer's to mark) */
}
/* The character index at byte offset `byteoff`; preserves -1 (no match) and 0.
   Used to report a regexp match position in characters, not bytes (#3056). */
sp_int sp_str_byte_to_char(const char *s, sp_int byteoff) {
  if (byteoff <= 0 || !s) return byteoff;
  sp_int bl = (sp_int)sp_str_byte_len(s);
  sp_int lim = byteoff < bl ? byteoff : bl;
  /* a BINARY or ASCII7 string's characters are its bytes */
  if (sp_str_is_binary(s) || sp_str_is_ascii7(s)) return lim;
  return sp_str_count_chars(s, (size_t)lim);
}
/* Issue #797: NULL guards on receiver + needle for the chunk of
   string functions that read directly into a non-checked strlen. */
sp_bool sp_str_include(const char*s,const char*sub){if(!sub)sp_raise_cls("TypeError","no implicit conversion of nil into String");if(!s)sp_nil_recv("include?");return sp_bytestr(s,sp_str_byte_len(s),sub,sp_str_byte_len(sub))!=NULL;}
sp_bool sp_str_start_with(const char*s,const char*p){if(!p)sp_raise_cls("TypeError","no implicit conversion of nil into String");if(!s)sp_nil_recv("start_with?");size_t lp=sp_str_byte_len(p),ls=sp_str_byte_len(s);return lp<=ls&&sp_str_split_at_char(s,lp,ls)&&memcmp(s,p,lp)==0;}
sp_bool sp_str_end_with(const char*s,const char*suf){if(!suf)sp_raise_cls("TypeError","no implicit conversion of nil into String");if(!s)sp_nil_recv("end_with?");size_t ls=sp_str_byte_len(s),lsuf=sp_str_byte_len(suf);/* byte-exact: a NUL is a byte, not the end (#4527) */if(lsuf>ls)return FALSE;return sp_str_split_at_char(s,ls-lsuf,ls)&&memcmp(s+ls-lsuf,suf,lsuf)==0;}
/* partition: [before, sep, after] at the first sep; no match -> [s, "", ""]. */
static void sp_str_check_compatible_encoding(const char *s, const char *other) {
  int binary = sp_str_is_binary(s);
  if (binary != sp_str_is_binary(other) && !sp_str_ascii_only(other) && !sp_str_ascii_only(s))
    sp_raise_cls("Encoding::CompatibilityError", binary
      ? "incompatible character encodings: BINARY (ASCII-8BIT) and UTF-8"
      : "incompatible character encodings: UTF-8 and BINARY (ASCII-8BIT)");
}
/* partition: [before, sep, after] at the first sep; no match -> [s, "", ""]. */
sp_StrArray *sp_str_partition(const char *s, const char *sep) {
  if (!s) sp_nil_recv("partition");
  if (!sep) sp_raise_cls("TypeError", "wrong argument type nil (expected Regexp)");
  sp_str_check_compatible_encoding(s, sep);
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(sep);
  sp_StrArray *r = sp_StrArray_new();
  SP_GC_ROOT(r);   /* keep r (and its pushed slices) live across the byteslice allocs */
  /* byte-exact: strlen/strstr cannot express a NUL in the separator or the
     subject, so partitioning on one found nothing and answered ["", "", s] */
  sp_int bl = (sp_int)sp_str_byte_len(s), sl = (sp_int)sp_str_byte_len(sep);
  const char *f = sl > 0 ? sp_bytestr(s, (size_t)bl, sep, (size_t)sl) : s;
  if (!f) { sp_StrArray_push_e(r, sp_String_new_shared(sp_str_dup(s))); sp_StrArray_push_e(r, sp_String_new_shared(sp_str_empty_like(s))); sp_StrArray_push_e(r, sp_String_new_shared(sp_str_empty_like(s))); return r; }
  sp_int pre = (sp_int)(f - s);
  sp_StrArray_push_e(r, sp_String_new_shared(sp_str_byteslice(s, 0, pre)));
  /* (one representation: the separator found is the argument itself, as
     CRuby answers it; its handle is the one the argument is, sp_String_new_shared) */
  sp_StrArray_push_e(r, sp_String_new_shared(sep));
  sp_StrArray_push_e(r, sp_String_new_shared(sp_str_byteslice(s, pre + sl, bl - pre - sl)));
  return r;
}
/* rpartition: split at the last sep; no match -> ["", "", s]. */
sp_StrArray *sp_str_rpartition(const char *s, const char *sep) {
  if (!s) sp_nil_recv("rpartition");
  if (!sep) sp_raise_cls("TypeError", "wrong argument type nil (expected Regexp)");
  sp_str_check_compatible_encoding(s, sep);
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(sep);
  sp_StrArray *r = sp_StrArray_new();
  SP_GC_ROOT(r);   /* keep r (and its pushed slices) live across the byteslice allocs */
  sp_int bl = (sp_int)sp_str_byte_len(s), sl = (sp_int)sp_str_byte_len(sep);
  const char *last = sp_rbytestr(s, (size_t)bl, sep, (size_t)sl);
  if (!last) { sp_StrArray_push_e(r, sp_String_new_shared(sp_str_empty_like(s))); sp_StrArray_push_e(r, sp_String_new_shared(sp_str_empty_like(s))); sp_StrArray_push_e(r, sp_String_new_shared(sp_str_dup(s))); return r; }
  sp_int pre = (sp_int)(last - s);
  sp_StrArray_push_e(r, sp_String_new_shared(sp_str_byteslice(s, 0, pre)));
  /* (one representation: the separator found is the argument itself, as
     CRuby answers it; its handle is the one the argument is, sp_String_new_shared) */
  sp_StrArray_push_e(r, sp_String_new_shared(sep));
  sp_StrArray_push_e(r, sp_String_new_shared(sp_str_byteslice(s, pre + sl, bl - pre - sl)));
  return r;
}
sp_String *sp_str_slice_key(const char *s, const char *key) {
  if (!s) sp_nil_recv("[]");
  if (!key) sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
  sp_str_check_compatible_encoding(s, key);
  if (!sp_str_valid_encoding(key) || !sp_str_include(s, key)) return NULL;
  SP_GC_ROOT_STR(key);
  return sp_String_new_unfrozen(key);
}
static size_t sp_str_nl_at(const char*q,const char*e){return q<e&&*q=='\n'?1:e-q>=2&&q[0]=='\r'&&q[1]=='\n'?2:0;}
/* Read one line from the byte views taken for this walk. A nil separator
   is handled by the receiver-owning caller, since its answer is the receiver. */
sp_String *sp_str_line_next(const char *s, const char *sep, size_t *offset, sp_bool chomp) {
  const char *end = s + sp_str_byte_len(s);
  const char *start = s + *offset;
  if (start == end) return NULL;
  if (!*offset) sp_str_check_compatible_encoding(s, sep);
  size_t seplen = sp_str_byte_len(sep);
  const char *next = end;
  const char *stop = end;
  if (seplen) {
    const char *hit = sp_bytestr(start, (size_t)(end - start), sep, seplen);
    if (hit) {
      next = hit + seplen;
      stop = chomp ? hit : next;
      if (chomp && seplen == 1 && *sep == '\n' && stop > start && stop[-1] == '\r')
        stop--;
    }
  }
  else {
    for (const char *q = start; q < end;) {
      size_t n = sp_str_nl_at(q, end);
      size_t second = n ? sp_str_nl_at(q + n, end) : 0;
      if (!second) { q += n ? n : 1; continue; }
      next = q + n + second;
      stop = chomp ? q : next;
      while ((n = sp_str_nl_at(next, end))) next += n;
      break;
    }
  }
  *offset = (size_t)(next - s);
  int binary = sp_str_is_binary(s);
  int a7 = (stop == start) || sp_str_is_ascii7(s);
  sp_String *part = sp_String_new_inline_len(start, (int64_t)(stop - start));
  if (binary) sp_String_force_encoding(part, 1);
  if (a7) sp_fd_mark_ascii7(part);
  return part;
}
sp_StrArray*sp_str_lines(const char*s){SP_GC_ROOT_STR(s);sp_StrArray*a=sp_StrArray_new();size_t bl=sp_str_byte_len(s);if(bl==0)return a;SP_GC_ROOT(a);int a7=sp_str_is_ascii7(s);const char*end=s+bl;const char*p=s;while(p<end){const char*nl=memchr(p,'\n',(size_t)(end-p));size_t n=nl?(size_t)(nl-p+1):(size_t)(end-p);char*r=sp_str_alloc_raw(n+1);memcpy(r,p,n);r[n]=0;sp_str_set_len(r,n);if(a7)sp_str_mark_ascii7(r);sp_StrArray_push_e(a,sp_String_new_shared(sp_str_bin_like(s,r)));if(!nl)break;p=nl+1;}return a;}
/* String#byteslice(start,len): byte-indexed (unlike the char-indexed
   sp_str_sub_range). Negative start counts back from the byte length.
   Out-of-range yields the empty string rather than CRuby nil. */
const char*sp_str_byteslice(const char*s,sp_int start,sp_int len){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("byteslice");sp_int bl=(sp_int)sp_str_byte_len(s);if(start<0)start+=bl;if(start<0||start>bl||len<0){return NULL;/* out of range -> nil (#2333) */}if(len>bl-start)len=bl-start;if(len<=0){return sp_str_empty_slice(s);}char*r=sp_str_alloc_raw(len+1);memcpy(r,s+start,len);r[len]=0;sp_str_set_len(r,(size_t)len);if(sp_str_is_ascii7(s))sp_str_mark_ascii7(r);return sp_str_bin_from(r,s);}
/* Single-argument String#byteslice(i): the 1-byte substring at byte index i,
   or nil when i is outside [0, bytesize) (the boundary i == bytesize has no
   byte, unlike the two-argument form's empty slice) (#2333). */
const char*sp_str_byteslice1(const char*s,sp_int i){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("byteslice");sp_int bl=(sp_int)sp_str_byte_len(s);if(i<0)i+=bl;if(i<0||i>=bl)return NULL;return sp_str_byteslice(s,i,1);}
/* String#byteslice(range): resolve beginless/endless/negative endpoints
   against the bytesize, then slice; a begin past the bytesize is nil (#2348). */
const char*sp_str_byteslice_range(const char*s,sp_int lo,sp_int hi,int excl,int lo_none,int hi_none){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("byteslice");return sp_str_byteslice_range_len(s,(sp_int)sp_str_byte_len(s),lo,hi,excl,lo_none,hi_none);}
const char*sp_str_byteslice_range_len(const char*s,sp_int bl,sp_int lo,sp_int hi,int excl,int lo_none,int hi_none){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("byteslice");if(lo_none)lo=0;else if(lo<0)lo+=bl;if(lo<0||lo>bl)return NULL;sp_int end;if(hi_none)end=bl;else{end=hi;if(end<0)end+=bl;if(!excl)end+=1;}if(end>bl)end=bl;sp_int len=end-lo;if(len<0)len=0;return sp_str_byteslice(s,lo,len);}
/* String#bytesplice(start,len,str): replace the byte span with str and
   return the new value (the codegen arm rebinds the receiver, so the
   result stands in for CRuby's mutated self). CRuby's IndexError contracts:
   negative length raises, start is checked against the byte length with
   the original (pre-normalization) index in the message; an overlong span
   clamps to the end. */
/* CRuby's str_ensure_byte_pos: a byte offset `pos` of `s` (bl bytes long)
   that falls inside a character, past its first byte, is an IndexError.
   Either end of the String is a boundary, and a BINARY String has one at
   every byte. */
void sp_str_byte_pos_check(const char*s,sp_int bl,sp_int pos){
  if(pos<=0||pos>=bl||sp_str_is_binary(s))return;
  if(((unsigned char)s[pos]&0xC0)==0x80)
    sp_raise_cls("IndexError",sp_sprintf("offset %lld does not land on character boundary",(long long)pos));
}
/* CRuby's str_check_beg_len: a byte span of `s` checked and clipped as
   bytesplice reads it -- a negative length, a start outside the String, and
   in a String of characters either end inside one, each an IndexError. */
static void sp_str_bsp_span(const char*s,sp_int*beg,sp_int*len){
  sp_int sl=(sp_int)sp_str_byte_len(s);
  if(*len<0)sp_raise_cls("IndexError",sp_sprintf("negative length %lld",(long long)*len));
  if(sl<*beg||(*beg<0&&*beg+sl<0))sp_raise_cls("IndexError",sp_sprintf("index %lld out of string",(long long)*beg));
  if(*beg<0)*beg+=sl;
  if(*len>sl-*beg)*len=sl-*beg;   /* never *beg+*len: a huge length overflows it */
  sp_str_byte_pos_check(s,sl,*beg);
  sp_str_byte_pos_check(s,sl,*beg+*len);
}
/* String#bytesplice(start, len, str, str_start, str_len): bytes start...start+len
   of s replaced by bytes str_start...str_start+str_len of val. The result
   takes the encoding the two are compatible in. */
/* bytesplice's checks, in CRuby's order: each span checked and clipped
   (sp_str_bsp_span), then rb_enc_check over the whole of both, where high
   bytes in each, in different encodings, cannot be joined. The value is
   scanned before the receiver: it is the short one (a length spliced into
   a binary buffer from a text literal), and an ASCII value settles it, so
   the receiver is not read end to end on every call. Answers whether the
   result is BINARY. */
int sp_str_splice_encoding(const char *s, const char *val) {
  sp_str_check_compatible_encoding(s, val);
  return sp_str_cat_mode(s, val) == SP_STR_BINARY;
}
int sp_str_bytesplice_check(const char*s,sp_int*start,sp_int*len,const char*val,sp_int*vstart,sp_int*vlen){
  sp_str_bsp_span(s,start,len);sp_str_bsp_span(val,vstart,vlen);
  return sp_str_splice_encoding(s, val);
}
const char*sp_str_bytesplice5(const char*s,sp_int start,sp_int len,const char*val,sp_int vstart,sp_int vlen){
  SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(val);
  if(!s)sp_nil_recv("bytesplice");
  if(!val)val=&("\xff" "")[1];
  int bin=sp_str_bytesplice_check(s,&start,&len,val,&vstart,&vlen);
  sp_int bl=(sp_int)sp_str_byte_len(s);
  char*r=sp_str_alloc_raw((size_t)(bl-len+vlen)+1);
  memcpy(r,s,(size_t)start);memcpy(r+start,val+vstart,(size_t)vlen);memcpy(r+start+vlen,s+start+len,(size_t)(bl-start-len));
  r[(size_t)(bl-len+vlen)]=0;sp_str_set_len(r,(size_t)(bl-len+vlen));
  if(bin)sp_str_mark_binary(r);
  return r;}
const char*sp_str_bytesplice(const char*s,sp_int start,sp_int len,const char*val){
  return sp_str_bytesplice5(s,start,len,val,0,val?(sp_int)sp_str_byte_len(val):0);}
/* String#ascii_only?: 1 iff every byte is in the 7-bit ASCII range. */
int sp_str_ascii_only(const char *s) {
  if (!s) return 1;
  if (sp_str_is_ascii7(s)) return 1;
  sp_str_coderange_checked(s);
  return sp_str_check_ascii(s, sp_str_byte_len(s));
}
/* The longest string a caller-sized operation builds: String#*, and the
   center/ljust/rjust family. Past it the request raises ArgumentError, which a
   program can rescue, instead of reaching the allocator -- a failed
   allocation ends the process (sp_oom_die) -- and sp_str_hdr's 32-bit length
   fields never see a value they would truncate. `have` is what the result
   already holds, `add` what the operation appends. */
static const size_t sp_str_max_bytes=(size_t)1<<30;
static void sp_str_check_size(size_t have, size_t add){if(have>sp_str_max_bytes||add>sp_str_max_bytes-have)sp_raise_cls("ArgumentError","string size too big");}
/* The justify family's size rule, in 64 bits on every target, as CRuby
   answers it: a byte total past a long is ArgumentError ("argument too big");
   one past what this runtime builds (sp_str_max_bytes) is the NoMemoryError
   CRuby raises when the allocation fails -- raised here, so it can be rescued
   and the allocator never sees the request. UINT64_MAX stands for a total
   that overflowed. Answers the class to raise, NULL when the result fits. */
static const char *sp_justify_size_err(uint64_t have, uint64_t add) {
  if (add == UINT64_MAX || add >= (uint64_t)INT64_MAX - have) return "ArgumentError";
  if (have + add > (uint64_t)sp_str_max_bytes) return "NoMemoryError";
  return NULL;
}
static void sp_justify_size_raise(const char *cls) {
  sp_raise_cls(cls, cls[0] == 'A' ? "argument too big" : "failed to allocate memory");
}
size_t sp_str_repeat_size(const char *s, sp_int n, size_t *unit) {
  if (!s) sp_nil_recv("*");
  if (n < 0) sp_raise_cls("ArgumentError", "negative argument");
  *unit = n ? sp_str_byte_len(s) : 0;
  if (!*unit) return 0;
  if ((size_t)n > SIZE_MAX / *unit) sp_raise_cls("ArgumentError", "string size too big");
  size_t total = (size_t)n * *unit;
  sp_str_check_size(0, total);
  return total;
}
/* Fill the counted buffer without allocating an intermediate String. */
char *sp_str_repeat_write(char *dest, const char *s, size_t unit, size_t total) {
  if (!total) return dest;
  if (unit == 1) {
    memset(dest, (unsigned char)s[0], total);
    return dest + total;
  }
  /* Copy the filled prefix to double it, using log2(n) calls. */
  memcpy(dest, s, unit);
  for (size_t done = unit; done < total;) {
    size_t n = done < total - done ? done : total - done;
    memcpy(dest + done, dest, n);
    done += n;
  }
  return dest + total;
}
const char *sp_str_repeat(const char *s, sp_int n) {
  SP_GC_ROOT_STR(s);
  size_t unit, total = sp_str_repeat_size(s, n, &unit);
  if (!total) return sp_str_empty_slice(s);
  int a7 = sp_str_is_ascii7(s) || (unit <= 32 && sp_bytes_all_ascii(s, unit));
  char *r = sp_str_alloc_raw(total + 1);
  *sp_str_repeat_write(r, s, unit, total) = 0;
  sp_str_set_len(r, total);
  if (a7) sp_str_mark_ascii7(r);
  return sp_str_bin_from(r, s);
}
/* root `s` before the IntArray's GC-alloc: the argument is often a fresh
   unrooted temp (`data[off, n].bytes` in a fused times.map -- doom's
   Colormap.load), and a collection triggered by the alloc freed it mid-call,
   yielding an empty result exactly on GC-boundary iterations. The Array is
   made at its final size: pushed into from empty, it was reallocated at
   every doubling past 16 and checked for room at every byte. */
sp_IntArray *sp_str_bytes(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("bytes");
  size_t n = sp_str_byte_len(s);
  if (n > SIZE_MAX / sizeof(sp_int)) sp_oom_die();
  sp_IntArray *a = sp_IntArray_new_fresh((sp_int)n);
  sp_int *d = a->data;
  for (size_t i = 0; i < n; i++) d[i] = (sp_int)(unsigned char)s[i];
  return a;
}
/* CRuby's lstrip reads characters from the front and stops at the first one
   that is not a space or NUL; reading an invalid UTF-8 byte there raises
   ArgumentError (rb_enc_codepoint_len). An invalid byte further in is never
   read, so the check walks the characters up to and including the one at
   byte `a`, where the strip stopped. rstrip instead refuses a broken String outright, wherever the bad
   byte sits, with Encoding::CompatibilityError (rstrip_offset). A binary
   String has no invalid bytes. */
void sp_str_lstrip_check(const char*s,size_t a,size_t len){if(sp_str_is_binary(s)||sp_str_is_ascii7(s))return;size_t i=0;while(i<len&&i<=a){unsigned char c=(unsigned char)s[i];if(c<0x80){i++;continue;}int w=sp_utf8_valid_len((const unsigned char*)s+i,len-i);if(!w)sp_raise_cls("ArgumentError",SPL("invalid byte sequence in UTF-8"));i+=(size_t)w;}}
void sp_str_rstrip_check(const char*s){if(!sp_str_valid_encoding(s))sp_raise_cls("Encoding::CompatibilityError",SPL("invalid byte sequence in UTF-8"));}
const char*sp_str_lstrip(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("lstrip");size_t len=sp_str_byte_len(s);size_t a=0;while(a<len&&(isspace((unsigned char)s[a])||s[a]=='\0'))a++;int a7=sp_str_is_ascii7(s);if(!a7)sp_str_lstrip_check(s,a,len);size_t n=len-a;char*r=sp_str_alloc(n);if(n)memcpy(r,s+a,n);r[n]=0;if(a7||n==0)sp_str_mark_ascii7(r);return sp_str_bin_like(s,r);}
const char*sp_str_rstrip(const char*s){SP_GC_ROOT_STR(s);if(!s)sp_nil_recv("rstrip");sp_str_rstrip_check(s);size_t len=sp_str_byte_len(s);size_t b=len;while(b>0&&(isspace((unsigned char)s[b-1])||s[b-1]=='\0'))b--;char*r=sp_str_alloc(b);if(b)memcpy(r,s,b);r[b]=0;if(b==0||sp_str_is_ascii7(s))sp_str_mark_ascii7(r);return sp_str_bin_like(s,r);}
/* String#b: a fresh, unfrozen copy tagged BINARY (ASCII-8BIT). The dup alone
   left the copy UTF-8, so `"caf\u00e9".b.inspect` printed the characters where
   CRuby prints the escaped bytes, and length kept counting characters. pack
   already marks its answer; #b is the sibling that did not. */
sp_String *sp_String_binary_copy(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("b");
  int a7 = sp_str_is_ascii7(s);
  /* (a copy of a known size: its size, as dup gives it, not twice it) */
  sp_String *copy = sp_String_new_exact_len(s, (int64_t)sp_str_byte_len(s));
  sp_String_force_encoding(copy, 1);
  copy->coderange_unknown = sp_str_coderange_unknown(s);
  if (a7) sp_fd_mark_ascii7(copy);
  else copy->valid_nonascii = sp_str_valid_nonascii(s);
  return copy;
}
const char *sp_str_dup(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) return NULL;
  size_t len = sp_str_byte_len(s);
  char *r = sp_str_alloc(len);
  memcpy(r, s, len);
  if (sp_str_is_binary(s)) sp_str_mark_binary(r);
  if (!len || sp_str_is_ascii7(s)) sp_str_mark_ascii7(r);
  sp_String *owner = sp_str_encoding_owner(s);
  if (owner) {
    sp_String *copy = sp_str_born_owner(r);
    copy->ascii_name = owner->ascii_name;
    copy->valid_nonascii = SP_ATOMIC_LOAD(&owner->valid_nonascii, __ATOMIC_RELAXED);
    copy->coderange_unknown = SP_ATOMIC_LOAD(&owner->coderange_unknown, __ATOMIC_RELAXED);
  }
  return r;
}

/* ===================== utf8-dependent transforms ===================== */
sp_int sp_str_count_chars(const char *s, size_t bl) {
  const char *p = s, *end = s + bl;
  sp_int n = 0;
  while (p < end) {
    if ((unsigned char)*p < 0x80) {
      while ((size_t)(end - p) >= 8) {
        uint64_t w;
        memcpy(&w, p, sizeof(w));
        if (w & 0x8080808080808080ULL) break;
        p += 8; n += 8;
      }
      while (p < end && (unsigned char)*p < 0x80) { p++; n++; }
    } else {
      p += sp_utf8_advance(p);
      n++;
    }
  }
  return n;
}
/* -DSP_UTF8_DFA=0, for a part whose flash is the scarce thing (the table
   below is 2 KB): validation takes one character at a time with
   sp_utf8_valid_len, which accepts exactly what the DFA accepts -- slower
   on long non-ASCII text, the same answers. */
#ifndef SP_UTF8_DFA
#define SP_UTF8_DFA 1
#endif
#if !SP_UTF8_DFA
static int sp_utf8_validate_count(const unsigned char *p, size_t n, sp_int *chars, int *ascii) {
  const unsigned char *end = p + n;
  size_t c = 0;
  int all_ascii = 1;
  while (p < end) {
    if (*p < 0x80) { p++; c++; continue; }
    int w = sp_utf8_valid_len(p, (size_t)(end - p));
    if (!w) return 0;
    all_ascii = 0; p += w; c++;
  }
  *chars = (sp_int)c;
  *ascii = all_ascii;
  return 1;
}
#else
/* UTF-8 validation as a shift DFA (after orlp.net/blog/utf8-dfa): a state
   is a bit offset, a multiple of 6, and row b of the table holds at each
   state's offset the state byte b leads to, so a step is one load and one
   shift. The states: 0 accepts (between characters), 6/12/18 owe 1/2/3
   continuation bytes, 24 (after E0) and 30 (after ED) owe a restricted
   second byte of three, 36 (after F0) and 42 (after F4) one of four, and
   48 is the error, which every byte keeps. */
static const uint64_t sp_utf8_dfa[256] = {
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL, 0x0030c30c30c30c00ULL,
  0x00303301b0306030ULL, 0x00303301b0306030ULL, 0x00303301b0306030ULL, 0x00303301b0306030ULL,
  0x00303301b0306030ULL, 0x00303301b0306030ULL, 0x00303301b0306030ULL, 0x00303301b0306030ULL,
  0x00303301b0306030ULL, 0x00303301b0306030ULL, 0x00303301b0306030ULL, 0x00303301b0306030ULL,
  0x00303301b0306030ULL, 0x00303301b0306030ULL, 0x00303301b0306030ULL, 0x00303301b0306030ULL,
  0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL,
  0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL,
  0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL,
  0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL, 0x0030c0c1b0306030ULL,
  0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL,
  0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL,
  0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL,
  0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL,
  0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL,
  0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL,
  0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL,
  0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL, 0x0030c0cc06306030ULL,
  0x0030c30c30c30c30ULL, 0x0030c30c30c30c30ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL,
  0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL,
  0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL,
  0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL,
  0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL,
  0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL,
  0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL,
  0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL, 0x0030c30c30c30c06ULL,
  0x0030c30c30c30c18ULL, 0x0030c30c30c30c0cULL, 0x0030c30c30c30c0cULL, 0x0030c30c30c30c0cULL,
  0x0030c30c30c30c0cULL, 0x0030c30c30c30c0cULL, 0x0030c30c30c30c0cULL, 0x0030c30c30c30c0cULL,
  0x0030c30c30c30c0cULL, 0x0030c30c30c30c0cULL, 0x0030c30c30c30c0cULL, 0x0030c30c30c30c0cULL,
  0x0030c30c30c30c0cULL, 0x0030c30c30c30c1eULL, 0x0030c30c30c30c0cULL, 0x0030c30c30c30c0cULL,
  0x0030c30c30c30c24ULL, 0x0030c30c30c30c12ULL, 0x0030c30c30c30c12ULL, 0x0030c30c30c30c12ULL,
  0x0030c30c30c30c2aULL, 0x0030c30c30c30c30ULL, 0x0030c30c30c30c30ULL, 0x0030c30c30c30c30ULL,
  0x0030c30c30c30c30ULL, 0x0030c30c30c30c30ULL, 0x0030c30c30c30c30ULL, 0x0030c30c30c30c30ULL,
  0x0030c30c30c30c30ULL, 0x0030c30c30c30c30ULL, 0x0030c30c30c30c30ULL, 0x0030c30c30c30c30ULL,
};
#define SP_UTF8_DFA_ERR 48

/* Whether [p, p+n) is valid UTF-8, with its characters (the bytes that are
   not 10xxxxxx) and whether it is all ASCII. Between characters a run of
   ASCII is skipped eight bytes at a time; the DFA then takes a block of 4
   bytes, doubling up to 64 while the text stays non-ASCII. A fixed large
   block made mostly-ASCII text slower: each non-ASCII character dragged
   the ASCII after it through the DFA a byte at a time. */
static int sp_utf8_validate_count(const unsigned char *p, size_t n, sp_int *chars, int *ascii) {
  const unsigned char *end = p + n;
  uint64_t st = 0;
  size_t blk = 4, c = 0;
  unsigned seen = 0;
  for (;;) {
    if ((st & 63) == 0) {
      const unsigned char *q = p;
      while ((size_t)(end - p) >= sizeof(uint64_t)) {
        uint64_t w;
        memcpy(&w, p, sizeof(w));
        if (w & 0x8080808080808080ULL) break;
        p += sizeof(w);
      }
      if (p != q) { blk = 4; c += (size_t)(p - q); }
    }
    if (p == end) break;
    size_t k = (size_t)(end - p) < blk ? (size_t)(end - p) : blk;
    for (size_t i = 0; i < k; i++) {
      unsigned b = p[i];
      seen |= b;
      c += (b & 0xC0) != 0x80;
      st = sp_utf8_dfa[b] >> (st & 63);
    }
    p += k;
    if ((st & 63) == SP_UTF8_DFA_ERR) return 0;
    if (blk < 64) blk *= 2;
  }
  if ((st & 63) != 0) return 0;
  *chars = (sp_int)c;
  *ascii = !(seen & 0x80);
  return 1;
}
#endif /* SP_UTF8_DFA */

/* Each valid UTF-8 sequence takes one unit. Count each malformed byte
   separately, as the padding walk does. Remember actual ASCII separately
   from the unit count, because a malformed byte can also take one unit. */
static sp_int sp_str_count_units(const char *s, size_t bl, int check_only, int *ascii, int *valid) {
  const unsigned char *p = (const unsigned char *)s, *end = p + bl;
  sp_int n = 0;
  if (sp_utf8_validate_count(p, bl, &n, ascii)) { *valid = 1; return n; }
  n = 0;
  int ascii_only = 1, valid_utf8 = 1;
  for (;;) {
    while ((size_t)(end - p) >= sizeof(uint64_t)) {
      uint64_t w;
      memcpy(&w, p, sizeof(w));
      if (w & 0x8080808080808080ULL) break;
      p += sizeof(w);
      n += sizeof(w);
    }
    if (p == end) break;
    if (*p < 0x80) p++;
    else {
      ascii_only = 0;
      int width = sp_utf8_valid_len(p, (size_t)(end - p));
      if (width == 0) {
        valid_utf8 = 0;
        if (check_only) break;
        width = 1;
      }
      p += width;
    }
    n++;
  }
  *ascii = ascii_only;
  *valid = valid_utf8;
  return n;
}
/* Validate a TLS lcache entry against the string's current header state under
   SP_THREADS. Immutable markers (0xf1/0xff/0xfb/0xfa) always match; 0xfd
   checks its per-header write generation + BINARY bit (zero global atomics);
   0xfe checks the read-mostly 0xfe mutation epoch + BINARY bit + byte length. */
static inline int sp_str_lcache_entry_valid(const struct sp_str_lcache_entry *e, const char *s) {
#ifdef SP_THREADS
  if (e->marker == SP_STR_MARKER_PAYLOAD) {
    if (sp_str_marker_load(s) != SP_STR_MARKER_PAYLOAD) return 0;
    const sp_str_hdr *hd = ((const sp_str_hdr *)(s - 1)) - 1;
    uint32_t sz = sp_str_hdr_size_load_acq(hd);
    if (sz & SP_STR_SIZE_EXT_WRITABLE) return 0;
    return (sz & (SP_STR_SIZE_BINARY | SP_STR_SIZE_GEN_MASK)) == e->hdr_tag;
  }
  if (e->marker == SP_STR_MARKER_HEAP) {
    if (SP_ATOMIC_LOAD(&sp_str_fe_mut_epoch, __ATOMIC_ACQUIRE) != e->mut_epoch) return 0;
    if (sp_str_marker_load(s) != SP_STR_MARKER_HEAP) return 0;
    const sp_str_hdr *hd = ((const sp_str_hdr *)(s - 1)) - 1;
    return (sp_str_hdr_size_load_acq(hd) & SP_STR_SIZE_BINARY) == e->hdr_tag &&
           hd->len == e->byte_len;
  }
  return 1;
#else
  (void)e; (void)s;
  return 1;
#endif
}
static inline int sp_str_lcache_lookup(const char *s, size_t *bl_out, sp_int *cl_out) {
  if (!sp_str_cacheable(s)) return 0;
  unsigned h = sp_str_lcache_hash(s);
  for (unsigned w = 0; w < SP_STR_LCACHE_WAYS; w++) {
    struct sp_str_lcache_entry *e = &sp_str_lcache[h + w];
    if (e->s != s) continue;
    if (!sp_str_lcache_entry_valid(e, s)) { e->s = NULL; return 0; }
    if (bl_out) *bl_out = e->byte_len;
    if (cl_out) *cl_out = e->char_len;
    return 1;
  }
  return 0;
}
/* Cached entries describe valid text. Callers checking validity can stop
   at the first bad byte, while length still counts the remaining units. */
static sp_int sp_str_measure(const char *s, int *valid_out) {
  int cacheable = sp_str_cacheable(s);
  unsigned h = cacheable ? sp_str_lcache_hash(s) : 0;
  if (cacheable) {
    for (unsigned w = 0; w < SP_STR_LCACHE_WAYS; w++) {
      struct sp_str_lcache_entry *e = &sp_str_lcache[h + w];
      if (e->s != s) continue;
      if (!sp_str_lcache_entry_valid(e, s)) { e->s = NULL; break; }
      if (valid_out) *valid_out = 1;
      return e->char_len;
    }
  }
  sp_str_scan_snap sn = sp_str_scan_begin(s);
  if (sn.mk == SP_STR_MARKER_RETIRED || sn.ext_w) cacheable = 0;
  size_t bl = sp_str_byte_len(s);
  int ascii, valid;
  sp_int n = sp_str_count_units(s, bl, valid_out != NULL, &ascii, &valid);
  if (valid_out) *valid_out = valid;
  sp_str_coderange_checked(s);
  if (!valid) return n;
  if (ascii) {
    sp_str_scan_commit_ascii7(s, &sn, bl);
    /* sp_fd_publish relies on ASCII bytes never entering the cache. */
    return n;
  }
  if (!cacheable) return n;
#ifdef SP_THREADS
  SP_ATOMIC_FENCE(__ATOMIC_ACQUIRE);
  if (sn.mk == SP_STR_MARKER_PAYLOAD) {
    const sp_str_hdr *hd = ((const sp_str_hdr *)(s - 1)) - 1;
    uint32_t sz = sp_str_hdr_size_load_acq(hd);
    if (sp_str_marker_load(s) != SP_STR_MARKER_PAYLOAD || (sz & SP_STR_SIZE_EXT_WRITABLE) ||
        (sz & (SP_STR_SIZE_BINARY | SP_STR_SIZE_GEN_MASK)) != sn.hdr_tag ||
        SP_ATOMIC_LOAD(&hd->len, __ATOMIC_RELAXED) != bl) return n;
  } else if (sn.mk == SP_STR_MARKER_HEAP) {
    const sp_str_hdr *hd = ((const sp_str_hdr *)(s - 1)) - 1;
    if (SP_ATOMIC_LOAD(&sp_str_fe_mut_epoch, __ATOMIC_ACQUIRE) != sn.mut_ep ||
        sp_str_marker_load(s) != SP_STR_MARKER_HEAP ||
        (sp_str_hdr_size_load_acq(hd) & SP_STR_SIZE_BINARY) != sn.hdr_tag ||
        hd->len != bl) return n;
  }
#endif
  /* Evict the cheapest entry to recompute, not the oldest: a scan over one long
     subject allocates a stream of short strings, and measuring those pushed the
     subject out of its bucket over and over -- each miss another walk of the
     whole thing. A short newcomer never displaces a much longer incumbent. */
  unsigned victim = h;
  for (unsigned w = 1; w < SP_STR_LCACHE_WAYS; w++) {
    if (!sp_str_lcache[h + w].s) { victim = h + w; break; }
    if (sp_str_lcache[h + w].byte_len < sp_str_lcache[victim].byte_len) victim = h + w;
  }
  if (sp_str_lcache[victim].s && sp_str_lcache[victim].byte_len > bl * 8) return n;
  sp_str_lcache[victim].s = s;
  sp_str_lcache[victim].byte_len = bl;
  sp_str_lcache[victim].char_len = n;
#ifdef SP_THREADS
  sp_str_lcache[victim].mut_epoch = sn.mut_ep;
  sp_str_lcache[victim].hdr_tag = sn.hdr_tag;
  sp_str_lcache[victim].marker = sn.mk;
#endif
  return n;
}

sp_int sp_str_length(const char *s) {
  if (!s) return 0;
  size_t bytes;
  if (sp_str_fixed_width(s, &bytes)) return (sp_int)bytes;
  if (sp_str_encoding_mode_of(s) != SP_STR_UTF8) return (sp_int)sp_str_byte_len(s);
  return sp_str_measure(s, NULL);
}

sp_bool sp_str_valid_encoding(const char *s) {
  if (!s) sp_nil_recv("valid_encoding?");
  if (sp_str_is_binary(s) || sp_str_is_ascii7(s) || sp_str_valid_nonascii(s)) { sp_str_coderange_checked(s); return TRUE; }
  if (sp_str_ascii_name(s)) return sp_str_ascii_only(s);
  int valid;
  (void)sp_str_measure(s, &valid);
  return valid;
}
/* The byte length comes from sp_str_byte_len, which knows every marker: this
   spelled out 0xfe itself and fell to strlen for the rest, so a
   header-bearing string whose first byte is NUL -- a 1-byte slice of a BINARY
   string, served from the static table -- measured 0 and raised. */
sp_int sp_str_ord(const char*s){if(!s)sp_nil_recv("ord");
  size_t n=sp_str_byte_len(s);
  if(n==0)sp_raise_cls("ArgumentError","empty string");
  /* a BINARY String's character is its first byte; a UTF-8 one whose first
     bytes are no character is CRuby's ArgumentError, not their lead byte */
  if((unsigned char)s[0]<0x80||sp_str_is_binary(s))return(sp_int)(unsigned char)s[0];
  if(sp_str_ascii_name(s))sp_raise_cls("ArgumentError","invalid byte sequence in US-ASCII");
  if(!sp_utf8_valid_len((const unsigned char*)s,n))sp_raise_cls("ArgumentError","invalid byte sequence in UTF-8");
  uint32_t cp;sp_utf8_decode(s,&cp);return(sp_int)cp;}
/* The byte offset of character char_idx of a valid UTF-8 string: that of its
   lead byte, the one every character has and no continuation byte (10xxxxxx)
   is. Counted eight bytes at a time, as CRuby counts: stepping one character
   at a time made s[i] four to seven times slower than CRuby's on any string
   that is not all ASCII. */
static size_t sp_utf8_valid_byte_offset(const char *s, size_t blen, sp_int char_idx) {
  const unsigned char *p = (const unsigned char *)s, *end = p + blen;
  while ((size_t)(end - p) >= 8) {   /* no pointer past the end is formed */
    uint64_t w;
    memcpy(&w, p, sizeof(w));
    uint64_t cont = w & ~(w << 1) & 0x8080808080808080ULL;
    sp_int leads = 8 - (sp_int)(((cont >> 7) * 0x0101010101010101ULL) >> 56);
    /* the lead byte sought lies past this word */
    if (leads > char_idx) break;
    char_idx -= leads;
    p += 8;
  }
  for (; p < end; p++) {
    if ((*p & 0xC0) == 0x80) continue;
    if (char_idx == 0) break;
    char_idx--;
  }
  return (size_t)(p - (const unsigned char *)s);
}
/* Whether s is in sp_str_lcache (which only admits valid UTF-8). If cl_out is
   non-NULL, stores its cached char_len. */
static int sp_str_lcache_valid_cl(const char *s, sp_int *cl_out) {
  return sp_str_lcache_lookup(s, NULL, cl_out);
}
size_t sp_utf8_byte_offset(const char*s,sp_int char_idx){
  if (!s || char_idx <= 0) return 0;
  /* one unit per byte on a binary or ASCII7 string, so indexing and slicing
     agree with the byte-counted #length in O(1) */
  { size_t fb;
    if (sp_str_fixed_width(s, &fb)) { size_t off = (size_t)char_idx; return off > fb ? fb : off; } }
  if (sp_str_is_binary(s)) {
    size_t bl = sp_str_byte_len(s), off = (size_t)char_idx;
    return off > bl ? bl : off;
  }
  /* The length cache only admits valid UTF-8. */
  size_t cbl = 0;
  sp_int ccl = 0;
  if (sp_str_lcache_lookup(s, &cbl, &ccl)) {
    if ((size_t)ccl == cbl) {
      size_t off = (size_t)char_idx;
      return off > cbl ? cbl : off;
    }
    return sp_utf8_valid_byte_offset(s, cbl, char_idx);
  }
  /* Walk char_idx code points or stop at byte_len, whichever comes first.
     Bounding on byte_len (instead of "*p != 0") keeps the walk correct
     past an embedded NUL byte -- a heap string with the 0xfe marker
     carries its real length in the sp_str_hdr, so a NUL byte inside the
     payload no longer terminates the walk prematurely. For an external
     0xff literal sp_str_byte_len falls back to strlen which legitimately
     stops at NUL, matching the prior behaviour. */
  sp_str_scan_snap sn = sp_str_scan_begin(s);
  size_t blen = sp_str_byte_len(s);
  /* For unmeasured header-bearing strings of modest size (typical HTTP/SQL/
     JSON buffers), prove ASCII7 once with an 8-byte SWAR pass so subsequent
     byte_offset/length/slice calls hit sp_str_fixed_width in O(1). */
  if (sp_str_has_hdr(s) && (blen <= 4096 || (size_t)char_idx >= blen / 2)) {
    if (sp_bytes_all_ascii(s, blen)) {
      sp_str_scan_commit_ascii7(s, &sn, blen);
      size_t off = (size_t)char_idx;
      return off > blen ? blen : off;
    }
  }
  const char *p = s;
  const char *end = s + blen;
  int all_ascii = 1;
  while (char_idx > 0 && p < end) {
    while (char_idx >= 8 && (size_t)(end - p) >= 8) {
      uint64_t w;
      memcpy(&w, p, sizeof(w));
      if (w & 0x8080808080808080ULL) break;
      p += 8;
      char_idx -= 8;
    }
    if (char_idx <= 0 || p >= end) break;
    if ((unsigned char)*p < 0x80) {
      p++;
      char_idx--;
    } else {
      all_ascii = 0;
      p += sp_utf8_unit_len(p, (size_t)(end - p));
      char_idx--;
    }
  }
  if (all_ascii && p == end) sp_str_scan_commit_ascii7(s, &sn, blen);
  return (size_t)(p - s);
}
uint32_t*sp_utf8_decode_all(const char*s,size_t*out_n){size_t cap=8,n=0;uint32_t*cps=(uint32_t*)malloc(cap*sizeof(uint32_t));if(!cps){*out_n=0;return NULL;}const char*p=s;const char*end=s?s+sp_str_byte_len(s):s;/* byte-exact: a NUL is a code point (#4527) */while(s&&p<end){if(n>=cap){size_t nc=cap*2;uint32_t*nx=(uint32_t*)realloc(cps,nc*sizeof(uint32_t));if(!nx){free(cps);*out_n=0;return NULL;}cps=nx;cap=nc;}uint32_t cp;p+=sp_utf8_decode(p,&cp);cps[n++]=cp;}*out_n=n;return cps;}
/* Length-aware variant: honors `bl` bytes so a NUL in the charset (e.g.
   `"a\0b".count(itself)`) is a real member rather than a terminator. */
static inline int sp_str_cp_at(const char*p,uint32_t*cp,int bin){if(bin){*cp=(unsigned char)*p;return 1;}return sp_utf8_decode(p,cp);}
/* The range a character set wrote backwards ("z-a"), for CRuby's message,
   which names it where both ends are below 256 (each written as its byte):
   noted where the parse meets it, raised by its caller */
static SP_THREAD_LOCAL char sp_tr_bad[4];
static void sp_tr_note_bad(uint32_t lo, uint32_t hi) {
  if (lo < 256 && hi < 256) { sp_tr_bad[0] = (char)lo; sp_tr_bad[1] = '-'; sp_tr_bad[2] = (char)hi; sp_tr_bad[3] = 0; }
  else sp_tr_bad[0] = 0;
}
static SP_NORETURN void sp_tr_raise_bad(void) {
  if (!sp_tr_bad[0]) sp_raise_cls("ArgumentError", "invalid range in string transliteration");
  sp_raise_cls("ArgumentError", sp_sprintf("invalid range \"%s\" in string transliteration", sp_tr_bad));
}
static uint32_t *sp_charset_decode_buf(const char *s, size_t bl, int bin,
                                       uint32_t *sbuf, size_t scap,
                                       size_t *out_n, int *err) {
  *err = 0;
  uint32_t *cps = sbuf;
  size_t cap = scap, n = 0;
  int heap = 0;
  if (!cps) {
    cap = 16;
    cps = (uint32_t *)malloc(cap * sizeof(uint32_t));
    if (!cps) { *out_n = 0; return NULL; }
    heap = 1;
  }
  const char *p = s, *end = s + bl;
  uint32_t prev = 0;
  int has_prev = 0;
  while (s && p < end) {
    uint32_t cp;
    int len = sp_str_cp_at(p, &cp, bin);
    p += len;
    if (cp == '\\' && p < end) {
      int elen = sp_str_cp_at(p, &cp, bin);
      p += elen;
      if (n >= cap) {
        size_t nc = cap ? cap * 2 : 16;
        uint32_t *nx = heap ? (uint32_t *)realloc(cps, nc * sizeof(uint32_t))
                            : (uint32_t *)malloc(nc * sizeof(uint32_t));
        if (!nx) { if (heap) free(cps); sp_oom_die(); }
        if (!heap && n) memcpy(nx, cps, n * sizeof(uint32_t));
        cps = nx; cap = nc; heap = 1;
      }
      cps[n++] = cp;
      prev = cp; has_prev = 1;
      continue;
    }
    if (cp == '-' && has_prev && p < end) {
      uint32_t hi;
      int hi_len = sp_str_cp_at(p, &hi, bin);
      p += hi_len;
      if (hi >= prev) {
        n--;
        size_t add = (size_t)(hi - prev + 1);
        if (n + add > cap) {
          size_t nc = cap ? cap : 16;
          while (nc < n + add) nc = nc <= SIZE_MAX / 2 ? nc * 2 : n + add;
          uint32_t *nx = heap ? (uint32_t *)realloc(cps, nc * sizeof(uint32_t))
                              : (uint32_t *)malloc(nc * sizeof(uint32_t));
          if (!nx) { if (heap) free(cps); sp_oom_die(); }
          if (!heap && n) memcpy(nx, cps, n * sizeof(uint32_t));
          cps = nx; cap = nc; heap = 1;
        }
        for (uint32_t c = prev; c <= hi; c++) cps[n++] = c;
        has_prev = 0;
        continue;
      }
      if (heap) free(cps);
      sp_tr_note_bad(prev, hi);
      *err = 1;
      *out_n = 0;
      return NULL;
    }
    if (n >= cap) {
      size_t nc = cap ? cap * 2 : 16;
      uint32_t *nx = heap ? (uint32_t *)realloc(cps, nc * sizeof(uint32_t))
                          : (uint32_t *)malloc(nc * sizeof(uint32_t));
      if (!nx) { if (heap) free(cps); sp_oom_die(); }
      if (!heap && n) memcpy(nx, cps, n * sizeof(uint32_t));
      cps = nx; cap = nc; heap = 1;
    }
    cps[n++] = cp;
    prev = cp; has_prev = 1;
  }
  *out_n = n;
  return cps;
}
static uint32_t *sp_charset_decode(const char *s, size_t bl, int bin, size_t *out_n) {
  SP_GC_ROOT_STR(s);
  int err = 0;
  uint32_t *cps = sp_charset_decode_buf(s, bl, bin, NULL, 0, out_n, &err);
  if (err) sp_tr_raise_bad();
  return cps;
}
uint32_t*sp_utf8_decode_charset_n(const char*s,size_t bl,size_t*out_n){return sp_charset_decode(s,bl,0,out_n);}
uint32_t*sp_utf8_decode_charset(const char*s,size_t*out_n){SP_GC_ROOT_STR(s);return sp_utf8_decode_charset_n(s,s?strlen(s):0,out_n);}

/* Fast O(1)-lookup charset intersection for count / delete / squeeze / strip_sets.
   ASCII and Latin-1 / binary codepoints (< 256) live in a stack 256-byte table
   intersected up front; non-byte codepoints (>= 256) are stored as sorted, merged
   inclusive intervals with an inline buffer (zero mallocs for common ranges) and
   queried by binary search in O(log R). */
typedef struct {
  uint32_t lo;
  uint32_t hi;
} sp_cp_range;
#define SP_HI_INLINE_RANGES 8
typedef struct {
  sp_cp_range *heap_ranges; /* NULL when using inline_ranges (safe across realloc/memcpy) */
  size_t n;
  int neg;
  sp_cp_range inline_ranges[SP_HI_INLINE_RANGES];
} sp_hi_set;
typedef struct {
  uint8_t tab[256];
  int hi_possible;
  sp_hi_set *his;
  size_t hi_count;
  sp_hi_set hi_inline[4];
} sp_cset_multi;

static void sp_hi_set_push(sp_hi_set *hs, size_t *cap, uint32_t lo, uint32_t hi) {
  sp_cp_range *r = hs->heap_ranges ? hs->heap_ranges : hs->inline_ranges;
  if (hs->n >= *cap) {
    size_t nc = *cap * 2;
    if (nc > SIZE_MAX / sizeof(sp_cp_range)) { free(hs->heap_ranges); sp_oom_die(); }
    sp_cp_range *nx = hs->heap_ranges
      ? (sp_cp_range *)realloc(hs->heap_ranges, nc * sizeof(sp_cp_range))
      : (sp_cp_range *)malloc(nc * sizeof(sp_cp_range));
    if (!nx) { free(hs->heap_ranges); sp_oom_die(); }
    if (!hs->heap_ranges) memcpy(nx, hs->inline_ranges, hs->n * sizeof(sp_cp_range));
    hs->heap_ranges = nx;
    *cap = nc;
    r = nx;
  }
  r[hs->n].lo = lo;
  r[hs->n].hi = hi;
  hs->n++;
}

static int sp_cp_range_cmp(const void *a, const void *b) {
  const sp_cp_range *ra = (const sp_cp_range *)a;
  const sp_cp_range *rb = (const sp_cp_range *)b;
  if (ra->lo != rb->lo) return ra->lo < rb->lo ? -1 : 1;
  if (ra->hi != rb->hi) return ra->hi < rb->hi ? -1 : 1;
  return 0;
}

static void sp_hi_set_normalize(sp_hi_set *hs) {
  size_t n = hs->n;
  if (n <= 1) return;
  sp_cp_range *r = hs->heap_ranges ? hs->heap_ranges : hs->inline_ranges;
  if (n <= 16) {
    for (size_t i = 1; i < n; i++) {
      sp_cp_range key = r[i];
      size_t j = i;
      while (j > 0 && (r[j - 1].lo > key.lo || (r[j - 1].lo == key.lo && r[j - 1].hi > key.hi))) {
        r[j] = r[j - 1];
        j--;
      }
      r[j] = key;
    }
  } else {
    qsort(r, n, sizeof(sp_cp_range), sp_cp_range_cmp);
  }
  size_t out = 0;
  for (size_t i = 1; i < n; i++) {
    if (r[i].lo <= r[out].hi || r[i].lo - 1 == r[out].hi) {
      if (r[i].hi > r[out].hi) r[out].hi = r[i].hi;
    } else {
      r[++out] = r[i];
    }
  }
  hs->n = out + 1;
}

static inline int sp_hi_set_has(const sp_hi_set *hs, uint32_t cp) {
  const sp_cp_range *r = hs->heap_ranges ? hs->heap_ranges : hs->inline_ranges;
  size_t lo = 0, hi = hs->n;
  while (lo < hi) {
    size_t mid = lo + ((hi - lo) >> 1);
    if (r[mid].hi < cp) lo = mid + 1;
    else if (r[mid].lo > cp) hi = mid;
    else return 1;
  }
  return 0;
}

static int sp_cset_parse(const char *cs, int bin, uint8_t tab[256], sp_hi_set *hi_out) {
  size_t cbl = sp_str_byte_len(cs);
  int neg = (cbl > 1 && cs[0] == '^');
  const char *p = cs + neg, *end = cs + cbl;
  uint8_t raw[256];
  memset(raw, 0, sizeof(raw));
  hi_out->heap_ranges = NULL;
  hi_out->n = 0;
  hi_out->neg = neg;
  size_t hi_cap = SP_HI_INLINE_RANGES;
  uint32_t prev = 0;
  int has_prev = 0;
  while (p < end) {
    uint32_t cp;
    int len = sp_str_cp_at(p, &cp, bin);
    p += len;
    if (cp == '\\' && p < end) {
      int elen = sp_str_cp_at(p, &cp, bin);
      p += elen;
      if (cp < 256) raw[cp] = 1;
      else sp_hi_set_push(hi_out, &hi_cap, cp, cp);
      prev = cp; has_prev = 1;
      continue;
    }
    if (cp == '-' && has_prev && p < end) {
      uint32_t hi_cp;
      int hi_len = sp_str_cp_at(p, &hi_cp, bin);
      p += hi_len;
      if (hi_cp < prev) {
        sp_tr_note_bad(prev, hi_cp);
        free(hi_out->heap_ranges);
        hi_out->heap_ranges = NULL;
        hi_out->n = 0;
        return 0;
      }
      uint32_t lo_b = prev < 256 ? prev : 256;
      uint32_t hi_b = hi_cp < 256 ? hi_cp : 255;
      for (uint32_t c = lo_b; c <= hi_b; c++) raw[c] = 1;
      if (hi_cp >= 256) {
        if (prev >= 256) {
          sp_cp_range *r = hi_out->heap_ranges ? hi_out->heap_ranges : hi_out->inline_ranges;
          r[hi_out->n - 1].hi = hi_cp;
        } else {
          sp_hi_set_push(hi_out, &hi_cap, 256, hi_cp);
        }
      }
      has_prev = 0;
      continue;
    }
    if (cp < 256) raw[cp] = 1;
    else sp_hi_set_push(hi_out, &hi_cap, cp, cp);
    prev = cp; has_prev = 1;
  }
  if (neg) {
    for (int k = 0; k < 256; k++) tab[k] = (uint8_t)!raw[k];
  } else {
    memcpy(tab, raw, 256);
  }
  sp_hi_set_normalize(hi_out);
  return 1;
}

static void sp_cset_multi_free(sp_cset_multi *cm) {
  for (size_t i = 0; i < cm->hi_count; i++) free(cm->his[i].heap_ranges);
  if (cm->his != cm->hi_inline) free(cm->his);
}

static void sp_cset_multi_init(sp_cset_multi *cm, int bin, const char *const *chars, sp_int n) {
  memset(cm->tab, 1, sizeof(cm->tab));
  cm->hi_possible = 1;
  cm->his = cm->hi_inline;
  cm->hi_count = 0;
  size_t hi_cap = 4;
  for (sp_int i = 0; i < n; i++) {
    if (!chars[i]) {
      sp_cset_multi_free(cm);
      sp_raise_cls("TypeError", "no implicit conversion of nil into String");
    }
    uint8_t cur[256];
    sp_hi_set cur_hi;
    if (!sp_cset_parse(chars[i], bin, cur, &cur_hi)) {
      sp_cset_multi_free(cm);
      sp_tr_raise_bad();
    }
    for (int k = 0; k < 256; k++) cm->tab[k] &= cur[k];
    if (!cm->hi_possible) {
      free(cur_hi.heap_ranges);
    } else if (cur_hi.n == 0) {
      if (!cur_hi.neg) cm->hi_possible = 0;
    } else {
      if (cm->hi_count >= hi_cap) {
        size_t nc = hi_cap * 2;
        sp_hi_set *nx = (cm->his == cm->hi_inline)
          ? (sp_hi_set *)malloc(nc * sizeof(sp_hi_set))
          : (sp_hi_set *)realloc(cm->his, nc * sizeof(sp_hi_set));
        if (!nx) { free(cur_hi.heap_ranges); sp_cset_multi_free(cm); sp_oom_die(); }
        if (cm->his == cm->hi_inline) memcpy(nx, cm->hi_inline, cm->hi_count * sizeof(sp_hi_set));
        cm->his = nx; hi_cap = nc;
      }
      cm->his[cm->hi_count++] = cur_hi;
    }
  }
}

static inline int sp_cset_multi_has_hi(const sp_cset_multi *cm, uint32_t cp) {
  if (!cm->hi_possible) return 0;
  for (size_t i = 0; i < cm->hi_count; i++) {
    int in = sp_hi_set_has(&cm->his[i], cp);
    if (cm->his[i].neg) in = !in;
    if (!in) return 0;
  }
  return 1;
}
/* Reuse an existing StrArray for split, avoiding GC alloc.
   Clears a->len and refills.  Substring strings are still malloc'd. */
/* the piece's bytes take the subject's encoding before the handle is made over
   them, so the handle carries it (sp_String_new_shared reads the mark) */
static void sp_str_piece(sp_StrArray*a,const char*s,const char*p,size_t n){char*r=sp_str_alloc_raw(n+1);if(n)memcpy(r,p,n);r[n]=0;sp_str_set_len(r,n);if(n==0||sp_str_is_ascii7(s))sp_str_mark_ascii7(r);sp_StrArray_push_e(a,sp_String_new_shared(sp_str_bin_like(s,r)));}
/* CRuby refuses to split a UTF-8 String whose bytes are invalid (ArgumentError),
   as a regexp search refuses it (sp_re_check_subject). Fewer characters than
   bytes is valid text: the length cache answers for the same String again.
   A previously validated String can reuse its length cache entry. */
void sp_str_check_valid(const char *s) {
  if (!s || sp_str_valid_encoding(s)) return;
  sp_raise_cls("ArgumentError", SPL("invalid byte sequence in UTF-8"));
}
void sp_str_split_into(sp_StrArray*a,const char*s,const char*sep){
  SP_GC_ROOT(a);
  SP_GC_ROOT_STR(s);
  SP_GC_ROOT_STR(sep);
  a->len=0;
  /* byte lengths and a byte-exact search: strlen/strstr stop at an embedded
     NUL, so a subject or separator holding one split short (the opportunistic
     NUL policy -- fix what is met). */
  size_t bl=sp_str_byte_len(s);
  if(bl==0)return;
  size_t sl=sp_str_byte_len(sep);
  if(sl==0){
    for(size_t i=0;i<bl;){
      int cn=sp_str_is_binary(s)?1:sp_utf8_advance(s+i); if(cn<1)cn=1; if((size_t)cn>bl-i)cn=(int)(bl-i);
      sp_str_piece(a,s,s+i,(size_t)cn);
      i+=(size_t)cn;
    }
    return;
  }
  const char*p=s;const char*se=s+bl;
  while(1){
    const char*f=sp_bytestr(p,(size_t)(se-p),sep,sl);
    if(!f){
      sp_str_piece(a,s,p,(size_t)(se-p));
      break;
    }
    size_t n=(size_t)(f-p);
    sp_str_piece(a,s,p,n);
    p=f+sl;
  }
}
sp_StrArray*sp_str_split(const char*s,const char*sep){if(!s)sp_nil_recv("split");
  SP_GC_ROOT_STR(s);
  sp_str_check_valid(s);
  SP_GC_ROOT_STR(sep);
  sp_str_check_valid(sep);   /* the separator's bytes too */
  sp_StrArray*a=sp_StrArray_new();
  sp_str_split_into(a,s,sep);
  return a;
}
/* Same as sp_str_split but removes trailing empty strings
   (CRuby default limit behavior: split without limit drops
   trailing empties; split(sep, -1) keeps them). */
sp_StrArray*sp_str_split_drop_trailing(const char*s,const char*sep){SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(sep);if(!sep||(sep[0]==' '&&sp_str_byte_len(sep)==1))return sp_str_split_ws(s);sp_StrArray*a=sp_str_split(s,sep);/* an EMPTY tail, not one that merely starts with NUL: `"\0x\0".split("x")`
     dropped both halves when the test was s[0]==0. */
  while(a->len>0&&sp_str_byte_len(SP_SEB(a->data[a->len-1]))==0)a->len--;return a;}
/* `s.split(sep, n)` with explicit limit. Positive n caps the result
   at n elements: the last element holds the unsplit remainder.
   n == 0 means "no limit" and drops trailing empty strings (same as
   the no-arg default); n < 0 means "no limit" but keeps trailing
   empties. Empty separator splits into Unicode characters, then keeps
   one empty field after them if the limit leaves room for it.
   Issue #619 puzzle 2. */
/* CRuby reads split's limit as a C int: one past its range is RangeError */
void sp_split_limit_chk(sp_int n){
  if(n>INT32_MAX||n<INT32_MIN)
    sp_raise_cls("RangeError",sp_sprintf("integer %lld too %s to convert to 'int'",(long long)n,n<0?"small":"big"));
}
sp_StrArray*sp_str_split_limit(const char*s,const char*sep,sp_int n){if(!s)sp_nil_recv("split");sp_split_limit_chk(n);
  if(!sep||(sep[0]==' '&&sp_str_byte_len(sep)==1))return sp_str_split_ws_limit(s,n);
  if(n==0)return sp_str_split_drop_trailing(s,sep);
  if(n<0){sp_StrArray*a=sp_str_split(s,sep);SP_GC_ROOT(a);
    /* a non-empty String split at an empty separator ends in one empty field, as with `n` positive below */
    if(sp_str_byte_len(s)&&!sp_str_byte_len(sep))sp_str_piece(a,s,"",0);return a;}
  SP_GC_ROOT_STR(s);
  SP_GC_ROOT_STR(sep);
  sp_StrArray*a=sp_StrArray_new();
  SP_GC_ROOT(a);
  const char*pe=s+sp_str_byte_len(s);
  if(n!=1)sp_str_check_valid(sep);
  if(pe==s)return a;
  if(n!=1)sp_str_check_valid(s);   /* a limit of 1 answers the String whole, unread, as CRuby does */
  size_t sl=sp_str_byte_len(sep);
  if(sl==0){
    const char*p=s;
    sp_int k=0;
    while(p<pe&&k<n-1){
      int cn=sp_str_is_binary(s)?1:sp_utf8_advance(p);
      sp_str_piece(a,s,p,(size_t)cn);
      p+=cn;
      k++;
    }
    if(p<pe)sp_str_piece(a,s,p,(size_t)(pe-p));
    else if(!sp_str_byte_len(sep)&&p==s+sp_str_byte_len(s))sp_str_piece(a,s,"",0);   /* every character is out: the limit leaves room for the empty field after them */
    return a;
  }
  const char*p=s;
  sp_int k=0;
  while(k<n-1){
    const char*f=sp_bytestr(p,(size_t)(pe-p),sep,sl);
    if(!f)break;
    size_t m=f-p;
    sp_str_piece(a,s,p,m);
    p=f+sl;
    k++;
  }
  sp_str_piece(a,s,p,(size_t)(pe-p));
  return a;
}
#define SP_SPLIT_WS(c) ((c)==' '||(c)=='\t'||(c)=='\n'||(c)=='\r'||(c)=='\f'||(c)=='\v')
/* `s.split` / `s.split(nil)` -- whitespace mode: split on runs of
   ASCII whitespace, skip leading whitespace. Issue #507: the no-arg
   form previously emitted `sp_str_split(s, 0)` and segfaulted at
   strlen(NULL). */
sp_StrArray*sp_str_split_ws(const char*s){if(!s)sp_nil_recv("split");
  SP_GC_ROOT_STR(s);
  sp_StrArray*a=sp_StrArray_new();
  SP_GC_ROOT(a);
  sp_str_check_valid(s);
  /* by byte length, not strlen: a NUL is an ordinary character here */
  const char*p=s,*e=s+sp_str_byte_len(s);
  while(p<e&&SP_SPLIT_WS(*p))p++;
  while(p<e){
    const char*start=p;
    while(p<e&&!SP_SPLIT_WS(*p))p++;
    size_t n=p-start;
    sp_str_piece(a,s,start,n);
    while(p<e&&SP_SPLIT_WS(*p))p++;
  }
  return a;
}
/* Whitespace-mode split with an explicit limit. A single-space separator is
   special in Ruby: it skips leading whitespace and collapses separator runs,
   including when the separator comes from a variable or a limit is present.
   Positive limits preserve the unsplit remainder; negative limits retain a
   trailing empty field. */
sp_StrArray*sp_str_split_ws_limit(const char*s,sp_int n){if(!s)sp_nil_recv("split");sp_split_limit_chk(n);
  if(n==0)return sp_str_split_ws(s);
  SP_GC_ROOT_STR(s);
  sp_StrArray*a=sp_StrArray_new();
  SP_GC_ROOT(a);
  const char*e=s+sp_str_byte_len(s);
  if(e==s)return a;
  if(n==1){sp_str_piece(a,s,s,(size_t)(e-s));return a;}
  sp_str_check_valid(s);
  const char*p=s;
  while(p<e&&SP_SPLIT_WS(*p))p++;
  if(p==e){sp_str_piece(a,s,p,0);return a;}
  sp_int k=0;
  while(p<e){
    const char*start=p;
    while(p<e&&!SP_SPLIT_WS(*p))p++;
    sp_str_piece(a,s,start,(size_t)(p-start));
    k++;
    const char*sep_start=p;
    while(p<e&&SP_SPLIT_WS(*p))p++;
    if(p==e){if(p>sep_start&&(n<0||(n>0&&k<n)))sp_str_piece(a,s,p,0);break;}
    if(n>0&&k==n-1){sp_str_piece(a,s,p,(size_t)(e-p));break;}
  }
  return a;
}
#undef SP_SPLIT_WS
/* A String pattern that is broken UTF-8 makes no Regexp: CRuby's RegexpError, with the pattern as Regexp#inspect
   writes it */
static SP_NORETURN SP_COLD void sp_str_scan_bad_pattern(const char *pat) {
  SP_GC_ROOT_STR(pat);
  size_t n = sp_str_byte_len(pat), k = 0;
  char *out = sp_str_alloc_raw(n * 4 + 12);
  for (size_t i = 0; i < n; ) {
    unsigned char ch = (unsigned char)pat[i];
    uint32_t cp = 0;
    int w = sp_utf8_valid_len((const unsigned char *)pat + i, n - i);   /* (0 for ASCII and for a broken byte) */
    if (w) sp_utf8_decode(pat + i, &cp);
    if (ch == '\\' && i + 1 < n && pat[i + 1]) {   /* (a NUL would end the message: it is written \x00) */
      int e = sp_utf8_valid_len((const unsigned char *)pat + i + 1, n - i - 1);
      out[k++] = pat[i++];
      if (!e) e = 1;
      memcpy(out + k, pat + i, (size_t)e); k += (size_t)e; i += (size_t)e;
    }
    else if (ch == '/') { out[k++] = '\\'; out[k++] = '/'; i++; }
    else if (w > 1) { k += (size_t)snprintf(out + k, 12, cp > 0xffff ? "\\u{%X}" : "\\u%04X", (unsigned)cp); i += (size_t)w; }
    else if (ch >= 0x7f || (ch < 0x20 && !(ch >= '\t' && ch <= '\r'))) { snprintf(out + k, 5, "\\x%02X", ch); k += 4; i++; }
    else { out[k++] = (char)ch; i++; }
  }
  out[k] = 0;
  sp_str_set_len(out, k);
  sp_raise_cls("RegexpError", sp_sprintf("invalid multibyte character: /%s/", out));
}
/* What scan asks of a String pattern and of the String ahead of the search */
void sp_str_scan_check(const char *s, const char *pat) {
  if (!sp_str_is_binary(pat) && !sp_str_valid_encoding(pat)) sp_str_scan_bad_pattern(pat);
  sp_str_check_valid(s);
  sp_str_check_compatible_encoding(s, pat);
}
/* ...and of a pattern the block may have changed, ahead of each later search: 0 for one broken since, which is found
   nowhere */
sp_bool sp_str_scan_recheck(const char *s, const char *pat) {
  if (sp_str_is_ascii7(pat)) return 1;
  sp_str_check_compatible_encoding(s, pat);
  return sp_str_is_binary(pat) || sp_str_valid_encoding(pat);
}
/* String-pattern String#scan. Regexp scans use sp_re_scan; this path handles
   a String argument, returning non-overlapping literal matches. The empty
   pattern matches at every UTF-8 character boundary, including both ends. */
sp_StrArray*sp_str_scan(const char*s,const char*pat){if(!s)sp_nil_recv("scan");
  SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(pat);
  sp_StrArray*a=sp_StrArray_new();SP_GC_ROOT(a);
  if(!pat)sp_raise_cls("TypeError","wrong argument type nil (expected Regexp)");
  sp_str_scan_check(s,pat);
  size_t pl=sp_str_byte_len(pat);const char*pe=s+sp_str_byte_len(s);
  /* `$~` is the last match, or nil when there was none */
  if(pl==0){
    const char*p=s;
    for(;;){sp_str_piece(a,s,p,0);if(p>=pe)break;p+=sp_str_is_binary(s)?1:sp_utf8_advance(p);}
    if(sp_re_track_last)sp_re_set_lit_match(s,(sp_int)(p-s),(sp_int)(p-s));
    return a;
  }
  const char*p=s,*f,*last=NULL;
  while((f=sp_bytestr(p,(size_t)(pe-p),pat,pl))!=NULL){sp_str_piece(a,s,f,pl);last=f;p=f+pl;}
  if(sp_re_track_last){if(last)sp_re_set_lit_match(s,(sp_int)(last-s),(sp_int)(last-s+pl));else sp_re_clear_last_match();}
  return a;
}
/* `s.index(sub)` -- leftmost occurrence; returns a codepoint offset (not a
   byte offset), or -1 if not found. */
/* The characters from `from` up to `to` inside s, and the byte offset of
   character n: one unit per byte for BINARY and US-ASCII, whatever its bytes
   spell in UTF-8, so `"\xC3\xA9\xFF".b.index("\xFF".b)` is 2 (#5535). */
static sp_int sp_str_units_between(const char *s, const char *from, const char *to) {
  if (sp_str_is_ascii7(s) || sp_str_encoding_mode_of(s) != SP_STR_UTF8) return (sp_int)(to - from);
  if (to <= from) return 0;
  return sp_str_count_chars(from, (size_t)(to - from));
}
static size_t sp_str_unit_offset(const char *s, sp_int n) {
  return (sp_str_is_ascii7(s) || sp_str_encoding_mode_of(s) != SP_STR_UTF8) ? (size_t)n : sp_utf8_byte_offset(s, n);
}
sp_int sp_str_index(const char*s,const char*sub){if(!s)sp_nil_recv("index");if(!sub)sp_raise_cls("TypeError","no implicit conversion of nil into String");const char*f=sp_bytestr(s,sp_str_byte_len(s),sub,sp_str_byte_len(sub));if(!f)return -1;return sp_str_units_between(s,s,f);}
/* Issue #758: NULL guard + bound the start so a negative result from
   sp_str_index doesn't underflow the source pointer. */
sp_int sp_str_index_from(const char*s,const char*sub,sp_int start){if(!s)sp_nil_recv("index");sp_int cl=sp_str_length(s);if(start<0)start+=cl;if(start<0)return -1;if(start>cl)return -1;size_t boff=sp_str_unit_offset(s,start);const char*f=sp_bytestr(s+boff,sp_str_byte_len(s)-boff,sub,sp_str_byte_len(sub));if(!f)return -1;return start+sp_str_units_between(s,s+boff,f);}
/* `s.rindex(sub)` -- rightmost occurrence of sub; returns a codepoint
   offset, or -1 if not found. Empty sub matches at the end. */
sp_int sp_str_rindex(const char *s, const char *sub) {
  if (!s) sp_nil_recv("rindex");
  if (!sub) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  size_t sl = sp_str_byte_len(sub);
  if (sl == 0) return sp_str_length(s);
  const char *last = sp_rbytestr(s, sp_str_byte_len(s), sub, sl);
  return last ? sp_str_units_between(s, s, last) : -1;
}
/* `s.rindex(sub, pos)` -- rightmost occurrence at or before codepoint pos.
   Negative pos counts back from the char length; nil on miss. */
sp_oint sp_str_rindex_from(const char *s, const char *sub, sp_int pos) {
  if (!s) sp_nil_recv("rindex");
  if (!sub) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  sp_int cl = sp_str_length(s);
  if (pos < 0) pos += cl;
  if (pos < 0) return sp_oint_nil();
  size_t sl = sp_str_byte_len(sub);
  if (sl == 0) return sp_oint_of(pos < cl ? pos : cl);
  size_t hn = sp_str_byte_len(s);
  if (sl > hn) return sp_oint_nil();
  size_t boff = pos < cl ? sp_str_unit_offset(s, pos) : hn;
  /* The offset bounds the start of a match. Leave room for the needle. */
  size_t limit = boff <= hn - sl ? boff + sl : hn;
  const char *last = sp_rbytestr(s, limit, sub, sl);
  return last ? sp_oint_of(sp_str_units_between(s, s, last)) : sp_oint_nil();
}
/* byteindex/byterindex: like index/rindex but the result and the start/pos
   arguments are BYTE offsets, not codepoint indices. Byte-oriented throughout
   (sp_bytestr), so no utf8 walk is needed. nil on miss. */
static int sp_str_byte_needle_ok(const char *s, const char *sub) {
  sp_str_check_compatible_encoding(s, sub);
  return sp_str_valid_encoding(sub);
}
sp_oint sp_str_byteindex(const char*s,const char*sub){if(!s)sp_nil_recv("byteindex");if(!sub)sp_raise_cls("TypeError","no implicit conversion of nil into String");if(!sp_str_byte_needle_ok(s,sub))return sp_oint_nil();const char*f=sp_bytestr(s,sp_str_byte_len(s),sub,sp_str_byte_len(sub));return f?sp_oint_of((sp_int)(f-s)):sp_oint_nil();}
sp_oint sp_str_byteindex_from(const char*s,const char*sub,sp_int start){if(!s)sp_nil_recv("byteindex");if(!sub)sp_raise_cls("TypeError","no implicit conversion of nil into String");sp_int bl=(sp_int)sp_str_byte_len(s);if(start<0)start+=bl;if(start<0||start>bl)return sp_oint_nil();sp_str_byte_pos_check(s,bl,start);if(!sp_str_byte_needle_ok(s,sub))return sp_oint_nil();const char*f=sp_bytestr(s+start,(size_t)(bl-start),sub,sp_str_byte_len(sub));return f?sp_oint_of((sp_int)(f-s)):sp_oint_nil();}
sp_oint sp_str_byterindex(const char *s, const char *sub) {
  if (!s) sp_nil_recv("byterindex");
  if (!sub) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  if (!sp_str_byte_needle_ok(s, sub)) return sp_oint_nil();
  const char *last = sp_rbytestr(s, sp_str_byte_len(s), sub, sp_str_byte_len(sub));
  return last ? sp_oint_of((sp_int)(last - s)) : sp_oint_nil();
}
sp_oint sp_str_byterindex_from(const char *s, const char *sub, sp_int pos) {
  if (!s) sp_nil_recv("byterindex");
  if (!sub) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  sp_int bl = (sp_int)sp_str_byte_len(s);
  if (pos < 0) pos += bl;
  if (pos < 0) return sp_oint_nil();
  if (pos > bl) pos = bl;
  sp_str_byte_pos_check(s, bl, pos);
  if (!sp_str_byte_needle_ok(s, sub)) return sp_oint_nil();
  size_t sl = sp_str_byte_len(sub);
  size_t hn = (size_t)bl, boff = (size_t)pos;
  if (sl > hn) return sp_oint_nil();
  size_t limit = boff <= hn - sl ? boff + sl : hn;
  const char *last = sp_rbytestr(s, limit, sub, sl);
  return last ? sp_oint_of((sp_int)(last - s)) : sp_oint_nil();
}
/* start/len are codepoint indices/counts. */
/* The String a one-byte character c reads as: a BINARY string's own, or the
   shared one-character String, which costs no allocation; NULL for NUL,
   which the caller allocates. */
static const char *sp_char_one(unsigned char c, int bin) {
  if (bin) return sp_bin_char(c);
  if (c == 0) return NULL;
#if !SP_STR_CHAR_CACHE
  return NULL;   /* the caller allocates */
#else
  return &sp_char_cache[c][1];
#endif
}
/* `s[start, len]` char-indexed slice (UTF-8 aware). Negative start counts
   back from the char length. CRuby's nil contract: start past the length
   (or before -length) and a negative len return NULL; start == length and
   len == 0 return "". A single-char ASCII result aliases the per-process
   sp_char_cache so common indexing avoids an allocation. */
/* Shared char-indexed slice body. When exact_cl is 1, cl is guaranteed to be
   s's current character length (no intervening to_int mutation). */
static const char *sp_str_sub_range_impl(const char *s, sp_int cl, sp_int start, sp_int len, int exact_cl) {
  if (start < 0) start += cl;
  if (start < 0 || start > cl || len < 0) return NULL;
  if (start == cl || len == 0)
    return sp_str_empty_slice(s);
  if (len > cl - start) len = cl - start;
  size_t blen_total;
  uint32_t flags = sp_str_fixed_width_flags(s, &blen_total);
  int fixed = flags != 0;
  int bin = fixed ? ((flags & SP_STR_SIZE_BINARY) != 0) : sp_str_is_binary(s);
  int a7 = (flags & SP_STR_SIZE_ASCII7) != 0 || sp_str_is_ascii7(s);
  if (!fixed) {
    blen_total = sp_str_byte_len(s);
    if (bin || sp_str_ascii_name(s)) fixed = 1;
  }
  size_t boff = fixed ? ((size_t)start < blen_total ? (size_t)start : blen_total)
                      : sp_utf8_byte_offset(s, start);
  if (!fixed && sp_str_is_ascii7(s)) { fixed = 1; a7 = 1; }
  size_t bend;
  if (fixed) {
    bend = (size_t)len >= blen_total - boff ? blen_total : boff + (size_t)len;
  } else {
    sp_int cached_cl = -1;
    int valid_cached = sp_str_lcache_valid_cl(s, &cached_cl);
    if (len == cl - start && (exact_cl || (valid_cached && cached_cl == cl))) {
      bend = blen_total;
    } else if ((size_t)cl < blen_total && valid_cached) {
      bend = boff + sp_utf8_valid_byte_offset(s + boff, blen_total - boff, len);
    } else {
      size_t bp = boff;
      sp_int rem = len;
      while (rem > 0 && bp < blen_total) {
        while (rem >= 8 && blen_total - bp >= 8) {
          uint64_t w;
          memcpy(&w, s + bp, sizeof(w));
          if (w & 0x8080808080808080ULL) break;
          bp += 8;
          rem -= 8;
        }
        if (rem <= 0 || bp >= blen_total) break;
        bp += sp_utf8_unit_len(s + bp, blen_total - bp);
        rem--;
      }
      bend = bp > blen_total ? blen_total : bp;
    }
  }
  size_t blen = bend - boff;
  if (SP_UNLIKELY(sp_str_ascii_name(s))) return sp_str_substr(s, (sp_int)boff, (sp_int)blen);
  if (len == 1 && blen == 1) {
    const char *one = sp_char_one((unsigned char)s[boff], bin);
    if (one) return one;
  }
  char *r = sp_str_alloc(blen);
  memcpy(r, s + boff, blen);
  if (bin) sp_str_mark_binary(r);
  if (a7 || blen == 0) sp_str_mark_ascii7(r);
  return r;
}
const char *sp_str_sub_range(const char *s, sp_int start, sp_int len) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("[]");
  size_t fb;
  sp_int cl = sp_str_fixed_width(s, &fb) ? (sp_int)fb : sp_str_length(s);
  return sp_str_sub_range_impl(s, cl, start, len, 1);
}
/* Single-character `s[i]`. Returns NULL on out-of-bounds so the caller can
   yield CRuby's `"hello"[20] -> nil`. Byte-indexed text (BINARY, or proved
   7-bit) reads the byte at i: counting its characters and slicing one out
   (sp_str_sub_range) was most of a scanning loop's `s[i]`. */
const char *sp_str_char_at_or_nil(const char *s, sp_int index) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("[]");
  size_t length;
  uint32_t flags = sp_str_fixed_width_flags(s, &length);
  if (flags) {
    sp_int n = (sp_int)length;
    if (index < 0) index += n;
    if (index < 0 || index >= n) return NULL;
    if (SP_UNLIKELY(sp_str_ascii_name(s))) return sp_str_substr(s, index, 1);
    const char *one = sp_char_one((unsigned char)s[index], (flags & SP_STR_SIZE_BINARY) != 0);
    if (one) return one;
  } else {
    sp_int n = sp_str_length(s);
    if (index < 0) index += n;
    if (index < 0 || index >= n) return NULL;
  }
  return sp_str_sub_range(s, index, 1);
}
/* The width in bytes of the character at byte `at` of s, which ends at
   byte blen: one on a BINARY string, as #chars counts. */
size_t sp_str_char_width(const char*s,size_t blen,size_t at){
  if (at >= blen) return 0;
  return sp_str_is_binary(s) ? 1 : sp_utf8_unit_len(s + at, blen - at);
}
/* The bytes putc writes of s, of blen bytes in all: its first character, one byte of a US-ASCII String */
size_t sp_str_putc_len(const char *s, size_t blen) {
  return blen && sp_str_ascii_name(s) ? 1 : sp_str_char_width(s, blen, 0);
}
/* each_char's step: the character at byte *at of s, and *at moved past it.
   Walking by byte keeps the loop linear; indexing the i-th character counted
   from the start of the string on every turn once a multibyte character made
   it not fixed width. The result is what s[i] answers for that character. */
const char*sp_str_char_step(const char*s,size_t blen,size_t*at){
  SP_GC_ROOT_STR(s);
  int ascii = sp_str_ascii_name(s);
  size_t off = *at, n = ascii && off < blen ? 1 : sp_str_char_width(s, blen, off);
  *at = off + n;
  int bin = sp_str_is_binary(s);
  unsigned char c = (unsigned char)s[off];
  if (n == 1 && !ascii) { const char *one = sp_char_one(c, bin); if (one) return one; }
  char *r = sp_str_alloc_raw(n + 1);
  memcpy(r, s + off, n); r[n] = 0;
  sp_str_set_len(r, n);
  if (bin) sp_str_mark_binary(r);
  else if (ascii) sp_str_apply_encoding(r, SP_STR_US_ASCII);
  if (n == 1 && c < 0x80) sp_str_mark_ascii7(r);
  return r;
}
const char *sp_str_sub_range_len(const char *s, sp_int cl, sp_int start, sp_int len) {
  SP_GC_ROOT_STR(s);
  return sp_str_sub_range_impl(s, cl, start, len, 0);
}
const char *sp_str_sub_range_r(const char *s, sp_int start, sp_int end_, sp_int excl) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("[]");
  sp_int cl = sp_str_length(s);
  if (end_ < 0) end_ += cl;
  if (start < 0) start += cl;
  if (start < 0) return NULL;
  if (end_ >= cl) { end_ = cl; excl = 1; }
  sp_int n = end_ - start + (excl ? 0 : 1);
  if (n < 0) n = 0;
  return sp_str_sub_range_impl(s, cl, start, n, 1);
}
const char*sp_str_sub_range_len_r(const char*s,sp_int cl,sp_int start,sp_int end_,sp_int excl){SP_GC_ROOT_STR(s);if(end_<0)end_+=cl;if(start<0)start+=cl;if(start<0)return NULL;if(end_>=cl){end_=cl;excl=1;}sp_int n=end_-start+(excl?0:1);if(n<0)n=0;return sp_str_sub_range_len(s,cl,start,n);}
static inline void sp_reverse_bytes(char *r, const char *s, size_t bl) {
  const char *src = s + bl;
  char *dst = r;
  while (bl >= 8) {
    src -= 8;
    uint64_t w;
    memcpy(&w, src, sizeof(w));
    w = SP_BSWAP64(w);
    memcpy(dst, &w, sizeof(w));
    dst += 8;
    bl -= 8;
  }
  while (bl > 0) {
    *dst++ = *--src;
    bl--;
  }
}
/* walks by INDEX to the header length: `while(*p)` stopped at an embedded NUL
   and reversed only the prefix */
const char *sp_str_reverse(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("reverse");
  size_t bl = sp_str_byte_len(s);
  int bin = sp_str_is_binary(s);
  int a7 = bin ? sp_str_is_ascii7(s) : sp_str_check_ascii(s, bl);
  char *r = sp_str_alloc(bl);
  int ascii = sp_str_ascii_name(s);
  if (bin || a7 || ascii) {
    sp_reverse_bytes(r, s, bl);
    if (bin) sp_str_mark_binary(r);
    else if (ascii) sp_str_apply_encoding(r, SP_STR_US_ASCII);
    if (a7 || bl == 0) sp_str_mark_ascii7(r);
    return r;
  }
  size_t end = bl;
  for (size_t i = 0; i < bl;) {
    size_t cn = sp_utf8_unit_len(s + i, bl - i);
    end -= cn;
    memcpy(r + end, s + i, cn);
    i += cn;
  }
  return r;
}
/* Character walks decode actual UTF-8, even when a byte translation
   preserved a coderange that disagrees with the bytes. */
static int sp_str_set_ascii(const char *s) {
  size_t bl = sp_str_byte_len(s);
  if (sp_bytes_all_ascii(s, bl)) return 1;
  sp_int chars;
  int ascii;
  if (!sp_utf8_validate_count((const unsigned char *)s, bl, &chars, &ascii))
    sp_raise_cls("ArgumentError", SPL("invalid byte sequence in UTF-8"));
  return 0;
}
/* A seven-bit set takes the receiver's encoding, even if a byte-table
   translation left a high byte in it. Decode its actual bytes in that
   encoding. squeeze can walk a US-ASCII receiver byte by byte. */
static void sp_str_filter_check(const char *s, const char **sets, sp_int n, int squeeze) {
  int mode = sp_str_encoding_mode_of(s);
  int s_ascii = !squeeze && mode == SP_STR_US_ASCII ? sp_str_ascii_only(s) : -1;
  int invalid = s_ascii == 0;
  for (sp_int i = 0; i < n; i++) {
    const char *set = sets[i];
    if (!set) continue;
    int other = sp_str_encoding_mode_of(set);
    if (other != mode) {
      if (sp_str_ascii_only(set)) other = mode;
      else {
        if (s_ascii < 0) s_ascii = sp_str_ascii_only(s);
        if (!s_ascii) sp_str_enc_mismatch(mode, other);
      }
    }
    if (other == SP_STR_US_ASCII && sp_str_high_bytes(set)) invalid = 1;
    if (other == SP_STR_UTF8) sp_str_set_ascii(set);
  }
  if (invalid) sp_raise_cls("ArgumentError", SPL("invalid byte sequence in US-ASCII"));
  if (mode == SP_STR_UTF8) sp_str_check_valid(s);
}
sp_int sp_str_count_n(const char *s, const char **chars, sp_int n) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("count");
  if (n <= 0) return 0;
  sp_str_filter_check(s, chars, n, 0);
  int bin = sp_str_is_binary(s);
  int single = n == 1 && chars[0] && sp_str_byte_len(chars[0]) == 1 && (unsigned char)chars[0][0] < 128;
  int bytes = bin || single || sp_str_set_ascii(s);
  sp_cset_multi cm;
  sp_cset_multi_init(&cm, bin, chars, n);
  size_t bl = sp_str_byte_len(s);
  sp_int c = 0;
  /* ASCII bytes never occur inside valid UTF-8 multibyte characters.
     For short strings, decoding costs less than checking the upper table. */
  if (bytes ||
      (bl >= 16 && !cm.hi_possible && !memchr(cm.tab + 128, 1, 128))) {
    for (size_t i = 0; i < bl; i++) c += cm.tab[(unsigned char)s[i]];
  } else {
    const char *p = s, *end = s + bl;
    while (p < end) {
      uint32_t cp;
      p += sp_utf8_decode(p, &cp);
      if (cp < 256) c += cm.tab[cp];
      else if (sp_cset_multi_has_hi(&cm, cp)) c++;
    }
  }
  sp_cset_multi_free(&cm);
  return c;
}
sp_int sp_str_count(const char *s, const char *chars) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(chars);
  if (!s) sp_nil_recv("count");
  if (!chars) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  return sp_str_count_n(s, &chars, 1);
}
/* The codepoints walked to the recorded byte length, as sp_str_chars walks:
   BINARY and US-ASCII use byte values, and a NUL is a character like any other.
   String#codepoints with a block yields these. A UTF-8 String's broken
   byte sequence is CRuby's ArgumentError, "invalid byte sequence in UTF-8",
   where the walk reaches it. */
sp_IntArray *sp_str_codepoints_all(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("codepoints");
  size_t bl = sp_str_byte_len(s);
  if (sp_str_encoding_mode_of(s) != SP_STR_UTF8 || sp_str_check_ascii(s, bl)) {
    if (bl > SIZE_MAX / sizeof(sp_int)) sp_oom_die();
    sp_IntArray *a = sp_IntArray_new_fresh((sp_int)bl);
    sp_int *d = a->data;
    for (size_t i = 0; i < bl; i++) d[i] = (sp_int)(unsigned char)s[i];
    return a;
  }
  sp_int cl = 0;
  if (!sp_str_lcache_valid_cl(s, &cl)) {
    int valid = 0;
    cl = sp_str_measure(s, &valid);
    if (!valid) sp_raise_cls("ArgumentError", SPL("invalid byte sequence in UTF-8"));
  }
  size_t nchars = (size_t)cl;
  if (nchars > SIZE_MAX / sizeof(sp_int)) sp_oom_die();
  sp_IntArray *a = sp_IntArray_new_fresh((sp_int)nchars);
  sp_int *d = a->data;
  sp_int len = 0;
  const char *p = s, *end = s + bl;
  while (p < end) {
    uint32_t cp;
    int n;
    if ((unsigned char)*p < 0x80) {
      cp = (unsigned char)*p;
      n = 1;
    } else {
      n = sp_utf8_decode(p, &cp);
    }
    d[len++] = (sp_int)cp;
    p += n;
  }
  return a;
}
sp_IntArray*sp_str_codepoints(const char*s){return sp_str_codepoints_all(s);}
/* The same for a block's walk: CRuby yields what comes before a broken byte
   sequence and raises on reaching it, so the walk ends in a -1 there, which
   sp_codepoints_walk_at raises for. */
sp_IntArray *sp_str_codepoints_to_broken(const char *s) {
  SP_GC_ROOT_STR(s);
  if (sp_str_ascii_name(s) || sp_str_valid_encoding(s)) return sp_str_codepoints_all(s);
  sp_IntArray *a = sp_IntArray_new(); SP_GC_ROOT(a);
  const char *p = s, *end = s + sp_str_byte_len(s);
  while (p < end) {
    uint32_t cp;
    if ((unsigned char)*p >= 0x80 && !sp_utf8_valid_len((const unsigned char *)p, (size_t)(end - p))) {
      sp_IntArray_push(a, -1);
      break;
    }
    p += sp_utf8_decode(p, &cp);
    sp_IntArray_push(a, (sp_int)cp);
  }
  return a;
}
static sp_StrArray *sp_str_arr_new_cap(sp_int cap) {
  sp_StrArray *a = sp_StrArray_new();
  if (cap > SP_STRARR_INLINE) {
    if ((uintmax_t)cap > SIZE_MAX / sizeof(sp_strelem)) sp_oom_die();
    sp_strelem *d = (sp_strelem *)sp_pl_alloc(sizeof(sp_strelem) * (size_t)cap);
    if (!d) sp_oom_die();
    a->data = d;
    a->cap = cap;
    sp_gc_hdr *h = (sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr));
    h->size += sizeof(sp_strelem) * (size_t)cap;
    sp_gc_bytes_add(sizeof(sp_strelem) * (size_t)cap);
  }
  return a;
}
/* walk to the recorded byte length rather than to the first NUL: a NUL is an
   ordinary one-byte character and the characters after it are real (#3473) */
sp_StrArray *sp_str_chars(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("chars");
  int binary = sp_str_is_binary(s);
  size_t bl = sp_str_byte_len(s);
  int a7 = binary ? sp_str_is_ascii7(s) : sp_bytes_all_ascii(s, bl);
  int ascii = sp_str_ascii_name(s);
  sp_int nchars = (binary || a7 || ascii) ? (sp_int)bl : sp_str_length(s);
  sp_StrArray *a = sp_str_arr_new_cap(nchars);
  SP_GC_ROOT(a);
  const char *end = s + bl;
  if (binary || a7 || ascii) {
    for (const char *p = s; p < end; p++) {
      sp_String *ch = binary ? sp_String_from_cbinstr(p, 1) : sp_String_new_inline_len(p, 1);
      ch->ascii_name = ascii;
      if (a7) sp_fd_mark_ascii7(ch);
      sp_StrArray_push_e(a, ch);
    }
  } else {
    for (const char *p = s; p < end;) {
      size_t width = sp_utf8_unit_len(p, (size_t)(end - p));
      sp_String *ch = sp_String_new_inline_len(p, (int64_t)width);
      sp_StrArray_push_e(a, ch);
      p += width;
    }
  }
  return a;
}
/* Build 256-entry lookup tables for tr / tr_s preserving CRuby's last-match-wins
   for duplicate chars in from. Returns 1 when every input byte in the active domain
   maps 1-to-1 to a single output byte in map[256]. */
static int sp_tr_build_tables(const uint32_t *fcps, size_t fn, int negate,
                              const uint32_t *tcps, size_t tn, int bin, int byte_input, int squeeze,
                              uint8_t hit[256], uint32_t rep256[256],
                              uint8_t map[256], size_t *hi_from_count) {
  size_t hi = 0;
  if (!negate) {
    memset(hit, 0, 256);
    for (size_t j = 0; j < fn; j++) {
      uint32_t c = fcps[j];
      if (c < 256) {
        hit[c] = 1;
        if (tn > 0) rep256[c] = j < tn ? tcps[j] : tcps[tn - 1];
      } else {
        hi++;
      }
    }
  } else {
    memset(hit, 1, 256);
    for (size_t j = 0; j < fn; j++) {
      if (fcps[j] < 256) hit[fcps[j]] = 0;
      else hi++;
    }
    if (tn > 0) {
      uint32_t last = tcps[tn - 1];
      for (size_t c = 0; c < 256; c++) rep256[c] = last;
    }
  }
  *hi_from_count = hi;
  if (tn == 0 || !byte_input || (!bin && hi)) return 0;
  /* A complemented tr on a seven-bit receiver truncates the replacement
     to a byte and keeps the coderange. A later tr can index all 256 slots
     even when the receiver still reports seven-bit. */
  int byte_complement = negate && !squeeze;
  for (size_t c = 0; c < 256; c++) {
    if (!hit[c]) {
      map[c] = (uint8_t)c;
    } else {
      uint32_t rc = rep256[c];
      if (!bin && !byte_complement && rc >= 0x80) return 0;
      map[c] = (uint8_t)rc;
    }
  }
  return 1;
}
/* Open-addressed hash table for non-ASCII (cp >= 256) tr / tr_s mappings.
   cp == 0 is the empty sentinel (all keys are >= 256). Overwriting on duplicate
   key preserves CRuby's last-match-wins semantics. */
typedef struct { uint32_t cp; uint32_t rep; } sp_tr_hi_ent;
#define SP_TR_HI_INLINE_CAP 256
typedef struct {
  sp_tr_hi_ent *tab;
  size_t mask;
  sp_tr_hi_ent inline_tab[SP_TR_HI_INLINE_CAP];
} sp_tr_hi_map;

static inline size_t sp_tr_hi_slot(uint32_t cp, size_t mask) {
  uint32_t h = cp;
  h ^= h >> 16;
  h *= 0x7feb352du;
  h ^= h >> 15;
  return (size_t)h & mask;
}

static int sp_tr_hi_map_init(sp_tr_hi_map *m, const uint32_t *fcps, size_t fn,
                             const uint32_t *tcps, size_t tn, size_t hi_cnt) {
  if (hi_cnt > SIZE_MAX / 2) return 0;
  size_t cap = 32;
  while (cap < hi_cnt * 2) {
    if (cap > SIZE_MAX / 2) return 0;
    cap <<= 1;
  }
  if (cap <= SP_TR_HI_INLINE_CAP) {
    memset(m->inline_tab, 0, cap * sizeof(sp_tr_hi_ent));
    m->tab = m->inline_tab;
  } else {
    if (cap > SIZE_MAX / sizeof(sp_tr_hi_ent)) return 0;
    m->tab = (sp_tr_hi_ent *)calloc(cap, sizeof(sp_tr_hi_ent));
    if (!m->tab) return 0;
  }
  m->mask = cap - 1;
  for (size_t j = 0; j < fn; j++) {
    uint32_t c = fcps[j];
    if (c < 256) continue;
    uint32_t r = tn > 0 ? (j < tn ? tcps[j] : tcps[tn - 1]) : 0;
    size_t slot = sp_tr_hi_slot(c, m->mask);
    while (m->tab[slot].cp != 0 && m->tab[slot].cp != c)
      slot = (slot + 1) & m->mask;
    m->tab[slot].cp = c;
    m->tab[slot].rep = r;
  }
  return 1;
}

static inline void sp_tr_hi_map_free(sp_tr_hi_map *m) {
  if (m->tab && m->tab != m->inline_tab) free(m->tab);
}

static inline int sp_tr_hi_lookup(const sp_tr_hi_map *m, uint32_t cp, uint32_t *rep_out) {
  size_t slot = sp_tr_hi_slot(cp, m->mask);
  for (;;) {
    uint32_t k = m->tab[slot].cp;
    if (k == cp) { *rep_out = m->tab[slot].rep; return 1; }
    if (k == 0) return 0;
    slot = (slot + 1) & m->mask;
  }
}
/* Filter bytes of `s` (length `bl`) dropping those where `drop[b] != 0`,
   allocating an exact-sized result. Caller must root `s` across allocation. */
static char *sp_str_filter_bytes(const char *s, size_t bl, const uint8_t drop[256], int bin, int a7) {
  char *r;
  size_t out_len;
  if (bl <= 1024) {
    char sb[1024];
    size_t n = 0;
    for (size_t i = 0; i < bl; i++) {
      unsigned char b = (unsigned char)s[i];
      if (!drop[b]) sb[n++] = (char)b;
    }
    out_len = n;
    r = sp_str_alloc(n);
    if (n) memcpy(r, sb, n);
  } else {
    size_t keep = 0;
    for (size_t i = 0; i < bl; i++) keep += !drop[(unsigned char)s[i]];
    out_len = keep;
    r = sp_str_alloc(keep);
    size_t n = 0;
    for (size_t i = 0; i < bl; i++) {
      unsigned char b = (unsigned char)s[i];
      if (!drop[b]) r[n++] = (char)b;
    }
  }
  if (bin) sp_str_mark_binary(r);
  if (a7 || out_len == 0) sp_str_mark_ascii7(r);
  return r;
}
/* Did the last tr / tr_s find a character of its set in the receiver? tr!
   and tr_s! answer self then, even where every one maps to itself (CRuby's
   tr_trans `modify`), which the result's bytes cannot tell. */
SP_TLS int sp_str_tr_hit;
/* tr_s over one-byte characters: a run of translated bytes that maps to one
   byte is written once. Answers the length, and writes when `dst` is given. */
static inline size_t sp_tr_squeeze_bytes(const char *s, size_t bl, const uint8_t hit[256],
                                         const uint8_t map[256], char *dst, int *any) {
  size_t n = 0;
  int last = -1, found = 0;   /* the last byte written, when it was a translated one */
  for (size_t i = 0; i < bl; i++) {
    unsigned char b = (unsigned char)s[i];
    if (hit[b]) {
      found = 1;
      b = map[b];
      if ((int)b == last) continue;
      last = (int)b;
    }
    else last = -1;
    if (dst) dst[n] = (char)b;
    n++;
  }
  *any |= found;
  return n;
}
/* The translation tables of an ASCII pair of sets, kept for the calls after
   it: a call site passes the same pair each time, literal or not, and decoding
   both sets and filling 256 entries costs more than translating a short
   receiver. An ASCII set reads the same in a BINARY String as in a UTF-8 one,
   so an entry serves both; it is built for all 256 bytes. Keyed on the
   sets' bytes, a few entries per thread. */
#define SP_TR_KEPT_N 4
#define SP_TR_KEPT_KEY 64
typedef struct {
  uint8_t used, has_to, flen, tlen;
  char key[SP_TR_KEPT_KEY];
  uint8_t hit[256], map[256];
} sp_tr_kept;
static SP_TLS sp_tr_kept sp_tr_kept_tab[SP_TR_KEPT_N];
/* The kept tables of from and to, made now if need be; NULL for a pair that is
   not ASCII, too long to keep, or whose set is invalid (the full path raises) */
static const sp_tr_kept *sp_tr_kept_tables(const char *from, size_t fbl, const char *to, size_t tbl) {
  if (fbl + tbl > SP_TR_KEPT_KEY || !sp_bytes_all_ascii(from, fbl) || !sp_bytes_all_ascii(to, tbl)) return NULL;
  unsigned h = (unsigned)(fbl * 5 + tbl + (fbl ? (unsigned char)from[fbl - 1] : 0) + (tbl ? 3u * (unsigned char)to[tbl - 1] : 0));
  sp_tr_kept *k = &sp_tr_kept_tab[h & (SP_TR_KEPT_N - 1)];
  if (k->used && k->flen == fbl && k->tlen == tbl && !memcmp(k->key, from, fbl) && !memcmp(k->key + fbl, to, tbl))
    return k;
  int negate = (fbl > 1 && from[0] == '^');
  uint32_t fstack[256], tstack[256], rep256[256];
  size_t fn = 0, tn = 0, hi = 0;
  int err = 0;
  uint32_t *fcps = sp_charset_decode_buf(from + negate, fbl - (size_t)negate, 1, fstack, 256, &fn, &err);
  if (err || !fcps) return NULL;
  uint32_t *tcps = sp_charset_decode_buf(to, tbl, 1, tstack, 256, &tn, &err);
  if (err || !tcps) {
    if (fcps != fstack) free(fcps);
    return NULL;
  }
  sp_tr_build_tables(fcps, fn, negate, tcps, tn, 1, 1, 0, k->hit, rep256, k->map, &hi);
  if (fcps != fstack) free(fcps);
  if (tcps != tstack) free(tcps);
  k->has_to = tn > 0;
  k->flen = (uint8_t)fbl;
  k->tlen = (uint8_t)tbl;
  memcpy(k->key, from, fbl);
  memcpy(k->key + fbl, to, tbl);
  k->used = 1;
  return k;
}
/* tr / tr_s of a receiver of one-byte characters whose every byte maps to one
   byte (hit and map), `any` what the caller already counts as a change */
static SP_INLINE const char *sp_tr_one_to_one(const char *s, size_t bl, const uint8_t hit[256], const uint8_t map[256],
                                              int squeeze, int bin, int sbin, int any, int negate) {
  char *r;
  size_t n = bl;
  unsigned observed = 0;
  if (!squeeze) {
    r = sp_str_alloc(bl);
    /* Complemented tr checks the original byte for the new coderange.
       Ordinary tr checks the mapped byte. */
    for (size_t i = 0; i < bl; i++) {
      unsigned b = (unsigned char)s[i];
      r[i] = (char)map[b];
      any |= hit[b];
      observed |= negate ? b : map[b];
    }
  } else if (bl <= 1024) {
    char sb[1024];
    n = sp_tr_squeeze_bytes(s, bl, hit, map, sb, &any);
    r = sp_str_alloc(n);
    if (n) memcpy(r, sb, n);
  } else {
    n = sp_tr_squeeze_bytes(s, bl, hit, map, NULL, &any);
    r = sp_str_alloc(n);
    sp_tr_squeeze_bytes(s, bl, hit, map, r, &any);
  }
  sp_str_tr_hit = any;
  int rbin = any ? bin : sbin;
  if (rbin) sp_str_mark_binary(r);
  if (!any) {
    if (sp_str_is_ascii7(s)) sp_str_mark_ascii7(r);
    else sp_str_born_owner(r)->valid_nonascii = sp_str_valid_nonascii(s);
  } else if (observed >= 128) {
    /* Associating a different encoding clears a non-seven-bit coderange. */
    if (rbin != sbin) sp_str_retag(sp_str_born_owner(r), rbin, sbin, 0);
    else sp_str_born_owner(r)->valid_nonascii = 1;
  } else if (!squeeze || !rbin || n == 0) sp_str_mark_ascii7(r);
  return r;
}
/* When tr_s changes encoding, even an unmatched byte counts as a
   change unless the receiver consists entirely of NULs. */
static int sp_tr_nonzero(const char *s, size_t len) {
  for (size_t i = 0; i < len; i++) if (s[i]) return 1;
  return 0;
}
/* tr, and tr_s when `squeeze`: one body, inlined into each with the flag a
   constant, so that neither tests it per character. */
static SP_INLINE const char *sp_str_tr_impl(const char *s, const char *from, const char *to, int squeeze) {
  sp_str_tr_hit = 0;
  if (!from || !to) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  size_t bl = sp_str_byte_len(s);
  if (!bl) return sp_str_dup(s);
  size_t fbl = sp_str_byte_len(from), tbl = sp_str_byte_len(to);
  int negate = (fbl > 1 && from[0] == '^');
  /* The source set selects the receiver's decoder. A replacement can
     change the output encoding without changing that decoder. */
  int sbin = sp_str_is_binary(s);
  int input_bin = sp_str_cat_mode(s, from) == SP_STR_BINARY;
  int output_bin = sp_str_cat_mode(s, to) == SP_STR_BINARY;
  int bin = input_bin == output_bin ? input_bin : sp_str_cat_mode(from, to) == SP_STR_BINARY;
  int s_a7 = sp_str_ascii_only(s);
  int byte_input = (squeeze || !tbl) ? ((input_bin && bin) || sp_bytes_all_ascii(s, bl)) : (bin || s_a7);
  if (!sbin) sp_str_check_valid(s);
  /* With an empty source tr never reads a replacement. tr_s still walks
     the receiver and can transcode unmatched characters. */
  if (!fbl && tbl && !squeeze && byte_input) return sp_str_dup(s);
  /* an ASCII pair over one-byte characters: the kept tables (no BINARY
     replacement then, so nothing counts as a change ahead) */
  if (fbl && byte_input && bin == sbin) {
    const sp_tr_kept *k = sp_tr_kept_tables(from, fbl, to, tbl);
    if (k && k->has_to) return sp_tr_one_to_one(s, bl, k->hit, k->map, squeeze, bin, sbin, 0, negate);
    if (k) {
      const char *r = sp_str_filter_bytes(s, bl, k->hit, bin, s_a7);
      sp_str_tr_hit = sp_str_byte_len(r) != bl;
      return r;
    }
  }
  if (!bin) {
    sp_str_set_ascii(from);
    if (fbl) sp_str_set_ascii(to);
  }
  uint32_t fstack[256], tstack[256];
  size_t fn = 0, tn = 0;
  int err = 0;
  uint32_t *fcps = sp_charset_decode_buf(from + negate, fbl - (size_t)negate, bin, fstack, 256, &fn, &err);
  if (err) sp_tr_raise_bad();
  uint32_t *tcps = sp_charset_decode_buf(to, fbl ? tbl : 0, bin, tstack, 256, &tn, &err);
  if (err) {
    if (fcps != fstack) free(fcps);
    sp_tr_raise_bad();
  }
  uint8_t hit[256], map[256];
  uint32_t rep256[256];
  size_t hi_from_count = 0;
  int one_to_one = sp_tr_build_tables(fcps, fn, negate, tcps, tn, bin, byte_input, squeeze, hit, rep256, map, &hi_from_count);
  int any = squeeze && tbl && bin != input_bin && sp_tr_nonzero(s, bl);
  if (one_to_one) {
    if (fcps != fstack) free(fcps);
    if (tcps != tstack) free(tcps);
    return sp_tr_one_to_one(s, bl, hit, map, squeeze, bin, sbin, any, negate);
  }
  if (!tbl && byte_input) {
    if (fcps != fstack) free(fcps);
    if (tcps != tstack) free(tcps);
    const char *r = sp_str_filter_bytes(s, bl, hit, sbin, s_a7);
    sp_str_tr_hit = sp_str_byte_len(r) != bl;
    return r;
  }
  /* This path decodes characters. A remembered coderange is insufficient
     to validate the byte stream after a complemented translation. */
  if (!input_bin && (s_a7 || sp_str_valid_nonascii(s))) {
    sp_int chars;
    int ascii;
    if (!sp_utf8_validate_count((const unsigned char *)s, bl, &chars, &ascii)) {
      if (fcps != fstack) free(fcps);
      if (tcps != tstack) free(tcps);
      sp_raise_cls("ArgumentError", SPL("invalid byte sequence in UTF-8"));
    }
  }
  sp_tr_hi_map hi_map;
  hi_map.tab = NULL;
  /* at most four bytes in the answer for each of the receiver's */
  char *buf = NULL;
  if ((hi_from_count == 0 || fn <= 8 || sp_tr_hi_map_init(&hi_map, fcps, fn, tcps, tn, hi_from_count)) &&
      bl <= (SIZE_MAX - 1) / 4)
    buf = (char *)malloc(bl * 4 + 1);
  if (!buf) {
    sp_tr_hi_map_free(&hi_map);
    if (fcps != fstack) free(fcps);
    if (tcps != tstack) free(tcps);
    sp_oom_die();
  }
  size_t n = 0;
  const char *p = s, *pe = s + bl;
  uint32_t last = 0;
  int last_translated = 0;   /* squeeze only a translated character after an equal one */
  while (p < pe) {
    uint32_t cp;
    int cn = sp_str_cp_at(p, &cp, input_bin);
    int in_set;
    uint32_t rep = 0;
    if (cp < 256) {
      in_set = hit[cp];
      if (in_set && tn > 0) rep = rep256[cp];
    } else if (hi_from_count == 0) {
      /* With only a byte table, tr_s leaves wide characters alone.
         An empty replacement still deletes the entire complement. */
      in_set = negate && (!squeeze || tn == 0);
      if (in_set && tn > 0) rep = tcps[tn - 1];
    } else if (hi_map.tab) {
      uint32_t found_rep = 0;
      int found = sp_tr_hi_lookup(&hi_map, cp, &found_rep);
      in_set = negate ? !found : found;
      if (in_set && tn > 0) rep = negate ? tcps[tn - 1] : found_rep;
    } else {
      size_t mi = fn;
      for (size_t j = fn; j > 0; j--) if (fcps[j - 1] == cp) { mi = j - 1; break; }
      in_set = negate ? (mi == fn) : (mi < fn);
      if (in_set && tn > 0) rep = negate ? tcps[tn - 1] : (mi < tn ? tcps[mi] : tcps[tn - 1]);
    }
    any |= in_set;
    if (!in_set) {
      if (bin && tbl) {
        if (cp > 255) {
          free(buf);
          sp_tr_hi_map_free(&hi_map);
          if (fcps != fstack) free(fcps);
          if (tcps != tstack) free(tcps);
          sp_raise_cls("RangeError", sp_sprintf("%u out of char range", (unsigned)cp));
        }
        buf[n++] = (char)cp;
      } else if (input_bin && tbl && cp >= 128) {
        /* An unmatched binary byte can expand when copied into UTF-8. */
        n += (size_t)sp_utf8_encode(cp, buf + n);
        any = 1;
      } else {
        memcpy(buf + n, p, (size_t)cn);
        n += (size_t)cn;
      }
      last_translated = 0;
    } else if (tn > 0 && !(squeeze && last_translated && last == rep)) {
      if (bin) buf[n++] = (char)rep;
      else n += (size_t)sp_utf8_encode(rep, buf + n);
      last = rep;
      last_translated = 1;
    }
    p += cn;
  }
  buf[n] = 0;
  sp_tr_hi_map_free(&hi_map);
  sp_str_tr_hit = any;
  if (fcps != fstack) free(fcps);
  if (tcps != tstack) free(tcps);
  char *r = sp_str_alloc(n);
  memcpy(r, buf, n + 1);
  free(buf);
  /* A translation with no matches keeps the original coderange. */
  if (n == 0 || (s_a7 && tbl && !any)) sp_str_mark_ascii7(r);
  else if (tbl && !any && sp_str_valid_nonascii(s)) sp_str_born_owner(r)->valid_nonascii = 1;
  if (any && tbl) {
    if (bin) sp_str_mark_binary(r);
    return r;
  }
  return sp_str_bin_like(s, r);
}
/* ASCII sets keep a US-ASCII receiver's encoding. A translation with a
   non-ASCII set takes the set's encoding when the translation changes s. */
static const char *sp_str_tr_ascii(const char *s, const char *from, const char *to, int squeeze) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(from); SP_GC_ROOT_STR(to);
  if (!from || !to) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  if (!sp_str_byte_len(s)) { sp_str_tr_hit = 0; return sp_str_dup(s); }
  /* Check the receiver and both sets for compatibility before decoding.
     An empty source never reads the replacement's first character. */
  int high = !sp_str_ascii_only(s);
  int mode = high ? sp_str_encoding_mode_of(s) : -1;
  const char *sets[] = {from, to};
  for (int i = 0; i < 2; i++) {
    if (sp_str_ascii_only(sets[i])) continue;
    int other = sp_str_encoding_mode_of(sets[i]);
    if (mode >= 0 && mode != other) sp_str_enc_mismatch(mode, other);
    mode = other;
  }
  if (mode == SP_STR_US_ASCII) {
    if ((!sp_str_ascii_only(from) || (!sp_str_ascii_only(to) && sp_str_byte_len(from))) ||
        (high && (squeeze || !sp_str_byte_len(to))))
      sp_raise_cls("ArgumentError", SPL("invalid byte sequence in US-ASCII"));
    if (!sp_str_byte_len(from)) {
      sp_str_tr_hit = squeeze && !sp_str_ascii_name(s) && sp_tr_nonzero(s, sp_str_byte_len(s));
      const char *r = sp_str_dup(s);
      return sp_str_tr_hit ? sp_str_apply_encoding(r, mode) : r;
    }
  }
  if (mode < 0) mode = SP_STR_US_ASCII;
  const char *src = s;
  if (high || (mode == SP_STR_BINARY && !sp_str_ascii_only(from)))
    src = sp_str_apply_encoding(sp_str_dup(s), SP_STR_BINARY);
  SP_GC_ROOT_STR(src);
  const char *r = sp_str_tr_impl(src, from, to, squeeze);
  if (squeeze && mode == SP_STR_UTF8 && sp_str_ascii_only(from) && !sp_str_tr_hit)
    sp_str_tr_hit = sp_tr_nonzero(s, sp_str_byte_len(s));
  return sp_str_apply_encoding(r, sp_str_tr_hit && sp_str_byte_len(to) ? mode : SP_STR_US_ASCII);
}
static inline const char *sp_str_translate(const char *s, const char *from, const char *to, int squeeze) {
  if (SP_UNLIKELY(sp_str_ascii_name(s) ||
                  (sp_str_ascii_name(from) && !sp_str_ascii_only(from)) ||
                  (sp_str_ascii_name(to) && !sp_str_ascii_only(to))))
    return sp_str_tr_ascii(s, from, to, squeeze);
  return sp_str_tr_impl(s, from, to, squeeze);
}
/* Issue #798: guard NULL inputs (CRuby treats nil/no-op gracefully). */
const char *sp_str_tr(const char *s, const char *from, const char *to) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(from); SP_GC_ROOT_STR(to);
  if (!s) sp_nil_recv("tr");
  return sp_str_translate(s, from, to, 0);
}
const char *sp_str_tr_s(const char *s, const char *from, const char *to) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(from); SP_GC_ROOT_STR(to);
  if (!s) sp_nil_recv("tr_s");
  return sp_str_translate(s, from, to, 1);
}
const char *sp_str_delete_n(const char *s, const char **chars, sp_int n) {
  SP_GC_ROOT_STR(s);
  if (SP_UNLIKELY(!s)) sp_nil_recv("delete");
  if (n <= 0) return sp_str_one_answer(s);
  if (sp_str_byte_len(s)) sp_str_filter_check(s, chars, n, 0);
  int bin = sp_str_is_binary(s);
  int s_a7 = bin ? sp_str_is_ascii7(s) : sp_str_set_ascii(s);
  sp_cset_multi cm;
  sp_cset_multi_init(&cm, bin, chars, n);
  size_t bl = sp_str_byte_len(s);
  if (bin || s_a7) {
    sp_cset_multi_free(&cm);
    char *r = sp_str_filter_bytes(s, bl, cm.tab, bin, s_a7);
    if (sp_str_ascii_name(s)) sp_str_apply_encoding(r, SP_STR_US_ASCII);
    return r;
  }
  char sb[1024];
  char *buf = sb;
  if (bl > sizeof(sb)) {
    if (bl > SIZE_MAX - 1) { sp_cset_multi_free(&cm); sp_oom_die(); }
    buf = (char *)malloc(bl + 1);
    if (!buf) { sp_cset_multi_free(&cm); sp_oom_die(); }
  }
  size_t m = 0;
  const char *p = s, *pe = s + bl;
  while (p < pe) {
    uint32_t cp;
    int cn = sp_utf8_decode(p, &cp);
    int in_set = cp < 256 ? cm.tab[cp] : sp_cset_multi_has_hi(&cm, cp);
    if (!in_set) { memcpy(buf + m, p, (size_t)cn); m += (size_t)cn; }
    p += cn;
  }
  sp_cset_multi_free(&cm);
  char *r = sp_str_alloc(m);
  if (m) memcpy(r, buf, m);
  if (buf != sb) free(buf);
  if (m == 0) sp_str_mark_ascii7(r);
  return r;
}
const char *sp_str_delete(const char *s, const char *chars) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(chars);
  if (!s) sp_nil_recv("delete");
  if (!chars) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  return sp_str_delete_n(s, &chars, 1);
}
const char *sp_str_squeeze(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv("squeeze");
  int ascii = sp_str_ascii_name(s);
  if (!ascii && !sp_str_is_binary(s) && sp_str_byte_len(s)) sp_str_check_valid(s);
  size_t bl = sp_str_byte_len(s);
  int bin = sp_str_is_binary(s);
  int s_a7 = bin ? sp_str_is_ascii7(s) : sp_str_check_ascii(s, bl);
  char *r;
  if (bin || s_a7 || ascii) {
    size_t out_n;
    if (bl <= 1024) {
      char sb[1024];
      size_t n = 0;
      int prev = -1;
      for (size_t i = 0; i < bl; i++) {
        unsigned char b = (unsigned char)s[i];
        if ((int)b != prev) { sb[n++] = (char)b; prev = (int)b; }
      }
      out_n = n;
      r = sp_str_alloc(n);
      if (n) memcpy(r, sb, n);
    } else {
      size_t out_len = 0;
      int prev = -1;
      for (size_t i = 0; i < bl; i++) {
        unsigned char b = (unsigned char)s[i];
        if ((int)b != prev) { out_len++; prev = (int)b; }
      }
      out_n = out_len;
      r = sp_str_alloc(out_len);
      size_t n = 0;
      prev = -1;
      for (size_t i = 0; i < bl; i++) {
        unsigned char b = (unsigned char)s[i];
        if ((int)b != prev) { r[n++] = (char)b; prev = (int)b; }
      }
    }
    if (bin) sp_str_mark_binary(r);
    else if (ascii) sp_str_apply_encoding(r, SP_STR_US_ASCII);
    if (s_a7 || out_n == 0) sp_str_mark_ascii7(r);
    return r;
  }
  if (bl <= 1024) {
    char sb[1024];
    size_t n = 0;
    uint32_t prev = 0xFFFFFFFFu;
    const char *p = s, *pe = s + bl;
    while (p < pe) {
      uint32_t cp;
      int cn = sp_utf8_decode(p, &cp);
      if (cp != prev) { memcpy(sb + n, p, (size_t)cn); n += (size_t)cn; prev = cp; }
      p += cn;
    }
    r = sp_str_alloc(n);
    if (n) memcpy(r, sb, n);
  } else {
    size_t out_len = 0;
    uint32_t prev = 0xFFFFFFFFu;
    const char *p = s, *pe = s + bl;
    while (p < pe) {
      uint32_t cp;
      int cn = sp_utf8_decode(p, &cp);
      if (cp != prev) { out_len += (size_t)cn; prev = cp; }
      p += cn;
    }
    r = sp_str_alloc(out_len);
    size_t n = 0;
    prev = 0xFFFFFFFFu;
    p = s; pe = s + bl;
    while (p < pe) {
      uint32_t cp;
      int cn = sp_utf8_decode(p, &cp);
      if (cp != prev) { memcpy(r + n, p, (size_t)cn); n += (size_t)cn; prev = cp; }
      p += cn;
    }
  }
  return r;
}
const char *sp_str_squeeze_n(const char *s, const char **chars, sp_int n) {
  SP_GC_ROOT_STR(s);
  if (SP_UNLIKELY(!s)) sp_nil_recv("squeeze");
  if (n <= 0) return sp_str_squeeze(s);
  int ascii = sp_str_ascii_name(s);
  sp_str_filter_check(s, chars, n, 1);
  int bin = sp_str_is_binary(s);
  size_t bl = sp_str_byte_len(s);
  int s_a7 = bin ? sp_str_is_ascii7(s) : sp_str_check_ascii(s, bl);
  if (!bin && !ascii) {
    for (sp_int i = 0; i < n; i++)
      if (chars[i] && !sp_str_ascii_only(chars[i])) { s_a7 = sp_str_set_ascii(s); break; }
  }
  sp_cset_multi cm;
  sp_cset_multi_init(&cm, bin, chars, n);
  char *r;
  if (bin || s_a7 || ascii) {
    sp_cset_multi_free(&cm);
    size_t out_n;
    if (bl <= 1024) {
      char sb[1024];
      size_t m = 0;
      int prev = -1;
      for (size_t i = 0; i < bl; i++) {
        unsigned char b = (unsigned char)s[i];
        if (!cm.tab[b]) { sb[m++] = (char)b; prev = -1; }
        else if ((int)b != prev) { sb[m++] = (char)b; prev = (int)b; }
      }
      out_n = m;
      r = sp_str_alloc(m);
      if (m) memcpy(r, sb, m);
    } else {
      size_t out_len = 0;
      int prev = -1;
      for (size_t i = 0; i < bl; i++) {
        unsigned char b = (unsigned char)s[i];
        if (!cm.tab[b]) { out_len++; prev = -1; }
        else if ((int)b != prev) { out_len++; prev = (int)b; }
      }
      out_n = out_len;
      r = sp_str_alloc(out_len);
      size_t m = 0;
      prev = -1;
      for (size_t i = 0; i < bl; i++) {
        unsigned char b = (unsigned char)s[i];
        if (!cm.tab[b]) { r[m++] = (char)b; prev = -1; }
        else if ((int)b != prev) { r[m++] = (char)b; prev = (int)b; }
      }
    }
    if (bin) sp_str_mark_binary(r);
    else if (ascii) sp_str_apply_encoding(r, SP_STR_US_ASCII);
    if (s_a7 || out_n == 0) sp_str_mark_ascii7(r);
    return r;
  }
  char sb[1024];
  char *buf = sb;
  if (bl > sizeof(sb)) {
    if (bl > SIZE_MAX - 1) { sp_cset_multi_free(&cm); sp_oom_die(); }
    buf = (char *)malloc(bl + 1);
    if (!buf) { sp_cset_multi_free(&cm); sp_oom_die(); }
  }
  size_t m = 0;
  uint32_t prev = 0xFFFFFFFFu;
  const char *p = s, *pe = s + bl;
  while (p < pe) {
    uint32_t cp;
    int cn = sp_utf8_decode(p, &cp);
    int in_set = cp < 256 ? cm.tab[cp] : sp_cset_multi_has_hi(&cm, cp);
    if (!in_set) { memcpy(buf + m, p, (size_t)cn); m += (size_t)cn; prev = 0xFFFFFFFFu; }
    else if (cp != prev) { memcpy(buf + m, p, (size_t)cn); m += (size_t)cn; prev = cp; }
    p += cn;
  }
  sp_cset_multi_free(&cm);
  r = sp_str_alloc(m);
  if (m) memcpy(r, buf, m);
  if (buf != sb) free(buf);
  if (m == 0) sp_str_mark_ascii7(r);
  return r;
}
const char *sp_str_squeeze_chars(const char *s, const char *cs) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(cs);
  if (!s) sp_nil_recv("squeeze");
  if (!cs) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  return sp_str_squeeze_n(s, &cs, 1);
}
static const char *sp_str_strip_sets(const char *s, const char **chars, sp_int n, int mode) {
  SP_GC_ROOT_STR(s);
  if (!s) sp_nil_recv(mode == 1 ? "lstrip" : mode == 2 ? "rstrip" : "strip");
  int bin = sp_str_is_binary(s);
  sp_cset_multi cm;
  sp_cset_multi_init(&cm, bin, chars, n);
  size_t bl = sp_str_byte_len(s), a = 0, e = bl;
  int known_ascii = sp_str_is_ascii7(s);
  if (bin || known_ascii) {
    if (mode != 2) while (a < bl && cm.tab[(unsigned char)s[a]]) a++;
    if (mode != 1) while (e > a && cm.tab[(unsigned char)s[e - 1]]) e--;
    sp_cset_multi_free(&cm);
  } else {
    if (mode != 2) {
      while (a < bl) {
        unsigned char c = (unsigned char)s[a];
        if (c < 0x80) {
          if (!cm.tab[c]) break;
          a++;
        } else {
          int w = sp_utf8_valid_len((const unsigned char *)s + a, bl - a);
          if (!w) {
            sp_cset_multi_free(&cm);
            sp_raise_cls("ArgumentError", SPL("invalid byte sequence in UTF-8"));
          }
          uint32_t cp;
          sp_utf8_decode(s + a, &cp);
          int in_set = cp < 256 ? cm.tab[cp] : sp_cset_multi_has_hi(&cm, cp);
          if (!in_set) break;
          a += (size_t)w;
        }
      }
    }
    if (mode != 1) {
      if (!sp_str_valid_encoding(s)) {
        sp_cset_multi_free(&cm);
        sp_raise_cls("Encoding::CompatibilityError", SPL("invalid byte sequence in UTF-8"));
      }
      if (sp_str_is_ascii7(s)) {
        known_ascii = 1;
        while (e > a && cm.tab[(unsigned char)s[e - 1]]) e--;
      } else {
        while (e > a) {
          unsigned char c = (unsigned char)s[e - 1];
          if (c < 0x80) {
            if (!cm.tab[c]) break;
            e--;
          } else {
            size_t start = e - 1;
            size_t back = 0;
            while (start > a && back < 3 && (((unsigned char)s[start] & 0xC0) == 0x80)) {
              start--;
              back++;
            }
            int w = sp_utf8_valid_len((const unsigned char *)s + start, e - start);
            if (w <= 0 || start + (size_t)w != e) break;
            uint32_t cp;
            sp_utf8_decode(s + start, &cp);
            int in_set = cp < 256 ? cm.tab[cp] : sp_cset_multi_has_hi(&cm, cp);
            if (!in_set) break;
            e = start;
          }
        }
      }
    }
    sp_cset_multi_free(&cm);
  }
  size_t m = e - a;
  char *r = sp_str_alloc(m);
  if (m) memcpy(r, s + a, m);
  if (bin) sp_str_mark_binary(r);
  if (known_ascii || m == 0) sp_str_mark_ascii7(r);
  return r;
}
const char*sp_str_strip_n(const char*s,const char**chars,sp_int n){return sp_str_strip_sets(s,chars,n,3);}
const char*sp_str_lstrip_n(const char*s,const char**chars,sp_int n){return sp_str_strip_sets(s,chars,n,1);}
const char*sp_str_rstrip_n(const char*s,const char**chars,sp_int n){return sp_str_strip_sets(s,chars,n,2);}
/* The length of the UTF-8 character at p (n bytes left), or of the invalid
   sequence there, *bad set: a lead byte and the continuation bytes that fit
   it before one that does not, as CRuby takes them (Unicode's maximal
   subpart), so a truncated "\xE3\x81" is one sequence and an overlong
   "\xC0\xAF" or a surrogate "\xED\xA0\x80" is one per byte. */
static size_t sp_utf8_scan1(const unsigned char *p, size_t n, int *bad) {
  unsigned char c = p[0], lo = 0x80, hi = 0xBF;
  int need;
  *bad = 0;
  if (c < 0x80) return 1;
  if (c >= 0xC2 && c <= 0xDF) need = 1;
  else if (c >= 0xE0 && c <= 0xEF) { need = 2; if (c == 0xE0) lo = 0xA0; else if (c == 0xED) hi = 0x9F; }
  else if (c >= 0xF0 && c <= 0xF4) { need = 3; if (c == 0xF0) lo = 0x90; else if (c == 0xF4) hi = 0x8F; }
  else { *bad = 1; return 1; }
  size_t k = 1;
  for (; k <= (size_t)need; k++) {
    if (k >= n || p[k] < lo || p[k] > hi) { *bad = 1; return k; }
    lo = 0x80; hi = 0xBF;
  }
  return k;
}
/* String#scrub's walk: the offset of the first invalid sequence of s (bl
   bytes) at or after `from`, its length in *len; bl when there is none. */
sp_int sp_str_scrub_bad(const char *s, sp_int bl, sp_int from, sp_int *len) {
  sp_int i = from;
  while (i < bl) {
    while (bl - i >= 8) {
      uint64_t w;
      memcpy(&w, s + i, sizeof(w));
      if (w & 0x8080808080808080ULL) break;
      i += 8;
    }
    if (i >= bl) break;
    int bad;
    size_t k = sp_utf8_scan1((const unsigned char *)s + i, (size_t)(bl - i), &bad);
    if (bad) { *len = (sp_int)k; return i; }
    i += (sp_int)k;
  }
  *len = 0;
  return bl;
}
/* A replacement must be valid in its own encoding, then compatible
   with the receiver. A BINARY replacement can contain any byte. */
static const char *sp_str_scrub_check(const char *r, int binary) {
  if (!sp_str_valid_encoding(r))
    sp_raise_cls("ArgumentError", sp_sprintf("replacement must be valid byte sequence '%s'", sp_str_inspect(r)));
  if (binary != sp_str_is_binary(r) && !sp_str_ascii_only(r)) sp_str_enc_incompatible(binary);
  return r;
}
const char *sp_str_scrub_repl(const char *r) {
  return sp_str_scrub_check(r, 0);
}
/* each invalid UTF-8 sequence (sp_str_scrub_bad) is replaced; a NULL
   replacement is U+FFFD (3 UTF-8 bytes: EF BF BD), as in CRuby. encode's
   UTF-8 to UTF-8 conversion calls it whatever the receiver's flag. */
static const char *sp_str_scrub_bytes(const char *s, const char *repl, int checked) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(repl);
  if (!s) sp_nil_recv("scrub");
  sp_int bl = (sp_int)sp_str_byte_len(s);
  if (sp_str_is_ascii7(s)) {
    char *res = sp_str_alloc((size_t)bl);
    if (bl) memcpy(res, s, (size_t)bl);
    sp_str_mark_ascii7(res);
    return res;
  }
  if (!sp_str_is_binary(s) && sp_str_valid_encoding(s)) {
    char *res = sp_str_alloc((size_t)bl);
    if (bl) memcpy(res, s, (size_t)bl);
    if (bl == 0 || sp_str_is_ascii7(s)) sp_str_mark_ascii7(res);
    return res;
  }
  if (sp_str_is_binary(s) && sp_str_check_ascii(s, (size_t)bl)) {
    char *res = sp_str_alloc((size_t)bl);
    if (bl) memcpy(res, s, (size_t)bl);
    sp_str_mark_ascii7(res);
    return res;
  }
  sp_int len = 0, at = sp_str_scrub_bad(s, bl, 0, &len);
  if (at >= bl) {
    char *res = sp_str_alloc((size_t)bl);
    if (bl) memcpy(res, s, (size_t)bl);
    return res;
  }
  if (repl && !checked) sp_str_scrub_repl(repl);   /* checked once before malloc so raise never leaks */
  static const char fffd[] = "\xEF\xBF\xBD";
  const char *r = repl ? repl : fffd;
  size_t rlen = repl ? sp_str_byte_len(repl) : 3;
  size_t cap = (size_t)bl + rlen + 64;
  char *out = (char *)malloc(cap);
  if (!out) sp_oom_die();
  size_t olen = 0;
  sp_int i = 0;
  for (;;) {
    size_t keep = (size_t)(at - i), add = at < bl ? rlen : 0;
    if (olen + keep + add + 1 >= cap) {
      cap = (olen + keep + add) * 2 + 64;
      char *nb = (char *)realloc(out, cap);
      if (!nb) { free(out); sp_oom_die(); }
      out = nb;
    }
    if (keep) { memcpy(out + olen, s + i, keep); olen += keep; }
    if (add) { memcpy(out + olen, r, add); olen += add; }
    if (at >= bl) break;
    i = at + len;
    if (i >= bl) break;
    at = sp_str_scrub_bad(s, bl, i, &len);
  }
  char *res = sp_str_alloc(olen);
  if (olen) memcpy(res, out, olen);
  free(out);
  if (olen == 0) sp_str_mark_ascii7(res);
  return res;
}
/* An unknown coderange makes CRuby check the replacement before the
   scan, even for BINARY, where every sequence is valid. */
const char *sp_str_scrub(const char *s, const char *repl) {
  int checked = repl && sp_str_coderange_unknown(s);
  if (checked) sp_str_scrub_check(repl, sp_str_is_binary(s));
  if (sp_str_scrub_copy_only(s)) {
    sp_str_coderange_checked(s);
    return sp_str_dup(s);
  }
  return sp_str_scrub_bytes(s, repl, checked);
}
const char *sp_str_scrub_utf8(const char *s, const char *repl) {
  return sp_str_scrub_bytes(s, repl, 0);
}
/* A pad's prefix is counted in its own character units and copied as
   bytes. This preserves binary and invalid UTF-8 payloads verbatim. */
static size_t sp_justify_walk(const char *s, size_t len, sp_int *units) {
  if (sp_str_is_binary(s) || sp_str_is_ascii7(s)) {
    if ((uint64_t)*units > len) *units = (sp_int)len;
    return (size_t)*units;
  }
  sp_int count = 0;
  size_t offset = 0;
  while (offset < len && count < *units) {
    offset += sp_utf8_unit_len(s + offset, len - offset);
    count++;
  }
  *units = count;
  return offset;
}

static uint64_t sp_justify_pad_size(const char *pad, size_t len, sp_int chars, sp_int need) {
  if (need == 0) return 0;
  sp_int remainder = need % chars;
  size_t tail = (remainder == 0) ? 0
              : (chars == (sp_int)len) ? (size_t)remainder
              : sp_justify_walk(pad, len, &remainder);
  uint64_t full = (uint64_t)(need / chars);
  return full > (UINT64_MAX - tail) / len ? UINT64_MAX : full * len + tail;
}

static void sp_justify_fill(char *out, size_t count, const char *pad, size_t len) {
  if (count == 0) return;
  if (len == 1) {
    memset(out, (unsigned char)pad[0], count);
    return;
  }
  size_t written = count < len ? count : len;
  memcpy(out, pad, written);
  while (written < count) {
    size_t next = count - written < written ? count - written : written;
    memcpy(out + written, out, next);
    written += next;
  }
}

static const char *sp_str_justify_pad(const char *s, sp_int width, const char *pad,
                                      const char *method, int placement) {
  SP_GC_ROOT_STR(s);
  SP_GC_ROOT_STR(pad);
  if (!s) sp_nil_recv(method);
  if (!pad) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  size_t pad_len = sp_str_byte_len(pad);
  if (!pad_len) sp_raise_cls("ArgumentError", "zero width padding");
  int mode = sp_str_encoding_mode_of(s), pad_mode = sp_str_encoding_mode_of(pad);
  int pad_a7 = sp_str_check_ascii(pad, pad_len);
  if (mode != pad_mode && !pad_a7 && !sp_str_ascii_only(s)) {
    static const char *const names[] = {"UTF-8", "BINARY (ASCII-8BIT)", "US-ASCII"};
    sp_raise_cls("Encoding::CompatibilityError",
                 sp_sprintf("incompatible character encodings: %s and %s", names[mode], names[pad_mode]));
  }
  size_t len = sp_str_byte_len(s);
  if (width <= 0) return sp_str_dup(s);
  int single = mode != SP_STR_UTF8;
  int s_a7 = single ? sp_str_is_ascii7(s)
                   : (len < (size_t)width ? sp_str_check_ascii(s, len) : sp_str_is_ascii7(s));
  sp_int chars = width;
  if (single || s_a7) {
    if ((uint64_t)chars > len) chars = (sp_int)len;
  } else {
    sp_justify_walk(s, len, &chars);
  }
  if (chars == width) return sp_str_dup(s);
  sp_int need = width - chars;
  sp_int left = placement == 0 ? 0 : placement == 1 ? need : need / 2;
  sp_int pad_chars = (sp_int)pad_len;
  if (pad_mode == SP_STR_UTF8 && !pad_a7) sp_justify_walk(pad, pad_len, &pad_chars);
  uint64_t before = sp_justify_pad_size(pad, pad_len, pad_chars, left);
  uint64_t after = sp_justify_pad_size(pad, pad_len, pad_chars, need - left);
  uint64_t added = before > UINT64_MAX - after ? UINT64_MAX : before + after;
  const char *error = sp_justify_size_err(len, added);
  if (error) sp_justify_size_raise(error);
  size_t size = (size_t)(len + added);
  char *out = sp_str_alloc_raw(size + 1);
  sp_justify_fill(out, (size_t)before, pad, pad_len);
  if (len) memcpy(out + before, s, len);
  sp_justify_fill(out + before + len, (size_t)after, pad, pad_len);
  out[size] = 0;
  sp_str_set_len(out, size);
  sp_str_apply_encoding(out, pad_a7 ? mode : pad_mode);
  if ((len == 0 || s_a7) && pad_a7) sp_str_mark_ascii7(out);
  return out;
}

const char *sp_str_ljust2(const char *s, sp_int width, const char *pad) {
  return sp_str_justify_pad(s, width, pad, "ljust", 0);
}
const char *sp_str_rjust2(const char *s, sp_int width, const char *pad) {
  return sp_str_justify_pad(s, width, pad, "rjust", 1);
}
const char *sp_str_center2(const char *s, sp_int width, const char *pad) {
  return sp_str_justify_pad(s, width, pad, "center", 2);
}
const char *sp_str_ljust(const char *s, sp_int width) { return sp_str_ljust2(s, width, sp_plain_char(' ')); }
const char *sp_str_rjust(const char *s, sp_int width) { return sp_str_rjust2(s, width, sp_plain_char(' ')); }
const char *sp_str_center(const char *s, sp_int width) { return sp_str_center2(s, width, sp_plain_char(' ')); }
sp_oint sp_str_index_opt(const char *s, const char *sub)                         {SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(sub); sp_int n = sp_str_index(s, sub);              return n < 0 ? sp_oint_nil() : sp_oint_of(n); }
sp_oint sp_str_index_from_opt(const char *s, const char *sub, sp_int start)     {SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(sub); sp_int n = sp_str_index_from(s, sub, start);  return n < 0 ? sp_oint_nil() : sp_oint_of(n); }
sp_oint sp_str_rindex_opt(const char *s, const char *sub)                        {SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(sub); sp_int n = sp_str_rindex(s, sub);             return n < 0 ? sp_oint_nil() : sp_oint_of(n); }

/* HTML-escape the five CRuby characters (&, ", <, >, ') in C (CGI.escapeHTML,
   ERB::Util.html_escape). All five are ASCII, so a byte scan works on UTF-8
   and binary strings alike without decoding, preserving embedded NULs and
   invalid UTF-8 bytes as CRuby does. */
static const unsigned char sp_html_esc_extra[256] = {
  ['"']  = 5,  /* &quot; (+5) */
  ['&']  = 4,  /* &amp;  (+4) */
  ['\''] = 4,  /* &#39;  (+4) */
  ['<']  = 3,  /* &lt;   (+3) */
  ['>']  = 3,  /* &gt;   (+3) */
};
static inline const char *sp_html_plain_prefix(const char *p, const char *end) {
  while (end - p >= 16) {
    unsigned char hit = 0;
    for (int i = 0; i < 16; i++) {
      unsigned char c = (unsigned char)p[i];
      hit |= (c == '&') | (c == '"') | (c == '<') | (c == '>') | (c == '\'');
    }
    if (hit) break;
    p += 16;
  }
  return p;
}
const char *sp_str_html_escape(const char *s) {
  SP_GC_ROOT_STR(s);
  size_t blen = sp_str_byte_len(s);
  int bin = sp_str_is_binary(s);
  int a7 = sp_str_is_ascii7(s);
  const char *src = s;
  char small[256];
  char *snap = NULL;
#ifdef SP_THREADS
  /* Another thread may rewrite s between the sizing and emit passes, so
     the escape works on a private copy of blen bytes and takes its ASCII-7
     flag from the copy's bytes. This keeps sizing and emission consistent;
     concurrent in-place writers (such as sp_String_replace) modify bytes
     before updating len without a reader lock, so a coherent snapshot
     against unsynchronized mutation requires writer-side synchronization
     outside this function. */
  snap = blen > sizeof small ? (char *)malloc(blen) : small;
  if (!snap) sp_oom_die();
  if (blen) memcpy(snap, s, blen);
  src = snap;
  unsigned char hi = 0;
  for (size_t i = 0; i < blen; i++) hi |= (unsigned char)snap[i];
  a7 = !(hi & 0x80);
#endif
  const char *end = src + blen;
  const char *p = sp_html_plain_prefix(src, end);
  while (p < end && !sp_html_esc_extra[(unsigned char)*p]) p++;
  if (p == end) {
    char *r = sp_str_alloc(blen);
    if (blen) memcpy(r, src, blen);
    if (snap && snap != small) free(snap);
    if (blen == 0 || a7) sp_str_mark_ascii7(r);
    if (bin) sp_str_mark_binary(r);
    return r;
  }
  const char *first = p;
  uint64_t extra = 0;
  for (const char *q = first; q < end; ) {
    q = sp_html_plain_prefix(q, end);
    const char *lim = (end - q >= 16) ? q + 16 : end;
    for (; q < lim; q++) extra += sp_html_esc_extra[(unsigned char)*q];
  }
  uint64_t total = (uint64_t)blen + extra;
  if (total > (uint64_t)SP_STR_SIZE_MASK - sizeof(sp_str_hdr) - 2) {
    if (snap && snap != small) free(snap);
    sp_raise_cls("NoMemoryError", "failed to allocate memory");
  }
  char *r = sp_str_alloc((size_t)total);
  char *out = r;
  size_t pre = (size_t)(first - src);
  if (pre) { memcpy(out, src, pre); out += pre; }
  p = first;
  const char *run = first;
  while (p < end) {
    const char *lim = (end - p >= 16) ? p + 16 : end;
    for (; p < lim; p++) {
      unsigned char c = (unsigned char)*p;
      if (sp_html_esc_extra[c]) {
        if (p > run) {
          size_t rn = (size_t)(p - run);
          memcpy(out, run, rn);
          out += rn;
        }
        switch (c) {
          case '&':  memcpy(out, "&amp;",  5); out += 5; break;
          case '"':  memcpy(out, "&quot;", 6); out += 6; break;
          case '<':  memcpy(out, "&lt;",   4); out += 4; break;
          case '>':  memcpy(out, "&gt;",   4); out += 4; break;
          default:   memcpy(out, "&#39;",  5); out += 5; break;
        }
        run = p + 1;
      }
    }
    p = sp_html_plain_prefix(p, end);
  }
  if (end > run) memcpy(out, run, (size_t)(end - run));
  if (snap && snap != small) free(snap);
  if (a7) sp_str_mark_ascii7(r);
  if (bin) sp_str_mark_binary(r);
  return r;
}
