#ifndef SP_STRSCAN_H
#define SP_STRSCAN_H
/* StringScanner -- a carried-C spin package (Path B typed object).

   The struct lives here, owned by the package; it is a header so that a
   program's subclass of StringScanner (native_subclass) can embed it ahead
   of its own instance variables. cls_id is the first field (the object
   header convention shared with user classes). */
#include "spinel/runtime.h"

/* Compiled patterns (mrb_regexp_pattern *) are malloc-owned with program
   lifetime (SP_BUILTIN_REGEX is never traced by the GC). */
typedef struct mrb_regexp_pattern mrb_regexp_pattern;

/* The scanner struct lives in spinel's GC heap. `str` is the
   String the program handed over, which the program may still change: `source`
   is where its bytes are as of the last entry. The
   last match is kept as an offset into it and a length, as CRuby's
   StringScanner keeps it, and #matched reads it out as a new String: the
   String a scan answers is the program's alone, held by no scanner. */
/* Capture slots stored from the last successful scan/check, so
   StringScanner#[] / #captures / #named_captures / #values_at can return
   numbered and named groups. caps holds [start,end) byte offsets into
   `source`, group 0 first; unmatched groups are -1. ncaps is the number
   of valid ints (2 per group, group 0 included). The positions of a pattern
   with more than 31 groups are in `wide`, a block of the GC, while `is_wide`
   is set. `pat` is the regexp
   pattern of the last successful regexp match (NULL for string-literal
   matches, getch/get_byte, dup/clone, or no match). */
#define SP_SS_MAXCAP 64
typedef struct sp_StringScanner_s {
  sp_int                    cls_id;       /* object header: runtime class id, compiler-stamped */
  sp_String                *str;          /* the String it was opened on or handed, as its shared handle */
  const char               *source;       /* str's bytes, read again on each entry (sc_sync) */
  const mrb_regexp_pattern *pat;          /* last matched regexp (program-lifetime, not GC-traced) */
  int64_t                   m_off, m_len; /* the last match: source[m_off, m_len] */
  int64_t                   pos;
  int64_t                   last_pos;     /* pos before the last advance (unscan rewinds here) */
  int64_t                   match_start;  /* where the last match begins (pre/post_match) --
                                             differs from last_pos after scan_until */
  int64_t                   charpos_byte; /* lazy UTF-8 charpos checkpoint: byte offset */
  int64_t                   charpos_char; /* lazy UTF-8 charpos checkpoint: char offset */
  uint32_t                  charpos_gen;  /* generation of the bytes counted so far */
  int                       matched_p;    /* int (not sp_bool) -- keep layout compact; 0/1 */
  int                       fixed_anchor; /* StringScanner.new(str, fixed_anchor: true): `^`, `\A`
                                             and lookbehind read the whole string, not the rest */
  int                       ncaps;
  int                       caps[SP_SS_MAXCAP];
  int                      *wide;
  int                       wide_cap;
  int                       is_wide;
} sp_StringScanner;

/* marks the source string; a subclass's scan calls it first */
void sp_StringScanner_scan_gc(void *p);
sp_StringScanner *sp_StringScanner_new(sp_int cls_id, const char *str);
sp_StringScanner *sp_StringScanner_new_opt(sp_int cls_id, const char *str, sp_RbVal opt);
/* the constructors' in-place twins, which a subclass's `super` in
   initialize calls */
void sp_StringScanner_init_h(sp_StringScanner *sc, sp_int cls_id, sp_String *str);
void sp_StringScanner_init_opt_h(sp_StringScanner *sc, sp_int cls_id, sp_String *str, sp_RbVal opt);
void sp_StringScanner_init(sp_StringScanner *sc, sp_int cls_id, const char *str);
void sp_StringScanner_init_opt(sp_StringScanner *sc, sp_int cls_id, const char *str, sp_RbVal opt);

#endif
