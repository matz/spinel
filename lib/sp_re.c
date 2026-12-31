/* sp_re.c -- regexp wrappers + MatchData (see sp_re.h).
 *
 * Moved out of spinel_rt.h so this layer compiles once into
 * libspinel_rt.a. It calls the regexp engine (re_*) and the shared string
 * heap / arrays; sp_sprintf / sp_raise_cls resolve at the final link. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "sp_re.h"
#include "sp_string.h"   /* sp_String builder */
#include "sp_inspect.h"  /* sp_inspect_container (poly element render) */
#include "sp_gc.h"       /* sp_sym_name_fn (Symbol operand of === ) */

#ifndef SPL
#define SPL(s) (&("\xff" s)[1])
#endif
const char *sp_sprintf(const char *fmt, ...);  /* defined in the generated TU */

/* match-register state (declared extern in sp_re.h). */
SP_TLS const char *sp_re_captures[10] = {0};   /* per-worker (SP_TLS); see sp_re.h */
/* the strings of groups 10 and up, each built when it is first read
   (sp_re_capture): most patterns have none */
static SP_TLS const char **sp_re_captures_hi = NULL;
static SP_TLS int sp_re_hi_cap = 0;
static SP_TLS int sp_re_hi_set = 0;   /* whether one of them is built */
SP_TLS int sp_re_caps[SP_RE_INLINE_CAPS];
/* the positions of a match that sp_re_caps cannot hold */
static SP_TLS int *sp_re_caps_big = NULL;
static SP_TLS int sp_re_caps_big_cap = 0;
static __attribute__((noinline)) int *sp_re_caps_grow(int n) {
  if (n > sp_re_caps_big_cap) {
    int *p = (int *)realloc(sp_re_caps_big, sizeof(int) * (size_t)n);
    if (!p) sp_oom_die();
    sp_re_caps_big = p;
    sp_re_caps_big_cap = n;
  }
  return sp_re_caps_big;
}
/* The registers a search or a copy of n positions writes; sp_re_set_captures
   then makes sp_re_caps agree with them */
static inline int *sp_re_caps_room(int n) {
  return n <= SP_RE_INLINE_CAPS ? sp_re_caps : sp_re_caps_grow(n);
}
#define SP_RE_BODY inline __attribute__((always_inline))
SP_TLS int sp_re_sub_matched = 0;
SP_TLS const char *sp_re_last_str = NULL;
SP_TLS const char *sp_re_match_str = NULL;
/* $` and $' are built only when read: a gsub over a large subject matches
   thousands of times, and copying the whole prefix and suffix at every match
   made the scan quadratic. sp_re_pp_span holds the last match's span in
   sp_re_last_str so the accessors below can build them on demand. */
SP_TLS const char *sp_re_match_pre = NULL;
SP_TLS const char *sp_re_match_post = NULL;
static SP_TLS int sp_re_pp_span[2] = {-1, -1};
const char *sp_re_startup_err = NULL;

/* Stop-the-world support: push this worker's live match-register strings onto its
   GC root stack so a collector marks them while the worker is parked at a
   safepoint (the registers are per-worker TLS, so the collector's own globals
   hook does not reach another worker's copy). Each register goes in as a
   string slot (tag 2), so the collector marks it as that hook marks its own
   (sp_mark_string): a heap string, and also the payload of a frozen String,
   which keeps its handle alive. The
   caller snapshots the root stack right after and then restores its depth, so
   these entries live only inside the published snapshot. */
void sp_re_push_match_roots(void) {
#define SP_RE_PUSH_LIVE(addr) do { const char *_s = *(addr); \
    if (_s) _sp_gc_root_push((void **)((uintptr_t)(addr) | (uintptr_t)2)); } while (0)
  SP_RE_PUSH_LIVE(&sp_re_last_str);
  for (int i = 0; i < 10; i++) SP_RE_PUSH_LIVE(&sp_re_captures[i]);
  if (sp_re_hi_set) for (int i = 0; i < sp_re_hi_cap; i++) SP_RE_PUSH_LIVE(&sp_re_captures_hi[i]);
  SP_RE_PUSH_LIVE(&sp_re_match_str);
  SP_RE_PUSH_LIVE(&sp_re_match_pre);
  SP_RE_PUSH_LIVE(&sp_re_match_post);
#undef SP_RE_PUSH_LIVE
}

static void sp_re_drop_hi(void) {
  if (!sp_re_hi_set) return;
  sp_re_hi_set = 0;
  for (int i = 0; i < sp_re_hi_cap; i++) sp_re_captures_hi[i] = NULL;
}
void sp_re_mark_late_groups(void) {
  for (int i = 0; i < sp_re_hi_cap; i++) sp_mark_string(sp_re_captures_hi[i]);
}
void sp_MatchData_scan(void *p);   /* defined below */
static sp_MatchData *sp_md_alloc(int pairs);   /* defined below */
SP_TLS int sp_re_last_ncap = 0;
sp_int sp_re_group_nth(sp_int n) {
  if (n >= 0) return n;
  n += sp_re_last_ncap;
  return n > 0 ? n : -1;
}
SP_TLS const mrb_regexp_pattern *sp_re_last_pat = NULL;
/* Set when the last match was a String pattern's (gsub / sub / scan with a
   String). CRuby's `$~.regexp` for one is the String escaped into a Regexp,
   which the String scan itself never needs, so it is built only when `$~` is
   read (sp_re_lit_pattern). The matched text is the pattern's own bytes, so
   sp_re_match_str is what it is built from. */
SP_TLS int sp_re_last_lit = 0;
/* Monotonic generation of the current match-register snapshot in
   sp_re_last_str (0 when cleared). Saved/restored alongside sp_re_last_str in
   sp_re_frame and sp_re_switch so sp_re_scan_next can verify in O(1) that
   sp_re_last_str is still the exact live, GC-rooted snapshot it created. */
static SP_TLS uint64_t sp_re_last_gen = 0;
static uint64_t sp_re_gen_seq = 0;
static inline uint64_t sp_re_next_gen(void) {
#ifdef SP_THREADS
  return __atomic_add_fetch(&sp_re_gen_seq, 1, __ATOMIC_RELAXED);
#else
  return ++sp_re_gen_seq;
#endif
}
/* The Regexp a String-pattern match answers for `$~.regexp`. The last one
   built is kept, so reading `$~` after every turn of a loop that does the same
   `gsub("x", ...)` compiles once. A pattern it replaces is not freed: a
   MatchData or a saved frame may still hold it. */
static const mrb_regexp_pattern *sp_re_lit_pattern(const char *lit) {
  static SP_TLS char *src = NULL;
  static SP_TLS size_t srclen = 0;
  static SP_TLS mrb_regexp_pattern *pat = NULL;
  size_t n = sp_str_byte_len(lit);
  if (pat && n == srclen && memcmp(src, lit, n) == 0) return pat;
  const char *esc = sp_re_escape(lit);
  mrb_regexp_pattern *p = re_compile(esc, (int64_t)sp_str_byte_len(esc), 0);
  if (!p) return NULL;
  char *copy = (char *)malloc(n + 1);
  if (!copy) sp_oom_die();
  memcpy(copy, lit, n); copy[n] = 0;
  free(src);
  src = copy; srclen = n; pat = p;
  return p;
}
/* No last match: $~ is nil (the last match failed, or none ran) */
int sp_re_no_last_match(void) {
  return !sp_re_last_str || sp_re_last_ncap <= 0 || sp_re_caps[0] < 0;
}
/* sp_re_ncaps for a package, which has no sight of the head of a Regexp */
int sp_re_positions_size(const mrb_regexp_pattern *pat) { return sp_re_ncaps(pat); }
const int *sp_re_positions(void) {
  return sp_re_last_ncap * 2 > SP_RE_INLINE_CAPS ? sp_re_caps_big : sp_re_caps;
}
/* $~ as a first-class MatchData: build it lazily from the TLS match
   registers (NULL when the last match failed / none ran). */
sp_MatchData *sp_re_last_matchdata(void) {
  if (!sp_re_last_str || sp_re_last_ncap <= 0 || sp_re_caps[0] < 0) return NULL;
  if (sp_re_last_lit && sp_re_match_str) {
    sp_re_last_pat = sp_re_lit_pattern(sp_re_match_str);
    sp_re_last_lit = 0;
  }
  int n = sp_re_last_ncap * 2;
  /* A register-only match keeps the bytes until $~ is observed. Share
     one frozen subject across repeated materializations of that match. */
  sp_re_last_str = sp_str_frozen_snapshot(sp_re_last_str);
  sp_MatchData *md = sp_md_alloc(n / 2);
  md->source = sp_re_last_str;
  memcpy(md->caps, sp_re_positions(), sizeof(int) * (size_t)n);
  md->ncap = sp_re_last_ncap;
  md->pat = sp_re_last_pat;
  return md;
}
/* A green thread leaves its worker and comes back (sp_re.h). The saved
   strings are rooted as a frame's are: the root stack is the thread's own
   and stays with it while another thread runs on the worker. */
static inline void sp_re_switch_keep(const char **slot, const char *val) {
  *slot = val;
  if (val) _sp_gc_root_push((void **)((uintptr_t)slot | (uintptr_t)2));
}
/* Whether the registers hold a match. The subject is set before every other
   string of a match (sp_re_set_captures), and every clear takes all of them
   together, so with no subject there is no string to keep. */
static int sp_re_switch_held(void) { return sp_re_last_str != NULL; }
/* CRuby's $~ (and the $1..$9 / $` / $' derived from it) is a FRAME-local, so
   a match inside a method leaves the caller's registers alone once the method
   returns. The registers here are per-worker globals, so a method that matches
   saves them on entry and puts them back on the way out; the emitter gives
   such a method one of these frames (#3629). */
/* Process-wide, not per worker: a proc made on one worker and called on
   another must not take an unrelated frame there for its home. */
static uint64_t sp_re_frame_seq = 0;
/* The positions of the registers, into a frame and back out */
static inline void sp_re_frame_keep_caps(sp_re_frame *f, int n) {
  if (SP_LIKELY(n <= SP_RE_INLINE_CAPS)) {
    const int *from = sp_re_caps;
    for (int i = 0; i < n; i++) f->caps[i] = from[i];
    return;
  }
  int *to = (int *)realloc(f->caps_big, sizeof(int) * (size_t)n);
  if (!to) sp_oom_die();
  f->caps_big = to;
  memcpy(to, sp_re_positions(), sizeof(int) * (size_t)n);
}
static inline void sp_re_frame_put_caps(const sp_re_frame *f, int n) {
  if (n <= 0) return;
  int *to = sp_re_caps_room(n);
  if (SP_LIKELY(n <= SP_RE_INLINE_CAPS)) {
    for (int i = 0; i < n; i++) to[i] = f->caps[i];
    return;
  }
  memcpy(to, f->caps_big, sizeof(int) * (size_t)n);
  memcpy(sp_re_caps, to, sizeof sp_re_caps);
}
/* Copy the registers into a frame:
 every string slot is rooted by the
   frame's push (tag 2, so the collector reads whatever the slot holds when
   it runs), which lets a proc's frame write its changes back into the
   frame it switched from (sp_re_frame_pop). */
static void sp_re_save_into(sp_re_frame *f) {
  if (!sp_re_last_str) {
    f->last_str = NULL;
    for (int i = 0; i < 10; i++) f->captures[i] = NULL;
    f->match_str = f->match_pre = f->match_post = NULL;
    return;
  }
  sp_re_frame_keep_caps(f, sp_re_last_ncap * 2);
  f->last_ncap = sp_re_last_ncap;
  f->last_pat = sp_re_last_pat;
  f->last_lit = sp_re_last_lit;
  f->last_gen = sp_re_last_gen;
  f->pp_span[0] = sp_re_pp_span[0]; f->pp_span[1] = sp_re_pp_span[1];
  int ncap_s = sp_re_last_ncap;
  if (ncap_s < 1) ncap_s = 1;
  else if (ncap_s > 10) ncap_s = 10;
  f->captures[0] = NULL;
  for (int i = 1; i < ncap_s; i++) f->captures[i] = sp_re_captures[i];
  for (int i = ncap_s; i < 10; i++) f->captures[i] = NULL;
  f->last_str = sp_re_last_str;
  f->match_str = sp_re_match_str;
  f->match_pre = sp_re_match_pre;
  f->match_post = sp_re_match_post;
}
/* ...and put a frame's back into the registers */
static void sp_re_load_from(const sp_re_frame *f) {
  if (!f->last_str) {
    if (sp_re_last_str) sp_re_clear_last_match();
    return;
  }
  sp_re_frame_put_caps(f, f->last_ncap * 2);
  for (int i = 0; i < 10; i++) sp_re_captures[i] = f->captures[i];
  sp_re_drop_hi();
  sp_re_last_str = f->last_str;
  sp_re_match_str = f->match_str;
  sp_re_match_pre = f->match_pre;
  sp_re_match_post = f->match_post;
  sp_re_last_ncap = f->last_ncap;
  sp_re_last_pat = f->last_pat;
  sp_re_last_lit = f->last_lit;
  sp_re_last_gen = f->last_gen;
  /* the span $` and $' are built from lazily: the frame's, not the callee's */
  sp_re_pp_span[0] = f->pp_span[0]; sp_re_pp_span[1] = f->pp_span[1];
}
/* CRuby's $~ (and the $1..$9 / $` / $' derived from it) is a FRAME-local, so
   a match inside a method leaves the caller's registers alone once the method
   returns. The registers here are per-worker globals, so a method that matches
   saves them on entry and puts them back on the way out; the emitter gives
   such a method one of these frames (#3629). */
/* Procs can outlive the frame that holds their last match. Allocate
   the saved registers only when a match needs to survive a return. */
struct sp_re_home_box {
  uint64_t serial;   /* the frame's (sp_re_frame.serial) */
  sp_re_frame *f;    /* what the frame left; NULL: no match */
  int returned;      /* its frame has popped */
#ifdef SP_THREADS
  char lock;         /* threads that call its procs at once copy f in turn */
#endif
};
/* Held only over a copy of f and its write barrier, neither of which
   allocates from the collector or switches */
static inline void sp_re_box_lock(sp_re_home_box *h) {
#ifdef SP_THREADS
  while (__atomic_test_and_set(&h->lock, __ATOMIC_ACQUIRE)) ;
#else
  (void)h;
#endif
}
static inline void sp_re_box_unlock(sp_re_home_box *h) {
#ifdef SP_THREADS
  __atomic_clear(&h->lock, __ATOMIC_RELEASE);
#else
  (void)h;
#endif
}
static void sp_re_home_box_free(void *p) {
  sp_re_frame *f = ((sp_re_home_box *)p)->f;
  if (f) { free(f->caps_big); free(f); }
}
static void sp_re_home_box_scan(void *p) {
  const sp_re_frame *f = ((sp_re_home_box *)p)->f;
  if (!f) return;
  for (int i = 0; i < 10; i++) if (f->captures[i]) sp_mark_string(f->captures[i]);
  if (f->last_str) sp_mark_string(f->last_str);
  if (f->match_str) sp_mark_string(f->match_str);
  if (f->match_pre) sp_mark_string(f->match_pre);
  if (f->match_post) sp_mark_string(f->match_post);
}
static void sp_re_box_keep(sp_re_home_box *h) {
  sp_re_box_lock(h);
  sp_gc_wb((void *)h);
  if (sp_re_last_str && !h->f) {
    h->f = (sp_re_frame *)calloc(1, sizeof *h->f);
    if (!h->f) sp_oom_die();
    ((sp_gc_hdr *)h - 1)->size += sizeof *h->f;   /* charge the saved registers to the box */
    sp_gc_bytes_add(sizeof *h->f);
  }
  if (h->f) sp_re_save_into(h->f);
  h->returned = 1;
  sp_re_box_unlock(h);
}
void sp_re_frame_push(sp_re_frame *f) {
  if (!f) return;
  f->nroots = sp_gc_nroots;
  f->exc_depth = sp_exc_top;
  f->catch_depth = sp_catch_top;
  f->prev = (sp_re_frame *)sp_re_frame_top;
#ifdef SP_THREADS
  f->serial = __atomic_add_fetch(&sp_re_frame_seq, 1, __ATOMIC_RELAXED);
#else
  f->serial = ++sp_re_frame_seq;   /* (no libatomic call where there are no threads) */
#endif
  f->kind = 0;
  f->lex = NULL;
  f->box = NULL;
  f->caps_big = NULL;
  sp_re_frame_top = f;
  sp_re_unwind_hook = sp_re_frames_unwind;
  sp_re_unwind_to_hook = sp_re_frames_unwind_to;
  /* The saved strings are the only reference to the caller's matches once the
     callee's own match overwrites the registers, and this struct is on the C
     stack where the collector does not look. Root every string slot on the
     GC root stack (tag 2): a rescue landing resets that stack to its
     try-entry depth, and a fiber switch swaps it, so the entries follow the
     frame. */
  sp_re_save_into(f);
#ifndef SP_GC_NONE
  /* Check room once for the frame. A frame crossing the end of the
     fixed stack still goes through the segmented push. */
  void **pending[15];
  int n = sp_gc_nroots;
  void ***at = n <= SP_GC_STACK_MAX - 15 ? &sp_gc_roots[n] : pending;
  for (int i = 0; i < 10; i++) at[i] = (void **)((uintptr_t)&f->captures[i] | (uintptr_t)2);
  at[10] = (void **)((uintptr_t)&f->last_str | (uintptr_t)2);
  at[11] = (void **)((uintptr_t)&f->match_str | (uintptr_t)2);
  at[12] = (void **)((uintptr_t)&f->match_pre | (uintptr_t)2);
  at[13] = (void **)((uintptr_t)&f->match_post | (uintptr_t)2);
  at[14] = (void **)&f->box;
  if (SP_LIKELY(at != pending)) sp_gc_nroots = n + 15;
  else for (int i = 0; i < 15; i++) _sp_gc_root_push(pending[i]);
#endif
}
void sp_re_frame_push_fresh(sp_re_frame *f) {
  sp_re_frame_push(f);
  if (sp_re_last_str) sp_re_clear_last_match();
}
void sp_re_frame_pop(sp_re_frame *f) {
  if (!f || f->kind == 2) return;
  /* a proc's frame: what the proc left is its home frame's */
  if (f->kind == 1 && f->lex) sp_re_save_into(f->lex);
  /* what a frame leaves (a proc's, for a home that has returned) is its
     box's, for the procs made in it that run after */
  sp_re_home_box *h = f->kind == 0 ? f->box : f->kind == 3 ? f->box : NULL;
  if (h) sp_re_box_keep(h);
  sp_re_frame_top = f->prev;
  sp_re_load_from(f);
  if (f->caps_big) { free(f->caps_big); f->caps_big = NULL; }
  /* drop the slots sp_re_frame_push rooted */
  if (sp_gc_nroots > f->nroots) sp_gc_nroots = f->nroots;
}
/* The frame whose registers are live: a proc's frame stands for its home */
static uint64_t sp_re_eff(const sp_re_frame *f) {
  return !f ? 0 : f->kind != 0 ? f->home : f->serial;
}
static sp_re_home_box *sp_re_box_of(sp_re_frame *x) {
  if (!x) return NULL;
  /* (a proc's frame stands for its home, whose box it holds) */
  if (x->kind == 0 && !x->box) {
    sp_re_home_box *h = (sp_re_home_box *)sp_gc_alloc(sizeof(sp_re_home_box), sp_re_home_box_free, sp_re_home_box_scan);
    h->serial = x->serial;
    x->box = h;
  }
  return x->box;
}
sp_re_home_box *sp_re_home(void) { return sp_re_box_of((sp_re_frame *)sp_re_frame_top); }
/* A home of no frame's: a proc entering it starts with no match, and no frame reads what it leaves */
sp_re_home_box *sp_re_home_detached(void) {
  sp_re_home_box *h = (sp_re_home_box *)sp_gc_alloc(sizeof(sp_re_home_box), sp_re_home_box_free, sp_re_home_box_scan);
#ifdef SP_THREADS
  h->serial = __atomic_add_fetch(&sp_re_frame_seq, 1, __ATOMIC_RELAXED);
#else
  h->serial = ++sp_re_frame_seq;
#endif
  h->returned = 1;
  return h;
}
void sp_re_yield_enter(sp_re_frame *f, sp_re_frame *m) {
  sp_re_frame_push(f);
  f->kind = 1;
  f->home = sp_re_eff(m->prev);
  f->lex = m;
  f->box = sp_re_box_of(m->prev);
  sp_re_load_from(m);
}
void sp_re_lex_enter(sp_re_frame *f, sp_re_home_box *hb) {
  uint64_t home = hb ? hb->serial : 0;
  f->kind = 2;
  sp_re_frame *x = (sp_re_frame *)sp_re_frame_top;
  if (sp_re_eff(x) == home) return;   /* called where it was made */
  /* the frame pushed on top of home holds home's registers, home being live
     or a proc of it running after it returned */
  while (x && sp_re_eff(x->prev) != home) x = x->prev;
  if (!x) {
    /* a home that has returned: the proc runs in the registers it left;
       none when home is another fiber's, and the proc runs in the caller's */
    if (!hb) return;
    sp_re_box_lock(hb);
    int returned = hb->returned;
    sp_re_box_unlock(hb);
    if (!returned) return;
    sp_re_frame_push(f);
    f->kind = 3;
    f->home = home;
    f->box = hb;
    sp_re_box_lock(hb);
    if (hb->f) sp_re_load_from(hb->f);
    else if (sp_re_last_str) sp_re_clear_last_match();
    sp_re_box_unlock(hb);
    return;
  }
  sp_re_frame_push(f);
  f->kind = 1;
  f->home = home;
  f->lex = x;
  f->box = hb;
  sp_re_load_from(x);
}
void sp_re_frames_unwind(int to_catch, int idx) {
  sp_re_frame *f;
  while ((f = (sp_re_frame *)sp_re_frame_top) &&
         (to_catch ? f->catch_depth : f->exc_depth) > idx)
    sp_re_frame_pop(f);
}
void sp_re_frames_unwind_to(void *top) {
  while (sp_re_frame_top && sp_re_frame_top != top)
    sp_re_frame_pop((sp_re_frame *)sp_re_frame_top);
}
void sp_re_switch_out(sp_re_switch *s) {
  s->sub_matched = sp_re_sub_matched;
  s->held = sp_re_switch_held();
  if (!s->held) return;
  sp_re_frame *f = &s->f;
  f->caps_big = NULL;
  /* as sp_re_frame_push, for the positions the last match has and the
     strings that are set: a switch is more frequent than a method's entry */
  sp_re_frame_keep_caps(f, sp_re_last_ncap * 2);
  f->last_ncap = sp_re_last_ncap;
  f->last_pat = sp_re_last_pat;
  f->last_lit = sp_re_last_lit;
  f->last_gen = sp_re_last_gen;
  f->pp_span[0] = sp_re_pp_span[0]; f->pp_span[1] = sp_re_pp_span[1];
  f->nroots = sp_gc_nroots;
  for (int i = 0; i < 10; i++) sp_re_switch_keep(&f->captures[i], sp_re_captures[i]);
  sp_re_switch_keep(&f->last_str, sp_re_last_str);
  sp_re_switch_keep(&f->match_str, sp_re_match_str);
  sp_re_switch_keep(&f->match_pre, sp_re_match_pre);
  sp_re_switch_keep(&f->match_post, sp_re_match_post);
}
void sp_re_switch_in(sp_re_switch *s) {
  sp_re_sub_matched = s->sub_matched;
  if (!s->held) {
    if (sp_re_switch_held()) sp_re_clear_last_match();
    return;
  }
  const sp_re_frame *f = &s->f;
  sp_re_frame_put_caps(f, f->last_ncap * 2);
  for (int i = 0; i < 10; i++) sp_re_captures[i] = f->captures[i];
  sp_re_drop_hi();
  sp_re_last_str = f->last_str;
  sp_re_match_str = f->match_str;
  sp_re_match_pre = f->match_pre;
  sp_re_match_post = f->match_post;
  sp_re_last_ncap = f->last_ncap;
  sp_re_last_pat = f->last_pat;
  sp_re_last_lit = f->last_lit;
  sp_re_last_gen = f->last_gen;
  sp_re_pp_span[0] = f->pp_span[0]; sp_re_pp_span[1] = f->pp_span[1];
  if (s->f.caps_big) { free(s->f.caps_big); s->f.caps_big = NULL; }
  if (sp_gc_nroots > f->nroots) sp_gc_nroots = f->nroots;
}
/* A Fiber's own `$~` (CRuby keeps one per fiber): the registers it left at
   its last switch away, put back when it runs again (lib/sp_fiber.c). Off
   the root stack, which is the fiber's own and does not follow a switch: the
   collector reaches the strings through the fiber (sp_re_slot_mark). */
typedef struct { sp_re_frame f; int sub_matched; } sp_re_slot;
void *sp_re_slot_new(void) {
  void *p = calloc(1, sizeof(sp_re_slot));
  if (!p) sp_oom_die();
  return p;
}
void sp_re_slot_free(void *p) {
  if (p) free(((sp_re_slot *)p)->f.caps_big);
  free(p);
}
void sp_re_slot_save(void *p) {
  sp_re_slot *s = (sp_re_slot *)p;
  sp_re_save_into(&s->f);
  s->sub_matched = sp_re_sub_matched;
}
/* NULL: a fiber that has not saved any starts with no match */
void sp_re_slot_load(const void *p) {
  const sp_re_slot *s = (const sp_re_slot *)p;
  if (!s) {
    if (sp_re_switch_held()) sp_re_clear_last_match();
    sp_re_sub_matched = 0;
    return;
  }
  sp_re_load_from(&s->f);
  sp_re_sub_matched = s->sub_matched;
}
void sp_re_slot_mark(const void *p) {
  const sp_re_slot *s = (const sp_re_slot *)p;
  if (!s) return;
  for (int i = 0; i < 10; i++) sp_mark_string(s->f.captures[i]);
  sp_mark_string(s->f.last_str);
  sp_mark_string(s->f.match_str);
  sp_mark_string(s->f.match_pre);
  sp_mark_string(s->f.match_post);
}
void sp_re_thread_begin(void) {
  sp_re_clear_last_match();
  sp_re_sub_matched = 0;
}
static __attribute__((noinline)) void sp_re_set_wide_caps(const int *caps, int n) {
  int *to = sp_re_caps_grow(n);
  if (caps != to) memcpy(to, caps, sizeof(int) * (size_t)n);
  memcpy(sp_re_caps, to, sizeof sp_re_caps);
}
void sp_re_set_captures(const char *str, int *caps, int ncaps) {SP_GC_ROOT_STR(str);
  /* $~ keeps the target past the call: a copy of a live payload, which a
     later write (a bang's write-back, a growth's realloc) changes or frees
     (sp_str_keep; a loop of matches over one String keeps it once ahead) */
  str = sp_str_keep(str);
  sp_re_last_str = str;
  sp_re_last_ncap = ncaps;
  sp_re_last_lit = 0;
  sp_re_last_gen = sp_re_next_gen();
  /* `$~` is built from sp_re_caps (sp_re_last_matchdata): a caller that
     matched into its own array (Regexp#match, String#match) has its
     positions copied there, or `$~` read the positions of an older match */
  if (SP_UNLIKELY(ncaps * 2 > SP_RE_INLINE_CAPS)) sp_re_set_wide_caps(caps, ncaps * 2);
  else if (caps != sp_re_caps)
    for (int i = 0; i < ncaps * 2; i++) sp_re_caps[i] = caps[i];
  for (int i = 0; i < 10; i++) sp_re_captures[i] = NULL;
  sp_re_drop_hi();
  for (int i = 1; i < ncaps && i < 10; i++) {
    if (caps[i*2] >= 0 && caps[(i*2)+1] >= 0) {
      int len = caps[(i*2)+1] - caps[i*2];
      char *buf = sp_str_alloc_raw(len+1);
      memcpy(buf, str+caps[i*2], len); buf[len] = 0;
      sp_str_set_len(buf, (size_t)len);
      sp_re_captures[i] = sp_str_retained(sp_str_bin_like(str, buf));
    }
  }
  /* Populate the symbolic back-references from caps[0]/[1] (the whole
     match span). NULL when the match failed; the codegen ternary
     falls back to "". */
  sp_re_match_str = NULL;
  sp_re_match_pre = NULL;
  sp_re_match_post = NULL;
  sp_re_pp_span[0] = sp_re_pp_span[1] = -1;
  if (ncaps >= 1 && caps[0] >= 0 && caps[1] >= 0) {
    int mlen = caps[1] - caps[0];
    char *m = sp_str_alloc_raw(mlen + 1);
    memcpy(m, str + caps[0], mlen); m[mlen] = 0;
    sp_str_set_len(m, (size_t)mlen);
    sp_re_match_str = sp_str_retained(sp_str_bin_like(str, m));
    sp_re_pp_span[0] = caps[0]; sp_re_pp_span[1] = caps[1];
  }
}

const char *sp_poly_class_name(sp_RbVal v);
void sp_raise_cls(const char *cls, const char *msg);
/* `$~ = v`: nil clears the match registers, a MatchData loads them (the
   groups, $&, $` and $' read it as after its own match), another class is
   a TypeError. */
void sp_re_assign_last_match(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL || (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && !v.v.p)) {
    sp_re_clear_last_match();
    return;
  }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA) {
    sp_MatchData *md = (sp_MatchData *)v.v.p;
    const mrb_regexp_pattern *pat = md->pat;
    int ncap = md->ncap;
    int *caps = sp_re_caps_room(ncap * 2);
    memcpy(caps, md->caps, sizeof(int) * (size_t)ncap * 2);
    sp_re_set_captures(md->source, caps, ncap);
    sp_re_last_pat = pat;
    return;
  }
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected MatchData)", sp_poly_class_name(v)));
}

/* No match: `$~`, `$1`.. and the rest read nil (#848). */
void sp_re_clear_last_match(void) {
  for (int i = 0; i < 10; i++) sp_re_captures[i] = NULL;
  sp_re_drop_hi();
  sp_re_last_str = NULL;
  sp_re_last_ncap = 0;
  sp_re_last_pat = NULL;
  sp_re_last_lit = 0;
  sp_re_last_gen = 0;
  sp_re_match_str = NULL;
  sp_re_match_pre = NULL;
  sp_re_match_post = NULL;
  sp_re_pp_span[0] = sp_re_pp_span[1] = -1;
}
/* Whether gsub, sub and scan record their last match for `$~`. The
   generated main sets it when the program reads `$~` or what derives from it
   anywhere (g_reads_match_regs); recording copies the match and its groups
   per call, which a program that never reads them should not pay for, so
   the runtime below checks it at each call site. One value for the program,
   set before anything runs, so a plain global. */
int sp_re_track_last = 0;
/* gsub, sub and scan leave `$~` at their LAST match, or nil when nothing
   matched, as CRuby's do. They scan with a caps array of their own, so they
   hand the last match's `n` positions to the registers once they are done. */
void sp_re_set_last_match(const mrb_regexp_pattern *pat, const char *str, const int *caps, int n) {
  if (n <= 0) { sp_re_clear_last_match(); return; }
  int *to = sp_re_caps_room(n);
  if (to != caps) for (int i = 0; i < n; i++) to[i] = caps[i];
  sp_re_last_pat = pat;
  sp_re_set_captures(str, to, n / 2);
}
/* The same for a String pattern found at bytes [beg, end) of str: a match
   with no groups, whose Regexp is built only if `$~` is read. */
void sp_re_set_lit_match(const char *str, sp_int beg, sp_int end) {
  int *caps = sp_re_caps_room(2);
  caps[0] = (int)beg; caps[1] = (int)end;
  sp_re_last_pat = NULL;
  sp_re_set_captures(str, sp_re_caps, 1);
  sp_re_last_lit = 1;
}

void sp_re_keep_match(sp_re_kept_match *k) {
  k->gen = sp_re_last_gen;
  if (!k->gen) return;
  k->str = sp_re_last_str;
  k->pat = sp_re_last_pat;
  k->lit = sp_re_last_lit;
  k->ncap = sp_re_last_ncap;
  int *to = k->caps;
  if (k->ncap * 2 > SP_RE_INLINE_CAPS) {
    if (!k->big || k->big->ncap < k->ncap) k->big = sp_md_alloc(k->ncap);
    to = k->big->caps;
  }
  memcpy(to, sp_re_positions(), sizeof(int) * 2 * (size_t)k->ncap);
}
void sp_re_put_back_match(const sp_re_kept_match *k) {
  if (!k->gen || k->gen == sp_re_last_gen) return;
  sp_re_set_last_match(k->pat, k->str, k->ncap * 2 > SP_RE_INLINE_CAPS ? k->big->caps : k->caps, k->ncap * 2);
  sp_re_last_lit = k->lit;
}

/* Group n (1 and up) of the last match, NULL where it took no part or the
   pattern has no such group. The match built the first nine; a later one is
   cut from the subject here, as $` is, and kept until the next match. */
const char *sp_re_capture(sp_int n) {
  if (n < 1) return NULL;
  if (n < 10) return sp_re_captures[n];
  if (n >= sp_re_last_ncap || !sp_re_last_str) return NULL;
  if (n - 10 >= sp_re_hi_cap) {
    int cap = sp_re_last_ncap - 10;
    const char **p = (const char **)realloc(sp_re_captures_hi, sizeof(*p) * (size_t)cap);
    if (!p) sp_oom_die();
    memset(p + sp_re_hi_cap, 0, sizeof(*p) * (size_t)(cap - sp_re_hi_cap));
    sp_re_captures_hi = p;
    sp_re_hi_cap = cap;
  }
  if (sp_re_captures_hi[n - 10]) return sp_re_captures_hi[n - 10];
  const int *at = sp_re_positions();
  int beg = at[2 * n], end = at[2 * n + 1];
  if (beg < 0 || end < beg) return NULL;
  int len = end - beg;
  char *buf = sp_str_alloc_raw(len + 1);
  memcpy(buf, sp_re_last_str + beg, len); buf[len] = 0;
  sp_str_set_len(buf, (size_t)len);
  sp_re_hi_set = 1;
  return sp_re_captures_hi[n - 10] = sp_str_retained(sp_str_bin_like(sp_re_last_str, buf));
}
/* $+ -- the last group that took part */
const char *sp_re_last_paren_match(void) {
  for (int i = sp_re_last_ncap - 1; i >= 1; i--) {
    const char *s = sp_re_capture(i);
    if (s) return s;
  }
  return NULL;
}

/* $` -- everything before the last match. */
const char *sp_re_pre_match(void) {
  if (sp_re_match_pre || sp_re_pp_span[0] < 0 || !sp_re_last_str) return sp_re_match_pre;
  int n = sp_re_pp_span[0];
  char *pre = sp_str_alloc_raw(n + 1);
  memcpy(pre, sp_re_last_str, n); pre[n] = 0;
  sp_str_set_len(pre, (size_t)n);
  sp_re_match_pre = sp_str_retained(sp_str_bin_like(sp_re_last_str, pre));
  return pre;
}

/* $\' -- everything after the last match. */
const char *sp_re_post_match(void) {
  if (sp_re_match_post || sp_re_pp_span[1] < 0 || !sp_re_last_str) return sp_re_match_post;
  int n = (int)sp_str_byte_len(sp_re_last_str) - sp_re_pp_span[1];
  if (n < 0) n = 0;
  char *post = sp_str_alloc_raw(n + 1);
  memcpy(post, sp_re_last_str + sp_re_pp_span[1], n); post[n] = 0;
  sp_str_set_len(post, (size_t)n);
  sp_re_match_post = sp_str_retained(sp_str_bin_like(sp_re_last_str, post));
  return post;
}
/* CRuby refuses to search a UTF-8 String whose bytes are not valid UTF-8
   (rb_reg_prepare_enc): ArgumentError, before any match. A binary String has
   no invalid sequence and a 7-bit one is valid. Otherwise the length walk
   answers it and remembers the answer: it counts characters only while the
   bytes are valid UTF-8, and bytes from the first invalid one, so fewer
   characters than bytes is valid text, read from the length cache the next
   time the same String is searched. Each search checks once at its start, not
   per step: the loops that call the engine again from later positions
   (sp_re_match_at/_next) check at 0. */
void sp_re_check_subject(const char *str) { sp_str_check_valid(str); }
/* A search and its registers, inlined twice: with the fixed ones as constants,
   which is the code of a pattern of up to 31 groups, and with sized ones */
static SP_RE_BODY sp_int sp_re_match_in(mrb_regexp_pattern *pat, const char *str, int *regs, int ncaps) {
  int64_t slen = (int64_t)sp_str_byte_len(str);
  int at;
  /* the start of the attempt, which is group 0's but for a \K: `=~`
     answers it; `index` reads group 0 */
  int n = sp_re_exec_attempt_ck(pat, str, slen, 0, regs, ncaps, sp_str_is_binary(str), &at);
  if (n > 0) { sp_re_last_pat = pat; sp_re_set_captures(str, regs, n/2); return at; }
  /* Issue #848: clear backrefs on no-match so a subsequent `$1`
     reads as nil rather than the previous match's group. */
  sp_re_clear_last_match();
  return -1;
}
static __attribute__((noinline)) sp_int sp_re_match_wide(mrb_regexp_pattern *pat, const char *str) {
  int ncaps = sp_re_ncaps(pat);
  return sp_re_match_in(pat, str, sp_re_caps_grow(ncaps), ncaps);
}
sp_int sp_re_match(mrb_regexp_pattern *pat, const char *str) {SP_GC_ROOT_STR(str);
  sp_re_check_subject(str);
  /* nil is no match, and clears $~ as one (CRuby's reg_match_pos) */
  if (!str) { sp_re_clear_last_match(); return -1; }
  if (SP_UNLIKELY(sp_re_ncaps(pat) > SP_RE_INLINE_CAPS)) return sp_re_match_wide(pat, str);
  return sp_re_match_in(pat, str, sp_re_caps, SP_RE_INLINE_CAPS);
}
/* String#start_with?(re): whether the pattern matches at index 0. A match
   that begins later is no answer, and leaves `$~` nil as a miss does: CRuby
   tries the pattern at the start only. Bounding start_limit to 0 avoids
   scanning the rest of the string on mismatch, and passing NULL/0 when
   !sp_re_track_last unlocks pike_vm's match_only fast path. */
sp_bool sp_re_start_with(mrb_regexp_pattern *pat, const char *str) {SP_GC_ROOT_STR(str);
  sp_re_check_subject(str);
  if (!pat) sp_re_nil_pattern_str();
  if (!str) return FALSE;
  int64_t slen = (int64_t)sp_str_byte_len(str);
  int bin = sp_str_is_binary(str);
  if (!sp_re_track_last) {
    return sp_re_exec_range_ck(pat, str, slen, 0, 0, 0, NULL, 0, bin) > 0;
  }
  int nc = sp_re_ncaps(pat);
  int *regs = sp_re_caps_room(nc);
  int n = sp_re_exec_range_ck(pat, str, slen, 0, 0, 0, regs, nc, bin);
  if (n > 0) {
    sp_re_last_pat = pat;
    sp_re_set_captures(str, regs, (n > nc ? nc : n) / 2);
    return TRUE;
  }
  sp_re_clear_last_match();
  return FALSE;
}
/* Like sp_re_match, but search from byte offset `pos` in the FULL string so a
   zero-width anchor (`\b`, a lookbehind) sees the preceding context -- passing
   `str + pos` instead would make every position look like a string start (the
   gsub/sub-with-block scan loop bug, #2910). Returns the match start relative
   to `pos` (so the caller's `str + pos` arithmetic and the `< 0` no-match check
   are unchanged); sp_re_caps stay full-string-relative for capture extraction. */
static SP_RE_BODY sp_int sp_re_match_at_in(mrb_regexp_pattern *pat, const char *str, sp_int pos, int *regs, int ncaps) {
  int64_t slen = (int64_t)sp_str_byte_len(str);
  int n = sp_re_exec_ck(pat, str, slen, pos, regs, ncaps, sp_str_is_binary(str));
  if (n > 0) { sp_re_last_pat = pat; sp_re_set_captures(str, regs, n/2); return sp_re_caps[0] - pos; }
  sp_re_clear_last_match();
  return -1;
}
static __attribute__((noinline)) sp_int sp_re_match_at_wide(mrb_regexp_pattern *pat, const char *str, sp_int pos) {
  int ncaps = sp_re_ncaps(pat);
  return sp_re_match_at_in(pat, str, pos, sp_re_caps_grow(ncaps), ncaps);
}
sp_int sp_re_match_at(mrb_regexp_pattern *pat, const char *str, sp_int pos) {
  if (pos == 0) sp_re_check_subject(str);
  if (!str) return -1;
  if (SP_UNLIKELY(sp_re_ncaps(pat) > SP_RE_INLINE_CAPS)) return sp_re_match_at_wide(pat, str, pos);
  return sp_re_match_at_in(pat, str, pos, sp_re_caps, SP_RE_INLINE_CAPS);
}
/* sp_re_match_at for the turns of gsub / sub with a block: a miss leaves the
   registers at the loop's last match, which is what `$~` reads once the call
   returns. The loop clears them before its first turn, so a subject with no
   match leaves nil. */
static SP_RE_BODY sp_int sp_re_match_next_in(mrb_regexp_pattern *pat, const char *str, sp_int pos,
    int *caps, int nc) {
  if (pos == 0) sp_re_check_subject(str);
  if (!str) return -1;
  int n = sp_re_exec_ck(pat, str, (int64_t)sp_str_byte_len(str), pos, caps, nc, sp_str_is_binary(str));
  if (n <= 0 || caps[0] < 0) return -1;
  sp_re_set_last_match(pat, str, caps, n);
  return sp_re_caps[0] - pos;
}
static __attribute__((noinline)) sp_int sp_re_match_next_wide(mrb_regexp_pattern *pat, const char *str, sp_int pos) {
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  return sp_re_match_next_in(pat, str, pos, caps, nc);
}
sp_int sp_re_match_next(mrb_regexp_pattern *pat, const char *str, sp_int pos) {SP_GC_ROOT_STR(str);
  if (SP_UNLIKELY(sp_re_ncaps(pat) > SP_RE_INLINE_CAPS)) return sp_re_match_next_wide(pat, str, pos);
  int caps[SP_RE_INLINE_CAPS];
  return sp_re_match_next_in(pat, str, pos, caps, SP_RE_INLINE_CAPS);
}
/* sp_re_match_next for a subject whose bytes a block may write in place: the search reads str, and the registers
   take kept, a kept copy of str made before the walk, so a match does not copy the subject. */
static SP_RE_BODY sp_int sp_re_match_next_kept_in(mrb_regexp_pattern *pat, const char *str, const char *kept, sp_int pos,
    int *caps, int nc) {
  if (pos == 0) sp_re_check_subject(str);
  if (!str) return -1;
  int n = sp_re_exec_ck(pat, str, (int64_t)sp_str_byte_len(str), pos, caps, nc, sp_str_is_binary(str));
  if (n <= 0 || caps[0] < 0) return -1;
  sp_re_set_last_match(pat, kept, caps, n);
  return sp_re_caps[0] - pos;
}
static __attribute__((noinline)) sp_int sp_re_match_next_kept_wide(mrb_regexp_pattern *pat, const char *str, const char *kept, sp_int pos) {
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  return sp_re_match_next_kept_in(pat, str, kept, pos, caps, nc);
}
sp_int sp_re_match_next_kept(mrb_regexp_pattern *pat, const char *str, const char *kept, sp_int pos) {SP_GC_ROOT_STR(str); SP_GC_ROOT_STR(kept);
  if (SP_UNLIKELY(sp_re_ncaps(pat) > SP_RE_INLINE_CAPS)) return sp_re_match_next_kept_wide(pat, str, kept, pos);
  int caps[SP_RE_INLINE_CAPS];
  return sp_re_match_next_kept_in(pat, str, kept, pos, caps, SP_RE_INLINE_CAPS);
}
/* MatchData#inspect: CRuby's #<MatchData "full" 1:"g1" ...> (named groups
   render by name; unmatched groups render nil). */
const char *sp_MatchData_inspect(sp_MatchData *m) {SP_GC_ROOT(m);
  if (!m) return SPL("nil");
  sp_String *b = sp_String_new("#<MatchData "); SP_GC_ROOT(b);
  sp_String_append(b, sp_str_inspect(sp_str_substr(m->source, m->caps[0], m->caps[1] - m->caps[0])));
  for (int g = 1; g < m->ncap; g++) {
    const char *gname = re_group_name(m->pat, g);
    sp_String_append(b, " ");
    if (gname) { sp_String_append(b, gname); }
    else {
      char num[16]; snprintf(num, sizeof num, "%d", g);
      sp_String_append(b, num);
    }
    sp_String_append(b, ":");
    if (m->caps[g * 2] < 0) sp_String_append(b, "nil");
    else sp_String_append(b, sp_str_inspect(sp_str_substr(m->source, m->caps[g * 2], m->caps[g * 2 + 1] - m->caps[g * 2])));
  }
  sp_String_append(b, ">");
  return sp_str_dup(sp_String_cstr(b));
}
/* s[/re/] = val: replace the first match's byte span with val (taken
   literally, no template expansion); no match raises IndexError. */
const char *sp_str_splice_re(mrb_regexp_pattern *pat, const char *s, const char *val) {SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(val);
  sp_re_check_subject(s);
  if (!s) s = SPL("");
  if (!val) val = SPL("");
  int64_t slen = (int64_t)sp_str_byte_len(s);
  int caps[2];
  int n = sp_re_exec_ck(pat, s, slen, 0, caps, 2, sp_str_is_binary(s));
  if (n <= 0) { sp_raise_cls("IndexError", "regexp not matched"); return s; }
  size_t pre = (size_t)caps[0];
  size_t vlen = sp_str_byte_len(val);
  size_t tail = (size_t)(slen - caps[1]);
  if (vlen > SIZE_MAX - pre - tail) sp_oom_die();
  char *res = sp_str_alloc(pre + vlen + tail);
  if (pre) memcpy(res, s, pre);
  if (vlen) memcpy(res + pre, val, vlen);
  if (tail) memcpy(res + pre + vlen, s + caps[1], tail);
  return sp_str_bin_cat_like(s, val, res);
}
/* The byte span of group nth of re's first match in s, for s[/re/, nth] =
   val, checked as CRuby's rb_str_subpat_set checks it: no match raises
   "regexp not matched", an nth past the pattern's groups (a negative one
   counts back from the last) "index N out of regexp", and a group that took
   no part in the match "regexp group N not matched". The span is written
   through b and e before the value is converted, which CRuby does after
   these checks and which can run a match of its own (a #to_str). */
void sp_re_nth_span(mrb_regexp_pattern *pat, const char *s, sp_int nth, sp_int *b, sp_int *e) {SP_GC_ROOT_STR(s);
  /* the match as sp_re_match makes it */
  sp_re_check_subject(s);
  int nc = sp_re_ncaps(pat);
  int *regs = sp_re_caps_room(nc);
  int at, n = s ? sp_re_exec_attempt_ck(pat, s, (int64_t)sp_str_byte_len(s), 0, regs,
                                  nc, sp_str_is_binary(s), &at) : 0;
  if (n <= 0) { sp_re_clear_last_match(); sp_raise_cls("IndexError", "regexp not matched"); }
  sp_re_last_pat = pat;
  sp_re_set_captures(s, regs, n / 2);
  sp_int ng = sp_re_last_ncap, g = nth < 0 ? nth + ng : nth;
  if (g < 0 || g >= ng || (nth < 0 && g == 0))
    sp_raise_cls("IndexError", sp_sprintf("index %lld out of regexp", (long long)nth));
  const int *found = sp_re_positions();
  if (found[2 * g] < 0)
    sp_raise_cls("IndexError", sp_sprintf("regexp group %lld not matched", (long long)g));
  *b = found[2 * g];
  *e = found[2 * g + 1];
}
/* String#slice!(regexp): the removed match (or NULL when unmatched), with
   the receiver's remainder written through rest_out and the match
   registers set (cleared on no-match, like sp_re_match). */
const char *sp_str_slice_re(mrb_regexp_pattern *pat, const char *s, const char **rest_out) {SP_GC_ROOT_STR(s);
  sp_re_check_subject(s);
  if (!s) s = SPL("");  /* header-safe empty: s flows to sp_str_byteslice -> sp_str_byte_len(s[-1]) */
  int64_t slen = (int64_t)sp_str_byte_len(s);
  int local_caps[2];
  int cap_sz = sp_re_track_last ? sp_re_ncaps(pat) : 2;
  int *caps = sp_re_track_last ? sp_re_caps_room(cap_sz) : local_caps;
  int n = sp_re_exec_ck(pat, s, slen, 0, caps, cap_sz, sp_str_is_binary(s));
  if (n <= 0) {
    if (sp_re_track_last) sp_re_clear_last_match();
    if (rest_out) *rest_out = s;
    return NULL;
  }
  int mb = caps[0], me = caps[1];
  if (sp_re_track_last) {
    sp_re_last_pat = pat;
    sp_re_set_captures(s, caps, (n > cap_sz ? cap_sz : n) / 2);
  }
  const char *m = sp_str_byteslice(s, mb, me - mb);
  SP_GC_ROOT_STR(m);
  if (rest_out) {
    size_t pre = (size_t)mb;
    size_t tail = (size_t)(slen - me);
    char *rest = sp_str_alloc(pre + tail);
    if (pre) memcpy(rest, s, pre);
    if (tail) memcpy(rest + pre, s + me, tail);
    *rest_out = sp_str_bin_like(s, rest);
  }
  return m;
}
/* The character index of byte offset `byteoff` in a match's subject: a
   BINARY string's characters are its bytes, whatever they spell in UTF-8
   (sp_str_byte_to_char); counted as UTF-8, "\xc3\xa9" was one character
   and rindex, index(re, start) and MatchData#begin answered early. */
static sp_int sp_re_char_index(const char *s, size_t byteoff) {
  if (sp_str_is_binary(s) || sp_str_is_ascii7(s)) return (sp_int)byteoff;
  return sp_str_count_chars(s, byteoff);
}
/* Find the rightmost match of `pat` in `str[0..bl)` whose attempt starts at or
   before byte offset `start` (with \G anchored at `start`, matching CRuby).
   Probes `start` once first so a match right at `start` (including anchors,
   \G, and zero-width matches at end-of-string) returns in O(1), then uses
   backward galloping + binary search in O(log start) probes while deferring
   engine-limit errors until no valid match exists to the right.
   Returns >0 (number of capture ints written to `caps_out`) on match, 0 on miss. */
static int sp_re_find_last_match(const mrb_regexp_pattern *pat, const char *str,
                                 int64_t bl, int64_t start, int bin,
                                 int *caps_out, int caps_size) {
  SP_RE_CAPS(caps, caps_size); int at;
  int req = caps_size;
  int n = sp_re_exec_attempt_range_ck(pat, str, bl, start, start, start, caps, req, bin, &at);
  if (n < 0) spinel_re_raise_err(n);
  if (n > 0 && caps[0] >= 0 && (int64_t)at == start) {
    int copy = n > req ? req : n;
    memcpy(caps_out, caps, sizeof(int) * (size_t)copy);
    return copy;
  }
  int lastn = 0;
  int64_t hi = start;
  int64_t best_at = -1;
  int64_t search_lo = 0;
  int limit_err = 0;
  int64_t step = 1;
  while (hi > 0) {
    int64_t lo = hi > step ? hi - step : 0;
    n = sp_re_exec_attempt_range_ck(pat, str, bl, lo, hi - 1, start, caps, req, bin, &at);
    if (n > 0 && caps[0] >= 0 && at >= 0 && (int64_t)at < hi) {
      best_at = (int64_t)at;
      lastn = n > req ? req : n;
      memcpy(caps_out, caps, sizeof(int) * (size_t)lastn);
      search_lo = best_at + 1;
      break;
    }
    if (n < 0) {
      /* An earlier position in [lo, hi - 1] hit an engine limit; defer raising
         until we confirm no valid match exists to its right in (lo, hi - 1]. */
      if (lo == hi - 1) spinel_re_raise_err(n);
      search_lo = lo;
      limit_err = n;
      break;
    }
    hi = lo;
    step = step <= (INT64_MAX / 2) ? step * 2 : INT64_MAX;
  }
  if (best_at >= 0 || limit_err < 0) {
    int64_t lo = search_lo;
    while (lo < hi) {
      int64_t mid = lo + (hi - lo) / 2;
      n = sp_re_exec_attempt_range_ck(pat, str, bl, mid, hi - 1, start, caps, req, bin, &at);
      if (n > 0 && caps[0] >= 0 && at >= 0 && (int64_t)at < hi) {
        best_at = (int64_t)at;
        lastn = n > req ? req : n;
        memcpy(caps_out, caps, sizeof(int) * (size_t)lastn);
        limit_err = 0;
        lo = best_at + 1;
      } else if (n < 0) {
        /* If [mid, hi - 1] is a single position, it is the rightmost unresolved
           position and hit the limit -- propagate the error now. Otherwise,
           narrow to [mid, hi - 1] so positions in (mid, hi - 1] are checked
           before propagating. */
        if (mid == hi - 1) spinel_re_raise_err(n);
        limit_err = n;
        lo = mid;
      } else {
        hi = mid;
      }
    }
    if (best_at < 0 && limit_err < 0) spinel_re_raise_err(limit_err);
  }
  return lastn;
}
sp_int sp_re_rindex(mrb_regexp_pattern *pat, const char *str) {SP_GC_ROOT_STR(str);
  if (!pat) sp_re_nil_pattern_str();
  sp_re_check_subject(str);
  if (!str) { if (sp_re_track_last) sp_re_clear_last_match(); return -1; }
  int64_t slen = (int64_t)sp_str_byte_len(str);
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  int n = sp_re_find_last_match(pat, str, slen, slen, sp_str_is_binary(str),
                                caps, sp_re_track_last ? nc : 2);
  if (sp_re_track_last) sp_re_set_last_match(pat, str, caps, n);
  if (n <= 0) return -1;
  /* the result is a character index; caps[] holds byte offsets */
  return sp_re_char_index(str, (size_t)caps[0]);
}
sp_StrArray *sp_re_rpartition(mrb_regexp_pattern *pat, const char *str) {
  sp_re_check_subject(str);
  SP_GC_ROOT_STR(str);
  int64_t slen = (int64_t)sp_str_byte_len(str);
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  int n = sp_re_find_last_match(pat, str, slen, slen, sp_str_is_binary(str),
                                caps, sp_re_track_last ? nc : 2);
  if (sp_re_track_last) sp_re_set_last_match(pat, str, caps, n);
  sp_StrArray *r = sp_StrArray_new();
  SP_GC_ROOT(r);
  if (n <= 0) {
    /* new Strings, as CRuby's: not the receiver, nor one shared "" */
    sp_StrArray_push_e(r, sp_String_new_shared(sp_str_empty_like(str)));
    sp_StrArray_push_e(r, sp_String_new_shared(sp_str_empty_like(str)));
    sp_StrArray_push_e(r, sp_String_new_shared(sp_str_dup(str)));
    return r;
  }
  sp_int ms = caps[0], me = caps[1];
  char *before = sp_str_alloc_raw(ms + 1);
  memcpy(before, str, ms); before[ms] = 0;
  sp_str_set_len(before, (size_t)ms);
  sp_StrArray_push_e(r, sp_String_new_shared(sp_str_bin_like(str, before)));
  int mlen = (int)(me - ms);
  char *mid = sp_str_alloc_raw(mlen + 1);
  memcpy(mid, str + ms, mlen); mid[mlen] = 0;
  sp_str_set_len(mid, (size_t)mlen);
  sp_StrArray_push_e(r, sp_String_new_shared(sp_str_bin_like(str, mid)));
  int alen = (int)(slen - me);
  char *after = sp_str_alloc_raw(alen + 1);
  memcpy(after, str + me, alen); after[alen] = 0;
  sp_str_set_len(after, (size_t)alen);
  sp_StrArray_push_e(r, sp_String_new_shared(sp_str_bin_like(str, after)));
  return r;
}
sp_bool sp_re_match_p(mrb_regexp_pattern *pat, const char *str) {
  sp_re_check_subject(str);
  if (!str) return FALSE;
  int64_t slen = (int64_t)sp_str_byte_len(str);
  return sp_re_exec_ck(pat, str, slen, 0, NULL, 0, sp_str_is_binary(str)) > 0;
}
sp_bool sp_re_match_p_at(mrb_regexp_pattern *pat, const char *str, sp_int pos) {
  sp_re_check_subject(str);
  if (!str) return FALSE;
  int64_t slen = (int64_t)sp_str_byte_len(str);
  if (pos < 0) pos += slen;
  if (pos < 0 || pos > slen) return FALSE;
  return sp_re_exec_ck(pat, str, slen, (sp_int)pos, NULL, 0, sp_str_is_binary(str)) > 0;
}
const char *sp_poly_class_name(sp_RbVal v);   /* lib/sp_poly_cold.c */
extern sp_RbVal (*sp_class_user_to_str_fn)(sp_Class, int *);
const char *sp_str_cmp_conv(sp_RbVal r, sp_RbVal obj);
/* A boxed Regexp operand, as CRuby's reg_operand takes it: a String (or a
   shared String's bytes), a Symbol by its name, or a user object through its
   #to_str (the generated conversion bridge). nil is NULL, which every matcher
   answers as no match. Anything else raises the String slot's TypeError when
   `strict` (=~, !~, match, match?) and is NULL when not (===, which asks
   rb_check_string_type). */
const char *sp_re_operand(sp_RbVal v, int strict) {SP_GC_ROOT_RBVAL(v);
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  if (v.tag == SP_TAG_NIL) return NULL;
  if (v.tag == SP_TAG_SYM && sp_sym_name_fn) return sp_sym_name_fn((sp_sym)v.v.i);
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_obj_to_str_fn) {
    const char *r = sp_String_cstr_nil(sp_obj_to_str_handle((int)v.cls_id, v.v.p));
    if (r) return r;
  }
  if (v.tag == SP_TAG_CLASS && v.cls_id != SP_CLASS_BY_NAME && sp_class_user_to_str_fn) {
    int found = 0;
    sp_RbVal r = sp_class_user_to_str_fn((sp_Class){v.v.i, NULL}, &found);
    if (found) {
      SP_GC_ROOT_RBVAL(r);
      const char *s = sp_str_cmp_conv(r, v);
      if (s) return s;
      if (strict) {
        const char *cn = sp_poly_class_name(v);
        sp_raise_cls("TypeError", sp_sprintf("can't convert %s to String (%s#to_str gives NilClass)", cn, cn));
      }
    }
  }
  if (!strict) return NULL;
  if (v.tag == SP_TAG_BOOL)
    sp_raise_cls("TypeError", v.v.b ? "no implicit conversion of true into String"
                                    : "no implicit conversion of false into String");
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", sp_poly_class_name(v)));
  return NULL;
}
/* Regexp#=== on a boxed operand (a case/when arm, an explicit ===). Only a
   String (plain or shared-mutable handle), a Symbol or an object with a
   #to_str can match; a match updates the $~ registers like =~. Any other
   operand answers false and clears the registers (CRuby sets the backref to
   nil there). */
sp_bool sp_re_case_eq(mrb_regexp_pattern *pat, sp_RbVal v) {SP_GC_ROOT_RBVAL(v);
  /* (a Regexp slot holding nil: NilClass#===, true for nil alone) */
  if (!pat) return v.tag == SP_TAG_NIL;
  const char *s = NULL;
  if (sp_rbval_is_string(v)) {
    s = sp_rbval_string_bytes(v);
    if (!s) s = "";
  }
  else s = sp_re_operand(v, 0);
  if (!s) {
    sp_re_clear_last_match();
    return FALSE;
  }
  return sp_re_match(pat, s) >= 0;
}
void sp_re_nil_pattern(void) {
  sp_raise_cls("TypeError", "wrong argument type nil (expected Regexp)");
}
void sp_re_nil_pattern_str(void) {
  sp_raise_cls("TypeError", "no implicit conversion of nil into String");
}
/* `re !~ s` with the subject's bytes, NULL for nil: a pattern NULL for nil
   answers as Kernel#!~ on nil, !(nil =~ s), true for any subject */
sp_bool sp_re_nomatch(mrb_regexp_pattern *pat, const char *s) {
  return !pat || sp_re_match(pat, s) < 0;
}
/* ...with a String subject's bytes, NULL for nil */
sp_bool sp_re_case_eq_cstr(mrb_regexp_pattern *pat, const char *s) {
  if (!pat) return s == NULL;
  if (!s) return sp_re_case_eq(pat, sp_box_nil());
  return sp_re_match(pat, s) >= 0;
}
/* The pattern behind a boxed value: a Regexp box is one already, and a String
   is compiled the way `str.match?("b")` compiles its argument. Answers NULL for
   anything else. Used by the poly-receiver match forms below (#3961). */
mrb_regexp_pattern *sp_poly_as_pattern(sp_RbVal v) {SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_REGEX) return (mrb_regexp_pattern *)v.v.p;
  const char *s = NULL;
  if (sp_rbval_is_string(v)) {
    s = sp_rbval_string_bytes(v);
    if (!s) s = "";
  }
  if (!s) return NULL;
  return re_compile(s, (int64_t)sp_str_byte_len(s), 0);
}
/* The text of a String or Symbol accepted as a regexp subject. */
static const char *sp_poly_subject(sp_RbVal v) {
  if (sp_rbval_is_string(v)) {
    const char *s = sp_rbval_string_bytes(v);
    return s ? s : SPL("");
  }
  if (v.tag == SP_TAG_SYM && sp_sym_name_fn) return sp_sym_name_fn((sp_sym)v.v.i);
  return NULL;
}
/* `a.match?(b)` / `a.match(b)` / `a =~ b` where either operand only reads poly:
   whichever side is the Regexp is the pattern, and the other is the subject --
   the same rule CRuby applies, and the reason both `re.match?(s)` and
   `s.match?(re)` work. A pattern that cannot be built answers no match. */
static int sp_poly_match_pair(sp_RbVal a, sp_RbVal b,
                              mrb_regexp_pattern **pat_out, const char **str_out) {
  sp_RbVal pv, sv;
  if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_REGEX) { pv = b; sv = a; }
  else if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_REGEX) { pv = a; sv = b; }
  /* Neither side is a Regexp, which is `str.match("x")`: CRuby builds the
     pattern from the ARGUMENT and matches the receiver against it. Taking the
     receiver as the pattern matched "x" against /xyz/ and answered no match
     for every such call. */
  else { pv = b; sv = a; }
  const char *s = sp_poly_subject(sv);
  if (!s) return 0;
  mrb_regexp_pattern *p = sp_poly_as_pattern(pv);
  if (!p) return 0;
  *pat_out = p; *str_out = s;
  return 1;
}
sp_bool sp_poly_match_p(sp_RbVal a, sp_RbVal b) {SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b);
  mrb_regexp_pattern *p; const char *s;
  if (!sp_poly_match_pair(a, b, &p, &s)) return FALSE;
  return sp_re_match_p(p, s);
}
/* match?(pattern, pos) with a boxed operand: the same pair, from character
   position pos of the subject */
sp_bool sp_poly_match_p_at(sp_RbVal a, sp_RbVal b, sp_int pos) {SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b);
  mrb_regexp_pattern *p; const char *s;
  if (!sp_poly_match_pair(a, b, &p, &s)) return FALSE;
  return sp_str_re_match_p_at(p, s, pos);
}
sp_MatchData *sp_poly_match_data(sp_RbVal a, sp_RbVal b) {SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b);
  mrb_regexp_pattern *p; const char *s;
  if (!sp_poly_match_pair(a, b, &p, &s)) { if (sp_re_track_last) sp_re_clear_last_match(); return NULL; }
  return sp_re_matchdata(p, s);
}
/* match(pattern, pos) with a boxed operand: the pair, from character
   position pos of the subject, as the typed sp_re_matchdata_at takes it */
sp_MatchData *sp_poly_match_data_at(sp_RbVal a, sp_RbVal b, sp_int pos) {SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b);
  mrb_regexp_pattern *p; const char *s;
  if (!sp_poly_match_pair(a, b, &p, &s)) { if (sp_re_track_last) sp_re_clear_last_match(); return NULL; }
  return sp_re_matchdata_at(p, s, pos);
}
sp_oint sp_poly_match_index(sp_RbVal a, sp_RbVal b) {SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(b);
  mrb_regexp_pattern *p; const char *s = NULL; SP_GC_ROOT_STR(s);
  /* the subject of `re =~ x` converts as reg_operand takes it */
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_REGEX) {
    p = a.v.p;
    s = sp_re_operand(b, 1);
    /* a nil subject is no match, and clears $~ as one */
    if (!s || !p) { sp_re_clear_last_match(); return sp_oint_nil(); }
  } else if (!sp_poly_match_pair(a, b, &p, &s)) return sp_oint_nil();
  sp_int r = sp_re_match(p, s);
  /* a character position, as the typed form answers: sp_re_match's is a
     byte offset, which is not one past a multibyte character */
  return r < 0 ? sp_oint_nil() : sp_oint_of(sp_str_byte_to_char(s, r));
}
/* The group a name reads after a match. A name may repeat across
   alternation branches; CRuby (Onigmo's onig_name_to_backref_number) then
   reads the last of its groups that took part in the match, and the last
   declared only when none did. Taking the last declared always made
   `md[:name]` and a replacement's \k<name> read an empty group when an
   earlier branch matched. `caps` holds `ncaps` positions, a begin/end pair
   per group. -1 when the pattern has no group of that name. */
int sp_re_name_group(const mrb_regexp_pattern *pat, const char *name, const int *caps, int ncaps) {
  if (!pat || !name) return -1;
  int n = re_num_named(pat);
  int last = -1;
  for (int k = n - 1; k >= 0; k--) {
    int g = -1;
    const char *nm = re_named_name(pat, k, &g);
    if (!nm || strcmp(nm, name) != 0) continue;
    if (last < 0) last = g;
    if ((g * 2) + 1 < ncaps && caps[g * 2] >= 0) return g;
  }
  return last;
}
static void re_buf_reserve(char **buf, size_t *cap, size_t len, size_t add) {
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
static void re_buf_append(char **buf, size_t *len, size_t *cap, const char *src, size_t n) {
  re_buf_reserve(buf, cap, *len, n);
  if (n) memcpy(*buf + *len, src, n);
  *len += n;
}
static void re_buf_push(char **buf, size_t *len, size_t *cap, char c) {
  re_buf_reserve(buf, cap, *len, 1);
  (*buf)[(*len)++] = c;
}
static void sp_re_expand_rep_len(const mrb_regexp_pattern *pat,
                                 char **out_io, size_t *olen_io, size_t *cap_io,
                                 const char *rep, size_t rlen,
                                 const char *src, size_t slen, int *caps, int ncaps) {
  size_t olen = *olen_io;
  char *out = *out_io;
  size_t cap = *cap_io;
  size_t i = 0;
  while (i < rlen) {
    const char *bs = (const char *)memchr(rep + i, '\\', rlen - i);
    if (!bs) {
      re_buf_append(&out, &olen, &cap, rep + i, rlen - i);
      break;
    }
    size_t pos = (size_t)(bs - rep);
    if (pos > i) {
      re_buf_append(&out, &olen, &cap, rep + i, pos - i);
    }
    i = pos;
    if (i + 1 < rlen) {
      char d = rep[i + 1];
      if ((d >= '0' && d <= '9') || d == '&' || d == '+') {
        int gi = (d == '&') ? 0 : (d == '+') ? 0 : (d - '0');
        /* A pattern that names a group turns `\1` through `\9` off, the same
           rule that stops a plain `(...)` from taking a number there: the
           number a named group answers to for md[1] is not one a replacement
           may spend, and `\k<name>` is what reaches it. `\0` is the whole
           match, which naming a group does not touch, and neither do `\&` and
           `\+`. A literal String pattern hands in no pattern and has no group
           for a number to reach either way. */
        if (d >= '1' && d <= '9' && pat && re_num_named(pat) > 0) { i += 2; continue; }
        if (d == '+') {
          /* \+: the highest-numbered group that participated in the match;
             none participating expands to "" (gi stays 0 with caps[0] the
             whole match -- so scan for a real group first) */
          gi = -1;
          for (int g = 1; (g * 2) + 1 < ncaps; g++)
            if (caps[g * 2] >= 0 && caps[(g * 2) + 1] >= 0) gi = g;
          if (gi < 0) { i += 2; continue; }
        }
        if ((gi * 2) + 1 < ncaps && caps[gi * 2] >= 0 && caps[(gi * 2) + 1] >= caps[gi * 2]) {
          size_t g_len = (size_t)(caps[(gi * 2) + 1] - caps[gi * 2]);
          re_buf_append(&out, &olen, &cap, src + caps[gi * 2], g_len);
        }
        i += 2;
        continue;
      }
      else if (d == '`' || d == '\'') {
        /* \` is the text before the match, \' the text after it (#3550) */
        if (ncaps >= 2) {
          if (d == '`') {
            if (caps[0] > 0 && (size_t)caps[0] <= slen)
              re_buf_append(&out, &olen, &cap, src, (size_t)caps[0]);
          }
          else {
            if (caps[1] >= 0 && (size_t)caps[1] < slen)
              re_buf_append(&out, &olen, &cap, src + caps[1], slen - (size_t)caps[1]);
          }
        }
        i += 2;
        continue;
      }
      else if (d == 'k' && i + 3 < rlen && rep[i + 2] == '<') {
       /* \k<name>: named backreference. The name resolves against the
          pattern; an unknown or empty name raises IndexError (mirroring
          md[:name]), and a group that did not participate expands to "".
          Only the angle-bracket form is a replacement backref -- \k'name'
          is regex-only syntax, so it is left literal (handled by the
          default copy below when no closing '>' is found). */
        const char *gt = (const char *)memchr(rep + i + 3, '>', rlen - (i + 3));
        if (gt) {
          size_t j = (size_t)(gt - rep);
          size_t nlen = j - (i + 3);
          /* Group names are short; keep them on the stack and only fall back
             to malloc for an exceptionally long name. */
          char name_buf[64];
          char *name = name_buf;
          if (nlen >= sizeof(name_buf)) {
            name = (char *)malloc(nlen + 1);
            if (!name) sp_oom_die();
          }
          memcpy(name, rep + i + 3, nlen);
          name[nlen] = '\0';
          int gi = sp_re_name_group(pat, name, caps, ncaps);
          if (gi < 0) {
           /* Build the message before freeing the name, then release the
              scratch buffer: sp_raise_cls longjmps, so the caller's free()
              never runs and `out` (post-realloc) would otherwise leak. */
            const char *msg = sp_sprintf("undefined group name reference: %s", name);
            if (name != name_buf) free(name);
            free(out);
            *out_io = NULL; *olen_io = 0; *cap_io = 0;
            sp_raise_cls("IndexError", msg);
          }
          if (name != name_buf) free(name);
          if ((gi * 2) + 1 < ncaps && caps[gi * 2] >= 0 && caps[(gi * 2) + 1] >= caps[gi * 2]) {
            size_t g_len = (size_t)(caps[(gi * 2) + 1] - caps[gi * 2]);
            re_buf_append(&out, &olen, &cap, src + caps[gi * 2], g_len);
          }
          i = j + 1;
          continue;
        }
      }
      else if (d == '\\') {
        re_buf_push(&out, &olen, &cap, '\\');
        i += 2;
        continue;
      }
    }
    re_buf_push(&out, &olen, &cap, '\\');
    i++;
  }
  *out_io = out; *olen_io = olen; *cap_io = cap;
}
void sp_re_expand_rep(const mrb_regexp_pattern *pat,
                             char **out_io, size_t *olen_io, size_t *cap_io,
                             const char *rep, size_t rlen,
                             const char *src, int *caps, int ncaps) {
  sp_re_expand_rep_len(pat, out_io, olen_io, cap_io, rep, rlen,
                       src, sp_str_byte_len(src), caps, ncaps);
}
static SP_RE_BODY const char *sp_re_gsub_in(mrb_regexp_pattern *pat, const char *str, const char *rep,
                                           int *caps, int *lastcaps, int nc) {
  sp_re_check_subject(str);
  int64_t slen = (int64_t)sp_str_byte_len(str); size_t rlen = sp_str_byte_len(rep);
  int bin = sp_str_is_binary(str);
  int n = sp_re_exec_ck(pat, str, slen, 0, caps, nc, bin);
  /* no match: skip scratch allocation, clear $~, and return a fresh copy
     keeping the subject's encoding (same as sp_re_sub). */
  if (n <= 0 || caps[0] < 0) {
    if (sp_re_track_last) sp_re_clear_last_match();
    return sp_str_dup(str);
  }
  sp_re_sub_matched = 1;
  int has_bs = rlen > 0 && memchr(rep, '\\', rlen) != NULL;
 /* Build into a plain malloc scratch: the buffer is grown with realloc
    here and inside sp_re_expand_rep_len, which is only valid on a real
    malloc base (a sp_str body pointer is offset past its header). The
    final string is allocated at the exact length below. */
  char *out = NULL; size_t olen = 0, cap = 0;
  re_buf_reserve(&out, &cap, (size_t)slen, 64);
  int64_t pos = 0;
  int lastn = 0;   /* the last match, for `$~` */
  for (;;) {
    if (sp_re_track_last) { lastn = n > nc ? nc : n; memcpy(lastcaps, caps, sizeof(int) * (size_t)lastn); }
    re_buf_append(&out, &olen, &cap, str + pos, (size_t)(caps[0] - pos));
    if (has_bs) sp_re_expand_rep_len(pat, &out, &olen, &cap, rep, rlen, str, (size_t)slen, caps, n);
    else if (rlen) re_buf_append(&out, &olen, &cap, rep, rlen);
    if (caps[0] == caps[1]) {
 /* Zero-width match (/^/, /$/, /\b/, an empty pattern): Ruby inserts
    the replacement before the char at this position, keeps that char,
    and advances past it. Copy the char and step by one so the scan
    makes progress without dropping it or spinning on the same spot. */
      if (caps[1] < slen) re_buf_push(&out, &olen, &cap, str[caps[1]]);
      pos = caps[1] + 1;
    }
    else {
      pos = caps[1];
    }
    if (pos > slen) break;
    n = sp_re_exec_ck(pat, str, slen, pos, caps, nc, bin);
    if (n <= 0 || caps[0] < 0) break;
  }
 /* pos can land at slen+1 after a zero-width match at the end; guard the
    tail copy so `slen - pos` doesn't underflow size_t. */
  if (pos < slen) re_buf_append(&out, &olen, &cap, str + pos, (size_t)(slen - pos));
  if (sp_re_track_last) sp_re_set_last_match(pat, str, lastcaps, lastn);
 /* Emit a string sized to exactly the bytes written (sp_str_alloc sets
    the length and null-terminates); release the scratch. */
  char *res = sp_str_alloc(olen);
  memcpy(res, out, olen);
  free(out);
  return sp_str_bin_cat_like(str, rep, res);
}
static __attribute__((noinline)) const char *sp_re_gsub_wide(mrb_regexp_pattern *pat, const char *str, const char *rep) {
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  SP_RE_CAPS(lastcaps, nc);
  return sp_re_gsub_in(pat, str, rep, caps, lastcaps, nc);
}
const char *sp_re_gsub(mrb_regexp_pattern *pat, const char *str, const char *rep) {SP_GC_ROOT_STR(str);SP_GC_ROOT_STR(rep);if(!str)sp_nil_recv("gsub");
  if(!rep)sp_raise_cls("TypeError","no implicit conversion of nil into String");
  if (SP_UNLIKELY(sp_re_ncaps(pat) > SP_RE_INLINE_CAPS)) return sp_re_gsub_wide(pat, str, rep);
  int caps[SP_RE_INLINE_CAPS], lastcaps[SP_RE_INLINE_CAPS];
  return sp_re_gsub_in(pat, str, rep, caps, lastcaps, SP_RE_INLINE_CAPS);
}
static SP_RE_BODY const char *sp_re_sub_in(mrb_regexp_pattern *pat, const char *str, const char *rep,
    int *caps, int nc) {
  sp_re_check_subject(str);
  int64_t slen = (int64_t)sp_str_byte_len(str); size_t rlen = sp_str_byte_len(rep);
  int n = sp_re_exec_ck(pat, str, slen, 0, caps, nc, sp_str_is_binary(str));
  /* no match: a new String all the same, as CRuby's sub and as gsub here */
  if (n <= 0 || caps[0] < 0) { if (sp_re_track_last) sp_re_clear_last_match(); return sp_str_dup(str); }
  sp_re_sub_matched = 1;
  /* When rep has no backslash, the output length is known up front, so emit
     the result String directly without a malloc scratch buffer. */
  if (rlen == 0 || memchr(rep, '\\', rlen) == NULL) {
    size_t pre = (size_t)caps[0];
    size_t tail = (size_t)(slen - caps[1]);
    if (rlen > SIZE_MAX - pre - tail) sp_oom_die();
    size_t olen = pre + rlen + tail;
    if (sp_re_track_last) sp_re_set_last_match(pat, str, caps, n);
    char *res = sp_str_alloc(olen);
    if (pre) memcpy(res, str, pre);
    if (rlen) memcpy(res + pre, rep, rlen);
    if (tail) memcpy(res + pre + rlen, str + caps[1], tail);
    return sp_str_bin_cat_like(str, rep, res);
  }
  /* Issue #855: expand `\1`..`\9` / `\&` from rep against caps. */
 /* malloc scratch: sp_re_expand_rep_len and the tail grow it with realloc,
    which needs a real malloc base. Exact-sized string emitted below. */
  char *out = NULL; size_t olen = 0, cap = 0;
  size_t tail = (size_t)(slen - caps[1]);
  size_t add = rlen > SIZE_MAX - tail ? SIZE_MAX : rlen + tail;
  re_buf_reserve(&out, &cap, (size_t)caps[0], add);
  re_buf_append(&out, &olen, &cap, str, (size_t)caps[0]);
  sp_re_expand_rep_len(pat, &out, &olen, &cap, rep, rlen, str, (size_t)slen, caps, n);
  re_buf_append(&out, &olen, &cap, str + caps[1], tail);
  if (sp_re_track_last) sp_re_set_last_match(pat, str, caps, n);
  char *res = sp_str_alloc(olen);
  memcpy(res, out, olen);
  free(out);
  return sp_str_bin_cat_like(str, rep, res);
}
static __attribute__((noinline)) const char *sp_re_sub_wide(mrb_regexp_pattern *pat, const char *str, const char *rep) {
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  return sp_re_sub_in(pat, str, rep, caps, nc);
}
const char *sp_re_sub(mrb_regexp_pattern *pat, const char *str, const char *rep) {SP_GC_ROOT_STR(str);SP_GC_ROOT_STR(rep);if(!str)sp_nil_recv("sub");
  if(!rep)sp_raise_cls("TypeError","no implicit conversion of nil into String");
  if (SP_UNLIKELY(sp_re_ncaps(pat) > SP_RE_INLINE_CAPS)) return sp_re_sub_wide(pat, str, rep);
  int caps[SP_RE_INLINE_CAPS];
  return sp_re_sub_in(pat, str, rep, caps, SP_RE_INLINE_CAPS);
}
static SP_RE_BODY void sp_re_scan_in(mrb_regexp_pattern *pat, const char *str, sp_StrArray *arr,
                                     int *caps, int *lastcaps, int nc) {
  int64_t slen = (int64_t)sp_str_byte_len(str); int64_t pos = 0;
  int lastn = 0;   /* the last match, for `$~` */
  while (pos <= slen) {
    int n = sp_re_exec_ck(pat, str, slen, pos, caps, nc, sp_str_is_binary(str));
    if (n <= 0 || caps[0] < 0) break;
    if (sp_re_track_last) { lastn = n > nc ? nc : n; memcpy(lastcaps, caps, sizeof(int) * (size_t)lastn); }
    int len = caps[1] - caps[0];
    char *m = sp_str_alloc_raw(len+1); memcpy(m, str+caps[0], len); m[len] = 0;
    sp_str_set_len(m, (size_t)len);
    sp_StrArray_push_e(arr, sp_String_new_shared(sp_str_bin_like(str, m)));
    pos = caps[1]; if (caps[0] == caps[1]) pos++;
  }
  if (sp_re_track_last) sp_re_set_last_match(pat, str, lastcaps, lastn);
}
static __attribute__((noinline)) void sp_re_scan_wide(mrb_regexp_pattern *pat, const char *str, sp_StrArray *arr) {
  int nc = sp_re_ncaps(pat);
  int *caps = (int *)__builtin_alloca(sizeof(int) * (size_t)nc * 2);
  sp_re_scan_in(pat, str, arr, caps, caps + nc, nc);
}
sp_StrArray *sp_re_scan(mrb_regexp_pattern *pat, const char *str) {
  sp_re_check_subject(str);
  SP_GC_ROOT_STR(str);
  if (!str) sp_nil_recv("scan");   /* a nullable String's nil receiver */
  sp_StrArray *arr = sp_StrArray_new();
  SP_GC_ROOT(arr);
  if (SP_UNLIKELY(sp_re_ncaps(pat) > SP_RE_INLINE_CAPS)) sp_re_scan_wide(pat, str, arr);
  else {
    int caps[SP_RE_INLINE_CAPS], lastcaps[SP_RE_INLINE_CAPS];
    sp_re_scan_in(pat, str, arr, caps, lastcaps, SP_RE_INLINE_CAPS);
  }
  return arr;
}
/* Record a scan-with-block match into $~ while reusing the already-kept
   GC-rooted snapshot in sp_re_last_str whenever the mutable String handle `h`
   was not mutated in place (same payload pointer, encoding, and 0xfd write
   generation, which every payload write bumps) and $~ was not
   overwritten by the block (verified by monotonic sp_re_last_gen). */
static void sp_re_scan_record_match(mrb_regexp_pattern *pat, sp_re_scan_it *it,
                                    sp_String *h, const char *str,
                                    const int *caps, int n) {
  sp_str_hdr *hd = (((unsigned char)str[-1] == SP_STR_MARKER_PAYLOAD) && !sp_str_fd_owner_frozen(str))
                   ? (sp_str_hdr *)sp_fd_base(str) : NULL;
  const char *snap = str;
  if (hd) {
    if (it->snap && str == it->data && (int)h->binary == it->kept_bin && sp_str_fd_gen(hd) == it->hv) {
      snap = it->snap;
    } else {
      it->hv = sp_str_fd_gen(hd);
      it->kept_bin = (int)h->binary;
    }
  }
  if (pat) sp_re_set_last_match(pat, snap, caps, n);
  else sp_re_set_lit_match(snap, caps[0], caps[1]);   /* (a String pattern) */
  it->kept_gen = hd ? sp_re_last_gen : 0;
  it->snap = hd ? sp_re_last_str : NULL;
  it->last_pos = it->pos;
  it->last_gen = sp_re_last_gen;
}
/* The bytes are the ones the last match was recorded over: a write in place
   bumps the payload's generation, and one to a shared payload moves it. A
   force_encoding does neither, so the match's own String is asked for its. */
static int sp_re_scan_subject_same(const sp_re_scan_it *it) {
  const char *str = it->h->data;
  if (sp_re_last_str && sp_str_is_binary(sp_re_last_str) != (int)it->h->binary) return 0;
  return str == it->data && (!it->kept_gen || sp_str_fd_gen((const sp_str_hdr *)sp_fd_base(str)) == it->hv);
}
/* Past the last match: `$~` is nil when there was none, and that match
   searched for again when a block wrote the registers or the String after it. */
static void sp_re_scan_end(mrb_regexp_pattern *pat, sp_re_scan_it *it) {
  if (!sp_re_track_last) return;
  if (it->found && it->last_gen == sp_re_last_gen && sp_re_scan_subject_same(it)) return;
  sp_re_clear_last_match();
  if (it->found) sp_re_match_next(pat, it->h->data, it->last_pos);
}
/* Is there a next match to search for? 0 past the String's end */
static SP_INLINE int sp_re_scan_ready(mrb_regexp_pattern *pat, sp_re_scan_it *it, sp_String *h) {
  /* (the length: a change in place that keeps it, `upcase!`, is searched
     on, as CRuby's is, though a copy-on-write may have moved the bytes) */
  if (it->started && h->len != it->len)
    sp_raise_cls("RuntimeError", "string modified");
  if (!it->started) sp_re_check_subject(h->data);
  it->started = 1;
  if (it->pos <= h->len) return 1;
  sp_re_scan_end(pat, it);
  return 0;
}
/* The next match into caps, recorded in `$~`: its positions, or 0 for none */
static SP_INLINE int sp_re_scan_search(mrb_regexp_pattern *pat, sp_re_scan_it *it, sp_String *h, int *caps, int nc) {
  const char *str = h->data;
  int64_t slen = h->len;
  int n = sp_re_exec_ck(pat, str, slen, it->pos, caps, nc, sp_str_is_binary(str));
  if (n <= 0 || caps[0] < 0) {
    sp_re_scan_end(pat, it);
    it->pos = slen + 1; return 0;
  }
  it->found = 1;
  if (n > nc) n = nc;
  if (sp_re_track_last) sp_re_scan_record_match(pat, it, h, str, caps, n);
  return n;
}
/* Past the match, an empty one by a byte, with the String as the block is
   handed it: what the next turn compares */
static SP_INLINE void sp_re_scan_step(sp_re_scan_it *it, const sp_String *h, const int *caps) {
  it->pos = caps[1]; if (caps[0] == caps[1]) it->pos++;
  it->data = h->data; it->len = h->len;
}
const char *sp_re_scan_next(mrb_regexp_pattern *pat, sp_re_scan_it *it) {
  sp_String *h = it->h;
  if (!h) sp_nil_recv("scan");
  SP_GC_ROOT(h);
  if (!sp_re_scan_ready(pat, it, h)) return NULL;
  const char *str = h->data;
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  int n = sp_re_scan_search(pat, it, h, caps, nc);
  if (!n) return NULL;
  int len = caps[1] - caps[0];
  char *m = sp_str_alloc_raw(len + 1); memcpy(m, str + caps[0], len); m[len] = 0;
  sp_str_set_len(m, (size_t)len);
  sp_re_scan_step(it, h, caps);
  return sp_str_bin_like(str, m);
}
/* ...and for a pattern only the run time knows: the next match as sp_re_scan_poly's element is, the whole
   match a String without groups, the row of groups with them. 0 past the last. */
static sp_PolyArray *sp_re_scan_next_row_g(mrb_regexp_pattern *pat, sp_re_scan_it *it, int *grouped);
static sp_RbVal sp_re_capture_box(const char *str, int start, int end);
int sp_re_scan_next_box(mrb_regexp_pattern *pat, sp_re_scan_it *it, sp_RbVal *out) {
  int grouped = 0;
  sp_PolyArray *row = sp_re_scan_next_row_g(pat, it, &grouped);
  if (!row) return 0;
  /* (a match without groups: the row is the whole match alone) */
  *out = grouped ? sp_box_poly_array(row) : row->data[0];
  return 1;
}
/* ...and for a String pattern, its next occurrence in the String as it is then: where it starts and ends, in caps.
   The caller roots the String and the pattern. */
static SP_INLINE int sp_re_scan_str_search(const char *pat, sp_re_scan_it *it, int *caps) {
  sp_String *h = it->h;
  if (!h) sp_nil_recv("scan");
  if (it->started && h->len != it->len) sp_raise_cls("RuntimeError", "string modified");
  int sound = 1;
  if (!it->started) sp_str_scan_check(h->data, pat);
  else if (it->pos <= h->len || it->found) sound = sp_str_scan_recheck(h->data, pat);
  it->started = 1;
  const char *str = h->data, *f = NULL;
  size_t pl = sp_str_byte_len(pat), len = (size_t)h->len;
  if (sound && it->pos <= h->len) f = pl ? sp_bytestr(str + it->pos, len - (size_t)it->pos, pat, pl) : str + it->pos;
  if (!f) {
    it->pos = h->len + 1;
    if (!sp_re_track_last) return 0;
    /* (the last match stands while the String and the pattern are the ones that made it) */
    if (it->found && it->last_gen == sp_re_last_gen && sp_re_scan_subject_same(it) &&
        (size_t)(sp_re_caps[1] - sp_re_caps[0]) == pl && memcmp(str + sp_re_caps[0], pat, pl) == 0) return 0;
    sp_re_clear_last_match();
    if (sound && it->found && it->last_pos <= h->len) {
      f = pl ? sp_bytestr(str + it->last_pos, len - (size_t)it->last_pos, pat, pl) : str + it->last_pos;
      if (f) sp_re_set_lit_match(str, (sp_int)(f - str), (sp_int)(f - str) + (sp_int)pl);
    }
    return 0;
  }
  caps[0] = (int)(f - str); caps[1] = caps[0] + (int)pl;
  it->found = 1;
  if (sp_re_track_last) sp_re_scan_record_match(NULL, it, h, str, caps, 1);
  it->pos = pl ? caps[1] : f < str + len && !sp_str_is_binary(str) ? caps[0] + sp_utf8_advance(f) : caps[0] + 1;
  it->data = h->data; it->len = h->len;
  return 1;
}
static int sp_re_scan_next_str(const char *pat, sp_re_scan_it *it, sp_RbVal *out) {
  int caps[2];
  sp_String *h = it->h;
  SP_GC_ROOT(h); SP_GC_ROOT_STR(pat);
  if (!sp_re_scan_str_search(pat, it, caps)) return 0;
  *out = sp_re_capture_box(it->h->data, caps[0], caps[1]);
  return 1;
}
/* ...a pattern typed a String, read each turn as the block left it, with the match as sp_re_scan_next answers one
   (the scan holds both Strings in roots of its own) */
const char *sp_re_scan_next_lit(sp_String *pat, sp_re_scan_it *it) {
  int caps[2];
  if (!it->h) sp_nil_recv("scan");
  if (!pat) sp_raise_cls("TypeError", "wrong argument type nil (expected Regexp)");
  if (!sp_re_scan_str_search(pat->data, it, caps)) return NULL;
  int len = caps[1] - caps[0];
  char *m = sp_str_alloc_raw(len + 1); memcpy(m, it->h->data + caps[0], len); m[len] = 0;
  sp_str_set_len(m, (size_t)len);
  if (!len || sp_str_is_ascii7(it->h->data)) sp_str_mark_ascii7(m);
  return sp_str_bin_like(it->h->data, m);
}
/* A turn of a scan whose pattern is boxed, a Regexp or a String (sp_scan_pattern) */
int sp_re_scan_next_boxed(sp_RbVal pat, sp_re_scan_it *it, sp_RbVal *out) {
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX) return sp_re_scan_next_box((mrb_regexp_pattern *)pat.v.p, it, out);
  return sp_re_scan_next_str(sp_rbval_string_bytes(pat), it, out);
}
/* Each participating span makes its own mutable String, even when empty.
   Construct the handle directly from the byte span and its encoding. */
static sp_RbVal sp_re_capture_box(const char *str, int start, int end) {
  if (start < 0 || end < start) return sp_box_nil();
  int length = end - start;
  sp_String *value = sp_str_is_binary(str)
                   ? sp_String_from_cbinstr(str + start, length)
                   : sp_String_new_inline_len(str + start, length);
  return sp_box_obj(value, SP_BUILTIN_STRBUF);
}

/* ...and for a pattern with groups: the next match's row of groups, each a
   String of its own or nil, as sp_re_scan_poly's rows are */
sp_PolyArray *sp_re_scan_next_row(mrb_regexp_pattern *pat, sp_re_scan_it *it) {
  int grouped;
  return sp_re_scan_next_row_g(pat, it, &grouped);
}
static sp_PolyArray *sp_re_scan_next_row_g(mrb_regexp_pattern *pat, sp_re_scan_it *it, int *grouped) {
  sp_String *h = it->h;
  if (!h) sp_nil_recv("scan");
  SP_GC_ROOT(h);
  if (!sp_re_scan_ready(pat, it, h)) return NULL;
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  int n = sp_re_scan_search(pat, it, h, caps, nc);
  if (!n) return NULL;
  int pairs = n / 2;
  int start_gi = pairs <= 1 ? 0 : 1;
  *grouped = pairs > 1;
  int end_gi = pairs <= 1 ? 1 : pairs;
  sp_PolyArray *row = sp_PolyArray_new_cap(end_gi - start_gi);
  SP_GC_ROOT(row);
  for (int gi = start_gi; gi < end_gi; gi++)
    sp_PolyArray_push(row, sp_re_capture_box(h->data, caps[gi * 2], caps[gi * 2 + 1]));
  sp_re_scan_step(it, h, caps);
  return row;
}
/* Forward decl from the regexp engine (lib/regexp/re_utf8.c). */
int re_utf8_charlen(const char *s, const char *end);

/* String#split(regexp[, limit]). Mirrors CRuby / upstream mruby-regexp
   string_regexp.rb#split: a zero-width match steps past one whole (multibyte-
   aware) character and never emits an empty leading field; capture groups are
   spliced between the surrounding fields (unmatched optional groups are
   omitted, like md[i].nil?); and with the default limit (0) trailing empty
   fields are stripped. limit > 0 caps the field count (the last field is the
   unsplit remainder); limit < 0 keeps trailing empties. An empty subject is
   always []. */
static void split_push_slice(sp_StrArray *arr, const char *str, int64_t from, int64_t to) {
  int len = (int)(to - from);
  char *m = sp_str_alloc_raw(len + 1);
  memcpy(m, str + from, len); m[len] = 0;
  sp_str_set_len(m, (size_t)len);
  sp_StrArray_push_e(arr, sp_String_new_shared(sp_str_bin_like(str, m)));
}

/* marks: where each field's search began (sp_re_split_marked), or NULL: the last search's match is then `$~`, with SET */
static sp_StrArray *re_split(mrb_regexp_pattern *pat, const char *str, sp_int limit, sp_IntArray *marks, int set) {SP_GC_ROOT_STR(str);SP_GC_ROOT(marks);if(!str)sp_nil_recv("split");sp_split_limit_chk(limit);
  /* a nil pattern (a Regexp slot holding nil) splits as split(nil) does: at
     whitespace, the awk split of a " " separator */
  if (!pat) return sp_str_split_limit(str, NULL, limit);   /* (NULL: the whitespace split, no separator read) */
  /* every field is a new String, so the array is held across each field's
     allocation: unrooted, a collection there freed it with the fields
     already pushed */
  sp_StrArray *arr = sp_StrArray_new();
  SP_GC_ROOT(arr);
  int64_t slen = (int64_t)sp_str_byte_len(str);

  /* limit == 1: the whole string is the single field; "" splits to [].
     No search runs, so an invalid String is not refused, as CRuby's is not */
  if (limit == 1) {
    if (slen > 0) split_push_slice(arr, str, 0, slen);
    return arr;
  }
  sp_re_check_subject(str);

  int64_t field_start = 0, search_pos = 0, count = 0;
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  SP_RE_CAPS(lastcaps, nc); int lastn = 0;
  /* (an empty pattern splits into characters and one space splits as a String, with no search) */
  uint32_t srclen = sp_re_source_len(pat);
  int track = (set || marks) && srclen > 0 && !(srclen == 1 && sp_re_source(pat)[0] == ' ');
  sp_int mark = -2;
  while (search_pos <= slen) {
    if (limit > 0 && count >= limit - 1) {
      split_push_slice(arr, str, field_start, slen);
      goto done;
    }
    int n = sp_re_exec_ck(pat, str, slen, search_pos, caps, nc, sp_str_is_binary(str));
    if (n <= 0 || caps[0] < 0) break;
    if (track) {
      mark = (sp_int)search_pos;
      if (!marks) { lastn = n > nc ? nc : n; memcpy(lastcaps, caps, sizeof(int) * (size_t)lastn); }
    }
    int64_t match_start = caps[0], match_end = caps[1];

    if (match_start == match_end) {
      /* zero-width: advance past one whole character so multibyte text is
         not split between bytes. */
      if (match_end < slen) {
        search_pos = match_end + (sp_str_is_binary(str) ? 1 : re_utf8_charlen(str + match_end, str + slen));
      }
      else {
        search_pos = match_end + 1;
      }
      if (match_start == field_start) continue;  /* nothing to emit yet */
    }

    split_push_slice(arr, str, field_start, match_start);
    if (marks) sp_IntArray_push(marks, mark);
    count++;
    field_start = match_end;
    if (match_start != match_end) search_pos = match_end;

    /* Splice captured groups (caps[0] is the whole match; groups 1.. follow).
       Unmatched optional groups are skipped, matching CRuby. */
    for (int gi = 1; (gi * 2) + 1 < n; gi++) {
      if (caps[gi*2] >= 0 && caps[(gi*2)+1] >= 0) {
        split_push_slice(arr, str, caps[gi*2], caps[(gi*2)+1]);
        if (marks) sp_IntArray_push(marks, mark);
      }
    }
  }

  if (track && !(limit > 0 && count >= limit - 1)) mark = -1, lastn = 0;
  /* Trailing field (omitted for an empty subject, or when stripped below). */
  if (slen > 0 && field_start <= slen && (field_start < slen || limit != 0)) {
    split_push_slice(arr, str, field_start, slen);
  }

  /* Default limit strips empty fields, not fields that start with a NUL. */
  if (limit == 0) {
    while (arr->len > 0 && sp_str_byte_len(SP_SEB(arr->data[arr->len - 1])) == 0) arr->len--;
    /* (an empty field is yielded only once one that isn't follows) */
    while (marks && marks->len < arr->len) sp_IntArray_push(marks, mark);
    for (sp_int i = (sp_int)arr->len - 2; marks && i >= 0; i--)
      if (sp_str_byte_len(SP_SEB(arr->data[i])) == 0) marks->data[marks->start + i] = marks->data[marks->start + i + 1];
  }
done:
  if (marks) {
    while (marks->len < arr->len) sp_IntArray_push(marks, mark);
    marks->len = arr->len;
    sp_IntArray_push(marks, mark);
    sp_IntArray_push(marks, -2);
  }
  else if (track) sp_re_set_last_match(pat, str, lastcaps, lastn);
  return arr;
}
sp_StrArray *sp_re_split_limit(mrb_regexp_pattern *pat, const char *str, sp_int limit) { return re_split(pat, str, limit, NULL, sp_re_track_last); }
sp_StrArray *sp_re_split_untracked(mrb_regexp_pattern *pat, const char *str, sp_int limit) { return re_split(pat, str, limit, NULL, 0); }
sp_StrArray *sp_re_split_marked(mrb_regexp_pattern *pat, const char *str, sp_int limit, sp_IntArray *marks) { return re_split(pat, str, limit, marks, 1); }
static void split_mark_set(mrb_regexp_pattern *pat, const char *str, sp_IntArray *marks, sp_int m) {
  sp_int *now = &marks->data[marks->start + marks->len - 1];
  if (m == -2 || m == *now) return;
  *now = m;
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  int n = m < 0 ? 0 : sp_re_exec_ck(pat, str, (int64_t)sp_str_byte_len(str), m, caps, nc, sp_str_is_binary(str));
  sp_re_set_last_match(pat, str, caps, n);
}
void sp_re_split_turn(mrb_regexp_pattern *pat, const char *str, sp_IntArray *marks, sp_int i) {
  if (i + 2 < marks->len) split_mark_set(pat, str, marks, marks->data[marks->start + i]);
}
int sp_re_split_end(mrb_regexp_pattern *pat, const char *str, sp_IntArray *marks) {
  if (marks->len > 1) split_mark_set(pat, str, marks, marks->data[marks->start + marks->len - 2]);
  return 0;
}

sp_StrArray *sp_re_split(mrb_regexp_pattern *pat, const char *str) {SP_GC_ROOT_STR(str);if(!str)sp_nil_recv("split");
  return sp_re_split_limit(pat, str, 0);
}
sp_oint sp_re_rindex_opt(mrb_regexp_pattern *pat, const char *str) {SP_GC_ROOT_STR(str); sp_int n = sp_re_rindex(pat, str); return n < 0 ? sp_oint_nil() : sp_oint_of(n); }
sp_RbVal sp_re_rindex_poly(mrb_regexp_pattern *pat, const char *str) {SP_GC_ROOT_STR(str); sp_int n = sp_re_rindex(pat, str); return n < 0 ? sp_box_nil() : sp_box_int(n); }
sp_RbVal sp_re_index_poly(mrb_regexp_pattern *pat, const char *str) {SP_GC_ROOT_STR(str); if (!pat) sp_re_nil_pattern_str(); sp_int n = sp_re_match(pat, str); return n < 0 ? sp_box_nil() : sp_box_int(sp_str_byte_to_char(str, sp_re_caps[0])); }  /* char offset (#3056) */
/* String#index(regexp, start): first match at or after char position `start`,
   as a char index -- nil on miss / out-of-range (matching
   sp_str_index_from_opt's ABI). */
/* String#byteindex(regexp[, start]): first match at or after BYTE offset
   `start`, answered as a byte offset (nil on miss). */
sp_oint sp_re_byteindex_opt(mrb_regexp_pattern *pat, const char *str, sp_int start) {
  SP_GC_ROOT_STR(str);
  sp_re_check_subject(str);
  if (!str) return sp_oint_nil();
  sp_int bl = (sp_int)sp_str_byte_len(str);
  if (start < 0) start += bl;
  if (start < 0 || start > bl) { if (sp_re_track_last) sp_re_clear_last_match(); return sp_oint_nil(); }
  sp_str_byte_pos_check(str, bl, start);
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  int n = sp_re_exec_ck(pat, str, (int64_t)bl, start, caps, nc, sp_str_is_binary(str));
  if (sp_re_track_last) sp_re_set_last_match(pat, str, caps, n);
  if (n <= 0 || caps[0] < 0) return sp_oint_nil();
  return sp_oint_of((sp_int)caps[0]);
}
/* String#byterindex(regexp[, start]): last match starting at or before BYTE
   offset `start`, answered as a byte offset (nil on miss). */
sp_oint sp_re_byterindex_opt(mrb_regexp_pattern *pat, const char *str, sp_int start) {
  SP_GC_ROOT_STR(str);
  sp_re_check_subject(str);
  if (!str) return sp_oint_nil();
  sp_int bl = (sp_int)sp_str_byte_len(str);
  if (start < 0) start += bl;
  if (start < 0) { if (sp_re_track_last) sp_re_clear_last_match(); return sp_oint_nil(); }
  if (start > bl) start = bl;
  sp_str_byte_pos_check(str, bl, start);
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  int n = sp_re_find_last_match(pat, str, (int64_t)bl, (int64_t)start, sp_str_is_binary(str),
                                caps, sp_re_track_last ? nc : 2);
  if (sp_re_track_last) sp_re_set_last_match(pat, str, caps, n);
  return n <= 0 ? sp_oint_nil() : sp_oint_of(caps[0]);
}
sp_oint sp_re_index_from_opt(mrb_regexp_pattern *pat, const char *str, sp_int start) {SP_GC_ROOT_STR(str);
  sp_re_check_subject(str);
  if (!pat) sp_re_nil_pattern_str();
  if (!str) return sp_oint_nil();
  sp_int cl = sp_str_length(str);
  if (start < 0) start += cl;
  if (start < 0 || start > cl) { if (sp_re_track_last) sp_re_clear_last_match(); return sp_oint_nil(); }
  size_t boff = sp_utf8_byte_offset(str, start);
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  int n = sp_re_exec_ck(pat, str, (int64_t)sp_str_byte_len(str), (sp_int)boff, caps, nc, sp_str_is_binary(str));
  if (sp_re_track_last) sp_re_set_last_match(pat, str, caps, n);
  if (n <= 0 || caps[0] < 0) return sp_oint_nil();
  return sp_oint_of(sp_re_char_index(str, (size_t)caps[0]));
}
/* String#rindex(regexp, start): last match whose start is at or before char
   position `start`, as a char index (nil on miss). */
sp_oint sp_re_rindex_from_opt(mrb_regexp_pattern *pat, const char *str, sp_int start) {SP_GC_ROOT_STR(str); if (!pat) sp_re_nil_pattern_str();
  sp_re_check_subject(str);
  if (!str) return sp_oint_nil();
  sp_int cl = sp_str_length(str);
  if (start < 0) start += cl;
  if (start < 0) { if (sp_re_track_last) sp_re_clear_last_match(); return sp_oint_nil(); }
  if (start > cl) start = cl;
  int64_t limit = (int64_t)sp_utf8_byte_offset(str, start);
  int64_t slen = (int64_t)sp_str_byte_len(str);
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  int n = sp_re_find_last_match(pat, str, slen, limit, sp_str_is_binary(str),
                                caps, sp_re_track_last ? nc : 2);
  if (sp_re_track_last) sp_re_set_last_match(pat, str, caps, n);
  return n <= 0 ? sp_oint_nil() : sp_oint_of(sp_re_char_index(str, (size_t)caps[0]));
}
/* A nil pattern (a Regexp parameter whose default is nil) answers nil, as
   CRuby's String#=~ hands nil its =~ */
sp_RbVal sp_re_match_poly(mrb_regexp_pattern *pat, const char *str) {if(!pat)return sp_box_nil();SP_GC_ROOT_STR(str); sp_int n = sp_re_match(pat, str); return n < 0 ? sp_box_nil() : sp_box_int(sp_str_byte_to_char(str, n)); }  /* char offset (#3056) */
/* Value of the named group `name` from the most recent match registers (set by
   sp_re_match / sp_re_match_poly). NULL (nil) when the last match failed, the
   name is unknown, or the group did not participate. Used by `/(?<n>..)/ =~ s`
   named-capture local binding (MatchWriteNode). */
/* A name the pattern has no group for is CRuby's IndexError; the callers
   ask only once the pattern matched, so a failed match stays nil. */
const char *sp_re_named_capture(const mrb_regexp_pattern *pat, const char *name) {
  if (!pat || !name || !sp_re_last_str) return NULL;
  const int *at = sp_re_positions();
  int g = sp_re_name_group(pat, name, at, sp_re_last_ncap * 2);
  if (g < 0) sp_raise_cls("IndexError", sp_sprintf("undefined group name reference: %s", name));
  if (g >= sp_re_last_ncap) return NULL;
  int b = at[g * 2], e = at[(g * 2) + 1];
  /* e < b also covers e < 0 once b >= 0; guards against a malformed register
     state yielding a negative len that would cast to a huge size_t. */
  if (b < 0 || e < b) return NULL;
  int len = e - b;
  char *out = sp_str_alloc(len);
  memcpy(out, sp_re_last_str + b, len);
  return sp_str_bin_like(sp_re_last_str, out);
}
/* `a|b`, built byte-wise: sp_sprintf's %s ends at an embedded NUL, so a
   branch carrying one joined short. Used by Regexp.union, both the runtime
   array form below and the fixed-argument form the emitter builds. */
const char *sp_re_alt_join(const char *a, const char *b) {SP_GC_ROOT_STR(a);SP_GC_ROOT_STR(b);
  size_t al = sp_str_byte_len(a), bl = sp_str_byte_len(b);
  char *buf = sp_str_alloc_raw(al + 1 + bl + 1);
  memcpy(buf, a, al);
  buf[al] = '|';
  memcpy(buf + al + 1, b, bl);
  buf[al + 1 + bl] = 0;
  sp_str_set_len(buf, al + 1 + bl);
  return buf;
}

static void sp_re_append_to_s(sp_String *b, void *vpat, bool literal);

/* Non-zero entries map a Regexp.escape metacharacter to the byte emitted after
   `\`. Control whitespace escapes to its letter form (`\n`, not backslash +
   newline), matching CRuby (#3635). */
static const uint8_t SP_RE_META_ESC[256] = {
  ['\t'] = 't', ['\n'] = 'n', ['\v'] = 'v', ['\f'] = 'f', ['\r'] = 'r',
  [' ']  = ' ', ['#']  = '#', ['$']  = '$', ['(']  = '(', [')']  = ')',
  ['*']  = '*', ['+']  = '+', ['-']  = '-', ['.']  = '.', ['?']  = '?',
  ['[']  = '[', ['\\'] = '\\', [']'] = ']', ['^']  = '^', ['{']  = '{',
  ['|']  = '|', ['}']  = '}',
};

static void sp_re_append_escaped_bytes(sp_String *b, const char *src, size_t in_len) {
  size_t run = 0;
  for (size_t i = 0; i < in_len; i++) {
    uint8_t esc_ch = SP_RE_META_ESC[(unsigned char)src[i]];
    if (esc_ch) {
      if (i > run) sp_fd_append_len(b, src + run, (int64_t)(i - run));
      char esc[2] = { '\\', (char)esc_ch };
      sp_fd_append_len(b, esc, 2);
      run = i + 1;
    }
  }
  if (in_len > run) sp_fd_append_len(b, src + run, (int64_t)(in_len - run));
}

const char *sp_re_escape(const char *src) {SP_GC_ROOT_STR(src);
  /* the text may hold a NUL, and strlen would escape only the part before
     it -- which stayed invisible while a NUL-free prefix needed no escaping
     at all and the function returned `src` untouched */
  size_t in_len = sp_str_byte_len(src);
  /* Regexp.escape and quote answer US-ASCII for seven-bit content,
     including an empty or binary source. Escaping only adds ASCII. */
  int ascii = 1;
  size_t extra = 0;
  for (size_t i = 0; i < in_len; i++) {
    if ((unsigned char)src[i] >= 0x80) ascii = 0;
    extra += (SP_RE_META_ESC[(unsigned char)src[i]] != 0);
  }
  if (extra == 0) {
    const char *copy = sp_str_dup(src);
    return ascii ? sp_str_apply_encoding(copy, SP_STR_US_ASCII) : copy;
  }
  if (extra > SIZE_MAX - in_len) sp_oom_die();
  char *buf = sp_str_alloc(in_len + extra);
  size_t j = 0, run = 0;
  for (size_t i = 0; i < in_len; i++) {
    uint8_t esc_ch = SP_RE_META_ESC[(unsigned char)src[i]];
    if (esc_ch) {
      size_t rlen = i - run;
      if (rlen) { memcpy(buf + j, src + run, rlen); j += rlen; }
      buf[j++] = '\\';
      buf[j++] = (char)esc_ch;
      run = i + 1;
    }
  }
  if (in_len > run) memcpy(buf + j, src + run, in_len - run);
  return sp_str_apply_encoding(buf, ascii ? SP_STR_US_ASCII : sp_str_encoding_mode_of(src));
}
/* Regexp.union over a runtime array (elements known only at run time, e.g. an
   Array held in a variable). Each element joins by alternation: a String is
   regexp-escaped, a Regexp contributes its #to_s form `(?on-off:src)`, with a
   `/` as it is, so its options survive. An empty array yields the
   never-matching /(?!)/. */
mrb_regexp_pattern *sp_re_union_array(sp_PolyArray *a) {SP_GC_ROOT(a);
  if (!a || a->len == 0) return sp_re_unfrozen(re_compile("(?!)", 4, 0));
  /* a lone Regexp is the answer itself, its source and flags as they are */
  if (a->len == 1) {
    sp_RbVal v0 = sp_PolyArray_get(a, 0);
    if (v0.tag == SP_TAG_OBJ && v0.cls_id == SP_BUILTIN_REGEX && v0.v.p) return (mrb_regexp_pattern *)v0.v.p;
  }
  /* Build into a single GC-managed sp_String so joining N parts is O(N)
     instead of O(N^2) prefix copies, and raising TypeError leaks nothing. */
  sp_String *b = sp_String_new(""); SP_GC_ROOT(b);
  uint32_t flags = 0;
  for (sp_int i = 0; i < a->len; i++) {
    sp_RbVal v = sp_PolyArray_get(a, i);
    if (sp_rbval_is_string(v)) {
      const char *s = sp_rbval_string_bytes(v);
      flags |= sp_re_union_str_flag(s);
      if (i > 0) sp_fd_append_len(b, "|", 1);
      if (s) sp_re_append_escaped_bytes(b, s, sp_str_byte_len(s));
    }
    else if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_REGEX) {
      flags |= sp_re_union_flag(v.v.p);
      if (i > 0) sp_fd_append_len(b, "|", 1);
      sp_re_append_to_s(b, v.v.p, false);
    }
    else { sp_raise_cls("TypeError", "no implicit conversion of element into String or Regexp"); return NULL; }
  }
  return sp_re_unfrozen(re_compile(b->data, b->len, flags));
}
sp_PolyArray *sp_re_scan_poly(mrb_regexp_pattern *pat, const char *str) {
  sp_re_check_subject(str);
  SP_GC_ROOT_STR(str);
  if (!str) sp_nil_recv("scan");
  sp_PolyArray *arr = sp_PolyArray_new();
  SP_GC_ROOT(arr);
  int64_t slen = (int64_t)sp_str_byte_len(str);
  int64_t pos = 0;
  int nc = sp_re_ncaps(pat);
  int ncaps = nc;
  SP_RE_CAPS(caps, nc);
  SP_RE_CAPS(lastcaps, nc); int lastn = 0;   /* the last match, for `$~` */
  while (pos <= slen) {
    int n = sp_re_exec_ck(pat, str, slen, pos, caps, ncaps, sp_str_is_binary(str));
    if (n <= 0 || caps[0] < 0) break;
    if (sp_re_track_last) { lastn = n > ncaps ? ncaps : n; memcpy(lastcaps, caps, sizeof(int) * (size_t)lastn); }
    int pairs = (n > ncaps ? ncaps : n) / 2;
    if (pairs <= 1) {
      sp_PolyArray_push(arr, sp_re_capture_box(str, caps[0], caps[1]));
    } else {
      sp_PolyArray *row = sp_PolyArray_new_cap(pairs - 1);
      SP_GC_ROOT(row);
      for (int gi = 1; gi < pairs; gi++)
        sp_PolyArray_push(row, sp_re_capture_box(str, caps[gi * 2], caps[gi * 2 + 1]));
      sp_PolyArray_push(arr, sp_box_poly_array(row));
    }
    pos = caps[1];
    if (caps[0] == caps[1]) pos++;
  }
  if (sp_re_track_last) sp_re_set_last_match(pat, str, lastcaps, lastn);
  return arr;
}
sp_PolyArray *sp_re_match_data(mrb_regexp_pattern *pat, const char *str) {
  sp_re_check_subject(str);
  SP_GC_ROOT_STR(str);
  int64_t slen = (int64_t)sp_str_byte_len(str);
  int nc = sp_re_ncaps(pat);
  int ncaps = nc;
  SP_RE_CAPS(caps, nc);
  int n = sp_re_exec_ck(pat, str, slen, 0, caps, ncaps, sp_str_is_binary(str));
  if (n <= 0 || caps[0] < 0) {
    if (sp_re_track_last) sp_re_clear_last_match();
    return NULL;
  }
  int pairs = (n > ncaps ? ncaps : n) / 2;
  if (sp_re_track_last) {
    sp_re_last_pat = pat;
    sp_re_set_captures(str, caps, pairs);
  }
  sp_PolyArray *arr = pairs > 0 ? sp_PolyArray_new_cap(pairs) : sp_PolyArray_new();
  SP_GC_ROOT(arr);
  for (int i = 0; i < pairs; i++) {
    int start = caps[i * 2];
    int end = caps[(i * 2) + 1];
    if (start >= 0 && end >= start) {
      int len = end - start;
      char *buf = sp_str_alloc_raw(len + 1);
      memcpy(buf, str + start, len);
      buf[len] = 0;
      sp_str_set_len(buf, (size_t)len);
      sp_PolyArray_push(arr, sp_box_str_new(sp_str_bin_like(str, buf)));
    } else {
      sp_PolyArray_push(arr, sp_box_nil());
    }
  }
  return arr;
}
/* Regexp#inspect and #to_s, built byte-wise.
   These used to live beside the engine in lib/regexp, where the only string
   builder available is sp_sprintf -- whose %s ends at a NUL, so a pattern
   holding one rendered short. They belong on this side anyway: the engine is
   a port from mruby-regexp and these are spinel's own surface.
   `literal` is whether the text is one a /.../ literal can hold: a source
   that goes into another one, as Regexp.union's operands do, keeps its `/`. */
static void sp_re_append_escaped_source(sp_String *b, const char *src, size_t n, bool literal, bool binary) {
  size_t run = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)src[i];
    /* a literal `/` is escaped, unless it already is: by an ODD run of
       backslashes before it, as `\\/` is an escaped backslash and a bare
       slash (CRuby's rb_reg_desc); read by the one byte before it, the
       slash of `\\/` passed as escaped and the text was no literal */
    if (c == '/' && literal) {
      size_t bs = 0;
      while (bs < i && src[i - 1 - bs] == '\\') bs++;
      if (bs % 2 == 0) {
        if (i > run) sp_fd_append_len(b, src + run, (int64_t)(i - run));
        sp_fd_append_len(b, "\\/", 2);
        run = i + 1;
        continue;
      }
    }
    /* Regexp#inspect escapes high bytes of binary patterns. Regexp#to_s keeps them. */
    if (c < 0x09 || (c > 0x0D && c < 0x20) || c == 0x7F || (binary && c >= 0x80)) {
      if (i > run) sp_fd_append_len(b, src + run, (int64_t)(i - run));
      char hex[8];
      snprintf(hex, sizeof hex, "\\x%02X", c);
      sp_fd_append_len(b, hex, 4);
      run = i + 1;
      continue;
    }
  }
  if (n > run) sp_fd_append_len(b, src + run, (int64_t)(n - run));
}

const char *sp_re_inspect_str(void *vpat) {
  if (!vpat) return "nil";   /* (a Regexp slot holding nil) */
  uint32_t f = sp_re_raw_flags(vpat);
  sp_String *b = sp_String_new(""); SP_GC_ROOT(b);
  sp_String_append(b, "/");
  sp_re_append_escaped_source(b, sp_re_source(vpat), sp_re_source_len(vpat), true, sp_re_encoding_kind(vpat) == 2);
  sp_String_append(b, "/");
  if (f & SP_RE_F_DOTALL)     sp_String_append(b, "m");
  if (f & SP_RE_F_IGNORECASE) sp_String_append(b, "i");
  if (f & SP_RE_F_EXTENDED)   sp_String_append(b, "x");
  if (f & SP_RE_F_NOENCODING) sp_String_append(b, "n");
  return sp_re_encoding_kind(vpat) == 2 ? sp_str_as_binary(b->data) : b->data;
}

static void sp_re_append_to_s(sp_String *b, void *vpat, bool literal) {
  uint32_t f, len;
  const char *src = sp_re_to_s_source(vpat, &len, &f);
  char hdr[12];
  int n = 0;
  hdr[n++] = '('; hdr[n++] = '?';
  if (f & SP_RE_F_DOTALL)     hdr[n++] = 'm';
  if (f & SP_RE_F_IGNORECASE) hdr[n++] = 'i';
  if (f & SP_RE_F_EXTENDED)   hdr[n++] = 'x';
  if (!(f & SP_RE_F_DOTALL) || !(f & SP_RE_F_IGNORECASE) || !(f & SP_RE_F_EXTENDED)) {
    hdr[n++] = '-';
    if (!(f & SP_RE_F_DOTALL))     hdr[n++] = 'm';
    if (!(f & SP_RE_F_IGNORECASE)) hdr[n++] = 'i';
    if (!(f & SP_RE_F_EXTENDED))   hdr[n++] = 'x';
  }
  hdr[n++] = ':';
  sp_fd_append_len(b, hdr, n);
  sp_re_append_escaped_source(b, src, len, literal, false);
  sp_fd_append_len(b, ")", 1);
}

static const char *sp_re_to_s_form(void *vpat, bool literal) {
  sp_String *b = sp_String_new(""); SP_GC_ROOT(b);
  sp_re_append_to_s(b, vpat, literal);
  /* a BINARY Regexp's form is BINARY, as CRuby's */
  return sp_re_encoding_kind(vpat) == 2 ? sp_str_as_binary(b->data) : b->data;
}
const char *sp_re_to_s_str(void *vpat) { return sp_re_to_s_form(vpat, true); }
/* A String operand of Regexp.union that is BINARY and not all ASCII makes the
   union BINARY, as a BINARY Regexp operand does (sp_re_union_flag) */
uint32_t sp_re_union_str_flag(const char *s) {
  return (s && sp_str_is_binary(s) && !sp_str_ascii_only(s)) ? (SP_RE_F_ENC_BINARY | SP_RE_F_FIXEDENCODING) : 0;
}
mrb_regexp_pattern *sp_re_new_string(const char *s, uint32_t flags) {
  int64_t len = s ? (int64_t)sp_str_byte_len(s) : 0;
  return sp_re_unfrozen(re_compile(s, len, flags | sp_re_union_str_flag(s)));
}
/* One operand of a fixed-argument Regexp.union, as the emitter builds it: the
   text it joins by, with the flags it gives the union added to *flags */
const char *sp_re_union_part(void *pat, uint32_t *flags) {
  *flags |= sp_re_union_flag(pat);
  return sp_re_to_s_form(pat, false);
}
const char *sp_re_union_part_str(const char *s, uint32_t *flags) {
  *flags |= sp_re_union_str_flag(s);
  return sp_re_escape(s);
}

void sp_MatchData_scan(void *p) { sp_MatchData *m = (sp_MatchData *)p; if (m->source) sp_mark_string(m->source); }
/* One block for the struct and the positions it carries, sized to the match
   rather than to the widest one this engine allows. The single allocation is
   also what keeps the two from ever disagreeing about who owns which. */
static sp_MatchData *sp_md_alloc(int pairs) {
  size_t sz = sizeof(sp_MatchData) + (size_t)pairs * 2 * sizeof(int);
  return (sp_MatchData *)sp_gc_alloc(sz, NULL, sp_MatchData_scan);
}
/* The first match at byte offset `off` or after it, kept in `$~` too */
static SP_INLINE sp_MatchData *sp_re_matchdata_from(mrb_regexp_pattern *pat, const char *str, sp_int off) {
  SP_GC_ROOT_STR(str);
  int64_t slen = (int64_t)sp_str_byte_len(str);
  int nc = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, nc);
  int n = sp_re_exec_ck(pat, str, slen, off, caps, nc, sp_str_is_binary(str));
  if (n <= 0 || caps[0] < 0) {
    if (sp_re_track_last) sp_re_clear_last_match();
    return NULL;
  }
  int pairs = (n > nc ? nc : n) / 2;
  str = sp_str_frozen_snapshot(str);
  if (sp_re_track_last) {
    sp_re_last_pat = pat;
    sp_re_set_captures(str, caps, pairs);
  }
  sp_MatchData *m = sp_md_alloc(pairs);
  m->source = str;
  m->ncap = pairs;
  m->pat = pat;
  for (int i = 0; i < pairs * 2; i++) m->caps[i] = caps[i];
  return m;
}
sp_MatchData *sp_re_matchdata(mrb_regexp_pattern *pat, const char *str) {
  sp_re_check_subject(str);
  /* Regexp#match(nil) is nil, not a walk off NULL (#3633), and clears $~ */
  if (!str) { if (sp_re_track_last) sp_re_clear_last_match(); return NULL; }
  return sp_re_matchdata_from(pat, str, 0);
}
/* String#match(/re/, pos) -- pos is a codepoint index (CRuby semantics); one past the end is the end. */
sp_MatchData *sp_re_matchdata_at(mrb_regexp_pattern *pat, const char *str, sp_int cpos) {
  sp_re_check_subject(str);
  if (!str) { if (sp_re_track_last) sp_re_clear_last_match(); return NULL; }
  sp_int cl = sp_str_length(str);
  if (cpos < 0) cpos += cl;
  if (cpos < 0) { if (sp_re_track_last) sp_re_clear_last_match(); return NULL; }
  size_t boff = sp_utf8_byte_offset(str, cpos < cl ? cpos : cl);
  return sp_re_matchdata_from(pat, str, (sp_int)boff);
}
/* Offset into the span table, or -1 for an out-of-range group. */
static sp_int sp_md_span(const sp_MatchData *m, sp_int i) {
  if (!m) return -1;
  /* A negative index reaches the CAPTURE groups only: m[-1] is the last one and
     m[-(ncap)] -- which would be the whole match -- is nil, as in CRuby (#3628). */
  if (i < 0) { i += m->ncap; if (i < 1) return -1; }
  return i < m->ncap ? i * 2 : -1;
}

sp_RbVal sp_MatchData_aref_box(sp_MatchData *m, sp_int i) {
  sp_int span = sp_md_span(m, i);
  if (span < 0) return sp_box_nil();
  return sp_re_capture_box(m->source, m->caps[span], m->caps[span + 1]);
}

/* group i substring, or NULL for a non-participating / out-of-range group */
const char *sp_MatchData_aref(sp_MatchData *m, sp_int i) {
  SP_GC_ROOT(m);
  sp_int span = sp_md_span(m, i);
  if (span < 0) return NULL;
  int s = m->caps[span], e = m->caps[span + 1];
  if (s < 0 || e < s) return NULL;
  int len = e - s;
  char *b = sp_str_alloc((size_t)len);
  memcpy(b, m->source + s, len);
  b[len] = 0;
  sp_str_set_len(b, (size_t)len);
  return sp_str_bin_like(m->source, b);
}
/* group by name (`md[:name]` / `md["name"]`): resolve the name to its capture
   group via the pattern, then return that group's substring (NULL if the name
   is unknown or the group did not participate). */
const char *sp_MatchData_aref_name(sp_MatchData *m, const char *name) {SP_GC_ROOT(m);SP_GC_ROOT_STR(name);
  if (!m || !name) return NULL;
  int g = sp_re_name_group(m->pat, name, m->caps, m->ncap * 2);
  if (g < 0) sp_raise_cls("IndexError", sp_sprintf("undefined group name reference: %s", name));
  return sp_MatchData_aref(m, g);
}
/* `md.names`: the capture names in declaration order. */
/* Regexp#names on the pattern itself: named groups in declaration order. */
/* Regexp.linear_time?: a backreference (\1..\9, \k<name>, \g<name>) defeats
   the linear-time matcher. Inside a character class those are not
   backreferences, so track class membership (#3684). */
sp_bool sp_re_src_linear_time(const char *src) {SP_GC_ROOT_STR(src);
  if (!src) return TRUE;
  int in_class = 0;
  for (const char *s = src; *s; s++) {
    if (*s == '\\' && s[1]) {
      char n = s[1];
      if (!in_class && ((n >= '1' && n <= '9') || n == 'k' || n == 'g')) return FALSE;
      s++;
      continue;
    }
    if (in_class) { if (*s == ']') in_class = 0; }
    else if (*s == '[') in_class = 1;
  }
  return TRUE;
}

sp_StrArray *sp_Regexp_names(const mrb_regexp_pattern *pat) {
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  if (!pat) return a;
  int n = re_num_named(pat);
  for (int i = 0; i < n; i++) {
    const char *nm = re_named_name(pat, i, NULL);
    if (!nm) continue;
    /* The engine's name is its own malloc'd C string, with no tag byte in
       front: copied as one (sp_str_dup_external), not read as a String,
       whose length sp_str_dup and the comparison take from the byte before
       it -- the allocator's, past the start of the block. */
    nm = sp_str_dup_external(nm);
    sp_strelem el = sp_String_new_shared(nm);
    /* a name reused across alternatives is one name, however many groups
       carry it (#3682) */
    if (!sp_StrArray_include_e(a, el)) sp_StrArray_push_e(a, el);
  }
  return a;
}

/* MatchData#string: the frozen match subject. */
const char *sp_MatchData_string(sp_MatchData *m) {
  return m ? m->source : NULL;
}

sp_StrArray *sp_MatchData_names(sp_MatchData *m) {SP_GC_ROOT(m);
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  if (!m) return a;
  int n = re_num_named(m->pat);
  for (int i = 0; i < n; i++) {
    const char *nm = re_named_name(m->pat, i, NULL);
    if (!nm) continue;
    nm = sp_str_dup_external(nm);   /* as in sp_Regexp_names */
    sp_strelem el = sp_String_new_shared(nm);
    if (!sp_StrArray_include_e(a, el)) sp_StrArray_push_e(a, el);
  }
  return a;
}
sp_int sp_MatchData_length(sp_MatchData *m) { return m ? m->ncap : 0; }
/* MatchData#== / #eql?: same match over the same source with identical capture
   spans (#2529). */
sp_bool sp_MatchData_eq(sp_MatchData *a, sp_MatchData *b) {
  if (a == b) return TRUE;
  if (!a || !b || a->ncap != b->ncap) return FALSE;
  if (!sp_str_eq(a->source, b->source)) return FALSE;
  /* the pattern too, as CRuby's match_equal: 'haystack'.match(/h.y/) and
     'haystack'.match(/hay/) cover the same bytes but are not == */
  if (!sp_re_eq((void *)a->pat, (void *)b->pat)) return FALSE;
  for (int i = 0; i < a->ncap * 2; i++) if (a->caps[i] != b->caps[i]) return FALSE;
  return TRUE;
}
/* A content-based hash over the same fields sp_MatchData_eq compares, so equal
   MatchData hash alike and different matches (usually) do not (#3014). */
sp_int sp_MatchData_hash(sp_MatchData *m) {
  if (!m) return 0;
  uint64_t h = 1469598103934665603ULL;   /* FNV-1a */
  if (m->source) {
    h ^= sp_str_hash(m->source);
    h *= 1099511628211ULL;
  }
  h ^= (uint64_t)sp_re_hash((void *)m->pat); h *= 1099511628211ULL;   /* == reads the pattern */
  h ^= (uint64_t)m->ncap; h *= 1099511628211ULL;
  for (int i = 0; i < m->ncap * 2; i++) { h ^= (uint64_t)(uint32_t)m->caps[i]; h *= 1099511628211ULL; }
  return (sp_int)(h >> 1);   /* non-negative */
}
/* MatchData#[range]: the groups selected by a Range of indices (#2532). */
sp_PolyArray *sp_MatchData_aref_range(sp_MatchData *m, sp_int beg, sp_int end, int excl) {SP_GC_ROOT(m);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  if (!m) return a;
  sp_int n = m->ncap;
  /* a beginless or endless bound carries the range sentinel, which the
     negative-index fixup below turned into a wild offset (#3628) */
  if (beg == INTPTR_MIN) beg = 0;
  if (end == INTPTR_MAX) { end = n - 1; excl = 0; }
  if (beg < 0) beg += n;
  if (end < 0) end += n;
  sp_int last = excl ? end - 1 : end;
  if (beg < 0 || beg > n) return NULL;   /* nil in Ruby */
  for (sp_int i = beg; i <= last && i < n; i++) {
    const char *g = sp_MatchData_aref(m, i);
    sp_PolyArray_push(a, g ? sp_box_str_new(g) : sp_box_nil());
  }
  return a;
}
/* MatchData#[start, length]: an Array of `length` groups from `start` (nil for
   a group that did not participate), like Array#[start, length] (#2507). */
sp_PolyArray *sp_MatchData_aref_len(sp_MatchData *m, sp_int start, sp_int len) {SP_GC_ROOT(m);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  if (!m) return a;
  if (start < 0) start += m->ncap;
  if (start < 0 || start > m->ncap || len < 0) return NULL;   /* nil in Ruby */
  for (sp_int i = start; i < start + len && i < m->ncap; i++) {
    const char *g = sp_MatchData_aref(m, i);
    sp_PolyArray_push(a, g ? sp_box_str_new(g) : sp_box_nil());
  }
  return a;
}
/* MatchData#match(n): group n's String, or nil when the group did not
   take part. Unlike m[n], a negative n or one past the groups is CRuby's
   IndexError. */
const char *sp_MatchData_match(sp_MatchData *m, sp_int i) {SP_GC_ROOT(m);
  if (m && (i < 0 || i >= m->ncap))
    sp_raise_cls("IndexError", sp_sprintf("index %lld out of matches", (long long)i));
  return sp_MatchData_aref(m, i);
}
/* char offset of a byte position within source */
sp_oint sp_md_char_off(sp_MatchData *m, int byteoff) {SP_GC_ROOT(m);
  if (byteoff < 0) return sp_oint_nil();
  return sp_oint_of(sp_re_char_index(m->source, (size_t)byteoff));
}
/* An index outside the match's groups is CRuby's IndexError, not nil (#3626). */
static void sp_md_check_index(sp_MatchData *m, sp_int i) {
  if (!m || i < 0 || i >= m->ncap)
    sp_raise_cls("IndexError", sp_sprintf("index %lld out of matches", (long long)i));
}
sp_oint sp_MatchData_begin(sp_MatchData *m, sp_int i) {SP_GC_ROOT(m);
  sp_md_check_index(m, i);
  if (!m || i < 0 || i >= m->ncap) return sp_oint_nil();
  return sp_md_char_off(m, m->caps[i * 2]);
}
sp_oint sp_MatchData_end(sp_MatchData *m, sp_int i) {SP_GC_ROOT(m);
  sp_md_check_index(m, i);
  if (!m || i < 0 || i >= m->ncap) return sp_oint_nil();
  return sp_md_char_off(m, m->caps[(i * 2) + 1]);
}
sp_IntArray *sp_MatchData_offset(sp_MatchData *m, sp_int i) {SP_GC_ROOT(m);
  sp_md_check_index(m, i);
  sp_IntArray *a = sp_IntArray_new();
  if (!m || i < 0 || i >= m->ncap) { sp_IntArray_push_nil(a); sp_IntArray_push_nil(a); return a; }
  sp_IntArray_push_o(a, sp_md_char_off(m, m->caps[i * 2]));
  sp_IntArray_push_o(a, sp_md_char_off(m, m->caps[(i * 2) + 1]));
  return a;
}
/* byte-offset accessors: the raw byte positions in source (no char conversion). */
sp_oint sp_MatchData_bytebegin(sp_MatchData *m, sp_int i) {
  sp_md_check_index(m, i);
  if (!m || i < 0 || i >= m->ncap || m->caps[i * 2] < 0) return sp_oint_nil();
  return sp_oint_of(m->caps[i * 2]);
}
sp_oint sp_MatchData_byteend(sp_MatchData *m, sp_int i) {
  sp_md_check_index(m, i);
  if (!m || i < 0 || i >= m->ncap || m->caps[i * 2] < 0) return sp_oint_nil();
  return sp_oint_of(m->caps[(i * 2) + 1]);
}
sp_IntArray *sp_MatchData_byteoffset(sp_MatchData *m, sp_int i) {SP_GC_ROOT(m);
  sp_md_check_index(m, i);
  sp_IntArray *a = sp_IntArray_new();
  if (!m || i < 0 || i >= m->ncap || m->caps[i * 2] < 0) { sp_IntArray_push_nil(a); sp_IntArray_push_nil(a); return a; }
  sp_IntArray_push(a, m->caps[i * 2]);
  sp_IntArray_push(a, m->caps[(i * 2) + 1]);
  return a;
}
/* begin/end/offset/byte* by capture NAME (`md.begin("a")` / `:a`): resolve the
   name to its group index like MatchData#[], then defer to the index form. An
   unknown name raises IndexError, matching MRI. */
static int sp_md_group_by_name(sp_MatchData *m, const char *name) {SP_GC_ROOT_STR(name);
  int g = m ? sp_re_name_group(m->pat, name, m->caps, m->ncap * 2) : -1;
  if (g < 0) sp_raise_cls("IndexError", sp_sprintf("undefined group name reference: %s", name));
  return g;
}
sp_oint sp_MatchData_begin_name(sp_MatchData *m, const char *name) {SP_GC_ROOT(m);SP_GC_ROOT_STR(name); return sp_MatchData_begin(m, sp_md_group_by_name(m, name)); }
sp_oint sp_MatchData_end_name(sp_MatchData *m, const char *name) {SP_GC_ROOT(m);SP_GC_ROOT_STR(name); return sp_MatchData_end(m, sp_md_group_by_name(m, name)); }
sp_IntArray *sp_MatchData_offset_name(sp_MatchData *m, const char *name) {SP_GC_ROOT(m);SP_GC_ROOT_STR(name); return sp_MatchData_offset(m, sp_md_group_by_name(m, name)); }
sp_oint sp_MatchData_bytebegin_name(sp_MatchData *m, const char *name) {SP_GC_ROOT(m);SP_GC_ROOT_STR(name); return sp_MatchData_bytebegin(m, sp_md_group_by_name(m, name)); }
sp_oint sp_MatchData_byteend_name(sp_MatchData *m, const char *name) {SP_GC_ROOT(m);SP_GC_ROOT_STR(name); return sp_MatchData_byteend(m, sp_md_group_by_name(m, name)); }
sp_IntArray *sp_MatchData_byteoffset_name(sp_MatchData *m, const char *name) {SP_GC_ROOT(m);SP_GC_ROOT_STR(name); return sp_MatchData_byteoffset(m, sp_md_group_by_name(m, name)); }
/* whole-match string (group 0) -- also MatchData#to_s */
const char *sp_MatchData_to_s(sp_MatchData *m) {SP_GC_ROOT(m); const char *r = sp_MatchData_aref(m, 0); return r ? r : sp_str_empty; }
static sp_PolyArray *sp_md_groups_from(sp_MatchData *m, sp_int from) {SP_GC_ROOT(m);
  sp_int n = (m && m->ncap > from) ? (m->ncap - from) : 0;
  sp_PolyArray *r = n > 0 ? sp_PolyArray_new_cap(n) : sp_PolyArray_new();
  if (!m) return r;
  SP_GC_ROOT(r);
  for (sp_int i = from; i < m->ncap; i++) {
    const char *g = sp_MatchData_aref(m, i);
    sp_PolyArray_push(r, g ? sp_box_str_new(g) : sp_box_nil());
  }
  return r;
}
/* captures: groups 1..n-1 as a poly array (nil for non-participating) */
sp_PolyArray *sp_MatchData_captures(sp_MatchData *m) { return sp_md_groups_from(m, 1); }
/* to_a: group 0 + captures */
sp_PolyArray *sp_MatchData_to_a(sp_MatchData *m) { return sp_md_groups_from(m, 0); }
const char *sp_MatchData_pre_match(sp_MatchData *m) {SP_GC_ROOT(m);
  if (!m) return sp_str_empty;
  int e = m->caps[0];
  if (e <= 0) return sp_str_is_binary(m->source) ? sp_str_empty_binary() : sp_str_empty;
  char *b = sp_str_alloc((size_t)e);
  memcpy(b, m->source, e); b[e] = 0;
  sp_str_set_len(b, (size_t)e);
  return sp_str_bin_like(m->source, b);
}
const char *sp_MatchData_post_match(sp_MatchData *m) {SP_GC_ROOT(m);
  if (!m) return sp_str_empty;
  int s = m->caps[1];
  size_t sl = sp_str_byte_len(m->source);
  if (s < 0 || (size_t)s >= sl) return sp_str_is_binary(m->source) ? sp_str_empty_binary() : sp_str_empty;
  size_t len = sl - (size_t)s;
  char *b = sp_str_alloc(len);
  memcpy(b, m->source + s, len); b[len] = 0;
  sp_str_set_len(b, len);
  return sp_str_bin_like(m->source, b);
}
void sp_re_default_error_handler(const char *msg) {SP_GC_ROOT_STR(msg);
  /* msg points at the regex compiler's stack buffer. sp_raise_cls stores
     the pointer and longjmps past that frame, leaving it dangling -- copy
     to a GC-managed string first (mirrors sp_re_startup_error_handler).
     gcc happened to leave the stack intact; clang reused it, so e.message
     read garbage (regexp_error_catchable). */
  if (msg) {
    size_t n = strlen(msg);
    char *buf = sp_str_alloc_raw(n + 1);
    memcpy(buf, msg, n);
    buf[n] = 0;
    sp_str_set_len(buf, (size_t)n);
    msg = buf;
  }
  sp_raise_cls("RegexpError", msg);
}

mrb_regexp_pattern *sp_re_lit_compile(mrb_regexp_pattern **slot,
                                      const char *src, int len, int flg) {
  mrb_regexp_pattern *p = re_compile(src, (int64_t)len, (uint32_t)flg);
#ifdef SP_THREADS
  mrb_regexp_pattern *exp = NULL;
  if (!SP_ATOMIC_CAS(slot, &exp, p, 0, __ATOMIC_RELEASE, __ATOMIC_ACQUIRE)) {
    re_free(p);
    return exp;
  }
#else
  *slot = p;
#endif
  return p;
}

/* The hash of a pattern's source. The source is the engine's own malloc'd
   copy (re_compile), with no tag byte in front: hashed over its bytes, as a
   String of it would be, not through sp_str_hash, which reads the byte
   before it for a header and writes the hash into one when it finds a tag
   there -- the allocator's bytes, before the block. sp_str_hash_bytes reads
   that byte too, for the length of a String that goes on past a NUL: the
   pattern holds its own length, and the hash goes on to it. */
sp_int sp_re_source_hash(void *pat) {
  const char *src = pat ? sp_re_source(pat) : NULL;
  if (!src) return (sp_int)sp_str_hash(NULL);
  int hi;
  size_t n = sp_re_source_len(pat), l = strlen(src);
  return (sp_int)sp_str_hash_n(src, n > l ? n : l, &hi);
}
/* Regexp#hash: the source AND the effective flags (/ab/ and /ab/i differ,
   /a/ and /a/n are eql? and hash alike). */
sp_int sp_re_hash(void *pat) {
  sp_int h = sp_re_source_hash(pat);
  sp_int k = (sp_re_options(pat) & 7) |
             (sp_re_fixed_encoding_p(pat) ? 16 : 0) |
             ((sp_int)sp_re_encoding_kind(pat) << 5);
  return h ^ (k * 0x9E3779B1);
}
