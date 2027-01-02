/* sp_enum.h -- the Enumerator handle (cursor/generator ops in lib/sp_cold.c).
 *
 * Two flavors: a materialized snapshot (items + cursor, from a collection's
 * blockless #each) or a fiber-backed generator (Enumerator.new { |y| ... },
 * where `y << v` is a Fiber.yield). The fiber is created lazily on first
 * #next and re-created on #rewind. */
#ifndef SP_ENUM_H
#define SP_ENUM_H

#include "sp_alloc.h"
#include "sp_fiber.h"
#include "sp_string.h"

#define SP_PAIR_EACH   1
#define SP_PAIR_PACKED 2

/* The Array a generator step that yields several values packs them in: an
   ordinary poly array, told apart by its scan function so a generator that
   also yields single values (an Array among them) keeps each step's arity. */
void sp_PolyArray_pack_scan(void *p);
sp_PolyArray *sp_PolyArray_new_pack(void);
static inline sp_bool sp_poly_is_pack(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY && v.v.p &&
         ((sp_gc_hdr *)((char *)v.v.p - sizeof(sp_gc_hdr)))->scan == sp_PolyArray_pack_scan;
}

/* A generator step that yields no value (`y.yield`, `y.yield(*[])`): nil to a
   reader of the item, and no values to a `|*r|` block. The mark rides in the
   nil's cls_id, which nothing else reads. */
static inline sp_RbVal sp_box_empty_step(void) {
  sp_RbVal r = sp_box_nil(); r.cls_id = 1; return r;
}
static inline sp_bool sp_poly_is_empty_step(sp_RbVal v) {
  return v.tag == SP_TAG_NIL && v.cls_id == 1;
}

/* A Ruby item projected from several yielded values owns its Array.
   A singleton yield forwards its value with its identity intact. */
sp_RbVal sp_yield_array_item(sp_RbVal v);
static inline sp_RbVal sp_yield_one(sp_RbVal v) {
  if (SP_UNLIKELY(sp_poly_is_empty_step(v))) return sp_box_nil();
  return SP_UNLIKELY(sp_poly_is_pack(v)) ? sp_yield_array_item(v) : v;
}
static inline sp_RbVal sp_enum_step_item(int pair, sp_RbVal v) {
  if (pair == SP_PAIR_PACKED) return sp_yield_one(v);
  return pair == SP_PAIR_EACH ? sp_yield_array_item(v) : v;
}
/* How a walk hands a step of several values to its block: as the block's parameters bind a yield of them, or as the one
   Array each_entry passes. */
enum { SP_STEP_YIELD, SP_STEP_ITEM };

typedef struct {
  sp_PolyArray *items; sp_int cursor;   /* materialized mode (items != NULL) */
  void (*gen)(sp_Fiber *);                /* generator body (fiber mode, gen != NULL) */
  void *gen_cap;                          /* captures, passed via fiber user_data */
  sp_Fiber *fib;                          /* current generator fiber (lazy) */
  sp_bool gen_finished;                   /* the external run returned normally */
  sp_bool peeked; sp_RbVal peek_val;     /* #peek lookahead cache */
  sp_RbVal size;                          /* #size for a generator: a value, a
                                             callable (Proc), or nil. Unused by
                                             the materialized path (items->len). */
  sp_RbVal feed; sp_bool has_feed;       /* #feed: value returned by the next Fiber.yield */
  sp_RbVal gen_result;                    /* generator body's return -> StopIteration#result */
  sp_RbVal source;                        /* the iterated receiver -> materialized StopIteration#result */
  sp_bool has_src;                       /* source is set, even to nil: `nil.then`'s receiver IS
                                             nil, and #inspect must not read that as "no source"
                                             and fall back to the items (sp_gc_alloc zero-fills) */
  const char *meth;                       /* creating method name, for #inspect ("each", ...):
                                             an SPL literal or a GC-traced heap label */
  sp_bool gen_label;                     /* #inspect as a Generator wrapper (chunk_while & co.):
                                             the items are an eager snapshot, but CRuby shows
                                             #<Enumerator: #<Enumerator::Generator:0x..>:each> */
  sp_bool frozen;                        /* Object#freeze observed (sp_gc_alloc zero-fills) */
  sp_bool is_chain;                      /* built by Enumerable#chain / Enumerator#+: the items
                                             are the concatenated sources, and #class reports
                                             Enumerator::Chain (sp_gc_alloc zero-fills) */
  sp_bool is_product;                    /* built by Enumerator.product / Enumerator::Product.new:
                                             the items are the tuples, `source` the factors, and
                                             #class reports Enumerator::Product (zero-filled) */
  sp_bool size_nil;                      /* #size is nil, whatever the items: the source is a String
                                             Range (a Range of Strings counts no members without
                                             walking them), and what is built on such an
                                             Enumerator inherits it (sp_gc_alloc zero-fills) */
  unsigned char size_own;                /* #size is made of a program object's own, asked when it is
                                            (sp_enum_own_size): 1 a cycle over the object, `size` its count
                                            or nil; 2 an Enumerator built on one with no walk of its
                                            own (sp_enum_derived_size), whose size is refused; 3 a walk
                                            of the object, held in `size` (sp_enum_own) */
  sp_bool endless;                       /* an argless #cycle: the items are one round, and
                                             #next / #peek start over at their end, so the
                                             enumerator never stops (sp_gc_alloc zero-fills) */
  sp_bool is_bsearch;                    /* Array#bsearch enum_for: items are candidates,
                                             with the block result steering the search */
  sp_int bsearch_lo, bsearch_hi, bsearch_mid;
  sp_bool bsearch_waiting;
  sp_RbVal bsearch_result;
  sp_PolyArray *bsearch_src;             /* a bsearch Enumerator's candidates, the Array's elements, which
                                             #next / #feed and each with a block search; its items are the
                                             elements a search visits whose every answer is nil, which the
                                             Enumerable walks see, as CRuby's collectors answer nil */
  sp_RbVal sub_pat;                      /* a gsub or gsub! Enumerator's pattern, whose each runs
                                             the substitution with its block (sp_enum_gsub_each);
                                             the source is then the receiver (sp_gc_alloc
                                             zero-fills: no object) */
  unsigned char yields_pair;             /* SP_PAIR_EACH: each item is the two values one step
                                             yields (each_with_index, with_index,
                                             each_with_object, with_object) packed as an Array,
                                             which a block of map and its kin takes spread;
                                             SP_PAIR_PACKED: only the items packed by a
                                             generator step that yielded several values
                                             (sp_PolyArray_new_pack) are (sp_gc_alloc
                                             zero-fills) */
  sp_PolyArray *walk_buf;                /* a walker (sp_enum_walker_boxed): the items pulled
                                             so far by an index walk over a generator or
                                             endless source, one at a time; NULL otherwise */
  sp_int walk_next;                      /* the walk's next index: how far it has read */
  void *walk_of;                         /* a walker's Enumerator (sp_enum_walker_boxed), which takes
                                            the generator body's value when the walk ends */
  sp_int walk_base;                      /* the index of walk_buf's first item: a walk stores
                                            the item it reads and the ones after it, so a
                                            long or endless source is not stored whole */
  sp_bool walk_slots;                    /* a run of a method (find, include?): its fiber has the Thread#[] slots of the caller */
  sp_bool walk_done;                     /* the source has no more items */
  sp_bool walk_answered;                 /* a walk of this generator ran to its end: gen_result holds
                                            what the body answered (sp_enum_walk_result) */
  /* (the three below sit in the padding after walk_done: an Enumerator no
     String backs is no larger than before them) */
  sp_bool live;                          /* an sp_EnumStr whose items are laid
                                            out at each walk's start (over a String handle, or
                                            built on such an Enumerator), and each walk reads a
                                            copy of its own holding them as `items`
                                            (sp_enum_walk). Its own `items` is its #next run's
                                            (the run's copy's), NULL before the run or for a
                                            bytewise one, so the materialized #next and #peek
                                            read the run's items and fall to the live path
                                            (sp_enum_live_step) at their end or without them.
                                            The items its last walk laid out are its walk_buf,
                                            as a walker's that pulled them all (walk_done), so
                                            an index walk (sp_enum_walk_len) reads them */
  sp_bool str_bytewise;                  /* ...a walk reads the byte at its cursor: each_byte, and
                                            each_codepoint over bytes that were ASCII when laid
                                            out, which CRuby walks as bytes */
  sp_bool str_tail;                      /* allocated as an sp_EnumStr: a live one, a walk
                                            copy of one, or one over an Array */
  sp_bool fed_end;                       /* a materialized one's #next run ended, at its last item or by a value
                                            fed (a find's truthy one): gen_result is what the walk answered
                                            (sp_enum_run_end, sp_enum_feed_taken) */
  sp_bool is_aseq;                       /* built by a blockless Numeric#step, Range#step or
                                            Range#%: gen_cap is its sp_ArithSeq (lib/sp_poly_cold.c),
                                            and #class reports Enumerator::ArithmeticSequence
                                            (sp_gc_alloc zero-fills) */
  struct sp_Fiber *re_home;              /* a generator's: the fiber whose `$~` its block
                                            reads and writes, the one it was made in
                                            (sp_fiber_re_home) */
  unsigned re_thread;                    /* and the thread that made it (sp_thread_cur_id) */
  const char *insp_meth;                 /* a generator standing for a blockless Enumerable call on
                                            an object with no each (`b.map`): #inspect shows the
                                            call, `#<Enumerator: #<B>:map>`, its receiver insp_src
                                            and its one argument insp_arg when insp_nargs is 1
                                            (sp_enum_set_insp), or an Array of them
                                            when it is more; NULL otherwise */
  sp_RbVal insp_src, insp_arg;
  sp_int insp_nargs;
  sp_bool has_ifnone;                    /* find(ifnone)'s: each with a block answers the element
                                            the block picks, else what ifnone's call answers
                                            (SP_ENUM_FIND_IFNONE_OP) */
  sp_RbVal ifnone;
  void *sized_of;                        /* the Enumerator this one is a copy of, with a size of its own (sp_enum_sized):
                                            rewinding the copy rewinds it; NULL otherwise */
} sp_Enumerator;

/* What a materialized e's #next run was fed or answered, forgotten: its next run starts over (a blockless
   each_with_object keeps its memo there) */
static inline void sp_enum_run_clear(sp_Enumerator *e) {
  if (e->gen) return;
  e->fed_end = FALSE;
  if (e->meth && strcmp(e->meth, "each_with_object") != 0) e->gen_result = sp_box_nil();
}

/* A fresh generator fiber with the Enumerator's captures, or NULL for an
   item-backed Enumerator. The caller owns and roots the returned fiber. */
sp_Fiber *sp_Enumerator_new_fiber(sp_Enumerator *e);

typedef enum {
  SP_ENUM_RUN_DONE,
  SP_ENUM_RUN_YIELD,
  SP_ENUM_RUN_RETURN
} sp_EnumRunStep;

/* A source that can advance in the caller's fiber. The published Enumerator
   holds its immutable capture. Every walk gets a fresh capture with a cursor. */
typedef struct sp_EnumDirect {
  struct sp_EnumDirect *(*fresh)(struct sp_EnumDirect *);
  sp_EnumRunStep (*pull)(struct sp_EnumDirect *, sp_RbVal, sp_RbVal *);
  sp_RbVal last;
  sp_bool running;
} sp_EnumDirect;

void sp_enum_direct_generate(sp_Fiber *fiber);
sp_Enumerator *sp_Enumerator_new_direct(sp_EnumDirect *capture, sp_RbVal size);
sp_Enumerator *sp_enum_fresh_direct_run(sp_Enumerator *source);
sp_Enumerator *sp_enum_ary_walk(sp_Enumerator *e);
sp_Enumerator *sp_enum_ary_rewound(sp_Enumerator *e);
sp_bool sp_enum_hash_each(sp_Enumerator *e);
sp_bool sp_enum_ary_read_live(sp_Enumerator *e);
sp_Enumerator *sp_enum_hash_cursor(sp_Enumerator *e);
sp_Enumerator *sp_enum_ary_prepare(sp_Enumerator *e);
int sp_enum_ary_step(sp_Enumerator *e, sp_int *cursor, sp_RbVal *out);
sp_Enumerator *sp_enum_ary_run(sp_Enumerator *e);
int sp_enum_ary_run_step(sp_Enumerator *run, sp_RbVal *out);
sp_bool sp_enum_ary_streams(sp_Enumerator *e);
static inline sp_Enumerator *sp_enum_prepare_run(sp_Enumerator *source) {
  if (source && source->gen == sp_enum_direct_generate) return sp_enum_fresh_direct_run(source);
  /* (one over an Array lays its items out again if the Array has changed:
     sp_enum_ary_prepare) */
  if (SP_UNLIKELY(source && source->str_tail)) source = sp_enum_ary_prepare(source);
  return source;
}
static inline sp_Fiber *sp_enum_run_fiber(sp_Enumerator *source) {
  if (source && source->gen == sp_enum_direct_generate) return NULL;
  return sp_Enumerator_new_fiber(source);
}

sp_EnumRunStep sp_enum_run_resume(sp_Enumerator *source, sp_Fiber **fiber, sp_RbVal feed, sp_RbVal *out);
void sp_enum_run_close(sp_Enumerator *source, sp_Fiber *fiber);
sp_Enumerator *sp_enum_reenum_base(sp_Enumerator *e);
sp_Enumerator *sp_enum_collector_src(sp_Enumerator *e);
int sp_enum_walk_stopped(sp_Enumerator *walk, int pulling, const char *cls, const char *msg, void *obj);

/* Is a signal recorded, or (with threads) a safe point asked, as a raise aimed at main does: a pull looks (sp_enum_pull_signal) */
extern volatile int sp_sig_pending_flag;   /* (lib/sp_alloc.c) */
extern volatile int sp_safepoint_flag;     /* (lib/sp_sched.c) */
static inline int sp_enum_poll_due(void) {
#ifdef SP_THREADS
  if (SP_ATOMIC_LOAD(&sp_safepoint_flag, __ATOMIC_RELAXED)) return 1;
#endif
  return SP_ATOMIC_LOAD(&sp_sig_pending_flag, __ATOMIC_RELAXED);
}
void sp_enum_pull_signal(sp_Enumerator *source, sp_Fiber **fiber, sp_RbVal feed);

/* Advance an independent run through a generator or a snapshot. The caller
   roots the source and its fiber slot. A return step carries the generator's
   final value in out. Keep the snapshot step inline for generated loops. */
static inline sp_EnumRunStep sp_enum_run_pull(sp_Enumerator *source, sp_Fiber **fiber, sp_int *cursor,
                                             sp_RbVal feed, sp_RbVal *out) {
  if (!source) return SP_ENUM_RUN_DONE;
  if (source->gen) return sp_enum_run_resume(source, fiber, feed, out);
  if (SP_UNLIKELY(source->str_tail)) {
    /* (a walk its own block keeps adding to has no end: the safe point sp_enum_run_resume is) */
    if (SP_UNLIKELY(sp_enum_poll_due())) sp_enum_pull_signal(source, fiber, feed);
    int step = sp_enum_ary_run_step(source, out);
    if (step < 0) step = sp_enum_ary_step(source, cursor, out);
    if (step >= 0) return step ? SP_ENUM_RUN_YIELD : SP_ENUM_RUN_DONE;
  }
  sp_PolyArray *items = source->items;
  if (!items) return SP_ENUM_RUN_DONE;
  if (*cursor >= items->len) {
    if (!source->endless || !items->len) return SP_ENUM_RUN_DONE;
    *cursor = 0;
    /* (a round of a cycle: the safe point sp_enum_run_resume is) */
    if (SP_UNLIKELY(sp_enum_poll_due())) sp_enum_pull_signal(source, fiber, feed);
  }
  *out = items->data[(*cursor)++];
  return SP_ENUM_RUN_YIELD;
}

/* An arithmetic sequence: what a blockless Numeric#step, Range#step and
   Range#% answer. It holds its begin, end, step and whether the end is left
   out, and walks them as it is read; nothing is laid out ahead. The receiver
   and the arguments are kept as written, for #inspect. `form` says how the
   call was written (lib/sp_poly_cold.c). */
#define SP_ASEQ_NPOS   0x03   /* how many positional arguments were written */
#define SP_ASEQ_KW_TO  0x04   /* a `to:` keyword was written (the limit) */
#define SP_ASEQ_KW_BY  0x08   /* a `by:` keyword was written (the step) */
#define SP_ASEQ_BY_1ST 0x10   /* ...`by:` ahead of `to:` */
#define SP_ASEQ_RANGE  0x20   /* the receiver is a Range */
#define SP_ASEQ_PCT    0x40   /* ...and the call was written `range % n` */
sp_Enumerator *sp_aseq_new(sp_RbVal recv, sp_RbVal a0, sp_RbVal a1, int form);
/* A blockless step on a boxed receiver: the sequence boxed into *out and 1
   for a number, or an Integer or Float Range, stepped by numbers; 0 for
   any other receiver or argument, which the caller's own arms answer. */
int sp_aseq_boxed_step(sp_RbVal recv, sp_RbVal a0, sp_RbVal a1, int form, sp_RbVal *out);
sp_RbVal sp_aseq_begin(sp_Enumerator *e);
sp_RbVal sp_aseq_end(sp_Enumerator *e);
sp_RbVal sp_aseq_step(sp_Enumerator *e);
sp_bool sp_aseq_exclude_end(sp_Enumerator *e);
sp_RbVal sp_aseq_receiver(sp_Enumerator *e);
sp_RbVal sp_aseq_first(sp_Enumerator *e);
sp_RbVal sp_aseq_last(sp_Enumerator *e);
sp_PolyArray *sp_aseq_last_n(sp_Enumerator *e, sp_RbVal n);
sp_bool sp_aseq_eq(sp_Enumerator *a, sp_Enumerator *b);
sp_int sp_aseq_hash(sp_Enumerator *e);
const char *sp_aseq_inspect(sp_Enumerator *e);
sp_RbVal sp_enum_first(sp_Enumerator *e);
const char *sp_enum_to_s(sp_Enumerator *e);

/* Chain and Product implement Enumerable without external cursor methods. */
static inline sp_bool sp_enum_has_external_cursor(const sp_Enumerator *e) {
  return e && !e->is_chain && !e->is_product;
}

/* An Enumerator a String handle or an Array backs, or one built on the
   String's, or a walk copy of either: the Enumerator, then the fields only
   they use, which no other Enumerator allocates, zeroes or marks
   (sp_EnumStr_scan) */
typedef struct {
  sp_Enumerator e;
  void *str_h;                           /* the String handle (sp_String *) the items are laid
                                            out from at each walk's start; NULL for one built on
                                            another */
  unsigned char str_kind;                /* ...which iterator: SP_ENUM_STR_* */
  const char *str_snap;                  /* ...the bytes the items were laid out from */
  void *der_src;                         /* one built on another (with_index, each_slice,
                                            each_cons) by sp_enum_derive: that source
                                            (sp_Enumerator *), whose items its own are laid out
                                            from again at each walk's start; NULL otherwise */
  sp_PolyArray *der_from;                /* ...the source items they were laid out from */
  sp_int der_arg;                        /* ...the offset or the group size */
  unsigned char der_kind;                /* ...SP_ENUM_DER_* */
  void *ext;                             /* the walk copy of its #next run (sp_Enumerator *),
                                            from the first step to #rewind; NULL before it */
  sp_bool ext_done;                      /* ...that walk raised StopIteration */
  void *run_h;                           /* the String handle (sp_String *) a bytewise run's next
                                            #next reads its byte from: set while the run steps,
                                            NULL before it, after a #peek it has not taken and at
                                            its end */
  sp_RbVal ary;                          /* the Array a blockless walk over it (each,
                                            reverse_each, map, select and the other names
                                            that walk as each does, each_with_index,
                                            each_slice, each_cons) lays its items out from
                                            (has_ary) */
  sp_PolyArray *ary_snap;                /* ...the elements they were laid out from (NULL
                                            after a #next run ended) */
  sp_PolyArray *ary_run;                 /* ...what the #next run under way has yielded */
  sp_PolyArray *ary_win;                 /* ...the each_cons run's last elements read */
  sp_int ary_arg;                        /* ...the offset or the group size */
  unsigned char ary_kind;                /* ...SP_ENUM_ARY_* */
  sp_bool has_ary;                       /* ...set: ary is the Array */
  sp_bool ary_hash;                      /* ...or a Hash, read as the Array of its pairs */
  sp_bool ary_live;                      /* ...a walk's own copy, which reads the Array as it goes (sp_enum_ary_run) */
} sp_EnumStr;
/* e's fields past the Enumerator's: e->str_tail is set */
static inline sp_EnumStr *sp_enum_str(sp_Enumerator *e) {
  return (sp_EnumStr *)e;
}

enum { SP_ENUM_STR_CHAR, SP_ENUM_STR_LINE, SP_ENUM_STR_BYTE, SP_ENUM_STR_CODEPOINT, SP_ENUM_STR_GRAPHEME };
enum { SP_ENUM_DER_PAIRS, SP_ENUM_DER_SLICES, SP_ENUM_DER_CONS };
/* (the pairs, slices and windows of an Enumerator over an Array are laid
   out as a derived one's are, by sp_enum_der_items, so their kinds are the
   same numbers; has_ary tells the two apart) */
enum { SP_ENUM_ARY_PAIRS = SP_ENUM_DER_PAIRS, SP_ENUM_ARY_SLICES = SP_ENUM_DER_SLICES,
       SP_ENUM_ARY_CONS = SP_ENUM_DER_CONS, SP_ENUM_ARY_EACH, SP_ENUM_ARY_REV,
       SP_ENUM_ARY_BSEARCH, SP_ENUM_ARY_INDEX, SP_ENUM_ARY_KEY, SP_ENUM_ARY_VALUE };
/* An Enumerator over the Array arr (boxed) that reads it as it is walked:
   its items, laid out from the Array as the kind (SP_ENUM_ARY_*) lays them
   out (the offset or the group size arg), again whenever the Array has
   changed since (sp_enum_ary_walk), and a #next run reads the Array a step
   at a time (sp_enum_ary_pull) (lib/sp_enum_str.c) */
sp_Enumerator *sp_enum_ary_new(sp_RbVal arr, unsigned char kind, sp_int arg, const char *meth);
/* #next (peek: #peek) of an Enumerator with e->str_tail set: 1 and its item
   in *out when it is an each or reverse_each over an Array, 0 for the
   materialized paths to answer */
sp_bool sp_enum_ary_pull(sp_Enumerator *e, sp_bool peek, sp_RbVal *out);
/* ...the #size of one over an Array, from its length now */
sp_int sp_enum_ary_size(sp_Enumerator *e);
/* ...the Enumerator src a with_index over it answers with at the end of
   its #next run e */
sp_Enumerator *sp_enum_ary_run_source(sp_Enumerator *e, sp_Enumerator *src);
/* The items of an Enumerator over a String handle, or of one built on such
   an Enumerator, laid out again from the String as it is now
   (lib/sp_cold.c) */
void sp_enum_str_refill(sp_Enumerator *e);
/* Is e an Enumerator whose items are laid out at each walk's start? */
static inline sp_bool sp_enum_live(const sp_Enumerator *e) {
  return e && e->live;
}
/* The Enumerator a walk of e reads, from where it starts: e itself, or for
   a live one a copy holding the items laid out from the String as it is
   now, which a walk nested in this one (a #size, a #to_a, another walk)
   laying them out again leaves as they are (lib/sp_cold.c). */
sp_Enumerator *sp_enum_walk_copy(sp_Enumerator *e);
static inline sp_Enumerator *sp_enum_walk(sp_Enumerator *e) {
  if (SP_UNLIKELY(e && e->str_tail && !e->live)) e = sp_enum_ary_walk(e);
  return SP_UNLIKELY(sp_enum_live(e)) ? sp_enum_walk_copy(e) : e;
}
/* ...the byte at index i of a bytewise walk's String as it is now */
static inline sp_bool sp_enum_str_byte_at(sp_Enumerator *w, sp_int i, sp_RbVal *out) {
  sp_String *h = (sp_String *)sp_enum_str(w)->str_h;
  if (!h || i >= sp_String_length(h)) return FALSE;
  *out = sp_box_int((unsigned char)sp_String_cstr(h)[i]);
  return TRUE;
}
/* A copy of e (e->str_tail), its fields past the Enumerator's included
   (lib/sp_enum_str.c) */
sp_Enumerator *sp_enum_str_dup(sp_Enumerator *e);
/* #next (peek: #peek) of a live Enumerator from the materialized paths, at
   the end of its run's items or without them; #next with a bytewise run's
   step first; its #rewind; its #size (lib/sp_enum_str.c) */
sp_RbVal sp_enum_live_step(sp_Enumerator *e, sp_bool peek);
sp_RbVal sp_enum_live_next(sp_Enumerator *e);
void sp_enum_live_rewind(sp_Enumerator *e);
sp_RbVal sp_enum_live_size(sp_Enumerator *e);
/* An Enumerator built on e (live: sp_enum_live) by with_index(arg)
   (SP_ENUM_DER_PAIRS), each_slice(arg) or each_cons(arg) (lib/sp_cold.c) */
sp_Enumerator *sp_enum_derive(sp_Enumerator *e, unsigned char kind, sp_int arg);

/* A blockless call on a String Range's member Array stands for the Range's own
   (desugar_str_range_methods); the Enumerator it answers has no size. */
static inline sp_Enumerator *sp_enum_size_nil(sp_Enumerator *e) {
  if (e) e->size_nil = TRUE;
  return e;
}

sp_Enumerator *sp_enum_sizeless_copy(sp_Enumerator *e, sp_RbVal ifnone);
sp_Enumerator *sp_enum_sized(sp_Enumerator *e, sp_RbVal block);
sp_RbVal sp_poly_enum_sized(sp_RbVal e, sp_RbVal block);
sp_bool sp_enum_meth_sizeless(const sp_Enumerator *e);
/* What a cycle over a program object is long, made of the size s of the object (lib/sp_poly_cold.c) */
sp_RbVal sp_enum_own_size(sp_Enumerator *e);
/* e, a blockless walk of v (a program object with a size, or a Range whose class has an #each of its own), has v's size,
   or the count of v's windows for each_slice and each_cons */
sp_Enumerator *sp_enum_own(sp_Enumerator *e, sp_RbVal v);
sp_Enumerator *sp_enum_own_windows(sp_Enumerator *e, sp_RbVal v, sp_int n, sp_bool cons);
sp_RbVal sp_enum_owner_size(sp_RbVal v);
sp_RbVal sp_enum_window_count(sp_RbVal z, sp_int n, sp_bool cons);   /* lib/sp_cold.c */
sp_RbVal sp_enum_cycle_size(sp_RbVal s, sp_RbVal n);
/* An Enumerator built on `e` (with_index, each_slice, cycle, ...) has the size
   its source has: unknown, when the source's is. */
static inline sp_Enumerator *sp_enum_inherit_size(sp_Enumerator *r, const sp_Enumerator *e) {
  if (e && (e->size_nil || sp_enum_meth_sizeless(e))) r->size_nil = TRUE;
  if (e && e->size_own == 3) sp_enum_own(r, e->size);
  else if (e && e->size_own) r->size_own = 2;
  return r;
}

/* What a whole walk of e's source answers: the source, but for an OpenStruct's
   each_pair, which walks the member table and answers the OpenStruct its
   label names (sp_enum_set_insp). */
static inline sp_RbVal sp_enum_source_answer(const sp_Enumerator *e) {
  if (e->insp_meth && e->insp_src.tag == SP_TAG_OBJ && e->insp_src.cls_id == SP_BUILTIN_OPENSTRUCT) return e->insp_src;
  return e->source;
}

#endif
