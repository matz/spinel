#ifndef SP_STR_H
#define SP_STR_H
/* sp_str.h -- cold String transforms compiled once in lib/sp_str.c and
 * lib/sp_str_cold.c.
 *
 * These are leaf `const char*` operations (case, strip, split-family,
 * partition, dump/undump, concat, repeat, ...) that depend only on the
 * shared string heap (sp_alloc.h) and the typed arrays (sp_array.h). The
 * The UTF-8 decode/advance/encode + length-cache lookup are inline here
 * (relocated from spinel_rt.h, codegen-neutral). The FNV hash cascade
 * (#282) and sp_str_eq stay inline in spinel_rt.h (optcarrot-sensitive).
 *
 * sp_sprintf / sp_raise_cls are provided by the generated TU and resolved
 * at the final link (same as lib/sp_core.c). */
#include "sp_array.h"   /* sp_StrArray, sp_IntArray + sp_alloc.h / sp_gc.h / sp_types.h */
#include "sp_string.h"   /* sp_String_new_shared, for the elements (sp_str_split_push) */

const char *sp_sprintf(const char *fmt, ...) SP_PRINTF_FORMAT(1, 2);  /* defined in the generated TU */

/* ---- hot UTF-8 + length-cache inline core (relocated from spinel_rt.h;
   each generated TU still inlines these identically). Length-cache state
   (sp_str_lcache / SP_STR_LCACHE_*) lives in sp_alloc.h / sp_alloc.c. ---- */
static inline int sp_utf8_char_len(unsigned char c){if(c<0x80)return 1;if(c<0xC0)return 1;if(c<0xE0)return 2;if(c<0xF0)return 3;return 4;}
static inline int sp_utf8_advance(const char*p){int cn=sp_utf8_char_len((unsigned char)*p);int i=1;while(i<cn&&((unsigned char)p[i]&0xC0)==0x80)i++;return i;}
/* The length of the valid UTF-8 character of two to four bytes at p, of the
   avail bytes there, or 0 when the bytes are no such character: a stray
   continuation byte, a lead byte past F4, a sequence cut short, an overlong
   form, a surrogate half (ED A0..BF), or a code point past U+10FFFF, as
   RFC 3629 and CRuby's precise length have it. An ASCII byte answers 0 too;
   the caller takes it alone. */
static inline int sp_utf8_valid_len(const unsigned char*p,size_t avail){unsigned c=p[0];int n=(c>=0xC2&&c<=0xDF)?2:(c>=0xE0&&c<=0xEF)?3:(c>=0xF0&&c<=0xF4)?4:0;if(!n||avail<(size_t)n)return 0;for(int i=1;i<n;i++)if((p[i]&0xC0)!=0x80)return 0;if(n==3&&((c==0xE0&&p[1]<0xA0)||(c==0xED&&p[1]>=0xA0)))return 0;if(n==4&&((c==0xF0&&p[1]<0x90)||(c==0xF4&&p[1]>=0x90)))return 0;return n;}
/* At a known byte position inside the payload, malformed bytes take one unit. */
static inline size_t sp_utf8_unit_len(const char *p, size_t available) {
  if ((unsigned char)p[0] < 0x80) return 1;
  int width = sp_utf8_valid_len((const unsigned char *)p, available);
  return width > 0 ? (size_t)width : 1;
}
static inline int sp_utf8_decode(const char*p,uint32_t*out){unsigned char c=(unsigned char)p[0];if(c<0x80){*out=c;return 1;}if(c<0xC0){*out=c;return 1;}unsigned char c1=(unsigned char)p[1];if((c1&0xC0)!=0x80){*out=c;return 1;}if(c<0xE0){*out=((uint32_t)(c&0x1F)<<6)|(c1&0x3F);return 2;}unsigned char c2=(unsigned char)p[2];if((c2&0xC0)!=0x80){*out=c;return 1;}if(c<0xF0){*out=((uint32_t)(c&0x0F)<<12)|((uint32_t)(c1&0x3F)<<6)|(c2&0x3F);return 3;}unsigned char c3=(unsigned char)p[3];if((c3&0xC0)!=0x80){*out=c;return 1;}*out=((uint32_t)(c&0x07)<<18)|((uint32_t)(c1&0x3F)<<12)|((uint32_t)(c2&0x3F)<<6)|(c3&0x3F);return 4;}
static inline int sp_utf8_encode(uint32_t cp,char*out){if(cp<0x80){out[0]=(char)cp;return 1;}if(cp<0x800){out[0]=(char)(0xC0|(cp>>6));out[1]=(char)(0x80|(cp&0x3F));return 2;}if(cp<0x10000){out[0]=(char)(0xE0|(cp>>12));out[1]=(char)(0x80|((cp>>6)&0x3F));out[2]=(char)(0x80|(cp&0x3F));return 3;}out[0]=(char)(0xF0|(cp>>18));out[1]=(char)(0x80|((cp>>12)&0x3F));out[2]=(char)(0x80|((cp>>6)&0x3F));out[3]=(char)(0x80|(cp&0x3F));return 4;}
#define sp_str_lcache_hash sp_str_lcache_slot
/* 0xf1 is frozen -- an explicitly frozen heap string, and every string literal
   (frozen string literals are permanent). Its contents can never change, so its
   character length is the most cacheable of all; leaving it out meant #length,
   #[] and every character index on a literal rescanned the whole string on each
   call. 0xfd (the sp_String append buffer) is in as well: its length moves, but
   every mutation goes through sp_fd_publish, which drops the entry -- without
   it a scan loop over a built-up string rewalked the whole buffer per index. */
static inline int sp_str_cacheable(const char *s) {
  unsigned char m = sp_str_marker_load(s);
  if (m == SP_STR_MARKER_PAYLOAD) {
    const sp_str_hdr *hd = ((const sp_str_hdr *)(s - 1)) - 1;
    return !(sp_str_hdr_size_load_acq(hd) & SP_STR_SIZE_EXT_WRITABLE);
  }
  return m == SP_STR_MARKER_HEAP || m == SP_STR_MARKER_STATIC || m == SP_STR_MARKER_FROZEN || m == SP_STR_MARKER_STATIC_HDR || m == SP_STR_MARKER_HEAP_FROZEN;
}
/* 8-byte SWAR check: 1 iff every byte in s[0..n) is 7-bit ASCII (< 0x80).
   Uses memcpy into uint64_t for strict-aliasing and alignment safety. */
static inline int sp_bytes_all_ascii(const char *s, size_t n) {
  size_t i = 0;
  for (; i + 8 <= n; i += 8) {
    uint64_t w;
    memcpy(&w, s + i, sizeof(w));
    if (w & 0x8080808080808080ULL) return 0;
  }
  for (; i < n; i++)
    if ((unsigned char)s[i] >= 0x80) return 0;
  return 1;
}
/* The eight bytes of w with 'A'..'Z' made lowercase, the rest unchanged
   (the C locale's tolower, which no setlocale changes here). */
static inline uint64_t sp_ascii_fold8(uint64_t w) {
  const uint64_t ones = 0x0101010101010101ULL, high = 0x8080808080808080ULL;
  uint64_t x = w & ~high, ge_a = x + (0x80 - 'A') * ones, gt_z = x + (0x80 - 'Z' - 1) * ones;
  return w | ((ge_a & ~gt_z & ~w & high) >> 2);
}
/* Equal bytes in different encodings compare alike if either String
   carries a seven-bit coderange, even after a byte-table tr. */
static inline int sp_str_comparable_bytes(const char *a, const char *b, size_t n) {
  if (sp_str_is_ascii7(a) || sp_str_is_ascii7(b)) return 1;
  return sp_bytes_all_ascii(a, n) && !(sp_str_valid_nonascii(a) && sp_str_valid_nonascii(b));
}
/* Byte-exact comparison of two heap strings. strcmp stops at the first NUL,
   so two strings that differ only after one compared equal and sorted equal --
   `\0` is an ordinary byte in a Ruby String, and the representation carries
   the real length (#3471, #3472). Ordering matches CRuby's: memcmp over the
   common prefix, then the shorter string first. */
static inline int sp_str_cmp_bytes(const char *a, const char *b) {
  size_t la = sp_str_byte_len(a), lb = sp_str_byte_len(b);
  size_t n = la < lb ? la : lb;
  int r = n ? memcmp(a, b, n) : 0;
  if (r) return r < 0 ? -1 : 1;
  if (la != lb) return la < lb ? -1 : 1;
  /* identical bytes: CRuby falls back to the encoding index when the two are
     not comparable, and ASCII-8BIT sorts before UTF-8 (rb_str_cmp). Both
     ASCII-only stays 0, the way sp_str_eq answers true for it. */
  { int ba = sp_str_is_binary(a), bb = sp_str_is_binary(b);
    if (ba == bb || sp_str_comparable_bytes(a, b, la)) return 0;
    return ba ? -1 : 1; }
}
/* sp_str_cmp_bytes for `<`, `>`, `<=` and `>=` on a String that can be nil, which has no such method. The test is in
   the callee, so both operands have run, and it is the NULL test the byte length makes anyway. */
SP_NORETURN SP_COLD void sp_nil_recv(const char *meth);
static inline int sp_str_rel_bytes(const char *a, const char *b, const char *op) {
  if (SP_UNLIKELY(!a)) sp_nil_recv(op);
  return sp_str_cmp_bytes(a, b);
}
static inline void sp_str_split_push(sp_StrArray*a,const char*p,size_t n){
  char*r=sp_str_alloc_raw(n+1);
  memcpy(r,p,n);
  r[n]=0;
  /* record the real length: alloc_raw leaves it unset, so a piece holding an
     embedded NUL would answer strlen and read short */
  sp_str_set_len(r,n);
  sp_StrArray_push_e(a,sp_String_new_shared(r));
}

const char *sp_bytestr(const char *hay, size_t hn, const char *need, size_t nn);   /* byte-wise substring search; lib/sp_str.c, also used by lib/sp_str_cold.c */
int sp_utf8_set_has(const uint32_t*cps,size_t n,uint32_t cp);
uint32_t sp_uc_toupper(uint32_t cp);
uint32_t sp_uc_tolower(uint32_t cp);
sp_bool sp_uc_upper_or_title(uint32_t cp);
/* the kinds of sp_uc_special_of */
enum { SP_UC_UPPER = 0, SP_UC_LOWER = 1, SP_UC_FOLD = 2, SP_UC_TITLE = 3, SP_UC_SWAP = 4 };
int sp_uc_special_of(int k, uint32_t cp, uint32_t to[3]);
size_t sp_uc_fold_utf8(uint32_t cp, char *o);
size_t sp_uc_title_utf8(uint32_t cp, char *o);
sp_int sp_str_casecmp(const char*a,const char*b);
sp_bool sp_str_casecmp_p(const char*a,const char*b);
sp_bool sp_str_valid_encoding(const char*s);
const char*sp_str_field(const char*s,const char*sep,sp_int n);
sp_int sp_str_field_count(const char*s,const char*sep);
const char*sp_str_concat(const char*a,const char*b);
const char *sp_str_prepend_concat(const char *a, const char *b);   /* String#prepend: b is the receiver */
const char*sp_str_concat3(const char*a,const char*b,const char*c);
const char*sp_str_concat4(const char*a,const char*b,const char*c,const char*d);
const char*sp_str_concat_arr(const char *const *parts,int n);
const char*sp_str_inspect(const char*s);
const char *sp_str_quote_unprintable(const char *s, size_t n, int bin);
sp_bool sp_const_name_p(const char *s);
sp_bool sp_const_initial_p(const char *s);
const char *sp_const_path_top(const char *s);   /* Object.const_get("::A::B")'s path, "A::B" */
sp_bool sp_sym_plain_name_p(const char *p, sp_bool allow_suffix);
sp_bool sp_sym_simple_p(const char *n);
const char *sp_sym_inspect_name(const char *name);
const char *sp_str_sym_name_chk(const char *s);   /* String#to_sym's name: a UTF-8 String with invalid bytes raises */
const char *sp_sym_inspect_key(const char *name);
const char*sp_str_upcase(const char*s);
const char*sp_str_downcase(const char*s);
const char*sp_str_swapcase(const char*s);
const char*sp_str_upcase_ascii(const char*s);
const char*sp_str_downcase_ascii(const char*s);
const char*sp_str_swapcase_ascii(const char*s);
const char*sp_str_capitalize_ascii(const char*s);
const char*sp_str_upcase_turkic(const char*s);
const char*sp_str_downcase_turkic(const char*s);
const char*sp_str_downcase_fold(const char*s);
const char*sp_str_upcase_fold(const char*s);
const char*sp_str_capitalize_fold(const char*s);
const char*sp_str_swapcase_fold(const char*s);
const char*sp_str_swapcase_turkic(const char*s);
const char*sp_str_capitalize_turkic(const char*s);
const char*sp_str_upcase_turkic_sym(const char*s);
const char*sp_str_downcase_turkic_sym(const char*s);
const char*sp_str_swapcase_turkic_sym(const char*s);
const char*sp_str_capitalize_turkic_sym(const char*s);
const char*sp_str_dump(const char*s);
const char*sp_str_delete_prefix(const char*s,const char*p);
const char*sp_str_substr(const char*s,sp_int start,sp_int len);
const char*sp_str_delete_suffix(const char*s,const char*p);
const char*sp_str_strip(const char*s);
const char*sp_str_chomp(const char*s);
const char *sp_str_chomp_sep(const char *s, const char *sep);
const char*sp_str_chop(const char*s);
const char*sp_str_chr(const char*s);
sp_int sp_str_byte_to_char(const char*s,sp_int byteoff);
sp_bool sp_str_include(const char*s,const char*sub);
sp_String *sp_str_slice_key(const char *s, const char *key);
/* Is byte offset `at` of s a character boundary: the ends always, every
   byte of a BINARY string, and in UTF-8 a byte that is no continuation
   byte. start_with? and end_with? match whole characters only (CRuby's
   at_char_right_boundary and at_char_boundary), and so do delete_prefix
   and delete_suffix: "\xC3\xA9" neither starts with "\xC3" nor ends
   with "\xA9". */
static inline int sp_str_split_at_char(const char *s, size_t at, size_t len) {
  if (at == 0 || at >= len || sp_str_is_binary(s)) return 1;
  return (((const unsigned char *)s)[at] & 0xC0) != 0x80;
}
sp_bool sp_str_start_with(const char*s,const char*p);
sp_bool sp_str_end_with(const char*s,const char*suf);
sp_StrArray *sp_str_partition(const char *s, const char *sep);
sp_StrArray *sp_str_rpartition(const char *s, const char *sep);
sp_String *sp_str_line_next(const char *s, const char *sep, size_t *offset, sp_bool chomp);
sp_StrArray*sp_str_lines(const char*s);
const char*sp_str_byteslice(const char*s,sp_int start,sp_int len);
const char*sp_str_byteslice1(const char*s,sp_int i);
const char*sp_str_byteslice_range(const char*s,sp_int lo,sp_int hi,int excl,int lo_none,int hi_none);
/* ...resolving the Range against a length taken earlier (bl): CRuby reads the
   receiver's length before it converts the ends, whose to_int may grow it */
const char*sp_str_byteslice_range_len(const char*s,sp_int bl,sp_int lo,sp_int hi,int excl,int lo_none,int hi_none);
const char*sp_str_bytesplice(const char*s,sp_int start,sp_int len,const char*val);
const char*sp_str_bytesplice5(const char*s,sp_int start,sp_int len,const char*val,sp_int vstart,sp_int vlen);
int sp_str_splice_encoding(const char *s, const char *val);
int sp_str_bytesplice_check(const char*s,sp_int*start,sp_int*len,const char*val,sp_int*vstart,sp_int*vlen);
int sp_str_ascii_only(const char*s);
void sp_str_enc_mismatch(int left, int right);
int sp_str_enc_step(int state, const char *acc, size_t acc_len, const char *part, size_t part_len, int mode);
char *sp_str_bin_cat_like(const char *s, const char *rep, char *r);   /* a substitution's result, as s + rep */
/* the common step inline: a part in the encoding so far keeps it */
static inline int sp_str_enc_step_i(int state, const char *acc, size_t acc_len, const char *part, size_t part_len, int mode) {
  if (state == mode) return state;
  return sp_str_enc_step(state, acc, acc_len, part, part_len, mode);
}
const char*sp_str_format_strarr(const char*fmt,sp_StrArray*a);
const char*sp_str_sub(const char*s,const char*pat,const char*rep);
const char*sp_str_remove_first(const char*s,const char*pat);
const char*sp_str_capitalize(const char*s);
size_t sp_str_repeat_size(const char *s, sp_int n, size_t *unit);
char *sp_str_repeat_write(char *dest, const char *s, size_t unit, size_t total);
const char*sp_str_repeat(const char*s,sp_int n);
sp_IntArray*sp_str_bytes(const char*s);
const char *sp_str_crypt(const char *s, const char *salt);
const char*sp_str_lstrip(const char*s);
const char*sp_str_rstrip(const char*s);
const char*sp_str_dup(const char*s);
void sp_split_limit_chk(sp_int n);
/* A builtin's answer that is its own String operand, unchanged (a tr with
   nothing to translate, a sub with no match): CRuby answers a new String.
   The operand's bytes may be a handle's own
   payload (marker 0xfd), which a sink would take as that handle, so the
   answer is a copy of it; any other bytes are the fresh String they were. */
static inline const char*sp_str_one_answer(const char*s){return s&&((const unsigned char*)s)[-1]==SP_STR_MARKER_PAYLOAD?sp_str_dup(s):s;}
const char *sp_plain_char(unsigned char c);
const char *sp_bin_char(unsigned char c);
sp_String *sp_String_binary_copy(const char *s);

/* ---- utf8-dependent cold transforms (lib/sp_str.c, lib/sp_str_cold.c) ---- */
/* nil-receiver raise: a nullable string carries nil as NULL, and CRuby
   answers NoMethodError. The bare primitives below stay total over NULL
   (runtime internals pass legitimately-nil elements); the _m/_p variants
   carry Ruby receiver semantics at method call sites. */
SP_NORETURN SP_COLD void sp_nil_recv(const char *meth);
sp_int sp_str_length_m(const char *s);
/* String#length answered inline for a String whose header knows its width
   (binary, or 7-bit once a scan proved it): a String is a handle in this
   mode, so a loop bound on one is measured on every test, where the default
   build reads it once ahead of the loop (bm_template: 5M calls) */
static inline sp_int sp_str_length_mi(const char *s) {
  size_t fb;
  if (s && sp_str_fixed_width(s, &fb)) return (sp_int)fb;
  return sp_str_length_m(s);
}
sp_int sp_str_bytesize_m(const char *s);
sp_bool sp_str_empty_p(const char *s);
const char *sp_str_plus(const char *a, const char *b);
const char *sp_str_plus_lit(const char *a, const char *lit, size_t ll);
sp_int sp_str_count_chars(const char *s, size_t bl);
sp_int sp_str_length(const char*s);
sp_int sp_str_ord(const char*s);
size_t sp_utf8_byte_offset(const char*s,sp_int char_idx);
uint32_t*sp_utf8_decode_all(const char*s,size_t*out_n);
uint32_t*sp_utf8_decode_charset(const char*s,size_t*out_n);
uint32_t*sp_utf8_decode_charset_n(const char*s,size_t bl,size_t*out_n);
void sp_str_check_valid(const char*s);
void sp_str_lstrip_check(const char*s,size_t a,size_t len);
void sp_str_rstrip_check(const char*s);
void sp_str_split_into(sp_StrArray*a,const char*s,const char*sep);
const char*sp_str_undump(const char*s);
const char*sp_str_succ_impl(const char*s);
const char*sp_str_succ(const char*s);
const char*sp_str_succ_n(const char*s,sp_int n);
sp_StrArray*sp_str_split(const char*s,const char*sep);
sp_StrArray*sp_str_split_drop_trailing(const char*s,const char*sep);
sp_StrArray*sp_str_split_limit(const char*s,const char*sep,sp_int n);
sp_StrArray*sp_str_split_ws(const char*s);
sp_StrArray*sp_str_split_ws_limit(const char*s,sp_int n);
sp_StrArray*sp_str_scan(const char*s,const char*pat);
void sp_str_scan_check(const char *s, const char *pat);
sp_bool sp_str_scan_recheck(const char *s, const char *pat);
const char*sp_str_gsub(const char*s,const char*pat,const char*rep);
sp_int sp_str_index(const char*s,const char*sub);
sp_int sp_str_index_from(const char*s,const char*sub,sp_int start);
sp_int sp_str_rindex(const char*s,const char*sub);
/* the position, nil on a miss */
sp_oint sp_str_rindex_from(const char*s,const char*sub,sp_int pos);
sp_oint sp_str_byteindex(const char*s,const char*sub);
sp_oint sp_str_byteindex_from(const char*s,const char*sub,sp_int start);
void sp_str_byte_pos_check(const char*s,sp_int bl,sp_int pos);
sp_oint sp_str_byterindex(const char*s,const char*sub);
sp_oint sp_str_byterindex_from(const char*s,const char*sub,sp_int pos);
const char*sp_str_sub_range(const char*s,sp_int start,sp_int len);
const char*sp_str_char_at_or_nil(const char*s,sp_int i);
size_t sp_str_char_width(const char*s,size_t blen,size_t at);
size_t sp_str_putc_len(const char *s, size_t blen);
const char*sp_str_char_step(const char*s,size_t blen,size_t*at);
const char*sp_str_sub_range_len(const char*s,sp_int cl,sp_int start,sp_int len);
const char*sp_str_sub_range_r(const char*s,sp_int start,sp_int end_,sp_int excl);
const char*sp_str_sub_range_len_r(const char*s,sp_int cl,sp_int start,sp_int end_,sp_int excl);
const char*sp_str_reverse(const char*s);
sp_int sp_str_count(const char*s,const char*chars);
sp_int sp_str_count_n(const char*s,const char**chars,sp_int n);
sp_int sp_str_sum_bits(const char*s,sp_int bits);   /* String#sum(bits=16) */
sp_IntArray*sp_str_codepoints(const char*s);
sp_IntArray*sp_str_codepoints_all(const char*s);
sp_IntArray*sp_str_codepoints_to_broken(const char*s);
sp_StrArray*sp_str_chars(const char*s);
sp_StrArray*sp_str_gclusters(const char*s);
size_t sp_str_gcluster_width(const char*s,size_t blen,size_t at);
size_t sp_str_gcluster_end(const char*s,size_t blen);
const char*sp_str_gcluster_step(const char*s,size_t blen,size_t*at);
const char*sp_str_tr(const char*s,const char*from,const char*to);
const char*sp_str_tr_s(const char*s,const char*from,const char*to);
extern SP_TLS int sp_str_tr_hit;   /* the last tr / tr_s found a character of its set: tr! and tr_s! answer self */
const char*sp_str_delete(const char*s,const char*chars);
const char*sp_str_squeeze(const char*s);
const char*sp_str_squeeze_chars(const char*s,const char*cs);
const char*sp_str_delete_n(const char*s,const char**chars,sp_int n);
const char*sp_str_strip_n(const char*s,const char**chars,sp_int n);
const char*sp_str_lstrip_n(const char*s,const char**chars,sp_int n);
const char*sp_str_rstrip_n(const char*s,const char**chars,sp_int n);
const char*sp_str_squeeze_n(const char*s,const char**chars,sp_int n);
/* Neither a binary String nor known US-ASCII can yield invalid bytes. */
static inline int sp_str_scrub_copy_only(const char *s) {
  return sp_str_is_binary(s) || (sp_str_is_ascii7(s) && sp_str_ascii_name(s));
}
const char *sp_str_scrub(const char *s, const char *repl);
const char *sp_str_scrub_utf8(const char *s, const char *repl);
sp_int sp_str_scrub_bad(const char *s, sp_int bl, sp_int from, sp_int *len);
const char *sp_str_scrub_repl(const char *r);
const char *sp_str_encode(const char *s, int npos, sp_RbVal dst, sp_RbVal src, sp_RbVal invalid, sp_RbVal undef, sp_RbVal replace);
const char *sp_str_encode_dflt(const char *s);
const char *sp_str_encode_xml(int xml, const char *s, int npos, sp_RbVal dst, sp_RbVal src, sp_RbVal invalid, sp_RbVal undef, sp_RbVal replace);
int sp_enc_newline_mode(sp_RbVal nl, sp_RbVal univ, sp_RbVal crlf, sp_RbVal cr, sp_RbVal lf);
const char *sp_str_newline_apply(const char *s, int mode);
const char *sp_str_encode_into(const char *s, const char *t);
const char *sp_str_encode_slot(const char *s, const char *t);
const char*sp_str_ljust(const char*s,sp_int w);
const char*sp_str_rjust(const char*s,sp_int w);
const char*sp_str_center(const char*s,sp_int w);
const char*sp_str_ljust2(const char*s,sp_int w,const char*pad);
const char*sp_str_rjust2(const char*s,sp_int w,const char*pad);
const char*sp_str_center2(const char*s,sp_int w,const char*pad);
sp_oint sp_str_index_opt(const char *s, const char *sub);
sp_oint sp_str_index_from_opt(const char *s, const char *sub, sp_int start);
sp_oint sp_str_rindex_opt(const char *s, const char *sub);

/* ---- relocated from spinel_rt.h: hash key primitives (sp_str_hash /
   sp_str_eq / _sp_istr_idx) used by lib/sp_hash.c's StrInt/StrStr/IntStr/
   IntIntHash accessors. Still static (inline / noinline) -- each including
   TU (the single generated TU via spinel_rt.h, and sp_hash.c) gets its own
   private copy, so this is a pure textual relocation with no codegen change. ---- */
/* NULL-safe string equality. ENV[] returns NULL for unset vars
   (the dispatch is `sp_str_dup_external(getenv(...))`, which propagates
   NULL), so emitted strcmp(...) on the result of `ENV["X"] == "1"` would
   dereference NULL on either side. nil-vs-string equality is false in
   Ruby; nil == nil is true, so falling back to pointer equality on the
   NULL path covers both. */
static SP_O0_INLINE SP_NOINLINE int sp_str_eq_slow(const char *a, const char *b) {
  /* (the callers test NULL first; said again here so a constant-propagated
     copy of a NULL operand at -O2 is not read through by -Wnonnull) */
  if (!a || !b) return a == b;
  int has_a = sp_str_has_hdr(a), has_b = sp_str_has_hdr(b);
  if (has_a && has_b) {
    const sp_str_hdr *ha = ((const sp_str_hdr *)(a - 1)) - 1;
    const sp_str_hdr *hb = ((const sp_str_hdr *)(b - 1)) - 1;
    size_t la = ha->len != SP_STR_LEN_UNSET ? (size_t)ha->len : strlen(a);
    size_t lb = hb->len != SP_STR_LEN_UNSET ? (size_t)hb->len : strlen(b);
    if (la != lb || memcmp(a, b, la) != 0) return 0;
    if (((sp_str_hdr_size_load(ha) ^ sp_str_hdr_size_load(hb)) & SP_STR_SIZE_BINARY) == 0) return 1;
    return sp_str_comparable_bytes(a, b, la);
  }
  if (!has_a && !has_b) return strcmp(a, b) == 0;
  if (strcmp(a, b) != 0) return 0;
  const char *hs = has_a ? a : b;
  const sp_str_hdr *hh = ((const sp_str_hdr *)(hs - 1)) - 1;
  size_t sl = strlen(has_a ? b : a);
  if (hh->len != SP_STR_LEN_UNSET && hh->len != sl) return 0;
  if (!(sp_str_hdr_size_load(hh) & SP_STR_SIZE_BINARY)) return 1;
  return sp_str_comparable_bytes(a, b, sl);
}
static inline int sp_str_eq(const char *a, const char *b) {
  if (a == b) return 1;
  if (!a || !b || a[0] != b[0]) return 0;
  if (sp_str_has_hdr(a) && sp_str_has_hdr(b)) {
    const sp_str_hdr *ha = ((const sp_str_hdr *)(a - 1)) - 1;
    const sp_str_hdr *hb = ((const sp_str_hdr *)(b - 1)) - 1;
    uint32_t la = ha->len, lb = hb->len;
    if (SP_LIKELY(la != SP_STR_LEN_UNSET && lb != SP_STR_LEN_UNSET)) {
      if (la != lb || memcmp(a, b, la) != 0) return 0;
      if (SP_LIKELY(((sp_str_hdr_size_load(ha) ^ sp_str_hdr_size_load(hb)) & SP_STR_SIZE_BINARY) == 0)) return 1;
      return sp_str_comparable_bytes(a, b, la);
    }
  }
  return sp_str_eq_slow(a, b);
}
static inline uint64_t sp_str_hash(const char *s);
/* ...the rest of it for the same bytes: of two encodings, or where k is the bytes of a handle */
int sp_str_key_eq_rare(const char *a, const char *k, size_t len);
/* The key compare of a Hash's probe loop. Kept out-of-line so sp_str_probe_eq
   keeps only the same-pointer check inline. An equal k that is a host's
   object has an eql? of its own to ask (sp_ext_sub_live). */
static SP_O0_INLINE SP_NOINLINE int sp_str_key_eq(const char *a, const char *k) {
  if (!a || !k || *a != *k) return 0;
  if (sp_str_has_hdr(a) && sp_str_has_hdr(k)) {
    const sp_str_hdr *ha = ((const sp_str_hdr *)(a - 1)) - 1;
    const sp_str_hdr *hk = ((const sp_str_hdr *)(k - 1)) - 1;
    uint32_t la = ha->len, lk = hk->len;
    if (la != SP_STR_LEN_UNSET && lk != SP_STR_LEN_UNSET) {
      if (la != lk || memcmp(a, k, la) != 0) return 0;
      /* A preserved coderange can give equal bytes different Hash keys. */
      if (sp_str_hash(a) != sp_str_hash(k)) return 0;
      if (((sp_str_hdr_size_load(ha) ^ sp_str_hdr_size_load(hk)) & SP_STR_SIZE_BINARY) == 0 &&
          SP_LIKELY(((const unsigned char *)k)[-1] != SP_STR_MARKER_PAYLOAD)) return 1;
      return sp_str_key_eq_rare(a, k, la);
    }
  }
  return sp_str_eq_slow(a, k) && sp_str_hash(a) == sp_str_hash(k);
}
static inline int sp_str_probe_eq(const char*a,const char*k){return a==k||sp_str_key_eq(a,k);}
/* `s == "lit"` for a literal of n ASCII bytes, none of them NUL, that the
   compiler knows: an inline byte loop where sp_str_eq calls strcmp. The loop
   stops at a's terminator (the literal has no NUL to match it), so it reads
   no further than strcmp would; only a full match reads a's length, as
   sp_str_eq does, to tell a longer string with an embedded NUL apart, and a
   foreign C string without a marker byte gets no header read it did not get
   before. An ASCII literal equals any string of the same bytes, whatever
   that string's encoding tag; nil (NULL) equals none. */
static inline int sp_str_eq_lit(const char*a,const char*lit,size_t n){
  if(!a)return 0;
  for(size_t i=0;i<n;i++)if(a[i]!=lit[i])return 0;
  return a[n]=='\0'&&sp_str_byte_len(a)==n;
}
/* Compare a spinel string against a PLAIN C string (a stack buffer, a literal
   with no marker byte). sp_str_eq reads a marker in front of BOTH operands to
   recover a length that can carry an embedded NUL; handing it unmarked memory
   reads the byte before the object, and when that byte happens to look like a
   marker it reads a bogus header and answers a garbage length. The plain side
   has no embedded NUL by construction, so its length is strlen. */
static inline sp_bool sp_str_eq_cstr(const char *marked, const char *plain) {
  if (!marked || !plain) return (sp_bool)(marked == plain);
  size_t lp = strlen(plain);
  return (sp_bool)(sp_str_byte_len(marked) == lp && memcmp(marked, plain, lp) == 0);
}

/* String#valid_encoding? -- walks the buffer and accepts pure ASCII
   or well-formed UTF-8 (RFC 3629 byte sequences with no overlong
   forms, no surrogate halves, code points <= U+10FFFF). */
/* A BINARY string hashes apart from its UTF-8 twin, but only when it holds a
   byte that makes them incomparable: "abc".b and "abc" are eql? in CRuby and
   hash together, "caf\xC3\xA9" and "café" are neither. The high-byte question
   is answered inside the walk the hash already makes, so this costs one
   register. */
/* The hash of n bytes at s, eight at a time: each word is folded in with a
   rotate, an xor and a multiply, and a closing mix spreads every bit to the
   low ones a table's mask keeps. The words are read little-endian, so a
   literal's hash the compiler bakes in (fzl_raw_hash in codegen_util.c,
   which must stay the same function) is the one the runtime computes. A
   tail shorter than a word is read as the last eight bytes (overlapping the
   word before it) or, under eight, from both ends, so no read leaves the
   bytes. *hip answers whether any byte is 0x80 or above. */
static inline uint64_t sp_str_hash_rd64(const char*p){
  uint64_t w;memcpy(&w,p,8);
#if defined(__BYTE_ORDER__)&&__BYTE_ORDER__==__ORDER_BIG_ENDIAN__
  w=__builtin_bswap64(w);
#endif
  return w;
}
static inline uint64_t sp_str_hash_rd32(const char*p){
  uint32_t w;memcpy(&w,p,4);
#if defined(__BYTE_ORDER__)&&__BYTE_ORDER__==__ORDER_BIG_ENDIAN__
  w=__builtin_bswap32(w);
#endif
  return w;
}
#define SP_STR_HASH_STEP(h,w) ((h)=(((h)<<5|(h)>>59)^(w))*0x517cc1b727220a95ULL)
static inline uint64_t sp_str_hash_n(const char*s,size_t n,int*hip){
  uint64_t h=0xcbf29ce484222325ULL^(uint64_t)n,a=0,w;
  if(n>=8){
    const char*e=s+n-8;
    for(;s<e;s+=8){w=sp_str_hash_rd64(s);a|=w;SP_STR_HASH_STEP(h,w);}
    w=sp_str_hash_rd64(e);a|=w;SP_STR_HASH_STEP(h,w);
  }else if(n>=4){
    w=sp_str_hash_rd32(s)|sp_str_hash_rd32(s+n-4)<<32;a=w;SP_STR_HASH_STEP(h,w);
  }else if(n){
    const unsigned char*u=(const unsigned char*)s;
    w=(uint64_t)u[0]<<16|(uint64_t)u[n>>1]<<8|u[n-1];a=u[0]|u[n>>1]|u[n-1];SP_STR_HASH_STEP(h,w);
  }
  h^=h>>32;h*=0x9e3779b97f4a7c15ULL;h^=h>>29;
  *hip=(a&0x8080808080808080ULL)!=0;
  return h;
}
/* The bytes end at the first NUL in a String without a header. One with a
   header can hold bytes past it ("\0" + packed bytes), and its length
   carries them on, or every key that agreed up to the NUL hashed alike. */
static inline size_t sp_str_hash_len(const char*s,unsigned char m){
  if(sp_str_marker_has_hdr(m)){
    uint32_t l=(((const sp_str_hdr*)(s-1))-1)->len;
    if(l!=SP_STR_LEN_UNSET)return l;
  }
  return strlen(s);
}
static inline uint64_t sp_str_hash_bytes(const char*s,int*saw_high){
  return sp_str_hash_n(s,sp_str_hash_len(s,((const unsigned char*)s)[-1]),saw_high);
}
/* CRuby hashes seven-bit results like BINARY, including a tr result
   whose stored bytes have the high bit set. */
static inline uint64_t sp_str_hash_encoded(uint64_t h, int hi, const char *s, const sp_str_hdr *hd) {
  uint32_t flags = sp_str_hdr_size_load(hd);
  int common = (flags & (SP_STR_SIZE_BINARY | SP_STR_SIZE_ASCII7)) != 0;
  if (hi ? common : (!common && sp_str_valid_nonascii(s)))
    h ^= 0x9e3779b97f4a7c15ULL;
  return h;
}
static inline uint64_t sp_str_hash_compute(const char*s){
  int hi=0;uint64_t h=sp_str_hash_bytes(s,&hi);
  return sp_str_has_hdr(s) ? sp_str_hash_encoded(h, hi, s, ((const sp_str_hdr *)(s - 1)) - 1) : h;
}
/* Whether a 0xfd payload keeps its hash in its header. Every mutation of
   a live payload invalidates it (sp_fd_publish, sp_str_set_len, the
   setbyte paths, the encoding retags), so a kept hash is the hash of the
   bytes it sits on. In the threaded build only a frozen owner's payload
   keeps it: a mutable one is hashed by whichever worker looks it up, and
   a cache write would race the owner's next mutation. The frozen
   payloads are the Hash keys, whose grow/delete/rehash probes are the
   repeated hashes. */
static inline int sp_str_fd_hash_kept(const char*s){
#if defined(SP_THREADS) && UINTPTR_MAX <= 0xffffffffu
  (void)s;return 0;
#else
  const sp_str_hdr*hd=((const sp_str_hdr*)(s-1))-1;
  if(sp_str_hdr_size_load(hd)&SP_STR_SIZE_EXT_WRITABLE)return 0;
#ifdef SP_THREADS
  return sp_str_fd_owner_frozen(s);
#else
  return 1;
#endif
#endif
}
/* Cold path: compute (and, for a heap/heap-frozen string, cache) the
   hash. Kept out-of-line so sp_str_hash's inline fast path -- a cached-hash
   read -- stays tiny and doesn't bloat every call site's code layout. */
static SP_O0_INLINE SP_NOINLINE uint64_t sp_str_hash_miss(const char*s,unsigned char m){
  /* Whether the hash may be kept is decided before the walk: frozenness
     is monotonic, so a payload kept now is immutable for the whole walk,
     where deciding after it would cache a pre-freeze (or torn) hash on a
     String frozen under the walk. */
  int keep=m!=SP_STR_MARKER_RETIRED&&(m!=SP_STR_MARKER_PAYLOAD||sp_str_fd_hash_kept(s));
  /* one marker test for the three questions a header answers: how long the
     String is (strlen only where the length is unset), whether it is BINARY,
     and whether it keeps its hash */
  if(sp_str_marker_has_hdr(m)){
    sp_str_hdr*hd=((sp_str_hdr*)(s-1))-1;
    uint32_t l=hd->len;
    int hi;uint64_t h=sp_str_hash_n(s,l!=SP_STR_LEN_UNSET?l:strlen(s),&hi);
    h = sp_str_hash_encoded(h, hi, s, hd);
    /* A retired view uses the hash word for its mark generation. */
    if(!keep)return h;
    if(sp_str_marker_load(s)!=m)return h;  /* retired or adopted under the walk: keep no hash */
    uint64_t stored=h?h:1;
    sp_str_hash_word_store(hd,stored);
    return stored;
  }
  int hi;return sp_str_hash_n(s,strlen(s),&hi);
}
static inline uint64_t sp_str_hash(const char*s){
  /* nil hashes like any other absent key: a String-keyed lookup with a nil
     key answers "not present" in Ruby, and reading the tag byte at s[-1]
     off a NULL faulted instead (#3790). sp_str_eq already answers false
     against NULL, so the probe walks past every occupied slot. */
  if(!s)return 14695981039346656037ULL;
  unsigned char m=sp_str_marker_load(s);
  /* (0xfb, a static String with a header -- a one-byte slice of a BINARY
     String -- is never changed in place, so its hash is kept too, #10548) */
  if(m==SP_STR_MARKER_PAYLOAD||m==SP_STR_MARKER_HEAP||m==SP_STR_MARKER_FROZEN||m==SP_STR_MARKER_HEAP_FROZEN||m==SP_STR_MARKER_STATIC_HDR){
    if(m!=SP_STR_MARKER_PAYLOAD||sp_str_fd_hash_kept(s)){
      uint64_t cached=sp_str_hash_word_load(((sp_str_hdr*)(s-1))-1);
      /* a payload retired under the read (its marker now 0xf9, its hash
         word the mark generation) answers through the miss path */
      if(cached&&(m!=SP_STR_MARKER_PAYLOAD||sp_str_marker_load(s)==SP_STR_MARKER_PAYLOAD))return cached;
      if(m==SP_STR_MARKER_PAYLOAD&&sp_str_marker_load(s)!=SP_STR_MARKER_PAYLOAD)return sp_str_hash_miss(s,sp_str_marker_load(s));
    }
  }
  return sp_str_hash_miss(s,m);
}
static inline sp_int _sp_istr_idx(sp_int mask,sp_int k){uint64_t x=(uint64_t)(unsigned long long)k*11400714819323198485ULL;return(sp_int)((x^(x>>32))&(uint64_t)mask);}

/* ---- more cold string ops relocated from spinel_rt.h (0 optcarrot
   uses; deps already visible via sp_str.h's own sp_array.h include). ---- */
sp_bool sp_str_in_list(const char *m, const char *const *list);
sp_RbVal sp_str_index_poly(const char *s, const char *sub);
sp_RbVal sp_str_index_from_poly(const char *s, const char *sub, sp_int start);
sp_RbVal sp_str_rindex_poly(const char *s, const char *sub);
sp_PolyArray *sp_str_lines_poly(const char *s);
const char *sp_str_html_escape(const char *s);

#endif /* SP_STR_H */
