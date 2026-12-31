/* sp_types.h -- core value-type definitions split out of spinel_rt.h.
 *
 * Holds the primitive typedefs, the small leaf value structs, the GC
 * header, and the typed array / non-poly hash structs. Both
 * spinel_rt.h (which includes this near the top) and libspinel_rt.a
 * sources can include it to see the layouts without pulling in the
 * header's static/inline function bodies. Pure type/macro definitions
 * only (plus the sp_oint / sp_ofloat constructors, which are the types'
 * literals) -- no other function definitions, no global state.
 *
 * Reorganisation step toward slimming spinel_rt.h; sp_RbVal, the poly
 * containers, and the conditional Proc/Fiber/etc. types still live in
 * spinel_rt.h pending a later pass.
 */
#ifndef SP_TYPES_H
#define SP_TYPES_H

#ifdef __APPLE__
/* _DARWIN_C_SOURCE re-enables Darwin extensions (MAP_ANON, used by the fiber
   stack mmap in sp_fiber.c) that a strict POSIX build would otherwise hide.
   Define it here -- the lowest shared base header -- so every TU that pulls
   sp_types.h in sets it before the first system header.
   No _XOPEN_SOURCE / -Wdeprecated-declarations gate is needed: the portable
   asm context switch runs on every Darwin arch (x86_64 / arm64), so the only
   <ucontext.h> include (sp_fiber_ctx.h's non-asm fallback) is never compiled
   there, and PR #1563 removed the stale unconditional include from
   spinel_rt.h. */
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1
#endif
#endif

#include "sp_compat.h"   /* the GNU extensions behind macros; first, it sets them all */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <float.h>   /* DBL_MAX / DBL_MIN / DBL_EPSILON for Float::* constants */

#include "sp_setjmp.h"   /* the platform's setjmp/longjmp, or the abort stand-ins */

/* Per-worker storage under true parallelism. In the -DSP_THREADS runtime
   variant (and the generated TU when the program uses threads, compiled with
   the same define) the per-thread execution state -- the GC root stack, the
   current fiber, the match registers -- is thread-local so each OS worker keeps
   its own. The single-threaded build leaves these plain globals, byte-identical
   to before. Both sides must agree on the storage class, so SP_TLS lives in
   this shared base header. */
#ifdef SP_THREADS
# ifdef SP_NO_THREAD_LOCAL
#  error "spinel: the threaded runtime (SP_THREADS) needs thread-local storage"
# endif
# define SP_TLS SP_THREAD_LOCAL
#else
# define SP_TLS
#endif

/* The runtime's big zero-filled tables (the GC root stack and the
   remembered and pinned sets, the exception and catch stacks, the
   allocation statistics) go in a zero-fill section of their own, each
   starting on a page. Left among the small globals, every page they shared
   with one was dirtied by a write to that global: a program that never
   used a table still had its first and last page in its footprint, and a
   forked worker copied them. Apart, the small globals pack onto a few pages
   and a table's untouched pages stay clean. Zero-fill, so the binary does
   not grow. SP_TLS_BIG is the same for a table that is per-worker
   (SP_TLS): thread-local storage has its own section, so it applies only
   where SP_TLS is empty. Only hosted targets with virtual memory: on a
   board (the newlib builds) there are no pages to keep clean, and the
   alignment would only pad scarce RAM. */
#if defined(__APPLE__) && defined(__MACH__)
# define SP_BIG_BSS __attribute__((section("__DATA,__sp_big,zerofill"), aligned(16384)))
#elif defined(__ELF__) && !defined(SP_NEWLIB_CONFIG_H) && \
      (defined(__linux__) || defined(__FreeBSD__) || defined(__NetBSD__) || \
       defined(__OpenBSD__) || defined(__DragonFly__) || defined(__sun))
# define SP_BIG_BSS __attribute__((section(".bss.sp_big"), aligned(4096)))
#else
# define SP_BIG_BSS
#endif
#ifdef SP_THREADS
# define SP_TLS_BIG SP_TLS
#else
# define SP_TLS_BIG SP_BIG_BSS
#endif

/* Worker identity, shared by the allocators (per-worker string/object heaps) and
   the scheduler that owns it. In the base header so sp_gc.h's SP_GC_HEAP_PUSH --
   included ahead of sp_alloc.h -- can index the per-worker object heap. */
#ifdef SP_THREADS
# ifndef SP_MAX_WORKERS
#  define SP_MAX_WORKERS 256
# endif
#ifndef SP_TLS_GROUP
extern SP_TLS int sp_worker_id;      /* this OS worker's slot (0 = main); sp_sched.c */
#endif
extern int sp_active_workers;        /* live worker count; sp_sched.c */
#endif

/* Branch-hint / hot-cold attributes (SP_LIKELY, SP_UNLIKELY, SP_COLD,
   SP_NOINLINE, SP_INLINE, SP_NORETURN) live in sp_compat.h. Static
   approximation of PGO: marking rare paths (raise, dispatch fallbacks) cold
   lets the C compiler split them out of the hot path's i-cache footprint. */

/* sp_int follows pointer width (decided at compile time via intptr_t):
   int64_t on 64-bit hosts -- PCs, no behavior change -- and int32_t on
   32-bit embedded targets, where it gives native-word arithmetic, half
   the memory for every integer/array/hash slot, and a pointer-width
   sp_RbVal union. The two paths differ only in that the 32-bit build
   overflows / narrows foreign 64-bit values (e.g. Time#to_i) at
   INT32 limits; see the overflow-mode handling. */
#if INTPTR_MAX == INT64_MAX
#elif INTPTR_MAX == INT32_MAX
#else
#error "spinel: unsupported intptr_t width (need 32- or 64-bit)"
#endif
typedef intptr_t sp_int;

/* Two ways per bucket: a scan loop reading one string while measuring another
   (a CSV parser walking the input and its field buffer) collided on every
   character with a direct-mapped table and rescanned both strings each time. */
#define SP_STR_LCACHE_BITS 6
#define SP_STR_LCACHE_WAYS 2
#define SP_STR_LCACHE_SIZE ((1u << SP_STR_LCACHE_BITS) * SP_STR_LCACHE_WAYS)
struct sp_str_lcache_entry {
  const char *s;
  size_t byte_len;
  sp_int char_len;
#ifdef SP_THREADS
  uintptr_t mut_epoch;  /* sp_str_fe_mut_epoch snapshot for 0xfe entries */
  uint32_t hdr_tag;     /* for 0xfd: BINARY | GEN; for 0xfe: BINARY */
  unsigned char marker; /* marker byte at insert time */
#endif
};

/* macOS has no initial-exec thread-local model: every use of a thread-local variable's address is a call through its
   descriptor (_tlv_get_addr), one for each variable a function touches. The ones the allocator, the root stack, the
   String and Hash paths and a raise and its rescue read are therefore the members of one variable there, and a
   function that uses several of them asks for one address. Elsewhere they stay variables of their own, a register
   and a constant away. The scalars are first, within reach of a load's immediate offset, and the big tables last.
   All of it is zero at the start, so that it takes no room in the binary: a variable that starts otherwise
   (sp_unwind_target, sp_last_exc_cls) stays out. */
#if defined(SP_THREADS) && defined(__APPLE__) && defined(__MACH__)
# define SP_TLS_GROUP 1
# ifndef SP_GC_STACK_MAX
#  define SP_GC_STACK_MAX 65536   /* as in sp_gc.h */
# endif
# ifndef SP_EXC_STACK_MAX
#  define SP_EXC_STACK_MAX 1024     /* as in sp_exc_ctx.h, with the next */
# endif
# ifndef SP_CATCH_STACK_MAX
#  define SP_CATCH_STACK_MAX 1024
# endif
struct sp_gc_hdr;
struct sp_Fiber;
struct sp_poly_recur_frame;
struct sp_proc_home;
struct sp_raise_site_s;
struct sp_tls_group {
  int worker_id;
  int gc_in_sweeper;
  int gc_nroots;
  int poly_recur_top;
  struct sp_poly_recur_frame *poly_recur_stack;
  struct sp_Fiber *fiber_current;
  char *thread_stack_lo, *thread_stack_hi;
  unsigned long slab_frees;
  struct sp_gc_hdr *polyarr_pool_head;
  long polyarr_pool_count;
  /* the handler stacks and what a raise carries (lib/sp_exc.c, spinel_rt.h) */
  volatile int exc_top;
  int rescue_sp;
  int unwind_kind;
  int unwind_exc_top;
  volatile int catch_top;
  volatile int brk_top;
  int bt_keep;
  int reraise_continues;
  int explicit_cause_set;
  int exc_user_raise;
  int at_exit_inherited;
  void *pending_exc_obj;
  void *pending_cause;
  void *inflight_cause;
  void *explicit_cause;
  void *re_frame_top;
  void (*re_unwind_hook)(int to_catch, int idx);
  void (*re_unwind_to_hook)(void *top);
  struct sp_proc_home *unwind_home;
  struct sp_proc_home *proc_ret_head;
  const struct sp_raise_site_s *raise_site;
  const struct sp_raise_site_s *raise_last_site;
  jmp_buf *brk_stack;
  sp_int *brk_serial;
  int *brk_exc_top;
  int *brk_recur_mark;
  void **brk_re_top;
  struct sp_str_lcache_entry str_lcache[SP_STR_LCACHE_SIZE];
  int exc_rootmark[SP_EXC_STACK_MAX];
  int rescue_mark[SP_EXC_STACK_MAX];
  int poly_recur_mark[SP_EXC_STACK_MAX];
  const char *exc_msg[SP_EXC_STACK_MAX];
  const char *exc_cls[SP_EXC_STACK_MAX];
  void *exc_obj[SP_EXC_STACK_MAX];
  void *exc_handling[SP_EXC_STACK_MAX];
  int catch_exc_top[SP_CATCH_STACK_MAX];
  int catch_rootmark[SP_CATCH_STACK_MAX];
  int catch_recur_mark[SP_CATCH_STACK_MAX];
  int catch_brk_top[SP_CATCH_STACK_MAX];
  unsigned char catch_tag_kind[SP_CATCH_STACK_MAX];
  const char *catch_tag[SP_CATCH_STACK_MAX];
  jmp_buf exc_stack[SP_EXC_STACK_MAX];
  jmp_buf catch_stack[SP_CATCH_STACK_MAX];
  void **gc_roots[SP_GC_STACK_MAX];
};
extern SP_TLS struct sp_tls_group sp_tls_group;   /* sp_gc.c */
# define sp_worker_id         (sp_tls_group.worker_id)
# define sp_gc_in_sweeper     (sp_tls_group.gc_in_sweeper)
# define sp_gc_nroots         (sp_tls_group.gc_nroots)
# define sp_poly_recur_top    (sp_tls_group.poly_recur_top)
# define sp_poly_recur_stack  (sp_tls_group.poly_recur_stack)
# define sp_fiber_current     (sp_tls_group.fiber_current)
# define sp_thread_stack_lo   (sp_tls_group.thread_stack_lo)
# define sp_thread_stack_hi   (sp_tls_group.thread_stack_hi)
# define sp_slab_frees        (sp_tls_group.slab_frees)
# define sp_polyarr_pool_head (sp_tls_group.polyarr_pool_head)
# define sp_polyarr_pool_count (sp_tls_group.polyarr_pool_count)
# define sp_str_lcache        (sp_tls_group.str_lcache)
# define sp_gc_roots          (sp_tls_group.gc_roots)
# define sp_exc_top             (sp_tls_group.exc_top)
# define sp_rescue_sp           (sp_tls_group.rescue_sp)
# define sp_unwind_kind         (sp_tls_group.unwind_kind)
# define sp_unwind_exc_top      (sp_tls_group.unwind_exc_top)
# define sp_catch_top           (sp_tls_group.catch_top)
# define sp_brk_top             (sp_tls_group.brk_top)
# define sp_bt_keep             (sp_tls_group.bt_keep)
# define sp_reraise_continues   (sp_tls_group.reraise_continues)
# define sp_explicit_cause_set  (sp_tls_group.explicit_cause_set)
# define sp_exc_user_raise      (sp_tls_group.exc_user_raise)
# define sp_at_exit_inherited   (sp_tls_group.at_exit_inherited)
# define sp_pending_exc_obj     (sp_tls_group.pending_exc_obj)
# define sp_pending_cause       (sp_tls_group.pending_cause)
# define sp_inflight_cause      (sp_tls_group.inflight_cause)
# define sp_explicit_cause      (sp_tls_group.explicit_cause)
# define sp_re_frame_top        (sp_tls_group.re_frame_top)
# define sp_re_unwind_hook      (sp_tls_group.re_unwind_hook)
# define sp_re_unwind_to_hook   (sp_tls_group.re_unwind_to_hook)
# define sp_unwind_home         (sp_tls_group.unwind_home)
# define sp_proc_ret_head       (sp_tls_group.proc_ret_head)
# define sp_raise_site          (sp_tls_group.raise_site)
# define sp_raise_last_site     (sp_tls_group.raise_last_site)
# define sp_brk_stack           (sp_tls_group.brk_stack)
# define sp_brk_serial          (sp_tls_group.brk_serial)
# define sp_brk_exc_top         (sp_tls_group.brk_exc_top)
# define sp_brk_recur_mark      (sp_tls_group.brk_recur_mark)
# define sp_brk_re_top          (sp_tls_group.brk_re_top)
# define sp_exc_rootmark        (sp_tls_group.exc_rootmark)
# define sp_rescue_mark         (sp_tls_group.rescue_mark)
# define sp_poly_recur_mark     (sp_tls_group.poly_recur_mark)
# define sp_exc_msg             (sp_tls_group.exc_msg)
# define sp_exc_cls             (sp_tls_group.exc_cls)
# define sp_exc_obj             (sp_tls_group.exc_obj)
# define sp_exc_handling        (sp_tls_group.exc_handling)
# define sp_catch_exc_top       (sp_tls_group.catch_exc_top)
# define sp_catch_rootmark      (sp_tls_group.catch_rootmark)
# define sp_catch_recur_mark    (sp_tls_group.catch_recur_mark)
# define sp_catch_brk_top       (sp_tls_group.catch_brk_top)
# define sp_catch_tag_kind      (sp_tls_group.catch_tag_kind)
# define sp_catch_tag           (sp_tls_group.catch_tag)
# define sp_exc_stack           (sp_tls_group.exc_stack)
# define sp_catch_stack         (sp_tls_group.catch_stack)
#endif
/* What a Float is: double, as in CRuby, or with SP_USE_FLOAT32 float, as mruby's MRB_USE_FLOAT32
   makes it, for a target whose FPU has single precision only. The runtime is written in sp_float,
   and the generated code spells a Float literal (SP_FLT(0.5)) and the constants of Float and Math
   as below, so that this is the one place that decides. With double they are the literal itself
   and the C constants of double, and the C is as it was. (The C constants are read where they are
   used, after <float.h> and <math.h>.) */
#if SP_USE_FLOAT32
typedef float sp_float;
#define SP_FLT(x) x##f
#define SP_FLT_MAX FLT_MAX
#define SP_FLT_MIN FLT_MIN
#define SP_FLT_EPSILON FLT_EPSILON
#define SP_FLT_INFINITY (1.0f/0.0f)
#define SP_FLT_DIG FLT_DIG
#define SP_FLT_MANT_DIG FLT_MANT_DIG
#define SP_FLT_MAX_EXP FLT_MAX_EXP
#define SP_FLT_MIN_EXP FLT_MIN_EXP
#define SP_FLT_MAX_10_EXP FLT_MAX_10_EXP
#define SP_FLT_MIN_10_EXP FLT_MIN_10_EXP
#define SP_FLT_PI ((float)M_PI)
#define SP_FLT_E ((float)M_E)
/* a Float's bits in a uint64_t, for a hash: the float's 4 bytes, zero above them */
#define SP_FLT_BITS(dst, f) do { (dst) = 0; memcpy(&(dst), &(f), sizeof(f)); } while (0)
#else
typedef double sp_float;
#define SP_FLT(x) x
#define SP_FLT_MAX DBL_MAX
#define SP_FLT_MIN DBL_MIN
#define SP_FLT_EPSILON DBL_EPSILON
#define SP_FLT_INFINITY (1.0/0.0)
#define SP_FLT_DIG DBL_DIG
#define SP_FLT_MANT_DIG DBL_MANT_DIG
#define SP_FLT_MAX_EXP DBL_MAX_EXP
#define SP_FLT_MIN_EXP DBL_MIN_EXP
#define SP_FLT_MAX_10_EXP DBL_MAX_10_EXP
#define SP_FLT_MIN_10_EXP DBL_MIN_10_EXP
#define SP_FLT_PI M_PI
#define SP_FLT_E M_E
#define SP_FLT_BITS(dst, f) memcpy(&(dst), &(f), sizeof(dst))
#endif
typedef bool sp_bool;

/* CRuby's nil.object_id, false.object_id and true.object_id. */
#define SP_NIL_OBJECT_ID 4
#define SP_FALSE_OBJECT_ID 0
#define SP_TRUE_OBJECT_ID 20
/* A Symbol's object_id: its interned id * 16 + 12, low bits no other
   kind's id has (CRuby tags a static Symbol's likewise). Every one is
   even (no Integer's 2n+1), 4 mod 8 (no 8-aligned heap object's address,
   no false's 0) and 12 mod 16 (no nil's 4, no true's 20), and two
   Symbols' differ. The id is a non-negative index, so a 32-bit sp_int
   holds 2**27 Symbols' ids. */
#define SP_SYM_OBJECT_ID(id) ((sp_int)(id) * 16 + 12)

/* A nullable Integer or Float in flight (a local, a parameter, a return, a
   temp, a container read that can miss): the value and its nil live side by
   side. No bit pattern of sp_int or sp_float means nil -- -2**63 and every
   NaN payload are ordinary values in every --int-overflow mode. A slot that
   holds many of them (an Integer Array, an ivar set) keeps the nil beside
   the values as a bit (nilbits below) rather than widening each one.
   `nil` is 0 or 1; `v` is 0 / 0.0 when nil is set, so a zero-initialized
   pair is the Integer 0, not nil. */
typedef struct { sp_int   v; sp_bool nil; } sp_oint;
typedef struct { sp_float v; sp_bool nil; } sp_ofloat;
static inline sp_oint   sp_oint_of(sp_int v)     { sp_oint o = { v, 0 }; return o; }
static inline sp_oint   sp_oint_nil(void)        { sp_oint o = { 0, 1 }; return o; }
static inline sp_ofloat sp_ofloat_of(sp_float v) { sp_ofloat o = { v, 0 }; return o; }
static inline sp_ofloat sp_ofloat_nil(void)      { sp_ofloat o = { 0.0, 1 }; return o; }
/* The constant forms, for a file-scope initializer (a static ivar, a global). */
#define SP_OINT_OF(v)   { (v), 0 }
#define SP_OINT_NIL     { 0, 1 }
#define SP_OFLOAT_OF(v) { (v), 0 }
#define SP_OFLOAT_NIL   { 0.0, 1 }
/* The nil of an Integer out of a Float slot and back: the value converts, the
   nil carries. */
static inline sp_ofloat sp_oint_to_ofloat(sp_oint o) { sp_ofloat r = { o.nil ? 0.0 : (sp_float)o.v, o.nil }; return r; }

/* sp_sym is defined per-program in emit_sym_runtime, but poly helpers
   below need to reference it by forward declaration. */
typedef sp_int sp_sym;

#ifndef TRUE
#define TRUE true
#endif
#ifndef FALSE
#define FALSE false
#endif

/* ---- Leaf value structs ---- */
/* `step` carries the iteration direction/stride for the enumerator forms that a
   plain ascending range cannot express: n.downto(m) is {first:n,last:m,step:-1}.
   A zero step (every range built by the literal `a..b` / sp_range_new path) is
   treated as +1, so existing constructions need no change. */
/* An Integer begin with a Float end, (1..2.5): CRuby iterates it from the
   Integer, so first / last / excl are the bounds of that walk (1..2), and the
   end as written is kept beside them -- fe 1 for an inclusive Float end, 2
   for an excluded one, fend its value; fe 0 (every other range, and the
   zero-initialized one) has none. Read through sp_range_end_* (sp_range.h).
   All three Range kinds default to frozen; dup sets their unfrozen flag.
   Store it beside a byte-sized flag (fe 0..2, omitted 0..63, excl 0..1)
   in the existing trailing word, keeping the by-value layouts the same size. */
/* An Integer Range's open sides are the flags `nobeg` / `noend` (a beginless
   `..5`, an endless `1..`), not a pattern of the bound: a begin of exactly
   -2**63 is a begin. An open side still STORES the extreme bound
   (SP_RANGE_NO_BEGIN / SP_RANGE_NO_END) so a walk that clamps against the
   bounds reads the same number it always did; only the flag says whether
   the side is there. */
typedef struct{sp_int first;sp_int last;sp_int excl;sp_int step;sp_float fend;unsigned char fe;unsigned char unfrozen;unsigned char nobeg;unsigned char noend;}sp_Range;
#define SP_RANGE_NO_BEGIN ((sp_int)INTPTR_MIN)
#define SP_RANGE_NO_END   ((sp_int)INTPTR_MAX)
/* A Float range (1.0..3.0): endpoints kept as sp_float so cover?/include?/begin/
   end are exact (an int-backed sp_Range truncated them). Iteration is a TypeError
   in Ruby (only #step traverses a Float range), so no step/iteration state here.
   beginless/endless ends use -HUGE_VAL / +HUGE_VAL. */
/* `omitted` records which bound was WRITTEN as absent (`(..5.0)`, `(1.0..)`),
   as opposed to an explicit infinity (`1..Float::INFINITY`): both are +/-HUGE_VAL
   in the value, and only #inspect / #to_s tell them apart -- CRuby prints
   "1.0.." for the first and "1.0..Infinity" for the second (#3670).
   bit 1 = begin omitted, bit 2 = end omitted. */
typedef struct{sp_float first;sp_float last;sp_int excl;unsigned char omitted;unsigned char unfrozen;}sp_FloatRange;
#define SP_FRANGE_NO_BEGIN 1
#define SP_FRANGE_NO_END   2
/* A mixed literal (1.5..5) is a Float range whose END was written as an
   Integer -- and CRuby renders each endpoint as the user wrote it. The bits
   record that, so #inspect prints "1.5..5" rather than "1.5..5.0" (#3896). */
#define SP_FRANGE_INT_BEGIN 4
#define SP_FRANGE_INT_END   8
/* A String range ("a".."e"): endpoints kept as GC-managed strings so #begin,
   #end, #to_s and #inspect answer as Ruby does. Every traversal (each/to_a/
   include?/...) materializes the element array through
   sp_StrArray_from_string_range, which is how the range behaved before it was
   a value of its own. */
/* A nullable handle for each Range endpoint. Symbol ranges retain the
   frozen String names of the Symbols and publish Symbols to Ruby. */
typedef struct {
  struct sp_String_s *first;
  struct sp_String_s *last;
  unsigned char excl, unfrozen, sym;
} sp_StrRange;
/* A class value. `name`, when non-NULL, is a rodata class name carried by a
   class whose cls_id table entry may not exist (an exception's class -- the
   Errno:: family and many builtin error classes have no assigned cls_id). It
   takes precedence over cls_id for to_s / boxing / equality. */
typedef struct{sp_int cls_id;const char *name;}sp_Class;
/* The nil-class sentinel: a TY_CLASS value can be nil (BasicObject#superclass),
   carried in-band via a reserved cls_id with no name (a spare pattern of the
   class-id space; Integer and Float have no spare pattern, hence sp_oint /
   sp_ofloat above). It is distinct from every real class id
   (user >= 0, builtins -100..-146, SP_CLASS_BY_NAME 0x7F000000). It MUST stay
   negative: the class-chain walks route a non-negative cls_id to the user-class
   table (`cur.cls_id>=0 ? sp_class_superclass : sp_builtin_superclass`), so a
   positive sentinel would be looked up as a user class. */
#define SP_CLASS_NIL_ID ((sp_int)-900)
#define sp_class_nil_p(c) ((c).name == NULL && (c).cls_id == SP_CLASS_NIL_ID)
#define SP_CLASS_NIL ((sp_Class){SP_CLASS_NIL_ID, NULL})
/* The singleton class of class id `id` (`Foo.singleton_class`, self in a
   `class << Foo` body): the id moved past every real one, a user class's up
   by SP_SCLASS_OFF and a builtin's down by it, so it stays clear of
   SP_CLASS_NIL_ID and SP_CLASS_BY_NAME and fits a 32-bit sp_int. A class
   made at run time (sp_rtclass.h, ids 2..3 * SP_SCLASS_OFF) has its
   singleton class up by the same offset, past every record. */
#define SP_SCLASS_OFF ((sp_int)1 << 20)
#define sp_sclass_id(id) ((id) >= 0 ? (id) + SP_SCLASS_OFF : (id) - SP_SCLASS_OFF)
#define sp_sclass_id_p(id) (((id) >= SP_SCLASS_OFF && (id) < 2 * SP_SCLASS_OFF) || \
                            ((id) >= 3 * SP_SCLASS_OFF && (id) < 4 * SP_SCLASS_OFF) || \
                            ((id) <= -SP_SCLASS_OFF && (id) > -2 * SP_SCLASS_OFF))
#define sp_sclass_base_id(id) ((id) >= 0 ? (id) - SP_SCLASS_OFF : (id) + SP_SCLASS_OFF)
#define sp_class_sclass_p(c) ((c).name == NULL && sp_sclass_id_p((c).cls_id))
/* A class known only by name (see sp_box_class_name in sp_alloc.h): marks a
   boxed SP_TAG_CLASS value whose v.s carries the name instead of a resolved
   cls_id. */
#define SP_CLASS_BY_NAME 0x7F000000
typedef struct{sp_int num;sp_int den;}sp_Rational;
/* A Complex holds each part as CRuby does: an Integer, a Float or a
   Rational, which fl says (a Float part SP_CPLX_RE_F / SP_CPLX_IM_F, a
   Rational one SP_CPLX_RE_R / SP_CPLX_IM_R, an Integer neither). An
   Integer or Rational part is exact in sp_int, as a Rational is: a part
   that leaves it raises RangeError. Zero-init is (0+0i) with Integer
   parts. Build a Complex and read its parts through the functions below:
   the arithmetic is in lib/sp_format.c. */
typedef union{sp_int i;sp_float f;sp_Rational r;}sp_CplxPart;
/* (a Rational part keeps its numerator in the word and its denominator
   after the two words, so a Complex of Floats is two plain words, copied
   and stored as two doubles are; fl is a whole word, stored and copied as
   one, not a byte read back in a word) */
typedef union{sp_int i;sp_float f;}sp_CplxWord;
typedef struct{sp_CplxWord re;sp_CplxWord im;sp_int re_den;sp_int im_den;sp_int fl;}sp_Complex;
#define SP_CPLX_RE_F 1
#define SP_CPLX_IM_F 2
#define SP_CPLX_RE_R 4
#define SP_CPLX_IM_R 8
sp_float sp_rational_to_f(sp_Rational a);   /* lib/sp_format.c */
/* A part's value as a Float, whatever its kind (bits: its F and R bits) */
static inline sp_float sp_cplx_part_f(sp_CplxWord w, sp_int den, unsigned fbit, unsigned rbit, unsigned fl) {
  if (fl & fbit) return w.f;
  if (fl & rbit) { sp_Rational r; r.num = w.i; r.den = den; return sp_rational_to_f(r); }
  return (sp_float)w.i;
}
/* A part as a union of its kinds (a Rational one whole; a Float one by its
   own member, as sp_int may be narrower than sp_float) */
static inline sp_CplxPart sp_complex_re_part(sp_Complex c) {
  sp_CplxPart p;
  if (c.fl & SP_CPLX_RE_F) p.f = c.re.f;
  else { p.r.num = c.re.i; p.r.den = c.re_den; }
  return p;
}
static inline sp_CplxPart sp_complex_im_part(sp_Complex c) {
  sp_CplxPart p;
  if (c.fl & SP_CPLX_IM_F) p.f = c.im.f;
  else { p.r.num = c.im.i; p.r.den = c.im_den; }
  return p;
}
/* The one place a Complex is made from its parts (lib/sp_format.c): an
   Integer or Rational part is checked against sp_int there */
sp_Complex sp_complex_parts(sp_CplxPart re, sp_CplxPart im, unsigned fl);
/* A Complex of two Floats-or-Integers given as Floats: a part fl does not
   mark Float is an Integer, which must be a whole value in sp_int
   (RangeError past it; a fractional one is kept as the Float it is) */
sp_Complex sp_complex_new_chk(sp_float re, sp_float im, unsigned fl);   /* lib/sp_format.c */
static inline sp_Complex sp_complex_ii(sp_int re, sp_int im) { sp_Complex c; c.re.i = re; c.im.i = im; c.fl = 0; return c; }
static inline sp_Complex sp_complex_ff(sp_float re, sp_float im) { sp_Complex c; c.re.f = re; c.im.f = im; c.fl = SP_CPLX_RE_F | SP_CPLX_IM_F; return c; }
/* A Complex from two values given as Floats, fl naming the parts that are
   Floats; a part not named is the Integer it holds (RangeError past sp_int) */
static inline sp_Complex sp_complex_new(sp_float re, sp_float im, unsigned fl) {
  if ((fl & (SP_CPLX_RE_F | SP_CPLX_IM_F)) == (SP_CPLX_RE_F | SP_CPLX_IM_F)) return sp_complex_ff(re, im);
  if ((fl & (SP_CPLX_RE_F | SP_CPLX_IM_F)) == SP_CPLX_RE_F && im == 0) { sp_Complex c = sp_complex_ff(re, 0); c.im.i = 0; c.fl = SP_CPLX_RE_F; return c; }
  return sp_complex_new_chk(re, im, fl);
}
/* Complex(a.real, b.real), each part its kind */
static inline sp_Complex sp_complex_join(sp_Complex a, sp_Complex b) {
  sp_Complex c;
  c.re = a.re; c.im = b.re; c.re_den = a.re_den; c.im_den = b.re_den;
  c.fl = (unsigned char)((a.fl & (SP_CPLX_RE_F | SP_CPLX_RE_R)) | ((b.fl & (SP_CPLX_RE_F | SP_CPLX_RE_R)) << 1));
  return c;
}
static inline sp_float sp_complex_re_f(sp_Complex c) { return sp_cplx_part_f(c.re, c.re_den, SP_CPLX_RE_F, SP_CPLX_RE_R, c.fl); }
static inline sp_float sp_complex_im_f(sp_Complex c) { return sp_cplx_part_f(c.im, c.im_den, SP_CPLX_IM_F, SP_CPLX_IM_R, c.fl); }
static inline int sp_complex_re_is_f(sp_Complex c) { return (c.fl & SP_CPLX_RE_F) != 0; }
static inline int sp_complex_im_is_f(sp_Complex c) { return (c.fl & SP_CPLX_IM_F) != 0; }
static inline int sp_complex_re_is_r(sp_Complex c) { return (c.fl & SP_CPLX_RE_R) != 0; }
static inline int sp_complex_im_is_r(sp_Complex c) { return (c.fl & SP_CPLX_IM_R) != 0; }
/* an Integer part (neither bit) */
static inline int sp_complex_re_is_i(sp_Complex c) { return !(c.fl & (SP_CPLX_RE_F | SP_CPLX_RE_R)); }
static inline int sp_complex_im_is_i(sp_Complex c) { return !(c.fl & (SP_CPLX_IM_F | SP_CPLX_IM_R)); }
typedef struct{const char *name;}sp_Encoding;

/* ---- GC headers ---- */
/* `marked` is a mark-generation STAMP, not a boolean: an object is live in
   the current collection iff marked == sp_gc_mark_gen. Bumping the generation
   at collect entry unmarks the whole heap in O(1), removing the two
   full-list walks (old unmark + minor re-mark) that made every minor
   collection O(live) even when the live set was untouched. 0 never equals a
   generation (the counter skips it), so freshly-calloc'd headers are unmarked. */
typedef struct sp_gc_hdr { struct sp_gc_hdr *next; void (*finalize)(void *); void (*scan)(void *); size_t size; unsigned marked : 27; unsigned frozen : 1; unsigned pinned : 1;
   /* `old` says the object has survived a sweep and lives on the old list, so
      a reference stored into it may point at a younger object a minor mark
      would not reach on its own; `dirty` says it is already on the remembered
      set, so the write barrier's push happens once per collection rather than
      once per store. `marked` gives up a bit for them: it is a wrapping
      generation counter whose wrap path re-clears every stamp, and 2^27
      collections between wraps is far past anything real.

      `pinned` says the object is on sp_gc_pinned, the STICKY half of the
      remembered set. `dirty` records a store the barrier saw and is cleared
      every cycle; `pinned` records a holder whose stores the barrier cannot
      see at all, so it is never cleared while the object lives. The one
      producer is a by-reference String parameter: the callee stores through a
      cell it cannot name the owner of, and the owner is only nameable at the
      lending call site, which is BEFORE the store rather than after (#4391).

      `aged` says the object has already survived one minor cycle while young.
      A survivor is promoted on its SECOND survival, not its first: an object
      that dies within a cycle or two of its birth then dies young, where the
      next minor frees it, instead of being promoted to sit in the old
      generation until a full cycle -- promoted garbage was a third of an
      interpreter's heap and a third of its wall. */
   unsigned old : 1; unsigned dirty : 1; unsigned aged : 1; void (*recycle)(struct sp_gc_hdr *); } sp_gc_hdr;
/* Byte length and the encoding and ASCII hints fit in two 32-bit words.
   The last word caches the FNV hash or carries a retired payload's GC
   stamp. Mutation clears the cached hash. */
typedef struct sp_str_hdr { struct sp_str_hdr *next; uint32_t size; uint32_t len; uint64_t hash; } sp_str_hdr;
/* The marker: the byte in front of a String's bytes (s[-1]). It says what
   storage the bytes are in and whether an sp_str_hdr stands before it
   (sp_str_marker_has_hdr: every one but STATIC). docs/internals/gc.md,
   "Marker bytes", says what the collector does at each.
     STATIC       bytes with no header, never collected: a literal the
                  generated unit or the runtime spells "\xff" "text", the
                  one-byte table, a name the runtime copies and keeps. A
                  static object that is no String has the same byte in
                  front of it (SP_STATIC_GUARD, sp_gc.h)
     STATIC_HDR   static bytes with a header: the one-byte tables that
                  carry a length and an encoding
     HEAP         heap bytes with a header: a new String a builtin answers
     HEAP_FROZEN  the same, frozen by the runtime and collected as HEAP is
                  (an ENV value, an ARGV element, an exception's message)
     PAYLOAD      the current payload of a String handle, whose header's
                  `next` names the handle. Frozen when its handle is
     RETIRED      a payload its handle replaced, kept while a view reads it
     FROZEN       frozen bytes with a header: a frozen literal, a Symbol's
                  name, and a HEAP String `freeze` froze
   The values are fixed. The generated unit writes 0xff and 0xf1 into its
   literals, and the three tests asserted below read several markers in
   one compare. */
#define SP_STR_MARKER_STATIC      0xff
#define SP_STR_MARKER_HEAP        0xfe
#define SP_STR_MARKER_PAYLOAD     0xfd
#define SP_STR_MARKER_STATIC_HDR  0xfb
#define SP_STR_MARKER_HEAP_FROZEN 0xfa
#define SP_STR_MARKER_RETIRED     0xf9
#define SP_STR_MARKER_FROZEN      0xf1
_Static_assert((SP_STR_MARKER_HEAP_FROZEN | 0x04) == SP_STR_MARKER_HEAP, "sp_mark_string: HEAP and HEAP_FROZEN in one compare");
_Static_assert(SP_STR_MARKER_HEAP_FROZEN - SP_STR_MARKER_FROZEN == 9 && SP_STR_MARKER_PAYLOAD - SP_STR_MARKER_FROZEN == 12, "sp_str_is_frozen_val: the bits of 0x1201");
_Static_assert(SP_STR_MARKER_FROZEN < SP_STR_MARKER_RETIRED && SP_STR_MARKER_FROZEN < SP_STR_MARKER_STATIC_HDR && SP_STR_MARKER_FROZEN < SP_STR_MARKER_STATIC, "sp_gc_mark: FROZEN is the lowest marker");
/* One String representation, U2 (sp_str_alloc_born): a heap String's link
   to the handle it was born in, bit 1 set when the runtime keeps the String
   (sp_str_retained) */
#define SP_STR_BORN_KEPT ((uintptr_t)2)
#define SP_STR_BORN_LINK(h) ((void *)((uintptr_t)(h)->next & ~SP_STR_BORN_KEPT))

/* ---- Typed arrays ---- */
#define SP_STRARR_INLINE 4
/* The table an empty Hash ({}, Hash.new) and the buffer an empty Integer or
   Float Array starts with, before its first growth. A power of two, at
   least 4 (the smallest table sp_hash_cap_for sizes). MCU presets set 4: an
   empty {} was ~490 B on a 32-bit part. */
#ifndef SP_HASH_INIT_CAP
#define SP_HASH_INIT_CAP 16
#endif
#ifndef SP_ARRAY_INIT_CAP
#define SP_ARRAY_INIT_CAP 16
#endif
_Static_assert(SP_HASH_INIT_CAP >= 4 && (SP_HASH_INIT_CAP & (SP_HASH_INIT_CAP - 1)) == 0, "SP_HASH_INIT_CAP: a power of two, at least 4");
_Static_assert(SP_ARRAY_INIT_CAP >= 1, "SP_ARRAY_INIT_CAP: at least 1");
/* nilbits: which elements are nil, one bit per PHYSICAL slot of `data` (bit
   start+i for element i of an IntArray, bit i of a FloatArray), NULL until
   the first nil is stored. When non-NULL it spans `cap` bits (the slot
   allocators resize it with `data`), and every bit outside the live window
   [start, start+len) is clear, so a push needs no bitmap write and a plain
   store into a slot that was never nil needs none either. Set where a nil
   lands -- a gap filled past the end, Array.new(n), a converted boxed nil, an
   element a builtin copies -- and carried to copies. A whole-array read that
   must know (sum, min, max, sort, include?(nil), the boxing into a mixed
   array) asks the pointer first: an array that never held a nil pays one
   NULL test. compact!, delete(nil), clear and replace drop it. It follows
   `frozen`, which the push / [] / []= paths read, in the same word the
   may_nil flag used, so the IntArray block stays in its slab class. */
/* A typed array that became a general one. A store of another kind that
   reaches a typed array through a box makes a general Array of its
   elements (an sp_PolyArray), stores there and records it as what the
   typed array forwards to: every boxed reader follows that (sp_arr_res,
   sp_alloc.h), so each holder of the box sees the one Array CRuby has. The
   typed payload stays as it was at that moment, which is what a holder of
   the typed pointer goes on reading.
   The header has no word for it (an Integer and a Float array's block keeps
   its slab class, below): the general Array is in a table beside
   (sp_typed_fwd_get, lib/sp_array.c), and the mark of an array that
   forwards is its GC scanner, sp_typed_fwd_scan, which no other object
   has. */
/* frozen is a flag (32 bits); nil_lo shares its word: the lowest physical
   slot that can hold a nil while nilbits is set (SP_NILBITS_NEW_A, sp_array.h) */
typedef struct{sp_int*data;sp_int start;sp_int len;sp_int cap;int32_t frozen;uint32_t nil_lo;uint64_t*nilbits;}sp_IntArray;
/* A shift on a Poly, Ptr, Str or Float array steps `data` past the first
   element instead of moving the rest down, and counts the slots it stepped
   past in `head` (sp_PtrArray_shift, sp_array.h). The element buffer then
   starts at data - head and holds cap + head slots. Every site that frees,
   reallocs or reuses the buffer takes its start and size from SP_ARR_BUF /
   SP_ARR_BUF_CAP, never from data and cap; SP_ARR_REBASE moves the elements
   back to the start, which gives the slots stepped past back to cap. A new
   array comes zeroed, so its head is 0. */
#define SP_ARR_BUF(a)     ((a)->data - (a)->head)
#define SP_ARR_BUF_CAP(a) ((a)->cap + (a)->head)
#define SP_ARR_REBASE(a)  do { memmove(SP_ARR_BUF(a), (a)->data, sizeof *(a)->data * (size_t)(a)->len); \
                               (a)->data = SP_ARR_BUF(a); (a)->cap = SP_ARR_BUF_CAP(a); (a)->head = 0; } while (0)
/* FloatArray's head (SP_ARR_BUF): its word is full, and a FloatArray block
   is in the same slab class at 48 bytes as at 40. nilbits count from data,
   not from the buffer. */
typedef struct{sp_float*data;sp_int len;sp_int cap;int32_t frozen;uint32_t nil_lo;uint64_t*nilbits;int32_t head;}sp_FloatArray;
_Static_assert(sizeof(void *) != 8 || (sizeof(sp_IntArray) == 48 && sizeof(sp_FloatArray) == 48),
               "the Int / Float array blocks keep their slab class");
/* A push reads `len` once, as one load of that field alone, and stores
   l + 1 without reading it back (sp_IntArray_push, sp_FloatArray_push,
   sp_PolyArray_push, sp_PtrArray_push, sp_StrArray_push_e). A compiler otherwise loads len together with the
   field beside it in one wide load -- clang on arm64 len and cap, gcc on
   x86 start and len -- right after the previous push stored len alone, and
   a load wider than a store still in flight to the same bytes waits for it
   to reach the cache: a loop that pushes ran about twice as long. The grow
   calls never change len, so l stays right across them. The volatile only
   keeps that one load narrow; it is not there for threads. */
#define SP_ARR_LEN_ONCE(a) (*(volatile sp_int *)&(a)->len)
/* the array may hold a nil (the fast whole-array test; exact bits are read
   per element through sp_IntArray_elem_nil / sp_FloatArray_elem_nil) */
#define SP_MAY_NIL(a) ((a)->nilbits != NULL)
#define sp_nilbits_words(cap) ((size_t)(((cap) + 63) >> 6))
#define sp_nilbit_get(bits, i) ((int)(((bits)[(size_t)(i) >> 6] >> ((i) & 63)) & 1u))
#define sp_nilbit_set(bits, i) ((bits)[(size_t)(i) >> 6] |= (uint64_t)1 << ((i) & 63))
#define sp_nilbit_clr(bits, i) ((bits)[(size_t)(i) >> 6] &= ~((uint64_t)1 << ((i) & 63)))
/* elem_kind/elem_cls: what the pointers are, stamped when the array is boxed by
   reference (the one cls_id for pointer arrays is type-erased, #4486). 0 until
   then; a stamp never changes since a typed array holds one kind. */
/* head: the slots a shift stepped past (SP_ARR_BUF, above); it shares
   frozen's word, as sp_PolyArray's does */
typedef struct{void**data;sp_int len;sp_int cap;void(*scan_elem)(void*);int32_t frozen;int32_t head;int elem_kind;int elem_cls;}sp_PtrArray;
#define SP_PTR_ELEM_UNKNOWN  0
#define SP_PTR_ELEM_OBJ      1   /* user objects, elem_cls = the static class (-1: read each object's own) */
#define SP_PTR_ELEM_INT_ROWS 2   /* sp_IntArray rows (Array[Array[Integer]]) */
#define SP_PTR_ELEM_FLT_ROWS 3   /* sp_FloatArray rows (Array[Array[Float]]) */
/* the element of a String Array (and a String Hash's value): the handle
   (SP_SEB spells the bytes face) */
/* the shared String handle (sp_string.h) */
struct sp_String_s {
  char *data;
  int64_t len;
  int64_t cap;
  unsigned binary;
  unsigned temporarily_locked : 1;
  unsigned copy_on_intern : 1; /* the frozen Symbol conversion keeps its own identity */
  unsigned ascii_name : 1; /* US-ASCII name in the frozen String table */
  unsigned char coderange_unknown; /* packed or retagged bytes not yet scanned */
};
/* A frozen literal is one static String object: a GC header and the handle,
   beside its static bytes ([sp_str_hdr][0xf1][bytes][NUL]), whose header
   links to the handle, tagged with bit 0 to distinguish the static link
   (sp_String_of_literal). The generated unit defines one
   per literal it names (fzl_emit_defs) and the runtime its own frozen
   Strings (sp_alloc.c), each with SP_STRING_LITERAL_INIT, so the handle is
   a constant address: no slot to load, no handle made on first use and no
   root to keep it.

   The header is the GC's contract for an object it never allocated: it
   links to itself, which no list's header does (sp_gc_hdr_is_static), so
   the verify registry accepts it (sp_gc_obj_registered); `old` keeps a
   minor mark off it, and a major one returns on the self link without
   stamping it, so a forked child's full cycle does not copy its page (the
   liveness tests read a static header as live: sp_ivt_key_live, the pinned
   compaction in sp_ivt_mark, live() in sp_cext.c); `pinned` keeps it off the sticky remembered set; `frozen` is the
   String's frozen bit (sp_String_is_frozen); a size of 0 counts nothing to
   the live bytes. No sweep reaches it, since no list holds it, and it
   holds nothing collectable, so a store of it needs no barrier
   (wb_value_never_young). */
typedef struct sp_StringLiteral { sp_gc_hdr g; struct sp_String_s s; } sp_StringLiteral;
/* The constant initializer of literal object `o` over its bytes `d`, `len`
   bytes long: a static's initializer cannot be a function's answer. */
#define SP_STRING_LITERAL_INIT(o, d, len) \
  { { .next = &(o).g, .frozen = 1, .pinned = 1, .old = 1 }, { (char *)(d), (len), (len) + 1, 0, 0, 0, 0, 0 } }
typedef struct sp_String_s *sp_strelem;
/* head: the slots a shift stepped past (SP_ARR_BUF, above) */
typedef struct{sp_strelem*data;sp_int len;sp_int cap;int32_t frozen;int32_t head;sp_strelem inline_data[SP_STRARR_INLINE];}sp_StrArray;
/* One representation (string-one-repr-design.md): an element
   of a String container -- an Array's, a Hash's value -- is the String handle,
   so a change through any name shows in the container. The element's faces:
     SP_SEB(e)  the bytes of element e (NULL for nil), what the byte-level
                builtins read; (e)->data for an element the caller has tested
                is not nil;
     SP_SEBOX(e) element e boxed (nil for NULL);
   and the other direction, spelled where it is used: sp_String_new_shared(b)
   for an element made of fresh bytes b a builtin produced,
   sp_String_key_handle(k) for the element a Hash key k (frozen bytes) stands
   for, sp_strelem_mark(e) to mark an element for the collector, and
   SP_GC_ROOT(e) to root it across an allocation. */
/* sp_String_new_shared and sp_String_key_handle are sp_string.h's: a file
   that uses either includes it (sp_str.h does) */
/* (each evaluates its operand once: `SP_SEBOX(sp_StrArray_pop_e(a))` popped
   twice and boxed the second, empty, answer) */
#define SP_SEB(e) ({ struct sp_String_s *_seb_e = (e); _seb_e ? _seb_e->data : (const char *)NULL; })
#define SP_SEBOX(e) ({ struct sp_String_s *_sebox_e = (e); _sebox_e ? sp_box_obj((void *)_sebox_e, SP_BUILTIN_STRBUF) : sp_box_nil(); })

/* ---- Non-poly typed hashes ---- */
/* An Integer-valued hash's miss answers its default: `default_nil` set is a
   hash with no default ({} / {k=>v}), whose miss is nil; clear, default_v is
   Hash.new(N)'s N. Keys are never nil in a typed hash (a hash that stores
   one is poly). A nil VALUE is a bit in `vnil`, one per slot (the
   open-addressing index), NULL until the first nil value is stored; the
   slot's vals word is 0 then (DESIGN.md D3b-ii). */
/* A Hash's insertion order (`order`, `len` entries) keeps the place of an
   entry a delete takes out as a tombstone, so the entries after it do not
   move: the order runs over len + ndead places, odead has a bit up for each
   tombstone (NULL while there is none), and ohead is the first live place.
   opos is the place of each table slot's entry, for opos_cap slots; a delete
   takes it only once it checks out (the place is live and holds the entry),
   so a path that moves entries without telling opos costs a rebuild, never
   a wrong answer. A walk over the order takes it without tombstones first
   (SP_HDENSE, or SP_HLEN as the loop bound, which runs again after the body
   when the body may delete); the head (first, shift) reads order[ohead]. */
typedef struct{sp_int ndead;sp_int ohead;sp_int*opos;sp_int opos_cap;uint64_t*odead;}sp_HOrd;
#ifdef SP_THREADS
#define SP_HORD_FIELD
void sp_hord_shift_cursors(const void *owner, sp_int pos);
/* Keep the order dense on deletion so concurrent readers never write to it. */
#define SP_HDENSE(h) ((void)0)
#define SP_HOLEN(h) ((h)->len)
#define SP_HHEAD(h) ((sp_int)0)
#define SP_HNEXT(h, i) (i)
#define SP_HORD_APPEND(h, idx, ent) do { (h)->order[(h)->len] = (ent); (h)->len++; } while (0)
#define SP_HORD_DROP(h, idx, ent, FIND) do { \
    sp_int _op = 0; \
    while (_op < (h)->len && (h)->order[_op] != (ent)) _op++; \
    sp_hord_shift_cursors((h), _op); \
    if ((h)->len - 1 - _op > 16) \
      memmove((h)->order + _op, (h)->order + _op + 1, sizeof *(h)->order * (size_t)((h)->len - 1 - _op)); \
    else for (; _op + 1 < (h)->len; _op++) (h)->order[_op] = (h)->order[_op + 1]; \
  } while (0)
#define SP_HORD_MOVED(h, i, j) ((void)0)
#define SP_HORD_TRIM(h) ((void)0)
#define sp_hord_free(owner, t, cap) ((void)0)
#else
#define SP_HORD_FIELD sp_HOrd ho;
void sp_hord_free(void *owner, sp_HOrd *t, sp_int cap);
void sp_hord_compact(void *owner, void *order, size_t esz, sp_int len, sp_HOrd *t, sp_int cap);
void sp_hord_kill(void *owner, sp_HOrd *t, sp_int pos, sp_int olen, sp_int cap);
sp_int sp_hord_next(const sp_HOrd *t, sp_int i, sp_int olen);
void sp_hord_resize_opos(void *owner, sp_HOrd *t, sp_int cap);
#define SP_HDENSE(h) ((void)(SP_UNLIKELY((h)->ho.ndead != 0) ? sp_hord_compact((h), (h)->order, sizeof *(h)->order, (h)->len, &(h)->ho, (h)->cap) : (void)0))
#define SP_HOLEN(h) ((h)->len + (h)->ho.ndead)
#define SP_HHEAD(h) ((h)->ho.ohead)
#define SP_HNEXT(h, i) ((h)->ho.ndead ? sp_hord_next(&(h)->ho, (i), SP_HOLEN(h)) : (i))
/* whether the slot's entry is at a live place p of the order, which holds
   `ent` for it (the key, or the slot of a PolyPolyHash) */
#define SP_HOPOS_OK(h, p, ent) ((p) >= 0 && (p) < SP_HOLEN(h) && \
                                !((h)->ho.odead && sp_nilbit_get((h)->ho.odead, (p))) && (h)->order[p] == (ent))
/* An entry of slot idx goes on at the end of h's order: `ent` is what the
   order holds for it. An order out of places (its tombstones fill it) drops
   them first. */
#define SP_HORD_APPEND(h, idx, ent) do { \
    sp_int _op = SP_HOLEN(h); \
    if (SP_UNLIKELY(_op == (h)->cap)) { SP_HDENSE(h); _op = (h)->len; } \
    (h)->order[_op] = (ent); \
    if ((h)->ho.opos_cap == (h)->cap) (h)->ho.opos[idx] = _op; \
    (h)->len++; \
  } while (0)
/* The entry of slot idx (`ent` in the order) leaves h's order: its place
   is found through opos (built again through FIND on a miss). The caller
   then takes len down. */
#define SP_HORD_DROP(h, idx, ent, FIND) do { \
    sp_int _op = (h)->ho.opos_cap == (h)->cap ? (h)->ho.opos[idx] : -1; \
    if (!SP_HOPOS_OK(h, _op, ent)) { SP_HORD_BUILD(h, FIND); _op = (h)->ho.opos[idx]; } \
    sp_hord_kill((h), &(h)->ho, _op, SP_HOLEN(h), (h)->cap); \
  } while (0)
/* opos built from the order: FIND(h, ent) is the slot of the entry the order
   holds as ent (-1 for none). */
#define SP_HORD_BUILD(h, FIND) do { \
    if ((h)->ho.opos_cap != (h)->cap) sp_hord_resize_opos((h), &(h)->ho, (h)->cap); \
    sp_int _ol = SP_HOLEN(h); \
    for (sp_int _i = SP_HNEXT(h, 0); _i < _ol; _i = SP_HNEXT(h, _i + 1)) { \
      sp_int _s = FIND(h, (h)->order[_i]); \
      if (_s >= 0) (h)->ho.opos[_s] = _i; \
    } \
  } while (0)
/* A backward shift moved slot j's entry to slot i. */
#define SP_HORD_MOVED(h, i, j) do { if ((h)->ho.opos_cap == (h)->cap) (h)->ho.opos[i] = (h)->ho.opos[j]; } while (0)
/* After a delete: the order drops its tombstones once they outnumber the
   entries, so a walk or a dead key's memory waits on at most as many. */
#define SP_HORD_TRIM(h) do { if (SP_UNLIKELY((h)->ho.ndead > (h)->len)) SP_HDENSE(h); } while (0)
#endif
#define SP_HLEN(h) (SP_HDENSE(h), (h)->len)
/* The place of the i-th entry for a reader that takes the entries by their
   index: the head for the first, else the order without tombstones. */
#define SP_HPOS(h, i) ((i) == 0 ? SP_HHEAD(h) : (SP_HDENSE(h), (i)))

typedef struct{const char**keys;sp_int*vals;const char**order;sp_int len;sp_int cap;sp_int mask;sp_int default_v;sp_bool default_nil;uint64_t*vnil;SP_HORD_FIELD}sp_StrIntHash;
typedef struct{const char**keys;sp_strelem*vals;const char**order;sp_int len;sp_int cap;sp_int mask;sp_strelem default_v;SP_HORD_FIELD}sp_StrStrHash;
typedef struct{sp_int*keys;sp_strelem*vals;sp_int*order;sp_bool*used;sp_int len;sp_int cap;sp_int mask;sp_strelem default_v;SP_HORD_FIELD}sp_IntStrHash;
typedef struct{sp_int*keys;sp_int*vals;sp_int*order;sp_bool*used;sp_int len;sp_int cap;sp_int mask;sp_int default_v;sp_bool default_nil;uint64_t*vnil;SP_HORD_FIELD}sp_IntIntHash;

/* Signal table bound (0..64): shared by the trap state in the generated TU
   and the trap machinery in lib/sp_cold.c. */
#define SP_SIG_MAX 65

/* The default SIGINT / SIGTERM (#9222) raises where it arrives only inside a
   blocking call the runtime marks with SP_SIG_BLOCKING (a read, a wait, a
   sleep: nothing of the runtime is half-updated there, and the program would
   otherwise wait on). Anywhere else the handler records the signal, and the
   compiler's safe points and the runtime's waits raise it. */
extern volatile int sp_sig_async_ok;
/* Nonzero while sp_process_spawn is between fork() and its return. A signal
   that arrives then is recorded for the next safe point (lib/sp_cold.c). */
extern volatile int sp_sig_hold;
/* A default signal recorded before the call, as during a Process.spawn, is
   raised as the call begins (sp_sig_blocking_raise, lib/sp_cold.c). */
extern volatile int sp_sig_default_pending[2];
void sp_sig_blocking_raise(void);
#define SP_SIG_BLOCKING(expr) \
  __extension__ ({ sp_sig_async_ok++; if (sp_sig_default_pending[0] | sp_sig_default_pending[1]) sp_sig_blocking_raise(); \
                   __typeof__(expr) _sp_sb_r = (expr); sp_sig_async_ok--; _sp_sb_r; })
/* SP_SIG_BLOCKING for a bare system call that SA_RESTART resumes and that
   moves no bytes (open(2) of a FIFO, flock(2)), at a site whose collectable
   values are all rooted: in a program with no trap thread a trap proc runs
   from the handler while the call waits, as CRuby's runs on the EINTR its
   handler gives the call, and the call goes on after it. A delivery
   recorded before the call runs as it begins. Not for a C library call
   that may allocate or hold a lock around the wait (fopen, stdio reads,
   getaddrinfo): the proc would run inside it. (lib/sp_cold.c) */
extern volatile int sp_sig_trap_inline;
void sp_sig_trap_inline_begin(void);
#define SP_SIG_TRAPWAIT(expr) \
  __extension__ ({ sp_sig_trap_inline_begin(); \
                   __typeof__(expr) _sp_tw_r = SP_SIG_BLOCKING(expr); sp_sig_trap_inline--; _sp_tw_r; })

#endif
