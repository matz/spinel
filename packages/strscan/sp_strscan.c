/*
 * sp_strscan.c -- StringScanner for Spinel
 *
 * Implements the StringScanner methods: scan, check, scan_until,
 * matched, matched?, matched_size, captures, named_captures, values_at,
 * [], pos, charpos, eos?, getch, peek, unscan, rest, terminate,
 * pre_match, post_match, string. Uses spinel's internal regex engine
 * (re_compile / spinel_re_exec -- see lib/regexp/) rather than oniguruma;
 * the existing lib/strscan.c is an oniguruma-based draft the rest of the
 * build doesn't link.
 *
 * Matching semantics: scan / check are anchored at the current
 * position (spinel_re_exec is run with start=pos and the result is
 * accepted only when the attempt that matched began at pos; the
 * match itself begins there too unless the pattern has a \K).
 * scan_until returns text from pos through the end of the next
 * match anywhere ahead.
 *
 * The scanner struct is GC-allocated directly via the shared
 * allocator (sp_alloc.h) so its lifetime tracks the one heap.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* A carried-C spin package (Path B typed object), linked on demand when
   `require "strscan"` appears. Compiles against the stable package ABI. */
#include "spinel/runtime.h"
#include "sp_strscan.h"

/* Forward decls mirror lib/regexp/re_internal.h's and lib/sp_re.h's public
   API (mrb_regexp_pattern is declared in sp_strscan.h). */
extern int spinel_re_exec(const mrb_regexp_pattern *pat, const char *str, int64_t len, int64_t start, int *captures, int captures_size, int binary);
extern int re_exec_attempt_range_raw(const mrb_regexp_pattern *pat, const char *str, int64_t len, int64_t start, int64_t start_limit, int64_t gpos, int *captures, int captures_size, int binary, int *attempt);
extern SP_NORETURN void spinel_re_raise_err(int err);
/* Named-capture introspection (lib/regexp/re_compile.c, lib/sp_re.c) */
extern int re_num_named(const mrb_regexp_pattern *pat);
extern const char *re_named_name(const mrb_regexp_pattern *pat, int i, int *group_out);
extern int sp_re_positions_size(const mrb_regexp_pattern *pat);
extern int sp_re_name_group(const mrb_regexp_pattern *pat, const char *name, const int *caps, int ncaps);
/* ArgumentError for a subject that is not valid UTF-8, and
   Encoding::CompatibilityError for one pat's encoding does not fit, as CRuby's
   scanner raises before a regexp search (lib/sp_re.c) */
extern void sp_re_check_subject(const void *pat, const char *str);


void sp_StringScanner_scan_gc(void *p) {
  sp_StringScanner *sc = (sp_StringScanner *)p;
  if (sc->str) sp_gc_mark((void *)sc->str);
  if (sc->wide) sp_gc_mark(sc->wide);
}

/* The positions of the last match */
static int *sc_caps(sp_StringScanner *sc) { return sc->is_wide ? sc->wide : sc->caps; }

/* Room for the positions of pat; those that a String pattern leaves stay
   where they are. Answers how many ints it holds. */
static int sc_caps_room(sp_StringScanner *sc, const mrb_regexp_pattern *pat) {SP_GC_ROOT(sc);
  if (!pat) return sc->is_wide ? sc->wide_cap : SP_SS_MAXCAP;
  int need = sp_re_positions_size(pat);
  sc->is_wide = need > SP_SS_MAXCAP;
  if (!sc->is_wide) return SP_SS_MAXCAP;
  if (sc->wide_cap < need) {
    sc->is_wide = 0;
    int *w = (int *)sp_gc_alloc(sizeof(int) * (size_t)need, NULL, NULL);
    sp_gc_wb((void *)sc);
    sc->wide = w;
    sc->wide_cap = need;
    sc->is_wide = 1;
  }
  return sc->wide_cap;
}

static void sc_reset_charpos(sp_StringScanner *sc) {
  sc->charpos_byte = 0;
  sc->charpos_char = 0;
}

/* The scanner shares its String with the program, as CRuby's does: a change
   through another name moves or grows the bytes, so they are read again on
   each entry. */
static void sc_sync(sp_StringScanner *sc) {
  const char *source = sp_String_cstr(sc->str);
  if (source != sc->source) sc_reset_charpos(sc);
  sc->source = source;
}
/* a String no variable of the program holds, as a handle; nil stays nil,
   which sc_keep refuses */
static sp_String *sc_own(const char *str) {
  return str ? sp_String_new_shared(str) : NULL;
}
static void sc_keep(sp_StringScanner *sc, sp_String *str) {
  if (!str) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  sc->str = str;
  sp_gc_wb((void *)sc);
  sc->source = sp_String_cstr(str);
}

static void sc_clear_match(sp_StringScanner *sc) {
  sc->m_len = 0;
  sc->matched_p = 0;
  sc->pat = NULL;
}

/* Record a single-group match (String pattern, getch, get_byte) matching
   CRuby's set_registers: preserve an existing larger region width with -1
   slots (so #captures matches CRuby's OnigRegion behavior) while ensuring
   at least group 0 is present. */
static void sc_set_single_cap(sp_StringScanner *sc, int64_t off, int64_t len) {
  if (sc->ncaps < 2) sc->ncaps = 2;
  int *caps = sc_caps(sc);
  caps[0] = (int)off;
  caps[1] = (int)(off + len);
  for (int i = 2; i < sc->ncaps; i++) caps[i] = -1;
}

/* The scanner's state over str, set in place (a subclass instance, which
   embeds the struct ahead of its own instance variables, is set up by its
   `super` in initialize). */
void sp_StringScanner_init_h(sp_StringScanner *sc, sp_int cls_id, sp_String *str) {
  sc->cls_id = cls_id;
  sc_keep(sc, str);
  sc->pat = NULL;
  sc->m_off = 0;
  sc->m_len = 0;
  sc->pos = 0;
  sc->last_pos = 0;
  sc->match_start = 0;
  sc_reset_charpos(sc);
  sc->matched_p = 0;
  sc->fixed_anchor = 0;
  sc->ncaps = 0;
  sc->wide = NULL;
  sc->wide_cap = 0;
  sc->is_wide = 0;
}
void sp_StringScanner_init(sp_StringScanner *sc, sp_int cls_id, const char *str) {SP_GC_ROOT(sc);
  sp_StringScanner_init_h(sc, cls_id, sc_own(str));
}
sp_StringScanner *sp_StringScanner_new_h(sp_int cls_id, sp_String *str) {SP_GC_ROOT(str);
  sp_StringScanner *sc = (sp_StringScanner *)sp_gc_alloc(sizeof(sp_StringScanner), NULL, sp_StringScanner_scan_gc);
  sp_StringScanner_init_h(sc, cls_id, str);
  return sc;
}
sp_StringScanner *sp_StringScanner_new(sp_int cls_id, const char *str) {SP_GC_ROOT_STR(str);
  return sp_StringScanner_new_h(cls_id, sc_own(str));
}

/* StringScanner.new(str, fixed_anchor: false), and the obsolete
   StringScanner.new(str, dup): CRuby's initialize takes one optional
   argument after the String and reads it as the options where it is a Hash
   (a call's keywords arrive as that Hash), ignoring it otherwise. The one
   option is fixed_anchor, truthy or not; any other key is CRuby's
   ArgumentError, every such key named. */
static int sc_truthy(sp_RbVal v) {
  return !(v.tag == SP_TAG_NIL || (v.tag == SP_TAG_BOOL && !v.v.b));
}
static int sc_fixed_anchor_opt(sp_RbVal opt) {
  int fixed = 0;
  if (sp_json_kind_fn && sp_json_len_fn && sp_json_hpair_fn && sp_json_kind_fn(opt) == 2) {
    sp_int n = sp_json_len_fn(opt);
    char list[256];
    int len = 0, cnt = 0;
    list[0] = 0;
    for (sp_int i = 0; i < n; i++) {
      sp_RbVal k, v;
      sp_json_hpair_fn(opt, i, &k, &v);
      const char *kn = k.tag == SP_TAG_SYM && sp_sym_name_fn ? sp_sym_name_fn((sp_sym)k.v.i) : NULL;
      if (kn && strcmp(kn, "fixed_anchor") == 0) { fixed = sc_truthy(v); continue; }
      const char *shown = kn ? NULL : sp_poly_inspect_fn ? sp_poly_inspect_fn(k) : "?";
      if (len < (int)sizeof list - 1) {
        int w = kn ? snprintf(list + len, sizeof list - (size_t)len, "%s:%s", cnt ? ", " : "", kn)
                   : snprintf(list + len, sizeof list - (size_t)len, "%s%s", cnt ? ", " : "", shown);
        len = w > 0 && len + w < (int)sizeof list ? len + w : (int)sizeof list - 1;
      }
      cnt++;
    }
    if (cnt) {
      char msg[sizeof list + 32];
      snprintf(msg, sizeof msg, "unknown keyword%s: %s", cnt > 1 ? "s" : "", list);
      sp_raise_cls("ArgumentError", msg);
    }
  }
  return fixed;
}
void sp_StringScanner_init_opt_h(sp_StringScanner *sc, sp_int cls_id, sp_String *str, sp_RbVal opt) {
  SP_GC_ROOT(sc);
  SP_GC_ROOT(str);
  SP_GC_ROOT_RBVAL(opt);
  int fixed = sc_fixed_anchor_opt(opt);
  sp_StringScanner_init_h(sc, cls_id, str);
  sc->fixed_anchor = fixed;
}
void sp_StringScanner_init_opt(sp_StringScanner *sc, sp_int cls_id, const char *str, sp_RbVal opt) {
  SP_GC_ROOT(sc);
  SP_GC_ROOT_RBVAL(opt);
  sp_StringScanner_init_opt_h(sc, cls_id, sc_own(str), opt);
}
sp_StringScanner *sp_StringScanner_new_opt_h(sp_int cls_id, sp_String *str, sp_RbVal opt) {
  SP_GC_ROOT(str);
  SP_GC_ROOT_RBVAL(opt);
  int fixed = sc_fixed_anchor_opt(opt);
  sp_StringScanner *sc = sp_StringScanner_new_h(cls_id, str);
  sc->fixed_anchor = fixed;
  return sc;
}
sp_StringScanner *sp_StringScanner_new_opt(sp_int cls_id, const char *str, sp_RbVal opt) {
  SP_GC_ROOT_RBVAL(opt);
  return sp_StringScanner_new_opt_h(cls_id, sc_own(str), opt);
}

/* StringScanner#fixed_anchor? */
sp_bool sp_StringScanner_fixed_anchor_p(sp_StringScanner *sc) {
  return sc && sc->fixed_anchor;
}

/* StringScanner#dup / #clone: an independent scanner sharing the source
   string (CRuby shares the string too; scan state is copied, while
   strscan_init_copy drops the matched regexp reference). It copies no
   fixed_anchor either: the copy's anchors are its position's, as CRuby's
   are. */
sp_StringScanner *sp_StringScanner_dup(sp_StringScanner *sc) {SP_GC_ROOT(sc);
  sp_StringScanner *d = (sp_StringScanner *)sp_gc_alloc(sizeof(sp_StringScanner), NULL, sp_StringScanner_scan_gc);
  *d = *sc;
  d->pat = NULL;
  d->wide = NULL;   /* (its own copy of the positions) */
  d->wide_cap = 0;
  if (sc->is_wide) {
    SP_GC_ROOT(d);
    d->is_wide = 0;
    int *w = (int *)sp_gc_alloc(sizeof(int) * (size_t)sc->wide_cap, NULL, NULL);
    memcpy(w, sc->wide, sizeof(int) * (size_t)sc->ncaps);
    sp_gc_wb((void *)d);
    d->wide = w;
    d->wide_cap = sc->wide_cap;
    d->is_wide = 1;
  }
  d->fixed_anchor = 0;
  return d;
}

/* Clamp spinel_re_exec's returned ncap to the stored caps[] size. */
static int sc_clamp_ncaps(int n, int size) {
  if (n < 0) return 0;
  if (n > size) return size;
  return n;
}

/* Both matchers run the pattern against the REST of the string (source + pos)
   so `^` and `\A` re-anchor at the scan pointer, as in CRuby's strscan (the
   scan pointer is the beginning of the subject). Stored capture offsets are
   shifted back to absolute source offsets. A fixed-anchor scanner (`fixed`)
   runs it over the whole string from the pointer instead, so the anchors
   and a lookbehind keep the string's own positions; its offsets are
   absolute already. */
static void sc_shift_caps(int *caps, int ncap, int64_t pos) {
  for (int i = 0; i < ncap; i++)
    if (caps[i] >= 0) caps[i] += (int)pos;
}

/* A String pattern (`lit`, with `pat` NULL) matches its bytes literally, as
   CRuby's strscan does: the one group, the match itself. */
static int sc_lit_at(const char *lit, const char *str, int64_t slen, int64_t at, int *caps) {
  int64_t llen = (int64_t)sp_str_byte_len(lit);
  if (at < 0 || llen > slen - at) return 0;
  if (llen == 1) {
    if (str[at] != lit[0]) return 0;
  } else if (llen > 1) {
    if (str[at] != lit[0] || memcmp(str + at + 1, lit + 1, (size_t)(llen - 1)) != 0) return 0;
  }
  caps[0] = (int)at;
  caps[1] = (int)(at + llen);
  return 2;
}

/* Portable byte-oriented literal search (NUL-safe, uses memchr + memcmp). */
static const char *sc_find_lit(const char *hay, size_t hn, const char *need, size_t nn) {
  if (nn == 0) return hay;
  if (nn > hn) return NULL;
  unsigned char first = (unsigned char)need[0];
  if (nn == 1) return (const char *)memchr(hay, first, hn);
  char last = need[nn - 1];
  const char *p = hay;
  const char *limit = hay + (hn - nn + 1);
  while (p < limit) {
    if ((unsigned char)*p != first) {
      if (++p == limit) return NULL;
      p = (const char *)memchr(p, first, (size_t)(limit - p));
      if (!p) return NULL;
    }
    if (p[nn - 1] == last && (nn == 2 || memcmp(p + 1, need + 1, nn - 2) == 0))
      return p;
    p++;
  }
  return NULL;
}

/* Anchored match: succeed only when the match starts exactly at the scan
   pointer. Returns the length from the pointer to the match's end, or -1.
   A \K starts the match itself (caps[0], what `matched` reads) past the
   pointer; the text scan answers and steps over still starts at it. */
static int64_t sc_match_at_pos(const mrb_regexp_pattern *pat, const char *lit, const char *str, int64_t slen, int64_t pos, int fixed, int *caps, int size, int *ncap_out) {
  if (!pat) {
    if (!sc_lit_at(lit, str, slen, pos, caps)) return -1;
    if (*ncap_out < 2) *ncap_out = 2;
    for (int i = 2; i < *ncap_out; i++) caps[i] = -1;
    return caps[1] - pos;
  }
  sp_re_check_subject(pat, str);
  int at;
  int64_t base = fixed ? 0 : pos;
  int64_t off = pos - base;
  int n = re_exec_attempt_range_raw(pat, str + base, slen - base, off, off, off, caps, size, sp_str_is_binary(str), &at);
  if (n < 0) spinel_re_raise_err(n);
  *ncap_out = sc_clamp_ncaps(n, size);
  if (n == 0 || at != off) { *ncap_out = 0; return -1; }
  sc_shift_caps(caps, *ncap_out, base);
  return caps[1] - pos;
}

/* Forward-search match: returns the absolute offset of the first match at or
   after pos, and writes matched length to *mlen. -1 on miss. */
static int64_t sc_match_forward(const mrb_regexp_pattern *pat, const char *lit, const char *str, int64_t slen, int64_t pos, int fixed, int64_t *mlen, int *caps, int size, int *ncap_out) {
  if (!pat) {
    if (pos < 0 || pos > slen) return -1;
    size_t llen = sp_str_byte_len(lit);
    const char *hit = sc_find_lit(str + pos, (size_t)(slen - pos), lit, llen);
    if (!hit) return -1;
    int64_t at = (int64_t)(hit - str);
    caps[0] = (int)at;
    caps[1] = (int)(at + (int64_t)llen);
    if (*ncap_out < 2) *ncap_out = 2;
    for (int i = 2; i < *ncap_out; i++) caps[i] = -1;
    *mlen = (int64_t)llen;
    return at;
  }
  sp_re_check_subject(pat, str);
  int64_t base = fixed ? 0 : pos;
  int n = spinel_re_exec(pat, str + base, slen - base, pos - base, caps, size, sp_str_is_binary(str));
  *ncap_out = sc_clamp_ncaps(n, size);
  if (n <= 0 || caps[0] < 0) { *ncap_out = 0; return -1; }
  sc_shift_caps(caps, *ncap_out, base);
  *mlen = caps[1] - caps[0];
  return caps[0];
}

/* src[start, len] as a new String, cut to what src holds now; NULL where it
   shrank below start since the offsets were taken (CRuby's extract_range) */
static char *sc_substr(const char *src, int64_t start, int64_t len) {SP_GC_ROOT_STR(src);
  int64_t slen = (int64_t)sp_str_byte_len(src);
  if (start > slen) return NULL;
  if (len > slen - start) len = slen - start;
  char *out = sp_str_alloc((size_t)len);
  memcpy(out, src + start, (size_t)len);
  out[len] = 0;
  sp_str_set_len(out, (size_t)len);
  if (sp_str_is_binary(src)) sp_str_mark_binary(out);
  else if (sp_str_ascii_name(src)) sp_str_apply_encoding(out, SP_STR_US_ASCII);
  return out;
}

/* The last match, source[off, len] (an offset and a length, no String). */
static void sc_set_match(sp_StringScanner *sc, int64_t off, int64_t len) {
  sc->m_off = off;
  sc->m_len = len;
}

/* Expected byte length of a multi-byte UTF-8 lead byte (2..4), or 0. */
static int sc_utf8_lead_width(unsigned c) {
  if (c >= 0xC2 && c <= 0xDF) return 2;
  if (c >= 0xE0 && c <= 0xEF) return 3;
  if (c >= 0xF0 && c <= 0xF4) return 4;
  return 0;
}

/* Whether the second byte of a 3- or 4-byte sequence violates RFC 3629
   (overlong E0, surrogate half ED, or > U+10FFFF F4). */
static int sc_utf8_bad_second(unsigned c, int n, unsigned c1) {
  if (n == 3 && ((c == 0xE0 && c1 < 0xA0) || (c == 0xED && c1 >= 0xA0))) return 1;
  if (n == 4 && ((c == 0xF0 && c1 < 0x90) || (c == 0xF4 && c1 >= 0x90))) return 1;
  return 0;
}

/* Valid RFC 3629 multi-byte UTF-8 sequence length at p (2..4), or 0 when
   not a valid multi-byte character. Matches sp_utf8_valid_len in lib/sp_str.h
   (kept local because packages include only spinel/runtime.h). */
static int sc_utf8_valid_len(const unsigned char *p, size_t avail) {
  int n = sc_utf8_lead_width(p[0]);
  if (!n || avail < (size_t)n) return 0;
  for (int i = 1; i < n; i++)
    if ((p[i] & 0xC0) != 0x80) return 0;
  if (sc_utf8_bad_second(p[0], n, p[1])) return 0;
  return n;
}

/* Whether the remaining `avail` bytes at p are a valid prefix of a multi-byte
   UTF-8 sequence cut short by the current scan pointer (e.g. pos= landed
   mid-character). The charpos checkpoint stops before such a prefix so a
   subsequent advance past the character counts it as 1 instead of N bytes. */
static int sc_utf8_truncated_prefix(const unsigned char *p, size_t avail) {
  int n = sc_utf8_lead_width(p[0]);
  if (!n || avail >= (size_t)n) return 0;
  for (size_t i = 1; i < avail; i++)
    if ((p[i] & 0xC0) != 0x80) return 0;
  if (avail >= 2 && sc_utf8_bad_second(p[0], n, p[1])) return 0;
  return 1;
}

/* Byte length of the character starting at src[pos], respecting binary
   encoding and RFC 3629 UTF-8 validity (malformed bytes take 1 byte). */
static int64_t sc_char_len(const char *src, int64_t pos, int64_t len) {
  if (sp_str_is_binary(src)) return 1;
  const unsigned char *p = (const unsigned char *)src + pos;
  if (*p < 0x80) return 1;
  int w = sc_utf8_valid_len(p, (size_t)(len - pos));
  return w > 0 ? (int64_t)w : 1;
}

/* Shared core for scan/check/scan_until/check_until/match?/skip/exist?/skip_until.
   Updates match state (and advances sc->pos when `advance` is set), returning 1 on
   match with the original pointer and consumed byte span written to out params. */
static int sc_do_match(sp_StringScanner *sc, const mrb_regexp_pattern *pat, const char *lit,
                       int forward, int advance, int64_t *orig_pos_out, int64_t *consumed_out) {
  SP_GC_ROOT(sc);
  SP_GC_ROOT_STR(lit);
  if (!sc || (!pat && !lit)) return 0;
  sc_sync(sc);
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  int64_t orig_pos = sc->pos;
  if (orig_pos > slen) { sc_clear_match(sc); return 0; }   /* the String shrank below the pointer */
  int64_t mstart, mlen = 0, match_len, consumed;
  const int size = sc_caps_room(sc, pat);
  int *caps = sc_caps(sc);
  if (forward) {
    mstart = sc_match_forward(pat, lit, sc->source, slen, orig_pos, sc->fixed_anchor, &mlen, caps, size, &sc->ncaps);
    if (mstart < 0) { sc_clear_match(sc); return 0; }
    match_len = mlen;
    consumed = (mstart + mlen) - orig_pos;
  } else {
    mlen = sc_match_at_pos(pat, lit, sc->source, slen, orig_pos, sc->fixed_anchor, caps, size, &sc->ncaps);
    if (mlen < 0) { sc_clear_match(sc); return 0; }
    mstart = caps[0];
    match_len = caps[1] - caps[0];
    consumed = mlen;
  }
  sc->last_pos = orig_pos;
  sc->match_start = mstart;
  sc_set_match(sc, mstart, match_len);
  sc->matched_p = 1;
  sc->pat = pat;
  if (advance) sc->pos = orig_pos + consumed;
  *orig_pos_out = orig_pos;
  *consumed_out = consumed;
  return 1;
}

static const char *sc_match_str(sp_StringScanner *sc, const mrb_regexp_pattern *pat, const char *lit,
                                int forward, int advance) {
  SP_GC_ROOT(sc);
  int64_t orig_pos = 0, consumed = 0;
  if (!sc_do_match(sc, pat, lit, forward, advance, &orig_pos, &consumed)) return NULL;
  return sc_substr(sc->source, orig_pos, consumed);
}

static sp_RbVal sc_match_len(sp_StringScanner *sc, const mrb_regexp_pattern *pat, const char *lit,
                             int forward, int advance) {
  int64_t orig_pos = 0, consumed = 0;
  if (!sc_do_match(sc, pat, lit, forward, advance, &orig_pos, &consumed)) return sp_box_nil();
  return sp_box_int((sp_int)consumed);
}

/* The bindings: a Regexp pattern, or a String one matched literally. */
const char *sp_StringScanner_scan(sp_StringScanner *sc, mrb_regexp_pattern *pat) { return sc_match_str(sc, pat, NULL, 0, 1); }
const char *sp_StringScanner_scan_str(sp_StringScanner *sc, const char *lit) { return sc_match_str(sc, NULL, lit, 0, 1); }
const char *sp_StringScanner_check(sp_StringScanner *sc, mrb_regexp_pattern *pat) { return sc_match_str(sc, pat, NULL, 0, 0); }
const char *sp_StringScanner_check_str(sp_StringScanner *sc, const char *lit) { return sc_match_str(sc, NULL, lit, 0, 0); }
const char *sp_StringScanner_scan_until(sp_StringScanner *sc, mrb_regexp_pattern *pat) { return sc_match_str(sc, pat, NULL, 1, 1); }
const char *sp_StringScanner_scan_until_str(sp_StringScanner *sc, const char *lit) { return sc_match_str(sc, NULL, lit, 1, 1); }
const char *sp_StringScanner_check_until(sp_StringScanner *sc, mrb_regexp_pattern *pat) { return sc_match_str(sc, pat, NULL, 1, 0); }
const char *sp_StringScanner_check_until_str(sp_StringScanner *sc, const char *lit) { return sc_match_str(sc, NULL, lit, 1, 0); }
sp_RbVal sp_StringScanner_match_q(sp_StringScanner *sc, mrb_regexp_pattern *pat) { return sc_match_len(sc, pat, NULL, 0, 0); }
sp_RbVal sp_StringScanner_match_q_str(sp_StringScanner *sc, const char *lit) { return sc_match_len(sc, NULL, lit, 0, 0); }
sp_RbVal sp_StringScanner_skip(sp_StringScanner *sc, mrb_regexp_pattern *pat) { return sc_match_len(sc, pat, NULL, 0, 1); }
sp_RbVal sp_StringScanner_skip_str(sp_StringScanner *sc, const char *lit) { return sc_match_len(sc, NULL, lit, 0, 1); }
sp_RbVal sp_StringScanner_exist_q(sp_StringScanner *sc, mrb_regexp_pattern *pat) { return sc_match_len(sc, pat, NULL, 1, 0); }
sp_RbVal sp_StringScanner_exist_q_str(sp_StringScanner *sc, const char *lit) { return sc_match_len(sc, NULL, lit, 1, 0); }
sp_RbVal sp_StringScanner_skip_until(sp_StringScanner *sc, mrb_regexp_pattern *pat) { return sc_match_len(sc, pat, NULL, 1, 1); }
sp_RbVal sp_StringScanner_skip_until_str(sp_StringScanner *sc, const char *lit) { return sc_match_len(sc, NULL, lit, 1, 1); }

/* StringScanner#[n] -- the nth capture group of the last scan/check.
   Group 0 is the whole match; a negative index counts back from the last
   group. Returns NULL (Ruby nil) when there was no match, the index is out
   of range, or the group didn't participate. */
const char *sp_StringScanner_aref(sp_StringScanner *sc, sp_int n) {SP_GC_ROOT(sc);
  if (!sc || !sc->matched_p) return NULL;
  sc_sync(sc);
  sp_int ngroups = sc->ncaps / 2;
  if (n < -ngroups || n >= ngroups) return NULL;
  if (n < 0) n += ngroups;
  const int *caps = sc_caps(sc);
  int st = caps[2 * (int)n];
  int en = caps[2 * (int)n + 1];
  if (st < 0 || en < st) return NULL;
  return sc_substr(sc->source, st, en - st);
}

/* Shared named-capture lookup for both String and Symbol keys. Callers root
   `sc` and any GC-managed `name` before calling. */
static const char *sc_aref_name_bytes(sp_StringScanner *sc, const char *name, size_t nlen) {
  if (!sc || !sc->matched_p) return NULL;
  int g = (sc->pat && memchr(name, 0, nlen) == NULL)
            ? sp_re_name_group(sc->pat, name, sc_caps(sc), sc->ncaps)
            : -1;
  if (g < 0) sp_raise_cls("IndexError", sp_sprintf("undefined group name reference: %.*s", (int)nlen, name));
  return sp_StringScanner_aref(sc, g);
}

/* StringScanner#["name"] -- named capture lookup. Returns NULL when there is
   no active match; raises IndexError when the group name is undefined (or
   when the last match had no regexp, e.g. a String pattern or getch). */
const char *sp_StringScanner_aref_name(sp_StringScanner *sc, const char *name) {SP_GC_ROOT(sc); SP_GC_ROOT_STR(name);
  if (!sc || !sc->matched_p) return NULL;
  if (!name) name = sp_str_empty;
  return sc_aref_name_bytes(sc, name, sp_str_byte_len(name));
}

/* StringScanner#[idx] for Symbol or dynamic/boxed arguments (Integer, Symbol,
   String, Float, or object responding to #to_int). When not matched, CRuby
   returns nil immediately before checking the argument type. */
const char *sp_StringScanner_aref_any(sp_StringScanner *sc, sp_RbVal idx) {SP_GC_ROOT(sc); SP_GC_ROOT_RBVAL(idx);
  if (!sc || !sc->matched_p) return NULL;
  if (idx.tag == SP_TAG_INT) return sp_StringScanner_aref(sc, idx.v.i);
  if (idx.tag == SP_TAG_SYM) {
    const char *nm = sp_sym_name_fn ? sp_sym_name_fn((sp_sym)idx.v.i) : sp_str_empty;
    return sc_aref_name_bytes(sc, nm, sp_str_byte_len(nm));
  }
  if (sp_rbval_is_string(idx)) {
    const char *nm = sp_rbval_string_bytes(idx);
    return sc_aref_name_bytes(sc, nm, sp_str_byte_len(nm));
  }
  return sp_StringScanner_aref(sc, sp_poly_arg_int(idx));
}

const char *sp_StringScanner_matched(sp_StringScanner *sc) {
  if (!sc || !sc->matched_p) return NULL;
  sc_sync(sc);
  return sc_substr(sc->source, sc->m_off, sc->m_len);
}

sp_bool sp_StringScanner_matched_p(sp_StringScanner *sc) {
  if (!sc) return FALSE;
  return sc->matched_p ? TRUE : FALSE;
}

/* StringScanner#matched_size: byte length of the last match, or nil. */
sp_RbVal sp_StringScanner_matched_size(sp_StringScanner *sc) {
  if (!sc || !sc->matched_p) return sp_box_nil();
  return sp_box_int((sp_int)sc->m_len);
}

/* StringScanner#captures: Array of capture groups 1..ncap-1 (nil for
   non-participating groups), or nil when not matched. */
sp_RbVal sp_StringScanner_captures(sp_StringScanner *sc) {SP_GC_ROOT(sc);
  if (!sc || !sc->matched_p) return sp_box_nil();
  int ngroups = sc->ncaps / 2;
  sp_PolyArray *a = sp_PolyArray_new_cap(ngroups > 1 ? ngroups - 1 : 0);
  SP_GC_ROOT(a);
  for (int i = 1; i < ngroups; i++) {
    const char *g = sp_StringScanner_aref(sc, i);
    sp_RbVal v = g ? sp_box_str_new(g) : sp_box_nil();
    SP_GC_ROOT_RBVAL(v);
    sp_PolyArray_push(a, v);
  }
  return sp_box_poly_array(a);
}

/* StringScanner#named_captures: {String name => String | nil}. Returns an
   empty Hash when not matched or when the matched pattern has no named
   groups (matches CRuby). */
sp_RbVal sp_StringScanner_named_captures(sp_StringScanner *sc) {SP_GC_ROOT(sc);
  if (!sp_json_mk_hash_fn) return sp_box_nil();
  sp_RbVal h = sp_json_mk_hash_fn();
  SP_GC_ROOT_RBVAL(h);
  if (!sc || !sc->matched_p || !sc->pat || !sp_json_hash_set_fn) return h;
  int n = re_num_named(sc->pat);
  for (int i = 0; i < n; i++) {
    int g = -1;
    const char *nm = re_named_name(sc->pat, i, &g);
    if (!nm) continue;
    const char *k = sp_hash_key_from_bytes(nm, strlen(nm), 0);
    SP_GC_ROOT_STR(k);
    g = sp_re_name_group(sc->pat, nm, sc_caps(sc), sc->ncaps);
    const char *val = sp_StringScanner_aref(sc, g);
    sp_RbVal v = val ? sp_box_str_new(val) : sp_box_nil();
    SP_GC_ROOT_RBVAL(v);
    sp_json_hash_set_fn(h, k, v);
  }
  return h;
}

/* StringScanner#values_at(*indices): Array of captures for each index
   (Integer, String, Symbol, or #to_int), or nil when not matched. */
sp_RbVal sp_StringScanner_values_at(sp_StringScanner *sc, sp_int argc, sp_RbVal *argv) {SP_GC_ROOT(sc);
  if (!sc || !sc->matched_p) return sp_box_nil();
  SP_GC_SAVE();
  for (sp_int i = 0; i < argc; i++) _sp_gc_root_push((void **)((uintptr_t)&argv[i] | (uintptr_t)1));
  sp_PolyArray *a = sp_PolyArray_new_cap(argc > 0 ? argc : 0);
  SP_GC_ROOT(a);
  for (sp_int i = 0; i < argc; i++) {
    const char *g = sp_StringScanner_aref_any(sc, argv[i]);
    sp_RbVal v = g ? sp_box_str_new(g) : sp_box_nil();
    SP_GC_ROOT_RBVAL(v);
    sp_PolyArray_push(a, v);
  }
  return sp_box_poly_array(a);
}

sp_int sp_StringScanner_pos(sp_StringScanner *sc) {
  if (!sc) return 0;
  return (sp_int)sc->pos;
}

/* StringScanner#bol? / #beginning_of_line?: the scan pointer is at the start
   of the string or just after a "\n" */
sp_bool sp_StringScanner_bol_p(sp_StringScanner *sc) {
  if (!sc || sc->pos <= 0) return 1;
  sc_sync(sc);
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  return sc->pos <= slen && sc->source[sc->pos - 1] == '\n';
}

/* StringScanner#size: the groups of the last match, the whole match
   counted; nil when the last match failed */
sp_RbVal sp_StringScanner_size(sp_StringScanner *sc) {
  if (!sc || !sc->matched_p) return sp_box_nil();
  return sp_box_int((sp_int)(sc->ncaps > 0 ? sc->ncaps / 2 : 1));
}

/* StringScanner#charpos: character offset of the scan pointer.
   O(1) for binary and ASCII-7 strings; lazy O(1)-amortized checkpoint
   cursor over UTF-8 strings (counting RFC 3629 sequences and malformed
   bytes individually, matching CRuby's rb_enc_strlen on source[0, pos)). */
sp_int sp_StringScanner_charpos(sp_StringScanner *sc) {
  if (!sc || sc->pos <= 0) return 0;
  sc_sync(sc);
  size_t fb;
  if (sp_str_fixed_width(sc->source, &fb) || sp_str_is_binary(sc->source))
    return (sp_int)sc->pos;
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  int64_t pos = sc->pos > slen ? slen : sc->pos;
  /* sc_sync catches a moved buffer. An in-place edit can also change
     the number of characters before the same byte position. */
  uint32_t gen = sp_str_has_hdr(sc->source)
    ? sp_str_fd_gen((const sp_str_hdr *)sp_fd_base(sc->source)) : 0;
  if (sc->charpos_byte && (pos < sc->charpos_byte || gen != sc->charpos_gen))
    sc_reset_charpos(sc);
  sc->charpos_gen = gen;
  if (pos == sc->charpos_byte) return (sp_int)sc->charpos_char;
  const unsigned char *base = (const unsigned char *)sc->source;
  const unsigned char *p = base + sc->charpos_byte;
  const unsigned char *end = base + pos;
  int64_t n = sc->charpos_char;
  for (;;) {
    while ((size_t)(end - p) >= sizeof(uint64_t)) {
      uint64_t w;
      memcpy(&w, p, sizeof(w));
      if (w & 0x8080808080808080ULL) break;
      p += sizeof(w);
      n += (int64_t)sizeof(w);
    }
    if (p == end) break;
    if (*p < 0x80) {
      p++;
      n++;
    }
    else {
      size_t avail = (size_t)(end - p);
      int width = sc_utf8_valid_len(p, avail);
      if (width > 0) {
        p += width;
        n++;
      }
      else if (sc_utf8_truncated_prefix(p, avail)) {
        sc->charpos_byte = (int64_t)(p - base);
        sc->charpos_char = n;
        return (sp_int)(n + (int64_t)avail);
      }
      else {
        p++;
        n++;
      }
    }
  }
  sc->charpos_byte = pos;
  sc->charpos_char = n;
  return (sp_int)n;
}

sp_int sp_StringScanner_pos_set(sp_StringScanner *sc, sp_int p) {SP_GC_ROOT(sc);
  if (!sc) return 0;
  sc_sync(sc);
  /* CRuby: a negative position counts from the end; anything out of the
     [0, bytesize] range raises RangeError (never index out of the buffer). */
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  int64_t np = (int64_t)p;
  if (np < 0) np += slen;
  if (np < 0 || np > slen) sp_raise_cls("RangeError", "index out of range");
  sc->pos = np;
  return p;
}

sp_bool sp_StringScanner_eos_p(sp_StringScanner *sc) {
  if (!sc) return TRUE;
  sc_sync(sc);
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  return (sc->pos >= slen) ? TRUE : FALSE;
}

static void sc_advance_unit(sp_StringScanner *sc, int64_t clen) {
  int64_t pos = sc->pos;
  sc->last_pos = pos;
  sc->match_start = pos;
  sc_set_match(sc, pos, clen);
  sc_set_single_cap(sc, pos, clen);
  sc->pat = NULL;
  sc->matched_p = 1;
  sc->pos = pos + clen;
}

const char *sp_StringScanner_getch(sp_StringScanner *sc) {SP_GC_ROOT(sc);
  if (!sc) return sp_str_empty;
  sc_sync(sc);
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  if (sc->pos >= slen) {
    sc_clear_match(sc);
    return NULL;
  }
  int64_t pos = sc->pos;
  int64_t clen = sc_char_len(sc->source, pos, slen);
  sc_advance_unit(sc, clen);
  return sc_substr(sc->source, pos, clen);
}

/* #get_byte / #scan_byte: the byte at the pointer, taken (a one-byte
   String, or its value), and #matched; nil at the end. #peek_byte reads it
   without moving or matching. */
const char *sp_StringScanner_get_byte(sp_StringScanner *sc) {SP_GC_ROOT(sc);
  if (!sc) return NULL;
  sc_sync(sc);
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  if (sc->pos >= slen) {
    sc_clear_match(sc);
    return NULL;
  }
  int64_t pos = sc->pos;
  sc_advance_unit(sc, 1);
  return sc_substr(sc->source, pos, 1);
}
sp_RbVal sp_StringScanner_scan_byte(sp_StringScanner *sc) {SP_GC_ROOT(sc);
  if (!sc) return sp_box_nil();
  sc_sync(sc);
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  if (sc->pos >= slen) {
    sc_clear_match(sc);
    return sp_box_nil();
  }
  sp_int b = (unsigned char)sc->source[sc->pos];
  sc_advance_unit(sc, 1);
  return sp_box_int(b);
}
sp_RbVal sp_StringScanner_peek_byte(sp_StringScanner *sc) {
  if (!sc) return sp_box_nil();
  sc_sync(sc);
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  if (sc->pos >= slen) return sp_box_nil();
  return sp_box_int((unsigned char)sc->source[sc->pos]);
}

const char *sp_StringScanner_peek(sp_StringScanner *sc, sp_int n) {
  if (!sc) return sp_str_empty;
  sc_sync(sc);
  /* (at the end CRuby answers "" for any length) */
  if (n < 0 && sc->pos < (int64_t)sp_str_byte_len(sc->source))
    sp_raise_cls("ArgumentError", "negative string size (or size too big)");
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  int64_t avail = slen - sc->pos;
  int64_t take = n < avail ? n : avail;
  if (take <= 0) return sc_substr(sc->source, 0, 0);
  return sc_substr(sc->source, sc->pos, take);
}

sp_StringScanner *sp_StringScanner_unscan(sp_StringScanner *sc) {SP_GC_ROOT(sc);
  if (!sc) return sc;
  /* CRuby raises StringScanner::Error when there is no match record to
     rewind to: a double unscan, or unscan before any successful scan.
     Guard before mutating state so a failed unscan leaves pos intact. */
  if (!sc->matched_p) {
    sp_raise_cls("StringScanner::Error",
                 "unscan failed: previous match record not exist");
  }
  sc->pos = sc->last_pos;
  sc_clear_match(sc);
  sc_reset_charpos(sc);
  return sc;
}

const char *sp_StringScanner_rest(sp_StringScanner *sc) {
  if (!sc) return sp_str_empty;
  sc_sync(sc);
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  int64_t rem = slen - sc->pos;
  if (rem <= 0) return sc_substr(sc->source, 0, 0);   /* a new String, as each answer is */
  return sc_substr(sc->source, sc->pos, rem);
}

sp_int sp_StringScanner_rest_size(sp_StringScanner *sc) {
  if (!sc) return 0;
  sc_sync(sc);
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  int64_t rem = slen - sc->pos;
  return rem < 0 ? 0 : (sp_int)rem;
}

sp_bool sp_StringScanner_rest_p(sp_StringScanner *sc) {
  if (!sc) return FALSE;
  sc_sync(sc);
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  return (sc->pos < slen) ? TRUE : FALSE;
}

sp_StringScanner *sp_StringScanner_terminate(sp_StringScanner *sc) {
  if (!sc) return sc;
  sc_sync(sc);
  sc->pos = (int64_t)sp_str_byte_len(sc->source);
  sc_clear_match(sc);
  return sc;
}

const char *sp_StringScanner_string(sp_StringScanner *sc) {
  if (!sc) return sp_str_empty;
  sc_sync(sc);
  return sc->source;
}
/* #string as the shared handle: the String itself */
sp_String *sp_StringScanner_string_h(sp_StringScanner *sc) { return sc->str; }

const char *sp_StringScanner_pre_match(sp_StringScanner *sc) {
  if (!sc || !sc->matched_p) return NULL;
  sc_sync(sc);
  if (sc->match_start <= 0) return sc_substr(sc->source, 0, 0);
  return sc_substr(sc->source, 0, sc->match_start);
}

const char *sp_StringScanner_post_match(sp_StringScanner *sc) {
  if (!sc || !sc->matched_p) return NULL;
  sc_sync(sc);
  int64_t mlen = sc->m_len;
  int64_t start = sc->match_start + mlen;
  int64_t slen = (int64_t)sp_str_byte_len(sc->source);
  return sc_substr(sc->source, start, slen - start);
}

/* #string=: scan another String from the start (CRuby resets the scanner
   as #reset does) and answer it */
sp_String *sp_StringScanner_string_set_h(sp_StringScanner *sc, sp_String *str) {SP_GC_ROOT(sc);SP_GC_ROOT(str);
  if (!sc) return str;
  sc_keep(sc, str);
  sc->pos = 0;
  sc->last_pos = 0;
  sc->match_start = 0;
  sc_clear_match(sc);
  sc_reset_charpos(sc);
  return str;
}
const char *sp_StringScanner_string_set(sp_StringScanner *sc, const char *str) {SP_GC_ROOT(sc);
  return sp_String_cstr(sp_StringScanner_string_set_h(sc, sc_own(str)));
}

/* #concat / #<<: append to the String the scanner reads, the program's own;
   the position and the last match stay, as offsets into the longer source. */
sp_StringScanner *sp_StringScanner_concat(sp_StringScanner *sc, const char *str) {SP_GC_ROOT(sc);SP_GC_ROOT_STR(str);
  if (!sc || !str) return sc;
  sc_sync(sc);   /* the program may have grown the String since the last entry */
  int bin = sp_str_is_binary(sc->source);
  sp_String_append_n(sc->str, str, sp_str_byte_len(str));
  sc_sync(sc);
  if (sp_str_is_binary(sc->source) != bin) sc_reset_charpos(sc);
  return sc;
}

sp_StringScanner *sp_StringScanner_reset(sp_StringScanner *sc) {
  if (!sc) return sc;
  sc->pos = 0;
  sc->last_pos = 0;
  sc_clear_match(sc);
  sc_reset_charpos(sc);
  return sc;
}
