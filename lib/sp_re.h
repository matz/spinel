#ifndef SP_RE_H
#define SP_RE_H
/* sp_re.h -- regexp wrappers + MatchData, compiled once in lib/sp_re.c.
 *
 * The regexp ENGINE (re_compile / spinel_re_exec / re_free) is the separate
 * build/regexp/ library; this layer is spinel's Ruby-facing surface
 * (Regexp#match, gsub/sub/scan/split, the $~/$1.. match registers, and
 * MatchData). The match-register globals are per-process singletons: the
 * generated TU reads them directly for $&/$1.. (codegen_expr.c) and marks
 * them in its whole-program GC root hook, so they are extern here and
 * defined once in lib/sp_re.c.
 *
 * Kept in spinel_rt.h (TU-coupled): the whole-program GC root hook
 * sp_re_mark_globals, the startup-error handler (longjmps through a
 * TU-local jmp_buf), and the hash-replacement gsub/sub variants (await
 * the typed-hash batch). */
#include "sp_array.h"   /* sp_StrArray / sp_PolyArray / sp_RbVal + heap */
#include "sp_str.h"     /* string helpers used by the wrappers */

/* The engine's internal flag bits. re_internal.h is the port island's own
   header and is not included here, so the three this side reads are named
   again; sp_re_raw_flags() answers a pattern's set. */
#define SP_RE_F_IGNORECASE    1
#define SP_RE_F_DOTALL        4   /* Ruby's /m: dot matches newline */
#define SP_RE_F_EXTENDED      8
#define SP_RE_F_FIXEDENCODING 16
#define SP_RE_F_NOENCODING    32
#define SP_RE_F_ENC_EUCJP     64
#define SP_RE_F_ENC_SJIS      128
#define SP_RE_F_ENC_BINARY    256  /* BINARY with no //n: a union over a BINARY operand */

/* ---- regexp engine ABI (implemented in build/regexp/) ---- */
typedef struct mrb_regexp_pattern mrb_regexp_pattern;
mrb_regexp_pattern* re_compile(const char *pattern, int64_t len, uint32_t flags);
void re_free(mrb_regexp_pattern *pat);
/* Regexp#frozen?: a literal is frozen, what Regexp.new or union built is not until frozen */
mrb_regexp_pattern *sp_re_new_string(const char *s, uint32_t flags);
mrb_regexp_pattern *sp_re_unfrozen(mrb_regexp_pattern *pat);
mrb_regexp_pattern *sp_re_freeze(mrb_regexp_pattern *pat);
int sp_re_frozen(const mrb_regexp_pattern *pat);

/* Compile a regex literal on first use and cache it in *slot.
   Under SP_THREADS, the fast path uses an acquire load and the slow path
   publishes via CAS (freeing any racing duplicate) so every thread observes
   the same Regexp object identity (`equal?`) without holding a lock across
   re_compile. */
SP_NOINLINE mrb_regexp_pattern *sp_re_lit_compile(mrb_regexp_pattern **slot,
                                                  const char *src, int len, int flg);
static inline mrb_regexp_pattern *sp_re_lit_get(mrb_regexp_pattern **slot,
                                                const char *src, int len, int flg) {
#ifdef SP_THREADS
  mrb_regexp_pattern *p = SP_ATOMIC_LOAD(slot, __ATOMIC_ACQUIRE);
#else
  mrb_regexp_pattern *p = *slot;
#endif
  return SP_LIKELY(p != NULL) ? p : sp_re_lit_compile(slot, src, len, flg);
}
int spinel_re_exec(const mrb_regexp_pattern *pat, const char *str, int64_t len, int64_t start, int *captures, int captures_size, int binary);
int spinel_re_exec_range(const mrb_regexp_pattern *pat, const char *str, int64_t len, int64_t start, int64_t start_limit, int64_t gpos, int *captures, int captures_size, int binary);
/* spinel_re_exec that also answers where the matching attempt began, which a \K
   leaves short of group 0's start (lib/regexp/re_spinel.c) */
int re_exec_attempt(const mrb_regexp_pattern *pat, const char *str, int64_t len, int64_t start, int *captures, int captures_size, int binary, int *attempt);
int re_exec_attempt_range_raw(const mrb_regexp_pattern *pat, const char *str, int64_t len, int64_t start, int64_t start_limit, int64_t gpos, int *captures, int captures_size, int binary, int *attempt);
/* A Regexp slot holds NULL while it holds nil (a local a write under a
   condition left nil): a search with it is a String method's handed nil for
   its pattern, CRuby's TypeError, where the engine read through NULL. The
   runtime searches through these wrappers, never the engine's own entries. */
SP_NORETURN void sp_re_nil_pattern(void);
static inline int sp_re_exec_ck(const mrb_regexp_pattern *pat, const char *str, int64_t len, int64_t start,
                                int *captures, int captures_size, int binary) {
  if (SP_UNLIKELY(!pat)) sp_re_nil_pattern();
  return spinel_re_exec(pat, str, len, start, captures, captures_size, binary);
}
static inline int sp_re_exec_range_ck(const mrb_regexp_pattern *pat, const char *str, int64_t len, int64_t start,
                                      int64_t start_limit, int64_t gpos, int *captures, int captures_size, int binary) {
  if (SP_UNLIKELY(!pat)) sp_re_nil_pattern();
  return spinel_re_exec_range(pat, str, len, start, start_limit, gpos, captures, captures_size, binary);
}
static inline int sp_re_exec_attempt_range_ck(const mrb_regexp_pattern *pat, const char *str, int64_t len, int64_t start,
                                              int64_t start_limit, int64_t gpos, int *captures, int captures_size,
                                              int binary, int *attempt) {
  if (SP_UNLIKELY(!pat)) sp_re_nil_pattern();
  return re_exec_attempt_range_raw(pat, str, len, start, start_limit, gpos, captures, captures_size, binary, attempt);
}
/* the String methods that take a String or a Regexp: nil is neither, and
   CRuby's TypeError names the String it converts to */
SP_NORETURN void sp_re_nil_pattern_str(void);
/* a String taken as a pattern's source (match, match?): nil is TypeError */
static inline const char *sp_re_pattern_src(const char *s) {
  if (SP_UNLIKELY(!s)) sp_re_nil_pattern();
  return s;
}
static inline int sp_re_exec_attempt_ck(const mrb_regexp_pattern *pat, const char *str, int64_t len, int64_t start,
                                        int *captures, int captures_size, int binary, int *attempt) {
  if (SP_UNLIKELY(!pat)) sp_re_nil_pattern();
  return re_exec_attempt(pat, str, len, start, captures, captures_size, binary, attempt);
}
SP_NORETURN void spinel_re_raise_err(int err);
/* named-capture introspection (lib/regexp/re_compile.c) */
int re_num_named(const mrb_regexp_pattern *pat);
const char *re_named_name(const mrb_regexp_pattern *pat, int i, int *group_out);
int re_named_group(const mrb_regexp_pattern *pat, const char *name);
int sp_re_name_group(const mrb_regexp_pattern *pat, const char *name, const int *caps, int ncaps);
/* The positions a search of pat needs room for, two a group. The arrays that
   take one are sized by it, and hold at least SP_RE_INLINE_CAPS, which is
   what a saved frame keeps without a block of its own. A Regexp's object
   starts with this, so each search reads the number with one load. */
#define SP_RE_INLINE_CAPS 64
typedef struct { const void *program; int nregs; } sp_re_head;
static inline int sp_re_ncaps(const mrb_regexp_pattern *pat) {
  return pat ? ((const sp_re_head *)(const void *)pat)->nregs : SP_RE_INLINE_CAPS;
}
/* An array for the nc positions of a search: fixed for up to 31 groups, else
   on the stack as long as the pattern needs */
#define SP_RE_CAPS(name, nc) \
  int name##_fix[SP_RE_INLINE_CAPS]; \
  int *name = (nc) <= SP_RE_INLINE_CAPS ? name##_fix : (int *)__builtin_alloca(sizeof(int) * (size_t)(nc))

/* `caps` holds ncap*2 positions and lives in the SAME block as the struct, so
   a MatchData costs what its match needs rather than what the widest one
   would: it was a fixed caps[64], which is 256 bytes whether the pattern has
   thirty groups or none, and every MatchData paid it. A 1-group match is 40
   bytes now against 280. Nothing takes sizeof() of this outside sp_md_alloc(),
   which is what a flexible array member costs. */
typedef struct { const char *source; int ncap; const mrb_regexp_pattern *pat; int caps[]; } sp_MatchData;

/* ---- match-register state (read by the generated TU and marked by its GC root
   hook). Per-thread in Ruby, so SP_TLS in the threaded build: each worker keeps
   the registers of the green thread it runs. The generated TU is compiled with
   the matching -DSP_THREADS so the storage class agrees. Plain globals
   otherwise. (The GC hook marking only the current worker's registers is
   generalized to all workers when N>1 lands.) ---- */
extern SP_TLS const char *sp_re_captures[10];
void sp_re_mark_late_groups(void);      /* marks the strings built for groups 10 and up */
const char *sp_re_capture(sp_int n);   /* group n >= 1 of the last match, or NULL */
/* The last match's positions: of its first SP_RE_INLINE_CAPS here, and of one
   with more groups than these hold, all of them in sp_re_positions() */
extern SP_TLS int sp_re_caps[SP_RE_INLINE_CAPS];
const int *sp_re_positions(void);
extern SP_TLS const char *sp_re_last_str;
extern SP_TLS const mrb_regexp_pattern *sp_re_last_pat;
extern SP_TLS const char *sp_re_match_str;
extern SP_TLS const char *sp_re_match_pre;
extern SP_TLS const char *sp_re_match_post;
/* Whether the last sub / gsub (regex or string pattern) found a match: the
   bang forms answer nil when NO SUBSTITUTION was made, which is not the same
   as the text being unchanged (`"cats".sub!(/s$/, "s")` matches and answers
   the string). The emitter clears it before the call and reads it after. */
extern SP_TLS int sp_re_sub_matched;
const char *sp_re_pre_match(void);   /* $` , built on demand */
const char *sp_re_post_match(void);  /* $' , built on demand */
extern const char *sp_re_startup_err;

/* Stop-the-world support: push this worker's live match-register strings as GC
   roots (for the collector to mark while the worker is parked). See sp_re.c. */
void sp_re_push_match_roots(void);

/* ---- wrappers (lib/sp_re.c) ---- */
const char *sp_re_last_paren_match(void);
/* The group a match index `n` names after the last match: a negative n
   counts back from the last group (`s[re, -1]`), and one past the first
   group (-ncap or less) names none, so it answers -1 (nil), as CRuby's
   rb_reg_nth_match. A non-negative n is itself. */
sp_int sp_re_group_nth(sp_int n);
void sp_re_set_captures(const char *str, int *caps, int ncaps);
extern int sp_re_track_last;   /* gsub / sub / scan record `$~` (sp_re.c) */
void sp_re_clear_last_match(void);
void sp_re_assign_last_match(sp_RbVal v);   /* `$~ = v` */
/* ArgumentError for a UTF-8 subject that is not valid UTF-8, and
   Encoding::CompatibilityError for one pat's encoding does not fit, as CRuby's search */
void sp_re_check_subject(const void *pat, const char *str);
extern int sp_re_any_encoding;   /* a source is in another encoding than UTF-8: no CompatibilityError */
void sp_re_set_last_match(const mrb_regexp_pattern *pat, const char *str, const int *caps, int n);
void sp_re_set_lit_match(const char *str, sp_int beg, sp_int end);
sp_int sp_re_match(mrb_regexp_pattern *pat, const char *str);
sp_int sp_re_match_at(mrb_regexp_pattern *pat, const char *str, sp_int pos);
sp_bool sp_re_start_with(mrb_regexp_pattern *pat, const char *str);
sp_int sp_re_match_next(mrb_regexp_pattern *pat, const char *str, sp_int pos);
sp_int sp_re_match_next_kept(mrb_regexp_pattern *pat, const char *str, const char *kept, sp_int pos);
sp_int sp_re_rindex(mrb_regexp_pattern *pat, const char *str);
sp_StrArray *sp_re_rpartition(mrb_regexp_pattern *pat, const char *str);
sp_bool sp_re_match_p(mrb_regexp_pattern *pat, const char *str);
sp_bool sp_re_match_p_at(mrb_regexp_pattern *pat, const char *str, sp_int pos);
sp_bool sp_re_case_eq(mrb_regexp_pattern *pat, sp_RbVal v);
sp_bool sp_re_case_eq_cstr(mrb_regexp_pattern *pat, const char *s);   /* a pattern NULL for nil: NilClass#=== */
sp_bool sp_re_nomatch(mrb_regexp_pattern *pat, const char *s);        /* `re !~ s`: a NULL pattern is nil's, true */
/* poly-operand match forms: either side may carry the pattern (#3961) */
mrb_regexp_pattern *sp_poly_as_pattern(sp_RbVal v);
sp_bool sp_poly_match_p(sp_RbVal a, sp_RbVal b);
sp_bool sp_poly_match_p_at(sp_RbVal a, sp_RbVal b, sp_int pos);
sp_MatchData *sp_poly_match_data(sp_RbVal a, sp_RbVal b);
sp_MatchData *sp_poly_match_data_at(sp_RbVal a, sp_RbVal b, sp_int pos);
sp_oint sp_poly_match_index(sp_RbVal a, sp_RbVal b);   /* =~: the position, nil on a miss */
const char *sp_re_operand(sp_RbVal v, int strict);   /* a boxed matcher operand (reg_operand) */
void sp_re_expand_rep(const mrb_regexp_pattern *pat, char **out_io, size_t *olen_io, size_t *cap_io, const char *rep, size_t rlen, const char *src, int *caps, int ncaps);
const char *sp_re_gsub(mrb_regexp_pattern *pat, const char *str, const char *rep);
const char *sp_re_sub(mrb_regexp_pattern *pat, const char *str, const char *rep);
sp_StrArray *sp_re_scan(mrb_regexp_pattern *pat, const char *str);
/* String#scan with a block, one match a turn over the String as it is then
   (rb_str_scan): sp_re_scan_next answers the next match, a String of its
   own, or NULL past the last; a turn that changed the String's length
   raises CRuby's RuntimeError ("string modified") before the next search,
   and one that changed bytes in place is searched on. */
/* (found: a scan that matches nothing leaves `$~` nil, one that matched
   leaves its last match) */
typedef struct {
  struct sp_String_s *h;
  const char *data;
  int64_t len, pos;
  int started, found;
  int64_t last_pos;    /* where the search of the last match began, */
  uint64_t last_gen;   /* and that match's generation in the registers */
  uint64_t hv, kept_gen;
  int kept_bin;
  const char *snap;    /* the copy of the String `$~` holds, for the next match over the same bytes: rooted by the scan */
} sp_re_scan_it;
static inline void sp_re_scan_begin(sp_re_scan_it *it, struct sp_String_s *h) {
  it->h = h; it->data = NULL; it->len = 0; it->pos = 0; it->started = 0; it->found = 0;
  it->last_pos = 0; it->last_gen = 0;
  it->hv = 0; it->kept_gen = 0; it->kept_bin = 0; it->snap = NULL;
}
const char *sp_re_scan_next(mrb_regexp_pattern *pat, sp_re_scan_it *it);
const char *sp_re_scan_next_lit(sp_String *pat, sp_re_scan_it *it);
sp_PolyArray *sp_re_scan_next_row(mrb_regexp_pattern *pat, sp_re_scan_it *it);
int sp_re_scan_next_box(mrb_regexp_pattern *pat, sp_re_scan_it *it, sp_RbVal *out);
int sp_re_scan_next_boxed(sp_RbVal pat, sp_re_scan_it *it, sp_RbVal *out);
/* gsub and scan with a block leave `$~` at their own last match, whatever
   the block matched. sp_re_keep_match copies the match in the registers, if
   any, and sp_re_put_back_match writes it back unless it is the one still
   there. The caller roots str. (sp_re_scan_next searches again instead, as
   CRuby does: the block may have changed its subject.) */
typedef struct {
  const char *str;
  const mrb_regexp_pattern *pat;
  uint64_t gen;
  int lit, ncap;
  int caps[SP_RE_INLINE_CAPS];
  sp_MatchData *big;   /* the positions, when caps cannot hold them */
} sp_re_kept_match;
void sp_re_keep_match(sp_re_kept_match *k);
void sp_re_put_back_match(const sp_re_kept_match *k);
sp_StrArray *sp_re_split(mrb_regexp_pattern *pat, const char *str);
sp_StrArray *sp_re_split_limit(mrb_regexp_pattern *pat, const char *str, sp_int limit);
sp_StrArray *sp_re_split_untracked(mrb_regexp_pattern *pat, const char *str, sp_int limit);   /* ... and `$~` as it was */
/* split(regexp) with a block that reads or sets `$~`: each field is yielded
   with the match its search left, nil past the last. marks takes, for each
   field, where that search began (-1 for one that matched nothing, -2 for
   none), then the last search's and the one now in the registers.
   sp_re_split_turn sets them for field i, sp_re_split_end past the last. */
sp_StrArray *sp_re_split_marked(mrb_regexp_pattern *pat, const char *str, sp_int limit, sp_IntArray *marks);
void sp_re_split_turn(mrb_regexp_pattern *pat, const char *str, sp_IntArray *marks, sp_int i);
int sp_re_split_end(mrb_regexp_pattern *pat, const char *str, sp_IntArray *marks);   /* 0 */
sp_oint sp_re_rindex_opt(mrb_regexp_pattern *pat, const char *str);
sp_RbVal sp_re_rindex_poly(mrb_regexp_pattern *pat, const char *str);
sp_RbVal sp_re_index_poly(mrb_regexp_pattern *pat, const char *str);
const char *sp_str_splice_re(mrb_regexp_pattern *pat, const char *s, const char *val);
const char *sp_str_slice_re(mrb_regexp_pattern *pat, const char *s, const char **rest_out);
void sp_re_nth_span(mrb_regexp_pattern *pat, const char *s, sp_int nth, sp_int *b, sp_int *e);   /* s[/re/, nth] = val's span */
const char *sp_re_alt_join(const char *a, const char *b);  /* `a|b`, NUL-safe */
const char *sp_re_source(void *pat);
uint32_t sp_re_source_len(void *pat);   /* its byte length (may hold a NUL) */
sp_int sp_re_source_hash(void *pat);    /* the hash of its bytes, as a String's (lib/sp_re.c) */
sp_bool sp_re_src_linear_time(const char *src);   /* Regexp.linear_time? on a source string */
const char *sp_re_to_s_source(void *pat, uint32_t *lenp, uint32_t *flagsp);   /* what #to_s writes, a leading (?i) read into the flags */
const char *sp_re_inspect_str(void *pat);
const char *sp_re_to_s_str(void *pat);
sp_int sp_re_options(void *pat);
sp_bool sp_re_fixed_encoding_p(void *pat);
int sp_re_encoding_kind(void *pat);
uint32_t sp_re_union_flag(void *pat);   /* the flags a BINARY operand gives Regexp.union */
uint32_t sp_re_union_str_flag(const char *s);   /* ...and a BINARY String operand with a high byte */
const char *sp_re_union_part(void *pat, uint32_t *flags);
const char *sp_re_union_part_str(const char *s, uint32_t *flags);
sp_int sp_re_hash(void *pat);
sp_bool sp_re_eq(void *a, void *b);
sp_bool sp_re_casefold_p(void *pat);
uint32_t sp_re_raw_flags(void *pat);
uint32_t sp_re_opts_to_flags(sp_int o);
const char *sp_MatchData_inspect(sp_MatchData *m);
const char *re_group_name(const mrb_regexp_pattern *pat, int group);
/* String#index / #rindex / #byteindex / #byterindex with a Regexp: the
   position, nil on a miss */
sp_oint sp_re_index_from_opt(mrb_regexp_pattern *pat, const char *str, sp_int start);
sp_oint sp_re_byteindex_opt(mrb_regexp_pattern *pat, const char *str, sp_int start);
sp_oint sp_re_byterindex_opt(mrb_regexp_pattern *pat, const char *str, sp_int start);
sp_oint sp_re_rindex_from_opt(mrb_regexp_pattern *pat, const char *str, sp_int start);
sp_RbVal sp_re_match_poly(mrb_regexp_pattern *pat, const char *str);
const char *sp_re_named_capture(const mrb_regexp_pattern *pat, const char *name);
const char *sp_re_escape(const char *src);
mrb_regexp_pattern *sp_re_union_array(sp_PolyArray *a);
sp_PolyArray *sp_re_scan_poly(mrb_regexp_pattern *pat, const char *str);
sp_PolyArray *sp_re_match_data(mrb_regexp_pattern *pat, const char *str);
void sp_MatchData_scan(void *p);
sp_MatchData *sp_re_matchdata(mrb_regexp_pattern *pat, const char *str);
sp_MatchData *sp_re_last_matchdata(void);   /* $~ from the TLS match registers */
/* Saved match registers of one method frame: `$~` is frame-local in Ruby, so a
   method that performs a match restores its caller's on the way out (#3629).
   The emitter declares one with a cleanup attribute, so every ordinary exit
   path -- including an early `return` -- puts the caller's registers back. */
typedef struct sp_re_frame {
  const char *captures[10];
  int caps[SP_RE_INLINE_CAPS];
  int *caps_big;   /* malloc'd, when caps cannot hold the positions */
  const char *last_str, *match_str, *match_pre, *match_post;
  int last_ncap;
  const mrb_regexp_pattern *last_pat;
  int last_lit;
  uint64_t last_gen;
  int pp_span[2];
  int nroots;   /* sp_gc_nroots before sp_re_frame_push rooted the saved strings */
  /* sp_exc_top and sp_catch_top at the push: a frame pushed inside the
     region of the rescue handler at index h has exc_depth > h, one pushed
     before that handler was armed has exc_depth <= h, and likewise for a
     catch (sp_re_frames_unwind). The frames and the handlers of a fiber
     nest, so the depths order them whatever the GC roots do. */
  int exc_depth, catch_depth;
  struct sp_re_frame *prev;   /* the frame live before this one (sp_re_frame_top) */
  uint64_t serial;   /* this frame's identity, never reused (sp_re_home) */
  /* A proc's frame (sp_re_lex_enter): kind 1 runs the proc in the
     registers of the frame it was made in, `home`, which `lex` -- the frame
     pushed on top of home -- holds saved; kind 2 needed no switch and is
     not on the chain. A method's frame is kind 0. */
  int kind;
  uint64_t home;
  struct sp_re_frame *lex;
  /* The registers a frame leaves when it returns, for a proc made in it
     that runs after (sp_re_home): a method's frame allocates its box when
     the first such proc is made, and its pop saves the registers into it;
     a proc's frame (kind 1, or 3 for a home that has returned) holds its
     home's box. */
  struct sp_re_home_box *box;
} sp_re_frame;
typedef struct sp_re_home_box sp_re_home_box;
void sp_re_frame_push(sp_re_frame *f);
/* A method's own frame: saves the caller's registers as sp_re_frame_push
   does, then clears them, so the method starts with no match ($~ nil). */
void sp_re_frame_push_fresh(sp_re_frame *f);
void sp_re_frame_pop(sp_re_frame *f);
/* `$~` in a block is its defining frame's: a proc called from a method
   that has a frame of its own reads and writes the registers of the frame
   it was made in, not the caller's. A proc whose body touches them records
   sp_re_home() when it is made and enters with sp_re_lex_enter, which
   switches to that frame's registers (popping with sp_re_frame_pop writes
   the proc's changes back to it). The home is a box on the heap (NULL for
   the top level), which keeps the frame's registers once it has returned:
   a proc called after runs in those, as CRuby's keeps its home's svar. */
sp_re_home_box *sp_re_home(void);
sp_re_home_box *sp_re_home_detached(void);
void sp_re_lex_enter(sp_re_frame *f, sp_re_home_box *home);
/* A block a method that has a frame of its own runs where it yields (the
   method spliced at its call): the block is its caller's, so it runs in the
   registers the method's frame `m` holds saved, and its pop writes the
   block's changes back there. */
void sp_re_yield_enter(sp_re_frame *f, sp_re_frame *m);
/* A raise or a throw longjmps past the cleanups that pop the frames of the
   methods it leaves, so it pops them first: every frame pushed inside the
   handler it lands in, the rescue handler at index `idx`, or the catch at
   `idx` when `to_catch` (lib/sp_exc.c calls it through sp_re_unwind_hook). */
void sp_re_frames_unwind(int to_catch, int idx);
/* A break or a proc's return pops them down to the frame live where its
   landing was armed (sp_re_unwind_to_hook). */
void sp_re_frames_unwind_to(void *top);
#ifndef SP_TLS_GROUP
extern SP_TLS void (*sp_re_unwind_to_hook)(void *top);
#endif
/* (both defined in lib/sp_exc.c, and declared with it in lib/sp_exc_ctx.h) */
#ifndef SP_TLS_GROUP
extern SP_TLS void *sp_re_frame_top;
extern SP_TLS void (*sp_re_unwind_hook)(int to_catch, int idx);
extern SP_TLS volatile int sp_exc_top;
extern SP_TLS volatile int sp_catch_top;
#endif
/* The match registers of one green thread across a switch: `$~` is
   thread-local in Ruby, and the registers are per worker, so the thread that
   leaves a worker saves its own and puts them back when it runs again
   (lib/sp_sched.c). held is 0 for a thread with no match, which saves
   nothing. */
typedef struct {
  sp_re_frame f;
  int held;
  int sub_matched;
} sp_re_switch;
void sp_re_switch_out(sp_re_switch *s);
void sp_re_switch_in(sp_re_switch *s);
/* a Fiber's own registers while another fiber runs (sp_re.c) */
void *sp_re_slot_new(void);
void sp_re_slot_free(void *p);
int sp_re_slot_needed(void);
void sp_re_slot_save(void *p);
void sp_re_slot_load(const void *p);
void sp_re_slot_mark(const void *p);
void sp_re_thread_begin(void);   /* a new thread starts with no match */
sp_MatchData *sp_re_matchdata_at(mrb_regexp_pattern *pat, const char *str, sp_int cpos);
const char *sp_MatchData_aref(sp_MatchData *m, sp_int i);
sp_RbVal sp_MatchData_aref_box(sp_MatchData *m, sp_int i);
const char *sp_MatchData_aref_name(sp_MatchData *m, const char *name);
sp_StrArray *sp_MatchData_names(sp_MatchData *m);
const char *sp_MatchData_string(sp_MatchData *m);
sp_StrArray *sp_Regexp_names(const mrb_regexp_pattern *pat);
/* named-group metadata (lib/regexp/re_compile.c), for the generated TU's
   inline Regexp#named_captures construction */
int re_num_named(const mrb_regexp_pattern *pat);
const char *re_named_name(const mrb_regexp_pattern *pat, int i, int *group_out);
sp_int sp_MatchData_length(sp_MatchData *m);
sp_bool sp_MatchData_eq(sp_MatchData *a, sp_MatchData *b);
sp_int sp_MatchData_hash(sp_MatchData *m);
sp_PolyArray *sp_MatchData_aref_len(sp_MatchData *m, sp_int start, sp_int len);
sp_PolyArray *sp_MatchData_aref_range(sp_MatchData *m, sp_int beg, sp_int end, int excl);
sp_oint sp_md_char_off(sp_MatchData *m, int byteoff);   /* nil for an unmatched group (byteoff < 0) */
/* MatchData#begin / #end / #bytebegin / #byteend: nil for a group that did not take part */
sp_oint sp_MatchData_begin(sp_MatchData *m, sp_int i);
sp_oint sp_MatchData_end(sp_MatchData *m, sp_int i);
sp_IntArray *sp_MatchData_offset(sp_MatchData *m, sp_int i);
sp_oint sp_MatchData_bytebegin(sp_MatchData *m, sp_int i);
sp_oint sp_MatchData_byteend(sp_MatchData *m, sp_int i);
sp_IntArray *sp_MatchData_byteoffset(sp_MatchData *m, sp_int i);
const char *sp_MatchData_match(sp_MatchData *m, sp_int i);
sp_oint sp_MatchData_begin_name(sp_MatchData *m, const char *name);
sp_oint sp_MatchData_end_name(sp_MatchData *m, const char *name);
sp_IntArray *sp_MatchData_offset_name(sp_MatchData *m, const char *name);
sp_oint sp_MatchData_bytebegin_name(sp_MatchData *m, const char *name);
sp_oint sp_MatchData_byteend_name(sp_MatchData *m, const char *name);
sp_IntArray *sp_MatchData_byteoffset_name(sp_MatchData *m, const char *name);
const char *sp_MatchData_to_s(sp_MatchData *m);
sp_PolyArray *sp_MatchData_captures(sp_MatchData *m);
sp_PolyArray *sp_MatchData_to_a(sp_MatchData *m);
const char *sp_MatchData_pre_match(sp_MatchData *m);
const char *sp_MatchData_post_match(sp_MatchData *m);
void sp_re_default_error_handler(const char *msg);

/* ---- sp_str_re_match_p_at relocated from spinel_rt.h (0 optcarrot uses).
   Lives here (not sp_str.h) because spinel_rt.h includes sp_re.h before
   sp_str.h -- placing it in sp_str.h would see mrb_regexp_pattern
   undeclared on that first (nested) pass. ---- */
sp_bool sp_str_re_match_p_at(mrb_regexp_pattern *pat, const char *str, sp_int cpos);

#endif /* SP_RE_H */
