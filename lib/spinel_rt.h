/* Spinel Runtime Library */
#ifndef SP_RUNTIME_H
#define SP_RUNTIME_H

/* Platform feature-test macros (_DARWIN_C_SOURCE for MAP_ANON) live at the top
   of sp_types.h so every translation unit that includes it defines them before
   the first system header. Must precede <stdio.h>. */
#include "sp_types.h"
#include "sp_builtin_classes.h"
#include "sp_kernel_private.h"
#ifdef SP_CEXT
#include "sp_cext.h"
#endif
#include "sp_alloc.h"   /* shared object allocation and String byte views */
#include "sp_marshal.h" /* Marshal.dump/load (lib/sp_marshal.c) + the sp_marshal_v vtable */
#include "sp_format.h"  /* cold value-type display helpers (lib/sp_format.c) */
#include "sp_string.h"  /* sp_String builder (hot core inline; cold mutators in lib/sp_string.c) */
#include "sp_inspect.h" /* generic container #inspect (lib/sp_inspect.c) */
#include "sp_array.h"   /* typed arrays: hot core inline + cold ops in lib/sp_array.c */
#include "sp_re.h"      /* regexp wrappers + MatchData (lib/sp_re.c); engine = build/regexp/*.o */
#include "sp_str.h"     /* cold string transforms (lib/sp_str.c); hot/utf8 core stays here */
#include "sp_hash.h"    /* StrInt/StrStr/IntStr/IntInt hash cold ops (lib/sp_hash.c) */
#include "sp_range.h"   /* Range helpers: hot inline core + sp_range_include/str cold (lib/sp_cold.c) */
#include "sp_argf.h"    /* ARGV/ARGF state (extern; defined by main()) + cold ops (lib/sp_cold.c) */
#include "sp_proc.h"    /* sp_Proc/sp_Curry + cold ops (lib/sp_proc.c) */
static const char *sp_method_desc_cstr(sp_BoundMethod *m);
#include "sp_exc.h"     /* sp_Exception + cold ops (lib/sp_exc.c) */
#include "sp_exc_ctx.h" /* per-fiber handler context + sp_proc_home (lib/sp_exc.c) */
sp_RbVal sp_env_shift(void);
sp_int sp_env_size(void);
sp_StrStrHash *sp_env_to_h(void);
sp_StrStrHash *sp_env_value(void);
sp_StrStrHash *sp_env_clear(void);
sp_StrStrHash *sp_env_update_h(sp_StrStrHash *h, int replace);
sp_StrIntHash*sp_gc_stat(void);
const char *sp_str_setbyte_cow(const char *s, sp_int i, sp_int v);
/* String#setbyte on a handle (the caller has raised for a frozen one), in
   place and inline where the handle owns its payload (0xfd) and the index
   is in it. A byte below 0x80 written into a String a scan proved 7-bit
   leaves it 7-bit, with the character count it had; any other byte forgets
   both (sp_str_lcache_drop), as a change through sp_fd_publish does.
   Anything else -- a range error, a payload the handle does not own --
   takes sp_str_setbyte_cow's route. Answers the value. */
sp_int sp_String_setbyte(sp_String *s, sp_int i, sp_int v);
#include "sp_random.h"  /* shared Kernel-level PRNG stream (lib/sp_random.c) */
#include "sp_dsend.h"   /* the run-time method table of a send by a run-time name (lib/sp_dsend.c) */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "sp_float32_math.h"   /* with SP_USE_FLOAT32, the float versions */
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <stdarg.h>
#include <time.h>
#include "sp_setjmp.h"
#include <errno.h>
#include <sys/stat.h>
#include <dirent.h>
#include <pwd.h>
#include <sys/times.h>   /* struct tms for Process.times */

#include <unistd.h>
#include <signal.h>
#include <sys/resource.h>   /* PRIO_* selectors for Process.getpriority */
#include <fcntl.h>
#include <fnmatch.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/wait.h>
/* malloc_trim is glibc's: the collector (sp_gc.c) returns freed arena pages
   with it after a full cycle, and nowhere else defines it -- not Darwin, not
   the BSDs, not musl. Nothing here calls it; the no-op keeps any generated
   or carried C that spells it portable. */
#if defined(__GLIBC__)
#include <malloc.h>
#else
#define malloc_trim(x) ((void)0)
#endif
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif
#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#endif
#ifndef S_ISREG
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#endif

/* Core value-type definitions (primitives, leaf structs, GC headers,
   typed arrays, non-poly hashes) live in sp_types.h so libspinel_rt.a
   sources can share them without the function bodies below. */
#include "sp_types.h"
/* sp_RbVal, the collector globals/entry points, and the hot inline mark
   helpers; the collector body lives in libspinel_rt.a (lib/sp_gc.c). */
#include "sp_gc.h"
/* sp_Fiber + the Fiber API; the bodies live in libspinel_rt.a (lib/sp_fiber.c). */
#include "sp_fiber.h"
/* The block a generator helper (__to_enum_m, synth_to_enum_generators) hands
   the method it runs, built inside the generator fiber. When Enumerator#each
   with a block is walking the Enumerator, that block is the fiber's consumer,
   and the method's `&blk` answers its arity, parameters and lambda? -- as
   in CRuby, where each hands the block to the method itself, and a
   Set#divide picks its form by the block's arity. The trampoline keeps its
   own rest parameter: only what the method reads of it changes. Walked
   another way (next, with_index, map), the trampoline keeps its own shape.
   The walk clears the consumer when it is over (sp_enum_gen_each). */
static inline sp_Proc *sp_proc_take_shape(sp_Proc *p) {
  sp_Fiber *fb = sp_fiber_current;
  /* (a forward of the block given, `each(&pr)`, answers for pr: sp_proc_shape_from) */
  sp_Proc *c = fb ? sp_proc_shape_root((sp_Proc *)fb->consumer) : NULL;
  if (p && c) {
    p->arity = c->arity; p->lambda_p = c->lambda_p;
    p->param_count = c->param_count; p->param_kinds = c->param_kinds; p->param_names = c->param_names;
    /* (#parameters reads through this: a Method's proc holds its parameters
       in its capture, and copies none of them into the fields above) */
    p->shape_of = c; sp_gc_wb((void *)p);
  }
  return p;
}
/* The native backtrace and its capture (spinel --debug): lib/sp_bt.h */
#include "sp_bt.h"
/* sp_thread + the cooperative scheduler (Phase 0); bodies in lib/sp_sched.c. */
#include "sp_sched.h"

/* Every SP_BUILTIN_* cls_id must name exactly one kind. They are declared in
   TWO headers -- sp_alloc.h and sp_gc.h, the latter because the inline mark
   helper has to see FOREIGN_PTR and REGEX -- and neither block can see the
   other, so three pairs had silently landed on the same value: an Addrinfo
   answered String from every tag-keyed switch, a Socket::Option answered
   OpenStruct, and an Enumerator read as a foreign pointer, which the collector
   deliberately does not trace (#4158).

   This is the first point where both blocks are in scope. A switch is the
   cheapest total check C has -- two labels of the same value is a hard error,
   not a warning -- and it costs nothing at run time. Add every new id here. */
static inline void sp_builtin_cls_ids_distinct(int id) {
  switch (id) {
    case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_STR_ARRAY:
    case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_PTR_ARRAY:
    case SP_BUILTIN_SYM_ARRAY: case SP_BUILTIN_PROC:
    case SP_BUILTIN_RANGE: case SP_BUILTIN_TIME:
    case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_STR_INT_HASH:
    case SP_BUILTIN_STR_STR_HASH: case SP_BUILTIN_INT_STR_HASH:
    case SP_BUILTIN_STR_POLY_HASH: case SP_BUILTIN_SYM_POLY_HASH:
    case SP_BUILTIN_POLY_POLY_HASH: case SP_BUILTIN_INT_INT_HASH:
    case SP_BUILTIN_OBJECT: case SP_BUILTIN_BASIC_OBJECT:
    case SP_BUILTIN_FIBER: case SP_BUILTIN_IO: case SP_BUILTIN_METHOD:
    case SP_BUILTIN_ENUMERATOR: case SP_BUILTIN_EXCEPTION:
    case SP_BUILTIN_THREAD: case SP_BUILTIN_QUEUE: case SP_BUILTIN_MUTEX:
    case SP_BUILTIN_CONDVAR: case SP_BUILTIN_STRBUF: case SP_BUILTIN_DIR:
    case SP_BUILTIN_TMS: case SP_BUILTIN_ADDRINFO: case SP_BUILTIN_SOCKOPT:
    case SP_BUILTIN_CURRY: case SP_BUILTIN_MATCHDATA:
    case SP_BUILTIN_FOREIGN_PTR: case SP_BUILTIN_REGEX:
    case SP_BUILTIN_COMPLEX: case SP_BUILTIN_RATIONAL:
    case SP_BUILTIN_BIG_RATIONAL: case SP_BUILTIN_FLOAT_RANGE:
    case SP_BUILTIN_STR_RANGE: case SP_BUILTIN_OPENSTRUCT:
    case SP_BUILTIN_RANDOM: case SP_BUILTIN_ARGF: case SP_BUILTIN_TIME_RANGE: case SP_BUILTIN_OBJ_RANGE:
    case SP_BUILTIN_ENV: case SP_BUILTIN_RANGE_SUB:
    case SP_BUILTIN_PROCESS_STATUS:   /* agentwm/dvtm: Process.waitpid2's boxed
                                          return value, dispatches signaled?/exited?/
                                          termsig/... via runtime type tag. */
    default: break;
  }
}
#if defined(SPINEL_EXT_HOST) || defined(SPINEL_EXT_KERNEL)
const char *sp_sym_to_s(sp_sym id);
#else
static const char *sp_sym_to_s(sp_sym id);
#endif
/* Warning module category flags (lib/sp_cold.c): Warning[] / Warning[]= /
   Warning.warn, plus the Kernel#warn `category:` gate. */
sp_bool sp_warning_aref(const char *cat);
void sp_warning_aset(const char *cat, sp_bool v);
sp_bool sp_warning_enabled(const char *cat);
void sp_warning_warn(const char *msg);
const char *sp_warning_category(int i);
/* Size of the first block of the runtime symbol-intern pool the generated TU
   declares (sp_dyn_syms0). 8 bytes/entry, so the default is a 64 KB static
   buffer holding symbols minted at runtime (String#to_sym, :"#{interp}"); a
   program that mints more moves the pool to the heap. Embedded targets that
   intern few or no symbols at runtime can shrink it with -DSP_DYN_SYMS_MAX=<n>. */
#ifndef SP_DYN_SYMS_MAX
#define SP_DYN_SYMS_MAX 8192
#endif

/* sp_raise_cls forward decl -- defined later in this header (line ~1017).
   Used by the integer-division helpers below to match CRuby semantics:
   `a / 0`, `a % 0`, `a.divmod(0)`, `a.ceildiv(0)`, and `a.pow(e, 0)` all
   raise ZeroDivisionError instead of triggering C undefined behaviour
   (SIGFPE on x86) or silently returning 0. */
SP_NORETURN SP_COLD void sp_raise_cls(const char *cls, const char *msg);

/* The unresolved-call gate (codegen_call.c) raises NoMethodError through this
   single recognizable token, so coercion sites can
   detect and coerce it (sp_poly_to_i(sp_raise_nomethod(...)) etc.) rather than
   parse a comma-expression. Returns sp_RbVal so it composes in a poly slot;
   NORETURN, so the value is never produced. Unused when the gate stays silent. */
/* Deliberately an extern, NOT declared noreturn (lib/sp_core.c): gate arms
   sit inside hot dispatch functions (PPU update_scroll_address_line), and a
   noreturn call there restructures the CFG -- blocks reorder and optcarrot
   pays ~5-7% fps. As a plain value-returning extern call the arm keeps the
   exact shape of the sp_box_nil() it replaced; the raise still never
   returns at runtime (sp_raise_cls longjmps). */
sp_RbVal sp_raise_nomethod(const char *msg);
/* The raise of a call CRuby answers that no route of the compiler took: the
   class cls (NotImplementedError, or the NameError of a lookup by a name that
   is nowhere) with msg, both static texts, in the gate's shape (a
   value-returning extern, not noreturn, for the same reason as
   sp_raise_nomethod). The compiler's emitted_no_method reads it as it reads
   the gate's token. */
sp_RbVal sp_raise_unrouted(const char *cls, const char *msg);

/* A nullable Integer or Float is an sp_oint / sp_ofloat (sp_types.h); the
   unwraps that raise as CRuby's nil would -- sp_oint_val (the receiver),
   sp_oint_opnd (the right operand), sp_oint_arg (a strict Integer argument),
   sp_oint_cmp_opnd (the right side of a comparison) -- live in sp_alloc.h
   beside the boxers. A plain sp_int is never nil, so the arithmetic helpers
   below test nothing but overflow. The raisers themselves (lib/sp_cold.c):
   SP_COLD, since a check in a hot function (optcarrot's CPU#fetch and
   PPU#render_pixel) with a warm raise path cost 40% of the frame rate. */
SP_NORETURN SP_COLD void sp_raise_nil_opnd(const char *cls);
SP_NORETURN SP_COLD void sp_raise_nil_cmp(int left_nil, const char *op, const char *cls);
SP_NORETURN SP_COLD void sp_raise_nil_float_op(int left_nil, const char *op);

/* A divisor that is a power of two the C compiler can see (a literal the
   emitter wrote) makes Ruby's floored % a mask: for b = 2**k, `a % b` is
   exactly `a & (b - 1)` for every a, negative included. clang finds this
   through the floor fix-up in sp_imod; gcc does not, and emitted a
   truncating remainder plus the fix-up. The same holds for / as `a >> k`,
   but taking it moved optcarrot's code enough to cost it 2% (branch
   aliasing, not work), so / keeps the general path. */
#define SP_POW2_CONST(b) (SP_CONSTANT_P(b) && (b) > 0 && ((b) & ((b) - 1)) == 0)
static inline sp_int sp_idiv(sp_int a, sp_int b) {
  if (b == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  /* -2**63 / -1 is 2**63, past the word: the C division traps. RangeError
     under raise, the wrapped -2**63 under wrap; promote reaches the boxed
     sp_poly_div, which answers the Bignum. */
  if (SP_UNLIKELY(b == -1 && a == INTPTR_MIN)) {
#ifdef SP_INT_OVERFLOW_MODE_WRAP
    return a;
#else
    sp_raise_cls("RangeError", "integer overflow in /");
#endif
  }
  sp_int q = a / b; sp_int r = a % b;
  if ((r != 0) && ((r ^ b) < 0)) q--;
  return q;
}
/* Integer#abs. (-2**63).abs is 2**63: a Bignum in Ruby, an overflow here in
   raise and promote mode, and -2**63 again in wrap mode. */
static inline sp_int sp_int_abs(sp_int a) {
#ifdef SP_INT_OVERFLOW_MODE_WRAP
  return a < 0 ? (sp_int)(0 - (uintptr_t)a) : a;
#else
  if (SP_UNLIKELY(a == INTPTR_MIN)) sp_raise_cls("RangeError", "integer overflow in abs");
  return a < 0 ? -a : a;
#endif
}
static inline sp_int sp_imod(sp_int a, sp_int b) {
  if (SP_POW2_CONST(b)) return a & (b - 1);
  if (b == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  if (SP_UNLIKELY(b == -1)) return 0;   /* -2**63 % -1 traps in C; it is 0 */
  sp_int r = a % b;
  if ((r != 0) && ((r ^ b) < 0)) r += b;
  return r;
}
/* Integer#/ and #% whose divisor may be 0, with the raise point's frame
   (sp_raise_site_t): the frame is only read on the raise's path, so the
   division itself is sp_idiv's and sp_imod's */
static inline sp_int sp_idiv_at(const sp_raise_site_t *s, sp_int a, sp_int b) {
  if (SP_UNLIKELY(b == 0)) sp_raise_zerodiv_at(s);
  return sp_idiv(a, b);
}
static inline sp_int sp_imod_at(const sp_raise_site_t *s, sp_int a, sp_int b) {
  if (SP_UNLIKELY(b == 0)) sp_raise_zerodiv_at(s);
  return sp_imod(a, b);
}
/* master's _nn spellings (operands it knows are never its nil sentinel):
   out of band no helper tests a sentinel, so each is the plain one */
static inline sp_int sp_idiv_nn(sp_int a, sp_int b) { return sp_idiv(a, b); }
static inline sp_int sp_imod_nn(sp_int a, sp_int b) { return sp_imod(a, b); }
/* A chunked loop's runs (codegen_stmt.c, emit_chunk_run): its counted
   variable cv steps by step toward the bound cb (up: `cv < cb`, or `<=` when
   incl; else `>`, `>=`), and a run takes the passes left to the bound, or
   chunk of them when more are left. The loop's test has just said cv is
   short of cb; the distance is taken unsigned, so a wide range cannot
   overflow it. Codegen writes `sp_int r = SP_CHUNK_RUN(cv, cb, chunk, step,
   up, incl); do { ... } while (SP_CHUNK_MORE(cv, op, r));`.

   Where an overflow raises, the run is the last value cv may reach
   (sp_chunk_run_end) and a pass's test compares cv with it: the C compiler
   then knows the step inside the run cannot overflow and drops its test.
   Under --int-overflow=wrap a variable can wrap past a bound near the end of
   the Integers instead of passing it, and that test would hold for good, so
   the run is a count of passes (sp_chunk_passes) the test counts down: the
   run ends whatever the variable does, and the loop reaches its polls. */
static inline sp_int sp_chunk_run_end(sp_int cv, sp_int cb, sp_int chunk, sp_int step, int up, int incl) {
  uintptr_t d = up ? (uintptr_t)cb - (uintptr_t)cv : (uintptr_t)cv - (uintptr_t)cb;
  sp_int span = chunk * step, run = incl ? span - 1 : span;
  if (incl ? d >= (uintptr_t)span : d > (uintptr_t)span) return up ? cv + run : cv - run;
  return cb;
}
static inline sp_int sp_chunk_passes(sp_int cv, sp_int cb, sp_int chunk, sp_int step, int up, int incl) {
  uintptr_t d = up ? (uintptr_t)cb - (uintptr_t)cv : (uintptr_t)cv - (uintptr_t)cb;
  if (d >= (uintptr_t)chunk * (uintptr_t)step) return chunk;
  return incl ? (sp_int)(d / (uintptr_t)step) + 1 : (sp_int)((d + (uintptr_t)step - 1) / (uintptr_t)step);
}
/* Do the passes left fit in one run? Such a loop runs them as a plain loop
   with no poll (SP_CHUNK_FITS), its own test ending it. Under wrap a bound
   within a step of the end of the Integers never fits: the variable could
   wrap past it, and that loop would then run on with no poll. */
static inline int sp_chunk_fits(sp_int cv, sp_int cb, sp_int chunk, sp_int step, int up) {
#ifdef SP_INT_OVERFLOW_MODE_WRAP
  if (SP_UNLIKELY(up ? cb > INTPTR_MAX - step : cb < INTPTR_MIN + step)) return 0;
#endif
  uintptr_t d = up ? (uintptr_t)cb - (uintptr_t)cv : (uintptr_t)cv - (uintptr_t)cb;
  return d < (uintptr_t)chunk * (uintptr_t)step;
}
#define SP_CHUNK_FITS(cv, cb, chunk, step, up, incl) sp_chunk_fits((cv), (cb), (chunk), (step), (up))
#ifdef SP_INT_OVERFLOW_MODE_WRAP
#define SP_CHUNK_RUN(cv, cb, chunk, step, up, incl) sp_chunk_passes((cv), (cb), (chunk), (step), (up), (incl))
#define SP_CHUNK_MORE(cv, op, run) (--(run))
#else
#define SP_CHUNK_RUN(cv, cb, chunk, step, up, incl) sp_chunk_run_end((cv), (cb), (chunk), (step), (up), (incl))
#define SP_CHUNK_MORE(cv, op, run) ((cv) op (run))
#endif
/* Float#% (and Integer % Float): floored modulo whose result takes the sign of
   the divisor, unlike C fmod which follows the dividend (-5.5 % 2 == 0.5). */
/* float %% with an INTEGER zero divisor raises in CRuby (5.0 %% 0), while a
   float zero divisor yields NaN (5.0 %% 0.0) -- the int-divisor emit routes
   here so the check costs nothing on the float-divisor path. */
static inline sp_float sp_fmod_intdiv(sp_float a, sp_int b) {
  if (b == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  sp_float r = fmod(a, (sp_float)b);
  if (r != 0 && ((r < 0) != (b < 0))) r += (sp_float)b;
  return r;
}
static inline sp_float sp_fmod(sp_float a, sp_float b) {
  if (b == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");  /* 5.0 % 0.0 raises in CRuby */
  sp_float r = fmod(a, b);
  if (r != 0.0 && ((r < 0.0) != (b < 0.0))) r += b;
  return r;
}
/* Float#divmod's pair as CRuby's flodivmod computes it: the remainder from
   fmod, and the quotient from the remainder -- round((x - mod) / y) -- not
   floor(x / y), which disagreed with the remainder wherever x / y rounded
   up to a whole number (1.0.divmod(0.1) answered [10, 0.0] where CRuby has
   [9, 0.09999999999999995]); then both are moved to the divisor's sign. A
   zero divisor raises; a NaN one answers NaN for both. */
static inline void sp_flo_divmod(sp_float x, sp_float y, sp_float *divp, sp_float *modp) {
  if (isnan(y)) { *divp = *modp = y; return; }
  if (y == 0.0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  sp_float mod = (x == 0.0 || (isinf(y) && !isinf(x))) ? x : fmod(x, y);
  sp_float div = (isinf(x) && !isinf(y)) ? x : round((x - mod) / y);
  if ((double)y * mod < 0) { mod += y; div -= 1.0; }   /* (a float's product would underflow) */
  *divp = div; *modp = mod;
}
/* Float#remainder: plain C fmod, but a zero divisor raises the way every other
   Float division-derived operation does (#3649). */
static inline sp_float sp_fremainder(sp_float a, sp_float b) {
  if (b == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  return fmod(a, b);
}
/* Integer#remainder: truncated remainder (sign follows the dividend, i.e. plain
   C `%`), unlike the floored sp_imod. Zero divisor raises like sp_imod/sp_idiv. */
static inline sp_int sp_iremainder(sp_int a, sp_int b) {
  if (b == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  return a % b;
}
/* Overflow-checked integer arithmetic (BIGINT.md option β: raise on
   overflow, keep locals at native sp_int width).

   Build modes (preprocessor toggles):
     default                 : overflow raises RangeError
     SP_NO_OVERFLOW_CHECK    : bare `+ - *`, silent wrap (UB on signed
                               overflow, but matches spinel's prior
                               behaviour where the user asks for
                               max speed and accepts the risk)

   The actual overflow check is wrapped through
   `sp_int_*_overflow_p` helpers so non-gcc/clang compilers fall back
   to a portable unsigned-arithmetic implementation. The shape
   mirrors mruby's mrb_int_*_overflow in include/mruby/numeric.h.

   The outer sp_int_add/sub/mul/neg are GCC statement-expression
   macros (`({ ... })`) rather than functions: an earlier inline-
   function variant produced wrong optcarrot output (checksum
   diverged 59662→4096) even with __attribute__((always_inline)),
   apparently from a UB-assumption interaction between the
   optimizer and the function-call-shaped expression that the
   macro form bypasses by keeping every operand in its surrounding
   expression context. The macros also let the compiler fold
   constant-operand cases at every call site. */

/* Three modes selected by `--int-overflow=raise|wrap|promote` on the
   spinel wrapper, which passes -DSP_INT_OVERFLOW_MODE_{RAISE,WRAP,
   PROMOTE}. WRAP skips the check entirely. PROMOTE still raises at
   this layer -- the actual promotion semantics is implemented in the
   analyzer by rewriting every int local as bigint, so the helpers
   below are only reached on the few residual sites that stay int
   even in promote mode (FFI argument coercion, etc.). */
#ifdef SP_INT_OVERFLOW_MODE_WRAP
/* computed in the unsigned counterpart, as sp_int_c_add and the rest below:
   signed overflow is undefined behaviour, which an optimizing C compiler
   may assume never happens, and wrap mode is a promise about exactly that
   overflow (gcc -O1 and up answered -2**63 * 2 as -2**63, not 0) */
#  define sp_int_add(a, b) ((sp_int)((uintptr_t)(a) + (uintptr_t)(b)))
#  define sp_int_sub(a, b) ((sp_int)((uintptr_t)(a) - (uintptr_t)(b)))
#  define sp_int_mul(a, b) ((sp_int)((uintptr_t)(a) * (uintptr_t)(b)))
#  define sp_int_neg(a)    ((sp_int)((uintptr_t)0 - (uintptr_t)(a)))
#  define sp_int_add_nn(a, b) sp_int_add(a, b)
#  define sp_int_sub_nn(a, b) sp_int_sub(a, b)
#  define sp_int_mul_nn(a, b) sp_int_mul(a, b)
#else
#  define sp_int_add_nn(a, b) ({ sp_int _sp_a = (a), _sp_b = (b), _sp_r; \
    if (sp_int_add_overflow_p(_sp_a, _sp_b, &_sp_r)) sp_raise_cls("RangeError", "integer overflow in +"); \
    _sp_r; })
#  define sp_int_sub_nn(a, b) ({ sp_int _sp_a = (a), _sp_b = (b), _sp_r; \
    if (sp_int_sub_overflow_p(_sp_a, _sp_b, &_sp_r)) sp_raise_cls("RangeError", "integer overflow in -"); \
    _sp_r; })
#  define sp_int_mul_nn(a, b) ({ sp_int _sp_a = (a), _sp_b = (b), _sp_r; \
    if (sp_int_mul_overflow_p(_sp_a, _sp_b, &_sp_r)) sp_raise_cls("RangeError", "integer overflow in *"); \
    _sp_r; })
#  define sp_int_add(a, b) ({ sp_int _sp_a = (a), _sp_b = (b), _sp_r; \
    if (sp_int_add_overflow_p(_sp_a, _sp_b, &_sp_r)) sp_raise_cls("RangeError", "integer overflow in +"); \
    _sp_r; })
#  define sp_int_sub(a, b) ({ sp_int _sp_a = (a), _sp_b = (b), _sp_r; \
    if (sp_int_sub_overflow_p(_sp_a, _sp_b, &_sp_r)) sp_raise_cls("RangeError", "integer overflow in -"); \
    _sp_r; })
#  define sp_int_mul(a, b) ({ sp_int _sp_a = (a), _sp_b = (b), _sp_r; \
    if (sp_int_mul_overflow_p(_sp_a, _sp_b, &_sp_r)) sp_raise_cls("RangeError", "integer overflow in *"); \
    _sp_r; })
#  define sp_int_neg(a)    ({ sp_int _sp_a = (a), _sp_r; \
    if (sp_int_sub_overflow_p((sp_int)0, _sp_a, &_sp_r)) sp_raise_cls("RangeError", "integer overflow in -@"); \
    _sp_r; })
#endif

/* sp_gcd / sp_lcm / sp_powmod / sp_ceildiv / sp_int_clamp / sp_int_sqrt
   now live in libspinel_rt.a (lib/sp_core.c); declared via sp_core.h. */
static inline char *sp_str_alloc_raw(size_t total_with_null);  /* fwd decl */
const char *sp_sprintf(const char *fmt, ...) SP_PRINTF_FORMAT(1, 2);   /* fwd decl */
/* sp_ipow10 / sp_int_round / sp_int_ceil / sp_int_floor /
   sp_int_truncate / sp_str_oct now live in libspinel_rt.a
   (lib/sp_core.c); declared via sp_core.h. */
/* Narrow a foreign 64-bit value (time_t / off_t, etc.) to a Ruby
   Integer. On 64-bit sp_int this is the identity. On 32-bit, a value
   outside the sp_int range can't be represented; rather than silently
   truncating a clock/size value the program never computed (which
   `int-overflow=wrap` is NOT meant to license -- wrap is about the
   user's own arithmetic), raise RangeError. promote-mode bigint
   promotion of these boundary values is a follow-up. */
static inline sp_int sp_i64_to_int(int64_t v){
#if INTPTR_MAX == INT64_MAX
  return (sp_int)v;
#else
  if(v < (int64_t)INTPTR_MIN || v > (int64_t)INTPTR_MAX)
    sp_raise_cls("RangeError","value out of range for 32-bit Integer");
  return (sp_int)v;
#endif
}

/* Forward decls for helpers used across this header (and by the
   string->number parsers that now live in libspinel_rt.a). */
SP_NORETURN SP_COLD void sp_raise_cls(const char *cls, const char *msg);
const char *sp_sprintf(const char *fmt, ...);

/* String -> number parsers now live in libspinel_rt.a (lib/sp_core.c). */
#include "sp_core.h"
/* system()/backtick ($?) support now lives in libspinel_rt.a (lib/sp_system.c). */
#include "sp_system.h"
/* Kernel#system's answer: true for an exit status of zero, false for
   another, nil when the command could not run (sp_system_envp's -1) */
static inline sp_RbVal sp_system_answer(int r) { return r < 0 ? sp_box_nil() : sp_box_bool(r); }

/* Math.* wrappers that raise Math::DomainError on out-of-domain input, per
   CRuby. The runtime exception name is the flattened "Math::DomainError"
   (the codegen maps a `rescue Math::DomainError` path to that form, as it
   does StringScanner::Error). Only the
   domain-restricted methods get wrappers; cos/sin/tan/atan/sinh/cosh/tanh/
   asinh/exp/erf/erfc/atan2/hypot accept all reals and call libc
   directly from codegen. log(0) is -Infinity in CRuby (no raise); only a
   negative argument raises. atanh's endpoints (|x| == 1) yield ±Infinity and
   do NOT raise in CRuby -- only |x| > 1 is out of domain. CRuby's Math.*
   message names the function WITHOUT quotes (e.g. `... out of domain - sqrt`),
   unlike Integer.sqrt which quotes "isqrt". */
static inline sp_float sp_math_sqrt(sp_float x){if(x<0.0)sp_raise_cls("Math::DomainError","Numerical argument is out of domain - sqrt");return x==0.0?0.0:sqrt(x);}  /* normalize sqrt(-0.0) to +0.0 like CRuby */
/* Math.cbrt: glibc's cbrt is not correctly rounded (cbrt(27.0) is
   3.0000000000000004), so CRuby's math_cbrt takes one Newton step on its
   answer there; a C compiler that folds a constant argument answers 3.0,
   which made the result depend on the optimization level */
static inline sp_float sp_math_cbrt(sp_float x){
  sp_float r=cbrt(x);
#if defined __GLIBC__
  if(isfinite(r)&&!(x==0.0&&r==0.0))r=(2.0*r+(x/r/r))/3.0;
#endif
  return r;
}
static inline sp_float sp_math_log(sp_float x){if(x<0.0)sp_raise_cls("Math::DomainError","Numerical argument is out of domain - log");return log(x);}
/* rb_math_log: pole checks, then log2(x)/log2(base) plus its 0/log2(base) term */
static inline sp_float sp_math_log_base(sp_float x, sp_float b){
  if(x<0.0||b<0.0)sp_raise_cls("Math::DomainError","Numerical argument is out of domain - log");
  if(x==0.0)return b!=0.0?-HUGE_VAL:NAN;
  if(b==0.0)return -0.0;
  sp_float lb=log2(b);
  return log2(x)/lb+0.0/lb;
}
static inline sp_float sp_math_log1p(sp_float x){if(x<-1.0)sp_raise_cls("Math::DomainError","Numerical argument is out of domain - log1p");return log1p(x);}
static inline sp_float sp_math_log2(sp_float x){if(x<0.0)sp_raise_cls("Math::DomainError","Numerical argument is out of domain - log2");return log2(x);}
static inline sp_float sp_math_log10(sp_float x){if(x<0.0)sp_raise_cls("Math::DomainError","Numerical argument is out of domain - log10");return log10(x);}
static inline sp_float sp_math_acos(sp_float x){if(x<-1.0||x>1.0)sp_raise_cls("Math::DomainError","Numerical argument is out of domain - acos");return acos(x);}
static inline sp_float sp_math_asin(sp_float x){if(x<-1.0||x>1.0)sp_raise_cls("Math::DomainError","Numerical argument is out of domain - asin");return asin(x);}
static inline sp_float sp_math_acosh(sp_float x){if(x<1.0)sp_raise_cls("Math::DomainError","Numerical argument is out of domain - acosh");return acosh(x);}
static inline sp_float sp_math_atanh(sp_float x){if(x<-1.0||x>1.0)sp_raise_cls("Math::DomainError","Numerical argument is out of domain - atanh");return atanh(x);}
/* gamma has poles at the non-positive integers, but CRuby only raises at the
   NEGATIVE integers (gamma(0.0) is +Infinity, gamma(-0.0) -Infinity, which
   tgamma already yields); negative non-integers are in-domain. */
static inline sp_float sp_math_gamma(sp_float x){if(x<0.0&&x==floor(x))sp_raise_cls("Math::DomainError","Numerical argument is out of domain - gamma");return tgamma(x);}


/* ---- Class object ----
   Value-type Class reference: a single class id that indexes into
   the per-program sp_class_names[] table emitted by codegen. Lets
   `c = Foo` produce a runtime value (`(sp_Class){<id>}`) instead of
   a bare C identifier, and `c.to_s` lower to a names-table lookup.
   Other Class methods (`.name`, `.inspect`, `.==`, `.!=`,
   `.superclass`, `.ancestors`, dynamic `is_a?(c)` against a
   variable, etc.) are not yet supported. */

/* ---- Complex runtime ---- */
/* Value-type Cartesian Complex: 16 bytes, passed by value. Used by
   optcarrot's nestopia palette generator; the palette is precomputed
   in the default code path so this is exercised only with
   `--nestopia-palette`. */
/* Complex arithmetic + inspect/to_s moved to lib/sp_format.c (cold; optcarrot
   touches Complex only under --nestopia-palette). */

/* ---- Rational runtime ---- */
/* Value-type Rational: 16 bytes (two sp_ints), passed by value.
   Stored in reduced form -- the parser hands us the already-reduced
   numerator/denominator from the literal; Integer#quo / arithmetic
   normalizes via sp_rational_reduce. Issue #841. */
/* Rational construction + arithmetic + inspect/to_s moved to lib/sp_format.c
   (cold; only reached when a program actually uses Rational). */

/* ---- Time runtime ---- */
/* sp_Time and the libc-backed accessors / formatters live in
   lib/sp_time.{c,h} (compiled into libspinel_rt.a). What stays here
   are the GC-aware wrappers -- sp_box_timev copies the value onto the
   GC heap, and the *_gc string forwarders allocate a small stack buf,
   call the libspinel_rt format helper, then sp_str_dup_external the
   result into a String object. is_utc distinguishes UTC-coerced
   times from local-zone times; the underlying epoch is the same. */
#include "sp_time.h"

/* sp_ProcessStatus is a small heap-allocated struct (pid + raw status
   word) boxed for `result[1].signaled?` dispatch. The codegen
   dereferences it in the poly-receiver path, so the layout must be
   visible to every program. */
#include "sp_process_status.h"
/* Process.spawn / Process.waitpid2 live in lib/sp_process.c, which cannot
   include this header (see the note there). Declare them here rather than
   emitting the prototypes into every generated program: neither returns int,
   so an implicit declaration mistypes the result, and a program that never
   spawns should not carry two lines about it. */
sp_int sp_process_spawn(sp_RbVal cmd, sp_RbVal args, sp_RbVal opts);
sp_RbVal sp_process_redirect_value(sp_RbVal opts, int slot, sp_bool *found, int *prior);   /* lib/sp_poly_cold.c: needs this header's Hash walk */
sp_RbVal sp_process_redirect_past_std(sp_RbVal opts);   /* lib/sp_poly_cold.c: the descriptors past 2, slot 10 of the options array */
int sp_process_open_redirect_array(sp_RbVal v, int slot, int *owned);   /* lib/sp_poly_cold.c: `out: [path, mode, perm]` */
int sp_process_open_redirect_flags(const char *path, int flags, int perm, int slot, int *owned);
void sp_system_env_check(sp_RbVal env);   /* raises as system would, before argv is built */
int sp_system_prog_env_args(sp_RbVal env, const char *prog, int argc, const char *const *argv);   /* lib/sp_process.c: prog NULL unless system([program, argv0], ...); env nil for none */
void sp_process_exec(sp_RbVal cmd, sp_RbVal args, sp_RbVal opts);   /* lib/sp_process.c: Kernel#exec, with spawn's options */
int sp_process_open_redirect(const char *path, int slot, int *owned);
void sp_process_fd_past_check(sp_RbVal v, int *owned, const char *beyond);   /* lib/sp_poly_cold.c: as below, with the ArgumentError message of the position */
void sp_process_child_fd_check(sp_RbVal opts, int n, int slot, int *owned);   /* lib/sp_poly_cold.c: [:child, n] for a standard slot names a descriptor the options redirect */
void sp_process_fd_value_check(sp_RbVal v, int *owned);   /* lib/sp_poly_cold.c: an Integer past a C int as a redirect value raises after the spawn's copies are released */
int sp_process_io_fileno(void *f, int *owned);   /* lib/sp_poly_cold.c: the descriptor of an IO redirect; a closed IO releases the spawn's copies before it raises */
extern SP_TLS int sp_process_dup_floor;   /* lib/sp_process.c: the lowest descriptor sp_process_dup_std copies to */
extern SP_TLS int sp_process_named[64], sp_process_nnamed;   /* the descriptors the options name */
int sp_process_dup_std(int fd, int slot, int *owned);   /* lib/sp_process.c: a copy of this process's descriptor fd for a redirect slot, closed with the call */
SP_NORETURN void sp_process_spawn_fail(int *owned, const char *cls, const char *msg);
sp_PolyArray *sp_process_waitpid2(sp_int pid);
sp_PolyArray *sp_process_waitall(void);
sp_int sp_process_waitpid(sp_int pid);   /* Process.wait / waitpid: the pid reaped */
sp_RbVal sp_process_wait_flags(sp_int pid, sp_int flags, int pair);   /* the waits with flags: the pid or [pid, status], nil under WNOHANG for a running child */


/* `recycle`: optional sweep hook. If non-NULL, sp_gc_collect calls
   recycle(h) on the unmarked object instead of finalize+free. The
   hook is responsible for deciding whether to keep the storage
   (pool push) or free it. Used by class-instance free-list pools. */
/* sp_gc_heap / sp_gc_bytes are defined in lib/sp_gc.c (extern via sp_gc.h). */
/* sp_gc_threshold moved to sp_alloc.c (extern, shared) */

/* ---- GC verify: opt-in mark-path validation (release-neutral) ------------
 * SPINEL_GC_VERIFY=1  before the collector invokes an object's scan hook,
 *   check that the object is a currently-registered heap allocation. If a
 *   raw/aliased pointer (e.g. into a string or builder buffer) has been put
 *   on the mark path, abort with a diagnostic at that point instead of
 *   calling through a bogus scan-function pointer (which otherwise faults at
 *   a garbage address and is near-impossible to attribute).
 * Default OFF; with it unset, behavior and codegen are unchanged. */
/* GC verify state + helpers live in lib/sp_gc.c. */

/* RUBY_PLATFORM's parts -- host arch + OS. Detected at C compile time
   so cross-builds report the target platform. Issue #890. */
#if (defined(__x86_64__) || defined(_M_X64)) && defined(_WIN32)
#  define SP_RUBY_ARCH "x64"      /* CRuby's spelling on Windows: x64-mingw-ucrt */
#elif defined(__x86_64__) || defined(_M_X64)
#  define SP_RUBY_ARCH "x86_64"
#elif defined(__aarch64__) || defined(_M_ARM64)
#  define SP_RUBY_ARCH "aarch64"
#elif defined(__i386__) || defined(_M_IX86)
#  define SP_RUBY_ARCH "i686"
#elif defined(__arm__)
#  define SP_RUBY_ARCH "arm"
#elif defined(__wasm32__)
#  define SP_RUBY_ARCH "wasm32"
#else
#  define SP_RUBY_ARCH "unknown"
#endif
#if defined(__wasi__)
#  define SP_RUBY_OS "wasi"
#elif defined(__linux__)
#  define SP_RUBY_OS "linux"
#elif defined(__APPLE__)
#  define SP_RUBY_OS "darwin"
#elif defined(__FreeBSD__)
#  define SP_RUBY_OS "freebsd"
#elif defined(__OpenBSD__)
#  define SP_RUBY_OS "openbsd"
#elif defined(__NetBSD__)
#  define SP_RUBY_OS "netbsd"
#elif defined(_WIN32)
#  define SP_RUBY_OS "mingw-ucrt"
#else
#  define SP_RUBY_OS "unknown"
#endif
/* (the program defines the frozen String from these at its first read of
   RUBY_PLATFORM: emit_engine_const_str) */

/* Process.ppid wrapper. */
static inline sp_int sp_process_ppid(void) {
  return (sp_int)getppid();
}

static inline int64_t sp_process_clock_units(sp_int clock_id, int64_t ns_per_unit) {
  struct timespec ts;
  if (clock_gettime((clockid_t)clock_id, &ts) != 0) ts.tv_sec = ts.tv_nsec = 0;
  return (int64_t)ts.tv_sec * (1000000000LL / ns_per_unit) + (int64_t)ts.tv_nsec / ns_per_unit;
}

/* Clock resolution in nanoseconds, for Process.clock_getres (#3045). */
static inline int64_t sp_process_clock_res_ns(sp_int clock_id) {
  struct timespec ts;
  if (clock_getres((clockid_t)clock_id, &ts) != 0) ts.tv_sec = ts.tv_nsec = 0;
  return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

/* ---- Encoding runtime ----
   Spinel currently assumes UTF-8 source and string data. Keep Encoding
   as a tiny value type so `__ENCODING__` and `String#encoding` can
   answer Ruby's Encoding-shaped protocol without carrying full
   transcoding state. */
/* The name is a spinel rodata-literal string (0xff marker prefix), not a bare
   C literal: it flows into sp_str_hash / sp_str_byte_len etc. as a hash key
   and String value, all of which read the marker byte at s[-1]. A bare literal
   has no controlled preceding byte, so that read is a global-buffer-overflow
   (ASAN-caught) and could spuriously hit the heap-header cache path (#282). */
static inline sp_Encoding sp_encoding_utf8(void){return(sp_Encoding){&("\xff" "UTF-8")[1]};}
static inline sp_Encoding sp_encoding_us_ascii(void){return(sp_Encoding){&("\xff" "US-ASCII")[1]};}
static inline sp_Encoding sp_encoding_binary(void){return(sp_Encoding){&("\xff" "ASCII-8BIT")[1]};}
static inline sp_Encoding sp_encoding_euc_jp(void){return(sp_Encoding){&("\xff" "EUC-JP")[1]};}
static inline sp_Encoding sp_encoding_windows_31j(void){return(sp_Encoding){&("\xff" "Windows-31J")[1]};}

/* sp_str_alloc / _raw / byte_len / set_len / from_bytes / dup_external moved to
   sp_alloc.h (shared inline over extern heap state). */

/* ---- UTF-8 helpers (used throughout the string runtime below) ---- */
/* Bytes to advance past the codepoint at p (caller guarantees *p != 0).
   Caps at NUL and validates the continuation-byte pattern, so malformed or
   truncated UTF-8 never advances past the terminator. */
/* Direct-mapped pointer-keyed cache for (byte_len, char_len). Populated lazily
   by sp_str_length / sp_utf8_byte_offset; the same entries unlock both calls
   so iterating a single string with `s.length` + `s[i]` walks UTF-8 once
   instead of per access. ASCII strings (char_len == byte_len) take an O(1)
   byte_offset fast path. Cleared at collection so freed-and-reused heap
   addresses can't leak stale entries. Skipped for sp_String wrappers (marker
   0xfd) whose buffers can move on realloc. */
/* SP_STR_LCACHE_*, sp_str_lcache, and sp_str_lcache_clear live in sp_alloc.h /
   sp_alloc.c (shared so the collector clears this TU's cache). */

/* Count UTF-8 code points in s[0..bl). The 8-byte ASCII-detect prologue skips
   bytes 8 at a time while the high bit stays clear, so pure-ASCII strings (the
   common case in the JSON / CSV / template benchmarks) run vastly faster than
   the per-byte advance loop they used to fall through. */

/* True when `s` carries one of spinel's own string markers in the
   preceding byte (0xfe heap, 0xff rodata literal). FFI returns
   a bare `const char *` whose preceding byte is whatever C variable
   sits before the buffer in memory -- using the pointer as a cache
   key without this gate aliased subsequent FFI calls into the prior
   call's cached length (#611). 0xfd (sp_String wrapper) is excluded
   too because its buffer can move on append. */

/* Issue #762: check malloc/realloc returns. On OOM, return an empty
   array rather than dereferencing NULL. */

/* Issue #858: expand `a-z` range notation in a String#delete /
   String#tr / String#count character set. `^abc` negation is
   NOT handled (separate v1 scope). Result is a malloc'd flat
   codepoint array -- caller frees. */

/* Time formatters (strftime / iso8601 / zone / inspect_v) and the cold
   value ops (cmp / add_f / add_i / sub_i / sub_t) live in lib/sp_time.c;
   the formatters return managed String bytes directly, so no trampoline
   is needed here. */

/* SP_GC_STACK_MAX, sp_gc_roots, sp_gc_nroots come from sp_gc.h / lib/sp_gc.c. */
/* Cooperative-fiber GC root storage (issue #636).
   sp_gc_roots[] holds the CURRENT fiber's active roots. When a fiber
   yields, its roots get copied out to the fiber's saved_roots buffer
   and the resuming fiber's saved_roots are copied back in -- so the
   per-fiber stacks never clobber each other through interleaved
   pushes the way they did when a single global stack was shared by
   every fiber. sp_gc_mark_all calls the hook below (installed once
   the Fiber section's setup runs) to walk every live fiber's
   saved_roots in addition to the current view. */
/* SP_GC_ROOT / SP_GC_SAVE / SP_GC_RESTORE and the _sp_gc_root_push/pop helpers
   moved to sp_gc.h (shared so lib/sp_marshal.c can root its in-flight objects).
   sp_re_mark_globals is defined below (with the regex globals it marks) and
   carries external linkage so the collector body can reach it. */
#ifndef SP_GC_MARK_STACK_MAX   /* the collector's initial mark stack (lib/sp_gc.c) */
#define SP_GC_MARK_STACK_MAX (1024*64)
#endif
/* sp_gc_cycle / sp_gc_old_bytes are in lib/sp_gc.c (extern via sp_gc.h);
   sp_gc_old_heap is collector-private to lib/sp_gc.c. */

/* GC verify support + sp_gc_collect live in lib/sp_gc.c. */
/* sp_gc_threshold_init moved to sp_alloc.c */
/* sp_oom_die + the SPINEL_MAX_HEAP_MB governor (sp_gc_enforce_mem_limit)
   live in lib/sp_gc.c. */
/* SPINEL_GC_STRESS=1: shrink the collection threshold to a few KB so a
   cycle runs at almost every allocation. A rooting hole that normal
   thresholds hide (the GC rarely lands inside the vulnerable window)
   becomes a deterministic failure; pair with SPINEL_GC_VERIFY=1. */
/* sp_gc_stress_checked moved to sp_alloc.c */
/* sp_gc_alloc / sp_gc_alloc_nogc moved to sp_alloc.h (shared inline over the
   extern heap + threshold state). */
/* GC-header frozen bit -- used for containers whose mutators are NOT
   on a hot path (hashes), so the extra cache line vs. a struct field
   doesn't matter. Arrays co-locate `frozen` in the struct instead
   (see sp_IntArray); strings use the 0xff marker / wrapper bit. */
static inline void *sp_gc_freeze(void *p) { if (p) ((sp_gc_hdr *)((char *)p - sizeof(sp_gc_hdr)))->frozen = 1; return p; }
/* `Queue#freeze` raises rather than freezing: a frozen queue could never be
   pushed to again, so Ruby refuses it outright. Names the receiver the way
   CRuby's message does. */
SP_NORETURN SP_COLD void sp_raise_cannot_freeze(const char *cls, void *p);
/* Called at the head of a path only an object the class facts miss reaches
   (a typed dispatch's fallback switch): cold and never inlined, so the C
   compiler lays that path out of the hot one. (The empty asm keeps the
   call.) */
static SP_O0_INLINE SP_NOINLINE SP_COLD void sp_cold_path(void) {
#if defined(__GNUC__)
  __asm__ __volatile__("");
#endif
}
/* marker-prefixed message: see sp_raise_frozen_array (lib/sp_alloc.h) */
static SP_O0_INLINE SP_NOINLINE SP_COLD void sp_raise_frozen_hash(void){sp_raise_cls("FrozenError",(&("\xff" "can't modify frozen Hash")[1]));}
/* Pool-aware alloc. The recycle hook is stored in the gc_hdr; sweep
   calls it on unmarked objects instead of finalize+free. The hook
   decides whether to push the storage onto a per-class free-list or
   actually free it. */
static SP_O0_INLINE void *sp_gc_alloc_pool(size_t sz, void(*scn)(void*), void(*recycle)(sp_gc_hdr*)) {
  void *p = sp_gc_alloc(sz, NULL, scn);
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)p - sizeof(sp_gc_hdr));
  h->recycle = recycle;
  sp_slab_set_fin(h);
  return p;
}
/* Re-link a previously-pooled slot back into sp_gc_heap so the next
   GC cycle visits it. Called by class _new functions when reusing
   a pooled instance. The storage was kept alive by the pool
   free-list since the last sweep unlinked it from sp_gc_heap. */
/* The heap list is shared across workers; a pooled re-link used to push onto
   it bare, racing sp_gc_alloc's push at N>1 (a lost link is a leaked-then-UAF
   header). SP_GC_HEAP_PUSH is a lock-free CAS push in the threaded build --
   the pool hit stays off the heap mutex -- and the exact plain push in the
   single-threaded one (see sp_gc.h). */
static SP_O0_INLINE void sp_gc_pool_relink(sp_gc_hdr *h) {
  /* every bit a fresh header starts with: the dead object's `frozen` (and
     `aged`) carried over made the next object of the class frozen, which is
     what the malloc fallback (the slab off: SPINEL_GC_SLAB=0, MCU targets)
     reuses pooled headers for */
  h->marked = 0; h->old = 0; h->dirty = 0; h->frozen = 0; h->aged = 0;
  if (sp_slab_owns(h)) sp_slab_relive(h);
  else SP_GC_HEAP_PUSH(h);
  sp_gc_bytes_add(h->size);
}

/* Per-class free-list pool boilerplate. SP_POOL_DEFINE(CLS) goes at
   file scope, near the class _new function. SP_POOL_NEW(CLS, scan)
   replaces the body of an `sp_gc_alloc(sizeof(sp_CLS), NULL, scan)`
   call, popping from the per-class free-list if non-empty.
   SP_POOL_DEFAULT_MAX caps each class's list; what a sweep frees past it
   goes back to the allocator. A build that cannot spare the memory (every
   object a malloc, a small heap) sets it lower. */
#ifndef SP_POOL_DEFAULT_MAX
#define SP_POOL_DEFAULT_MAX 1048576L
#endif
/* Pool concurrency (threaded build). The free lists stay SHARED across
   workers. Pushes (recycle) happen only during the stop-the-world sweep,
   where every mutator is parked -- but the sweep itself is PARALLEL
   (sp_sched_par_sweep: every parked worker sweeps its own slot), so several
   workers push onto one list at once, and a push is a CAS loop with atomic
   counters, like a pop. Pops run concurrently on any worker through the
   lock-free CAS below. Pushes and pops never overlap each other: a popped
   node can only reappear on the list via the sweep, and no sweep can run
   while a mutator is mid-pop (it is not at a safepoint), so the Treiber
   stack has no ABA window in either direction. A shared list also keeps
   recycled storage visible to every worker -- per-worker (TLS) lists would
   strand the whole recycle crop on whichever worker ran the collection.
   Single-threaded: the macros expand to the exact plain code this had. */
#ifdef SP_THREADS
static inline sp_gc_hdr *sp_pool_try_pop(sp_gc_hdr **head) {
  sp_gc_hdr *old = SP_ATOMIC_LOAD(head, __ATOMIC_ACQUIRE);
  while (old) {
    /* A stale `old` may already belong to another worker, which is
       concurrently rewriting old->next (its relink push). The atomic load
       keeps that defined; the CAS below then fails and retries with a
       fresh head, discarding the stale next. */
    sp_gc_hdr *nxt = SP_ATOMIC_LOAD(&old->next, __ATOMIC_RELAXED);
    if (SP_ATOMIC_CAS(head, &old, nxt, 1,
                                    __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) break;
  }
  return old;
}
#define SP_POOL_CTR_INC(c) SP_ATOMIC_FETCH_ADD(&(c), 1, __ATOMIC_RELAXED)
#define SP_POOL_CTR_DEC(c) SP_ATOMIC_FETCH_SUB(&(c), 1, __ATOMIC_RELAXED)
/* The cap is reserved before the push, not checked beside it: a load-then-add
   lets every concurrent sweeper see room and all of them push, overshooting
   pool_max by up to their number. Add first; over the cap, give the slot back
   and free the storage. The count rises and falls by one per over-cap sweeper
   in between, which nothing reads for anything but the same cap. */
#define SP_POOL_RECYCLE_BODY(P, h) \
    long _c = SP_ATOMIC_ADD_FETCH(&P##_pool_count, 1, __ATOMIC_RELAXED); \
    if (_c > P##_pool_max) { \
      SP_ATOMIC_FETCH_SUB(&P##_pool_count, 1, __ATOMIC_RELAXED); \
      sp_slab_free(h); SP_ATOMIC_FETCH_ADD(&P##_pool_freed, 1, __ATOMIC_RELAXED); return; \
    } \
    { sp_gc_hdr *_old; \
      do { _old = SP_ATOMIC_LOAD(&P##_pool_head, __ATOMIC_ACQUIRE); (h)->next = _old; \
      } while (!SP_ATOMIC_CAS(&P##_pool_head, &_old, (h), \
                                            0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)); } \
    { SP_ATOMIC_FETCH_ADD(&P##_pool_pushes, 1, __ATOMIC_RELAXED); \
      long _hwm = SP_ATOMIC_LOAD(&P##_pool_hwm, __ATOMIC_RELAXED); \
      while (_c > _hwm && !SP_ATOMIC_CAS(&P##_pool_hwm, &_hwm, _c, \
                                                       1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {} }
#else
static inline sp_gc_hdr *sp_pool_try_pop(sp_gc_hdr **head) {
  sp_gc_hdr *old = *head;
  if (old) *head = old->next;
  return old;
}
#define SP_POOL_CTR_INC(c) ((c)++)
#define SP_POOL_CTR_DEC(c) ((c)--)
#define SP_POOL_RECYCLE_BODY(P, h) \
    if (P##_pool_count >= P##_pool_max) { \
      sp_slab_free(h); P##_pool_freed++; return; \
    } \
    (h)->next = P##_pool_head; \
    P##_pool_head = (h); \
    P##_pool_count++; \
    P##_pool_pushes++; \
    if (P##_pool_count > P##_pool_hwm) P##_pool_hwm = P##_pool_count;
#endif
#define SP_POOL_DEFINE(CLS) \
  static sp_gc_hdr *sp_##CLS##_pool_head = NULL; \
  static long sp_##CLS##_pool_count = 0; \
  static long sp_##CLS##_pool_max = SP_POOL_DEFAULT_MAX; \
  static long sp_##CLS##_pool_pushes = 0; \
  static long sp_##CLS##_pool_pops = 0; \
  static long sp_##CLS##_pool_freed = 0; \
  static long sp_##CLS##_pool_hwm = 0; \
  /* Runs only from the sweep, so no pop can run concurrently -- but the sweep
     is PARALLEL in the threaded build (sp_sched_par_sweep: every parked worker
     sweeps its own slot), so several workers push onto this one list at once.
     A plain push there loses nodes and tears the counters; the threaded arm
     pushes with the same CAS loop sp_PolyArray_pool_recycle uses, and counts
     atomically. Single-threaded: the exact plain code this always had. */ \
  static SP_O0_INLINE void sp_##CLS##_pool_recycle(sp_gc_hdr *h) { \
    SP_POOL_RECYCLE_BODY(sp_##CLS, h) \
  }

/* With the slab on the pool is bypassed: the slab's own allocation is as
   cheap as a pop, and a pooled header is one the sweep must touch dead to
   run its recycler, where an unpooled one dies in its chunk's bitmap
   untouched (lib/sp_slab.c). The pool keeps serving the malloc fallback. */
/* What SP_POOL_NEW reads, for a function written ahead of SP_POOL_DEFINE:
   tentative definitions the definition completes. */
#define SP_POOL_DECLARE(CLS) \
  static sp_gc_hdr *sp_##CLS##_pool_head; \
  static long sp_##CLS##_pool_count; \
  static long sp_##CLS##_pool_pops; \
  static void sp_##CLS##_pool_recycle(sp_gc_hdr *h);

#define SP_POOL_NEW(CLS, SCAN) (__extension__ ({ \
  sp_##CLS *_p; \
  sp_gc_hdr *_h = sp_slab_on > 0 ? NULL : sp_pool_try_pop(&sp_##CLS##_pool_head); \
  if (_h) { \
    SP_POOL_CTR_DEC(sp_##CLS##_pool_count); \
    SP_POOL_CTR_INC(sp_##CLS##_pool_pops); \
    sp_gc_pool_relink(_h); \
    _h->recycle = sp_##CLS##_pool_recycle; \
    _p = (sp_##CLS *)((char *)_h + sizeof(sp_gc_hdr)); \
    memset(_p, 0, sizeof(sp_##CLS));   /* a recycled slot is not zeroed; a fresh one is, by the allocator */ \
    if (sp_alloc_report_on) sp_alloc_report_count((void *)(SCAN), sizeof(sp_##CLS)); \
  } \
  else if (sp_slab_on > 0) { \
    _p = (sp_##CLS *)sp_gc_alloc_sized(sizeof(sp_##CLS), SCAN); \
  } \
  else { \
    _p = (sp_##CLS *)sp_gc_alloc_pool(sizeof(sp_##CLS), SCAN, sp_##CLS##_pool_recycle); \
  } \
  _p; \
}))
/* SP_POOL_NEW for a caller that knows the class only at run time (the
   Marshal loader's table): the pool's variables by address, and the size
   and the scan as values. */
typedef struct {
  sp_gc_hdr **head; long *count, *pops; void (*recycle)(sp_gc_hdr *);
  size_t size; void (*scan)(void *);
} sp_pool_ref;
static SP_O0_INLINE SP_UNUSED void *sp_pool_new_at(const sp_pool_ref *q) {
  void *p;
  sp_gc_hdr *h = sp_slab_on > 0 ? NULL : sp_pool_try_pop(q->head);
  if (h) {
    SP_POOL_CTR_DEC(*q->count);
    SP_POOL_CTR_INC(*q->pops);
    sp_gc_pool_relink(h);
    h->recycle = q->recycle;
    p = (char *)h + sizeof(sp_gc_hdr);
    memset(p, 0, q->size);   /* a recycled slot is not zeroed; a fresh one is, by the allocator */
    if (sp_alloc_report_on) sp_alloc_report_count((void *)(q->scan), q->size);
  }
  else if (sp_slab_on > 0) p = sp_gc_alloc_sized(q->size, q->scan);
  else p = sp_gc_alloc_pool(q->size, q->scan, q->recycle);
  return p;
}

/* `Object.new` -- a sentinel object whose meaningful properties are
   identity and the instance variables instance_variable_set gives it,
   kept in a Symbol-keyed table made on the first one (no class lays them
   out). Each call returns a fresh GC-managed allocation, so two
   `Object.new` results compare as `!=` via their pointer addresses. */
typedef struct sp_Object_s {
  struct sp_SymPolyHash *ivars;
  sp_RbVal (*singleton_to_a)(sp_RbVal);
} sp_Object;
void sp_Object_scan(void *p);
static SP_O0_INLINE sp_Object *sp_Object_new(void){return(sp_Object*)sp_gc_alloc(sizeof(sp_Object),NULL,sp_Object_scan);}

/* Integer#[start, len]: the len-bit field starting at bit `start`, i.e.
   (n >> start) & ((1 << len) - 1) with Ruby's shift semantics (a negative
   count shifts the other way), clamped to the 64-bit word so an out-of-range
   start/len can't trigger an undefined shift. The receiver shift is arithmetic
   so a negative `n`'s high bits read as 1. */
/* n[i]: one bit, with the shift clamped so an out-of-range index never
   emits an undefined C shift (i >= 64 reads the sign fill; negative is 0,
   matching CRuby's infinite two's-complement view). */
static inline sp_int sp_int_bit(sp_int n, sp_int i) {
  if (i < 0) return 0;
  if (i >= (sp_int)(sizeof(sp_int) * 8)) return n < 0 ? 1 : 0;
  return (n >> i) & 1;
}
/* sp_FloatArray lives in sp_array.h (hot core inline) + lib/sp_array.c
   (cold ops). */

/* sp_PtrArray lives in sp_array.h (hot core inline) + lib/sp_array.c
   (cold ops). */

/* sp_StrArray lives in sp_array.h (hot core inline) + lib/sp_array.c
   (cold ops). sp_StrArray_from_string_range stays here because it needs
   sp_str_succ (a string-batch helper defined further down). */
/* Forward decl -- sp_str_succ is defined further down (it uses
   sp_utf8_decode); the StrArray_from_string_range loop below needs
   it visible early. */
/* String range to_a -- single-char and multi-char ASCII ranges via
   sp_str_succ. The 4096-iteration cap stops a pathological prepend-
   style infinite loop before it eats memory. */
/* Case-insensitive string compare. Portable across glibc / MinGW
   (avoids strcasecmp which lives in strings.h on POSIX and is named
   stricmp on Windows). Returns -1 / 0 / 1 like CRuby's String#casecmp. */


/* GC.stat snapshot: String=>Integer hash over the collector globals.
   full_runs derives from sp_gc_cycle / SP_GC_FULL_INTERVAL (the major
   collection cadence). */





/* sp_float_to_s now lives in sp_alloc.h (shared). Float#inspect is aliased. */
#define sp_float_inspect sp_float_to_s

/* Bound-checked clamp. The arithmetic lives in the compiled-once leaf
   helpers (sp_core.c); the validation rides here because it needs the
   error-message machinery (sp_sprintf) and Ruby float inspect, neither of
   which the decoupled sp_core.c TU links against. CRuby's Comparable#clamp
   compares min<=>max first (so a NaN bound names max), then self against
   each bound (so a NaN receiver names min); a non-NaN min>max is the
   ordinary ArgumentError. */
static inline sp_int sp_int_clamp_ck(sp_int v,sp_int lo,sp_int hi){
  if(lo>hi)sp_raise_cls("ArgumentError","min argument must be less than or equal to max argument");
  return sp_int_clamp(v,lo,hi);
}
static inline sp_float sp_float_clamp_ck(sp_float v,sp_float lo,sp_float hi){
  if(lo!=lo||hi!=hi)sp_raise_cls("ArgumentError",sp_sprintf("comparison of Float with %s failed",sp_float_to_s(hi)));
  if(lo>hi)sp_raise_cls("ArgumentError","min argument must be less than or equal to max argument");
  if(v!=v)sp_raise_cls("ArgumentError",sp_sprintf("comparison of Float with %s failed",sp_float_to_s(lo)));
  return sp_float_clamp(v,lo,hi);
}
/* clamp(range): an exclusive range with a real end cannot clamp (CRuby); an
   exclusive ENDLESS range (`1...`, noend set) can. The
   beginless/endless sentinels satisfy sp_int_clamp_ck's bounds naturally. */
sp_int sp_int_clamp_range_ck(sp_int v, sp_Range r);
/* `:name`, or `:"name"` when the name needs quoting -- shares the
   name-string predicates in lib/sp_str_cold.c with the hash-key short form. */
const char *sp_sym_inspect(sp_sym id);
static SP_O0_INLINE const char*sp_gets(void){char buf[4096];if(!SP_SIG_BLOCKING(fgets(buf,sizeof(buf),stdin)))return NULL;size_t l=strlen(buf);char*r=sp_str_alloc_raw(l+1);memcpy(r,buf,l+1);return r;}
static SP_O0_INLINE sp_StrArray*sp_readlines(void){sp_StrArray*a=sp_StrArray_new();SP_GC_ROOT(a);char buf[4096];while(SP_SIG_BLOCKING(fgets(buf,sizeof(buf),stdin))){size_t l=strlen(buf);char*r=sp_str_alloc_raw(l+1);memcpy(r,buf,l+1);sp_StrArray_push_e(a,sp_String_new_shared(r));}return a;}
/* sp_sprintf lives in libspinel_rt.a (lib/sp_cold.c); declared above. */
/* Use a temp pointer for realloc so the original buffer is not leaked
   on allocation failure. Match the perror+exit pattern used elsewhere
   (see sp_IntArray_replace) instead of returning a partial result. */

/* String#count with multiple args: intersection of charsets.
   Each additional arg further restricts which chars to count.
   sp_str_count_n(s, args[], n) computes the intersection. */
/* Issue #800: clamp l*n so a malicious input can't allocate a tiny
   buffer through size_t overflow. */
/* Issue #836: bound the multiplier so a wildly oversized request
   raises ArgumentError rather than segfaulting when malloc returns
   NULL and memcpy walks it. 1 GiB cap covers realistic use. */
/* Issue #903: String#codepoints -- one IntArray entry per UTF-8
   codepoint (not byte). Replacement-character behaviour mirrors
   sp_utf8_decode (returns the leading byte for malformed seqs). */
/* Issue #902: String#tr_s -- translate AND squeeze consecutive
   identical results into one. Walks codepoint-by-codepoint and
   collapses adjacent duplicates only among the translated bytes
   (untranslated runs keep their original characters). */
/* Build into a malloc temp and read all of `s` BEFORE the result sp_str_alloc:
   that allocation can trigger a collection, which would sweep
   an unrooted `s` mid-copy (the read-first pattern sp_str_tr/sp_str_format use). */
/* Issue #921: shrink the heap-string header length to match the
   squeezed payload -- the alloc gives bl+1 bytes, the squeezed
   write fills n<=bl, leaving the header's stored length stale.
   `bytes` / `length` consult the header (not strlen), so callers
   would see the alloc size and trailing NULs. */
/* String#squeeze(chars) -- only squeeze chars listed in the charset
   (same charset syntax as tr: a-z, ^x, etc.). Consecutive runs of
   non-listed chars pass through untouched. */
/* Multi-arg delete/squeeze: delete (or squeeze runs of) characters that
   are in the INTERSECTION of all n charset args, mirroring
   sp_str_count_n. Each arg is a charset spec (^negation, a-z ranges). */

/* Forward decl from sp_crypto.h (libspinel_rt.a). Used by
   sp_str_crypt below to provide a deterministic crypt-like
   hash without dragging in libc crypt(3). */
const char *sp_crypto_hmac_sha256_b64url(const char *key, const char *msg);

/* String#crypt -- Spinel's crypt is NOT the libc DES crypt. It
   returns `salt[0..1] || hmac_sha256(salt, password)[0..10]` as
   a 13-char string (same length as DES crypt, deterministic,
   stronger primitive). CRuby's spec says String#crypt is impl-
   defined and "should not be used for security"; this matches
   that contract while keeping outputs reproducible across
   spinel builds. Short salts get padded with '.' so the result
   still has the canonical first-2-chars-are-salt shape. */

/* String#scrub -- walk the bytes; for each valid UTF-8 lead +
   continuation sequence, copy through. For invalid bytes (lone
   continuation, truncated multi-byte, overlong, etc.), emit the
   replacement string and skip one byte. NULL replacement uses
   U+FFFD (3 UTF-8 bytes: EF BF BD), matching CRuby. */

static inline sp_int sp_str_getbyte(const char *s, sp_int i) {
  if (!s) sp_nil_recv("getbyte");
  sp_int bl = (sp_int)sp_str_byte_len(s);
  if (i < 0) i += bl;
  if (i < 0 || i >= bl) return 0;
  return (sp_int)(unsigned char)s[i];
}
/* String#getbyte: a negative index counts from the end, and an out-of-range
   index is nil -- not 0 or an adjacent byte. */
static inline sp_oint sp_str_getbyte_opt(const char *s, sp_int i) {
  if (!s) sp_nil_recv("getbyte");
  sp_int bl = (sp_int)sp_str_byte_len(s);
  if (i < 0) i += bl;
  if (i < 0 || i >= bl) return sp_oint_nil();
  return sp_oint_of((sp_int)(unsigned char)s[i]);
}

static inline const char *sp_str_uminus_val(const char *s);
static inline const char *sp_str_freeze_val(const char *s);
static const char *sp_str_dedup_as(const char *s, int ascii_name);
/* Module, Symbol and Encoding names are US-ASCII when all bytes are
   ASCII. A UTF-8 literal with the same bytes is a different fstring.
   Only static name addresses are stable keys for the worker cache. */
static SP_O0_INLINE const char *sp_str_frozen_name(const char *s) {
  static SP_TLS const char **src = NULL, **frz = NULL;
  static SP_TLS int n = 0, cap = 0;
  if (!s) return NULL;
  if (((const unsigned char *)s)[-1] != SP_STR_MARKER_STATIC)
    return sp_str_dedup_as(s, sp_str_ascii_only(s));
  for (int i = 0; i < n; i++) if (src[i] == s) return frz[i];
  if (n == cap) {
    int nc = cap ? cap * 2 : 16;
    const char **ns = (const char **)realloc((void *)src, sizeof(char *) * (size_t)nc);
    if (!ns) sp_oom_die();
    src = ns;
    const char **nf = (const char **)realloc((void *)frz, sizeof(char *) * (size_t)nc);
    if (!nf) sp_oom_die();
    frz = nf; cap = nc;
  }
  const char *f = sp_str_dedup_as(s, sp_str_ascii_only(s));
  src[n] = s; frz[n] = f; n++;
  return f;
}
static inline const char *sp_str_freeze_val(const char *s) {
  if (!s) return s;
  if (sp_str_is_locked(s)) sp_raise_locked_str();
  unsigned char m = ((const unsigned char *)s)[-1];
  if (m == SP_STR_MARKER_HEAP) {
    /* a frozen heap string is immortal, as a literal is: the sweep is told */
    ((unsigned char *)s)[-1] = SP_STR_MARKER_FROZEN;
    sp_slab_pin(s);
    return s;
  }
  if (m == SP_STR_MARKER_STATIC || m == SP_STR_MARKER_FROZEN || m != SP_STR_MARKER_PAYLOAD) {
    /* rodata literal or already frozen: copy to heap and freeze */
    if (sp_str_is_frozen_val(s)) return s;  /* already heap-frozen */
    size_t n = strlen(s);
    char *r = sp_str_alloc(n);
    memcpy(r, s, n);
    ((unsigned char *)r)[-1] = SP_STR_MARKER_FROZEN;
    sp_slab_pin(r);
    return r;
  }
  return s;
}
/* String#-@ and #dedup share one frozen String per bytes and encoding.
   The table holds each payload with its owner and is walked from the
   generated unit's roots; it is the unit's own, its frozen literals its
   first entries, and lib/sp_string.c compiles the code that keeps it. A
   generated unit with frozen literals completes the tentative definition
   of sp_fzl_lits after including the runtime. Otherwise it defaults to
   NULL. The first intern request (including boxed unary minus) seeds the
   table under the heap lock. */
static sp_fstr_table sp_fstr_tab;
static const char *const *sp_fzl_lits;
static const char *sp_str_dedup_as(const char *s, int ascii_name) {
  return sp_fstr_dedup(&sp_fstr_tab, &sp_fzl_lits, s, ascii_name);
}
static SP_O0_INLINE const char *sp_str_dedup(const char *s) {
  return sp_str_dedup_as(s, sp_str_ascii_name(s));
}
static inline const char *sp_str_uminus_val(const char *s) {
  if (SP_UNLIKELY(!s)) sp_nil_recv("-@");
  if (!sp_str_is_frozen_val(s)) return sp_str_dedup(s);
  /* A frozen String with instance state or a subclass keeps that state
     on its own object instead of entering the base String table. */
  sp_String *owner = sp_str_fd_owner(s);
  if (owner && owner->copy_on_intern) return sp_str_dedup(s);
  if (owner && (sp_ivtbl_get(owner) ||
                (sp_bsub_cls_fn && sp_bsub_cls_fn(sp_box_obj(owner, SP_BUILTIN_STRBUF)) >= 0))) return s;
  SP_GC_ROOT_STR(s);
  owner = sp_String_new_shared(s);
  SP_GC_ROOT(owner);
  return sp_fstr_intern(&sp_fstr_tab, &sp_fzl_lits, sp_String_cstr(owner));
}
/* Typed Symbol#name keeps one frozen String per Symbol. The generated
   unit owns this cache, as its Symbol ids are its own; lib/sp_string.c
   compiles the code that fills it. The bytes reader preserves its
   canonical handle's counted payload. Native and boxed names share this
   owner. */
static sp_sym_name_cache sp_sym_name_tab;
static SP_O0_INLINE SP_UNUSED sp_String *sp_sym_name_handle(sp_sym id)
{
  return sp_sym_name_handle_in(&sp_sym_name_tab, &sp_fstr_tab, &sp_fzl_lits, id);
}
static SP_O0_INLINE SP_UNUSED const char *sp_sym_name_str(sp_sym id)
{
  return sp_String_cstr(sp_sym_name_handle(id));
}
#if defined(SP_CEXT) && !defined(SPINEL_EXT_HOST)
/* The cold extension runtime reads this unit's canonical Symbol name. */
sp_String *sp_cext_sym_name_handle(sp_sym id) { return sp_sym_name_handle(id); }
#endif
/* A frozen copy of s, frozen on its own handle as .freeze and Symbol#to_s
   freeze theirs, so the collector frees it once nothing reaches it. The 0xf1
   marker sp_str_freeze_val gives a bare heap String is immortal: the copy is
   pinned and every clone of a frozen String stayed for the rest of the run. */
static inline const char *sp_str_frozen_copy(const char *s) {
  if (!s) return NULL;
  SP_GC_ROOT_STR(s);
  return sp_String_cstr(sp_String_freeze(sp_String_new_unfrozen(s)));
}
/* String#clone: a copy that preserves the frozen state, unlike #dup which always
   returns an unfrozen copy (CRuby semantics). */
static inline const char *sp_str_clone_val(const char *s) {
  if (!s) return NULL;
  if (sp_str_is_frozen_val(s)) return sp_str_frozen_copy(s);
  return sp_str_dup(s);  /* byte_len-aware: clone carries embedded NULs */
}
/* s[from, n] = val (char-based splice): prefix + val + suffix. A negative
   `from` counts from the end; out-of-range raises (RangeError for the range
   form, IndexError for the (start, len) form); an explicit negative length
   raises IndexError. Over-long spans clamp to the tail. */
/* sp_str_splice_at: moved to lib/sp_cold.c */
const char *sp_str_splice_at(const char *s, sp_int from, sp_int n, const char *val, int range_form);

/* sp_String (mutable-String builder) moved to sp_string.h / lib/sp_string.c:
   the hot construction/append core is inline in the header, the cold in-place
   mutators (prepend/insert/replace/dup) compile once in the archive. */

/* `File.open(path, mode)` without a block returns an sp_File * -- a
   GC-managed wrapper around `FILE *fp`. The finalizer fclose()s any
   still-open fp so a dropped file handle doesn't leak. `path` and
   `mode` are kept live for `f.path` / `f.mode` introspection; they
   come from the caller's already-live string slot so no extra mark
   is needed. */
/* File / IO handle ops live in libspinel_rt.a (lib/sp_io.c); the sp_File
   struct and the allocation-free op prototypes come from sp_io.h. The
   string-returning readers below use the shared String allocator. */
#include "sp_io.h"
const char *sp_File_gets(sp_File *f);
/* Read a line into a caller-provided buffer without allocating. The returned
   pointer is `buf` (or NULL at EOF); valid only until the next call. Used by
   each_line loops where the line does not escape the loop body. */
static inline const char *sp_File_gets_buf(sp_File *f, char *buf, int size) {
  if (!f || !f->fp || f->closed) return NULL;
  if (!sp_io_wait_readable(f)) return NULL;
  if (!sp_io_fgets(f, buf, size)) return NULL;
  return buf;
}
/* IO#gets with separator / limit / chomp (#2809, #2810, #2820). sep NULL
   reads to EOF; limit <= 0 means unlimited. NULL at EOF. */
const char *sp_File_gets_sep(sp_File *f, const char *sep, sp_int limit, sp_bool chomp);
const char *sp_File_gets_limit(sp_File *f, const char *sep, sp_oint limit, sp_bool chomp);
const char *sp_File_readline_limit(sp_File *f, const char *sep, sp_oint limit, sp_bool chomp);
/* IO#readlines with separator / chomp (#2820) */
sp_StrArray *sp_File_readlines_sep(sp_File *f, const char *sep, sp_bool chomp);
sp_StrArray *sp_file_readlines_sep(const char *path, const char *sep, sp_bool chomp);
/* IO#readline: gets or EOFError (#2817) */
const char *sp_File_readline_sep(sp_File *f, const char *sep, sp_int limit, sp_bool chomp);
/* IO#getc: one (UTF-8) character, nil (NULL) at EOF */
const char *sp_File_getc(sp_File *f);
const char *sp_File_readchar(sp_File *f);
sp_oint sp_File_getbyte(sp_File *f);   /* IO#getbyte: nil at EOF */
/* IO#ungetc: push back the (first byte of the) argument */
sp_RbVal sp_File_ungetc(sp_File *f, sp_RbVal v);
/* IO#readpartial / #sysread: up to n bytes, EOFError at EOF (#2812) */
const char *sp_File_readpartial(sp_File *f, sp_int n);
/* IO#readpartial(n) and #sysread(n) without a buffer: a negative n is
   ArgumentError, raised before the stream is checked, each in CRuby's words */
const char *sp_File_readpartial_checked(sp_File *f, sp_int n);
const char *sp_File_sysread_checked(sp_File *f, sp_int n);
/* The same read answering NULL at EOF instead of raising: a boxed output
   buffer is emptied before the EOFError (the codegen's output-buffer path). */
const char *sp_File_readpartial_or_nil(sp_File *f, sp_int n);
/* The same read into a shared String handle's own room: NULL at EOF, with
   the handle emptied; else the handle's bytes. */
const char *sp_File_readpartial_into(sp_File *f, sp_int n, sp_String *buf);
/* IO#pread(len, offset): read without moving the file position. */
const char *sp_File_pread(sp_File *f, sp_int len, sp_int off);
/* IO#pread(len, offset) without an output buffer: a negative length is
   CRuby's ArgumentError, raised before the stream is checked (a closed handle
   says the same). The forms with a buffer keep sp_File_pread's clamp. */
static inline const char *sp_File_pread_checked(sp_File *f, sp_int len, sp_int off) {
  if (len < 0) sp_raise_cls("ArgumentError", "negative string size (or size too big)");
  return sp_File_pread(f, len, off);
}
/* IO#pread answering NULL at EOF instead of raising, for the same reason as
   sp_File_readpartial_or_nil. */
const char *sp_File_pread_or_nil(sp_File *f, sp_int len, sp_int off);
sp_int sp_File_sysseek(sp_File *f, sp_int off, sp_int whence);
sp_RbVal sp_File_flock(sp_File *f, sp_int op);
sp_int sp_File_fsync(sp_File *f);
/* IO#putc: write one character (Integer byte or a String's first char),
   returning the argument */
sp_RbVal sp_File_putc(sp_File *f, sp_RbVal v);
/* IO.copy_stream(src, dst): both path strings (#2815); returns bytes copied */
/* IO.copy_stream(src_path, dst_path): defined out-of-line in sp_cold.c. */
sp_int sp_io_copy_stream(const char *src, const char *dst);
struct sp_StringIO_s;
typedef const char *(*sp_copy_read_fn)(struct sp_StringIO_s *, sp_RbVal);
typedef sp_int (*sp_copy_write_fn)(struct sp_StringIO_s *, const char *);
sp_int sp_io_copy_stream_range(sp_RbVal src, sp_RbVal dst, sp_RbVal length, sp_RbVal offset,
                               int sio, sp_copy_read_fn read_sio, sp_copy_write_fn write_sio);
const char *sp_io_copy_stream_read(sp_File *f);
const char *sp_slurp_stream(FILE *fp);
const char *sp_slurp_stream_err(FILE *fp, int *err);
sp_File *sp_File_set_encoding(sp_File *f, sp_RbVal ext, sp_RbVal in);
const char *sp_File_read(sp_File *f);
/* IO#read(n): read up to n bytes from the current position. Returns NULL
   (nil) at EOF for a positive n and "" for n == 0; a negative n raises
   ArgumentError. A short read produces a string of the bytes actually
   read.

   The result is BINARY whatever mode the handle was opened in -- that is what
   CRuby's read-with-a-length answers, and it is not cosmetic: indexing a text
   string is by CHARACTER, so `data[4, 4]` on WAD bytes whose first byte is a
   UTF-8 lead byte slid the window a byte to the right and read the wrong
   fields. The Doom gem's lump directory came back with one entry in forty
   naming "ODES" with a nonsense size, and the renderer then drew 1496 pixels
   out of 76800. */
const char *sp_File_read_n(sp_File *f, sp_int n);
/* A socket has no path of its own; a UNIX socket's is its bound one */
const char *sp_sock_unix_path_of(sp_File *f);
static inline const char *sp_File_path(sp_File *f) {
  return f && f->path ? f->path : f && f->is_sock ? sp_sock_unix_path_of(f) : sp_str_empty;
}
/* sp_file_join: moved to lib/sp_cold.c */
const char *sp_file_join(const char **parts, int n);
static inline sp_StrArray *sp_File_readlines(sp_File *f) {
  SP_GC_ROOT(f);
  /* each line is a new String: the array is held across its allocation */
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  const char *line;
  while ((line = sp_File_gets(f)) != NULL) sp_StrArray_push_e(a, sp_String_new_shared(line));
  return a;
}
/* IO#path and #to_path: the path a File was opened with, or "<STDIN>" and
   the like; a UNIX socket's is its own (UNIXSocket#path, sp_File_path); and
   nil for a stream with none, a pipe, another socket or IO.new on a
   descriptor, as CRuby answers. */
static inline const char *sp_IO_path(sp_File *f) {
  if (!f) return NULL;
  if (f->path && f->path[0]) return f->path;
  if (f->is_sock && strncmp(sp_io_kind_name(f), "UNIX", 4) == 0) return sp_File_path(f);
  return NULL;
}
/* sp_file_readlines: moved to lib/sp_cold.c */
sp_StrArray *sp_file_readlines(const char *path);
/* sp_file_readlines_chomp: moved to lib/sp_cold.c */
sp_StrArray *sp_file_readlines_chomp(const char *path);

/* Array#inspect for each typed array: `[elem1, elem2, ...]` with each
   element rendered via its own primitive inspect. Matches CRuby's
   Array#inspect output byte-for-byte. Returns a GC-managed C string. */
/* The inspect helpers NULL-guard their receiver: a NULL array can
   reach here when an unresolved call (e.g. an unsupported Array method)
   emits a 0 placeholder that flows into `.inspect`, and dereferencing
   a->len would segfault. Rendering "[]" stops the crash and degrades to
   the same shape as the empty-array case. */
/* Symbol arrays share the IntArray representation (sp_sym = sp_int),
   but each element is rendered as ":name" via sp_sym_to_s. */
static inline const char*sp_SymArray_inspect(sp_IntArray*a){return a?sp_inspect_container(sp_box_obj(a,SP_BUILTIN_SYM_ARRAY)):"[]";}
/* PtrArray elements are object pointers without a per-element class
   tag, so we render them as `#<Object>` rather than recursing. */
/* Nested-array inspect: when codegen knows the ptr_array's element
   type is one of the four built-in T_array shapes, recurse into the
   matching primitive inspect . */
static SP_O0_INLINE const char*sp_IntArrayPtrArray_inspect(sp_PtrArray*a){SP_GC_ROOT(a);sp_String*s=sp_String_new("[");SP_GC_ROOT(s);for(sp_int i=0;i<a->len;i++){if(i>0)sp_String_append(s,", ");sp_String_append(s,sp_IntArray_inspect((sp_IntArray*)a->data[i]));}sp_String_append(s,"]");return sp_str_dup(s->data);}
/* Issue #742: Array#combination(k) on int_array -- emit all
   k-element ordered combinations as a PtrArray of IntArrays. */
/* Array#combination / repeated_combination / permutation / repeated_permutation
   over an int array: defined out-of-line in sp_cold.c (lib-only helpers). */
sp_PtrArray *sp_IntArray_combination(sp_IntArray *a, sp_int k);
sp_PtrArray *sp_IntArray_repeated_combination(sp_IntArray *a, sp_int k);
sp_PtrArray *sp_IntArray_permutation(sp_IntArray *a, sp_int k);
sp_PtrArray *sp_IntArray_repeated_permutation(sp_IntArray *a, sp_int k);
static SP_O0_INLINE const char*sp_FloatArrayPtrArray_inspect(sp_PtrArray*a){SP_GC_ROOT(a);sp_String*s=sp_String_new("[");SP_GC_ROOT(s);for(sp_int i=0;i<a->len;i++){if(i>0)sp_String_append(s,", ");sp_String_append(s,sp_FloatArray_inspect((sp_FloatArray*)a->data[i]));}sp_String_append(s,"]");return sp_str_dup(s->data);}
static SP_O0_INLINE const char*sp_StrArrayPtrArray_inspect(sp_PtrArray*a){SP_GC_ROOT(a);sp_String*s=sp_String_new("[");SP_GC_ROOT(s);for(sp_int i=0;i<a->len;i++){if(i>0)sp_String_append(s,", ");sp_String_append(s,sp_StrArray_inspect((sp_StrArray*)a->data[i]));}sp_String_append(s,"]");return sp_str_dup(s->data);}
/* sp_PolyArrayPtrArray_inspect lives below sp_PolyArray_inspect's
   forward declaration (sp_PolyArray isn't defined until ~2542). */
static SP_O0_INLINE const char*sp_SymArrayPtrArray_inspect(sp_PtrArray*a){SP_GC_ROOT(a);sp_String*s=sp_String_new("[");SP_GC_ROOT(s);for(sp_int i=0;i<a->len;i++){if(i>0)sp_String_append(s,", ");sp_String_append(s,sp_SymArray_inspect((sp_IntArray*)a->data[i]));}sp_String_append(s,"]");return sp_str_dup(s->data);}
/* issue #526: join for a sp_PtrArray of sp_String* (mutable_str_ptr_array).
   Sibling to sp_StrArray_join, but takes advantage of sp_String's known
   length: two-pass -- sum the exact total, sp_str_alloc once, then memcpy
   each element by its s->len (preserves embedded NULs). Avoids the
   realloc-grow loop's leak-on-failure and long-separator overflow
   risks, and skips an intermediate malloc'd buffer. NULL entries
   contribute zero length. */

#ifdef __FreeBSD__

#define MAP_NORESERVE 0

#endif

/* Regexp engine (link with libspre.a from lib/regexp/) */

/* Regexp globals: $1-$9 captures */
/* Unset captures are NULL. A non-null byte view has a marker at s[-1]. */

/* Symbolic back-references populated alongside the numbered captures.
   Read by codegen's BackReferenceReadNode arm:
     $&  -> sp_re_match_str (the whole matched substring)
     $`  -> sp_re_match_pre  (substring before the match)
     $'  -> sp_re_match_post (substring after the match)
   $~ falls back to $& since Spinel has no MatchData wrapper. */

/* ARGV's byte views keep their String owners live through the global mark. */
#ifdef SPINEL_EXT_HOST
extern sp_Argv sp_argv;
#else
sp_Argv sp_argv;   /* type in sp_argf.h; storage here, populated by main() */
#endif
/* ARGV as the general Array (sp_argf.h), in lib/sp_poly_cold.c */
sp_PolyArray *sp_get_ARGV_poly(void);
static const char *sp_program_name = SPL("");
/* `$\ = s`: what Kernel#print writes after its arguments; NULL (nil) until assigned */
static const char *sp_ors = NULL;

/* ARGF: a pseudo-IO that reads the files named in ARGV in sequence, or stdin
   when ARGV is empty (a `-` filename also means stdin). The state is a single
   global; the ARGF constant is a marker pointer to it. */
#ifdef SPINEL_EXT_HOST
extern sp_Argf sp_argf_obj;
#else
sp_Argf sp_argf_obj = {NULL, 0, NULL};   /* type in sp_argf.h */
#endif
/* `$/` (sp_alloc.h): written only by a program that assigns it */
#ifndef SPINEL_EXT_HOST
const char *sp_rs = NULL;
int sp_rs_set = 0;
#endif
/* ENV's one object (sp_argf.h) */
#ifndef SPINEL_EXT_HOST
sp_env_object sp_env_obj = {0};
#endif
/* ENV boxed: the one object under its own class id, so it keeps its
   identity in a slot that holds other values too (#11340) */
static inline sp_RbVal sp_box_env(sp_env_object *e) { return sp_box_obj((void *)e, SP_BUILTIN_ENV); }
/* A call on a boxed value that may be ENV reads ENV through a String Hash of
   the environment taken at the call (its marked snapshot, whose stores,
   deletes and clear go on to the environment, lib/sp_hash.c): the boxed
   dispatch's Hash arms then answer it as ENV's own read would. Any other
   value is itself. */
static inline sp_RbVal sp_env_box_read(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENV) return sp_box_obj((void *)sp_env_value(), SP_BUILTIN_STR_STR_HASH);
  return v;
}

/* The in-flight exception state, the proc-return homes and the break and
   throw values are marked by lib/sp_exc.c: it owns what they walk, and a
   marker here was compiled into every program. The at_exit hooks are the
   TU's own (the table is static below). */
void sp_mark_in_flight_exceptions(void);   /* lib/sp_exc.c */
void sp_mark_proc_homes(void);   /* lib/sp_exc.c */
void sp_mark_brk_vals(void);   /* lib/sp_exc.c */
/* Mark the registered at_exit hooks; defined with the hook table further down. */
static void sp_mark_at_exit_hooks(void);

/* The global mark retains the String owners of regexp capture views. */
/* sp_fiber_root.storage needs marking here because sp_fiber_root is
   a static (not sp_gc_alloc'd), so its normal sp_Fiber_scan never
   runs via the heap walker. Without this, top-level `Fiber[:k] = v`
   writes get prematurely collected. The forward declaration is
   needed because sp_fiber_root is defined further down in the
   Fiber runtime block. */
/* External linkage: lib/sp_gc.c's sp_gc_mark_all reaches this by name. */
extern SP_TLS sp_RbVal _sp_proc_poly_args[SP_PROC_ARG_SLOTS];   /* the proc calling convention's side channel, defined below */
extern SP_TLS sp_RbVal _sp_proc_poly_ret;
/* The block passed to a first-class proc's .call { } (#2648). It is the
   call's own: sp_proc_call_blk sets it immediately before entering the proc
   body, and every other entry, sp_proc_call, sets it to NULL, so a body
   finds here the block of the call that entered it and never one an
   earlier call left behind. A `&b` prologue, or a Method#to_proc
   trampoline that passes one on, reads it first thing, before anything
   it runs can enter another proc; any other body ignores it. A block
   published ahead of the call and consumed only by a body with `&b`
   leaked into the next such body that ran without one (`f.call(1) { }`
   into a `proc { |a| }`, then `g.call(2)` bound it), and an argument that
   called a `&b` proc took the block meant for the outer call. The caller
   keeps the block rooted for the call's extent. Defined below, beside the
   other channels of this ABI, and like them one variable in an extension
   host too: sp_proc_call_blk, inlined into the host's TU, and the kernel's
   sp_proc_call and proc bodies must meet in the same slot. */
extern SP_TLS sp_Proc *_sp_proc_blk;
void sp_mark_rt_roots(void);   /* lib/sp_cold.c */
void sp_mark_rt_late_roots(const char *program_name, const char *ors);   /* lib/sp_exc.c */
/* SP_COLD: every program compiles this hook, and it runs once per collection,
   not once per object. Hot, the sub-markers inline into it at full size: 4,334
   of the 9,383 RTL lines of `puts 1`. Cold, cc optimizes it for size and keeps
   sp_mark_string and sp_mark_rbval out of line (1,312 lines), and cc1 runs ~15%
   fewer instructions on that program. */
SP_COLD static SP_O0_INLINE void sp_re_mark_globals(void) {
  /* The sub-markers below are static and inline away, so a fault in one of
     them reports as this frame with nothing to distinguish them. Under verify,
     name the group being walked: `phase=globals` alone cannot say whether the
     bad pointer came from the regex registers, the exception stack, a
     proc-return home, a break value or fiber storage (#3404). Costs a store
     per group and only when verify is on. */
#define SP_GLB_PHASE(x) do { if (sp_gc_verify_on()) sp_gc_dbg_phase = (x); } while (0)
  /* the regex registers, ARGV and ARGF, the top-level self and the proc
     calling convention's side channel: lib/sp_cold.c, compiled once rather
     than in every program */
  sp_mark_rt_roots();
  SP_GLB_PHASE("globals:fstrings");
  sp_fstr_mark(&sp_fstr_tab);
  SP_GLB_PHASE("globals:symbol-names");
  sp_sym_name_cache_mark(&sp_sym_name_tab);
  SP_GLB_PHASE("globals:exceptions");
  /* the exception stack, the proc-return homes, the break values, the main
     fiber's storage and the global Strings, this unit's $0 and $\ among
     them: lib/sp_exc.c, where sp_mark_string is compiled once */
  sp_mark_rt_late_roots(sp_program_name, sp_ors);
  SP_GLB_PHASE("globals:at-exit");
  sp_mark_at_exit_hooks();
  SP_GLB_PHASE("globals");
#undef SP_GLB_PHASE
}

/* Hand the collector (lib/sp_gc.c) this TU's root-marking hook.
   Runs before main, so the hook is set before the first
   allocation can trigger a collection. */
#ifndef SP_GC_NONE   /* (--gc=none: no collection marks them) */
SP_CONSTRUCTOR static void sp_gc_install_tu_hooks(void) {
  sp_gc_mark_globals_hook = sp_re_mark_globals;
}
#endif

/* `$+` / `$LAST_PAREN_MATCH` -- contents of the highest-indexed group
   that participated in the match (sp_re_last_paren_match). NULL when no group matched
   (codegen ternary falls back to ""). Matches CRuby's behaviour:
   for /(a)(b)?/ matching "a", $+ is "a"; for /(a)(b)/ matching "ab",
   $+ is "b". */


/* `=~` returns the match position (0-indexed) or -1 on miss.
   Codegen's regex truthy check (regex_match_call_node? arm in
   compile_cond_expr) compares against -1 so match-at-position-0
   is correctly truthy. Direct value use lines up with CRuby's
   `String#=~` int semantics: "abc" =~ /b/ -> 1, not 2. */

/* `s.rindex(regex)` -- last match start, in BYTE offset (matches
   the way sp_str_rindex reports indices for plain-string search;
   codepoint translation would require a UTF-8 walk and the
   handful of call sites that consume rindex don't need it).
   Walks forward through successive matches and remembers the
   latest start. Issue #504: previously the codegen routed
   `s.rindex(/re/)` to sp_str_rindex(s, 0) and SEGV'd at
   strlen(NULL). Returns -1 on no match. */

/* `s.rpartition(regex)` -> [before, last_match, after]. On no match Ruby
   returns ["", "", s] (the whole string lands in the last slot). Walks
   forward to the final match span, mirroring sp_re_rindex. */


/* Issue #869: Regexp#match?(str, pos) starts matching at byte
   offset `pos`. Negative pos counts from the end (CRuby compat).
   Out-of-range pos returns false. */

/* Issue #855: expand `\1`..`\9` / `\&` / `\0` backreferences in
   the replacement string against the current caps[] array. `\\`
   is a literal backslash. Writes to *out_io at *olen_io, growing
   *out_io / *cap_io as needed. */








/* NaN-boxed polymorphic value */
typedef uint64_t sp_RbValue;
#define SP_TAG_INT 0
#define SP_TAG_FLT 2
#define SP_TAG_BOOL 3
#define SP_TAG_NIL 4
#define SP_TAG_OBJ 5
#define SP_TAG_SYM 6
/* Class values boxed into a poly slot (e.g.
   as ancestors-array elements). cls_id of the sp_RbVal carries
   the boxed sp_Class's cls_id directly so unboxing is just a
   field read. */
#define SP_TAG_CLASS 7
/* Encoding values boxed into a poly slot. v.s carries the canonical
   encoding name (`"UTF-8"` in Spinel's current runtime model). */
#define SP_TAG_ENCODING 8
/* Arbitrary-precision integer boxed into a poly slot. v.p is a
   GC-allocated sp_Bigint* (so a heterogeneous Array/Hash can hold a
   bignum, and --int-overflow=promote can box an overflow result). */
#define SP_TAG_BIGINT 9
/* Negative cls_id values let SP_TAG_OBJ also carry built-in pointer
   types (IntArray, FloatArray, ...) -- avoids minting a new SP_TAG_*
   per type. Non-negative cls_id stays an index into the user-class
   table as before. The element-type tag and the array cls_id are
   paired by `array_cls_id = -element_tag - 1`. */
struct sp_Exception_s;
/* Hash variant cls_ids -- boxed into the cls_id of a poly slot so
   Hash#dig can recover the concrete hash type at runtime. */
/* SP_BUILTIN_FOREIGN_PTR (-25), SP_BUILTIN_COMPLEX (-26) and
   SP_BUILTIN_RATIONAL (-27) are defined in sp_gc.h (shared with lib readers). */
/* sp_RbVal is defined in sp_gc.h (the mark helpers dispatch on its tag). */
/* Forward declarations for the bigint API the poly helpers below call; the
   full prototypes live further down (near the bigint runtime block). */
typedef struct sp_Bigint sp_Bigint;
const char *sp_bigint_to_s(sp_Bigint *b);
const char *sp_bigint_to_s_base(sp_Bigint *b, sp_int base);
int sp_bigint_even_p(sp_Bigint *b);
sp_Bigint *sp_bigint_abs_v(sp_Bigint *b);
sp_int sp_bigint_bit_length(sp_Bigint *b);
sp_int sp_bigint_int_size(sp_Bigint *b);   /* Integer#size */
int64_t sp_bigint_to_int(sp_Bigint *b);
double sp_bigint_to_double(sp_Bigint *b);
int sp_bigint_cmp(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_new_int(int64_t v);
sp_Bigint *sp_bigint_new_double(double d);
sp_Bigint *sp_bigint_add(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_sub(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_mul(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_gcd(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_lcm(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_div(sp_Bigint *a, sp_Bigint *b);   /* sp_box_brat reduces via div */
sp_Bigint *sp_bigint_shl(sp_Bigint *a, int64_t n);
sp_Bigint *sp_bigint_pow(sp_Bigint *base, int64_t exp);
sp_Bigint *sp_bigint_round_prec(sp_Bigint *b, int64_t ndigits, int mode);
sp_Bigint *sp_bigint_isqrt(sp_Bigint *a);
sp_int sp_bigint_digits_buf(sp_Bigint *a, sp_int base, sp_int **out);
int sp_bigint_sign(sp_Bigint *b);
size_t sp_bigint_byte_len(sp_Bigint *b);
size_t sp_bigint_to_le_bytes(sp_Bigint *b, unsigned char *out, size_t cap);
sp_Bigint *sp_bigint_from_le_bytes(int negative, const unsigned char *bytes, size_t n);
/* Ruby integer shifts: a negative count shifts the other way, and a count at or
   beyond the word width saturates (arithmetic for a right shift of a negative).
   A bare C shift by a negative or >= width count is undefined behaviour, so any
   non-constant / possibly-negative shift routes through these. (A left shift
   past the word width truly overflows to a Bignum in Ruby; int mode can't hold
   it, so it saturates to 0 -- the Bignum-promotion path handles the real case.) */
static inline sp_int sp_int_shl(sp_int a, sp_int n) {
  /* the word's width, not 64: a 32-bit sp_int shifted by 32 or more is C UB,
     and read as 0 here where Ruby has a Bignum (or the overflow raise) */
  const sp_int w = (sp_int)(sizeof(sp_int) * 8);
  if (n < 0) { sp_int s = -n; return s >= w ? (a < 0 ? -1 : 0) : (a >> s); }
#ifdef SP_INT_OVERFLOW_MODE_WRAP
  return n >= w ? 0 : (sp_int)((uintptr_t)a << n);
#else
  /* Ruby promotes to Bignum here; under raise mode that is an overflow. Shift
     in unsigned space: a signed shift into the sign bit is C UB. */
  if (n >= w) {
    if (a != 0) sp_raise_cls("RangeError", "integer overflow in <<");
    return 0;
  }
  sp_int r = (sp_int)((uintptr_t)a << n);
  if ((r >> n) != a) sp_raise_cls("RangeError", "integer overflow in <<");
  return r;
#endif
}
static inline sp_int sp_int_shr(sp_int a, sp_int n) {
  const sp_int w = (sp_int)(sizeof(sp_int) * 8);
  if (n < 0) return sp_int_shl(a, -n);
  return n >= w ? (a < 0 ? -1 : 0) : (a >> n);
}
/* A class known only by name (an exception's cls_name -- the id table covers
   only a few exception classes, but the name is complete for all of them,
   including the open-ended Errno:: family). Marked with a sentinel cls_id so
   the SP_TAG_CLASS arms read the name from v.s instead of resolving v.i. The
   name points into rodata (see sp_exc_gc_scan), so no GC marking is needed.
   SP_CLASS_BY_NAME itself now lives in sp_types.h (needed by sp_box_class_name
   in sp_alloc.h). */
/* A poly value as a sp_Bigint*, so the bigint comparison/arith helpers can take
   a mixed operand uniformly. Total (never NULL, since sp_bigint_cmp derefs):
   a float truncates (harmless -- a bignum is always outside float-fraction
   range) and a non-numeric collapses to 0 (a type mismatch Ruby would raise
   on; Spinel yields a defined result instead of crashing). */
/* fwd: the boxed division family below needs these, and their declarations
   come later in this header. */
sp_Bigint *sp_bigint_div(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_mod(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_remainder(sp_Bigint *a, sp_Bigint *b);
static SP_O0_INLINE sp_Bigint *sp_poly_as_bigint(sp_RbVal v) {
  if (v.tag == SP_TAG_BIGINT) return (sp_Bigint *)v.v.p;
  if (v.tag == SP_TAG_INT) return sp_bigint_new_int(v.v.i);
  if (v.tag == SP_TAG_FLT) (void)sp_float_to_i_checked(v.v.f);
  if (v.tag == SP_TAG_FLT) return sp_bigint_new_int((int64_t)v.v.f);
  return sp_bigint_new_int(0);
}
/* the same, with a boxed nil answering NULL, which is a Bignum slot's nil */
static SP_O0_INLINE sp_Bigint *sp_poly_as_bigint_or_nil(sp_RbVal v) {
  return v.tag == SP_TAG_NIL ? NULL : sp_poly_as_bigint(v);
}

/* every non-value-type sp_<C> starts
   with `sp_int cls_id`. Read it back from a void* when
   the static type at the call site has lost the cls_id (e.g.
   sp_PtrArray_get returning void*). NULL-safe via the guard
   on p; expects p to actually point at a user-class struct
   when non-NULL. */
static inline sp_int sp_obj_cls_id_of(void *p) { return p ? *(sp_int *)p : 0; }
/* int? siblings of the String#index family. Same not-found
   semantics as the _poly variants, but the result is an sp_oint
   rather than a boxed sp_RbVal -- keeps the
   `i = s.index(sub); return ... if i.nil?; i + 1` idiom on the
   direct integer arithmetic path. */
/* `s.index(regex)` -- first match start (byte offset, as sp_re_match reports;
   matches the rindex regex variant, which also reports bytes). sp_re_match
   sets $~ as a side effect, which CRuby's String#index(regex) also does.
   Boxed Integer | nil. The plain-string path would lower the regex pattern to
   0 and feed a bogus arg to sp_str_index_opt. */
/* CRuby-compatible =~ wrapper: SP_TAG_INT(pos) on match, SP_TAG_NIL
   on miss. Codegen routes the `=~` operator here so
   `("abc" =~ /xyz/).nil?` answers true and `puts("abc" =~ /xyz/)`
   prints an empty line, matching CRuby. The raw `sp_re_match`
   (returning -1) stays available for internal callers needing the
   raw form. */

/* renderers live in sp_re.c; declared through void* to avoid the engine header */
const char *sp_re_inspect_str(void *pat);
const char *sp_re_to_s_str(void *pat);
const char *sp_re_source(void *pat);
uint32_t sp_re_source_len(void *pat);
/* Regexp#source as a spinel string. pat->source is a plain malloc'd C buffer,
   so handing it to the Ruby side directly ends the value at an embedded NUL:
   the length comes from the pattern instead. */
static SP_O0_INLINE const char *sp_re_source_str(void *pat) {
  const char *s = sp_re_source(pat);
  if (!s) return sp_str_empty;
  const char *r = sp_str_from_bytes(s, (size_t)sp_re_source_len(pat));
  /* a BINARY Regexp's text is BINARY, as CRuby's */
  return sp_re_encoding_kind(pat) == 2 ? sp_str_as_binary(r) : r;
}
sp_int sp_re_options(void *pat);
sp_bool sp_re_fixed_encoding_p(void *pat);
int sp_re_encoding_kind(void *pat);
uint32_t sp_re_union_flag(void *pat);
uint32_t sp_re_union_str_flag(const char *s);
const char *sp_re_union_part(void *pat, uint32_t *flags);
const char *sp_re_union_part_str(const char *s, uint32_t *flags);
sp_bool sp_re_eq(void *a, void *b);
extern SP_TLS const mrb_regexp_pattern *sp_re_last_pat;
sp_bool sp_re_casefold_p(void *pat);
uint32_t sp_re_raw_flags(void *pat);
uint32_t sp_re_opts_to_flags(sp_int o);
sp_RbVal sp_box_proc(void *p);   /* lib/sp_proc.c */

/* CRuby-compatible Array#index / #rindex / #find_index: returns
   sp_RbVal (nil tag for not-found, int tag with the position when
   found). spinel's raw `_index` helpers return the -1 sentinel,
   which diverges from CRuby's nil. Codegen routes
   `arr.index(x)` / `arr.find_index(x)` / `arr.rindex(x)` through
   these `_poly` wrappers so `.nil?` / `== nil` / `inspect` etc.
   on the result behave the CRuby way. Sibling to
   `sp_str_index_poly` above; same widening rationale.
   Issue raised during #585 follow-up: spinel positions itself
   as a Ruby SUBSET, so documented Ruby APIs must match CRuby
   behavior. */
/* int? siblings of the *_index_poly wrappers above. Same not-found
   semantics, but answer an sp_oint instead of
   boxing into sp_RbVal. Used when the call site's static type
   tracking carries the result as int? rather than poly -- eliminates
   the box/unbox round-trip for the common `i = arr.index(x);
   i.nil? ? ... : <use i as int>` idiom. */

/* Big Rational: a Rational whose numerator/denominator do not fit sp_int, so
   it holds two sp_Bigint* instead of the by-value int Rational (#2469). The two
   representations coexist -- an int Rational stays the fast value type, a big
   Rational is a boxed object that flows through the poly paths. */
/* real ** complex = exp(e * clog(base)): base>0 uses a real log, base<0 the
   principal branch (ln|base| + i*pi), base==0 is 0. Both result components are
   Float-classed (fl = 3). */
sp_Complex sp_real_pow_complex(sp_float base, sp_Complex e);
/* sp_Range_inspect moved to lib/sp_format.c (cold). */
/* sp_Time_inspect moved to lib/sp_format.c (cold). */
#if defined(SPINEL_EXT_HOST) || defined(SPINEL_EXT_KERNEL)
const char *sp_class_to_s(sp_Class c);
#else
static const char *sp_class_to_s(sp_Class c); /* fwd decl: sp_poly_puts' SP_TAG_CLASS arm */
#endif
/* The class-name table is generated per program; lib/sp_poly_cold.c reaches it
   through this hook, which the generated unit sets (as it does sp_sym_name_fn). */
extern const char *(*sp_class_name_fn)(sp_Class);
/* Name of a boxed SP_TAG_CLASS value: a name-backed box carries it in v.s,
   otherwise resolve the cls_id through the generated id->name table. */
static inline const char *sp_class_val_name(sp_RbVal v) {
  if (v.cls_id == SP_CLASS_BY_NAME) return v.v.s ? v.v.s : "";
  sp_Class _c = {v.v.i, NULL};
  return sp_class_to_s(_c);
}
/* The print form of a boxed class (to_s, inspect, error messages). A program
   with Class.new classes installs the table that prints them (an unnamed one
   prints CRuby's #<Class:0x...>), while sp_class_val_name stays the identity
   key; any other program prints the name. */
extern const char *(*sp_class_display_fn)(sp_Class);
static inline const char *sp_class_val_display(sp_RbVal v) {
  if (v.cls_id == SP_CLASS_BY_NAME) {   /* a name that is a Class.new class's key prints as that class */
    sp_Class _n = {-1, v.v.s ? v.v.s : ""};
    return sp_class_display_fn ? sp_class_display_fn(_n) : _n.name;
  }
  sp_Class _c = {v.v.i, NULL};
  return sp_class_display_fn ? sp_class_display_fn(_c) : sp_class_to_s(_c);
}
/* A class method to_s or inspect a class of the program defines answers
   for it where the class is printed: a program with one installs these,
   which answer NULL for any other class */
extern sp_RbVal (*sp_class_user_to_s_fn)(sp_Class, int *);
extern sp_RbVal (*sp_class_user_inspect_fn)(sp_Class, int *);
extern sp_RbVal (*sp_class_user_to_str_fn)(sp_Class, int *);
extern sp_RbVal (*sp_class_user_to_hash_fn)(sp_Class, int *);
/* ...and a class method name of the program's, which a NoMethodError's text
   asks for the class it names (sp_nomethod_class_text), as CRuby does; a
   String answers, nil or any other value passes on to the display form */
extern sp_RbVal (*sp_class_user_name_fn)(sp_Class, int *);
/* the generated inspect table of class values (`K(keyword_init: true)` for a
   keyword_init Struct class), installed where the program has such a class */
extern const char *(*sp_class_inspect_name_fn)(sp_Class);
/* the program's own Array#inspect, for an Array printed boxed (sp_poly_inspect),
   NULL where it has none */
extern const char *(*sp_array_user_inspect_fn)(sp_RbVal);
/* the program's own String#inspect, for a String printed boxed (sp_poly_inspect), NULL where it has none */
extern const char *(*sp_str_user_inspect_fn)(sp_RbVal);
/* the program's own Hash#inspect, for a Hash printed boxed (sp_poly_inspect), NULL where it has none; pp lays a
   Hash out itself, as it does an Array */
extern const char *(*sp_hash_user_inspect_fn)(sp_RbVal);
/* sp_poly_inspect as pp prints it: the program's own Array#inspect is left
   out, as CRuby's pp lays an Array out itself (sp_pp_printing is set while
   it runs) */
extern SP_TLS int sp_pp_printing;
const char *sp_pp_inspect(sp_RbVal v);
/* the entry of the program's own #inspect, #to_s or #message: the flag is
   cleared for the method and set back to its value at entry when the method
   returns (SP_CLEANUP), so pp prints the rest of its value as before */
static inline int sp_pp_user_enter(void) { int w = sp_pp_printing; sp_pp_printing = 0; return w; }
static inline void sp_pp_user_leave(int *w) { sp_pp_printing = *w; }
/* a call into the program's own #inspect or #to_s from a boxed render:
   sp_pp_printing is cleared for it, so inside that method p and inspect run
   the program's Array#inspect as outside a pp */
#define SP_PP_USER(e) ({ int _ppw = sp_pp_printing; sp_pp_printing = 0; \
  __typeof__(e) _ppr = (e); sp_pp_printing = _ppw; _ppr; })
/* (and a String some emitters answer boxed, a String-typed read whose nil
   or raise arm is a box: the box's String, the handle it holds, or nil) */
static inline const char *sp_strface_b_box(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id == SP_BUILTIN_STRBUF ||
       (v.cls_id >= 0 && sp_class_kind_of_name_fn && sp_class_kind_of_name_fn(v.cls_id, "String"))))
    return ((sp_String *)v.v.p)->data;
  return NULL;
}
const char *sp_obj_to_s_fallback(sp_RbVal v);
static inline const char *sp_class_val_user_bytes(sp_RbVal v, sp_RbVal (*fn)(sp_Class, int *),
                                                  size_t *length) {
  if (fn && v.cls_id != SP_CLASS_BY_NAME) {
    int found;
    const char *s = sp_strface_b_box(fn((sp_Class){v.v.i, NULL}, &found));
    if (found) {
      if (!s) s = sp_obj_to_s_fallback(v);
      if (length) *length = sp_str_byte_len(s);
      return s;
    }
  }
  const char *name = sp_class_val_display(v);
  if (length) *length = strlen(name);
  return name;
}
static inline const char *sp_class_val_user(sp_RbVal v, sp_RbVal (*fn)(sp_Class, int *)) {
  return sp_class_val_user_bytes(v, fn, NULL);
}
/* A program that reopens a builtin class (`class Module ... end`) gives the
   reopening a user class id of its own, while the builtin's values (a class
   value's #class, an Integer) keep the builtin id. The generated unit maps
   the reopening's id to the builtin's so both name one class. */
#ifdef SP_TU_REOPENS_BUILTIN_CLASS
static int sp_reopened_builtin_id(int cls_id);
#endif
/* A singleton class's superclass and ancestors are not modeled: asked of
   one, they raise rather than answer as for some other class. */
static inline void sp_sclass_unmodeled(sp_Class c) {
  if (sp_class_sclass_p(c))
    sp_raise_cls("NotImplementedError", "spinel: the ancestry of a singleton class is not modeled");
}
/* The superclass of a builtin class, by its id or its name; nil for
   BasicObject's and Object for an id it does not know (lib/sp_poly_cold.c).
   The generated class-chain walks step through it past a program's classes. */
sp_Class sp_builtin_superclass(sp_Class c);
/* The builtin class of a boxed runtime value (SP_TAG_OBJ, a negative
   cls_id other than a Method's), for the generated sp_poly_get_class
   (lib/sp_poly_cold.c). */
sp_Class sp_poly_builtin_class(sp_RbVal v);
/* The ancestors walk past a program's classes, from builtin class cur,
   handing each ancestor to the program's step (lib/sp_poly_cold.c). */
int sp_builtin_anc_walk(sp_Class cur, sp_Class want, sp_int want_id, sp_PolyArray *a,
                        int (*step)(sp_PolyArray *, sp_Class, sp_RbVal));
/* sp_class_eq's arm for a class known by name: two sp_class_to_s, a root and
   a strcmp. Out of line, it is compiled once per program instead of at each
   of the dozens of places sp_class_eq inlines into (the ancestors walk behind
   is_a?, ===, <= has about a dozen); those keep the id compare, the common
   case. */
static SP_NOINLINE sp_bool sp_class_eq_by_name(sp_Class a, sp_Class b) {
  /* (the first name rooted while the second is built: sp_poly_eq_slow) */
  const char *an = sp_class_to_s(a); SP_GC_ROOT_STR(an);
  const char *bn = sp_class_to_s(b);
  return (an && bn) ? strcmp(an, bn) == 0 : an == bn;
}
/* Class identity: a name-backed class compares by its (complete) name, so it
   equals the id-backed class of the same name. */
static inline sp_bool sp_class_eq(sp_Class a, sp_Class b) {
#ifdef SP_TU_REOPENS_BUILTIN_CLASS
  if (!a.name && !b.name)
    return a.cls_id == b.cls_id ||
           sp_reopened_builtin_id(a.cls_id) == sp_reopened_builtin_id(b.cls_id);
#else
  if (!a.name && !b.name) return a.cls_id == b.cls_id;
#endif
  return sp_class_eq_by_name(a, b);
}
/* The id sp_class_eq compares a class with no name by, against a builtin's
   (whose own id is its own): a reopening's is the builtin's. */
static inline sp_int sp_class_eq_id(sp_int id) {
#ifdef SP_TU_REOPENS_BUILTIN_CLASS
  return sp_reopened_builtin_id(id);
#else
  return id;
#endif
}
const char *sp_poly_to_s(sp_RbVal v);   /* defined below; used by the user-object arm */
struct sp_OpenStruct_s;
const char *sp_OpenStruct_inspect(struct sp_OpenStruct_s *o);   /* defined below */
static inline sp_File *sp_poly_to_file(sp_RbVal v); /* defined below; IO.select's user-#to_io unwrap */
void sp_poly_puts(sp_RbVal v);
static SP_O0_INLINE sp_bool sp_poly_nil_p(sp_RbVal v) { return v.tag == SP_TAG_NIL; }
static SP_O0_INLINE sp_bool sp_poly_truthy(sp_RbVal v) { return !(v.tag == SP_TAG_NIL || (v.tag == SP_TAG_BOOL && !v.v.b)); }
/* Regexp.new's option argument where its type is not known until run time: an
   Integer is option bits, and anything else truthy is IGNORECASE. CRuby makes
   that choice from the VALUE, so a caller that cannot see the type statically
   has to make it here rather than settling on the truthy arm -- which read
   every Integer, 0 included, as IGNORECASE. nil is no options at all. */
/* ...and as flag LETTERS, which is what a String argument carries: "mix" in
   any order and any repetition, and nothing else. An unknown letter is an
   ArgumentError naming it, as in CRuby, where `n`, `u` and `o` are unknown
   too. The empty string is no options. */
uint32_t sp_re_opts_from_str(const char *s);

static SP_O0_INLINE uint32_t sp_re_opts_from_poly(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return sp_re_opts_to_flags(v.v.i);
  if (sp_rbval_is_string(v)) return sp_re_opts_from_str(sp_rbval_string_bytes(v));
  return sp_poly_truthy(v) ? 1u : 0u;
}
/* poly & / | / ^ dispatch on the receiver's runtime tag: nil/false/true take
   the BOOLEAN ops (nil & x == false, nil | x == truthy(x), ...), integers take
   the bitwise ops (#2401). */
static sp_int sp_poly_to_i(sp_RbVal v);  /* defined below */
sp_Bigint *sp_bigint_and(sp_Bigint *a, sp_Bigint *b);   /* fwd: bignum bitops */
sp_Bigint *sp_bigint_or(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_xor(sp_Bigint *a, sp_Bigint *b);
static sp_Bigint *sp_poly_as_bigint(sp_RbVal v);
static int sp_bigint_eq_f(sp_Bigint *a, double d);    /* fwd: the exact Bignum/Float pair */
int sp_bigint_cmp_f(sp_Bigint *a, sp_float d);
sp_RbVal sp_poly_binop_bad(const char *op, sp_RbVal recv, sp_RbVal arg);  /* fwd */
SP_COLD static const char *sp_stage_recv_args_msg(const char *msg, sp_RbVal recv, sp_int n, sp_RbVal *args);  /* fwd */
static const char *sp_cmperr_desc(sp_RbVal v);  /* fwd: a failed coerce names its operand this way too */
static inline int sp_poly_is_array_kind(int cls_id);            /* fwd: array set ops */
sp_PolyArray *sp_poly_to_poly_array(sp_RbVal v);
/* `zip`'s arguments must respond to :each -- an Array, a Range, any Enumerable
   -- and CRuby names the class of one that does not. The emitters read the
   argument as a container regardless, so a nil quietly became a column of nils
   and an Integer stopped the C build. */
sp_PolyArray *sp_zip_arg(sp_RbVal v);
sp_PolyArray *sp_PolyArray_intersect(sp_PolyArray *a, sp_PolyArray *b);
sp_PolyArray *sp_PolyArray_union(sp_PolyArray *a, sp_PolyArray *b);
static inline int sp_poly_is_user_obj(sp_RbVal v);
static sp_RbVal sp_poly_ary_operand(sp_RbVal v);
/* `&`, `|` or `^` on two boxed values: two Integers answer inline, and every
   other pair (a user class's method, nil and booleans, Arrays, a Bignum, a
   refusal) goes to sp_poly_bitop_slow, kept out of line. Whole, the body
   was large enough that the C compiler inlined it, Bignum arm and all, into
   a caller's loop once the caller was small, and the loop ran slower than
   with the call. */
SP_NOINLINE sp_RbVal sp_poly_bitop_slow(sp_RbVal a, sp_RbVal b, int op);
static inline sp_RbVal sp_poly_bitop(sp_RbVal a, sp_RbVal b, int op) {  /* 0:& 1:| 2:^ */
  if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) {
    sp_int ai = a.v.i, bi = b.v.i;
    return sp_box_int(op == 0 ? (ai & bi) : op == 1 ? (ai | bi) : (ai ^ bi));
  }
  return sp_poly_bitop_slow(a, b, op);
}
SP_NOINLINE sp_RbVal sp_poly_bitop_slow(sp_RbVal a, sp_RbVal b, int op);
/* forward-declare the program-emitted class
   name lookup so sp_poly_to_s's SP_TAG_CLASS arm resolves.
   The codegen emits a 1-line stub when no class const is used,
   or the real body when @needs_class_table fires. The forward
   decl always needs a definition somewhere because -Werror
   trips on "used but never defined" otherwise. */
#if !defined(SPINEL_EXT_HOST) && !defined(SPINEL_EXT_KERNEL)
static const char *sp_class_to_s(sp_Class c);
#endif
const char *sp_poly_class_name(sp_RbVal v);  /* fwd: user-object to_s default */
const char *sp_poly_class_name_id(sp_RbVal v, int *id);
extern const char *(*sp_user_exc_parent_fn)(const char *);  /* fwd: the program's exception parent table (defined ~line 14477) */
const char *sp_convert_src_name(sp_RbVal v);  /* fwd: nil/true/false spell themselves */
sp_oint sp_poly_Integer_ex(sp_RbVal v, sp_int base, int raise);  /* fwd: Kernel#Integer / #Float on a user object */
sp_ofloat sp_poly_Float_ex(sp_RbVal v, int raise);
static inline int sp_poly_is_hash_kind(int cls_id);
const char *sp_poly_inspect(sp_RbVal v);
/* the no-match raise of a case/in and a rightward `=>` (lib/sp_poly_cold.c) */
SP_NORETURN SP_COLD void sp_pm_raise_nomatch(sp_RbVal subj, const char *detail, int key_err);
const char *sp_pm_eqq_msg(const char *pat, sp_RbVal v);
int sp_pm_holds_obj(sp_RbVal v);
const char *sp_pm_inspect_msg(const char *fmt, sp_RbVal v);
const char *sp_pm_len_msg(sp_RbVal arr, sp_int want, int at_least);
const char *sp_PolyArray_inspect(sp_PolyArray *a);  /* Array#to_s == inspect (lib/sp_inspect.c) */
const char *sp_PtrArray_inspect_k(sp_PtrArray *a);   /* a pointer array by what it holds (#4486; lib/sp_inspect.c) */
/* Runtime class table: set of cls_ids that are user exception subclasses.
   Populated by the codegen (src/codegen.c) for every class that
   `class_is_exc_subclass` returns true. Used by sp_raise_poly and the
   boxed-value accessors (to_s, ==, message) to verify a boxed object
   is an exception subclass before reading it as one -- reading the sp_Exception prefix on a non-exception user
   object is a wrong-offset read (segfault). */
extern const sp_int sp_exc_subclass_ids[];
extern const sp_int sp_exc_subclass_count;

static inline int sp_is_exc_subclass_cls(sp_int cls_id) {
  for (sp_int i = 0; i < sp_exc_subclass_count; i++)
    if (sp_exc_subclass_ids[i] == cls_id) return 1;
  return 0;
}
const char *sp_poly_to_s(sp_RbVal v);
/* Symbol#to_s and #id2name return a distinct frozen String. */
sp_String *sp_sym_to_s_new(sp_sym id);
/* Unwrap a boxed IO value to its sp_File *. The user-#to_io dispatch
   asks this for a poly return type, because the generated arm is forced
   to box the answer through sp_RbVal (the codegen of a poly body has
   no other channel). CRuby's IO.select only ever sees the IO itself;
   the protocol is: a user class with #to_io is fine, anything else
   is a TypeError raised by the caller of the hook (it never reaches
   this function). A builtin IO is a sp_File directly; a boxed user
   class is a pointer the user-defined #to_io just returned, and the
   dispatch already vetted it. NULL is the "not an IO" answer the
   dispatch turns into the caller's TypeError. */
static inline sp_File *sp_poly_to_file(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO) return (sp_File *)v.v.p;
  return NULL;
}
const char *sp_enum_class_name(void *e);   /* fwd: a boxed enumerator's #class (below) */
/* Class name of a boxed value, for `x.class` where x is poly. Returns a
   .rodata or names-table string (never GC-managed). */
const char *sp_poly_class_name(sp_RbVal v);
/* A boxed value read into a Time slot (an argument a dynamic call boxed, an
   --rbs Time parameter): the Time it holds, or CRuby's TypeError for a
   value of another class, as sp_poly_unbox_cls checks an object's (#9381).
   The plain unbox reads the box's payload as a Time whatever it holds. */
/* A Time temp in generated code: declared, rooted, then assigned, so a
   collection in what follows cannot free the Time it holds. */
#define SP_TIME_TMP(v) sp_Time *v = NULL; SP_GC_ROOT(v); v
static inline sp_Time *sp_poly_as_time_chk(sp_RbVal v) {
  if (SP_LIKELY(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p)) return (sp_Time *)v.v.p;
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Time)", sp_poly_class_name(v)));
  return NULL;
}
/* A zone given as a value whose type is known only at run time (`in:`,
   Time.new's 7th positional, localtime / getlocal's argument): a String as
   sp_time_zone_arg_off spells it; an Integer, or a Float or Rational holding
   a whole number, an offset in seconds, below a day either way. sp_Time keeps
   whole seconds of offset, so a fractional one raises NotImplementedError
   rather than rounding. Anything else is CRuby's TypeError. The caller
   answers nil, which keeps local time. */
int64_t sp_time_zone_val_off(sp_RbVal z, int *is_utc_out);
/* t re-read in the zone value z (above); nil keeps t when `nil_local` is 0,
   and reads it in local time when it is 1 (localtime / getlocal) */
static sp_Time sp_timev_in_zone_v(sp_Time t, sp_RbVal z, int nil_local) SP_UNUSED;
static SP_O0_INLINE sp_Time sp_timev_in_zone_v(sp_Time t, sp_RbVal z, int nil_local) {
  if (z.tag == SP_TAG_NIL) return nil_local ? sp_timev_localtime(t) : t;
  int isu = 0;
  int64_t off = sp_time_zone_val_off(z, &isu);
  if (isu) { t.is_utc = 1; t.utc_off = 0; }
  else { t.is_utc = 2; t.utc_off = (int32_t)off; t.lzn = NULL; }
  return t;
}
static sp_Time *sp_time_in_zone_v(const sp_Time *t, sp_RbVal z, int nil_local) SP_UNUSED;
static SP_O0_INLINE sp_Time *sp_time_in_zone_v(const sp_Time *t, sp_RbVal z, int nil_local) { return sp_time_ref(sp_timev_in_zone_v(*t, z, nil_local)); }
/* localtime / utc with a zone value: t itself re-read in it */
static sp_Time *sp_time_in_zone_v_bang(sp_Time *t, sp_RbVal z, int nil_local) SP_UNUSED;
static SP_O0_INLINE sp_Time *sp_time_in_zone_v_bang(sp_Time *t, sp_RbVal z, int nil_local) { SP_GC_ROOT(t); sp_Time v = sp_timev_in_zone_v(*t, z, nil_local); *t = v; return t; }
/* respond_to? on an IO handle, by its kind: the names CRuby 4.0 answers for
   that kind (File::Stat, IO with Enumerable, File, BasicSocket and each
   socket class) that spinel can also call on it. A typed handle and one in a
   boxed slot reach different emitters, so each kind lists the names both
   call, the names only a typed handle calls (_t) and the names only a boxed
   one calls (_b). A name CRuby answers that spinel refuses or raises
   NoMethodError for answers false. */
sp_bool sp_io_responds_core(sp_File *f, const char *m, int typed, int has_console);
int sp_core_method_vis(const char *cls, const char *name, int inherit, int *via_object);
sp_bool sp_poly_responds_builtin_ex(sp_RbVal v, const char *m, int has_console);
#ifdef SP_FEATURE_IO_CONSOLE
static inline sp_bool sp_io_responds(sp_File *f, const char *m, int typed) { return sp_io_responds_core(f, m, typed, 1); }
static inline sp_bool sp_poly_responds_builtin(sp_RbVal v, const char *m) { return sp_poly_responds_builtin_ex(v, m, 1); }
#else
static inline sp_bool sp_io_responds(sp_File *f, const char *m, int typed) { return sp_io_responds_core(f, m, typed, 0); }
static inline sp_bool sp_poly_responds_builtin(sp_RbVal v, const char *m) { return sp_poly_responds_builtin_ex(v, m, 0); }
#endif
/* Does a boxed value of a builtin class lack the method m? Only for the
   classes whose sp_poly_responds_builtin surface holds all of CRuby's
   public and private names (a program object, a Time, a Range answer 0:
   not known). A Kernel private name (puts), a program's own method and a
   library's are the caller's to leave out. recv.method(:m) raises
   NameError on a 1. */
sp_bool sp_poly_lacks_builtin_method(sp_RbVal v, const char *m);
/* ...for a name no object has (no core class's, made nowhere by the
   program): a plain Object (Object.new) lacks it too. Any other value (a
   program object, a Queue, a Class) is asked as
   sp_poly_lacks_builtin_method asks it. */
static SP_O0_INLINE sp_bool sp_poly_lacks_never_made(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJECT) return 1;
  return sp_poly_lacks_builtin_method(v, m);
}
/* respond_to? on a typed IO handle: the names its typed emitters call, and
   the universal ones; a name only a boxed handle calls answers false */
static SP_O0_INLINE sp_bool sp_io_typed_responds(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p && m) {
    if (sp_io_responds((sp_File *)v.v.p, m, 1)) return 1;
    if (sp_io_responds((sp_File *)v.v.p, m, 0)) return 0;
  }
  return sp_poly_responds_builtin(v, m);
}
/* ---- socket support (#2922): thin layer over lib/sp_net.c + sp_io_fdopen_sock.
   A TCPServer/TCPSocket IS an sp_File whose ->mode labels the kind; every IO
   method (gets/read/write/puts/each_line/...) works unchanged, with writes
   bypassing stdio (see sp_sock_write in lib/sp_io.c). */
int sp_net_listen_host(const char *host, int port, int backlog);
int sp_net_connect(const char *host, int port);
int sp_net_accept(int sfd);
int sp_net_sock_ip(int fd, int peer, char *ipbuf, int cap);
int sp_net_sock_host(int fd, int peer, char *hostbuf, int cap);
/* TCPSocket#addr / #peeraddr: ["AF_INET", port, host, ip]. The host is the
   numeric address unless the lookup is asked for -- `rl` 1, or -1 (the call
   gave no flag) on a socket whose do_not_reverse_lookup is false -- and the
   address has a name; CRuby reports the numeric address when it has none.
   These belong to the socket classes, not to IO: a plain File answers
   NoMethodError, as CRuby does, rather than an empty address. */
sp_PolyArray *sp_sock_addr_rl(sp_File *f, int peer, int rl);
static sp_PolyArray *sp_sock_addr(sp_File *f, int peer) SP_UNUSED;
static SP_O0_INLINE sp_PolyArray *sp_sock_addr(sp_File *f, int peer) { return sp_sock_addr_rl(f, peer, -1); }
/* Is a boxed value a socket? Its #send is BasicSocket#send, which a send
   on a boxed receiver takes ahead of Object#send's dispatch. */
static inline sp_bool sp_poly_is_socket(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p && ((sp_File *)v.v.p)->is_sock;
}
/* addr / peeraddr's flag as CRuby reads it: true or :hostname looks the
   name up (1), false or :numeric does not (0), nil follows the socket (-1).
   Another Symbol is ArgumentError, anything else TypeError. */
int sp_sock_rl_flag(sp_RbVal v);
/* Process.clock_gettime(id, unit) / clock_getres(id, unit) with a unit
   that only the run time knows (a local, a parameter, a keyword hash). A
   Symbol names the unit and nil is the default :float_second. Anything
   else, such as a Hash or a String, is CRuby's ArgumentError. An integer
   unit gives an Integer, the other units a Float. */
sp_RbVal sp_process_clock_dyn(sp_int clock_id, sp_RbVal unit, int res);
sp_int sp_process_clock_arg(sp_RbVal v, int res);   /* lib/sp_poly_cold.c: a clock id the run gives, a Symbol's too */
int sp_sock_rl_flag(sp_RbVal v);
/* A *_nonblock call's `exception:` switch read at run time: IO's
   read_nonblock and write_nonblock take true or false alone, and a socket
   call raises for anything but false, as CRuby's do. */
static sp_bool sp_nonblock_exc(sp_RbVal v, int io) SP_UNUSED;
static SP_O0_INLINE sp_bool sp_nonblock_exc(sp_RbVal v, int io) {
  if (io && v.tag != SP_TAG_BOOL)
    sp_raise_cls("ArgumentError", sp_sprintf("expected true or false as exception: %s", sp_poly_inspect(v)));
  return !(v.tag == SP_TAG_BOOL && !v.v.i);
}
/* Process.times -> Process::Tms: four cumulative CPU times in seconds.
   An unboxed value like sp_Range/sp_Class -- there is nothing to mutate. */
sp_Tms sp_process_times(void);
/* Class/Module#freeze / #frozen?: a class value is an unboxed {cls_id, name},
   so the frozen flag lives in a global per-class map -- user ids from 0 up,
   builtins (-100..-163) mapped to the top of the range (#3101). */
/* .class as a first-class value: name-backed for every receiver kind, so it
   compares via sp_class_eq (name identity) and prints via sp_class_to_s. */
sp_Class sp_poly_class_val(sp_RbVal v);
/* Raise TypeError "no implicit conversion of <class> into String" for a poly
   value, naming its actual runtime class (the statically-typed path bakes the
   class name into a literal; the poly path resolves it here). */
SP_NORETURN SP_COLD void sp_raise_no_str_conversion(sp_RbVal v);
/* The return of a method an RBS signature declares a container (cont 1, a
   Hash; 2, an Array), whose body answers a box: the box has to hold a
   container of that class in any form (or nil, for `Hash[..]?`), whatever
   -DSP_RBS_CHECK says, since the analysis counts on the call to answer no
   proc or Method. Anything else is a TypeError. */
static inline sp_RbVal sp_rbs_cont_ret(sp_RbVal v, int cont, int nil_ok, const char *where) { v = sp_arr_res(v);
  if (v.tag == SP_TAG_OBJ && (cont == 1 ? sp_poly_is_hash_kind(v.cls_id) : sp_poly_is_array_kind(v.cls_id))) return v;
  if (nil_ok && v.tag == SP_TAG_NIL) return v;
  char buf[256];   /* sp_raise_cls copies it before anything allocates */
  snprintf(buf, sizeof buf, "the return value of %s is declared %s but is %s", where,
           cont == 1 ? "a Hash" : "an Array", v.tag == SP_TAG_NIL ? "nil" : sp_poly_class_name(v));
  sp_raise_cls("TypeError", buf);
  return v;
}
sp_bool sp_PolyArray_eq(sp_PolyArray *a, sp_PolyArray *b);
static sp_float sp_poly_to_f(sp_RbVal v);  /* defined below; used by the bigint+float arms */
static sp_int sp_poly_to_i(sp_RbVal v);    /* defined below; used by the rational helper */
/* A boxed Rational operand in poly arithmetic. An Integer promotes to n/1; a
   Float mix is handled by the dedicated Rational+Float arm, which coerces both
   sides through sp_poly_to_f_with_rational rather than consulting these. */
static inline int sp_poly_is_rational(sp_RbVal v) { return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RATIONAL; }
static inline sp_Rational sp_poly_as_rational(sp_RbVal v) {
  if (sp_poly_is_rational(v) && v.v.p) return *(sp_Rational *)v.v.p;
  return sp_rational_new(sp_poly_to_i(v), 1);
}
/* A Complex where a real is wanted. #to_f takes only an exactly-zero
   imaginary part (an Integer 0, not 0.0); #to_r, which Kernel#Rational
   uses, takes a Float 0.0 too, as Complex.rectangular and .polar do for
   each component (sp_complex_real_chk). Each raise names what CRuby names. */
static SP_O0_INLINE SP_NOINLINE sp_float sp_complex_to_f(sp_Complex c) {
  if (sp_complex_im_f(c) != 0.0 || sp_complex_im_is_f(c))
    sp_raise_cls("RangeError", sp_sprintf("can't convert %s into Float", sp_complex_to_s(c)));
  return sp_complex_re_f(c);
}
/* As in Integer#fdiv, preserve the exact zero in the numerator while
   dividing in floating point. The quotient must itself convert to Float. */
static inline sp_float sp_int_fdiv_complex(sp_float x, sp_Complex y) {
  /* (an Integer past sp_int, a Bignum's double, divides as one: fdiv
     reads every part as a Float) */
  return sp_complex_to_f(sp_complex_fdiv(sp_complex_new(x, 0, fabs(x) < 9223372036854775808.0 ? 0 : SP_CPLX_RE_F), y));
}
/* Complex#denominator: the lcm of its parts' denominators (an Integer part's
   is 1, a Float part's its Float#denominator); #numerator is the value times
   it, in Integer parts, as CRuby builds them. */
static inline sp_int sp_complex_part_den(sp_Complex c, int im) {
  sp_int i; sp_float f; sp_Rational r;
  int k = sp_complex_part(c, im, &i, &f, &r);
  return k == 1 ? sp_float_denominator(f) : k == 2 ? r.den : 1;
}
static SP_O0_INLINE SP_NOINLINE sp_int sp_complex_denominator(sp_Complex c) {
  return sp_lcm(sp_complex_part_den(c, 0), sp_complex_part_den(c, 1));
}
/* a part's numerator times d / its denominator, an Integer */
static inline sp_int sp_complex_part_num(sp_Complex c, int im, sp_int d) {
  sp_int i = 0, r; sp_float f = 0; sp_Rational q;
  int k = sp_complex_part(c, im, &i, &f, &q);
  if (k == 1) { q = sp_float_to_rational(f); }
  else if (k == 0) { q.num = i; q.den = 1; }
  if (__builtin_mul_overflow(q.num, d / q.den, &r)) sp_raise_cls("RangeError", "Complex part out of sp_int range");
  return r;
}
static SP_O0_INLINE SP_NOINLINE sp_Complex sp_complex_numerator(sp_Complex c) {
  sp_int d = sp_complex_denominator(c);
  return sp_complex_ii(sp_complex_part_num(c, 0, d), sp_complex_part_num(c, 1, d));
}
/* the real part as a Rational: an Integer n/1, a Rational itself, a Float
   its exact value */
static inline sp_Rational sp_complex_re_r(sp_Complex c) {
  sp_int i = 0; sp_float f = 0; sp_Rational r;
  int k = sp_complex_part(c, 0, &i, &f, &r);
  if (k == 1) return sp_float_to_rational(f);
  if (k == 0) { r.num = i; r.den = 1; }
  return r;
}
static SP_O0_INLINE SP_NOINLINE sp_Rational sp_complex_to_r(sp_Complex c) {
  if (sp_complex_im_f(c) != 0.0)
    sp_raise_cls("RangeError", sp_sprintf("can't convert %s into Rational", sp_complex_to_s(c)));
  return sp_complex_re_r(c);
}
/* Complex#rationalize(eps): the real part's #rationalize, when the imaginary
   part is an exact zero (a Float 0.0 is not, unlike #to_r); RangeError naming
   the value otherwise, before eps is read. An Integer part is itself, eps
   unread, as Integer#rationalize; a Float one the simplest rational within
   eps.abs (`has_eps`), or the simplest that rounds back to it. */
static SP_O0_INLINE sp_RbVal sp_poly_abs(sp_RbVal v);   /* fwd: eps.abs, as Float#rationalize asks */
static inline sp_float sp_poly_to_f_with_rational(sp_RbVal v);   /* fwd */
#if SP_USE_FLOAT32
static inline double sp_poly_to_d_with_rational(sp_RbVal v);       /* fwd */
#else
#define sp_poly_to_d_with_rational sp_poly_to_f_with_rational
#endif
static sp_Complex sp_complex_mul_poly(sp_Complex a, sp_RbVal b);   /* fwd: with sp_complex_div_poly */
static sp_Complex sp_complex_lmul_poly(sp_RbVal a, sp_Complex b);   /* fwd: with sp_complex_div_poly */
static SP_O0_INLINE SP_NOINLINE sp_Rational sp_complex_rationalize(sp_Complex c, int has_eps, sp_RbVal eps) {
  if (sp_complex_im_f(c) != 0.0 || sp_complex_im_is_f(c))
    sp_raise_cls("RangeError", sp_sprintf("can't convert %s into Rational", sp_complex_to_s(c)));
  if (!sp_complex_re_is_f(c)) return sp_complex_re_r(c);
  return has_eps ? sp_float_rationalize(sp_complex_re_f(c), sp_poly_to_f_with_rational(sp_poly_abs(eps))) : sp_float_rationalize0(sp_complex_re_f(c));
}
static SP_INLINE sp_Complex sp_complex_real_chk(sp_Complex c) {
  if (sp_complex_im_f(c) != 0.0) sp_raise_cls("TypeError", "not a real");
  return c;
}
/* Kernel#Complex(a, b) with a Complex argument, as CRuby's nucomp_convert:
   a + b*i by the Complex arithmetic, whose Integer shortcuts (f_add, f_sub,
   f_mul, safe_mul) keep each part the class CRuby gives it:
   Complex(Complex(1, 0.0), 1) is (1+1i), Complex(Complex(1, 0), 1.5) is
   (1+1.5i). */
sp_Complex sp_complex_convert2(sp_Complex a, int a_cplx, sp_Complex b, int b_cplx);
/* Kernel#Rational on a boxed argument: a Rational passes through exactly, a
   Float converts to its exact value the way Rational(2.5) does, a String
   parses, and anything else reads as an integer. */
sp_Rational sp_poly_kernel_rational(sp_RbVal v);
/* Kernel#Rational of a program's object: its #to_r, which must answer a
   Rational, else its #to_int (the conversion bridge's rows 8 and 0, there
   when the program calls Rational and defines either). *had is 1 with the
   value, 0 for an object with neither (nothing called). `mode` 0 is the
   one-argument form, 1 the two-argument one (whose object without an
   Integer answer is "not an integer"), 2 the one-argument form with
   `exception: false`: there a failed conversion, or one that raised, is 2
   in *had and raises nothing. */
sp_Rational sp_kernel_rational_obj(sp_RbVal v, int mode, int *had);
/* The same answer boxed, as the call typed boxed reads it: a Rational,
   small or big, or an Integer, a Fixnum or a Bignum (sp_kernel_rational_obj
   raises RangeError for the big ones). */
sp_RbVal sp_kernel_rational_obj_v(sp_RbVal v, int mode, int *had);
/* One step of the two-argument form's conversion of an object operand, in
   CRuby's nurat_convert order (sp_poly_kernel_rational_v takes them): step 0
   converts one with no #to_r through its #to_int (protected: an Integer
   answer is the operand, anything else or a raise leaves it), step 1 one
   with a #to_r through that (a Rational, small or big, is the operand, nil
   leaves it, anything else is TypeError). Any other value is answered as
   it is. */
sp_RbVal sp_kernel_rational_obj_step(sp_RbVal v, int step);
/* Kernel#Rational's argument (the two-argument form's, and a plain value's
   under the one-argument form): nil is no number, "can't convert nil into
   Rational" as CRuby raises; a program's object converts through its own
   #to_r or #to_int, and one with neither is "not an integer"; anything else
   converts as above. */
static inline sp_Rational sp_poly_kernel_rational_arg(sp_RbVal v) {
  if (SP_UNLIKELY(v.tag == SP_TAG_NIL)) sp_raise_cls("TypeError", "can't convert nil into Rational");
  if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.cls_id >= 0)) {
    int had = 0;
    sp_Rational r = sp_kernel_rational_obj(v, 1, &had);
    if (!had) sp_raise_cls("TypeError", "not an integer");
    return r;
  }
  return sp_poly_kernel_rational(v);
}
/* A value Kernel#Rational's one argument has no conversion for: true, false,
   a Symbol, a Class, an Encoding, an instance of a program's class, and every
   builtin object but the numbers and Time (Time#to_r). */
static inline int sp_poly_no_rational(sp_RbVal v) {
  if (v.tag == SP_TAG_BOOL || v.tag == SP_TAG_SYM || v.tag == SP_TAG_CLASS || v.tag == SP_TAG_ENCODING) return 1;
  if (v.tag != SP_TAG_OBJ) return 0;
  if (v.cls_id >= 0) return 1;
  return v.cls_id != SP_BUILTIN_RATIONAL && v.cls_id != SP_BUILTIN_BIG_RATIONAL &&
         v.cls_id != SP_BUILTIN_COMPLEX && v.cls_id != SP_BUILTIN_TIME && v.cls_id != SP_BUILTIN_STRBUF;
}
/* Kernel#Rational's one argument: such a value is the TypeError CRuby raises,
   naming true and false and the class of the others, where it read as an
   integer; anything else converts as above. */
static inline sp_Rational sp_poly_kernel_rational1(sp_RbVal v) {
  if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.cls_id >= 0)) {
    int had = 0;
    sp_Rational r = sp_kernel_rational_obj(v, 0, &had);
    if (had) return r;
  }
  if (sp_poly_no_rational(v))
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Rational",
                                         v.tag == SP_TAG_BOOL ? (v.v.b ? "true" : "false") : sp_poly_class_name(v)));
  return sp_poly_kernel_rational_arg(v);
}
/* Kernel#Rational's one argument in a program that may give an object a
   #to_r or #to_int of its own (a reopened builtin's included): a program's
   object converts through them, raising for one with neither; any other
   value as sp_poly_kernel_rational_arg converts it. */
static inline sp_Rational sp_poly_kernel_rational1_conv(sp_RbVal v) {
  if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.cls_id >= 0)) {
    int had = 0;
    sp_Rational r = sp_kernel_rational_obj(v, 0, &had);
    if (had) return r;
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Rational", sp_poly_class_name(v)));
  }
  /* (a builtin's value no conversion of the program's answered for:
     desugar_kernel_conv_builtin_owned called any ahead of the call) */
  if (SP_UNLIKELY(sp_poly_no_rational(v)))
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Rational",
                                         v.tag == SP_TAG_BOOL ? (v.v.b ? "true" : "false") : sp_poly_class_name(v)));
  return sp_poly_kernel_rational_arg(v);
}
/* Unbox a boxed Complex (a real number becomes re+0i). Used to keep a Complex
   reduce accumulator typed when the block folds through the poly `+`. A Float
   real part stays Float-classed, as sp_poly_complex_arg keeps it: cleared, a
   whole Float read as an Integer, so `x + Complex(0, 2)` with x = 1.0 was
   (1+2i) where CRuby answers (1.0+2i). */
/* A big Rational (--int-overflow=promote's) as a Complex part: the
   Rational it is when it fits sp_int, else RangeError (sp_poly_cold.c) */
sp_Rational sp_poly_brat_part(sp_RbVal v);
static inline sp_Complex sp_poly_as_complex(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) return *(sp_Complex *)v.v.p;
  if (v.tag == SP_TAG_INT) return sp_complex_ii(v.v.i, 0);
  if (sp_poly_is_rational(v) && v.v.p) return sp_complex_from_q(*(sp_Rational *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_BIG_RATIONAL && v.v.p) return sp_complex_from_q(sp_poly_brat_part(v));
  return sp_complex_new(sp_poly_to_f(v), 0.0, v.tag == SP_TAG_FLT ? SP_CPLX_RE_F : 0);
}
/* A boxed argument of Complex.polar / .rectangular: a Complex as it is
   (its real check is the caller's), a real number as re+0i; any other value
   is CRuby's TypeError */
static SP_O0_INLINE int sp_poly_numeric_obj_f(sp_RbVal v, sp_float *f);
static SP_O0_INLINE SP_UNUSED sp_Complex sp_poly_complex_real_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) return *(sp_Complex *)v.v.p;
  if (v.tag != SP_TAG_INT && v.tag != SP_TAG_FLT && v.tag != SP_TAG_BIGINT &&
      !(v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RATIONAL || v.cls_id == SP_BUILTIN_BIG_RATIONAL))) {
    sp_float f;   /* (a Numeric of the program's own is one, by its #to_f) */
    if (sp_poly_numeric_obj_f(v, &f)) return sp_complex_new(f, 0, SP_CPLX_RE_F);
    sp_raise_cls("TypeError", "not a real");
  }
  return sp_poly_as_complex(v);
}
/* ...and a boxed part of Complex.polar(m, a) as a Float: a Complex (the tag
   says so) its real part, checked real; any other value as it reads as a
   Float. Whether it is a Float, or a Complex whose real part is one. */
static inline sp_float sp_poly_complex_real_f(sp_RbVal v) {
  if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p))
    return sp_complex_re_f(sp_complex_real_chk(*(sp_Complex *)v.v.p));
  /* a value that is no number (a Symbol, a String) is CRuby's "not a real",
     as sp_poly_complex_real_arg says; read as a Float it was its conversion's
     TypeError */
  if (SP_UNLIKELY(v.tag != SP_TAG_INT && v.tag != SP_TAG_FLT && v.tag != SP_TAG_BIGINT &&
                  !(v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RATIONAL || v.cls_id == SP_BUILTIN_BIG_RATIONAL)))) {
    sp_float f;   /* (a Numeric of the program's own is one, by its #to_f) */
    if (sp_poly_numeric_obj_f(v, &f)) return f;
    sp_raise_cls("TypeError", "not a real");
  }
  return sp_poly_to_f(v);
}
/* (a program object that passed sp_poly_complex_real_f is a Numeric read
   by its #to_f, a Float) */
static inline int sp_poly_real_is_f(sp_RbVal v) {
  return v.tag == SP_TAG_FLT || (v.tag == SP_TAG_OBJ && v.cls_id >= 0) ||
         (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p && sp_complex_re_is_f(*(sp_Complex *)v.v.p));
}
/* A boxed argument of Kernel#Complex as a Complex, and whether it is one
   (*cplx): a Complex as it is, a String parsed whole (Complex("1+2i", 1) is
   (1+3i)), a real number as its real part, Float-classed when it is a Float
   or a Rational (Spinel's Complex holds a Rational as its Float, see
   docs/limitations.md). nil is CRuby's "can't convert nil into Complex";
   anything else is "can't convert X into Complex" as the lone argument
   (Complex(:a)) and "not a real" as one of two (Complex(:a, 1)). */
sp_Complex sp_str_to_c_strict(const char *s);
const char *sp_convert_src_name(sp_RbVal v);
sp_Complex sp_poly_complex_arg(sp_RbVal v, int *cplx, int lone);
/* Complex(obj, exception: false) for a program object: its #to_c's Complex,
   or nil for a raise, an answer that is no Complex or no #to_c */
sp_RbVal sp_poly_complex_soft_obj(sp_RbVal v);
/* Whether sp_poly_complex_arg takes v as a component: a Complex, a String,
   or a real number (Kernel#Complex(v, exception: false) answers nil for any
   other) */
static SP_O0_INLINE SP_UNUSED int sp_poly_complex_takes(sp_RbVal v) {
  return sp_rbval_is_string(v) || v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_FLT ||
         (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_COMPLEX || v.cls_id == SP_BUILTIN_RATIONAL ||
                                  v.cls_id == SP_BUILTIN_BIG_RATIONAL));
}
/* Coerce to a C double, understanding boxed Rational (sp_poly_to_f does not).
   Used by the Rational+Float arms, where CRuby yields a Float. */
static inline sp_float sp_poly_to_f_with_rational(sp_RbVal v) {
  if (sp_poly_is_rational(v) && v.v.p) return sp_rational_to_f(*(sp_Rational *)v.v.p);
  return sp_poly_to_f(v);
}
static inline int sp_poly_is_array_kind(int cls_id);                       /* defined below; used by the poly `+` array arm */
sp_PolyArray *sp_poly_to_poly_array(sp_RbVal v);                    /* defined below */
sp_PolyArray *sp_PolyArray_concat(sp_PolyArray *a, sp_PolyArray *b); /* defined below */
sp_PolyArray *sp_PolyArray_difference(sp_PolyArray *a, sp_PolyArray *b); /* defined below */
sp_PolyArray *sp_PolyArray_intersect(sp_PolyArray *a, sp_PolyArray *b);  /* defined below */
sp_PolyArray *sp_PolyArray_union(sp_PolyArray *a, sp_PolyArray *b);      /* defined below */
sp_PolyArray *sp_poly_array_repeat(sp_RbVal a, sp_int n);            /* defined below; the poly `*` array arm */
const char *sp_poly_join(sp_RbVal a, const char *sep);             /* defined below */
/* int+int in a BOXED slot. This follows the same three-way policy the typed
   sp_int_* macros above follow, because the same program means the same
   thing whichever slot its numbers went through: promote boxes a bigint,
   wrap wraps, and the default raises.
   It used to read "plain (wrapping) C arithmetic otherwise, matching the
   sp_int_* macro policy" -- but those macros do NOT wrap outside wrap mode,
   they check and raise. So raise mode answered `n * 2` for a boxed 2**62
   with the wrapped low word, and where that word lands on INTPTR_MIN the
   answer was the nil SENTINEL: `[2**62, nil][0] * 2` was nil, and the
   program failed later somewhere that never mentions arithmetic. */
#define SP_POLY_OP_SYM_add "+"
#define SP_POLY_OP_SYM_sub "-"
#define SP_POLY_OP_SYM_mul "*"
enum { SP_OV_RAISE = 0, SP_OV_WRAP = 1, SP_OV_PROMOTE = 2 };
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
#  define SP_OV_MODE SP_OV_PROMOTE
#  define SP_POLY_INT_OP(op, x, y) ({ sp_int _r; sp_int_##op##_overflow_p((x), (y), &_r) \
     ? sp_box_bigint(sp_bigint_##op(sp_bigint_new_int(x), sp_bigint_new_int(y))) : sp_box_int_nn(_r); })
#elif defined(SP_INT_OVERFLOW_MODE_WRAP)
#  define SP_OV_MODE SP_OV_WRAP
#  define SP_POLY_INT_OP(op, x, y) sp_box_int(sp_int_c_##op((x), (y)))
#else
#  define SP_OV_MODE SP_OV_RAISE
#  define SP_POLY_INT_OP(op, x, y) ({ sp_int _r; \
     if (sp_int_##op##_overflow_p((x), (y), &_r)) \
       sp_raise_cls("RangeError", "integer overflow in " SP_POLY_OP_SYM_##op); \
     sp_box_int(_r); })
#endif
/* wrap mode's arithmetic, computed in the unsigned counterpart: signed
   overflow is undefined behaviour, and wrap mode is a promise ABOUT the
   overflow, so it cannot be spelled with the operation that has none. */
static inline sp_int sp_int_c_add(sp_int x, sp_int y) { return (sp_int)((uintptr_t)x + (uintptr_t)y); }
static inline sp_int sp_int_c_sub(sp_int x, sp_int y) { return (sp_int)((uintptr_t)x - (uintptr_t)y); }
static inline sp_int sp_int_c_mul(sp_int x, sp_int y) { return (sp_int)((uintptr_t)x * (uintptr_t)y); }
/* The step of a counted Integer loop (upto, downto, step) that runs while
   *i has not passed `last`: whether *i + step is still within it, and if so
   *i moves there. The room left is measured in unsigned, where it is exact
   while *i has not passed `last`, so a loop that ends at INTPTR_MAX stops
   there instead of overflowing past it and going round again. */
static inline int sp_int_loop_next(sp_int *i, sp_int last, sp_int step) {
  uintptr_t room = step > 0 ? (uintptr_t)last - (uintptr_t)*i : (uintptr_t)*i - (uintptr_t)last;
  uintptr_t by = step > 0 ? (uintptr_t)step : (uintptr_t)0 - (uintptr_t)step;
  if (room < by) return 0;
  *i = sp_int_c_add(*i, step);
  return 1;
}
/* ...and by a step typed Bignum, given as its direction and magnitude: a
   step past the word still lands in it from a counter at the other end
   (-2**63 by 2**63 is 0), and one whose magnitude passes uintptr_t (past)
   leaves the word at once */
int sp_bigint_mag_u64(sp_Bigint *b, uint64_t *out);
static SP_O0_INLINE SP_UNUSED uintptr_t sp_bigint_step_by(sp_Bigint *s, int *up, int *past) {
  uint64_t m = 0;
  *up = sp_bigint_sign(s) >= 0;
  *past = !sp_bigint_mag_u64(s, &m) || m > (uint64_t)UINTPTR_MAX;
  return *past ? 0 : (uintptr_t)m;
}
static inline int sp_int_loop_next_by(sp_int *i, sp_int last, int up, uintptr_t by, int past) {
  uintptr_t room = up ? (uintptr_t)last - (uintptr_t)*i : (uintptr_t)*i - (uintptr_t)last;
  if (past || room < by) return 0;
  *i = (sp_int)(up ? (uintptr_t)*i + by : (uintptr_t)*i - by);
  return 1;
}
/* big Rational arithmetic (#2469): coerce every numeric operand to a num/den
   sp_Bigint* pair, run the cross-multiplied formula, and reduce via sp_box_brat.
   Used when one operand is already a big Rational. */
static inline int sp_poly_is_brat(sp_RbVal v) { return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_BIG_RATIONAL; }
/* Whether a boxed + - * / pair takes the big-Rational arms: a big Rational on
   either side, or a Bignum beside a Rational, whose small-Rational arms read
   the Bignum as 0 (`2**70 + Rational(1, 3)` answered (1/3)) */
static inline int sp_poly_brat_pair(sp_RbVal a, sp_RbVal b) {
  return sp_poly_is_brat(a) || sp_poly_is_brat(b) ||
         (a.tag == SP_TAG_BIGINT && b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_RATIONAL) ||
         (b.tag == SP_TAG_BIGINT && a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_RATIONAL);
}
static SP_O0_INLINE void sp_poly_to_brat(sp_RbVal v, sp_Bigint **num, sp_Bigint **den) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_BIG_RATIONAL) { sp_BigRational *r = (sp_BigRational *)v.v.p; *num = r->num; *den = r->den; return; }
  /* the denominator's allocation can collect the numerator written just
     above it, which nothing holds yet -- the caller's slot is the root */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RATIONAL) { sp_Rational *r = (sp_Rational *)v.v.p; *num = sp_bigint_new_int(r->num); SP_GC_ROOT(*num); *den = sp_bigint_new_int(r->den); return; }
  if (v.tag == SP_TAG_BIGINT) { *num = (sp_Bigint *)v.v.p; SP_GC_ROOT(*num); *den = sp_bigint_new_int(1); return; }
  *num = sp_bigint_new_int(v.tag == SP_TAG_INT ? v.v.i : 0); SP_GC_ROOT(*num); *den = sp_bigint_new_int(1);
}
/* Every intermediate here is a fresh Bigint and every helper below
   allocates, so an unrooted one is collected by the next call in the
   same expression: a big Rational read back as (0/0), and the arithmetic
   segfaulted under SPINEL_GC_STRESS=1. Each operand is rooted as it is
   read and each product before the next allocation. */
/* A big Rational's box: under --int-overflow=promote one whose reduced
   terms fit sp_int is the small Rational again (sp_box_brat_norm); in the
   other modes a Bignum's Rational stays big, as it always has */
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
# define SP_BRAT_BOX sp_box_brat_norm
#else
# define SP_BRAT_BOX sp_box_brat
#endif
static SP_O0_INLINE sp_RbVal sp_brat_add_poly(sp_RbVal a, sp_RbVal b) { sp_Bigint *an,*ad,*bn,*bd; sp_poly_to_brat(a,&an,&ad); SP_GC_ROOT(an); SP_GC_ROOT(ad); sp_poly_to_brat(b,&bn,&bd); SP_GC_ROOT(bn); SP_GC_ROOT(bd); sp_Bigint *l = sp_bigint_mul(an,bd); SP_GC_ROOT(l); sp_Bigint *r = sp_bigint_mul(bn,ad); SP_GC_ROOT(r); sp_Bigint *num = sp_bigint_add(l,r); SP_GC_ROOT(num); return SP_BRAT_BOX(num, sp_bigint_mul(ad,bd)); }
static SP_O0_INLINE sp_RbVal sp_brat_sub_poly(sp_RbVal a, sp_RbVal b) { sp_Bigint *an,*ad,*bn,*bd; sp_poly_to_brat(a,&an,&ad); SP_GC_ROOT(an); SP_GC_ROOT(ad); sp_poly_to_brat(b,&bn,&bd); SP_GC_ROOT(bn); SP_GC_ROOT(bd); sp_Bigint *l = sp_bigint_mul(an,bd); SP_GC_ROOT(l); sp_Bigint *r = sp_bigint_mul(bn,ad); SP_GC_ROOT(r); sp_Bigint *num = sp_bigint_sub(l,r); SP_GC_ROOT(num); return SP_BRAT_BOX(num, sp_bigint_mul(ad,bd)); }
static SP_O0_INLINE sp_RbVal sp_brat_mul_poly(sp_RbVal a, sp_RbVal b) { sp_Bigint *an,*ad,*bn,*bd; sp_poly_to_brat(a,&an,&ad); SP_GC_ROOT(an); SP_GC_ROOT(ad); sp_poly_to_brat(b,&bn,&bd); SP_GC_ROOT(bn); SP_GC_ROOT(bd); sp_Bigint *num = sp_bigint_mul(an,bn); SP_GC_ROOT(num); return SP_BRAT_BOX(num, sp_bigint_mul(ad,bd)); }
static SP_O0_INLINE sp_RbVal sp_brat_div_poly(sp_RbVal a, sp_RbVal b) { sp_Bigint *an,*ad,*bn,*bd; sp_poly_to_brat(a,&an,&ad); SP_GC_ROOT(an); SP_GC_ROOT(ad); sp_poly_to_brat(b,&bn,&bd); SP_GC_ROOT(bn); SP_GC_ROOT(bd); if (sp_bigint_sign(bn) == 0) sp_raise_cls("ZeroDivisionError", "divided by 0"); sp_Bigint *num = sp_bigint_mul(an,bd); SP_GC_ROOT(num); return SP_BRAT_BOX(num, sp_bigint_mul(ad,bn)); }
/* Kernel#Rational's quotient of two operands read as Rationals (small or
   big), boxed: under --int-overflow=promote one whose reduced terms leave
   sp_int is the big Rational, as Rational#/ answers */
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_rat_quo_v(sp_RbVal a, sp_RbVal b) {
  if (!sp_poly_is_brat(a) && !sp_poly_is_brat(b)) {
    sp_Rational r;
    if (sp_rational_op_ck(3, sp_poly_as_rational(a), sp_poly_as_rational(b), &r)) return sp_box_rational(r);
  }
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  return sp_brat_div_poly(a, b);
}
#endif
/* --int-overflow=promote conversions to a Rational (big Rational when terms leave sp_int) */
sp_RbVal sp_float_to_r_v(double f);
sp_RbVal sp_str_to_r_strict_v(const char *s);
sp_RbVal sp_str_to_r_v(const char *s);
/* A String's strict value, boxed: under promote big where it leaves an sp_int */
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
# define SP_STR_TO_R_STRICT_BOXED(s) sp_str_to_r_strict_v(s)
#else
# define SP_STR_TO_R_STRICT_BOXED(s) sp_box_rational(sp_str_to_r_strict(s))
#endif
/* Kernel#Rational on boxed arguments, answered boxed: a Bignum or a big
   Rational among them makes the big Rational, which an sp_Rational's sp_int
   pair cannot hold (where sp_poly_kernel_rational raises RangeError for it);
   anything else converts as sp_poly_kernel_rational does. strict1 is
   whether a value with no conversion (sp_poly_no_rational) raises: with one
   argument (argc 1, b unused) the TypeError sp_poly_kernel_rational1 raises,
   with two CRuby's "not an integer", once nil and a String are read. */
/* Kernel#Rational of one object of the program's classes, boxed: through
   its #to_r or #to_int (sp_kernel_rational_obj_v, `mode` as there), an
   Integer answer as its Rational, a Bignum's big; nil where `exception:
   false` has no conversion, and CRuby's TypeError for an object with
   neither otherwise. */
sp_RbVal sp_kernel_rational1_obj_v_m(sp_RbVal v, int mode, int ov);
static inline SP_UNUSED sp_RbVal sp_kernel_rational1_obj_v(sp_RbVal v, int mode) { return sp_kernel_rational1_obj_v_m(v, mode, SP_OV_MODE); }
sp_RbVal sp_poly_kernel_rational_v_m(sp_RbVal a, sp_RbVal b, int argc, int strict1, int ov);
static inline SP_UNUSED sp_RbVal sp_poly_kernel_rational_v(sp_RbVal a, sp_RbVal b, int argc, int strict1) { return sp_poly_kernel_rational_v_m(a, b, argc, strict1, SP_OV_MODE); }
sp_RbVal sp_poly_brat_pow_m(sp_RbVal a, sp_int e, int ov);
static inline sp_RbVal sp_poly_brat_pow(sp_RbVal a, sp_int e) { return sp_poly_brat_pow_m(a, e, SP_OV_MODE); }
/* A small Rational's + - * / on boxed operands. Under --int-overflow=promote
   a result whose reduced terms leave sp_int goes on as a big Rational, as an
   Integer's goes on as a Bignum; otherwise it raises RangeError. */
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
static SP_O0_INLINE sp_RbVal sp_poly_rat_op(int op, sp_RbVal a, sp_RbVal b) {
  sp_Rational r;
  if (sp_rational_op_ck(op, sp_poly_as_rational(a), sp_poly_as_rational(b), &r)) return sp_box_rational(r);
  switch (op) {
  case 0: return sp_brat_add_poly(a, b);
  case 1: return sp_brat_sub_poly(a, b);
  case 2: return sp_brat_mul_poly(a, b);
  default: return sp_brat_div_poly(a, b);
  }
}
# define SP_POLY_RAT_OP(op, k, a, b) sp_poly_rat_op(k, a, b)
/* a value the compiler holds boxed that a builtin rendered as an sp_Rational */
static inline sp_RbVal sp_rbval_ident(sp_RbVal v) { return v; }
# define sp_promote_rat_box(x) _Generic((x), sp_Rational: sp_box_rational, default: sp_rbval_ident)(x)
#else
# define SP_POLY_RAT_OP(op, k, a, b) sp_box_rational(sp_rational_##op(sp_poly_as_rational(a), sp_poly_as_rational(b)))
#endif
static SP_O0_INLINE int sp_brat_cmp_poly(sp_RbVal a, sp_RbVal b) { sp_Bigint *an,*ad,*bn,*bd; sp_poly_to_brat(a,&an,&ad); SP_GC_ROOT(an); SP_GC_ROOT(ad); sp_poly_to_brat(b,&bn,&bd); SP_GC_ROOT(bn); SP_GC_ROOT(bd); sp_Bigint *l = sp_bigint_mul(an,bd); SP_GC_ROOT(l); return sp_bigint_cmp(l, sp_bigint_mul(bn,ad)); }
/* A failed boxed arithmetic dispatch must not manufacture Integer zero. Ruby
   distinguishes receivers with no such method from methods that reject the
   operand, so preserve that distinction at the dynamic fallback. */
/* The ops a Complex receiver takes through the coerce protocol. CRuby's
   Complex has `+ - * / ** <=> quo fdiv` and nothing else -- the ordered
   comparisons, % and the remaining named divisions raise NoMethodError with
   no coerce call, so admitting them here answered where CRuby raises. quo is
   left out on the other grounds: its boxed entry has no Complex arm, so
   routing the pair through it answered a wrong number ((0/1)). */
static SP_O0_INLINE sp_bool sp_complex_coerce_op_p(const char *op) {
  static const char *const set[] = {
    "+", "-", "*", "/", "**", "<=>", "fdiv", NULL};
  for (int i = 0; set[i]; i++) {
    if (strcmp(op, set[i]) == 0) return TRUE;
  }
  return FALSE;
}
/* `& | ^ << >>` are Integer's alone: CRuby answers NoMethodError for a Float,
   Rational or Complex receiver, not the coercion TypeError the arithmetic four
   report. Array and String keep the ones they define. */
static SP_O0_INLINE sp_bool sp_poly_bitop_name_p(const char *op) {
  if (op[0] && !op[1]) return op[0] == '&' || op[0] == '|' || op[0] == '^';
  return strcmp(op, "<<") == 0 || strcmp(op, ">>") == 0;
}
sp_bool sp_poly_has_binop(sp_RbVal recv, const char *op);
/* User-defined binary operators on boxed operands. The generated TU installs
   a cls_id-switch dispatcher; sp_poly_binop_bad consults it before raising,
   so a fold whose accumulator widened to poly still reaches Money#+ (#2886). */
/* Method/UnboundMethod #inspect/#to_s: the compile-time rendering stamped on
   the object at construction; a target-unknown Method falls back to the name. */
/* The rendering of Method#unbind of a Method whose compile-time rendering is
   `#<Method: Recv(Owner)#name(...)>`, `#<Method: Owner#name(...)>` or the
   singleton form `Recv(Owner).name(...)`: `#<UnboundMethod: Owner#name(...)>`,
   and `#<UnboundMethod: #<Class:Owner>#name(...)>` for a singleton method.
   The text is read from the name: the separator is the first `#name(` or
   `.name(`, so an operator name (`<=>`, `<`, `<<`) is not scanned for. The
   owner is the last parenthesized class of what precedes it; a
   keyword_init Struct class owner is written as Class#inspect writes it. */
static const char *sp_method_unbound_desc(const char *d, const char *name, sp_Class owner) {
  static const char pre[] = "#<Method: ";
  const size_t pl = sizeof pre - 1, nl = name ? strlen(name) : 0;
  const char *p = d + pl, *sep = NULL;
  if (!nl) return d;
  for (const char *e = p; *e && !sep; e++)
    if ((*e == '#' || *e == '.') && e > p && strncmp(e + 1, name, nl) == 0 && e[1 + nl] == '(') sep = e;
  if (!sep) return d;
  const char *own = p;
  size_t ol = (size_t)(sep - p);
  if (ol > 0 && sep[-1] == ')') {
    int dd = 0;
    const char *q = sep - 1;
    for (; q > p; q--) {
      if (*q == ')') dd++;
      else if (*q == '(' && --dd == 0) break;
    }
    if (q > p && strncmp(q, "(keyword_init: true)", (size_t)(sep - q)) != 0) {
      own = q + 1;
      ol = (size_t)(sep - 1 - own);
    }
  }
  if (*sep == '.') return sp_sprintf("#<UnboundMethod: #<Class:%.*s>#%s", (int)ol, own, sep + 1);
  /* (a keyword_init Struct class owner: its Class#inspect carries the suffix) */
  const char *oi = !sp_class_nil_p(owner) && sp_class_inspect_name_fn ? sp_class_inspect_name_fn(owner) : NULL;
  if (oi && strncmp(oi, own, ol) == 0 && strcmp(oi + ol, "(keyword_init: true)") == 0)
    return sp_sprintf("#<UnboundMethod: %s%s", oi, sep);
  return sp_sprintf("#<UnboundMethod: %.*s%s", (int)ol, own, sep);
}
static SP_O0_INLINE const char *sp_method_desc_cstr(sp_BoundMethod *m) {
  if (!m) return SPL("#<Method>");
  if (m->desc && m->unbound && strncmp(m->desc, "#<Method: ", 10) == 0) {
    m->desc = sp_method_unbound_desc(m->desc, m->name, m->owner);
    sp_gc_wb(m);
  }
  if (m->desc) return m->desc;
  if (sp_bm_desc_fn) return sp_bm_desc_fn(m);
  return sp_sprintf("#<Method: %s>", m->name ? m->name : "?");
}
/* A boxed String holds its own handle. */
static inline sp_String *sp_poly_as_strbuf(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF) return (sp_String *)v.v.p;
  /* A boxed nil stays the slot's NULL, as an omitted String argument does. */
  if (sp_poly_nil_p(v)) return NULL;
  return sp_String_new((&("\xff")[1]));
}
/* Box the element itself. A padded zip row gets nil beyond the end. */
static inline sp_RbVal sp_StrArray_box_handle(sp_StrArray *a, sp_int i) {
  sp_strelem s = sp_StrArray_get_e(a, i);
  return s ? sp_box_nullable_obj(s, SP_BUILTIN_STRBUF) : sp_box_nil();
}
/* Borrow the current payload of a nullable String handle. */
static inline const char *sp_strbuf_read(sp_String *h) {
  return sp_String_cstr_nil(h);
}
/* ...except a read held across a block the program runs (the receiver or
   an argument of a call with a block, gsub!'s shadow): the block may change
   the String in place and move its payload, so the C builtin iterates over
   its own copy, as it did when every read was one */
static inline const char *sp_strbuf_read_own(sp_String *h) {
  if (h && SP_UNLIKELY(sp_String_is_frozen(h))) return sp_String_cstr(h);
  return h ? sp_str_concat(sp_String_cstr(h), (&("\xff")[1])) : NULL;
}
/* each_codepoint / codepoints with a block: NULL when the String is
   single-byte at the call (binary, or every byte 7-bit), which CRuby walks
   byte by byte over its current contents as each_byte does; otherwise the
   codepoints as they are now, which CRuby walks from a frozen copy */
static inline sp_IntArray *sp_str_codepoints_walk(sp_String *h) {
  const char *s = sp_String_cstr(h);
  return sp_str_is_binary(s) || sp_str_ascii_only(s) ? NULL : sp_str_codepoints_to_broken(s);
}
static inline sp_int sp_codepoints_walk_at(sp_IntArray *a, sp_int i) {
  sp_int v = sp_IntArray_get(a, i);
  if (SP_UNLIKELY(v < 0)) sp_raise_cls("ArgumentError", SPL("invalid byte sequence in UTF-8"));
  return v;
}
static inline sp_StrRange sp_srange_need_end(sp_StrRange r, int last) {
  if (last ? !r.last : !r.first)
    sp_raise_cls("RangeError", last ? "cannot get the last element of endless range"
                                    : "cannot get the first element of beginless range");
  return r;
}
/* ...the Range `s.upto(t)` walks (desugar_string_upto), made once both ends
   have run: a nil s is nil's NoMethodError for upto, not the TypeError a
   walk from a nil begin raises */
static inline sp_StrRange sp_srange_upto_recv(sp_StrRange r) {
  if (SP_UNLIKELY(!r.first)) sp_nil_recv("upto");
  return r;
}
/* Min and inclusive max return the Range's endpoint. An exclusive max
   returns a new String produced by the succession walk. */
static inline sp_String *sp_srange_extreme_h(sp_StrRange r, int greatest) {
  SP_GC_ROOT_SRANGE(r);
  const char *value = greatest ? sp_srange_max_v(r) : sp_srange_min_v(r);
  if (!value) return NULL;
  if (!greatest) return r.first;
  if (!r.excl) return r.last;
  SP_GC_ROOT_STR(value);
  return sp_String_new_shared(value);
}
/* Identity keeps the established byte address for a frozen String
   backed by external bytes. Other Strings use their handle address. */
static inline const void *sp_poly_identity_ptr(sp_RbVal v) {
  if (sp_rbval_is_string(v)) {
    sp_String *h = v.v.p;
    if (sp_String_is_frozen(h) && sp_str_fd_owner(h->data) != h) return h->data;
  }
  return v.v.p;
}
sp_int sp_rbval_hash_key(sp_RbVal v);   /* with the Hash key machinery below */
SP_UNUSED sp_PolyArray *sp_orange_to_a(const sp_ObjRange *r);
/* The Range walk, as the cold half (lib/sp_poly_cold.c) reaches it: the walk
   calls the program's succ and <=> through hooks the generated unit keeps
   static, which the cold half's own copy would read unset. So the cold half
   walks through the generated unit's copy, which a unit that can make a
   Range of objects (one with a `<=>` of its own) hands it at startup. */
typedef sp_PolyArray *(*sp_orange_walk_fn)(const sp_ObjRange *r);
extern sp_orange_walk_fn sp_orange_walk_lib;
#ifdef SPINEL_EXT_HOST
#define SP_ORANGE_WALK(r) sp_orange_walk_lib(r)
#else
#define SP_ORANGE_WALK(r) sp_orange_to_a(r)
#endif
static SP_UNUSED int sp_orange_walk_on(const sp_ObjRange *r, sp_RbVal v);
sp_RbVal sp_orange_walker(const sp_ObjRange *r);
SP_UNUSED sp_int sp_orange_walk_len(sp_ObjRange *w);
sp_PolyArray *sp_orange_first_n(const sp_ObjRange *r, sp_int n);
sp_PolyArray *sp_orange_take(const sp_ObjRange *r, sp_int n);
sp_RbVal sp_orange_walk_at(sp_ObjRange *w, sp_int i);
sp_bool sp_orange_eq(const sp_ObjRange *a, const sp_ObjRange *b);   /* defined with the Range helpers below */
sp_int sp_orange_hash(const sp_ObjRange *r);
sp_RbVal sp_orange_min(const sp_ObjRange *r);
sp_RbVal sp_orange_max(const sp_ObjRange *r);
/* A boxed value's #object_id: an immediate's is the one its typed form
   answers (an Integer's 2n+1, a Symbol's SP_SYM_OBJECT_ID, true's, nil's,
   a Float's key), so `[x][0].object_id == x.object_id`; any other is its
   identity.
   The box's payload was read as the id, which for an Integer, a Symbol and
   true is not the typed one. */
/* An object's #object_id from its identity: the address, non-negative as
   CRuby's id is. Where sp_int is the 32-bit pointer width, an address past
   half the range would be negative: halved (an object is aligned, so the
   ids stay distinct). */
static inline sp_int sp_identity_object_id(const void *p) {
  uintptr_t u = (uintptr_t)p;
  return sizeof(sp_int) < 8 ? (sp_int)(u >> 1) : (sp_int)u;
}
sp_int sp_poly_object_id(sp_RbVal v);
/* Box each element handle so aliases see changes through either Array. */
sp_PolyArray *sp_StrArray_to_poly_handles(sp_StrArray *a);
/* Box the result of to_s, preserving identity for a core String receiver. */
static inline sp_RbVal sp_poly_to_s_box(sp_RbVal v);
/* to_s of an instance of a String subclass is a new String of its bytes,
   not the instance, as CRuby's String#to_s: a later dup or class then
   answers String. A plain handle is not one (sp_bsub_cls_fn). */
static inline int sp_poly_is_str_subclass(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF && v.v.p &&
         sp_bsub_cls_fn && sp_bsub_cls_fn(v) >= 0;
}
sp_int sp_poly_is_exact_string(sp_RbVal v);
/* ...and the handle a String box's to_s answers: its own, or that new
   String's for a subclass instance */
static inline sp_String *sp_poly_to_s_strbuf(sp_RbVal v) {
  if (sp_poly_is_str_subclass(v)) return sp_String_new_unfrozen(sp_String_cstr((sp_String *)v.v.p));
  return (sp_String *)v.v.p;
}
/* A nullable String answers its own box for to_s, or the empty String for nil. */
static inline sp_RbVal sp_strbuf_to_s_box(sp_String *h) {
  return h ? sp_box_nullable_obj(h, SP_BUILTIN_STRBUF) : sp_box_str_new(sp_str_frozen_empty);
}
/* Missing a target and returning nil have different Ruby answers.
   The dispatch writes the actual result once and reports target presence. */
int sp_user_display_box(sp_RbVal v, int inspect, sp_RbVal *r);
/* Interpolation keeps the String itself until the literal is assembled.
   A non-String conversion answer displays the identity of its receiver. */
static inline sp_String *sp_interp_string(sp_RbVal value, int *neutral) {
  SP_GC_ROOT_RBVAL(value);
  sp_RbVal text = value;
  if (!sp_strface_b_box(value)) {
    if (!sp_user_display_box(value, 0, &text)) {
      if (value.tag == SP_TAG_CLASS) {
        /* ASCII class names are US-ASCII. A name containing a non-ASCII
           character contributes its encoding to the segment. */
        const char *name = sp_class_val_display(value);
        *neutral = !sp_str_is_binary(name) && sp_str_ascii_only(name);
        return sp_String_new_fresh(name);
      }
      *neutral = 1;
      return sp_String_new_fresh(sp_poly_to_s(value));
    }
    if (!sp_strface_b_box(text)) {
      *neutral = 1;
      return sp_String_new_fresh(sp_obj_to_s_fallback(value));
    }
  }
  SP_GC_ROOT_RBVAL(text);
  return sp_poly_as_strbuf(text);
}
static inline sp_RbVal sp_poly_to_s_box(sp_RbVal v) {
  sp_RbVal user;
  if (sp_user_display_box(v, 0, &user)) return user;
  if (sp_poly_is_str_subclass(v))
    return sp_box_obj(sp_String_new_unfrozen(sp_String_cstr((sp_String *)v.v.p)), SP_BUILTIN_STRBUF);
  if (sp_rbval_is_string(v)) return v;
  if (v.tag == SP_TAG_SYM) return sp_box_obj(sp_sym_to_s_new((sp_sym)v.v.i), SP_BUILTIN_STRBUF);
  return sp_box_str_new(sp_poly_to_s(v));
}
static inline sp_RbVal sp_poly_inspect_box(sp_RbVal v) {
  sp_RbVal r;
  if (sp_user_display_box(v, 1, &r)) return r;
  return sp_box_str_new(sp_poly_inspect(v));
}

/* Borrow the live payload of a boxed String, or NULL for another value. */
static inline const char *sp_poly_unbox_s(sp_RbVal v) {
  return sp_rbval_string_bytes(v);
}
/* The object pointer a boxed value carries, for a slot that holds pointers
   rather than sp_RbVal (a PtrArray of one user class). nil is a NULL element,
   which is how that slot spells nil already. */
static inline void *sp_poly_obj_ptr(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ ? v.v.p : NULL;
}
/* Install a hook the generated unit owns: its own static, and the copy
   lib/sp_poly_cold.c reads (<hook>_lib, defined there). */
#define SP_INSTALL_HOOK(h, fn) do { h = (fn); h##_lib = (fn); } while (0)
typedef sp_RbVal (*sp_user_binop_fn)(const char *op, sp_RbVal a, sp_RbVal b, sp_bool *handled);
/* The generated unit keeps this hook static, so a hook no code sets folds away; lib/sp_poly_cold.c
   reads sp_user_binop_hook_lib, which SP_INSTALL_HOOK sets beside it. */
#ifdef SPINEL_EXT_HOST
extern sp_user_binop_fn sp_user_binop_hook_lib;
#define sp_user_binop_hook sp_user_binop_hook_lib
#else
static sp_user_binop_fn sp_user_binop_hook = NULL;
extern sp_user_binop_fn sp_user_binop_hook_lib;
#endif
/* Re-entry into a reopened Time, Range or MatchData operator hook is guarded
   on sp_poly_recur_stack (SP_POLY_RECUR_BHOOK, lib/sp_inspect.h), which every
   longjmp unwind restores. */
/* The same for a user `[]=` on a BOXED receiver (sp_user_aset_dispatch):
   `r[k] ||= v` and `r[k] += v` on a boxed r store through sp_poly_set_poly,
   which knows only the builtin containers. `[]` goes through the binop hook
   above. handled stays FALSE when no arm takes the receiver and key. */
typedef void (*sp_user_aset_fn)(sp_RbVal recv, sp_RbVal key, sp_RbVal val, sp_bool *handled);
/* (kept static, with the copy lib/sp_poly_cold.c reads, as the binop hook) */
#ifdef SPINEL_EXT_HOST
extern sp_user_aset_fn sp_user_aset_hook_lib;
#define sp_user_aset_hook sp_user_aset_hook_lib
#else
static sp_user_aset_fn sp_user_aset_hook = NULL;
extern sp_user_aset_fn sp_user_aset_hook_lib;
#endif
/* eql? alone, through the same kind of table (sp_user_eql_dispatch): uniq
   and the set operations ask a program object's own eql? of any argument */
#ifdef SPINEL_EXT_HOST
extern sp_user_binop_fn sp_user_eql_hook_lib;
#define sp_user_eql_hook sp_user_eql_hook_lib
#else
static sp_user_binop_fn sp_user_eql_hook = NULL;
extern sp_user_binop_fn sp_user_eql_hook_lib;
#endif
/* The numeric coerce protocol from the other side: `5 + obj` asks obj for
   `coerce(5)` and applies the operator to the pair it answers. The generated
   TU installs a cls_id switch over the classes that define #coerce. The static
   path takes this route whenever the object's type is known at the call site;
   this is the same protocol for an operand that only reads poly (#3960). */
typedef sp_RbVal (*sp_user_coerce_fn)(const char *op, sp_RbVal recv, sp_RbVal obj, sp_bool *handled);
#ifdef SPINEL_EXT_HOST
extern sp_user_coerce_fn sp_user_coerce_hook_lib;
#define sp_user_coerce_hook sp_user_coerce_hook_lib
#else
static sp_user_coerce_fn sp_user_coerce_hook = NULL;
extern sp_user_coerce_fn sp_user_coerce_hook_lib;
#endif
static sp_bool sp_poly_numeric_p(sp_RbVal v);  /* fwd: the coerce guard below is numeric-only */
SP_COLD static const char *sp_nomethod_msg(const char *m, sp_RbVal v);  /* fwd: spells nil/true/false as themselves */
/* The numeric tower: the kinds an arithmetic arm below may convert. NOT
   sp_poly_numeric_p, which guards the coerce protocol and has to stay
   int/float/bigint. */
static inline sp_bool sp_poly_tower_p(sp_RbVal v) {
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT || v.tag == SP_TAG_BIGINT) return TRUE;
  return v.tag == SP_TAG_OBJ && v.v.p &&
         (v.cls_id == SP_BUILTIN_RATIONAL || v.cls_id == SP_BUILTIN_BIG_RATIONAL ||
          v.cls_id == SP_BUILTIN_COMPLEX);
}
/* The tower kinds that OWN an arm: a Bignum, Rational, BigRational or Complex
   on EITHER side sends the pair to that arm, which converts the other side
   with sp_poly_as_bigint / as_rational / as_complex -- and those read a
   String, Array, Hash, nil or Symbol as ZERO. So `10**30 + "x"` answered the
   Bignum where Ruby raises. An int or a float owns no such arm (every int and
   float branch tests both tags), so a plain number beside a String already
   falls through to the operator's own failure. */
static inline sp_bool sp_poly_tower_arm_p(sp_RbVal v) {
  if (v.tag == SP_TAG_BIGINT) return TRUE;
  return v.tag == SP_TAG_OBJ && v.v.p &&
         (v.cls_id == SP_BUILTIN_RATIONAL || v.cls_id == SP_BUILTIN_BIG_RATIONAL ||
          v.cls_id == SP_BUILTIN_COMPLEX);
}
/* An arm-owning operand beside something that is no number at all: there is no
   arm to reach, and the failure belongs to the operator. sp_poly_binop_bad
   words it as Ruby does -- "String can't be coerced into Integer" from the
   Bignum's side, "no implicit conversion of Integer into String" from the
   String's. Asked once at the head of each of the six arithmetic ops. */
static inline sp_bool sp_poly_tower_mismatch(sp_RbVal a, sp_RbVal b) {
  /* A scalar numeric receiver also needs a numeric operand before conversion. */
  if (sp_poly_numeric_p(a) && !sp_poly_tower_p(b)) return TRUE;
  return (sp_poly_tower_arm_p(a) || sp_poly_tower_arm_p(b)) &&
         (!sp_poly_tower_p(a) || !sp_poly_tower_p(b));
}
sp_RbVal sp_poly_binop_bad(const char *op, sp_RbVal recv, sp_RbVal arg);
/* A user object on the left of a binary operator: its own method is the
   answer, and sp_poly_binop_bad is where the dispatch hook lives. Only
   `+`, `-` and `*` reached it -- every other operator coerced the object to
   an integer (0) or failed the comparison, so `money / 5` inside a block
   answered a builtin result and `money < other` raised (#3501, #3502). */
static inline int sp_poly_is_user_obj(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id >= 0;
}
/* The elements a program object's #each yields, where its class reaches
   Enumerable (sp_obj_each_a): an Array, or nil for any other value. */
static SP_O0_INLINE sp_RbVal sp_obj_each_elems(sp_RbVal v) {
  sp_RbVal a = sp_poly_is_user_obj(v) && v.v.p && sp_obj_each_a_fn ? sp_obj_each_a_fn(v) : sp_box_nil();
  return a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) ? a : sp_box_nil();
}
/* The array a program object's Enumerable methods walk: the elements its
   #each yields, or what its #to_a answers when it has none of those (a
   Struct). nil when neither hook answers an array. */
static SP_O0_INLINE sp_RbVal sp_obj_walk_a(sp_RbVal v) {
  sp_RbVal a = sp_obj_each_a_fn ? sp_obj_each_a_fn(v) : sp_box_nil();
  if (!(a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id)) && sp_obj_to_a_fn) a = sp_obj_to_a_fn(v);
  return a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) ? a : sp_box_nil();
}
/* A program object's #each as an Enumerator that runs it only as far as it
   is read, for first, take, include? and lazy, which stop early: NULL for
   a class without one, which those read through sp_obj_walk_a. The
   Enumerator boxed, or nil. */
static SP_O0_INLINE sp_RbVal sp_poly_user_gen(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id < 0 || !v.v.p || !sp_obj_each_gen_fn) return sp_box_nil();
  sp_RbVal e = sp_obj_each_gen_fn(v);
  return e.tag == SP_TAG_OBJ && e.cls_id == SP_BUILTIN_ENUMERATOR && e.v.p ? e : sp_box_nil();
}
/* The operand of an Array operator (+ - | & concat) converted implicitly,
   as CRuby's to_ary: a program object answering #to_ary becomes that
   Array, and one whose #to_ary answers a non-Array is CRuby's TypeError.
   Anything else comes back as it was, for the caller's own error. */
/* What the to_ary answer a of program object v makes of it, as CRuby's
   rb_check_array_type: an Array is the value, nil keeps the object, and
   any other answer is CRuby's TypeError. A call site that calls its own
   version of to_ary hands that version's answer here. */
static SP_O0_INLINE sp_RbVal sp_poly_ary_answer(sp_RbVal v, sp_RbVal a) { a = sp_arr_res(a);
  if (a.tag == SP_TAG_NIL) return v;
  if (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_array_kind(a.cls_id)) return a;
  const char *cn = sp_poly_class_name(v);
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Array (%s#to_ary gives %s)", cn, cn, sp_poly_class_name(a)));
  return v;
}
static SP_O0_INLINE sp_RbVal sp_poly_ary_operand(sp_RbVal v) {
  if (!(sp_poly_is_user_obj(v) && v.v.p && sp_obj_to_ary_fn)) return v;
  return sp_poly_ary_answer(v, sp_obj_to_ary_fn(v));
}

/* One element of Array#to_h, converted as CRuby's rb_check_array_type: a
   program object with #to_ary (public or not) becomes that Array. One with
   no to_ary, or whose to_ary answers nil, comes back as it was, for the
   caller's "wrong element type" error. The caller converts each element
   just before it checks it, so the to_ary calls and the errors come in
   CRuby's order. */
static inline sp_RbVal sp_poly_pair_to_ary(sp_RbVal e) {
  return sp_poly_is_user_obj(e) && e.v.p ? sp_poly_ary_operand(e) : e;
}
/* The rows of Array#transpose, as CRuby's rb_ary_transpose reads them: the
   row count once, then for each row its Array (a program object through
   its to_ary, public or not) and a length check against the first row,
   before the next to_ary runs. Only an array with a program object row
   is copied; the transpose itself raises for any other row that is no
   Array. */
static SP_O0_INLINE sp_int sp_poly_arr_len(sp_RbVal a);           /* defined below */
sp_PolyArray *sp_PolyArray_append_all(sp_PolyArray *a, sp_PolyArray *b);  /* defined below */
sp_PolyArray *sp_poly_transpose_rows(sp_PolyArray *a);
static int sp_poly_user_cmp(const char *op, sp_RbVal a, sp_RbVal b, sp_RbVal *out);  /* fwd */
/* An object of the program's subclass of Time or Array (`class Rev <
   Time`) is boxed with the builtin's id. The class its allocation names
   (sp_bsub_cls_fn) holds the methods the program wrote, so the operator
   tables take that class's id. Any other value comes back as it was. */
static inline sp_RbVal sp_poly_bsub_obj(sp_RbVal v) {
  if (SP_UNLIKELY(sp_bsub_cls_fn != NULL) && v.tag == SP_TAG_OBJ && v.cls_id < 0 && v.v.p) {
    int k = sp_bsub_cls_fn(v);
    if (k >= 0) v.cls_id = k;
  }
  return v;
}
/* The operator an object of the program's subclass of String, Array or
   Hash answers on a boxed receiver: its class's own method (the builtin's
   helpers read the box's builtin id and pass it by). 0 when the class
   defines no such operator for the operand. */
static SP_O0_INLINE SP_UNUSED int sp_poly_bsub_binop(const char *op, sp_RbVal a, sp_RbVal b, sp_RbVal *out) {
  if (SP_LIKELY(sp_bsub_cls_fn == NULL) || !sp_user_binop_hook || a.tag != SP_TAG_OBJ || a.cls_id >= 0) return 0;
  sp_RbVal ua = sp_poly_bsub_obj(a);
  if (ua.cls_id < 0) return 0;
  sp_bool h = FALSE;
  sp_RbVal r = sp_user_binop_hook(op, ua, b, &h);
  if (!h) return 0;
  *out = r;
  return 1;
}
/* A boxed `a op b` the program writes, where a subclass of String, Array
   or Hash defines op: that class's method, else the builtin's helper fn.
   A `super` into the builtin's operator calls fn itself. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_bsub_op(const char *op, sp_RbVal (*fn)(sp_RbVal, sp_RbVal), sp_RbVal a, sp_RbVal b) {
  sp_RbVal u;
  if (sp_poly_bsub_binop(op, a, b, &u)) return u;
  return fn(a, b);
}
/* (the same for & | ^, sp_poly_bitop's op 0, 1, 2) */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_bsub_bitop(sp_RbVal a, sp_RbVal b, int op) {
  sp_RbVal u;
  if (sp_poly_bsub_binop(op == 0 ? "&" : op == 1 ? "|" : "^", a, b, &u)) return u;
  return sp_poly_bitop(a, b, op);
}
/* ...and the `<=>` such an object's class answers, read as sp_poly_cmp
   answers (0 when no program `<=>` takes the pair) */
int sp_poly_bsub_cmp(sp_RbVal a, sp_RbVal b, sp_int *r, sp_bool *comparable);
/* set when sp_poly_bsub_cmp ran the class's own <=>: its nil stays "not comparable" */
/* per OS thread: it is cleared and read around one comparison, which no
   other green thread's code runs inside unless a program <=> runs, and
   that one sets it on its own way out (#11846) */
extern SP_TLS int sp_poly_bsub_ran;
/* Two Integers return from an inline head at the call site, as in
   sp_poly_bitop; another pair calls the full body (sp_poly_add_slow). */
static sp_RbVal sp_poly_add_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_RbVal sp_poly_add(sp_RbVal a, sp_RbVal b) { if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) return SP_POLY_INT_OP(add, a.v.i, b.v.i); return sp_poly_add_slow(a, b); }
static SP_O0_INLINE sp_RbVal sp_poly_add_slow(sp_RbVal a, sp_RbVal b) { a = sp_arr_res(a); b = sp_arr_res(b); /* Two plain numbers are what a boxed arithmetic loop actually holds, and the tower checks below cannot match either tag: answer them first rather than after eight of them (#3984). */ if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return sp_box_float(a.v.f + b.v.f); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return SP_POLY_INT_OP(add, a.v.i, b.v.i); if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_INT) return sp_box_float(a.v.f + (sp_float)b.v.i); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_FLT) return sp_box_float((sp_float)a.v.i + b.v.f); /* a user object on either side belongs to the binop hook and the coerce protocol, not to the tower branches below -- those match on the RECEIVER kind and would convert the object to a number of that kind */ if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && sp_poly_is_user_obj(b)) b = sp_poly_ary_operand(b); if (SP_UNLIKELY(sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b))) return sp_poly_binop_bad("+", a, b); /* Time arithmetic takes any real number of the tower -- an offset may be a Rational or a Bignum -- so it answers before the guard below, which would otherwise call the pair a coercion failure. */ if (SP_UNLIKELY(a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_TIME && a.v.p)) { if (b.tag == SP_TAG_INT) return sp_box_timev(sp_timev_add_i(*(sp_Time *)a.v.p, b.v.i)); /* a Rational exactly to the nanosecond (sp_timev_add_rat) */ if (sp_poly_is_rational(b) && b.v.p) return sp_box_timev(sp_timev_add_rat(*(sp_Time *)a.v.p, ((sp_Rational *)b.v.p)->num, ((sp_Rational *)b.v.p)->den, 0)); if (sp_poly_tower_p(b) && !(b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX)) return sp_box_timev(sp_timev_add_f(*(sp_Time *)a.v.p, sp_poly_to_d_with_rational(b))); /* anything else is CRuby's TypeError, as on the typed path */ if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_TIME) sp_raise_cls("TypeError", "time + time?"); sp_raise_cls("TypeError", sp_sprintf("can't convert %s into an exact number", sp_poly_class_name(b))); } if (SP_UNLIKELY(sp_poly_tower_mismatch(a, b))) return sp_poly_binop_bad("+", a, b); if ((a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) || (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX)) return sp_box_complex(sp_complex_add(sp_poly_as_complex(a), sp_poly_as_complex(b))); if (sp_poly_brat_pair(a, b)) { if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_box_float(sp_poly_to_f(a) + sp_poly_to_f(b)); return sp_brat_add_poly(a, b); } if ((sp_poly_is_rational(a) || sp_poly_is_rational(b)) && a.tag != SP_TAG_FLT && b.tag != SP_TAG_FLT) return SP_POLY_RAT_OP(add, 0, a, b); if ((sp_poly_is_rational(a) || sp_poly_is_rational(b)) && (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT)) return sp_box_float(sp_poly_to_f_with_rational(a) + sp_poly_to_f_with_rational(b)); if (a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT) { if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_box_float(sp_poly_to_f(a) + sp_poly_to_f(b)); return sp_box_bigint(sp_bigint_add(sp_poly_as_bigint(a), sp_poly_as_bigint(b))); } if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return SP_POLY_INT_OP(add, a.v.i, b.v.i); if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return sp_box_float(a.v.f + b.v.f); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_FLT) return sp_box_float((sp_float)a.v.i + b.v.f); if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_INT) return sp_box_float(a.v.f + (sp_float)b.v.i); if (sp_rbval_is_string(a) && sp_rbval_is_string(b)) return sp_box_str_new(sp_str_concat(sp_rbval_string_bytes(a), sp_rbval_string_bytes(b))); if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && b.tag == SP_TAG_OBJ && sp_poly_is_array_kind(b.cls_id)) { SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b); sp_PolyArray *pa = sp_poly_to_poly_array(a); SP_GC_ROOT(pa); sp_PolyArray *pb = sp_poly_to_poly_array(b); SP_GC_ROOT(pb); return sp_box_poly_array(sp_PolyArray_concat(pa, pb)); } return sp_poly_binop_bad("+", a, b); }
/* The walk of a sequence whose step is no number (lib/sp_poly_cold.c) adds through this unit's
   sp_poly_add, whose overflow check follows the unit's mode: a call that can make such a sequence
   sets the hook. */
extern sp_RbVal (*sp_poly_add_hook_lib)(sp_RbVal a, sp_RbVal b);
static sp_RbVal sp_poly_sub_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_RbVal sp_poly_sub(sp_RbVal a, sp_RbVal b) { if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) return SP_POLY_INT_OP(sub, a.v.i, b.v.i); return sp_poly_sub_slow(a, b); }
static SP_O0_INLINE sp_RbVal sp_poly_sub_slow(sp_RbVal a, sp_RbVal b) { a = sp_arr_res(a); b = sp_arr_res(b); /* Two plain numbers are what a boxed arithmetic loop actually holds, and the tower checks below cannot match either tag: answer them first rather than after eight of them (#3984). */ if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return sp_box_float(a.v.f - b.v.f); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return SP_POLY_INT_OP(sub, a.v.i, b.v.i); if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_INT) return sp_box_float(a.v.f - (sp_float)b.v.i); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_FLT) return sp_box_float((sp_float)a.v.i - b.v.f); /* a user object on either side belongs to the binop hook and the coerce protocol, not to the tower branches below -- those match on the RECEIVER kind and would convert the object to a number of that kind */ if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && sp_poly_is_user_obj(b)) b = sp_poly_ary_operand(b); if (SP_UNLIKELY(sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b))) return sp_poly_binop_bad("-", a, b); /* see sp_poly_add: Time answers before the guard, and Time - Time is a Float count of seconds. */ if (SP_UNLIKELY(a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_TIME && a.v.p)) { if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_TIME && b.v.p) return sp_box_float(sp_timev_sub_t(*(sp_Time *)a.v.p, *(sp_Time *)b.v.p)); if (b.tag == SP_TAG_INT) return sp_box_timev(sp_timev_sub_i(*(sp_Time *)a.v.p, b.v.i)); if (sp_poly_is_rational(b) && b.v.p) return sp_box_timev(sp_timev_add_rat(*(sp_Time *)a.v.p, ((sp_Rational *)b.v.p)->num, ((sp_Rational *)b.v.p)->den, 1)); if (sp_poly_tower_p(b) && !(b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX)) return sp_box_timev(sp_timev_add_f(*(sp_Time *)a.v.p, -sp_poly_to_d_with_rational(b))); } if (SP_UNLIKELY(sp_poly_tower_mismatch(a, b))) return sp_poly_binop_bad("-", a, b); if ((a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) || (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX)) return sp_box_complex(sp_complex_sub(sp_poly_as_complex(a), sp_poly_as_complex(b))); if (sp_poly_brat_pair(a, b)) { if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_box_float(sp_poly_to_f(a) - sp_poly_to_f(b)); return sp_brat_sub_poly(a, b); } if ((sp_poly_is_rational(a) || sp_poly_is_rational(b)) && a.tag != SP_TAG_FLT && b.tag != SP_TAG_FLT) return SP_POLY_RAT_OP(sub, 1, a, b); if ((sp_poly_is_rational(a) || sp_poly_is_rational(b)) && (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT)) return sp_box_float(sp_poly_to_f_with_rational(a) - sp_poly_to_f_with_rational(b)); if (a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT) { if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_box_float(sp_poly_to_f(a) - sp_poly_to_f(b)); return sp_box_bigint(sp_bigint_sub(sp_poly_as_bigint(a), sp_poly_as_bigint(b))); } if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return SP_POLY_INT_OP(sub, a.v.i, b.v.i); if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return sp_box_float(a.v.f - b.v.f); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_FLT) return sp_box_float((sp_float)a.v.i - b.v.f); if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_INT) return sp_box_float(a.v.f - (sp_float)b.v.i);
  /* two Arrays: the set difference, mirroring the concat branch sp_poly_add
     has. Without it a poly-carried Array pair reached the failure message,
     which then read "no implicit conversion of Array into Array" (#3475). */
  if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && b.tag == SP_TAG_OBJ && sp_poly_is_array_kind(b.cls_id)) { SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b); sp_PolyArray *pa = sp_poly_to_poly_array(a); SP_GC_ROOT(pa); sp_PolyArray *pb = sp_poly_to_poly_array(b); SP_GC_ROOT(pb); return sp_box_poly_array(sp_PolyArray_difference(pa, pb)); }
  return sp_poly_binop_bad("-", a, b); }
static SP_INLINE sp_int sp_poly_arg_int_chk(sp_RbVal v);
static SP_INLINE const char *sp_poly_check_str(sp_RbVal v);
static sp_RbVal sp_poly_mul_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_RbVal sp_poly_mul(sp_RbVal a, sp_RbVal b) { if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) return SP_POLY_INT_OP(mul, a.v.i, b.v.i); return sp_poly_mul_slow(a, b); }
static SP_O0_INLINE sp_RbVal sp_poly_mul_slow(sp_RbVal a, sp_RbVal b) { a = sp_arr_res(a); b = sp_arr_res(b); /* Two plain numbers are what a boxed arithmetic loop actually holds, and the tower checks below cannot match either tag: answer them first rather than after eight of them (#3984). */ if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return sp_box_float(a.v.f * b.v.f); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return SP_POLY_INT_OP(mul, a.v.i, b.v.i); if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_INT) return sp_box_float(a.v.f * (sp_float)b.v.i); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_FLT) return sp_box_float((sp_float)a.v.i * b.v.f); /* a user object on either side belongs to the binop hook and the coerce protocol, not to the tower branches below -- those match on the RECEIVER kind and would convert the object to a number of that kind */ if (SP_UNLIKELY(sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b))) { SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b); const char *js = !sp_poly_is_user_obj(a) && a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) ? sp_poly_check_str(b) : NULL; if (js) return sp_box_str_new(sp_poly_join(a, js)); return !sp_poly_is_user_obj(a) && (sp_rbval_is_string(a) || (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id))) ? sp_poly_mul(a, sp_box_int(sp_poly_arg_int_chk(b))) : sp_poly_binop_bad("*", a, b); } /* a Bignum count of a String's or an Array's repeat is the count's conversion RangeError, not a number the receiver converts to */ if (SP_UNLIKELY(b.tag == SP_TAG_BIGINT) && (sp_rbval_is_string(a) || (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id)))) return sp_poly_mul(a, sp_box_int(sp_poly_arg_int_chk(b))); if (SP_UNLIKELY(sp_poly_tower_mismatch(a, b))) return sp_poly_binop_bad("*", a, b); if ((a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) || (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX)) { /* a real side multiplies each part (Complex#* with a real) */ if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) return sp_box_complex(sp_complex_mul_poly(sp_poly_as_complex(a), b)); return sp_box_complex(sp_complex_lmul_poly(a, sp_poly_as_complex(b))); } if (sp_poly_brat_pair(a, b)) { if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_box_float(sp_poly_to_f(a) * sp_poly_to_f(b)); return sp_brat_mul_poly(a, b); } if ((sp_poly_is_rational(a) || sp_poly_is_rational(b)) && a.tag != SP_TAG_FLT && b.tag != SP_TAG_FLT) return SP_POLY_RAT_OP(mul, 2, a, b); if ((sp_poly_is_rational(a) || sp_poly_is_rational(b)) && (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT)) return sp_box_float(sp_poly_to_f_with_rational(a) * sp_poly_to_f_with_rational(b)); if (a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT) { if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_box_float(sp_poly_to_f(a) * sp_poly_to_f(b)); return sp_box_bigint(sp_bigint_mul(sp_poly_as_bigint(a), sp_poly_as_bigint(b))); } if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return SP_POLY_INT_OP(mul, a.v.i, b.v.i); if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return sp_box_float(a.v.f * b.v.f); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_FLT) return sp_box_float((sp_float)a.v.i * b.v.f); if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_INT) return sp_box_float(a.v.f * (sp_float)b.v.i); if (sp_rbval_is_string(a) && b.tag == SP_TAG_INT) return sp_rbval_string_bytes(a) ? sp_box_str_new(sp_str_repeat(sp_rbval_string_bytes(a), b.v.i)) : a; /* String#*; NULL is the empty string */ /* Array#*: an Integer repeats, a String joins (#4834). A boxed Array fell to the bad-operand report, which read as the argument failing to convert into an Array. */ if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id)) { if (sp_rbval_is_string(b)) return sp_box_str_new(sp_poly_join(a, sp_rbval_string_bytes(b) ? sp_rbval_string_bytes(b) : sp_str_empty)); if (b.tag == SP_TAG_INT) return sp_box_poly_array(sp_poly_array_repeat(a, b.v.i)); } if (sp_rbval_is_string(a) || (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id))) return sp_poly_mul(a, sp_box_int(sp_poly_arg_int_chk(b))); return sp_poly_binop_bad("*", a, b); }

/* An Integer array's sum (mul 0) or product (mul 1) folded boxed from acc:
   each step through the mode's checked operation, so --int-overflow=promote
   carries a total past the word as the Bignum, as CRuby does; raise mode
   raises and wrap wraps. A nil element reaches the operator's own raise. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_IntArray_fold_v(sp_IntArray *a, sp_RbVal acc, int mul) {
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(acc);
  for (sp_int i = 0; a && i < a->len; i++) {
    if (SP_UNLIKELY(sp_IntArray_elem_nil(a, i))) { acc = mul ? sp_poly_mul(acc, sp_box_nil()) : sp_poly_add(acc, sp_box_nil()); continue; }
    sp_int x = a->data[a->start + i];
    if (acc.tag == SP_TAG_INT) acc = mul ? SP_POLY_INT_OP(mul, acc.v.i, x) : SP_POLY_INT_OP(add, acc.v.i, x);
    else acc = mul ? sp_poly_mul(acc, sp_box_int(x)) : sp_poly_add(acc, sp_box_int(x));
  }
  return acc;
}
/* the same without a seed (inject / reduce with only the operator): the
   first element starts the fold, and an empty array answers nil */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_IntArray_fold1_v(sp_IntArray *a, int mul) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("inject"); if (a->len == 0) return sp_box_nil();
  SP_GC_ROOT(a);
  sp_RbVal acc = sp_IntArray_box_elem(a, 0);
  SP_GC_ROOT_RBVAL(acc);
  for (sp_int i = 1; i < a->len; i++) {
    if (SP_UNLIKELY(sp_IntArray_elem_nil(a, i))) { acc = mul ? sp_poly_mul(acc, sp_box_nil()) : sp_poly_add(acc, sp_box_nil()); continue; }
    sp_int x = a->data[a->start + i];
    if (acc.tag == SP_TAG_INT) acc = mul ? SP_POLY_INT_OP(mul, acc.v.i, x) : SP_POLY_INT_OP(add, acc.v.i, x);
    else acc = mul ? sp_poly_mul(acc, sp_box_int(x)) : sp_poly_add(acc, sp_box_int(x));
  }
  return acc;
}
sp_int sp_poly_to_i_cold(sp_RbVal v);
/* Int and float are what an unboxed integer slot is fed in a hot loop; every
   other kind -- bigint, a numeric string, a Rational, a Time -- goes out of
   line. Inlining those too put a strtoll call, the bigint reader and the
   BigRational conversion inside PPU#render_pixel, 1.7KB of code the pixel
   loop walks past on its way through. */
static inline sp_int sp_float_fit_i(sp_float v);   /* fwd: defined with the domain checks */
static SP_INLINE sp_int sp_poly_to_i(sp_RbVal v) {
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_SYM) return v.v.i;
  /* Not a bare cast: a Float past sp_int's range makes that undefined, which
     is what #4657 removed from the statically-typed sites -- this boxed one
     was out of its reach and saturated silently (#4688). */
  if (v.tag == SP_TAG_FLT) return sp_float_fit_i(v.v.f);
  return sp_poly_to_i_cold(v);
}
sp_int sp_poly_arg_int_obj(sp_RbVal v);   /* the object arm, below */
sp_int sp_obj_to_int_answer(int cls_id, sp_RbVal r);   /* a user #to_int's answer judged: sp_poly_cold.c */
/* Does this Bignum fit the Integer slot? The width is sp_int's, not a
   64-bit constant: under -m32 sp_int is 32 bits, so a 40-bit value passed a
   `<= 63` test and was then silently cut by the cast -- the very shape of
   wrong answer the arms below exist to remove. -2**63 has bit_length 63
   and fits. */
static SP_O0_INLINE int sp_bigint_fits_int(sp_Bigint *b) {
  return sp_bigint_bit_length(b) <= (sp_int)(sizeof(sp_int) * 8 - 1);
}
/* A Bignum shift count as an sp_int: one past the word's range is held at
   the largest count of its sign, which shifts every bit out (`5 >> 2**65`
   is 0, `-5 >> 2**65` is -1, `5 << -2**65` is 0). Truncating it took its
   low bits for the count. */
static SP_O0_INLINE SP_UNUSED sp_int sp_bigint_shift_count(sp_Bigint *b) {
  if (sp_bigint_fits_int(b)) return (sp_int)sp_bigint_to_int(b);
  return sp_bigint_sign(b) < 0 ? (sp_int)(INTPTR_MIN + 1) : (sp_int)INTPTR_MAX;
}
/* A value typed Bignum in a C long argument (an index, a count, a width):
   one the slot cannot hold is CRuby's RangeError, as a boxed one is
   (sp_poly_arg_int_chk_slow). Its low word deleted a[0] for
   `a.delete_at(2**70)`. */
static SP_O0_INLINE SP_UNUSED sp_int sp_bigint_arg_int_chk(sp_Bigint *b) {
  if (!sp_bigint_fits_int(b)) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  return (sp_int)sp_bigint_to_int(b);
}
/* A Bignum limit of an Integer counter's upto or downto, as the counter's
   sp_int: one past the word is held at the word's end on its side, and
   *where says whether it lies ahead of the walk (1: the counter runs to the
   word's end and on past it), behind it (-1: no value is walked) or in the
   word (0). */
static SP_O0_INLINE SP_UNUSED sp_int sp_bigint_walk_limit(sp_Bigint *b, int up, int *where) {
  if (sp_bigint_fits_int(b)) { *where = 0; return (sp_int)sp_bigint_to_int(b); }
  int pos = sp_bigint_sign(b) > 0;
  *where = pos == !!up ? 1 : -1;
  return pos ? (sp_int)INTPTR_MAX : (sp_int)INTPTR_MIN;
}
/* A Bignum receiver of an upto or downto, as the counter's sp_int (*where
   0). One past the word walks nothing where its limit lies behind it
   (*where -1); one whose walk has a value would yield a value past the
   Integer slot, the conversion's RangeError. */
static SP_O0_INLINE SP_UNUSED sp_int sp_bigint_walk_recv(sp_Bigint *b, int walks, int *where) {
  *where = 0;
  if (sp_bigint_fits_int(b)) return (sp_int)sp_bigint_to_int(b);
  if (!walks) { *where = -1; return 0; }
  return sp_bigint_arg_int_chk(b);
}
/* The counter of an upto or downto stood at the word's end with its Bignum
   limit still ahead: the next value is past the Integer slot */
static SP_O0_INLINE SP_UNUSED int sp_int_walk_past(int up) {
  sp_raise_cls("RangeError", up ? "integer overflow in upto" : "integer overflow in downto");
  return 0;
}
/* An Integer base to a Bignum exponent past the word, as int_pow takes it:
   1 and -1 stay exact, 0 is 0 or ZeroDivisionError, and another base is
   "exponent is too large" */
static SP_O0_INLINE SP_UNUSED sp_int sp_int_pow_bigexp(sp_int base, sp_Bigint *e) {
  if (base == 1) return 1;
  if (base == -1) return sp_bigint_even_p(e) ? 1 : -1;
  if (base == 0) {
    if (sp_bigint_sign(e) < 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
    return 0;
  }
  sp_raise_cls("ArgumentError", "exponent is too large");
}
/* `**` and `pow` with an exponent typed Bignum, for an Integer result and
   for a Bignum one; a Bignum base to such an exponent is too large */
static SP_O0_INLINE SP_UNUSED int sp_bigint_pow_exp_fits(sp_Bigint *e) {
  return sp_bigint_fits_int(e) && (sp_int)sp_bigint_to_int(e) != (sp_int)INTPTR_MIN;   /* the word minimum is too large, and its negation overflows */
}
static SP_O0_INLINE SP_UNUSED sp_int sp_int_pow_big(sp_int base, sp_Bigint *e) {
  if (sp_bigint_pow_exp_fits(e)) return sp_int_pow(base, (sp_int)sp_bigint_to_int(e));
  return sp_int_pow_bigexp(base, e);
}
static SP_O0_INLINE SP_UNUSED sp_Bigint *sp_bigint_pow_big(sp_Bigint *base, sp_Bigint *e) {
  if (sp_bigint_pow_exp_fits(e)) return sp_bigint_pow(base, sp_bigint_to_int(e));
  if (!sp_bigint_fits_int(base)) sp_raise_cls("ArgumentError", "exponent is too large");
  return sp_bigint_new_int(sp_int_pow_bigexp((sp_int)sp_bigint_to_int(base), e));
}
sp_int sp_poly_to_i_cold(sp_RbVal v);

/* sp_poly_to_i without the conversion protocol: this slot MIGHT not be read as
   a number, so an object is not an error here and reads as 0. Only for slots
   filled speculatively, never for one the program really indexes by. */
sp_int sp_poly_slot_i(sp_RbVal v);

/* The sp_int slot a proc argument held boxed takes. A block parameter typed
   as a pointer reads it from that slot, so the pointer rides it, as the
   parameter's type reads it (sp_poly_slot_kinds), and only when the box is of
   that kind. Any other box, or a parameter whose type is not known, takes
   sp_poly_slot_arg: sp_poly_slot_i, but a Float's slot is dead (a Float
   parameter reads the boxed side channel), so Infinity and NaN do not raise
   here. */
static SP_O0_INLINE sp_int sp_poly_slot_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return 0;
  return sp_poly_slot_i(v);
}
/* A box's pointer, for the blocks that read their parameter from the slot:
   strs says a block reads a plain String (1: its bytes, a handle box's live
   bytes included) or the handle (2); c0..c3 are the classes of the objects
   and collections the others are typed as. A box of no such kind, or a
   handle box with blocks of both String kinds to feed, takes sp_poly_slot_arg. */
static SP_O0_INLINE sp_int sp_poly_slot_kinds(sp_RbVal v, int strs, int c0, int c1, int c2, int c3) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF && v.v.p) {
    if (strs == 1) return (sp_int)(uintptr_t)sp_String_cstr((sp_String *)v.v.p);
    if (strs == 2) return (sp_int)(uintptr_t)v.v.p;
  }
  else if (v.tag == SP_TAG_OBJ && (v.cls_id == c0 || v.cls_id == c1 || v.cls_id == c2 || v.cls_id == c3))
    return (sp_int)(uintptr_t)v.v.p;
  return sp_poly_slot_arg(v);
}

/* CRuby's implicit conversion protocol on a BOXED user object: it converts
   through the class's compiled #to_int / #to_str (the generated bridge), and a
   class defining neither is CRuby's TypeError -- where the object read as 0 or
   as its #to_s rendering and the caller answered a wrong result in silence,
   which is the one outcome these boundaries must not have. Builtin-backed
   objects carry a NEGATIVE cls_id and never reach here; the callers test for
   that, and the ordinary conversions already know them (Time, Rational, ...).
   Both are cold by construction: the object case is the rare one, and keeping
   it off sp_poly_to_i's inlined fast path is worth 5-7% on optcarrot. */
sp_int sp_poly_arg_int_obj(sp_RbVal v);
sp_IntArray *sp_poly_winsize_arg(sp_RbVal v);
sp_String *sp_poly_arg_str_obj(sp_RbVal v);
/* A builtin value's conversion (sp_root_conv_fn's which) through the program's method at the roots, its answer in
   *out; 0 where the program has none */
int sp_root_conv(sp_RbVal v, int which, sp_RbVal *out);
static const char *sp_obj_to_str_answer(sp_RbVal r, const char *cn);
/* A boxed value entering a `const char *` ARGUMENT slot. sp_poly_to_s cannot
   carry the protocol the way sp_poly_to_i does: its object arm renders through
   #to_s, which is right for interpolation and for `puts`, so the argument
   boundary needs its own form. Every other tag keeps the slot's existing
   looseness (an Integer argument still stringifies) -- a separate
   compatibility question from this protocol, deliberately left alone. */
static SP_O0_INLINE SP_NOINLINE const char *sp_poly_arg_str_slow(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) return sp_String_cstr_nil(sp_poly_arg_str_obj(v));
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJECT && sp_root_conv_fn) {
    sp_RbVal r;
    if (sp_root_conv(v, 1, &r)) return sp_obj_to_str_answer(r, "Object");
  }
  return sp_poly_to_s(v);
}
sp_RbVal sp_rbs_str_arg_obj(sp_RbVal v);
static SP_INLINE sp_RbVal sp_rbs_str_arg(sp_RbVal v) {
  if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.cls_id >= 0)) return sp_rbs_str_arg_obj(v);
  return v;
}
static SP_INLINE const char *sp_poly_arg_str(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  return sp_poly_arg_str_slow(v);
}
/* A line reader's separator argument: a boxed nil stays nil (NULL, read to
   the end), where sp_poly_arg_str turns it into "", which is paragraph mode. */
static SP_INLINE const char *sp_poly_sep_str(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return NULL;
  return sp_poly_arg_str(v);
}
/* a line reader's lone boxed argument: an Integer is the limit with the
   default separator, anything else the separator with no limit */
static SP_INLINE const char *sp_poly_gets_sep(sp_RbVal v) { return v.tag == SP_TAG_INT ? SPL("\n") : sp_poly_sep_str(v); }
static SP_INLINE sp_int sp_poly_gets_lim(sp_RbVal v) { return v.tag == SP_TAG_INT ? v.v.i : 0; }
static SP_INLINE sp_oint sp_poly_gets_olim(sp_RbVal v) { return v.tag == SP_TAG_INT ? sp_oint_of(v.v.i) : sp_oint_nil(); }
/* The object half of the check below, split out and kept off the inlined path
   for the reason sp_poly_arg_str_obj is: the object case is the rare one.

   The value is rooted across the bridge call. #to_str is user Ruby code and
   allocates, and an object reaching a boxed comparison is often held in
   nothing but the by-value sp_RbVal the caller passed -- a copy of the
   caller's, but the collector is non-moving and marks through whatever slot it
   is handed, so rooting this copy keeps that object alive. Both callers rely
   on this one root: sp_poly_cmp_to_str below, and the poly casecmp arm the
   emitter renders. */
static SP_O0_INLINE SP_NOINLINE sp_RbVal sp_poly_check_str_obj(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  int found;
  return sp_obj_to_str_fn((int)v.cls_id, v.v.p, &found);
}
/* A conversion returning a Ruby value keeps the original String object.
   A comparison or a native argument borrows its bytes at the read. */
static inline sp_RbVal sp_poly_check_str_box(sp_RbVal v) {
  if (sp_rbval_is_string(v) || sp_strface_b_box(v)) return v;
  /* A boxed builtin subclass carries its storage id. Ask the Ruby
     class for to_str only after accepting String values as themselves. */
  v = sp_poly_bsub_obj(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_obj_to_str_fn)
    return sp_poly_check_str_obj(v);
  sp_RbVal r;
  if (sp_root_conv_fn && v.tag != SP_TAG_CLASS && sp_root_conv(v, 1, &r)) return r;
  return sp_box_nil();
}
static inline sp_RbVal sp_kernel_string_to_s_result(sp_RbVal v, sp_RbVal s) {
  SP_GC_ROOT_RBVAL(s);
  if (!sp_strface_b_box(s))
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to String (%s#to_s gives %s)",
                 sp_poly_class_name(v), sp_poly_class_name(v), sp_poly_class_name(s)));
  return s;
}
static inline sp_RbVal sp_kernel_string(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal s = sp_poly_check_str_box(v);
  if (!sp_poly_nil_p(s)) return s;
  return sp_kernel_string_to_s_result(v, sp_poly_to_s_box(v));
}
static SP_INLINE const char *sp_poly_check_str(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  return sp_strface_b_box(sp_poly_check_str_box(v));
}
/* The ANSWER of a #to_str the analysis could pin no further than poly, on its
   way into a String comparison. CRuby's rb_check_string_type checks the answer
   as well as the method: nil is "no conversion", which is the comparison's own
   nil or its ArgumentError and which the NULL here hands back to the caller's
   refusal arm; any other non-String is a TypeError naming both classes. `obj`
   is the operand itself, for that message -- a class name, so it is read
   twice. A String answer that is the NULL string is nil to Ruby, and takes the
   no-conversion path too. */
const char *sp_str_cmp_conv(sp_RbVal r, sp_RbVal obj);

/* What a user #to_str answered where the analysis could pin its answer no
   further than poly, converting an argument: CRuby's rb_convert_type takes
   a String and names anything else, nil included -- "can't convert R to
   String (R#to_str gives Integer)" -- as sp_obj_to_int_answer does for
   #to_int. `cn` is the receiver's class name. */
static SP_O0_INLINE SP_NOINLINE SP_UNUSED const char *sp_obj_to_str_answer(sp_RbVal r, const char *cn) {
  const char *bytes = sp_strface_b_box(r);
  if (bytes) return bytes;
  sp_raise_cls("TypeError",
               sp_sprintf("can't convert %s to String (%s#to_str gives %s)", cn, cn,
                          sp_poly_class_name(r)));
  return sp_str_empty;
}
/* A #to_f's boxed answer in a Float slot, for an object of class cn: a
   Float, or CRuby's TypeError naming the class and what it gave. */
static SP_O0_INLINE SP_NOINLINE SP_UNUSED sp_float sp_obj_to_f_answer(sp_RbVal r, const char *cn) {
  if (r.tag != SP_TAG_FLT)
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Float (%s#to_f gives %s)", cn, cn, sp_poly_class_name(r)));
  return r.v.f;
}
static SP_O0_INLINE SP_UNUSED sp_float sp_obj_to_of_answer(sp_ofloat r, const char *cn) {
  return sp_obj_to_f_answer(sp_box_ofloat(r), cn);
}

/* The strict argument forms: nil / true / false in a typed String or Integer
   slot are CRuby's TypeError (File.join("a", nil), [1].take(nil)), where the
   loose forms above read them as "" / 0. Codegen emits these at the slots
   CRuby itself rejects nil in; a slot CRuby accepts nil in ("x".split(nil),
   StringIO#read(nil)) keeps the loose form. CRuby words the nil-to-Integer
   case differently from every other pairing ("from nil to integer"). */
const char *sp_poly_arg_str_chk_slow(sp_RbVal v);
static SP_INLINE const char *sp_poly_arg_str_chk(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  return sp_poly_arg_str_chk_slow(v);
}
/* the strict form at a slot CRuby takes nil in with a meaning of its own
   (chomp's separator): a boxed nil stays nil (NULL) */
static SP_INLINE const char *sp_poly_arg_str_chk_nil(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return NULL;
  return sp_poly_arg_str_chk(v);
}
/* The subject of String#match / Symbol#match on a boxed receiver: a
   String's bytes, a Symbol's name (Symbol#match matches against it); any
   other value has no match, CRuby's NoMethodError */
static SP_INLINE const char *sp_poly_match_subject(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  if (v.tag == SP_TAG_SYM) return sp_sym_to_s((sp_sym)v.v.i);
  sp_raise_nomethod(sp_nomethod_msg("match", v));
  return NULL;
}
/* The value `$0 = v` stores: a frozen String of its own, as CRuby's $0 is,
   copied from an unfrozen one (a later change to that String shows in the
   copy no more). nil or another class raises TypeError before the store,
   so $0 keeps its value. */
static inline const char *sp_program_name_of(const char *s) {
  if (!s) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  return sp_str_is_frozen_val(s) ? s : sp_str_frozen_copy(s);
}
/* The value `$\ = v` stores: nil, or a String (a frozen copy of an unfrozen
   one, held by sp_ors); another class raises TypeError before the store. */
static inline const char *sp_ors_of(const char *s) {
  return !s || sp_str_is_frozen_val(s) ? s : sp_str_frozen_copy(s);
}
static inline const char *sp_ors_of_poly(sp_RbVal v) {
  if (sp_poly_nil_p(v)) return NULL;
  if (!sp_rbval_is_string(v)) sp_raise_cls("TypeError", "value of $\\ must be String");
  return sp_ors_of(sp_poly_arg_str_chk(v));
}
static inline const char *sp_program_name_of_poly(sp_RbVal v) {
  /* (a Class, Module or Encoding, which the String conversion takes by its
     name) */
  if (v.tag == SP_TAG_CLASS || v.tag == SP_TAG_ENCODING) sp_raise_no_str_conversion(v);
  return sp_program_name_of(sp_poly_arg_str_chk(v));
}
/* `$/ = v` (sp_rs): nil, or a String, kept as a frozen copy of an unfrozen
   one as CRuby's is; another class raises TypeError before the store. */
static inline void sp_rs_store(const char *s) {
  sp_rs = !s || sp_str_is_frozen_val(s) ? s : sp_str_frozen_copy(s);
  sp_rs_set = 1;
}
/* gets(chomp: true) once a program assigned `$/`: the line loses the
   separator it was read by ("\n" also takes a "\r\n"; nil takes nothing) */
static inline const char *sp_gets_chomp_rs(const char *l) {
  if (!l) return l;
  if (sp_rs_set && !sp_rs) return l;
  if (sp_rs_set && !(sp_str_byte_len(sp_rs) == 1 && sp_rs[0] == '\n')) return sp_str_chomp_sep(l, sp_rs);
  size_t n = sp_str_byte_len(l);
  return n && l[n - 1] == '\n' ? sp_str_chomp_sep(l, SPL("\n")) : l;
}
/* `$-i = v`: nil, or the suffix of the backups (a frozen copy) */
static inline void sp_argf_inplace_store(const char *s) {
  sp_argf_inplace = !s || sp_str_is_frozen_val(s) ? s : sp_str_frozen_copy(s);
}
static inline void sp_rs_store_poly(sp_RbVal v) {
  if (sp_poly_nil_p(v)) { sp_rs_store(NULL); return; }
  if (!sp_rbval_is_string(v)) sp_raise_cls("TypeError", "value of $/ must be String");
  sp_rs_store(sp_poly_arg_str_chk(v));
}
/* A native binding retaining a String accepts the same implicit conversion
   as a strict text argument and keeps the object the conversion returns. */
static SP_INLINE sp_String *sp_poly_arg_str_handle(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return (sp_String *)v.v.p;
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) return sp_poly_arg_str_obj(v);
  return sp_String_new_shared(sp_poly_arg_str_chk(v));
}
/* A gathered argument entering a String parameter's handle slot (a run-time
   condition's entry spreads its arguments into the def it chose): a program
   object converts by #to_str, or raises TypeError, where sp_poly_as_strbuf
   would answer "" for it. */
static SP_INLINE sp_String *sp_poly_param_strbuf(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && !sp_rbval_is_string(v)) return sp_poly_arg_str_obj(v);
  /* (a builtin value that is not a String, an Integer or a Symbol, has no
     #to_str but a program's at the roots: sp_poly_arg_str_chk_slow calls that
     one or raises CRuby's TypeError, where sp_poly_as_strbuf would answer "") */
  if (SP_UNLIKELY(!sp_rbval_is_string(v) && !sp_poly_nil_p(v)))
    return sp_String_new(sp_poly_arg_str_chk_slow(v));
  return sp_poly_as_strbuf(v);
}
/* An ENV argument uses the original String or its implicit conversion. */
sp_RbVal sp_env_store_arg(sp_RbVal value);
sp_PolyArray *sp_env_values_at(sp_PolyArray *keys);

/* Convert both operands before borrowing the key's potentially moved bytes.
   The method returns the converted String. Assignment returns its operand. */
sp_RbVal sp_env_aset(sp_RbVal key, sp_RbVal value, int assignment);

/* A String argument that is nil at run time (a String-or-nil, such as
   byteslice answers): TypeError, where a NULL passed on was taken as
   nothing to do. */
static SP_INLINE const char *sp_str_arg_not_nil(const char *s) {
  if (SP_UNLIKELY(!s)) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  return s;
}
void sp_strbuf_append_as_bytes(sp_String *s, sp_int argc, const sp_RbVal *args);
void sp_strbuf_append_byteslice(sp_String *s, const char *src, sp_int start, sp_int len);
/* String#concat and #prepend over a spread operand list (lib/sp_poly_cold.c) */
void sp_strbuf_concat_list(sp_String *s, sp_int argc, const sp_RbVal *args, int prepend);
/* The replacement String#[]= takes: a String, or an object's #to_str. Any
   other value is CRuby's TypeError, raised before the String is touched --
   not spliced in as its to_s. A Class or an Encoding has no #to_str either,
   which the String-slot conversion would read through its to_s. */
/* the refusals that need no allocation, so a caller can raise them before
   it roots anything */
static SP_O0_INLINE void sp_str_aset_refuse(sp_RbVal val) {
  if (sp_rbval_is_string(val)) return;
  if (val.tag == SP_TAG_OBJ && val.cls_id >= 0) return;   /* a program object: its #to_str */
  if (val.tag == SP_TAG_OBJ || val.tag == SP_TAG_CLASS || val.tag == SP_TAG_ENCODING)
    sp_raise_no_str_conversion(val);
  /* nil, true, false and the numbers and Symbols, worded as CRuby words them */
  (void)sp_poly_arg_str_chk_slow(val);
}
static SP_O0_INLINE const char *sp_str_aset_rep(sp_RbVal val) {
  const char *bytes = sp_strface_b_box(val);
  if (bytes) return bytes;
  sp_str_aset_refuse(val);
  return sp_poly_arg_str_chk(val);
}
static SP_O0_INLINE int sp_str_aset_single_byte(sp_String *s) {
  const char *bytes = sp_String_cstr(s);
  return sp_str_is_binary(bytes) || sp_str_ascii_only(bytes);
}
/* Keep the indexing mode chosen before the replacement's to_str.
   The splice validates the offset against the updated length. */
static SP_O0_INLINE const char *sp_str_aset_rep_at(sp_String *s, sp_RbVal val, int *single_byte) {
  const char *bytes = sp_strface_b_box(val);
  if (bytes) return bytes;
  sp_str_aset_refuse(val);
  *single_byte = sp_str_aset_single_byte(s);
  return sp_poly_arg_str_chk(val);
}
sp_RbVal sp_system_arg_box(sp_RbVal v);
/* String#split's separator slot: the one String slot CRuby documents nil in
   (nil = whitespace mode). NULL preserves that answer, where the loose form
   above stringifies nil to "" and turns the call into a character split; a
   non-nil value takes the strict conversion, so an Integer separator still
   raises CRuby's TypeError (#4223). */
static SP_INLINE const char *sp_poly_arg_str_or_null(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return NULL;
  return sp_poly_arg_str_chk(v);
}
/* A boxed operand of Regexp.union (with its flags added to *flags via
   sp_re_union_part) and of Regexp.escape (which also accepts a Symbol by its
   name). Any other operand takes the strict String slot (rb_reg_s_union and
   rb_reg_s_quote call StringValue), so an Integer or nil raises CRuby's
   TypeError where #to_s read it as the text "1" or "". */
static SP_O0_INLINE const char *sp_re_union_operand_f(sp_RbVal v, uint32_t *flags) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_REGEX && v.v.p) return sp_re_union_part(v.v.p, flags);
  return sp_re_union_part_str(sp_poly_arg_str_chk(v), flags);
}
static SP_O0_INLINE const char *sp_re_escape_operand(sp_RbVal v) {
  if (v.tag == SP_TAG_SYM) return sp_re_escape(sp_poly_to_s(v));
  return sp_re_escape(sp_poly_arg_str_chk(v));
}
/* Regexp.union's lone operand, boxed: a Regexp is the answer itself, its
   source and flags as they are, and anything else is quoted as
   Regexp.escape takes it (rb_reg_s_union hands a lone operand to
   rb_reg_s_quote, so a Symbol is its name). */
/* The last match's group k names, with k boxed: a String or a Symbol names a
   group of the pattern (Regexp.last_match(name), $~[name]), anything else is
   the index an Integer conversion gives, 0 for the whole match */
int sp_re_no_last_match(void);
static inline const char *sp_re_last_group_v(sp_RbVal k) {
  /* (nil before k is read as a name or converted: CRuby's last_match answers
     nil for any k when $~ is nil, and raises on the conversion only after a match) */
  if (sp_re_no_last_match()) return NULL;
  if (sp_rbval_is_string(k)) return sp_re_named_capture(sp_re_last_pat, sp_rbval_string_bytes(k) ? sp_rbval_string_bytes(k) : sp_str_empty);
  if (k.tag == SP_TAG_SYM) return sp_re_named_capture(sp_re_last_pat, sp_sym_to_s((sp_sym)k.v.i));
  sp_int i = sp_re_group_nth(sp_poly_arg_int_chk(k));
  return i == 0 ? sp_re_match_str : sp_re_capture(i);
}
static SP_O0_INLINE mrb_regexp_pattern *sp_re_union_one(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_REGEX && v.v.p) return (mrb_regexp_pattern *)v.v.p;
  const char *s = sp_re_escape_operand(v);
  return re_compile(s, (int64_t)sp_str_byte_len(s), 0);
}
/* Regexp.union(v) with its one argument boxed: an Array is the union of its
   elements, each a checked operand as above; any other value is the lone
   operand. */
mrb_regexp_pattern *sp_re_union_boxed(sp_RbVal v);
/* A boxed value entering a PATH slot (File, Dir and IO's path arguments).
   CRuby's rb_get_path asks #to_path before #to_str, which is how a Pathname,
   or any user class that names a file, is accepted wherever a String path is.
   Everything else is the strict String slot's protocol, unchanged. */
static SP_O0_INLINE SP_NOINLINE const char *sp_poly_arg_path_slow(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_obj_to_path_fn) {
    SP_GC_ROOT_RBVAL(v);   /* across the user #to_path, as sp_poly_check_str_obj roots it */
    const char *r = sp_obj_to_path_fn((int)v.cls_id, v.v.p);
    if (r) return r;
  }
  sp_RbVal pr;
  if (sp_root_conv_fn && !(v.tag == SP_TAG_OBJ && v.cls_id >= 0) && v.tag != SP_TAG_CLASS && sp_root_conv(v, 2, &pr))
    return sp_poly_arg_str_chk(pr);
  return sp_poly_arg_str_chk_slow(v);
}
static SP_INLINE const char *sp_poly_arg_path(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  return sp_poly_arg_path_slow(v);
}
/* IO#reopen(other) with a boxed or user-object argument. CRuby asks anything
   but a String for #to_io first (rb_io_check_io) and reopens onto that IO's
   descriptor; only an argument with no IO in it is a path, through #to_path
   or #to_str. (With a mode the argument is a path only: not this form.) */
static SP_O0_INLINE SP_NOINLINE sp_File *sp_File_reopen_poly(sp_File *f, sp_RbVal v) {
  SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p) return sp_File_reopen_io(f, (sp_File *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_user_to_io_hook) {
    sp_File *o = sp_user_to_io_hook(v);
    if (o) return sp_File_reopen_io(f, o);
  }
  return sp_File_reopen(f, sp_poly_arg_path(v), NULL);
}
/* Complex#to_int: the real part, when the imaginary part is an exact zero
   (an Integer 0; a Float 0.0 is not exact), truncated as Float#to_i does;
   RangeError otherwise, naming the value as CRuby does. */
static SP_O0_INLINE SP_NOINLINE sp_int sp_complex_to_int(sp_Complex c) {
  if (sp_complex_im_f(c) != 0.0 || sp_complex_im_is_f(c))
    sp_raise_cls("RangeError", sp_sprintf("can't convert %s into Integer", sp_complex_to_s(c)));
  /* an exact real part exactly: an Integer itself, a Rational truncated */
  if (sp_complex_re_is_i(c)) return c.re.i;
  if (sp_complex_re_is_r(c)) return c.re.i / c.re_den;
  if (!isfinite(sp_complex_re_f(c)))
    sp_raise_cls("FloatDomainError", isnan(sp_complex_re_f(c)) ? "NaN" : sp_complex_re_f(c) > 0 ? "Infinity" : "-Infinity");
  return sp_float_fit_i(trunc(sp_complex_re_f(c)));
}
sp_int sp_poly_arg_int_chk_slow(sp_RbVal v);
/* The arguments of a bound-Method THUNK (#4542): a Method called out of a
   poly slot carries boxed arguments and no static types, so its thunk
   converts each to the target parameter's C type here -- of that kind, or
   CRuby's TypeError. A Float parameter takes an Integer (the arithmetic
   would have); nothing else converts. */
static SP_O0_INLINE SP_NOINLINE SP_NORETURN void sp_bm_arg_mismatch(sp_RbVal v, const char *want) {
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected %s)", sp_poly_class_name(v), want));
}
/* An element destructured from a boxed value (`@a, @b = boxed`) into an
   instance variable whose slot another write typed: the slot takes it when
   it is of that kind (or nil, which the slot carries beside the value), and
   anything else is a TypeError rather than the other kind's bits read as
   this one's. CRuby has no slot types and stores any value; this is where
   Spinel refuses. */
static SP_O0_INLINE SP_NOINLINE SP_NORETURN void sp_slot_store_mismatch(sp_RbVal v, const char *ivar, const char *want) {
  sp_raise_cls("TypeError", sp_sprintf("cannot store %s into %s, which Spinel typed %s",
                                       sp_poly_class_name(v), ivar, want));
}
static SP_INLINE sp_oint sp_slot_oint_ck(sp_RbVal v, const char *ivar) {
  if (v.tag == SP_TAG_INT) return sp_oint_of(v.v.i);
  if (v.tag == SP_TAG_NIL) return sp_oint_nil();
  sp_slot_store_mismatch(v, ivar, "Integer");
  return sp_oint_nil();
}
static SP_INLINE sp_ofloat sp_slot_ofloat_ck(sp_RbVal v, const char *ivar) {
  if (v.tag == SP_TAG_FLT) return sp_ofloat_of(v.v.f);
  if (v.tag == SP_TAG_NIL) return sp_ofloat_nil();
  sp_slot_store_mismatch(v, ivar, "Float");
  return sp_ofloat_nil();
}
static SP_INLINE const char *sp_slot_str_ck(sp_RbVal v, const char *ivar) {
  if (sp_rbval_is_string(v)) return sp_poly_unbox_s(v);
  if (v.tag == SP_TAG_NIL) return NULL;
  sp_slot_store_mismatch(v, ivar, "String");
  return NULL;
}
/* ...and into a slot holding a String's handle (the one representation's):
   the handle a box carries, or a new one over the bytes. It may allocate,
   so it is not among the slot checks that cannot. */
static SP_INLINE sp_String *sp_slot_strbuf_ck(sp_RbVal v, const char *ivar) {
  if (sp_rbval_is_string(v)) return sp_poly_as_strbuf(v);
  if (v.tag == SP_TAG_NIL) return NULL;
  sp_slot_store_mismatch(v, ivar, "String");
  return NULL;
}
static SP_INLINE sp_bool sp_slot_bool_ck(sp_RbVal v, const char *ivar) {
  if (v.tag == SP_TAG_BOOL) return v.v.b;
  sp_slot_store_mismatch(v, ivar, "true or false");
  return FALSE;
}
static SP_INLINE sp_int sp_slot_sym_ck(sp_RbVal v, const char *ivar) {
  if (v.tag == SP_TAG_SYM) return v.v.i;
  sp_slot_store_mismatch(v, ivar, "Symbol");
  return 0;
}
static SP_INLINE sp_int sp_bm_arg_int(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  sp_bm_arg_mismatch(v, "Integer");
}
static SP_INLINE double sp_bm_arg_float(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return v.v.f;
  if (v.tag == SP_TAG_INT) return (double)v.v.i;
  sp_bm_arg_mismatch(v, "Float");
}
/* the same for a parameter a call may pass nil: it binds the slot's own nil */
static SP_INLINE sp_oint sp_bm_arg_int_or_nil(sp_RbVal v) {
  return v.tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(sp_bm_arg_int(v));
}
static SP_INLINE sp_ofloat sp_bm_arg_float_or_nil(sp_RbVal v) {
  return v.tag == SP_TAG_NIL ? sp_ofloat_nil() : sp_ofloat_of(sp_bm_arg_float(v));
}
static SP_INLINE const char *sp_bm_arg_str(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  if (v.tag == SP_TAG_NIL) return NULL;
  sp_bm_arg_mismatch(v, "String");
}
static SP_INLINE sp_sym sp_bm_arg_sym(sp_RbVal v) {
  if (v.tag == SP_TAG_SYM) return (sp_sym)v.v.i;
  sp_bm_arg_mismatch(v, "Symbol");
}
static SP_INLINE sp_Bigint *sp_bm_arg_bigint(sp_RbVal v) {
  if (v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_INT) return sp_poly_as_bigint(v);
  if (v.tag == SP_TAG_NIL) return NULL;
  sp_bm_arg_mismatch(v, "Integer");
}
static SP_INLINE void *sp_bm_arg_ptr(void *p, sp_RbVal v, const char *want) {
  if (p || v.tag == SP_TAG_NIL) return p;
  sp_bm_arg_mismatch(v, want);
}
static SP_INLINE sp_Proc *sp_bm_arg_proc(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_PROC) return (sp_Proc *)v.v.p;
  if (v.tag == SP_TAG_NIL) return NULL;
  sp_bm_arg_mismatch(v, "Proc");
}
static SP_INLINE sp_int sp_poly_arg_int_chk(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  return sp_poly_arg_int_chk_slow(v);
}
/* The same, for a slot whose nil CRuby words by another conversion
   (sp_raise_nil_to_int's `of_wording`): rb_convert_type's, or an IO
   offset's NUM2OFFT. */
static SP_INLINE sp_int sp_poly_arg_int_chk_w(sp_RbVal v, int wording) {
  if (v.tag == SP_TAG_NIL) sp_raise_nil_to_int(wording);
  return sp_poly_arg_int_chk(v);
}
/* The offset's coercion can grow the String. Keep its box through that
   call and take the byte view immediately before writing. */
sp_int sp_File_pwrite_poly(sp_File *f, sp_RbVal v, sp_RbVal offset);
/* The domain or socket type Socket.new, Socket.pair and UDPSocket.new take:
   a String or Symbol names the constant (sp_sock_named_const), and anything
   else converts as an Integer argument does, as CRuby's rsock_family_arg and
   rsock_socktype_arg read it. */
static sp_int sp_sock_family_arg(sp_RbVal v, int is_family) SP_UNUSED;
static SP_O0_INLINE sp_int sp_sock_family_arg(sp_RbVal v, int is_family) {
  if (sp_rbval_is_string(v)) return sp_sock_named_const(sp_rbval_string_bytes(v), is_family);
  if (v.tag == SP_TAG_SYM) return sp_sock_named_const(sp_sym_to_s((sp_sym)v.v.i), is_family);
  return sp_poly_arg_int_chk(v);
}
/* The digit count of Rational#round / #floor / #ceil / #truncate: CRuby takes
   an Integer only and raises TypeError "not an integer" for anything else (nil,
   true, a Float, a Rational, a String, an object answering to_int), where the
   Integer conversion read some of them as a count. A Bignum is the RangeError
   the conversion raises. */
static inline sp_int sp_rational_digits(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  if (v.tag != SP_TAG_BIGINT) sp_raise_cls("TypeError", "not an integer");
  return sp_poly_arg_int_chk(v);
}
/* Integer#div / #modulo with a divisor known only at run time, in a call
   typed Integer. A Float divisor floors the real quotient for div; for
   modulo its answer is a Float, which the Integer slot cannot hold, so that
   raises instead of answering the modulo of a truncated divisor. Any other
   kind converts as an Integer argument does. */
static inline sp_int sp_int_div_boxed(sp_int a, sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) {
    if (v.v.f == 0.0) sp_raise_cls("ZeroDivisionError", "divided by 0");
    if (isnan(v.v.f)) sp_raise_cls("FloatDomainError", "NaN");
    return sp_float_fit_i(floor((double)a / v.v.f));
  }
  return sp_idiv(a, sp_poly_arg_int_chk(v));
}
static inline sp_int sp_int_modulo_boxed(sp_int a, sp_RbVal v) {
  if (v.tag == SP_TAG_FLT)
    sp_raise_cls("NotImplementedError", "Integer#modulo of a Float answers a Float, which this Integer-typed call cannot hold");
  return sp_imod(a, sp_poly_arg_int_chk(v));
}
/* File.open's permission slot: nil is CRuby's default (nil to the open
   entries, which read it as 0666), anything else converts as an Integer
   argument does. */
static SP_INLINE sp_oint sp_poly_arg_perm(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return sp_oint_nil();
  return sp_oint_of(sp_poly_arg_int_chk(v));
}
/* IO#each_line's separator and limit read out of an argument list a splat
   supplied, as CRuby's extract_getline_args reads them: a lone argument is
   the separator when it is nil or a String, the limit otherwise; a pair is
   the separator and the limit, either of them nil. A nil separator is NULL
   (read to the end) and no limit is 0, as sp_File_gets_sep takes them. A
   limit of 0 is ArgumentError naming `who` (each_line, readlines); with no
   `who` it answers 1, gets's "" without reading. */
sp_bool sp_io_line_args(sp_PolyArray *a, const char **sep, sp_int *lim, const char *who);

/* gets / readline's form of sp_io_line_args: the limit as an sp_oint,
   nil for none, so an explicit 0 (CRuby's "" without reading) stays apart */
static SP_O0_INLINE SP_UNUSED sp_oint sp_io_gets_args(sp_PolyArray *a, const char **sep) {
  sp_int lim = 0;
  if (sp_io_line_args(a, sep, &lim, NULL)) return sp_oint_of(0);
  return lim > 0 ? sp_oint_of(lim) : sp_oint_nil();
}

/* A boxed value where a Float is wanted, by Kernel#Float's rules: a real
   number converts (a Bignum or a Rational to its nearest double), a Time by
   its #to_f, a Complex whose imaginary part is an exact zero by its real
   part; any other value is sp_poly_Float's -- a String parses strictly, a
   user object converts through its #to_f, and nil, true, false, a Symbol or
   a container raise TypeError. This answered 0.0 for every kind it did not
   name, a Symbol's id, a boolean's 0 or 1 and a String's leading digits, all
   silently: Complex([Complex(1, 2)][0], 1) built (0+1i). An explicit #to_f
   follows each class's own method instead (sp_poly_to_f_meth). */
sp_float sp_poly_Float(sp_RbVal v);
/* Implicit Float conversion rejects Strings and booleans. Callers
   handle nil first (an open step limit, or an invalid FFI argument). */
static SP_O0_INLINE SP_UNUSED sp_float sp_implicit_float(sp_RbVal v) {
  if (SP_UNLIKELY(sp_rbval_is_string(v))) sp_raise_cls("TypeError", "no implicit conversion to float from string");
  if (SP_UNLIKELY(v.tag == SP_TAG_BOOL))
    sp_raise_cls("TypeError", v.v.b ? "no implicit conversion to float from true" : "no implicit conversion to float from false");
  return sp_poly_Float(v);
}
static SP_O0_INLINE sp_float sp_poly_to_f(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return v.v.f;
  if (v.tag == SP_TAG_INT) return (sp_float)v.v.i;
  if (v.tag == SP_TAG_BIGINT) return sp_bigint_to_double((sp_Bigint *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RATIONAL) return sp_rational_to_f(*(sp_Rational *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_BIG_RATIONAL) return sp_brat_to_f((sp_BigRational *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p) return sp_timev_to_f(*(sp_Time *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) {
    sp_Complex z = *(sp_Complex *)v.v.p;
    if (sp_complex_im_f(z) == 0 && !sp_complex_im_is_f(z)) return sp_complex_re_f(z);
    sp_raise_cls("RangeError", sp_sprintf("can't convert %s into Float", sp_complex_to_s(z)));
  }
  return sp_poly_Float(v);
}
/* An EXPLICIT `.to_f` on a boxed receiver: the method, by each class's own
   #to_f. nil answers 0.0 and a String its leading number (String#to_f); a
   real number, a Time and a Complex convert as sp_poly_to_f does; anything
   else has no #to_f and is NoMethodError (a user class that defines one has
   its own arm in the poly dispatch). */
sp_float sp_poly_to_f_meth(sp_RbVal v);
/* Float-range membership of a boxed value (`when 1.0..3.0`, Range#===): a
   real number is a member by its value, a Complex too when its imaginary
   part is zero (Complex#<=> compares one, 0.0 included); anything else,
   nil and a String among them, is not one (CRuby compares, and answers
   false). */
sp_bool sp_frange_cover_poly(sp_FloatRange r, sp_RbVal v);
/* Range#cover? of a Float Range: a boxed Range argument is covered by its
   ends (r_cover_range_p), any other value as sp_frange_cover_poly says.
   Only cover? reads a Range so: ===, include? and member? compare it as a
   value. */
sp_bool sp_frange_cover_rng(sp_FloatRange a, sp_Range b);
SP_UNUSED sp_bool sp_frange_cover_frange(sp_FloatRange a, sp_FloatRange b);
static SP_O0_INLINE SP_UNUSED sp_bool sp_frange_cover_val(sp_FloatRange r, sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_RANGE) return sp_frange_cover_rng(r, *(sp_Range *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_FLOAT_RANGE) return sp_frange_cover_frange(r, *(sp_FloatRange *)v.v.p);
  return sp_frange_cover_poly(r, v);
}
/* The same conversions into a nullable slot: a boxed nil is the slot's nil,
   where the plain conversions answer 0 / 0.0 for it -- an ordinary value the
   caller cannot tell from a real zero. A method whose declared return is
   `Integer?` / `Float?` narrows a boxed body through these (#3458). */
/* A boxed value into an Integer / Float slot that holds its nil. A Bignum
   has no spelling in either: past the word it raises (CRuby's NUM2LONG
   RangeError), where the lenient conversion kept its low word and a Bignum
   2**63 stored into an Integer array read back as -2**63, silently. One that
   fits (a promote-mode Bignum that came back into range) is its value. */
static SP_O0_INLINE SP_NOINLINE SP_COLD sp_int sp_unbox_big_i(sp_RbVal v) {
  sp_Bigint *b = (sp_Bigint *)v.v.p;
  if (b && sp_bigint_fits_int(b)) return (sp_int)sp_bigint_to_int(b);
  sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
}
static SP_O0_INLINE sp_oint sp_unbox_oint(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return sp_oint_nil();
  if (v.tag == SP_TAG_INT) return sp_oint_of(v.v.i);
  if (SP_UNLIKELY(v.tag == SP_TAG_BIGINT)) return sp_oint_of(sp_unbox_big_i(v));
  return sp_oint_of(sp_poly_to_i(v));
}
static SP_O0_INLINE sp_ofloat sp_unbox_ofloat(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return sp_ofloat_nil();
  if (v.tag == SP_TAG_FLT) return sp_ofloat_of(v.v.f);
  if (SP_UNLIKELY(v.tag == SP_TAG_BIGINT)) return sp_ofloat_of((sp_float)sp_unbox_big_i(v));
  return sp_ofloat_of(sp_poly_to_f(v));
}
/* An FFI argument or callback return that C takes as an integer or a
   double: nil is no number there, and the ffi gem's NUM2INT / NUM2DBL raise
   TypeError for it. NUM2DBL also refuses a String, which
   sp_poly_Float would parse, and a boolean, each with its own message; any
   other value converts by its #to_f, as sp_poly_Float does. A user class's
   own #to_f is reached only where the program has Kernel#Float's
   conversion bridge. */
static SP_O0_INLINE SP_NOINLINE SP_COLD void sp_ffi_nil_int_raise(void) { sp_raise_cls("TypeError", "no implicit conversion from nil to integer"); }
static SP_O0_INLINE SP_NOINLINE SP_COLD void sp_ffi_nil_dbl_raise(void) { sp_raise_cls("TypeError", "no implicit conversion to float from nil"); }
/* A boxed value read as an Integer ARGUMENT (an index, a count, a length, a
   status) or an Integer RECEIVER (`~x`, `x.even?`): nil is neither, and CRuby
   raises -- the conversion TypeError for the argument, NoMethodError for the
   receiver. Anything else converts as sp_poly_to_i does. */
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_arg_i(sp_RbVal v) { if (SP_UNLIKELY(v.tag == SP_TAG_NIL)) sp_raise_nil_to_int(0); return sp_poly_to_i(v); }
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_arg_i_msg(sp_RbVal v, const char *msg) { if (SP_UNLIKELY(v.tag == SP_TAG_NIL)) sp_raise_cls("TypeError", msg); return sp_poly_to_i(v); }
static SP_O0_INLINE SP_UNUSED int sp_poly_exit_status(sp_RbVal v) { return v.tag == SP_TAG_BOOL ? !v.v.b : (int)sp_poly_arg_int_chk(v); }
/* The right operand of an Integer or Float op-assign read out of a box:
   `x += nil` is the coercion TypeError ("nil can't be coerced into
   Integer"), and a shift count the conversion one, as CRuby raises. */
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_opnd_i(sp_RbVal v) { if (SP_UNLIKELY(v.tag == SP_TAG_NIL)) sp_raise_nil_opnd("Integer"); if (SP_UNLIKELY(v.tag == SP_TAG_BIGINT)) return sp_unbox_big_i(v); return sp_poly_to_i(v); }
static SP_O0_INLINE SP_UNUSED sp_float sp_poly_opnd_f(sp_RbVal v) { if (SP_UNLIKELY(v.tag == SP_TAG_NIL)) sp_raise_nil_float_op(0, ""); if (SP_UNLIKELY(v.tag == SP_TAG_BIGINT)) return (sp_float)sp_unbox_big_i(v); return sp_poly_to_f(v); }
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_arg_i_of(sp_RbVal v) { if (SP_UNLIKELY(v.tag == SP_TAG_NIL)) sp_raise_nil_to_int(1); return sp_poly_to_i(v); }
/* A sort / min / max block's boxed answer: a nil one says the two elements
   do not compare, which CRuby reports as "comparison of A with b failed". */
SP_UNUSED sp_int sp_poly_cmp_ans(sp_RbVal r, sp_RbVal a, sp_RbVal b);
/* A method nil does not have, called on a boxed receiver that is nil:
   NoMethodError, answered as a value so it sits in an expression arm. */
/* Symbol#id2name on a boxed receiver: the Symbol's name as a String, as
   to_s answers it; a value of any other kind has no id2name. */
static SP_O0_INLINE sp_String *sp_poly_sym_id2name(sp_RbVal v) {
  if (v.tag != SP_TAG_SYM) sp_raise_nomethod(sp_nomethod_msg("id2name", v));
  return sp_sym_to_s_new((sp_sym)v.v.i);
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_nil_no_method(const char *m, sp_RbVal v) { sp_raise_nomethod(sp_nomethod_msg(m, v)); return sp_box_nil(); }
/* The bounds of `for i in lo..hi` read out of a box or an Integer slot that
   may hold nil: a nil end is an endless range (the loop runs until a break),
   and a nil beginning cannot be iterated (TypeError, as CRuby). */
/* A Range literal's endpoint read out of a box: nil is the absent bound
   (beginless or endless), as the literal `nil..5` / `1..nil` takes it. */
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_range_bound(sp_RbVal v, sp_int none) { return v.tag == SP_TAG_NIL ? none : sp_poly_to_i(v); }
/* Enumerating a beginless Range: CRuby's TypeError. */
static SP_O0_INLINE SP_NOINLINE SP_COLD SP_UNUSED void sp_range_nil_begin_raise(void) { sp_raise_cls("TypeError", "can't iterate from NilClass"); }
/* The sum of an Integer Range's elements plus an Integer seed, by the
   closed form instead of a walk: n elements from first by step s add to
   n * (first + last) / 2. The Array a walk builds holds at most 2**30
   elements, so `(1..2**31).sum` answered the sum of the first 2**30 of them.
   It is computed in an integer twice the word's width (SP_RSUM_W), where it
   is exact for every Range: n is at most 2**w and first + last below 2**w in
   size, and one of them is halved first (n when it is even; else first +
   last, which is then even, as the n - 1 steps between them are an even
   count). The seed is added in the same width, so a sum the seed brings
   back into the word is no overflow. Only the total that leaves the word
   follows the overflow mode: a Bignum under promote, RangeError under
   raise, wrapped under wrap. */
#if SP_HAVE_INT128 && INTPTR_MAX > INT32_MAX
#  define SP_RSUM_W sp_int128
#elif INTPTR_MAX == INT32_MAX
#  define SP_RSUM_W int64_t
#endif
#ifdef SP_RSUM_W
static SP_O0_INLINE SP_UNUSED SP_RSUM_W sp_range_sum_w(sp_Range r, sp_int seed) {
  if (r.nobeg) sp_range_nil_begin_raise();
  if (r.noend) sp_raise_cls("RangeError", "cannot convert endless range to an array");
  sp_int s = sp_range_step(r);
  if (sp_range_none(r, s)) return (SP_RSUM_W)seed;
  /* the count less one, exact in unsigned (sp_range_count caps the count) */
  uintptr_t q = sp_range_span(r, s) / sp_range_ustep(s);
  SP_RSUM_W n = (SP_RSUM_W)q + 1;
  SP_RSUM_W ends = (SP_RSUM_W)r.first + (SP_RSUM_W)sp_range_last_elem(r);
  SP_RSUM_W total = (n & 1) ? n * (ends / 2) : (n / 2) * ends;
  return total + (SP_RSUM_W)seed;
}
/* does a wide sum fit the word? */
static SP_O0_INLINE SP_UNUSED sp_bool sp_range_sum_fits(SP_RSUM_W v) {
  return v >= (SP_RSUM_W)INTPTR_MIN && v <= (SP_RSUM_W)INTPTR_MAX;
}
#endif
sp_RbVal sp_range_sum_box_m(sp_Range r, sp_int seed, int ov, sp_RbVal (*add)(sp_RbVal, sp_RbVal), sp_RbVal (*mul)(sp_RbVal, sp_RbVal));
static inline SP_UNUSED sp_RbVal sp_range_sum_box(sp_Range r, sp_int seed) { return sp_range_sum_box_m(r, seed, SP_OV_MODE, sp_poly_add, sp_poly_mul); }
/* the same sum as a Float, for a Float (or any non-Integer) seed: CRuby
   adds the exact total to the seed's Float, so the total never passes
   through the word, where it raised under raise and wrapped under wrap */
sp_float sp_range_sum_f(sp_Range r);

/* the same sum in the word, for the typed sum */
static SP_O0_INLINE SP_UNUSED sp_int sp_range_sum_i(sp_Range r, sp_int seed) {
#ifdef SP_RSUM_W
  SP_RSUM_W v = sp_range_sum_w(r, seed);
  if (sp_range_sum_fits(v)) return (sp_int)v;
#  ifdef SP_INT_OVERFLOW_MODE_WRAP
  return (sp_int)(uintptr_t)v;
#  else
  sp_raise_cls("RangeError", "integer overflow in +");
  return 0;
#  endif
#else
  sp_RbVal v = sp_range_sum_box(r, seed);
  return v.v.i;
#endif
}
/* A Float Range bound read out of a box: nil leaves that side open (the
   -/+HUGE_VAL sentinel), anything else converts as a Float bound does; the
   bits record an open side (nil_bit) or an Integer one (int_bit) for
   #inspect, as the literal's compile-time bits do. */
/* A Float Range whose bound was OMITTED (written absent or nil, or nil at
   run time -- not an explicit infinity) answers as CRuby's open range does:
   #begin / #end are nil (the Float nil), #first / #min of a beginless one and
   #last / #max of an endless one raise RangeError, and enumerating raises
   from NilClass for a missing begin (from Float otherwise; an endless one's
   to_a says it cannot convert). */
/* A bound that turned out an Integer only at run time (a boxed end) has no
   Float reading CRuby would give: #end answers the Integer there, which the
   Float-typed reader cannot. Say so rather than answer 3.0 for 3. Only the
   run-time bits mark it; a literal Integer bound is typed by inference. */
#define SP_FRANGE_RT_INT_BEGIN 16
#define SP_FRANGE_RT_INT_END   32
static SP_O0_INLINE SP_NOINLINE SP_COLD SP_UNUSED void sp_frange_int_bound_raise(const char *m) {
  sp_raise_cls("NotImplementedError", sp_sprintf("Range#%s: this Float range's bound is an Integer known only at run time, which spinel reads as a Float", m));
}
static SP_O0_INLINE SP_UNUSED sp_ofloat sp_frange_begin_v(sp_FloatRange r) { if (r.omitted & SP_FRANGE_NO_BEGIN) return sp_ofloat_nil(); if (r.omitted & SP_FRANGE_RT_INT_BEGIN) sp_frange_int_bound_raise("begin"); return sp_ofloat_of(r.first); }
static SP_O0_INLINE SP_UNUSED sp_ofloat sp_frange_end_v(sp_FloatRange r) { if (r.omitted & SP_FRANGE_NO_END) return sp_ofloat_nil(); if (r.omitted & SP_FRANGE_RT_INT_END) sp_frange_int_bound_raise("end"); return sp_ofloat_of(r.last); }
static SP_O0_INLINE SP_UNUSED sp_float sp_frange_first_v(sp_FloatRange r) { if (r.omitted & SP_FRANGE_NO_BEGIN) sp_raise_cls("RangeError", "cannot get the first element of beginless range"); if (r.omitted & SP_FRANGE_RT_INT_BEGIN) sp_frange_int_bound_raise("first"); return r.first; }
/* #min / #max of an empty range (the begin past the end, or at it with the
   end excluded) are nil, as CRuby's range_min / range_max answer before
   looking further; an open side is never empty */
static SP_O0_INLINE SP_UNUSED sp_ofloat sp_frange_min_v(sp_FloatRange r) {
  if (r.omitted & SP_FRANGE_NO_BEGIN) sp_raise_cls("RangeError", "cannot get the minimum of beginless range");
  if (r.omitted & SP_FRANGE_RT_INT_BEGIN) sp_frange_int_bound_raise("min");
  if (!(r.omitted & SP_FRANGE_NO_END) && (r.first > r.last || (r.first == r.last && r.excl))) return sp_ofloat_nil();
  return sp_ofloat_of(r.first);
}
static SP_O0_INLINE SP_UNUSED sp_float sp_frange_last_v(sp_FloatRange r) { if (r.omitted & SP_FRANGE_NO_END) sp_raise_cls("RangeError", "cannot get the last element of endless range"); if (r.omitted & SP_FRANGE_RT_INT_END) sp_frange_int_bound_raise("last"); return r.last; }
static SP_O0_INLINE SP_UNUSED sp_ofloat sp_frange_max_v(sp_FloatRange r) {
  if (r.omitted & SP_FRANGE_NO_END) sp_raise_cls("RangeError", "cannot get the maximum of endless range");
  if (r.omitted & SP_FRANGE_RT_INT_END) sp_frange_int_bound_raise("max");
  if (!(r.omitted & SP_FRANGE_NO_BEGIN) && r.first > r.last) return sp_ofloat_nil();
  /* an exclusive end CRuby checks next: a Float one has no greatest member */
  if (r.excl && !(r.omitted & SP_FRANGE_INT_END)) sp_raise_cls("TypeError", "cannot exclude non Integer end value");
  if (r.excl && !(r.omitted & SP_FRANGE_NO_BEGIN) && r.first == r.last) return sp_ofloat_nil();
  return sp_ofloat_of(sp_frange_max(r));
}
static SP_NOINLINE SP_COLD SP_UNUSED void sp_frange_iter_raise(sp_FloatRange r, int to_a);
/* #count with no block: an open Float range counts Infinity in CRuby; a
   bounded one cannot enumerate */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_frange_count_v(sp_FloatRange r) {
  if (r.omitted & (SP_FRANGE_NO_BEGIN | SP_FRANGE_NO_END)) return sp_box_float(HUGE_VAL);
  sp_frange_iter_raise(r, 0);
  return sp_box_nil();
}
static SP_O0_INLINE SP_NOINLINE SP_COLD SP_UNUSED void sp_frange_iter_raise(sp_FloatRange r, int to_a) {
  if (r.omitted & SP_FRANGE_NO_BEGIN) sp_raise_cls("TypeError", "can't iterate from NilClass");
  if (to_a && (r.omitted & SP_FRANGE_NO_END)) sp_raise_cls("RangeError", "cannot convert endless range to an array");
  sp_raise_cls("TypeError", "can't iterate from Float");
}
/* Range#first(n) and Enumerable#take(n) convert and check the count before
   they iterate, so a bad count is the error a Float Range raises */
SP_COLD void sp_frange_count_raise(sp_FloatRange r, sp_RbVal n, int take);
/* take(n) on a Float Range: [] for 0, which takes nothing, else the raise */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_frange_take_v(sp_FloatRange r, sp_RbVal n) {
  sp_int k = sp_poly_arg_int_chk(n);
  if (k < 0) sp_raise_cls("ArgumentError", "attempt to take negative size");
  if (k == 0) return sp_box_poly_array(sp_PolyArray_new());
  sp_frange_iter_raise(r, 0);
  return sp_box_nil();
}
/* #max(n) / #min(n): the n greatest or least members, which an open side
   has none of (RangeError) and a Float range cannot enumerate (TypeError) */
static SP_O0_INLINE SP_NOINLINE SP_COLD SP_UNUSED void sp_frange_maxn_raise(sp_FloatRange r, sp_int n) {
  if (r.omitted & SP_FRANGE_NO_END) sp_raise_cls("RangeError", "cannot get the maximum of endless range");
  if (n < 0) sp_raise_cls("ArgumentError", "negative array size (or size too big)");
  sp_frange_iter_raise(r, 0);
}
static SP_O0_INLINE SP_NOINLINE SP_COLD SP_UNUSED void sp_frange_minn_raise(sp_FloatRange r, sp_int n) {
  if (r.omitted & SP_FRANGE_NO_BEGIN) sp_raise_cls("RangeError", "cannot get the minimum of beginless range");
  if (n < 0) sp_raise_cls("ArgumentError", "negative array size (or size too big)");
  sp_frange_iter_raise(r, 0);
}
/* A boxed end of a Range whose other end is a number: a String, a Symbol
   or true/false cannot be compared with it, which CRuby's Range.new says
   with an ArgumentError. Converted as a number, "a" was 0 and "5" was 5.
   A program object (Object.new, an instance of a class of the program) read
   as 0 too: one that does not compare with a number is CRuby's ArgumentError
   as well, and one whose own <=> takes the number would build a Range in
   CRuby, which this Integer representation has nowhere to hold. Say so. */
static sp_int sp_poly_cmp(sp_RbVal a, sp_RbVal b, sp_bool *comparable);
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_range_num_end(sp_RbVal v) {
  if (SP_UNLIKELY(sp_rbval_is_string(v) || v.tag == SP_TAG_SYM || v.tag == SP_TAG_BOOL))
    sp_raise_cls("ArgumentError", "bad value for range");
  if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.v.p && (v.cls_id >= 0 || v.cls_id == SP_BUILTIN_OBJECT))) {
    sp_bool ok = TRUE;
    sp_poly_cmp(v, sp_box_int(0), &ok);
    if (!ok) sp_raise_cls("ArgumentError", "bad value for range");
    sp_raise_cls("NotImplementedError", "a Range with a program object bound decided at run time is not supported by spinel");
  }
  /* a builtin that is no number -- an Array, a Hash, a Time -- beside the
     Integer end: CRuby's "bad value for range", where sp_poly_to_i read it
     as 0 (Range.new([1], 5) built 0..5). One whose reopened <=> does answer
     against an Integer has nowhere to live here, as a program object. */
  if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.v.p && !sp_poly_tower_p(v))) {
    sp_bool ok = TRUE;
    sp_poly_cmp(v, sp_box_int(0), &ok);
    if (!ok) sp_raise_cls("ArgumentError", "bad value for range");
    sp_raise_cls("NotImplementedError", "a Range with a builtin object bound decided at run time is not supported by spinel");
  }
  return v;
}
/* A boxed Rational or Complex bound of an Integer-represented Range: the
   representation holds it truncated to its integer part, so `(x..2) ===
   1r/4` with x = 1r/2 answered true. Say so. A Float Range converts its
   bounds with to_f and is not asked. `rat_ok` lets a Rational end through
   where the Range is only walked from an Integer begin (codegen's
   range_rat_walk): `(1..5r/2).to_a` walks 1, 2 with the end truncated. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_range_int_bound(sp_RbVal v, int rat_ok) {
  if (SP_UNLIKELY(((sp_poly_is_rational(v) || sp_poly_is_brat(v)) && !rat_ok) ||
                  (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX)))
    sp_raise_cls("NotImplementedError", "a Range with a Rational or Complex bound is not supported by spinel");
  return v;
}
/* An Integer Range's end when it was written as a Float (1..2.5), read where
   the slot is an Integer (a Range the inference could not see built): say
   so, rather than answer the truncated walk bound. A slot that can hold the
   Float reads fend (sp_range_max_box, the boxed readers, the literal arms). */
static SP_O0_INLINE SP_NOINLINE SP_COLD SP_UNUSED void sp_range_fend_int_raise(const char *m) {
  sp_raise_cls("NotImplementedError", sp_sprintf("Range#%s: this Range's end is a Float, which spinel reads here as an Integer", m));
}
static SP_O0_INLINE SP_UNUSED sp_int sp_range_end_i(sp_Range r) {
  if (SP_UNLIKELY(r.fe)) sp_range_fend_int_raise("end");
  return r.last;
}
static SP_O0_INLINE SP_UNUSED sp_int sp_range_last_i(sp_Range r) {
  if (SP_UNLIKELY(r.fe)) sp_range_fend_int_raise("last");
  if (r.noend) sp_raise_cls("RangeError", "cannot get the last element of endless range");
  return r.last;
}
/* Range#max where the slot is a Float (a literal the inference saw written
   with a Float end): nil when empty, CRuby's TypeError when excluded */
static SP_O0_INLINE SP_UNUSED sp_ofloat sp_range_max_f(sp_Range r) {
  if (r.nobeg == 0 && (sp_float)r.first > r.fend) return sp_ofloat_nil();
  if (r.fe == 2) sp_raise_cls("TypeError", "cannot exclude non Integer end value");
  return sp_ofloat_of(r.fend);
}
/* Range#cover?(range), as CRuby's r_cover_range_p: b's begin is not below
   a's, and b's end is within a's -- an excluded end of a admits b's end
   only when b excludes it too, or when b's greatest member is below it. */
sp_bool sp_range_cover_rng(sp_Range a, sp_Range b);
/* Range#cover?(range) for a Float Range a and an Integer Range b, as
   sp_range_cover_rng decides it for an Integer a (CRuby's
   r_cover_range_p): b is not empty, its begin is not below a's, and its end
   lies within a's. */
/* an Integer Range's end against a Float: -1, 0 or 1, or 2 when one is NaN.
   An Integer end compares exactly (#7505). */
static SP_O0_INLINE SP_UNUSED int sp_range_end_flt_cmp(sp_Range r, sp_float x) {
  if (!r.fe) return sp_int_flt_cmp(r.last, x);
  if (r.fend != r.fend || x != x) return 2;
  return (r.fend > x) - (r.fend < x);
}
sp_bool sp_frange_cover_rng(sp_FloatRange a, sp_Range b);
/* Range#cover?(range) for two Float Ranges, as sp_frange_cover_rng decides
   it for an Integer Range b (CRuby's r_cover_range_p): b is not empty, its
   begin is not below a's, and its end lies within a's. An excluded end of b
   past a's end has no greatest Float member, so it is not covered. */
SP_UNUSED sp_bool sp_frange_cover_frange(sp_FloatRange a, sp_FloatRange b);
/* Float#clamp(int_range): below the begin answers the begin, past the end
   the end -- the Float written for (1..2.5), where it answered the walk's 2 --
   and an exclusive end with a value cannot clamp */
sp_RbVal sp_float_clamp_range(sp_float x, sp_Range r);
/* Range#cover?(float_range) on an Integer range: the operand's ends against
   the largest value the receiver includes (an excluded Integer end is one
   less; an excluded Float end admits only an end that is excluded too) */
sp_bool sp_range_cover_frange(sp_Range r, sp_FloatRange a);
/* Read the endpoint as supplied, independently of the iteration bound. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_range_end_box(sp_Range r) {
  return r.fe ? sp_box_float(r.fend) : sp_box_oint(sp_range_end_o(r));
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_range_last_box(sp_Range r) {
  return r.fe ? sp_box_float(r.fend) : sp_box_int(sp_range_last_i(r));
}
/* Range#max boxed: a Float end answers itself (nil when the range is empty,
   CRuby's TypeError when it is excluded) */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_range_max_box(sp_Range r) {
  if (r.fe) {
    if (r.nobeg == 0 && (sp_float)r.first > r.fend) return sp_box_nil();
    if (r.fe == 2) sp_raise_cls("TypeError", "cannot exclude non Integer end value");
    return sp_box_float(r.fend);
  }
  return sp_box_oint(sp_range_max_v(r));
}
/* Integer#clamp(range) where the range's end may be a Float: a receiver
   past an included Float end answers that Float, as CRuby; the rest as the
   Integer clamp (an excluded end, or the begin past the end, raises). */
static SP_UNUSED sp_RbVal sp_int_clamp_range_box(sp_int v, sp_Range r) {
  if (r.fe == 1 && (r.nobeg || r.first <= r.last) && sp_int_flt_cmp(v, r.fend) == 1) return sp_box_float(r.fend);
  return sp_box_int(sp_int_clamp_range_ck(v, r));
}
/* Range#minmax: [min, max] off the endpoints, max first as CRuby's
   range_minmax evaluates them */
static SP_O0_INLINE SP_UNUSED sp_PolyArray *sp_range_minmax_poly(sp_Range r) {
  sp_RbVal hi = sp_range_max_box(r); SP_GC_ROOT_RBVAL(hi);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_oint(sp_range_min_v(r)));
  sp_PolyArray_push(a, hi);
  return a;
}
/* A Range built from a boxed end (`lo..x`): nil is the absent end, a Float
   is kept as written (sp_range_new_fend), anything else converts as an
   Integer bound does. */
/* A Bignum bound read out of a box: sp_Range holds sp_int bounds, so it has
   nowhere to live, as codegen says of one known at compile time (#3058).
   Converted, it was cut to its low bits and the Range answered as if its
   end were 0 (`(128...m) === 252` with m = 1 << 64 was false). */
static SP_O0_INLINE SP_UNUSED void sp_range_bigint_bound_check(sp_RbVal v) {
  if (SP_UNLIKELY(v.tag == SP_TAG_BIGINT && !sp_bigint_fits_int((sp_Bigint *)v.v.p)))
    sp_raise_cls("NotImplementedError", "a Range with a Bignum bound decided at run time is not supported by spinel");
}
static sp_int sp_poly_cmp(sp_RbVal a, sp_RbVal b, sp_bool *comparable);
static SP_O0_INLINE SP_UNUSED void sp_range_poly_check(sp_RbVal lo, sp_RbVal hi) {
  sp_bool ok = TRUE;
  if (lo.tag != SP_TAG_NIL && hi.tag != SP_TAG_NIL) sp_poly_cmp(lo, hi, &ok);
  if (!ok) sp_raise_cls("ArgumentError", "bad value for range");
}
SP_UNUSED sp_bool sp_range_poly_cover(sp_RbVal lo, sp_RbVal hi, sp_int excl, sp_RbVal x);
static SP_O0_INLINE SP_UNUSED sp_Range sp_range_new_pend_w(sp_oint f, sp_RbVal e, sp_int x, int walk) {
  sp_range_bigint_bound_check(e);
  e = sp_range_int_bound(sp_range_num_end(e), walk && sp_poly_is_rational(e));
  /* i <= e iff i <= floor(e), and i < e iff i < ceil(e). */
  if (walk && sp_poly_is_rational(e)) {
    sp_Rational r = sp_poly_as_rational(e);
    e = sp_box_int(x ? sp_rational_ceil_i(r) : sp_rational_floor_i(r));
  }
  if (e.tag == SP_TAG_FLT) return sp_range_new_fend_o(f, e.v.f, x);
  return sp_range_new_o(f, e.tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(sp_poly_to_i(e)), x);
}
static SP_O0_INLINE SP_UNUSED sp_Range sp_range_new_pend(sp_oint f, sp_RbVal e, sp_int x) { return sp_range_new_pend_w(f, e, x, 0); }
static SP_O0_INLINE SP_UNUSED sp_Range sp_range_new_pend_walk(sp_oint f, sp_RbVal e, sp_int x) { return sp_range_new_pend_w(f, e, x, 1); }
/* A boxed begin of an Integer-represented Range: a Float there would make it
   a Float range, which this representation cannot hold. Say so; nil is the
   absent begin. */
static SP_O0_INLINE SP_UNUSED sp_oint sp_range_lo_bound(sp_RbVal v) {
  sp_range_bigint_bound_check(v);
  v = sp_range_int_bound(sp_range_num_end(v), 0);
  if (SP_UNLIKELY(v.tag == SP_TAG_FLT))
    sp_raise_cls("NotImplementedError", "a Range with a Float begin decided at run time is not supported by spinel");
  return v.tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(sp_poly_to_i(v));
}
/* The walk of a literal need not store a Float begin in an Integer Range.
   Both ends have run by the time the walk rejects it. */
static SP_UNUSED sp_Range sp_for_range(sp_RbVal lo, sp_RbVal hi, sp_int excl) {
  if (SP_UNLIKELY(lo.tag == SP_TAG_NIL)) return sp_range_new_o(sp_oint_nil(), sp_oint_nil(), excl);
  if (SP_UNLIKELY(lo.tag == SP_TAG_FLT)) sp_raise_cls("TypeError", "can't iterate from Float");
  return sp_range_new_pend_walk(sp_range_lo_bound(lo), hi, excl);
}
/* Range#include? / #member? of a boxed String Range: a String (a Symbol in
   a Range of Symbols) is a member by succession, anything else is not one
   (CRuby's false), and an open Range raises its TypeError first either way
   (sp_srange_include). */
static SP_O0_INLINE SP_UNUSED sp_bool sp_srange_include_poly(sp_StrRange r, sp_RbVal x) {
  const char *s = r.sym ? (x.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)x.v.i) : NULL)
                : sp_rbval_is_string(x) ? (sp_rbval_string_bytes(x) ? sp_rbval_string_bytes(x) : sp_str_empty)
                : NULL;
  return sp_srange_include(r, s);
}
static SP_UNUSED sp_float sp_poly_frange_bound(sp_RbVal v, sp_float none);
static SP_UNUSED sp_int sp_poly_frange_bits(sp_RbVal v, sp_int nil_bit, sp_int int_bit);
/* Range#cover? of a boxed String Range (a Range of Symbols too): a Range of
   its own kind is covered when it is not empty and both its ends lie
   inside, as CRuby's r_cover_range_p; anything else as its === does. */
static sp_bool sp_poly_case_eq(sp_RbVal pat, sp_RbVal e);
static SP_O0_INLINE SP_UNUSED sp_bool sp_srange_cover_poly(sp_RbVal recv, sp_RbVal x) {
  if (!(x.tag == SP_TAG_OBJ && x.cls_id == SP_BUILTIN_STR_RANGE && x.v.p)) return sp_poly_case_eq(recv, x);
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(x);
  sp_StrRange r = sp_srange_value(recv.v.p);
  sp_StrRange o = sp_srange_value(x.v.p);
  if (r.sym != o.sym) return 0;
  if (o.first && o.last && (o.excl ? sp_str_cmp_bytes(sp_srange_first(o), sp_srange_last(o)) >= 0 : sp_str_cmp_bytes(sp_srange_first(o), sp_srange_last(o)) > 0)) return 0;
  if (r.first && (!o.first || sp_str_cmp_bytes(sp_srange_first(o), sp_srange_first(r)) < 0)) return 0;
  /* two open ends are equal: an excluded one covers only an excluded one */
  if (!r.last) return !(!o.last && r.excl && !o.excl);
  if (!o.last) return 0;
  int d = sp_str_cmp_bytes(sp_srange_last(o), sp_srange_last(r));
  /* (an excluded end past ours: the last String the other walks may still lie inside, as CRuby asks its max) */
  if (d > 0 && !r.excl && o.excl && o.first) {
    const char *max = sp_srange_max_v(o);
    return max && sp_str_cmp_bytes(max, sp_srange_last(r)) <= 0;
  }
  return r.excl ? (d < 0 || (d == 0 && o.excl)) : d <= 0;
}
/* Range#cover?(range) for an Integer Range a and a String Range b (a boxed
   Range of Symbols too), as CRuby's r_cover_range_p: an Integer end never compares
   with a String one, so only a's missing ends can take b in. b is not empty,
   a has no begin or end where b has one, and an excluded open end of a takes
   an endless b only when b excludes its end too. */
SP_UNUSED sp_bool sp_range_cover_srange(sp_Range a, sp_StrRange b);
/* A Range whose begin is decided at run time (`a[0]..a[1]` over a mixed
   Array, `x..3`), or whose end is beside an absent begin: the ends pick the
   Range as CRuby's do. nil is an absent end; Integers make an Integer Range (a Float
   end kept as written, sp_range_new_fend), a Float begin or a Float beside
   an absent begin a Float Range, Strings a String Range, Symbols a Range of
   Symbols (a String Range of their names, sym). A String or a Symbol beside
   anything else cannot be compared with it (CRuby's ArgumentError). Any
   other end converts as an Integer bound does. */
static sp_int sp_poly_cmp(sp_RbVal a, sp_RbVal b, sp_bool *comparable);
static SP_UNUSED sp_RbVal sp_range_new_box(sp_RbVal f, sp_RbVal l, sp_int x);
/* Range#initialize called by name on an instance of a subclass of Range the
   program's: the count CRuby takes, its errors for a frozen instance and for
   one that has its ends (sp_rangesub_set's), then the ends. */
static SP_O0_INLINE SP_UNUSED void *sp_rangesub_initialize(void *p, int argc, sp_RbVal f, sp_RbVal l, sp_RbVal x) {
  if (argc < 2 || argc > 3) {
    char m[80];
    snprintf(m, sizeof m, "wrong number of arguments (given %d, expected 2..3)", argc);
    sp_raise_cls("ArgumentError", sp_str_dup_external(m));
  }
  SP_GC_ROOT(p);
  sp_rangesub_set(p, sp_box_nil());
  return sp_rangesub_set(p, sp_range_new_box(f, l, !(x.tag == SP_TAG_NIL || (x.tag == SP_TAG_BOOL && !x.v.b))));
}
/* Range#initialize called by name on a boxed value. An instance of a
   subclass takes its ends (sp_rangesub_initialize); a Range Range.allocate
   made takes them where it is and is frozen, as every Range with ends is;
   any other Range is frozen (CRuby's FrozenError) or has its ends (its
   NameError). The allocated Range is an Integer Range to every value that
   holds it, so ends of another kind cannot reach it. */
static inline int sp_poly_is_range_kind(int cls_id);
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_range_initialize_poly(sp_RbVal r, int argc, sp_RbVal f, sp_RbVal l, sp_RbVal x) {
  if (r.tag != SP_TAG_OBJ || !r.v.p || !sp_poly_is_range_kind(r.cls_id)) sp_raise_nomethod(sp_nomethod_msg("initialize", r));
  if (sp_bsub_cls_fn && sp_bsub_cls_fn(r) >= 0) { sp_rangesub_initialize(r.v.p, argc, f, l, x); return sp_box_nil(); }
  if (argc < 2 || argc > 3) {
    char m[80];
    snprintf(m, sizeof m, "wrong number of arguments (given %d, expected 2..3)", argc);
    sp_raise_cls("ArgumentError", sp_str_dup_external(m));
  }
  SP_GC_ROOT_RBVAL(r);
  if (sp_range_frozen(r)) {
    const char *ins = sp_poly_inspect(r);
    SP_GC_ROOT_STR(ins);
    sp_raise_cls("FrozenError", sp_str_concat3(&("\xff" "can't modify frozen Range")[1], &("\xff" ": ")[1], ins));
  }
  sp_Range *p = (sp_Range *)r.v.p;
  if (r.cls_id != SP_BUILTIN_RANGE || !p->nobeg || !p->noend) sp_raise_cls("NameError", "'initialize' called twice");
  sp_RbVal nb = sp_range_new_box(f, l, !(x.tag == SP_TAG_NIL || (x.tag == SP_TAG_BOOL && !x.v.b)));
  if (nb.cls_id != SP_BUILTIN_RANGE)
    sp_raise_cls("NotImplementedError",
                 "Range#initialize with ends that are not Integers, on a Range a value already holds, is not supported by spinel");
  *p = *(sp_Range *)nb.v.p;
  p->unfrozen = 0;
  return sp_box_nil();
}
static sp_oint sp_poly_spaceship(sp_RbVal a, sp_RbVal b);
/* A Range of objects compares its ends and its members by <=>: a Hash's or an Array's own (a Hash's is
   Object's, 0 for an equal Hash, unless the program gives it one), else sp_poly_cmp's */
static SP_O0_INLINE SP_UNUSED sp_int sp_orange_cmp(sp_RbVal a, sp_RbVal b, sp_bool *ok) {
  if (a.tag == SP_TAG_OBJ && a.v.p && (sp_poly_is_hash_kind(a.cls_id) || sp_poly_is_array_kind(a.cls_id))) {
    /* (the program's own, where it reopens the class with one) */
    sp_int pc;
    if (sp_builtin_cmp_fn && sp_builtin_cmp_fn(a, b, &pc, ok)) return pc;
    sp_oint c = sp_poly_spaceship(a, b);
    *ok = !c.nil;
    return c.v;
  }
  return sp_poly_cmp(a, b, ok);
}
sp_bool sp_range_obj_ends_ok(sp_RbVal f, sp_RbVal l);  /* sp_poly_cold.c */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_range_new_box(sp_RbVal f, sp_RbVal l, sp_int x) {
  int fn = f.tag == SP_TAG_NIL, ln = l.tag == SP_TAG_NIL;
  int fs = sp_rbval_is_string(f), ls = sp_rbval_is_string(l);
  if ((fs || ls) && (fs || fn) && (ls || ln)) return sp_box_srange(sp_srange_new_box(f, l, x));
  if (fs || ls) sp_raise_cls("ArgumentError", "bad value for range");
  if ((f.tag == SP_TAG_SYM || fn) && (l.tag == SP_TAG_SYM || ln) && !(fn && ln)) {
    sp_String *first = fn ? NULL : sp_sym_name_handle((sp_sym)f.v.i);
    SP_GC_ROOT(first);
    sp_String *last = ln ? NULL : sp_sym_name_handle((sp_sym)l.v.i);
    sp_StrRange r = sp_srange_new(first, last, x);
    r.sym = 1;
    return sp_box_srange(r);
  }
  /* Times make a Range of Times, and objects of the program's a Range of
     objects, whose ends must compare (CRuby's "bad value for range") */
  {
    int ft = f.tag == SP_TAG_OBJ && f.cls_id == SP_BUILTIN_TIME && f.v.p, lt = l.tag == SP_TAG_OBJ && l.cls_id == SP_BUILTIN_TIME && l.v.p;
    if ((ft || lt) && (ft || fn) && (lt || ln))
      return sp_box_trange(sp_trange_new(ft ? (sp_Time *)f.v.p : NULL, lt ? (sp_Time *)l.v.p : NULL, x));
    if (ft || lt) sp_raise_cls("ArgumentError", "bad value for range");
    /* (a plain Object too, which compares with nothing but itself, and so
       do true and false; a Hash or an Array compares by its <=>) */
    int fc = f.tag == SP_TAG_OBJ && (sp_poly_is_hash_kind(f.cls_id) || sp_poly_is_array_kind(f.cls_id));
    int lc = l.tag == SP_TAG_OBJ && (sp_poly_is_hash_kind(l.cls_id) || sp_poly_is_array_kind(l.cls_id));
    /* (and anything beside a Hash or an Array, whose <=> decides) */
    int fo = (f.tag == SP_TAG_OBJ && (f.cls_id >= 0 || f.cls_id == SP_BUILTIN_OBJECT)) || f.tag == SP_TAG_BOOL || fc || (lc && !fn);
    int lo = (l.tag == SP_TAG_OBJ && (l.cls_id >= 0 || l.cls_id == SP_BUILTIN_OBJECT)) || l.tag == SP_TAG_BOOL || lc || (fc && !ln);
    if ((fo || lo) && (fo || fn) && (lo || ln)) {
      if (fo && lo) { if (!sp_range_obj_ends_ok(f, l)) sp_raise_cls("ArgumentError", "bad value for range"); }
      return sp_box_orange(sp_orange_new(f, l, x));
    }
    /* (a program object at one end and a number at the other, as the cold
       builder does: compared with the real other end, a Range of objects
       where <=> answers, else "bad value for range") */
    if ((f.tag == SP_TAG_OBJ && f.v.p && f.cls_id >= 0) || (l.tag == SP_TAG_OBJ && l.v.p && l.cls_id >= 0)) {
      sp_bool ok = FALSE;
      if (f.tag != SP_TAG_BOOL && l.tag != SP_TAG_BOOL) sp_poly_cmp(f, l, &ok);
      if (!ok) sp_raise_cls("ArgumentError", "bad value for range");
      return sp_box_orange(sp_orange_new(f, l, x));
    }
  }
  if (f.tag == SP_TAG_FLT || (fn && l.tag == SP_TAG_FLT))
    return sp_box_frange(sp_frange_new_o(sp_poly_frange_bound(f, -HUGE_VAL), sp_poly_frange_bound(l, HUGE_VAL), x,
                                         sp_poly_frange_bits(f, 1, 4) | sp_poly_frange_bits(l, 2, 8)));
  return sp_box_range(sp_range_new_pend(sp_range_lo_bound(f), l, x));
}
/* Kernel#rand / Random#rand over a Range known only at run time (a parameter,
   a boxed value), as CRuby's: an open side is Errno::EDOM, an empty range nil
   for Kernel#rand and ArgumentError for Random#rand, an end written as a
   Float a Float draw, an Integer range an Integer. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_rand_empty(const char *shown, int kernel) {
  if (kernel) return sp_box_nil();
  sp_raise_cls("ArgumentError", sp_sprintf("invalid argument - %s", shown));
  return sp_box_nil();
}
sp_RbVal sp_rand_range_v(sp_Random *g, sp_Range r, int kernel);
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_rand_frange_v(sp_Random *g, sp_FloatRange r, int kernel) {
  if (r.omitted & (SP_FRANGE_NO_BEGIN | SP_FRANGE_NO_END) || !isfinite(r.first) || !isfinite(r.last))
    sp_raise_cls("Errno::EDOM", "Numerical argument out of domain");
  if (r.first > r.last || (r.excl && r.first == r.last)) return sp_rand_empty(sp_frange_inspect(r), kernel);
  return sp_box_float(sp_Random_rand_float_range_excl(g, r.first, r.last, (int)r.excl));
}
/* Typed Random Float draws keep the range metadata for empty-range errors.
   Leave non-finite endpoint validation and the draw to the existing helper. */
static SP_O0_INLINE SP_UNUSED sp_float sp_random_rand_frange(sp_Random *g, sp_FloatRange r) {
  if (r.omitted & (SP_FRANGE_NO_BEGIN | SP_FRANGE_NO_END))
    sp_raise_cls("Errno::EDOM", "Numerical argument out of domain");
  if (isfinite(r.first) && isfinite(r.last) && (r.first > r.last || (r.excl && r.first == r.last)))
    sp_rand_empty(sp_frange_inspect(r), 0);
  return sp_Random_rand_float_range_excl(g, r.first, r.last, (int)r.excl);
}
static SP_O0_INLINE SP_UNUSED sp_float sp_random_rand_fend(sp_Random *g, sp_Range r) {
  if (r.nobeg || r.noend)
    sp_raise_cls("Errno::EDOM", "Numerical argument out of domain");
  sp_float lo = (sp_float)r.first, hi = sp_range_end_num(r);
  if (isfinite(hi) && (lo > hi || (sp_range_excl_end(r) && lo == hi)))
    sp_rand_empty(sp_range_inspect(r), 0);
  return sp_Random_rand_float_range_excl(g, lo, hi, sp_range_excl_end(r));
}
/* the argument boxed: whatever CRuby's rand takes (an Integer or Float
   bound, a Range of either, nil) answers as it does there, and anything else
   is the conversion TypeError */
sp_RbVal sp_rand_poly(sp_Random *g, sp_RbVal v, int kernel);
sp_RbVal sp_random_number(sp_Random *g, sp_RbVal v);
/* Random#bytes names nil like its typed argument conversion does. */
static SP_O0_INLINE SP_UNUSED sp_int sp_random_bytes_count(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return sp_float_to_i_checked(v.v.f);
  if (v.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion of nil into Integer");
  return sp_poly_arg_int_chk(v);
}
/* A boxed Random uses the same generator as a typed receiver. The Random
   class itself answers each of these names (rand, bytes, seed) from its
   default generator, as `Random.bytes(n)` written on the constant does. */
sp_Random *sp_poly_random_recv(sp_RbVal v, const char *name);
/* The doubles in the order of their values, as int64 keys (CRuby's
   double_as_int64 / int64_as_double_to_num for Range#bsearch): a key one
   up is the next double up, and -Infinity / +Infinity are keys too. */
#if SP_USE_FLOAT32
/* (the floats' own order: one key up from the largest float is Infinity,
   not a double that reads back as it) */
static SP_O0_INLINE SP_UNUSED int64_t sp_f2key(sp_float d) {
  union { sp_float d; int32_t i; } u; u.d = fabsf(d);
  return d < 0 ? -(int64_t)u.i : u.i;
}
static SP_O0_INLINE SP_UNUSED sp_float sp_key2f(int64_t k) {
  union { sp_float d; int32_t i; } u;
  if (k < 0) { u.i = (int32_t)-k; return -u.d; }
  u.i = (int32_t)k; return u.d;
}
#else
static SP_O0_INLINE SP_UNUSED int64_t sp_f2key(double d) {
  union { double d; int64_t i; } u; u.d = fabs(d);
  return d < 0 ? -u.i : u.i;
}
static SP_O0_INLINE SP_UNUSED double sp_key2f(int64_t k) {
  union { double d; int64_t i; } u;
  if (k < 0) { u.i = -k; return -u.d; }
  u.i = k; return u.d;
}
#endif
/* CRuby's BSEARCH_CHECK (range.c) on a block's answer `r`: 1 when a number
   that is zero ends the search there. Else *smaller says the search goes
   left (true, or a negative number) or right (false, nil, a positive
   number), and *sat that the answer was true; a NaN is CRuby's
   ArgumentError (its <=> 0 is nil), and any other answer its TypeError. */
static sp_bool sp_poly_zero_p(sp_RbVal v);
static sp_bool sp_poly_negative_p(sp_RbVal v);
static inline int sp_poly_is_rat_kind(sp_RbVal v);
int sp_bsearch_answer(sp_RbVal r, int *smaller, int *sat);
/* the probe CRuby's BSEARCH takes strictly between float keys lo and hi */
static SP_O0_INLINE SP_UNUSED int64_t sp_bsearch_key_mid(int64_t lo, int64_t hi) {
  return ((hi < 0) == (lo < 0)) ? lo + ((hi - lo) / 2) : (lo + hi) / 2;
}
/* The walk of CRuby's range_bsearch over an Integer Range: the members it
   probes, in its order. A bounded range bisects [lo, hi]: between fixnum
   ends (within 2**62) at BSEARCH's probe over the exclusive bounds, which
   truncates (low + high) / 2 when their signs differ; between wider ends at
   bsearch_integer_range's floor of it. An endless range first probes up
   from its begin by 1, 2, 4, ... until the block searches down, then
   bisects from the probe before (its begin at first) to that one. A
   beginless one probes down from its end alike; its end is a member even
   when excluded, as in CRuby. A probe past sp_int bisects up to sp_int's
   bound instead. */
typedef struct { sp_int lo, hi; uint64_t step; int dir, fix; } sp_IntBsearch;
static SP_UNUSED int sp_int_bsearch_fixnum(sp_int v) {
  return (int64_t)v >= -((int64_t)1 << 62) && (int64_t)v < ((int64_t)1 << 62);
}
static SP_UNUSED void sp_int_bsearch_bisect(sp_IntBsearch *s, sp_int lo, sp_int hi) {
  s->dir = 0; s->lo = lo; s->hi = hi;
  s->fix = sp_int_bsearch_fixnum(lo) && sp_int_bsearch_fixnum(hi);
}
static SP_UNUSED sp_IntBsearch sp_int_bsearch_new(sp_Range r) {
  sp_IntBsearch s;
  if (r.nobeg && r.noend) sp_raise_cls("TypeError", "can't do binary search for NilClass");
  /* an excluded end below every sp_int leaves no member */
  int none = !r.noend && !r.nobeg && r.excl && r.last == SP_RANGE_NO_BEGIN;
  sp_int_bsearch_bisect(&s, none ? 1 : r.first, none ? 0 : r.noend || r.nobeg || !r.excl ? r.last : r.last - 1);
  /* range.c picks the fixnum path by the ends as written: (x...2**62) is
     not one */
  s.fix = sp_int_bsearch_fixnum(r.first) && sp_int_bsearch_fixnum(r.last);
  s.dir = r.noend ? 1 : r.nobeg ? -1 : 0;
  s.step = 1;
  return s;
}
static SP_UNUSED int sp_int_bsearch_more(const sp_IntBsearch *s) { return s->dir || s->lo <= s->hi; }
static SP_UNUSED sp_int sp_int_bsearch_mid(sp_IntBsearch *s) {
  if (s->dir > 0) {
    if (s->step <= (uint64_t)(int64_t)SP_RANGE_NO_END - (uint64_t)(int64_t)s->lo) return (sp_int)((uint64_t)s->lo + s->step);
    sp_int_bsearch_bisect(s, s->lo, SP_RANGE_NO_END);
  }
  else if (s->dir < 0) {
    if (s->step <= (uint64_t)(int64_t)s->hi - (uint64_t)(int64_t)SP_RANGE_NO_BEGIN) return (sp_int)((uint64_t)s->hi - s->step);
    sp_int_bsearch_bisect(s, SP_RANGE_NO_BEGIN, s->hi);
  }
  if (s->fix) return (sp_int)sp_bsearch_key_mid((int64_t)s->lo - 1, (int64_t)s->hi + 1);
  return s->lo + (sp_int)(((uint64_t)s->hi - (uint64_t)s->lo) >> 1);
}
static SP_UNUSED void sp_int_bsearch_widen(sp_IntBsearch *s) {
  s->step = s->step > (UINT64_MAX >> 1) ? UINT64_MAX : s->step << 1;
}
/* the block sent the search above (up) or below (down) the probe `mid`:
   0 once no member is left */
static SP_UNUSED int sp_int_bsearch_up(sp_IntBsearch *s, sp_int mid) {
  if (s->dir > 0) { s->lo = mid; sp_int_bsearch_widen(s); return 1; }
  if (s->dir < 0) { sp_int_bsearch_bisect(s, mid, s->hi); return 1; }
  if (mid == s->hi) return 0;
  s->lo = mid + 1; return 1;
}
static SP_UNUSED int sp_int_bsearch_down(sp_IntBsearch *s, sp_int mid) {
  if (s->dir < 0) { s->hi = mid; sp_int_bsearch_widen(s); return 1; }
  if (s->dir > 0) { sp_int_bsearch_bisect(s, s->lo, mid); return 1; }
  if (mid == s->lo) return 0;
  s->hi = mid - 1; return 1;
}
/* How many steps (r).step(unit) { } takes, as CRuby's ruby_float_step
   counts them: infinite for an endless range, which the loop walks until a
   break. A zero step and a NaN bound raise as CRuby does, and a beginless
   range has no first step. */
sp_float sp_frange_step_count(sp_FloatRange r, sp_float unit);
/* The i-th step's value: ruby_float_step's, which clamps to the end; an
   endless range walked down has no end to clamp to */
static SP_O0_INLINE SP_UNUSED sp_float sp_frange_step_at(sp_FloatRange r, sp_float unit, sp_int i) {
  if (unit < 0 && !isinf(unit) && (r.omitted & SP_FRANGE_NO_END)) return (sp_float)i * unit + r.first;
  return sp_float_step_at(r.first, r.last, unit, i);
}
/* Range#size / #count of an Integer range whose shape only the run time
   knows: a beginless one has no size (CRuby's TypeError), and either open
   one counts Infinity, which the Integer this call answers cannot hold --
   say so rather than count from the sentinel. */
static SP_O0_INLINE SP_UNUSED sp_int sp_range_count_open(sp_Range r, int is_size) {
  if (r.nobeg && is_size) sp_raise_cls("TypeError", "can't iterate from NilClass");
  if (r.nobeg || r.noend)
    sp_raise_cls("NotImplementedError", is_size ? "Range#size of an endless Range is Infinity, which spinel answers only for a range literal"
                                                 : "Range#count of a beginless or endless Range is Infinity, which spinel answers only for a range literal");
  return sp_range_count_ck(r, is_size ? "size" : "count");
}
/* The same count boxed, for --int-overflow=promote: (-2**63..0).count is
   2**63 + 1, past the word, and CRuby answers the Bignum. Computed in 128
   bits; a count that fits is the Integer. */
sp_RbVal sp_range_count_v(sp_Range r, int is_size);
/* Range#first(n) boxed, for --int-overflow=promote: an endless range walks
   on past 2**63 - 1 into Bignums, as CRuby does */
sp_PolyArray *sp_range_first_n_v(sp_Range r, sp_int n);
/* A boxed Float Range's readers, as the typed ones answer: an Integer end
   (the literal 1.5..5) reads back as one, an open side raises or is nil. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_frange_box_bound(sp_FloatRange r, sp_ofloat x, int int_bit) {
  if (x.nil) return sp_box_nil();   /* an empty range's #max */
  return (r.omitted & int_bit) ? sp_box_int((sp_int)x.v) : sp_box_float(x.v);
}
/* A Float Range's readers where its bound may be an Integer (written or
   known at run time): the Integer read back as one, the rest as the Float
   readers answer, an open side raising or nil as they do */
static SP_UNUSED sp_RbVal sp_frange_begin_box(sp_FloatRange r) {
  if (r.omitted & SP_FRANGE_NO_BEGIN) return sp_box_nil();
  return sp_frange_box_bound(r, sp_ofloat_of(r.first), SP_FRANGE_INT_BEGIN | SP_FRANGE_RT_INT_BEGIN);
}
static SP_UNUSED sp_RbVal sp_frange_end_box(sp_FloatRange r) {
  if (r.omitted & SP_FRANGE_NO_END) return sp_box_nil();
  return sp_frange_box_bound(r, sp_ofloat_of(r.last), SP_FRANGE_INT_END | SP_FRANGE_RT_INT_END);
}
static SP_UNUSED sp_RbVal sp_frange_first_box(sp_FloatRange r) {
  if (r.omitted & SP_FRANGE_NO_BEGIN) sp_raise_cls("RangeError", "cannot get the first element of beginless range");
  return sp_frange_begin_box(r);
}
static SP_UNUSED sp_RbVal sp_frange_last_box(sp_FloatRange r) {
  if (r.omitted & SP_FRANGE_NO_END) sp_raise_cls("RangeError", "cannot get the last element of endless range");
  return sp_frange_end_box(r);
}
static SP_UNUSED sp_RbVal sp_frange_min_box(sp_FloatRange r) {
  int rt = r.omitted & SP_FRANGE_RT_INT_BEGIN;
  r.omitted &= (unsigned char)~SP_FRANGE_RT_INT_BEGIN;
  return sp_frange_box_bound(r, sp_frange_min_v(r), rt ? SP_FRANGE_INT_BEGIN | SP_FRANGE_RT_INT_BEGIN : SP_FRANGE_INT_BEGIN);
}
static SP_UNUSED sp_RbVal sp_frange_max_box(sp_FloatRange r) {
  int rt = r.omitted & SP_FRANGE_RT_INT_END;
  /* (an Integer end known at run time is an Integer end for the exclusion test too) */
  if (rt) r.omitted = (unsigned char)((r.omitted & ~SP_FRANGE_RT_INT_END) | SP_FRANGE_INT_END);
  return sp_frange_box_bound(r, sp_frange_max_v(r), SP_FRANGE_INT_END);
}
static SP_UNUSED sp_PolyArray *sp_frange_minmax_poly(sp_FloatRange r) {
  sp_RbVal hi = sp_frange_max_box(r); SP_GC_ROOT_RBVAL(hi);
  sp_RbVal lo = sp_frange_min_box(r); SP_GC_ROOT_RBVAL(lo);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_PolyArray_push(a, lo);
  sp_PolyArray_push(a, hi);
  return a;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_frange_poly_max(sp_FloatRange r) { return sp_frange_max_box(r); }
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_frange_poly_last(sp_FloatRange r) { return sp_frange_last_box(r); }
/* #count of a boxed Float Range: an open one is Infinity, which the Integer
   the boxed #count answers cannot hold; a bounded one cannot enumerate */
static SP_O0_INLINE SP_UNUSED sp_int sp_frange_poly_count(sp_FloatRange r) {
  if (r.omitted & (SP_FRANGE_NO_BEGIN | SP_FRANGE_NO_END))
    sp_raise_cls("NotImplementedError", "Range#count of an open Float range is Infinity, which spinel answers only where the range's kind is known");
  sp_frange_iter_raise(r, 0);
  return 0;
}
/* #begin / #end of a boxed Range of any kind, boxed: a Float Range's bound
   is a Float (nil where it is open), an Integer Range's an Integer (nil
   where it is open). The sp_int forms below cannot hold the Float one. */
/* A boxed arithmetic sequence's begin (which 0), end (1), exclude_end? (2)
   or last(arg) (3) into *out (nothing for which < 0), and 1; 0 for any other
   value (lib/sp_poly_cold.c) */
int sp_aseq_boxed_part(sp_RbVal v, int which, sp_RbVal arg, sp_RbVal *out);
static SP_UNUSED sp_RbVal sp_poly_range_begin_v(sp_RbVal v);
static SP_UNUSED sp_RbVal sp_poly_range_end_v(sp_RbVal v);
static SP_O0_INLINE SP_UNUSED sp_float sp_poly_frange_bound(sp_RbVal v, sp_float none) { v = sp_range_num_end(v); return v.tag == SP_TAG_NIL ? none : sp_poly_to_f(v); }
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_frange_bits(sp_RbVal v, sp_int nil_bit, sp_int int_bit) { return v.tag == SP_TAG_NIL ? nil_bit : v.tag == SP_TAG_INT ? (int_bit | (int_bit << 2)) : 0; }
/* A Range stepped in Floats from boxed ends (Range#step over a literal whose
   begin is an Integer in one call and a Float in another): the Float range
   sp_range_new_box makes of a Float begin, else the Integer one as written */
static SP_UNUSED sp_FloatRange sp_range_frange_box(sp_RbVal f, sp_RbVal l, sp_int x) {
  if (f.tag == SP_TAG_FLT || (f.tag == SP_TAG_NIL && l.tag == SP_TAG_FLT))
    return sp_frange_new_o(sp_poly_frange_bound(f, -HUGE_VAL), sp_poly_frange_bound(l, HUGE_VAL), x,
                           sp_poly_frange_bits(f, 1, 4) | sp_poly_frange_bits(l, 2, 8));
  return sp_range_frange(sp_range_new_pend(sp_range_lo_bound(f), l, x));
}
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_recv_i(const char *m, sp_RbVal v) { if (SP_UNLIKELY(v.tag == SP_TAG_NIL)) sp_raise_nomethod(sp_nomethod_msg(m, v)); return sp_poly_to_i(v); }
/* Time.new / Time.utc / Time.local field `i` read out of a box: a nil month
   or day is 1 and a nil hour, minute or second 0, as CRuby defaults them; a
   nil year is the conversion TypeError. */
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_time_field(sp_RbVal v, int i) {
  if (SP_UNLIKELY(v.tag == SP_TAG_NIL)) { if (i == 0) sp_raise_nil_to_int(1); return (i == 1 || i == 2) ? 1 : 0; }
  /* a String read as the typed String field is: the month by its English
     name too, any other field in base 10, Integer()'s ArgumentError for
     anything else */
  if (sp_rbval_is_string(v)) {
    const char *s = sp_rbval_string_bytes(v);
    return i == 1 ? sp_time_month_arg(s ? s : "") : sp_time_str_field(s ? s : "");
  }
  return sp_poly_to_i(v);
}
/* A seconds field split as CRuby splits it: the whole seconds are the
   answer, and *nsec is the fraction of the exact value truncated to
   nanoseconds, so it stays below 1_000_000_000. */
SP_UNUSED int64_t sp_time_sec_split_f(double s, sp_TimeFrac *nsec);
/* A number of seconds as a double, for what a Time does with it (its splits, Time#+,
   a step): with SP_USE_FLOAT32 an Integer, a Rational, a BigRational or a Bignum is
   not rounded to a float on the way, which would move its seconds or nanoseconds. */
#if SP_USE_FLOAT32
static inline double sp_poly_to_d_with_rational(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return (double)v.v.i;
  if (sp_poly_is_rational(v) && v.v.p) return (double)((sp_Rational *)v.v.p)->num / (double)((sp_Rational *)v.v.p)->den;
  if (sp_poly_is_brat(v) && v.v.p) return sp_brat_to_d((sp_BigRational *)v.v.p);
  if (v.tag == SP_TAG_BIGINT) return sp_bigint_to_double((sp_Bigint *)v.v.p);
  return sp_poly_to_f_with_rational(v);
}
#endif
/* Time#subsec (Integer 0 on a whole second, else the exact Rational) and
   Time#to_r: a Time holds what it has below the nanosecond too (sp_Time.rn /
   rd), so both are exact; terms past an int64 are a Rational's RangeError. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_time_subsec_box(const sp_Time *t) {
  if (t->tv_nsec == 0 && t->rd == 0) return sp_box_int(0);
  int64_t n, d;
  if (!sp_timev_subsec_parts(*t, &n, &d)) sp_raise_cls("RangeError", "Time#subsec out of range of a Rational");
  return sp_box_rational(sp_rational_new((sp_int)n, (sp_int)d));
}
static SP_O0_INLINE SP_UNUSED sp_Rational sp_time_to_r_v(const sp_Time *t) {
  int64_t n, d;
  if (!sp_timev_to_r_parts(*t, &n, &d)) sp_raise_cls("RangeError", "Time#to_r out of range of a Rational");
  return sp_rational_new_i64(n, d);
}
static SP_O0_INLINE SP_UNUSED int64_t sp_time_sec_split_r(sp_Rational r, sp_TimeFrac *nsec) {
  int64_t q = (int64_t)r.num / r.den, m = (int64_t)r.num % r.den;
  if (m < 0) { m += r.den; q -= 1; }
  sp_timev_frac_of_rat(m, (int64_t)r.den, nsec);   /* exact, below the nanosecond too */
  return q;
}
static SP_O0_INLINE SP_UNUSED int64_t sp_poly_time_sec_split(sp_RbVal v, sp_TimeFrac *nsec) {
  if (sp_poly_is_rational(v)) return sp_time_sec_split_r(sp_poly_as_rational(v), nsec);
  if (v.tag == SP_TAG_FLT || sp_poly_is_brat(v)) return sp_time_sec_split_f(sp_poly_to_d_with_rational(v), nsec);
  nsec->ns = 0; nsec->rn = nsec->rd = 0;
  return sp_poly_time_field(v, 5);
}
/* Time.local / Time.utc (mktime / gm) with their arguments gathered at run
   time, a splat's among them. Ten are Time#to_a's order (sec, min, hour, day,
   month, year, wday, yday, isdst, zone), the last four ignored; one to seven
   are year, month, day, hour, min, sec, usec, and with eight the last two are
   ignored. A String field reads as Integer(str, 10) does. */
sp_RbVal sp_kernel_Integer_val(sp_RbVal v, sp_int base, int raise);
static SP_O0_INLINE SP_UNUSED int64_t sp_time_list_field(sp_RbVal v, int i, sp_TimeFrac *nsec) {
  if (sp_rbval_is_string(v))
    return i == 1 ? sp_time_month_arg(sp_rbval_string_bytes(v)) : sp_poly_arg_int_chk(sp_kernel_Integer_val(v, 10, 1));
  if (v.tag == SP_TAG_NIL) return sp_poly_time_field(v, i);
  if (i == 5) return sp_poly_time_sec_split(v, nsec);
  return sp_poly_arg_int_chk(v);
}
sp_Time *sp_time_civil_list(sp_PolyArray *a, int is_utc);
sp_Time *sp_time_with_usec_v(const sp_Time *t, sp_RbVal usec);
sp_Time sp_timev_add_sub_unit(sp_Time t, sp_RbVal sub, int64_t per);
static SP_O0_INLINE SP_UNUSED sp_int sp_ffi_int_of(sp_RbVal v) { return sp_poly_arg_int_chk(v); }
/* A boxed value into an ffi :int64 / :uint64 argument takes all 64 bits
   (lib/sp_cold.c): sp_ffi_int_of stops at sp_int's range, 32 bits on a
   32-bit target, and below a :uint64's top half on every target. */
int64_t sp_ffi_int64_of_slow(sp_RbVal v, int is_unsigned);
int64_t sp_ffi_i64_of_big(sp_Bigint *b);
uint64_t sp_ffi_u64_of_big(sp_Bigint *b);
int64_t sp_ffi_vararg_i64(sp_RbVal v);
static SP_O0_INLINE SP_UNUSED int64_t sp_ffi_i64_of(sp_RbVal v) {
  if (SP_LIKELY(v.tag == SP_TAG_INT)) return (int64_t)v.v.i;
  return sp_ffi_int64_of_slow(v, 0);
}
static SP_O0_INLINE SP_UNUSED uint64_t sp_ffi_u64_of(sp_RbVal v) {
  if (SP_LIKELY(v.tag == SP_TAG_INT)) return (uint64_t)(int64_t)v.v.i;
  return (uint64_t)sp_ffi_int64_of_slow(v, 1);
}
static SP_O0_INLINE SP_UNUSED sp_int sp_ffi_int_of_i(sp_oint v) { if (SP_UNLIKELY(v.nil)) sp_ffi_nil_int_raise(); return v.v; }
static SP_O0_INLINE SP_UNUSED sp_float sp_ffi_dbl_of(sp_RbVal v) {
  if (SP_UNLIKELY(v.tag == SP_TAG_NIL)) sp_ffi_nil_dbl_raise();
  return sp_implicit_float(v);
}
static SP_O0_INLINE SP_UNUSED sp_float sp_ffi_dbl_of_f(sp_ofloat v) { if (SP_UNLIKELY(v.nil)) sp_ffi_nil_dbl_raise(); return v.v; }
/* A :bool slot (a C int/_Bool) from a boxed value: true and false as 1 and 0,
   an Integer as it passed before (non-zero is true); anything else, nil
   included, the ffi gem's TypeError (#9092: a boxed true read as an Integer
   raised, and a nil was a silent false). */
static SP_O0_INLINE SP_NOINLINE SP_COLD void sp_ffi_nil_bool_raise(void) { sp_raise_cls("TypeError", "wrong argument type nil (expected a boolean parameter)"); }
static SP_O0_INLINE SP_UNUSED int sp_ffi_bool_of(sp_RbVal v) {
  if (SP_LIKELY(v.tag == SP_TAG_BOOL)) return v.v.b != 0;
  if (v.tag == SP_TAG_INT) return v.v.i != 0;
  if (v.tag == SP_TAG_NIL) sp_ffi_nil_bool_raise();
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected a boolean parameter)", sp_poly_class_name(v)));
  return 0;
}
static SP_O0_INLINE SP_UNUSED sp_int sp_ffi_dbl_of_i(sp_oint v) { if (SP_UNLIKELY(v.nil)) sp_ffi_nil_dbl_raise(); return v.v; }
static SP_O0_INLINE SP_UNUSED sp_float sp_ffi_int_of_f(sp_ofloat v) { if (SP_UNLIKELY(v.nil)) sp_ffi_nil_int_raise(); return v.v; }
static inline const char *sp_poly_to_s_or_nil(sp_RbVal v) { return v.tag == SP_TAG_NIL ? NULL : sp_poly_to_s(v); }
/* Case conversions / succ preserve the receiver's class: a Symbol converts
   through its name and re-interns, a String stays a String (CRuby). */
/* String#to_c: CRuby's lenient complex parse -- a leading real part, an
   optional [+-]imag i tail, or a bare "Ni"; unparseable input is (0+0i). */
/* sp_str_to_c: moved to lib/sp_cold.c */
sp_Complex sp_str_to_c(const char *s);
sp_Complex sp_str_to_c_strict(const char *s);
/* Boolean rejection is local to Kernel#Complex, not generic Float coercion.
   In a two-component call Strings are parsed before real-number validation. */
SP_NORETURN void sp_complex_reject_bool(sp_RbVal re, sp_RbVal im, int argc);

/* lib/sp_cold.c: while sp_convert_soft is set, an unparseable Complex/Rational
   string sets sp_convert_failed instead of raising (Kernel's exception: false). */
extern SP_TLS sp_bool sp_convert_soft;
extern SP_TLS sp_bool sp_convert_failed;
/* Hash subset/superset comparisons (boxed, any variant pairing): every pair
   of `a` present in `b` with an equal value; strict adds len <. */
void sp_poly_hash_pair(sp_RbVal v, sp_int i, sp_RbVal *k, sp_RbVal *out);
/* sp_int_flt_cmp, an Integer against a Float compared exactly (#7505), is in
   sp_range.h, where the Range helpers of lib/sp_cold.c read it too. */
sp_bool sp_poly_eq_slow(sp_RbVal a, sp_RbVal b);
/* Two plain Integers are what a boxed comparison actually holds, and no
   arm of the body below can match either tag -- a user `==` needs a user
   object receiver, and every tower arm needs its own kind -- so answer
   them here rather than after all of them. sp_poly_add settled the same
   shape for arithmetic (#3984); sp_poly_eq kept walking the tower, and a
   2.3KB body with no early return also paid a full frame and the
   callee-saved spills on every call. */
/* Two of Symbol, nil, true and false compare the same way: no user `==`
   answers for them (sp_poly_user_cmp asks a program object only) and no
   tower arm matches their tags, so the slow path ends at its tag-equality
   test, which this is (#10550). */
static SP_INLINE int sp_poly_tag_imm(int t) { return t == SP_TAG_SYM || t == SP_TAG_NIL || t == SP_TAG_BOOL; }
static SP_INLINE sp_bool sp_poly_eq(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return a.v.i == b.v.i;
  if (sp_poly_tag_imm(a.tag) && sp_poly_tag_imm(b.tag))
    return a.tag == b.tag && (a.tag == SP_TAG_NIL || (a.tag == SP_TAG_BOOL ? a.v.b == b.v.b : a.v.i == b.v.i));
  return sp_poly_eq_slow(a, b);
}
/* CRuby's rb_equal, the equality its containers and Object#=== use: the
   same object is equal to itself before any `==` runs, so `[k].include?(k)`
   answers true without calling a user `==` (one that may answer false).
   The `==` operator itself is sp_poly_eq, which calls the user method.
   A NaN is held by value, so its identity is its bits: the very same NaN
   is still found though it is not == to itself, as a typed Float Array's
   include?, index and delete find it (#3650). */
static SP_INLINE sp_bool sp_poly_rb_equal(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_OBJ && b.tag == SP_TAG_OBJ && a.cls_id == b.cls_id && a.v.p && a.v.p == b.v.p)
    return TRUE;
  if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT && a.v.f != a.v.f && b.v.f != b.v.f)
    return memcmp(&a.v.f, &b.v.f, sizeof a.v.f) == 0;
  return sp_poly_eq(a, b);
}
/* Float#=== and Float#<=> answer by Float#== itself, so a NaN matches no
   NaN there. Array#== and Hash#== compare their elements by
   sp_poly_rb_equal, so the same NaN met twice keeps `[x] == [x]` true. */
sp_bool sp_poly_eql(sp_RbVal a, sp_RbVal b);
/* rb_eql as Array#eql? and Hash#eql? compare their elements: identity first,
   so the same NaN (its bits) is eql? to itself there, though Float#eql? is
   false for a NaN. */
static SP_INLINE sp_bool sp_poly_rb_eql(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT && a.v.f != a.v.f && b.v.f != b.v.f)
    return memcmp(&a.v.f, &b.v.f, sizeof a.v.f) == 0;
  return sp_poly_eql(a, b);
}
static SP_INLINE sp_bool sp_poly_rb_equal_nan_apart(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return a.v.f == b.v.f;
  return sp_poly_rb_equal(a, b);
}
/* `a == b` (or `!=`) answered as a value: a program object's own == gives
   whatever it returns (Ruby's == may answer any object). An explicit
   != supplies its own answer, otherwise negate the truthiness of ==. */
#define SP_PRIM_CID_INT (-2001)
#define SP_PRIM_CID_FLT (-2002)
#define SP_PRIM_CID_SYM (-2003)
#define SP_PRIM_CID_NIL (-2004)
#define SP_PRIM_CID_TRUE (-2005)
#define SP_PRIM_CID_FALSE (-2006)
static SP_O0_INLINE sp_RbVal sp_poly_eq_value(sp_RbVal a, sp_RbVal b, int ne) {
  /* (a primitive's reopened == asks the hook under the id of its class: SP_PRIM_CID_*) */
  if (SP_UNLIKELY(sp_user_binop_hook) && a.tag != SP_TAG_OBJ) {
    int pc = a.tag == SP_TAG_INT ? SP_PRIM_CID_INT : a.tag == SP_TAG_FLT ? SP_PRIM_CID_FLT : a.tag == SP_TAG_SYM ? SP_PRIM_CID_SYM :
             a.tag == SP_TAG_NIL ? SP_PRIM_CID_NIL : a.tag == SP_TAG_BOOL ? (a.v.b ? SP_PRIM_CID_TRUE : SP_PRIM_CID_FALSE) : 0;
    if (pc) {
      sp_RbVal pa = a; pa.cls_id = pc;
      sp_bool h = FALSE;
      sp_RbVal r = sp_user_binop_hook("==", pa, b, &h);
      if (h) return ne ? sp_box_bool(!sp_poly_truthy(r)) : r;
    }
  }
  /* (a Time or Array subclass's object asks its class: sp_poly_bsub_obj) */
  sp_RbVal ua = a.tag == SP_TAG_OBJ && a.cls_id < 0 ? sp_poly_bsub_obj(a) : a;
  /* (a Rational or a Complex asks too: a reopening's == of either is Object's, behind its is_a? arm) */
  if (ua.tag == SP_TAG_OBJ && (ua.cls_id >= 0 || ua.cls_id == SP_BUILTIN_MATCHDATA || ua.cls_id == SP_BUILTIN_STRBUF ||
                               ua.cls_id == SP_BUILTIN_RATIONAL || ua.cls_id == SP_BUILTIN_COMPLEX) && sp_user_binop_hook) {
    sp_bool h = FALSE;
    if (ne && ua.cls_id >= 0) {
      sp_RbVal r = sp_user_binop_hook("!=", ua, b, &h);
      if (h) return r;
    }
    sp_RbVal r = sp_user_binop_hook("==", ua, b, &h);
    if (h) return ne ? sp_box_bool(!sp_poly_truthy(r)) : r;
  }
  return sp_box_bool(sp_poly_eq(a, b) != (ne != 0));
}
static SP_O0_INLINE SP_UNUSED sp_bool sp_poly_eq_op(sp_RbVal a, sp_RbVal b) { return sp_poly_truthy(sp_poly_eq_value(a, b, 0)); }
static SP_O0_INLINE SP_UNUSED sp_bool sp_poly_ne_value(sp_RbVal a, sp_RbVal b) { return sp_poly_truthy(sp_poly_eq_value(a, b, 1)); }
/* The key a `case` over a boxed subject switches on when every `when` is an
   Integer literal. An Integer is its own key; any other value -- nil, a
   Symbol, a String, 0.5 -- takes a label only where `===` does (1.0 is 1),
   and otherwise `miss`, a value no label has. Reading it through
   sp_poly_to_i made nil, "0" and 0.5 all `when 0`. */
static SP_O0_INLINE sp_int sp_poly_case_int_key(sp_RbVal v, const sp_int *lbl, int n, sp_int miss) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  for (int i = 0; i < n; i++) if (sp_poly_eq(v, sp_box_int(lbl[i]))) return lbl[i];
  return miss;
}
sp_int sp_poly_length(sp_RbVal v);   /* lib/sp_poly_cold.c */
sp_bool sp_OpenStruct_eq(sp_OpenStruct *a, sp_OpenStruct *b);   /* defined with OpenStruct below */
sp_RbVal sp_poly_hash_probe(sp_RbVal h, sp_RbVal k, sp_bool *found);
static SP_INLINE sp_RbVal sp_poly_hash_get_pair_val(sp_RbVal h, sp_RbVal key, sp_bool *found) {
  return sp_poly_hash_probe(h, key, found);
}
SP_NORETURN SP_COLD static void sp_raise_poly_nomethod(const char *m, sp_RbVal v);  /* fwd */
SP_NORETURN SP_COLD static void sp_raise_poly_nomethod0(const char *m, sp_RbVal v);  /* fwd */
/* A collection method reached through a boxed receiver that is nil, a number
   or a boolean: none of those classes define it, and the helpers that answered
   as though nil were an empty collection (`nil[0]` nil, `nil.empty?` true,
   `nil.sum` 0, `nil["k"] = 1` absorbed) let a chain carry on past the point
   CRuby stops at with NoMethodError (#4485). A String or Symbol is let
   through: the helper's own arms decide for those. Answers the receiver so a
   call site can wrap its receiver expression in place. */
/* A boxed builtin whose class has neither #size nor #length (Time, Regexp,
   Proc, Method, Exception, Thread, Mutex, Random, Rational, Complex, ...).
   sp_poly_length reads any object it has no arm for as 0, so `v.size` on a
   boxed Time answered 0 where CRuby raises NoMethodError. */
static SP_INLINE int sp_poly_sizeless_builtin(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ) return 0;
  switch (v.cls_id) {
    case SP_BUILTIN_PROC: case SP_BUILTIN_CURRY: case SP_BUILTIN_METHOD: case SP_BUILTIN_TIME:
    case SP_BUILTIN_REGEX: case SP_BUILTIN_EXCEPTION: case SP_BUILTIN_THREAD: case SP_BUILTIN_MUTEX:
    case SP_BUILTIN_CONDVAR: case SP_BUILTIN_FIBER: case SP_BUILTIN_RANDOM: case SP_BUILTIN_COMPLEX:
    case SP_BUILTIN_RATIONAL: case SP_BUILTIN_BIG_RATIONAL: case SP_BUILTIN_DIR: case SP_BUILTIN_YIELDER:
    case SP_BUILTIN_PROCESS_STATUS: case SP_BUILTIN_ADDRINFO: case SP_BUILTIN_SOCKOPT:
    case SP_BUILTIN_OBJECT: case SP_BUILTIN_BASIC_OBJECT: case SP_BUILTIN_ARGF:
      return 1;
    default: return 0;
  }
}
static int sp_poly_root_defines(const char *m);   /* defined below */
static SP_INLINE sp_RbVal sp_poly_coll_chk(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_NIL || v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT ||
      v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_BOOL)
    sp_raise_poly_nomethod(m, v);
  /* a Class value has none of these either (its class's own method is
     dispatched before this), except Module#include? and a class's [] (Hash[],
     Array[]), and a name a reopened Object or Kernel defines */
  if (v.tag == SP_TAG_CLASS && strcmp(m, "include?") != 0 && strcmp(m, "[]") != 0 && !sp_poly_root_defines(m))
    sp_raise_poly_nomethod(m, v);
  return v;
}
static SP_O0_INLINE sp_int sp_poly_struct_size(sp_RbVal v);   /* defined below */
/* 1 when a reopened Object, Kernel or BasicObject defines m, one of the
   names a boxed Struct, IO or Symbol lacks (sp_poly_root_lacks_names): its
   own method answers m, so the checks below do not raise for it. */
static SP_O0_INLINE SP_UNUSED int sp_poly_names_have(const char *const *names, const char *m) {
  for (const char *const *n = names; n && *n; n++)
    if (strcmp(*n, m) == 0) return 1;
  return 0;
}
static SP_O0_INLINE SP_UNUSED int sp_poly_root_defines(const char *m) {
  return sp_poly_names_have(sp_poly_root_lacks_names, m);
}
/* `[]` on a boxed value: nil, a number but an Integer, a boolean, a Range
   and a builtin with no #size but a Thread, a Proc or a Method have none,
   and CRuby raises NoMethodError, where the reads answered nil. */
static SP_O0_INLINE sp_RbVal sp_poly_index_chk(sp_RbVal v) {
  sp_poly_coll_chk(v, "[]");
  if (v.tag != SP_TAG_OBJ || sp_poly_root_defines("[]")) return v;
  switch (v.cls_id) {
    case SP_BUILTIN_THREAD: case SP_BUILTIN_PROC: case SP_BUILTIN_CURRY: case SP_BUILTIN_METHOD:
      return v;
    case SP_BUILTIN_RANGE: case SP_BUILTIN_FLOAT_RANGE: case SP_BUILTIN_STR_RANGE:
    case SP_BUILTIN_TIME_RANGE: case SP_BUILTIN_OBJ_RANGE:
      sp_raise_poly_nomethod("[]", v);
      return v;
    default:
      if (sp_poly_sizeless_builtin(v)) sp_raise_poly_nomethod("[]", v);
      return v;
  }
}
/* 1 when a reopened Enumerator or Enumerable defines m (or a method_missing
   that may answer it), an Array name an Enumerator lacks
   (sp_poly_enum_lacks_names): the check below leaves it to the old route. */
static SP_O0_INLINE SP_UNUSED int sp_poly_enum_defines(const char *m) {
  return sp_poly_names_have(sp_poly_enum_lacks_names, m);
}
/* An Enumerable name (count, first, include?, member?) on a boxed value:
   nil, a number, a boolean, and a builtin with no #size that has no #each
   either (all of sp_poly_sizeless_builtin but a Dir and ARGF, which include
   Enumerable) raise NoMethodError. Before, a boxed Time answered its count
   as 0 and include? as false. */
static SP_INLINE sp_RbVal sp_poly_enum_name_chk(sp_RbVal v, const char *m) {
  sp_poly_coll_chk(v, m);
  if (sp_poly_sizeless_builtin(v) && v.cls_id != SP_BUILTIN_DIR && v.cls_id != SP_BUILTIN_ARGF)
    sp_raise_poly_nomethod(m, v);
  /* a Symbol is no Enumerable, and has no include? of its own */
  if (v.tag == SP_TAG_SYM && !sp_poly_root_defines(m)) sp_raise_poly_nomethod(m, v);
  return v;
}
/* A boxed value with none of Enumerable's methods (count, sum): nil, a
   number, a boolean or a Symbol. A String's count and sum are its own. */
static SP_INLINE SP_UNUSED int sp_poly_no_enum(sp_RbVal v) {
  return v.tag == SP_TAG_NIL || v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT ||
         v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_BOOL || v.tag == SP_TAG_SYM;
}
/* An Array method Hash and String lack (last, rotate, sample, join, ...)
   reached through a boxed receiver. The span helpers read any collection as
   its elements, so a Hash answered its [k, v] pairs and a String or Range its
   members where CRuby raises NoMethodError. `range_ok` lets a Range through
   for the names Range defines (last, last(n)). A user object whose class
   defines m is dispatched before this. */
static SP_INLINE sp_RbVal sp_poly_ary_chk(sp_RbVal v, const char *m, int range_ok) {
  sp_poly_coll_chk(v, m);
  /* a builtin with no #size has none of these (Thread#join is its own) */
  if (sp_poly_sizeless_builtin(v) && !(v.cls_id == SP_BUILTIN_THREAD && strcmp(m, "join") == 0))
    sp_raise_poly_nomethod(m, v);
  /* nor has an IO, or a program object whose class does not define m (its
     own m is dispatched before this): the user element read below took a
     Struct's members, or any other object's #each, as its elements.
     values_at is a Struct's own. */
  if (!sp_poly_root_defines(m) &&
      ((v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO) ||
       (strcmp(m, "values_at") == 0 ? sp_poly_is_user_obj(v) && sp_poly_struct_size(v) < 0
                                    : sp_poly_is_user_obj(v) || sp_poly_struct_size(v) >= 0)))
    sp_raise_poly_nomethod(m, v);
  /* an Enumerator has none of these names either: the helper took its
     members, so `e.last` answered like the Array behind it */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && !sp_poly_root_defines(m) &&
      !sp_poly_enum_defines(m)) {
    /* (but an arithmetic sequence has a last of its own) */
    sp_RbVal q;
    if (strcmp(m, "last") == 0 && sp_aseq_boxed_part(v, -1, v, &q)) return v;
    sp_raise_poly_nomethod(m, v);
  }
  if (sp_rbval_is_string(v) || v.tag == SP_TAG_SYM ||
      (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) ||
      (!range_ok && v.tag == SP_TAG_OBJ &&
       (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE ||
        v.cls_id == SP_BUILTIN_FLOAT_RANGE)))
    sp_raise_poly_nomethod(m, v);
  return v;
}
/* `length` on a boxed receiver: nil, a number and a user object have none, and
   sp_poly_length answers 0 for all three -- so `v.length` on a nil read out of
   a hash miss answered 0 instead of raising NoMethodError (#3974). */
static sp_RbVal sp_poly_struct_values(sp_RbVal v);   /* defined below */
static SP_O0_INLINE sp_int sp_poly_arr_len(sp_RbVal a);           /* defined below */
sp_PolyArray *sp_PolyArray_append_all(sp_PolyArray *a, sp_PolyArray *b);  /* defined below */
/* A Struct's size and length are its member count; a program object of any
   other class has neither. -1 when v is no Struct. */
static SP_O0_INLINE sp_int sp_poly_struct_size(sp_RbVal v) { v = sp_arr_res(v);
  /* Process::Tms is a Struct of four members (utime stime cutime cstime) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TMS) return 4;
  if (!sp_poly_is_user_obj(v)) return -1;
  sp_RbVal sv = sp_poly_struct_values(v);
  return (sv.tag == SP_TAG_OBJ && sv.v.p && sp_poly_is_array_kind(sv.cls_id)) ? sp_poly_arr_len(sv) : -1;
}
/* A boxed value with no #empty?: a program object (its own empty? is
   dispatched before this), a builtin with no length, a Process::Tms (a
   Struct), a Range of any kind, or a Class (a class value sent `empty?`
   by name read its length, 0, and answered true where CRuby raises). */
static SP_INLINE SP_UNUSED int sp_poly_no_empty(sp_RbVal v) {
  return v.tag == SP_TAG_CLASS || sp_poly_is_user_obj(v) || sp_poly_sizeless_builtin(v) ||
         (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_TMS || (v.cls_id == SP_BUILTIN_IO && !sp_poly_root_defines("empty?")) || v.cls_id == SP_BUILTIN_RANGE ||
                                  v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE ||
                                  v.cls_id == SP_BUILTIN_TIME_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE));
}
sp_int sp_poly_length_m(sp_RbVal v);
/* `size` on a boxed receiver: a collection answers its length, but an Integer
   answers the bytes of its machine representation, which sp_poly_length has no
   arm for and reported as 0. nil and a user object have no size at all. */
sp_int sp_File_size(sp_File *f);
sp_int sp_File_truncate(sp_File *f, sp_int n);
/* A boxed handle: File#size and #truncate are File's, not IO's, and the
   class is decided at run time by how the handle was opened (is_file) --
   a File out of a Hash that also holds the standard streams answers as a
   File, a pipe end or IO.for_fd out of the same Hash raises CRuby's
   NoMethodError. A nil `n` is the blockless #truncate, which CRuby
   answers with the arity error for a File. */
/* a boxed File::Stat: the handle a stat or lstat made */
sp_oint sp_stat_size(sp_File *f);
sp_int sp_stat_pred(sp_File *f, sp_int kind);
static SP_O0_INLINE sp_bool sp_poly_io_is_stat(sp_RbVal v) {
  sp_File *f = v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO ? (sp_File *)v.v.p : NULL;
  return f && f->mode && (strcmp(f->mode, "stat") == 0 || strcmp(f->mode, "lstat") == 0);
}
/* New Stat-only accessors must not leak through the shared TY_IO handle type. */
static SP_INLINE sp_File *sp_stat_extended_recv(sp_File *f, const char *name) {
  sp_RbVal v = sp_box_obj(f, SP_BUILTIN_IO);
  if (!sp_poly_io_is_stat(v)) sp_raise_poly_nomethod(name, v);
  return f;
}
static SP_O0_INLINE sp_bool sp_poly_io_owns(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p && ((sp_File *)v.v.p)->is_file;
}
/* each_line / each_char / each_byte with a block, no argument, on a boxed
   IO (kind 0, 1, 2): each line, character or byte read to the end, handed to
   the block; answers the IO (sp_poly_cold.c) */
sp_RbVal sp_poly_io_each(sp_RbVal v, int kind, struct sp_Proc *blk);
static SP_O0_INLINE sp_RbVal sp_poly_io_truncate(sp_RbVal v, sp_oint n) {
  if (!sp_poly_io_owns(v)) sp_raise_poly_nomethod("truncate", v);
  if (n.nil) sp_raise_cls("ArgumentError", "wrong number of arguments (given 0, expected 1)");
  return sp_box_int(sp_File_truncate((sp_File *)v.v.p, n.v));
}
sp_RbVal sp_Enumerator_size_p(void *e);   /* lib/sp_cold.c; sp_Enumerator is declared further down */
void sp_enum_index_search_each_raise(void *e);   /* lib/sp_cold.c: raise for a boxed index search's each */
/* A typed MatchData reads a boxed selector by name or coerces its index. */
static SP_O0_INLINE const char *sp_MatchData_aref_poly(sp_MatchData *m, sp_RbVal k) {
  if (k.tag == SP_TAG_SYM) return sp_MatchData_aref_name(m, sp_sym_to_s((sp_sym)k.v.i));
  if (sp_rbval_is_string(k)) return sp_MatchData_aref_name(m, sp_rbval_string_bytes(k));
  SP_GC_ROOT(m);
  return sp_MatchData_aref(m, sp_poly_arg_int_chk(k));
}
/* ...and one that may be a Range, boxed: the groups the Range selects as an
   Array (sp_poly_cold.c) */
sp_RbVal sp_MatchData_aref_poly_v(sp_MatchData *m, sp_RbVal k);
sp_oint sp_MatchData_bytebegin_poly(sp_MatchData *m, sp_RbVal k);
sp_oint sp_MatchData_begin_poly(sp_MatchData *m, sp_RbVal k);
sp_oint sp_MatchData_end_poly(sp_MatchData *m, sp_RbVal k);
sp_IntArray *sp_MatchData_offset_poly(sp_MatchData *m, sp_RbVal k);
sp_RbVal sp_MatchData_match_length_poly(sp_MatchData *m, sp_RbVal k);
sp_oint sp_MatchData_byteend_poly(sp_MatchData *m, sp_RbVal k);
sp_IntArray *sp_MatchData_byteoffset_poly(sp_MatchData *m, sp_RbVal k);
const char *sp_MatchData_match_poly(sp_MatchData *m, sp_RbVal k);
sp_RbVal sp_poly_tilde(sp_RbVal v, sp_RbVal lastline);
sp_PolyArray *sp_poly_deconstruct_call(sp_RbVal v);
/* Append the groups a Range selects, from either a native or a boxed selector. */
void sp_MatchData_values_at_range(sp_PolyArray *out, sp_MatchData *m, sp_Range range);
/* MatchData#values_at's one boxed argument, a Range or a group, pushed onto
   out (sp_poly_cold.c) */
void sp_MatchData_values_at_push(sp_PolyArray *out, sp_MatchData *m, sp_RbVal k);
/* A boxed MatchData's group, by index or by name, boxed: a group that did
   not take part in the match is nil. */
sp_RbVal sp_poly_md_group(sp_MatchData *m, sp_RbVal k);
/* A boxed Integer Range's size or count as an Integer: a beginless one
   cannot be iterated (CRuby's TypeError), and an endless one's is Infinity,
   which an Integer answer cannot hold: said so, where its open bound
   read as a count. */
static SP_O0_INLINE sp_int sp_poly_range_count_ck(sp_Range r, const char *m) {
  if (r.nobeg) sp_raise_cls("TypeError", "can't iterate from NilClass");
  if (r.noend)
    sp_raise_cls("NotImplementedError", sp_sprintf("Range#%s of an endless Range is Infinity, which spinel answers only where the range's kind is known", m));
  return sp_range_count_ck(r, m);
}
/* #size on a boxed receiver: a count, or nil for the receivers whose size is
   none (an Enumerator without one, a String Range) */
sp_int sp_poly_size_n(sp_RbVal v, sp_bool *none);
static SP_O0_INLINE sp_oint sp_poly_size(sp_RbVal v) { sp_bool none = FALSE; sp_int n = sp_poly_size_n(v, &none); return none ? sp_oint_nil() : sp_oint_of(n); }
/* ...boxed, where it may be Infinity: an endless Integer Range's, or an
   Enumerator's own size (nil, an Integer, Infinity or a Bignum) */
sp_RbVal sp_poly_size_v(sp_RbVal v);
/* #count boxed the same way: a beginless or endless Integer Range counts
   Infinity */
sp_RbVal sp_poly_count_v(sp_RbVal v);
sp_int sp_poly_size_n(sp_RbVal v, sp_bool *none);
sp_bool sp_poly_hash_subset(sp_RbVal a, sp_RbVal b, int strict);
/* Hash#< (rel 0), #<= (1), #> (2), #>= (3) on a boxed Hash: the subset and
   superset tests; the argument converts with to_hash: a program object
   through its own #to_hash (sp_kw_splat_conv, which judges the answer),
   and another kind of argument is CRuby's TypeError */
sp_RbVal sp_kw_splat_conv(sp_RbVal v, int user_ok);
static SP_O0_INLINE SP_UNUSED sp_bool sp_poly_hash_rel(sp_RbVal a, sp_RbVal b, int rel) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  if (sp_poly_is_user_obj(b) && b.v.p) b = sp_kw_splat_conv(b, 0);
  if (!(b.tag == SP_TAG_OBJ && b.v.p && sp_poly_is_hash_kind(b.cls_id)))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", b.tag == SP_TAG_NIL ? "nil" : sp_poly_class_name(b)));
  return rel < 2 ? sp_poly_hash_subset(a, b, rel == 0) : sp_poly_hash_subset(b, a, rel == 2);
}
/* A poly RECEIVER for a String method. The program named a String method, so a
   receiver that is not a string is CRuby's NoMethodError -- where the #to_s
   rendering answered it instead and `obj.upcase` returned "#<BARE:0X...>" in
   silence. Implicit conversion does NOT apply here: an object defining #to_str
   is still NoMethodError, because the protocol converts an ARGUMENT into a
   String slot and never rescues a receiver (CRuby raises for `Pathname#upcase`
   even though Pathname defines #to_str). */
/* The receivers a boxed String face accepts (sp_poly_recv_s's own test): the
   generated code asks it ahead of a zero-argument face call, so a receiver it
   rejects raises with the call's empty argument list. */
static inline int sp_poly_face_str_ok(sp_RbVal v) { return sp_rbval_is_string(v); }
static inline sp_String *sp_poly_recv_strbuf(sp_RbVal v, const char *meth) {
  if (!sp_poly_face_str_ok(v)) sp_raise_poly_nomethod(meth, v);
  return (sp_String *)v.v.p;
}
static SP_O0_INLINE const char *sp_poly_recv_s(sp_RbVal v, const char *meth) {
  const char *bytes = sp_String_cstr(sp_poly_recv_strbuf(v, meth));
  return bytes ? bytes : sp_str_empty;
}
/* casecmp / casecmp? (`q`) on a boxed receiver. A Symbol compares with a
   Symbol and a String with a String (or an operand answering #to_str), as the
   typed forms do; any other operand answers nil, and a receiver that is
   neither raises NoMethodError. */
sp_RbVal sp_poly_casecmp(sp_RbVal v, sp_RbVal o, int q);
/* ...as the receiver of a String mutator. A shared handle hands out its own
   bytes, which a mutator such as setbyte writes in place, and its frozen flag
   is on the handle, not in the bytes: a frozen one refuses here, before the
   write, or the write landed and only the write-back raised. */
static SP_O0_INLINE const char *sp_poly_recv_s_mut(sp_RbVal v, const char *meth) {
  if (sp_rbval_is_string(v) && sp_String_is_frozen((sp_String *)v.v.p))
    sp_raise_frozen_str(sp_String_cstr((sp_String *)v.v.p));
  return sp_poly_recv_s(v, meth);
}

/* Encoding#ascii_compatible? / Encoding#dummy? on a boxed Encoding (the
   SP_TAG_ENCODING box carries the canonical name): CRuby's answers by name
   (sp_enc_ascii_compat, sp_enc_dummy, lib/sp_cold.c). cgi's pure-Ruby
   escapeHTML asks the first of its String's encoding. Anything but an
   Encoding is NoMethodError. */
static SP_O0_INLINE sp_bool sp_poly_enc_pred(sp_RbVal v, const char *meth) {
  if (v.tag != SP_TAG_ENCODING) { sp_raise_nomethod(sp_nomethod_msg(meth, v)); return FALSE; }
  const char *n = v.v.s ? v.v.s : "";
  return meth[0] == 'd' ? sp_enc_dummy(n) != 0 : sp_enc_ascii_compat(n) != 0;
}
static SP_O0_INLINE sp_RbVal sp_re_encoding_box(void *pat) {
  int k = sp_re_encoding_kind(pat);
  return sp_box_encoding(k == 4 ? sp_encoding_windows_31j()
                         : k == 3 ? sp_encoding_euc_jp()
                         : k == 2 ? sp_encoding_binary()
                         : k == 1 ? sp_encoding_utf8()
                         : sp_encoding_us_ascii());
}
/* String#encoding / Symbol#encoding / Regexp#encoding on a boxed receiver: a
   Symbol is US-ASCII when its name is all ASCII and UTF-8 otherwise, as the
   typed Symbol arm answers; a Regexp answers its compiled encoding; a String
   is ASCII-8BIT or UTF-8; anything else raises NoMethodError. */
static SP_O0_INLINE sp_RbVal sp_poly_encoding(sp_RbVal v) {
  if (v.tag == SP_TAG_SYM) {
    for (const char *p = sp_sym_to_s((sp_sym)v.v.i); *p; p++)
      if ((unsigned char)*p >= 0x80) return sp_box_encoding(sp_encoding_utf8());
    return sp_box_encoding(sp_encoding_us_ascii());
  }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_REGEX && v.v.p)
    return sp_re_encoding_box(v.v.p);
  return sp_box_encoding(sp_str_is_binary(sp_poly_recv_s(v, "encoding")) ? sp_encoding_binary() : sp_encoding_utf8());
}

/* Encoding.compatible?(a, b): the encoding a concatenation of the two would
   take, or nil, by CRuby's enc_compatible_latter over the operands spinel
   has: a String (its bytes decide, 7-bit or not, empty or not), a Symbol
   (US-ASCII when its name is all ASCII, UTF-8 otherwise), a Regexp (its
   compiled encoding) and an Encoding; anything else answers nil. Every
   encoding here is ASCII-compatible. The String operand is read first for
   its coderange whichever side it is on, while each encoding keeps its
   side, as CRuby's does. */
/* The encoding of a Symbol's whole name: US-ASCII when every byte is ASCII,
   UTF-8 otherwise. The name is read by its length, so a NUL inside it ends
   nothing (`:"a\0é"` is UTF-8). */
static SP_O0_INLINE const char *sp_sym_name_encoding(sp_sym id) {
  const char *s = sp_sym_to_s(id);
  size_t n = sp_str_byte_len(s);
  for (size_t i = 0; i < n; i++) if ((unsigned char)s[i] >= 0x80) return sp_encoding_utf8().name;
  return sp_encoding_us_ascii().name;
}
/* An encoding that is not ASCII-compatible (the UTF-16 and UTF-32 families,
   UTF-7, the ISO-2022-JP family, CP50220/1, IBM037: Encoding.find hands them
   all out) concatenates with no other encoding's operand */
static SP_O0_INLINE int sp_enc_name_ascii_compat(const char *n) { return sp_enc_ascii_compat(n); }
static SP_O0_INLINE const char *sp_enc_compat_name(sp_RbVal v, int *isstr) {
  *isstr = 0;
  if (v.tag == SP_TAG_ENCODING) return v.v.s;
  if (v.tag == SP_TAG_SYM) return sp_sym_name_encoding((sp_sym)v.v.i);
  if (sp_rbval_is_string(v)) { *isstr = 1; const char *s = sp_rbval_string_bytes(v); return sp_str_is_binary(s ? s : sp_str_empty) ? sp_encoding_binary().name : sp_encoding_utf8().name; }
  if (v.tag == SP_TAG_SYM || (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_REGEX && v.v.p)) {
    sp_RbVal e = sp_poly_encoding(v);
    return e.tag == SP_TAG_ENCODING ? e.v.s : NULL;
  }
  return NULL;
}
sp_RbVal sp_encoding_compatible(sp_RbVal o1, sp_RbVal o2);

static SP_O0_INLINE sp_RbVal sp_poly_case_conv(sp_RbVal v, const char *(*fn)(const char *), const char *meth) {
  if (v.tag == SP_TAG_SYM && sp_sym_name_fn && sp_json_sym_intern_fn)
    return sp_box_sym(sp_json_sym_intern_fn(fn(sp_sym_name_fn((sp_sym)v.v.i))));
  return sp_box_str_new(fn(sp_poly_recv_s(v, meth)));
}
/* The options of String#upcase / downcase / capitalize / swapcase and their
   `!` forms, and Symbol's, checked as CRuby's check_case_options does before
   it maps (or checks frozen): :ascii alone, :turkic and :lithuanian alone or
   together, :fold for downcasing only; `down` is 1 for downcase. */
static SP_O0_INLINE const char *sp_case_opt_name(sp_RbVal v) {
  return v.tag == SP_TAG_SYM && sp_sym_name_fn ? sp_sym_name_fn((sp_sym)v.v.i) : NULL;
}
/* A valid option this check lets through maps with the full Unicode tables
   (only a literal :ascii picks the ASCII mapping, and never reaches here):
   that is the answer CRuby gives for :lithuanian, for :turkic only without
   an `i` or `I`, and for the others only on ASCII text. Anything else is
   refused, not mapped differently. */
SP_COLD void sp_case_opts_unmapped(sp_RbVal recv, int turkic, const char *opt);
/* the one option is :fold (downcase's full case folding) */
static SP_O0_INLINE SP_UNUSED int sp_case_opts_is_fold(sp_RbVal o) {
  const char *a = sp_case_opt_name(o);
  return a && strcmp(a, "fold") == 0;
}
static SP_O0_INLINE int sp_case_opts_is_turkic(sp_int argc, const sp_RbVal *o) {
  if (argc < 1 || argc > 2) return 0;
  const char *a = sp_case_opt_name(o[0]);
  if (!a) return 0;
  if (argc == 1) return strcmp(a, "turkic") == 0;
  const char *b = sp_case_opt_name(o[1]);
  return b && ((strcmp(a, "turkic") == 0 && strcmp(b, "lithuanian") == 0) ||
               (strcmp(a, "lithuanian") == 0 && strcmp(b, "turkic") == 0));
}
SP_COLD void sp_case_opts_check(sp_int argc, const sp_RbVal *o, int down, sp_RbVal recv);
static SP_O0_INLINE sp_bool sp_poly_numeric_p(sp_RbVal v) { return v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT || v.tag == SP_TAG_BIGINT; }
/* Display form of a value in a `can't convert %s into ...` TypeError:
   nil/true/false render lowercase, everything else by class name (CRuby). */
const char *sp_convert_src_name(sp_RbVal v);
/* Kernel#Integer / Kernel#Float: STRICT coercion. Unlike the lenient
   sp_poly_to_i / sp_poly_to_f (which treat nil as 0 for `nil.to_i`), these
   raise TypeError on nil / a non-numeric object and ArgumentError on an
   unparseable String, matching CRuby's conversion methods. */
sp_int sp_poly_Integer(sp_RbVal v);
sp_float sp_poly_Float(sp_RbVal v);
/* A Numeric of the program's own as the Float its #to_f answers, as
   rb_to_float asks it to (the generated bridge's row 4 answers only for such
   a class): 0 for any other value. */
static SP_O0_INLINE int sp_poly_numeric_obj_f(sp_RbVal v, sp_float *f) {
  if (!sp_poly_is_user_obj(v) || !v.v.p || !sp_obj_conv_fn) return 0;
  SP_GC_ROOT_RBVAL(v);   /* across the user #to_f */
  sp_RbVal r = sp_box_nil();
  if (!sp_obj_conv_fn((int)v.cls_id, v.v.p, 4, &r) || r.tag != SP_TAG_FLT) return 0;
  *f = r.v.f;
  return 1;
}
/* Coerce a value to a C double for a Math.<fn> argument. Math accepts only a
   real Numeric (no String parsing, unlike Kernel#Float), so nil / String /
   any non-numeric raises TypeError -- where the lenient sp_poly_to_f coerced
   nil to 0.0 and a String cast was a C compile error. */
sp_float sp_num_to_f(sp_RbVal v);
/* Math.log, .log2, .log10 and .log(x, base) of a value that may be a Bignum */
sp_float sp_poly_math_log(sp_RbVal v);
sp_float sp_poly_math_log2(sp_RbVal v);
sp_float sp_poly_math_log10(sp_RbVal v);
sp_float sp_poly_math_log_base(sp_RbVal v, sp_RbVal base);
/* Math.sqrt of a boxed value: a Complex returns a Complex (rb_math_sqrt) */
static inline sp_RbVal sp_poly_math_sqrt(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) return sp_box_complex(sp_complex_math_sqrt(sp_poly_as_complex(v)));
  return sp_box_float(sp_math_sqrt(sp_num_to_f(v)));
}
/* Exception introspection staging: the runtime raisers stage the receiver /
   key / carried value here just before raising, and sp_raise_cls materializes
   a carried exception exposing them via #receiver / #key / #tag / #reason /
   #exit_value / #value / #args (#2753-#2756, #2770). Cleared on every raise.
   The bridges are extern so the cold lib TUs (frozen-string, nil-receiver
   raisers) can stage too. */
#ifdef SPINEL_EXT_HOST
extern SP_TLS sp_RbVal sp_pending_exc_recv, sp_pending_exc_key, sp_pending_exc_val;
#else
SP_TLS sp_RbVal sp_pending_exc_recv, sp_pending_exc_key, sp_pending_exc_val;
#endif
#ifdef SPINEL_EXT_HOST
extern SP_TLS unsigned char sp_pending_exc_flags;
#else
SP_TLS unsigned char sp_pending_exc_flags = 0;
#endif
/* Signal.trap state (defined with the Signal machinery below; declared here
   so the GC mark hook can keep installed proc handlers live). */
struct sp_Proc;
#ifdef SPINEL_EXT_HOST
extern const char *sp_trap_state[SP_SIG_MAX];
#else
const char *sp_trap_state[SP_SIG_MAX];
#endif
#ifdef SPINEL_EXT_HOST
extern struct sp_Proc *sp_trap_proc[SP_SIG_MAX];
#else
struct sp_Proc *sp_trap_proc[SP_SIG_MAX];
#endif
/* The stagers: lib/sp_exc.c, beside the raise that reads what they stage */
SP_COLD void sp_exc_stage_recv(sp_RbVal v);
SP_COLD void sp_exc_stage_key(sp_RbVal v);
/* NameError#name, staged as its text (a C literal, which the collector
   never sees) and interned when the carried exception is built */
#ifdef SPINEL_EXT_HOST
extern SP_TLS const char *sp_pending_exc_name;
#else
SP_TLS const char *sp_pending_exc_name;
#endif
SP_COLD void sp_exc_stage_name(const char *nm);
SP_COLD void sp_exc_stage_name_str(const char *nm);
SP_COLD void sp_exc_stage_val(sp_RbVal v);
/* frozen-Hash raise carrying the receiver (identity-preserving) (#3119), and
   naming it as CRuby's message does: "can't modify frozen Hash: {k: 1}" */
SP_COLD void sp_raise_frozen_obj(sp_RbVal v, const char *what);
sp_RbVal sp_reopen_ahead(sp_RbVal v, const char *cls, sp_RbVal mark);   /* lib/sp_poly_cold.c */
sp_bool sp_feat_base_same(sp_RbVal base, sp_RbVal given, const char *hook);   /* lib/sp_poly_cold.c */
static SP_O0_INLINE SP_NOINLINE SP_COLD void sp_raise_frozen_hash_at(void *h, int cls_id) {
  sp_raise_frozen_obj(sp_box_obj(h, cls_id), (&("\xff" "can't modify frozen Hash")[1]));
}
/* Builtin boxed Hash mutators check before lookup, layout checks or writes. */
static SP_INLINE void sp_poly_hash_check_mutable(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id) && sp_gc_is_frozen(v.v.p))
    sp_raise_frozen_hash_at(v.v.p, v.cls_id);
}
/* Numeric queries / rounding on a poly value: dispatch on the runtime tag the
   way CRuby dispatches on the class. A tag whose class does not define the
   method raises CRuby's NoMethodError (e.g. `1.nan?`, `"x".abs`). */
SP_NORETURN SP_COLD static void sp_raise_poly_nomethod(const char *m, sp_RbVal v) {
  sp_raise_cls("NoMethodError", sp_nomethod_msg(m, v));
}
/* The receiver of a boxed `=~` or `!~`: a number, a boolean or another builtin object has no =~ (Object#=~ is
   gone, and Object#!~ calls =~), so only a String, a Symbol, a Regexp, nil and a program's object pass */
static SP_UNUSED void sp_poly_match_recv_chk(sp_RbVal a) {
  if (a.tag == SP_TAG_INT || a.tag == SP_TAG_FLT || a.tag == SP_TAG_BIGINT || a.tag == SP_TAG_BOOL ||
      (a.tag == SP_TAG_OBJ && a.cls_id < 0 && a.cls_id != SP_BUILTIN_REGEX && !sp_rbval_is_string(a)))
    sp_raise_poly_nomethod("=~", a);
}
/* ...for a method called with no argument (`x.size` on a boxed nil): the
   NoMethodError's receiver is the value and its args an empty list, as the
   typed nil receiver's (sp_nil_recv) */
SP_COLD const char *sp_nomethod_msg_args(const char *m, sp_RbVal v, sp_int n, sp_RbVal *args);
SP_NORETURN SP_COLD static void sp_raise_poly_nomethod0(const char *m, sp_RbVal v) {
  sp_raise_cls("NoMethodError", sp_nomethod_msg_args(m, v, 0, NULL));
}
/* An Enumerable method (sum, inject) given arguments on a boxed Object.new
   or BasicObject.new with no elements of its own: Object has no such
   method, CRuby's NoMethodError with the call's arguments, raised before an
   argument is converted. Answers v. The same for another builtin with no
   #each (a Time, a Proc: sp_poly_sizeless_builtin but a Dir and ARGF,
   which include Enumerable). */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_plain_obj_enum_chk(sp_RbVal v, const char *m, sp_int n, sp_RbVal *args) {
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_OBJECT || v.cls_id == SP_BUILTIN_BASIC_OBJECT)) {
    if (!(v.v.p && ((sp_Object *)v.v.p)->singleton_to_a))
      sp_raise_cls("NoMethodError", sp_nomethod_msg_args(m, v, n, args));
  }
  else if (sp_poly_sizeless_builtin(v) && v.cls_id != SP_BUILTIN_DIR && v.cls_id != SP_BUILTIN_ARGF)
    sp_raise_cls("NoMethodError", sp_nomethod_msg_args(m, v, n, args));
  return v;
}
/* ...whether a boxed value that is a bare Object.new or BasicObject.new lacks
   m, which no class of the program defines: the call with arguments raises
   naming them, ahead of the builtin's helper, which has no list to name */
SP_COLD int sp_poly_plain_obj_misses(sp_RbVal v, const char *m);
static SP_INLINE int sp_poly_plain_obj_miss(sp_RbVal v, const char *m) {
  return v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_OBJECT || v.cls_id == SP_BUILTIN_BASIC_OBJECT) &&
         sp_poly_plain_obj_misses(v, m);
}
/* ...and its raise, naming the n arguments: it does not return */
SP_NORETURN SP_COLD SP_NOINLINE static SP_UNUSED void sp_poly_plain_obj_raise(const char *m, sp_RbVal v, sp_int n, sp_RbVal *args) {
  sp_raise_nomethod(sp_nomethod_msg_args(m, v, n, args));
  abort();
}
/* CRuby-shaped NoMethodError text for an unresolved call on a runtime value:
   nil/true/false read as themselves, a class or module as "class <Name>" or
   "module <Name>", anything else as "an instance of <Class>". Only builds the
   message -- the caller keeps the recognizable sp_raise_nomethod(...) form
   the coercion paths key on. */
/* The methods Kernel defines private (sp_kernel_private.h): sent to an explicit
   receiver that does not define them itself they are "private method
   'select' called for ...", not "undefined method". */
static SP_O0_INLINE int sp_nomethod_kernel_private(const char *m) {
#define X(n) if (!strcmp(m, n)) return 1;
  SP_KERNEL_PRIVATE(X)
#undef X
  return 0;
}
const char *sp_nomethod_instance_desc(sp_RbVal v);
const char *sp_nomethod_class_text(sp_RbVal v);
const char *sp_nomethod_own_name_msg(const char *head, sp_RbVal v);
const char *sp_stage_recv_args_own_name(const char *head, sp_RbVal cls, sp_RbVal recv, sp_int n, sp_RbVal *args);
/* How a NoMethodError's text names its receiver v: nil, true, false, main,
   "class X" / "module X", or "an instance of X". A class is named by what its
   own class method name answers, as CRuby asks it (sp_nomethod_class_text). */
SP_COLD static const char *sp_nomethod_recv_desc(sp_RbVal v) {
  return (v.tag == SP_TAG_NIL) ? "nil"
       : (v.tag == SP_TAG_BOOL) ? (v.v.i ? "true" : "false")
       : (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJECT && v.v.p && v.v.p == sp_main_obj) ? "main"
       : (v.tag == SP_TAG_CLASS)
         ? sp_str_concat(strcmp(sp_poly_class_name(v), "Module") ? SPL("class ") : SPL("module "),
                         sp_nomethod_class_text(v))
       : sp_nomethod_instance_desc(v);
}
SP_COLD static const char *sp_nomethod_msg(const char *m, sp_RbVal v) {
  sp_exc_stage_recv(v);
  /* NoMethodError#args: a helper's call with no argument list of its own staged raises with the empty list, as
     CRuby's failed call does (sp_nomethod_msg_args stages the call's arguments ahead of this) */
  if (!(sp_pending_exc_flags & 2)) sp_exc_stage_key(sp_box_poly_array(sp_PolyArray_new()));
  const char *d = sp_nomethod_recv_desc(v);
  /* (a BasicObject has no Kernel: its names are undefined there) */
  int basic = v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_BASIC_OBJECT;
  if (!basic && sp_nomethod_kernel_private(m)) return sp_sprintf("private method '%s' called for %s", m, d);
  return sp_sprintf("undefined method '%s' for %s", m, d);
}
/* The NoMethodError of a call of method m that a `private :m` word of the program closed, on receiver v with arguments a */
SP_NORETURN SP_COLD static void sp_raise_private_call(const char *m, sp_RbVal v, sp_PolyArray *a) {
  sp_exc_stage_recv(v);
  if (a) { sp_pending_exc_key = sp_box_poly_array(a); sp_pending_exc_flags |= 2; }
  sp_raise_nomethod(sp_sprintf("private method '%s' called for %s", m, sp_nomethod_recv_desc(v)));
  abort();
}
SP_NORETURN void sp_raise_singleton_alias_absent(sp_int cls, const char *name, const char *owner);
/* The NameError of `recv.method(:m)` where the receiver has no such method:
   CRuby names the receiver's class ("undefined method 'm' for class
   'NilClass'"), where a call's NoMethodError describes the receiver. */
SP_COLD const char *sp_nomethod_class_msg(const char *m, sp_RbVal v);
/* The NoMethodError of a call on nil, as sp_raise_nomethod(sp_nomethod_msg(m,
   nil)) raises it (the receiver staged, a Kernel private name spelled as
   one); it does not return, so the C compiler takes a nil test's raise as
   leaving and keeps nothing alive across it. */
SP_COLD const char *sp_nomethod_msg_args(const char *m, sp_RbVal v, sp_int n, sp_RbVal *args);
SP_COLD const char *sp_reduce_missing_op_msg(sp_sym id, sp_RbVal recv, sp_RbVal arg);
SP_NORETURN SP_COLD SP_NOINLINE static void sp_nil_recv_raise(const char *m) {
  sp_raise_nomethod(sp_nomethod_msg_args(m, sp_box_nil(), 0, NULL));
  abort();
}
/* ...naming the call's n arguments (NoMethodError#args) */
SP_NORETURN SP_COLD SP_NOINLINE static SP_UNUSED void sp_nil_recv_raise_args(const char *m, sp_int n, sp_RbVal *args) {
  sp_raise_nomethod(sp_nomethod_msg_args(m, sp_box_nil(), n, args));
  abort();
}
/* #succ / #next on a boxed receiver. Every kind that answers them has its own
   answer: an Integer counts up, a String or Symbol takes the succ sequence,
   and an Enumerator pulls its next value (#next only). Routing all of them
   through the string succ answered "" for an Enumerator and a string for an
   Integer (#3843). */
sp_RbVal sp_enum_next_boxed(sp_RbVal v);      /* defined below, after sp_enum.h */
static SP_O0_INLINE sp_RbVal sp_poly_succ_m(sp_RbVal v, sp_bool allow_enum) {
  if (v.tag == SP_TAG_INT) return SP_POLY_INT_OP(add, v.v.i, (sp_int)1);
  if (v.tag == SP_TAG_BIGINT) return sp_box_bigint(sp_bigint_add((sp_Bigint *)v.v.p,
                                                                 sp_bigint_new_int(1)));
  if (sp_rbval_is_string(v)) return sp_box_str_new(sp_str_succ(sp_rbval_string_bytes(v)));
  if (v.tag == SP_TAG_SYM && sp_sym_name_fn && sp_json_sym_intern_fn)
    return sp_box_sym(sp_json_sym_intern_fn(sp_str_succ(sp_sym_name_fn((sp_sym)v.v.i))));
  if (allow_enum && v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)
    return sp_enum_next_boxed(v);
  sp_raise_nomethod(sp_nomethod_msg(allow_enum ? "next" : "succ", v));
  return sp_box_nil();
}
/* An EXPLICIT `.to_i` on a boxed receiver, as opposed to a slot that WANTS an
   Integer: the program asked for the method by name, so a user object whose
   class does not define it is CRuby's NoMethodError -- not the implicit
   conversion protocol's TypeError, which sp_poly_to_i raises for the slot
   case. A class that does define #to_i never reaches here (poly dispatch gives
   it its own arm), and a builtin receiver carries a negative cls_id. */
sp_int sp_poly_to_i_meth(sp_RbVal v);

/* Like sp_nomethod_msg, but also stages the failed call's argument list for
   NoMethodError#args (#2837). */
SP_COLD const char *sp_nomethod_msg_args(const char *m, sp_RbVal v, sp_int n, sp_RbVal *args);
/* The statically-typed gate arms keep their literal message; this stages the
   argument list beside it. */
SP_COLD const char *sp_stage_args_msg(const char *msg, sp_int n, sp_RbVal *args);
/* Like sp_stage_args_msg but also stages the receiver for NoMethodError#receiver
   when the gate arm knows the receiver value at compile time (#3068). */
SP_COLD static const char *sp_stage_recv_args_msg(const char *msg, sp_RbVal recv, sp_int n, sp_RbVal *args) {
  sp_exc_stage_recv(recv);
  return sp_stage_args_msg(msg, n, args);
}
SP_COLD static const char *sp_stage_recv_msg(const char *msg, sp_RbVal recv) {
  sp_exc_stage_recv(recv);
  return msg;
}

/* floor/ceil/round/truncate on a non-finite Float: casting NaN/Inf to an
   integer is C UB; CRuby raises FloatDomainError naming the value. */
static inline void sp_poly_flo_domain_ck(sp_float f) {
  if (!isfinite(f)) sp_raise_cls("FloatDomainError", isnan(f) ? "NaN" : f > 0 ? "Infinity" : "-Infinity");
}
/* A finite Float whose integer value escapes int64, on its way into a slot
   that holds sp_int. The cast alone is C UB, and not the harmless kind: at
   -O0 it saturated to INT64_MAX, and from -O1 the optimizer took the UB as a
   promise and deleted the statement around it, so `p (2.0**70).floor` printed
   nothing at all. Until the promotion plan covers statically-int results
   (#2024), raise -- the same RangeError Float#to_i already raises. */
/* A finite Float's integer value as an Integer, for a slot that is already
   BOXED: inline where it fits sp_int, a Bignum where it does not. Answering
   the wide value costs nothing here, so sp_float_fit_i's RangeError is left
   to the sp_int slots that have no room for it (#4688). */
static SP_O0_INLINE sp_RbVal sp_box_f_to_int(sp_float v) {
  /* NaN and the infinities have no integer value at any width: CRuby's
     FloatDomainError, named as it names it. The helper checks rather than
     the callers, since frexp on an infinity would hand back a number. */
  if (!isfinite(v))
    sp_raise_cls("FloatDomainError", isnan(v) ? "NaN" : v > 0 ? "Infinity" : "-Infinity");
  /* the same bound sp_float_fit_i uses, exact at either sp_int width */
  if (v < -(sp_float)INTPTR_MIN && v >= (sp_float)INTPTR_MIN) return sp_box_int((sp_int)v);
  return sp_box_bigint(sp_bigint_new_double(v));
}
/* A Rational's quotient by a Float, as Numeric#div takes it: x / y floored,
   where a 0.0 divisor is ZeroDivisionError and a quotient with no integer
   value (a NaN divisor) the floor's FloatDomainError. A zero quotient is
   +0.0, as the Integer 0 it is in CRuby. */
static inline double sp_rat_floor_q_f(double x, double y) {
  if (y == 0.0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  double q = floor(x / y);
  if (!isfinite(q)) sp_raise_cls("FloatDomainError", isnan(q) ? "NaN" : q > 0 ? "Infinity" : "-Infinity");
  return q == 0.0 ? 0.0 : q;
}
/* Rational#% and #modulo by a Float: Numeric#%, x - y * x.div(y), not the
   Float's own modulo. An infinite y makes it NaN (inf * 0), where the
   Float's answered x or y itself. */
static inline double sp_rat_fmod_f(double x, double y) {
  double q = sp_rat_floor_q_f(x, y);
  return x - y * q;
}
/* Rational#divmod by a Float: Numeric#divmod, [x.div(y), x % y] */
static sp_PolyArray *sp_rat_divmod_f(double x, double y) SP_UNUSED;
static SP_O0_INLINE sp_PolyArray *sp_rat_divmod_f(double x, double y) {
  double q = sp_rat_floor_q_f(x, y);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  { sp_RbVal qi = sp_box_f_to_int(q); SP_GC_ROOT_RBVAL(qi); sp_PolyArray_push(out, qi); }
  sp_PolyArray_push(out, sp_box_float(x - y * q));
  return out;
}
/* A Float#divmod quotient: the Bignum past sp_int where promote mode boxes
   wide Integers, and in raise / wrap mode the RangeError Float#floor and
   #div raise there (test/float_to_int_out_of_range.rb). A quotient that
   overflowed to an infinity (0.1.divmod(5e-324)) is CRuby's dbl2ival
   FloatDomainError in every mode, not the argument RangeError. */
static inline sp_RbVal sp_box_divmod_q(sp_float q) {
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
  return sp_box_f_to_int(q);
#else
  sp_poly_flo_domain_ck(q);
  return sp_box_int(sp_float_fit_i(q));
#endif
}
/* Numeric#div by a Float, and Integer#div(Float): the floor of the real
   quotient, an Integer. A zero divisor is ZeroDivisionError and a NaN or
   infinite quotient FloatDomainError; a quotient past sp_int is the Bignum
   CRuby's dbl2ival makes, which a boxed slot holds -- the boxed path answered
   it as a Float (1e20.div(3) printed 3.333333333333333e+19) and a NaN one as
   NaN. The typed raise-mode paths keep sp_float_fit_i's RangeError. */
static inline sp_RbVal sp_float_div_v(sp_float x, sp_float y) {
  if (y == 0.0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  return sp_box_f_to_int(floor(x / y));
}
/* The same method into a BOXED slot, which promote mode gives it: an Integer
   too wide for sp_int is the answer rather than an error, and a Bignum
   receiver is already one (#4688). */
sp_RbVal sp_poly_to_i_meth_v(sp_RbVal v);
static inline sp_int sp_float_fit_i(sp_float v) {
  if (!isfinite(v)) sp_float_arg_check(v);
  /* (double)INTPTR_MIN is exact at either width: -2^63 on 64-bit, -2^31 on
     the 32-bit build, so the same test bounds whichever sp_int this is. */
  if (v >= -(sp_float)INTPTR_MIN || v < (sp_float)INTPTR_MIN)
    sp_raise_cls("RangeError", "float out of Integer range (Bignum promotion pending)");
  return (sp_int)v;
}
/* sp_float_div_v's quotient in an sp_int slot (a typed call in the raise and
   wrap modes): one past the word is sp_float_fit_i's RangeError. The NaN a
   NaN divisor makes was cast to sp_int, which is undefined: 2.5.div(NaN)
   answered 0 and a Rational's crashed. */
static inline sp_int sp_float_div_i(sp_float x, sp_float y) {
  if (y == 0.0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  sp_float q = floor(x / y);
  if (!isfinite(q)) sp_raise_cls("FloatDomainError", isnan(q) ? "NaN" : q > 0 ? "Infinity" : "-Infinity");
  return sp_float_fit_i(q);
}
static SP_O0_INLINE sp_bool sp_poly_nan_p(sp_RbVal v) { if (v.tag == SP_TAG_FLT) return isnan(v.v.f) != 0; sp_raise_poly_nomethod0("nan?", v); }
/* Float#next_float / #prev_float: only a Float has them (nextafter, as the
   typed arm emits); anything else raises the NoMethodError the dispatch
   raised for them, whose `args` is the empty list */
static SP_O0_INLINE sp_float sp_poly_next_float(sp_RbVal v) { if (v.tag == SP_TAG_FLT) return nextafter(v.v.f, INFINITY); sp_raise_cls("NoMethodError", sp_nomethod_msg_args("next_float", v, 0, NULL)); return 0.0; }
static SP_O0_INLINE sp_float sp_poly_prev_float(sp_RbVal v) { if (v.tag == SP_TAG_FLT) return nextafter(v.v.f, -INFINITY); sp_raise_cls("NoMethodError", sp_nomethod_msg_args("prev_float", v, 0, NULL)); return 0.0; }
static SP_O0_INLINE sp_bool sp_poly_finite_p(sp_RbVal v) { if (v.tag == SP_TAG_FLT) return isfinite(v.v.f) != 0; if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) { sp_Complex *c = (sp_Complex *)v.v.p; return isfinite(sp_complex_re_f(*c)) && isfinite(sp_complex_im_f(*c)); } /* a Complex: both parts */ if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT || ((sp_poly_is_rational(v) || sp_poly_is_brat(v)) && v.v.p)) return TRUE; sp_raise_poly_nomethod0("finite?", v); }
static SP_O0_INLINE sp_RbVal sp_poly_infinite(sp_RbVal v) { if (v.tag == SP_TAG_FLT) return isinf(v.v.f) ? sp_box_int(v.v.f > 0 ? 1 : -1) : sp_box_nil(); if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) { sp_Complex *c = (sp_Complex *)v.v.p; return (isinf(sp_complex_re_f(*c)) || isinf(sp_complex_im_f(*c))) ? sp_box_int(1) : sp_box_nil(); } /* a Complex: 1 when either part is infinite, whatever its sign */ if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT || ((sp_poly_is_rational(v) || sp_poly_is_brat(v)) && v.v.p)) return sp_box_nil(); sp_raise_poly_nomethod0("infinite?", v); }
/* Complex-projection queries on a poly value read out of a container (#2882):
   a Complex yields its stored component (int- or float-classed per its flags),
   and any real number is its own real part with a zero imaginary part. */
static SP_O0_INLINE sp_RbVal sp_poly_real(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX) {
    sp_Complex *c = (sp_Complex *)v.v.p;
    return sp_complex_re_box(*c);
  }
  if (sp_poly_numeric_p(v) || sp_poly_is_rational(v) || sp_poly_is_brat(v)) return v;
  sp_raise_poly_nomethod0("real", v);
}
static SP_O0_INLINE sp_RbVal sp_poly_imaginary(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX) {
    sp_Complex *c = (sp_Complex *)v.v.p;
    return sp_complex_im_box(*c);
  }
  if (sp_poly_numeric_p(v) || sp_poly_is_rational(v) || sp_poly_is_brat(v)) return sp_box_int(0);
  sp_raise_poly_nomethod0("imaginary", v);
}
/* Sign of a boxed Rational / big Rational: its numerator's, both being kept
   with a positive denominator. Read exactly rather than through a double --
   a ratio smaller than DBL_MIN would round to 0.0 and lose its sign. */
static SP_O0_INLINE int sp_poly_rat_sign(sp_RbVal v) {
  if (sp_poly_is_rational(v)) { sp_int n = ((sp_Rational *)v.v.p)->num; return n > 0 ? 1 : (n < 0 ? -1 : 0); }
  return sp_bigint_sign(((sp_BigRational *)v.v.p)->num);
}
static inline int sp_poly_is_rat_kind(sp_RbVal v) { return (sp_poly_is_rational(v) || sp_poly_is_brat(v)) && v.v.p; }
/* Numeric#real? / #integer? on a boxed value: every Numeric but Complex is
   real, only Integer (either width) is integer; a tag that is not a number
   raises CRuby's NoMethodError (#4650). */
static SP_O0_INLINE sp_bool sp_poly_real_p(sp_RbVal v) {
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT || v.tag == SP_TAG_BIGINT || sp_poly_is_rat_kind(v)) return TRUE;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX) return FALSE;
  sp_raise_poly_nomethod0("real?", v);
}
static SP_O0_INLINE sp_bool sp_poly_integer_p(sp_RbVal v) {
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT) return TRUE;
  if (v.tag == SP_TAG_FLT || sp_poly_is_rat_kind(v) || (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX)) return FALSE;
  sp_raise_poly_nomethod0("integer?", v);
}
/* Complex#zero? is `self == 0`: both parts zero. It has no #positive? /
   #negative?, so only this one gets the arm. */
static SP_O0_INLINE sp_bool sp_poly_zero_p(sp_RbVal v) { if (v.tag == SP_TAG_INT) return v.v.i == 0; if (v.tag == SP_TAG_FLT) return v.v.f == 0.0; if (v.tag == SP_TAG_BIGINT) return sp_bigint_sign((sp_Bigint *)v.v.p) == 0; if (sp_poly_is_rat_kind(v)) return sp_poly_rat_sign(v) == 0; if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) { sp_Complex *_cz = (sp_Complex *)v.v.p; return sp_complex_re_f(*_cz) == 0.0 && sp_complex_im_f(*_cz) == 0.0; }
  /* a boxed File::Stat: an empty file, as the TY_IO arm's zero? answers */
  if (sp_poly_io_is_stat(v)) return sp_stat_pred((sp_File *)v.v.p, 1) != 0;
  sp_raise_poly_nomethod0("zero?", v); }
/* Complex#conjugate / #conj on a boxed value: negate the imaginary part; a real
   number (numeric/rational) is its own conjugate. */
static SP_O0_INLINE sp_RbVal sp_poly_conjugate(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX)
    return sp_box_complex(sp_complex_conjugate(*(sp_Complex *)v.v.p));
  if (sp_poly_numeric_p(v) || sp_poly_is_rational(v) || sp_poly_is_brat(v)) return v;
  sp_raise_poly_nomethod0("conjugate", v);
}
/* Range#begin / #end on a boxed value (an int-backed sp_Range read out of a
   poly container): the endpoint as an Integer. */
static SP_O0_INLINE sp_int sp_poly_range_begin(sp_RbVal v) { if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE) return ((sp_Range *)v.v.p)->first; sp_raise_poly_nomethod0("begin", v); }
static SP_O0_INLINE sp_int sp_poly_range_end(sp_RbVal v) { if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE) return sp_range_end_i(*(sp_Range *)v.v.p); sp_raise_poly_nomethod0("end", v); }
sp_RbVal sp_srange_box_end(sp_StrRange r, const char *s);
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_srange_end_box(sp_RbVal v, int last) {
  sp_StrRange range = sp_srange_value(v.v.p);
  sp_String *end = last ? range.last : range.first;
  if (!end) return sp_box_nil();
  if (range.sym) return sp_srange_box_end(range, end->data);
  return sp_box_obj(end, SP_BUILTIN_STRBUF);
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_range_begin_v(sp_RbVal v) {
  { sp_RbVal q; if (sp_aseq_boxed_part(v, 0, v, &q)) return q; }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME_RANGE && v.v.p) return sp_trange_begin_v((sp_TimeRange *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return ((sp_ObjRange *)v.v.p)->first;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE && v.v.p) return sp_poly_srange_end_box(v, 0);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) { sp_FloatRange r = (*(sp_FloatRange *)v.v.p); if (r.omitted & SP_FRANGE_NO_BEGIN) return sp_box_nil(); return sp_frange_box_bound(r, sp_ofloat_of(r.first), SP_FRANGE_INT_BEGIN | SP_FRANGE_RT_INT_BEGIN); }
  return sp_box_oint(sp_range_begin_o(*(sp_Range *)v.v.p));
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_range_end_v(sp_RbVal v) {
  { sp_RbVal q; if (sp_aseq_boxed_part(v, 1, v, &q)) return q; }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME_RANGE && v.v.p) return sp_trange_end_v((sp_TimeRange *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return ((sp_ObjRange *)v.v.p)->last;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE && v.v.p) return sp_poly_srange_end_box(v, 1);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) { sp_FloatRange r = (*(sp_FloatRange *)v.v.p); if (r.omitted & SP_FRANGE_NO_END) return sp_box_nil(); return sp_frange_box_bound(r, sp_ofloat_of(r.last), SP_FRANGE_INT_END | SP_FRANGE_RT_INT_END); }
  return sp_range_end_box(*(sp_Range *)v.v.p);
}
/* every Range kind carries its own exclude-end flag; a Range read out of a
   boxed slot answered NoMethodError for it (#5095) */
sp_bool sp_poly_range_exclude_end_p(sp_RbVal v);
static SP_O0_INLINE sp_bool sp_poly_positive_p(sp_RbVal v) { if (v.tag == SP_TAG_INT) return v.v.i > 0; if (v.tag == SP_TAG_FLT) return v.v.f > 0.0; if (v.tag == SP_TAG_BIGINT) return sp_bigint_sign((sp_Bigint *)v.v.p) > 0; if (sp_poly_is_rat_kind(v)) return sp_poly_rat_sign(v) > 0; sp_raise_poly_nomethod0("positive?", v); }
static SP_O0_INLINE sp_bool sp_poly_negative_p(sp_RbVal v) { if (v.tag == SP_TAG_INT) return v.v.i < 0; if (v.tag == SP_TAG_FLT) return v.v.f < 0.0; if (v.tag == SP_TAG_BIGINT) return sp_bigint_sign((sp_Bigint *)v.v.p) < 0; if (sp_poly_is_rat_kind(v)) return sp_poly_rat_sign(v) < 0; sp_raise_poly_nomethod0("negative?", v); }
/* Numeric#arg (angle, phase) and #rect (rectangular) on a boxed number, as
   the typed arms answer them: a Complex its atan2(im, re) and its [re, im],
   a real number 0, or pi when negative, and [self, 0]. `m` is the name
   called, for the NoMethodError anything else raises. */
/* Float#arg (angle, phase), as CRuby's float_arg answers it: a NaN is its
   own angle, a set sign bit is pi (so -0.0 is pi, as -0.0 lies on the
   negative axis), and every other Float is the Integer 0. A `< 0` test
   answered 0 for both -0.0 and NaN. */
static SP_O0_INLINE sp_RbVal sp_float_arg(sp_float x) {
  if (isnan(x)) return sp_box_float(x);
  return signbit(x) ? sp_box_float(3.141592653589793) : sp_box_int(0);
}
static SP_O0_INLINE sp_RbVal sp_poly_arg(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX) { sp_Complex *c = (sp_Complex *)v.v.p; return sp_box_float(atan2(sp_complex_im_f(*c), sp_complex_re_f(*c))); }
  if (v.tag == SP_TAG_FLT) return sp_float_arg(v.v.f);
  if (sp_poly_numeric_p(v) || sp_poly_is_rat_kind(v)) return sp_poly_negative_p(v) ? sp_box_float(3.141592653589793) : sp_box_int(0);
  sp_raise_poly_nomethod(m, v);
}
/* Numeric#i on a boxed value: 0+vi, as the typed Integer, Float and Rational
   receivers build it; NoMethodError for any other kind (a Complex has no #i;
   a Bignum or a big Rational has one in CRuby, which this does not build). */
static SP_O0_INLINE sp_RbVal sp_poly_i(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return sp_box_complex(sp_complex_ii(0, v.v.i));
  if (v.tag == SP_TAG_FLT) return sp_box_complex(sp_complex_new(0.0, v.v.f, SP_CPLX_IM_F));
  /* (a Bignum and a big Rational, --int-overflow=promote's, as a Float part) */
  if (v.tag == SP_TAG_BIGINT) return sp_box_complex(sp_complex_new(0.0, sp_poly_to_f(v), 0));
  if (sp_poly_is_brat(v) && v.v.p) return sp_box_complex(sp_complex_i_q(sp_poly_brat_part(v)));
  if (sp_poly_is_rational(v) && v.v.p)
    return sp_box_complex(sp_complex_i_q(*(sp_Rational *)v.v.p));
  sp_raise_poly_nomethod0("i", v);
}
sp_PolyArray *sp_poly_rect(sp_RbVal v, const char *m);
/* abs of a negative int goes through SP_POLY_INT_OP(sub, 0, x): plain -x is
   UB for INT_MIN; promote mode boxes it as a bigint, wrap mode keeps the
   documented wrapping C arithmetic. fabs covers -0.0 -> 0.0 too. */
static SP_O0_INLINE sp_RbVal sp_poly_abs(sp_RbVal v) { if (v.tag == SP_TAG_INT) { if (v.v.i >= 0) return v; return SP_POLY_INT_OP(sub, (sp_int)0, v.v.i); } if (v.tag == SP_TAG_FLT) return sp_box_float(fabs(v.v.f)); if (v.tag == SP_TAG_BIGINT) { sp_Bigint *b = (sp_Bigint *)v.v.p; return sp_bigint_sign(b) < 0 ? sp_box_bigint(sp_bigint_sub(sp_bigint_new_int(0), b)) : v; } if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX) return sp_complex_abs_v(*(sp_Complex *)v.v.p); if (sp_poly_is_rational(v)) return sp_box_rational(sp_rational_abs(sp_poly_as_rational(v))); if (sp_poly_is_brat(v) && v.v.p) { sp_BigRational *_br = (sp_BigRational *)v.v.p; return sp_bigint_sign(_br->num) < 0 ? sp_box_brat(sp_bigint_sub(sp_bigint_new_int(0), _br->num), _br->den) : v; } sp_raise_poly_nomethod0("abs", v); }
/* Rational#rationalize(eps) with a boxed eps: exact unless a Float or a
   Complex (whose abs is a Float), as sp_rational_rationalize tells apart. */
static inline sp_Rational sp_rational_rationalize_v(sp_Rational r, sp_RbVal eps) {
  if (!sp_poly_tower_p(eps)) sp_raise_poly_nomethod0("abs", eps);
  if (eps.tag == SP_TAG_OBJ && eps.cls_id == SP_BUILTIN_COMPLEX && eps.v.p)
    return sp_rational_rationalize(r, sp_complex_abs(*(sp_Complex *)eps.v.p), 0);
  return sp_rational_rationalize(r, sp_poly_to_f_with_rational(eps), eps.tag != SP_TAG_FLT);
}
/* Numeric#polar on a poly value: [abs, arg], as the typed arms answer it. */
static SP_O0_INLINE sp_PolyArray *sp_poly_polar(sp_RbVal v) {
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX) && !sp_poly_numeric_p(v) && !sp_poly_is_rat_kind(v))
    sp_raise_poly_nomethod0("polar", v);
  sp_RbVal r = sp_poly_abs(v); SP_GC_ROOT_RBVAL(r);
  sp_RbVal t = sp_poly_arg(v, "polar"); SP_GC_ROOT_RBVAL(t);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_PolyArray_push(a, r);
  sp_PolyArray_push(a, t);
  return a;
}
/* abs2 is abs squared for every real number, a Rational too, whose `abs`
   and `*` already answer on a boxed one */
static SP_O0_INLINE sp_RbVal sp_poly_abs2(sp_RbVal v) { if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX) return sp_complex_abs2_v(*(sp_Complex *)v.v.p); if (sp_poly_numeric_p(v) || sp_poly_is_rat_kind(v)) { sp_RbVal a = sp_poly_abs(v); return sp_poly_mul(a, a); } sp_raise_poly_nomethod0("abs2", v); }
/* No-arg floor/ceil/round/truncate return Integer in Ruby: an int/bigint tag
   is already its own floor (returned unchanged, lossless for bigints), a
   float converts through the matching libm rounding. */
static SP_O0_INLINE sp_RbVal sp_poly_floor(sp_RbVal v) { /* Time#floor answers a Time, as the typed path does */ if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p)) return sp_box_timev(sp_timev_round_to(*(sp_Time *)v.v.p, 0, 0)); if (v.tag == SP_TAG_FLT) { sp_poly_flo_domain_ck(v.v.f); return sp_box_f_to_int(floor(v.v.f)); } if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT) return v; if (sp_poly_is_rational(v)) return sp_box_int(sp_rational_floor_i(sp_poly_as_rational(v))); if (sp_poly_is_brat(v) && v.v.p) return sp_box_bigint(sp_brat_floor_b((sp_BigRational *)v.v.p)); sp_raise_poly_nomethod("floor", v); }
static SP_O0_INLINE sp_int sp_poly_bytesize(sp_RbVal v) {
  if (!sp_rbval_is_string(v)) sp_raise_poly_nomethod0("bytesize", v);
  const char *bytes = sp_rbval_string_bytes(v);
  return bytes ? sp_str_bytesize_m(bytes) : 0;
}
static SP_O0_INLINE sp_RbVal sp_poly_ord(sp_RbVal v) {
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT) return v;
  if (!sp_rbval_is_string(v)) sp_raise_poly_nomethod0("ord", v);
  const char *bytes = sp_rbval_string_bytes(v);
  if (!bytes) sp_raise_cls("ArgumentError", "empty string");
  return sp_box_int(sp_str_ord(bytes));
}
/* The Integer surface on a boxed receiver that may hold a Bignum (#4665).
   Each name below used to narrow the box to sp_int and run the typed arm,
   which truncated a Bignum to int64 and answered on the wrong number
   (bit_length 0, pow 1), or accepted only SP_TAG_INT and raised
   NoMethodError for an Integer it had (gcd, lcm, []). A boxed result is
   answered where the answer can itself be a Bignum; sp_box_bigint hands a
   result that fits back as a plain Integer. */
/* Boxed /, %, -@ and >> answer two Integers (and, for / and -@, two
   Floats) from an inline head at the call site, as sp_poly_add and
   sp_poly_bitop already do; every other pair calls the full body, kept
   out of line with a _slow suffix. Whole, each body was one static
   function the C compiler could inline into a caller's loop, tower arms
   and all, once the caller was small enough. */
static sp_RbVal sp_poly_div_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_RbVal sp_poly_div(sp_RbVal a, sp_RbVal b) {
  if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) {
    /* -2**63 / -1 leaves the word, as `0 - a` does */
    if (SP_UNLIKELY(b.v.i == -1)) return SP_POLY_INT_OP(sub, (sp_int)0, a.v.i);
    return sp_box_int(sp_idiv(a.v.i, b.v.i));
  }
  if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return sp_box_float(a.v.f / b.v.f);
  return sp_poly_div_slow(a, b);
}
static SP_O0_INLINE sp_RbVal sp_poly_div_m(sp_RbVal a, sp_RbVal b);   /* fwd: Integer#div, defined below */
static sp_RbVal sp_poly_mod_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_RbVal sp_poly_mod(sp_RbVal a, sp_RbVal b) {
  if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT))
    return sp_box_int(sp_imod(a.v.i, b.v.i));
  return sp_poly_mod_slow(a, b);
}
typedef struct sp_PolyModeOps {
  int ov_mode;
  sp_RbVal (*add)(sp_RbVal, sp_RbVal);
  sp_RbVal (*sub)(sp_RbVal, sp_RbVal);
  sp_RbVal (*mul)(sp_RbVal, sp_RbVal);
  sp_RbVal (*div)(sp_RbVal, sp_RbVal);
  sp_RbVal (*mod)(sp_RbVal, sp_RbVal);
  sp_RbVal (*abs)(sp_RbVal);
} sp_PolyModeOps;
static inline const sp_PolyModeOps *sp_poly_mode_ops(void) {
  static const sp_PolyModeOps ops = {
    SP_OV_MODE, sp_poly_add, sp_poly_sub, sp_poly_mul, sp_poly_div, sp_poly_mod, sp_poly_abs
  };
  return &ops;
}
static sp_RbVal sp_poly_neg_slow(sp_RbVal a);
static SP_INLINE sp_RbVal sp_poly_neg(sp_RbVal a) {
  /* -(-2**63) leaves the word, as `0 - a` does */
  if (SP_LIKELY(a.tag == SP_TAG_INT)) return SP_POLY_INT_OP(sub, (sp_int)0, a.v.i);
  if (a.tag == SP_TAG_FLT) return sp_box_float(-a.v.f);
  return sp_poly_neg_slow(a);
}
/* -v on a boxed value whose class has no -@ of the program's own: a
   number and a String answer as sp_poly_neg does, and anything else
   raises NoMethodError, where sp_poly_neg negated it as an Integer
   (nil and false read as 0) */
static SP_INLINE sp_RbVal sp_poly_neg_chk(sp_RbVal v) {
  if (SP_LIKELY(v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT)) return sp_poly_neg(v);
  if (SP_UNLIKELY(!sp_rbval_is_string(v) && !sp_poly_tower_p(v)))
    sp_raise_poly_nomethod0("-@", v);
  return sp_poly_neg(v);
}
static sp_RbVal sp_poly_shr_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_RbVal sp_poly_shr(sp_RbVal a, sp_RbVal b) {
  if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) {
    sp_int s = b.v.i;
    if (SP_UNLIKELY(s < 0)) return sp_poly_shr_slow(a, b);   /* a negative count shifts left */
    /* a shift by the word or more is all sign bits */
    return sp_box_int(s >= (sp_int)(sizeof(sp_int) * 8) ? (a.v.i < 0 ? -1 : 0) : a.v.i >> s);
  }
  return sp_poly_shr_slow(a, b);
}
sp_Bigint *sp_bigint_powmod(sp_Bigint *base, sp_int exp, sp_Bigint *mod);
sp_Bigint *sp_bigint_powmod_big(sp_Bigint *base, sp_Bigint *exp, sp_Bigint *mod);
sp_Bigint *sp_bigint_shr(sp_Bigint *a, int64_t n);
static SP_O0_INLINE sp_int sp_poly_bit_length(sp_RbVal v) { if (v.tag == SP_TAG_INT) return sp_int_bit_length(v.v.i); if (v.tag == SP_TAG_BIGINT) return sp_bigint_bit_length((sp_Bigint *)v.v.p); sp_raise_poly_nomethod0("bit_length", v); }
static SP_O0_INLINE sp_RbVal sp_poly_int_pred(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return SP_POLY_INT_OP(sub, v.v.i, (sp_int)1);
  if (v.tag == SP_TAG_BIGINT) { sp_Bigint *b = (sp_Bigint *)v.v.p; SP_GC_ROOT(b); return sp_box_bigint(sp_bigint_sub(b, sp_bigint_new_int(1))); }
  sp_raise_poly_nomethod0("pred", v);
}
static SP_O0_INLINE sp_Bigint *sp_poly_int_operand(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_INT) return sp_bigint_new_int(v.v.i);
  if (v.tag == SP_TAG_BIGINT) return (sp_Bigint *)v.v.p;
  sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into Integer", sp_convert_src_name(v)));
  (void)m; return NULL;
}
/* Integer#pow(e) on a boxed receiver: only an Integer has pow (a Float
   has `**` alone), so any other value is CRuby's NoMethodError, with the
   exponent as its args, where sp_poly_pow took it for a number to raise */
static SP_O0_INLINE sp_RbVal sp_poly_pow(sp_RbVal a, sp_RbVal b);   /* defined below */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_int_pow(sp_RbVal v, sp_RbVal e) {
  if (v.tag != SP_TAG_INT && v.tag != SP_TAG_BIGINT) {
    /* the args array allocates: keep both values alive across it */
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(e);
    sp_raise_nomethod(sp_nomethod_msg_args("pow", v, 1, &e));
  }
  return sp_poly_pow(v, e);
}
static SP_O0_INLINE SP_UNUSED void sp_powmod_args_chk(sp_RbVal e, sp_RbVal m) {
  if (e.tag != SP_TAG_INT && e.tag != SP_TAG_BIGINT) sp_raise_cls("TypeError", "Integer#pow() 2nd argument not allowed unless a 1st argument is integer");
  if (e.tag == SP_TAG_INT ? e.v.i < 0 : sp_bigint_sign((sp_Bigint *)e.v.p) < 0) sp_raise_cls("RangeError", "Integer#pow() 1st argument cannot be negative when 2nd argument specified");
  if (m.tag != SP_TAG_INT && m.tag != SP_TAG_BIGINT) sp_raise_cls("TypeError", "Integer#pow() 2nd argument not allowed unless all arguments are integers");
}
sp_RbVal sp_poly_int_powmod(sp_RbVal v, sp_RbVal e, sp_RbVal m);
/* Integer#pow(e, m) on a boxed receiver: any other value is CRuby's
   NoMethodError with both arguments as its args */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_int_powmod_recv(sp_RbVal v, sp_RbVal e, sp_RbVal m) {
  if (v.tag != SP_TAG_INT && v.tag != SP_TAG_BIGINT) {
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(e); SP_GC_ROOT_RBVAL(m);   /* across the args array */
    sp_RbVal pa[2] = { e, m };   /* the call's arguments, as NoMethodError#args */
    sp_raise_nomethod(sp_nomethod_msg_args("pow", v, 2, pa));
  }
  return sp_poly_int_powmod(v, e, m);
}
/* A ceildiv, gcd or lcm of two words that is past the word (-2**63 by -1,
   a gcd of 2**63, which sp_gcd answers as -2**63, or an lcm whose product
   overflows): the Bignum of the path below under promote, RangeError under
   raise, the wrapped word under wrap. */
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
#  define SP_POLY_INT_OVF_WORD(name) 0
#elif defined(SP_INT_OVERFLOW_MODE_WRAP)
#  define SP_POLY_INT_OVF_WORD(name) 1
#else
#  define SP_POLY_INT_OVF_WORD(name) (sp_raise_cls("RangeError", "integer overflow in " name), 0)
#endif
static SP_O0_INLINE sp_RbVal sp_poly_int_ceildiv(sp_RbVal v, sp_RbVal d) {
  if (v.tag != SP_TAG_INT && v.tag != SP_TAG_BIGINT) sp_raise_poly_nomethod("ceildiv", v);
  if (v.tag == SP_TAG_INT && d.tag == SP_TAG_INT &&
      (v.v.i != INTPTR_MIN || d.v.i != -1 || SP_POLY_INT_OVF_WORD("ceildiv")))
    return sp_box_int(sp_ceildiv(v.v.i, d.v.i));
  /* CRuby: -div(0 - other). Integer#div, not `/`: over a Float divisor `/`
     is the real quotient, so 7.ceildiv(2.5) answered 2.8 (CRuby: 3) and a
     NaN divisor NaN (CRuby FloatDomainError). `0 - other`, not `-other`:
     the subtraction runs the coerce protocol, so nil, a Symbol or an Array
     is its TypeError rather than a divisor read as 0. */
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(d);
  sp_RbVal nd = sp_poly_sub(sp_box_int(0), d); SP_GC_ROOT_RBVAL(nd);
  sp_RbVal q = sp_poly_div_m(v, nd); SP_GC_ROOT_RBVAL(q);
  return sp_poly_neg(q);
}
/* Numeric#step's step held boxed: CRuby asks it `step > 0` before it
   compares the limit (num_step_negative_p), so a String, a Symbol or a Time
   is the failed comparison's ArgumentError, a Hash its to_hash TypeError,
   and an Array, a Range, true or false (no `>`) the coercion's TypeError.
   nil is the default step 1, or, as a positional step with a block,
   `nil_raises`, CRuby's "step must be numeric". Only a block requires
   the upfront comparison of a Complex stride. Any other value passes on
   unchanged to the walk's own conversion. */
sp_RbVal sp_num_step_chk(sp_RbVal s, int block, int nil_raises);
/* allbits? / anybits? / nobits? on a boxed receiver: an Integer pair tests
   in the word; a Bignum on either side tests in the Bignum, where a negative
   receiver is sign-extended past the mask exactly as CRuby's is (`-1` covers
   any mask). The face re-entry narrowed the box to sp_int and answered on a
   truncated receiver, or raised NoMethodError for the Bignum it had. */
sp_bool sp_poly_int_bits_test(sp_RbVal v, sp_RbVal m, int which);
/* The same on an Integer receiver, with a mask known only at run time: a
   Bignum mask tests in the Bignum, where the word converted to a C long is
   CRuby's RangeError but anybits?/nobits?/allbits? take any Integer. */
static SP_O0_INLINE SP_UNUSED SP_INLINE sp_bool sp_int_bits_test_arg(sp_int r, sp_RbVal m, int which) {
  if (m.tag == SP_TAG_BIGINT) return sp_poly_int_bits_test(sp_box_int(r), m, which);
  sp_int mm = sp_poly_arg_int_chk(m), x = r & mm;
  return which == 0 ? x == mm : which == 1 ? x != 0 : x == 0;
}
/* Integer#pow(exp, mod) and Integer.sqrt in a call typed Integer, with the
   modulus or the argument known only at run time: a Bignum runs in the
   Bignum, as their typed Bignum forms do, and answers the word it fits in;
   an answer past a word is one this call cannot hold. */
sp_int sp_powmod_arg(sp_int b, sp_int e, sp_RbVal m);
SP_UNUSED sp_int sp_powmod_box(sp_int b, sp_RbVal e, sp_RbVal m);
static SP_O0_INLINE SP_UNUSED sp_Bigint *sp_bigint_powmod_arg(sp_Bigint *base, sp_RbVal e, sp_Bigint *mod) {
  if (e.tag != SP_TAG_INT && e.tag != SP_TAG_BIGINT) sp_raise_cls("TypeError", "Integer#pow() 2nd argument not allowed unless a 1st argument is integer");
  if (e.tag == SP_TAG_BIGINT) return sp_bigint_powmod_big(base, (sp_Bigint *)e.v.p, mod);
  return sp_bigint_powmod(base, e.v.i, mod);
}
sp_int sp_int_sqrt_arg(sp_RbVal v);
/* Integer.sqrt converts its argument through #to_int, and a non-finite
   Float has no integer value: CRuby's Float#to_int raises FloatDomainError
   for it, on a native or a boxed Float alike. */
static inline sp_int sp_float_isqrt(sp_float f) {
  sp_poly_flo_domain_ck(f);
  return sp_int_sqrt(sp_float_arg_i(f));
}
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_isqrt(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) sp_poly_flo_domain_ck(v.v.f);
  return sp_int_sqrt_arg(v);
}
/* The boxed answer, which holds the Bignum root of a Bignum
   (--int-overflow=promote's) */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_isqrt_v(sp_RbVal v) {
  if (v.tag != SP_TAG_BIGINT || !v.v.p) return sp_box_int(sp_poly_isqrt(v));
  if (sp_bigint_sign((sp_Bigint *)v.v.p) < 0)
    sp_raise_cls("Math::DomainError", "Numerical argument is out of domain - \"isqrt\"");
  SP_GC_ROOT_RBVAL(v);
  return sp_box_bigint(sp_bigint_isqrt((sp_Bigint *)v.v.p));
}
static SP_O0_INLINE sp_RbVal sp_poly_int_gcd(sp_RbVal v, sp_RbVal o) {
  if (v.tag != SP_TAG_INT && v.tag != SP_TAG_BIGINT) sp_raise_poly_nomethod("gcd", v);
  if (v.tag == SP_TAG_INT && o.tag == SP_TAG_INT) {
    sp_int g = sp_gcd(v.v.i, o.v.i);
    if (g >= 0 || SP_POLY_INT_OVF_WORD("gcd")) return sp_box_int(g);
  }
  sp_Bigint *a = sp_poly_int_operand(v, "gcd"); SP_GC_ROOT(a);
  sp_Bigint *b = sp_poly_int_operand(o, "gcd"); SP_GC_ROOT(b);
  return sp_box_bigint(sp_bigint_gcd(a, b));
}
static SP_O0_INLINE sp_RbVal sp_poly_int_lcm(sp_RbVal v, sp_RbVal o) {
  if (v.tag != SP_TAG_INT && v.tag != SP_TAG_BIGINT) sp_raise_poly_nomethod("lcm", v);
  if (v.tag == SP_TAG_INT && o.tag == SP_TAG_INT) {
    sp_int g = sp_gcd(v.v.i, o.v.i), r;
    if (v.v.i == 0 || o.v.i == 0 ||
        (g > 0 && !sp_int_mul_overflow_p(v.v.i / g, o.v.i, &r) && r != INTPTR_MIN) ||
        SP_POLY_INT_OVF_WORD("lcm"))
      return sp_box_int(sp_lcm(v.v.i, o.v.i));
  }
  sp_Bigint *a = sp_poly_int_operand(v, "lcm"); SP_GC_ROOT(a);
  sp_Bigint *b = sp_poly_int_operand(o, "lcm"); SP_GC_ROOT(b);
  return sp_box_bigint(sp_bigint_lcm(a, b));
}
static SP_O0_INLINE sp_PolyArray *sp_poly_int_gcdlcm(sp_RbVal v, sp_RbVal o) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(o);
  sp_RbVal g = sp_poly_int_gcd(v, o); SP_GC_ROOT_RBVAL(g);
  sp_RbVal l = sp_poly_int_lcm(v, o); SP_GC_ROOT_RBVAL(l);
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  sp_PolyArray_push(r, g); sp_PolyArray_push(r, l);
  return r;
}
/* rb_to_int uses Float#to_int, which reports FloatDomainError. */
static SP_O0_INLINE sp_int sp_poly_to_int_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return sp_float_to_i_checked(v.v.f);
  return sp_poly_arg_int_chk_w(v, 1);
}
/* A word-sized receiver's single bit index may itself be a Bignum: past the
   word it reads the sign fill, below it 0. Clamp finite Floats to the same
   sign-bit/negative-index cases. */
sp_int sp_poly_bit_index_arg(sp_RbVal v);
/* Random.new's and srand's seed: a Bignum folds to its low 64 bits, as the
   typed Random.new(2**70) does (the PRNG state holds 64 bits of seed); any
   other value converts as an Integer argument does. */
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_seed_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_BIGINT && v.v.p) return (sp_int)sp_bigint_to_int((sp_Bigint *)v.v.p);
  return sp_poly_to_int_arg(v);
}
sp_IntArray *sp_poly_int_digits(sp_RbVal v, sp_int base);
static SP_O0_INLINE sp_int sp_poly_int_bit(sp_RbVal v, sp_int i) {
  if (v.tag == SP_TAG_INT) return sp_int_bit(v.v.i, i);
  if (v.tag != SP_TAG_BIGINT) sp_raise_poly_nomethod("[]", v);
  if (i < 0) return 0;
  sp_Bigint *b = (sp_Bigint *)v.v.p; SP_GC_ROOT(b);
  sp_Bigint *sh = sp_bigint_shr(b, i); SP_GC_ROOT(sh);
  sp_Bigint *bit = sp_bigint_and(sh, sp_bigint_new_int(1));
  return (sp_int)sp_bigint_to_int(bit);
}
/* The digit count of a boxed round / floor / ceil / truncate given as a
   value that may be no Integer: a Rational receiver takes an Integer only
   ("not an integer", as CRuby), any other converts it as an argument. */
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_round_digits(sp_RbVal recv, sp_RbVal d) {
  if ((sp_poly_is_rational(recv) || sp_poly_is_brat(recv)) && d.tag != SP_TAG_INT && d.tag != SP_TAG_BIGINT)
    sp_raise_cls("TypeError", "not an integer");
  return sp_poly_arg_int_chk(d);
}
/* Rational#numerator / #denominator on a boxed value: a Rational reports its
   reduced parts; an Integer is n/1. A BigRational's part is a boxed Integer,
   a Bignum when it does not fit sp_int. */
static SP_O0_INLINE sp_RbVal sp_brat_part_v(sp_Bigint *b) {
  if (!sp_bigint_fits_int(b)) return sp_box_bigint(b);
  return sp_box_int((sp_int)sp_bigint_to_int(b));
}
/* Float#numerator / #denominator under --int-overflow=promote: the parts of
   the Float's exact Rational (sp_float_to_r_v), a Bignum where one passes
   the word, as (-1e-20).denominator does. A non-finite Float answers itself
   and 1 (#3011). */
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
static SP_O0_INLINE sp_RbVal sp_float_part_v(sp_float f, int den) {
  if (isnan(f) || isinf(f)) return den ? sp_box_int(1) : sp_box_float(f);
  sp_RbVal r = sp_float_to_r_v(f);
  if (sp_poly_is_rational(r)) { sp_Rational q = sp_poly_as_rational(r); return sp_box_int(den ? q.den : q.num); }
  sp_BigRational *b = (sp_BigRational *)r.v.p;
  return sp_brat_part_v(den ? b->den : b->num);
}
# define sp_float_numerator_v(f) sp_float_part_v(f, 0)
# define sp_float_denominator_v(f) sp_float_part_v(f, 1)
#else
# define sp_float_numerator_v(f) sp_float_numerator(f)
# define sp_float_denominator_v(f) sp_box_int(sp_float_denominator(f))
#endif
static SP_O0_INLINE sp_RbVal sp_poly_numerator(sp_RbVal v) { if (v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_INT) return v; if (v.tag == SP_TAG_FLT) return sp_float_numerator_v(v.v.f); /* as the typed Float arm (#3011) */ if (sp_poly_is_rational(v)) return sp_box_int(sp_poly_as_rational(v).num); if (sp_poly_is_brat(v) && v.v.p) return sp_brat_part_v(((sp_BigRational *)v.v.p)->num); if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) return sp_box_complex(sp_complex_numerator(*(sp_Complex *)v.v.p)); sp_raise_poly_nomethod0("numerator", v); }
static SP_O0_INLINE sp_RbVal sp_poly_denominator(sp_RbVal v) { if (v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_INT) return sp_box_int(1); if (v.tag == SP_TAG_FLT) return sp_float_denominator_v(v.v.f); if (sp_poly_is_rational(v)) return sp_box_int(sp_poly_as_rational(v).den); if (sp_poly_is_brat(v) && v.v.p) return sp_brat_part_v(((sp_BigRational *)v.v.p)->den); if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) return sp_box_int(sp_complex_denominator(*(sp_Complex *)v.v.p)); sp_raise_poly_nomethod0("denominator", v); }
static SP_O0_INLINE sp_RbVal sp_poly_nonzero(sp_RbVal v) { if (!sp_poly_tower_p(v)) sp_raise_poly_nomethod0("nonzero?", v); return sp_poly_zero_p(v) ? sp_box_nil() : v; }
/* String#getbyte on a poly value; nil (not 0) for an out-of-range index, per
   CRuby, so the result is boxed. */
static SP_O0_INLINE sp_RbVal sp_poly_getbyte(sp_RbVal v, sp_int i) {
  if (!sp_rbval_is_string(v)) sp_raise_poly_nomethod("getbyte", v);
  const char *s = sp_rbval_string_bytes(v);
  if (!s) return sp_box_nil();
  sp_int len = (sp_int)sp_str_byte_len(s);
  if (i < 0) i += len;
  if (i < 0 || i >= len) return sp_box_nil();
  return sp_box_int((sp_int)(unsigned char)s[i]);
}
static SP_O0_INLINE sp_RbVal sp_poly_ceil(sp_RbVal v) { if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p)) return sp_box_timev(sp_timev_round_to(*(sp_Time *)v.v.p, 0, 1)); if (v.tag == SP_TAG_FLT) { sp_poly_flo_domain_ck(v.v.f); return sp_box_f_to_int(ceil(v.v.f)); } if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT) return v; if (sp_poly_is_rational(v)) return sp_box_int(sp_rational_ceil_i(sp_poly_as_rational(v))); if (sp_poly_is_brat(v) && v.v.p) return sp_box_bigint(sp_brat_ceil_b((sp_BigRational *)v.v.p)); sp_raise_poly_nomethod("ceil", v); }
/* The last counter value of Integer#upto / #downto whose limit is boxed: a
   Float or Rational limit is its floor walking up and its ceiling walking
   down (`5.downto(2.5)` stops at 3), where reading it as an Integer cut it
   toward zero. NaN never ends the walk, as no comparison with it is true,
   and a Bignum one past the word is the counter's end. Anything else
   converts as an Integer argument. */
sp_int sp_poly_walk_limit(sp_RbVal v, int up);
static SP_O0_INLINE sp_RbVal sp_poly_round(sp_RbVal v) { if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p)) return sp_box_timev(sp_timev_round_to(*(sp_Time *)v.v.p, 0, 2)); if (v.tag == SP_TAG_FLT) { sp_poly_flo_domain_ck(v.v.f); return sp_box_f_to_int(round(v.v.f)); } if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT) return v; if (sp_poly_is_rational(v)) return sp_box_int(sp_rational_round_i(sp_poly_as_rational(v))); if (sp_poly_is_brat(v) && v.v.p) return sp_box_bigint(sp_brat_round_b((sp_BigRational *)v.v.p)); sp_raise_poly_nomethod("round", v); }
/* A Float digit count for sp_poly_round_n and sp_poly_prec_n: range-checked
   as sp_float_arg_i checks one where the receiver is a number. Any other
   receiver answers for itself (a NoMethodError, mostly), so a count no
   Integer holds reads there as the x86-64 cast read it. */
static SP_INLINE sp_int sp_poly_ndigits_f(sp_RbVal v, sp_float f) {
  if (SP_LIKELY(f >= (sp_float)INTPTR_MIN && f < -(sp_float)INTPTR_MIN)) return (sp_int)f;
  if (sp_poly_numeric_p(v)) sp_float_arg_range_error(f);
  return INTPTR_MIN;
}
/* Integer#round, ceil, floor and truncate (op 'r', 'c', 'f', 't') with
   ndigits nd, as CRuby answers them: a negative nd rounds to a multiple of
   10**-nd, which may pass the 64-bit range (1.ceil(-20) is 10**20) and is
   then a Bignum. The multiple is q, q + 1 or q - 1 times 10**-nd, q the
   truncated quotient. */
sp_RbVal sp_int_round_digits_v(int op, sp_int v, sp_int nd);
/* Float#round/floor/ceil/truncate at a digit count <= 0 (op 'r', 'f',
   'c', 't'; md the round's 0 even / 1 up / 2 down tie, -1 for none), as
   CRuby answers it: the Integer the Float rounds to -- truncated for round
   -- rounded as an Integer. Dividing by 10**-nd in double lost the low
   digits of a value past 2**53. A Float past the word rounds as its
   Bignum. */
sp_RbVal sp_float_round_digits_v(int op, sp_float x, sp_int nd, int md);

/* the same into an sp_int slot: past the word is sp_float_fit_i's RangeError */
static SP_O0_INLINE sp_int sp_float_round_digits_i(int op, double x, sp_int nd, int md) {
  sp_RbVal v = sp_float_round_digits_v(op, x, nd, md);
  if (v.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "float out of Integer range (Bignum promotion pending)");
  return v.v.i;
}
/* Numeric#round(ndigits): a Float stays Float when n > 0 (rounded to n decimal
   places) and becomes Integer when n <= 0; an Integer is unchanged for n >= 0
   and rounded to a power of ten for n < 0. Mirrors the scalar Float#round(n)
   codegen path, dispatched on the runtime tag. */
sp_RbVal sp_poly_round_n_m(sp_RbVal v, sp_int n, int ov);
static inline sp_RbVal sp_poly_round_n(sp_RbVal v, sp_int n) { return sp_poly_round_n_m(v, n, SP_OV_MODE); }
/* ceil / floor / truncate with a precision on a boxed number: the same
   answers the typed Float and Integer paths give (sp_float_prec_op for a
   positive precision, the power-of-ten form for n <= 0). round(n) keeps its
   own helper above for the half-up tie rule and the Rational arm. */
sp_RbVal sp_poly_prec_n(sp_RbVal v, sp_int n, int op);
/* The two above with a Float digit count (sp_poly_ndigits_f). The names
   are as long as the cast they stand for, `(sp_int)`, so a call site's C
   keeps its length. */
static SP_O0_INLINE SP_INLINE sp_RbVal sp_poly_round_n_fdigits(sp_RbVal v, sp_float f) { return sp_poly_round_n(v, sp_poly_ndigits_f(v, f)); }
static SP_INLINE sp_RbVal sp_poly_prec_n_fdigits(sp_RbVal v, sp_float f, int op) { return sp_poly_prec_n(v, sp_poly_ndigits_f(v, f), op); }
static SP_O0_INLINE sp_RbVal sp_poly_truncate(sp_RbVal v) { if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO) return sp_poly_io_truncate(v, sp_oint_nil()); if (v.tag == SP_TAG_FLT) { sp_poly_flo_domain_ck(v.v.f); return sp_box_f_to_int(trunc(v.v.f)); } if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT) return v; if (sp_poly_is_rational(v)) { sp_Rational _r = sp_poly_as_rational(v); return sp_box_int(_r.num / _r.den); } if (sp_poly_is_brat(v) && v.v.p) return sp_box_bigint(sp_brat_trunc_b((sp_BigRational *)v.v.p)); sp_raise_poly_nomethod("truncate", v); }
/* forward: generic array length/element (defined later in this header) and
   the array-kind predicate for cross-kind value equality. */
sp_int sp_poly_length(sp_RbVal v);
static sp_RbVal sp_poly_arr_get(sp_RbVal a, sp_int i);
static sp_PolyArray *sp_poly_user_elems(sp_RbVal v);   /* fwd: user Enumerable elements */
/* poly-valued hash variants are defined later in this header */
typedef struct sp_StrPolyHash sp_StrPolyHash;
typedef struct sp_SymPolyHash sp_SymPolyHash;
typedef struct sp_PolyPolyHash sp_PolyPolyHash;
sp_bool sp_StrPolyHash_eq(sp_StrPolyHash *a, sp_StrPolyHash *b);
sp_bool sp_SymPolyHash_eq(sp_SymPolyHash *a, sp_SymPolyHash *b);
static sp_bool sp_PolyPolyHash_eq(sp_PolyPolyHash *a, sp_PolyPolyHash *b);
static inline int sp_poly_is_array_kind(int cls_id) {
  return cls_id == SP_BUILTIN_INT_ARRAY || cls_id == SP_BUILTIN_STR_ARRAY ||
         cls_id == SP_BUILTIN_FLT_ARRAY || cls_id == SP_BUILTIN_SYM_ARRAY ||
         cls_id == SP_BUILTIN_POLY_ARRAY || cls_id == SP_BUILTIN_PTR_ARRAY;
}
static inline int sp_poly_is_hash_kind(int cls_id) {
  return cls_id == SP_BUILTIN_STR_INT_HASH || cls_id == SP_BUILTIN_STR_STR_HASH ||
         cls_id == SP_BUILTIN_INT_STR_HASH || cls_id == SP_BUILTIN_INT_INT_HASH || cls_id == SP_BUILTIN_STR_POLY_HASH ||
         cls_id == SP_BUILTIN_SYM_POLY_HASH || cls_id == SP_BUILTIN_POLY_POLY_HASH;
}
/* A boxed Range carries the class id of its representation, which its ends
   choose (Integers, Floats, Strings, Times, the program's objects); its
   class is Range under every one of them */
static inline int sp_poly_is_range_kind(int cls_id) {
  return cls_id == SP_BUILTIN_RANGE || cls_id == SP_BUILTIN_FLOAT_RANGE || cls_id == SP_BUILTIN_STR_RANGE ||
         cls_id == SP_BUILTIN_TIME_RANGE || cls_id == SP_BUILTIN_OBJ_RANGE;
}
/* String#byteslice with its one argument boxed (`s.byteslice(bp..)`, bp an
   Integer the analysis cannot type: the Range is built boxed): a Range of
   any kind slices by its ends, nil for a beginless or endless side, as the
   typed Range row does (sp_str_byteslice_range); anything else is the
   Integer form, converted as the Integer row converts it. The Integer row
   took every boxed argument before, and a Range raised its TypeError. */
/* A boxed Range as an index span: each end converted with to_int (an object
   end's is the program's code), an absent end flagged (sp_range_new_o). The
   caller reads the receiver's bytes after this, not before: a conversion may
   have grown the receiver and retired the payload a pointer taken before
   would point into. */
static SP_O0_INLINE SP_UNUSED sp_Range sp_range_ix_poly(sp_RbVal a) {
  SP_GC_ROOT_RBVAL(a);
  if (!(a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_range_kind(a.cls_id))) sp_bm_arg_mismatch(a, "Range");
  sp_RbVal lo = sp_poly_range_begin_v(a), hi = sp_poly_range_end_v(a);
  SP_GC_ROOT_RBVAL(lo); SP_GC_ROOT_RBVAL(hi);
  sp_oint f = lo.tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(sp_poly_arg_int_chk(lo));
  sp_oint l = hi.tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(sp_poly_arg_int_chk(hi));
  return sp_range_new_o(f, l, sp_poly_range_exclude_end_p(a) != 0);
}
/* Integer#[] with an Integer Range: the bits from its begin up to its end
   (sp_range_bit_width). A beginless one has no lowest bit: it answers 0 when
   its end is negative or every bit up to its end is 0, and raises CRuby's
   ArgumentError otherwise (`336[..3]` is 0, `333[..3]` raises). */
SP_UNUSED sp_int sp_int_bit_range_of(sp_int n, sp_Range r);
/* A stepped Range materialized into an Array ((..10).step(2).to_a): its
   walk starts from the begin, nil for a beginless one, CRuby's TypeError
   (a Float walk converts it first). The step has been read by then. */
static SP_O0_INLINE SP_UNUSED void sp_range_step_beg_chk(int nobeg, int flt) {
  if (nobeg) sp_raise_cls("TypeError", flt ? "no implicit conversion to float from nil" : "nil can't be coerced into Integer");
}
/* Integer#[]'s typed Range argument: CRuby reads each bound by to_int, so
   an infinite Float bound is its FloatDomainError (`1[3..Float::INFINITY]`),
   where an Array's reader raises RangeError; sp_range_ix otherwise. */
static SP_O0_INLINE SP_UNUSED sp_Range sp_int_aref_range(sp_Range r) {
  if (r.fe && !isfinite(r.fend)) sp_float_to_i_checked_slow(r.fend);
  return sp_range_ix(r);
}
static SP_O0_INLINE SP_UNUSED sp_Range sp_int_aref_frange(sp_FloatRange f) {
  if (!(f.omitted & SP_FRANGE_NO_BEGIN) && !isfinite(f.first)) sp_float_to_i_checked_slow(f.first);
  if (!(f.omitted & SP_FRANGE_NO_END) && !isfinite(f.last)) sp_float_to_i_checked_slow(f.last);
  return sp_frange_ix(f);
}
/* Integer#[] with its one argument boxed: a Range is the bit field above,
   anything else the single bit index (sp_poly_bit_index_arg). The bit index
   took every boxed argument before, and a Range raised its TypeError. */
static SP_O0_INLINE SP_UNUSED sp_int sp_int_aref_poly(sp_int n, sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_range_kind(v.cls_id)) {
    /* CRuby reads the Range's bounds by to_int: an infinite or NaN Float
       bound is its FloatDomainError (`1[3..Float::INFINITY]`), where the
       Array readers' NUM2LONG is a RangeError */
    sp_RbVal lo = sp_poly_range_begin_v(v), hi = sp_poly_range_end_v(v);
    if (lo.tag == SP_TAG_FLT && !isfinite(lo.v.f)) sp_float_to_i_checked_slow(lo.v.f);
    if (hi.tag == SP_TAG_FLT && !isfinite(hi.v.f)) sp_float_to_i_checked_slow(hi.v.f);
    return sp_int_bit_range_of(n, sp_range_ix_poly(v));
  }
  return sp_int_bit(n, sp_poly_bit_index_arg(v));
}
const char *sp_str_byteslice_poly(sp_RbVal recv, sp_RbVal a);
void sp_String_bytesplice_vals(sp_String *s, int argc, sp_RbVal *v);  /* lib/sp_poly_cold.c */
/* `try_convert` on a class known only at run time: the argument when it
   already is one of that class, nil otherwise, which is what the typed
   emitters answer for a constant receiver; Integer takes a Float through
   to_int, a Bignum when it is past the Integer range. A class outside that
   set has no try_convert. The caller has checked the class tag. */
sp_RbVal sp_poly_class_try_convert(sp_RbVal k, sp_RbVal x);
/* Cross-variant hash equality (defined after every hash type below): hashes
   compare by VALUE across storage variants, like arrays -- Ruby has one Hash
   and the variants are a storage optimization that must not leak into ==
   (a JSON.parse StrPolyHash equals the same pairs written as a literal
   StrIntHash). With `eql`, values compare by eql? instead, as Hash#eql? does. */
sp_bool sp_poly_hash_eq_cross(sp_RbVal a, sp_RbVal b, sp_bool eql);
/* User Struct/Data instances compare by VALUE inside containers (Array/Hash
   equality, include?/index/uniq, nested members). The generated TU installs
   sp_obj_eq_hook to dispatch a field-wise == by cls_id; sp_poly_eq consults it
   for two same-class user objects that no builtin arm handles. */
typedef sp_bool (*sp_obj_eq_fn)(sp_RbVal a, sp_RbVal b);
/* The generated unit keeps this hook static, so a hook no code sets folds away; lib/sp_poly_cold.c
   reads sp_obj_eq_hook_lib, which SP_INSTALL_HOOK sets beside it. */
#ifdef SPINEL_EXT_HOST
extern sp_obj_eq_fn sp_obj_eq_hook_lib;
#define sp_obj_eq_hook sp_obj_eq_hook_lib
#else
static sp_obj_eq_fn sp_obj_eq_hook = NULL;
extern sp_obj_eq_fn sp_obj_eq_hook_lib;
#endif
/* The == arms that can walk back into the pair they started from (below). */
sp_bool sp_poly_eq_deep(sp_RbVal a, sp_RbVal b);
/* An Integer Range and a Float Range are == when their ends are equal as
   numbers (an omitted end only to an omitted one) and both exclude the end
   or both include it: (1..10) == (1.0..10.0), as Range#== compares ends by ==. */
static SP_O0_INLINE sp_bool sp_range_frange_eq(sp_Range r, sp_FloatRange f) {
  int rb = r.nobeg, re = !r.fe && r.noend;
  int fb = (f.omitted & SP_FRANGE_NO_BEGIN) != 0, fe = (f.omitted & SP_FRANGE_NO_END) != 0;
  if (rb != fb || re != fe) return FALSE;
  if (!rb && sp_int_flt_cmp(r.first, f.first) != 0) return FALSE;
  if (!re && (r.fe ? r.fend != f.last : sp_int_flt_cmp(r.last, f.last) != 0)) return FALSE;
  return sp_range_excl_end(r) == (f.excl != 0);
}
/* Complex#eql?: each part eql? to the other's, so the values and the kind
   of each part (Integer or Float) agree: Complex(1, 0) is == to
   Complex(1.0, 0) but not eql? to it. The boxed eql?, the Hash key eql?
   and the strict eql? share it (the Complex hash mixes the same kinds in). */
static SP_O0_INLINE SP_UNUSED sp_bool sp_complex_eql(const sp_Complex *x, const sp_Complex *y) {
  return sp_complex_eql_v(*x, *y);
}
/* Rational == Complex (the typed operator rows): the Complex's real part
   against the Rational when the imaginary part is 0. A real part past
   2**63 is a new Bignum and the boxed Rational is a new object: both are
   rooted, since the second allocation can collect the first. */
static SP_O0_INLINE SP_UNUSED sp_bool sp_rational_eq_complex(sp_Rational q, sp_Complex z) {
  if (sp_complex_im_f(z) != 0) return FALSE;
  sp_RbVal re = sp_complex_re_box(z); SP_GC_ROOT_RBVAL(re);
  sp_RbVal qv = sp_box_rational(q); SP_GC_ROOT_RBVAL(qv);
  return sp_poly_eq(qv, re);
}
/* A value no arm of sp_poly_eq_slow can find equal to an Integer: a String,
   a Symbol, nil, a boolean, or a builtin Array or Hash. The walk below asks
   a user object's own ==, the numeric tower and #to_ary; none of these is a
   user object or a number, and an Integer answers no #to_ary, so the walk
   ends at its tag test with false. A program's subclass of Array or Hash is
   boxed with the builtin's id and may define its own ==, so it is left to the
   walk (sp_poly_bsub_obj). */
static SP_INLINE int sp_poly_never_eq_int(sp_RbVal v) {
  switch (v.tag) {
  case SP_TAG_SYM: case SP_TAG_NIL: case SP_TAG_BOOL: return 1;
  case SP_TAG_OBJ:
    if (!sp_poly_is_array_kind(v.cls_id) && !sp_poly_is_hash_kind(v.cls_id)) return 0;
    return !sp_bsub_cls_fn || sp_bsub_cls_fn(v) < 0;
  default: return 0;
  }
}
sp_bool sp_poly_eq_slow(sp_RbVal a, sp_RbVal b);
/* The == arms that can walk back into the pair they started from: two arrays
   of any storage kinds, two hashes with poly values, and two user objects
   compared field-wise through the generated hook. A pair the comparison is
   already inside answers "equal", which is what lets `a << a; b << b; a == b`
   finish and is the answer CRuby's rb_exec_recursive_paired gives.

   Split out rather than guarded at the top of sp_poly_eq so the value types --
   Time, Rational, Range, Complex, IO, the primitive-keyed hashes -- never push
   a frame: none of them can contain a Ruby object, so none of them can meet
   itself, and sp_poly_eq is hot enough that an unconditional push would be
   felt by every comparison in a program that has no cycles at all. */
sp_bool sp_poly_eq_deep(sp_RbVal a, sp_RbVal b);
/* sp_sym_name_fn is now an extern hook (sp_gc.h / sp_gc.c) so cold lib readers
   like sp_json.c can resolve symbol names too; the generated TU still sets it. */
sp_int sp_poly_arr_cmp(sp_RbVal a, sp_RbVal b, sp_bool *comparable);
/* A user class that mixes in Comparable defines `<=>` in generated code, which
   the runtime archive cannot call directly. The generated TU installs
   sp_obj_cmp_hook to dispatch `<=>` by cls_id; sp_poly_cmp consults it for two
   user objects so no-block sort/min/max/clamp compare correctly. A nil `<=>`
   result clears *comparable, which the callers turn into an ArgumentError. */
typedef sp_int (*sp_obj_cmp_fn)(sp_RbVal a, sp_RbVal b, sp_bool *comparable);
#ifdef SPINEL_EXT_HOST
extern sp_obj_cmp_fn sp_obj_cmp_hook_lib;
#define sp_obj_cmp_hook sp_obj_cmp_hook_lib
extern sp_bool (*sp_obj_comparable_hook_lib)(int cls_id);
#define sp_obj_comparable_hook sp_obj_comparable_hook_lib
#else
static sp_obj_cmp_fn sp_obj_cmp_hook = NULL;
extern sp_obj_cmp_fn sp_obj_cmp_hook_lib;
static sp_bool (*sp_obj_comparable_hook)(int cls_id) = NULL;
extern sp_bool (*sp_obj_comparable_hook_lib)(int cls_id);
#endif
/* `succ` of a program's class, for the Range walk (sp_orange_to_a): the
   generated TU installs the cls_id switch; *ok is false where none answers,
   and a probe only asks, as CRuby's respond_to?(:succ) check comes first.
   Probe 2 asks instead whether the class is a Numeric, probe 3 whether its
   to_int answers an Integer. */
typedef sp_RbVal (*sp_obj_succ_fn)(sp_RbVal v, int probe, sp_bool *ok);
#ifdef SPINEL_EXT_HOST
extern sp_obj_succ_fn sp_obj_succ_hook_lib;
#define sp_obj_succ_hook sp_obj_succ_hook_lib
#else
static sp_obj_succ_fn sp_obj_succ_hook = NULL;
extern sp_obj_succ_fn sp_obj_succ_hook_lib;
#endif
/* `infinite?` of a program's class, for an infinite Float's <=>: CRuby's
   flo_cmp asks the operand before #coerce (rb_check_funcall), so an object
   that says it is infinite compares equal to the infinity of its sign. The
   generated TU installs the cls_id switch; *ok is false where none answers. */
typedef sp_RbVal (*sp_obj_infinite_fn)(sp_RbVal v, sp_bool *ok);
#ifdef SPINEL_EXT_HOST
extern sp_obj_infinite_fn sp_obj_infinite_hook_lib;
#define sp_obj_infinite_hook sp_obj_infinite_hook_lib
#else
static sp_obj_infinite_fn sp_obj_infinite_hook = NULL;
extern sp_obj_infinite_fn sp_obj_infinite_hook_lib;
#endif
#define SP_IS_BUILTIN_ARRAY(id) ((id) == SP_BUILTIN_INT_ARRAY || (id) == SP_BUILTIN_STR_ARRAY || \
                                 (id) == SP_BUILTIN_FLT_ARRAY || (id) == SP_BUILTIN_POLY_ARRAY)
/* A String compared with a user object that answers #to_str: CRuby's
   String#<=> converts the operand and compares the strings, and every ordered
   operator and #between? is built on that one method -- so the boxed side of
   the rule lands here, once, rather than in each of their entries. The
   receiver is rooted across the conversion: #to_str allocates, and the string
   reaching a boxed comparison is often a fresh one the caller holds in
   nothing but the argument. The OPERAND's root is one level down, inside
   sp_poly_check_str_obj, which is where both boxed callers meet. */
static SP_O0_INLINE int sp_poly_cmp_to_str(sp_RbVal a, sp_RbVal b, sp_int *out) {
  if (!sp_rbval_is_string(a) || !sp_rbval_string_bytes(a) || b.tag != SP_TAG_OBJ || b.cls_id < 0) return 0;
  SP_GC_ROOT_RBVAL(a);
  const char *s = sp_poly_check_str(b);
  if (!s) return 0;
  *out = sp_str_cmp_bytes(sp_rbval_string_bytes(a), s);
  return 1;
}
/* A three-way compare cannot say "unordered", and NaN is exactly that: it is
   neither less than, equal to, nor greater than anything, itself included.
   Read as a plain (gt - lt) the answer came out 0 -- indistinguishable from
   equal -- so `x <= NaN` and `x >= NaN` answered true, `NaN <=> x` answered
   0 where CRuby answers nil, and `[NaN, 1.0].max` picked a winner where
   CRuby raises. The float sites below report the pair as incomparable
   instead; the operators that IEEE defines as plain false (`<`, `<=`, `>`,
   `>=`) intercept NaN before they get here, and the Comparable users that
   CRuby raises for (max/min/sort/clamp) take the raise this flag gives. */
static SP_INLINE int sp_poly_num_is_nan(sp_RbVal v) {
  return v.tag == SP_TAG_FLT && v.v.f != v.v.f;
}
static SP_INLINE sp_int sp_cmp_float3(sp_float x, sp_float y, sp_bool *comparable) {
  if (x != x || y != y) { *comparable = FALSE; return 0; }
  *comparable = TRUE;
  return (x > y) - (x < y);
}
static SP_O0_INLINE sp_int sp_poly_cmp(sp_RbVal a, sp_RbVal b, sp_bool *comparable) { /* same reasoning as the arithmetic fast paths: two plain numbers match no branch below until the numeric one, eight tests later */ if ((a.tag == SP_TAG_FLT || a.tag == SP_TAG_INT) && (b.tag == SP_TAG_FLT || b.tag == SP_TAG_INT)) { if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) { *comparable = TRUE; return (a.v.i > b.v.i) - (a.v.i < b.v.i); } if (a.tag != b.tag) { int _m = a.tag == SP_TAG_INT ? sp_int_flt_cmp(a.v.i, b.v.f) : -sp_int_flt_cmp(b.v.i, a.v.f); if (_m == 2 || _m == -2) { *comparable = FALSE; return 0; } *comparable = TRUE; return _m; } return sp_cmp_float3(a.v.f, b.v.f, comparable); } if (a.tag == SP_TAG_CLASS && b.tag == SP_TAG_CLASS && sp_class_cmp_fn) { sp_RbVal _c = sp_class_cmp_fn(a, b); *comparable = _c.tag == SP_TAG_INT; return *comparable ? _c.v.i : 0; } /* A user class's own `<=>` comes first, exactly as its own &/|/^ does (#3501): the Rational arm below answers for the RECEIVER's sake and a user object is not one of its operands, so `Fixed.new(1) < Rational(1,2)` reported the comparison as failed even though the class compares them perfectly well (#4038). */ /* a Time or Array subclass of the program's with its own `<=>` (sp_poly_bsub_obj) */ if (SP_UNLIKELY(sp_bsub_cls_fn != NULL) && a.tag == SP_TAG_OBJ && a.cls_id < 0) { sp_int _sr; if (sp_poly_bsub_cmp(a, b, &_sr, comparable)) return _sr; } /* a Hash or an Array the program reopens with a <=> of its own: that method answers (sp_builtin_cmp_fn), once: its builtin fallback before the def comes back here with the same pair, which then compares as the builtin */ if (SP_UNLIKELY(sp_builtin_cmp_fn != NULL) && a.tag == SP_TAG_OBJ && (sp_poly_is_hash_kind(a.cls_id) || sp_poly_is_array_kind(a.cls_id)) && !sp_poly_recur_seen(SP_POLY_RECUR_BCMP_PAIR, a.v.p, b.v.p)) { int _hm = sp_poly_recur_push(SP_POLY_RECUR_BCMP_PAIR, a.v.p, b.v.p); sp_int _hc = 0; sp_bool _hok = FALSE; int _hh = sp_builtin_cmp_fn(a, b, &_hc, &_hok); sp_poly_recur_pop(_hm); if (_hh) { *comparable = _hok; return _hok ? _hc : 0; } } if (a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_TIME || a.cls_id == SP_BUILTIN_RANGE) && sp_obj_cmp_hook && !sp_poly_recur_seen(SP_POLY_RECUR_BHOOK, sp_bhook_cls_key(a.cls_id), sp_bhook_op_key("<=>"))) { int _bm = sp_poly_recur_push(SP_POLY_RECUR_BHOOK, sp_bhook_cls_key(a.cls_id), sp_bhook_op_key("<=>")); sp_bool _bok = FALSE; sp_int _br = sp_obj_cmp_hook(a, b, &_bok); sp_poly_recur_pop(_bm); if (_bok) { *comparable = TRUE; return _br; } } if (a.tag == SP_TAG_OBJ && (a.cls_id >= 0 || a.cls_id == SP_BUILTIN_MATCHDATA) && sp_obj_cmp_hook) return sp_obj_cmp_hook(a, b, comparable); /* a Numeric of the program's own beside a real number compares as the Float its #to_f answers, the pair Numeric#coerce makes; the arms below read it as 0 (a Bignum) or as no number at all */ if (SP_UNLIKELY(sp_poly_is_user_obj(b)) && sp_poly_tower_p(a) && !(a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX)) { SP_GC_ROOT_RBVAL(a); /* across the user #to_f */ sp_float _f; if (sp_poly_numeric_obj_f(b, &_f)) return sp_poly_cmp(a, sp_box_float(_f), comparable); } if (sp_poly_is_brat(a) || sp_poly_is_brat(b) || sp_poly_is_rational(a) || sp_poly_is_rational(b)) { if (sp_poly_num_is_nan(a) || sp_poly_num_is_nan(b)) { *comparable = FALSE; return 0; } if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) { sp_float _af = sp_poly_to_f(a), _bf = sp_poly_to_f(b); return sp_cmp_float3(_af, _bf, comparable); } int _oka = sp_poly_is_brat(a) || sp_poly_is_rational(a) || a.tag == SP_TAG_INT || a.tag == SP_TAG_BIGINT; int _okb = sp_poly_is_brat(b) || sp_poly_is_rational(b) || b.tag == SP_TAG_INT || b.tag == SP_TAG_BIGINT; if (_oka && _okb) { *comparable = TRUE; return sp_brat_cmp_poly(a, b); } *comparable = FALSE; return 0; } if (a.tag == SP_TAG_OBJ && b.tag == SP_TAG_OBJ && SP_IS_BUILTIN_ARRAY(a.cls_id) && SP_IS_BUILTIN_ARRAY(b.cls_id)) return sp_poly_arr_cmp(a, b, comparable); if (a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT) { if (sp_poly_num_is_nan(a) || sp_poly_num_is_nan(b)) { *comparable = FALSE; return 0; } /* against a Float, exactly (sp_bigint_cmp_f): sp_poly_as_bigint below would
   truncate the Float into a bignum */ if ((a.tag == SP_TAG_BIGINT && b.tag == SP_TAG_FLT) || (b.tag == SP_TAG_BIGINT && a.tag == SP_TAG_FLT)) { int _c = a.tag == SP_TAG_BIGINT ? sp_bigint_cmp_f((sp_Bigint *)a.v.p, b.v.f) : sp_bigint_cmp_f((sp_Bigint *)b.v.p, a.v.f); *comparable = _c != 2; if (_c == 2) return 0; return a.tag == SP_TAG_BIGINT ? _c : -_c; } /* a value that is no number beside a Bignum compares with nothing: sp_poly_as_bigint reads it as 0, so `2**70 <=> :a` answered 1 and `<` false where CRuby answers nil and fails */ if (!sp_poly_tower_p(a) || !sp_poly_tower_p(b)) { *comparable = FALSE; return 0; } sp_Bigint *ba = sp_poly_as_bigint(a), *bb = sp_poly_as_bigint(b); if (ba && bb) { *comparable = TRUE; return sp_bigint_cmp(ba, bb); } if (sp_poly_numeric_p(a) && sp_poly_numeric_p(b)) { sp_float af = sp_poly_to_f(a), bf = sp_poly_to_f(b); return sp_cmp_float3(af, bf, comparable); } *comparable = FALSE; return 0; } if (sp_poly_numeric_p(a) && sp_poly_numeric_p(b)) { sp_float af = sp_poly_to_f(a), bf = sp_poly_to_f(b); return sp_cmp_float3(af, bf, comparable); } if (sp_rbval_is_string(a) && sp_rbval_is_string(b)) { if (sp_rbval_string_bytes(a) == NULL || sp_rbval_string_bytes(b) == NULL) { *comparable = (sp_rbval_string_bytes(a) == sp_rbval_string_bytes(b)); return 0; } *comparable = TRUE; return sp_str_cmp_bytes(sp_rbval_string_bytes(a), sp_rbval_string_bytes(b)); } { sp_int _sc; if (sp_poly_cmp_to_str(a, b, &_sc)) { *comparable = TRUE; return _sc; } } if (a.tag == SP_TAG_SYM && b.tag == SP_TAG_SYM) { *comparable = TRUE; if (sp_sym_name_fn) { /* byte-exact: a name may hold a NUL, and strcmp would call `:"a\0b"` equal to `:a` and order them arbitrarily (#nul symbols) */ const char *_na = sp_sym_name_fn((sp_sym)a.v.i), *_nb = sp_sym_name_fn((sp_sym)b.v.i); int _r = strcmp(_na, _nb); /* strcmp decides whenever the names differ before any NUL, and agrees with a byte-exact compare when it does. Only a TIE can hide a difference past an embedded NUL -- `:"a\0b"` against `:a` -- so the byte-exact compare runs just there (#nul symbols), keeping the ordinary comparison one pass. */ if (_r == 0) _r = sp_str_cmp_bytes(_na, _nb); /* Symbol#<=> answers -1/0/1, not strcmp's distance */ return (_r > 0) - (_r < 0); } return (a.v.i > b.v.i) - (a.v.i < b.v.i); } if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_TIME && b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_TIME && a.v.p && b.v.p) { if (SP_UNLIKELY(sp_time_cmp_check_fn != NULL)) sp_time_cmp_check_fn(a, b); *comparable = TRUE; return sp_timev_cmp(*(sp_Time *)a.v.p, *(sp_Time *)b.v.p); } /* a boxed handle of the IO family answers as its typed <=> does: identity, or the mtime order of two stats (#sort over stats) */ if (a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_IO || a.cls_id == SP_BUILTIN_DIR)) { sp_RbVal _r = a.cls_id == SP_BUILTIN_IO ? sp_io_cmp((sp_File *)a.v.p, b) : sp_Dir_cmp((sp_Dir *)a.v.p, b); *comparable = _r.tag == SP_TAG_INT; return *comparable ? _r.v.i : 0; } /* (not again for a pair of Hashes or Arrays a reopened <=> is already asking about: its builtin fallback, before the def, comes back here, and nothing else compares them) */ if (a.tag == SP_TAG_OBJ && sp_obj_cmp_hook && !((sp_poly_is_hash_kind(a.cls_id) || sp_poly_is_array_kind(a.cls_id)) && sp_poly_recur_seen(SP_POLY_RECUR_BCMP_PAIR, a.v.p, b.v.p))) return sp_obj_cmp_hook(a, b, comparable); *comparable = FALSE; return 0; }
/* Lexicographic <=> between two boxed int arrays (Array#<=> over int elems),
   so Array#max/min/sort work on an array of int pairs ([delta, idx] tuples). */
/* sp_poly_cmp_int_arrays: moved to lib/sp_cold.c */
sp_int sp_poly_cmp_int_arrays(sp_RbVal a, sp_RbVal b, sp_bool *comparable);
/* CRuby's Comparable operators raise on incomparable operands ("comparison
   of Float with nil failed"), they do not answer false. */
static const char *sp_cmperr_desc(sp_RbVal v);
const char *sp_poly_class_name(sp_RbVal v);
static SP_O0_INLINE void sp_poly_cmp_fail(sp_RbVal a, sp_RbVal b) {
  sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed",
                                           sp_poly_class_name(a), sp_cmperr_desc(b)));
}
/* The `<=>` operator: sp_poly_cmp when the operands are mutually comparable,
   else Object#<=> -- 0 when they are the same object, nil otherwise. nil and
   the booleans are value-identity singletons, so `nil <=> nil` is 0 (while
   `nil < nil` still raises, since NilClass does not mix in Comparable). */
/* A user class's own comparison, when it defines one. sp_poly_cmp knows only
   the builtin orderings, so a boxed user object failed the comparison instead
   of calling the method the class wrote (#3501). */
/* Is v a builtin value whose class has no `op` of its own, so that CRuby's
   lookup finds Object's (the program's, when it defines one): true, false
   and nil, and the values without Comparable, for <, <=, > and >=; and of
   those the ones without a <=> of their own (an Array has one, a Hash
   none) for <=>. A Complex undefines the four, and answers NoMethodError. */
int sp_poly_kernel_op_recv(sp_RbVal v, const char *op);

static SP_O0_INLINE int sp_poly_user_cmp(const char *op, sp_RbVal a, sp_RbVal b, sp_RbVal *out) {
  if (!sp_user_binop_hook) return 0;
  /* (an object of the program's subclass of Array or Hash takes its class's
     id first: its own operator answers before Object's) */
  /* (a Rational, Complex or Regexp is asked too: a reopening's == is Object's guarded method, under the builtin's id) */
  if (!(a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_MATCHDATA || a.cls_id == SP_BUILTIN_RATIONAL || a.cls_id == SP_BUILTIN_COMPLEX ||
                                a.cls_id == SP_BUILTIN_REGEX)) && !sp_poly_is_user_obj(a) &&
      !sp_poly_is_user_obj(a = sp_poly_bsub_obj(a)) && !sp_poly_kernel_op_recv(a, op)) return 0;
  sp_bool h = FALSE;
  sp_RbVal r = sp_user_binop_hook(op, a, b, &h);
  if (!h) return 0;
  *out = r;
  return 1;
}
int sp_poly_bsub_cmp(sp_RbVal a, sp_RbVal b, sp_int *r, sp_bool *comparable);
#define SP_POLY_USER_CMP(OP) do { sp_RbVal _u; if (sp_poly_user_cmp(OP, a, b, &_u)) return sp_poly_truthy(_u); } while (0)
/* The numeric coerce protocol from the ARGUMENT side: `5 < obj` is CRuby's
   `a, b = obj.coerce(5); a < b`, and `5.div(obj)` the same with div. Only the
   arithmetic operators consulted the hook (through sp_poly_binop_bad, #3960):
   sp_poly_cmp knows no ordering that pairs a number with a user object, and
   the named methods below converted the object to a number, so both answered
   where CRuby coerces. The receiver must NOT itself be a user object: that
   side is sp_poly_user_cmp's, and taking both here would let a coerce that
   answers its own operand recurse. */
static SP_O0_INLINE int sp_poly_coerce_binop(const char *op, sp_RbVal a, sp_RbVal b, sp_RbVal *out) {
  /* Only a NUMBER asks. CRuby reaches coerce from Numeric's own operators, so
     `"abc" < money` is a failed comparison however willing the object is to
     coerce -- and these entries serve every boxed value, not just numbers.
     Without this the protocol answered for a String, Symbol, Time or Array
     receiver: exactly the silent wrong answer it exists to remove. */
  if (!(sp_poly_numeric_p(a) || sp_poly_is_rational(a) || sp_poly_is_brat(a) ||
        (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX &&
         sp_complex_coerce_op_p(op)))) return 0;
  if (sp_poly_is_user_obj(a) || !sp_poly_is_user_obj(b) || !sp_user_coerce_hook) return 0;
  sp_bool h = FALSE;
  sp_RbVal r = sp_user_coerce_hook(op, a, b, &h);
  if (!h) return 0;
  *out = r;
  return 1;
}
/* the comparisons the protocol routes: CRuby asks their #coerce without
   error (rb_num_coerce_cmp, rb_num_coerce_relop), so a nil answer declines
   rather than raising, as it does for the arithmetic of rb_num_coerce_bin */
static inline int sp_coerce_cmp_op_p(const char *op) {
  return strcmp(op, "<=>") == 0 || strcmp(op, "<") == 0 || strcmp(op, ">") == 0 ||
         strcmp(op, "<=") == 0 || strcmp(op, ">=") == 0;
}
#define SP_POLY_COERCE_CMP(OP) do { sp_RbVal _u; if (sp_poly_coerce_binop(OP, a, b, &_u)) return sp_poly_truthy(_u); } while (0)
/* the same guard for a method whose answer is the boxed value itself */
#define SP_POLY_COERCE_NUM(OP) do { sp_RbVal _u; if (sp_poly_coerce_binop(OP, a, b, &_u)) return _u; } while (0)
/* A user's or a coerce's `<=>` answer as an Integer or nil: out of line, so
   sp_poly_spaceship keeps the size that lets a sort's comparator inline it
   (the unbox's error arm in its body did not). A Float, Bignum or Rational
   answer counts by its sign, as rb_cmpint reads it: 0.25 is not cut to 0,
   and 2**70 does not raise RangeError. */
static SP_O0_INLINE SP_NOINLINE SP_COLD sp_oint sp_spaceship_answer(sp_RbVal u) {
  if (u.tag == SP_TAG_FLT || u.tag == SP_TAG_BIGINT || sp_poly_is_rational(u) || sp_poly_is_brat(u)) {
    sp_bool ok = FALSE;
    sp_int c = sp_poly_cmp(u, sp_box_int(0), &ok);
    return sp_oint_of(ok ? (c > 0) - (c < 0) : 0);   /* NaN is neither > 0 nor < 0 */
  }
  return sp_unbox_oint(u);
}
/* The body, inlined where a hot loop compares (a sort's comparator); the
   function below is the one every other caller shares */
static SP_INLINE sp_oint sp_poly_spaceship_rest(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_bool sp_poly_lt(sp_RbVal a, sp_RbVal b);   /* below: the boxed relational operators */
static SP_INLINE sp_bool sp_poly_gt(sp_RbVal a, sp_RbVal b);
/* An infinite Float's <=> against a program object: flo_cmp asks the object
   #infinite? before #coerce. A truthy answer is read by its sign, as
   rb_cmpint reads it: a number by its own sign, anything else by what its
   `> 0` and `< 0` answer through the boxed relational operators (so `true`
   is CRuby's NoMethodError and "1" its ArgumentError, not a 1). The
   Float's own sign makes the pair equal, the other puts the object on its
   side; a false or nil answer puts the object below +Infinity and above
   -Infinity. *asked stays FALSE where no class of the program answers, and
   the comparison goes on to the coerce protocol. */
static SP_O0_INLINE SP_NOINLINE SP_COLD sp_oint sp_poly_spaceship_infinite(sp_RbVal a, sp_RbVal b, sp_bool *asked) {
  *asked = FALSE;
  if (!sp_obj_infinite_hook) return sp_oint_nil();
  sp_bool ok = FALSE;
  sp_RbVal r = sp_obj_infinite_hook(b, &ok);
  if (!ok) return sp_oint_nil();
  *asked = TRUE;
  int pos = a.v.f > 0.0;
  if (!sp_poly_truthy(r)) return sp_oint_of(pos ? 1 : -1);
  sp_int s;
  if (r.tag == SP_TAG_INT || r.tag == SP_TAG_BIGINT || r.tag == SP_TAG_FLT ||
      sp_poly_is_rational(r) || sp_poly_is_brat(r)) {
    sp_oint j = sp_spaceship_answer(r);
    s = j.nil ? 0 : j.v;
  }
  else {
    SP_GC_ROOT_RBVAL(r);
    if (sp_poly_gt(r, sp_box_int(0))) s = 1;
    else if (sp_poly_lt(r, sp_box_int(0))) s = -1;
    else s = 0;
  }
  return sp_oint_of(pos ? (s > 0 ? 0 : 1) : (s < 0 ? 0 : -1));
}
#define SP_POLY_INFINITE_CMP_P(a, b) \
  SP_UNLIKELY(sp_poly_is_user_obj(b) && (a).tag == SP_TAG_FLT && isinf((a).v.f))
static SP_INLINE sp_oint sp_poly_spaceship_body(sp_RbVal a, sp_RbVal b) {
  { sp_RbVal _u; if (sp_poly_user_cmp("<=>", a, b, &_u))
      return sp_spaceship_answer(_u); }
  if (SP_POLY_INFINITE_CMP_P(a, b)) {
    sp_bool _asked; sp_oint _r = sp_poly_spaceship_infinite(a, b, &_asked);
    if (_asked) return _r;
  }
  { sp_RbVal _u; if (sp_poly_coerce_binop("<=>", a, b, &_u))
      return sp_spaceship_answer(_u); }
  return sp_poly_spaceship_rest(a, b);
}
/* Complex#<=> (sp_poly_cold.c): the real parts compared when neither side
   has an imaginary part, nil otherwise or against an operand that is no
   number. sp_poly_cmp has no Complex arm, since `<` and the other ordered
   operators are not Complex methods, so a boxed Complex compared as nil. */
sp_oint sp_complex_cmp_poly(sp_Complex a, sp_RbVal b);
sp_oint sp_poly_complex_cmp(sp_RbVal a, sp_RbVal b);
static SP_INLINE int sp_poly_complex_cmp_p(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) return 1;
  /* a real number's <=> takes a Complex through its #coerce */
  return b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX &&
         (a.tag == SP_TAG_INT || a.tag == SP_TAG_FLT || a.tag == SP_TAG_BIGINT ||
          (a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_RATIONAL || a.cls_id == SP_BUILTIN_BIG_RATIONAL)));
}
/* what follows the program's own <=> and #coerce: asked once each, so a
   caller that tried them itself goes on here */
static SP_INLINE sp_oint sp_poly_spaceship_rest(sp_RbVal a, sp_RbVal b) {
  if (SP_UNLIKELY(sp_poly_complex_cmp_p(a, b))) return sp_poly_complex_cmp(a, b);
  sp_bool comparable; sp_int cmp = sp_poly_cmp(a, b, &comparable);
  if (comparable) return sp_oint_of(cmp);
  if (a.tag == b.tag &&
      (a.tag == SP_TAG_NIL || (a.tag == SP_TAG_BOOL && a.v.b == b.v.b)))
    return sp_oint_of(0);
  /* A Comparable program object's default was already answered by the hook:
     retrying equality repeats it or bypasses Numeric's identity rule. */
  if (sp_poly_is_user_obj(a) && sp_obj_comparable_hook &&
      sp_obj_comparable_hook(a.cls_id)) return sp_oint_nil();
  /* the default Object#<=> answers 0 when the operands are ==, nil otherwise
     -- so an object compared with itself is 0, not nil (#3017) */
  if (sp_poly_rb_equal_nan_apart(a, b)) return sp_oint_of(0);
  return sp_oint_nil();
}
static SP_O0_INLINE sp_oint sp_poly_spaceship(sp_RbVal a, sp_RbVal b) { return sp_poly_spaceship_body(a, b); }
/* `a <=> b` read as a value: a program's <=> (or the one #coerce reaches)
   answers whatever it returns, as a call of it does in CRuby (`:cmp`, a
   String, a Bignum, a Float or a Rational), which the sp_oint answer above
   cannot carry */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_spaceship_v(sp_RbVal a, sp_RbVal b) {
  sp_RbVal u;
  if (sp_poly_user_cmp("<=>", a, b, &u)) return u;
  if (SP_POLY_INFINITE_CMP_P(a, b)) {
    sp_bool asked; sp_oint r = sp_poly_spaceship_infinite(a, b, &asked);
    if (asked) return sp_box_oint(r);
  }
  if (sp_poly_coerce_binop("<=>", a, b, &u))
    return u;
  /* neither answered: the rest, without asking #coerce a second time */
  return sp_box_oint(sp_poly_spaceship_rest(a, b));
}
/* String#<=> alone falls back to rb_invcmp: an operand that is neither a
   string nor convertible by #to_str is asked to compare itself AGAINST the
   string and its answer is negated, giving nil when the operand's class has
   no `<=>` of its own or answers nil with one. Spinel raised NoMethodError
   naming String#<=>, a method String has, for every such class.

   It cannot live in sp_poly_cmp, where the ordinary comparison ends: a
   Symbol receiver is boxed as its NAME, so a String operand pair there
   may be `:s <=> obj`, which CRuby answers nil -- Integer, Float, Symbol,
   Array and nil all do. Only the emitter knows which receiver it had, so the
   rule sits in a helper it calls for a String and nothing else.

   rb_cmpint normalizes before the negation, so a class answering 7 orders
   the pair rather than negating to -7. */
sp_oint sp_str_cmp_obj(const char *s, sp_RbVal o);
/* nil has no `<`, `<=`, `>`, `>=`, `between?` or `clamp`. CRuby answers
   NoMethodError for those, not Comparable's ArgumentError -- that one is for
   a pair whose `<=>` says nil, which is a different complaint and belongs to
   the RIGHT operand being incomparable. The typed path already raises this
   from its nil test (#3505); a boxed nil reached the comparison instead
   and was told it was incomparable, so `v > 0` raised the wrong class and
   `v.clamp(0, 5)` answered nil rather than raising at all. */
static SP_O0_INLINE int sp_poly_recv_nil(sp_RbVal v) {
  return v.tag == SP_TAG_NIL;
}
SP_NORETURN SP_COLD static void sp_poly_nil_nomethod(const char *op) {
  sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for nil", op));
  for (;;) {}   /* sp_raise_cls does not return */
}
#define SP_POLY_NIL_RECV(OP) do { if (SP_UNLIKELY(sp_poly_recv_nil(a))) sp_poly_nil_nomethod(OP); } while (0)
/* The same test where the emitter, not a helper, owns the comparison --
   `between?` renders as two sp_poly_cmp_ck calls, and only the call site
   knows which method was written. A program object without Comparable
   raises NoMethodError here too, before the spaceship comparison. */
/* Set at start-up (main) when the program may give a builtin value a
   comparison it lacks: it mixes Comparable into, or defines <, <=, >, >=,
   between? or clamp in, a builtin class, Object or Kernel, or at the top
   level. */
/* Both are the generated unit's: lib/sp_poly_cold.c reaches them through
   sp_poly_cmp_ans, and a private copy there would stay unset. */
#ifdef SPINEL_EXT_HOST
extern sp_bool sp_cmp_builtin_open;
#else
sp_bool sp_cmp_builtin_open = 0;
#endif
/* Set at start-up when the program mixes Comparable into Hash: only then
   has a Hash between? and clamp */
#ifdef SPINEL_EXT_HOST
extern sp_bool sp_hash_comparable;
#else
sp_bool sp_hash_comparable = 0;
#endif
/* The program's exception classes that do so (an exception of one shares
   the builtin exception id): a NULL-ended list, or NULL */
#ifdef SPINEL_EXT_HOST
extern const char *const *sp_cmp_exc_open;
#else
const char *const *sp_cmp_exc_open = NULL;
#endif
/* Is v a builtin value whose class has none of <, <=, >, >=, between? and
   clamp (no Comparable): true, false, an Array, a Range, a Proc, a Method,
   a Regexp, a MatchData, an exception, a bare Object.new? */
static SP_O0_INLINE int sp_poly_lacks_cmp(sp_RbVal v) {
  if (sp_cmp_builtin_open) return 0;
  if (v.tag == SP_TAG_BOOL) return 1;
  if (v.tag != SP_TAG_OBJ || v.cls_id >= 0) return 0;
  switch (v.cls_id) {
    case SP_BUILTIN_PROC: case SP_BUILTIN_RANGE: case SP_BUILTIN_FLOAT_RANGE:
    case SP_BUILTIN_STR_RANGE: case SP_BUILTIN_TIME_RANGE: case SP_BUILTIN_OBJ_RANGE:
    case SP_BUILTIN_OBJECT: case SP_BUILTIN_METHOD:
    case SP_BUILTIN_REGEX: case SP_BUILTIN_MATCHDATA: case SP_BUILTIN_COMPLEX:
      return 1;
    case SP_BUILTIN_EXCEPTION:
      for (int i = 0; sp_cmp_exc_open && sp_cmp_exc_open[i]; i++)
        if (sp_exc_is_a((volatile sp_Exception *)v.v.p, sp_cmp_exc_open[i])) return 0;
      return 1;
    default: break;
  }
  /* (an instance of a program's Array subclass is its class's to answer) */
  if (sp_poly_is_array_kind(v.cls_id)) return !(sp_bsub_cls_fn && sp_bsub_cls_fn(v) >= 0);
  return 0;
}
static SP_O0_INLINE void sp_poly_recv_ck(sp_RbVal v, const char *op) {
  if (SP_UNLIKELY(sp_poly_recv_nil(v))) sp_poly_nil_nomethod(op);
  if (sp_poly_is_user_obj(v)) {
    if (!sp_obj_comparable_hook || !sp_obj_comparable_hook(v.cls_id)) sp_raise_nomethod(sp_nomethod_msg(op, v));
  }
  /* CRuby's NoMethodError, not Comparable's ArgumentError */
  else if (SP_UNLIKELY(sp_poly_lacks_cmp(v))) sp_raise_nomethod(sp_nomethod_msg(op, v));
  /* a Hash's <, <=, > and >= are its subset tests: it has no between? or clamp */
  else if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id) && !sp_hash_comparable &&
                       (strcmp(op, "between?") == 0 || strcmp(op, "clamp") == 0)))
    sp_raise_nomethod(sp_nomethod_msg(op, v));
}
/* Module#< / <= / > / >= on a boxed class: ordered by the class graph, and a
   non-class operand raises as CRuby does. Two unrelated classes answer nil
   there, which a bool result can only carry as false. */
static SP_O0_INLINE int sp_poly_class_ord(sp_RbVal a, sp_RbVal b, sp_int *r) {
  if (a.tag != SP_TAG_CLASS || !sp_class_cmp_fn) return 0;
  if (b.tag != SP_TAG_CLASS) sp_raise_cls("TypeError", "compared with non class/module");
  sp_RbVal c = sp_class_cmp_fn(a, b);
  if (c.tag != SP_TAG_INT) return -1;
  *r = c.v.i;
  return 1;
}
#define SP_POLY_CLASS_CMP(REL) do { sp_int _r = 0; int _k = sp_poly_class_ord(a, b, &_r); if (_k) return _k > 0 && _r REL 0; } while (0)
/* The Integer test can come ahead of SP_POLY_NIL_RECV and
   SP_POLY_CLASS_CMP: they match a nil or a Class receiver only. */
static sp_bool sp_poly_lt_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_bool sp_poly_lt(sp_RbVal a, sp_RbVal b) { if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) return a.v.i < b.v.i; return sp_poly_lt_slow(a, b); }
static SP_O0_INLINE sp_bool sp_poly_lt_slow(sp_RbVal a, sp_RbVal b) { SP_POLY_CLASS_CMP(<); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return a.v.i < b.v.i;   /* see sp_poly_eq */ if (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_hash_kind(a.cls_id)) return sp_poly_hash_rel(a, b, 0);   /* Hash#<: the subset test */ SP_POLY_USER_CMP("<"); SP_POLY_NIL_RECV("<"); sp_poly_recv_ck(a, "<"); SP_POLY_COERCE_CMP("<"); if ((sp_poly_num_is_nan(a) || sp_poly_num_is_nan(b)) && sp_poly_tower_p(a) && sp_poly_tower_p(b)) return FALSE; sp_bool comparable; sp_int cmp = sp_poly_cmp(a, b, &comparable); if (!comparable) sp_poly_cmp_fail(a, b); return cmp < 0; }
static sp_bool sp_poly_le_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_bool sp_poly_le(sp_RbVal a, sp_RbVal b) { if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) return a.v.i <= b.v.i; return sp_poly_le_slow(a, b); }
static SP_O0_INLINE sp_bool sp_poly_le_slow(sp_RbVal a, sp_RbVal b) { SP_POLY_CLASS_CMP(<=); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return a.v.i <= b.v.i;   /* see sp_poly_eq */ if (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_hash_kind(a.cls_id)) return sp_poly_hash_rel(a, b, 1);   /* Hash#<=: the subset test */ SP_POLY_USER_CMP("<="); SP_POLY_NIL_RECV("<="); sp_poly_recv_ck(a, "<="); SP_POLY_COERCE_CMP("<="); if ((sp_poly_num_is_nan(a) || sp_poly_num_is_nan(b)) && sp_poly_tower_p(a) && sp_poly_tower_p(b)) return FALSE; sp_bool comparable; sp_int cmp = sp_poly_cmp(a, b, &comparable); if (!comparable) sp_poly_cmp_fail(a, b); return cmp <= 0; }
static sp_bool sp_poly_gt_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_bool sp_poly_gt(sp_RbVal a, sp_RbVal b) { if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) return a.v.i > b.v.i; return sp_poly_gt_slow(a, b); }
static SP_O0_INLINE sp_bool sp_poly_gt_slow(sp_RbVal a, sp_RbVal b) { SP_POLY_CLASS_CMP(>); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return a.v.i > b.v.i;   /* see sp_poly_eq */ if (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_hash_kind(a.cls_id)) return sp_poly_hash_rel(a, b, 2);   /* Hash#>: the subset test */ SP_POLY_USER_CMP(">"); SP_POLY_NIL_RECV(">"); sp_poly_recv_ck(a, ">"); SP_POLY_COERCE_CMP(">"); if ((sp_poly_num_is_nan(a) || sp_poly_num_is_nan(b)) && sp_poly_tower_p(a) && sp_poly_tower_p(b)) return FALSE; sp_bool comparable; sp_int cmp = sp_poly_cmp(a, b, &comparable); if (!comparable) sp_poly_cmp_fail(a, b); return cmp > 0; }
static sp_bool sp_poly_ge_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_bool sp_poly_ge(sp_RbVal a, sp_RbVal b) { if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) return a.v.i >= b.v.i; return sp_poly_ge_slow(a, b); }
static SP_O0_INLINE sp_bool sp_poly_ge_slow(sp_RbVal a, sp_RbVal b) { SP_POLY_CLASS_CMP(>=); if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return a.v.i >= b.v.i;   /* see sp_poly_eq */ if (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_hash_kind(a.cls_id)) return sp_poly_hash_rel(a, b, 3);   /* Hash#>=: the subset test */ SP_POLY_USER_CMP(">="); SP_POLY_NIL_RECV(">="); sp_poly_recv_ck(a, ">="); SP_POLY_COERCE_CMP(">="); if ((sp_poly_num_is_nan(a) || sp_poly_num_is_nan(b)) && sp_poly_tower_p(a) && sp_poly_tower_p(b)) return FALSE; sp_bool comparable; sp_int cmp = sp_poly_cmp(a, b, &comparable); if (!comparable) sp_poly_cmp_fail(a, b); return cmp >= 0; }
/* A typed Bignum compared with a boxed value (codegen's
   emit_bigint_cmp_inexact), in either order: an Integer at run time
   compares as a bigint, as the typed Bignum arm does, and any other value
   -- a Rational, a Float, a program object -- the way sp_poly_eq and
   sp_poly_lt compare it (sp_poly_as_bigint read a Rational as 0). */
static SP_INLINE sp_Bigint *sp_poly_int_as_bigint(sp_RbVal v) {
  return v.tag == SP_TAG_BIGINT ? (sp_Bigint *)v.v.p : sp_bigint_new_int(v.v.i);
}
#define SP_BIGINT_POLY_CMP(nm, fn, op) \
  static SP_O0_INLINE SP_NOINLINE SP_COLD sp_bool sp_bigint_poly_##nm##_other(sp_RbVal a, sp_RbVal b) { return fn(a, b); } \
  static SP_INLINE sp_bool sp_bigint_poly_##nm(sp_Bigint *a, sp_RbVal b) { \
    if (SP_UNLIKELY(b.tag != SP_TAG_INT && b.tag != SP_TAG_BIGINT)) \
      return sp_bigint_poly_##nm##_other(sp_box_bigint_or_nil(a), b); \
    return sp_bigint_cmp(a, sp_poly_int_as_bigint(b)) op 0; } \
  static SP_INLINE sp_bool sp_poly_bigint_##nm(sp_RbVal a, sp_Bigint *b) { \
    if (SP_UNLIKELY(a.tag != SP_TAG_INT && a.tag != SP_TAG_BIGINT)) \
      return sp_bigint_poly_##nm##_other(a, sp_box_bigint_or_nil(b)); \
    return sp_bigint_cmp(sp_poly_int_as_bigint(a), b) op 0; }
SP_BIGINT_POLY_CMP(eq, sp_poly_eq, ==)
SP_BIGINT_POLY_CMP(lt, sp_poly_lt, <)
SP_BIGINT_POLY_CMP(le, sp_poly_le, <=)
SP_BIGINT_POLY_CMP(gt, sp_poly_gt, >)
SP_BIGINT_POLY_CMP(ge, sp_poly_ge, >=)
#undef SP_BIGINT_POLY_CMP
/* `a < b` etc. where a user class's operator may answer a non-bool (ruby-vips'
   Image#> builds an image): the user method's own value, else the builtin
   comparison boxed. */
static SP_O0_INLINE sp_RbVal sp_poly_relop_v(const char *op, sp_RbVal a, sp_RbVal b) {
  sp_RbVal u;
  if (sp_poly_user_cmp(op, a, b, &u)) return u;
  if (op[0] == '<') return sp_box_bool(op[1] == '=' ? sp_poly_le(a, b) : sp_poly_lt(a, b));
  return sp_box_bool(op[1] == '=' ? sp_poly_ge(a, b) : sp_poly_gt(a, b));
}
/* Comparable#between? is defined on `<=>` alone: CRuby computes
   `(self <=> min) >= 0 && (self <=> max) <= 0` and raises "comparison failed"
   when either answers nil. Lowering it to `>=` and `<=` instead would
   answer for a class that defines those two and no `<=>`, where CRuby raises. */
static SP_O0_INLINE sp_bool sp_poly_cmp_ge0(sp_RbVal a, sp_RbVal b) {
  sp_oint c = sp_poly_spaceship(a, b);
  if (c.nil) sp_poly_cmp_fail(a, b);
  return c.v >= 0;
}
static SP_O0_INLINE sp_bool sp_poly_cmp_le0(sp_RbVal a, sp_RbVal b) {
  sp_oint c = sp_poly_spaceship(a, b);
  if (c.nil) sp_poly_cmp_fail(a, b);
  return c.v <= 0;
}
/* ORDERING (min / max / sort and their _by forms), as distinct from the
   Comparable OPERATORS above. nil defines #<=> and not #<=, so CRuby answers
   `nil <=> nil` with 0 -- [nil, nil].min is nil, .sort is the identity, and a
   sort key that is always nil ties everywhere -- while `nil <= nil` is a
   NoMethodError. Only the ordering entry may accept the pair (#4006). */
static SP_O0_INLINE sp_bool sp_poly_order_lt(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_NIL && b.tag == SP_TAG_NIL) return FALSE;
  return sp_poly_lt(a, b);
}
static SP_O0_INLINE sp_bool sp_poly_order_gt(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_NIL && b.tag == SP_TAG_NIL) return FALSE;
  return sp_poly_gt(a, b);
}
/* A typed real ** a Float or Rational: CRuby promotes a negative base with a
   fractional exponent to a Complex. Spinel's float type cannot carry that,
   so the case raises loudly (Math::DomainError, the same class Math.sqrt(-1)
   uses) instead of returning C's silent NaN. See docs/limitations.md. */
static inline sp_float sp_float_pow(sp_float a, sp_float b) {
  if (a < 0 && b != round(b))
    sp_raise_cls("Math::DomainError",
                 "a negative base raised to a fractional power is a Complex (unsupported; use Complex(x) if needed)");
  return pow(a, b);
}
/* An Integer ** a Float, as CRuby's fix_pow: a zero base is 0.0 for any
   exponent that is not negative, a NaN one too (C's pow answers NaN) */
static inline sp_float sp_int_pow_float(sp_int a, sp_float b) {
  if (a == 0 && isnan(b)) return 0.0;
  return sp_float_pow((sp_float)a, b);
}
/* ...the same with the Integer base already read as a double */
static inline sp_float sp_int_pow_float_d(sp_float a, sp_float b) {
  if (a == 0.0 && isnan(b)) return 0.0;
  return sp_float_pow(a, b);
}
/* rb_cmperr operand description: special constants and Floats read as their
   inspect (3, 1.5, nil, true, :sym), everything else as its class name --
   "comparison of VerN with 3 failed", not "... with Integer failed". */
static const char *sp_cmperr_desc(sp_RbVal v) SP_UNUSED;
static SP_O0_INLINE const char *sp_cmperr_desc(sp_RbVal v) {
  switch (v.tag) {
    case SP_TAG_INT: case SP_TAG_FLT: case SP_TAG_BOOL: case SP_TAG_NIL: case SP_TAG_SYM:
      return sp_poly_inspect(v);
    default: return sp_poly_class_name(v);
  }
}
/* An Integer's &, | or ^ operand read out of a box, and a shift count: an
   Integer is itself, and a Bignum, a Float count or an object keeps the
   conversion sp_poly_to_i makes. nil, true, false, a String, a Symbol and a
   container are no Integer, and reading them as one answered `1 & true` as
   1: the operator fails to coerce them ("true can't be coerced into
   Integer"; a Float too), the shift to convert them ("no implicit
   conversion of true into Integer"). A Class or Module is no Integer
   either, nor a String boxed as its handle (SP_BUILTIN_STRBUF). */
static SP_O0_INLINE SP_NOINLINE void sp_int_operand_fail(sp_RbVal v, int shift) {
  if (shift) sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_convert_src_name(v)));
  sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into Integer", sp_cmperr_desc(v)));
}
static inline int sp_int_operand_bad(sp_RbVal v, int shift) {
  switch (v.tag) {
    case SP_TAG_NIL: case SP_TAG_BOOL: case SP_TAG_SYM: case SP_TAG_CLASS: return 1;
    case SP_TAG_FLT: return !shift;
    case SP_TAG_OBJ: return v.cls_id == SP_BUILTIN_STRBUF || sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id);
    default: return 0;
  }
}
static inline sp_int sp_poly_bit_operand(sp_RbVal v, int shift) SP_UNUSED;
static inline sp_int sp_poly_bit_operand(sp_RbVal v, int shift) {
  if (SP_LIKELY(v.tag == SP_TAG_INT)) return v.v.i;
  if (sp_int_operand_bad(v, shift)) sp_int_operand_fail(v, shift);
  if (v.tag == SP_TAG_FLT) return sp_float_to_i_checked(v.v.f);
  /* a Bignum shift count saturates (sp_bigint_shift_count) */
  if (shift && v.tag == SP_TAG_BIGINT && v.v.p) return sp_bigint_shift_count((sp_Bigint *)v.v.p);
  return sp_poly_to_i(v);
}
/* An Integer Range's boxed step: a value that is no number (nil, true, a
   Symbol, a String, a container, a Range) is CRuby's coerce TypeError ("nil
   can't be coerced into Integer"), raised before the zero step's check. A
   program's object is left to the walk's own operators. */
static inline void sp_range_step_num_chk(sp_RbVal s) SP_UNUSED;
static inline void sp_range_step_num_chk(sp_RbVal s) {
  if (SP_LIKELY(s.tag == SP_TAG_INT || s.tag == SP_TAG_FLT || s.tag == SP_TAG_BIGINT)) return;
  if (s.tag == SP_TAG_OBJ && (s.cls_id >= 0 || s.cls_id == SP_BUILTIN_RATIONAL || s.cls_id == SP_BUILTIN_BIG_RATIONAL)) return;
  sp_int_operand_fail(s, 0);
}
/* rb_cmpint-checked comparison: an incomparable pair (nil `<=>`) raises the
   Comparable ArgumentError. Backs the object <,<=,>,>=,between? emitters when
   the user `<=>` can return nil (a TY_INT `<=>` keeps the inline fast path). */
sp_int sp_poly_cmp_ck(sp_RbVal a, sp_RbVal b);
/* A NaN stride is nonzero and the Float count yields no elements.
   Comparing it with <=> instead would raise before computing the count. */
static inline int sp_numeric_step_up(sp_RbVal unit) {
  sp_int sign = unit.tag == SP_TAG_FLT ? (unit.v.f == 0 ? 0 : unit.v.f > 0 ? 1 : -1)
                                      : sp_poly_cmp_ck(unit, sp_box_int(0));
  if (!sign) sp_raise_cls("ArgumentError", "step can't be 0");
  return sign > 0;
}

/* Comparable#==: identity is equal; a nil `<=>` makes it false, never an
   error (CRuby cmp_equal). */
static sp_bool sp_poly_cmp_eq(sp_RbVal a, sp_RbVal b) SP_UNUSED;
/* rb_cmpint for a user `<=>` answer that is no number: nil cannot compare,
   and any other value orders by its own `> 0`. A String's or a Symbol's is
   Comparable#>, whose `<=>` with 0 is nil: "comparison of String with 0
   failed"; true and false have no `>`. Another value is still taken for
   incomparable. */
static sp_int sp_cmpint_rest(sp_RbVal r, sp_bool *comparable) SP_UNUSED;
static SP_O0_INLINE sp_int sp_cmpint_rest(sp_RbVal r, sp_bool *comparable) {
  if (sp_rbval_is_string(r) || r.tag == SP_TAG_SYM)
    sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with 0 failed", r.tag == SP_TAG_SYM ? "Symbol" : "String"));
  if (r.tag == SP_TAG_BOOL) sp_raise_nomethod(sp_nomethod_msg(">", r));
  *comparable = FALSE; return 0;
}
static SP_O0_INLINE sp_bool sp_poly_cmp_eq(sp_RbVal a, sp_RbVal b) {
  if (a.tag == b.tag && a.v.p == b.v.p) return TRUE;
  sp_bool ok = FALSE; sp_int r = sp_poly_cmp(a, b, &ok);
  return ok ? (r == 0) : FALSE;
}
/* Comparable#clamp(lo, hi) for user objects, mirroring CRuby cmp_clamp: a nil
   bound clamps one-sided; both bounds present and lo > hi (or incomparable)
   raise ArgumentError; the result is the receiver or the applied bound. The
   user `<=>` dispatches through sp_obj_cmp_hook (via sp_poly_cmp). */
static void sp_obj_clamp_bounds_ck(sp_RbVal lo, sp_RbVal hi) SP_UNUSED;
static SP_O0_INLINE void sp_obj_clamp_bounds_ck(sp_RbVal lo, sp_RbVal hi) {
  if (lo.tag != SP_TAG_NIL && hi.tag != SP_TAG_NIL && sp_poly_cmp_ck(lo, hi) > 0)
    sp_raise_cls("ArgumentError", "min argument must be less than or equal to max argument");
}
sp_RbVal sp_obj_clamp(sp_RbVal v, sp_RbVal lo, sp_RbVal hi);
/* clamp(range) with the Range known at run time only (a local a write that
   never runs widened): a Range of any kind clamps by its ends, nil for a
   beginless or endless side, as Comparable#clamp(range) does; an exclusive
   range with an end cannot clamp, and a value that is no Range is CRuby's
   TypeError. v is the receiver boxed, and the answer is v or an end. */
static sp_RbVal sp_poly_clamp_range_box(sp_RbVal v, sp_RbVal r) SP_UNUSED;
static SP_O0_INLINE sp_RbVal sp_poly_clamp_range_box(sp_RbVal v, sp_RbVal r) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(r);
  if (r.tag != SP_TAG_OBJ || !r.v.p || !sp_poly_is_range_kind(r.cls_id))
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Range)",
                                         r.tag == SP_TAG_NIL ? "nil" : r.tag == SP_TAG_BOOL ? (r.v.b ? "true" : "false")
                                                                       : sp_poly_class_name(r)));
  sp_RbVal lo = sp_poly_range_begin_v(r), hi = sp_poly_range_end_v(r);
  if (hi.tag != SP_TAG_NIL && sp_poly_range_exclude_end_p(r))
    sp_raise_cls("ArgumentError", "cannot clamp with an exclusive range");
  return sp_obj_clamp(v, lo, hi);
}
/* Comparable#clamp(lo, hi) on a receiver whose `<=>` is undefined: CRuby's
   order before it calls it -- both bounds nil answers the receiver, both
   present and lo above hi is the ArgumentError -- else the NoMethodError
   naming `m` (the same text sp_nomethod_msg builds for the receiver). */
static sp_RbVal sp_obj_clamp_gone(sp_RbVal v, sp_RbVal lo, sp_RbVal hi, const char *m) SP_UNUSED;
static SP_O0_INLINE sp_RbVal sp_obj_clamp_gone(sp_RbVal v, sp_RbVal lo, sp_RbVal hi, const char *m) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(lo); SP_GC_ROOT_RBVAL(hi);
  sp_obj_clamp_bounds_ck(lo, hi);
  if (lo.tag == SP_TAG_NIL && hi.tag == SP_TAG_NIL) return v;
  return sp_raise_nomethod(sp_nomethod_msg(m, v));
}
/* Comparable#clamp(range) for user objects: an exclusive range with a real
   end cannot clamp (CRuby); beginless/endless endpoints (the nobeg/noend
   range sentinels) clamp one-sided as nil bounds. Integer endpoints are boxed
   and flow to the user `<=>` like any operand. */
static void sp_obj_clamp_range_bounds(sp_Range r, sp_RbVal *lo, sp_RbVal *hi) SP_UNUSED;
static SP_O0_INLINE void sp_obj_clamp_range_bounds(sp_Range r, sp_RbVal *lo, sp_RbVal *hi) {
  if (sp_range_excl_end(r) && (r.fe || r.noend == 0))
    sp_raise_cls("ArgumentError", "cannot clamp with an exclusive range");
  *lo = r.nobeg ? sp_box_nil() : sp_box_int(r.first);
  /* an end written as a Float is the bound as written */
  *hi = r.fe ? sp_box_float(r.fend) : r.noend ? sp_box_nil() : sp_box_int(r.last);
}
static sp_RbVal sp_obj_clamp_range(sp_RbVal v, sp_Range r) SP_UNUSED;
static SP_O0_INLINE sp_RbVal sp_obj_clamp_range(sp_RbVal v, sp_Range r) {
  sp_RbVal lo, hi;
  sp_obj_clamp_range_bounds(r, &lo, &hi);
  return sp_obj_clamp(v, lo, hi);
}
/* ...and on a receiver whose `<=>` is undefined (sp_obj_clamp_gone) */
static sp_RbVal sp_obj_clamp_range_gone(sp_RbVal v, sp_Range r, const char *m) SP_UNUSED;
static SP_O0_INLINE sp_RbVal sp_obj_clamp_range_gone(sp_RbVal v, sp_Range r, const char *m) {
  sp_RbVal lo, hi;
  sp_obj_clamp_range_bounds(r, &lo, &hi);
  return sp_obj_clamp_gone(v, lo, hi, m);
}
/* Stable ascending sort of idx[0..n) by the poly key keys[idx[k]], leaving equal
   (or incomparable) keys in their original relative order. Backs sort_by's
   Schwartzian lowering: keys are precomputed once per element, so the comparator
   never re-runs the block. Bottom-up merge sort -- stable by construction, O(n log
   n), and (unlike qsort) carries the key array without a non-portable qsort_r. */
/* The merge loop, on a buffer the caller owns. It sits in a function of its
   own so that the caller's root (a cleanup and an address-taken slot) does
   not slow the loop down. */
void sp_sort_idx_merge(sp_int *idx, const sp_RbVal *keys, sp_int n, sp_int *tmp);
static SP_O0_INLINE void sp_sort_idx_by_poly(sp_int *idx, const sp_RbVal *keys, sp_int n) {
  if (n < 2) return;
  /* the merge buffer belongs to the GC: a comparison that runs a key's own
     `<=>` can raise out of the loop, and a malloc'd buffer would leak */
  sp_int *tmp = (sp_int *)sp_gc_alloc((size_t)n * sizeof(sp_int), NULL, NULL); SP_GC_ROOT(tmp);
  sp_sort_idx_merge(idx, keys, n, tmp);
}
/* sort_by's `<=>` for a pair of keys, as CRuby asks it: sp_poly_spaceship
   (a class's own `<=>` first, so a nil answer raises even for one object
   against itself; Object#<=>'s 0 for equal values only where none answers),
   but Integer#<=> for a Bignum against a non-number -- the operand's coerce,
   or the class's own `<=>` when the Bignum is the operand, else nil.
   sp_poly_cmp's Bignum arm reads such an operand as 0 and orders the pair;
   that arm is master's, and this header's changes are additive only. */
static int sp_sort_key_number_p(sp_RbVal v) SP_UNUSED;
static SP_O0_INLINE int sp_sort_key_number_p(sp_RbVal v) {
  return sp_poly_numeric_p(v) || sp_poly_is_rational(v) || sp_poly_is_brat(v);
}
sp_oint sp_sort_key_cmp(sp_RbVal a, sp_RbVal b);
/* a `<=>` answer as rb_cmpint reads it: nil is no order; any other value
   orders by its sign, so a Float or Rational answer (0.5, 1/3) is not cut
   to 0 as sp_poly_to_i would */
static sp_oint sp_sort_cmpint(sp_RbVal u) SP_UNUSED;
static SP_O0_INLINE sp_oint sp_sort_cmpint(sp_RbVal u) {
  if (u.tag == SP_TAG_NIL) return sp_oint_nil();
  /* a String (literal or handle) or Symbol answer is asked `> 0`, which Comparable refuses */
  if (sp_rbval_is_string(u) || u.tag == SP_TAG_SYM)
    sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with 0 failed", sp_poly_class_name(u)));
  sp_bool ok; sp_int c = sp_poly_cmp(u, sp_box_int(0), &ok);
  if (ok) return sp_oint_of(c < 0 ? -1 : (c > 0 ? 1 : 0));
  return sp_oint_of(sp_poly_to_i(u));
}
sp_oint sp_sort_key_cmp(sp_RbVal a, sp_RbVal b);
/* sp_sort_idx_by_poly for keys that need not compare (sort_by over keys of
   more than one kind, a nil, a Float): a pair whose `<=>` is nil raises
   CRuby's ArgumentError, where the unchecked sort keeps the pair in place.
   A copy of that loop rather than a flag on it: this header's changes are
   additive only (CONTRIBUTING.md). */
static void sp_sort_idx_by_poly_ck(sp_int *idx, const sp_RbVal *keys, sp_int n) SP_UNUSED;
/* a pair of keys whose `<=>` is nil: CRuby's ArgumentError, out of line so
   the merge loop stays small enough to inline its comparator */
static SP_O0_INLINE SP_NOINLINE SP_COLD SP_NORETURN void sp_sort_cmp_failed(sp_RbVal ka, sp_RbVal kb) {
  sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(ka), sp_cmperr_desc(kb)));
  for (;;) {}
}
void sp_sort_idx_merge_ck(sp_int *idx, const sp_RbVal *keys, sp_int n, sp_int *tmp);
void sp_sort_idx_by_poly_run(sp_int *idx, const sp_RbVal *keys, sp_int n, int ck);
static SP_O0_INLINE void sp_sort_idx_by_poly_ck(sp_int *idx, const sp_RbVal *keys, sp_int n) {
  if (n < 2) return;
  sp_int *tmp = (sp_int *)sp_gc_alloc((size_t)n * sizeof(sp_int), NULL, NULL); SP_GC_ROOT(tmp);   /* GC-owned, as in sp_sort_idx_by_poly */
  sp_sort_idx_merge_ck(idx, keys, n, tmp);
}
/* Complex / a divisor whose kind is only known at run time. A REAL divisor
   divides each component, which is what the typed arms do and what MRI does:
   a Float 0.0 gives Infinity where the conjugate formula gives NaN, and an
   Integer 0 owes a ZeroDivisionError the formula swallows. A Rational or a
   Bignum is an exact real divisor, as an Integer is: each component divides
   by it and keeps its class (an exact quotient of an Integer one is MRI's
   Integer, any other its Rational, which Spinel holds as a Float -- docs:
   Complex components), and an exact zero raises for an Integer component as
   MRI's Integer#quo does (Infinity for a Float one). Another Complex keeps
   the full division. */
/* Complex#/ by another Complex: MRI's first step divides the divisor's
   parts by each other, so a divisor whose parts are both Integer 0 is the
   ZeroDivisionError (a Float part gives NaN, as the formula does) */
static SP_O0_INLINE sp_Complex sp_complex_div_c(sp_Complex a, sp_Complex b) {
  if (sp_complex_re_f(b) == 0.0 && sp_complex_im_f(b) == 0.0 && !sp_complex_re_is_f(b) && !sp_complex_im_is_f(b))
    sp_raise_cls("ZeroDivisionError", "divided by 0");
  return sp_complex_div(a, b);
}
/* Complex * a boxed number: a real one multiplies each part (sp_complex_mul_r),
   a Complex one runs the Complex formula */
static SP_O0_INLINE sp_Complex sp_complex_mul_poly(sp_Complex a, sp_RbVal b) {
  if (b.tag == SP_TAG_INT) return sp_complex_mul_i(a, b.v.i);
  if (b.tag == SP_TAG_FLT) return sp_complex_mul_r(a, b.v.f, 1);
  if (b.tag == SP_TAG_BIGINT) return sp_complex_mul_big(a, sp_poly_to_f(b));
  if (sp_poly_is_rational(b) && b.v.p) return sp_complex_mul_q(a, *(sp_Rational *)b.v.p);
  if (sp_poly_is_brat(b) && b.v.p) return sp_complex_mul_q(a, sp_poly_brat_part(b));
  return sp_complex_mul(a, sp_poly_as_complex(b));
}
/* a boxed number (the receiver) times a Complex: see sp_complex_imul and
   sp_complex_fmul. A Bignum runs the Complex formula. */
static SP_O0_INLINE sp_Complex sp_complex_lmul_poly(sp_RbVal a, sp_Complex b) {
  if (a.tag == SP_TAG_INT) return sp_complex_imul((int64_t)a.v.i, b);
  if (a.tag == SP_TAG_FLT) return sp_complex_fmul(a.v.f, b);
  if (sp_poly_is_rational(a) && a.v.p) return sp_complex_qmul(*(sp_Rational *)a.v.p, b);
  if (sp_poly_is_brat(a) && a.v.p) return sp_complex_qmul(sp_poly_brat_part(a), b);
  if (a.tag == SP_TAG_BIGINT) return sp_complex_big_mul(sp_poly_to_f(a), b);
  return sp_complex_mul(sp_poly_as_complex(a), b);
}
sp_Complex sp_complex_div_poly(sp_Complex a, sp_RbVal b);
static SP_O0_INLINE sp_RbVal sp_poly_div_slow(sp_RbVal a, sp_RbVal b) { /* Two plain numbers first, as add/sub/mul already do (#3984): none of the checks below can match either tag, and this is what a boxed arithmetic loop actually holds. */ if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) { /* -2**63 / -1 leaves the word, as `0 - a` does */ if (SP_UNLIKELY(b.v.i == -1)) return SP_POLY_INT_OP(sub, (sp_int)0, a.v.i); return sp_box_int(sp_idiv(a.v.i, b.v.i)); } if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return sp_box_float(a.v.f / b.v.f); /* before the tower branches, which match on the receiver kind and would convert a user object to a number of that kind */ if (SP_UNLIKELY(sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b))) return sp_poly_binop_bad("/", a, b); /* no number has no `/` (a Regexp, a Range): NoMethodError, not a conversion's TypeError */ if (SP_UNLIKELY(!sp_poly_tower_p(a))) return sp_poly_binop_bad("/", a, b); /* a number divided by nil / true / false is the coerce TypeError, not a division by the 0 it would read as */ if (SP_UNLIKELY(sp_poly_numeric_p(a) && (b.tag == SP_TAG_NIL || b.tag == SP_TAG_BOOL))) return sp_poly_binop_bad("/", a, b); if (SP_UNLIKELY(sp_poly_tower_mismatch(a, b))) return sp_poly_binop_bad("/", a, b); /* Complex first: the Rational arms below read a Complex as 0, so `Complex(4, 8) / Rational(2)` answered (0/1) and `Rational(1, 2) / Complex(1, 2)` divided by zero */ /* A Complex divided by a REAL divides each component, and the typed arms have done that since #3616: boxing the real into c+0i and running the conjugate formula answers NaN where MRI answers Infinity for a Float divisor, and swallows the ZeroDivisionError an Integer 0 owes (integer division rules). The boxed path still boxed, so `Complex(20, 40) / z` with a zero z out of a container answered (NaN+NaN*i) in both modes instead of raising. Complex / Complex keeps the full formula. */ if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) return sp_box_complex(sp_complex_div_poly(sp_poly_as_complex(a), b)); if ((a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) || (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX)) return sp_box_complex(sp_complex_div_c(sp_poly_as_complex(a), sp_poly_as_complex(b))); if (sp_poly_brat_pair(a, b)) { if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_box_float(sp_poly_to_f(a) / sp_poly_to_f(b)); return sp_brat_div_poly(a, b); } if ((sp_poly_is_rational(a) || sp_poly_is_rational(b)) && a.tag != SP_TAG_FLT && b.tag != SP_TAG_FLT) return SP_POLY_RAT_OP(div, 3, a, b); if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_box_float(sp_poly_to_f_with_rational(a) / sp_poly_to_f_with_rational(b)); if ((a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT)) return sp_box_bigint(sp_bigint_div(sp_poly_as_bigint(a), sp_poly_as_bigint(b))); return sp_box_int(sp_idiv(sp_poly_to_i(a), sp_poly_to_i(b))); }
sp_RbVal sp_poly_str_mod(sp_RbVal a, sp_RbVal b);  /* fwd: defined beside the format helper */
/* Range#% (step) on a boxed Integer or Float Range, materialized as the
   typed `range % n` is (an Integer or a Float Array): an Integer step over
   an Integer Range walks Integers, any Float makes the walk Floats. */
sp_RbVal sp_range_endless_step_v(sp_RbVal first, sp_RbVal step);   /* boxed; defined with the Enumerator */
sp_RbVal sp_poly_srange_pct(sp_RbVal a, sp_RbVal b);   /* a boxed String Range; defined with its Enumerator */
sp_RbVal sp_poly_range_pct(sp_RbVal a, sp_RbVal b);
static inline int sp_poly_is_exact_num(sp_RbVal v) {
  return v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT || sp_poly_is_rat_kind(v);
}
/* An exact n/d (d > 0) reduced, as a Rational: the small one when both
   parts fit a word, else the big one. */
static SP_O0_INLINE sp_RbVal sp_box_rat_exact(sp_Bigint *n, sp_Bigint *d) {
  SP_GC_ROOT(n); SP_GC_ROOT(d);
  sp_Bigint *g = sp_bigint_gcd(n, d); SP_GC_ROOT(g);
  if (sp_bigint_sign(g) != 0) { n = sp_bigint_div(n, g); d = sp_bigint_div(d, g); }
  if (sp_bigint_fits_int(n) && sp_bigint_fits_int(d))
    return sp_box_rational(sp_rational_new((sp_int)sp_bigint_to_int(n), (sp_int)sp_bigint_to_int(d)));
  return sp_box_brat(n, d);
}
/* Numeric#% / #divmod / #remainder of two exact numbers, one of them a
   Rational of either size, in Bignums: over the common denominator D,
   a = x/D and b = y/D, so the floor quotient is x div y and the modulo
   (x mod y)/D; the remainder takes the receiver's sign instead (trunc).
   The quotient, when asked for, goes to *qout. The paths read a Rational
   through sp_Rational, so a Bignum operand was 0 and a big Rational raised,
   or through sp_poly_to_i, which read the Rational as an Integer
   (7.divmod(Rational(-3, 2)) answered [-7, 0]; CRuby: [-5, (-1/2)]). */
sp_RbVal sp_rat_mod_v(sp_RbVal a, sp_RbVal b, int trunc, sp_RbVal *qout);
/* (defined with the Range of objects, below) */
static sp_RbVal sp_orange_send(sp_ObjRange *r, const char *n, int argc, sp_RbVal a0);
static SP_O0_INLINE sp_RbVal sp_poly_mod_slow(sp_RbVal a, sp_RbVal b) { /* Two plain Integers first, ahead of every other arm, as add/sub/mul already do (#3984): the Range test before it left the Integer path behind a jump */ if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) return sp_box_int(sp_imod(a.v.i, b.v.i)); if (a.tag == SP_TAG_OBJ && a.v.p && (a.cls_id == SP_BUILTIN_RANGE || a.cls_id == SP_BUILTIN_FLOAT_RANGE)) return sp_poly_range_pct(a, b); /* a Range of objects (Dates) steps by its begin's own `+ n`, as its step(n) does */ if (a.tag == SP_TAG_OBJ && a.v.p && a.cls_id == SP_BUILTIN_OBJ_RANGE) return sp_orange_send((sp_ObjRange *)a.v.p, "%", 1, b); if (a.tag == SP_TAG_OBJ && a.v.p && a.cls_id == SP_BUILTIN_STR_RANGE) return sp_poly_srange_pct(a, b); if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return sp_box_float(sp_fmod(a.v.f, b.v.f)); if (sp_rbval_is_string(a)) return sp_poly_str_mod(a, b); /* a receiver with no % of its own (nil, an Array) is NoMethodError ahead of the Float arm, which converted it (nil % 3.0 answered TypeError) */ if (!sp_poly_is_user_obj(a) && !sp_poly_numeric_p(a) && !sp_poly_is_rational(a) && !sp_poly_is_brat(a)) sp_raise_poly_nomethod("%", a); /* the user-object arm has to come before the float one: a Float on either side otherwise converted the object to a number (0.0) and answered a division by zero where CRuby coerces. */ if (sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b)) return sp_poly_binop_bad("%", a, b); if (SP_UNLIKELY(sp_poly_numeric_p(a) && (b.tag == SP_TAG_NIL || b.tag == SP_TAG_BOOL))) return sp_poly_binop_bad("%", a, b); if (SP_UNLIKELY(sp_poly_tower_mismatch(a, b))) return sp_poly_binop_bad("%", a, b); /* a Rational by a Float is Numeric#% (sp_rat_fmod_f) */ if (b.tag == SP_TAG_FLT && (sp_poly_is_rational(a) || sp_poly_is_brat(a))) return sp_box_float(sp_rat_fmod_f(sp_poly_to_f_with_rational(a), b.v.f)); if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_box_float(sp_fmod(sp_poly_to_f(a), sp_poly_to_f(b))); /* two exact numbers with a Rational: sp_rat_mod_v */ if ((sp_poly_is_rat_kind(a) || sp_poly_is_rat_kind(b)) && sp_poly_is_exact_num(a) && sp_poly_is_exact_num(b)) return sp_rat_mod_v(a, b, 0, NULL); if (sp_poly_is_rational(a) || sp_poly_is_rational(b)) return sp_box_rational(sp_rational_mod(sp_poly_as_rational(a), sp_poly_as_rational(b))); if ((a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT)) return sp_box_bigint(sp_bigint_mod(sp_poly_as_bigint(a), sp_poly_as_bigint(b))); /* the sibling helpers (div_m, remainder, fdiv, divmod) all refuse a non-numeric RECEIVER; `%` did not, so nil/Array/Hash/Symbol/true/false reaching here (a poly-dispatch collision default, or plain `nil % 1`) fell through to sp_poly_to_i below and answered 0 instead of raising the method they lack (#4816). */ if (!sp_poly_numeric_p(a) && !sp_poly_is_rational(a) && !sp_poly_is_brat(a)) sp_raise_poly_nomethod("%", a); return sp_box_int(sp_imod(sp_poly_to_i(a), sp_poly_to_i(b))); }  /* sp_fmod: CRuby divisor-sign result + zero-divisor raise */
/* Numeric#modulo: same computation as `%`, but a receiver with no such
   method spells the message with "modulo" (CRuby distinguishes the two
   call syntaxes) and, unlike `%`, a String has no modulo method at all
   (only the operator does) -- so the guard here is stricter than sp_poly_mod's
   own, not merely a renamed copy of it. */
static SP_O0_INLINE sp_RbVal sp_poly_modulo(sp_RbVal a, sp_RbVal b) {
  if (!sp_poly_numeric_p(a) && !sp_poly_is_rational(a) && !sp_poly_is_brat(a))
    sp_raise_poly_nomethod("modulo", a);
  return sp_poly_mod(a, b);
}
/* divmod / quo on a boxed receiver. The typed paths build these inline per
   receiver kind; the poly path had neither, so an exact Rational reaching them
   through a block parameter raised NoMethodError on a method it answers (#3512).
   Exactness is the point: `quo` is Ruby's exact division, and a Rational
   divmod's remainder is a Rational. */
static sp_PolyArray *sp_PolyArray_new(void);                     /* fwd */
static void sp_PolyArray_push(sp_PolyArray *a, sp_RbVal v);      /* fwd */
/* The division methods' operand that is no number (div, divmod, remainder,
   quo, fdiv), once a program object's own #coerce has declined it (the
   coerce hook the callers ask first): CRuby's coerce TypeError, worded as
   the operators word it ("true can't be coerced into Integer"; an
   Integer's quo divides as a Rational, so its says Rational). The arms
   below read such an operand as a number -- true as 1, a Symbol as its id,
   nil and a String as 0 -- and answered with it, or raised
   ZeroDivisionError. Asked after the receiver's own check: nil.div(:a) is
   the method nil lacks.
   A Numeric of the program's own (`class D < Numeric`) coerces as
   Numeric#coerce does, both sides as Floats through their #to_f (the
   conversion bridge's row 4, which answers for such a class alone): *a and
   *b are then those Floats. */
static SP_O0_INLINE SP_NOINLINE SP_COLD void sp_poly_div_operand_fail(sp_RbVal a, sp_RbVal b, const char *into) {
  sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into %s", sp_cmperr_desc(b),
                                       into ? into : sp_poly_class_name(a)));
}
static SP_O0_INLINE SP_NOINLINE void sp_poly_div_operand_slow(sp_RbVal *a, sp_RbVal *b, const char *into) {
  /* the receiver is read before the user #to_f, which can collect a fresh one */
  sp_float af = sp_poly_to_f_with_rational(*a), f;
  if (!sp_poly_numeric_obj_f(*b, &f)) sp_poly_div_operand_fail(*a, *b, into);
  *a = sp_box_float(af);
  *b = sp_box_float(f);
}
static inline void sp_poly_div_operand(sp_RbVal *a, sp_RbVal *b, const char *into) {
  if (SP_UNLIKELY(!sp_poly_tower_p(*b))) sp_poly_div_operand_slow(a, b, into);
}
/* A typed Float's arithmetic operand read out of a box (emit_float_coerce_expr):
   a value that is no number is the same TypeError, where the conversion said
   "can't convert true into Float" and parsed a String as Float() does. A
   program's own Numeric is its #to_f, which is what Numeric#coerce makes of
   it beside a Float. */
static SP_O0_INLINE sp_float sp_poly_float_operand(sp_RbVal v) {
  if (SP_UNLIKELY(!sp_poly_tower_p(v))) {
    sp_float f;
    if (sp_poly_numeric_obj_f(v, &f)) return f;
    sp_poly_div_operand_fail(sp_box_float(0.0), v, NULL);
  }
  return sp_poly_to_f(v);
}
/* Numeric#fdiv: both operands as Floats, always a Float result (#3767). */
/* Integer#fdiv where either Integer is a Bignum, as CRuby's
   rb_int_fdiv_double: divided by their gcd first, and then sp_int_fdiv's
   where both fit in 64 bits; a Bignum over a Fixnum (below 2**62) divides
   as doubles while the receiver's is finite; anything else is
   big_fdiv_int's quotient of the receiver scaled to 128 to 192 bits by the
   divisor scaled to 64 (both shifts floor, as Ruby's >>), converted with
   one rounding. */
sp_float sp_bigint_fdiv(sp_Bigint *x, sp_Bigint *y);
sp_float sp_poly_fdiv(sp_RbVal a, sp_RbVal b);

/* Boxed fdiv: Complex#fdiv returns Complex (real divisor via sp_complex_div_real,
   Complex divisor via sp_complex_fdiv); other Numerics return Float. */
sp_RbVal sp_poly_fdiv_v(sp_RbVal a, sp_RbVal b);
sp_RbVal sp_poly_divmod_m(sp_RbVal a, sp_RbVal b, int ov);
static inline sp_RbVal sp_poly_divmod(sp_RbVal a, sp_RbVal b) { return sp_poly_divmod_m(a, b, SP_OV_MODE); }
sp_RbVal sp_rat_floor_div_v(sp_RbVal a, sp_RbVal b);
/* The same for a typed Bignum receiver and a typed Rational divisor, which
   the Bignum#div arm had no operand form for (a compile-time refusal):
   floor(a * den / num), with den > 0. */
static SP_O0_INLINE sp_Bigint *sp_bigint_div_rat(sp_Bigint *a, sp_Rational b) {
  if (b.num == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  SP_GC_ROOT(a);
  sp_Bigint *d = sp_bigint_new_int(b.den); SP_GC_ROOT(d);
  sp_Bigint *n = sp_bigint_mul(a, d); SP_GC_ROOT(n);
  return sp_bigint_div(n, sp_bigint_new_int(b.num));
}
/* Numeric#div: the floor of the quotient, always an Integer, whatever the
   operands are (7.0.div(3) => 2). Distinct from `/`, which keeps the operand
   kind, and from #fdiv, which is always a Float (#3800). */
sp_RbVal sp_poly_div_m_ops(sp_RbVal a, sp_RbVal b, int ov);
static inline sp_RbVal sp_poly_div_m(sp_RbVal a, sp_RbVal b) { return sp_poly_div_m_ops(a, b, SP_OV_MODE); }
/* Integer#div with a divisor known only at run time, in a call typed
   Integer. sp_int_div_boxed read a Bignum or a Rational divisor as an
   Integer argument, so 7.div(2**65) raised ZeroDivisionError (CRuby: 0) and
   7.div(Rational(3, 2)) answered 7 (CRuby: 4); those divide as Numeric#div
   does, and a quotient past the word is the RangeError an Integer overflow
   raises (promote types the call boxed instead). A Float divides as the
   typed Integer#div(Float) arm does; an Integer as before. */
static SP_O0_INLINE sp_int sp_int_div_poly(sp_int a, sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return sp_int_div_boxed(a, v);
  if (v.tag == SP_TAG_FLT) return sp_float_div_i((sp_float)a, v.v.f);
  /* a program object answers through the boxed div, which asks its #coerce */
  if (v.tag == SP_TAG_BIGINT || sp_poly_is_rat_kind(v) || sp_poly_is_user_obj(v)) {
    sp_RbVal q = sp_poly_div_m(sp_box_int(a), v);
    if (q.tag != SP_TAG_INT) sp_raise_cls("RangeError", "integer overflow in div");
    return q.v.i;
  }
  { sp_RbVal ab = sp_box_int(a); sp_poly_div_operand(&ab, &v, NULL); }
  return sp_int_div_boxed(a, v);
}
/* Bignum#div with a divisor known only at run time: sp_poly_as_bigint read
   a Float divisor truncated and a Rational one as 0, so (2**70).div(2.5)
   answered 2**69 (CRuby: 472236648286964547584) and
   (2**70).div(Rational(3, 2)) raised ZeroDivisionError. Those divide as
   Numeric#div does. */
static SP_O0_INLINE sp_Bigint *sp_bigint_div_poly(sp_Bigint *a, sp_RbVal v) {
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  /* and so does an operand that is no number, which raises there or is a
     program object whose #coerce or #to_f answers */
  if (v.tag == SP_TAG_FLT || sp_poly_is_rat_kind(v) || !sp_poly_tower_p(v))
    return sp_poly_as_bigint(sp_poly_div_m(sp_box_bigint(a), v));
  return sp_bigint_div(a, sp_poly_as_bigint(v));
}
/* An Integer's div, divmod, % and remainder by a typed Rational. The
   word-sized forms (sp_rational_div and its siblings) hold a/b's numerator
   a * b.den in an sp_Rational, which raised "Rational out of sp_int range"
   where the answer fits: 7 % Rational(1, 2**62) is (0/1), and
   (2**62).div(Rational(2**62 - 1, 3)) is 3. While a * b.den stays within
   half a word every step of theirs fits, and they answer; past it the exact
   Bignum forms do (sp_rat_floor_div_v, sp_rat_mod_v). */
static inline sp_bool sp_int_rat_word_p(sp_int a, sp_Rational b) {
  sp_int x;
  return !sp_int_mul_overflow_p(a, b.den, &x) && x < INTPTR_MAX / 2 && x > -(INTPTR_MAX / 2);
}
/* the floor, which the Integer slot holds or raises for as an overflow */
static SP_O0_INLINE sp_int sp_int_rat_div(sp_int a, sp_Rational b) {
  if (sp_int_rat_word_p(a, b)) return sp_rational_floor_i(sp_rational_div(sp_rational_new(a, 1), b));
  sp_RbVal q = sp_rat_floor_div_v(sp_box_int(a), sp_box_rational(b));
  if (q.tag != SP_TAG_INT) sp_raise_cls("RangeError", "integer overflow in div");
  return q.v.i;
}
/* the modulo and the remainder are smaller than b, so an sp_Rational holds them */
static SP_O0_INLINE sp_Rational sp_int_rat_mod(sp_int a, sp_Rational b) {
  if (sp_int_rat_word_p(a, b)) return sp_rational_mod(sp_rational_new(a, 1), b);
  return sp_poly_as_rational(sp_rat_mod_v(sp_box_int(a), sp_box_rational(b), 0, NULL));
}
static SP_O0_INLINE sp_Rational sp_int_rat_rem(sp_int a, sp_Rational b) {
  if (sp_int_rat_word_p(a, b)) return sp_rational_rem(sp_rational_new(a, 1), b);
  return sp_poly_as_rational(sp_rat_mod_v(sp_box_int(a), sp_box_rational(b), 1, NULL));
}
/* [floor quotient, modulo]: the quotient may be a Bignum */
sp_PolyArray *sp_int_rat_divmod_m(sp_int a, sp_Rational b, int ov);
static inline sp_PolyArray *sp_int_rat_divmod(sp_int a, sp_Rational b) { return sp_int_rat_divmod_m(a, b, SP_OV_MODE); }
/* Numeric#remainder: the remainder with the sign of the RECEIVER, which is
   what distinguishes it from #modulo ((-7).remainder(3) is -1, not 2). */
sp_RbVal sp_poly_remainder(sp_RbVal a, sp_RbVal b);
/* Numeric#coerce: [other, self], both lifted to the wider of the two kinds.
   The numeric protocol's entry point, so a boxed receiver has to answer it. */
sp_RbVal sp_poly_coerce(sp_RbVal a, sp_RbVal b);
sp_RbVal sp_poly_quo_m(sp_RbVal a, sp_RbVal b, const sp_PolyModeOps *ops);
static inline sp_RbVal sp_poly_quo(sp_RbVal a, sp_RbVal b) { return sp_poly_quo_m(a, b, sp_poly_mode_ops()); }
/* A Complex receiver's + - * / quo (op) with an operand only the run time
   types: a number as the typed rows take it; any other value the boxed
   operator's, which coerces a user object and raises CRuby's "Foo can't be
   coerced into Complex" for the rest. Here, not in sp_poly_cold.c: the
   boxed operators depend on the overflow mode. */
static SP_O0_INLINE SP_UNUSED sp_Complex sp_complex_op_poly(sp_Complex a, sp_RbVal b, int op) {
  if (sp_poly_tower_p(b)) {
    switch (op) {
    case '+': return sp_complex_add(a, sp_poly_as_complex(b));
    case '-': return sp_complex_sub(a, sp_poly_as_complex(b));
    case '*': return sp_complex_mul_poly(a, b);
    default:  return sp_complex_div_poly(a, b);
    }
  }
  SP_GC_ROOT_RBVAL(b);
  sp_RbVal ab = sp_box_complex(a); SP_GC_ROOT_RBVAL(ab);
  sp_RbVal r = op == '+' ? sp_poly_add(ab, b) : op == '-' ? sp_poly_sub(ab, b) :
               op == '*' ? sp_poly_mul(ab, b) : op == 'q' ? sp_poly_quo(ab, b) : sp_poly_div(ab, b);
  return sp_poly_as_complex(r);
}
/* Comparable#clamp on boxed numerics, faithful to CRuby: the result is the
   applied operand returned UNCHANGED, so an in-range Integer receiver stays
   Integer while a Float bound that clamps stays Float (5.clamp(1.0, 3.0) is
   3.0 but 5.clamp(1.0, 10.0) is 5). The lo<=>hi then self<=>bound checks
   mirror CRuby's NaN/ordering ArgumentErrors. The operand class and value in
   the message go through the generic sp_poly_class_name / sp_poly_to_s helpers
   (as the sort/min/max comparison errors already do), so a non-numeric poly
   bound names its real class and renders its value rather than reinterpreting
   the union as an integer. */
/* The comparisons are sp_poly_cmp's, exact for a Bignum against an Integer:
   through doubles, 2**63 and 2**63 - 1 are the same value, so a Bignum
   receiver clamped to the Integer range came back unchanged (wasm's
   trunc_sat, #4777). A NaN anywhere is an incomparable pair there,
   which is CRuby's failed comparison. */
/* CRuby's rb_cmperr names the SECOND (failing) operand by its VALUE only
   for an immediate-ish type (an Integer that fits a machine word, a Float,
   a Symbol, nil, true, false) and by its CLASS NAME for everything else,
   Bignum included (`5.clamp(1, "z")` says "...with String failed", not
   "...with z failed"; `"a".clamp("b", 2**70)` says "...with Integer
   failed", not the Bignum's digits). sp_poly_to_s named the VALUE
   unconditionally, so a String/Array/Hash/Symbol/Bignum bound produced a
   message CRuby never gives (found probing this same helper for
   Comparable#clamp/#between?'s Ruby migration). The FIRST operand is
   always the class name (sp_poly_class_name), never inspected. */
static SP_O0_INLINE sp_bool sp_poly_cmp_err_immediate_p(sp_RbVal v) {
  return v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT || v.tag == SP_TAG_SYM ||
         v.tag == SP_TAG_NIL || v.tag == SP_TAG_BOOL;
}
static SP_O0_INLINE const char *sp_poly_cmp_err_repr(sp_RbVal v) {
  return sp_poly_cmp_err_immediate_p(v) ? sp_poly_inspect(v) : sp_poly_class_name(v);
}
sp_RbVal sp_num_clamp(sp_RbVal v, sp_RbVal lo, sp_RbVal hi);
sp_bool sp_poly_between(sp_RbVal v, sp_RbVal lo, sp_RbVal hi);
sp_bool sp_poly_re_linear_time(sp_RbVal v);
/* clamp(lo, hi) where a nil bound is an open (unbounded) side: a nil lo skips
   the lower comparison, a nil hi the upper. Returns the chosen boxed operand so
   its Integer/Float class is preserved. Both bounds present falls back to the
   checked sp_num_clamp (which raises on lo > hi). */
static SP_O0_INLINE sp_RbVal sp_num_clamp_open(sp_RbVal v, sp_RbVal lo, sp_RbVal hi) {
  return sp_num_clamp(v, lo, hi);   /* the nil sides are open there now (#4777) */
}
/* clamp on a boxed value: numerics route through sp_num_clamp so the returned
   operand keeps its own Integer/Float class; a user object anywhere in the
   triple routes through sp_obj_clamp (the user `<=>` via the cmp hook) instead
   of being reinterpreted as a float. */
static SP_O0_INLINE sp_RbVal sp_poly_clamp(sp_RbVal v, sp_RbVal lo, sp_RbVal hi) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(lo); SP_GC_ROOT_RBVAL(hi);
  sp_poly_recv_ck(v, "clamp");   /* nil has no #clamp: it answered nil */
  if ((v.tag == SP_TAG_OBJ && !sp_poly_numeric_p(v)) ||
      (lo.tag == SP_TAG_OBJ && !sp_poly_numeric_p(lo)) ||
      (hi.tag == SP_TAG_OBJ && !sp_poly_numeric_p(hi)))
    return sp_obj_clamp(v, lo, hi);
  return sp_num_clamp(v, lo, hi);
}
/* clamp(range) on a boxed value: an exclusive range with a real end cannot
   clamp (CRuby); the nobeg/noend beginless/endless flags act as
   unbounded sides for numerics and nil bounds for user objects. */
static SP_O0_INLINE sp_RbVal sp_poly_clamp_range(sp_RbVal v, sp_Range r) {
  SP_GC_ROOT_RBVAL(v);
  sp_poly_recv_ck(v, "clamp");
  if (sp_range_excl_end(r) && (r.fe || r.noend == 0))
    sp_raise_cls("ArgumentError", "cannot clamp with an exclusive range");
  if (v.tag == SP_TAG_OBJ && !sp_poly_numeric_p(v)) return sp_obj_clamp_range(v, r);
  /* the sentinels are OPEN sides, not bounds: with the exact comparison a
     Bignum receiver past the word (2**63 against `0..`) would otherwise be
     clamped to the sentinel; the double comparison only hid that (#4777) */
  return sp_num_clamp_open(v, r.nobeg ? sp_box_nil() : sp_box_int(r.first),
                              r.fe ? sp_box_float(r.fend) :
                              r.noend ? sp_box_nil() : sp_box_int(r.last));
}
/* clamp(range) on a boxed value with a runtime-boxed Range (or non-Range,
   raising CRuby's TypeError). Reuses sp_poly_clamp for any Range kind. */
sp_RbVal sp_poly_clamp_val(sp_RbVal v, sp_RbVal range);

/* clamp(range) on a boxed object whose `<=>` is undefined: preserve Range
   validation, nil..nil return, and bounds-order ArgumentError before raising
   NoMethodError for `<=>`. */
sp_RbVal sp_obj_clamp_val_gone(sp_RbVal v, sp_RbVal range, const char *m);

/* Integer #** : Spinel has no Rational, so a negative integer exponent --
   which CRuby evaluates to a Rational like (1/2) -- raises RangeError rather
   than silently truncating toward 0. Float ** negative stays a float
   (CRuby-compatible: 2.0 ** -1 == 0.5). See docs/limitations.md. */
/* Integer#round(ndigits, half: mode): mode 0 = :even (banker's),
   1 = :up (default), 2 = :down. Positive ndigits are a no-op for ints. */
sp_RbVal sp_int_round_half(sp_int v, sp_int nd, int mode) SP_UNUSED;
/* sp_int_round_half: moved to lib/sp_poly_cold.c */
sp_RbVal sp_int_round_half(sp_int v, sp_int nd, int mode);
/* abs rotated by ang * pi, as CRuby's rb_dbl_complex_new_polar_pi: a
   negative base raised to a fractional power. A half turn is an exact
   imaginary part and a whole turn a Float; cospi and sinpi as CRuby's
   configure picks them (__cospi where libm has it). */
#if defined(__APPLE__)
#define SP_COSPI(x) __cospi(x)
#define SP_SINPI(x) __sinpi(x)
#else
#define SP_COSPI(x) cos((x) * M_PI)
#define SP_SINPI(x) sin((x) * M_PI)
#endif
sp_RbVal sp_poly_polar_pi(sp_float abs, sp_float ang);
sp_RbVal sp_poly_pow_m(sp_RbVal a, sp_RbVal b, int ov);
static inline sp_RbVal sp_poly_pow(sp_RbVal a, sp_RbVal b) { return sp_poly_pow_m(a, b, SP_OV_MODE); }
/* `**` on a boxed receiver that may hold a value with no `**` (the emitter
   calls sp_poly_pow itself for a receiver typed a number): nil, a String or
   a Symbol is CRuby's NoMethodError, where sp_poly_pow converted it to a
   Float and raised TypeError or ArgumentError. A number takes one tag
   compare to reach sp_poly_pow; a user object and a shared-string handle
   keep sp_poly_pow's own order. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_pow_recv(sp_RbVal a, sp_RbVal b) {
  if (SP_LIKELY(sp_poly_tower_p(a)) || sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b))
    return sp_poly_pow(a, b);
  return sp_poly_binop_bad("**", a, b);
}
/* sp_poly_shl is defined after sp_PolyArray_push (below) so the
   push-dispatch path can call it directly. The Integer-bit-shift
   semantics fall through when the recv isn't an array. */
static sp_RbVal sp_poly_shl(sp_RbVal a, sp_RbVal b);
/* Proc#>> / #<< compose rather than shift. sp_Proc is not declared yet here,
   so go through a void* shim defined beside sp_proc_compose (#2880). */
static void *sp_proc_compose_v(void *outer, void *inner);
/* ...and the operand that is no Proc converts as `&x` would: a Method or a
   curry to its Proc, anything else CRuby's TypeError (callable object is
   expected). A program object stays out: it may define call. */
static void *sp_poly_to_proc_v(sp_RbVal v);
sp_Bigint *sp_bigint_shr(sp_Bigint *a, int64_t n);   /* fwd */
static SP_O0_INLINE sp_RbVal sp_poly_shr_slow(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_PROC) {
    if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_PROC)
      return sp_box_proc(sp_proc_compose_v(b.v.p, a.v.p));
    if (!sp_poly_is_user_obj(b)) return sp_box_proc(sp_proc_compose_v(sp_poly_to_proc_v(b), a.v.p));
  }
  /* a positive Bignum count is past any width: only the sign is left, of an
     Integer or a Bignum alike. Narrowed through sp_poly_to_i it kept its low
     word, so `5 >> 2**64` shifted by 0 and answered 5. */
  if (b.tag == SP_TAG_BIGINT && (a.tag == SP_TAG_INT || a.tag == SP_TAG_BIGINT) &&
      sp_bigint_sign((sp_Bigint *)b.v.p) > 0)
    return sp_box_int(sp_poly_negative_p(a) ? -1 : 0);
  /* a bignum shifts in bignum space: truncating to int64 first turned a
     positive value past 2^63 negative, so the shift became arithmetic and a
     masked xorshift diverged from CRuby (#3371) */
  if (a.tag == SP_TAG_BIGINT)
    return sp_box_bigint(sp_bigint_shr((sp_Bigint *)a.v.p, (int64_t)sp_poly_bit_operand(b, 1)));
  if (sp_poly_is_user_obj(a)) return sp_poly_binop_bad(">>", a, b);
  /* Integer#>> is Integer's alone (see sp_poly_bitop_slow) */
  if (a.tag != SP_TAG_INT) return sp_poly_binop_bad(">>", a, b);
  sp_int v = sp_poly_to_i(a), s = sp_poly_bit_operand(b, 1);
  /* a shift by the word or more is all sign bits (C leaves it undefined:
     the hardware takes the count mod the width, so `5 >> 64` answered 5); a
     negative count shifts left */
  if (s < 0) return sp_poly_shl(a, sp_box_int(s == INTPTR_MIN ? INTPTR_MAX : -s));
  return sp_box_int(s >= (sp_int)(sizeof(sp_int) * 8) ? (v < 0 ? -1 : 0) : v >> s);
}
/* & | ^ are boolean operators on a nil/boolean receiver (NilClass#& is
   always false, | and ^ test the operand's truthiness) and bitwise on an
   integer receiver. */
/* Two boxed ARRAYS: `&` and `|` are Array's set operations, as `+` and `-`
   already were on this path. Read as bitwise integer arithmetic they answered
   0 -- a fold over an array of arrays lost its result silently (#3966). */
static SP_O0_INLINE int sp_poly_both_arrays(sp_RbVal a, sp_RbVal b) {
  return a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) &&
         b.tag == SP_TAG_OBJ && sp_poly_is_array_kind(b.cls_id);
}
/* Two Integers, one of them a Bignum: sp_poly_bitop keeps the width, where
   the int64 arm below cut `28 | 2**64` to 28. */
static SP_O0_INLINE int sp_poly_bitop_wide(sp_RbVal a, sp_RbVal b) {
  return (a.tag == SP_TAG_INT && b.tag == SP_TAG_BIGINT) ||
         (a.tag == SP_TAG_BIGINT && (b.tag == SP_TAG_INT || b.tag == SP_TAG_BIGINT));
}
static SP_O0_INLINE sp_RbVal sp_poly_band(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_NIL) return sp_box_bool(0);
  if (a.tag == SP_TAG_BOOL) return sp_box_bool(a.v.b && sp_poly_truthy(b));
  if (sp_poly_both_arrays(a, b)) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    sp_PolyArray *pa = sp_poly_to_poly_array(a); SP_GC_ROOT(pa);
    sp_PolyArray *pb = sp_poly_to_poly_array(b); SP_GC_ROOT(pb);
    return sp_box_poly_array(sp_PolyArray_intersect(pa, pb));
  }
  if (sp_poly_is_user_obj(a)) return sp_poly_binop_bad("&", a, b);
  /* Integer#& is Integer's alone (see sp_poly_bitop_slow) */
  if (a.tag != SP_TAG_INT && a.tag != SP_TAG_BIGINT) return sp_poly_binop_bad("&", a, b);
  if (sp_poly_bitop_wide(a, b)) return sp_poly_bitop(a, b, 0);
  return sp_box_int(sp_poly_to_i(a) & sp_poly_bit_operand(b, 0));
}
static SP_O0_INLINE sp_RbVal sp_poly_bor(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_NIL) return sp_box_bool(sp_poly_truthy(b));
  if (a.tag == SP_TAG_BOOL) return sp_box_bool(a.v.b || sp_poly_truthy(b));
  if (sp_poly_both_arrays(a, b)) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    sp_PolyArray *pa = sp_poly_to_poly_array(a); SP_GC_ROOT(pa);
    sp_PolyArray *pb = sp_poly_to_poly_array(b); SP_GC_ROOT(pb);
    return sp_box_poly_array(sp_PolyArray_union(pa, pb));
  }
  if (sp_poly_is_user_obj(a)) return sp_poly_binop_bad("|", a, b);
  /* Integer#| is Integer's alone (see sp_poly_bitop_slow) */
  if (a.tag != SP_TAG_INT && a.tag != SP_TAG_BIGINT) return sp_poly_binop_bad("|", a, b);
  if (sp_poly_bitop_wide(a, b)) return sp_poly_bitop(a, b, 1);
  return sp_box_int(sp_poly_to_i(a) | sp_poly_bit_operand(b, 0));
}
static SP_O0_INLINE sp_RbVal sp_poly_bxor(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_NIL) return sp_box_bool(sp_poly_truthy(b));
  if (a.tag == SP_TAG_BOOL) return sp_box_bool(a.v.b != sp_poly_truthy(b));
  if (sp_poly_is_user_obj(a)) return sp_poly_binop_bad("^", a, b);
  /* Integer#^ is Integer's alone (see sp_poly_bitop_slow) */
  if (a.tag != SP_TAG_INT && a.tag != SP_TAG_BIGINT) return sp_poly_binop_bad("^", a, b);
  if (sp_poly_bitop_wide(a, b)) return sp_poly_bitop(a, b, 2);
  return sp_box_int(sp_poly_to_i(a) ^ sp_poly_bit_operand(b, 0));
}
/* Unary minus on a boxed value. Only Float and Integer were handled, and
   everything else fell to sp_poly_to_i -- which answers 0 for a Rational or a
   Complex, so `[Rational(1,10)].map { |r| -r }` answered [0] with nothing
   said (#4299). Each kind negates through its own helper, the way sp_poly_mul
   dispatches its tower one line at a time. */
/* +h on a shared String handle: h itself unless it is frozen, else a new,
   plain handle with the same contents */
static inline sp_String *sp_String_uplus(sp_String *h) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("+@"); if (!sp_String_is_frozen(h)) return h;
  return sp_String_new_shared(sp_str_dup(sp_String_cstr(h)));
}
/* +s: s itself unless it is frozen, else a plain copy (CRuby) */
static inline const char *sp_str_uplus(const char *s) {
  if (SP_UNLIKELY(!s)) sp_nil_recv("+@");
  return sp_str_is_frozen_val(s) ? sp_str_dup(s) : s;
}
/* +v on a boxed value: the same for a String, whether it is boxed as a
   plain value or as a shared handle; anything else is itself */
static SP_O0_INLINE sp_RbVal sp_poly_uplus(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF && v.v.p) {
    sp_String *h = (sp_String *)v.v.p;
    sp_String *n = sp_String_uplus(h);
    return n == h ? v : sp_box_obj((void *)n, SP_BUILTIN_STRBUF);
  }
  return v;
}
/* +v on a boxed value whose class has no +@ of the program's own (the
   compiler dispatches a class that defines one): a number and a String
   answer as sp_poly_uplus does, and everything else (nil, true, false, a
   Symbol, a container, an object) has no +@ and raises NoMethodError, as
   CRuby does, where sp_poly_uplus answered the value itself. */
static SP_O0_INLINE sp_RbVal sp_poly_uplus_chk(sp_RbVal v) {
  if (SP_UNLIKELY(!sp_rbval_is_string(v) && !sp_poly_tower_p(v)))
    sp_raise_poly_nomethod0("+@", v);
  return sp_poly_uplus(v);
}
static SP_O0_INLINE sp_RbVal sp_poly_neg_slow(sp_RbVal a) {
  if (a.tag == SP_TAG_FLT) return sp_box_float(-a.v.f);
  /* -(-2**63) leaves the word: the Bignum under promote, RangeError under
     raise, as `0 - a` answers (the plain negation was undefined there) */
  if (a.tag == SP_TAG_INT) return SP_POLY_INT_OP(sub, (sp_int)0, a.v.i);
  if (a.tag == SP_TAG_BIGINT)
    return sp_box_bigint(sp_bigint_sub(sp_bigint_new_int(0), (sp_Bigint *)a.v.p));
  if (sp_poly_is_rational(a)) return sp_box_rational(sp_rational_neg(sp_poly_as_rational(a)));
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX)
    return sp_box_complex(sp_complex_neg(sp_poly_as_complex(a)));
  if (sp_poly_is_brat(a)) return sp_brat_sub_poly(sp_box_int(0), a);
  /* String#-@ on a boxed String: its frozen, deduplicated form, as the typed
     path answers (it was negated as an Integer, answering 0) */
  if (sp_rbval_is_string(a)) return sp_box_str_new(sp_str_uminus_val(sp_rbval_string_bytes(a)));
  return sp_box_int(-sp_poly_to_i(a));
}
/* sp_poly_neg_chk is defined with the inline operator heads above. */

/* sp_mark_rbval: inline helper in sp_gc.h. */
/* Definition of the root-entry marker forward-declared near
   sp_gc_mark_all: a low-bit-tagged slot is an sp_RbVal* root. */
/* sp_gc_mark_root_entry is an inline helper in sp_gc.h. */
static SP_O0_INLINE sp_RbVal sp_PolyArray_pop(sp_PolyArray *a) { if (SP_UNLIKELY(!a)) sp_nil_recv("pop"); if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return sp_box_nil(); }if (a->len <= 0) return sp_box_nil(); return a->data[--a->len]; }
/* log(|Gamma(x)|) for x > 0, via the Stirling asymptotic series pushed into
   its accurate region (x >= 12) by the recurrence Gamma(x) = Gamma(x+1)/x. We
   compute it ourselves rather than calling the platform `lgamma_r`, whose
   last-ULP result varies between libm implementations (macOS vs glibc) and
   would make the golden test output machine-specific. The Bernoulli series
   below carries it to ~1e-15. Gamma(1) and Gamma(2) are exactly 1, so their
   logs are returned as an exact 0 rather than a rounding-noise residual. */
/* sp_lgamma_pos: moved to lib/sp_cold.c */
double sp_lgamma_pos(double x);
/* Math.lgamma(x) -> [log(|gamma(x)|), sign of gamma(x)]. */
/* sp_math_lgamma: moved to lib/sp_cold.c */
sp_PolyArray *sp_math_lgamma(double x);
/* O(1): the array steps past its first element (sp_PolyArray in sp_alloc.h) */
static SP_O0_INLINE sp_RbVal sp_PolyArray_shift(sp_PolyArray *a) { if (SP_UNLIKELY(!a)) sp_nil_recv("shift"); if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return sp_box_nil(); }if (a->len <= 0) return sp_box_nil(); sp_RbVal v = a->data[0]; if (SP_LIKELY(a->head < INT32_MAX)) { a->data++; a->cap--; a->head++; a->len--; } else memmove(a->data, a->data+1, (size_t)(--a->len)*sizeof(sp_RbVal)); return v; }
static inline void sp_PolyArray_ensure_cap(sp_PolyArray *a, sp_int need) {
  if (need <= a->cap) return;
  if (a->head > 0) {
    SP_ARR_REBASE(a);
    if (need <= a->cap) return;
  }
  sp_int nc = (a->cap <= (INTPTR_MAX - 1) / 2) ? (a->cap * 2 + 1) : need;
  if (nc < need) nc = need;
  sp_PolyArray_grow_to(a, nc);
}
sp_RbVal sp_PolyArray_delete_at(sp_PolyArray *a, sp_int i);

void sp_PolyArray_insert(sp_PolyArray *a, sp_int i, sp_RbVal v);

/* Array#delete(v): removes every element sp_poly_eq to v, returns the
   last one (nil if none). Was missing for TY_POLY_ARRAY -- only TY_INT_ARRAY/
   TY_STR_ARRAY had it -- which blocked the array-backed Set package's
   #delete (doom's `@secret_sectors.delete(sector_idx)`). Lives here (not
   sp_array.c, home of sp_IntArray_delete et al) because it needs
   sp_poly_eq, which is inline-per-TU in this file, not linkable from the
   separately-compiled cold array library. */
/* Array#delete(v) on a frozen array: CRuby compares v with the elements in
   order, as its in-place removal does, and raises at the first write. That
   write is at the first element after a hit that does not match, or at the
   end when the hits run to it. A miss compares every element and answers
   nil. A user == runs the same number of times, in the same order. */
void sp_poly_frozen_delete_scan(sp_PolyArray *a, sp_RbVal v, void *owner, sp_int cls);
sp_RbVal sp_PolyArray_delete(sp_PolyArray *a, sp_RbVal v);
sp_RbVal sp_PolyArray_delete_found(sp_PolyArray *a, sp_RbVal v, int *matched);

/* MatchData -- holds the source string and the per-group byte offsets
   the engine produced. `[]`/captures extract substrings on demand;
   offset/begin/end report CHARACTER offsets (CRuby semantics), so
   byte offsets are converted via sp_str_count_chars. Group i occupies
   caps[2i] (begin) and caps[2i+1] (end); -1 marks a non-participating
   group. Issue #974. */

/* An element a TYPED array is asked to hold, arriving boxed (a value whose
   kind is decided at run time). The typed array holds one kind: a value of
   that kind is stored, nil is the kind's own nil, an Integer is accepted by a
   Float array as CRuby's arithmetic would, and anything else is refused.
   These used to coerce (`"z".to_i` into an int array, an Integer into ""
   for a string array), which stored a wrong value and said nothing (#4481).
   CRuby's Array would hold the value; the typed array cannot, and refusing
   is the one answer that never lies about what is in it. */
SP_NORETURN SP_COLD static void sp_raise_typed_elem(sp_RbVal v, const char *kind) {
  sp_exc_stage_recv(v);
  sp_raise_cls("TypeError", sp_sprintf("cannot store %s into an Array[%s]: a typed array holds one kind of element",
                                       sp_poly_class_name(v), kind));
}
static SP_O0_INLINE sp_oint sp_poly_elem_i(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return sp_oint_of(v.v.i);
  if (v.tag == SP_TAG_NIL) return sp_oint_nil();
  sp_raise_typed_elem(v, "Integer");
}
static SP_O0_INLINE sp_ofloat sp_poly_elem_f(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return sp_ofloat_of(v.v.f);
  if (v.tag == SP_TAG_INT) return sp_ofloat_of((sp_float)v.v.i);
  if (v.tag == SP_TAG_NIL) return sp_ofloat_nil();
  sp_raise_typed_elem(v, "Float");
}
/* ...into an Integer or Float slot that holds no nil: nil is the operand
   TypeError there */
static SP_O0_INLINE SP_UNUSED sp_int sp_poly_elem_i_v(sp_RbVal v) { return sp_oint_arg(sp_poly_elem_i(v)); }
static SP_O0_INLINE SP_UNUSED sp_float sp_poly_elem_f_v(sp_RbVal v) { return sp_ofloat_arg(sp_poly_elem_f(v)); }
/* A typed String container stores the box's own handle. Its byte
   reader borrows the payload only after validating the element. */
static SP_O0_INLINE sp_strelem sp_poly_elem_e(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return (sp_strelem)v.v.p;
  if (v.tag == SP_TAG_NIL) return NULL;
  sp_raise_typed_elem(v, "String");
}
static SP_O0_INLINE const char *sp_poly_elem_s(sp_RbVal v) {
  sp_strelem h = sp_poly_elem_e(v);
  return h ? sp_strbuf_read(h) : NULL;
}
/* The same rules for a key or a value a TYPED hash is asked to store: the
   compiler settled the hash's variant and did not widen it for this store.
   Loud, as sp_poly_typed_hash_store_miss is, not a key or value converted
   to the variant's kind ("z" stored as 0). A typed key or value has no nil:
   a hash that stores one is poly (the analysis widens it). */
SP_NORETURN SP_COLD static void sp_raise_typed_hash_part(sp_RbVal v, const char *part, const char *kind) {
  sp_exc_stage_recv(v);
  sp_raise_cls("TypeError", sp_sprintf("cannot store %s as a %s of a hash Spinel typed with %s %ss (the hash was not widened for this store)",
                                       sp_poly_class_name(v), part, kind, part));
}
static SP_O0_INLINE sp_int sp_poly_hval_i(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  sp_raise_typed_hash_part(v, "value", "Integer");
}
/* ...with its nil, for the store that keeps one (DESIGN.md D3b-ii) */
static SP_O0_INLINE sp_oint sp_poly_hval_oi(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return sp_oint_of(v.v.i);
  if (v.tag == SP_TAG_NIL) return sp_oint_nil();
  sp_raise_typed_hash_part(v, "value", "Integer");
}
static SP_O0_INLINE sp_float sp_poly_hval_f(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return v.v.f;
  if (v.tag == SP_TAG_INT) return (sp_float)v.v.i;
  sp_raise_typed_hash_part(v, "value", "Float");
}
static sp_strelem sp_poly_hval_e(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return (sp_strelem)v.v.p;
  if (v.tag == SP_TAG_NIL) return NULL;
  sp_raise_typed_hash_part(v, "value", "String");
}
static SP_O0_INLINE sp_int sp_poly_hkey_i(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  sp_raise_typed_hash_part(v, "key", "Integer");
}
/* An Integer-keyed table's lookup key from a Bignum slot or a boxed value:
   the Integer when an sp_int holds it, else the nil key no entry matches */
static SP_O0_INLINE SP_UNUSED sp_oint sp_bigint_okey(sp_Bigint *b) {
  return (b && sp_bigint_fits_int(b)) ? sp_oint_of((sp_int)sp_bigint_to_int(b)) : sp_oint_nil();
}
static SP_O0_INLINE SP_UNUSED sp_oint sp_poly_okey(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return sp_oint_of(v.v.i);
  if (v.tag == SP_TAG_BIGINT) return sp_bigint_okey((sp_Bigint *)v.v.p);
  return sp_oint_nil();
}
static SP_O0_INLINE const char *sp_poly_hkey_s(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  sp_raise_typed_hash_part(v, "key", "String");
}
static SP_O0_INLINE sp_sym sp_poly_hkey_sym(sp_RbVal v) {
  if (v.tag == SP_TAG_SYM) return (sp_sym)v.v.i;
  sp_raise_typed_hash_part(v, "key", "Symbol");
}
/* A boxed value narrowed into a Symbol slot: its Symbol, or the slot's nil
   sentinel for nil. Anything else is refused rather than read as a Symbol
   id. */
static SP_O0_INLINE sp_sym sp_poly_to_sym_or_nil(sp_RbVal v) {
  if (v.tag == SP_TAG_SYM) return (sp_sym)v.v.i;
  if (v.tag == SP_TAG_NIL) return (sp_sym)-1;
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Symbol", sp_poly_class_name(v)));
}
/* A boxed array of any kind, re-laid as a typed array one element at a time
   under the rules above: the source of a typed-array splice whose RHS is only
   known at run time to be an array (a poly array from `poly.first(n)`). */
static SP_O0_INLINE sp_IntArray *sp_IntArray_from_elems(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *p = sp_poly_to_poly_array(v); SP_GC_ROOT(p);
  sp_IntArray *r = sp_IntArray_new(); SP_GC_ROOT(r);
  if (!p) { sp_IntArray_push_nil(r); return r; }
  for (sp_int i = 0; i < p->len; i++) sp_IntArray_push_o(r, sp_poly_elem_i(p->data[i]));
  return r;
}
static SP_O0_INLINE sp_FloatArray *sp_FloatArray_from_elems(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *p = sp_poly_to_poly_array(v); SP_GC_ROOT(p);
  sp_FloatArray *r = sp_FloatArray_new(); SP_GC_ROOT(r);
  if (!p) { sp_FloatArray_push_nil(r); return r; }
  for (sp_int i = 0; i < p->len; i++) sp_FloatArray_push_o(r, sp_poly_elem_f(p->data[i]));
  return r;
}
static SP_O0_INLINE sp_StrArray *sp_StrArray_from_elems(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *p = sp_poly_to_poly_array(v); SP_GC_ROOT(p);
  sp_StrArray *r = sp_StrArray_new(); SP_GC_ROOT(r);
  if (!p) { sp_StrArray_push_e(r, sp_poly_elem_e(sp_box_nil())); return r; }
  for (sp_int i = 0; i < p->len; i++) sp_StrArray_push_e(r, sp_poly_elem_e(p->data[i]));
  return r;
}
static inline sp_RbVal sp_yield_one(sp_RbVal v);
sp_RbVal sp_poly_str_shl(sp_RbVal a, sp_RbVal b);
sp_RbVal sp_poly_str_shl_builtin(sp_RbVal a, sp_RbVal b);
static sp_RbVal sp_poly_shl(sp_RbVal a, sp_RbVal b);
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_shl_builtin(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_STRBUF && a.v.p)
    return sp_poly_str_shl_builtin(a, b);
  return sp_poly_shl(a, b);
}
static inline sp_bool sp_poly_frozen(sp_RbVal v);
/* sp_arr_for_store for a store on the fast path: an Integer for an
   Integer array and a Float for a Float array that are still typed need no
   call */
static SP_INLINE sp_RbVal sp_arr_store_recv(sp_RbVal v, sp_RbVal val) {
  if (v.tag != SP_TAG_OBJ || v.cls_id >= 0 || v.cls_id < SP_BUILTIN_SYM_ARRAY || !v.v.p) return v;
  if (((v.cls_id == SP_BUILTIN_INT_ARRAY && val.tag == SP_TAG_INT) || (v.cls_id == SP_BUILTIN_FLT_ARRAY && val.tag == SP_TAG_FLT)) &&
      !sp_typed_fwds(v.v.p)) return v;
  return sp_arr_for_store(v, val);
}
static SP_INLINE sp_RbVal sp_yielder_push(sp_RbVal yielder, sp_RbVal value) {
  sp_Fiber_yield(sp_yield_one(value));
  return yielder;
}
static SP_O0_INLINE sp_RbVal sp_poly_shl(sp_RbVal a, sp_RbVal b) { b = sp_arr_res(b);
  /* Proc#<< composes the other way round: `f << g` calls g then f (#2880) */
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_PROC) {
    if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_PROC)
      return sp_box_proc(sp_proc_compose_v(a.v.p, b.v.p));
    if (!sp_poly_is_user_obj(b)) return sp_box_proc(sp_proc_compose_v(a.v.p, sp_poly_to_proc_v(b)));
  }
  /* a user class's own #<< comes before every builtin reading of the
     operator -- the object is not an array and not an integer (#3502) */
  if (sp_poly_is_user_obj(a)) return sp_poly_binop_bad("<<", a, b);
  /* a generator's yielder captured by a proc: Fiber.yield on the generator's
     own fiber, which is the one the proc runs on */
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_YIELDER) return sp_yielder_push(a, b);
  /* Dispatch by recv cls_id: an IntArray / PolyArray / etc. boxed
     into a poly slot still wants Array#<< (push), not Integer#<<
     (bit-shift). Falls through to bit-shift only when the recv is
     a non-array. Returns the recv (matching `<<`s chainability). */
  if (a.tag == SP_TAG_OBJ) {
    /* a frozen Array raises FrozenError before the value is converted to
       its element kind: a String pushed onto a frozen Integer Array is the
       FrozenError, not the element's TypeError */
    if (a.v.p && sp_poly_is_array_kind(a.cls_id) && sp_poly_frozen(a)) sp_raise_frozen_array_v(a);
    a = sp_arr_store_recv(a, b);   /* a typed array that cannot hold b becomes a general one */
    if (a.cls_id == SP_BUILTIN_INT_ARRAY) {
      sp_IntArray_push_o((sp_IntArray *)a.v.p, sp_poly_elem_i(b));
      return a;
    }
    if (a.cls_id == SP_BUILTIN_POLY_ARRAY) {
      sp_PolyArray_push((sp_PolyArray *)a.v.p, b);
      return a;
    }
    if (a.cls_id == SP_BUILTIN_PTR_ARRAY) {
      sp_PtrArray *pa = (sp_PtrArray *)a.v.p;
      sp_PtrArray_push(pa, sp_PtrArray_elem_unbox(pa, b));   /* its own kind, or TypeError (#4486) */
      return a;
    }
    if (a.cls_id == SP_BUILTIN_FLT_ARRAY) {
      sp_FloatArray_push_o((sp_FloatArray *)a.v.p, sp_poly_elem_f(b));
      return a;
    }
    if (a.cls_id == SP_BUILTIN_STR_ARRAY) {
      /* a shared-mutable handle pushed into a typed string array stores its
         CONTENTS (the typed storage cannot hold the handle); an empty push
         here silently blanked the element (#3327) */
      sp_strelem _es = sp_poly_elem_e(b);
      sp_StrArray_push_e((sp_StrArray *)a.v.p, _es);
      return a;
    }
    if (a.cls_id == SP_BUILTIN_STRBUF && a.v.p)
      return sp_poly_str_shl(a, b);
    if (a.cls_id == SP_BUILTIN_IO && a.v.p) {
      /* IO#<< through a boxed handle writes and chains (#2802) */
      /* A String operand writes its own byte count; only a stringified value
         needs strlen (sp_poly_to_s can answer an unmarked static name). Without
         the split, `io << binary` truncated or not depending on whether
         inference typed the operand -- the same bug, but intermittent. A
         shared String's box (SP_BUILTIN_STRBUF) is read as its bytes first. */

      if (sp_rbval_is_string(b)) sp_File_write_bin((sp_File *)a.v.p, sp_rbval_string_bytes(b));
      else sp_File_write((sp_File *)a.v.p, sp_poly_to_s(b));
      return a;
    }
    if (a.cls_id == SP_BUILTIN_QUEUE && a.v.p) {
      /* Queue#<< (and #push / #enq, which lower to it) appends and chains.
         Without an arm the boxed handle fell past every case to the Integer
         bit-shift fallback below, so a push through a yielded Queue was
         silently discarded and the queue stayed empty. */
      sp_Queue_push((sp_queue *)a.v.p, b);
      return a;
    }
    /* A user object with a `<<` method (a Set held as a Hash value, #3174):
       dispatch through the user-binop hook, which mutates it in place and
       returns the receiver -- not the Integer#<< bit-shift fallback below. */
    if (a.cls_id >= 0) return sp_poly_binop_bad("<<", a, b);
  }
  /* Integer#<< is Integer's alone (see sp_poly_bitop); Array, String, IO,
     Queue, Proc and a user class were all answered above. */
  if (a.tag != SP_TAG_INT && a.tag != SP_TAG_BIGINT) return sp_poly_binop_bad("<<", a, b);
  /* Integer#<<. A Bignum receiver shifts as a Bignum; an int receiver whose
     result escapes the word promotes under --int-overflow=promote and
     raises/wraps per mode otherwise (sp_int_shl carries those semantics). */
  if (a.tag == SP_TAG_BIGINT)
    return sp_box_bigint(sp_bigint_shl((sp_Bigint *)a.v.p, sp_poly_bit_operand(b, 1)));
  {
    sp_int x = sp_poly_to_i(a), n = sp_poly_bit_operand(b, 1);
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
    if (n >= 0 && x != 0) {
      const sp_int w = (sp_int)(sizeof(sp_int) * 8);
      sp_int r = n >= w ? 0 : (sp_int)((uintptr_t)x << n);
      if (n >= w || (r >> n) != x)
        return sp_box_bigint(sp_bigint_shl(sp_bigint_new_int(x), n));
    }
#endif
    return sp_box_int(sp_int_shl(x, n));
  }
}
/* sp_poly_bsub_op for each operator an element's or an attribute's
   op-assign folds with (`a[0] += v`, `o.v += v`): bsub_op_fn names them */
#define SP_POLY_BSUB_FN(nm, op) \
  static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_bsub_##nm(sp_RbVal a, sp_RbVal b) { \
    sp_RbVal u; \
    if (sp_poly_bsub_binop(op, a, b, &u)) return u; \
    return sp_poly_##nm(a, b); \
  }
SP_POLY_BSUB_FN(add, "+") SP_POLY_BSUB_FN(sub, "-") SP_POLY_BSUB_FN(mul, "*") SP_POLY_BSUB_FN(div, "/")
SP_POLY_BSUB_FN(mod, "%") SP_POLY_BSUB_FN(pow_recv, "**") SP_POLY_BSUB_FN(shl, "<<") SP_POLY_BSUB_FN(shr, ">>")
SP_POLY_BSUB_FN(band, "&") SP_POLY_BSUB_FN(bor, "|") SP_POLY_BSUB_FN(bxor, "^")
#undef SP_POLY_BSUB_FN
/* Fold an operator named by a runtime symbol (`arr.reduce(sym)` where sym is
   not statically known, e.g. a block param): dispatch the common arithmetic,
   bitwise, and shift operators on the boxed operands. An unknown operator is a
   NoMethodError, like sending it. */
static SP_O0_INLINE sp_RbVal sp_poly_binop_sym(sp_RbVal a, sp_sym op, sp_RbVal b) {
  const char *s = sp_sym_name_fn ? sp_sym_name_fn(op) : sp_str_empty;
  /* Interned names carry a byte length. An embedded NUL must not
     dispatch its prefix through a builtin or the C-string fallback. */
  if (s && memchr(s, 0, sp_str_byte_len(s)))
    return sp_raise_nomethod(sp_reduce_missing_op_msg(op, a, b));
  if (s && s[0] && !s[1]) {
    switch (s[0]) {
      case '+': return sp_poly_add(a, b);
      case '-': return sp_poly_sub(a, b);
      case '*': return sp_poly_mul(a, b);
      case '/': return sp_poly_div(a, b);
      case '%': return sp_poly_mod(a, b);
      case '&': return sp_poly_band(a, b);
      case '|': return sp_poly_bor(a, b);
      case '^': return sp_poly_bxor(a, b);
      default: break;
    }
  }
  if (s && strcmp(s, "**") == 0) return sp_poly_pow(a, b);
  if (s && strcmp(s, "<<") == 0) return sp_poly_shl(a, b);
  if (s && strcmp(s, ">>") == 0) return sp_poly_shr(a, b);
  return sp_poly_binop_bad(s ? s : "", a, b);
}
/* Apply a binary operator named by string to two boxed operands. Used by the
   generated coerce dispatch to finish the protocol on the pair #coerce
   answered; an unknown operator answers nil rather than raising, and the
   caller's original TypeError stands. */
sp_RbVal sp_poly_binop_apply_m(const char *op, sp_RbVal a, sp_RbVal b, const sp_PolyModeOps *ops);
static inline sp_RbVal sp_poly_binop_apply(const char *op, sp_RbVal a, sp_RbVal b) { return sp_poly_binop_apply_m(op, a, b, sp_poly_mode_ops()); }
static SP_O0_INLINE sp_int sp_PolyArray_length(sp_PolyArray *a) { if (!a) return 0; return a->len; }
static SP_O0_INLINE sp_int sp_PolyArray_length_m(sp_PolyArray *a) { if (SP_UNLIKELY(!a)) sp_nil_recv("length"); return a->len; }
/* Where a boxed Array of any kind keeps its length, read through at each
   step by a walk whose block may push onto it or pop it (the header does not
   move; only its buffer is reallocated), or `other` for any other value. */
static inline const sp_int *sp_poly_arr_len_ref(sp_RbVal a, const sp_int *other) { a = sp_arr_res(a);
  if (a.tag != SP_TAG_OBJ || !a.v.p) return other;
  switch (a.cls_id) {
    case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_SYM_ARRAY: return &((sp_IntArray *)a.v.p)->len;
    case SP_BUILTIN_FLT_ARRAY: return &((sp_FloatArray *)a.v.p)->len;
    case SP_BUILTIN_STR_ARRAY: return &((sp_StrArray *)a.v.p)->len;
    case SP_BUILTIN_POLY_ARRAY: return &((sp_PolyArray *)a.v.p)->len;
    case SP_BUILTIN_PTR_ARRAY: return &((sp_PtrArray *)a.v.p)->len;
    default: return other;
  }
}
/* Helpers for iterating over a poly value that holds a boxed array. */
static SP_O0_INLINE sp_int sp_poly_arr_len(sp_RbVal a) { a = sp_arr_res(a);
  if (a.tag != SP_TAG_OBJ) return 0;
  switch (a.cls_id) {
    case SP_BUILTIN_INT_ARRAY:
    case SP_BUILTIN_SYM_ARRAY: return ((sp_IntArray *)a.v.p)->len;
    case SP_BUILTIN_FLT_ARRAY: return ((sp_FloatArray *)a.v.p)->len;
    case SP_BUILTIN_STR_ARRAY: return ((sp_StrArray *)a.v.p)->len;
    case SP_BUILTIN_POLY_ARRAY: return ((sp_PolyArray *)a.v.p)->len;
    case SP_BUILTIN_PTR_ARRAY: return a.v.p ? ((sp_PtrArray *)a.v.p)->len : 0;
    case SP_BUILTIN_STR_INT_HASH: return ((sp_StrIntHash *)a.v.p)->len;
    case SP_BUILTIN_STR_STR_HASH: return ((sp_StrStrHash *)a.v.p)->len;
    case SP_BUILTIN_INT_STR_HASH: return ((sp_IntStrHash *)a.v.p)->len;
    case SP_BUILTIN_INT_INT_HASH: return ((sp_IntIntHash *)a.v.p)->len;
    default: return 0;
  }
}
/* n-way Cartesian product: given `n` array values, return a poly array of the
   `len(arrs[0]) * len(arrs[1]) * ...` tuples, each a poly array with one element
   drawn from each input in order (an odometer over the index vector). The caller
   keeps `arrs[i]` rooted across this call; `res` and the current `tuple` are
   rooted here so a push-triggered collection cannot reclaim a partial tuple.
   Any empty input yields an empty product. */
sp_PolyArray *sp_poly_set_operand(sp_RbVal v);   /* fwd */
sp_PolyArray *sp_poly_product(sp_RbVal *arrs, sp_int n);
static sp_bool sp_poly_case_eq_match(sp_RbVal pat, sp_RbVal e);   /* defined below */
/* `when *arr` in a case value: does any element of arr match the
   scrutinee? The scrutinee equal to the element, as before, or the element
   matching it through sp_poly_case_eq_match: a Class its instances, a Regexp
   a String (setting $~, as a `when` arm does), a Range its members. A
   value that is not an Array spreads as a splat does (sp_splat_to_array):
   a Range as its to_a, which raises for an open one, nil as [] and a
   String, Symbol or number as [x]. Read as an Array, a Range held no
   elements (`when *(1..3)` matched nothing) and a String its byte count of
   nils (`when *"ab"` matched a nil subject). Each element is asked once,
   as CRuby's `elem === subject` (sp_poly_case_eq_match, whose last arm is
   Object#=== calling ==). */
sp_RbVal sp_splat_to_array(sp_RbVal v);
static SP_O0_INLINE sp_bool sp_case_splat_match(sp_RbVal scrut, sp_RbVal arr) { arr = sp_arr_res(arr);
  SP_GC_ROOT_RBVAL(scrut);
  SP_GC_ROOT_RBVAL(arr);
  if (!(arr.tag == SP_TAG_OBJ && sp_poly_is_array_kind(arr.cls_id))) arr = sp_splat_to_array(arr);
  sp_int n = sp_poly_length(arr);
  for (sp_int i = 0; i < n; i++)
    if (sp_poly_case_eq_match(sp_poly_arr_get(arr, i), scrut)) return TRUE;
  return FALSE;
}
/* A subjectless `when *x`: any element of x's splat is true. */
static SP_O0_INLINE SP_UNUSED sp_bool sp_case_splat_any(sp_RbVal arr) { arr = sp_arr_res(arr);
  SP_GC_ROOT_RBVAL(arr);
  if (!(arr.tag == SP_TAG_OBJ && sp_poly_is_array_kind(arr.cls_id))) arr = sp_splat_to_array(arr);
  sp_int n = sp_poly_length(arr);
  for (sp_int i = 0; i < n; i++)
    if (sp_poly_truthy(sp_poly_arr_get(arr, i))) return TRUE;
  return FALSE;
}
/* `break *x` / `next *x`: Ruby's splat-to-array -- nil becomes [], an array
   stays itself, a hash spreads its pairs, an Integer or String Range its
   members and an Enumerator the items it yields; any other value wraps in a
   one-element array. */
static sp_PolyArray *sp_poly_to_a_arr(sp_RbVal v);
sp_PolyArray *sp_poly_to_a_arr_as(sp_RbVal v, const char *m, int nil_ok);
sp_RbVal sp_poly_enum_chk(sp_RbVal v, const char *m);
sp_PolyArray *sp_enum_items_from(sp_RbVal v);
sp_RbVal sp_splat_to_array(sp_RbVal v);
/* sp_poly_arr_get's other array kinds, out of line: their boxing helpers are
   calls (the nil-aware box_elem), and a call anywhere in sp_poly_arr_get made
   clang build a frame on its poly-array fast path too, which every
   `@fetch[addr][addr]` of optcarrot's runs through */
SP_COLD sp_RbVal sp_poly_arr_get_typed(sp_RbVal a, sp_int i);
static SP_O0_INLINE sp_RbVal sp_poly_arr_get(sp_RbVal a, sp_int i) {
  if (a.tag != SP_TAG_OBJ) return sp_box_nil();
  /* The poly array is the common case -- a boxed pair being destructured, an
     element read out of a container -- so answer it before the switch: the
     cls_ids are negative and scattered, which the compiler turns into a chain
     of compares rather than a jump table. */
  if (a.cls_id == SP_BUILTIN_POLY_ARRAY) {
    sp_PolyArray *ar = (sp_PolyArray *)a.v.p;
    if (!ar) return sp_box_nil();
    if (i < 0) i += ar->len;
    if (i < 0 || i >= ar->len) return sp_box_nil();
    return ar->data[i];
  }
  return sp_poly_arr_get_typed(a, i);
}
/* Coerce a poly value that holds an array (any builtin array kind) into an
   sp_PolyArray of boxed elements. A poly-array value is returned as-is; nil or a
   non-array yields an empty array. Lets block methods (flat_map/each/...) run on
   a poly receiver whose array-ness is only known at runtime. */
sp_PolyArray *sp_poly_to_poly_array(sp_RbVal v);

/* The Array a builtin just built for a boxed receiver, before a push of
   elements of `kinds` (1 Integer, 2 Float, 4 String, 8 Symbol, 16 another
   value): an Integer, Float, String or Symbol Array that cannot hold them is
   copied into the general Array, which nothing else holds either (the
   analysis asks for this only there, an_push_lifts_boxed), so the push
   stores what CRuby's Array stores. Any other value as it is. */
sp_RbVal sp_ary_lift_kinds(sp_RbVal a, int kinds);

/* A boxed value an --rbs `Array[untyped]` seed reads as the poly array: an
   Array of another kind (an Integer array passed on through an `untyped`
   parameter) is copied into one, where reading its header as a poly array's
   saw an empty Array (#8452). nil stays NULL. Anything else raises
   TypeError, as a seeded Time slot does (#10154): an object of another
   class has no Array header, and reading it as one crashed. */
sp_PolyArray *sp_poly_as_poly_array(sp_RbVal v);

/* The ARGUMENT of an Array set operation (`&` `|` `-`), arriving through a poly
   slot: an Array at run time becomes the poly array the set-op primitives take,
   anything else raises CRuby's TypeError. A statically poly argument had no
   route to those primitives at all -- `&` and `|` had no arm and would not
   compile, and `-` fell through to the generic poly binop, whose failure
   message read "no implicit conversion of Array into Array" on two real
   Arrays (#3475). */
/* A boxed argument that has to be an Array (concat's): an Array, or what
   #to_ary answers, else CRuby's TypeError naming its class */
sp_RbVal sp_poly_ary_arg_ck(sp_RbVal v);
sp_PolyArray *sp_poly_set_operand(sp_RbVal v);
/* Coerce a poly value that a container-read Array method (find/reject/sort/
   each_index) was called on to a poly array, raising CRuby's NoMethodError when
   it is not an Array at run time (e.g. the method reached a nil ivar). (#2928) */
/* The receiver of an Integer-only iterator (times/upto/downto) reached through
   a boxed value. The sibling of sp_poly_arr_recv above: a value that is not an
   Integer answers NoMethodError naming the method, rather than being coerced
   to some number and running the loop anyway. */
/* The Float owner's coercion for a name it shares with Integer (step): a
   Float box unboxes, anything else raises the NoMethodError the call would
   have raised (the Integer arm has already taken an Integer box). */
sp_float sp_poly_float_recv(sp_RbVal v, const char *m);
/* The Range owners' coercions (step / bsearch with a block): a boxed Range
   of the owner's kind is its heap copy, read by value; anything else raises
   the NoMethodError the call would have raised. */
sp_Range sp_poly_range_recv(sp_RbVal v, const char *m);
sp_FloatRange sp_poly_frange_recv(sp_RbVal v, const char *m);
sp_TimeRange *sp_poly_trange_recv(sp_RbVal v, const char *m);
sp_ObjRange *sp_poly_orange_recv(sp_RbVal v, const char *m);
SP_UNUSED sp_StrRange sp_poly_srange_recv(sp_RbVal v, const char *m);
/* Integer#even? and #odd? on a boxed receiver: an Integer or a Bignum
   returns its parity, and another value raises NoMethodError, as CRuby's
   Float, Array and String do (sp_poly_recv_i converted them to an Integer). */
sp_bool sp_poly_parity_p(sp_RbVal v, const char *m, int odd);
sp_int sp_poly_chr_code(sp_RbVal v, sp_RbVal enc);
sp_RbVal sp_poly_chr_enc(sp_RbVal v, sp_RbVal enc);
sp_int sp_poly_int_recv(sp_RbVal v, const char *m);
/* upto's receiver where the limit is a number of class lim_cls: a String
   has upto too, and a numeric limit is its TypeError, where the Integer
   coercion denied the method */
sp_int sp_poly_upto_recv(sp_RbVal v, const char *lim_cls);
/* A mutated element that the typed original has no representation for: a
   String written into an Array of Integers through a boxed receiver. CRuby's
   Array holds anything; the typed original cannot, and it cannot be re-laid
   from here (the container slot that holds it is not in reach), so the
   write-back refuses rather than coerce the value into something it was not
   -- the earlier map! write-back answered 0 for such a String. */
SP_NORETURN SP_COLD void sp_raise_writeback_kind(sp_RbVal v, const char *into);
/* Can the typed Array behind a box of class cls hold v as an element? Raises
   sp_raise_writeback_kind if not; nil is an element of an Integer or a Float
   Array (a fill(v, 3) past the end pads with it, as the typed fill does), and
   an Integer one of a Float Array. A pointer array checks its own kind as it
   unboxes (sp_PtrArray_elem_unbox). */
void sp_poly_arr_fit_check(int cls, sp_RbVal v);
/* A mutator's write-back through a boxed receiver: sp_poly_arr_recv
   normalizes a TYPED array to a poly COPY, so in-place rewrites never reached
   the original (#3234). Replace the original's contents with the mutated
   elements, in its own representation; a POLY_ARRAY receiver shares storage
   and needs nothing. The length follows the work array -- reject!, uniq! and
   slice! shrink it, fill(n) can grow it. Frozenness was refused at the
   coercion, before the mutator ran. */
void sp_poly_arr_writeback(sp_RbVal orig, sp_PolyArray *work);
sp_PolyArray *sp_enum_items_from(sp_RbVal v);   /* fwd: hash -> [key, value] pairs */
sp_PolyArray *sp_enum_to_a_boxed(sp_RbVal v);   /* fwd: drain an enumerator */
sp_PolyArray *sp_poly_arr_recv(sp_RbVal v, const char *m);

/* Is the array a boxed value holds frozen? The flag rides in each array
   struct, not in the GC header. */
sp_bool sp_poly_array_frozen(sp_RbVal v);
/* The receiver of an Array-only method (sort!, fill, transpose, ...) reached
   through a boxed value: an Array at run time, as a poly array, and anything
   else -- a Hash, whose pairs sp_poly_arr_recv would have offered, a nil, a
   String -- CRuby's NoMethodError naming the method. A mutator (`mut`) asks
   about frozenness here, before any work: the typed emitter it re-enters
   works on the poly copy, so only the write-back would notice, after a
   block had already run over every element. */
/* The receivers a boxed Array face accepts, asked by the generated code ahead of a zero-argument face call (see sp_poly_face_str_ok). */
static inline int sp_poly_face_array_ok(sp_RbVal v) { return v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id); }
sp_PolyArray *sp_poly_array_recv(sp_RbVal v, const char *m, int mut);
/* A block mutator (select! reject! keep_if delete_if map!) over a boxed
   receiver runs on the Array itself, through the boxed accessors, as CRuby's
   runs on the live array: what the block does to the receiver -- a push, an
   element write, a pop -- is what the next step reads. Run on the poly copy
   and written back, the block's changes were neither seen by the loop nor
   kept after it (`args.reject! { args << f }` lost f). An Array of any kind
   is its own receiver here, checked for frozenness first; anything else
   coerces as sp_poly_arr_recv does, into a copy nothing writes back to,
   which is what the write-back did for it too. */
sp_RbVal sp_poly_arr_live_recv(sp_RbVal v, const char *m);
static inline void sp_PolyArray_set(sp_PolyArray *a, sp_int i, sp_RbVal v);   /* fwd: defined below */
/* `a.fill(v[, start[, len]])` on a boxed receiver with Integer offsets
   (argc counts v; a nil start is 0, a nil length runs to the end): a
   PolyArray, and an Integer or Float Array whose span is in bounds and
   whose kind v is, fill in place; anything else fills a boxed copy and
   writes it back. Answers the receiver. */
sp_RbVal sp_poly_fill(sp_RbVal recv, sp_RbVal v, int argc, sp_oint start, sp_oint len);
/* One element such a loop stores, in the original's own representation and
   under the write-back's checks: a typed Array cannot take an element of
   another kind, and cannot be re-laid from here. The check is per store, so
   a map! that raises it leaves the elements before it rewritten, where the
   write-back left the whole Array as it was; either way CRuby, whose Array
   holds anything, would have stored the value. */
void sp_poly_arr_live_set(sp_RbVal a, sp_int i, sp_RbVal v);
/* ...and the length the filter cuts the original to at the end */
void sp_poly_arr_live_truncate(sp_RbVal a, sp_int n);
/* ...and the length a fill grows it to first, the new slots nil */
void sp_poly_arr_live_grow(sp_RbVal a, sp_int n);
/* The receiver of an Enumerable method reached through a boxed value: its
   elements (a hash's pairs, a range's members) as a poly array, and for a
   value that is no collection at all -- an Integer, a String, nil --
   CRuby's NoMethodError, where the bare materialization answered an empty
   list and the call went on as if over nothing. */
/* The receivers a boxed Enumerable face accepts (an object at all: sp_enum_items_from answers for the collections), see sp_poly_face_str_ok. */
static inline int sp_poly_face_enum_ok(sp_RbVal v) { return v.tag == SP_TAG_OBJ; }
sp_PolyArray *sp_poly_enum_recv(sp_RbVal v, const char *m);

/* Keep the fold in the runtime. Use the caller's symbol dispatch so both
   forms share operator lookup and the caller's integer overflow mode. */
typedef sp_RbVal (*sp_InjectOp)(sp_RbVal, sp_sym, sp_RbVal);
sp_RbVal sp_poly_inject_sym_m(sp_RbVal v, sp_sym op, sp_InjectOp apply);
static inline sp_RbVal sp_poly_inject_sym(sp_RbVal v, sp_sym op) {
  return sp_poly_inject_sym_m(v, op, sp_poly_binop_sym);
}
sp_RbVal sp_poly_inject_init_sym_m(sp_RbVal v, sp_RbVal init, sp_sym op, sp_InjectOp apply);
static inline sp_RbVal sp_poly_inject_init_sym(sp_RbVal v, sp_RbVal init, sp_sym op) {
  return sp_poly_inject_init_sym_m(v, init, op, sp_poly_binop_sym);
}
/* The argument vector for `format`/`String#%` from a single poly right-hand
   side: an Array value is spread across the directives, any other value formats
   as a one-element list. Used when the `%` RHS is statically poly so the array
   vs scalar distinction is only known at runtime. */
sp_PolyArray *sp_format_args(sp_RbVal v);
/* Array#<=> across any pair of builtin array kinds: lexicographic element-wise
   compare, breaking ties on length. CRuby asks each pair `<=>`, which is
   sp_poly_spaceship, not sp_poly_cmp: Object#<=> answers 0 for nil against
   nil (a typed array's nil too), true against true, or two == objects, so
   the walk goes on where sp_poly_cmp calls the pair incomparable, and
   `[nil, 3] <=> [nil, 4]` is -1. `*comparable` is cleared when a pair's `<=>`
   is nil (CRuby yields nil there). */
sp_int sp_poly_arr_cmp(sp_RbVal a, sp_RbVal b, sp_bool *comparable);
/* Kernel#Array(x): nil -> []; an array -> its elements; anything else -> [x].
   Array-typed arguments are passed through directly in codegen, so this runs
   for nil/scalars and for a poly value that may hold an array at run time. */
/* Kernel#Array's TypeError for a to_ary or to_a (m) that answered a (no Array) */
sp_PolyArray *sp_kernel_array(sp_RbVal x);
sp_RbVal sp_kernel_array_v(sp_RbVal x);   /* boxed: an Array of any kind as itself */
/* Issues #770, #789: NULL + bounds guard. Out-of-range set no-ops. */
SP_NOINLINE SP_COLD void sp_PolyArray_set_cold(sp_PolyArray *a, sp_int i, sp_RbVal v);
/* An in-bounds store into a live array, the common case, inlines as the typed
   arrays' does (sp_IntArray_set). */
static inline void sp_PolyArray_set(sp_PolyArray *a, sp_int i, sp_RbVal v) { if (SP_LIKELY(a && !a->frozen && i >= 0 && i < a->len)) { sp_gc_wb((void*)a); a->data[i] = v; return; } sp_PolyArray_set_cold(a, i, v); }
sp_PolyArray *sp_PolyArray_slice(sp_PolyArray *a, sp_int start, sp_int len);
sp_PolyArray *sp_PolyArray_slice_range(sp_PolyArray *a, sp_int start, sp_int end_, sp_int excl);
/* 2-arg slice on a poly receiver: dispatch to the typed slice functions. */
static sp_RbVal sp_poly_callable_call(sp_RbVal v, sp_int n, const sp_int *args);
/* Call a bound Method whose stamped ABI a call site could not use: the site
   publishes each argument boxed in the side channel and hands the laundered
   copies over, and the trampoline picks the lane -- its per-target thunk, the
   poly ABI, or the legacy scalar one -- raising the NoMethodError itself for a
   target none of them fits. A site that classified its arguments statically
   and found them un-castable (a Float where the target takes sp_int, a count
   past the stamped arity) reaches that generality this way, instead of
   refusing a call the Method can perfectly well take. */
sp_int sp_method_proc_tramp(void *cap, sp_int argc, sp_int *args);
sp_RbVal sp_bm_call_boxed(void *m, sp_int n);
static sp_RbVal sp_poly_callable_spread(sp_RbVal v, sp_RbVal arr, int kwpos);
sp_RbVal sp_poly_slice(sp_RbVal a, sp_int start, sp_int len);
/* True when a boxed value is one of the builtin array kinds. */
static SP_O0_INLINE int sp_rbval_is_array(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ &&
    (v.cls_id == SP_BUILTIN_INT_ARRAY || v.cls_id == SP_BUILTIN_FLT_ARRAY ||
     v.cls_id == SP_BUILTIN_STR_ARRAY || v.cls_id == SP_BUILTIN_POLY_ARRAY ||
     v.cls_id == SP_BUILTIN_PTR_ARRAY);
}
/* 3-arg []= on a poly receiver whose runtime object is a builtin array. Matches
   CRuby: a POLY_ARRAY splices directly (sp_PolyArray_splice already inserts a
   nil/scalar src as one element, splats an array src, and nil-fills a gap past
   the end). A typed array stays typed only when the result provably remains
   homogeneous -- an empty ([]) src, a same-kind array, or a matching scalar, AND
   no nil-fill (start <= len). Otherwise it splices through a poly copy written
   back into it, and raises for an element it cannot hold. Returns the receiver
   (a plain string box answers its new value), which the caller stores back. */
/* The first element of `work` that typed array `orig` cannot hold as it is,
   or -1: sp_poly_arr_writeback's tests, except that an Integer does not fit
   a Float array (it would turn into a Float there, and CRuby keeps it an
   Integer) and nil does not fit a String array. */
sp_int sp_poly_arr_misfit(sp_RbVal orig, const sp_PolyArray *work);
/* `a[start, len] = src` of a boxed Array whose elements all fit typed array
   `recv` as they are: the elements are unboxed into a scratch row and spliced
   by the typed array's own splice, so a store into a large array costs the
   row, not a boxed copy of the whole array. 0 when one does not fit. */
int sp_poly_splice_unboxed(sp_RbVal recv, sp_int start, sp_int len, sp_PolyArray *src);
sp_RbVal sp_poly_splice(sp_RbVal recv, sp_int start, sp_int len, sp_RbVal src);
sp_RbVal sp_poly_splice_key(sp_RbVal recv, sp_RbVal key, sp_RbVal n, sp_RbVal src);
/* Resolve a String store's range before the replacement can change its length. */
void sp_str_aset_range_span(sp_Range original, sp_int len, sp_int *first, sp_int *count);
/* `arr[range] = src` on a poly receiver: resolve beginless (-> 0) and
   endless (-> length) endpoints and negative endpoints against the
   runtime length, then splice. A begin index below -length raises RangeError
   (CRuby uses RangeError here, not the (start,len) form's IndexError). */
sp_RbVal sp_poly_splice_range(sp_RbVal recv, sp_Range r, sp_RbVal src);
/* arr[Range] / arr.slice(Range) on a poly receiver. A Range index used to fall
   through the poly `[]` as index 0, so every range answered the first element
   -- the array read out of a nested Array or Hash is exactly the shape that
   lands here (#3464). The string receiver was already handled (#3175). */
/* A beginless Range carries INTPTR_MIN as its first, which is the sentinel
   and not an index: the string helpers read it as an ordinary negative and
   count back from the end, landing far out of range. sp_poly_arr_range
   open-codes this translation for the array kinds; the string and symbol
   arms take it from here. */
static SP_O0_INLINE sp_int sp_range_first_from(sp_Range r) {
  return r.nobeg ? 0 : r.first;
}
sp_RbVal sp_poly_arr_range(sp_RbVal recv, sp_Range r);
sp_RbVal sp_poly_arr_aseq(sp_RbVal recv, sp_RbVal idx);
/* Array#replace(other): replace recv's contents with other's, returning recv.
   recv keeps the same boxed pointer (the underlying array is mutated in place),
   so a nullable-array slot typed poly stays valid. A nil/non-array recv is a
   no-op (the call sites that reach a nil poly are dead-guarded in Ruby). */
/* sp_poly_replace: moved to lib/sp_cold.c */
sp_RbVal sp_poly_replace(sp_RbVal recv, sp_RbVal src);
sp_PolyArray *sp_PolyArray_slice_bang(sp_PolyArray *a, sp_int from, sp_int n);
/* combination/permutation over boxed elements (any array kind, via
   sp_poly_to_poly_array). Each emitted row is a boxed PolyArray. */
/* sp_poly_combination_recur: moved to lib/sp_cold.c */
void sp_poly_combination_recur(sp_PolyArray *src, sp_int start, sp_int k, sp_PolyArray *acc, sp_PolyArray *out);
sp_PolyArray *sp_PolyArray_combination(sp_PolyArray *a, sp_int k);
/* sp_poly_repeated_combination_recur: moved to lib/sp_cold.c */
void sp_poly_repeated_combination_recur(sp_PolyArray *src, sp_int start, sp_int k, sp_PolyArray *acc, sp_PolyArray *out);
sp_PolyArray *sp_PolyArray_repeated_combination(sp_PolyArray *a, sp_int k);
/* sp_poly_permutation_recur: moved to lib/sp_cold.c */
void sp_poly_permutation_recur(sp_PolyArray *src, sp_int k, sp_IntArray *used, sp_PolyArray *acc, sp_PolyArray *out);
/* sp_poly_repeated_permutation_recur: moved to lib/sp_cold.c */
void sp_poly_repeated_permutation_recur(sp_PolyArray *src, sp_int k, sp_PolyArray *acc, sp_PolyArray *out);
sp_PolyArray *sp_PolyArray_repeated_permutation(sp_PolyArray *a, sp_int k);
sp_PolyArray *sp_PolyArray_permutation(sp_PolyArray *a, sp_int k);
/* A nil-held Array slot is NULL, and nil.dup is nil (#9347). */
sp_PolyArray *sp_PolyArray_dup(sp_PolyArray *a);
static SP_O0_INLINE sp_PolyArray *sp_PolyArray_to_a(sp_PolyArray *a) { return a ? a : sp_PolyArray_new(); }
/* The Array `*a` spreads in a call: a copy, and `*nil` is nothing, an empty Array (a rest built from a nil splat is [], #9347). */
static SP_O0_INLINE sp_PolyArray *sp_PolyArray_splat(sp_PolyArray *a) { return a ? sp_PolyArray_dup(a) : sp_PolyArray_new(); }
/* Hold the elements supplied by *v before evaluating later arguments.
   Conversion copies a typed array but can return the caller's PolyArray. */
static sp_RbVal sp_splat_snapshot(sp_RbVal v) {
  sp_RbVal a = sp_splat_to_array(v);
  SP_GC_ROOT_RBVAL(a);
  sp_PolyArray *items = sp_poly_to_poly_array(a);
  if (a.tag == SP_TAG_OBJ && a.v.p == (void *)items) items = sp_PolyArray_splat(items);
  return sp_box_poly_array(items);
}

sp_PolyArray *sp_PolyArray_entries(sp_PolyArray *a);
sp_PolyArray *sp_PolyArray_replace(sp_PolyArray *dst, sp_PolyArray *src);
/* Array#replace where the SOURCE is of another kind -- `[1, 2].replace(["x"])`
   is ordinary Ruby, and the receiver becomes a copy of whatever the source
   holds. The typed arms can only serve a source of their own kind, so a poly
   receiver (which is what the widening leaves behind) reads the source through
   the boxed accessors, exactly as concat_into does. Frozen is checked before
   the truncation: dst->len = 0 would otherwise clear the array and only then
   let the first push raise. */
sp_PolyArray *sp_PolyArray_replace_from(sp_PolyArray *dst, sp_RbVal src);
/* Array#+ : a fresh (unfrozen) array of a's then b's elements. */
/* Array#concat: in-place append of another (any-kind) array's elements */
sp_PolyArray *sp_PolyArray_concat_into(sp_PolyArray *a, sp_RbVal other);
sp_PolyArray *sp_PolyArray_concat(sp_PolyArray *a, sp_PolyArray *b);
/* Array#* with an Integer on a boxed Array of any storage kind: a fresh
   array holding the elements n times over. */
sp_PolyArray *sp_poly_array_repeat(sp_RbVal a, sp_int n);
/* A boxed array whose elements are all objects of one class (or nil), moved
   into an sp_PtrArray of their pointers: a one-class hash's `values` (#4846). */
sp_PtrArray *sp_PolyArray_to_obj_ptr(sp_PolyArray *a);
/* Array#concat: append b's elements onto a IN PLACE, returning a (unlike the
   fresh-array sp_PolyArray_concat above). Snapshot b's length first so `a` and
   `b` aliasing the same array still terminates. */
sp_PolyArray *sp_PolyArray_append_all(sp_PolyArray *a, sp_PolyArray *b);
/* Array#rindex(obj): index of the LAST element == obj, or -1 (arm maps to nil). */
sp_int sp_PolyArray_rindex(sp_PolyArray *a, sp_RbVal v);
/* Array#index / #rindex with a VALUE argument, over any array storage kind:
   the first (or last) position comparing equal, or nil for none. Used
   by the poly-receiver arm, where the element kind is only known at run time. */
/* include? over a user Enumerable read out of a container: its elements,
   compared the way the array arms compare (#3761). Answers -1 when the
   receiver is not one, so a caller can fall through. */
int sp_poly_user_include(sp_RbVal recv, sp_RbVal x);
sp_oint sp_poly_arr_index_val(sp_RbVal a, sp_RbVal v, int rev);
/* Integer and Float Array#delete of a needle compared by Ruby's ==
   (rb_equal, element first), which a program object's own == answers */
sp_oint sp_IntArray_delete_eq(sp_IntArray *a, sp_RbVal v);
sp_ofloat sp_FloatArray_delete_eq(sp_FloatArray *a, sp_RbVal v);
sp_ofloat sp_FloatArray_delete_any(sp_FloatArray *a, sp_RbVal v);
/* Membership for the set operations (-, |, &, intersect?): Ruby matches their
   elements by hash/eql?, not ==, so 2 and 2.0 are different elements. */
sp_bool sp_poly_eql(sp_RbVal a, sp_RbVal b);
sp_bool sp_PolyArray_include_eql(sp_PolyArray *a, sp_RbVal v);
/* The set behind uniq and the set operations of a boxed Array (uniq,
   uniq!, |, &, -, union, intersection, difference, intersect?); the entry
   points above and below hand over to the functions here. They compared
   each element with every element kept so far, O(n*d) for d distinct
   values, through sp_poly_eql, which merges values CRuby keeps apart.

   These follow CRuby's array.c. Arrays as small as its SMALL_ARRAY_LEN take
   its scans, which ask eql? alone and never #hash: `-` when either side has
   at most 16 elements, `&` and intersect? when both do, `|` when the two
   have 16 together, and uniq of at most one element. Larger ones build a
   set, as CRuby builds a Hash: each element is hashed once, and eql? runs
   only between values whose hashes are equal. Both ask CRuby's eql?
   (sp_poly_eql_strict) the way CRuby does, the new or probing value the
   receiver, so `Rational(1, 1)` and `1` stay apart on either path.

   The hash is the one a boxed Hash key takes (sp_rbval_hash_key, which
   calls a class's own #hash), so a Hash and these agree on which values
   can match. `vals` keeps the values in insertion order. The table is
   open-addressed, `slots` (index into vals + 1, hash) pairs at most half
   full, where 0 marks an empty slot and a negated index one that `&` has
   matched. It starts in `inl`, on the caller's stack, so a set of up to
   eight values allocates no table; past that it moves to `tbl`. vals and
   tbl are collected objects the caller roots, so a #hash or #eql? that
   allocates finds them rooted, and one that raises leaves nothing to
   free. */
#define SP_EQLSET_INL_SLOTS 16
#define SP_ARRAY_SMALL_LEN 16   /* CRuby's SMALL_ARRAY_LEN */
typedef struct { sp_PolyArray *vals; sp_IntArray *tbl; sp_int slots; sp_int inl[2 * SP_EQLSET_INL_SLOTS]; } sp_EqlSet;
sp_int sp_rbval_hash_key(sp_RbVal v);   /* with the Hash key machinery below */
sp_bool sp_orange_eq(const sp_ObjRange *a, const sp_ObjRange *b);   /* defined with the Range helpers below */
sp_int sp_orange_hash(const sp_ObjRange *r);
sp_RbVal sp_orange_min(const sp_ObjRange *r);
sp_RbVal sp_orange_max(const sp_ObjRange *r);
static sp_int sp_hash_slot(sp_int hk);
/* with sp_poly_eql below; two Integers, the commonest pair a Struct key's
   members and a uniq's values hold, answer here, as sp_poly_eq's do */
sp_bool sp_poly_eql_strict_slow(sp_RbVal a, sp_RbVal b);
static SP_INLINE sp_bool sp_poly_eql_strict(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return a.v.i == b.v.i;
  return sp_poly_eql_strict_slow(a, b);
}
void sp_eqlset_init(sp_EqlSet *s);
static SP_O0_INLINE sp_int *sp_eqlset_data(sp_EqlSet *s) { return s->tbl ? s->tbl->data : s->inl; }   /* tbl never shifts: start 0 */
/* The slot of the kept value v.eql?, v's hash being h; or the empty slot v
   would take. */
sp_int sp_eqlset_slot(sp_EqlSet *s, sp_RbVal v, sp_int h);
/* Doubles the table, laying the kept values out again by the hashes it
   holds: no #hash runs again. */
void sp_eqlset_grow(sp_EqlSet *s);
/* Keeps v, whose hash is h, in the empty slot `at` sp_eqlset_slot gave. */
void sp_eqlset_put(sp_EqlSet *s, sp_int at, sp_RbVal v, sp_int h);
/* Keeps v unless a value it is eql? to is kept already. */
void sp_eqlset_add(sp_EqlSet *s, sp_RbVal v);
/* Keeps v unless a value it is eql? to is kept already; returns TRUE if added. */
sp_bool sp_eqlset_insert(sp_EqlSet *s, sp_RbVal v);
sp_bool sp_eqlset_has(sp_EqlSet *s, sp_RbVal v);
void sp_eqlset_of(sp_EqlSet *s, sp_RbVal ary);
/* CRuby's rb_ary_includes_by_eql: v.eql? each element in turn. */
sp_bool sp_poly_arr_includes_eql(sp_RbVal ary, sp_RbVal v);
/* The values of a, each one eql? to an earlier one dropped. */
sp_PolyArray *sp_PolyArray_uniq(sp_PolyArray *a);
/* uniq!: the kept values are copied back. The receiver is checked for
   frozen before and again after: a #hash or #eql? may have frozen it, and
   CRuby raises then too. */
void sp_PolyArray_uniq_eql_bang(sp_PolyArray *a);
sp_PolyArray *sp_PolyArray_union_eql(sp_PolyArray *a, sp_PolyArray *b);
sp_PolyArray *sp_PolyArray_intersect_eql(sp_PolyArray *a, sp_PolyArray *b);
sp_PolyArray *sp_PolyArray_difference_eql(sp_PolyArray *a, sp_PolyArray *b);
/* intersect? over a receiver of any storage kind and an Array argument:
   CRuby's scan when both are small, otherwise a set of the shorter one
   probed by the longer's values, stopping at the first match. */
sp_bool sp_poly_intersect_p_eql(sp_RbVal a, sp_RbVal b);
sp_bool sp_PolyArray_intersect_p_eql(sp_PolyArray *a, sp_PolyArray *b);
sp_PolyArray *sp_PolyArray_intersect(sp_PolyArray *a, sp_PolyArray *b);
/* intersect? predicate: early-exit, no allocation (matches CRuby's non-building Array#intersect?). */
sp_bool sp_PolyArray_intersect_p(sp_PolyArray *a, sp_PolyArray *b);
/* Array#intersect? on two boxed arrays of any storage kind. Coercing both to
   poly arrays built two fresh copies a call, and as sibling arguments the
   second one's allocation collected the first. Only the argument, which the
   walk scans once per receiver element, is coerced (a poly array is taken
   as-is) and rooted; the receiver is read in place. */
sp_bool sp_poly_intersect_p(sp_RbVal a, sp_RbVal b);
sp_PolyArray *sp_PolyArray_union(sp_PolyArray *a, sp_PolyArray *b);
/* a nil operand is CRuby's TypeError, as the typed arrays' difference has it */
sp_PolyArray *sp_PolyArray_difference(sp_PolyArray *a, sp_PolyArray *b);
/* Array#compact for poly_array: keep elements whose tag is not SP_TAG_NIL. */
sp_PolyArray *sp_PolyArray_compact(sp_PolyArray *a);
sp_PolyArray *sp_PolyArray_compact_bang(sp_PolyArray *a);
/* An unlimited flatten (or a join) that meets an array it is already inside
   has no answer to give: the flat run would be infinite, so CRuby raises. The
   walk's own frames go first (sp_poly_recur_drop_kind). Off the hot path by
   construction -- they never return. */
SP_NORETURN SP_COLD SP_NOINLINE void sp_poly_recur_raise(int kind, const char *msg);
/* Array#flatten -- walk into nested array values recursively. Each
   array-tagged element (IntArray / StrArray / SymArray / FloatArray /
   PolyArray) is expanded inline; scalars are appended as-is. Issue
   #739. A typed array's nil element flattens as nil. */
void sp_PolyArray_flatten_into(sp_PolyArray *dst, sp_RbVal v);
sp_PolyArray *sp_PolyArray_flatten_bang(sp_PolyArray *a);  /* below */
sp_PolyArray *sp_PolyArray_flatten(sp_PolyArray *a);
/* depth-limited flatten: depth counts how many nesting levels unwrap
   (CRuby's flatten(1)); a negative depth flattens fully. */
void sp_PolyArray_flatten_into_d(sp_PolyArray *out, sp_RbVal v, sp_int depth);
/* Array#flatten's level, a C int as CRuby's NUM2INT takes it: one past it
   is a RangeError, where the level read as a deep (or no) flatten */
sp_int sp_flatten_level(sp_int n);
sp_PolyArray *sp_PolyArray_flatten_depth(sp_PolyArray *a, sp_int d);
/* Array#flatten!: replace the receiver's contents with the flattened run
   (aliases observe the mutation). */
sp_PolyArray *sp_PolyArray_flatten_bang(sp_PolyArray *a);

/* Box-into-poly converters used by the printf-with-array codegen
   (`"%fmt" % typed_array`). The format helper expects sp_RbVal
   slots so it can dispatch per-element. */

/* String#% with a poly_array argument. Walks the format and for
   each spec ("%s", "%d", "%f", "%x", "%o", etc.) pulls the next
   array element. Width / flag chars between `%` and the conv
   letter (`-+0 #`, digits, `.`) are copied verbatim so printf
   does the substitution work. */
/* Ruby-style %b / %B binary conversion (C printf has no binary conversion).
   Handles the -, +, space, #, 0 flags, width, and precision. A negative value
   uses Ruby's two's-complement ".." notation: the leading run of 1 bits is
   collapsed to a single 1 (e.g. -5 -> "..1011"), and precision/`#`/width apply
   around that body. Writes into out (osz bytes) and returns the length. */
/* "%b"/"%B" binary formatting (definition in lib/sp_cold.c). */
int sp_fmt_binary(const char *spec, size_t sl, char conv, long long val,
                  char *out, size_t osz);
/* the same for a Bignum's digits in the base, a leading '-' for a negative one */
int sp_fmt_binary_big(const char *spec, size_t sl, char conv, const char *mag,
                      char *out, size_t osz);

sp_RbVal sp_fmt_named_ref(sp_PolyArray *a, const char *nm, char nclose, char *own);  /* defined after the hash structs */
/* Splat arguments into the print builtins: puts(*a) / print(*a) / p(*a)
   expand each element of the (any-kind) array as its own argument. puts
   recurses into array elements, as CRuby does. */
/* puts over an argument list: arrays flatten, an empty one writes nothing */
/* One `puts` line as ONE stdio call, or one locked sequence of two. The
   emitters used to write the text and the newline as two calls (fputs, then
   putchar), and between the two another worker's puts could land: threads
   logging concurrently produced lines glued together ("1/10/0", then an
   empty line). A short line and its newline are one fwrite; the stream lock
   makes the pair of a long line atomic. The argument is already evaluated
   by the time it is called, so nothing that could park a green thread runs
   under the lock. While STDOUT's descriptor is O_NONBLOCK, stdio is left
   out (sp_io_stdout_put_raw): its fwrite loses bytes on EAGAIN. */
/* (SP_NO_NONBLOCK_STDOUT, defined by itself for a toolchain with no OS: sp_io.h) */
static inline void sp_stdout_put(const char *s, size_t n, int nl) {
  char line[256];
  size_t put;
  int e;
  if (SP_UNLIKELY(sp_io_stdout_closed)) sp_io_raise_closed();   /* `$stdout.close`: as a write through the handle */
#ifndef SP_NO_NONBLOCK_STDOUT
  /* (SP_NO_NONBLOCK_STDOUT: a target whose stdout stays its console -- never
     O_NONBLOCK, never reopened onto a pipe of the program's own, never
     answering EAGAIN -- keeps the socket write path out; sp_io.c refuses
     the states that would need it) */
  if (SP_UNLIKELY(sp_io_stdout_raw)) { sp_io_stdout_put_raw(s, n, nl); return; }
#endif
  if (!nl) {
    if (!n || (put = fwrite(s, 1, n, stdout)) == n) return;
    e = errno;
  }
  else if (n < sizeof line) {
    if (n) memcpy(line, s, n);
    line[n] = '\n';
    if ((put = fwrite(line, 1, n + 1, stdout)) == n + 1) return;
    e = errno;
  }
  else {
    flockfile(stdout);
    put = fwrite(s, 1, n, stdout);
    /* (EOF from putc: glibc did not take the newline. BSD stdio may have
       taken it when the descriptor became O_NONBLOCK outside the runtime,
       and sp_io_stdout_rest then writes a second one.) */
    if (put == n && putc_unlocked('\n', stdout) != EOF) put++;
    e = errno;
    funlockfile(stdout);
    if (put == n + 1) return;
  }
#ifndef SP_NO_NONBLOCK_STDOUT
  sp_io_stdout_rest(s, n, nl, put, e);
#else
  (void)put; (void)e;   /* only EAGAIN has a rest to write, and such a stdout never gives it */
#endif
}
static SP_O0_INLINE void sp_puts_line(const char *s) {
  sp_stdout_put(s, s ? strlen(s) : 0, 1);
}
/* Kernel#p's line for an inspect result: its byte count, an embedded NUL
   too, then one newline. */
static SP_O0_INLINE SP_UNUSED void sp_p_line(const char *s) {
  sp_stdout_put(s, s ? sp_str_byte_len(s) : 0, 1);
}
/* Kernel#puts on a to_s result of n bytes: a trailing newline is not
   doubled. */
static SP_O0_INLINE void sp_puts_bytes_line(const char *s, size_t n) {
  if (!s) n = 0;
  sp_stdout_put(s, n, !n || s[n - 1] != '\n');
}
/* Kernel#puts on a C string (a to_s result): a trailing newline is not
   doubled. */
static SP_O0_INLINE void sp_puts_cstr_line(const char *s) {
  size_t n = s ? strlen(s) : 0;
  sp_stdout_put(s, n, !n || s[n - 1] != '\n');
}
/* The same for a String value, sized by its header length so an embedded NUL
   is written. Reads s[-1], so it takes codegen-emitted Strings only. */
static SP_O0_INLINE void sp_puts_str_line(const char *s) {
  size_t n = s ? sp_str_byte_len(s) : 0;
  sp_stdout_put(s, n, !n || s[n - 1] != '\n');
}
/* Kernel#print on a String value: every byte, an embedded NUL too. */
static SP_O0_INLINE void sp_print_str_bin(const char *s) {
  if (s) sp_stdout_put(s, sp_str_byte_len(s), 0);
}
/* The end of a Kernel#print: `$\`, when the program assigned one. */
static SP_O0_INLINE void sp_print_ors(void) {
  if (sp_ors) sp_stdout_put(sp_ors, sp_str_byte_len(sp_ors), 0);
}
static SP_O0_INLINE void sp_File_print_ors(sp_File *f) {
  if (sp_ors) sp_File_write_bin(f, sp_ors);
}
static SP_O0_INLINE void sp_poly_print(sp_RbVal v) {
  if (sp_rbval_is_string(v)) { sp_print_str_bin(sp_rbval_string_bytes(v)); return; }
  const char *s = sp_poly_to_s(v);
  if (s) sp_stdout_put(s, strlen(s), 0);
}
void sp_puts_elems(sp_RbVal a);
/* `puts *arr`: an empty array is a bare `puts` */
static SP_O0_INLINE void sp_splat_puts(sp_RbVal a) {
  if (sp_poly_arr_len(a) == 0) { sp_io_stdout_check_frozen(); putchar(10); return; }
  sp_puts_elems(a);
}
/* io.print(*parts): each element written in turn, as print's own operands are */
static SP_O0_INLINE SP_UNUSED void sp_File_splat_print(sp_File *f, sp_RbVal a) {
  SP_GC_ROOT_RBVAL(a);
  sp_int n = sp_poly_arr_len(a);
  for (sp_int i = 0; i < n; i++) sp_File_write_poly(f, sp_poly_arr_get(a, i));
}
void sp_File_puts_val(sp_File *f, sp_RbVal v);
/* io.puts(*lines): each element a line of its own, as puts's own operands
   are; answers the count so an all-empty splat can be the bare `io.puts` */
static SP_O0_INLINE SP_UNUSED sp_int sp_File_splat_puts(sp_File *f, sp_RbVal a) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_RBVAL(a);
  sp_int n = sp_poly_arr_len(a);
  for (sp_int i = 0; i < n; i++) sp_File_puts_val(f, sp_poly_arr_get(a, i));
  return n;
}
/* a frozen STDOUT raises for an element that writes bytes, as CRuby's does */
void sp_splat_print(sp_RbVal a);
static SP_O0_INLINE void sp_splat_p(sp_RbVal a) {
  sp_int n = sp_poly_arr_len(a);
  for (sp_int i = 0; i < n; i++) {
    const char *s = sp_poly_inspect(sp_poly_arr_get(a, i));
    sp_io_stdout_check_frozen();
    sp_p_line(s ? s : SPL("nil"));
  }
}
/* format(*args): the first element is the format string, the rest its args
   (lib/sp_poly_cold.c: a few hundred lines a generated unit compiled for any
   format call with boxed arguments) */
const char *sp_str_format_polyarr(const char *fmt, sp_PolyArray *a);
/* the same where the format is a literal with no float conversion
   (lib/sp_format_nf.c): no float parser or printer in the link */
const char *sp_str_format_polyarr_nf(const char *fmt, sp_PolyArray *a);
/* `fmt % args` where the format arrived boxed (a Fiber#resume value, a
   container read): the same format the typed String path runs. A non-Array
   operand is the one-element list, per String#%. Without this the String fell
   into the numeric arm of sp_poly_mod, where sp_poly_to_i read it as 0 and the
   divisor 0 raised ZeroDivisionError. */
sp_RbVal sp_poly_str_mod(sp_RbVal a, sp_RbVal b);
const char *sp_str_format_splat(sp_RbVal a);
const char *sp_poly_inspect(sp_RbVal v);            /* %p; defined after the container types */


/* Box any array-kind element into a PolyArray so assoc/rassoc can return it
   through their PolyArray* type regardless of the matched pair's own kind
   (a like-typed pair such as [1, 2] is an IntArray, not a PolyArray). */
sp_PolyArray *sp_pair_to_poly(sp_RbVal el);

/* Array#assoc -- return the first sub-array whose first element equals `key`.
   Returns NULL when no match so the caller's `.inspect` round-trips to "nil".
   Each pair may be any array kind, so compare element 0 via sp_poly_arr_get;
   a pair with no element 0 (a non-array or empty array) is skipped. */
sp_PolyArray *sp_PolyArray_assoc(sp_PolyArray *a, sp_RbVal key);

/* Array#rassoc -- same as assoc but matches against the second
   element of each sub-array (a pair with fewer than 2 elements is skipped). */
sp_PolyArray *sp_PolyArray_rassoc(sp_PolyArray *a, sp_RbVal val);
/* Depth-bounded variant. depth==0 returns a shallow copy; each
   recursive step decrements depth, and a negative depth means
   "unlimited" (same as flatten without arg). Used by
   `Array#flatten(n)`. */
void sp_PolyArray_flatten_into_n(sp_PolyArray *dst, sp_RbVal v, sp_int depth);
sp_PolyArray *sp_PolyArray_flatten_n(sp_PolyArray *a, sp_int depth);
/* Transpose a poly-array of typed arrays (each row becomes a column).
   Handles rows that are IntArray, FloatArray, or StrArray.
   Result: a PolyArray of boxed typed column arrays. */
/* sp_poly_array_transpose: moved to lib/sp_cold.c */
sp_PolyArray *sp_poly_array_transpose(sp_PolyArray *rows);
/* Keep old name as alias for backward compat with existing generated code. */
#define sp_int_array_transpose sp_poly_array_transpose
/* Sum the integer-tagged elements of a poly_array. Used by
   `Array#sum` on a poly_array whose runtime tags are uniform int
   (e.g. the result of `arr.map { _1[:int_key] }`). Non-int tags
   contribute zero. */
sp_int sp_PolyArray_sum_int(sp_PolyArray *a);
/* Array#sum with the default (Integer 0) initial value, folding via sp_poly_add
   so the result promotes to the element class (Float for any Float element,
   Rational/Bignum likewise) rather than dropping non-Integer elements. */
/* Array#sum with no seed is sum(0): CRuby's exact phase, then from the first
   Float the compensated one. Folding through sp_poly_add alone dropped the
   compensation, so `[3, 0.1, 0.2].sum` was 3.3000000000000003 where CRuby,
   and this array's own `.sum(0)` through sp_poly_sum_seed, answer 3.3. */
static sp_RbVal sp_poly_sum_seed(sp_RbVal v, sp_RbVal seed);
/* The typed sum observes the translation unit's overflow policy, just like
   an Integer block sum. The cold library's unchecked += cannot do that. */
sp_int sp_IntArray_sum_checked(sp_IntArray *a, sp_int seed);
#ifndef SP_INT_OVERFLOW_MODE_WRAP
#define sp_IntArray_sum sp_IntArray_sum_checked
#endif
static SP_O0_INLINE sp_RbVal sp_IntArray_sum_promote(sp_IntArray *a, sp_int seed) {
  sp_int sum;
  sp_int i = sp_IntArray_sum_prefix(a, seed, &sum);
  if (i == a->len) return sp_box_int_nn(sum);
  /* An overflowing prefix still needs the Array after boxing can allocate. */
  SP_GC_ROOT(a);
  sp_RbVal acc = sp_box_int_nn(sum);
  SP_GC_ROOT_RBVAL(acc);
  for (; i < a->len; i++) acc = sp_poly_add(acc, sp_box_int(a->data[a->start + i]));
  return acc;
}
static SP_O0_INLINE sp_RbVal sp_PolyArray_sum_poly(sp_PolyArray *a) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("sum");
  return sp_poly_sum_seed(sp_box_poly_array(a), sp_box_int(0));
}
/* Array#sum with a String initial value: concatenate the string elements onto
   the initial (["a","b"].sum("") == "ab"). */
const char *sp_PolyArray_sum_str(sp_PolyArray *a, const char *init);
/* Bignum#downto(hi)/#upto(hi) materialized: a poly array of Bignums from `lo`
   to `hi` inclusive (descending for downto, ascending for upto) (#2305). */
sp_PolyArray *sp_bigint_range_array(sp_Bigint *lo, sp_Bigint *hi, int up);
/* Array#sum with an Array initial value over an array of arrays: one-level
   concatenation into a fresh poly array ([[1],[2]].sum([]) == [1, 2]). */
sp_PolyArray *sp_PolyArray_sum_concat(sp_PolyArray *a, sp_RbVal init);
/* A widened copy is still the same Ruby object, so it carries the frozen bit:
   without it `a = [1, 2].freeze` followed by any call that widens a -- push of
   a String, replace by another kind -- quietly mutated a frozen array. The
   flag is set AFTER the pushes, which would otherwise raise on it. */
sp_PolyArray *sp_PolyArray_from_int_array(sp_IntArray *a);
sp_PolyArray *sp_PolyArray_from_str_array(sp_StrArray *a);
/* String#scan with a pattern that arrives boxed (read out of a table, a
   block parameter over mixed values): a Regexp's payload is the compiled
   pattern; a String is scanned for its bytes, setting $~ as a String pattern
   does; an object of the program is its #to_str (sp_poly_pattern_chk);
   anything else is CRuby's TypeError. The _poly form answers the rows
   a pattern with captures gives (arrays), a String pattern's as Strings. */
SP_NORETURN void sp_scan_bad_pattern(sp_RbVal pat);
/* A boxed split/partition pattern that is neither a Regexp nor a String:
   CRuby names the Regexp it wanted. nil is split's whitespace mode, and a
   user object goes on to its #to_str. */
sp_RbVal sp_poly_pattern_chk(sp_RbVal v, int nil_ok);
/* A boxed sub / gsub / scan pattern: an object of the program is the
   String its #to_str answers (CRuby's get_pat_quoted), or the TypeError
   naming the Regexp it wanted; any other value is left for the caller to
   take as a Regexp or a String or to refuse. */
static SP_INLINE SP_UNUSED sp_RbVal sp_poly_pattern_conv(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) return sp_poly_pattern_chk(v, 0);
  return v;
}
/* match? / match on a boxed operand, ahead of the poly match helpers,
   which answered no match whatever the operands were. The call's n
   arguments are at args, the pattern first: a receiver other than a
   String, a Symbol or a Regexp has no such method (CRuby's NoMethodError,
   the arguments as its args); a String's or a Symbol's pattern is a String
   or a Regexp (TypeError otherwise); a Regexp's subject is a String, a
   Symbol or nil (TypeError otherwise). An object with a #to_str is
   converted first, as CRuby converts it, and args[0] takes the String the
   helpers then match. */
void sp_poly_match_check(sp_RbVal a, const char *m, sp_int n, sp_RbVal *args);
/* Boxed 1-arg #match: MatchData#match returns a capture String (or nil),
   while Regexp/String/Symbol#match returns a MatchData (or nil). */
sp_RbVal sp_poly_match_call(sp_RbVal recv, sp_RbVal arg);
/* Coercing the position can run Ruby code that changes the subject. */
sp_bool sp_poly_match_p_at_arg(sp_RbVal subject, mrb_regexp_pattern *pattern, sp_RbVal position);
/* start_with? of a candidate known only at run time: a Regexp matches at
   the start of s, anything else is a String prefix or CRuby's TypeError */
sp_bool sp_str_start_with_boxed(const char *s, sp_RbVal pat);
sp_bool sp_poly_str_affix(sp_RbVal recv, sp_bool prefix, sp_int n, const sp_RbVal *args);
sp_StrArray *sp_scan_boxed(const char *s, sp_RbVal pat);
sp_PolyArray *sp_scan_boxed_poly(const char *s, sp_RbVal pat);
sp_PolyArray *sp_PolyArray_from_float_array(sp_FloatArray *a);
/* Reverse coercions: materialize a concrete typed array from a poly array by
   unboxing each element to the declared element type. Used to honor a typed-array
   return annotation (e.g. RBS `-> Array[String]`) when the body produced a poly
   array -- the element boxes carry the runtime values, so this is a per-element
   unbox, not a reinterpret. */
sp_StrArray *sp_StrArray_from_poly_array(sp_PolyArray *a);
/* sp_unbox_oint, not the plain conversion: a typed array carries its nil
   beside the element, and sp_poly_to_i answers 0 for nil (sp_poly_to_f, 0.0).
   A method returning [a] where a is a nullable local reaches here under
   --int-overflow=promote -- the elements are boxed, the declared return is
   the typed array -- and printed [0] for CRuby's [nil] (#4686). */
sp_IntArray *sp_IntArray_from_poly_array(sp_PolyArray *a);
sp_FloatArray *sp_FloatArray_from_poly_array(sp_PolyArray *a);
void sp_PolyArray_reverse_bang(sp_PolyArray *a);
void sp_PolyArray_shuffle_bang(sp_PolyArray *a);
/* poly.reverse: `reverse` is both Array#reverse and String#reverse, so a poly
   receiver dispatches on the runtime kind -- an array yields a reversed poly
   array, anything else reverses its string form (#2905). */
sp_RbVal sp_poly_reverse(sp_RbVal v);
void sp_PolyArray_rotate_bang(sp_PolyArray*a,sp_int n);
sp_PolyArray *sp_PolyArray_shuffle(sp_PolyArray *a);
/* When sort hits an incomparable pair the result is discarded and we raise
   ArgumentError, matching CRuby. The comparator cannot raise (it would longjmp
   out of the sort), so it records the offending pair and sort_bang raises after. */
/* The comparison ORDERING uses: sp_poly_cmp with the int-array fallback, plus
   the nil pair. nil defines #<=> and not #<=, so CRuby answers `nil <=> nil`
   with 0 -- [nil, nil].min is nil and .sort is the identity -- while
   `nil <= nil` stays a NoMethodError on the operator path (#4006). */
sp_int sp_poly_order_cmp(sp_RbVal a, sp_RbVal b, sp_bool *ok);
/* One sort's state: whether it met a pair it cannot order, and which. Held
   by the call, not in a static: threads sorting at once read each other's
   pair, and stopped or raised in each other's sort (#11846). */
typedef struct { int incomparable; sp_RbVal a, b; } sp_sort_ctx;
int _sp_poly_cmp_rec(const void *pa, const void *pb, sp_sort_ctx *x);
/* Bottom-up merge sort over boxed elements. libc qsort visits pairs in an
   implementation-defined order, so which pair gets recorded as incomparable
   (and hence the ArgumentError message operands) would vary by platform; a
   fixed merge schedule keeps it identical everywhere, with the left/earlier
   element as the `<=>` receiver like CRuby. Both `a` and the scratch copy
   are rooted PolyArrays, so every element stays GC-reachable while the
   comparator (which can allocate) runs; stale slots in the buffer being
   overwritten are still valid boxed values, so scanning them is safe. */
void _sp_poly_msort(sp_PolyArray *a, int (*cmp)(const void *, const void *, sp_sort_ctx *), sp_sort_ctx *x);
/* max/min over boxed elements: numerics/strings via sp_poly_cmp, int arrays
   lexicographically. Returns nil for an empty array. A failed comparison is
   worded the way Array#min/#max word it, `acc <=> new`: "comparison of
   <accumulator's class> with <new element> failed" (CRuby's literal-array
   VM shortcut says it the other way round, but `a = [1, "a"]; a.min` and
   minmax do not). */
sp_RbVal sp_PolyArray_max(sp_PolyArray *a);
sp_RbVal sp_PolyArray_min(sp_PolyArray *a);
/* One side of Array#minmax: CRuby asks the extreme so far, `best <=> v`, where
   Array#min and #max ask the new element (`v <=> best`). A user `<=>` that is
   not antisymmetric sees the difference. */
sp_RbVal sp_PolyArray_minmax_side(sp_PolyArray *a, int want_max);
void sp_PolyArray_sort_bang(sp_PolyArray *a);
sp_PolyArray *sp_PolyArray_sort(sp_PolyArray *a);
/* A literal array's min and max (`[a, b].max`): CRuby's VM answers them
   without building the array, comparing each new element with the extreme
   so far, `new <=> extreme` -- the other way round from Array#max above, so
   `[1, nil].max` says "comparison of NilClass with 1 failed" where
   `a = [1, nil]; a.max` says "comparison of Integer with nil failed". */
sp_RbVal sp_PolyArray_minmax_lit(sp_PolyArray *a, int want_max);
/* ... and the nil check of a literal Integer or Float array's, in that
   order: a new nil against a number names the number, a new number against
   a nil extreme names its class, and nil against nil compares equal. */
sp_IntArray *sp_IntArray_nil_lit_ck(sp_IntArray *a, int want_max);
sp_FloatArray *sp_FloatArray_nil_lit_ck(sp_FloatArray *a, int want_max);
/* ... for a literal analyze did not mark: the check where may_nil is set */
#define sp_IntArray_nil_lit_if_flagged(a, want_max) ({ sp_IntArray *_lf_a = (a); (_lf_a && SP_MAY_NIL(_lf_a)) ? sp_IntArray_nil_lit_ck(_lf_a, (want_max)) : _lf_a; })
#define sp_FloatArray_nil_lit_if_flagged(a, want_max) ({ sp_FloatArray *_lf_a = (a); (_lf_a && SP_MAY_NIL(_lf_a)) ? sp_FloatArray_nil_lit_ck(_lf_a, (want_max)) : _lf_a; })
/* min(n) and max(n) as CRuby's nmin_run (enum.c) computes them. Elements
   are buffered 4n at a time, and a full buffer is cut to its n extreme ones
   by a quickselect partition (nmin_filter) that compares each element with
   a pivot moved to the end; after the first cut an element is compared with
   the last pivot before it is buffered at all. What is kept is sorted, and
   reversed for max. Sorting the whole array compared other pairs: an
   incomparable pair was named the other way round (`[1, nil].max(1)`), and
   equal elements came out in another order (`[1, 1.0].max(1)` is [1]). */
sp_int sp_nmin_cmp(sp_RbVal a, sp_RbVal b, int rev);
sp_RbVal sp_nmin_filter(sp_PolyArray *buf, sp_int n, int rev);
sp_PolyArray *sp_PolyArray_nmin(sp_PolyArray *a, sp_int n, int rev);
/* Object-array (sp_PtrArray of one user class, TY_OBJ_ARRAY) comparison
   family: box the elements with the statically-known cls_id (tag assembly,
   no allocation) and reuse the PolyArray comparator machinery -- the user
   `<=>` via the cmp hook, incomparable pairs raising the Comparable
   ArgumentError. Only the fresh result containers allocate; everything live
   across an allocation is rooted. */
sp_PolyArray *sp_ptr_array_box(sp_PtrArray *a, int cls_id, int dyn);
sp_PtrArray *sp_PtrArray_sort_obj(sp_PtrArray *a, int cls_id, int dyn);
void sp_PtrArray_sort_obj_bang(sp_PtrArray *a, int cls_id, int dyn);
/* min/max over an object array; empty -> NULL (the object-typed nil). */
void *sp_PtrArray_minmax_obj(sp_PtrArray *a, int cls_id, int dyn, int want_max);
/* delete, include?, index and count over an object array: each element,
   boxed as its class (dyn: the id the object carries), is compared with v
   by ==, as the boxed array compares. A user == can allocate and can change
   the array, so a and v are rooted and the length is read at each step.
   delete answers the last element equal to v, or NULL; index -1 for none. */
void *sp_PtrArray_delete_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn);
sp_int sp_PtrArray_index_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn, const char *name);
sp_int sp_PtrArray_count_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn);
/* Compare two boxed arrays element-wise (Array#<=> semantics): first differing
   comparable element decides, else the shorter array sorts first. Used to order
   Hash#sort's [key, value] pairs. */
int _sp_poly_pair_cmp(const void *pa, const void *pb, sp_sort_ctx *x);
sp_PolyArray *sp_PolyArray_sort_pairs(sp_PolyArray *a);
/* Schwartzian helper for Hash#sort_by: `a` is an array of [sort_key, value]
   tuples; sort it by the comparable sort_key and return the values in order. */
sp_PolyArray *sp_PolyArray_sort_by_first(sp_PolyArray *a);
/* sort_by's second half, once the block has answered every element: the
   elements in the order of their keys, through the checked index sort. CRuby
   asks the block for every element first and orders the keys after, so a
   pair of keys that do not compare raises only then; and the merge sort
   keeps this O(n log n) where an insertion at each answer was O(n^2). Equal
   keys keep input order. */
sp_PolyArray *sp_PolyArray_by_keys_ck(sp_PolyArray *elems, sp_PolyArray *keys);
/* Hash#sort_by's [sort_key, value] tuples over keys that need not compare:
   the keys' order through the checked index sort, which raises for a pair
   whose `<=>` is nil, and the values in that order. */
sp_PolyArray *sp_PolyArray_sort_by_first_ck(sp_PolyArray *a);
/* value-form bangs: CRuby returns self when the call CHANGED the receiver
   and nil when it was a no-op. The plain *_bang statements stay void. */
void sp_PolyArray_uniq_bang(sp_PolyArray *a);
sp_RbVal sp_PolyArray_uniq_bangq(sp_PolyArray *a);
sp_RbVal sp_PolyArray_compact_bangq(sp_PolyArray *a);
sp_RbVal sp_PolyArray_flatten_bangq(sp_PolyArray *a);
sp_RbVal sp_PolyArray_flatten_bangq_depth(sp_PolyArray *a, sp_int d);
sp_RbVal sp_IntArray_uniq_bangq(sp_IntArray *a);
sp_RbVal sp_FloatArray_uniq_bangq(sp_FloatArray *a);
/* uniq dedups with eql? (class-strict: 1 and 1.0 both survive), as CRuby. */
sp_bool sp_poly_eql(sp_RbVal a, sp_RbVal b);
/* Each element is compared, in order, with the ones kept before it -- the
   same eql? calls in the same order as before -- and a kept one moves down
   to the end of the kept prefix. Shifting the whole tail down over every
   duplicate made a run of duplicates cost a pass of the array each. */
void sp_PolyArray_uniq_bang(sp_PolyArray*a);
sp_RbVal sp_PolyArray_sample(sp_PolyArray *a);

/* An array of one user class narrowed to a pointer array (#4444): each
   element boxes with the class the compiler knew (cls), or with the id it
   carries when cls is negative (a class with subclasses), and renders through
   the same inspect a boxed element would. */
const char*sp_ObjPtrArray_inspect(sp_PtrArray*a,int cls);
const char*sp_PolyArrayPtrArray_inspect(sp_PtrArray*a);

/* Poly-key/value hash inspect helpers are defined after sp_poly_inspect
   (they call back into it for their elements), so forward-declare them
   here for the SP_TAG_OBJ hash arms below. The struct typedefs also live
   further down, so forward-declare those tags too. */
typedef struct sp_StrPolyHash sp_StrPolyHash;
typedef struct sp_SymPolyHash sp_SymPolyHash;
typedef struct sp_PolyPolyHash sp_PolyPolyHash;
const char *sp_StrPolyHash_inspect(sp_StrPolyHash *h);
const char *sp_SymPolyHash_inspect(sp_SymPolyHash *h);
const char *sp_PolyPolyHash_inspect(sp_PolyPolyHash *h);

/* Object#inspect for a tagged sp_RbVal. Dispatches on the runtime tag;
   each branch reuses the matching primitive inspect helper. Falls back
   to "#<Object>" for SP_TAG_OBJ because the runtime has no class-name
   table yet (follow-up PR). Returns a GC-managed C string. */
struct sp_OpenStruct_s;
const char *sp_OpenStruct_inspect(struct sp_OpenStruct_s *o);
static const char *sp_enum_inspect_boxed(sp_RbVal v);  /* defined below, after sp_enum.h */
const char *sp_poly_inspect(sp_RbVal v);
/* FrozenError for a frozen user instance: "can't modify frozen <Name>: <inspect>".
   `what` carries the class-bearing prefix ("can't modify frozen C").
   A subclass prefix can be allocated. Keep it and the receiver live
   while inspect renders the receiver and the exception message is built. */
SP_COLD void sp_raise_frozen_obj(sp_RbVal v, const char *what);
/* Raise Hash#fetch's KeyError with MRI's "key not found: <key.inspect>" text.
   Boxing the key lets one helper serve every key type (symbol, string, int,
   ...) via sp_poly_inspect. */
int sp_exc_protect(void (*fn)(void *), void *ctx);   /* lib/sp_exc.c */
/* A program object's own #inspect that raises does not replace the
   KeyError: the key is named by its default #<Name:0x...>, as CRuby's.
   site is the raise point's frame (sp_raise_site_t), stored once the key
   is inspected: an inspect that raises and rescues takes none of it. */
SP_NORETURN void sp_raise_key_not_found_at(const sp_raise_site_t *site, sp_RbVal key);
SP_NORETURN void sp_raise_key_not_found(sp_RbVal key);
/* ...with the key's whole inspect (ENV.fetch, Thread#fetch): Hash#fetch's
   cuts it short */
SP_NORETURN void sp_raise_key_not_found_whole(sp_RbVal key);
/* Array#join for a mixed-element (poly) array: to_s each element via
   sp_poly_to_s and concatenate with sep. Mirrors sp_StrArray_join for
   the boxed-element case. */
const char *sp_poly_join(sp_RbVal a, const char *sep);  /* mutual recursion below */
const char *sp_PolyArray_join(sp_PolyArray *a, const char *sep);
/* join on a boxed array (poly value holding any array kind) */
const char *sp_poly_join(sp_RbVal a, const char *sep);
sp_bool sp_PolyArray_eq(sp_PolyArray *a, sp_PolyArray *b);
/* Box a typed (int/str/float) array into a fresh poly array element-wise.
   `kind` is the typed array's SP_BUILTIN_* tag; a nil element (a NULL
   String, a set nil bit) boxes as nil. */
sp_PolyArray *sp_typed_to_poly(void *tp, int kind);
/* The same for a source nothing is known to hold, such as a call's result.
   It roots the source for the call: sp_typed_to_poly allocates the new array
   before it reads the source, and that allocation can collect it. */
sp_PolyArray *sp_typed_to_poly_unheld(void *tp, int kind);
/* Compare a poly array against a typed (int/str/float) array by boxing the
   typed side element-wise. `kind` is the typed array's SP_BUILTIN_* tag. */
sp_bool sp_PolyArray_eq_typed(sp_PolyArray *pa, void *tp, int kind);
sp_bool sp_PolyArray_include(sp_PolyArray *a, sp_RbVal v);
/* include? on a boxed array of any kind, compared with == as the general
   Array's is. It reads the array itself at each step, not a copy, so a
   user == that changes the array (it can also allocate) is seen as in
   CRuby. */
sp_bool sp_poly_arr_include_eq(sp_RbVal recv, sp_RbVal v);

/* Mark the embedded GC reference inside an sp_RbVal (string or obj).
   Used as the scan hook for containers that store polymorphic values. */
/* sp_mark_rbval is an inline helper in sp_gc.h. */

/* StrPolyHash: string keys, sp_RbVal values -- for hashes with mixed value types. */
/* `dproc` holds a Hash.new{} default block, lowered to a dedicated C
   fn `sp_RbVal (*)(sp_StrPolyHash *self, const char *key)` with typed
   params (codegen emits it). Called by _get on a miss. Issue #912. */
typedef struct sp_StrPolyHash sp_StrPolyHash;
typedef sp_RbVal (*sp_strpoly_dproc_t)(sp_StrPolyHash *, const char *, void *);
struct sp_StrPolyHash{const char**keys;sp_RbVal*vals;const char**order;sp_int len;sp_int cap;sp_int mask;sp_RbVal default_v;sp_strpoly_dproc_t dproc;void *dproc_self;sp_HOrd ho;};
/* the bytes a slot of the tables takes (keys, vals, order), counted to the
   header as the tables grow (sp_gc_payload_resize) */
#define SP_STRPOLYHASH_SLOT (2*sizeof(const char*)+sizeof(sp_RbVal))
void sp_StrPolyHash_fin(void*p);
void sp_StrPolyHash_scan(void*p);
/* set up inside a Hash subclass instance, as sp_StrIntHash_init_embedded */
void sp_StrPolyHash_init_cap(sp_StrPolyHash*h,sp_int cap);
void sp_StrPolyHash_init_embedded(sp_StrPolyHash*h);
sp_StrPolyHash*sp_StrPolyHash_new(void);
sp_StrPolyHash*sp_StrPolyHash_new_cap(sp_int n);
/* The default is a value the hash answers, and it is a temporary at the call
   site: `Hash.new([])` boxes a fresh array as the argument. sp_*Hash_new below
   is an allocation, so an unrooted default was collected before the store that
   publishes it and `h["missing"]` answered a recycled slot -- it printed as
   [...] once the freed array's memory came back as the array being inspected. */
sp_StrPolyHash*sp_StrPolyHash_new_with_default(sp_RbVal d);
sp_StrPolyHash*sp_StrPolyHash_new_dproc(sp_strpoly_dproc_t fn,void*self);
void sp_StrPolyHash_grow(sp_StrPolyHash*h);
static inline sp_int sp_StrPolyHash_find_slot(sp_StrPolyHash*h,const char*k){if(!h)return -1;sp_int idx=(sp_int)(sp_str_hash(k)&h->mask);while(h->keys[idx]){if(sp_str_probe_eq(h->keys[idx],k))return idx;idx=(idx+1)&h->mask;}return -1;}
static SP_O0_INLINE sp_RbVal sp_StrPolyHash_get(sp_StrPolyHash*h,const char*k){if(!h)return sp_box_nil();sp_int idx=(sp_int)(sp_str_hash(k)&h->mask);while(h->keys[idx]){if(sp_str_probe_eq(h->keys[idx],k))return h->vals[idx];idx=(idx+1)&h->mask;}if(h->dproc)return h->dproc(h,k,h->dproc_self);return h->default_v;}
void sp_StrPolyHash_set(sp_StrPolyHash *h, const char *k, sp_RbVal v);
/* Hash#slice's one-key copy: one probe of src, and the entry it matched --
   the stored key with its value -- goes into dst. A key that is a mutable
   String may change between a has_key probe and a second get probe, which
   would store the moved key against the matched entry's value (or a
   default); the stored key is the frozen copy the entry was made with. */
static inline void sp_StrPolyHash_slice_into(sp_StrPolyHash*dst,sp_StrPolyHash*src,const char*k){if(SP_UNLIKELY(!src))sp_nil_recv("slice");SP_GC_ROOT_STR(k);SP_GC_ROOT(dst);SP_GC_ROOT(src);if(k&&!sp_str_slice_arg_frozen(k))k=sp_hash_key_from_str(k);sp_int idx=sp_StrPolyHash_find_slot(src,k);if(idx<0)return;sp_RbVal v=src->vals[idx];SP_GC_ROOT_RBVAL(v);sp_StrPolyHash_set(dst,k,v);}
static SP_O0_INLINE sp_bool sp_StrPolyHash_has_key(sp_StrPolyHash*h,const char*k){if (SP_UNLIKELY(!h)) sp_nil_recv("key?");sp_int idx=(sp_int)(sp_str_hash(k)&h->mask);while(h->keys[idx]){if(sp_str_probe_eq(h->keys[idx],k))return TRUE;idx=(idx+1)&h->mask;}return FALSE;}
static SP_O0_INLINE sp_int sp_StrPolyHash_length(sp_StrPolyHash*h){return h->len;}
sp_StrArray*sp_StrPolyHash_keys(sp_StrPolyHash*h);
sp_PolyArray*sp_StrPolyHash_values(sp_StrPolyHash*h);
sp_bool sp_StrPolyHash_has_value(sp_StrPolyHash*h,sp_RbVal v);
void sp_StrPolyHash_delete(sp_StrPolyHash*h,const char*k);
/* Hash#delete returns the removed value. Keep lookup and removal together:
   has_key/get/delete would hash and probe the same lookup key three times.
   The caller retains the frozen-hash guard used by typed deletion paths.
   No default value/proc is consulted on a miss. */
sp_RbVal sp_StrPolyHash_delete_value(sp_StrPolyHash *h, const char *k);
/* h.fetch(k) in one probe: TRUE with the value in *out, FALSE on a miss (no default, no default proc) */
static SP_O0_INLINE sp_bool sp_StrPolyHash_try_get(sp_StrPolyHash*h,const char*k,sp_RbVal*out){if(SP_UNLIKELY(!h))sp_nil_recv("fetch");sp_int idx=(sp_int)(sp_str_hash(k)&h->mask);while(h->keys[idx]){if(sp_str_probe_eq(h->keys[idx],k)){*out=h->vals[idx];return TRUE;}idx=(idx+1)&h->mask;}return FALSE;}
/* Hash#merge for str_poly_hash. Same shape as the
   StrIntHash / SymPolyHash siblings -- copy recv's entries into a
   fresh hash, then overlay other's. */
sp_StrPolyHash*sp_StrPolyHash_merge(sp_StrPolyHash*a,sp_StrPolyHash*b);
void sp_StrPolyHash_update(sp_StrPolyHash*a,sp_StrPolyHash*b);
sp_StrPolyHash*sp_StrPolyHash_dup(sp_StrPolyHash*h);
sp_StrPolyHash*sp_StrPolyHash_replace(sp_StrPolyHash*h,sp_StrPolyHash*o);
void sp_StrPolyHash_clear(sp_StrPolyHash*h);
sp_bool sp_StrPolyHash_eq(sp_StrPolyHash*a,sp_StrPolyHash*b);
/* Issue #851: inspect for str_poly_hash. */
const char*sp_StrPolyHash_inspect(sp_StrPolyHash*h);
/* Convert a narrower StrStrHash to a StrPolyHash. Needed when the
   analyzer widens an LV slot to sp_StrPolyHash* (e.g. later poly-value
   writes) but the initial RHS is a sibling narrower hash variant --
   raw pointer assignment would mix incompatible struct layouts
   (vals[] of const char** vs sp_RbVal*). See issue #614. A frozen source
   gives a frozen copy. */
/* A String-keyed Hash of any values as the replacement Hash of sub/gsub:
   each value read as its to_s (nil as ""), the String-to-String Hash the
   substitution helpers take, as CRuby converts hash[match] with to_s; its
   default value is converted too. */
sp_StrStrHash *sp_StrPolyHash_to_s_values(sp_StrPolyHash *h);
/* ...and an Integer-valued one, the same way */
sp_StrStrHash *sp_StrIntHash_to_s_values(sp_StrIntHash *h);
/* Converting the replacement may collect. Hold the subject and String
   pattern before making the converted Hash. */
const char *sp_str_replace_hash_values(const char *subject, const char *pattern, sp_RbVal replacement, int global);
sp_StrPolyHash*sp_StrPolyHash_from_str_str_hash(sp_StrStrHash*h);
/* MatchData#named_captures: {String name => group substring | nil}. A
   non-participating named group maps to nil, so the value side is poly. Lives
   here (not sp_re.c) because the typed-hash machinery is TU-coupled. */
sp_StrPolyHash *sp_md_named_captures(sp_MatchData *m);
/* MatchData#match_length(n): the length of group n's match in characters
   (of a binary String, bytes), or nil when the group did not participate. */
sp_RbVal sp_MatchData_match_length(sp_MatchData *m, sp_int i);
/* #match / #match_length given a group NAME: resolve it through the pattern
   rather than reading the symbol's id as an index (#3630). */
sp_RbVal sp_MatchData_match_length_name(sp_MatchData *m, const char *name);
/* GC.stat(key): the one statistic, by a Symbol's or a String's name;
   CRuby's ArgumentError for a key the collector does not keep. */
sp_int sp_gc_stat_key(sp_RbVal k);
sp_StrPolyHash*sp_StrPolyHash_from_str_int_hash(sp_StrIntHash*h);

/* SymPolyHash: symbol keys, sp_RbVal values -- same shape as SymStrHash but with poly values. */
/* Named struct so lib/sp_fiber.c can forward-declare it for sp_Fiber's
   `storage` member without pulling in the full poly-hash machinery. */
/* dproc holds a Hash.new{} default block (symbol-keyed), lowered to a C fn
   with a typed sp_sym key param. Called by _get on a miss. */
typedef sp_RbVal (*sp_sympoly_dproc_t)(sp_SymPolyHash *, sp_sym, void *);
typedef struct sp_SymPolyHash{sp_sym*keys;sp_RbVal*vals;sp_sym*order;sp_int len;sp_int cap;sp_int mask;sp_RbVal default_v;sp_sympoly_dproc_t dproc;void *dproc_self;sp_bool ident;sp_HOrd ho;}sp_SymPolyHash;
/* the bytes a slot of the tables takes (keys, vals, order), counted to the
   header as the tables grow (sp_gc_payload_resize) */
#define SP_SYMPOLYHASH_SLOT (2*sizeof(sp_sym)+sizeof(sp_RbVal))
void sp_SymPolyHash_fin(void*p);
void sp_SymPolyHash_scan(void*p);
void sp_SymPolyHash_init_cap(sp_SymPolyHash*h,sp_int cap);
void sp_SymPolyHash_init_embedded(sp_SymPolyHash*h);
sp_SymPolyHash*sp_SymPolyHash_new(void);
sp_SymPolyHash*sp_SymPolyHash_new_cap(sp_int n);
sp_SymPolyHash*sp_SymPolyHash_new_with_default(sp_RbVal d);
sp_SymPolyHash*sp_SymPolyHash_new_dproc(sp_sympoly_dproc_t fn,void*self);
void sp_SymPolyHash_grow(sp_SymPolyHash*h);
/* miss path split out cold+noinline: the dproc check must not sit inline in
   _get -- the extra branch/code pushed the hot inlined lookup over the inline
   threshold and cost optcarrot ~35% fps (same lesson as the string-hash cache:
   hot-path inline branches regress; SP_NOINLINE the cold side). */
SP_NOINLINE sp_RbVal sp_SymPolyHash_miss(sp_SymPolyHash*h,sp_sym k);
static inline sp_int sp_SymPolyHash_find_slot(sp_SymPolyHash*h,sp_sym k){if(!h)return -1;sp_int idx=(sp_int)(((sp_int)k)&h->mask);while(h->keys[idx]>=0){if(h->keys[idx]==k)return idx;idx=(idx+1)&h->mask;}return -1;}
static SP_O0_INLINE sp_RbVal sp_SymPolyHash_get(sp_SymPolyHash*h,sp_sym k){if(!h)return sp_box_nil();sp_int idx=(sp_int)(((sp_int)k)&h->mask);while(h->keys[idx]>=0){if(h->keys[idx]==k)return h->vals[idx];idx=(idx+1)&h->mask;}return sp_SymPolyHash_miss(h,k);}
static SP_O0_INLINE sp_bool sp_SymPolyHash_try_get(sp_SymPolyHash*h,sp_sym k,sp_RbVal*out){if(SP_UNLIKELY(!h))sp_nil_recv("fetch");sp_int idx=(sp_int)(((sp_int)k)&h->mask);while(h->keys[idx]>=0){if(h->keys[idx]==k){*out=h->vals[idx];return TRUE;}idx=(idx+1)&h->mask;}return FALSE;}
static SP_O0_INLINE void sp_SymPolyHash_set(sp_SymPolyHash*h,sp_sym k,sp_RbVal v){sp_gc_wb((void*)h); if(h->len*2>=h->cap)sp_SymPolyHash_grow(h);sp_int idx=(sp_int)(((sp_int)k)&h->mask);while(h->keys[idx]>=0){if(h->keys[idx]==k){h->vals[idx]=v;return;}idx=(idx+1)&h->mask;}sp_hash_iter_check_add(h);h->keys[idx]=k;h->vals[idx]=v;SP_HORD_APPEND(h,idx,k);}
static inline void sp_SymPolyHash_slice_into(sp_SymPolyHash*dst,sp_SymPolyHash*src,sp_sym k){if(SP_UNLIKELY(!src))sp_nil_recv("slice");sp_int idx=sp_SymPolyHash_find_slot(src,k);if(idx>=0)sp_SymPolyHash_set(dst,src->keys[idx],src->vals[idx]);}
static SP_O0_INLINE sp_bool sp_SymPolyHash_has_key(sp_SymPolyHash*h,sp_sym k){sp_int idx=(sp_int)(((sp_int)k)&h->mask);while(h->keys[idx]>=0){if(h->keys[idx]==k)return TRUE;idx=(idx+1)&h->mask;}return FALSE;}
static SP_O0_INLINE sp_int sp_SymPolyHash_length(sp_SymPolyHash*h){return h->len;}
sp_IntArray*sp_SymPolyHash_keys(sp_SymPolyHash*h);
sp_PolyArray*sp_SymPolyHash_values(sp_SymPolyHash*h);
sp_bool sp_SymPolyHash_has_value(sp_SymPolyHash*h,sp_RbVal v);
sp_sym sp_SymPolyHash_key(sp_SymPolyHash*h,sp_RbVal v);
sp_SymPolyHash*sp_SymPolyHash_merge(sp_SymPolyHash*a,sp_SymPolyHash*b);
void sp_SymPolyHash_update(sp_SymPolyHash*a,sp_SymPolyHash*b);
/* OpenStruct: a dynamic-member object (#3135). Members are named at run time
   (JSON keys, CLI args, ...) so they cannot be static C fields; the backing is
   a SymPolyHash of symbol -> boxed value. Reads of an absent member are nil,
   writes create the member, and to_h / [] / respond_to? / == all read the
   hash. It is boxed as SP_BUILTIN_OPENSTRUCT and never masquerades as a
   Struct -- a distinct dynamic type outside static field access. */
typedef struct sp_OpenStruct_s { sp_SymPolyHash *tbl; } sp_OpenStruct;
void sp_OpenStruct_scan(void *p);
sp_OpenStruct *sp_OpenStruct_new(void);
sp_SymPolyHash *sp_OpenStruct_to_h(sp_OpenStruct *o);   /* defined below */
static SP_O0_INLINE sp_RbVal sp_OpenStruct_get(sp_OpenStruct *o, sp_sym k){
  if(!o||!o->tbl) return sp_box_nil();
  sp_int idx = sp_SymPolyHash_find_slot(o->tbl, k);
  return idx >= 0 ? o->tbl->vals[idx] : sp_box_nil();
}
void sp_OpenStruct_set(sp_OpenStruct *o, sp_sym k, sp_RbVal v);
static SP_O0_INLINE sp_bool sp_OpenStruct_has(sp_OpenStruct *o, sp_sym k){
  return o&&o->tbl&&sp_SymPolyHash_has_key(o->tbl,k);
}
sp_bool sp_OpenStruct_responds(sp_OpenStruct *o, const char *m);   /* lib/sp_poly_cold.c */
/* the member test a call of a name an OpenStruct answers itself makes first
   (desugar_ostruct_member_shadow): v an OpenStruct with the member k */
static inline sp_bool sp_ostruct_member_p(sp_RbVal v, sp_RbVal k) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OPENSTRUCT && k.tag == SP_TAG_SYM &&
         sp_OpenStruct_has((sp_OpenStruct *)v.v.p, (sp_sym)k.v.i);
}
/* new(a: 1, b: 2): fill from a keyword/symbol-keyed hash literal built by the
   emit. The hash's ownership transfers -- OpenStruct wraps it directly. */
sp_OpenStruct *sp_OpenStruct_new_from(sp_SymPolyHash *h);
sp_SymPolyHash *sp_OpenStruct_to_h(sp_OpenStruct *o);
/* #dup / #clone: a new OpenStruct over its own copy of the member table; the
   member values stay shared. CRuby's initialize_dup and initialize_clone give
   the copy a table of its own too, except that a frozen clone shares the
   frozen table, which nothing can write. clone keeps the frozen bit, dup does
   not. */
sp_OpenStruct *sp_OpenStruct_dup(sp_OpenStruct *o, int keep_frozen);
/* #delete_field: the member leaves the table and its value is the answer;
   NameError for a name that is no member. A frozen receiver raises
   FrozenError first, member or not. sp_OpenStruct_deletable is the test of
   the block form, whose block answers for a name that is no member. */
sp_RbVal sp_OpenStruct_delete_field(sp_OpenStruct *o, sp_sym k);
/* a member name held boxed: a Symbol, or a String as its Symbol (to_sym) */
sp_sym sp_OpenStruct_key(sp_RbVal v);
sp_bool sp_OpenStruct_deletable(sp_OpenStruct *o, sp_sym k);
sp_bool sp_OpenStruct_eq(sp_OpenStruct *a, sp_OpenStruct *b);
/* OpenStruct#eql? is the member table's eql?: class-strict per member, so
   OpenStruct.new(x: 1) is == but not eql? to OpenStruct.new(x: 1.0). */
sp_bool sp_OpenStruct_eql(sp_OpenStruct *a, sp_OpenStruct *b);
/* #inspect: #<OpenStruct a=1, b="hi"> */
const char *sp_OpenStruct_inspect(sp_OpenStruct *o);
/* MatchData#named_captures(symbolize_names: true) and #deconstruct_keys: the
   named captures as a symbol-keyed hash (#2503, #2530). */
#if defined(SPINEL_EXT_HOST) || defined(SPINEL_EXT_KERNEL)
sp_sym sp_sym_intern(const char *s);
sp_sym sp_sym_intern_n(const char *s, size_t n);
#else
static sp_sym sp_sym_intern(const char *s);
static sp_sym sp_sym_intern_n(const char *s, size_t n);
#endif
/* An end or a member of a String Range as a value: the String, or in a
   Range of Symbols (sym) the Symbol of that name; nil for an absent end. */
sp_sym sp_thread_local_key_bytes(const char *key);

/* Warning.categories: the category Symbols, in CRuby's order, frozen */
sp_PolyArray *sp_warning_categories(void);
/* The category name of a Warning[] / Warning[]= Symbol: ArgumentError for
   a name with a NUL byte, as CRuby's, which would match a category by its
   first part */
const char *sp_warning_sym_name(sp_sym y);
/* The category name of a boxed Warning[] / Warning[]= argument: a Symbol's
   name, or CRuby's TypeError for another value */
const char *sp_warning_cat_name(sp_RbVal v);
/* The Warning module itself through a boxed receiver (`k = [Warning, "s"][0]`):
   its [] and []= read and set the runtime's category flags, as the call
   written on Warning does; a String category is CRuby's TypeError */
static SP_O0_INLINE SP_UNUSED int sp_poly_is_warning(sp_RbVal v) {
  return v.tag == SP_TAG_CLASS && v.cls_id == SP_CLASS_BY_NAME && v.v.s && strcmp(v.v.s, "Warning") == 0;
}
void sp_warning_str_cat(void);
/* Errno.constants: the Errno class names, NOERROR first, then in defs/known_errors.def order */
sp_PolyArray *sp_errno_constants(void);
/* Errno's constant N by a name known at run time: its class into *out (that of its number, as Errno::N reads);
   0 for a name Errno has no constant of */
int sp_errno_const_class(const char *n, sp_Class *out);

sp_RbVal sp_srange_box_end(sp_StrRange r, const char *s);
/* A String Range emitter's Array of members or ends reached through a boxed
   receiver (minmax): a Range of Symbols answers Symbols */
sp_PolyArray *sp_srange_face_items(sp_StrRange r, sp_StrArray *a);
/* A boxed String Range's members, as each, map and to_a walk them */
sp_PolyArray *sp_srange_items_poly(sp_StrRange r);
sp_SymPolyHash *sp_md_named_captures_sym(sp_MatchData *m);
/* MatchData#deconstruct_keys(keys): nil returns all named captures; an array
   returns requested keys in order, stopping at the first unknown name (and
   returning an empty hash right away when more keys are asked for than exist,
   matching CRuby 4.0). */
sp_SymPolyHash *sp_md_deconstruct_keys(sp_MatchData *m, sp_RbVal keys);
/* A `**hash` forwarded into a method with fixed keyword params (and no
   keyword-rest to absorb extras) must carry only declared keys; CRuby raises
   ArgumentError otherwise. `allowed` is a NULL-terminated array of the callee's
   keyword names, in declaration order. The message matches CRuby:
   `unknown keyword: :x` for one, `unknown keywords: :x, :y` for several. */
void sp_kwargs_check(sp_SymPolyHash *h, const char *const *allowed);
/* Hash#delete for sym_poly_hash. Removes key and re-tombstones the
   slot, shifting probe-chain successors backward and dropping the
   key from the insertion-order list. Issue #510. */
void sp_SymPolyHash_delete(sp_SymPolyHash*h,sp_sym k);
sp_RbVal sp_SymPolyHash_delete_value(sp_SymPolyHash*h,sp_sym k);
sp_SymPolyHash*sp_SymPolyHash_dup(sp_SymPolyHash*h);
/* An Object.new instance's instance variables (sp_Object): get answers nil
   for one never set, set raises FrozenError on a frozen object, as CRuby. */
static SP_O0_INLINE sp_RbVal sp_Object_ivar_get(sp_Object *o, sp_sym k){
  if(!o||!o->ivars) return sp_box_nil();
  sp_int idx = sp_SymPolyHash_find_slot(o->ivars, k);
  return idx >= 0 ? o->ivars->vals[idx] : sp_box_nil();
}
sp_RbVal sp_Object_ivar_set(sp_Object *o, sp_sym k, sp_RbVal v);
sp_RbVal sp_Object_ivar_remove(sp_Object *o, sp_sym k);
static SP_O0_INLINE sp_bool sp_Object_ivar_defined(sp_Object *o, sp_sym k){
  return o&&o->ivars&&sp_SymPolyHash_has_key(o->ivars,k);
}
sp_PolyArray *sp_Object_ivars(sp_Object *o);
sp_SymPolyHash*sp_SymPolyHash_replace(sp_SymPolyHash*h,sp_SymPolyHash*o);
void sp_SymPolyHash_clear(sp_SymPolyHash*h);
sp_bool sp_SymPolyHash_eq(sp_SymPolyHash*a,sp_SymPolyHash*b);
/* Hash#inspect for sym_poly_hash. CRuby 4.0 renders symbol keys
   in shorthand: `{a: 1, b: "x"}` rather than `{:a => 1, :b => "x"}`. */
const char*sp_SymPolyHash_inspect(sp_SymPolyHash*h);

/* poly_val[sym_key]: runtime dispatch for poly receiver `[]` with symbol arg. */
/* sp_poly_get_sym moved below PolyPolyHash so it can dispatch to it. */
/* poly_val[str_key]: runtime dispatch for poly receiver `[]` with string arg.
   Defined after PolyPolyHash. */
/* PolyPolyHash: heterogeneous keys + values (both sp_RbVal). For
   primitives the hash/eql is tag-based (value equality); for OBJ tag
   the default is pointer identity. Codegen patches sp_obj_hash_hook /
   sp_obj_eql_hook with class-aware overrides (e.g. Method#eql? compares
   bound receiver + fn_ptr) when the program needs them -- null hooks
   leave the runtime at identity, which is the right default for typed
   pointers like IntArray. */
/* Integer#<< with a RUNTIME shift amount: a negative count shifts right
   (floor semantics via arithmetic shift), a count past the word raises
   instead of C undefined behavior (#2423). The shift runs in unsigned space
   (a signed shift into the sign bit is C UB), so `1 << 63` is -2**63: the
   value in wrap mode, and in raise / promote mode the overflow the check
   below reports, as sp_int_shl does for the same count. */
static inline sp_int sp_int_shl_ck(sp_int a, sp_int b) {
  const sp_int w = (sp_int)(sizeof(sp_int) * 8);
  if ((uintptr_t)b < (uintptr_t)w) {   /* the hot, predictable path */
    sp_int r = (sp_int)((uintptr_t)a << b);
#ifndef SP_INT_OVERFLOW_MODE_WRAP
    if (SP_UNLIKELY((r >> b) != a)) sp_raise_cls("RangeError", "integer overflow in <<");
#endif
    return r;
  }
  if (b < 0) return (b <= -(w - 1)) ? (a < 0 ? -1 : 0) : (a >> (-b));
  /* zero shifted any distance is zero (`0 << 2**64`, a saturated count) */
  if (a == 0) return 0;
#ifdef SP_INT_OVERFLOW_MODE_WRAP
  /* every bit leaves the word: the wrapped value is 0, as sp_int_shl answers
     for a literal count */
  return 0;
#endif
  sp_raise_cls("RangeError", sizeof(sp_int) == 8 ? "shift width too big for a 64-bit Integer (use --int-overflow=promote)"
                                                 : "shift width too big for a 32-bit Integer (use --int-overflow=promote)");
  return 0;
}
static inline sp_int sp_int_shr_ck(sp_int a, sp_int b) {
  if ((uint64_t)b < 63u) return a >> b;
  if (b < 0) return sp_int_shl_ck(a, -b);
  return a < 0 ? -1 : 0;                  /* >>63.. : sign fill */
}
typedef sp_int  (*sp_obj_hash_fn)(int cls_id, void *p);
typedef sp_bool (*sp_obj_eql_fn)(int cls_id, void *a, void *b);
/* The generated unit keeps this hook static, so a hook no code sets folds away; lib/sp_poly_cold.c
   reads sp_obj_hash_hook_lib, which SP_INSTALL_HOOK sets beside it. */
#ifdef SPINEL_EXT_HOST
extern sp_obj_hash_fn sp_obj_hash_hook_lib;
#define sp_obj_hash_hook sp_obj_hash_hook_lib
#else
static sp_obj_hash_fn sp_obj_hash_hook = NULL;
extern sp_obj_hash_fn sp_obj_hash_hook_lib;
#endif
/* The generated unit keeps this hook static, so a hook no code sets folds away; lib/sp_poly_cold.c
   reads sp_obj_eql_hook_lib, which SP_INSTALL_HOOK sets beside it. */
#ifdef SPINEL_EXT_HOST
extern sp_obj_eql_fn sp_obj_eql_hook_lib;
#define sp_obj_eql_hook sp_obj_eql_hook_lib
#else
static sp_obj_eql_fn  sp_obj_eql_hook  = NULL;
extern sp_obj_eql_fn sp_obj_eql_hook_lib;
#endif
/* The bucket index takes the LOW bits of a key's hash, and several key kinds
   leave their information out of those: a Float's mantissa bits are zero for
   every whole number, an array of small coordinates folds to h*31+x, a Struct
   folds its fields the same way. Those keys then land on a few slots however
   large the table grows and the probe sequences collapse into linear scans (a
   40k-bucket group_by ran for minutes, #3984). Mixing at the INDEX, not in the
   key hash, keeps every #hash value as it was. */
/* CRuby's rb_hash_start mixes a per-TYPE seed into every container hash, which
   is what keeps `{}.hash` away from `[].hash` -- both are empty and both would
   otherwise fold to their length, 0. Odd, so a container never folds a member's
   hash back onto the seed itself. */
#define SP_HASH_SEED_ARRAY ((uint64_t)0x5d2a3f1b9c4e7a61ULL)
#define SP_HASH_SEED_HASH  ((uint64_t)0x2c1b8f3d6e5a9047ULL)
static SP_O0_INLINE sp_int sp_hash_slot(sp_int hk) {
  uint64_t h = (uint64_t)hk;
  h ^= h >> 33; h *= 0xff51afd7ed558ccdULL;
  h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ULL;
  h ^= h >> 33;
  return (sp_int)h;
}
/* A Float part of a value hash: -0.0 and 0.0 are eql?, so they hash alike,
   as the Float key below does. */
static SP_O0_INLINE uint64_t sp_float_hash_bits(sp_float f) {
  uint64_t b;
  if (f == 0.0) f = 0.0;
  SP_FLT_BITS(b, f);
  return b;
}
/* A member's hash: a fixed value when its walk met a container it was
   already inside, whatever its shape, as CRuby's rb_hash answers through
   rb_exec_recursive_outer. `a = [1]; a << a` and [1, [1, a]] are eql?, and
   only a cut at the member keeps their hashes equal too -- cut where the
   repeat was met, their depths differ. uniq and the set operations match by
   hash before eql?, so there the difference would split them. The repeat is
   counted in sp_poly_recur_hash_cycles rather than handed back, so it is seen
   through a Struct's hash hook and a class's own #hash, which reach this
   function again from generated code. An acyclic value hashes as it always
   has. */
static SP_INLINE sp_int sp_rbval_hash_member(sp_RbVal m) {
  if (m.tag != SP_TAG_OBJ) return sp_rbval_hash_key(m);   /* holds nothing, so meets no cycle */
  unsigned before = sp_poly_recur_hash_cycles;
  sp_int h = sp_rbval_hash_key(m);
  return sp_poly_recur_hash_cycles == before ? h : SP_POLY_RECUR_HASH_VALUE;
}
sp_int sp_rbval_hash_key(sp_RbVal v);
sp_bool sp_rbval_eql_key(sp_RbVal a, sp_RbVal b);
/* dproc holds a Hash.new{} default block (arbitrary keys), lowered to a C fn
   with a boxed sp_RbVal key param. Called by _get on a miss. */
typedef sp_RbVal (*sp_polypoly_dproc_t)(sp_PolyPolyHash *, sp_RbVal, void *);
typedef struct sp_PolyPolyHash{sp_RbVal*keys;sp_RbVal*vals;sp_int*hs;sp_int*order;sp_bool*occ;sp_int len;sp_int cap;sp_int mask;sp_RbVal default_v;sp_polypoly_dproc_t dproc;void *dproc_self;sp_bool ident;uint32_t mod_gen;sp_HOrd ho;}sp_PolyPolyHash;
/* the bytes a slot of the tables takes (keys, vals, hs, order, occ),
   counted to the header as the tables grow (sp_gc_payload_resize) */
#define SP_POLYPOLYHASH_SLOT (2*sizeof(sp_RbVal)+2*sizeof(sp_int)+sizeof(sp_bool))
void sp_PolyPolyHash_fin(void*p);
void sp_PolyPolyHash_scan(void*p);
void sp_PolyPolyHash_init_cap(sp_PolyPolyHash*h,sp_int cap);
void sp_PolyPolyHash_init_embedded(sp_PolyPolyHash*h);
sp_PolyPolyHash*sp_PolyPolyHash_new(void);
sp_PolyPolyHash*sp_PolyPolyHash_new_cap(sp_int n);
sp_PolyPolyHash*sp_PolyPolyHash_new_with_default(sp_RbVal d);
sp_PolyPolyHash*sp_PolyPolyHash_new_dproc(sp_polypoly_dproc_t fn,void*self);
/* The table keeps each key's hash beside it, as CRuby's does, so the
   layout a growing table does, and a delete's shift, read it rather than
   ask the key again: a key with a hash hook of its own reaches generated
   code, which can allocate -- and collect the entries a half-moved table no
   longer showed the collector -- or store into this very hash, from the
   middle of its own layout. Neither runs user code; the hook runs once,
   when the key arrives, or when Hash#rehash asks again. */
void sp_PolyPolyHash_grow(sp_PolyPolyHash*h);
/* Miss path returns default_v, which is nil unless set via Hash.new(d) /
   Hash#default= -- so plain {} hashes keep surfacing Ruby nil (#801). */
/* miss path cold+noinline, same reason as sp_SymPolyHash_miss above. */
/* Hash#compare_by_identity: a hash with `ident` set finds a key by
   equal?, as CRuby's does, and hashes it by what equal? compares -- the
   pointer of a heap value, the value of an immediate. The compiler accepts
   compare_by_identity only where every key is an object compared by pointer
   or a Symbol, nil, true or false (#9171). */
sp_bool sp_poly_equal(sp_RbVal a, sp_RbVal b);
sp_int sp_rbval_ident_hash(sp_RbVal v);
static inline sp_int sp_pph_hash_key(const sp_PolyPolyHash*h,sp_RbVal k){return h->ident?sp_rbval_ident_hash(k):sp_rbval_hash_key(k);}
static inline sp_bool sp_pph_eql_key(const sp_PolyPolyHash*h,sp_RbVal a,sp_RbVal b){return h->ident?sp_poly_equal(a,b):sp_rbval_eql_key(a,b);}
SP_NOINLINE sp_RbVal sp_PolyPolyHash_miss(sp_PolyPolyHash*h,sp_RbVal k);
static SP_O0_INLINE sp_int sp_PolyPolyHash_find_slot(sp_PolyPolyHash*h,sp_RbVal k){if(!h)return -1;SP_GC_ROOT(h);SP_GC_ROOT_RBVAL(k);sp_int hs=sp_hash_slot(sp_pph_hash_key(h,k));sp_int idx=(sp_int)(hs&h->mask);while(h->occ[idx]){if(h->hs[idx]==hs&&sp_pph_eql_key(h,h->keys[idx],k))return idx;idx=(idx+1)&h->mask;}return -1;}
static SP_O0_INLINE sp_RbVal sp_PolyPolyHash_get(sp_PolyPolyHash*h,sp_RbVal k){if(!h)return sp_box_nil();SP_GC_ROOT(h);SP_GC_ROOT_RBVAL(k);sp_int hs=sp_hash_slot(sp_pph_hash_key(h,k));sp_int idx=(sp_int)(hs&h->mask);while(h->occ[idx]){if(h->hs[idx]==hs&&sp_pph_eql_key(h,h->keys[idx],k))return h->vals[idx];idx=(idx+1)&h->mask;}return sp_PolyPolyHash_miss(h,k);}
SP_NOINLINE sp_bool sp_PolyPolyHash_try_get_mutated(sp_PolyPolyHash*h,sp_RbVal k,sp_RbVal found_k,sp_RbVal found_v,sp_int hs,sp_int idx,sp_bool ident_before,sp_bool eq,sp_RbVal*out);
static SP_O0_INLINE sp_bool sp_PolyPolyHash_try_get(sp_PolyPolyHash*h,sp_RbVal k,sp_RbVal*out){if(SP_UNLIKELY(!h))sp_nil_recv("fetch");SP_GC_ROOT(h);SP_GC_ROOT_RBVAL(k);sp_bool ident_before=h->ident;sp_int hs=sp_hash_slot(sp_pph_hash_key(h,k));if(SP_UNLIKELY(h->ident!=ident_before)){ident_before=h->ident;hs=sp_hash_slot(sp_pph_hash_key(h,k));}uint32_t gen=h->mod_gen;sp_int idx=(sp_int)(hs&h->mask);while(h->occ[idx]){if(h->hs[idx]==hs){sp_RbVal found_k=h->keys[idx],found_v=h->vals[idx];SP_GC_ROOT_RBVAL(found_k);SP_GC_ROOT_RBVAL(found_v);sp_bool eq=sp_pph_eql_key(h,found_k,k);if(SP_LIKELY(h->mod_gen==gen&&h->ident==ident_before)){if(eq){*out=h->vals[idx];return TRUE;}}else{return sp_PolyPolyHash_try_get_mutated(h,k,found_k,found_v,hs,idx,ident_before,eq,out);}}idx=(idx+1)&h->mask;}return FALSE;}
sp_bool sp_PolyPolyHash_has_value(sp_PolyPolyHash*h,sp_RbVal v);
/* defined with the curry machinery below; the key-typed reads and the cold
   index path all apply a curried receiver through it */
static sp_RbVal sp_curry_call_poly(sp_Curry *c, sp_int argc, const sp_RbVal *args);
/* Proc#[] and Method#[] are #call: a key of any kind is the one argument
   (#5545). The Integer-keyed read has its own arm (sp_poly_arr_get_hash_cold). */
static SP_O0_INLINE int sp_poly_is_call_aref(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.v.p &&
         (v.cls_id == SP_BUILTIN_PROC || v.cls_id == SP_BUILTIN_METHOD);
}
/* The argument of `[]` is positional (kwpos 1): a Hash there is no
   keywords, so `g[{a: 1}]` on a `->(**x)` lambda is CRuby's ArgumentError.
   A call written with keywords, `g[a: 1]`, says so (sp_poly_index_kw). */
static sp_RbVal sp_poly_callable_call_kw(sp_RbVal v, sp_int n, const sp_int *args, int kwpos);
sp_RbVal sp_poly_call_aref_kw(sp_RbVal v, sp_RbVal arg, int kwpos);
sp_RbVal sp_poly_call_aref(sp_RbVal v, sp_RbVal arg);
/* sp_poly_call_aref for an argument its caller may have boxed for this call
   alone (a Range, a Time: a by-value struct): the box is held while the
   Proc runs */
sp_RbVal sp_poly_call_aref_held(sp_RbVal v, sp_RbVal arg);
/* `recv[k: v]` / `recv[**h]` with a boxed receiver: a Proc takes the Hash
   as its keywords; anything else indexes by it as `recv[h]` does. */
sp_RbVal sp_poly_index_poly(sp_RbVal recv, sp_RbVal idx);
sp_RbVal sp_poly_index_kw(sp_RbVal recv, sp_RbVal idx);
static sp_RbVal sp_penum_call2(sp_Proc *blk, sp_RbVal v, sp_RbVal w);
/* The setter and copies between layouts share these callbacks. Their
   addresses identify a Ruby Proc without inspecting a capture's memory. */
sp_RbVal sp_dyn_hash_dproc(sp_PolyPolyHash *h, sp_RbVal key, void *self);
sp_RbVal sp_dyn_sym_hash_dproc(sp_SymPolyHash *h, sp_sym key, void *self);
sp_RbVal sp_dyn_str_hash_dproc(sp_StrPolyHash *h, const char *key, void *self);
/* A foreign key misses the typed table. A Ruby Proc receives the original
   key, while the compiled callback takes the table's key representation. */
sp_RbVal sp_poly_hash_foreign_miss(sp_RbVal recv, sp_RbVal key);
static sp_sym sp_thread_local_key(sp_RbVal k);
sp_RbVal sp_poly_get_sym(sp_RbVal v, sp_sym key);
/* What a boxed `x.to_h { |k, v| }` maps over (analyze rewrites it onto
   `map { }.to_h`): a Struct or Data value's member Hash, whose map yields
   the [member, value] pairs Struct#to_h yields, where the value's own map
   yields its values; anything else is walked as it is. */
sp_RbVal sp_poly_to_h_subject(sp_RbVal v);
/* `x.to_h { ... }` on a boxed value: the block runs on each element (a Hash's and a Struct's key and value as two
   values), and each answer is checked as it comes, with Array#to_h's message for an Array and Enumerable's else */
sp_RbVal sp_poly_to_h_blk(sp_RbVal v, struct sp_Proc *blk);
void sp_PolyPolyHash_set(sp_PolyPolyHash *h, sp_RbVal k, sp_RbVal v);
/* Hash#slice probes with the supplied key. Only an ordinary Hash can
   snapshot a mutable String before the probe. An identity Hash must
   look up and insert the original object. */
static inline void sp_PolyPolyHash_slice_into(sp_PolyPolyHash *dst, sp_PolyPolyHash *src, sp_RbVal k) {
  if (SP_UNLIKELY(!src)) sp_nil_recv("slice");
  SP_GC_ROOT(dst); SP_GC_ROOT(src); SP_GC_ROOT_RBVAL(k);
  if (!src->ident && k.tag == SP_TAG_OBJ && k.cls_id == SP_BUILTIN_STRBUF && k.v.p &&
      !((sp_gc_hdr *)((char *)k.v.p - sizeof(sp_gc_hdr)))->scan &&
      !sp_str_is_frozen_val(sp_String_cstr((sp_String *)k.v.p)))
    k = sp_box_str_new(sp_hash_key_from_str(sp_String_cstr((sp_String *)k.v.p)));
  sp_int idx = sp_PolyPolyHash_find_slot(src, k);
  if (idx < 0) return;
  sp_RbVal v = src->vals[idx];
  SP_GC_ROOT_RBVAL(v);
  sp_PolyPolyHash_set(dst, k, v);
}
/* Marshal.dump/load hash vtable slots (sp_marshal_v.hash_new/hash_set):
   kept here (not moved to lib/sp_cold.c with the rest of the sp_marv_*
   vtable fns) since they'd otherwise force sp_PolyPolyHash_new/set --
   hot, called dozens of times elsewhere -- to
   become non-static just to save two one-line wrappers. */
sp_RbVal sp_marv_hash_new(void);
/* Hash#update / #merge! on the poly-keyed variant. Every other variant had it;
   this one did not, so a `merge` the emitter lowered here left a reference to a
   function the build never emits and the link failed (#4020). */
void sp_PolyPolyHash_update(sp_PolyPolyHash *a, sp_PolyPolyHash *b);
void sp_marv_hash_set(sp_RbVal h, sp_RbVal k, sp_RbVal v);
/* Marshal's read of a boxed Hash's default value, nil for none, with
   *has_proc set where a default proc stands in for it (CRuby refuses to
   dump one), and the loader's write of the one a `}` record carries. */
sp_RbVal sp_marv_hash_default(sp_RbVal h, int *has_proc);
void sp_marv_hash_set_default(sp_RbVal h, sp_RbVal d);
/* Marshal.load's element into an Array subclass instance's Array, of its kind (#7449) */
static SP_O0_INLINE SP_UNUSED void sp_marv_any_push(sp_RbVal a, sp_RbVal v) { (void)sp_poly_shl(a, v); }
/* order[] holds slot indices (not keys), so iterate keys/vals by the stored
   index; merge inherits the LEFT receiver's default per CRuby. */
sp_PolyPolyHash*sp_PolyPolyHash_merge(sp_PolyPolyHash*a,sp_PolyPolyHash*b);
static SP_O0_INLINE sp_bool sp_PolyPolyHash_has_key(sp_PolyPolyHash*h,sp_RbVal k){if (SP_UNLIKELY(!h)) sp_nil_recv("key?");SP_GC_ROOT(h);SP_GC_ROOT_RBVAL(k);sp_int hs=sp_hash_slot(sp_pph_hash_key(h,k));sp_int idx=(sp_int)(hs&h->mask);while(h->occ[idx]){if(h->hs[idx]==hs&&sp_pph_eql_key(h,h->keys[idx],k))return TRUE;idx=(idx+1)&h->mask;}return FALSE;}
/* Hash#rehash: a key changed since it was stored is under the hash it was
   stored with. Every entry is stored anew into a fresh table, in order,
   which asks each key again and folds keys that have become eql? into the
   first of them with the last value, as CRuby's does; the arrays are then
   swapped in whole, so a hook that raises leaves the hash as it was. The
   shell they came in is emptied for its finalizer. */
sp_PolyPolyHash*sp_PolyPolyHash_rehash(sp_PolyPolyHash*h);
/* A Symbol is its own value, so a Symbol-keyed hash already finds its keys
   by identity; compare_by_identity only sets what the predicate answers. */
sp_SymPolyHash*sp_SymPolyHash_compare_by_identity(sp_SymPolyHash*h);
static SP_O0_INLINE sp_bool sp_PolyPolyHash_ident_p(sp_PolyPolyHash*h){if (SP_UNLIKELY(!h)) sp_nil_recv("compare_by_identity?");return h->ident;}
static SP_O0_INLINE sp_bool sp_SymPolyHash_ident_p(sp_SymPolyHash*h){if (SP_UNLIKELY(!h)) sp_nil_recv("compare_by_identity?");return h->ident;}
static SP_O0_INLINE sp_bool sp_hash_never_ident_p(const void*h){(void)h;return FALSE;}
#define sp_hash_ident_p(h) _Generic((h), sp_PolyPolyHash*: sp_PolyPolyHash_ident_p, sp_SymPolyHash*: sp_SymPolyHash_ident_p, default: sp_hash_never_ident_p)(h)
/* Hash#compare_by_identity: from now on keys are found by equal?. A hash
   that already holds entries is rebuilt under the identity hash, as CRuby
   rehashes it; entries whose keys are eql? but not equal? stay apart from
   then on, and none merge (a hash holds no two eql? keys before). */
sp_PolyPolyHash*sp_PolyPolyHash_compare_by_identity(sp_PolyPolyHash*h);
/* Hash#delete in place: the backward shift the other hash kinds delete
   with, closing the hole the entry leaves so a probe that ran through it
   still reaches what lies beyond. order[] holds slot indexes here, not keys,
   so an entry the shift moves is renumbered where the order holds it. The
   shift reads the hashes the table keeps and runs no user code, so a hook
   that raises, or stores into this hash, cannot catch it half done.
   Rebuilding the table instead -- every remaining key hashed and inserted
   anew -- would cost a delete what filling the table costs. */
sp_RbVal sp_PolyPolyHash_compact_bang(sp_PolyPolyHash *h);
void sp_PolyPolyHash_delete(sp_PolyPolyHash*h,sp_RbVal k);
sp_RbVal sp_PolyPolyHash_delete_value(sp_PolyPolyHash*h,sp_RbVal k);
/* Named formatting accepts a stored nil or a non-nil Hash default. */
sp_bool sp_fmt_hash_lookup(sp_RbVal h, sp_sym name, sp_RbVal *value);
/* format's %<name> / %{name}: look up a Symbol in the trailing Hash. */
/* `own` is the caller's format buffer: a missing name raises out of here, and
   the raise would otherwise leak it (a plain malloc, not a GC string).
   `nclose` spells the message the way the directive was written -- CRuby says
   `key<a>` for %<a> and `key{a}` for %{a}. */
sp_RbVal sp_fmt_named_ref(sp_PolyArray *a, const char *nm, char nclose, char *own);
static SP_O0_INLINE sp_int sp_PolyPolyHash_length(sp_PolyPolyHash*h){return h->len;}
void sp_PolyPolyHash_clear(sp_PolyPolyHash*h);
/* `#clear` on a poly value (a mixed Array/Hash collection element reached via
   `&:clear`): empty the container in place, dispatching on its runtime kind and
   returning the receiver (#3199). */
sp_RbVal sp_poly_clear(sp_RbVal v);
/* Array#pop / #shift on a poly value (an array-kind box reaching a poly
   parameter, e.g. one call site passes a StrArray and another a PolyArray):
   mutate the underlying container in place, dispatching on its runtime kind,
   and return the removed element boxed (nil when empty). */
/* Array#pop(n) / #shift(n) on a boxed array: the last (or first) n elements,
   removed, as an Array (#3613). */
sp_RbVal sp_poly_pop(sp_RbVal v);
sp_RbVal sp_poly_shift(sp_RbVal v);
sp_RbVal sp_poly_hash_shift(sp_RbVal v);   /* defined with the hash helpers below */
sp_PolyArray *sp_poly_pop_n(sp_RbVal v, sp_int n, int from_front);
/* The receiver of a boxed pop(n), shift(n), delete_at(i) or insert(i, ...),
   checked before the index converts: nil, a number, a Symbol or a Hash has
   no such method in CRuby (Hash#shift takes no argument, and String#insert
   exactly two), so its NoMethodError or ArgumentError comes before the
   index's TypeError, and a count of 0 does not answer []. A frozen Array
   raises FrozenError here too, as CRuby's modify check comes before the
   index, except for delete_at, which converts first. argc is the call's. */
void sp_poly_ary_index_recv_chk(sp_RbVal v, const char *m, sp_int argc);
/* pop(n) / shift(n) with a count that converts (nil, a Float, an object's
   #to_int): the receiver is checked first */
sp_PolyArray *sp_poly_pop_n_any(sp_RbVal v, sp_RbVal n, int from_front);
sp_RbVal sp_poly_pop(sp_RbVal v);
/* Array#insert on a poly value: in-place insertion of one value at an index
   through the runtime kind dispatch; returns the receiver. */
/* Replace the contents a boxed String stands for, and answer the result. A
   shared handle mutates its buffer so every alias observes it; a plain string
   box has no handle to write through, so it follows the value-form contract
   the typed emitter uses for the same case (frozen check, then the new
   string). */
/* `enc`: the new contents carry the result's encoding (PF_ENC: bytesplice),
   which a shared handle takes, binary or text. */
static SP_O0_INLINE sp_RbVal sp_poly_str_become_ex(sp_RbVal v, const char *s, int enc) {
  if (sp_rbval_is_string(v)) {
    if (enc) sp_String_set_bin_enc((sp_String *)v.v.p, s);
    else sp_String_set_bin((sp_String *)v.v.p, s);
    return v;
  }
  sp_raise_no_str_conversion(v);
  return sp_box_nil();
}
static SP_O0_INLINE sp_RbVal sp_poly_str_become(sp_RbVal v, const char *s) { return sp_poly_str_become_ex(v, s, 0); }
/* The frozen test a bang makes before it reads its arguments (strip!,
   chomp!, gsub!, ...: CRuby's FrozenError ahead of the TypeError of an
   argument that is no String) */
static inline void sp_poly_str_modify_chk(sp_RbVal v) {
  if (sp_rbval_is_string(v) && sp_String_is_immutable((sp_String *)v.v.p)) sp_raise_frozen_str(((sp_String *)v.v.p)->data);
}
static SP_O0_INLINE sp_RbVal sp_poly_str_become_enc(sp_RbVal v, const char *s) { return sp_poly_str_become_ex(v, s, 1); }
/* A supplied output String keeps its identity. Reading to the end uses the
   stream's encoding. A zero-length sysread keeps the buffer's contents. */
sp_String *sp_io_read_buffer(sp_File *f, sp_int n, sp_RbVal buffer,
                                   int read, int rest, int sysread);

/* The gathered form uses the same output-buffer operation as read(len, buf). */
const char *sp_io_read_splat(sp_File *f, sp_PolyArray *a);

/* IO#pread keeps the supplied String and its encoding. A zero-length read
   leaves it unchanged. At EOF the handle is cleared before the caller raises. */
sp_String *sp_io_pread_buffer(sp_File *f, sp_int length, sp_int offset,
                                     sp_RbVal buffer, sp_bool *eof);

/* A nonblocking read preserves the supplied buffer, including a String
   returned by #to_str. EOF clears it and would-block leaves it alone. */
sp_String *sp_io_read_nonblock_buffer(sp_File *f, sp_int n, sp_RbVal buffer,
                                             const sp_RbVal *exception, sp_bool *eof);
/* The same through a receiver that is no variable -- an element read, a Hash
   value: a shared handle absorbs the new contents and every alias observes
   the change; a plain string box has nowhere to send them, and the call
   raises the NoMethodError it raised before the row existed, rather than a
   mutation that silently goes nowhere. */
static SP_O0_INLINE sp_RbVal sp_poly_str_become_handle_ex(sp_RbVal v, const char *s, const char *name, int enc) {
  if (sp_rbval_is_string(v)) return sp_poly_str_become_ex(v, s, enc);
  sp_raise_nomethod(sp_nomethod_msg(name, v));
  return v;
}
static SP_O0_INLINE sp_RbVal sp_poly_str_become_handle(sp_RbVal v, const char *s, const char *name) {
  return sp_poly_str_become_handle_ex(v, s, name, 0);
}
static SP_O0_INLINE sp_RbVal sp_poly_str_become_handle_enc(sp_RbVal v, const char *s, const char *name) {
  return sp_poly_str_become_handle_ex(v, s, name, 1);
}
/* Are the contents a mutator answered the receiver's own? Then it changed
   nothing, and a mutator that writes only when it changed something (scrub!)
   writes nothing -- and raises no FrozenError for a write that never happens,
   as CRuby does not. Only such a row asks: sub! with no match answers its
   receiver's own contents too, and CRuby raises for it. */
static SP_O0_INLINE int sp_poly_str_is_own(sp_RbVal v, const char *s) {
  if (sp_rbval_is_string(v)) return ((sp_String *)v.v.p)->data == s;
  return 0;
}
sp_RbVal sp_poly_insert(sp_RbVal v, sp_int i, sp_RbVal x);
static inline sp_bool sp_poly_frozen(sp_RbVal v);
/* Array#insert with any number of values after the index: they go in
   consecutively from the resolved index, so a negative one is resolved
   against the length once, before the first of them. With none the array
   answers itself. String#insert, of either face, takes exactly one. */
sp_RbVal sp_poly_insert_n(sp_RbVal v, sp_int i, sp_PolyArray *xs);
/* insert and delete_at with an index that converts (nil, a Float, an
   object's #to_int): the receiver is checked first */
sp_RbVal sp_poly_insert_any(sp_RbVal v, sp_RbVal i, sp_RbVal x);
sp_RbVal sp_poly_insert_n_any(sp_RbVal v, sp_RbVal i, sp_PolyArray *xs);
/* Array#push with any number of values, a splat's or a list gathered with
   one, on an Array of any kind: a frozen one raises FrozenError first,
   whatever the count, as for insert; then each value goes on in order
   through the kind dispatch. */
static SP_O0_INLINE sp_RbVal sp_poly_push_n(sp_RbVal v, sp_PolyArray *xs) {
  if (sp_poly_frozen(v)) sp_raise_frozen_array_v(v);
  SP_GC_ROOT_RBVAL(v);
  sp_int n = xs->len;
  for (sp_int k = 0; k < n; k++) sp_poly_shl(v, xs->data[k]);
  return v;
}
/* Array#delete_at on a poly value: in-place removal at an index through the
   runtime kind dispatch; the removed element boxed, nil when out of range. */
sp_RbVal sp_poly_delete_at(sp_RbVal v, sp_int i);
sp_RbVal sp_poly_delete_at_any(sp_RbVal v, sp_RbVal i);
sp_RbVal sp_poly_shift(sp_RbVal v);
sp_RbVal sp_poly_get_str(sp_RbVal v, const char *key);
/* Extend sp_poly_arr_len for hash types defined after the initial declaration. */
/* ---- widening one hash storage kind into another --------------------------
   Ruby has one Hash; this runtime has seven storage kinds, and they do not
   share a layout. So a body that builds a string-VALUED hash cannot simply be
   returned through a signature declaring a poly-valued one -- the pointer
   would be reinterpreted and every read would come back as garbage, silently
   on a compiler that only warns about the type mismatch (#3420). Convert
   instead, entry by entry, the way the array side already does
   (sp_PolyArray_from_str_array and friends).

   Written against the generic pair reader so one function covers every source
   kind: sp_poly_each_elem renders a Hash entry as a boxed [k, v] pair for all
   of them. */
sp_StrPolyHash *sp_StrPolyHash_from_poly(sp_RbVal src);
sp_SymPolyHash *sp_SymPolyHash_from_poly(sp_RbVal src);
sp_PolyPolyHash *sp_PolyPolyHash_from_poly(sp_RbVal src);
/* A poly `each` receiver that is no collection has no `each` at all, which is
   CRuby's NoMethodError. Iterating it zero times instead answered the receiver
   silently, and the chain carried on: `5.each { }.size` printed 8, Integer#size
   of the receiver the loop handed back (#3987). A user object is let through --
   it may define its own each, and the to_a normalization ahead of this runs
   first. */
/* What a boxed receiver's map / collect walks by index: a Range's members
   as an array (the walk reads a length and then elements, and a Range has
   neither), anything else as it is. An endless Range raises RangeError here
   rather than loop forever (#4837). */
sp_PolyArray *sp_enum_items_from(sp_RbVal v);
/* A boxed IO handle (a File::Stat is none) is an Enumerable over its lines:
   its Enumerable calls read it as its each_line Enumerator, line by line */
sp_RbVal sp_io_lines_enumerator(sp_File *io);
sp_int sp_io_lines_count(sp_File *io, int has_x, sp_RbVal x);
static SP_INLINE sp_bool sp_poly_io_lines_p(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p && !sp_poly_io_is_stat(v);
}
static SP_INLINE sp_RbVal sp_poly_io_as_lines(sp_RbVal v) {
  return sp_poly_io_lines_p(v) ? sp_io_lines_enumerator((sp_File *)v.v.p) : v;
}
/* the same, in place on a helper's receiver, rooted across the helper */
#define SP_POLY_IO_AS_LINES(v) SP_GC_ROOT_RBVAL(v); (v) = sp_poly_io_as_lines(v)
sp_RbVal sp_poly_iter_subject(sp_RbVal v);
int sp_poly_rev_beginless(sp_RbVal *v);
/* What a boxed receiver's element-by-element walk reads (the spliced poly
   each loop, sp_poly_enum_proc): a generator or endless Enumerator as a
   walker that runs its source one item ahead of the walk, so a block that
   breaks out (find, any?, a Ruby-defined Enumerable method) stops an
   endless one where CRuby does; anything else as sp_poly_iter_subject
   renders it. */
sp_RbVal sp_enum_walker_boxed(sp_RbVal v);
static sp_bool sp_enum_is_walker(sp_RbVal v);
sp_int sp_enum_walk_len(sp_RbVal v);
sp_RbVal sp_enum_walk_at(sp_RbVal v, sp_int i);
static sp_PolyArray *sp_enum_finite_items(sp_RbVal v);   /* fwd: a finite materialized one's items */
/* An Integer Range in a box is walked by index (sp_poly_arr_len_ex,
   sp_poly_each_elem) rather than as its materialized items: an endless one
   stops where a block breaks out, and a long one takes no Array. One with
   a step or a Float end is walked as its items. */
static SP_O0_INLINE sp_bool sp_poly_range_walks(sp_RbVal v) {
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p)) return 0;
  sp_Range *r = (sp_Range *)v.v.p;
  return !r->nobeg && r->step == 0 && !r->fe;
}
sp_RbVal sp_dir_each_enumerator(sp_Dir *dir);
/* The walker of a generator or endless Enumerator; nil for anything else
   (the boxed select's walk, whose other receivers it renders as an Array) */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_enum_walker_of(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p) return sp_enum_walker_boxed(v);
  return sp_box_nil();
}
/* sp_poly_iter_subject, but a generator or endless Enumerator as its walker
   (the boxed map's walk, which reads its elements by sp_poly_iter_elem) */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_iter_subject_w(sp_RbVal v) {
  if (sp_poly_io_lines_p(v)) return sp_enum_walker_boxed(sp_poly_io_as_lines(v));
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p) {
    sp_RbVal w = sp_enum_walker_boxed(v);
    if (w.tag != SP_TAG_NIL) return w;
  }
  return sp_poly_iter_subject(v);
}
sp_RbVal sp_srange_endless_walker(sp_RbVal box);
sp_RbVal sp_poly_iter_walk(sp_RbVal v);
void sp_poly_iter_check(sp_RbVal v, const char *m);
/* Dir is streamed by the block walk of `each` (codegen emits this check
   for that walk only); the blockless constructor is unchanged. */
static SP_O0_INLINE void sp_poly_block_iter_check(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_DIR && v.v.p)
    return;
  sp_poly_iter_check(v, m);
}
/* What `for x in v` walks for a boxed v: its items as an Array, but an
   Integer Range itself, read by index (sp_poly_range_walks). A
   Range that cannot be walked (from a Float, from nil) raises as `each`
   does (sp_poly_iter_check). */
static sp_PolyArray *sp_poly_to_a_arr(sp_RbVal v);
static SP_O0_INLINE sp_RbVal sp_poly_for_subject(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE))
    sp_poly_iter_check(v, "each");
  if (sp_poly_range_walks(v)) return v;
  return sp_box_poly_array(sp_poly_to_a_arr(v));
}
/* ... the Range it walks, by value (a beginless one when it is none) ... */
static SP_INLINE sp_Range sp_poly_for_range(sp_RbVal v) {
  return sp_poly_range_walks(v) ? *(sp_Range *)v.v.p : sp_range_new_o(sp_oint_nil(), sp_oint_of(0), 0);
}
/* ... and the Array the loop reads: the items, or for the Range a chunk of
   its members that sp_poly_for_next refills */
static SP_INLINE sp_PolyArray *sp_poly_for_items(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY ? (sp_PolyArray *)v.v.p : sp_PolyArray_new();
}
/* The loop has read chunk `a` to its end: for the Range `r`, refill it with
   the next members from *base on and answer 0, the index the loop restarts
   at; -1 when there are none, or when the loop reads an Array. */
sp_int sp_poly_for_next(const sp_Range *r, sp_PolyArray *a, sp_int *base);
sp_int sp_poly_arr_len_ex_slow(sp_RbVal a);
/* sp_poly_each_elem: return the i-th element for sequential each-iteration.
   For arrays: element at index i. For hashes: the i-th insertion-order
   key-value pair as a 2-element PolyArray so |k, v| block splat works. */
sp_RbVal sp_poly_each_elem_slow(sp_RbVal a, sp_int i);
/* A boxed walk's loop (sp_poly_arr_len_ex, sp_poly_each_elem) reads its
   length and element once per step. An Array of a common kind answers here,
   inline at the loop, before the Enumerator, Range and Hash cases the
   functions above sort out; an Array is none of those. */
static inline sp_int sp_poly_arr_len_ex(sp_RbVal a) {
  if (a.tag == SP_TAG_OBJ && a.v.p) {
    if (a.cls_id == SP_BUILTIN_POLY_ARRAY) return ((sp_PolyArray *)a.v.p)->len;
    a = sp_arr_res(a);
    if (a.cls_id == SP_BUILTIN_INT_ARRAY) return ((sp_IntArray *)a.v.p)->len;
    if (a.cls_id == SP_BUILTIN_FLT_ARRAY) return ((sp_FloatArray *)a.v.p)->len;
  }
  return sp_poly_arr_len_ex_slow(a);
}
static inline sp_RbVal sp_poly_each_elem(sp_RbVal a, sp_int i) {
  if (a.tag == SP_TAG_OBJ && a.v.p) {
    if (a.cls_id == SP_BUILTIN_POLY_ARRAY) {
      sp_PolyArray *ar = (sp_PolyArray *)a.v.p;
      return i >= 0 && i < ar->len ? ar->data[i] : sp_box_nil();
    }
    a = sp_arr_res(a);
    if (a.cls_id == SP_BUILTIN_INT_ARRAY) return sp_IntArray_box_elem((sp_IntArray *)a.v.p, i);
    if (a.cls_id == SP_BUILTIN_FLT_ARRAY) return sp_FloatArray_box_elem((sp_FloatArray *)a.v.p, i);
  }
  return sp_poly_each_elem_slow(a, i);
}
/* Array#zip with no arguments: each element alone in a one-element array
   ([1, 2].zip -> [[1], [2]]), the degenerate case of zipping nothing (#3612). */
sp_PolyArray *sp_poly_zip_none(sp_RbVal a);
/* `f[a, b]` where f is a Proc: Proc#[] IS #call, and its arguments are whatever
   the proc takes. Read as the two-integer slice it looks like, an Array operand
   raised TypeError before any dispatch could happen (#4333). Only a pair of
   Integers can be a slice, so the emitter sends anything else here; everything
   that is not a callable delegates to sp_poly_slice, which keeps the bound
   Method arm it already had. */
static sp_RbVal sp_poly_callable_call(sp_RbVal v, sp_int n, const sp_int *args);
sp_RbVal sp_poly_slice_or_call(sp_RbVal v, sp_RbVal a, sp_RbVal b);
/* `a.zip(*xs)` and `a.product(*xs)`: the splat spreads across the ARGUMENT
   LIST, one operand per element, and its length is only known at run time --
   which is why the emitters, whose arms read a splat as a single operand,
   refused these shapes rather than answer wrongly (#4322, #4323). `ops` holds
   the spread operand list; the receiver is not in it. */
sp_PolyArray *sp_poly_zip_n(sp_RbVal a, sp_PolyArray *ops);
sp_PolyArray *sp_poly_set_operand(sp_RbVal v);   /* fwd */
sp_PolyArray *sp_poly_product_n(sp_RbVal a, sp_PolyArray *ops);
/* Kernel#warn's per-message rendering: an Array contributes one line per
   element (recursively, so a nested array flattens and an empty one
   contributes nothing); anything else is its to_s on a line of its own. A
   message that already ends in a newline does not get a second one. */
void sp_poly_warn_line(sp_RbVal v, sp_File *f);
/* warn(uplevel: n)'s frames (lib/sp_poly_cold.c): a call's site is its
   frames' "file:line: warning: " texts, innermost first, and where the
   count goes past them (1 the frame of the def the call is in, 2 the end
   of the program, 0 unknown) */
typedef struct { int n, tail; const char *const *locs; } sp_upl_site;
int sp_upl_call(const sp_upl_site *s, int id);
void sp_upl_drop(int *mark);
int sp_upl_enter(int id);
void sp_upl_leave(int *mark);
const char *sp_upl_prefix(sp_int up);
const char *sp_upl_warn_text(const char *prefix, sp_RbVal msgs);
void sp_upl_warn_write(const char *t, sp_File *f);
/* The same lines as one String, for a $stderr that holds a StringIO. */
const char *sp_poly_warn_text(sp_RbVal v);
/* The handle a boxed $stderr writes to: the IO it holds, else (never
   assigned, NULL) the standard one. */
static SP_O0_INLINE sp_File *sp_poly_warn_fp(sp_RbVal io) {
  if (io.tag == SP_TAG_OBJ && io.cls_id == SP_BUILTIN_IO && io.v.p) return (sp_File *)io.v.p;
  return NULL;
}

sp_RbVal sp_poly_index_poly(sp_RbVal recv, sp_RbVal idx);
sp_bool sp_poly_has_key(sp_RbVal recv, sp_RbVal key);
/* A braceless String-keyed hash argument reaching a parameter the analysis
   typed as a concrete Hash[String, Integer] / Hash[String, String]: the
   dispatch collects such a hash as a PolyPolyHash, so it is rebuilt here.
   An entry whose key or value is not of the parameter's kind is a TypeError. */
sp_StrIntHash *sp_StrIntHash_from_poly_hash(sp_PolyPolyHash *src);
sp_StrStrHash *sp_StrStrHash_from_poly_hash(sp_PolyPolyHash *src);
sp_IntIntHash *sp_IntIntHash_from_poly_hash(sp_PolyPolyHash *src);
sp_IntStrHash *sp_IntStrHash_from_poly_hash(sp_PolyPolyHash *src);
/* A boxed hash entering a slot of a CONCRETE variant. The variants are
   separate C structs, so the pointer cast that served here reinterpreted one
   as another: a Hash[String, String] read as a Hash[String, poly] kept its
   KEYS -- both are str-keyed, and the key array lines up -- while every VALUE
   read as the zero of some other type, silently (#3998). The matching variant
   is still the pointer itself, so a hash that is already right keeps its
   identity and its mutations; only a mismatch pays for a rebuild. */
static SP_O0_INLINE sp_StrPolyHash *sp_poly_as_str_poly_hash(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_POLY_HASH) return (sp_StrPolyHash *)v.v.p;
  if (v.tag == SP_TAG_NIL || !sp_poly_is_hash_kind(v.cls_id)) return (sp_StrPolyHash *)0;
  return sp_StrPolyHash_from_poly(v);
}
static SP_O0_INLINE sp_SymPolyHash *sp_poly_as_sym_poly_hash(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_SYM_POLY_HASH) return (sp_SymPolyHash *)v.v.p;
  if (v.tag == SP_TAG_NIL || !sp_poly_is_hash_kind(v.cls_id)) return (sp_SymPolyHash *)0;
  return sp_SymPolyHash_from_poly(v);
}
static SP_O0_INLINE sp_PolyPolyHash *sp_poly_as_poly_poly_hash(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_POLY_HASH) return (sp_PolyPolyHash *)v.v.p;
  if (v.tag == SP_TAG_NIL || !sp_poly_is_hash_kind(v.cls_id)) return (sp_PolyPolyHash *)0;
  return sp_PolyPolyHash_from_poly(v);
}
/* ...and the scalar-valued variants: the variant itself is the pointer, and
   a box of another Hash is rebuilt, raising TypeError for an entry the
   variant cannot hold. Cast as they were, an empty `{}` boxed as a
   PolyPolyHash was read as a StrStrHash and its first `each` read garbage. */
static SP_UNUSED sp_StrStrHash *sp_poly_as_str_str_hash(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_STR_HASH) return (sp_StrStrHash *)v.v.p;
  if (v.tag == SP_TAG_NIL || !sp_poly_is_hash_kind(v.cls_id)) return (sp_StrStrHash *)0;
  return sp_StrStrHash_from_poly_hash(sp_poly_as_poly_poly_hash(v));
}
static SP_UNUSED sp_StrIntHash *sp_poly_as_str_int_hash(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_INT_HASH) return (sp_StrIntHash *)v.v.p;
  if (v.tag == SP_TAG_NIL || !sp_poly_is_hash_kind(v.cls_id)) return (sp_StrIntHash *)0;
  return sp_StrIntHash_from_poly_hash(sp_poly_as_poly_poly_hash(v));
}
static SP_UNUSED sp_IntIntHash *sp_poly_as_int_int_hash(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_INT_INT_HASH) return (sp_IntIntHash *)v.v.p;
  if (v.tag == SP_TAG_NIL || !sp_poly_is_hash_kind(v.cls_id)) return (sp_IntIntHash *)0;
  return sp_IntIntHash_from_poly_hash(sp_poly_as_poly_poly_hash(v));
}
static SP_UNUSED sp_IntStrHash *sp_poly_as_int_str_hash(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_INT_STR_HASH) return (sp_IntStrHash *)v.v.p;
  if (v.tag == SP_TAG_NIL || !sp_poly_is_hash_kind(v.cls_id)) return (sp_IntStrHash *)0;
  return sp_IntStrHash_from_poly_hash(sp_poly_as_poly_poly_hash(v));
}

/* A boxed array entering a slot of a CONCRETE element kind. Exactly the defect
   the hash variants above had, and it outlived the fix for them: the kinds are
   separate C structs, so the pointer cast that served here read a PolyArray's
   header as an IntArray's and the caller printed memory rather than elements.
   Reachable through an --rbs seed -- `-> Array[Integer]` on a body whose
   element inferred `Integer?` -- where the seed's tag assertion passes, because
   the value IS an Array, and only the ELEMENT kind differs (#4424).
   A matching kind is still the pointer itself, so an array that is already
   right keeps its identity and its mutations; only a mismatch pays for a
   rebuild. A nil element takes the slot's own nil, which is what a nullable
   int or float becomes everywhere else it meets a concrete slot. */
/* Array#fill keeps its nil/default and boxed-Range rules, but every
   other offset follows the implicit Integer protocol. Check Float before
   narrowing: an out-of-range length must never reach the growth loop. */
sp_oint sp_array_fill_offset_arg(sp_RbVal v, int range_alone);
/* fill(value, range): the span as CRuby's rb_range_beg_len reads it for
   fill. Each end goes through to_int (sp_range_ix); a begin before the
   start is a RangeError, an end past the length grows the Array, and a
   span reaching past the largest Array is CRuby's ArgumentError: an
   inclusive end of the largest Integer too, since CRuby 4.0.10 (its
   end + 1 wrapped to an empty span before). *n, the Array's length on entry, becomes the exclusive
   end, and the start is returned. */
sp_int sp_array_fill_range(sp_Range r0, sp_int *n);
/* ...and over a Float Range ((1.5..2), (0.5...)): each written end through
   to_int, the begin's RangeError naming the Range as written */
static SP_O0_INLINE SP_UNUSED sp_int sp_array_fill_frange(sp_FloatRange f, sp_int *n) {
  sp_oint b = (f.omitted & SP_FRANGE_NO_BEGIN) ? sp_oint_nil() : sp_oint_of(sp_float_arg_i(f.first));
  sp_oint e = (f.omitted & SP_FRANGE_NO_END) ? sp_oint_nil() : sp_oint_of(sp_float_arg_i(f.last));
  if (!b.nil && b.v < -*n) sp_raise_cls("RangeError", sp_sprintf("%s out of range", sp_frange_inspect(f)));
  return sp_array_fill_range(sp_range_new_o(b, e, f.excl), n);
}
/* fill(value, x) with x boxed: a Range is the span (sp_array_fill_range);
   anything else is a start filled through to *n. */
static SP_O0_INLINE SP_UNUSED sp_int sp_array_fill_span(sp_RbVal v, sp_int *n) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p)
    return sp_array_fill_range(*(sp_Range *)v.v.p, n);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p)
    return sp_array_fill_frange(*(sp_FloatRange *)v.v.p, n);
  sp_oint o = sp_array_fill_offset_arg(v, 0);
  return o.nil ? 0 : o.v;
}
/* An Array's offset in fetch and values_at, as CRuby's NUM2LONG reads it:
   sp_poly_arg_int_chk, with Array#fill's check for a Float or a Bignum past a
   word in front of it (a NaN converted to the smallest Integer). The smallest
   Integer is an offset like any other: boxed, its tag says it is no nil, and
   held as a Bignum it still fits the word. Out of an int slot it arrives as
   nil, so nil stays the offset 0 it was where no raise tells the two apart:
   on an empty Array (n is the Array's length). */
static SP_INLINE sp_int sp_poly_ary_offset(sp_RbVal v, sp_int n) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  if (v.tag == SP_TAG_NIL && n == 0) return 0;
  if (v.tag == SP_TAG_BIGINT && sp_bigint_bit_length((sp_Bigint *)v.v.p) < (sp_int)(sizeof(sp_int) * 8))
    return (sp_int)sp_bigint_to_int((sp_Bigint *)v.v.p);
  /* a Float or Bignum offset is never nil: its value, or the helper's raise */
  return (v.tag == SP_TAG_FLT || v.tag == SP_TAG_BIGINT) ? sp_oint_arg(sp_array_fill_offset_arg(v, 0))
                                                         : sp_poly_arg_int_chk_slow(v);
}
sp_IntArray *sp_poly_as_int_array(sp_RbVal v);
sp_FloatArray *sp_poly_as_float_array(sp_RbVal v);
/* A boxed value read as a pointer array of the given kind (#4486): a pointer
   array already of that kind is itself (by reference, as the box was); any
   other array is copied element by element, each checked against the kind
   the way a store would be; nil is NULL and anything else is TypeError. */
sp_PtrArray *sp_poly_as_ptr_array(sp_RbVal v, int kind, int cls);
sp_StrArray *sp_poly_as_str_array(sp_RbVal v);

/* Exception#set_backtrace's argument when it is a typed Array of Strings:
   such an Array can still hold nil (a NULL element, e.g. the gap from
   `a[3] = "x"`), and nil is not a String, so that is CRuby's TypeError */
static SP_O0_INLINE sp_StrArray *sp_exc_backtrace_strs(sp_StrArray *sa) {
  if (sa) for (sp_int i = 0; i < sp_StrArray_length(sa); i++)
    if (!sp_StrArray_get_e(sa, i)) sp_raise_cls("TypeError", "backtrace must be an Array of String or an Array of Thread::Backtrace::Location");
  return sa;
}

/* Exception#set_backtrace's argument: nil, a String (a one-line
   backtrace) or an Array of Strings; anything else is CRuby's TypeError */
sp_StrArray *sp_exc_backtrace_arg(sp_RbVal v);

/* poly_arr_get/set for PolyPolyHash with integer index key. */
/* multi-assign element read: `a, b = v` destructures only when the boxed
   value is an Array (Ruby's to_ary semantics); any other runtime kind is a
   scalar -- the first target takes the whole value, the rest nil-fill.
   sp_poly_arr_get_hash is NOT that (Integer#[i] reads a bit, String#[i] a
   char, Hash#[i] a lookup). */
/* The count a multiple assignment destructures a boxed source into: an
   array's length, and one for anything else, which stands for itself (nil
   included: `*d = nil` is `[nil]`, the to_ary protocol, not nil.to_a) --
   `*a, b = x` with a boxed Integer x is `a = [], b = x`. sp_poly_arr_len
   answered 0 for the scalar (and a Hash's pair count), so a leading splat
   dropped the value on the floor and every post-splat target read nil. */
static SP_O0_INLINE sp_int sp_poly_massign_len(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ) switch (v.cls_id) {
    case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_SYM_ARRAY:
    case SP_BUILTIN_STR_ARRAY: case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_PTR_ARRAY:
      return sp_poly_arr_len(v);
    default: break;
  }
  return 1;
}
static SP_O0_INLINE sp_RbVal sp_poly_massign_get(sp_RbVal v, sp_int i) {
  if (v.tag == SP_TAG_OBJ) switch (v.cls_id) {
    case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_SYM_ARRAY:
    case SP_BUILTIN_STR_ARRAY: case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_PTR_ARRAY:
      return sp_poly_arr_get(v, i);
    default: break;
  }
  return i == 0 ? v : sp_box_nil();
}
/* The poly array is the common receiver here (an element read out of a
   container, a destructured pair), and reaching it through a call cost more
   than the read itself: keeping only that arm inline and pushing every other
   receiver kind out of line is worth 4% on optcarrot, whose inner loops index
   poly arrays per pixel. The cold half carries the arms this path never wants
   -- Struct member order, Integer bit, String character, the hash kinds. */
sp_RbVal sp_poly_arr_get_hash_cold(sp_RbVal a, sp_int i);

/* The same read for a receiver analyze has proved holds only a poly array or
   nil: no hash, string or Struct arm can be reached, so the cls_id test and the
   cold call behind it are dead. The nil case still has to answer nil, which is
   what the null check does. */
sp_RbVal sp_poly_arr_get_aon_cold(sp_RbVal a, sp_int i);
static SP_INLINE sp_RbVal sp_poly_arr_get_aon(sp_RbVal a, sp_int i) {
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_POLY_ARRAY) {
    sp_PolyArray *ar = (sp_PolyArray *)a.v.p;
    if (!ar) return sp_box_nil();
    sp_int k = i < 0 ? ar->len + i : i;
    if (k < 0 || k >= ar->len) return sp_box_nil();
    return ar->data[k];
  }
  return sp_poly_arr_get_aon_cold(a, i);
}
/* A typed array boxed into a poly slot -- `h["k"] = [7, 8, 9]` stores an
   sp_IntArray -- has a different layout, and reading it as an sp_PolyArray
   answered nil for every index (#3542). That arm belongs out of line for the
   same reason sp_poly_arr_get_hash's does: it is the rare receiver, and
   inlining it grows every hot index site by the whole element-kind switch. */
sp_RbVal sp_poly_arr_get_aon_cold(sp_RbVal a, sp_int i);
static SP_INLINE sp_RbVal sp_poly_arr_get_hash(sp_RbVal a, sp_int i) {
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_POLY_ARRAY) {
    sp_PolyArray *ar = (sp_PolyArray *)a.v.p;
    if (!ar) return sp_box_nil();
    sp_int k = i < 0 ? ar->len + i : i;
    if (k < 0 || k >= ar->len) return sp_box_nil();
    return ar->data[k];
  }
  return sp_poly_arr_get_hash_cold(a, i);
}

sp_RbVal sp_poly_arr_get_hash_cold(sp_RbVal a, sp_int i);
/* dig chain step: containers index, nil short-circuits, anything else (an
   Integer/String/... intermediate with keys remaining) is CRuby's TypeError
   "<Class> does not have #dig method" (#2983). */
static SP_O0_INLINE sp_RbVal sp_poly_dig_step(sp_RbVal a, sp_int i) { a = sp_arr_res(a);
  if (a.tag == SP_TAG_NIL) return sp_box_nil();
  if (a.tag == SP_TAG_OBJ && a.v.p &&
      (sp_poly_is_array_kind(a.cls_id) || sp_poly_is_hash_kind(a.cls_id)))
    return sp_poly_arr_get_hash(a, i);
  sp_raise_cls("TypeError",
               sp_sprintf("%s does not have #dig method", sp_poly_class_name(a)));
  return sp_box_nil();
}
/* The same step with a boxed key, so a Struct member can be named as well as
   offset: a Struct read out of a container is diggable in CRuby and was being
   refused, and a String/Symbol key reached the offset slot as a pointer
   (#3574/#3575). */
sp_RbVal sp_poly_index_poly(sp_RbVal recv, sp_RbVal idx);
/* A dig into an Array always converts its key as an Integer index, even
   when the Array and key reached this step through boxed containers. */
int sp_poly_struct_member(sp_RbVal recv, sp_RbVal idx, int dig, sp_RbVal *out);
void sp_struct_key_miss(sp_RbVal key, sp_int nmembers, int dig);
sp_RbVal sp_struct_key_off(sp_RbVal key);
static SP_O0_INLINE sp_RbVal sp_poly_dig_index(sp_RbVal recv, sp_RbVal key) { recv = sp_arr_res(recv);
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id)) {
    SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(key);
    return sp_poly_arr_get(recv, sp_poly_arg_int_chk(key));
  }
  /* a Struct's miss is nil for #dig, where #[] raises */
  { sp_RbVal r; if (sp_poly_struct_member(recv, key, 1, &r)) return r; }
  return sp_poly_index_poly(recv, key);
}
/* A dig step that lands on a program object whose class defines #dig hands
   it the keys left, and its answer is the dig's (CRuby's rb_obj_dig). */
static inline int sp_poly_user_dig(sp_RbVal v, sp_int n, const sp_RbVal *keys, sp_RbVal *out) {
  if (!sp_obj_dig_fn || !sp_poly_is_user_obj(v) || !v.v.p) return 0;
  int found = 0;
  sp_RbVal r = sp_obj_dig_fn(v, n, keys, &found);
  if (found) *out = r;
  return found;
}
/* ...and a step past the receiver, which may also land on an instance of
   a Hash or Array subclass of the program's, boxed as its builtin
   (sp_bsub_cls_fn). (The receiver itself is not asked: a subclass's own
   dig that calls super reaches the walk with itself as the receiver.) */
static inline int sp_poly_user_dig_step(sp_RbVal v, sp_int n, const sp_RbVal *keys, sp_RbVal *out) {
  if (sp_obj_dig_fn && v.tag == SP_TAG_OBJ && v.v.p && v.cls_id < 0 && sp_bsub_cls_fn && sp_bsub_cls_fn(v) >= 0) {
    int found = 0;
    sp_RbVal r = sp_obj_dig_fn(v, n, keys, &found);
    if (found) *out = r;
    return found;
  }
  return sp_poly_user_dig(v, n, keys, out);
}
/* (the last step of a walk: one key left) */
sp_RbVal sp_poly_dig_step_key(sp_RbVal a, sp_RbVal k);
/* dig(*keys): the key list is a runtime array, so walk it one step at a time.
   A nil at any step stops, as CRuby's #dig does. */
sp_RbVal sp_poly_index_poly(sp_RbVal recv, sp_RbVal idx);
static int sp_poly_diggable(sp_RbVal v);   /* defined below */
static int sp_poly_dig_recv_ok(sp_RbVal v);   /* defined below */
sp_RbVal sp_poly_dig_n(sp_RbVal recv, sp_int n, const sp_RbVal *keys);
static SP_O0_INLINE sp_RbVal sp_poly_dig_list(sp_RbVal recv, sp_PolyArray *keys) {
  if (!keys) return sp_box_nil();
  SP_GC_ROOT(keys);
  /* The shared walk raises the call's NoMethodError, with the keys as its
     args, for a receiver that cannot be dug (nil answered nil). It also
     checks runtime arity and intermediate receivers, and roots the values
     across each step. */
  return sp_poly_dig_n(recv, keys->len, keys->data);
}
/* A boxed index of an Array or a String that is a Float Range is the
   Integer Range of its to_int ends (sp_frange_ix); any other is itself. */
static SP_INLINE sp_bool sp_poly_is_frange(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_frange_ix(sp_RbVal v) {
  return sp_poly_is_frange(v) ? sp_box_range(sp_frange_ix(*(sp_FloatRange *)v.v.p)) : v;
}
/* poly[poly_key]: dispatch on key tag at runtime. */
sp_RbVal sp_poly_index_poly(sp_RbVal recv, sp_RbVal idx);

/* Presence check for a Hash reached through a poly value, keyed by a poly key.
   The dispatch mirrors sp_poly_index_poly's storage kinds so `fetch` can tell a
   present key (return the value) from an absent one (default / KeyError) --
   sp_poly_index_poly alone returns nil on a miss, indistinguishable from a key
   legitimately mapped to nil. A key whose tag does not match the storage's key
   kind can never be present, so it reports FALSE. */
sp_bool sp_poly_has_key(sp_RbVal recv, sp_RbVal key);
static SP_O0_INLINE sp_RbVal sp_fmt_hash_fetch(sp_RbVal h, sp_sym k, const char *nm) {
  SP_GC_ROOT_RBVAL(h);
  sp_RbVal value;
  if (sp_fmt_hash_lookup(h, k, &value)) return value;
  const char *message = sp_sprintf("key%s not found", nm);
  sp_exc_stage_recv(h);
  sp_exc_stage_key(sp_box_sym(k));
  sp_raise_cls("KeyError", message);
}

/* Kind-dispatching `delete`, `dig` and `values_at` for a poly receiver. Each
   name is one a user class can own, and owning it replaces the whole dispatch
   with that class's arms -- a Hash or Array arriving at the same call then
   matched nothing and raised NoMethodError naming its own class. The receiver
   answers for itself here instead. */
sp_RbVal sp_poly_delete_key(sp_RbVal recv, sp_RbVal key);
/* A boxed String-keyed Hash uses the same byte-exact removal as a typed one. */
static SP_O0_INLINE sp_RbVal sp_poly_delete_key_bytes(sp_RbVal recv, sp_RbVal key) {
  if (recv.tag != SP_TAG_OBJ || recv.cls_id != SP_BUILTIN_STR_POLY_HASH)
    return sp_poly_delete_key(recv, key);
  sp_poly_hash_check_mutable(recv);
  if (!sp_rbval_is_string(key)) return sp_box_nil();
  const char *bytes = sp_rbval_string_bytes(key);
  if (!bytes) return sp_box_nil();
  return sp_StrPolyHash_delete_value((sp_StrPolyHash *)recv.v.p, bytes);
}
/* The kinds Ruby's #dig walks through: Array, Hash, Struct and anything the
   runtime models as one of those. A String or a number has no #dig. */
static SP_O0_INLINE int sp_poly_diggable(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ) return 0;
  if (v.cls_id >= 0 && sp_obj_is_data_fn && sp_obj_is_data_fn(v.cls_id))
    return 0;              /* Data defines no #dig (Struct does) (#3919) */
  return sp_poly_is_hash_kind(v.cls_id) || sp_poly_is_array_kind(v.cls_id) ||
         v.cls_id >= 0;   /* a user object: its own #dig answers, or NoMethodError does */
}
/* Has boxed `v` a #dig the builtin walk answers, as the receiver of the
   call? sp_poly_diggable's answer, but a program object must be a Struct:
   one whose class defines dig is routed to it before the walk
   (poly_name_user_claimed), and any other has no #dig. The member-array
   dispatch, installed wherever a Struct meets a boxed dig, tells a Struct by
   answering one. */
static SP_O0_INLINE int sp_poly_dig_recv_ok(sp_RbVal v) {
  if (!sp_poly_diggable(v)) return 0;
  if (v.cls_id < 0) return 1;
  return sp_obj_struct_values_fn && sp_obj_struct_values_fn(v).tag != SP_TAG_NIL;
}
sp_RbVal sp_poly_dig_n(sp_RbVal recv, sp_int n, const sp_RbVal *keys);
/* The rest of a dig from the value a step answered: nil ends it, a container
   or a Struct goes on, a program object with its own #dig takes the keys
   left, and anything else is CRuby's TypeError. */
sp_RbVal sp_poly_dig_from(sp_RbVal cur, sp_int n, const sp_RbVal *keys);
sp_RbVal sp_poly_arr_values_at(sp_RbVal v, sp_PolyArray *idx);
sp_RbVal sp_poly_values_at_n(sp_RbVal recv, sp_int n, const sp_RbVal *keys);

/* Kind-dispatching `fetch` for a poly receiver. The emitted switch enumerates
   the receiver kinds someone thought to add, so a receiver of any other kind
   reached no arm and raised NoMethodError naming Hash. Here the receiver
   answers for itself: a Hash misses into the caller's default or a KeyError,
   an Array into the default or an IndexError, and anything with no `fetch`
   still says so. `has_dflt` separates `fetch(k)` from `fetch(k, nil)`, which
   are different calls. */
sp_RbVal sp_poly_fetch(sp_RbVal recv, sp_RbVal key, int has_dflt, sp_RbVal dflt);

/* thread_variable_get / thread_variable_set / thread_variable? on a value
   known at run time only: a Thread's, else CRuby's NoMethodError */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_tls(sp_RbVal v, const char *name, sp_RbVal key, int has_val, sp_RbVal val) {
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD && v.v.p)) sp_raise_nomethod(sp_nomethod_msg(name, v));
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(key); SP_GC_ROOT_RBVAL(val);
  sp_thread *t = (sp_thread *)v.v.p;
  sp_sym k = sp_thread_local_key(key);
  if (has_val) { sp_Thread_tvar_set(t, k, val); return val; }
  if (name[strlen(name) - 1] == '?') return sp_box_bool(sp_Thread_tvar_key(t, k));
  return sp_Thread_tvar_get(t, k);
}
/* Thread#fetch(key[, default]): the fiber-local, the default where the key
   is not set, else CRuby's KeyError */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_Thread_tls_fetch(sp_thread *t, sp_RbVal key, int has_dflt, sp_RbVal dflt) {
  SP_GC_ROOT(t); SP_GC_ROOT_RBVAL(key); SP_GC_ROOT_RBVAL(dflt);
  sp_sym k = sp_thread_local_key(key);
  if (sp_Thread_tls_key(t, k)) return sp_Thread_tls_get(t, k);
  if (has_dflt) return dflt;
  sp_exc_stage_recv(sp_box_obj(t, SP_BUILTIN_THREAD));
  sp_raise_key_not_found_whole(key);
  return sp_box_nil();
}
/* Integer-returning counterpart of sp_poly_index_poly for `poly[int]` where
   the poly element holds an int-returning callable/container -- a bound
   method (called with the int arg, int ABI) or an int array. Used when
   inference proves the double index `@table[i][j]` yields an int (a method
   dispatch table). Falls back to coercing the generic poly result. */
/* frozen? on a poly value: scalars (int/float/sym/bool/nil/bigint) are always
   frozen in Ruby; a string checks its frozen flag; a heap object checks its GC
   header bit. Used when a receiver widened to poly under promote. */
/* Object#dup / #clone on a boxed value. A plain user object (cls_id >= 0)
   or a bare Object (SP_BUILTIN_OBJECT) shallow-copies through its GC header
   (fresh allocation, payload memcpy: ivars copy as references, matching the
   typed dup arm). Containers and value tags return as-is -- their memcpy
   would alias the backing store (and double-free through the finalizer);
   they keep their dedicated copy paths. clone preserves the frozen bit. */
sp_PolyPolyHash*sp_PolyPolyHash_dup(sp_PolyPolyHash*h);  /* fwd */
/* The generated unit keeps this hook static, so a hook no code sets folds away; lib/sp_poly_cold.c
   reads sp_user_init_copy_hook_lib, which SP_INSTALL_HOOK sets beside it.
   It takes the copy, the original, and whether the copy is a clone (which
   runs the program's initialize_clone, where dup runs its initialize_dup). */
#ifdef SPINEL_EXT_HOST
extern void (*sp_user_init_copy_hook_lib)(sp_RbVal, sp_RbVal, int);
#define sp_user_init_copy_hook sp_user_init_copy_hook_lib
#else
static void (*sp_user_init_copy_hook)(sp_RbVal, sp_RbVal, int) = NULL;
extern void (*sp_user_init_copy_hook_lib)(sp_RbVal, sp_RbVal, int);
#endif
/* dup / clone (keep_frozen) of a builtin subclass instance boxed as its
   builtin (#7449): the program's own copy of its class, with the class's
   initialize_copy; *handled stays FALSE for anything else. NULL in a
   program with no such class. sp_poly_dup (lib/sp_poly_cold.c) reads
   sp_bsub_dup_hook_lib, which SP_INSTALL_HOOK sets beside the static. */
#ifdef SPINEL_EXT_HOST
extern sp_RbVal (*sp_bsub_dup_hook_lib)(sp_RbVal, int, sp_bool *);
#define sp_bsub_dup_hook sp_bsub_dup_hook_lib
#else
static sp_RbVal (*sp_bsub_dup_hook)(sp_RbVal, int, sp_bool *) = NULL;
extern sp_RbVal (*sp_bsub_dup_hook_lib)(sp_RbVal, int, sp_bool *);
#endif
sp_RbVal sp_poly_dup(sp_RbVal v, int keep_frozen);
/* sp_poly_dup that says whether the copy is a clone apart from keeping the
   frozen state: clone(freeze: false) keeps none and is a clone all the same
   (sp_poly_dup's keep_frozen is clone's) */
sp_RbVal sp_poly_copy(sp_RbVal v, int keep_frozen, int clone);
sp_queue *sp_Queue_copy_error(sp_queue *q); /* Queue copy hooks are undefined */
/* clone(freeze: ...) on a boxed value. An immutable immediate (nil/bool/int/
   float/sym/bigint) can't be unfrozen, so `freeze: false` raises ArgumentError
   like CRuby; `freeze: true`/nil returns it (already frozen). A mutable value
   copies, keeping the frozen flag only when freeze isn't explicitly false.
   fz: 0 = false, 1 = true, -1 = nil/default (#3033). */
static inline sp_RbVal sp_poly_freeze(sp_RbVal v);  /* fwd */
/* Is v of a class with a freeze of its own (String, Array, Hash, Module, Thread::Queue), ahead of a reopened
   Object#freeze? */
static inline int sp_poly_freeze_own_p(sp_RbVal v) {
  return sp_rbval_is_string(v) || v.tag == SP_TAG_CLASS ||
         (v.tag == SP_TAG_OBJ && (sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) || v.cls_id == SP_BUILTIN_QUEUE));
}
static inline sp_RbVal sp_poly_clone_freeze(sp_RbVal v, int fz) {
  int immutable = v.tag != SP_TAG_OBJ && v.tag != SP_TAG_CLASS;
  if (immutable) {
    if (fz == 0)
      sp_raise_cls("ArgumentError", sp_sprintf("can't unfreeze %s", sp_poly_class_name(v)));
    return v;
  }
  /* (the copy hook reads the keyword from clone: 2 true, 3 false, 1 none) */
  sp_RbVal r = sp_poly_copy(v, fz != 0, fz == 1 ? 2 : fz == 0 ? 3 : 1);
  if (fz == 1) return sp_poly_freeze(r);
  return r;
}
/* Object#freeze on a boxed value: heap objects flip the GC-header bit
   (sp_gc_is_frozen reports it back), heap strings flip the string marker,
   every immutable tag (int/float/sym/nil/bool/...) is already frozen. */
const char *sp_Queue_class_name(sp_queue *q);   /* lib/sp_sched.c: "Thread::Queue" or "Thread::SizedQueue" */
static inline sp_RbVal sp_poly_freeze(sp_RbVal v) { v = sp_arr_res(v);
  if (sp_rbval_is_string(v)) {
    sp_String_freeze((sp_String *)v.v.p);
    return v;
  }
  /* a Class or Module flips its per-class flag, as the typed Class#freeze
     does; the boxed value carries the class id */
  if (v.tag == SP_TAG_CLASS) {
    sp_class_freeze_id(v.cls_id);
    return v;
  }
  if (v.tag == SP_TAG_OBJ) {
    /* (a Queue refuses to freeze, as the typed call raises: CRuby's
       TypeError, and the queue stays as it was) */
    if (v.v.p && v.cls_id == SP_BUILTIN_QUEUE) sp_raise_cannot_freeze(sp_Queue_class_name((sp_queue *)v.v.p), v.v.p);
    /* (a Regexp is the regexp engine's own allocation, with no GC header to
       mark, and frozen already, as the typed Regexp#frozen? answers) */
    if (v.cls_id == SP_BUILTIN_REGEX) return v;
    sp_gc_freeze(v.v.p);
    /* the array mutators test the array's own field, not the header bit, so
       a boxed array frozen here went on taking pushes (found under #4486) */
    if (v.v.p) switch (v.cls_id) {
      case SP_BUILTIN_RANGE: case SP_BUILTIN_FLOAT_RANGE: case SP_BUILTIN_STR_RANGE:
        sp_range_freeze(v); break;
      case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_SYM_ARRAY: ((sp_IntArray *)v.v.p)->frozen = 1; break;
      case SP_BUILTIN_FLT_ARRAY:  ((sp_FloatArray *)v.v.p)->frozen = 1; break;
      case SP_BUILTIN_STR_ARRAY:  ((sp_StrArray *)v.v.p)->frozen = 1; break;
      case SP_BUILTIN_POLY_ARRAY: ((sp_PolyArray *)v.v.p)->frozen = 1; break;
      case SP_BUILTIN_PTR_ARRAY:  ((sp_PtrArray *)v.v.p)->frozen = 1; break;
      /* a Proc keeps its own field, which the typed Proc#frozen? reads */
      case SP_BUILTIN_PROC: ((sp_Proc *)v.v.p)->frozen = TRUE; break;
      default: break;
    }
  }
  return v;
}
static inline sp_bool sp_poly_frozen(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.v.p) switch (v.cls_id) {
    case SP_BUILTIN_RANGE: case SP_BUILTIN_FLOAT_RANGE: case SP_BUILTIN_STR_RANGE:
      return sp_range_frozen(v);
  }

  /* a Rational and a Complex are frozen values, as in CRuby */
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RATIONAL || v.cls_id == SP_BUILTIN_BIG_RATIONAL ||
                              v.cls_id == SP_BUILTIN_COMPLEX)) return TRUE;
  /* a Regexp has no GC header (sp_poly_freeze): frozen, as the typed Regexp#frozen? answers */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_REGEX) return TRUE;
  /* a Range is frozen, whatever its kind */
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE)) return TRUE;
  /* a Proc frozen through its typed receiver sets its own field, not the
     header bit */
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_PROC && ((sp_Proc *)v.v.p)->frozen) return TRUE;
  if (v.tag == SP_TAG_OBJ) return sp_gc_is_frozen(v.v.p) || (v.v.p && sp_poly_array_frozen(v));
  /* a Class or Module is frozen only once frozen, as the typed
     Class#frozen? reads it */
  if (v.tag == SP_TAG_CLASS) return sp_class_frozen_id(v.cls_id);
  return TRUE;
}
/* obj.extend(M) on a Hash or an Array: the object's mark is the number of M, and a call the compiler traced the
   object to asks for it (src/analyze_core_extend.c). A frozen object raises FrozenError (lib/sp_poly_cold.c). */
void sp_core_extend(sp_RbVal v, sp_int num);
sp_bool sp_core_extended(sp_RbVal v, sp_int num);
/* The instance variables of a builtin value (lib/sp_gc.c's map, which does
   not keep the value alive): an Array, a Hash, a Random, a Proc, a Thread, a
   Fiber or an exception keeps them in a symbol table of its own, made on its first
   write, the table an Object.new instance keeps. A Class value is keyed by
   its class (a class lives as long as the program), for the ivars it holds
   besides the class-level slots the program declares (emit_poly_ivar_call
   writes those). A frozen value (every immediate, a Range, anything frozen)
   raises FrozenError on a write, as in CRuby. A String is copied rather
   than shared (until #6765), and a Time is copied by value, so neither
   keeps an identity to key on and a write to one is refused when it runs.
   The answer is the key, or NULL. */
static SP_O0_INLINE const void *sp_bivar_key(sp_RbVal o) { o = sp_arr_res(o);
#ifdef SP_TU_BIVAR_USER
  /* an instance of a program class, for the names its class does not
     declare (a computed instance_variable_set, #8219) */
  if (o.tag == SP_TAG_OBJ && o.v.p && o.cls_id >= 0) return o.v.p;
#endif
  if (o.tag == SP_TAG_OBJ && o.v.p &&
      (sp_poly_is_array_kind(o.cls_id) || sp_poly_is_hash_kind(o.cls_id) || o.cls_id == SP_BUILTIN_RANDOM ||
       o.cls_id == SP_BUILTIN_PROC || o.cls_id == SP_BUILTIN_EXCEPTION || o.cls_id == SP_BUILTIN_THREAD ||
       o.cls_id == SP_BUILTIN_FIBER))
    return o.v.p;
  /* a String's shared handle (its box since 44119ab30): the one identity
     the String has, which the share walk gives a String an instance
     variable is kept on; a String boxed as bytes alone keeps none */
  if (o.tag == SP_TAG_OBJ && o.v.p && o.cls_id == SP_BUILTIN_STRBUF) return o.v.p;
  /* a class: no address, so a key no object has (lib/sp_gc.c: an
     unaligned key is never freed) */
  if (o.tag == SP_TAG_CLASS && o.cls_id != SP_CLASS_BY_NAME)
    return (const void *)(((uintptr_t)(uint32_t)o.cls_id << 4) | 2);
  if (o.tag == SP_TAG_CLASS && o.v.s)
    return (const void *)(((uintptr_t)sp_sym_intern(o.v.s) << 4) | 10);
  return NULL;
}
int sp_bivar_marker_p(sp_sym k);
sp_sym sp_bivar_marker_of(sp_sym k);
static SP_O0_INLINE int sp_bivar_keyed(sp_RbVal o) { return sp_bivar_key(o) != NULL; }
static SP_O0_INLINE sp_RbVal sp_bivar_get(sp_RbVal o, sp_sym k) {
  const void *key = sp_bivar_key(o);
  sp_ivtbl_tables_lock();
  sp_SymPolyHash *t = key ? (sp_SymPolyHash *)sp_ivtbl_get(key) : NULL;
  sp_int idx = t ? sp_SymPolyHash_find_slot(t, k) : -1;
  sp_RbVal r = idx >= 0 ? t->vals[idx] : sp_box_nil();
  sp_ivtbl_tables_unlock();
  return r;
}
static SP_O0_INLINE sp_bool sp_bivar_defined(sp_RbVal o, sp_sym k) {
  const void *key = sp_bivar_key(o);
  sp_ivtbl_tables_lock();
  sp_SymPolyHash *t = key ? (sp_SymPolyHash *)sp_ivtbl_get(key) : NULL;
  sp_bool r = t && sp_SymPolyHash_has_key(t, k);
  sp_ivtbl_tables_unlock();
  return r;
}
static SP_O0_INLINE sp_PolyArray *sp_bivar_list(sp_RbVal o) {
  const void *key = sp_bivar_key(o);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_ivtbl_tables_lock();
  sp_SymPolyHash *t = key ? (sp_SymPolyHash *)sp_ivtbl_get(key) : NULL;
  SP_GC_ROOT(t);
  for (sp_int i = 0; t && i < SP_HLEN(t); i++) if (!sp_bivar_marker_p(t->order[i])) sp_PolyArray_push(a, sp_box_sym(t->order[i]));
  sp_ivtbl_tables_unlock();
  return a;
}
/* A table's names and values, in order, as one Array [name, value, ...]:
   copied out under the tables' lock, so that an inspect, which runs the
   program's own #inspect, reads them with the lock released (a thread
   that set a name meanwhile would otherwise wait on a lock held across
   the program's code, or move the table under the walk) */
sp_PolyArray *sp_bivar_tbl_pairs(sp_SymPolyHash *t);
/* Random#inspect's ivars (sp_Random_inspect, lib/sp_random.c) */
static SP_O0_INLINE const char *sp_bivar_tbl_inspect(void *tp) {
  sp_PolyArray *pr = sp_bivar_tbl_pairs((sp_SymPolyHash *)tp); SP_GC_ROOT(pr);
  sp_String *s = sp_String_new(""); SP_GC_ROOT(s);
  for (sp_int i = 0; i + 2 < sp_PolyArray_length(pr); i += 3) {
    sp_String_append(s, i ? ", " : " ");
    sp_String_append(s, sp_sym_to_s((sp_sym)sp_PolyArray_get(pr, i).v.i));
    sp_String_append(s, "=");
    sp_String_append(s, sp_poly_inspect(sp_PolyArray_get(pr, i + 1)));
  }
  return sp_str_concat(sp_String_cstr(s), (&("\xff")[1]));
}
/* A program object's names a computed instance_variable_set put in its
   table (#8219), after its declared ivars: into instance_variables' Array,
   and into its default inspect (sep: an ivar was shown before them) */
sp_PolyArray *sp_bivar_tbl_pairs(sp_SymPolyHash *t);
static SP_O0_INLINE sp_bool sp_bivar_defined_p(const void *obj, sp_sym k) {
  sp_ivtbl_tables_lock();
  sp_SymPolyHash *t = obj ? (sp_SymPolyHash *)sp_ivtbl_get(obj) : NULL;
  sp_bool r = t && sp_SymPolyHash_has_key(t, k);
  sp_ivtbl_tables_unlock();
  return r;
}
void sp_bivar_names_into(sp_PolyArray *a, const void *obj);

int sp_bivar_marker_p(sp_sym k);
sp_sym sp_bivar_marker_of(sp_sym k);
void sp_bivar_inspect_at(sp_String *s, const void *obj, sp_int pos, int sep);
void sp_bivar_inspect_into(sp_String *s, const void *obj, int sep, sp_int npos);
/* Reflective writes to class slots and builtin map entries report
   the same frozen receiver, before changing either store. */
SP_UNUSED static SP_O0_INLINE void sp_ivar_frozen_check(sp_RbVal o) {
  if (sp_poly_frozen(o)) {
    /* rooted: the receiver's inspect allocates before the message is built */
    SP_GC_ROOT_RBVAL(o);
    const char *what = sp_str_concat((&("\xff" "can't modify frozen ")[1]), sp_poly_class_name(o));
    SP_GC_ROOT_STR(what);
    sp_raise_frozen_obj(o, what);
  }
}
/* A class checks before dispatching to its declared slot or the map. */
SP_UNUSED static SP_O0_INLINE void sp_bivar_frozen_check(sp_RbVal o) {
  if (o.tag != SP_TAG_CLASS) sp_ivar_frozen_check(o);
}
static SP_O0_INLINE sp_RbVal sp_bivar_set(sp_RbVal o, sp_sym k, sp_RbVal v) {
  sp_bivar_frozen_check(o);
  const void *key = sp_bivar_key(o);
  if (!key)
    sp_raise_cls("NotImplementedError",
                 sp_sprintf("instance_variable_set on a %s is not supported: the value keeps no identity "
                            "for the variable to live on", sp_poly_class_name(o)));
  SP_GC_ROOT_RBVAL(o); SP_GC_ROOT_RBVAL(v);
  /* a new name of a program object is placed after the declared ivars set so far (its cut), which the class's
     function counts (sp_bivar_nstatic_fn) */
  sp_int cut = -1;
  if (sp_bivar_nstatic_fn && o.tag == SP_TAG_OBJ && !sp_bivar_defined(o, k)) cut = sp_bivar_nstatic_fn(o.v.p, o.cls_id);
  /* (the table is made and written under the tables' lock: two threads
     setting two names on one object each keep theirs, #12254) */
  sp_ivtbl_tables_lock();
  sp_SymPolyHash *t = (sp_SymPolyHash *)sp_ivtbl_get(key);
  if (!t) {
    t = sp_SymPolyHash_new();
    sp_ivtbl_put(key, t);
    sp_ivtbl_inspect_fn = sp_bivar_tbl_inspect;
  }
  sp_SymPolyHash_set(t, k, v);
  if (cut >= 0) sp_SymPolyHash_set(t, sp_bivar_marker_of(k), sp_box_int(cut));
  sp_ivtbl_tables_unlock();
  return v;
}
/* Object#dup / #clone: the copy takes the original's ivars */
static SP_O0_INLINE void sp_bivar_copy(sp_RbVal from, sp_RbVal to) {
  /* objects only: a class's dup is no value Spinel makes */
  sp_SymPolyHash *t = from.tag == SP_TAG_OBJ && sp_bivar_keyed(from) ? (sp_SymPolyHash *)sp_ivtbl_get(from.v.p) : NULL;
  if (!t || to.tag != SP_TAG_OBJ || !sp_bivar_keyed(to) || from.v.p == to.v.p) return;
  if (sp_ivtbl_get(to.v.p)) return;   /* (a program object's copy took its table ahead of its copy hook, sp_poly_copy) */
  SP_GC_ROOT_RBVAL(to); SP_GC_ROOT(t);
  sp_SymPolyHash *d = sp_SymPolyHash_new(); SP_GC_ROOT(d);
  sp_ivtbl_tables_lock();
  for (sp_int i = 0; i < SP_HLEN(t); i++) sp_SymPolyHash_set(d, t->order[i], sp_SymPolyHash_get(t, t->order[i]));
  sp_ivtbl_tables_unlock();
  sp_ivtbl_put(to.v.p, d);
}
/* the same for a program object's dup / clone, by its pointer (#8219) */
SP_UNUSED static SP_O0_INLINE void sp_bivar_copy_obj(const void *from, const void *to) {
  sp_SymPolyHash *t = from ? (sp_SymPolyHash *)sp_ivtbl_get(from) : NULL;
  if (!t || !to || from == to) return;
  SP_GC_ROOT(t);
  sp_SymPolyHash *d = sp_SymPolyHash_new(); SP_GC_ROOT(d);
  sp_ivtbl_tables_lock();
  for (sp_int i = 0; i < SP_HLEN(t); i++) sp_SymPolyHash_set(d, t->order[i], sp_SymPolyHash_get(t, t->order[i]));
  sp_ivtbl_tables_unlock();
  sp_ivtbl_put(to, d);
}
/* A String's dup (clone: 1 keeps the frozen state) as a new handle, which
   takes a copy of the instance variables the program keeps on the String
   (its table is keyed by the handle). Emitted where the program keeps any
   (Compiler.bivar_table, emit_strbuf_value); a nil receiver answers NULL. */
SP_UNUSED static SP_O0_INLINE sp_String *sp_String_dup_h(sp_String *src, int clone) {
  if (!src) return NULL;
  SP_GC_ROOT(src);
  const char *bytes = sp_str_dup(sp_String_cstr(src));
  SP_GC_ROOT_STR(bytes);
  if (clone && sp_String_is_frozen(src)) bytes = sp_str_freeze_val(bytes);
  sp_String *d = sp_String_new_fresh(bytes);
  SP_GC_ROOT(d);
  sp_bivar_copy_obj(src, d);
  return d;
}
/* remove_instance_variable of a name in a program object's table (#8219):
   its value, or CRuby's NameError when the table holds no such name */
SP_UNUSED static SP_O0_INLINE sp_RbVal sp_bivar_remove_obj(const void *obj, sp_sym k) {
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  sp_ivtbl_tables_lock();
  sp_SymPolyHash *t = obj ? (sp_SymPolyHash *)sp_ivtbl_get(obj) : NULL;
  sp_int idx = t ? sp_SymPolyHash_find_slot(t, k) : -1;
  int has = idx >= 0;
  if (has) { v = t->vals[idx]; sp_SymPolyHash_delete(t, k); sp_SymPolyHash_delete(t, sp_bivar_marker_of(k)); }
  sp_ivtbl_tables_unlock();
  /* (raised with the lock released) */
  if (!has) sp_raise_cls("NameError", sp_sprintf("instance variable %s not defined", sp_sym_to_s(k)));
  return v;
}
/* remove_instance_variable of a name on a builtin value: the frozen check,
   then the removed value or NameError (sp_bivar_remove_obj) */
SP_UNUSED static SP_O0_INLINE sp_RbVal sp_bivar_remove(sp_RbVal o, sp_sym k) {
  sp_bivar_frozen_check(o);
  return sp_bivar_remove_obj(sp_bivar_key(o), k);
}
/* Exception#exception(msg)'s copy (sp_exc_exception), through
   sp_exc_bivar_copy_fn once the program can write a builtin value's ivar */
SP_UNUSED static SP_O0_INLINE void sp_exc_bivar_copy(void *from, void *to) {
  sp_bivar_copy(sp_box_obj(from, SP_BUILTIN_EXCEPTION), sp_box_obj(to, SP_BUILTIN_EXCEPTION));
}/* eql? for a poly value: like == but without cross-kind numeric coercion, so
   1.eql?(1.0) is false while 1 == 1.0 is true. Every other type answers as ==.
   Backs the universal `x.should.eql?(y)` matcher on a poly receiver. */
sp_bool sp_poly_eql(sp_RbVal a, sp_RbVal b);
/* CRuby's rb_eql(a, b), which its uniq and set operations ask: a is b, or
   a.eql?(b), the receiver deciding. It is stricter than sp_poly_eql, which
   the other eql? callers keep: an Integer, a Rational, a Float and a Complex
   are eql? only to their own class with equal parts (Rational(1, 1) is not
   eql? to 1, nor Complex(1, 0) to Complex(1.0, 0)); a program object answers
   its own eql? for any argument, through the operator table, and is
   otherwise eql? only to itself, never through ==; an Exception, an IO or a
   Process::Status is eql? only to itself. Containers compare their members
   the same way, and a pair they are already inside answers true, as
   sp_poly_eql's does. */
sp_RbVal sp_poly_hash_probe(sp_RbVal h, sp_RbVal k, sp_bool *found);
sp_bool sp_poly_eql_strict_obj(sp_RbVal a, sp_RbVal b);
sp_bool sp_poly_eql_strict_slow(sp_RbVal a, sp_RbVal b);
/* equal? for a poly value: object identity. Immediates (int, symbol, nil,
   bool, flonum) are their own identity by value; everything heap-backed
   (string buffer, boxed object, bignum) compares by pointer. A Float is its
   bits, as a typed Float's equal? compares them: the same NaN is itself,
   and 0.0 is not -0.0. */
sp_bool sp_poly_equal(sp_RbVal a, sp_RbVal b);
/* is_a?/kind_of? for a poly value against a BUILTIN class named `cn`. The
   caller (codegen) routes here only when `cn` is a known builtin; a user-class
   target is resolved inline via sp_class_le on the boxed object's cls_id. */
extern const char *(*sp_user_exc_parent_fn)(const char *);  /* fwd: the program's exception parent table */
#ifdef SPINEL_EXT_HOST
extern int (*sp_poly_is_a_hook_lib)(sp_RbVal, sp_Class);
#define sp_poly_is_a_hook sp_poly_is_a_hook_lib
#else
static int (*sp_poly_is_a_hook)(sp_RbVal, sp_Class) = NULL;
extern int (*sp_poly_is_a_hook_lib)(sp_RbVal, sp_Class);
#endif
/* a class method `===` of the program's own: 1 when the class has one, and
   its answer, boxed, in *out (set by sp_tu_init) */
static int (*sp_cmeth_eqq_hook)(sp_RbVal, sp_Class, sp_RbVal *) = NULL;
sp_bool sp_poly_kind_of_builtin(sp_RbVal v, const char *cn);
/* is_a?/instance_of? for a poly value against a RUNTIME class value `cls` (a
   method param or other non-literal). The class's name drives the check: exact
   name match for instance_of? (and same-class is_a?), plus the builtin-ancestry
   table for is_a?. A dynamic user-class ancestor is out of reach here, so this
   under-reports at worst (never a false positive) -- the safe direction. */
/* The class argument of is_a? / kind_of? / instance_of? read out of a boxed
   slot (a class passed through a method or stored in an ivar): a Class or
   Module, else CRuby's TypeError. */
static SP_O0_INLINE SP_UNUSED sp_Class sp_isa_class_arg(sp_RbVal v) {
  if (v.tag != SP_TAG_CLASS) sp_raise_cls("TypeError", "class or module required");
  return sp_unbox_class(v);
}
/* ... against a class by its name: the generated sp_poly_is_a names a
   name-backed class directly, and so does not reach sp_poly_to_s, which
   brings in the rendering of every builtin value */
static SP_O0_INLINE sp_bool sp_poly_is_a_named(sp_RbVal v, const char *cn, int exact) {
  if (!cn) return FALSE;
  if (strcmp(sp_poly_class_name(v), cn) == 0) return TRUE;
  return exact ? FALSE : sp_poly_kind_of_builtin(v, cn);
}
static SP_O0_INLINE sp_bool sp_poly_is_a_dyn(sp_RbVal v, sp_RbVal cls, int exact) {
  return sp_poly_is_a_named(v, sp_poly_to_s(cls), exact);
}
static inline sp_int sp_poly_index_int(sp_RbVal a, sp_int i) {
  /* An Integer read in range out of a boxed array first: it is the hot
     receiver (optcarrot's `@fetch[addr][addr]`, whose ROM page is a
     `[nil] * 0x10000` array filled with bytes), and it otherwise went past
     the Method and IntArray tests into the general element read and a
     second unbox. Anything else -- a negative index, a miss, a non-Integer
     element -- takes the full path below, which answers it as before. */
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_POLY_ARRAY && a.v.p) {
    sp_PolyArray *ar = (sp_PolyArray *)a.v.p;
    if (i >= 0 && i < ar->len && ar->data[i].tag == SP_TAG_INT) return ar->data[i].v.i;
  }
  if (a.tag == SP_TAG_INT) return (a.v.i >> i) & 1;
  if (a.tag == SP_TAG_OBJ) {
    if (a.cls_id == SP_BUILTIN_METHOD) {
      sp_BoundMethod *m = (sp_BoundMethod *)a.v.p;
      /* A poly-ABI target (the promote signature, stamped at bind time)
         takes the operand boxed and answers boxed. This replaces the old
         promote-only cast that ASSUMED every Method here was poly-signatured
         and receiver-bound: a self-less target had its argument shifted into
         the self slot, and a non-poly target read the sp_RbVal registers as
         garbage. A target with neither stamp falls to the callable helper's
         NoMethodError. */
      if (m->fn && sp_bm_poly_abi_ok(m, 1)) {
        sp_RbVal _a = sp_box_int(i);
        if (m->legacy_ret == SP_BM_RET_POLY) {
          if (m->recv_bound)
            return sp_poly_to_i(((sp_RbVal (*)(void *, sp_RbVal))(uintptr_t)m->fn)((void *)m->self, _a));
          return sp_poly_to_i(((sp_RbVal (*)(sp_RbVal))(uintptr_t)m->fn)(_a));
        }
        if (m->legacy_ret == SP_BM_RET_NIL) {   /* a C void function: wasm checks the signature */
          if (m->recv_bound) ((void (*)(void *, sp_RbVal))(uintptr_t)m->fn)((void *)m->self, _a);
          else ((void (*)(sp_RbVal))(uintptr_t)m->fn)(_a);
          return 0;   /* a void callee into an Integer slot: no value (the boxed ABI answers nil) */
        }
        if (m->recv_bound)
          return sp_poly_to_i(sp_bm_box_ret(m, sp_bm_norm_ret(m, ((sp_int (*)(void *, sp_RbVal))(uintptr_t)m->fn)((void *)m->self, _a))));
        return sp_poly_to_i(sp_bm_box_ret(m, sp_bm_norm_ret(m, ((sp_int (*)(sp_RbVal))(uintptr_t)m->fn)(_a))));
      }
      if (sp_bm_legacy_abi_ok(m, 1, "00000001") && m->legacy_ret != SP_BM_RET_NIL) {
        if (m->recv_bound)
          return ((sp_int (*)(void *, sp_int))(uintptr_t)m->fn)((void *)m->self, i);
        return ((sp_int (*)(sp_int))(uintptr_t)m->fn)(i);
      }
      _sp_proc_poly_args[0] = sp_box_int(i);
      sp_int slots[1]; slots[0] = i;
      return sp_poly_to_i(sp_poly_callable_call(a, 1, slots));
    }
    /* a nil element or a miss reads as 0, as sp_poly_to_i reads the nil the
       other kinds answer below */
    if (a.cls_id == SP_BUILTIN_INT_ARRAY && SP_LIKELY(!sp_typed_fwds(a.v.p))) { sp_oint o = sp_IntArray_oget((sp_IntArray *)a.v.p, i); return o.nil ? 0 : o.v; }
  }
  /* (a typed array that forwards reads its general Array there: sp_arr_res
     on the way to sp_poly_arr_get_typed) */
  return sp_poly_to_i(sp_poly_arr_get_hash(a, i));
}
/* sp_poly_index_int where the read can answer nil (a nil element, an index
   past the end, a Hash miss): the element with its nil. A callable keeps
   sp_poly_index_int's call. */
static inline sp_oint sp_poly_index_oint(sp_RbVal a, sp_int i) {
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_POLY_ARRAY && a.v.p) {
    sp_PolyArray *ar = (sp_PolyArray *)a.v.p;
    if (i >= 0 && i < ar->len && ar->data[i].tag == SP_TAG_INT) return sp_oint_of(ar->data[i].v.i);
  }
  if (a.tag == SP_TAG_INT) return sp_oint_of((a.v.i >> i) & 1);
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_METHOD) return sp_oint_of(sp_poly_index_int(a, i));
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_INT_ARRAY && SP_LIKELY(!sp_typed_fwds(a.v.p)))
    return sp_IntArray_oget((sp_IntArray *)a.v.p, i);
  /* (one that forwards resolves on the way to sp_poly_arr_get_typed) */
  return sp_unbox_oint(sp_poly_arr_get_hash(a, i));
}
sp_RbVal sp_poly_set_poly(sp_RbVal v, sp_RbVal key, sp_RbVal val);   /* fwd: hash []= from widen_and_set */
/* The end of a boxed `[]=` that no container arm stored: a builtin with no
   []= of its own (a Range, a Time, a Proc) is CRuby's NoMethodError, where
   the store was dropped. A program object answers through sp_user_aset_hook
   at the call. */
static SP_INLINE void sp_poly_aset_none_chk(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id < 0 && !sp_rbval_is_string(v) &&
      !sp_poly_is_array_kind(v.cls_id) && !sp_poly_is_hash_kind(v.cls_id) &&
      v.cls_id != SP_BUILTIN_OPENSTRUCT && v.cls_id != SP_BUILTIN_ENV && v.cls_id != SP_BUILTIN_RANGE_SUB)
    sp_raise_poly_nomethod("[]=", v);
}
sp_RbVal sp_poly_arr_set_hash(sp_RbVal v, sp_int idx, sp_RbVal val);
/* poly_val[str_key] = val: runtime dispatch for poly recv `[]=` with string key. */
static SP_O0_INLINE sp_RbVal sp_poly_set_str(sp_RbVal v, const char *key, sp_RbVal val) { v = sp_arr_res(v);
  if (sp_poly_is_warning(v)) { sp_warning_str_cat(); return val; }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD) {
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(val);
    return sp_Thread_tls_set((sp_thread *)v.v.p, sp_thread_local_key_bytes(key), val);
  }
  sp_poly_coll_chk(v, "[]=");
  if (v.tag == SP_TAG_SYM) sp_raise_poly_nomethod("[]=", v);   /* as sp_poly_arr_set */
  if (v.tag != SP_TAG_OBJ) return val;
  sp_poly_hash_check_mutable(v);
  /* An Array indexed by a String is a TypeError, not a write to be dropped:
     the static path raises it, and a boxed receiver reaching the same call
     used to absorb the assignment instead (#3925). */
  if (sp_poly_is_array_kind(v.cls_id)) {
    /* a frozen Array raises before the key converts */
    if (sp_poly_frozen(v)) sp_raise_frozen_array_v(v);
    sp_raise_cls("TypeError", SPL("no implicit conversion of String into Integer"));
  }
  if (v.cls_id == SP_BUILTIN_STR_POLY_HASH) { sp_StrPolyHash_set((sp_StrPolyHash*)v.v.p, key, val); return val; }
  /* OpenStruct#["name"] = v sets the member of that name; the write was
     dropped. Interning a new name allocates, so the value is rooted. */
  if (v.cls_id == SP_BUILTIN_OPENSTRUCT) {
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(val);
    sp_OpenStruct_set((sp_OpenStruct*)v.v.p, sp_sym_intern(key), val);
    return val;
  }
  /* Every other hash stores it or says it cannot: a typed hash of another key
     or value class dropped the entry here without a word. */
  if (sp_poly_is_hash_kind(v.cls_id)) {
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(val);
    return sp_poly_set_poly(v, sp_box_str_new(key), val);
  }
  /* a user object's own []=, or the NoMethodError of one with none */
  if (sp_poly_is_user_obj(v) && sp_user_aset_hook) {
    sp_bool h = FALSE;
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(val);
    sp_user_aset_hook(v, sp_box_str_new(key), val, &h);
  }
  sp_poly_aset_none_chk(v);
  return val;
}
/* A merge block can change the source. Keep its original keys in order
   and read each surviving entry at the time the walk reaches it. */
sp_PolyArray *sp_poly_hash_snapshot_keys(sp_RbVal h);
/* The caller roots hashes before beginning a walk and across yields.
   An empty walk returns NULL. Read the bound with sp_PolyArray_length. */
typedef struct {
  sp_IntArray *hashes;
  sp_int pos;
} sp_hash_cursor;
sp_PolyArray *sp_hash_snapshot_begin(sp_RbVal h, sp_hash_cursor *cursor);
int sp_hash_snapshot_value(sp_RbVal h, sp_hash_cursor *cursor, sp_RbVal raw_k, sp_RbVal *out_v);
/* The [key, value] Array of a Hash entry; the caller keeps both rooted */
sp_RbVal sp_poly_entry_pair(sp_RbVal key, sp_RbVal value);
/* Merge every pair of one boxed hash into another, whatever variants the two
   hold: the destination's variant decides how each key is stored, and a key
   it cannot represent is skipped rather than mistyped. Backs the splatted
   `h.merge!(*hs)`, where the sources are only known at run time (#3848). */
void sp_poly_hash_merge_into(sp_RbVal dst, sp_RbVal src);
/* poly_val[sym_key] = val: runtime dispatch for poly recv `[]=` with symbol key. */
static SP_O0_INLINE sp_RbVal sp_poly_set_sym(sp_RbVal v, sp_sym key, sp_RbVal val) { v = sp_arr_res(v);
  if (sp_poly_is_warning(v)) { sp_warning_aset(sp_warning_sym_name(key), sp_poly_truthy(val)); return val; }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD)
    return sp_Thread_tls_set((sp_thread *)v.v.p, key, val);
  sp_poly_coll_chk(v, "[]=");
  if (v.tag == SP_TAG_SYM) sp_raise_poly_nomethod("[]=", v);   /* as sp_poly_arr_set */
  if (v.tag != SP_TAG_OBJ) return val;
  sp_poly_hash_check_mutable(v);
  /* (a frozen Array raises before the key converts, as sp_poly_set_str's) */
  if (sp_poly_is_array_kind(v.cls_id) && sp_poly_frozen(v)) sp_raise_frozen_array_v(v);
  if (sp_poly_is_array_kind(v.cls_id) || sp_rbval_is_string(v))
    sp_raise_cls("TypeError", SPL("no implicit conversion of Symbol into Integer"));
  switch (v.cls_id) {
    case SP_BUILTIN_SYM_POLY_HASH:  sp_SymPolyHash_set((sp_SymPolyHash*)v.v.p, key, val); break;
    case SP_BUILTIN_POLY_POLY_HASH: sp_PolyPolyHash_set((sp_PolyPolyHash*)v.v.p, sp_box_sym(key), val); break;
    /* a String- or Integer-keyed hash cannot hold it: say so, as sp_poly_set_str does */
    case SP_BUILTIN_STR_POLY_HASH: case SP_BUILTIN_STR_STR_HASH: case SP_BUILTIN_STR_INT_HASH:
    case SP_BUILTIN_INT_INT_HASH: case SP_BUILTIN_INT_STR_HASH:
      sp_poly_set_poly(v, sp_box_sym(key), val); break;
    /* OpenStruct#[]= (`os[:name] = v`) routes to the member table, matching the
       sp_OpenStruct_get reader (without this the poly-dispatch write was dropped
       and the reader kept the old value) (#3201). */
    case SP_BUILTIN_OPENSTRUCT:     sp_OpenStruct_set((sp_OpenStruct*)v.v.p, key, val); break;
    /* a user object's own []=, or the NoMethodError of one with none */
    default:
      if (sp_poly_is_user_obj(v) && sp_user_aset_hook) { sp_bool h = FALSE; sp_user_aset_hook(v, sp_box_sym(key), val, &h); }
      sp_poly_aset_none_chk(v);
      break;
  }
  return val;
}
/* The receiver of a two-key `[]=` through a boxed value (a multiple
   assignment's `a[i, n], x = ...`): the checks of the single store, and the
   ArgumentError a Hash's `[]=` raises with two keys, ahead of sp_poly_splice,
   which leaves a Hash or a Symbol as it is. Answers the receiver. */
static SP_INLINE sp_RbVal sp_poly_slice_chk(sp_RbVal v) {
  sp_poly_coll_chk(v, "[]=");
  if (v.tag == SP_TAG_SYM) sp_raise_poly_nomethod("[]=", v);
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) sp_raise_arity(3, 2, 2, NULL);
  return v;
}
/* poly_val[int_idx] = val: runtime dispatch for poly recv `[]=` with int index. */
sp_RbVal sp_poly_arr_set(sp_RbVal v, sp_int idx, sp_RbVal val);
/* shuffle / shuffle! / sample given `random: g`: every draw comes from that
   Random (sp_Random_rand_int), so a seed repeats its order, where the keyword
   was dropped and the global generator drew. Any array kind, through the
   boxed element accessors. */
void sp_poly_shuffle_bang_r(sp_RbVal a, sp_Random *g);
static SP_O0_INLINE sp_RbVal sp_poly_shuffle_r(sp_RbVal a, sp_Random *g) {
  /* (g may be a Random the call's own argument made: the copy allocates) */
  SP_GC_ROOT(g);
  sp_RbVal cp = sp_poly_dup(a, 0); SP_GC_ROOT_RBVAL(cp);
  sp_poly_shuffle_bang_r(cp, g);
  return cp;
}
static SP_O0_INLINE sp_RbVal sp_poly_sample_r(sp_RbVal a, sp_Random *g) {
  sp_int n = sp_poly_length(a);
  return n > 0 ? sp_poly_arr_get(a, sp_Random_rand_int(g, n)) : sp_box_nil();
}
/* sample(n, random: g): n distinct elements in drawn order, each draw from g
   (the first n steps of a Fisher-Yates over a copy) */
sp_RbVal sp_poly_sample_n_r(sp_RbVal a, sp_int n, sp_Random *g);
/* A key or value of a kind a typed hash cannot hold: the compiler settled
   the hash's variant from what it saw and did not widen it for this store.
   Loud, not a dropped entry (#4540). */
static SP_O0_INLINE SP_NOINLINE SP_NORETURN void sp_poly_typed_hash_store_miss(sp_RbVal key, sp_RbVal val, const char *kk, const char *vk) {
  sp_raise_cls("TypeError",
               sp_sprintf("cannot store a %s key with a %s value into a hash Spinel typed as %s-keyed%s%s%s (the hash was not widened for this store)",
                          sp_poly_class_name(key), sp_poly_class_name(val), kk,
                          vk ? " with " : "", vk ? vk : "", vk ? " values" : ""));
}
/* Like sp_poly_arr_set but widens a typed array to a PolyArray when val does not
   match its element kind (int<-non-int incl. float, flt<-non-float, str<-non-str),
   so the value is stored exactly as CRuby does (e.g. a Float into a former int
   array). Returns the (possibly new) boxed array so the caller updates the slot. */
sp_RbVal sp_poly_arr_widen_and_set(sp_RbVal v, sp_int idx, sp_RbVal val);
sp_RbVal sp_str_aset_box_key(sp_String *h, sp_RbVal key, sp_RbVal val);
sp_RbVal sp_str_aset_box_key3(sp_String *h, sp_RbVal key, sp_RbVal n, sp_RbVal val);

/* A boxed store returns the receiver that the caller keeps. */
sp_RbVal sp_poly_str_aset_key(sp_RbVal v, sp_RbVal key, sp_RbVal val);
/* Resolve a boxed String store's key before converting its replacement.
   The caller roots the receiver, key and value across conversion. */
sp_RbVal sp_str_aset_box_key(sp_String *h, sp_RbVal key, sp_RbVal val);
/* poly_val[key] = val for a key of no kind the String store picks a form by
   (a Float, nil, a Rational): a String receiver takes it as an index,
   converted as CRuby's NUM2LONG converts it (a Float truncated, anything
   else the TypeError), and splices as
   sp_poly_str_aset_key does, answering what it answers for the caller to
   store back; any other receiver stores as sp_poly_set_poly does and is
   answered unchanged. */
static SP_O0_INLINE sp_RbVal sp_poly_aset_index_key(sp_RbVal v, sp_RbVal key, sp_RbVal val) {
  if (sp_rbval_is_string(v))
    return sp_poly_str_aset_key(v, key, val);
  (void)sp_poly_set_poly(v, key, val);
  return v;
}
/* poly_val[poly_key] = val: fully dynamic dispatch for poly recv + poly key. */
sp_RbVal sp_poly_set_poly(sp_RbVal v, sp_RbVal key, sp_RbVal val);
/* `v[key] = val` for a boxed key, answering the receiver to store back: an
   Integer key on a typed Array widens it to a general one when val is of
   another kind, as the Integer index's store does (sp_poly_arr_widen_and_set);
   a String receiver takes String#[]='s key and answers its spliced self
   (sp_poly_str_aset_key); any other key stores in place. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_aset_back(sp_RbVal v, sp_RbVal key, sp_RbVal val) { v = sp_arr_res(v); key = sp_arr_res(key);
  if (key.tag == SP_TAG_INT && v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id))
    return sp_poly_arr_widen_and_set(v, key.v.i, val);
  if (sp_rbval_is_string(v)) return sp_poly_str_aset_key(v, key, val);
  /* a Range index, held boxed: the splice over its span, as a typed one
     makes it (the receiver it answers is the one the splice widened to) */
  if (key.tag == SP_TAG_OBJ && key.cls_id == SP_BUILTIN_RANGE && v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id))
    return sp_poly_splice_range(v, *(sp_Range *)key.v.p, val);
  sp_poly_set_poly(v, key, val);
  return v;
}
/* `x[key] op= val` with x a variable: the store as sp_poly_aset_back or
   sp_poly_arr_widen_and_set makes it, into the receiver v read before the
   key and the right-hand side ran, answering what the variable holds
   after: the stored-back value while it still holds v, else what one of
   those rebound it to (`a[swap.call] += 1` where swap assigns a), which
   CRuby leaves. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_aset_back_to(sp_RbVal cur, sp_RbVal v, sp_RbVal key, sp_RbVal val) {
  sp_RbVal r = sp_poly_aset_back(v, key, val);
  return sp_poly_equal(cur, v) ? r : cur;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_arr_widen_and_set_to(sp_RbVal cur, sp_RbVal v, sp_int idx, sp_RbVal val) {
  sp_RbVal r = sp_poly_arr_widen_and_set(v, idx, val);
  return sp_poly_equal(cur, v) ? r : cur;
}

/* The multi-set forms of String#count/#delete/#squeeze, through a value only
   known at run time: the typed receiver resolves to sp_str_*_n, and a boxed
   String answers the same. Anything that is not a string raises the
   NoMethodError the unresolved-call gate raised, receiver named (#4195, the
   multi-argument rows of #4149's table). op: 0 count, 1 delete, 2 squeeze. */
sp_RbVal sp_poly_str_setop_n(sp_RbVal v, sp_int op, sp_int n, sp_RbVal *args);
/* Hash#store, the method form of []=, through a value only known at run
   time (#4195). Answers the value, as CRuby does. */
static SP_O0_INLINE sp_RbVal sp_poly_store(sp_RbVal v, sp_RbVal k, sp_RbVal val) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) {
    if (sp_gc_is_frozen(v.v.p)) sp_raise_frozen_hash_at(v.v.p, v.cls_id);
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(val);
    sp_poly_set_poly(v, k, val);
    return val;
  }
  sp_raise_nomethod(sp_nomethod_msg_args("store", v, 2, (sp_RbVal[]){k, val}));
  return sp_box_nil();
}
/* `outer[oidx][start,len] = src` where the splice receiver is itself an index
   expression: read the inner array, promoting-splice it, and store the possibly
   promoted result back into outer's slot so a typed->poly promotion survives.
   outer is a POLY_ARRAY for an array-of-arrays; sp_poly_set_poly also covers a
   hash outer. Codegen yields the rhs separately, so the return is advisory. */
/* The element at outer[oidx], read the way the container itself indexes: an
   integer names a KEY in a hash, not a position, and reading one as a position
   answered nil -- the write-back below then replaced the value with it (#3940). */
static SP_O0_INLINE sp_RbVal sp_poly_slot_inner(sp_RbVal outer, sp_int oidx) {
  if (outer.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(outer.cls_id))
    return sp_poly_index_poly(outer, sp_box_int(oidx));
  return sp_poly_arr_get(outer, oidx);
}
/* Store `res`, what a change through outer[oidx] made of the element
   `inner`, back into outer's slot. An element changed in place (the same
   value) needs no store, and the outer container is not changed at all, so
   a frozen outer Array of rows is fine (`TABLE = [[1, 2]].freeze;
   TABLE[0][0] = 5`). A new value for the same element (a typed row promoted
   to a PolyArray, a String's fresh buffer) is only a new representation of
   it: a frozen outer Array takes it too, as CRuby changes the element in
   place. */
static SP_O0_INLINE void sp_poly_slot_store_back(sp_RbVal outer, sp_int oidx, sp_RbVal inner, sp_RbVal res) {
  if (res.tag == inner.tag && res.cls_id == inner.cls_id && res.v.p == inner.v.p) return;
  if (outer.tag == SP_TAG_OBJ && outer.cls_id == SP_BUILTIN_POLY_ARRAY && outer.v.p) {
    sp_PolyArray *pa = (sp_PolyArray *)outer.v.p;
    sp_int i = oidx < 0 ? oidx + pa->len : oidx;
    if (pa->frozen && i >= 0 && i < pa->len) { sp_gc_wb((void *)pa); pa->data[i] = res; return; }
  }
  sp_poly_set_poly(outer, sp_box_int(oidx), res);
}
static SP_O0_INLINE sp_RbVal sp_poly_slot_splice(sp_RbVal outer, sp_int oidx, sp_int start, sp_int len, sp_RbVal src) {
  sp_RbVal inner = sp_poly_slot_inner(outer, oidx);
  /* a missing row is nil, which has no []= (CRuby's NoMethodError) */
  if (inner.tag == SP_TAG_NIL) { sp_raise_nomethod(sp_nomethod_msg("[]=", inner)); return inner; }
  sp_RbVal res = sp_poly_splice(inner, start, len, src);
  sp_poly_slot_store_back(outer, oidx, inner, res);
  return res;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_slot_splice_key(sp_RbVal outer, sp_int oidx, sp_RbVal key, sp_RbVal n, sp_RbVal src) {
  sp_RbVal inner = sp_poly_slot_inner(outer, oidx);
  /* a missing row is nil, which has no []= (CRuby's NoMethodError) */
  if (inner.tag == SP_TAG_NIL) { sp_raise_nomethod(sp_nomethod_msg("[]=", inner)); return inner; }
  sp_RbVal res = sp_poly_splice_key(inner, key, n, src);
  sp_poly_slot_store_back(outer, oidx, inner, res);
  return res;
}
static SP_O0_INLINE sp_RbVal sp_poly_slot_splice_range(sp_RbVal outer, sp_int oidx, sp_Range r, sp_RbVal src) {
  sp_RbVal inner = sp_poly_slot_inner(outer, oidx);
  /* a missing row is nil, which has no []= (CRuby's NoMethodError) */
  if (inner.tag == SP_TAG_NIL) { sp_raise_nomethod(sp_nomethod_msg("[]=", inner)); return inner; }
  sp_RbVal res = sp_poly_splice_range(inner, r, src);
  sp_poly_slot_store_back(outer, oidx, inner, res);
  return res;
}
/* `outer[oidx][ikey] = val` single-index assign through an index-expression
   receiver: read inner, widen-and-set (promoting on element-kind mismatch), and
   store the possibly promoted result back into outer's slot. No GC root spans
   the calls: outer stays live via the caller's rooted local, and src/val are
   rooted inside the callee only where an allocation (promotion) happens, after
   every raise condition has been checked. */
sp_RbVal sp_poly_slot_set(sp_RbVal outer, sp_int oidx, sp_int ikey, sp_RbVal val);
sp_RbVal sp_poly_arr_set_callers(sp_RbVal v, sp_int idx, sp_RbVal val);   /* a parameter's array: in place, or TypeError */
sp_RbVal sp_poly_slot_set_callers(sp_RbVal outer, sp_int oidx, sp_int ikey, sp_RbVal val);
/* `outer[oidx][key] = val` where the KEY is boxed: the same store-back as
   sp_poly_slot_set, for an index whose static type stayed poly (a destructured
   block parameter, an element read). Without it the write went straight to
   sp_poly_set_poly on the inner value, which has no String arm at all, so a
   character assignment into a String held in a container was silently dropped
   (#4067). A container inner mutates in place and needs no store-back, but
   going through the same helper keeps one rule rather than two. */
sp_RbVal sp_poly_slot_set_key(sp_RbVal outer, sp_int oidx, sp_RbVal key, sp_RbVal val);
/* Hash#compare_by_identity? for a poly-carried receiver: spinel hashes are
   always value-keyed (the mutating variant is a compile error), so any hash
   answers false; anything else raises CRuby's NoMethodError. */
sp_bool sp_poly_cbi_p(sp_RbVal v) SP_UNUSED;
/* sp_poly_cbi_p: moved to lib/sp_cold.c */
sp_bool sp_poly_cbi_p(sp_RbVal v);
/* boxed count(v): value-equality element count over an Array, a Hash, a
   Range or an Enumerator (0 for anything else) */
/* Convert the needle before borrowing the receiver's current payload.
   The caller has already normalized the position against the old length. */
sp_oint sp_poly_str_index_text(sp_RbVal recv, sp_RbVal sub, sp_int start, int from_end);
static SP_O0_INLINE sp_oint sp_poly_str_index_val(sp_RbVal recv, sp_RbVal sub, int from_end) {
  const char *bytes = sp_rbval_string_bytes(recv);
  if (!bytes) bytes = sp_str_empty;
  if (sub.tag == SP_TAG_OBJ && sub.cls_id == SP_BUILTIN_REGEX && sub.v.p)
    return from_end ? sp_re_rindex_opt((mrb_regexp_pattern *)sub.v.p, bytes)
                    : sp_re_index_from_opt((mrb_regexp_pattern *)sub.v.p, bytes, 0);
  return sp_poly_str_index_text(recv, sub, from_end ? (sp_int)sp_str_length(bytes) : 0, from_end);
}
sp_oint sp_poly_str_index_from_val(sp_RbVal recv, sp_RbVal sub, sp_RbVal offset, int from_end);
sp_int sp_poly_count_val(sp_RbVal v, sp_RbVal x);
/* The member a constructor's keyword key names: a Symbol's name, or a
   String's, which CRuby takes for the member of that name too; NULL for a
   key of any other class. */
static SP_O0_INLINE const char *sp_kw_key_name(sp_RbVal k) {
  if (k.tag == SP_TAG_SYM || sp_rbval_is_string(k) ||
      (k.tag == SP_TAG_OBJ && k.cls_id == SP_BUILTIN_STRBUF)) return sp_poly_to_s(k);
  return NULL;
}
static SP_O0_INLINE const char *sp_poly_to_name(sp_RbVal k) {
  if (k.tag == SP_TAG_SYM) return sp_sym_to_s_frozen((sp_sym)k.v.i);
  SP_GC_ROOT_RBVAL(k);
  sp_RbVal str = sp_poly_check_str_box(k);
  if (!sp_poly_nil_p(str)) {
    SP_GC_ROOT_RBVAL(str);
    const char *bytes = sp_strface_b_box(str);
    return bytes ? bytes : sp_obj_to_str_answer(str, sp_poly_class_name(k));
  }
  sp_raise_cls("TypeError", sp_sprintf("%s is not a symbol nor a string", sp_poly_inspect(k)));
  return sp_str_empty;
}
/* The order an object's ivars were first assigned in. A class whose
   assignment order can differ between its objects keeps, beside each ivar,
   the rank it took when it was first assigned (0 while unassigned) and,
   in the object, the last rank given. A store to an assigned ivar keeps
   its rank; a removal clears it, and a later assignment takes a new last
   one. When the last rank is the greatest there is, renumber(cls, obj)
   (generated, by the object's class) gives the ivars assigned 1..n in
   their rank order and sets the last rank to n first. */
typedef uint16_t sp_ivrank;
static inline void sp_ivar_rank(sp_ivrank *slot, sp_ivrank *last, void (*renumber)(int, void *), int cls,
                                void *obj) {
  if (*slot) return;
  if (*last == UINT16_MAX) renumber(cls, obj);
  if (*last < UINT16_MAX) (*last)++;
  *slot = *last;
}
/* ix[0..n) are ivar indexes whose ranks are rk[0..n): put both in rank
   order (stable), answering n */
static inline int sp_ivar_sort(int *ix, sp_ivrank *rk, int n) {
  for (int i = 1; i < n; i++) {
    int x = ix[i]; sp_ivrank r = rk[i];
    int j = i - 1;
    while (j >= 0 && rk[j] > r) { ix[j + 1] = ix[j]; rk[j + 1] = rk[j]; j--; }
    ix[j + 1] = x; rk[j + 1] = r;
  }
  return n;
}
/* Builtin values have no ivar slots, but reflection still validates a
   dynamic name before answering nil/false or raising for a frozen set. */
static SP_O0_INLINE const char *sp_ivar_name_check(sp_RbVal value) {
  SP_GC_ROOT_RBVAL(value);
  const char *name = sp_poly_to_name(value);
  SP_GC_ROOT_STR(name);
  if (name[0] != '@' || !sp_sym_plain_name_p(name + 1, FALSE) ||
      sp_str_byte_len(name) != strlen(name) || !sp_str_valid_encoding(name))
    sp_raise_cls("NameError", sp_sprintf("'%s' is not allowed as an instance variable name", name));
  return name;
}
/* The same check for a name already a Symbol: one that has passed is kept, as a Symbol's name never changes */
static inline void sp_ivar_sym_check(sp_sym s) {
  static sp_sym passed[64];   /* s + 1; 0 is empty */
  unsigned at = (unsigned)s & 63u;
  if (s >= 0 && passed[at] == s + 1) return;   /* (-1: no name) */
  sp_ivar_name_check(sp_box_str_new(sp_sym_to_s(s)));
  passed[at] = s + 1;
}
/* class_variable_get / _defined? of a computed name: CRuby's TypeError and
   NameError for one that is none */
static SP_O0_INLINE const char *sp_cvar_name_check(sp_RbVal value, sp_RbVal klass) {
  SP_GC_ROOT_RBVAL(value);
  const char *name = sp_poly_to_name(value);
  SP_GC_ROOT_STR(name);
  if (name[0] != '@' || name[1] != '@' || !sp_sym_plain_name_p(name + 2, FALSE) ||
      sp_str_byte_len(name) != strlen(name) || !sp_str_valid_encoding(name))
    sp_raise_cls("NameError", (sp_exc_stage_recv(klass), sp_exc_stage_name(name),
                               sp_sprintf("'%s' is not allowed as a class variable name", name)));
  return name;
}
/* The member of the `n` a Struct constructor's keyword key that is not a
   Symbol or String indexes, as CRuby's rb_struct_pos takes one: converted
   as an Integer argument is (a Float truncating, nil a TypeError, a Bignum
   a RangeError) and counted from the end when negative; -1 when out of
   range, with the index in `*idx` for the error to name. */
static SP_O0_INLINE int sp_kw_key_pos(sp_RbVal k, int n, sp_int *idx) {
  if (k.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  sp_int i = sp_poly_arg_int_chk(k);
  *idx = i;
  if (i < 0) i += n;
  return i >= 0 && i < n ? (int)i : -1;
}
/* Member `name` of a Data or Struct built from the keyword hash `h`, as
   CRuby sets the members walking the hash: the value of the last key that
   names it, a Symbol or a String; nil when none does. A key that indexes a
   member is named by sp_kw_splat_check first. */
sp_RbVal sp_kw_member_val(sp_RbVal h, const char *name);
/* Member `name` of a Data#with from its override hash `h` (checked by
   sp_kw_splat_check first), `*found` whether a key names it: the value of
   the String key that does, else the Symbol's. CRuby merges the overrides
   over the receiver's members, where the Symbol key already sits, so a
   String naming the member is walked after the Symbol and sets it last,
   whichever the call wrote first. */
sp_RbVal sp_poly_with_member(sp_RbVal h, const char *name, sp_bool *found);

/* The keys a `**h` into a Data or keyword Struct constructor must answer for,
   checked as CRuby checks them (#5175): a Data member neither a literal key
   nor the hash names is missing, and a key the hash carries that names no
   member is unknown, Data's before Struct's wording. A String key names a
   member as a Symbol does, and a Data key that is neither is CRuby's
   TypeError, ahead of both, where a Struct's indexes one (sp_kw_key_pos).
   `lit[i]` says member i was given by a literal key. Without this the
   member read nil and the key was dropped. Answers `h`, or, when a key
   indexes a member, a copy of it keyed by the members' names, in which
   sp_kw_member_val finds them: each key converts once, here, as in CRuby,
   where a #to_int can answer anew. */
sp_RbVal sp_kw_splat_check(sp_RbVal h, const char *const *mem, int n, const unsigned char *lit, int is_data);
/* Data.new's refusal of `npos` positional arguments beside the keyword hash
   `kw` (nil or empty for none), in CRuby's words, for a count only the run
   time knows (a `*` among the arguments): keywords beside positionals are
   `given N+1, expected 0` (rb_data_s_new); keywords alone are checked by
   name (sp_kw_splat_check); positionals alone are too many, `given N,
   expected 0..M`, or leave the members after them missing (the Hash
   rb_data_s_new builds of them). Returns when the call constructs. */
void sp_data_new_check(sp_int npos, sp_RbVal kw, const char *const *mem, int n);
/* A boxed `**` operand, converted the way CRuby converts one before any
   keyword is bound or checked, answering what binds: nil carries no
   keywords and a Hash is itself; a user object whose class defines
   #to_hash answers it, through the generated bridge's row 5 (the program
   emits it when it has a `**` and a #to_hash), and an answer that is no
   Hash is CRuby's TypeError naming both classes. Any other value has no
   #to_hash, which is a TypeError too -- a user object passes as it is only
   when `user_ok`, which the compiler sets when some class of the program
   defines method_missing, which may answer it. */
sp_RbVal sp_kw_splat_conv(sp_RbVal v, int user_ok);
/* For a known class pass its name. Otherwise read the source's
   runtime class only if the conversion failed. */
sp_RbVal sp_check_to_hash(sp_RbVal answer, const char *name, sp_RbVal source);
/* String#encode's options from a `**` operand (sp_kw_splat_conv's answer:
   nil or a Hash), bound over the ones before it as a later key binds:
   invalid:, undef: and replace: by Symbol key, as CRuby reads them. An
   option the runtime does not read (xml:, fallback:, the newline ones)
   with a value raises NotImplementedError, as its literal key is refused
   at compile time. */
void sp_poly_hash_pair_i(sp_RbVal h, sp_int i, sp_RbVal *k, sp_RbVal *v);
void sp_str_encode_kw_splat(sp_RbVal h, sp_RbVal *invalid, sp_RbVal *undef, sp_RbVal *replace);
sp_RbVal sp_kernel_hash(sp_RbVal v);

/* NilClass-aware conversions for a boxed receiver (a nil-holding local widens
   to poly): nil converts per NilClass, a value already of the target kind is
   itself, anything else raises NoMethodError like CRuby. */
static SP_O0_INLINE sp_RbVal sp_poly_to_a_m(sp_RbVal v) { v = sp_arr_res(v);
  if (v.tag == SP_TAG_NIL) return sp_box_poly_array(sp_PolyArray_new());
  /* normalize any array kind into a PolyArray so callers can rely on the
     unboxed representation (the nil case dominates; identity is not kept) */
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id))
    return sp_box_poly_array(sp_poly_to_poly_array(v));
  { sp_PolyArray *ue = sp_poly_user_elems(v);
    if (ue) return sp_box_poly_array(ue); }
  return sp_raise_nomethod(sp_nomethod_msg("to_a", v));  /* CRuby's wording, as for to_r */
}
/* Time.at(*args): the splatted list is Time.at's argument list -- the
   seconds (a Time, Integer, Float or Rational), then a subsecond part in
   microseconds, or in the unit a third argument names. */
sp_Time sp_timev_at_args(sp_RbVal args);
/* Time.at(v) with v boxed: an Integer or a Rational read exactly (sp_poly_cold.c) */
sp_Time sp_timev_at_sec(sp_RbVal sec);
static SP_O0_INLINE SP_UNUSED sp_Time *sp_time_at_poly(sp_RbVal sec) { return sp_time_ref(sp_timev_at_sec(sec)); }
static sp_Time *sp_time_at_args(sp_RbVal args) SP_UNUSED;
static SP_O0_INLINE sp_Time *sp_time_at_args(sp_RbVal args) { return sp_time_ref(sp_timev_at_args(args)); }
sp_RbVal sp_poly_to_h_m(sp_RbVal v);
/* Hash[*args]: the splatted list is Hash[]'s argument list. One argument is
   a Hash (copied) or a list of pairs; an even count alternates keys and
   values, which pair up into the list sp_poly_to_h_m reads. */
sp_RbVal sp_hash_brackets_splat(sp_RbVal args);
/* Data#with on a poly receiver (a Data read out of a container): dispatch by
   cls_id to a copy-update constructor, `ov` a symbol-keyed hash of the members
   to override (#2890). */
static SP_O0_INLINE sp_RbVal sp_poly_with_m(sp_RbVal v, sp_RbVal ov) {
  if (v.tag == SP_TAG_OBJ && sp_obj_with_fn) {
    sp_RbVal r = sp_obj_with_fn(v, ov);
    if (r.tag == SP_TAG_OBJ) return r;
  }
  return sp_raise_nomethod(sp_nomethod_msg("with", v));  /* CRuby's wording, as for to_r */
}
sp_RbVal sp_poly_to_r_m_ops(sp_RbVal v, int ov);
static inline sp_RbVal sp_poly_to_r_m(sp_RbVal v) { return sp_poly_to_r_m_ops(v, SP_OV_MODE); }
sp_RbVal sp_poly_rationalize_m_ops(sp_RbVal v, int argc, sp_RbVal eps, const sp_PolyModeOps *ops);
static inline sp_RbVal sp_poly_rationalize_m(sp_RbVal v, int argc, sp_RbVal eps) { return sp_poly_rationalize_m_ops(v, argc, eps, sp_poly_mode_ops()); }
sp_RbVal sp_poly_to_c_m(sp_RbVal v);
/* Array-reduction methods on a boxed array value -- an element of a poly array,
   e.g. a run produced by chunk_while / slice_when. Each switches on the boxed
   element's cls_id and returns a boxed result, so `runs.map { |r| r.sum }` and
   friends work without statically knowing the run's array type. first/last reuse
   the generic boxed-element accessors. */
/* A user object whose class mixes in Enumerable is opaque to the poly ops --
   its cls_id is its own, and every switch below falls to a default that
   answers the empty-collection value (0, nil, false). The generated TU
   installs sp_obj_to_a_fn for every class with an #each, so its elements are
   reachable; the ops consult it rather than answering for an empty one.
   sp_poly_length already did this; the rest did not (#3761). */
static SP_O0_INLINE sp_PolyArray *sp_poly_user_elems(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id < 0) return NULL;
  sp_RbVal a = sp_obj_walk_a(v);
  return a.tag == SP_TAG_OBJ ? sp_poly_to_poly_array(a) : NULL;
}
sp_oint sp_enum_find_index_val(sp_RbVal recv, sp_RbVal x);
/* A boxed Dir's Enumerable probes walk the open handle, restarting each
   traversal; include? stops at its first matching entry. */
static SP_O0_INLINE sp_int sp_poly_dir_count(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_Dir *d = (sp_Dir *)v.v.p;
  sp_Dir_rewind(d);
  sp_int n = 0;
  while (sp_Dir_read(d) != NULL) n++;
  return n;
}
int sp_poly_dir_include(sp_RbVal v, sp_RbVal x);
int sp_poly_user_include(sp_RbVal recv, sp_RbVal x);
/* Enumerable#find_index(value) on a boxed Hash, Range, Enumerator or user
   Enumerable: the position of the first element == value, nil when
   none. Answers 0 when the receiver is none of those (the array kinds have
   their own arm), so the caller goes on to report the missing method. */
int sp_poly_enum_find_index_val(sp_RbVal v, sp_RbVal x, sp_oint *out);
sp_RbVal sp_poly_sum_m(sp_RbVal v, const sp_PolyModeOps *ops, sp_RbVal (*bsub_add)(sp_RbVal, sp_RbVal));
static inline sp_RbVal sp_poly_sum(sp_RbVal v) { return sp_poly_sum_m(v, sp_poly_mode_ops(), sp_poly_bsub_add); }
static sp_PolyArray *sp_poly_to_a_arr(sp_RbVal v);  /* defined below; hash -> pairs */
sp_RbVal sp_range_sum_seed_m(sp_Range r, sp_RbVal seed, const sp_PolyModeOps *ops);
static inline sp_RbVal sp_range_sum_seed(sp_Range r, sp_RbVal seed) { return sp_range_sum_seed_m(r, seed, sp_poly_mode_ops()); }
static SP_O0_INLINE sp_bool sp_poly_sum_exact_p(sp_RbVal v) {
  return v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT ||
         sp_poly_is_rational(v) || sp_poly_is_brat(v);
}
sp_RbVal sp_poly_sum_seed_m(sp_RbVal v, sp_RbVal seed, const sp_PolyModeOps *ops, sp_RbVal (*bsub_add)(sp_RbVal, sp_RbVal));
static inline sp_RbVal sp_poly_sum_seed(sp_RbVal v, sp_RbVal seed) { return sp_poly_sum_seed_m(v, seed, sp_poly_mode_ops(), sp_poly_bsub_add); }
/* The same fold one value at a time, for a sum with a block: the block's
   values are added as they come, so a value `+` refuses raises before the
   next element's block runs, as CRuby's does. phase 0 is the exact run, 1
   the compensated one (f, c), 2 plain `+`; a Float seed starts compensated,
   as sp_poly_sum_seed's does. The caller roots `acc`. */
typedef struct { sp_RbVal acc; sp_float f, c; int phase; } sp_SumState;
static void sp_sum_init(sp_SumState *s, sp_RbVal seed) SP_UNUSED;
static SP_O0_INLINE void sp_sum_init(sp_SumState *s, sp_RbVal seed) {
  s->acc = seed; s->f = 0.0; s->c = 0.0;
  if (sp_poly_sum_exact_p(seed)) s->phase = 0;
  else if (seed.tag == SP_TAG_FLT) { s->phase = 1; s->f = seed.v.f; }
  else s->phase = 2;
}
static SP_O0_INLINE void sp_sum_step(sp_SumState *s, sp_RbVal e) {
  if (s->phase == 0) {
    if (sp_poly_sum_exact_p(e)) { s->acc = sp_poly_add(s->acc, e); return; }
    if (e.tag == SP_TAG_FLT) { s->phase = 1; s->f = sp_poly_to_f(s->acc); s->c = 0.0; }
    else s->phase = 2;
  }
  if (s->phase == 1) {
    if (e.tag == SP_TAG_FLT || sp_poly_sum_exact_p(e)) { sp_float_sum_step(&s->f, &s->c, sp_poly_to_f(e)); return; }
    /* a run that ends before the last value folds no compensation back,
       as CRuby's does not */
    s->acc = sp_box_float(s->f);
    s->phase = 2;
  }
  s->acc = sp_poly_add(s->acc, e);
}
static sp_RbVal sp_sum_result(sp_SumState *s) SP_UNUSED;
static SP_O0_INLINE sp_RbVal sp_sum_result(sp_SumState *s) {
  return s->phase == 1 ? sp_box_float(s->f + s->c) : s->acc;
}
/* A synthesized Enumerable helper can enter its block through a Proc.
   Keep the same sum state as an inline fold, with a lifetime shared by
   its captures. Only compiler-internal operations see this object. */
static void sp_enum_sum_scan(void *p) { sp_mark_rbval(((sp_SumState *)p)->acc); }
static inline sp_RbVal sp_enum_sum_start(sp_RbVal seed) {
  SP_GC_ROOT_RBVAL(seed);
  sp_SumState *s = sp_gc_alloc(sizeof *s, NULL, sp_enum_sum_scan);
  sp_sum_init(s, seed);
  return sp_box_obj(s, SP_BUILTIN_OBJECT);
}
static inline sp_RbVal sp_enum_sum_step(sp_RbVal state, sp_RbVal value) {
  SP_GC_ROOT_RBVAL(state);
  SP_GC_ROOT_RBVAL(value);
  sp_sum_step((sp_SumState *)state.v.p, value);
  /* The captured state can outlive a newly allocated accumulator. */
  sp_gc_wb(state.v.p);
  return sp_box_nil();
}
static inline sp_RbVal sp_enum_sum_result(sp_RbVal state) {
  return sp_sum_result((sp_SumState *)state.v.p);
}
sp_PolyArray *sp_enum_to_a_boxed(sp_RbVal v);  /* defined below, after sp_enum.h */
/* The count-taking reads of Array's surface, for a receiver carried in a poly
   slot -- an array read out of a nested Array or Hash answers Array to #class
   but had no arm for these, so they raised NoMethodError (#3464). Each is the
   contiguous-slice form where one exists, so a typed array stays typed. */
/* The element list these reads work over: a hash contributes its [k, v] pairs,
   exactly as Enumerable sees it. */
static SP_O0_INLINE sp_RbVal sp_poly_arr_span(sp_RbVal v, sp_int from, sp_int n) {
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *p = sp_poly_to_a_arr(v); SP_GC_ROOT(p);
  return sp_box_poly_array(sp_PolyArray_slice(p, from, n));
}
/* The span helpers below read ITEMS, and a generator-backed Enumerator has
   none until it runs: `e.take(1)` on one answered [] where CRuby answers its
   first element. Materialize the enumerator first. A Range has no #length
   for sp_poly_length to answer, so `last(n)` and `drop(n)` on one saw no
   members and answered []: it materializes to its members too. Every other
   receiver is already its own subject. */
sp_PolyArray *sp_enum_to_a_boxed(sp_RbVal v);   /* fwd: drain an enumerator */
sp_PolyArray *sp_enum_take_boxed(sp_RbVal v, sp_int n);
static SP_O0_INLINE sp_RbVal sp_poly_span_subject(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)
    return sp_box_poly_array(sp_enum_to_a_boxed(v));
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE) && v.v.p)
    return sp_box_poly_array(sp_poly_to_a_arr(v));
  return v;
}
/* first(n): a negative n reads as each receiver's own first raises it --
   Array#first, Range#first (rb_ary_new_capa) and Enumerable#first */
sp_RbVal sp_poly_arr_take_m(sp_RbVal v, sp_int n, int promote);
/* (an Integer Range's elements past the word are the Bignums of promote,
   which the runtime's own translation unit does not know it runs under) */
static inline sp_RbVal sp_poly_arr_take(sp_RbVal v, sp_int n) {
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
  return sp_poly_arr_take_m(v, n, 1);
#else
  return sp_poly_arr_take_m(v, n, 0);
#endif
}
/* take(n): every receiver's take raises the same message, unlike first */
static SP_O0_INLINE sp_RbVal sp_poly_arr_take_n(sp_RbVal v, sp_int n) {
  if (n < 0) sp_raise_cls("ArgumentError", "attempt to take negative size");
  /* Enumerable#take(0) answers [] without iterating; first(0) iterates */
  if (n == 0) return sp_box_poly_array(sp_PolyArray_new());
  /* take(n) stops after the nth member: first(n) runs that member's succ */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return sp_box_poly_array(sp_orange_take((sp_ObjRange *)v.v.p, n));
  return sp_poly_arr_take(v, n);
}
sp_RbVal sp_poly_arr_last_n(sp_RbVal v, sp_int n);
sp_RbVal sp_poly_arr_last_n_big(sp_RbVal v, sp_Bigint *n);
sp_IntArray *sp_range_last_n(sp_Range r, sp_int n);   /* Range#last(n) on an Integer Range */
static SP_O0_INLINE sp_RbVal sp_poly_arr_drop(sp_RbVal v, sp_int n) {
  if (n < 0) sp_raise_cls("ArgumentError", "attempt to drop negative size");
  v = sp_poly_span_subject(v);
  sp_int alen = sp_poly_length(v);
  if (n > alen) n = alen;
  return sp_poly_arr_span(v, n, alen - n);
}
/* Blockless, argless `count` on a boxed receiver: a Range or an Enumerator
   counts its members, which sp_poly_length alone answered 0 for. nil has no
   count (#4485). */
sp_int sp_poly_count(sp_RbVal v);
static SP_O0_INLINE sp_RbVal sp_poly_arr_rotate(sp_RbVal v, sp_int n) {
  sp_poly_ary_chk(v, "rotate", 0);
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *r = sp_PolyArray_dup(sp_poly_to_a_arr(v));
  SP_GC_ROOT(r);
  sp_PolyArray_rotate_bang(r, n);
  return sp_box_poly_array(r);
}
/* Array#shuffle on a boxed receiver: a shuffled copy, as a boxed array. */
static SP_O0_INLINE sp_RbVal sp_poly_arr_shuffle(sp_RbVal v) {
  sp_poly_ary_chk(v, "shuffle", 0);
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *r = sp_PolyArray_dup(sp_poly_to_a_arr(v));
  SP_GC_ROOT(r);
  sp_PolyArray_shuffle_bang(r);
  return sp_box_poly_array(r);
}
sp_RbVal sp_poly_sample_n_core(sp_RbVal v, sp_int n, sp_Random *g);
static SP_O0_INLINE sp_RbVal sp_poly_arr_sample_n(sp_RbVal v, sp_int n) {
  sp_poly_ary_chk(v, "sample", 0);
  return sp_poly_sample_n_core(v, n, NULL);
}
/* The member array of a Struct read out of a container, through the generated
   per-class dispatch (sp_obj_struct_values_fn), nil for any other value. Not the
   to_a hook, which calls a #to_a the program wrote on the Struct, and not the
   to_h hook, which a Data and a class with #deconstruct_keys answer too. */
static SP_O0_INLINE sp_RbVal sp_poly_struct_values(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id < 0 || !sp_obj_struct_values_fn) return sp_box_nil();
  return sp_obj_struct_values_fn(v);
}
/* Array#values_at indexes; Hash#values_at looks the keys up. */
sp_RbVal sp_poly_arr_values_at(sp_RbVal v, sp_PolyArray *idx);
/* Struct#values_at with keys read at run time: all is the members boxed in
   order, keys the offsets and Ranges as given. */
sp_PolyArray *sp_struct_values_at(sp_PolyArray *all, sp_PolyArray *keys);
sp_RbVal sp_poly_min(sp_RbVal v);
sp_RbVal sp_poly_max(sp_RbVal v);
/* Blockless Hash#sum with an Array init: Enumerable#sum folds each [k, v]
   pair into the init with `+`, which for an Array init is concatenation, so
   the keys and values land flat in order (#3571). */
sp_PolyArray *sp_poly_hash_sum_arr(sp_RbVal v, sp_PolyArray *init);
/* Time#deconstruct_keys(nil): every field, for a hash pattern to match
   against (#3702). The symbols are interned at run time because these names
   are synthesized after the static symbol table is written. */
/* Time#deconstruct_keys(nil): CRuby's keys in its order. :mon and :mday are
   no keys of it -- they were here too, so `in {mon: 11}` matched a Time that
   CRuby's pattern does not. */
sp_SymPolyHash *sp_timev_deconstruct_all(sp_Time t);
static sp_SymPolyHash *sp_time_deconstruct_all(const sp_Time *t) SP_UNUSED;
static SP_O0_INLINE sp_SymPolyHash *sp_time_deconstruct_all(const sp_Time *t) { return sp_timev_deconstruct_all(*t); }
sp_RbVal sp_enum_first_boxed(sp_RbVal v);   /* fwd: an Enumerator's first item */
sp_RbVal sp_poly_first(sp_RbVal v);
sp_RbVal sp_poly_last(sp_RbVal v);
/* Array#first(n) / #last(n) on a value only known at run time: the n-element
   prefix or suffix, as a fresh array. A Hash walks its [k, v] pairs, the way
   every other Enumerable name here does. */
sp_RbVal sp_poly_first_n(sp_RbVal v, sp_int n);
static SP_O0_INLINE sp_RbVal sp_poly_last_n(sp_RbVal v, sp_int n) {
  { sp_RbVal q; if (sp_aseq_boxed_part(v, 3, sp_box_int(n), &q)) return q; }
  sp_poly_ary_chk(v, "last", 1);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  if (n < 0) sp_raise_cls("ArgumentError", "negative array size");
  sp_int len = sp_poly_arr_len_ex(v);
  if (n > len) n = len;
  for (sp_int i = len - n; i < len; i++) sp_PolyArray_push(out, sp_poly_each_elem(v, i));
  return sp_box_poly_array(out);
}
static SP_O0_INLINE sp_RbVal sp_poly_sample(sp_RbVal v) {
  sp_poly_ary_chk(v, "sample", 0);
  sp_int n = sp_poly_length(v);
  return n > 0 ? sp_poly_arr_get(v, sp_krand_below(n)) : sp_box_nil();
}
/* Thread#value / #join through a poly slot. A Thread is modelled as a Fiber run
   to completion (single-threaded); when one is carried in a poly value -- e.g.
   an array of Threads, `(1..n).map { Thread.new { ... } }` -- #value/#join must
   dispatch at runtime on the boxed Fiber. value/resume return the block's
   result; join runs it and returns the thread (self). A non-Fiber poly returns
   nil, matching the NoMethodError gate for an unknown poly method. */
sp_RbVal sp_poly_fiber_value(sp_RbVal v);
/* Forward declarations for sp_sched.c functions used by codegen. The
   codegen emits direct symbol references (sp_Thread_join_timeout) so
   the signatures must be visible here. */
sp_thread *sp_Thread_join_timeout(sp_thread *t, double seconds);
sp_PolyArray *sp_Thread_tls_keys(sp_thread *t);
sp_PolyArray *sp_Thread_tvar_keys(sp_thread *t);

static SP_O0_INLINE sp_sym sp_thread_local_key(sp_RbVal k) {
  SP_GC_ROOT_RBVAL(k);
  if (k.tag == SP_TAG_SYM) return (sp_sym)k.v.i;
  if (sp_rbval_is_string(k)) return sp_sym_intern_n(sp_rbval_string_bytes(k), sp_str_byte_len(sp_rbval_string_bytes(k)));
  sp_raise_cls("TypeError", sp_sprintf("%s is not a symbol nor a string", sp_poly_inspect(k)));
  return (sp_sym)0;
}
/* A `**` operand of Data#with, bound into the override hash `h` as the
   call's keywords are: each key as it is, over an equal key before it. The
   keys are judged once the hash is whole, where sp_kw_splat_check names
   the members and spells the rest (sp_obj_with). */
void sp_poly_with_kw_merge(sp_PolyPolyHash *h, sp_RbVal s);
/* A reduction checks its operator before it calls each. Try to_str
   once, retaining the converted String while interning its bytes. */
static SP_O0_INLINE sp_sym sp_poly_inject_op(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_SYM) return (sp_sym)v.v.i;
  sp_RbVal str = sp_poly_check_str_box(v);
  SP_GC_ROOT_RBVAL(str);
  const char *name = sp_strface_b_box(str);
  if (name) return sp_sym_intern_n(name, sp_str_byte_len(name));
  sp_raise_cls("TypeError", sp_sprintf("%s is not a symbol nor a string", sp_poly_inspect(v)));
  return (sp_sym)0;
}

/* `poly.join(<number>)` can only be Thread#join(limit): Array#join with a
   numeric separator is a TypeError in CRuby, so a numeric argument leaves no
   other reading. Answers the thread (boxed) when it finished inside the
   limit and nil when it did not, which is why this returns sp_RbVal where
   sp_poly_join returns the joined string. A non-Thread receiver gets the
   TypeError the separator slot would have raised. */
static SP_O0_INLINE sp_RbVal sp_poly_join_timeout(sp_RbVal v, sp_float seconds, const char *argcls) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD)
    return sp_Thread_join_timeout((sp_thread *)v.v.p, seconds) ? v : sp_box_nil();
  /* the separator slot's own refusal, naming the class the argument was
     WRITTEN as -- the double this took it as would say Float for an Integer */
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String",
                                       argcls ? argcls : "Numeric"));
  return sp_box_nil();
}

/* `alive?` and `status` on a boxed Thread (or `alive?` on a boxed Fiber):
   the names a pool's `@workers.all? { |w| !w.alive? }` reaches through an
   Array element (#4463). A value of any other kind has no such method,
   but for a SystemExit's `status` (sp_poly_thread_status below). */
sp_bool  sp_Thread_alive(sp_thread *t);
sp_RbVal sp_Thread_status(sp_thread *t);
sp_bool  sp_Fiber_alive(sp_Fiber *f);
static SP_O0_INLINE sp_bool sp_poly_fiber_alive(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD) return sp_Thread_alive((sp_thread *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FIBER) return sp_Fiber_alive((sp_Fiber *)v.v.p);
  sp_raise_nomethod(sp_nomethod_msg("alive?", v));
  return 0;
}
/* `kill` on a boxed Thread or Fiber: the sibling of the two above, for the
   handle a shutdown path holds in an Array or an ivar rather than in a local
   spinel can trace (#4619). CRuby answers the receiver. */
sp_thread *sp_Thread_kill(sp_thread *t);
sp_Fiber  *sp_Fiber_kill(sp_Fiber *f);
/* Thread#kill, #exit and #terminate, Thread.exit and Thread.kill: a kill
   of the main thread, by itself or by another thread, ends the program as
   `exit` does in the thread that asks, a SystemExit of status 0 the ensure
   clauses and at_exit hooks run for, as in CRuby (rb_thread_kill calls
   rb_exit there; raised in another thread it reaches main as any exit in
   a thread does); any other thread is ended by the scheduler */
SP_NORETURN SP_COLD static void sp_exit_raise(int status);
static SP_O0_INLINE SP_UNUSED sp_thread *sp_Thread_kill_m(sp_thread *t) {
  if (t && t == sp_Thread_main()) sp_exit_raise(0);
  return sp_Thread_kill(t);
}
static SP_O0_INLINE sp_RbVal sp_poly_thread_kill(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD) { sp_Thread_kill_m((sp_thread *)v.v.p); return v; }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FIBER)  { sp_Fiber_kill((sp_Fiber *)v.v.p); return v; }
  sp_raise_nomethod(sp_nomethod_msg("kill", v));
  return sp_box_nil();
}
/* Thread#exit / #terminate on a boxed value: #kill's termination, the
   receiver answered; a Fiber has #kill but neither alias, so any other
   value is the NoMethodError naming the alias. */
static SP_O0_INLINE sp_RbVal sp_poly_thread_terminate(sp_RbVal v, const char *name) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD && v.v.p) {
    sp_Thread_kill_m((sp_thread *)v.v.p);
    return v;
  }
  sp_raise_nomethod(sp_nomethod_msg(name, v));
  return sp_box_nil();
}
static SP_O0_INLINE sp_RbVal sp_poly_thread_exit(sp_RbVal v) { return sp_poly_thread_terminate(v, "exit"); }
static SP_O0_INLINE sp_RbVal sp_poly_thread_terminate_m(sp_RbVal v) { return sp_poly_thread_terminate(v, "terminate"); }
/* The Fiber behind a boxed #resume / #transfer / #raise. */
static SP_O0_INLINE sp_Fiber *sp_poly_as_fiber(sp_RbVal v, const char *name) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FIBER && v.v.p) return (sp_Fiber *)v.v.p;
  sp_raise_nomethod(sp_nomethod_msg(name, v));
  return NULL;
}
/* #blocking? on a boxed Fiber */
static SP_O0_INLINE sp_bool sp_poly_fiber_blocking(sp_RbVal v) {
  return sp_Fiber_blocking_p(sp_poly_as_fiber(v, "blocking?"));
}
/* The Queue names no other builtin has, on a boxed receiver. */
static SP_O0_INLINE sp_queue *sp_poly_as_queue(sp_RbVal v, const char *name) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p) return (sp_queue *)v.v.p;
  sp_raise_nomethod(sp_nomethod_msg(name, v));
  return NULL;
}
static SP_O0_INLINE sp_RbVal sp_poly_queue_num_waiting(sp_RbVal v) { return sp_box_int(sp_Queue_num_waiting(sp_poly_as_queue(v, "num_waiting"))); }
static SP_O0_INLINE sp_RbVal sp_poly_queue_deq(sp_RbVal v) { return sp_Queue_pop(sp_poly_as_queue(v, "deq")); }
static SP_O0_INLINE sp_RbVal sp_poly_queue_enq(sp_RbVal v, sp_RbVal x) { sp_Queue_push(sp_poly_as_queue(v, "enq"), x); return v; }
/* Is a boxed value a SizedQueue? (A plain Queue has no max.) */
static inline int sp_poly_queue_sized(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p && sp_Queue_max((sp_queue *)v.v.p) > 0;
}
/* SizedQueue#max: a plain Queue raises NoMethodError with the receiver */
static SP_O0_INLINE SP_UNUSED sp_int sp_queue_max_reader(sp_queue *q) {
  sp_int m = q ? sp_Queue_max(q) : 0;
  if (m <= 0) sp_raise_nomethod(sp_nomethod_msg_args("max", q ? sp_box_obj(q, SP_BUILTIN_QUEUE) : sp_box_nil(), 0, NULL));
  return m;
}
/* SizedQueue#max= on a boxed value of n arguments: a plain Queue or another
   value raises NoMethodError with the receiver and the arguments, before the
   count and the size are checked */
static SP_O0_INLINE sp_RbVal sp_poly_queue_set_max_n(sp_RbVal v, sp_int n, sp_RbVal *args) {
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p && sp_Queue_max((sp_queue *)v.v.p) > 0))
    sp_raise_nomethod(sp_nomethod_msg_args("max=", v, n, args));
  if (n != 1) sp_raise_arity(n, 1, 1, NULL);
  /* (read before the conversion: a to_int can grow a splatted Array and move args) */
  sp_RbVal x = args[0]; SP_GC_ROOT_RBVAL(x);
  sp_Queue_set_max((sp_queue *)v.v.p, sp_poly_arg_int_chk(x));
  return x;
}
static SP_O0_INLINE sp_RbVal sp_poly_queue_set_max(sp_RbVal v, sp_RbVal x) { return sp_poly_queue_set_max_n(v, 1, &x); }
/* SizedQueue#max= on a typed Queue: a plain Queue raises NoMethodError with
   the receiver and the argument, as the boxed one does */
static SP_O0_INLINE void sp_queue_max_writable_v(sp_queue *q, sp_RbVal x) {
  if (q && sp_Queue_max(q) > 0) return;
  sp_raise_nomethod(sp_nomethod_msg_args("max=", q ? sp_box_obj(q, SP_BUILTIN_QUEUE) : sp_box_nil(), 1, &x));
}
/* max=(*a): the elements of the splatted value are the arguments (nil is
   none, a value that is not an Array is one) */
static SP_O0_INLINE sp_RbVal sp_poly_queue_set_max_splat(sp_RbVal v, sp_RbVal a) { a = sp_arr_res(a);
  if (!(a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id))) a = sp_splat_to_array(a);
  SP_GC_ROOT_RBVAL(a);
  sp_PolyArray *xs = sp_poly_to_poly_array(a); SP_GC_ROOT(xs);
  return sp_poly_queue_set_max_n(v, xs ? xs->len : 0, xs ? xs->data : NULL);
}
/* A Monitor is a Mutex with its reentrant flag on, and a SizedQueue a Queue
   with a bound: the typed queries of their class read the object. Each
   takes its operand once, so the emitter needs no temporary for it. */
static inline sp_Class sp_mutex_class_pick(sp_mutex *m, sp_Class nil_c, sp_Class mon, sp_Class mx) {
  return !m ? nil_c : m->reentrant ? mon : mx;
}
static inline sp_bool sp_mutex_is_monitor(sp_mutex *m, int want) { return m && (m->reentrant != 0) == want; }
static inline const char *sp_mutex_inspect(sp_mutex *m) {
  return sp_sprintf("#<%s:0x%016llx>", sp_Mutex_class_name(m), (unsigned long long)(uintptr_t)m);
}
static inline sp_bool sp_queue_is_sized(sp_queue *q, int want) { return q && (want < 0 || (sp_Queue_max(q) > 0) == want); }
/* The Mutex names no other builtin has, on a boxed receiver: lock and
   unlock answer the receiver, the predicates their truth. */
static SP_O0_INLINE sp_mutex *sp_poly_as_mutex(sp_RbVal v, const char *name) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MUTEX && v.v.p) return (sp_mutex *)v.v.p;
  sp_raise_nomethod(sp_nomethod_msg(name, v));
  return NULL;
}
static SP_O0_INLINE sp_RbVal sp_poly_mutex_lock(sp_RbVal v) { sp_Mutex_lock(sp_poly_as_mutex(v, "lock")); return v; }
static SP_O0_INLINE sp_RbVal sp_poly_mutex_unlock(sp_RbVal v) { sp_Mutex_unlock(sp_poly_as_mutex(v, "unlock")); return v; }
static SP_O0_INLINE sp_bool sp_poly_mutex_try_lock(sp_RbVal v) { return sp_Mutex_try_lock(sp_poly_as_mutex(v, "try_lock")); }
static SP_O0_INLINE sp_bool sp_poly_mutex_locked(sp_RbVal v) { return sp_Mutex_locked(sp_poly_as_mutex(v, "locked?")); }
/* ConditionVariable#signal and #broadcast on a boxed receiver: they answer the receiver */
static SP_O0_INLINE sp_condvar *sp_poly_as_condvar(sp_RbVal v, const char *name) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_CONDVAR && v.v.p) return (sp_condvar *)v.v.p;
  sp_raise_nomethod(sp_nomethod_msg(name, v));
  return NULL;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_condvar_signal(sp_RbVal v) { sp_CondVar_signal(sp_poly_as_condvar(v, "signal")); return v; }
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_condvar_broadcast(sp_RbVal v) { sp_CondVar_broadcast(sp_poly_as_condvar(v, "broadcast")); return v; }
static double sp_poly_time_interval(sp_RbVal v);   /* defined below */
/* Mutex#sleep on a boxed receiver, with or without a timeout (nil is
   none). Another receiver raises CRuby's NoMethodError: Kernel#sleep is
   private, so an explicit receiver cannot call it. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_mutex_sleep(sp_RbVal v, sp_bool has_t, sp_RbVal t) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(t);
  /* a Monitor is a reentrant mutex with no sleep of its own */
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MUTEX && v.v.p) || ((sp_mutex *)v.v.p)->reentrant)
    sp_raise_cls("NoMethodError", sp_stage_recv_msg(sp_sprintf("private method 'sleep' called for %s", sp_nomethod_recv_desc(v)), v));
  sp_mutex *m = (sp_mutex *)v.v.p;
  int timed = has_t && t.tag != SP_TAG_NIL;
  double s = timed ? sp_poly_time_interval(t) : 0.0;
  if (timed && isinf(s) && s > 0) sp_raise_cls("RangeError", "Inf out of Time range");
#ifdef SP_THREADS
  return sp_Mutex_sleep(m, timed, s);
#else
  /* the single-threaded runtime has no sp_Mutex_sleep, and no other thread
     can wake the sleeper: the timeout runs out (nil), or it sleeps for good */
  if (timed && s != s) sp_raise_cls("RangeError", "NaN out of Time range");
  if (timed && s < 0.0) sp_raise_cls("ArgumentError", "time interval must not be negative");
  sp_Mutex_unlock(m);
  if (timed) sp_sleep(s); else sp_sleep_forever();
  sp_Mutex_lock(m);
  return sp_box_nil();
#endif
}
/* ConditionVariable#wait(mutex[, timeout]) on a boxed receiver. CRuby
   calls the argument's sleep: a Mutex is released and re-acquired around
   the wait, and another builtin value runs Kernel#sleep for the timeout
   and answers 0. */
sp_RbVal sp_poly_condvar_wait(sp_RbVal v, sp_RbVal mv, sp_bool has_t, sp_RbVal t);
/* pop/shift/deq(non_block): an Array's pop(true) is still CRuby's TypeError */
static SP_O0_INLINE sp_RbVal sp_poly_queue_pop_flag(sp_RbVal v, const char *name, sp_bool nb) { v = sp_arr_res(v);
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id))
    sp_raise_cls("TypeError", nb ? "no implicit conversion of true into Integer"
                                 : "no implicit conversion of false into Integer");
  sp_queue *q = sp_poly_as_queue(v, name);
  return nb ? sp_Queue_pop_nb(q) : sp_Queue_pop(q);
}
/* pop/shift with a boxed argument: a Queue reads it as non_block, an Array
   as a count (and answers an Array of what it removed) */
static SP_O0_INLINE sp_RbVal sp_poly_pop_any(sp_RbVal v, sp_RbVal arg, int from_front) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p)
    return sp_poly_queue_pop_flag(v, from_front ? "shift" : "pop", sp_poly_truthy(arg));
  return sp_box_poly_array(sp_poly_pop_n_any(v, arg, from_front));
}
/* push/enq(obj, non_block): SizedQueue's form; a Queue takes one argument */
static SP_O0_INLINE sp_RbVal sp_poly_queue_push_flag(sp_RbVal v, const char *name, sp_RbVal x, sp_bool nb) {
  sp_queue *q = sp_poly_as_queue(v, name);
  if (sp_Queue_max(q) == 0) sp_raise_cls("ArgumentError", "wrong number of arguments (given 2, expected 1)");
  if (nb) sp_Queue_push_nb(q, x); else sp_Queue_push(q, x);
  return v;
}
/* push / << / enq on a boxed value that is a queue at run time, with the
   arguments as given: a Queue takes one, a SizedQueue one or two (obj,
   non_block), and a count past that names the receiver's own range.
   Answers 0, doing nothing, when v is not a queue. */
int sp_poly_queue_push_n(sp_RbVal v, int argc, const sp_RbVal *args);
/* A Queue's timeout in seconds, converted as CRuby's does (rb_num2dbl): a
   String, true or false is no Float, though sp_poly_to_f would read one. */
static inline sp_float sp_queue_timeout_f(sp_RbVal t) {
  if (sp_rbval_is_string(t) || (t.tag == SP_TAG_OBJ && t.cls_id == SP_BUILTIN_STRBUF))
    sp_raise_cls("TypeError", "no implicit conversion to float from string");
  if (t.tag == SP_TAG_BOOL)
    sp_raise_cls("TypeError", t.v.b ? "no implicit conversion to float from true"
                                    : "no implicit conversion to float from false");
  return sp_poly_to_f_with_rational(t);
}
/* pop / shift / deq(non_block = false, timeout: t) on a boxed receiver, as
   the typed arm (emit_op_queue_pop) answers it: a value, or nil when the
   wait timed out. Only a Queue takes the keyword: an Array's pop and shift
   read the Hash as their count, or as one argument too many after
   non_block, a Hash's shift takes no argument, and anything else has no
   such method. */
sp_RbVal sp_poly_queue_pop_timeout(sp_RbVal v, const char *name, int has_nb, sp_RbVal nb, sp_RbVal timeout);
/* push / enq / <<(obj, non_block = false, timeout: t) on a boxed Queue, as
   the typed arm (emit_op_queue_push) answers it: the queue, or nil when the
   wait for room timed out. A Queue without a max takes the object alone
   (sp_Queue_push_options_check); any other builtin's << takes one. */
sp_RbVal sp_poly_queue_push_timeout(sp_RbVal v, const char *name, sp_RbVal x, int has_nb, sp_RbVal nb, sp_RbVal timeout);
/* pop and push on a typed Queue whose keywords are read at run time (a
   `**` source, a key other than timeout:): kw is the keyword Hash */
sp_RbVal sp_queue_pop_kw(sp_queue *q, int has_nb, sp_RbVal nb, sp_RbVal kw);
sp_queue *sp_queue_push_kw(sp_queue *q, sp_RbVal x, int has_nb, sp_RbVal nb, sp_RbVal kw);
/* ...and on a boxed receiver, as sp_poly_queue_pop_timeout and
   sp_poly_queue_push_timeout answer for the timed form */
sp_RbVal sp_poly_queue_pop_kw(sp_RbVal v, const char *name, int has_nb, sp_RbVal nb, sp_RbVal kw);
sp_RbVal sp_poly_queue_push_kw(sp_RbVal v, const char *name, sp_RbVal x, int has_nb, sp_RbVal nb, sp_RbVal kw);
/* The Array arms of sp_poly_shl, for a caller that has no use for its other
   arms: 1 when v, an object, is an Array of one of these kinds and x was
   appended. sp_poly_shl keeps its own: taken out of it, they cost a loop of
   two `<<` statements ten instructions a pass under gcc. */
static SP_INLINE int sp_poly_ary_append(sp_RbVal v, sp_RbVal x) {
  v = sp_arr_store_recv(v, x);
  if (v.cls_id == SP_BUILTIN_INT_ARRAY) {
    sp_IntArray_push_o((sp_IntArray *)v.v.p, sp_poly_elem_i(x));   /* a nil element keeps its nil */
    return 1;
  }
  if (v.cls_id == SP_BUILTIN_POLY_ARRAY) {
    sp_PolyArray_push((sp_PolyArray *)v.v.p, x);
    return 1;
  }
  if (v.cls_id == SP_BUILTIN_PTR_ARRAY) {
    sp_PtrArray *pa = (sp_PtrArray *)v.v.p;
    sp_PtrArray_push(pa, sp_PtrArray_elem_unbox(pa, x));
    return 1;
  }
  if (v.cls_id == SP_BUILTIN_FLT_ARRAY) {
    sp_FloatArray_push_o((sp_FloatArray *)v.v.p, sp_poly_elem_f(x));   /* a nil element keeps its nil */
    return 1;
  }
  if (v.cls_id == SP_BUILTIN_STR_ARRAY) {
    /* a shared String handle stores a copy of its contents, as in sp_poly_shl */
    sp_strelem _es = sp_poly_elem_e(x);
    sp_StrArray_push_e((sp_StrArray *)v.v.p, _es);
    return 1;
  }
  return 0;
}
/* push / append with one argument, as a statement on a boxed value: an Array
   appends and a queue takes a push. Nothing else has the method: a String, an
   Integer or an IO has `<<` only, which sp_poly_shl would run for it. */
static SP_O0_INLINE SP_UNUSED void sp_poly_push_stmt(sp_RbVal v, sp_RbVal x, const char *m) { v = sp_arr_res(v);
  if (v.tag == SP_TAG_OBJ) {
    if (sp_poly_ary_append(v, x)) return;
    if (sp_poly_is_array_kind(v.cls_id) || (v.cls_id == SP_BUILTIN_QUEUE && m[0] == 'p')) {
      sp_poly_shl(v, x);
      return;
    }
  }
  sp_raise_nomethod(sp_nomethod_msg(m, v));
}
/* a boxed sleep timeout as seconds: CRuby's TypeError for anything that is
   not a number (nil, meaning none, is the caller's to check first) */
static SP_O0_INLINE double sp_poly_time_interval(sp_RbVal v) {
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT || v.tag == SP_TAG_BIGINT) return sp_poly_to_f(v);
  const char *cn = sp_poly_class_name(v);
  if (cn && strcmp(cn, "Rational") == 0) return sp_poly_to_f(v);
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s into time interval", cn ? cn : "Object"));
  return 0.0;
}
sp_File *sp_File_set_timeout(sp_File *f, sp_RbVal value);
static SP_O0_INLINE double sp_io_wait_interval(sp_RbVal value) {
  double seconds = sp_poly_time_interval(value);
  if (seconds < 0.0)
    sp_raise_cls("ArgumentError", "time interval must not be negative");
  if (isnan(seconds)) sp_raise_cls("RangeError", "NaN out of Time range");
  if (isinf(seconds)) sp_raise_cls("RangeError", "Inf out of Time range");
  return seconds;
}
static SP_O0_INLINE double sp_io_select_timeout(double seconds) {
  if (seconds < 0.0)
    sp_raise_cls("ArgumentError", "time interval must not be negative");
  if (isnan(seconds)) sp_raise_cls("RangeError", "NaN out of Time range");
  if (isinf(seconds)) return -1.0;
  return seconds;
}
static SP_O0_INLINE double sp_io_select_interval(sp_RbVal value) {
  /* an Integer past the C long is a RangeError, as CRuby's conversion to a long; it must not reach the infinity
     that stands for no timeout */
  if (value.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  return sp_io_select_timeout(sp_poly_time_interval(value));
}
static SP_O0_INLINE sp_File *sp_io_wait_timeout(sp_File *f, sp_RbVal value, sp_int kind) {
  SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(value);
  SP_IO_OPEN(f);
  double seconds = value.tag == SP_TAG_NIL ? sp_io_timeout_seconds(f) : sp_io_wait_interval(value);
  return sp_io_wait_events(f, seconds, kind);
}
/* IO#wait_writable needs a handle opened for writing: a read-only one is
   IOError "not opened for writing" before the timeout is read, as in CRuby,
   though a regular file's descriptor polls ready. IO#wait(t, :write) polls
   the descriptor alone, as CRuby's does, so the check is here and not in
   sp_io_wait_timeout. */
static SP_O0_INLINE sp_File *sp_io_wait_writable_timeout(sp_File *f, sp_RbVal value) {
  sp_io_check_writable(f);
  return sp_io_wait_timeout(f, value, 1);
}
sp_RbVal sp_io_wait_timeout_value(sp_File *f, sp_RbVal value, sp_int kind, sp_bool explicit_wait);
/* A boxed Thread's #report_on_exception; another receiver raises NoMethodError. */
static SP_O0_INLINE sp_bool sp_poly_thread_report(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD && v.v.p) return sp_Thread_get_report((sp_thread *)v.v.p);
  sp_raise_nomethod(sp_nomethod_msg("report_on_exception", v));
  return 0;
}
/* A boxed Thread's #abort_on_exception, the same way. */
static SP_O0_INLINE SP_UNUSED sp_bool sp_poly_thread_abort(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD && v.v.p) return sp_Thread_get_abort((sp_thread *)v.v.p);
  sp_raise_nomethod(sp_nomethod_msg("abort_on_exception", v));
  return 0;
}
/* The value Thread#name= stores: nil, or a frozen String of its own copied
   from an unfrozen one, as $0's (sp_program_name_of_poly); another class
   raises TypeError before the store, and a String with a NUL byte raises
   ArgumentError, as CRuby's StringValueCStr */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_thread_name_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return v;
  if (v.tag == SP_TAG_CLASS || v.tag == SP_TAG_ENCODING) sp_raise_no_str_conversion(v);
  const char *s = sp_poly_arg_str_chk(v);
  if (s && memchr(s, 0, sp_str_byte_len(s))) sp_raise_cls("ArgumentError", "string contains null byte");
  return sp_box_str_new(sp_program_name_of(s));
}
/* CRuby's NUM2INT on an Integer: a value outside the C int range raises RangeError. */
static SP_UNUSED int sp_int_to_cint(sp_int n) {
  if (n > 2147483647LL) sp_raise_cls("RangeError", sp_sprintf("integer %lld too big to convert to 'int'", (long long)n));
  if (n < -2147483647LL - 1) sp_raise_cls("RangeError", sp_sprintf("integer %lld too small to convert to 'int'", (long long)n));
  return (int)n;
}
/* CRuby's NUM2INT first converts to an integer, then checks the C int range. */
static SP_O0_INLINE SP_UNUSED sp_int sp_num2int(sp_RbVal v) {
  return sp_int_to_cint(sp_poly_arg_int_chk(v));
}
/* The other Thread methods on a boxed receiver (emit_call_poly_builtin_arms),
   each answering a boxed value: another receiver raises NoMethodError with
   the receiver and the arguments. */
static SP_O0_INLINE SP_UNUSED sp_thread *sp_poly_as_thread(sp_RbVal v, const char *name, sp_int n, sp_RbVal *args) {
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD && v.v.p)) sp_raise_nomethod(sp_nomethod_msg_args(name, v, n, args));
  return (sp_thread *)v.v.p;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_set_name(sp_RbVal v, sp_RbVal x) {
  sp_thread *t = sp_poly_as_thread(v, "name=", 1, &x);
  SP_GC_ROOT(t); SP_GC_ROOT_RBVAL(x);
  sp_Thread_set_name(t, sp_thread_name_arg(x));
  return x;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_set_report(sp_RbVal v, sp_RbVal x) {
  sp_Thread_set_report(sp_poly_as_thread(v, "report_on_exception=", 1, &x), sp_poly_truthy(x));
  return x;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_set_abort(sp_RbVal v, sp_RbVal x) {
  sp_Thread_set_abort(sp_poly_as_thread(v, "abort_on_exception=", 1, &x), sp_poly_truthy(x));
  return x;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_set_priority(sp_RbVal v, sp_RbVal x) {
  sp_thread *t = sp_poly_as_thread(v, "priority=", 1, &x);
  SP_GC_ROOT(t);   /* (across a program's to_int) */
  sp_Thread_set_priority(t, sp_num2int(x));
  return x;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_priority(sp_RbVal v) { return sp_box_int(sp_Thread_get_priority(sp_poly_as_thread(v, "priority", 0, NULL))); }
#ifdef SP_THREADS
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_stop_p(sp_RbVal v) { return sp_box_bool(sp_Thread_stop_p(sp_poly_as_thread(v, "stop?", 0, NULL))); }
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_wakeup(sp_RbVal v) { sp_Thread_wakeup(sp_poly_as_thread(v, "wakeup", 0, NULL)); return v; }
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_run(sp_RbVal v) { sp_Thread_run(sp_poly_as_thread(v, "run", 0, NULL)); return v; }
#else
/* the single-threaded runtime has no sp_Thread_wakeup, sp_Thread_run or
   sp_Thread_stop_p: its one Thread is the caller, which is running */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_stop_p(sp_RbVal v) { (void)sp_poly_as_thread(v, "stop?", 0, NULL); return sp_box_bool(0); }
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_wakeup(sp_RbVal v) { (void)sp_poly_as_thread(v, "wakeup", 0, NULL); return v; }
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_poly_thread_run(sp_RbVal v) { (void)sp_poly_as_thread(v, "run", 0, NULL); return v; }
#endif
sp_RbVal sp_poly_thread_status(sp_RbVal v);
/* A typed Time compared against a boxed operand: a Time in the box
   compares, anything else is Comparable's failure (#4465). */
static SP_O0_INLINE int sp_polyv_time_cmp_arg(sp_Time a, sp_RbVal b) {
  if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_TIME && b.v.p) return sp_timev_cmp(a, *(sp_Time *)b.v.p);
  sp_raise_cls("ArgumentError", "comparison of Time with an incompatible value failed");
  return 0;
}
static int sp_poly_time_cmp_arg(const sp_Time *a, sp_RbVal b) SP_UNUSED;
static SP_O0_INLINE int sp_poly_time_cmp_arg(const sp_Time *a, sp_RbVal b) { return sp_polyv_time_cmp_arg(*a, b); }
/* `join` on a boxed receiver in a program that spawns threads: a Thread is
   waited on and answers itself, as Thread#join does; anything else joins
   as an Array does, the string boxed. */
sp_RbVal sp_poly_fiber_join(sp_RbVal v);
static SP_O0_INLINE sp_RbVal sp_poly_join_v(sp_RbVal v, const char *sep) {
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_THREAD || v.cls_id == SP_BUILTIN_FIBER))
    return sp_poly_fiber_join(v);
  return sp_box_str_new(sp_poly_join(v, sep));
}
sp_RbVal sp_poly_fiber_join(sp_RbVal v);
sp_PolyArray *sp_PolyPolyHash_keys(sp_PolyPolyHash *h);
sp_PolyArray *sp_PolyPolyHash_values(sp_PolyPolyHash *h);

/* Hash#keys / #values on a poly receiver -- e.g. an evidence-free empty `{}`
   that stayed poly, or a hash read back out of a poly slot. Dispatch on the
   runtime hash variant, returning a poly array of the (boxed) keys or values.
   A non-hash poly value raises NoMethodError, as CRuby does for keys/values.
   Each typed intermediate is rooted before the converter allocates. */
sp_PolyArray *sp_poly_keys(sp_RbVal v);
sp_PolyArray *sp_poly_thread_variables(sp_RbVal v);
/* What a boxed `x.to_h { |k| }` maps over: a Hash's keys, the one value
   its block of one parameter binds (sp_poly_to_h_subject otherwise). */
static SP_O0_INLINE sp_RbVal sp_poly_to_h_key_subject(sp_RbVal v) {
  v = sp_poly_to_h_subject(v);
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) return sp_box_poly_array(sp_poly_keys(v));
  return v;
}
static SP_O0_INLINE int sp_kwargs_name_in(const char *nm, const char *const *names) {
  for (const char *const *a = names; *a; a++) if (!strcmp(nm, *a)) return 1;
  return 0;
}
static SP_O0_INLINE void sp_kwargs_list_add(char *list, int *n, int *cnt, const char *item) {
  if (*n < 255) {
    int w = snprintf(list + *n, 256 - *n, "%s%s", *cnt ? ", " : "", item);
    *n = (w > 0 && *n + w < 256) ? *n + w : 255;
  }
  (*cnt)++;
}
/* The keywords a call passes as literal Symbol keys (`lit`) plus a `**h`
   (any hash kind, boxed; nil for none), checked against a callee's declared
   keyword names (`allowed`) as CRuby does: a required name found in neither
   raises `missing keyword`, then, unless a **kwrest takes the extras
   (`check_unknown` 0), a key naming no parameter raises `unknown keyword`.
   `unk`, when given, is the literal keys no keyword takes, already
   inspected -- String ones among them, which `lit` cannot spell -- in the
   order the call writes them. CRuby names the unknown keys in the order
   of the hash they make: the first `nbefore` of `unk` (all of them when
   it is negative), written ahead of the `**`, then the `**`'s own keys,
   then those written after it, save a key the `**` holds, which keeps the
   `**`'s place. */
void sp_kwargs_verify_at(sp_RbVal h, const char *const *allowed, const char *const *required, const char *const *lit, const char *const *unk, int nbefore, int check_unknown);
/* ...with the names as one space-separated list each (allowed, required) */
void sp_kwargs_verify_names(sp_RbVal h, const char *allowed, const char *required, int check_unknown);
static SP_O0_INLINE void sp_kwargs_verify_lit(sp_RbVal h, const char *const *allowed, const char *const *required,
                                 const char *const *lit, const char *const *unk, int check_unknown) {
  sp_kwargs_verify_at(h, allowed, required, lit, unk, -1, check_unknown);
}
static SP_O0_INLINE void sp_kwargs_verify(sp_RbVal h, const char *const *allowed, const char *const *required,
                             const char *const *lit, int check_unknown) {
  sp_kwargs_verify_lit(h, allowed, required, lit, NULL, check_unknown);
}
/* `**h` into a **kwrest, where h is a Hash only known at run time: merge its
   entries into the keyword-rest being collected. nil carries no keywords, as
   in CRuby; anything else converts through its #to_hash
   (sp_kw_splat_conv) or is CRuby's TypeError. The keyword-rest is
   Symbol-keyed, so a key of another kind is refused loudly rather than
   dropped. */
void sp_kwrest_merge_poly(sp_SymPolyHash *dst, sp_RbVal h);
/* sp_kwrest_merge_poly into a hash of any key: the keywords of a Data or
   Struct construction, merged in source order, keep a String key, which
   the member reads and sp_kw_splat_check take by name and a keyword_init:
   false Struct keeps in its Hash. */
void sp_kw_merge_any(sp_PolyPolyHash *dst, sp_RbVal h);
sp_PolyArray *sp_poly_values(sp_RbVal v);
static SP_O0_INLINE sp_PolyPolyHash*sp_PolyPolyHash_replace(sp_PolyPolyHash*h,sp_PolyPolyHash*o){if (SP_UNLIKELY(!h)) sp_nil_recv("replace"); if (h==o)return h;SP_GC_ROOT(h);SP_GC_ROOT(o);sp_PolyPolyHash_clear(h);h->ident=o?o->ident:FALSE;if(o)for(sp_int i=0;i<SP_HLEN(o);i++)sp_PolyPolyHash_set(h,o->keys[o->order[i]],o->vals[o->order[i]]);return h;}
sp_PolyPolyHash*sp_PolyPolyHash_dup(sp_PolyPolyHash*h);
/* Issue #738: poly_poly_hash inspect using sp_poly_inspect on each
   k,v. Output mirrors Ruby's `{k => v, ...}` for non-symbol keys and
   `{k: v, ...}` shorthand for symbol keys. */
const char *sp_poly_inspect(sp_RbVal v);
const char*sp_PolyPolyHash_inspect(sp_PolyPolyHash*h);
/* Issue #738: Hash#invert -- swap keys and values. Returns a
   poly_poly_hash so any (key, value) pair shape is uniformly
   representable. str_str_hash_invert lives above (line ~1132)
   and stays as a same-type round-trip. */
sp_PolyPolyHash *sp_StrIntHash_invert_poly(sp_StrIntHash *h);
sp_PolyPolyHash *sp_IntStrHash_invert(sp_IntStrHash *h);
static SP_O0_INLINE sp_bool sp_PolyPolyHash_eq(sp_PolyPolyHash *a, sp_PolyPolyHash *b) {
  if (a == b) return TRUE;
  if (!a || !b || a->len != b->len) return FALSE;
  if (a->len == 0) return TRUE;
  return sp_poly_hash_eq_cross(sp_box_obj(a, SP_BUILTIN_POLY_POLY_HASH), sp_box_obj(b, SP_BUILTIN_POLY_POLY_HASH), FALSE);
}
/* --- cross-variant hash equality ------------------------------------------
   Boxed key/value of the i-th insertion-ordered pair, per variant. */
void sp_poly_hash_pair_i(sp_RbVal h, sp_int i, sp_RbVal *k, sp_RbVal *v);
/* i-th iteration element of a poly receiver: for a hash, the boxed [key, value]
   pair (so a block sees `|pair|` or auto-splats to `|k, val|`, matching CRuby);
   for anything else, the plain element read. Hash pairs must enumerate by
   insertion index, not integer-key lookup, which sp_poly_arr_get_hash does
   (#2873). */
sp_RbVal sp_poly_iter_elem(sp_RbVal recv, sp_int i);
/* Probe a boxed key in a hash of any variant; *found distinguishes a missing
   key from a nil value (Hash#== requires presence). A key whose boxed kind
   cannot exist in the variant (an int key in a string-keyed hash) is absent. */
sp_RbVal sp_poly_hash_probe(sp_RbVal h, sp_RbVal k, sp_bool *found);
sp_bool sp_poly_hash_eq_cross(sp_RbVal a, sp_RbVal b, sp_bool eql);

/* JSON serialization now lives in lib/sp_json.c. It owns no container types and
   reaches them only through these generic readers, registered into the sp_json_*
   hooks below. sp_json_kind classifies a boxed value (1=array, 2=hash, 0=other);
   sp_poly_hash_pair yields a hash's boxed (key,value) at insertion index i.
   SYM_INT/SYM_STR hashes are not listed -> kind 0 -> null, as before. */
/* sp_json_kind: moved to lib/sp_cold.c */
int sp_json_kind(sp_RbVal v);
void sp_poly_hash_pair(sp_RbVal v, sp_int i, sp_RbVal *k, sp_RbVal *out);
/* JSON.parse object builders: a string-keyed poly hash (the parser owns the
   key strings; StrPolyHash stores the pointer without copying). */
static SP_O0_INLINE sp_RbVal sp_json_new_strhash(void) {
  return sp_box_obj(sp_StrPolyHash_new(), SP_BUILTIN_STR_POLY_HASH);
}
static SP_O0_INLINE void sp_json_strhash_set(sp_RbVal h, const char *k, sp_RbVal v) {
  sp_StrPolyHash_set((sp_StrPolyHash *)h.v.p, k, v);
}
/* JSON.parse(symbolize_names: true): deep-convert every parsed object's
   string keys to symbols. Objects become fresh SymPolyHashes (values
   recursed); arrays recurse in place (the parse output is freshly owned);
   scalars pass through. Interning goes through sp_json_sym_intern_fn (the
   symbol table lives in the generated TU; sp_tu_init installs the hook
   before any user code runs). */
sp_RbVal sp_json_symbolize(sp_RbVal v);
extern sp_RbVal sp_json_parse_limit(const char *s, sp_int max_nesting);
extern sp_RbVal sp_json_parse_with(const char *s, sp_int max_nesting, int allow_duplicate_key,
                                   int allow_nan, int allow_trailing_comma, int allow_control_characters);
/* JSON.generate(obj, opts) and JSON.pretty_generate(obj, opts): the options
   read as Ruby 4.0's bundled json (2.18) reads them, in its State#configure.
   ascii_only, script_safe (and its other name escape_slash), allow_nan and
   max_nesting are honoured; buffer_initial_length changes nothing, nor does
   a true allow_duplicate_key (the writer writes every key, as that json does
   by default). An option Spinel would ignore while that json's answer
   changes -- a layout String other than the one the call writes, strict,
   as_json, a depth to start from, a false allow_duplicate_key (which raises
   on a duplicate there) -- raises ArgumentError by name, as JSON.parse's do.
   A name that json does not know is ignored, as there (sort_keys among them,
   which json 3 reads). nil and false are no options.
   MODE: 1 for pretty_generate; 2 for a builtin's #to_json(state), which
   reads a Hash as these options and takes anything else for no options
   (CRuby's State.from_state), where generate refuses it; with 4, V is a
   String that json's Object#to_json writes, which has no layout, depth or
   keys, so an option of those is read and changes nothing, as there. */
extern const char *sp_json_generate_with(sp_RbVal v, int esc, int allow_nan, int limit_set, sp_int max_nesting, int pretty);
static SP_O0_INLINE SP_NOINLINE SP_NORETURN void sp_json_gen_unsupported(const char *name, int pretty) {
  sp_raise_cls("ArgumentError", sp_sprintf("unsupported JSON.%s option: %s", pretty ? "pretty_generate" : "generate", name));
}
/* indent / space / space_before / object_nl / array_nl: nil, false and ""
   are the empty String; anything else but a String is a TypeError. WANT is
   what the call writes there. */
static inline int sp_json_gen_layout_ok(sp_RbVal value, const char *want) {
  if (!sp_poly_truthy(value)) return want[0] == 0;
  if (!sp_rbval_is_string(value))
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected String)", sp_poly_class_name(value)));
  const char *bytes = sp_rbval_string_bytes(value);
  size_t n = sp_str_byte_len(bytes);
  return n == strlen(want) && memcmp(bytes, want, n) == 0;
}
static inline const char *sp_json_generate_options(sp_RbVal v, sp_RbVal options, int mode) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(options);
  int pretty = mode & 1, text = mode & 4;
  int esc = 0, allow_nan = 0, limit_set = 0;
  sp_int limit = 0;
  int is_hash = options.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(options.cls_id);
  if (sp_poly_truthy(options) && !is_hash && !(mode & 2))
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Hash)", sp_poly_class_name(options)));
  if (is_hash) {
    for (sp_int i = 0; i < sp_poly_length(options); i++) {
      sp_RbVal key, value; sp_poly_hash_pair(options, i, &key, &value);
      SP_GC_ROOT_RBVAL(key); SP_GC_ROOT_RBVAL(value);
      const char *name = key.tag == SP_TAG_SYM ? sp_sym_name_fn((sp_sym)key.v.i) : NULL;
      /* pretty_generate lays out with CRuby's PRETTY_GENERATE_OPTIONS, which
         an option of the caller's replaces */
      const char *layout = !name ? NULL :
        !strcmp(name, "indent") ? (pretty ? "  " : "") :
        !strcmp(name, "space") ? (pretty ? " " : "") :
        !strcmp(name, "space_before") ? "" :
        !strcmp(name, "object_nl") || !strcmp(name, "array_nl") ? (pretty ? "\n" : "") : NULL;
      if (layout) { if (!sp_json_gen_layout_ok(value, layout) && !text) sp_json_gen_unsupported(name, pretty); }
      else if (name && !strcmp(name, "ascii_only")) { if (sp_poly_truthy(value)) esc |= 1; else esc &= ~1; }
      else if (name && (!strcmp(name, "script_safe") || !strcmp(name, "escape_slash"))) {
        if (sp_poly_truthy(value)) esc |= 2; else esc &= ~2;
      }
      else if (name && !strcmp(name, "allow_nan")) allow_nan = sp_poly_truthy(value);
      else if (text && name && (!strcmp(name, "max_nesting") || !strcmp(name, "depth") || !strcmp(name, "strict") ||
                                !strcmp(name, "allow_duplicate_key"))) { }
      else if (text && name && !strcmp(name, "as_json")) {
        /* (a Proc, or a Symbol, a Method or a Hash, which json converts with to_proc; a String never reaches it) */
        if (sp_poly_truthy(value) && value.tag != SP_TAG_SYM &&
            !(value.tag == SP_TAG_OBJ && (value.cls_id == SP_BUILTIN_PROC || value.cls_id == SP_BUILTIN_METHOD ||
                                          sp_poly_is_hash_kind(value.cls_id))))
          sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Proc", sp_convert_src_name(value)));
      }
      else if (name && !strcmp(name, "max_nesting")) {
        limit_set = 1;
        limit = sp_poly_truthy(value) ? sp_poly_to_int_arg(value) : 0;
      }
      else if (name && !strcmp(name, "depth")) {
        if (sp_poly_truthy(value) && sp_poly_to_int_arg(value) != 0) sp_json_gen_unsupported(name, pretty);
      }
      else if (name && (!strcmp(name, "strict") || !strcmp(name, "as_json"))) {
        if (sp_poly_truthy(value)) sp_json_gen_unsupported(name, pretty);
      }
      else if (name && !strcmp(name, "allow_duplicate_key")) {
        if (!sp_poly_truthy(value)) sp_json_gen_unsupported(name, pretty);
      }
      /* buffer_initial_length, and any name json does not know, change nothing */
    }
  }
  return sp_json_generate_with(v, esc, allow_nan, limit_set, limit, pretty);
}
/* The walk w's ascii_only and script_safe as a Hash of generate's options, nil where it has neither: what the
   to_json hook passes a method whose super is json's Object#to_json, in a program that makes no JSON::State. */
extern int sp_json_walk_esc(void *w);
static inline sp_RbVal sp_json_walk_options(void *w) {
  int esc = sp_json_walk_esc(w);
  if (!esc || !sp_json_sym_intern_fn) return sp_box_nil();
  sp_SymPolyHash *h = sp_SymPolyHash_new();
  SP_GC_ROOT(h);
  if (esc & 1) sp_SymPolyHash_set(h, sp_json_sym_intern_fn("ascii_only"), sp_box_bool(TRUE));
  if (esc & 2) sp_SymPolyHash_set(h, sp_json_sym_intern_fn("script_safe"), sp_box_bool(TRUE));
  return sp_box_obj(h, SP_BUILTIN_SYM_POLY_HASH);
}
/* A program with no poly, Array or Hash type anywhere (SP_TU_NO_POLY_RENDER,
   or SP_TU_NO_POLY_VALUES where it has classes or Symbols) holds no value
   for these hooks to walk or render, and JSON.parse and Marshal.load, which
   build them, answer a poly value; it installs none of them, so the walkers
   and renderers stay out of the link. */
#if !defined(SP_TU_NO_POLY_RENDER) && !defined(SP_TU_NO_POLY_VALUES)
void sp_json_install_rt_hooks(void);   /* lib/sp_poly_cold.c */
SP_CONSTRUCTOR static void sp_json_install_hooks(void) {
  sp_json_len_fn = sp_poly_length;
  /* the other readers, the inspect and to_s renderers and the JSON.parse
     builders: the archive's own, installed there so that this unit does not
     compile an out-of-line copy of sp_poly_arr_get and the two builders just
     to take their addresses */
  sp_json_install_rt_hooks();
}
#endif

#include "sp_setjmp.h"
/* The begin/rescue/ensure handler stack, SP_EXC_STACK_MAX deep (sp_exc_ctx.h).
   Each entry holds a jmp_buf (200-300 bytes on common targets) plus the
   parallel arrays below, defined once in lib/sp_exc.c rather than in every
   generated program. The depth that matters is the deepest nesting of
   simultaneously active handlers, not the number of begin blocks in the
   source. Pushes are bounds-checked, so a program that nests deeper raises
   SystemStackError (sp_stack_too_deep). The program refers to the depths the
   archive was built with, so a program compiled with another one fails to
   link rather than indexing a stack of another size. */
SP_CONSTRUCTOR static void sp_exc_depths_agree(void) {
  (void)*(const volatile int *)&SP_EXC_DEPTHS_SYM(SP_EXC_STACK_MAX, SP_CATCH_STACK_MAX);
}
/* Per-worker (SP_TLS) in the threaded build: this is the active exception/ensure
   handler stack of the thread currently executing. It is swapped per fiber by
   sp_exc_ctx_save/load, which assumes a single active stack -- true at N=1, but
   with N>1 every OS worker runs a fiber concurrently, so each needs its own.
   Empty (plain static, byte-identical) in the single-threaded build. */
extern SP_TLS jmp_buf sp_exc_stack[SP_EXC_STACK_MAX];
extern SP_TLS const char *sp_exc_msg[SP_EXC_STACK_MAX];
/* GC-root watermark at each handler's entry: a raise longjmps past the
   __attribute__((cleanup)) pops of SP_GC_ROOT locals in the unwound frames,
   so the landing restores sp_gc_nroots from the popped slot. A side array
   (not a per-region C local) so protected regions add no stack locals --
   an extra local per region measurably shifts hot-function frames. */
extern SP_TLS int sp_exc_rootmark[SP_EXC_STACK_MAX];
#ifdef SP_CEXT
extern SP_TLS sp_cext_arena_mark sp_exc_cextmark[SP_EXC_STACK_MAX];
#endif
extern SP_TLS volatile int sp_exc_top;
extern SP_TLS const char *sp_exc_cls[SP_EXC_STACK_MAX];
extern SP_TLS volatile const char *sp_last_exc_cls;
/* The raised exception OBJECT, carried alongside (cls,msg) so a user
   exception subclass keeps its ivars across raise -> rescue (#1415).
   NULL for a bare string/builtin raise, which reconstructs on catch.
   sp_pending_exc_obj is set by sp_raise_exc just before the longjmp and
   consumed into the per-frame slot by sp_raise_cls. */
extern SP_TLS void *sp_exc_obj[SP_EXC_STACK_MAX];
extern SP_TLS void *sp_pending_exc_obj;
/* The exception currently being handled (set by a rescue body), and the cause
   captured for the next raised exception -- Exception#cause threads the former
   into a newly raised exception's `cause` field. */
extern SP_TLS void *sp_pending_cause;
/* The exception unwinding through an `ensure` body: a raise from inside that
   body takes it as its cause, the way a raise inside a rescue takes $! (#3745). */
extern SP_TLS void *sp_inflight_cause;
static inline void sp_inflight_restore(void **p) { sp_inflight_cause = *p; }
/* An exception passing on (a rescue that does not match it, a modifier
   rescue that catches StandardError only): sp_raise_cls raises it again from
   the landing, and snapshotting the stack there replaced the frames below
   with the landing's own -- a debug build's backtrace named the rescuing
   method and up, never the statement that raised (#5084). The pass-through
   sets this so the raise keeps the snapshot it already has, and the cause
   it was raised with. */
extern SP_TLS int sp_bt_keep;
/* `raise ..., cause: exc`: the explicit cause overrides the implicit
   currently-handled exception for exactly one raise. The `_set` flag records
   that a cause: was given at all, so `cause: nil` suppresses the implicit cause
   rather than reading as "no cause given" (#2990). */
extern SP_TLS void *sp_explicit_cause;
extern SP_TLS int sp_explicit_cause_set;
/* Set by an ensure that resumes an exception it ran for: the propagation
   goes on, not a new raise, so the exception keeps the cause it was raised
   with, nil among them, where a raise in a rescue clause takes the handled
   one (#8375). */
extern SP_TLS int sp_reraise_continues;
/* The exception handled at each active rescue-body depth (CRuby's per-rescue
   errinfo). The "currently handled" exception -- what Exception#cause threads --
   is the innermost: sp_rescue_sp>0 ? sp_exc_handling[sp_rescue_sp-1] : NULL. A
   depth stack, NOT indexed by sp_exc_top: a rescue body runs with its begin frame
   already popped, so nested rescue bodies share an sp_exc_top. Pushed on rescue
   entry; popped on every exit -- fall-through, return/break/next/retry (codegen
   pops sp_rescue_sp), and raise-out (the landing restores sp_rescue_mark). */
extern SP_TLS void *sp_exc_handling[SP_EXC_STACK_MAX];
extern SP_TLS int sp_rescue_sp;
/* sp_rescue_sp captured at each begin frame's arm, restored on that frame's
   exception landing so a rescue body that exits by raising doesn't leak its push
   (a side array beside the handler stack, mirroring sp_exc_rootmark). */
extern SP_TLS int sp_rescue_mark[SP_EXC_STACK_MAX];
/* The container-walk path's depth (sp_inspect.h) at each handler's arm. Any
   non-local exit out of a guarded walk -- a raise, a throw, a break out of a
   block, a proc's non-local return -- longjmps past the sp_poly_recur_pop calls,
   and the frames left behind would make the NEXT walk over the same objects
   print "[...]", call two different arrays equal, or raise "recursive array
   join" for a structure that never repeated. So EVERY stack that can be landed
   on records the depth where its arm was armed, and every longjmp into one
   restores it: this array beside sp_exc_stack, sp_catch_recur_mark beside the
   catch stack, sp_brk_recur_mark beside the break scopes, and a field on the
   proc-return home node. The exception, catch and break arms are all opened by
   a runtime call (sp_exc_check_depth, sp_catch_check_depth, sp_brk_push), so
   only the proc-return home -- a struct the method builds on its own C stack --
   needs a line in generated code. */
extern SP_TLS int sp_poly_recur_mark[SP_EXC_STACK_MAX];
/* sp_poly_recur_unwind and sp_cur_handled: lib/sp_exc_ctx.h */
/* `$!`: the exception being handled. A thread or fiber being killed
   unwinds through its ensures by the kill signal, which is no exception to
   the program: CRuby's $! is nil there (#8378). */
static SP_INLINE void *sp_errinfo(void) {
  void *h = sp_cur_handled();
  return h && strcmp(((sp_Exception *)h)->cls_name, "FiberKillSignal") == 0 ? NULL : h;
}
extern void *sp_at_exit_errinfo;        /* lib/sp_exc.c */
/* Push a handled exception. sp_rescue_sp grows with recursion *through* rescue
   bodies (the handler stays pushed across the recursive call it makes, unlike a
   begin frame which is popped first), so a fixed SP_EXC_STACK_MAX can be reached;
   fail loudly rather than write past sp_exc_handling.
   An exception an at_exit hook handles takes the place of the one the hook
   started with: `$!` is nil once that rescue is done, until the next hook, as
   in CRuby, whose rescue clears the errinfo a hook started with. */
static SP_O0_INLINE void sp_rescue_push(void *e) {
  if (sp_rescue_sp >= SP_EXC_STACK_MAX) {
    fprintf(stderr, "rescue nesting too deep (> %d)\n", SP_EXC_STACK_MAX);
    exit(1);
  }
  if (sp_at_exit_inherited) { sp_at_exit_inherited = 0; sp_exc_handling[0] = NULL; }
  sp_exc_handling[sp_rescue_sp++] = e;
}
#if defined(SP_CEXT) && !defined(SPINEL_EXT_HOST)
int sp_cext_handled_push(void *e) {
  int mark = sp_rescue_sp; sp_rescue_push(e); return mark;
}
void sp_cext_handled_restore(int mark) { sp_rescue_sp = mark; }
#endif
/* An exit can already have popped surrounding rescue handlers.
   Drop only the exception this scope pushed for $!. */
static inline void sp_rescue_pop_if_pushed(int *pushed) { if (*pushed) sp_rescue_sp--; }
/* The exception an ensure catches to raise again once its body has run. A
   String raise carries no object until a rescue makes one, and the cause it
   was raised with (an explicit `cause:`, or the one in flight) waits in
   sp_pending_cause, which the raise again replaces: such an exception gets
   its object here, holding that cause (#8272). */
static SP_O0_INLINE SP_NOINLINE SP_COLD void *sp_exc_caught_obj_make(void) {
  sp_Exception *e = sp_exc_new_for_catch(sp_exc_cls[sp_exc_top], sp_exc_msg[sp_exc_top]);
  sp_gc_wb((void *)e); e->cause = (sp_Exception *)sp_pending_cause;
  sp_exc_obj[sp_exc_top] = e;
  return e;
}
static inline void *sp_exc_caught_obj(void) {
  sp_Exception *e = (sp_Exception *)sp_exc_obj[sp_exc_top];
  if (!sp_pending_cause) return e;
  if (!e) return sp_exc_caught_obj_make();
  /* A raise carrying an object can still have its cause pending. An
     ensure rethrows that object using the cause already attached to it. */
  if (!e->cause) {
    sp_gc_wb(e);
    e->cause = (sp_Exception *)sp_pending_cause;
  }
  return e;
}
/* Each of the fixed-depth handler stacks below raises the same way when a
   program nests deeper than its array holds: CRuby's SystemStackError, into
   the exception frame on top, which the check before every push leaves
   armed and whole; with none armed, its words on stderr, and out. One copy
   of it, called from each stack's check (lib/sp_exc.c). (sp_rescue_push
   above keeps its own older wording, which names the nesting that
   overflowed.) */
SP_NORETURN SP_COLD void sp_stack_too_deep(void);   /* lib/sp_exc.c */
/* sp_exc_check_depth: lib/sp_exc_ctx.h */
/* ---- Native backtrace formatting (spinel --debug) ---------------------- */
/* True for sp_<name> symbols that are runtime helpers, not user Ruby methods.
   A denylist of the lowercase runtime prefixes; user methods are sp_<rubyname>
   (top-level) or sp_<Class>_<method>, which don't match. Heuristic -- a leaf
   runtime frame may occasionally slip through; refine with an emitted
   user-method allowlist later. */
/* sp_bt_format (symbol->Ruby-frame formatting) moved to lib/sp_cold.c. */
sp_StrArray *sp_bt_format(void **buf, int n);

/* Backtrace captured at the most recent raise (for Exception#backtrace).
   A release build has no frames to format: it answers its raise point's
   (sp_raise_site_trace, lib/sp_exc.c), or none. */
sp_StrArray *sp_backtrace_captured(void);   /* lib/sp_exc.c */
/* A rescue's exception takes the backtrace of the raise it lands from, unless
   it has one: the frames a --debug build captured, or in a release build the
   raise point's frame alone, kept as the site and made into its backtrace
   when that is read (sp_exc_backtrace), so a rescue allocates nothing for it.
   Out of line (lib/sp_exc.c): inlined, it was compiled into every rescue site
   and into sp_at_exit_begin, ~670 RTL lines of every program. */
void sp_exc_take_backtrace(sp_Exception *e);   /* lib/sp_exc.c */

/* The current stack, captured now (for Kernel#caller). */
static SP_O0_INLINE sp_StrArray *sp_caller_now(void) {
#if SP_BT_AVAILABLE
  if (!sp_bt_enabled) return sp_StrArray_new();
  void *buf[256];
  int n = sp_bt_capture(buf, 256);
  return sp_bt_format(buf, n);
#else
  return sp_StrArray_new();
#endif
}

/* Kernel#caller(start=1, length=nil): the current call stack, dropping the
   first `start` frames (the running method itself at index 0, like CRuby's
   `caller` == `caller(1)`), then up to `length` frames. Method-granularity
   (no :lineno:), same substrate as Exception#backtrace; release builds (no
   frame symbols) return []. */
static SP_O0_INLINE sp_StrArray *sp_caller(sp_int start, sp_bool have_len, sp_int len) {
  sp_StrArray *full = sp_caller_now();
  SP_GC_ROOT(full);
  sp_StrArray *r = sp_StrArray_new();
  SP_GC_ROOT(r);
  sp_int from = start < 0 ? 0 : start;
  sp_int to = have_len ? from + (len < 0 ? 0 : len) : full->len;
  for (sp_int i = from; i < to && i < full->len; i++) sp_StrArray_push_e(r, full->data[i]);
  return r;
}

/* Non-local-unwind state (a proc `return` or `throw` in flight while it runs the
   ensures it passes over). Declared here, before sp_raise_cls, so a real raise
   can clear it -- an exception raised inside an ensure during an unwind
   supersedes that unwind. The machinery that uses it lives further down. */
struct sp_proc_home;
extern SP_TLS int sp_unwind_kind, sp_unwind_target, sp_unwind_exc_top;  /* per-worker (see sp_exc_stack) */
extern SP_TLS struct sp_proc_home *sp_unwind_home;  /* PROCRET target (THROW uses sp_unwind_target) */
SP_NORETURN void sp_unwind_resume(void);
/* forward: materialize the exception object for a raise that carried none
   (a bare `raise "msg"` / `raise Cls, msg` / builtin runtime raise), so `$!`
   and `rescue => e` bind one real object with a stable identity. The struct
   tag is used because the sp_Exception typedef is defined further down; the
   result is stored as a void* in sp_exc_obj[]. */
struct sp_Exception_s;
/* forward: run the registered at_exit hooks and answer the exit status the
   program should end with -- `status` is what the path that called it would
   have used, and a hook that exits or raises replaces it (see the drain it
   hands the table to, lib/sp_exc.c). Every path below that ends the process
   the way CRuby's `exit`, `abort` or an uncaught raise does calls it first.
   The name keeps the table's own sp_at_exit_ prefix on purpose: mc_top
   (src/codegen_util.c) reserves the first underscore-separated segment of
   every runtime symbol against a top-level `def`, and the table already
   reserves `at`. Naming this one after the verb instead would have newly
   reserved that verb, renaming the emitted symbol for every program with a
   top-level method of that name. The printer below is named for the same
   reason: `exc` is reserved already, where a name built on its verb would
   newly reserve that verb. The list is built by scanning these sources for
   sp_ tokens, comments included, so a comment must not spell one either. */
static int sp_at_exit_run(int status);
extern int (*sp_at_exit_run_fn)(int);   /* lib/sp_exc.c: the raise's way to the hooks */
extern void (*sp_exit_check_ints_fn)(void);   /* lib/sp_exc.c: set by the scheduler */
extern void (*sp_exc_kill_threads_fn)(void);   /* lib/sp_exc.c: set by the scheduler */
extern int sp_at_exit_armed;            /* lib/sp_exc.c */
void *sp_exc_ending_obj(const char *cls, const char *msg, void *obj, void *cause);   /* lib/sp_exc.c */
/* A dynamic rescue operand can run another rescue using this same
   exception slot. Keep the original on the handled stack as $! while
   the operand runs, including its cause and raise site. */
static inline sp_Exception *sp_exc_match_begin(const char *cls, const char *msg) {
  sp_Exception *e = sp_exc_ending_obj(cls, msg, sp_exc_obj[sp_exc_top], sp_pending_cause);
  sp_rescue_push(e);
  sp_pending_cause = NULL;
  sp_exc_take_backtrace(e);
  return e;
}
static inline void sp_exc_match_end(sp_Exception *e, const char *cls, const char *msg) {
  sp_exc_obj[sp_exc_top] = e;
  sp_exc_cls[sp_exc_top] = cls;
  sp_exc_msg[sp_exc_top] = msg;
  sp_last_exc_cls = cls;
  sp_pending_cause = NULL;   /* e holds its own: one here is the operand's */
}
void sp_fin_run_exit(void);   /* lib/sp_gc.c: finalizers still registered at exit */
/* Print an uncaught exception in CRuby's tail format. Factored out because two
   places print it now: the end of sp_raise_cls, and a hook whose own exception
   reached the drain's protect frame. */
void sp_exc_print_uncaught(const char *cls, const char *msg, sp_StrArray *bt);   /* lib/sp_exc.c */
int sp_exc_signal_of(const char *cls, const char *msg, void *ending);   /* lib/sp_cold.c */
void sp_exc_resignal(int no);   /* lib/sp_cold.c */
void sp_raise_stack_overflow(void);   /* lib/sp_exc.c */
void sp_raise_null_fault(void);   /* lib/sp_exc.c */
SP_NORETURN SP_COLD void sp_raise_cls(const char *cls, const char *msg);   /* lib/sp_exc.c */
static SP_O0_INLINE void sp_raise(const char *msg) { sp_raise_cls("RuntimeError", msg); }

/* Unwrap a boxed Proc -- one read out of a container (#3655). */
static sp_Proc *sp_curry_to_proc(sp_Curry *cy);   /* with the curry machinery below */
sp_Proc *sp_poly_to_proc(sp_RbVal v);
sp_Proc *sp_poly_hash_to_proc(sp_RbVal h);
sp_Proc *sp_poly_default_proc_arg(sp_RbVal v);
sp_Proc *sp_default_proc_chk(sp_Proc *p);
/* The same conversion for a `&callable` ARGUMENT, where nil is not an error:
   `m(&nil)` is CRuby's way of passing no block at all, and a program whose
   block is decided at run time (`m(&(cond ? nil : pr))`) writes exactly that.
   Composition keeps the strict form above -- `f >> nil` is a TypeError there,
   as CRuby's Proc#>> says. */
static SP_O0_INLINE sp_Proc *sp_poly_to_block(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return NULL;
  /* a value that is no Proc, curried Proc or Method: CRuby's `&x` says
     the conversion it tried (`m(&7)`) */
  if (!(v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_PROC || v.cls_id == SP_BUILTIN_CURRY ||
                                v.cls_id == SP_BUILTIN_METHOD || sp_poly_is_hash_kind(v.cls_id))))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Proc", sp_poly_class_name(v)));
  if (sp_poly_is_hash_kind(v.cls_id)) return sp_poly_hash_to_proc(v);
  return sp_poly_to_proc(v);
}

/* A `&` operand converted ahead of its call (__blk_conv), as CRuby converts
   a block operand: nil, a Proc, a curried Proc and a Method as they are (the
   call turns them into its block, sp_poly_to_block); a Symbol as it is too,
   for the call to convert; a Hash through Hash#to_proc; a program object
   through its #to_proc, found at run time (the generated bridge's row 6,
   Compiler.uses_blk_conv), whatever the method's visibility, and an answer
   that is no Proc is CRuby's TypeError naming both classes. A program
   object with no #to_proc passes as it is only when `user_ok` (some class
   defines method_missing, which may answer it); any other value is the
   TypeError sp_poly_to_block raises (asked here, ahead of the call). */
sp_RbVal sp_poly_blk_conv(sp_RbVal v, int user_ok);

/* A Method read back out of a container has only its sp_BoundMethod: #owner
   and #source_location come from the facts its bind site stamped, and
   #receiver from the object's own class id (#3692). */
static SP_O0_INLINE sp_Class sp_bm_owner(sp_BoundMethod *m) {
  return m ? m->owner : SP_CLASS_NIL;
}
static SP_O0_INLINE sp_PolyArray *sp_bm_source_location(sp_BoundMethod *m) {
  if (!m || !m->src_file) return NULL;
  SP_GC_ROOT(m);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_str_new(m->src_file));
  sp_PolyArray_push(a, sp_box_int(m->src_line));
  return a;
}
/* Proc#source_location of a Proc only the run time knows (a block
   parameter, a Proc held in a variable): the literal it was built from
   (sp_proc_at), or the Method a method's to_proc holds; nil for none (a
   Symbol's to_proc), as CRuby has it. A nil block raises NoMethodError. */
sp_PolyArray *sp_proc_source_location(sp_Proc *p);
/* ...and of a boxed value: a Proc's, a Method's, nil for a curried proc */
sp_RbVal sp_poly_source_location(sp_RbVal v);
/* Proc#binding.receiver: the self the proc's block was made in, which its
   literal stamped (sp_proc_self), or the receiver of the Method a method's
   to_proc holds; ArgumentError for a proc no block made, as CRuby has it.
   The boxed form answers by its class. */
sp_RbVal sp_proc_binding_receiver(sp_Proc *p);
sp_RbVal sp_poly_binding_receiver(sp_RbVal v);
/* #parameters from the list the bind site stamped (sp_BoundMethod.params):
   [kind] or [kind, name] per entry */
sp_PolyArray *sp_bm_parameters(sp_BoundMethod *m);
/* Proc#parameters, mode as sp_proc_parameters_ids takes it, of a Method's
   proc (its capture scanned by sp_method_proc_scan), by CRuby's rule for
   it. A target with a Ruby body answers the list its bind site stamped,
   the one Method#parameters reads, with every required positional (named
   or a destructuring group) optional in the proc view. One with none
   (SP_BM_PROC_PARAMS_ARITY) answers the unnamed list of its arity in either
   view: n required, or for a negative arity -n-1 required and a rest.
   Any other proc answers its own list, and so does a Method's whose bind
   site could not tell which method it stands for (SP_BM_PROC_PARAMS_PLAIN). */
sp_PolyArray *sp_proc_parameters_of(sp_Proc *p, int mode, sp_sym req_id, sp_sym opt_id);

/* `round(half: :even)` on a BOXED number. sp_poly_round_n answers the
   half-up rule the bare `round` has; the tie-break mode is a keyword the
   typed Float and Integer paths already honour, and a boxed receiver has to
   give the same answers or the same program means two things depending on
   whether its value went through a container. An Integer receiver has no
   tie to break at n >= 0, and a Rational keeps sp_poly_round_n's arms. */
/* What `half:` was given, as the 0 even / 1 up / 2 down code the typed
   helpers take, or -1 for "no mode": the plain half-up default. CRuby reads
   a Symbol or a String and answers ArgumentError for anything else, naming
   the offending value -- a Symbol and a String by their text, everything
   else by its inspect. */
int sp_round_half_code(sp_RbVal mode);
static SP_O0_INLINE double sp_round_half_c(double x, int md) {
  if (md == 0) return sp_round_half_even(x);
  if (md == 2) return sp_round_half_down(x);
  return round(x);
}
sp_RbVal sp_int_round_half(sp_int v, sp_int nd, int mode);
sp_RbVal sp_poly_round_half_m(sp_RbVal v, sp_int n, sp_RbVal mode, int ov);
static inline sp_RbVal sp_poly_round_half(sp_RbVal v, sp_int n, sp_RbVal mode) { return sp_poly_round_half_m(v, n, mode, SP_OV_MODE); }
/* The value of the Symbol key `name` in the keyword Hash h, nil when h has
   no such key. Another key raises CRuby's ArgumentError, unknown keyword,
   with each such key listed by its inspect. */
SP_UNUSED sp_RbVal sp_kwargs_one_key(sp_RbVal h, const char *name);
/* `round(**opts)`: the `half:` of a keyword hash the compiler could not read
   through. A hash without one answers nil -- the plain half-up default --
   and any other key is CRuby's unknown-keyword ArgumentError, since `round`
   takes no other (sp_kwargs_one_key). */
static SP_O0_INLINE sp_RbVal sp_round_half_kwsplat(sp_RbVal h) {
  if (!(h.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(h.cls_id))) return sp_box_nil();
  return sp_kwargs_one_key(h, "half");
}

/* Float#round(ndigits, half: mode) on a TYPED receiver, where the mode is a
   value rather than a name the compiler could read -- a String, a Symbol out
   of a variable, a `**` hash. The literal-mode arms pick their rule at
   compile time and go through sp_float_prec_op; these answer the same, with
   the rule decided here, so `half: m` and `half: :even` agree.
   Split by the class CRuby gives the result: Float above the decimal point,
   Integer at or below it, and a boxed choice when the digit count is only
   known at run time. */
static SP_O0_INLINE double sp_float_round_half_f(double x, sp_int nd, sp_RbVal mode) {
  int md = sp_round_half_code(mode);
  return sp_float_prec_op(x, nd, md == 0 ? SP_PREC_HALF_EVEN
                                : md == 2 ? SP_PREC_HALF_DOWN : SP_PREC_ROUND);
}
static SP_O0_INLINE sp_int sp_float_round_half_i(double x, sp_int nd, sp_RbVal mode) {
  int md = sp_round_half_code(mode);
  if (isinf(x)) sp_raise_cls("FloatDomainError", x > 0 ? "Infinity" : "-Infinity");
  if (isnan(x)) sp_raise_cls("FloatDomainError", "NaN");
  if (nd == 0) return sp_float_fit_i(sp_round_half_c(x, md));
  return sp_float_round_digits_i('r', x, nd, md);
}
/* promote mode's answer for the no-digits form: an Integer too wide for the
   machine word widens to a Bignum rather than failing, exactly as the
   keyword-less `round` does (#4688). A negative digit count widens through
   sp_float_round_half_v. */
static SP_O0_INLINE sp_RbVal sp_float_round_half_p(double x, sp_RbVal mode) {
  int md = sp_round_half_code(mode);
  sp_poly_flo_domain_ck(x);
  return sp_box_f_to_int(sp_round_half_c(x, md));
}
static SP_O0_INLINE sp_RbVal sp_float_round_half_v(double x, sp_int nd, sp_RbVal mode) {
  if (nd > 0) return sp_box_float(sp_float_round_half_f(x, nd, mode));
  if (nd < 0) return sp_float_round_digits_v('r', x, nd, sp_round_half_code(mode));
  return sp_box_int(sp_float_round_half_i(x, nd, mode));
}

/* Rational#round(ndigits, half: mode) on a TYPED receiver. The three named
   helpers answer the tie-break rules and sp_rational_round_prec_mode carries
   one through a precision; these pick it from the mode as it was written.
   Split by the class CRuby gives the result, the way the Float helpers are:
   a positive precision keeps the Rational, at or below the decimal point the
   answer is an Integer, and a digit count known only at run time chooses
   there. */
static SP_O0_INLINE sp_Rational sp_rational_round_half_r(sp_Rational a, sp_int nd, sp_RbVal mode) {
  int md = sp_round_half_code(mode);
  return sp_rational_round_prec_mode(a, nd, md < 0 ? 1 : md);
}
static SP_O0_INLINE sp_int sp_rational_round_half_i(sp_Rational a, sp_int nd, sp_RbVal mode) {
  int md = sp_round_half_code(mode);
  if (nd == 0) return sp_rational_round_i_mode(a, md < 0 ? 1 : md);
  { sp_Rational q = sp_rational_round_prec_mode(a, nd, md < 0 ? 1 : md);
    return q.num / q.den; }
}
static SP_O0_INLINE sp_RbVal sp_rational_round_half_v(sp_Rational a, sp_int nd, sp_RbVal mode) {
  if (nd > 0) return sp_box_rational(sp_rational_round_half_r(a, nd, mode));
  return sp_box_int(sp_rational_round_half_i(a, nd, mode));
}

/* Integer#round(ndigits, half: mode): the mode is checked whenever a digit
   count is there, even where the rounding itself has no tie to break
   (`1.round(0, half: :bogus)` is an ArgumentError). The no-digits form is
   the one CRuby answers without looking at the keywords at all. */
static SP_O0_INLINE sp_RbVal sp_int_round_half_v(sp_int v, sp_int nd, sp_RbVal mode) {
  sp_int_round_check_ndigits(nd);
  int md = sp_round_half_code(mode);
  return sp_int_round_half(v, nd, md < 0 ? 1 : md);
}

/* `rescue *list`: the clause matches when the raised class is (or descends
   from) one named in the list. A non-class element is a TypeError, and an
   empty list matches nothing, so the exception keeps propagating (#3712). */
sp_bool sp_exc_matches_splat(const char *raised, sp_RbVal list);

/* `rescue klass`: a single operand that is not a constant. The clause matches
   when the raised class is (or descends from) the operand's class, and an
   operand that is not a class or module is a TypeError (an Array is not a
   list here, as it is only after `*`). */
static SP_O0_INLINE sp_bool sp_exc_matches_operand(const char *raised, sp_RbVal v) {
  if (v.tag != SP_TAG_CLASS)
    sp_raise_cls("TypeError", "class or module required for rescue clause");
  return sp_exc_cls_matches(raised, sp_class_val_name(v));
}

/* Issue #781: bridge between the regex compile-error path (which lives
   in the .a library and can't see the user program's static-inline
   sp_raise_cls) and the user's Ruby-level exception machinery. The
   library calls sp_re_set_error_handler at startup -- codegen emits
   the install call after the exception infrastructure is set up. */
/* Issue #846: during sp_tu_init (before main()'s setjmp scope is
   active), a bad literal `Regexp.new("[invalid")` pattern would
   route through sp_raise_cls -> "unhandled exception" + exit
   because sp_exc_top is 0. Install a startup handler that longjmps
   back to sp_tu_init's wrapping setjmp; the codegen-emitted loop
   then stashes the error per slot for a deferred raise from the
   first use site (where the user's begin/rescue is active). The
   re_compile contract requires the error callback to not return
   (otherwise the library's fall-through fprintf+exit fires) so
   we longjmp out. */
static jmp_buf sp_re_startup_jmp;
static SP_O0_INLINE void sp_re_startup_error_handler(const char *msg) {
  if (msg) {
    size_t n = strlen(msg);
    char *buf = sp_str_alloc_raw(n + 1);
    memcpy(buf, msg, n);
    buf[n] = 0;
    sp_re_startup_err = buf;
  }
  longjmp(sp_re_startup_jmp, 1);
}
extern void sp_re_set_error_handler(void (*fn)(const char *msg));
/* Everything ABOVE the window is dead by definition, so drop it rather than
   trust every pop site to. The window follows sp_exc_top up and down, and a
   slot that leaves it keeps its pointer: pop below a used slot, collect (the
   object is now unreferenced and is freed), then push back over it, and the
   window covers a dangling pointer again. Clearing wherever the window is
   handed to a collection makes that sequence impossible -- after any
   collection, a slot outside it holds nothing (#3404): the collecting worker
   clears its own here, and a worker that parks for another's collection
   clears its own when it publishes (sp_publish_worker_roots), since only the
   owner may write its thread-local window. */
void sp_exc_clear_above_window(void);   /* lib/sp_exc.c */
/* sp_Exception: first-class exception object. cls_name is a pointer
   to the per-class const string literal emitted by codegen
   (sp_class_names[] entry; not GC-managed). msg is GC-managed
   (sp_str_alloc'd). */
/* Registered by the generated program to provide user exception hierarchy. */
#ifdef SPINEL_EXT_HOST
extern const char *(*sp_user_exc_parent_fn)(const char *);
extern size_t (*sp_user_exc_layout_fn)(const char *, void (**)(void *));
extern void (*sp_user_exc_ivinit_fn)(void *);
extern void (*sp_exc_bivar_copy_fn)(void *, void *);
extern int (*sp_exc_ivar_get_fn)(void *, const char *, sp_RbVal *);
extern sp_RbVal (*sp_exc_loc_frame_fn)(void *);   /* the line a Thread::Backtrace::Location was made of */
#else
const char *(*sp_user_exc_parent_fn)(const char *) = NULL;
size_t (*sp_user_exc_layout_fn)(const char *, void (**)(void *)) = NULL;
void (*sp_user_exc_ivinit_fn)(void *) = NULL;
void (*sp_exc_bivar_copy_fn)(void *, void *) = NULL;
int (*sp_exc_ivar_get_fn)(void *, const char *, sp_RbVal *) = NULL;
sp_RbVal (*sp_exc_loc_frame_fn)(void *) = NULL;
#endif
/* Kernel#exit: raises a rescuable SystemExit carrying the status; with no
   handler in scope and no at_exit hook to read it as `$!`, it terminates
   directly (#2761). exit! stays direct. */
static void sp_raise_exc(volatile sp_Exception *ve);   /* defined below */
SP_NORETURN SP_COLD static void sp_exit_raise(int status) {
  if (sp_exc_top > 0 || sp_at_exit_armed) {
    sp_Exception *e = sp_exc_new("SystemExit", "exit");
    SP_GC_ROOT(e);
    e->result = sp_box_int((sp_int)status);
    sp_raise_exc((volatile sp_Exception *)e);
  }
  int st = sp_at_exit_run(status);
  if (sp_exc_kill_threads_fn) sp_exc_kill_threads_fn();   /* their ensures run, as at any exit */
  exit(st);
}
/* Kernel#abort: write the message to stderr, then raise a rescuable
   SystemExit with status 1 carrying that message (#3077). */
/* abort whose message the caller has written, to a $stderr of the program */
SP_NORETURN SP_COLD static void sp_abort_raise_written(const char *msg) {
  if (sp_exc_top > 0 || sp_at_exit_armed) {
    sp_Exception *e = sp_exc_new("SystemExit", msg ? msg : "exit");
    SP_GC_ROOT(e);
    e->result = sp_box_int((sp_int)1);
    sp_raise_exc((volatile sp_Exception *)e);
  }
  int st = sp_at_exit_run(1);
  if (sp_exc_kill_threads_fn) sp_exc_kill_threads_fn();
  exit(st);
}
SP_NORETURN SP_COLD static void sp_abort_raise(const char *msg) {
  if (msg) { fputs(msg, stderr); fputc('\n', stderr); }
  sp_abort_raise_written(msg);
}
/* The TypeError a raise makes when its operands are not an exception: it is
   not the exception the raise names, so an explicit `cause:` the raise
   staged is not its cause. Its cause is the exception being handled, as in
   CRuby. */
SP_NORETURN SP_COLD static void sp_raise_operand_type(const char *msg) {
  sp_explicit_cause = NULL; sp_explicit_cause_set = 0;
  sp_raise_cls("TypeError", msg);
}
static SP_O0_INLINE void sp_raise_exc(volatile sp_Exception *ve) {
  sp_sig_async_ok = 0;   /* see sp_raise_cls */
  sp_Exception *e = (sp_Exception *)ve;
  /* `raise nil`, or a raise of an Exception slot that holds nil */
  if (!e) sp_raise_operand_type("exception class/object expected");
  /* A frozen exception given a backtrace (set_backtrace) is raised as an
     unfrozen copy, which takes the cause, as CRuby raises it; one with no
     backtrace is raised itself and takes none */
  if ((e->backtrace || e->raise_site) && sp_gc_is_frozen(e)) {
    sp_Exception *src = e; SP_GC_ROOT(src);
    sp_Exception *cp = sp_exc_dup(src); SP_GC_ROOT(cp);
    /* the ivars kept in a table beside the object (instance_variable_set
       by a computed name) go with the copy, as sp_exc_exception's do */
    if (sp_exc_bivar_copy_fn) sp_exc_bivar_copy_fn(src, cp);
    sp_gc_wb((void *)cp);
    e = cp;
  }
  /* Carry the object so a user subclass keeps its ivars across the
     longjmp; sp_raise_cls moves it into the current frame's slot. */
  sp_pending_exc_obj = (void *)e;
  /* a message never given is the class name, as #message answers it */
  sp_raise_cls(e->cls_name, sp_exc_raise_msg(e));
}
/* An ensure may be unwinding a different exception from the one
   caught by the surrounding rescue. Raise the active object, including
   the ordinary copy rules for a frozen exception with a backtrace. */
static SP_NORETURN SP_COLD SP_UNUSED void sp_raise_bare(void) {
  sp_Exception *e = sp_cur_handled();
  if (!e) sp_raise_cls("RuntimeError", sp_exc_no_msg);
  sp_raise_exc(e);
  SP_UNREACHABLE();
}

/* A dispatcher's raise of NoMethodError for a call that finds no method,
   out of line so the call that does not raise carries nothing for it: the
   error names the method and holds the receiver and the call's arguments,
   the n that follow (passed as values, so the caller keeps no array for
   them), or a rest dispatcher's rest array and keywords (a non-empty hash is
   the last argument). The caller passes operands that allocate nothing, but
   some are heap values nothing else holds (an interpolated message, a
   temporary receiver), so each is rooted on entry, before the first
   allocation here. */
SP_NORETURN SP_COLD void sp_raise_nomethod_obj(const char *msg, sp_RbVal name, sp_RbVal recv, sp_PolyArray *a);
/* A class method's super that finds no method: the NoMethodError naming the
   receiving class cls and the method name, whose message is built when it is
   read (sp_exc_msg_deferred), as CRuby's is, so the raise runs nothing of the
   program's */
SP_NORETURN SP_COLD void sp_raise_super_nomethod(sp_Class cls, const char *name);
SP_NORETURN SP_COLD void sp_raise_super_nomethod_args(sp_Class cls, const char *name, sp_PolyArray *a, int ordinary);
/* A raise with an explicit `cause:` stages its cause (cz, NULL for
   `cause: nil`) through these _cz entries once its operands have run (see
   sp_raise_cls_cz). */
#define SP_CAUSE_STAGE(cz) (sp_explicit_cause = (cz), sp_explicit_cause_set = 1)
SP_NORETURN SP_COLD void sp_raise_nomethod_va(int czset, void *cz, const char *msg, sp_RbVal name, sp_RbVal recv, sp_int n, va_list ap);
SP_NORETURN SP_COLD SP_NOINLINE static void sp_raise_nomethod_call(const char *msg, sp_RbVal name, sp_RbVal recv, sp_int n, ...) {
  va_list ap;
  va_start(ap, n);
  sp_raise_nomethod_va(0, NULL, msg, name, recv, n, ap);
}
SP_NORETURN SP_COLD SP_NOINLINE static void sp_raise_nomethod_call_cz(void *cz, const char *msg, sp_RbVal name, sp_RbVal recv, sp_int n, ...) {
  va_list ap;
  va_start(ap, n);
  sp_raise_nomethod_va(1, cz, msg, name, recv, n, ap);
}
SP_NORETURN SP_COLD void sp_raise_nomethod_rest_c(int czset, void *cz, const char *msg, sp_RbVal name, sp_RbVal recv, sp_RbVal rest, sp_RbVal kw);
SP_NORETURN SP_COLD SP_NOINLINE static void sp_raise_nomethod_call_rest(const char *msg, sp_RbVal name, sp_RbVal recv, sp_RbVal rest, sp_RbVal kw) {
  sp_raise_nomethod_rest_c(0, NULL, msg, name, recv, rest, kw);
}
SP_NORETURN SP_COLD SP_NOINLINE static void sp_raise_nomethod_call_rest_cz(void *cz, const char *msg, sp_RbVal name, sp_RbVal recv, sp_RbVal rest, sp_RbVal kw) {
  sp_raise_nomethod_rest_c(1, cz, msg, name, recv, rest, kw);
}
/* e.message as the String handle it holds (sp_Exception.msg_h), from the
   shared dispatch's stored message, which tells a message given from one
   never given (sp_exc_msg_absent). A message given is kept as the
   exception's handle, even one that spells the class name, frozen when the
   message is, so a change through it shows in the next #message; the class
   name answered for none is a new String each time, as in CRuby, and is not
   kept. */
static inline sp_String *sp_exc_kept_message_handle(sp_Exception *e) {
  if (!e) return sp_String_new_fresh(sp_str_empty);
  if (e->msg_h) return (sp_String *)e->msg_h;
  SP_GC_ROOT(e);
  const char *m = sp_exc_message(e);
  int fz = sp_str_is_frozen_val(m);
  sp_String *h = sp_String_new_fresh(m);
  if (fz) sp_String_freeze(h);
  if (!sp_exc_msg_absent(e)) sp_exc_attach_msg((void *)e, (void *)h);
  return h;
}

/* A shared dispatch returns the stored message object without a byte copy.
   An absent message still answers a fresh class-name String each time. */
static inline sp_String *sp_exc_stored_message_handle(sp_Exception *e) {
  if (!e || sp_exc_msg_absent(e)) return sp_exc_kept_message_handle(e);
  if (e->msg_h) return (sp_String *)e->msg_h;
  SP_GC_ROOT(e);
  sp_String *h = sp_String_new_shared(e->msg);
  sp_exc_attach_msg(e, h);
  return h;
}

static inline sp_RbVal sp_exc_message_idbox(sp_Exception *e) {
  return sp_box_nullable_obj(sp_exc_stored_message_handle(e), SP_BUILTIN_STRBUF);
}

/* SystemCallError#initialize, as CRuby's syserr_initialize runs it for an
   exception of class `cls` below SystemCallError, taking (msg = nil, func =
   nil): the Errno number is read through the class first -- a class of the
   program directly under SystemCallError finds the Errno MODULE there, and
   converting it is a TypeError -- then the message is the C library's text
   for that number, with " @ func - msg" when a message is given (func alone
   is dropped). The message must be a String or nil; func is rendered. */
static SP_O0_INLINE const char *sp_syserr_msg_v(const char *cls, sp_RbVal msg, sp_RbVal func) {
  SP_GC_ROOT_RBVAL(msg); SP_GC_ROOT_RBVAL(func);
  sp_int num = 0;
  int k = sp_syserr_kind(cls, &num);
  if (k == SP_SYSERR_BARE) sp_raise_cls("TypeError", "no implicit conversion of Module into Integer");
  const char *m = sp_poly_arg_str_or_null(msg);
  SP_GC_ROOT(m);
  const char *f = (m && func.tag != SP_TAG_NIL) ? sp_poly_to_s(func) : NULL;
  SP_GC_ROOT(f);
  return sp_syserr_text(k == SP_SYSERR_NUM, num, f, m);
}
/* the same from a call's arguments, which a subclass of SystemCallError
   takes as (msg = nil, func = nil) */
static SP_O0_INLINE const char *sp_syserr_msg_a(const char *cls, sp_int argc, const sp_RbVal *av) {
  if (argc > 2)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 0..2)",
                                             (long long)argc));
  return sp_syserr_msg_v(cls, argc > 0 ? av[0] : sp_box_nil(), argc > 1 ? av[1] : sp_box_nil());
}
/* `super(msg, func)` in the initialize of a program's class below
   SystemCallError: the message above, and the #errno it stores */
static SP_O0_INLINE const char *sp_syserr_super(sp_Exception *self, sp_int argc, const sp_RbVal *av) {
  SP_GC_ROOT(self);
  const char *m = sp_syserr_msg_a(self->cls_name, argc, av);
  sp_gc_wb((void *)self);
  self->msg = sp_str_retained(m);
  self->xkey = sp_box_nil();
  sp_exc_syserr_init(self);
  return m;
}
/* SystemExit#initialize, for it and the program's classes below it: a leading
   true, false or number is the status, and what is left goes to
   Exception#initialize, which takes one message. Anything else leads as that
   message, with status 0. */
const char *sp_sysexit_super(sp_Exception *self, sp_int argc, const sp_RbVal *av);
/* KeyError#, NameError#, NoMethodError# and FrozenError#initialize, for the
   program's classes below them. As CRuby reads them: NoMethodError takes its
   private flag and its args off the end, NameError its name, and what is left
   goes to Exception#initialize, which takes one message. A key or a receiver
   the keywords do not give stays unrecorded, and its reader raises. `kw` is
   the call's keywords as a boxed Hash, nil for none. */
const char *sp_exc_attrs_super(sp_Exception *self, sp_int argc, const sp_RbVal *av, sp_RbVal kw);
/* SystemCallError.new(msg, errno = nil, func = nil): an errno with an Errno
   class builds an instance of that class (SystemCallError.new("x", 2) is an
   Errno::ENOENT); #errno answers the errno as given. A lone Integer is the
   errno, not the message. */
sp_Exception *sp_syserr_new_v(sp_int argc, const sp_RbVal *av);
/* a raise or `.new` through a Class value: the family builds as above */
sp_Exception *sp_syserr_build(const char *cls, sp_int argc, const sp_RbVal *av);
/* Kernel#raise with a runtime-typed (poly) operand: a String raises
   RuntimeError with it, a carried exception object re-raises as itself,
   anything else is CRuby's TypeError. */
SP_NORETURN SP_COLD void sp_raise_poly(sp_RbVal v);
/* Kernel#raise(klass_or_exc, msg) with a runtime-typed first operand: a Class
   value raises that class with the message, an exception object raises
   exc.exception(msg). A nil message falls back to the class name. */
SP_NORETURN SP_COLD void sp_raise_poly_msg(sp_RbVal v, sp_RbVal m);
/* A dynamic exception class keeps a boxed String message by its handle,
   just as a typed raise does. */
SP_NORETURN SP_COLD void sp_raise_poly_msg_h(sp_RbVal v, sp_RbVal m);
/* A raise with an explicit `cause:` stages the cause here, once its
   operands have run: the argument list of the call below is evaluated
   before the call, so a raise inside an operand (a method that raises, or
   one that rescues its own raise) does not see the cause, and the cause is
   not cleared before the raise it belongs to. cz is the cause, NULL for
   none (`cause: nil`); the caller holds it rooted. */
SP_NORETURN SP_COLD static void sp_raise_cls_cz(void *cz, const char *cls, const char *msg) {
  SP_CAUSE_STAGE(cz); sp_raise_cls(cls, msg);
}
SP_NORETURN SP_COLD static void sp_raise_cz(void *cz, const char *msg) {
  SP_CAUSE_STAGE(cz); sp_raise_cls("RuntimeError", msg);
}
/* The same raises, written by the program itself (`raise Cls, msg`, `raise
   "msg"`): sp_raise_cls does not run a reopened initialize on what it builds
   for these (sp_user_exc_reinit), which is for the errors the runtime raises. */
SP_NORETURN SP_COLD static void sp_raise_cls_u(const char *cls, const char *msg) {
  sp_exc_user_raise = 1; sp_raise_cls(cls, msg);
}
SP_NORETURN SP_COLD static void sp_raise_cls_u_cz(void *cz, const char *cls, const char *msg) {
  SP_CAUSE_STAGE(cz); sp_exc_user_raise = 1; sp_raise_cls(cls, msg);
}
SP_NORETURN SP_COLD static void sp_raise_u(const char *msg) {
  sp_exc_user_raise = 1; sp_raise_cls("RuntimeError", msg);
}
SP_NORETURN SP_COLD static void sp_raise_u_cz(void *cz, const char *msg) {
  SP_CAUSE_STAGE(cz); sp_exc_user_raise = 1; sp_raise_cls("RuntimeError", msg);
}
/* A typed raise using a String message keeps its object for Exception#message.
   The boxed dummy result lets this diverging call feed any expression slot. */
SP_NORETURN SP_COLD static sp_RbVal sp_raise_cls_handle(const char *cls, sp_String *msg) {
#if defined(SP_EXC_ABORT) && !defined(SP_EXC_ABORT_REPORT)
  /* nothing can rescue it: no object to keep, print and trap (sp_raise_cls) */
  sp_raise_cls(cls, msg ? sp_strbuf_read(msg) : NULL);
#endif
  SP_GC_ROOT(msg);
  sp_Exception *e = sp_exc_new_for_catch(cls, sp_exc_msg_given(sp_strbuf_read(msg)));
  /* (the program's `raise KeyError, msg` records no key or receiver: #key raises, as in CRuby) */
  e->has_key = 0; e->has_recv = 0;
  sp_raise_exc((sp_Exception *)sp_exc_attach_msg(e, msg));
  SP_UNREACHABLE();
}
/* `C.new(m)` with a boxed m, e the exception built with its text: a String is the message itself, held as its
   handle, as a typed one is (sp_exc_attach_msg), so `e.message.equal?(m)` and a later `m << x` show it; anything
   else keeps the text e was built with */
SP_UNUSED static void *sp_exc_attach_msg_poly(void *e, sp_RbVal m) {
  if (e && sp_rbval_is_string(m) && m.v.p) sp_exc_attach_msg(e, m.v.p);
  return e;
}
/* Exception#exception(m) with a boxed m that is not the receiver: nil is
   no message; a String is the message itself, held as its handle (as
   `C.new(s)` holds it), so a later `s << x` shows in the copy's message;
   anything else is its #to_s. */
SP_UNUSED static SP_O0_INLINE sp_Exception *sp_exc_exception_poly(sp_Exception *e, sp_RbVal m) {
  if (m.tag == SP_TAG_NIL) return sp_exc_exception(e, &("\xff")[1]);
  if (sp_rbval_is_string(m) && m.v.p) {
    sp_String *h = (sp_String *)m.v.p;
    SP_GC_ROOT(h);
    return (sp_Exception *)sp_exc_attach_msg(sp_exc_exception(e, sp_exc_msg_given(sp_String_cstr(h))), h);
  }
  return sp_exc_exception(e, sp_exc_msg_given(sp_poly_to_s(m)));
}
SP_NORETURN SP_COLD static sp_RbVal sp_raise_cls_handle_cz(void *cz, const char *cls, sp_String *msg) {
  SP_CAUSE_STAGE(cz);
  sp_raise_cls_handle(cls, msg);
}
SP_NORETURN SP_COLD static void sp_raise_exc_cz(void *cz, volatile sp_Exception *e) {
  SP_CAUSE_STAGE(cz); sp_raise_exc(e); SP_UNREACHABLE();
}
SP_NORETURN SP_COLD static void sp_raise_poly_cz(void *cz, sp_RbVal v) {
  SP_CAUSE_STAGE(cz); sp_raise_poly(v);
}
SP_NORETURN SP_COLD void sp_raise_poly_msg_h_cz(void *cz, sp_RbVal v, sp_RbVal m);
/* Raise StopIteration carrying the iteration's return value as #result
   (lib/sp_exc.c). In the archive rather than here: every program compiled its
   own copy, and it was one of the largest functions a small program compiled. */
SP_NORETURN void sp_raise_stop_iteration(sp_RbVal result);

/* Builtin detailed_message's option validation precedes message rendering. */
static SP_O0_INLINE sp_Exception *sp_exc_detailed_receiver(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id)))
    return (sp_Exception *)v.v.p;
  sp_raise_nomethod(sp_nomethod_msg("detailed_message", v));
  return NULL;
}
static SP_O0_INLINE sp_bool sp_exc_highlight_check(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return FALSE;
  if (v.tag == SP_TAG_BOOL) return v.v.b;
  SP_GC_ROOT_RBVAL(v);
  const char *text = sp_poly_inspect(v); SP_GC_ROOT_STR(text);
  sp_raise_cls("ArgumentError", sp_sprintf("expected true or false as highlight: %s", text));
  return FALSE;
}
/* full_message's keywords, as CRuby reads them: highlight true or false
   (nil, or not given: whether stderr is a terminal), order :top or :bottom
   (nil, or not given: :top) */
static SP_O0_INLINE const char *sp_exc_full_message_kw(sp_Exception *e, const char *msg,
                                          const sp_raise_site_t *site, sp_RbVal hl, sp_RbVal order) {
  SP_GC_ROOT(e); SP_GC_ROOT_STR(msg); SP_GC_ROOT_RBVAL(hl); SP_GC_ROOT_RBVAL(order);
  int h = hl.tag == SP_TAG_NIL ? -1 : (sp_exc_highlight_check(hl) ? 1 : 0);
  int bottom = 0;
  if (order.tag != SP_TAG_NIL) {
    const char *on = order.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)order.v.i) : NULL;
    if (on && !strcmp(on, "bottom")) bottom = 1;
    else if (!on || strcmp(on, "top")) {
      const char *text = sp_poly_inspect(order); SP_GC_ROOT_STR(text);
      sp_raise_cls("ArgumentError", sp_sprintf("expected :top or :bottom as order: %s", text));
    }
  }
  return sp_exc_full_render(e, msg, site, h, bottom);
}
static sp_RbVal sp_exc_reason_acc(sp_Exception *e);
static sp_RbVal sp_exc_tag_acc(sp_Exception *e);
sp_RbVal sp_poly_exc_acc(sp_RbVal v, const char *which);
/* A missing accessor is a failed zero-argument Ruby call, with the same
   receiver wording and NoMethodError metadata as ordinary dispatch. */
static SP_O0_INLINE sp_RbVal sp_poly_exc_acc_m(sp_RbVal v, const char *which) {
  if (!(v.tag == SP_TAG_OBJ && v.v.p &&
        (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id)))) {
    SP_GC_ROOT_RBVAL(v);
    return sp_raise_nomethod(sp_nomethod_msg_args(which, v, 0, NULL));
  }
  return sp_poly_exc_acc(v, which);
}
/* full_message on a boxed value: an exception renders with the place the
   call stands (site) for one never raised; another value fails as the
   accessor's call does */
static SP_O0_INLINE sp_RbVal sp_poly_exc_full_message(sp_RbVal v, const sp_raise_site_t *site) {
  if (!(v.tag == SP_TAG_OBJ && v.v.p &&
        (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id))))
    return sp_poly_exc_acc_m(v, "full_message");
  sp_Exception *e = (sp_Exception *)v.v.p; SP_GC_ROOT(e);
  return sp_box_str_new(sp_exc_full_render(e, sp_exc_message(e), site, -1, 0));
}
/* a keyword's value out of the rendering's keyword hash, nil when absent */
static SP_O0_INLINE sp_RbVal sp_exc_kw_opt(sp_RbVal kw, sp_RbVal key) {
  sp_bool found = FALSE;
  sp_RbVal v = sp_poly_hash_get_pair_val(kw, key, &found);
  return found ? v : sp_box_nil();
}
static SP_O0_INLINE sp_RbVal sp_exc_reason_acc(sp_Exception *e) {
  sp_exc_acc_gate(e, SP_BCLS_LOCALJUMPERROR, "LocalJumpError", "reason");
  return e->xkey;
}
static SP_O0_INLINE sp_RbVal sp_exc_tag_acc(sp_Exception *e) {
  sp_exc_acc_gate(e, SP_BCLS_UNCAUGHTTHROWERROR, "UncaughtThrowError", "tag");
  return e->xkey;
}


/* sp_bigint.c's mrb_raise into spinel's longjmp-based rescue net, rather than
   fprintf+exit: defined there (lib/sp_bigint.c) */
void sp_bigint_raise_zerodiv(const char *msg);
/* sp_exc_is_a: lib/sp_exc.c (takes volatile sp_Exception *) */

/* A non-local control-flow unwind -- a proc `return` or a `throw` -- runs the
   `ensure` blocks it passes over before delivering to its target, like an
   exception does. It first longjmps through the sp_exc_stack handler chain (each
   handler runs its ensure), bounded by the exception depth recorded at the
   target's entry, then delivers to the target. sp_unwind_resume drives each step;
   the codegen-emitted exception handlers call it when an unwind is in flight.
   The SP_UNWIND_* enum and sp_unwind_* state are declared earlier (before
   sp_raise_cls, which clears them when a real exception supersedes an unwind). */

/* The catch/throw stack, SP_CATCH_STACK_MAX deep (sp_exc_ctx.h): the same
   jmp_buf cost as the handler stack above, defined in lib/sp_exc.c too. */
extern SP_TLS jmp_buf sp_catch_stack[SP_CATCH_STACK_MAX];   /* per-worker (see sp_exc_stack) */
extern SP_TLS const char *sp_catch_tag[SP_CATCH_STACK_MAX];
/* 0 = name tag (symbol/string, matched by content); 1 = object tag (matched
   by pointer identity, CRuby's non-symbol tag semantics) */
extern SP_TLS unsigned char sp_catch_tag_kind[SP_CATCH_STACK_MAX];
/* boxed value channel, like sp_brk_val: any thrown value carries faithfully */
extern SP_TLS sp_RbVal sp_catch_val[SP_CATCH_STACK_MAX];
extern SP_TLS int sp_catch_exc_top[SP_CATCH_STACK_MAX];  /* exception depth at each catch's entry */
extern SP_TLS int sp_catch_rootmark[SP_CATCH_STACK_MAX]; /* GC-root watermark at entry (see sp_exc_rootmark) */
extern SP_TLS int sp_catch_recur_mark[SP_CATCH_STACK_MAX]; /* walk-path depth at entry (see sp_poly_recur_mark) */
extern SP_TLS volatile int sp_catch_top;
/* Guard a catch push, like sp_exc_check_depth: the arm's first store is
   sp_catch_tag[sp_catch_top], so this runs in front of it -- which also makes
   it the one place every catch arm passes through, so the walk path's depth is
   recorded here rather than in the emitted arm. */
static inline void sp_catch_check_depth(void) {
  if (SP_UNLIKELY(sp_catch_top >= SP_CATCH_STACK_MAX)) sp_stack_too_deep();
  sp_catch_recur_mark[sp_catch_top] = sp_poly_recur_top;
}
/* A catch scope's guard (SP_CLEANUP), as sp_brk_scope_end is a break
   scope's: a C `return` or a `goto` out of the block (a `return` in it,
   through an ensure or an inline's exit) skips the arm's own pop, and the
   entry left behind matched a later `throw`, which longjmped into the
   finished frame. A throw or a raise trims the stack itself. */
static inline void sp_catch_scope_end(int *entry) {
  if (sp_catch_top > *entry) sp_catch_top = *entry;
}
/* shared counter (not SP_TLS) so `catch { |tag| }` autotags are globally
   unique; see sp_brk_seq for the same shape */
static sp_int sp_catch_seq = 0;
/* markers for the catch/throw tags that are single objects: nil, true, false */
static const char sp_catch_nil_tag, sp_catch_true_tag, sp_catch_false_tag;
/* The tag and the kind a boxed value makes: a Symbol or a String matches by
   name (kind 0), an Integer by value and anything else by identity (kind 1).
   A boxed tag's kind is not known until it is thrown or caught (#4523). */
static SP_O0_INLINE const char *sp_catch_tag_of(sp_RbVal v, unsigned char *kind) {
  if (v.tag == SP_TAG_SYM) { *kind = 0; return sp_sym_name_fn ? sp_sym_name_fn((sp_sym)v.v.i) : ""; }
  /* A String matches by identity, as equal? does: a plain one by its
     pointer (kind 2), a shared one by its handle (kind 3). By content an
     equal copy met the original, where CRuby raises UncaughtThrowError. */
  if (sp_rbval_is_string(v)) { *kind = 3; return (const char *)v.v.p; }
  if (v.tag == SP_TAG_INT) { *kind = 1; return (const char *)(intptr_t)v.v.i; }
  if (v.tag == SP_TAG_NIL) { *kind = 1; return (const char *)&sp_catch_nil_tag; }
  if (v.tag == SP_TAG_BOOL) { *kind = 1; return (const char *)(v.v.b ? &sp_catch_true_tag : &sp_catch_false_tag); }
  *kind = 1;
  return (const char *)v.v.p;
}
static void sp_throw(const char *tag, int kind, sp_RbVal val);
static SP_O0_INLINE void sp_throw_boxed(sp_RbVal tagv, sp_RbVal val) {
  unsigned char kind; const char *tag = sp_catch_tag_of(tagv, &kind);
  sp_throw(tag, kind, val);
}
static SP_O0_INLINE void sp_throw(const char *tag, int kind, sp_RbVal val) {
  if (kind == 3 && tag && sp_String_of_literal(((sp_String *)tag)->data)) {
    tag = ((sp_String *)tag)->data;
    kind = 2;
  }
  int i = sp_catch_top - 1;
  while (i >= 0) {
    if (sp_catch_tag_kind[i] == 3 && sp_catch_tag[i] &&
        sp_String_of_literal(((sp_String *)sp_catch_tag[i])->data)) {
      sp_catch_tag[i] = ((sp_String *)sp_catch_tag[i])->data;
      sp_catch_tag_kind[i] = 2;
    }
    if (sp_catch_tag_kind[i] == kind &&
        (kind ? sp_catch_tag[i] == tag : strcmp(sp_catch_tag[i], tag) == 0)) {
      sp_catch_val[i] = val;
      if (sp_exc_top > sp_catch_exc_top[i]) {       /* run intervening ensures first */
        sp_unwind_kind = SP_UNWIND_THROW; sp_unwind_target = i; sp_unwind_exc_top = sp_catch_exc_top[i];
        sp_unwind_resume();
      }
      sp_catch_top = i + 1;
      sp_poly_recur_pop(sp_catch_recur_mark[i]);
      if (sp_re_frame_top) sp_re_unwind_hook(1, i);
      longjmp(sp_catch_stack[i], 1);
    }
    i--;
  }
  /* a String tag (kind 2, 3) is UncaughtThrowError#tag as a String, and
     the message inspects it as CRuby's does */
  if (kind == 2 || kind == 3) {
    sp_String *ts = kind == 3 ? (sp_String *)(void *)tag : sp_String_new_shared(tag);
    SP_GC_ROOT(ts);
    sp_exc_stage_val(val);
    sp_exc_stage_key(sp_box_obj((void *)ts, SP_BUILTIN_STRBUF));
    sp_raise_cls("UncaughtThrowError", sp_sprintf("uncaught throw %s", sp_str_inspect(sp_String_cstr(ts))));
  }
  sp_exc_stage_val(val);
  if (kind) sp_raise_cls("UncaughtThrowError", "uncaught throw");
  sp_exc_stage_key(sp_box_sym(sp_sym_intern(tag)));
  sp_raise_cls("UncaughtThrowError", sp_sprintf("uncaught throw :%s", tag));
}

/* ---- valued `break` from a block (CRuby's TAG_BREAK) ----------------------
   A `break <v>` inside a block makes the call that received the block return
   <v>, through any number of intervening frames. Every wrapped block-taking
   call pushes a break scope inside a setjmp; the scope's SERIAL (a fresh,
   never-reused id, like the proc-return home ids) is what a break addresses,
   because nested live scopes make top-of-stack targeting ambiguous: in
   `def m; [1].map { yield }; end; m { break 5 }` the spliced outer block
   executes inside the inner map's scope, yet its break belongs to m's call.
   Non-lambda procs capture their creation scope's serial the same way; a miss
   (dead or foreign scope) is CRuby's LocalJumpError "break from proc-closure".
   A break with intervening exception frames routes through sp_exc_stack first
   (SP_UNWIND_BREAK) so `ensure` bodies run, exactly like sp_throw and
   sp_proc_return above. The value channel is poly so any break value carries
   faithfully. Per-worker (SP_TLS) and fiber-context-saved like the catch
   arrays; the push is bounded like sp_exc_arm / the catch push.
   The backing storage is heap-allocated on the first push (like
   sp_gc_mark_stack), NOT inline TLS arrays: ~14KB of TLS (a jmp_buf is
   ~200 bytes) shifts every hot TLS variable's layout and cost optcarrot
   ~8% fps in a program that never breaks from a block. TLS holds only
   the pointers, so break-free programs pay nothing. */
#ifndef SP_BRK_STACK_MAX
#define SP_BRK_STACK_MAX 1024
#endif
extern SP_TLS jmp_buf *sp_brk_stack;              /* lazily allocated */
extern SP_TLS sp_RbVal *sp_brk_val;
extern SP_TLS sp_int *sp_brk_serial;
extern SP_TLS int *sp_brk_exc_top;                /* sp_exc_top at scope entry */
extern SP_TLS int *sp_brk_recur_mark;            /* walk-path depth at scope entry (see sp_poly_recur_mark) */
extern SP_TLS void **sp_brk_re_top;              /* $~ frame live at scope entry (sp_re_frame_top) */
extern SP_TLS volatile int sp_brk_top;
/* shared counter (not SP_TLS) so serials are globally unique; see
   sp_proc_home_seq for the same shape */
static sp_int sp_brk_seq = 1;
static SP_O0_INLINE sp_int sp_brk_push(void) {
  /* Fixed-depth stack like sp_exc / sp_catch: guard the push so pathological
     nesting (e.g. deep recursion through .each/.map) fails loudly instead of
     writing past the array. */
  if (SP_UNLIKELY(sp_brk_top >= SP_BRK_STACK_MAX)) sp_stack_too_deep();
  if (!sp_brk_stack) {
    sp_brk_stack = (jmp_buf *)malloc(sizeof(jmp_buf) * SP_BRK_STACK_MAX);
    sp_brk_val = (sp_RbVal *)malloc(sizeof(sp_RbVal) * SP_BRK_STACK_MAX);
    sp_brk_serial = (sp_int *)malloc(sizeof(sp_int) * SP_BRK_STACK_MAX);
    sp_brk_exc_top = (int *)malloc(sizeof(int) * SP_BRK_STACK_MAX);
    sp_brk_recur_mark = (int *)malloc(sizeof(int) * SP_BRK_STACK_MAX);
    sp_brk_re_top = (void **)malloc(sizeof(void *) * SP_BRK_STACK_MAX);
    if (!sp_brk_stack || !sp_brk_val || !sp_brk_serial || !sp_brk_exc_top ||
        !sp_brk_recur_mark || !sp_brk_re_top)
      sp_oom_die();
  }
#ifdef SP_THREADS
  sp_int s = SP_ATOMIC_FETCH_ADD(&sp_brk_seq, 1, __ATOMIC_RELAXED);
#else
  sp_int s = sp_brk_seq++;
#endif
  sp_brk_serial[sp_brk_top] = s;
  sp_brk_exc_top[sp_brk_top] = sp_exc_top;
  sp_brk_recur_mark[sp_brk_top] = sp_poly_recur_top;
  sp_brk_re_top[sp_brk_top] = sp_re_frame_top;
  sp_brk_val[sp_brk_top] = sp_box_nil();
  sp_brk_top++;
  return s;
}
/* A break scope's guard (SP_CLEANUP): a C `return` or a `goto` out of the
   scope -- a `return` in the block an iterator inlined runs, a funnel's or
   an ensure's exit -- leaves without the scope's own pop, and every such
   exit left one entry behind until the fixed stack ran out (a method
   called in a loop raised SystemStackError). Leaving the scope by any way
   drops what it pushed. A longjmp past it skips the guard: the raise's
   handler unwinds the scopes (sp_handler_stacks_unwind), and a break or
   a throw trims the stack itself. */
static inline void sp_brk_scope_end(int *entry) {
  if (sp_brk_top > *entry) sp_brk_top = *entry;
}
static SP_O0_INLINE SP_NORETURN void sp_brk_throw(sp_int serial, sp_RbVal v) {
  for (int i = sp_brk_top - 1; i >= 0; i--) {
    if (sp_brk_serial[i] != serial) continue;
    sp_brk_val[i] = v;
    if (sp_exc_top > sp_brk_exc_top[i]) {  /* run intervening ensures first */
      sp_unwind_kind = SP_UNWIND_BREAK; sp_unwind_target = i;
      sp_unwind_exc_top = sp_brk_exc_top[i];
      sp_unwind_resume();
    }
    sp_brk_top = i + 1;
    sp_poly_recur_pop(sp_brk_recur_mark[i]);
    sp_re_unwind_to(sp_brk_re_top[i]);
    longjmp(sp_brk_stack[i], 1);
  }
  /* no live scope carries the serial: an escaped/foreign proc's break. An
     inlined block's serial is always live, so this is unreachable for those. */
  sp_exc_stage_key(sp_box_sym(sp_sym_intern("break")));
  sp_exc_stage_val(v);   /* LocalJumpError#exit_value = the valued break (#3024) */
  sp_raise_cls("LocalJumpError", "break from proc-closure");
}
/* ---- non-lambda proc `return` (non-local return to the home method) -------
   A non-lambda proc's `return` returns from the method that created the proc.
   The home method declares a `sp_proc_home` node on its own C stack and links it
   onto a per-fiber chain (sp_proc_ret_head), capturing the node's fresh,
   never-reused id into every returning proc it creates. The proc's `return`
   walks the chain for that id and longjmps to the node's setjmp target, so the
   home method returns the boxed value.

   This mirrors CRuby's EC_PUSH_TAG tag chain: each node rides the home method's
   C-stack frame (so depth is bounded by the C stack, like ordinary recursion,
   not a fixed array), and the single chain head is swapped per fiber via
   sp_exc_ctx, so fibers are isolated by construction. An escaped proc whose home
   has returned -- or one called from another fiber, whose home node is on a
   different (inactive) chain -- finds no matching id and raises LocalJumpError,
   matching CRuby. Like sp_throw, a proc return runs the `ensure` blocks it passes
   over (see the unwind machinery above); when there are none it longjmps straight
   home. The `exc_top` field records the exception-handler depth at the method's
   entry so intervening ensures run and so an exception that unwinds the home pops
   the node (sp_handler_stacks_unwind). */
/* sp_proc_home itself is in lib/sp_exc_ctx.h, beside the fiber context that
   carries the chain head. */
/* sp_proc_ret_head is the current fiber's chain of in-flight proc-return homes,
   swapped per fiber by sp_exc_ctx_save/load -- per-worker (SP_TLS) under N>1 like
   the exception stack. sp_proc_home_seq stays a single shared counter so home ids
   are globally unique across workers (a lambda may be called on a different
   worker than it was created on); the bump is atomic in the threaded build. */
extern SP_TLS sp_proc_home *sp_proc_ret_head;
static sp_int sp_proc_home_seq = 0;
static SP_O0_INLINE sp_int sp_proc_home_next(void) {
#ifdef SP_THREADS
  return SP_ATOMIC_FETCH_ADD(&sp_proc_home_seq, 1, __ATOMIC_RELAXED);
#else
  return sp_proc_home_seq++;
#endif
}
/* Comparable#==, CRuby's cmp_equal, for a class whose `<=>` asks `==`
   again: the same object is equal without a call; else `body` compares, by
   `<=>`, under rb_exec_recursive_paired_outer's rule. A `<=>` that asks `==`
   of the same pair again (`return 0 if self == o`) throws to the outermost
   `==` of that pair, past the ensure blocks between and no rescue, and that
   one answers false. Recursing instead overflowed the stack. The guard costs
   a setjmp, so a class whose `<=>` does not ask `==` compares unguarded. */
typedef sp_bool (*sp_cmp_eq_fn)(sp_RbVal a, sp_RbVal b);
static sp_bool sp_cmp_eq_outer(sp_RbVal a, sp_RbVal b, sp_cmp_eq_fn body) SP_UNUSED;
static sp_bool sp_cmp_eq_outer(sp_RbVal a, sp_RbVal b, sp_cmp_eq_fn body) {
  if (a.tag == b.tag && a.v.p == b.v.p) return TRUE;
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  const void *kb = (const void *)(uintptr_t)b.v.i;
  if (sp_poly_recur_seen(SP_POLY_RECUR_CMP_EQ, a.v.p, kb))
    for (int i = sp_poly_recur_top - 1; i >= 0; i--)
      if (sp_poly_recur_stack[i].kind == SP_POLY_RECUR_CMP_EQ &&
          sp_poly_recur_stack[i].a == a.v.p && sp_poly_recur_stack[i].b == kb)
        sp_throw((const char *)(intptr_t)sp_poly_recur_stack[i].hash_next, 1, sp_box_nil());
  char token;   /* this call's catch tag: its address */
  int mark = sp_poly_recur_push(SP_POLY_RECUR_CMP_EQ, a.v.p, kb);
  sp_poly_recur_stack[mark].hash_next = (sp_int)(intptr_t)&token;
  sp_catch_check_depth();
  sp_catch_tag[sp_catch_top] = &token; sp_catch_tag_kind[sp_catch_top] = 1;
  sp_catch_val[sp_catch_top] = sp_box_nil();
  sp_catch_exc_top[sp_catch_top] = sp_exc_top;
  sp_catch_rootmark[sp_catch_top] = sp_gc_nroots;
  sp_catch_top++;
  int handlers = sp_rescue_sp; void *cause = sp_inflight_cause;
  sp_proc_home *ph = sp_proc_ret_head;
  volatile sp_bool r = FALSE;
  if (setjmp(sp_catch_stack[sp_catch_top - 1]) == 0) {
    r = body(a, b);
    sp_catch_top--;
  }
  else {
    sp_catch_top--;
    sp_gc_nroots = sp_catch_rootmark[sp_catch_top];
    sp_proc_ret_head = ph; sp_rescue_sp = handlers; sp_inflight_cause = cause;
  }
  sp_poly_recur_pop(mark);
  return r;
}
static sp_bool sp_poly_cmp_eq_body(sp_RbVal a, sp_RbVal b) SP_UNUSED;
static sp_bool sp_poly_cmp_eq_body(sp_RbVal a, sp_RbVal b) {
  sp_bool ok = FALSE; sp_int r = sp_poly_cmp(a, b, &ok);
  return ok && r == 0;
}
static sp_bool sp_poly_cmp_eq_guarded(sp_RbVal a, sp_RbVal b) SP_UNUSED;
static sp_bool sp_poly_cmp_eq_guarded(sp_RbVal a, sp_RbVal b) {
  return sp_cmp_eq_outer(a, b, sp_poly_cmp_eq_body);
}

static SP_O0_INLINE void sp_proc_return(sp_int id, sp_RbVal v) {
  for (sp_proc_home *h = sp_proc_ret_head; h; h = h->prev) {
    if (h->id == id) {
      h->val = v;
      if (sp_exc_top > h->exc_top) {   /* run intervening ensures first */
        sp_unwind_kind = SP_UNWIND_PROCRET; sp_unwind_home = h; sp_unwind_exc_top = h->exc_top;
        sp_unwind_resume();
      }
      sp_poly_recur_pop(h->recur_mark);
      sp_re_unwind_to(h->re_top);
      longjmp(h->jb, 1);
    }
  }
  sp_exc_stage_key(sp_box_sym(sp_sym_intern("return")));
  sp_exc_stage_val(v);   /* LocalJumpError#exit_value carries the returned value (#3024) */
  sp_raise_cls("LocalJumpError", "unexpected return");
}
/* A lambda's home leaves the chain by any exit of its C function: a `return`,
   `next` or `break` (SP_CLEANUP on a pointer to the node); the landing pops
   it itself. */
static inline void sp_proc_home_leave(sp_proc_home **h) { sp_proc_ret_head = (*h)->prev; }
#ifdef SP_THREADS
/* Stop-the-world support: push this worker's per-worker in-flight GC roots --
   pending exception objects and proc-return home values, both thread-local --
   onto its shadow stack so the collector marks them while the worker is parked
   (sp_safepoint_publish_hook, sp_sched.c). The caller snapshots and then restores
   the root-stack depth, exactly as sp_re_push_match_roots does for the regex
   globals. Only in the threaded build (the single-threaded one never parks). */
static SP_O0_INLINE void sp_publish_worker_roots(void) {
  /* The window sp_mark_in_flight_exceptions marks for the collecting worker,
     [0, sp_exc_top] with the slot a rescue arm has just popped, messages as
     well as objects: published only below the top and without the messages,
     a collection run by another worker freed a just-rescued exception's
     message, and this worker's own next collection marked the freed String.
     The slots above the window are cleared as the collecting worker clears
     its own: the next push brings the one past it back into the window. */
  for (int i = 0; i <= sp_exc_top && i < SP_EXC_STACK_MAX; i++) {
    if (sp_exc_obj[i]) _sp_gc_root_push((void **)&sp_exc_obj[i]);
    if (sp_exc_msg[i]) _sp_gc_root_push((void **)((uintptr_t)&sp_exc_msg[i] | (uintptr_t)2));   /* String root */
  }
  if (sp_pending_exc_obj) _sp_gc_root_push((void **)&sp_pending_exc_obj);
  if (sp_pending_cause) _sp_gc_root_push((void **)&sp_pending_cause);
  if (sp_inflight_cause) _sp_gc_root_push((void **)&sp_inflight_cause);
  sp_exc_clear_above_window();
  for (int i = 0; i < sp_rescue_sp; i++)
    if (sp_exc_handling[i]) _sp_gc_root_push((void **)&sp_exc_handling[i]);
  for (sp_proc_home *h = sp_proc_ret_head; h; h = h->prev)
    _sp_gc_root_push((void **)((uintptr_t)&h->val | (uintptr_t)1));   /* sp_RbVal root */
  for (int i = 0; i < sp_brk_top; i++)
    _sp_gc_root_push((void **)((uintptr_t)&sp_brk_val[i] | (uintptr_t)1));
  /* and the rest of what sp_mark_brk_vals marks for the collecting worker,
     all of it thread-local too: the catch/throw values in flight, the
     explicit cause, and the values a raise stages for its exception (a
     NoMethodError's receiver and argument list) between the raise and the
     handler that takes them */
  for (int i = 0; i < sp_catch_top; i++)
    _sp_gc_root_push((void **)((uintptr_t)&sp_catch_val[i] | (uintptr_t)1));
  if (sp_explicit_cause) _sp_gc_root_push((void **)&sp_explicit_cause);
  if (sp_pending_exc_flags & 1) _sp_gc_root_push((void **)((uintptr_t)&sp_pending_exc_recv | (uintptr_t)1));
  if (sp_pending_exc_flags & 2) _sp_gc_root_push((void **)((uintptr_t)&sp_pending_exc_key | (uintptr_t)1));
  if (sp_pending_exc_flags & 4) _sp_gc_root_push((void **)((uintptr_t)&sp_pending_exc_val | (uintptr_t)1));
  /* The boxed proc calling-convention channel is per-worker too, and the
     globals hook marks only the collecting worker's copy. Whatever a boxed
     call last left in another worker's slots -- an argument, or a returned
     object nothing else names any more -- is a root on that worker until its
     next boxed call, exactly as it is on one worker (where the globals hook
     reaches it every cycle). Unpublished, a collection elsewhere frees it and
     the owning worker's next collection marks a freed pointer. */
  _sp_gc_root_push((void **)((uintptr_t)&_sp_proc_poly_ret | (uintptr_t)1));
  for (int i = 0; i < 16; i++)
    _sp_gc_root_push((void **)((uintptr_t)&_sp_proc_poly_args[i] | (uintptr_t)1));
  _sp_gc_root_push((void **)&_sp_proc_poly_wide);
}
SP_CONSTRUCTOR static void sp_install_safepoint_publish(void) {
  sp_safepoint_publish_hook = sp_publish_worker_roots;
}
#endif
#if defined(SP_CEXT) && !defined(SPINEL_EXT_HOST)
int sp_cext_unwinding(void) { return sp_unwind_kind != SP_UNWIND_NONE; }
void sp_cext_resume_unwind(void) { sp_unwind_resume(); }
#endif


/* ---- Per-fiber exception/catch handler context (#1474) -------------------
   The handler stacks above are process-global, but begin/rescue handlers and
   catch tags are stack-frame-bound: a fiber that yields while holding one must
   not let another fiber's raise/throw longjmp into its suspended frame. So
   sp_fiber.c saves the live prefix [0..top] of every handler array into the
   outgoing fiber's context and loads the incoming fiber's at each switch; the
   arrays then never alias across fibers. Only the active prefix is copied
   (top == 0 for a fiber that never rescues, e.g. optcarrot's PPU, so it is
   free there). sp_exc_ctx_t and its new/free/mark/save/load are in
   lib/sp_exc_ctx.h / lib/sp_exc.c, beside the stacks. */

void sp_exc_ctx_save(void *p);   /* lib/sp_exc.c */
void sp_exc_ctx_load(void *p);   /* lib/sp_exc.c */
/* Trampoline base handler (#1474): the fiber trampoline arms a copy of its own
   setjmp buffer as the fiber's lowest handler, so an otherwise-unhandled raise
   in the fiber body unwinds back to the trampoline (on the fiber's own stack)
   instead of exiting or long-jumping across to the resumer. */
void sp_exc_arm(jmp_buf b);   /* lib/sp_exc.c */
void sp_exc_disarm(void);   /* lib/sp_exc.c */
#if defined(SP_CEXT) && !defined(SPINEL_EXT_HOST)
int sp_cext_exception_p(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.v.p &&
    (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id));
}
sp_RbVal sp_cext_box_exception(void *object) {
  sp_Exception *e = (sp_Exception *)object;
  if (sp_obj_cls_name_fn) for (sp_int i = 0; i < sp_exc_subclass_count; ++i) {
    int id = (int)sp_exc_subclass_ids[i];
    const char *name = sp_obj_cls_name_fn(id);
    if (name && !strcmp(name, e->cls_name)) return sp_box_obj(object, id);
  }
  return sp_box_obj(object, SP_BUILTIN_EXCEPTION);
}
void sp_cext_exception_caught(void *object) {
  sp_Exception *e = (sp_Exception *)object;
  if (!e->cause) { sp_gc_wb(e); e->cause = (sp_Exception *)sp_pending_cause; }
  sp_pending_cause = NULL;
  sp_exc_take_backtrace(e);
}
#endif
/* The innermost handler's class, message and object (lib/sp_exc.c) */
const char *sp_exc_cur_cls(void);
const char *sp_exc_cur_msg(void);
void *sp_exc_cur_obj(void);
/* Re-raise a fiber's unhandled exception in the resumer's context (the fiber
   trampoline caught it on the fiber's stack, then returned cooperatively). */
void sp_fiber_reraise(const char *cls, const char *msg, void *obj);   /* lib/sp_exc.c */
void sp_fiber_reraise_inject(const char *cls, const char *msg, void *obj);
sp_Exception *sp_exc_prepare_cause(const char *cls, const char *msg, void *obj, int has_cause, void *cause);
static SP_O0_INLINE void *sp_exc_check_cause_val(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return NULL;
  if (v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id)))
    return v.v.p;
  sp_raise_cls("TypeError", "exception object expected");
  return NULL;
}


/* File metadata predicates (sp_file_directory/file/exist/delete) moved to
   lib/sp_io.c (libspinel_rt.a); prototypes come from sp_io.h. */

/* Text mode ("r") matches CRuby's File.read: on Windows, CRLF is
   normalized to LF on read, which cancels out fopen("w")'s
   LF→CRLF on write. Without this, content from File.read passed to
   puts goes through stdout's text-mode translation a second time
   and `\r\n` becomes `\r\r\n`. fread's actual byte count drives
   null-termination because text mode shrinks the byte count below
   ftell's raw-file size. */
/* sp_file_read: moved to lib/sp_cold.c */
const char *sp_file_read(const char *path);

/* sp_file_write: moved to lib/sp_cold.c */
sp_int sp_file_write(const char *path, const char *data);
/* sp_filev_mtime: moved to lib/sp_cold.c */
sp_Time sp_filev_mtime(const char *path);
sp_Time sp_filev_atime(const char *path);
sp_Time sp_filev_ctime(const char *path);
sp_Time sp_filev_birthtime(const char *path);
sp_Time *sp_file_mtime(const char *path);
sp_Time *sp_file_atime(const char *path);
sp_Time *sp_file_ctime(const char *path);
sp_Time *sp_file_birthtime(const char *path);
sp_int sp_process_getpriority(sp_int which, sp_int who);
sp_IntArray *sp_process_groups(void);
/* Process.getpgid / setpgid / setsid, setproctitle and argv0 (lib/sp_cold.c); the generated main
   calls sp_proctitle_init first */
sp_int sp_process_getpgid(sp_int pid);
sp_int sp_process_setpgid(sp_int pid, sp_int pgid);
sp_int sp_process_setsid(void);
void sp_proctitle_init(int argc, char **argv);
sp_RbVal sp_process_setproctitle(sp_String *title);
const char *sp_process_argv0(void);
/* Process.getrlimit / setrlimit (lib/sp_cold.c). A Symbol or String names
   the resource ("NOFILE") or the value ("INFINITY"). */
sp_PolyArray *sp_process_getrlimit_at(sp_RbVal res, const char *name);
sp_RbVal sp_process_rlim_const(int k);
int sp_process_rlim_defined(int k);
sp_int sp_process_rlimit_id(const char *name);
int sp_process_rlimit_defined(const char *name);
sp_int sp_process_clock_id(const char *name);
int sp_process_clock_defined(const char *name);
unsigned long long sp_process_rlimit_value(sp_RbVal v, const char *name);
int sp_process_rlimit_resource(sp_RbVal v, const char *name);
void sp_process_setrlimit_ids(int res, unsigned long long cur, unsigned long long max);
static inline const char *sp_process_rlimit_name(sp_RbVal v) {
  if (v.tag == SP_TAG_SYM) return sp_sym_to_s((sp_sym)v.v.i);
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  return NULL;
}
/* rb_check_string_type: an object with #to_str is read as its String */
static inline sp_RbVal sp_process_rlimit_str(sp_RbVal v) {
  if (!sp_poly_is_user_obj(v)) return v;
  SP_GC_ROOT_RBVAL(v);
  const char *s = sp_poly_check_str(v);
  return s ? sp_box_str_new(s) : v;
}
static inline sp_PolyArray *sp_process_getrlimit(sp_RbVal res) {
  res = sp_process_rlimit_str(res);
  SP_GC_ROOT_RBVAL(res);
  return sp_process_getrlimit_at(res, sp_process_rlimit_name(res));
}
/* proc_setrlimit: a nil hard limit is the soft limit's value, and each
   value converts in full before the next */
void sp_process_setrlimit(sp_RbVal res, sp_RbVal cur, sp_RbVal max);
/* Process.daemon (lib/sp_process.c). Its flags are true, false or nil, as
   CRuby's TO_BOOL takes them; anything else is the ArgumentError it raises. */
sp_int sp_process_daemon(int nochdir, int noclose);
void sp_process_daemon_available(void);   /* NotImplementedError where there is no fork */
static inline int sp_process_daemon_flag(sp_RbVal v, const char *name) {
  SP_GC_ROOT_RBVAL(v);   /* the message's inspect allocates */
  if (v.tag == SP_TAG_NIL) return 0;
  if (v.tag == SP_TAG_BOOL) return v.v.i != 0;
  sp_raise_cls("ArgumentError", sp_sprintf("expected true or false as %s: %s", name, sp_poly_inspect(v)));
  return 0;
}
/* ---- the File stat/predicate and IO-op surface (#2774-#2778, #2782) ---- */
const char *sp_file_ftype(const char *path);
sp_bool sp_file_readable(const char *path);
sp_bool sp_file_writable(const char *path);
sp_bool sp_file_executable(const char *path);
sp_bool sp_file_readable_real(const char *path);
sp_bool sp_file_writable_real(const char *path);
sp_bool sp_file_executable_real(const char *path);
const char *sp_file_realdirpath(const char *path);
sp_File *sp_io_for_fd(sp_int fd, const char *mode, sp_bool autoclose);
sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
/* Addrinfo.tcp / .udp / .ip: a host name resolved (lib/sp_io.c) */
sp_Addrinfo *sp_addrinfo_resolve(const char *host, sp_int port, sp_int stype);
/* Addrinfo#ipv4_loopback? and the other address classes, by index (lib/sp_io.c) */
sp_bool sp_addrinfo_is(sp_Addrinfo *a, int which);
/* Addrinfo#family_addrinfo and Addrinfo.getaddrinfo (lib/sp_io.c) */
sp_Addrinfo *sp_addrinfo_family(sp_Addrinfo *a, sp_RbVal x, sp_RbVal y, int argc);
sp_PolyArray *sp_addrinfo_getaddrinfo(const char *host, sp_int port, sp_RbVal family, sp_RbVal stype, sp_RbVal proto,
                                      sp_RbVal flags);
/* Socket.const_defined?(name, inherit) of a run-time name (lib/sp_io.c) */
sp_bool sp_sock_const_defined_val(sp_RbVal name, sp_bool inherit);
/* Socket.getservbyname / Socket.gethostbyname (lib/sp_io.c) */
sp_int sp_sock_getservbyname(const char *service, const char *proto);
sp_PolyArray *sp_sock_gethostbyname(const char *host);
/* a port given as an Integer, a numeric String or a service name (lib/sp_io.c) */
sp_int sp_sock_port_arg(sp_RbVal v);
sp_int sp_sock_port_arg_st(sp_RbVal v, sp_int socktype);
/* Addrinfo.new(sockaddr, family, socktype, protocol) (lib/sp_io.c) */
sp_Addrinfo *sp_addrinfo_from(sp_RbVal sa, sp_RbVal family, sp_RbVal stype, sp_RbVal proto);
const char *sp_addrinfo_inspect(sp_Addrinfo *a);
const char *sp_addrinfo_inspect_sockaddr(sp_Addrinfo *a);
sp_Addrinfo *sp_addrinfo_unix(const char *path, sp_int stype);
sp_SockOpt *sp_sockopt_new(sp_int family, sp_int level, sp_int optname, const char *data);
const char *sp_sockopt_inspect(sp_SockOpt *o);
sp_SockOpt *sp_sockopt_make(sp_RbVal fam, sp_RbVal lev, sp_RbVal opt, sp_RbVal data);
sp_SockOpt *sp_sockopt_int_new(sp_RbVal fam, sp_RbVal lev, sp_RbVal opt, sp_RbVal v);
sp_SockOpt *sp_sockopt_bool_new(sp_RbVal fam, sp_RbVal lev, sp_RbVal opt, sp_RbVal v);
sp_SockOpt *sp_sockopt_linger_new(sp_RbVal onoff, sp_RbVal secs);
sp_int sp_sockopt_int(sp_SockOpt *o);
sp_bool sp_sockopt_bool(sp_SockOpt *o);
sp_PolyArray *sp_sockopt_linger(sp_SockOpt *o);
sp_PolyArray *sp_sock_ip_address_list(void);
sp_PolyArray *sp_sock_ifaddr_rows(void);
const char *sp_addrinfo_ip_address(sp_Addrinfo *a);
sp_int sp_addrinfo_ip_port(sp_Addrinfo *a);
const char *sp_addrinfo_unix_path(sp_Addrinfo *a);
sp_PolyArray *sp_sock_getnameinfo(sp_RbVal sa, sp_RbVal flags);
sp_File *sp_io_wait_events(sp_File *f, double timeout, sp_int kind);
sp_RbVal sp_io_select(sp_PolyArray *rd, sp_PolyArray *wr, sp_PolyArray *er, double timeout);
sp_oint sp_file_size_q(const char *path);   /* File.size?: nil when missing or empty */
sp_bool sp_file_pipe(const char *path);
sp_bool sp_file_pipe_io(sp_File *io);
sp_bool sp_file_identical(const char *a, const char *b);
const char *sp_file_realpath(const char *path);
sp_bool sp_file_absolute_path_p(const char *path);
sp_int sp_file_chown(const char *path, sp_int uid, sp_int gid);
const char *sp_file_read_len(const char *path, sp_int n);
const char *sp_file_read_at(const char *path, sp_int n, sp_int off);
const char *sp_file_read_from(const char *path, sp_int off);
const char *sp_file_read_o(const char *path, sp_oint n);
void sp_file_read_open_check(const char *path);
void sp_file_read_offset_check(const char *path, sp_int off, int bin);
const char *sp_file_read_at_o(const char *path, sp_oint n, sp_int off);
sp_int sp_file_chmod(sp_int mode, const char *path);
sp_int sp_file_truncate(const char *path, sp_int n);
sp_int sp_file_write_at(const char *path, const char *data, sp_int off);
sp_int sp_file_write_mode(const char *path, const char *data, const char *mode);
sp_int sp_file_write_perm(const char *path, const char *data, const char *mode, sp_oint perm);
/* File.open with integer open(2) flags: open the fd, then wrap it in the
   stdio handle the sp_File surface expects (#2788). */
sp_File *sp_File_open_flags(const char *path, sp_int fl);
sp_File *sp_File_open_flags_perm(const char *path, sp_int fl, sp_oint perm);
sp_File *sp_File_open_perm(const char *path, const char *mode, sp_oint perm);
/* The same open, with a mode whose kind only the run time knows: a value read
   out of a mixed container, or a flags word a caller computed into a boxed
   slot. CRuby asks #to_int before #to_str, so an Integer-ish mode is a flag
   word and anything else a mode string; the typed arms above are picked by the
   argument's static type, and this is the arm for when there is none to pick
   by (#4596). A nil mode is CRuby's default "r". A nil perm is 0666, which
   both callees read it as. */
static SP_O0_INLINE sp_File *sp_File_open_val(const char *path, sp_RbVal mode, sp_oint perm) {
  if (mode.tag == SP_TAG_INT || mode.tag == SP_TAG_BIGINT)
    return sp_File_open_flags_perm(path, sp_poly_to_i(mode), perm);
  if (mode.tag == SP_TAG_NIL) return sp_File_open_perm(path, "r", perm);
  return sp_File_open_perm(path, sp_poly_arg_str_chk(mode), perm);
}
/* File.stat(path) / File#stat: a path-carrying handle whose metadata methods
   (size/mtime/atime/ctime/ftype/mode) stat the path -- the pragmatic subset of
   File::Stat this backend models (#2775, #2790). */
void sp_file_stat_scan(void *p);
sp_File *sp_file_stat_handle(const char *path);
sp_File *sp_io_stat_handle(sp_File *f);   /* IO#stat: fstat(2) of the descriptor, kept in the handle */
sp_Time *sp_io_birthtime(sp_File *f);     /* File#birthtime / File::Stat#birthtime */
sp_int sp_File_chmod(sp_File *f, sp_int mode);            /* File#chmod: fchmod(2) */
sp_int sp_File_chown(sp_File *f, sp_int uid, sp_int gid); /* File#chown: fchown(2) */
sp_File *sp_file_lstat_handle(const char *path);
sp_bool sp_stat_nofollow(sp_File *f);
sp_oint sp_stat_size(sp_File *f);                  /* File::Stat#size: nil when the stat fails */
sp_oint sp_stat_field(sp_File *f, sp_int which);   /* uid/gid/nlink/dev/ino/blksize/blocks/rdev; nil when the stat fails */
sp_int sp_stat_pred(sp_File *f, sp_int kind);     /* pipe?/zero?/readable?/... (kinds 0..6) */
sp_oint sp_stat_size_q(sp_File *f);                /* File::Stat#size?: nil when the stat fails or the size is 0 (was kind 7) */
sp_int sp_File_truncate(sp_File *f, sp_int n);   /* File#truncate: ftruncate(2) on the handle */
sp_int sp_File_size(sp_File *f);                 /* File#size: fstat(2) of the handle */
sp_int sp_stat_type_pred(sp_File *f, sp_int kind);  /* file?/directory?/symlink?/... honouring the handle's stat mode */
sp_Time sp_statv_handle_time(sp_File *f, sp_int kind);  /* mtime/atime/ctime, likewise */
sp_Time *sp_stat_handle_time(sp_File *f, sp_int kind);
sp_int sp_stat_mode(sp_File *f);
const char *sp_stat_ftype(sp_File *f);
sp_int sp_file_stat_mode(const char *path);
/* IO#puts with an Array argument: one element per line, recursively (#2813) */
void sp_File_puts_val(sp_File *f, sp_RbVal v);
/* A boxed IO handle read back out of a poly slot (an IO.pipe element, a
   poly-widened local): unbox for the IO instance dispatch, NoMethodError on
   any other tag. */
static SP_O0_INLINE sp_File *sp_poly_as_io(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p) return (sp_File *)v.v.p;
  sp_raise_poly_nomethod(m, v);
  return NULL;
}
/* Kernel#puts and Kernel#print through a boxed $stdout (the boxed receiver's
   arm of a bare puts the program's $stdout assignment routes through it): an
   IO takes the argument as IO#puts and IO#write do; an object of the
   program's whose class has a write takes it through that write, as
   CRuby's Kernel#puts does on an object that is no IO (rb_io_puts): each
   line, and its newline when the line ends in none, handed to write
   (sp_user_write_hook, which makes the two one call or two by the write's
   arity), a String argument as the String it is; print hands each argument
   to write as it is. Anything else raises the NoMethodError the IO
   conversion raises. */
static SP_O0_INLINE void sp_poly_write_through(sp_RbVal recv, const char *m, int argc, sp_RbVal *argv) {
  if (!(recv.tag == SP_TAG_OBJ && recv.v.p && sp_user_write_hook && sp_user_write_hook(recv, argc, argv)))
    sp_raise_poly_nomethod(m, recv);
}
/* One line of puts through write: the String `line` (the argument itself, as
   CRuby hands it) when it is one, else a String of the n bytes at txt, which
   the caller roots; then the newline, unless the line ends in one. */
void sp_poly_puts_line_to(sp_RbVal recv, sp_RbVal line, const char *txt, size_t n);
void sp_poly_puts_to(sp_RbVal recv, sp_RbVal v);
/* puts with no argument: the newline alone */
static SP_O0_INLINE void sp_poly_puts_nl_to(sp_RbVal recv) {
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_IO && recv.v.p) { sp_File_write((sp_File *)recv.v.p, "\n"); return; }
  SP_GC_ROOT_RBVAL(recv);
  sp_RbVal nl = sp_box_str_new(sp_str_dup(SPL("\n")));
  SP_GC_ROOT_RBVAL(nl);
  sp_poly_write_through(recv, "puts", 1, &nl);
}
static SP_O0_INLINE void sp_poly_print_to(sp_RbVal recv, sp_RbVal v) {
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_IO && recv.v.p) { sp_File_write_poly((sp_File *)recv.v.p, v); return; }
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(v);
  sp_poly_write_through(recv, "print", 1, &v);
}
/* File.fnmatch, by CRuby's rules; the flags are SP_FNM_* (sp_io.h) */
sp_bool sp_file_fnmatch(const char *pat, const char *path, sp_int flags);
const char *sp_file_dirname(const char *path);
const char *sp_file_basename(const char *path);
/* File.split(path) -> [dirname, basename] */
sp_StrArray *sp_file_split(const char *path);
/* File.size(path) -> byte size. Raises Errno::ENOENT on a missing path,
   matching MRI (and sp_file_read / sp_filev_mtime, which stat/open the
   same way). */
/* sp_file_size: moved to lib/sp_cold.c */
sp_int sp_file_size(const char *path);
/* File.zero?/empty?: a zero-length non-directory (regular file, /dev/null,
   ...); false when the path is missing (#2783). */
sp_bool sp_file_zero(const char *path);
/* sp_backtick: moved to lib/sp_cold.c */
const char *sp_backtick(const char *cmd);
/* sp_file_basename: moved to lib/sp_cold.c */
const char *sp_file_basename(const char *path);
const char *sp_file_basename2(const char *path, const char *suffix);
/* A later path conversion can mutate this String. Hold the bytes selected
   by the current conversion until the file operation consumes them. */
static SP_O0_INLINE sp_String *sp_file_path_snapshot(const char *bytes) {
  SP_GC_ROOT_STR(bytes);
  return sp_str_is_frozen_val(bytes)
      ? sp_String_new_shared(bytes) : sp_String_new_unfrozen(bytes);
}
sp_int sp_file_delete_splat(sp_RbVal args);
/* Arrays flatten recursively (#2786); non-Arrays use the path protocol. */
void sp_file_join_flat(sp_RbVal v, sp_StrArray *parts, int depth);
static SP_O0_INLINE const char *sp_file_join_vals(sp_RbVal *vals, int n) {
  sp_StrArray *parts = sp_StrArray_new();
  SP_GC_ROOT(parts);
  for (int i = 0; i < n; i++) sp_file_join_flat(vals[i], parts, 0);
  /* the join reads bytes: a row of them, while `parts` still holds the handles */
  const char **bs = (const char **)sp_pl_alloc(sizeof(const char *) * (size_t)(parts->len + 1));
  if (!bs) sp_oom_die();
  for (sp_int i = 0; i < parts->len; i++) bs[i] = SP_SEB(parts->data[i]);
  const char *joined = sp_file_join(bs, (int)parts->len);
  sp_pl_free(bs);
  return joined;
}
/* Issue #892: File.dirname / File.extname / Dir.pwd. */
const char *sp_file_dirname(const char *path);
/* sp_file_extname: moved to lib/sp_cold.c */
const char *sp_file_extname(const char *path);
const char *sp_dir_pwd(void);
/* Dir singleton methods. mkdir/rmdir/chdir use the platform call (the
   Windows _-prefixed variants take a single path argument); each returns
   0 on success, matching CRuby's `Dir.mkdir` etc. */
sp_int sp_dir_mkdir(const char *path);
sp_int sp_dir_mkdir_mode(const char *path, sp_int mode);
sp_int sp_dir_rmdir(const char *path);
sp_int sp_dir_chdir(const char *path);
sp_int sp_dir_chdir0(const char *path);  /* the block form's label */
const char *sp_dir_home(void);
/* Wildcard match for a single path component: `*` (any run, no `/`),
   `?` (one char). Recursive over `*`; adequate for the common
   single-directory glob patterns. */
/* sp_fnmatch1: moved to lib/sp_cold.c */
int sp_fnmatch1(const char *pat, const char *str);
/* Recursive helper for a double-star glob: visit `fsdir` and every descendant,
   and in each match `tail` (a single-component pattern) against the directory's
   entries. `outprefix` is prepended to a match to reproduce the path shape Ruby
   returns (the text before the double-star is preserved verbatim; a cwd-anchored
   pattern yields bare names). Symlinked directories are not traversed, matching
   CRuby's default and avoiding cycles. Hidden entries are skipped unless `tail`
   starts with a dot; hidden directories are never descended. */
/* sp_dir_glob_rec: moved to lib/sp_cold.c */
void sp_dir_glob_rec(const char *fsdir, const char *outprefix,
                            const char *tail, sp_StrArray *a);
/* Dir.glob(pattern): the paths matching `pattern`, component by component.
   A recursive double-star component walks that subtree. Hidden entries
   match only when the pattern itself begins with `.`. The order is
   CRuby's: each directory's names sorted, depth first (sp_glob_helper in
   lib/sp_cold.c). */
/* sp_dir_glob: moved to lib/sp_cold.c */
sp_StrArray *sp_dir_glob(const char *pattern);
sp_StrArray *sp_dir_glob_base(const char *pattern, const char *base);
sp_StrArray *sp_dir_glob_options(const char *pattern, const char *base, sp_bool dotmatch, sp_RbVal sort);
sp_StrArray *sp_dir_glob_flags(const char *pattern, const char *base, sp_int flags, sp_RbVal sort);
/* Dir.glob(pattern, base:, flags:, sort:): the values come boxed, in source
   order; a keyword not given is nil with its `given` flag 0. A nil base: is
   no base, flags: converts as an Integer argument (a Float truncates, a
   String or nil is TypeError). The runtime applies glob-specific flag
   semantics; a sort: not given is true. An Array pattern globs each of
   its patterns in order under the same options, the results concatenated
   (a match two patterns share kept twice, as CRuby does). */
sp_StrArray *sp_dir_glob_keywords(sp_RbVal pattern, sp_RbVal base, sp_RbVal flags,
                                         int flags_given, sp_RbVal sort, int sort_given);
sp_StrArray *sp_dir_glob_dot(const char *pattern);
/* Dir.entries / Dir.children: every entry of one directory, dotfiles
   included; children drops "." / "..". Sorted for determinism (CRuby
   leaves readdir order unspecified). A missing directory raises like
   CRuby, not the glob-style empty result. */
/* sp_dir_entries_impl: moved to lib/sp_cold.c */
sp_StrArray *sp_dir_entries_impl(const char *path, int children);
/* The same with an encoding: keyword (nil, an Encoding or a name). */
sp_StrArray *sp_dir_entries_enc(const char *path, int children, sp_RbVal enc);
/* ---- Dir handles (#2821): an open directory stream with its path ---- */
/* sp_Dir moved to sp_io.h (used by the Dir ops in lib/sp_cold.c). */
void sp_Dir_fin(void *p);
void sp_Dir_scan(void *p);
sp_Dir *sp_Dir_new(const char *path);
sp_Dir *sp_dir_dup_handle(sp_Dir *source);
sp_Dir *sp_Dir_for_fd(sp_int fd);
sp_StrArray *sp_Dir_entries_h(sp_Dir *d, sp_int children);
sp_int sp_Dir_fchdir(sp_int fd);
const char *sp_Dir_read(sp_Dir *d);
const char *sp_Dir_path(sp_Dir *d);
const char *sp_Dir_path_copy(sp_Dir *d);
sp_RbVal sp_Dir_close(sp_Dir *d);
sp_Dir *sp_Dir_rewind(sp_Dir *d);
sp_int sp_Dir_tell(sp_Dir *d);
sp_Dir *sp_Dir_seek(sp_Dir *d, sp_int pos);
sp_int sp_Dir_fileno(sp_Dir *d);
sp_StrArray *sp_dir_entries(const char *path);
/* Dir.empty?(path): a directory with no non-dot entries; a non-directory is
   false, a missing path CRuby's Errno::ENOENT (#2823). */
sp_bool sp_dir_empty(const char *path);
/* Dir.home(user): the named user's home from the passwd db (#2830). */
const char *sp_dir_home_user(const char *user);
/* Dir.glob([pat, ...]): each pattern globbed in order, results concatenated
   (#2828). Each pattern is a boxed String. */
sp_PolyArray *sp_enum_items_from(sp_RbVal v);   /* defined below */
sp_StrArray *sp_dir_glob_multi(sp_RbVal pats);
/* Dir.glob([pat, ...], File::FNM_DOTMATCH): each pattern globbed in order,
   results concatenated, a match two patterns share kept twice. Each pattern
   is converted as a path argument is, so one that is no String (nor names a
   path through #to_path) raises TypeError, as in CRuby. */
sp_StrArray *sp_dir_glob_multi_dot(sp_RbVal pats);
/* A boxed pattern may hold an Array of patterns; anything else converts as
   a path argument does. */
static SP_O0_INLINE sp_StrArray *sp_dir_glob_dot_boxed(sp_RbVal pattern) SP_UNUSED;
static SP_O0_INLINE sp_StrArray *sp_dir_glob_dot_boxed(sp_RbVal pattern) { pattern = sp_arr_res(pattern);
  SP_GC_ROOT_RBVAL(pattern);
  if (pattern.tag == SP_TAG_OBJ && sp_poly_is_array_kind(pattern.cls_id))
    return sp_dir_glob_multi_dot(pattern);
  return sp_dir_glob_dot(sp_poly_arg_path(pattern));
}
sp_StrArray *sp_dir_children(const char *path);

/* File.expand_path(path[, base]) -- CRuby-compatible pure-string
   expansion (does NOT require the path to exist). A leading `~` / `~/`
   becomes $HOME; a relative path is resolved against `base` (itself
   expanded; NULL means the current working directory); and `.` / `..` /
   duplicate-slash segments are collapsed. `~user` is unsupported and is
   left as-is. */
/* File.expand_path (definition in lib/sp_cold.c). */
const char *sp_file_expand_path(const char *path, const char *base);
const char *sp_file_absolute_path(const char *path, const char *base);

/* Read a file's bytes into a fresh IntArray. Distinct from
   `sp_str_bytes(sp_file_read(path))` because plain sp_str_bytes uses
   null-termination and stops at the first 0x00 byte -- wrong for
   binary data (e.g. .nes ROM files). */
/* sp_file_binread_bytes: moved to lib/sp_cold.c */
sp_IntArray *sp_file_binread_bytes(const char *path);

/* `arr.slice!(from, n)` -- returns a fresh array of `n` elements
   starting at `from` and removes them from `a`. IntArray uses its
   `start` field for an O(1) head peel (from == 0); the others
   shift the tail down to fill the hole. */
/* at_exit hooks: a static LIFO of registered procs. Initialized
   zero-len in BSS; sp_at_exit_run (below, with sp_proc_call) hands it
   to the drain in lib/sp_exc.c, which drains it in reverse-registration
   order on every path that ends the program the way CRuby runs the
   hooks on.
   The table is a GC root: the registering expression stores the Proc
   here and drops it, so between `at_exit { }` and the hook actually
   running this array is the only reference to the Proc and to the
   environment it captured. */
#ifndef SP_AT_EXIT_MAX
#define SP_AT_EXIT_MAX 256
#endif
struct sp_Proc;
static struct sp_Proc *sp_at_exit_hooks[SP_AT_EXIT_MAX];
static sp_int sp_at_exit_count = 0;
/* Threaded build: the table is shared by every worker, and on the exit, abort
   and uncaught-raise paths the drain runs on main while the helper workers are
   still executing green threads (CRuby keeps them alive across the hooks too),
   so a thread registering a hook at that moment pushes while main pops. One
   mutex around the push and the pop; the hook itself is called outside it,
   since it may register another. No-op in the single-threaded build, the way
   SP_HEAP_LOCK is, so that build compiles the code it did. */
#ifdef SP_THREADS
static pthread_mutex_t sp_at_exit_lock = PTHREAD_MUTEX_INITIALIZER;
#define SP_AT_EXIT_LOCK()   sp_mutex_rt_lock(&sp_at_exit_lock)
#define SP_AT_EXIT_UNLOCK() sp_mutex_rt_unlock(&sp_at_exit_lock)
#else
#define SP_AT_EXIT_LOCK()   ((void)0)
#define SP_AT_EXIT_UNLOCK() ((void)0)
#endif
/* `at_exit { }`: the registering expression evaluates to the proc. */
static inline struct sp_Proc *sp_at_exit_push(struct sp_Proc *p) {
  SP_AT_EXIT_LOCK();
  sp_at_exit_hooks[sp_at_exit_count++] = p;
  SP_AT_EXIT_UNLOCK();
  sp_at_exit_armed = 1;
  return p;
}
static SP_O0_INLINE void sp_mark_at_exit_hooks(void) {
  for (sp_int i = 0; i < sp_at_exit_count; i++)
    if (sp_at_exit_hooks[i]) sp_gc_mark(sp_at_exit_hooks[i]);
}



/* External Enumerator: a cursor over a snapshot of a collection's elements
   (boxed into a PolyArray at creation). #next / #peek walk the cursor and raise
   StopIteration past the end; #rewind resets it. Block-form chains (each.map,
   each.with_index, ...) are handled by codegen and never build this object. */
/* Two flavors: a materialized snapshot (items + cursor, from a collection's
   blockless #each) or a fiber-backed generator (Enumerator.new { |y| ... },
   where `y << v` is a Fiber.yield). The fiber is created lazily on first #next
   and re-created on #rewind. */
#include "sp_enum.h"   /* sp_Enumerator; cursor/generator ops in lib/sp_cold.c */
#ifndef SPINEL_EXT_HOST
#define sp_aseq_new(recv, a0, a1, form) (sp_poly_add_hook_lib = sp_poly_add, sp_aseq_new(recv, a0, a1, form))
#endif
/* Enumerator#dup / #clone: a shallow struct copy is a distinct object (its
   cursor rewinds independently; == compares by pointer, so dup != original). */
void sp_Enumerator_scan(void *p);
sp_Enumerator *sp_Enumerator_dup(sp_Enumerator *e);
sp_Enumerator *sp_Enumerator_dup_unfrozen(sp_Enumerator *e);
sp_Enumerator *sp_Enumerator_clone(sp_Enumerator *e);
sp_PolyArray *sp_enum_items_from(sp_RbVal v);
/* Array#bsearch without a block returns an Enumerator whose size is unknown.
   Its receiver remains the source shown by Enumerator#inspect. */
sp_Enumerator *sp_Enumerator_new_from_items(sp_PolyArray *items);
sp_Enumerator *sp_enum_with_src(sp_Enumerator *e, sp_RbVal src, const char *meth);
/* ...a gsub or gsub! Enumerator, holding its pattern too: its each with a
   block runs the substitution on src (sp_enum_gsub_each) */
sp_Enumerator *sp_enum_with_gsub(sp_Enumerator *e, sp_RbVal src, sp_RbVal pat, const char *meth);
sp_Enumerator *sp_poly_bsearch_enum(sp_RbVal v);
/* The items each_with_index walks on a boxed receiver: an Array's elements,
   and a Hash's [key, value] pairs, a Range's members or an Enumerator's
   values (sp_enum_items_from); anything else, as before, none. */
sp_PolyArray *sp_poly_ewi_items(sp_RbVal v);
/* Poly-receiver #to_a: nil is the empty array, arrays and hashes materialize
   through sp_enum_items_from (a hash yields its [key, value] pairs), and any
   other value raises CRuby's NoMethodError. */
static SP_O0_INLINE sp_PolyArray *sp_poly_to_a_arr(sp_RbVal v) { return sp_poly_to_a_arr_as(v, "to_a", 1); }
/* ... the members an Enumerable method `m` walks: nil has #to_a (the empty
   Array) but none of the Enumerable methods, so it is m's NoMethodError, as
   anything else that is no collection is */
sp_PolyArray *sp_poly_to_a_arr_as(sp_RbVal v, const char *m, int nil_ok);
/* A boxed receiver of the Enumerable method `m` that answers an Enumerator
   (each_entry, reverse_each, ...): a value that is no collection is m's
   NoMethodError when the call is made, where the Enumerator walked it as
   empty (nil, a user object with no #each) */
sp_RbVal sp_poly_enum_chk(sp_RbVal v, const char *m);
/* One end of a numeric Range for Range#overlap?: absent (nil), or an
   Integer or a Float. */
typedef struct { int nil, flt; sp_int i; sp_float f; } sp_range_end_t;
int sp_range_end_cmp(sp_range_end_t a, sp_range_end_t b);
/* The ends of a boxed Integer or Float Range; 0 when v is no such Range. */
int sp_range_ends(sp_RbVal v, sp_range_end_t *b, sp_range_end_t *e, int *excl);
/* No value lies between b and e: b past e, or equal with the end excluded.
   An absent end bounds nothing. */
int sp_range_empty_region(sp_range_end_t b, sp_range_end_t e, int excl);
/* Range#overlap? between two numeric Ranges, as CRuby's range_overlap
   decides it: some value lies in both, so neither may be empty. The receiver
   is no Range: NoMethodError; the argument is none: TypeError. */
/* Range#overlap? for a String Range receiver, as CRuby's range_overlap. An
   end is nil, a String or a number (sp_range_end_t); a String and a number
   are incomparable, which CRuby reads as an empty region, and two
   incomparable begins as no overlap. */
typedef struct { int nil; const char *s; int num; sp_range_end_t n; } sp_srange_end_t;
int sp_srange_end_cmp(sp_srange_end_t a, sp_srange_end_t b);
int sp_srange_empty_region(sp_srange_end_t b, sp_srange_end_t e, int excl);
sp_bool sp_srange_overlap_v(sp_StrRange a, sp_RbVal o);
/* A Range of the program's objects (sp_ObjRange): its ends compare through
   sp_poly_cmp, which reaches the class's own <=>; a value they do not
   compare with is covered by nothing, as CRuby's r_less answers */
int sp_orange_le(sp_RbVal a, sp_RbVal b, int strict);
/* Range#each over objects: from the begin by succ while <=> keeps it within
   the end, CRuby's range_each_func; materialized, so an endless one cannot */
SP_UNUSED sp_PolyArray *sp_orange_to_a(const sp_ObjRange *r);
/* A walk by succ one member at a time, as range_each_func does: an endless
   Range runs until the block breaks. The begin must answer succ. */
sp_RbVal sp_orange_walk_start(const sp_ObjRange *r);
/* 2 for a member equal to an inclusive end: it is the last, and its succ is
   not called, as range_each_func stops (that succ may raise or not advance) */
static SP_O0_INLINE SP_UNUSED int sp_orange_walk_on(const sp_ObjRange *r, sp_RbVal v) {
  if (r->last.tag == SP_TAG_NIL) return 1;
  sp_bool ok = FALSE; sp_int c = sp_poly_cmp(v, r->last, &ok);
  if (!ok || c > 0) return 0;
  return c < 0 ? 1 : r->excl ? 0 : 2;
}
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_orange_walk_succ(sp_RbVal v) {
  sp_bool ok = FALSE;
  sp_RbVal n = sp_obj_succ_hook(v, 0, &ok);
  if (!ok) sp_raise_nomethod(sp_nomethod_msg("succ", v));
  return n;
}
/* the boxed walk (sp_poly_iter_walk): a copy of the Range that pulls its
   next member only when the loop asks whether there is one more */
sp_RbVal sp_orange_walker(const sp_ObjRange *r);
SP_UNUSED sp_int sp_orange_walk_len(sp_ObjRange *w);
sp_RbVal sp_orange_walk_at(sp_ObjRange *w, sp_int i);
/* n members walked, so an endless Range answers too. Range#first(n) stops
   when the walk yields one member more (range.c first_i), so the nth member's
   succ runs, unless it is the inclusive end; Enumerable#take stops right
   after the nth member (take_i) */
sp_PolyArray *sp_orange_walk_n(const sp_ObjRange *r, sp_int n, int one_more);
sp_PolyArray *sp_orange_first_n(const sp_ObjRange *r, sp_int n);
/* Enumerable#take: the negative count's own message */
sp_PolyArray *sp_orange_take(const sp_ObjRange *r, sp_int n);
/* the ends must compare, as the boxed constructor (sp_range_new_box) checks */
sp_ObjRange *sp_orange_new_typed(sp_RbVal f, sp_RbVal l, sp_int x);
sp_bool sp_orange_cover(const sp_ObjRange *r, sp_RbVal v);
sp_bool sp_orange_eq(const sp_ObjRange *a, const sp_ObjRange *b);
sp_int sp_orange_hash(const sp_ObjRange *r);
/* a when arm: a variable holding nil matches nil, and Range#=== takes no Range */
sp_bool sp_orange_case_eq(const sp_ObjRange *r, sp_RbVal v);
/* An end CRuby's range_include_internal answers by cover? for without a
   call: a numeric one or a Time (linear_object_p) */
int sp_orange_end_linear(sp_RbVal v);
/* ... and one whose to_int answers an Integer (rb_check_to_integer), asked
   of each end after neither is linear */
int sp_orange_end_to_int(sp_RbVal v);
/* Range#include? / #member?: for program objects that are not numeric-like,
   CRuby refuses an open end and otherwise walks by succ, comparing each
   member with == (Enumerable#include?), so a value between members is not
   included although cover? says it is */
sp_bool sp_orange_include(const sp_ObjRange *r, sp_RbVal v);
/* Range#min / #max without iterating: the begin, or an inclusive end; nil
   for an empty Range. An exclusive max is Enumerable#max over the succ walk,
   as range_max hands it to super */
sp_RbVal sp_orange_min(const sp_ObjRange *r);
sp_RbVal sp_orange_max(const sp_ObjRange *r);
/* Range#overlap? as range_overlap answers it: the ends compared by <=>, an
   incomparable pair an empty region, the other side any kind of Range */
int sp_orange_empty_region(sp_RbVal b, sp_RbVal e, int excl);
#define SP_IS_ANY_RANGE(x) ((x).tag == SP_TAG_OBJ && (x).v.p && \
  ((x).cls_id == SP_BUILTIN_RANGE || (x).cls_id == SP_BUILTIN_FLOAT_RANGE || (x).cls_id == SP_BUILTIN_STR_RANGE || \
   (x).cls_id == SP_BUILTIN_TIME_RANGE || (x).cls_id == SP_BUILTIN_OBJ_RANGE))
sp_bool sp_orange_overlap_v(sp_RbVal a, sp_RbVal o);
sp_Enumerator *sp_Enumerator_new_from(sp_RbVal arr);
/* a blockless each, each_entry or reverse_each on a boxed receiver, with
   no size over a String Range or one of the program's objects (sp_poly_cold.c) */
sp_Enumerator *sp_poly_each_enum(sp_RbVal v, const char *m);
/* ...and on a Range of the program's objects, an endless one walked lazily
   by succ (sp_poly_cold.c) */
sp_Enumerator *sp_orange_each_enum(sp_RbVal box, const char *m);
/* Range#step(n) over a Range of objects, as CRuby's range_step reads a
   non-Numeric begin: from the begin by its own `+ n`, in the direction the
   begin goes to the end, while <=> keeps the member on the begin's side of
   the end; an end equal to the begin is the one member of an inclusive
   Range, and a step that moves the other way none. The walk's state: 0 done,
   1 or -1 the direction (the member in hand is yielded), 2 endless, 3 the
   member in hand is the last (the inclusive end). */
int sp_orange_step_cmp(sp_RbVal a, sp_RbVal b);
static SP_O0_INLINE SP_UNUSED int sp_orange_step_init(const sp_ObjRange *r, sp_RbVal n, int blk) {
  SP_GC_ROOT(r); SP_GC_ROOT_RBVAL(n);
  if (r->first.tag == SP_TAG_NIL)
    sp_raise_cls("ArgumentError", blk ? "#step iteration for beginless ranges is meaningless"
                                      : "#step for non-numeric beginless ranges is meaningless");
  if (r->last.tag == SP_TAG_NIL) return 2;
  int dir = sp_orange_step_cmp(r->first, r->last);
  if (dir == 2) return 0;
  if (dir == 0) return r->excl ? 0 : 3;
  if (sp_orange_step_cmp(r->first, sp_poly_add(r->first, n)) != dir) return 0;
  return -dir;
}
/* the member after v, and the state it is taken in */
static SP_O0_INLINE SP_UNUSED int sp_orange_step_next(const sp_ObjRange *r, sp_RbVal *v, sp_RbVal n, int st) {
  if (st == 3) return 0;
  *v = sp_poly_add(*v, n);
  if (st == 2) return 2;
  int c = sp_orange_step_cmp(*v, r->last);
  if (c == -st) return st;
  return c == 0 && !r->excl ? 3 : 0;
}
static SP_O0_INLINE sp_RbVal sp_orange_send(sp_ObjRange *r, const char *n, int argc, sp_RbVal a0) {
  SP_GC_ROOT(r);
  if (argc == 0) {
    if (!strcmp(n, "begin")) return r->first;
    if (!strcmp(n, "first")) return sp_orange_first(r);
    if (!strcmp(n, "end")) return r->last;
    if (!strcmp(n, "last")) return sp_orange_last(r);
    if (!strcmp(n, "min")) return sp_orange_min(r);
    if (!strcmp(n, "max")) return sp_orange_max(r);
    if (!strcmp(n, "minmax")) {
      sp_PolyArray *mm = sp_PolyArray_new(); SP_GC_ROOT(mm);
      sp_PolyArray_push(mm, sp_orange_min(r));
      sp_PolyArray_push(mm, sp_orange_max(r));
      return sp_box_poly_array(mm);
    }
    if (!strcmp(n, "to_a") || !strcmp(n, "entries")) return sp_box_poly_array(SP_ORANGE_WALK(r));
    if (!strcmp(n, "count")) return r->last.tag == SP_TAG_NIL || r->first.tag == SP_TAG_NIL ? sp_box_float(HUGE_VAL) : sp_box_int(SP_ORANGE_WALK(r)->len);
    if (!strcmp(n, "exclude_end?")) return sp_box_bool(r->excl != 0);
    if (!strcmp(n, "to_s")) return sp_box_str_new(sp_orange_to_s(r));
    if (!strcmp(n, "inspect")) return sp_box_str_new(sp_orange_inspect(r));
    if (!strcmp(n, "hash")) return sp_box_int(sp_orange_hash(r));
    if (!strcmp(n, "frozen?")) return sp_box_bool(!r->unfrozen || sp_gc_is_frozen((void *)r));
  }
  if (argc == 1) {
    if (!strcmp(n, "cover?")) return sp_box_bool(sp_orange_cover(r, a0));
    if (!strcmp(n, "include?") || !strcmp(n, "member?")) return sp_box_bool(sp_orange_include(r, a0));
    /* === takes no Range, as cover? does */
    if (!strcmp(n, "==="))
      return sp_box_bool(!(a0.tag == SP_TAG_OBJ && a0.cls_id == SP_BUILTIN_OBJ_RANGE) && sp_orange_cover(r, a0));
    if (!strcmp(n, "==") || !strcmp(n, "eql?"))
      return sp_box_bool(a0.tag == SP_TAG_OBJ && a0.cls_id == SP_BUILTIN_OBJ_RANGE && sp_orange_eq(r, (sp_ObjRange *)a0.v.p));
    if (!strcmp(n, "overlap?")) return sp_box_bool(sp_orange_overlap_v(sp_box_obj(r, SP_BUILTIN_OBJ_RANGE), a0));
    if (!strcmp(n, "first")) return sp_box_poly_array(sp_orange_first_n(r, sp_poly_to_i(a0)));
    /* step(n) and %(n) without a block: the members from the begin by `+ n`
       (the begin's own +, as CRuby's Range#step reads a non-Numeric begin),
       up to the end, as an Enumerator (the walk of sp_orange_step_init) */
    if ((!strcmp(n, "step") || !strcmp(n, "%")) && r->last.tag != SP_TAG_NIL) {
      SP_GC_ROOT_RBVAL(a0);
      sp_PolyArray *items = sp_PolyArray_new(); SP_GC_ROOT(items);
      sp_RbVal x = r->first; SP_GC_ROOT_RBVAL(x);
      for (int st = sp_orange_step_init(r, a0, 0); st; st = sp_orange_step_next(r, &x, a0, st))
        sp_PolyArray_push(items, x);
      sp_Enumerator *e = sp_Enumerator_new_from(sp_box_poly_array(items)); SP_GC_ROOT(e);
      /* (walked over the members, but the Range's own Enumerator: each answers
         the Range, the size is unknown, as CRuby's for a non-Numeric begin, and
         it shows as #<Enumerator: a..b:step(3)>; sp_sprintf allocates, and can
         age e: the barrier follows it) */
      const char *li = sp_poly_inspect(a0); SP_GC_ROOT_STR(li);
      const char *m = sp_sprintf("%s(%s)", n, li);
      sp_gc_wb((void *)e);
      e->source = sp_box_obj(r, SP_BUILTIN_OBJ_RANGE); e->size_nil = 1; e->meth = m;
      return sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
    }
  }
  sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for an instance of Range", n));
  return sp_box_nil();
}
sp_bool sp_range_overlap_v(sp_RbVal a, sp_RbVal o);
/* Enumerable#entries on a boxed receiver: an Array's elements, a Hash's
   [key, value] pairs, an Integer or String Range's members, an Enumerator's
   values, a Dir's names and a Struct's members, always in a new Array (an Array's to_a
   answers the Array itself); anything else raises NoMethodError naming
   entries, nil among them, which has to_a but not entries. */
sp_PolyArray *sp_poly_entries(sp_RbVal v);
/* The elements of a boxed receiver of an Enumerable method `nm` served
   through them (each_slice, each_cons, zip, sort_by, ...). nil has to_a but
   none of these, so it raises NoMethodError naming `nm` where
   sp_poly_to_a_arr would answer [] and run the block zero times; any other
   receiver with no elements names `nm` too, not to_a. */
sp_PolyArray *sp_poly_enum_recv_arr(sp_RbVal v, const char *nm);

/* `to_h` on a boxed receiver. A Hash answers ITSELF -- CRuby returns self, so
   there is nothing to build and no copy to make. Every other kind goes through
   its pair list: an Array of two-element Arrays is the pair form CRuby accepts,
   and a Struct/Data answers its member table, nil an empty Hash. Anything
   else raises the NoMethodError the dispatch would have raised (#4170). */
sp_RbVal sp_poly_to_h_val(sp_RbVal v);
sp_RbVal sp_poly_to_h_pairs_val(sp_RbVal v);
/* Hash#merge on a poly hash (a hash read out of a container, any variant):
   fold both operands' pairs into a general PolyPoly hash, the receiver first
   then the argument overriding (#3162). */
sp_PolyPolyHash *sp_poly_hash_merge(sp_RbVal a, sp_RbVal b);
/* `recv.merge(other)` on a boxed receiver: only a Hash has merge, so nil or
   any other value is CRuby's NoMethodError, with the argument staged as its
   args. sp_poly_hash_merge itself takes nil as an empty start (the keyword
   folds call it so). Each member of merge's or merge!'s splatted list
   (`h.merge!(*hs)`) converts here too: a Hash is itself, a user object
   answers its #to_hash, and nil or any other value is a TypeError. */
sp_RbVal sp_poly_hash_merge_arg(sp_RbVal v);
SP_UNUSED sp_PolyPolyHash *sp_poly_hash_merge_m(sp_RbVal a, sp_RbVal b);
/* A boxed hash as the concrete symbol-keyed variant: itself when it already is
   one, rebuilt when every key is a Symbol (a hash folded through the general
   merge path is a PolyPolyHash regardless of its keys), and a TypeError only
   when a key really is not a Symbol (#3452). */
/* The same conversion at a parameter boundary an RBS seed pinned to a
   Symbol-keyed hash: the caller's value may be the boxed-key hash, which is a
   different C struct. A key the declared type cannot hold is the seed being
   wrong about the program, so say that rather than naming to_h (#3994). */
sp_SymPolyHash *sp_poly_as_sym_hash(sp_RbVal v);
sp_SymPolyHash *sp_seed_sym_hash_arg(sp_RbVal v);
sp_SymPolyHash *sp_poly_as_sym_hash(sp_RbVal v);
/* Hash#slice(*keys) on a boxed receiver: the sub-hash of the keys that are
   present, in the order given (#3449). */
sp_RbVal sp_poly_hash_slice(sp_RbVal v, int n, sp_RbVal *keys);
/* The result of filtering a boxed receiver: a Hash receiver answers a Hash
   rebuilt from the surviving [key, value] pairs, anything else the poly array
   the loop collected. Only the runtime value can decide, so select/reject/
   filter on a boxed receiver route their result through here (#3449). */
sp_RbVal sp_poly_kept_result(sp_RbVal orig, sp_PolyArray *kept);
/* The general boxed-key/value form of any boxed hash: the shape the read-only
   Hash/Enumerable face is compiled against when the receiver's variant is not
   known at the call site (#3449). A hash that is already general is handed back
   as-is; every other variant materializes, so this must stay read-only. A
   receiver that is not a hash at all raises the NoMethodError the call site
   would otherwise have raised. */
/* The receivers a boxed Hash face accepts (sp_poly_as_pp_hash's own test), see sp_poly_face_str_ok. */
static inline int sp_poly_face_hash_ok(sp_RbVal v) { return v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id); }
/* Which receivers a switch over several owners hands to its Enumerable arm: an
   Array or a Hash, the collections whose elements materialize. The Ranges and
   the rest have arms of their own in that switch. This is not
   sp_poly_face_enum_ok, which is what sp_poly_enum_recv accepts when the
   Enumerable face is the call's only owner (any object: sp_enum_items_from
   answers for the collections and raises for the others). */
/* (a Range of objects too: the Enumerable arm reads its members by succ,
   sp_enum_items_from, as its typed walks do; no Range arm takes it) */
static inline int sp_poly_face_enum_arm_ok(sp_RbVal v) {
  return sp_poly_face_array_ok(v) || sp_poly_face_hash_ok(v) ||
         (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p);
}
static SP_O0_INLINE sp_PolyPolyHash *sp_poly_as_pp_hash(sp_RbVal v, const char *nm) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_POLY_HASH)
    return (sp_PolyPolyHash *)v.v.p;
  if (!sp_poly_face_hash_ok(v)) {
    sp_raise_nomethod(sp_nomethod_msg(nm, v));
    return NULL;
  }
  return sp_poly_hash_merge(v, sp_box_nil());
}
/* deconstruct_keys(keys) on a boxed receiver. A Struct or Data answers as
   CRuby's Struct#deconstruct_keys: nil asks for every member; more keys than
   members answer {}; otherwise each key in turn -- a member's Symbol or String
   name, or for a Struct an index -- adds that member under the key as given,
   and the first key naming no member ends the hash there. A Data takes names
   only. Any other receiver is a Hash, answering itself, or NoMethodError. */
/* The subject of a hash pattern on a boxed value, as the keyed hash its
   #deconstruct_keys answers: a Time's fields (sp_timev_deconstruct_all, what
   the typed pattern reads), a user object through its to_h hook, and any
   other value as it is. Time was left as it is, so `in {year:}` never
   matched a Time read out of a container. */
sp_RbVal sp_poly_pat_keyed(sp_RbVal v);
sp_PolyPolyHash *sp_poly_deconstruct_keys(sp_RbVal v, sp_RbVal keys);
/* A boxed HANDLE back as its own pointer, for the exclusive-name face: the
   call site compiles the handle's own body against the result, so the runtime
   kind has to be checked first. A value of any other kind raises the
   NoMethodError the call site would otherwise have raised (#4158). */
static SP_O0_INLINE void *sp_poly_as_handle(sp_RbVal v, int cls_id, const char *nm) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == cls_id && v.v.p) return v.v.p;
  sp_raise_nomethod(sp_nomethod_msg(nm, v));
  return NULL;
}
/* The receiver of a Hash method reached through a boxed value, as the
   general hash (sp_poly_as_pp_hash); a mutator (`mut`) refuses a frozen
   original here, before the typed emitter works on the copy. */
sp_PolyPolyHash *sp_poly_hash_recv(sp_RbVal v, const char *m, int mut);
/* sub / gsub with a regexp and a boxed replacement: a Hash looks each match
   up (its #[] as the general hash reads it), anything else is the String
   replacement */
const char *sp_re_sub_v(mrb_regexp_pattern *pat, const char *str, sp_RbVal r);
const char *sp_re_gsub_v(mrb_regexp_pattern *pat, const char *str, sp_RbVal r);
const char *sp_str_sub_v(const char *str, const char *pattern, sp_RbVal r, int once);
/* A key or value the typed original has no representation for: the
   sibling of sp_raise_writeback_kind for a hash. */
SP_NORETURN SP_COLD void sp_raise_hash_writeback_kind(sp_RbVal v, const char *what, const char *into);
/* A String- or Integer-valued variant holds nil natively (a NULL, an
   Integer value's nil bit in vnil or the default's default_nil), so a nil
   the original already held is its own to keep. A
   shared-mutable handle is a String too -- the value a local stored here and
   appended to afterwards -- and goes in by its contents, as it does through
   sp_poly_arr_writeback. */
void sp_hash_wb_want(sp_RbVal v, int tag, int nil_ok, const char *what, const char *into);
void sp_hash_wb_want_string(sp_RbVal v, int nil_ok, const char *what, const char *into);
/* A mutator's write-back through a boxed hash: sp_poly_as_pp_hash gives a
   typed variant as a general COPY, so a merge! or compact! that ran on the
   copy never reached the original. Replace the original's entries with the
   copy's, in its own representation; a general hash shares storage and needs
   nothing. An entry the variant cannot hold -- a String key merged into a
   Symbol-keyed hash, a String value into an Integer-valued one -- is refused
   rather than coerced into a key or value it was not. Frozenness was refused
   at the coercion, before the mutator ran, and is refused again here for an
   original frozen since -- by its own argument, say. */
void sp_poly_hash_writeback_ex(sp_RbVal orig, sp_PolyPolyHash *work, int with_default);
void sp_poly_hash_writeback(sp_RbVal orig, sp_PolyPolyHash *work);
/* Hash#shift through a boxed receiver: the first-inserted pair, removed
   from the original in place (no general copy to write back), nil when
   empty. The first live entry is at SP_HHEAD(hash). */
sp_RbVal sp_poly_hash_shift(sp_RbVal v);
/* Hash#replace through a boxed receiver: the original takes the other
   hash's entries, in its own representation, through the write-back (which
   refuses a key or value the variant cannot hold); a general original takes
   them directly. The source's default comes with them, as in CRuby
   (`Hash.new(1).replace(b: 2).default` is nil). The bang transforms arrive
   here too -- analyze.c makes `h.transform_values! { }` a `replace` of the
   non-bang result -- and keep the receiver's own (`keep_default`), since
   the result they splice in is the receiver's entries transformed, not a
   hash of its own. sp_poly_replace (sp_cold.c) keeps the Array and String
   kinds. */
sp_RbVal sp_poly_hash_replace(sp_RbVal recv, sp_RbVal src, int keep_default);
sp_RbVal sp_poly_replace_any(sp_RbVal recv, sp_RbVal src);
/* The lowered bang transform (analyze.c): the transformed hash goes into
   the receiver; any other value is a `break` out of the block and is the
   answer, with the receiver untouched. */
sp_RbVal sp_poly_hash_splice(sp_RbVal recv, sp_RbVal v);
sp_RbVal sp_poly_hash_transform_splice(sp_RbVal recv, sp_RbVal v, int keys);
/* OpenStruct.new(hash) where hash is a runtime value (not a literal): seed the
   member table from the hash's entries, keys coerced to symbols. Copies, so
   mutating the OpenStruct does not alter the source hash (#3194). */
sp_OpenStruct *sp_openstruct_from_poly(sp_RbVal h);
/* Struct#members on a boxed value: the field-name symbols in order (the keys of
   the symbol-keyed to_h). */
sp_PolyArray *sp_poly_struct_members(sp_RbVal v);
/* Enumerable#sort on a boxed value (an array or hash read out of a poly
   container): a Hash sorts its [k, v] pairs like the typed Hash#sort path, an
   array sorts its elements; any other tag is CRuby's NoMethodError. */
sp_PolyArray *sp_poly_sort(sp_RbVal v);
/* min(n) / max(n) on a boxed receiver: the n smallest ascending, or the n
   largest descending. */
sp_RbVal sp_poly_arr_min_max_n(sp_RbVal v, sp_int n, int want_max);
static SP_O0_INLINE sp_RbVal sp_poly_arr_min_n(sp_RbVal v, sp_int n) { return sp_poly_arr_min_max_n(v, n, 0); }
static SP_O0_INLINE sp_RbVal sp_poly_arr_max_n(sp_RbVal v, sp_int n) { return sp_poly_arr_min_max_n(v, n, 1); }
/* Enumerable#uniq on a boxed value (an array read out of a poly container or
   an ivar that widened): the distinct elements, in first-seen order. Any
   non-array tag is CRuby's NoMethodError, through sp_poly_arr_recv. */
/* compact / flatten on a value only known to be an Array at run time -- one
   read out of a Hash value or an Array element. The typed-receiver forms are
   keyed on the storage kind, so these never reached them and the call fell
   through to the NoMethodError default, naming Array (#3423). Same shape as
   sp_poly_uniq below. */
sp_PolyArray *sp_poly_compact(sp_RbVal v);
/* #compact keeps the receiver's kind: a Hash drops the entries whose VALUE is
   nil and stays a Hash, an Array drops its nil elements (#3449). */
sp_RbVal sp_poly_compact_val(sp_RbVal v);
/* flatten / flatten(depth) on a boxed receiver: an Array flattens fully by
   default, a Hash its [key, value] pairs one level (Hash#flatten is
   to_a.flatten(1)); a depth unwraps that many levels, a negative one all. */
sp_PolyArray *sp_poly_flatten_d(sp_RbVal v, sp_int d, int has_d);
static SP_O0_INLINE sp_PolyArray *sp_poly_flatten(sp_RbVal v) { return sp_poly_flatten_d(v, 0, 0); }
/* String#gsub / #sub whose pattern is a poly value: a Regexp (the boxed
   compiled pattern) or a String, decided at runtime -- activesupport's
   inflection rules are [pattern, replacement] pairs of either kind, read
   out of one array. An object of the program is its #to_str, as CRuby
   converts it; anything else is CRuby's TypeError. */
const char *sp_poly_pat_gsub(sp_RbVal pat, const char *s, const char *rep, int once);
/* ...and with a Hash replacement r (boxed): each match looked up in it. A
   String pattern matches its own text, as Regexp.escape quotes it. */
void sp_repl_check(sp_RbVal r);
const char *sp_poly_pat_gsub_v(sp_RbVal pat, const char *s, sp_RbVal r, int once);
static inline const char *sp_poly_pat_gsub_v_own(sp_RbVal pat, const char *s, sp_RbVal r, int once) { sp_re_sub_matched = 0; return sp_poly_pat_gsub_v(pat, s, r, once); }
/* Time.at(sec, num, unit) with the unit known only at run time: the
   nanoseconds one unit of num is; any value but CRuby's unit Symbols is its
   ArgumentError */
int64_t sp_time_unit_nsec(sp_RbVal u);
/* sub! / gsub! answer nil when the call made no substitution, which they
   read from sp_re_sub_matched. They enter the runtime through these: the
   flag is cleared here, after the call's arguments have run, so that an
   argument which is a sub or gsub of its own does not leave its answer in
   it. The plain forms do not come this way. */
static inline const char *sp_str_sub_own(const char *s, const char *pat, const char *rep) { sp_re_sub_matched = 0; return sp_str_sub(s, pat, rep); }
static inline const char *sp_str_gsub_own(const char *s, const char *pat, const char *rep) { sp_re_sub_matched = 0; return sp_str_gsub(s, pat, rep); }
static inline const char *sp_re_sub_own(mrb_regexp_pattern *pat, const char *s, const char *rep) { sp_re_sub_matched = 0; return sp_re_sub(pat, s, rep); }
static inline const char *sp_re_gsub_own(mrb_regexp_pattern *pat, const char *s, const char *rep) { sp_re_sub_matched = 0; return sp_re_gsub(pat, s, rep); }
static inline const char *sp_poly_pat_gsub_own(sp_RbVal pat, const char *s, const char *rep, int once) { sp_re_sub_matched = 0; return sp_poly_pat_gsub(pat, s, rep, once); }
sp_PolyArray *sp_poly_uniq(sp_RbVal v);
void sp_Enumerator_scan(void *p);
/* Blockless Hash#each_value / #each_key: an external Enumerator over the
   hash's values / keys (each pair from the generic walker, second/first
   element taken). */
sp_PolyArray *sp_enum_hash_side(sp_RbVal h, int keyside);
sp_Enumerator *sp_Enumerator_new_gen(void (*gen)(sp_Fiber *), void *cap, sp_RbVal size);
typedef struct { const char *cls; const char *msg; } sp_enum_raise_cap;
void sp_enum_raise_gen(sp_Fiber *f);
sp_Enumerator *sp_enum_raise_lazy(const char *cls, const char *msg);
/* A blockless Integer#upto / #downto whose limit never compares with an
   Integer: the Enumerator raises CRuby's comparison ArgumentError, naming
   the limit, once it is walked */
typedef struct { sp_RbVal lim; } sp_enum_cmp_raise_cap;
void sp_enum_cmp_raise_scan(void *p);
void sp_enum_cmp_raise_gen(sp_Fiber *f);
sp_Enumerator *sp_enum_int_cmp_raise_lazy(sp_RbVal lim);
/* Lazy stepping for a blockless #each over an endless integer range: rather
   than materialize (impossible -- sp_enum_items_from raises RangeError), yield
   first, first+step, ... forever through the fiber-generator path, so #next /
   #peek step one value at a time and #rewind restarts from `first` (#3229). */
typedef struct { sp_int first; sp_int step; } sp_endless_range_cap;
void sp_endless_range_gen(sp_Fiber *f);
/* ...and the walk of a beginless one, which raises as it starts */
void sp_range_nobeg_gen(sp_Fiber *f);
/* ...and a Range too long to list (sp_range_long_enum): from `from` to `to`,
   up or down by one, stopping at `to` without stepping past it */
typedef struct { sp_int from; sp_int to; int down; } sp_long_range_cap;
void sp_long_range_gen(sp_Fiber *f);
/* ...and a Float walk, first + i * step as CRuby's float step computes it, so
   the steps do not accumulate rounding */
typedef struct { sp_float first; sp_float step; } sp_endless_fstep_cap;
void sp_endless_fstep_gen(sp_Fiber *f);
/* Range#step / Range#% without a block on an ENDLESS Range: CRuby answers an
   arithmetic sequence that is walked only as far as it is read, where
   materializing it raised RangeError. An Integer begin and step walk
   Integers (sp_endless_range_gen), a Float on either side walks Floats; its
   size is Infinity, and a step of 0 is ArgumentError, as in CRuby. */
sp_Enumerator *sp_range_endless_step(sp_RbVal first, sp_RbVal step);
sp_RbVal sp_range_endless_step_v(sp_RbVal first, sp_RbVal step);
/* A boxed endless Range with a begin (Integer or Float), which a blockless
   step(n) walks as an Enumerator rather than materializing */
sp_bool sp_poly_range_is_endless(sp_RbVal v);
sp_RbVal sp_poly_range_endless_step(sp_RbVal v, sp_RbVal step);
/* Blockless Kernel#loop: an infinite Enumerator yielding nil forever (#3236).
   Defined out-of-line in sp_cold.c (one linked copy, not per generated TU). */
sp_Enumerator *sp_loop_enum(void);
/* The Enumerators of a String Range without a block (sp_cold.c): an endless
   one streams by succ, a bounded one's step members are materialized. */
sp_Enumerator *sp_srange_endless_enum(sp_RbVal box, sp_int step);
sp_Enumerator *sp_srange_stepped_enum(sp_RbVal src, sp_int n, const char *label, int written);
/* A String (or Symbol) Range walks by succ only for a Fixnum step; CRuby
   adds any other Integer to the begin, which raises */
void sp_srange_step_fixnum_chk(sp_int n, int sym);
const char *sp_srange_step_open(sp_StrRange r, sp_RbVal stride);
const char *sp_srange_step_after(sp_StrRange r, sp_RbVal stride, const char *cur);
/* `v.step` with no argument and no block on a boxed receiver: a step of 1,
   always as an Enumerator. A number or an endless Range walks without end,
   a bounded Integer or Float Range over its members, a String Range by succ;
   anything else raises NoMethodError (sp_poly_cold.c). */
sp_Enumerator *sp_poly_step_noarg(sp_RbVal v);
/* Blockless Dir.foreach, or Dir.each_child when children is set (sp_cold.c). */
sp_Enumerator *sp_dir_foreach_enum(sp_RbVal path, sp_RbVal encoding,
                                  const char *(*get_path)(sp_RbVal), int children);
sp_Enumerator *sp_Enumerator_new_from(sp_RbVal arr);
/* Range#step / Range#% without a block on a String Range (the rows of both
   names; `op` is "step" or "%"): an Enumerator over the stepped members,
   labeled with the call as written. A Float stride is only that label: CRuby
   builds the Enumerator without looking at the stride, and the first member
   its walk reads adds the stride to a String, a TypeError. So a Float stride
   gets a generator that raises it, and a size of nil. `src` is the Range boxed. */
void sp_srange_float_step_gen(sp_Fiber *f);
/* A Range of Symbols adds the stride to a Symbol, which has no + */
void sp_srange_sym_float_step_gen(sp_Fiber *f);
/* An endless Range of Symbols gives its begin before that error: the walk
   of CRuby yields the begin, then adds the stride to it. The capture is
   the begin. */
void sp_srange_sym_begin_step_gen(sp_Fiber *f);
sp_Enumerator *sp_srange_step_enum(sp_RbVal src, sp_RbVal stride, const char *op) SP_UNUSED;
sp_float sp_poly_step_to_f(sp_RbVal v) SP_UNUSED;
void sp_enum_bang_map_put(sp_Enumerator *e, sp_int i, sp_RbVal v) SP_UNUSED;
sp_Enumerator *sp_srange_step_enum(sp_RbVal src, sp_RbVal stride, const char *op);
/* Range#% on a boxed String Range (sp_poly_mod): the Enumerator of the rows */
sp_RbVal sp_poly_srange_pct(sp_RbVal a, sp_RbVal b);
/* The source of `o.lazy...` where o is a boxed value: an Enumerator is
   read as it is (a generator one step at a time), any other collection
   through an Enumerator over it, and a value that is none raises
   NoMethodError naming lazy. */
sp_Enumerator *sp_poly_lazy_src(sp_RbVal v);
/* Stamp the iterated receiver and creating method onto a fresh Enumerator so
   #inspect shows the true origin (`#<Enumerator: "abc":each_char>`), not the
   materialized snapshot. Returns the enumerator for ctor-expression chaining. */
sp_Enumerator *sp_enum_with_src(sp_Enumerator *e, sp_RbVal src, const char *meth);
/* Mark an eagerly-materialized enumerator to #inspect as a Generator wrapper
   (what CRuby shows for chunk_while / slice_when / chunk without a terminal). */
sp_Enumerator *sp_enum_as_gen(sp_Enumerator *e);
/* the call a generator stands for, for its #inspect (sp_Enumerator.insp_meth) */
sp_Enumerator *sp_enum_set_insp(sp_Enumerator *e, sp_RbVal src, const char *meth, sp_int nargs, sp_RbVal arg);
/* Enumerator#with_index block form returns whatever the enumerator's each
   returns with that block: for an `each`/`each_with_index` enumerator that is
   the source receiver itself. A stored collector enumerator (blockless map/
   select/...) would have to rebuild its collected result here -- reject that
   loudly rather than hand back the wrong value. */
sp_RbVal sp_enum_with_index_value(sp_Enumerator *e);
int sp_enum_returns_nil(sp_Enumerator *e);
/* Enumerator#with_index block-form return value, given the block results collected
   as `mapped`: a map/collect enumerator returns the mapped array; each/
   each_with_index returns the source receiver; anything else is unsupported. */
sp_RbVal sp_enum_with_index_result(sp_Enumerator *e, sp_PolyArray *mapped);
/* The same, for an enumerator that keeps or drops elements by the block's
   value: a stored `h.select` / `a.reject` driven by `.with_index { }`
   answers the kept elements -- a Hash of the kept pairs for a Hash, an
   Array for anything else -- as CRuby does. `items` are the elements the
   block was given, in order with `mapped`. */
sp_RbVal sp_enum_with_index_kept(sp_Enumerator *e, sp_PolyArray *items, sp_PolyArray *mapped);
/* How with_index copies each block value it collects for the answer
   (sp_enum_with_index_copy), asked once per call: 1 for a flat_map or
   collect_concat Enumerator, whose answer splices the values after the
   walk (an Array, or a program object's to_ary, as it is when the block
   returns it); 2 for group_by, whose String keys are copied as a Hash
   copies one; 0 otherwise */
int sp_enum_with_index_copies(sp_Enumerator *e);
/* Enumerator#with_index { } over a generator (Enumerator.new { |y| }): its
   elements are pulled one at a time as the block asks for them, not made
   first, and the answer is the generator's value, as CRuby's with_index
   answers what each returns. sp_enum_with_index_streams answers 1 for such
   an Enumerator; sp_enum_with_index_gen_pull advances the walk (`feed` is the
   block's last value, which the generator's `y.yield` answers), answering
   1 with the element in *out, or 0 at the end with the generator's value in
   *ret. */
int sp_enum_with_index_streams(sp_Enumerator *e);
int sp_enum_with_index_gen_pull(sp_Enumerator *run, sp_Fiber **fiber, sp_int *cursor, sp_RbVal feed,
                            sp_RbVal *out, sp_RbVal *ret);
/* with_index over a gsub or gsub! Enumerator: one substitution's walk (sp_poly_cold.c). e is NULL for another
   Enumerator. The with_index loop roots pat, s and out. */
typedef struct {
  sp_Enumerator *e;
  sp_RbVal pat;          /* the Regexp, or the String pattern, read at each search */
  const char *s;         /* a kept copy of the subject: the target of the last match's registers */
  const char *ob;        /* the receiver's payload when the walk started */
  sp_String *out;
  sp_int len, pos, st, en;
  sp_int from;           /* where the search of the last Regexp match started */
  uint64_t hv;           /* a long receiver's write token before the block call: its 0xfd write generation, or a 0xfe header's hash word */
  int re, bang, matched, live, hv_gen;
} sp_GsubWalk;
void sp_enum_gsub_walk_init(sp_GsubWalk *w, sp_Enumerator *e);
int sp_enum_gsub_walk_next(sp_GsubWalk *w, sp_PolyArray *items);
void sp_enum_gsub_walk_put(sp_GsubWalk *w, sp_RbVal v);
sp_RbVal sp_enum_gsub_walk_finish(sp_GsubWalk *w);
/* __enum_named's Enumerator: a copy of the each Enumerator e labeled m, so a
   stored Enumerator a blockless call was made on keeps its own label (its
   each answers itself); a generator's, whose run a copy would share, is
   answered unlabeled */
sp_Enumerator *sp_enum_named(sp_Enumerator *e, const char *m);
sp_RbVal sp_enum_with_index_copy(int mode, sp_RbVal v);
sp_PolyArray *sp_enum_hash_side(sp_RbVal h, int keyside);

/* Like sp_Enumerator_new_from but over a reversed snapshot, for a blockless
   Array#reverse_each. sp_enum_items_from always returns a fresh, owned poly
   array (every arm allocates a new one), so reversing it in place does not
   touch the receiver's backing store. (The reverse_each-doesn't-mutate test
   guards this invariant if sp_enum_items_from is ever changed to share.) */
/* `x.enum_for` (:each) on a boxed value that no user class's generator
   serves: an Enumerator is itself (live, so an endless one is not drained),
   an Array, Hash or Range is enumerated as it is typed, and anything else
   has no each -- CRuby's NoMethodError, raised here rather than at the
   first iteration. */
sp_Enumerator *sp_poly_enum_for_each(sp_RbVal v);
/* A blockless map, select or reject on a boxed value (emit_blockless_enumerator):
   a String, Symbol, number, nil or boolean has none of them, CRuby's
   NoMethodError naming the method as written; an object is enumerated as
   sp_Enumerator_new_from enumerates it. */
sp_Enumerator *sp_enum_pairs_new(sp_RbVal arr);
sp_Enumerator *sp_poly_blockless_enum(sp_RbVal v, const char *m, sp_bool hash_filter);
/* Integer#times / #upto / #downto without a block: an Enumerator over the
   Integers the counted Range `rng` walks, labeled as CRuby labels it, with
   the receiver as its source and the call as its method:
   #<Enumerator: 7:times>, #<Enumerator: 7:downto(1)>. `op` is "upto" or
   "downto" with `lim` the limit as written, or NULL for times. */
/* A long or endless count is walked as far as it is read, as CRuby walks
   it, rather than laid out: `1.upto(Float::INFINITY)` and `(10**12).times`
   (`left` < 0 is endless). A Bignum `lim` the walk heads toward ends it
   instead of a count. A walk past the Integer word steps as Integer#+ does
   in the build's overflow mode, so promote mode goes on into Bignums as
   CRuby does, and a step is taken only when another member is read. */
typedef struct { sp_int first; sp_int step; sp_int left; sp_int recv; sp_RbVal lim; const sp_PolyModeOps *ops; } sp_int_step_cap;
void sp_int_step_cap_scan(void *p);
#define SP_INT_STEP_ENUM_LAYOUT_MAX 65536
/* A boxed limit of #upto (`up`) or #downto as the bound its walk stops at:
   a Float floors or ceils; a Bignum is past every Integer the walk can
   reach, ahead of it (the word's end) or behind it (the word's other end,
   which leaves the walk empty unless it starts there: the Enumerator walk,
   sp_int_step_enum, reads the Bignum itself) */
sp_int sp_int_step_lim(sp_RbVal v, int up);
/* The Range a blockless #upto (`up`) or #downto from `recv` with a boxed
   limit stands for where its chain keeps it: a Bignum away from the walk
   leaves it empty, and one toward it would walk past the Integer word, which
   a Range of words cannot hold, so that is refused here rather than cut
   short */
sp_Range sp_int_step_range(sp_int recv, sp_RbVal lim, int up);
sp_Enumerator *sp_int_step_enum_m(sp_Range rng, sp_int recv, const char *op, sp_RbVal lim, const sp_PolyModeOps *ops);
static inline sp_Enumerator *sp_int_step_enum(sp_Range rng, sp_int recv, const char *op, sp_RbVal lim) { return sp_int_step_enum_m(rng, recv, op, lim, sp_poly_mode_ops()); }
/* A blockless #upto / #downto (`op`) over members laid out ahead (a String's
   or a Bignum's), labeled as CRuby labels it: the receiver as its source and
   the call with its arguments (`n` of `lims`): #<Enumerator: "a":upto("c")>,
   #<Enumerator: "a":upto("c", true)> */
sp_Enumerator *sp_enum_step_labeled(sp_Enumerator *e, sp_RbVal src, const char *op, const sp_RbVal *lims, int n);
sp_Enumerator *sp_trange_step_enum(sp_TimeRange *r, sp_RbVal step);   /* a blockless Range#step over Times */
sp_RbVal sp_trange_step_send(sp_TimeRange *r, sp_RbVal step);
/* A blockless Integer#upto / #downto (a Bignum's too) or String#upto on a
   boxed receiver, where a program class's own method of the name took the
   dispatch: the Enumerator the no-user-class path makes (#<Enumerator:
   7:upto(9)>), and NoMethodError for any other value. */
/* A Bignum's upto / downto walked as far as it is read: a limit far off, or
   an infinite Float, would lay out without end */
typedef struct { sp_RbVal recv; sp_RbVal lim; sp_int step; const sp_PolyModeOps *ops; } sp_big_step_cap;
void sp_big_step_cap_scan(void *p);
sp_RbVal sp_poly_upto_enum_m(sp_RbVal r, sp_RbVal lim, int up, const sp_PolyModeOps *ops);
static inline sp_RbVal sp_poly_upto_enum(sp_RbVal r, sp_RbVal lim, int up) { return sp_poly_upto_enum_m(r, lim, up, sp_poly_mode_ops()); }
sp_Enumerator *sp_Enumerator_new_from_rev(sp_RbVal arr);
/* A blockless each or reverse_each (rev): over an Array, an Enumerator that
   reads the Array as it is walked (sp_enum_ary_new); any other receiver's
   laid out now (sp_Enumerator_new_from, _rev) */
sp_Enumerator *sp_enum_ary_each(sp_RbVal arr, sp_bool rev);
/* Wrap an already-built poly array as an Enumerator, taking ownership of it
   (no re-snapshot). Lets callers that already hold a fresh array skip the
   sp_enum_items_from copy in sp_Enumerator_new_from. */
sp_Enumerator *sp_Enumerator_new_from_items(sp_PolyArray *items);
sp_Enumerator *sp_enum_of_one(sp_RbVal v, const char *meth);
/* Enumerable#chain(*others) / Enumerator#+ : the sources are materialized and
   concatenated by the caller (the desugar builds `recv.to_a + other.to_a ...`),
   so the chain is a snapshot enumerator that reports as Enumerator::Chain. */
/* #class of an enumerator carried boxed: a chain and a product report their
   own class, as the typed #class does */
const char *sp_enum_class_name(void *p);
sp_Enumerator *sp_enum_chain_new(sp_RbVal arr);
/* Enumerator::Chain.new(*sources): `sources` is the boxed Array of the
   sources in order; the chain holds every source's items, each read as
   #to_a reads it, and reports as Enumerator::Chain. */
sp_Enumerator *sp_enum_chain_of(sp_RbVal sources);
/* What a block of map and its kin binds from one step of an Enumerator,
   given as the item its materialized form holds: `pair` is the Enumerator's
   yields_pair, which says which items pack the values of a step that
   yielded several. A lone `|x|` takes the first of them, a lone `|*r|` all
   of them. */
static SP_O0_INLINE sp_bool sp_yielded_packed(int pair, sp_RbVal v) SP_UNUSED;
static SP_O0_INLINE sp_bool sp_yielded_packed(int pair, sp_RbVal v) { v = sp_arr_res(v);
  if (pair == SP_PAIR_PACKED) return sp_poly_is_pack(v) || sp_poly_is_empty_step(v);
  return pair && v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id);
}
SP_COLD SP_NOINLINE sp_RbVal sp_yielded_first_packed(int pair, sp_RbVal v);
/* Called once per element of a boxed each loop, where the receiver is almost
   always no pair source at all: that case answers inline, and the packed
   test stays out of the loop's code. */
static inline sp_RbVal sp_yielded_first(int pair, sp_RbVal v) SP_UNUSED;
static inline sp_RbVal sp_yielded_first(int pair, sp_RbVal v) {
  if (SP_EXPECT(!pair, 1)) return v;
  return sp_yielded_first_packed(pair, v);
}
sp_PolyArray *sp_yielded_args(int pair, sp_RbVal v);
static int sp_poly_yields_pair(sp_RbVal v) SP_UNUSED;
static SP_O0_INLINE int sp_poly_yields_pair(sp_RbVal v) {
  /* a program Enumerable whose each yields several values a step: its walk
     (sp_obj_each_a) packs them, as an Enumerator's does */
  if (sp_poly_is_user_obj(v) && v.v.p && sp_obj_yields_pair_fn) return sp_obj_yields_pair_fn(v);
  return (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)
         ? ((sp_Enumerator *)v.v.p)->yields_pair : 0;
}
/* sp_Enumerator_to_a with each item as such a block binds it: `as_args`
   for a lone `|*r|`, else a lone `|x|`. */
sp_PolyArray *sp_enum_to_a(sp_Enumerator *e, sp_bool steps);
sp_PolyArray *sp_Enumerator_to_a(sp_Enumerator *e);
sp_PolyArray *sp_Enumerator_to_a_yielded(sp_Enumerator *e, sp_bool as_args);
/* __enum_pairs(arr): an Enumerator over [element, memo] pairs, each step
   yielding the two values (a blockless each_with_object, builtins/). */
sp_Enumerator *sp_enum_pairs_new(sp_RbVal arr);
/* __enum_pairs(arr, src, memo): the same, labeled with the receiver and
   each_with_object, and holding the memo as the value its each returns
   (gen_result), which with_index answers and #inspect prints as
   `each_with_object(memo)`, as CRuby's does at the time it is asked */
sp_Enumerator *sp_enum_pairs_ewo(sp_RbVal arr, sp_RbVal src, sp_RbVal memo);
/* (an Array receiver's is walked live: sp_enum_ewo_live) */
sp_Enumerator *sp_enum_ewo_live(sp_RbVal src, sp_RbVal memo);
sp_Enumerator *sp_enum_pairs_ewo(sp_RbVal arr, sp_RbVal src, sp_RbVal memo);
/* A blockless each_with_object(memo) on an Enumerator (__enum_pairs over
   it): a generator or an endless one pairs its items with memo as they are
   pulled, so e.each_with_object(m).first runs it only to its first yield;
   any other pairs its items, each step's values packed into one Array. */
sp_Enumerator *sp_Enumerator_with_object_gen(sp_Enumerator *e, sp_RbVal memo);
sp_Enumerator *sp_Enumerator_with_object_enum(sp_Enumerator *e, sp_RbVal memo);
/* An owned pack built by the generator. Preserve the step's arity
   without copying it into another Array after splat expansion. */
static inline sp_RbVal sp_yield_packed_step(sp_PolyArray *step) {
  if (!step->len) return sp_box_empty_step();
  if (step->len == 1) return sp_yield_one(step->data[0]);
  return sp_box_poly_array(step);
}
/* What `e.each { }` answers once a walk of a materialized Enumerator ends:
   the collection it was made from, else its items. A generator answers its
   body's value, which the walk reads off the fiber's last resume. */
sp_RbVal sp_enum_walk_result(sp_Enumerator *e);
sp_RbVal sp_enum_walk_result(sp_Enumerator *e);
/* What a boxed receiver's `each { }` answers: an Enumerator answers its walk's
   result (the collection an `each` Enumerator was made from), anything else
   itself */
sp_RbVal sp_poly_each_answer(sp_RbVal v);
/* The same after `walk` (sp_poly_iter_walk of v) ran: a generator's walk
   that reached its end answers what the body answered, which the walker
   kept; reading it through the Enumerator (its to_a) ran the body again
   and answered the items. */
sp_RbVal sp_poly_each_walk_answer(sp_RbVal v, sp_RbVal walk);
/* The answer of an each block over walk `w` (sp_poly_iter_walk): a
   generator's `y.yield` returns it when the walk resumes (#feed's slot). */
static void sp_poly_walk_feed(sp_RbVal w, sp_RbVal v) SP_UNUSED;
static SP_O0_INLINE void sp_poly_walk_feed(sp_RbVal w, sp_RbVal v) {
  if (!sp_enum_is_walker(w)) return;
  sp_Enumerator *e = (sp_Enumerator *)w.v.p;
  if (!e->gen) return;
  e->feed = v; e->has_feed = TRUE;
  sp_gc_wb((void *)e);
}
/* A Ruby Yielder packs multi-argument steps, including through its Proc. */
sp_Enumerator *sp_enum_mark_pair(sp_Enumerator *e);
/* A blockless Array#each_with_index enumerator: an [element, index] pair for
   each element (index offset by `off`, as Enumerator#with_index(off) allows). */
sp_Enumerator *sp_Enumerator_with_index(sp_Enumerator *e, sp_int off);
sp_Enumerator *sp_Enumerator_new_ewi(sp_RbVal arr, sp_int off);
/* A blockless Array#each_index enumerator: the indices 0..len-1. */
sp_Enumerator *sp_Enumerator_new_indices(sp_RbVal arr);
/* Time#to_a on a boxed receiver: [sec, min, hour, mday, mon, year, wday,
   yday, isdst, zone], as the typed Time#to_a answers; any other value's to_a
   is sp_poly_to_a_arr's. Only the `to_a` call itself answers through here --
   the other callers of sp_poly_to_a_arr (a `for` loop, `deconstruct`, the
   Enumerable names) keep a Time's NoMethodError, as CRuby raises. */
sp_PolyArray *sp_poly_to_a_call(sp_RbVal v);
/* The to_a the compiler routes an Enumerable call through (made_to_a,
   `v.count` over a slot that may hold an Enumerator): a value that is no
   object (nil, a number, true, false, a Symbol) has no such method, and
   CRuby's NoMethodError names the call itself (m), where its to_a answered
   [] for nil. */
sp_RbVal sp_poly_hop_recv(sp_RbVal v, const char *m);
/* to_a of a boxed value as the hop a block of map and its kin reads
   (enum_yield_view): an Enumerator's items as the block binds them
   (sp_Enumerator_to_a_yielded), and any other value's elements each as one
   value, packed for a lone `|*r|` in a new Array (#9271). */
sp_PolyArray *sp_poly_to_a_yielded(sp_RbVal v, sp_bool as_args);
/* to_a / to_ary on a boxed value, answered boxed: an Array of any
   representation is itself, as CRuby's Array#to_a is; to_a on anything
   else materializes as sp_poly_to_a_call does, and to_ary is Array's alone. */
/* The key and value of a to_h block's answer, which must be a pair */
void sp_to_h_pair(sp_RbVal p, sp_RbVal *k, sp_RbVal *v);
/* The Array an array pattern matches, out of a #deconstruct answer that may
   be none: CRuby's TypeError for anything but an Array */
sp_RbVal sp_pm_check_deconstruct_keys(sp_RbVal v);
sp_PolyArray *sp_pm_deconstruct_arr(sp_RbVal v);
/* ...and a #deconstruct answer itself, kept as it is where it is an Array */
sp_RbVal sp_pm_deconstructed_chk(sp_RbVal v);
sp_RbVal sp_poly_to_a_self(const char *m, sp_RbVal v);
/* Array#each_slice(n) with no block: a materialized Enumerator whose items are
   the consecutive non-overlapping slices of length n (the last may be short).
   `slice` is block-scoped, so its GC root pops each iteration; `out` keeps the
   pushed slices alive. */
/* arr.cycle with no block and no count: one round of the elements, which
   #next and #peek start over at their end (the endless flag). Materializing
   one round and stopping there answered StopIteration on the third #next of
   [1, 2].cycle. */
sp_Enumerator *sp_Enumerator_new_cycle_endless(sp_RbVal arr);
/* arr.cycle(n) with no block: the elements repeated n whole times. */
sp_Enumerator *sp_Enumerator_new_cycle(sp_RbVal arr, sp_int n);
/* blockless cycle(n) on a boxed receiver: an Array's, a Hash's, an Integer
   or String Range's or an Enumerator's items repeated n times, the
   Enumerator the typed arms build; anything else raises NoMethodError
   naming cycle. */
void sp_poly_cycle_recv_chk(sp_RbVal v);
/* cycle(n)'s count where the compiler types it anything but Integer: the
   conversion of an Integer argument (sp_poly_arg_int_chk), and the
   RangeError CRuby raises for a Bignum, which no count can be. The receiver
   is checked first: a receiver without cycle raises NoMethodError before
   its argument is converted, as in CRuby. */
sp_int sp_poly_cycle_count(sp_RbVal v, sp_RbVal n);
sp_Enumerator *sp_poly_cycle_n(sp_RbVal v, sp_int n);
/* blockless cycle with no count on a boxed receiver: the endless
   Enumerator over the same items. */
sp_Enumerator *sp_poly_cycle(sp_RbVal v);
sp_Enumerator *sp_Enumerator_cycle_gen(sp_Enumerator *e);
sp_Enumerator *sp_poly_cycle(sp_RbVal v);
/* A boxed value against an Integer range: a Float compares as a Float, a
   Bignum lies past every finite bound, so only an open end can hold it, a
   Rational compares exactly against each bound, and a non-numeric value is
   never covered. */
sp_bool sp_range_cover_poly(sp_Range *r, sp_RbVal x);
/* Range#include? / #member? of an Integer Range given a boxed value: as
   cover?, except that (nil..nil) has no ends to compare a value that is
   not linear (a Numeric or a Time) with, CRuby's TypeError. */
sp_bool sp_range_include_poly(sp_Range *r, sp_RbVal x);
/* Range#cover? of an Integer Range: a boxed Range argument is covered by its
   ends (r_cover_range_p), an Integer, a Float or a String Range alike; any other value
   as sp_range_cover_poly says. */
sp_bool sp_range_cover_val(sp_Range *r, sp_RbVal x);
/* slice_before/slice_after with a pattern VALUE: start a new group before
   (after) each element == pattern. Groups are poly arrays. */
/* Generic `pattern === element` on boxed values (#2847): a Class pattern
   dispatches through the generated class machinery (installed as a hook by
   sp_tu_init when the program carries it); Regexp matches a String; a Range
   covers numerics; everything else is value equality. */
static sp_RbVal sp_poly_case_eq_callable(sp_RbVal pat, sp_RbVal e);   /* defined below */
static SP_O0_INLINE sp_bool sp_poly_case_eq(sp_RbVal pat, sp_RbVal e) {
  /* a Proc, a Method or a curried Proc is called with the value */
  if (pat.tag == SP_TAG_OBJ && pat.v.p &&
      (pat.cls_id == SP_BUILTIN_PROC || pat.cls_id == SP_BUILTIN_METHOD || pat.cls_id == SP_BUILTIN_CURRY))
    return sp_poly_truthy(sp_poly_case_eq_callable(pat, e));
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_TIME_RANGE && pat.v.p) return sp_trange_cover_poly((sp_TimeRange *)pat.v.p, e);
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_OBJ_RANGE && pat.v.p) return !(e.tag == SP_TAG_OBJ && e.cls_id == SP_BUILTIN_OBJ_RANGE) && sp_orange_cover((sp_ObjRange *)pat.v.p, e);
  if (pat.tag == SP_TAG_CLASS) {
    sp_RbVal r;
    if (sp_cmeth_eqq_hook && sp_cmeth_eqq_hook(e, sp_unbox_class(pat), &r)) return sp_poly_truthy(r);
    return sp_poly_is_a_hook ? (sp_bool)(sp_poly_is_a_hook(e, sp_unbox_class(pat)) != 0) : 0;
  }
  /* a String, a shared String, a Symbol or an object's #to_str; $~ is left
     alone, as grep's is */
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX) {
    const char *s = sp_re_operand(e, 0);
    return s && sp_re_match_p(pat.v.p, s);
  }
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_RANGE) {
    /* a Rational or a Bignum compares against the bounds too (it answered
       false), through the same reader as cover? */
    return sp_range_cover_poly((sp_Range *)pat.v.p, e);
  }
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_FLOAT_RANGE) {
    /* a Rational, a Bignum or a real Complex compares too (it answered false) */
    return sp_frange_cover_poly(*(sp_FloatRange *)pat.v.p, e);
  }
  /* ("a".."e") === "c": a string range covers by string comparison (#3963) */
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_STR_RANGE) {
    sp_StrRange r = sp_srange_value(pat.v.p);
    sp_RbVal ed = e;
    /* a Range of Symbols covers Symbols, by their names */
    if (r.sym) return ed.tag == SP_TAG_SYM && sp_srange_cover(r, sp_sym_to_s((sp_sym)ed.v.i));
    if (!sp_rbval_is_string(ed)) return 0;
    return sp_srange_cover(r, sp_rbval_string_bytes(ed) ? sp_rbval_string_bytes(ed) : sp_str_empty);
  }
  /* a program object's own === answers (a `def ===(x)`), past which Object#=== calls == */
  /* (an Array or Time subclass's object asks its class: sp_poly_bsub_obj) */
  sp_RbVal upat = pat.tag == SP_TAG_OBJ && pat.cls_id < 0 ? sp_poly_bsub_obj(pat) : pat;
  if (upat.tag == SP_TAG_OBJ && (upat.cls_id >= 0 || upat.cls_id == SP_BUILTIN_MATCHDATA) && sp_user_binop_hook) {
    sp_bool h = FALSE;
    sp_RbVal r = sp_user_binop_hook("===", upat, e, &h);
    if (h) return sp_poly_truthy(r);
  }
  /* Equality reads String handles directly; a program's == keeps its
     original argument when Object#=== calls it. */
  return sp_poly_rb_equal_nan_apart(pat, e);
}
/* `pattern === element` as a value: a class method `===` of the program's
   own answers what it answers (nil, a match index); the rest answer true or
   false. */
static SP_O0_INLINE sp_RbVal sp_poly_case_eq_val(sp_RbVal pat, sp_RbVal e) {
  sp_RbVal r;
  if (pat.tag == SP_TAG_CLASS && sp_cmeth_eqq_hook && sp_cmeth_eqq_hook(e, sp_unbox_class(pat), &r)) return r;
  /* (and a Proc's or a Method's what the call answers) */
  if (pat.tag == SP_TAG_OBJ && pat.v.p &&
      (pat.cls_id == SP_BUILTIN_PROC || pat.cls_id == SP_BUILTIN_METHOD || pat.cls_id == SP_BUILTIN_CURRY))
    return sp_poly_case_eq_callable(pat, e);
  return sp_box_bool(sp_poly_case_eq(pat, e));
}
/* sp_poly_case_eq_val for an explicit `pat === e` the program wrote: a
   Regexp's sets $~, as CRuby's Regexp#=== does (the builtins' own, grep's,
   leave it alone) */
static sp_bool sp_poly_case_eq_match(sp_RbVal pat, sp_RbVal e);
static sp_RbVal sp_poly_case_eq_val_match(sp_RbVal pat, sp_RbVal e) {
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX) return sp_box_bool(sp_poly_case_eq_match(pat, e));
  return sp_poly_case_eq_val(pat, e);
}
/* `pat === e` where CRuby's Regexp#=== sets $~: a `when` arm, an explicit
   ===. Every other pattern answers as sp_poly_case_eq. */
static SP_O0_INLINE sp_bool sp_poly_case_eq_match(sp_RbVal pat, sp_RbVal e) {
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_TIME_RANGE && pat.v.p) return sp_trange_cover_poly((sp_TimeRange *)pat.v.p, e);
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_OBJ_RANGE && pat.v.p) return !(e.tag == SP_TAG_OBJ && e.cls_id == SP_BUILTIN_OBJ_RANGE) && sp_orange_cover((sp_ObjRange *)pat.v.p, e);
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX)
    return sp_re_case_eq((mrb_regexp_pattern *)pat.v.p, e);
  return sp_poly_case_eq(pat, e);
}
static SP_O0_INLINE sp_PolyArray *sp_poly_slice_groups(sp_RbVal arr, sp_RbVal pat, int after) {
  /* The pattern is read on every element while the loop below allocates a
     group per boundary, and it is a temporary at the call site
     (`slice_after(2..3)` boxes a fresh Range). Unrooted, a collection inside
     the loop took it and every later test answered false, so the whole array
     came back as one group. `arr` is rooted for the same reason
     sp_Enumerator_new_slices roots it: sp_enum_items_from allocates. */
  SP_GC_ROOT_RBVAL(arr); SP_GC_ROOT_RBVAL(pat);
  sp_PolyArray *items = sp_enum_items_from(arr); SP_GC_ROOT(items);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  sp_PolyArray *cur = sp_PolyArray_new(); SP_GC_ROOT(cur);
  sp_int len = items ? items->len : 0;
  for (sp_int i = 0; i < len; i++) {
    sp_RbVal e = items->data[i];
    if (!after && cur->len > 0 && sp_poly_case_eq(pat, e)) {
      sp_PolyArray_push(out, sp_box_poly_array(cur));
      cur = sp_PolyArray_new();
    }
    sp_PolyArray_push(cur, e);
    if (after && sp_poly_case_eq(pat, e)) {
      sp_PolyArray_push(out, sp_box_poly_array(cur));
      cur = sp_PolyArray_new();
    }
  }
  if (cur->len > 0) sp_PolyArray_push(out, sp_box_poly_array(cur));
  return out;
}
sp_Enumerator *sp_Enumerator_new_slices(sp_RbVal arr, sp_int n);
/* Array#each_cons(n) with no block: a materialized Enumerator whose items are
   the sliding windows of length n (none when len < n). */
sp_Enumerator *sp_Enumerator_new_cons(sp_RbVal arr, sp_int n);
/* Blockless <enum>.with_index(off): a materialized Enumerator whose items are
   the [element, off + i] pairs of the source enumerator's items. The source is
   always a materialized enumerator here (each / each_char / each_slice / ...);
   a generator enumerator never reaches this path. */
sp_Enumerator *sp_Enumerator_with_index(sp_Enumerator *e, sp_int off);
sp_Enumerator *sp_Enumerator_regroup_gen(sp_Enumerator *e, sp_int n, sp_bool cons);
sp_Enumerator *sp_Enumerator_regroup_over(sp_Enumerator *src, sp_int n, sp_bool cons, sp_RbVal recv);
sp_Enumerator *sp_Enumerator_regroup_enum(sp_Enumerator *e, sp_int n, sp_bool cons);
sp_Enumerator *sp_Enumerator_entries_gen(sp_Enumerator *e);
sp_Enumerator *sp_Enumerator_with_object_gen(sp_Enumerator *e, sp_RbVal memo);
/* Blockless each_entry on an Enumerator: a generator or an endless one is
   read as it is pulled, any other through its items, as before. */
sp_Enumerator *sp_Enumerator_entries_enum(sp_Enumerator *e);
/* Blockless each_slice(n) / each_cons(n) / each_with_index on an
   Enumerator: a generator or an endless one is regrouped as it is pulled,
   any other through its items, as before. */
sp_Enumerator *sp_Enumerator_regroup(sp_Enumerator *e, sp_int n, sp_bool cons);
/* The same on a boxed receiver: a boxed generator or endless Enumerator
   regroups as it is pulled, anything else through its elements. */
sp_Enumerator *sp_poly_regroup(sp_RbVal v, sp_int n, sp_bool cons);
sp_Enumerator *sp_poly_window_enum(sp_RbVal v, sp_int n, sp_bool cons);
sp_Enumerator *sp_Enumerator_ewi(sp_Enumerator *e);
/* The blockless walks of a String Range (the rows of builtin_ops.c). The Range
   arrives boxed and held, its operands already evaluated. A bounded range's
   members are materialized as ever; an endless one's (last NULL) stream by
   succ, as sp_Enumerator_new_from builds them. */
sp_Enumerator *sp_srange_each(sp_RbVal box);
sp_Enumerator *sp_srange_enum_named(sp_RbVal box, const char *meth);
sp_Enumerator *sp_frange_enum_named(sp_RbVal box, const char *meth);
sp_Enumerator *sp_srange_ewi(sp_RbVal box);
sp_Enumerator *sp_srange_regroup(sp_RbVal box, sp_int n, sp_bool cons);
/* A string's characters as a fresh poly array of one-char Strings, built
   directly. Used by a blockless String#each_char enumerator, avoiding the
   intermediate sp_StrArray that sp_str_chars + sp_enum_items_from would
   allocate and then copy. */
/* sp_str_chars_poly: moved to lib/sp_cold.c */
sp_PolyArray *sp_str_chars_poly(const char *s);
sp_PolyArray *sp_str_gclusters_poly(const char *s);
sp_Enumerator *sp_Enumerator_new_gen(void (*gen)(sp_Fiber *), void *cap, sp_RbVal size);
/* A blockless String iterator reads the handle as it walks. */
sp_Enumerator *sp_enum_str_each_h(sp_String *h, const char *meth);
sp_Enumerator *sp_enum_str_codepoints(const char *s, sp_RbVal src, const char *meth);
sp_Enumerator *sp_poly_string_line_enum(sp_RbVal receiver, sp_RbVal separator,
                                      sp_RbVal keywords, sp_int argc, sp_bool chomp_given);
sp_StrArray *sp_poly_string_lines(sp_RbVal receiver, sp_RbVal separator,
                                sp_RbVal keywords, sp_int argc, const char *method);
/* A walk across Ruby block calls. The caller roots text, separator and whole
   before beginning the walk, and roots the current line around each yield. */
typedef struct {
  const char *text;
  const char *separator;
  sp_String *whole;
  size_t offset;
  sp_bool chomp;
  sp_File *io;   /* a boxed IO's lines, read per step; the receiver roots it */
} sp_StringLineWalk;
void sp_string_line_begin(sp_StringLineWalk *walk, sp_RbVal receiver, sp_RbVal separator,
                          sp_RbVal keywords, sp_int argc, const char *method);
sp_String *sp_string_line_step(sp_StringLineWalk *walk);
sp_Enumerator *sp_io_each_enumerator(sp_File *io, const char *meth);
sp_Enumerator *sp_io_line_enumerator(sp_File *io, const char *sep, sp_bool chomp);
/* A boxed IO for the each_byte / each_char block walks, or NULL for
   another receiver; a stat rides in the same boxed handle and raises
   NoMethodError. */
sp_File *sp_poly_each_io(sp_RbVal v, const char *meth);
/* A boxed String supplies the same live handle to its Enumerator. */
sp_Enumerator *sp_poly_str_each_enum(sp_RbVal v, const char *meth);

sp_Enumerator *sp_io_codepoint_enumerator(sp_File *io);
/* IO uses a streaming Enumerator; String keeps its existing selected form. */
sp_RbVal sp_poly_io_codepoint_enum(sp_RbVal v, sp_bool str_enum);

/* Enumerator#inspect: the CRuby "#<Enumerator: <source>:<method>>" for a
   materialized enumerator with a known source; a generator has no printable
   receiver and renders a Generator placeholder (CRuby shows its address). */
const char *sp_enum_inspect(sp_Enumerator *e);
/* An Enumerator carried in a poly slot inspects as a typed one does */
static SP_O0_INLINE const char *sp_enum_inspect_boxed(sp_RbVal v) { return sp_enum_inspect((sp_Enumerator *)v.v.p); }
/* Pull the next value from the generator fiber, or raise StopIteration when it
   has run to completion. A resume that ends the body terminates the fiber and
   returns the body value, which is discarded in favor of StopIteration. */
sp_RbVal sp_enum_gen_pull(sp_Enumerator *e);
/* Enumerator.product(*enums) / Enumerator::Product.new(*enums): an
   Enumerator over the cartesian product, materialized as poly-array tuples in
   row-major order (#2484), as Enumerable#chain is (sp_enum_chain_new). CRuby
   walks each factor with each_entry, the later ones again for every prefix of
   the earlier ones; so does this, through sp_enum_items_from, which re-runs
   an Enumerator's generator each time: a factor that yields once (it keeps
   its own state) gives its items under the first prefix only, as in CRuby.
   No factors is the one empty tuple. An endless Range cannot be laid out,
   and raises as its to_a does. */
void sp_enum_product_rec(sp_PolyArray *out, const sp_RbVal *fs, sp_int n,
                                sp_int k, sp_PolyArray *prefix);
/* `factors` is the caller's fresh array of the boxed factors, in order */
sp_Enumerator *sp_enum_product_new(sp_PolyArray *factors);
/* Enumerator.product takes no keywords: the keyword hash a call passes
   (boxed, any hash kind) raises CRuby's `unknown keyword: :k` /
   `unknown keywords: :k, "s"`, each key inspected, once the arguments are
   evaluated. An empty `**{}` passes nothing. */
void sp_enum_product_kw_check(sp_RbVal kw);
sp_RbVal sp_enum_next_item(sp_Enumerator *e);
sp_RbVal sp_enum_peek_item(sp_Enumerator *e);
sp_RbVal sp_enum_feed_value(sp_Enumerator *e, sp_RbVal v);

/* Check method availability before a Ruby call enters the external cursor.
   Internal walks can use the same items on Chain and Product. */
static inline sp_Enumerator *sp_enum_cursor_receiver(sp_Enumerator *e, const char *method,
                                                    sp_int argc, sp_RbVal *argv) {
  if (SP_UNLIKELY(!sp_enum_has_external_cursor(e))) {
    sp_RbVal recv = sp_box_nullable_obj(e, SP_BUILTIN_ENUMERATOR);
    SP_GC_ROOT_RBVAL(recv);
    sp_raise_nomethod(sp_nomethod_msg_args(method, recv, argc, argv));
  }
  return e;
}
sp_RbVal sp_Enumerator_next(sp_Enumerator *e);
sp_RbVal sp_Enumerator_peek(sp_Enumerator *e);
/* Values readers use the same yield arity as a splat block. The returned
   argument Array belongs to the reader, including for a cached peek. */
sp_PolyArray *sp_Enumerator_next_values(sp_Enumerator *e);
sp_PolyArray *sp_Enumerator_peek_values(sp_Enumerator *e);
sp_RbVal sp_Enumerator_feed(sp_Enumerator *e, sp_RbVal v);

sp_Enumerator *sp_Enumerator_rewind(sp_Enumerator *e);
sp_Enumerator *sp_enum_bsearch_walk(sp_Enumerator *e);   /* sp_cold.c: the walk a boxed each runs of a blockless bsearch */
/* Enumerator#size, defined after sp_proc_call so a callable size can be driven
   through the boxed-return channel. */
sp_RbVal sp_Enumerator_size(sp_Enumerator *e);
/* Enumerator#feed(v): sets the value the generator's next Fiber.yield returns
   (inside `y.yield`). Raises TypeError if a feed value is already pending, per
   CRuby; consumed by the next #next. Returns nil. */
/* Enumerator#take(n) / #first(n): collect up to n values from a fresh run of the
   source (independent of the #next cursor), matching CRuby. */
sp_PolyArray *sp_Enumerator_take(sp_Enumerator *e, sp_int n);
/* Enumerator#to_a / #entries: drain the whole source into an array (a fresh run
   of the generator, independent of the #next cursor), matching CRuby. */
sp_PolyArray *sp_Enumerator_to_a(sp_Enumerator *e);
sp_PolyArray *sp_zip_arg(sp_RbVal v);
/* Block zip snapshots Array operands and bounds Enumerator preparation by
   the initial receiver length. A Range is read one element at a time. */
sp_RbVal sp_zip_block_arg(sp_RbVal v, sp_int n);
sp_RbVal sp_zip_block_row(sp_RbVal recv, sp_PolyArray *ops, sp_int i, sp_int n);
/* The boxed-receiver entry points the poly surface above forwards to: an
   Enumerator read out of a container answers #to_a / #next like the typed
   receiver does. Separate thunks because sp_Enumerator is only a type from
   here down (#3843). */
sp_PolyArray *sp_enum_to_a_boxed(sp_RbVal v);
sp_PolyArray *sp_yielded_item_args(int pair, sp_RbVal step, sp_RbVal item);
/* A fresh run of `e`: the same source with a fiber and cursor of its own,
   so a method that walks it one item at a time leaves e's #next position
   where it was, as CRuby's internal iteration does. */
sp_Enumerator *sp_enum_fresh_run(sp_Enumerator *e);
sp_Enumerator *sp_enum_reenum(sp_Enumerator *e);   /* Enumerator#to_enum with no arguments */
/* a blockless Enumerable call on an Enumerator (`e.select`): a new Enumerator over e's each, as long as e, named meth */
sp_Enumerator *sp_enum_reenum_named(sp_Enumerator *e, const char *meth);
/* A walker over a generator or endless Enumerator: a fresh enumerator on
   the same source with a fiber and cursor of its own (the source's #next
   position is neither read nor moved), which pulls an item only when the
   walk asks whether there is one more. Nil for a finite materialized
   source, which is walked as its items. */
SP_COLD sp_RbVal sp_enum_walker_boxed(sp_RbVal v);
static SP_O0_INLINE sp_bool sp_enum_is_walker(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p &&
         ((sp_Enumerator *)v.v.p)->walk_buf != NULL;
}
/* The items of a finite materialized Enumerator (not a generator, not
   endless, not a walker), which an index walk reads in place; NULL for any
   other value. */
static SP_O0_INLINE sp_PolyArray *sp_enum_finite_items(sp_RbVal v) {
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)) return NULL;
  sp_Enumerator *e = (sp_Enumerator *)v.v.p;
  return (e->items && !e->gen && !e->endless && !e->walk_buf) ? e->items : NULL;
}
/* The walk's length so far: one past the index it reads next while the
   source still has that item, pulling it now if it has not been. */
SP_COLD sp_int sp_enum_walk_len(sp_RbVal v);
static SP_O0_INLINE sp_RbVal sp_enum_walk_step(sp_RbVal v, sp_int i) {
  sp_Enumerator *w = (sp_Enumerator *)v.v.p;
  if (i >= w->walk_next) w->walk_next = i + 1;
  sp_int j = i - w->walk_base;
  return (j >= 0 && j < w->walk_buf->len) ? w->walk_buf->data[j] : sp_box_nil();
}
/* A walk that returns before its generator's end: the generator's fiber is
   killed, so its ensure blocks run before the call returns. */
void sp_enum_walk_close(sp_RbVal v);
sp_RbVal sp_enum_walk_at(sp_RbVal v, sp_int i);
/* A block that binds yield arity reads the encoded Enumerator step.
   Ordinary receivers keep the item accessor chosen by the caller. */
static inline sp_RbVal sp_poly_yield_step(sp_RbVal a, sp_int i, int pair,
                                         sp_RbVal (*item_at)(sp_RbVal, sp_int)) {
  if (pair) {
    if (sp_enum_is_walker(a)) return sp_enum_walk_step(a, i);
    sp_PolyArray *items = sp_enum_finite_items(a);
    if (items && i >= 0 && i < items->len) return items->data[i];
  }
  return item_at(a, i);
}
/* Enumerator#find_index(v), and include? by way of it: a run of its own
   pulls one item at a time and keeps none it has passed, so an endless one
   answers at the hit without holding the prefix. nil for no hit; an
   argless cycle is searched over one round. */
sp_oint sp_enum_find_index_val(sp_RbVal recv, sp_RbVal x);
/* Range#find_index(value) of a boxed String Range: walked only as far as the hit */
sp_oint sp_srange_find_index(sp_RbVal box, sp_RbVal x);
sp_PolyArray *sp_enum_take_boxed(sp_RbVal v, sp_int n);
sp_RbVal sp_enum_first_boxed(sp_RbVal v);
sp_RbVal sp_enum_next_boxed(sp_RbVal v);
/* Universal proc return channel: every first-class proc publishes its result
   here, boxed, and the .call site unboxes it back to the call's inferred type
   (CRuby's uniform boxed-VALUE proc ABI). A file-static per TU, like the
   sp_exc_stack machinery -- the compose/curry trampolines below and every
   generated proc body live in the same TU and share this slot. Per-worker
   (SP_TLS): a concurrent Proc#call would otherwise race, and no safepoint poll
   lies between a body's store and the call site's read. */
#ifdef SPINEL_EXT_HOST
extern SP_TLS sp_RbVal _sp_proc_poly_ret;
#else
SP_TLS sp_RbVal _sp_proc_poly_ret;
#endif
/* The name a method was CALLED by, for __callee__ to answer when it differs
   from the definition's (an alias shares the definition's one function, so the
   name cannot come from the body). Written by the call site just before the
   call and consumed -- and cleared -- by the callee's prologue, so a path that
   does not write it leaves __callee__ on its static answer (#3729). */
#ifdef SPINEL_EXT_HOST
extern SP_TLS const char *sp_callee_name;
#else
SP_TLS const char *sp_callee_name = NULL;
#endif
/* Boxed-argument side-channel of the same ABI: a poly (or float) proc
   parameter reads its argument back from here, since it does not fit the
   sp_int[] slot. Declared here so the compose/curry/to_proc trampolines
   below can publish through it like every generated call site does. */
#ifdef SPINEL_EXT_HOST
extern SP_TLS sp_RbVal _sp_proc_poly_args[SP_PROC_ARG_SLOTS];
#else
SP_TLS sp_RbVal _sp_proc_poly_args[SP_PROC_ARG_SLOTS];
SP_TLS sp_ProcWide *_sp_proc_poly_wide;
#endif
void sp_proc_wide_scan(void *p);
/* Open the store of a call of argc arguments: one past the channel's slots
   gets a fresh store sized for the rest, nil until published; a call
   within the slots has none to open. */
static inline void sp_proc_wide_open(sp_int argc) {
  if (argc <= SP_PROC_ARG_SLOTS) return;
  sp_int n = argc - SP_PROC_ARG_SLOTS;
  if ((size_t)n > (SIZE_MAX - sizeof(sp_ProcWide)) / sizeof(sp_RbVal)) {
    fprintf(stderr, "spinel: out of memory\n");
    abort();
  }
  sp_ProcWide *w = (sp_ProcWide *)sp_gc_alloc(sizeof(sp_ProcWide) + sizeof(sp_RbVal) * (size_t)n, NULL, sp_proc_wide_scan);
  w->n = n;
  for (sp_int i = 0; i < n; i++) w->v[i] = sp_box_nil();
  _sp_proc_poly_wide = w;
}
/* Boxed argument k of the call that entered: the channel's slot, or past
   it the call's wide store (nil past the arguments passed). */
static inline sp_RbVal sp_proc_arg(sp_int k) {
  if (k < SP_PROC_ARG_SLOTS) return _sp_proc_poly_args[k];
  sp_ProcWide *w = _sp_proc_poly_wide;
  return w && k - SP_PROC_ARG_SLOTS < w->n ? w->v[k - SP_PROC_ARG_SLOTS] : sp_box_nil();
}
/* ...publishes it, where the call opened its store for that many */
static inline void sp_proc_arg_set(sp_int k, sp_RbVal v) {
  if (k < SP_PROC_ARG_SLOTS) { _sp_proc_poly_args[k] = v; return; }
  sp_ProcWide *w = _sp_proc_poly_wide;
  if (w && k - SP_PROC_ARG_SLOTS < w->n) { w->v[k - SP_PROC_ARG_SLOTS] = v; sp_gc_wb((void *)w); }
}
/* The boxed result of the call that entered, as its caller reads it: the fn
   of a Proc that a host makes (sp_proc_new) answers with it. */
static inline void sp_proc_ret_set(sp_RbVal v) { _sp_proc_poly_ret = v; }
/* The block channel (_sp_proc_blk, declared above): the kernel TU owns it. */
#ifndef SPINEL_EXT_HOST
SP_TLS sp_Proc *_sp_proc_blk;
#endif
static SP_TLS void *_sp_ie_self;
static SP_TLS sp_RbVal _sp_ie_rself;
static SP_TLS sp_bool _sp_ie_rself_on;
static inline sp_Proc *sp_ie_bind(sp_Proc *p, sp_RbVal self) {
  if (p->ie_cls == -1) { _sp_ie_rself = self; _sp_ie_rself_on = 1; }
  /* (a literal that reads no self runs alike on any) */
  else if (p->ie_cls == -3) return p;
  /* a literal marked to run on one class reads its self as that class's
     object: one of the class or below it binds, as at a site that names
     the class (emit_ie_proc) */
  else if (p->ie_cls && self.tag == SP_TAG_OBJ && self.cls_id >= 0 && sp_class_le_id_fn &&
           sp_class_le_id_fn(self.cls_id, (int)p->ie_cls - 1))
    _sp_ie_self = self.v.p;
  else if (p->ie_cls) sp_raise_cls("NotImplementedError", "instance_exec of a proc whose self spinel cannot rebind");
  return p;
}
/* A Proc a define_method runs as its body: bound as sp_ie_bind binds, and
   run as a lambda (strict count, no auto-splat, `return` leaves the body).
   The literal's function the binding is for takes it as it enters
   (sp_ie_lambda_take); any literal's entry clears it. */
static SP_TLS void *_sp_ie_lambda_fn;
static inline sp_Proc *sp_ie_bind_lambda(sp_Proc *p, sp_RbVal self) {
  sp_ie_bind(p, self);
  if (!p->lambda_p) _sp_ie_lambda_fn = p->fn;
  return p;
}
/* The body a define_method was handed as a value (dmp_runtime_proc): a
   Proc; a Method is run on its own receiver by sp_poly_to_proc, where the
   method CRuby defines runs on the caller's, so it is refused as it is
   reached, and any other value is CRuby's TypeError */
static inline sp_Proc *sp_dmp_proc(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_METHOD)
    sp_raise_cls("NotImplementedError", "a method define_method made of a Method value spinel could not trace");
  if (v.tag != SP_TAG_OBJ || (v.cls_id != SP_BUILTIN_PROC && v.cls_id != SP_BUILTIN_CURRY))
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Proc/Method/UnboundMethod)", sp_poly_class_name(v)));
  return sp_poly_to_proc(v);
}
static inline sp_bool sp_ie_lambda_take(void *fn) {
  sp_bool r = _sp_ie_lambda_fn && _sp_ie_lambda_fn == fn;
  _sp_ie_lambda_fn = NULL;
  return r;
}
static inline sp_RbVal sp_ie_rself(sp_RbVal dflt) {
  if (!_sp_ie_rself_on) return dflt;
  _sp_ie_rself_on = 0;
  return _sp_ie_rself;
}
/* Has an instance_eval or instance_exec bound the self of the proc that
   enters (asked ahead of sp_ie_rself, which takes the binding)? */
static inline sp_bool sp_ie_rself_bound(void) { return _sp_ie_rself_on; }
/* What the call site's trailing argument is: 1 a positional (a Hash passed
   as `pr.call(5, {k: 2})`), 2 keywords, 3 keywords that came to nothing
   (an empty `**h`, which passes no argument), 0 not said (a runtime path).
   The boxed channel carries both the same way, and since Ruby 3 a proc
   binds keywords only from a keyword argument. Every proc prologue
   consumes (and clears) it, the same discipline as _sp_proc_blk. */
/* shared with lib/sp_poly_cold.c: this unit owns the storage (written on every proc call) */
extern SP_TLS int _sp_proc_kwpos;
#ifndef SPINEL_EXT_HOST
SP_TLS int _sp_proc_kwpos;
#endif
/* CRuby's proc distribution of n positional values into P leading
   requireds, O optionals, Q posts and a rest marker R, at run time (the
   compiler's block_fill decides it when n is static): *ot is how many
   optionals take a value, *ps the index of the first post's value (past n,
   the posts bind nil). Requireds (leading and post) take theirs first, the
   optionals what remains left to right, a rest the middle; values past
   them all are dropped. */
static inline void sp_proc_fill(sp_int P, sp_int O, sp_int Q, int R, sp_int n, sp_int *ot, sp_int *ps) {
  sp_int o = n - P - Q;
  if (o < 0) o = 0;
  if (o > O) o = O;
  sp_int rl = R ? n - P - o - Q : 0;
  if (rl < 0) rl = 0;
  *ot = o;
  *ps = P + o + rl;
}
/* ---- --rbs seed assertions (-DSP_RBS_CHECK) ----------------------------
   A seed is trusted, never verified (docs/rbs-extract.md): the analyzer pins
   the slot and codegen narrows whatever arrives into it, so a signature the
   program contradicts silently reinterprets the value rather than degrading to
   the inferred type. Under -DSP_RBS_CHECK every narrowing of a boxed value
   into a seeded slot carries a tag assertion and aborts at the store instead.
   Without the define the tag macro is the value itself, so a release build
   is unchanged -- which is the point: the check costs nothing to leave
   emitted. A builtin class's (SP_RBS_CHECK_CLS) is checked in every build,
   with a TypeError: read as that class, another value would crash.

   Tag level only. A nil always passes: an unset slot reads nil, and a
   non-nullable seed still sees `@x = nil` in an initialize. Object identity
   is not checked either, since a subclass in an ancestor-typed slot is
   correct and layout-compatible. What this catches is the reinterpretation
   family -- a pointer landing in a scalar slot and the reverse. */
/* A box narrowed into a slot a seed types as an Array is checked in every
   build: anything but an Array (or nil, as above) raises the TypeError a
   seeded Array[untyped] parameter raises (sp_poly_as_poly_array), where
   the conversion to a typed Array read it as nil and the program answered
   something else in silence. A value that reaches the slot through an
   untyped parameter is the case the compile-time check cannot see
   (#10681). */
static SP_O0_INLINE SP_NOINLINE SP_COLD SP_UNUSED void sp_rbs_ary_fail(sp_RbVal v) {
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Array)", sp_poly_class_name(v)));
}
static SP_INLINE SP_UNUSED sp_RbVal sp_rbs_need_ary(sp_RbVal v) { v = sp_arr_res(v);
  if (SP_UNLIKELY(!(v.tag == SP_TAG_NIL || (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)))))
    sp_rbs_ary_fail(v);
  return v;
}
/* an Array or String a seed types, taken boxed where a subclass value can reach it: nil, the
   builtin or a subclass of it passes, and another class raises the TypeError the typed slot's
   conversion raises (a Hash seed has no check, boxed or typed) */
static SP_O0_INLINE SP_NOINLINE SP_COLD SP_UNUSED void sp_rbs_box_fail(sp_RbVal v, int kind) {
  if (kind == 1) sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Array)", sp_poly_class_name(v)));
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", sp_poly_class_name(v)));
}
static SP_INLINE SP_UNUSED void sp_rbs_need_box(sp_RbVal v, int kind) {
  if (v.tag == SP_TAG_NIL) return;
  if (kind == 3 ? sp_rbval_is_string(v) : (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id))) return;
  sp_rbs_box_fail(v, kind);
}
#ifdef SP_RBS_CHECK
static SP_O0_INLINE sp_RbVal sp_rbs_check(sp_RbVal v, int want, const char *slot, const char *wantname) {
  /* (a box of a String changed in place holds its handle, sp_String *, and
     is a String all the same: sp_poly_unbox_s reads it as one) */
  if (v.tag == want || v.tag == SP_TAG_NIL) return v;
  fprintf(stderr,
          "spinel: --rbs seed violated: %s is declared %s but holds %s\n"
          "  The signature is trusted and the emitted code reinterprets the value.\n"
          "  Fix the signature or the program; this build was made with -DSP_RBS_CHECK.\n",
          slot, wantname, sp_poly_class_name(v));
  abort();
}
/* A builtin with no subclass (Time, Thread, Fiber, Random, IO) is boxed as
   an object of its own builtin class id, so the id is checked as well: a
   Range has the object tag too. Anything else goes to the tag check, which
   aborts on it. */
static SP_O0_INLINE sp_RbVal sp_rbs_check_cls(sp_RbVal v, int cls, const char *slot, const char *wantname) {
  if (v.tag == SP_TAG_NIL || (v.tag == SP_TAG_OBJ && v.cls_id == cls)) return v;
  return sp_rbs_check(v, -1, slot, wantname);
}
/* (and into a slot whose seed is not nilable, nil as well) */
static sp_RbVal sp_rbs_check_cls_nn(sp_RbVal v, int cls, const char *slot, const char *wantname) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == cls) return v;
  if (v.tag != SP_TAG_NIL) return sp_rbs_check(v, -1, slot, wantname);
  fprintf(stderr,
          "spinel: --rbs seed violated: %s is declared %s but holds nil\n"
          "  The signature is trusted and the emitted code reinterprets the value.\n"
          "  Fix the signature or the program; this build was made with -DSP_RBS_CHECK.\n",
          slot, wantname);
  abort();
}
#define SP_RBS_CHECK_TAG(v, want, slot, wantname) sp_rbs_check((v), (want), (slot), (wantname))
#define SP_RBS_CHECK_CLS(v, cls, slot, wantname) sp_rbs_check_cls((v), (cls), (slot), (wantname))
#define SP_RBS_CHECK_CLS_NN(v, cls, slot, wantname) sp_rbs_check_cls_nn((v), (cls), (slot), (wantname))
#define SP_RBS_CHECK_ARY(v) sp_rbs_need_ary(v)
#else
/* A box narrowed into a slot a seed types as a scalar kind (Integer, Float,
   String, Symbol, a boolean) or a program class is checked in every build
   too: a value of another kind raises TypeError rather than be read as the
   slot's representation (an Integer read as a `const char *` crashed where
   CRuby printed it, #10710). nil passes, as above, and a String changed in
   place (its handle's box) is a String. The seed check refuses what it can
   see at compile time; this is the value it cannot, the answer of a call
   or of a block whose kinds the body does not show. */
static SP_O0_INLINE SP_NOINLINE SP_COLD SP_UNUSED void sp_rbs_tag_fail(sp_RbVal v, const char *wantname) {
  if (wantname[0] == 'a' && wantname[1] == ' ') wantname += 2;
  else if (wantname[0] == 'a' && wantname[1] == 'n' && wantname[2] == ' ') wantname += 3;
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected %s)", sp_poly_class_name(v), wantname));
}
static SP_INLINE SP_UNUSED sp_RbVal sp_rbs_need_tag(sp_RbVal v, int want, const char *wantname) {
  if (SP_UNLIKELY(!(v.tag == want || v.tag == SP_TAG_NIL)))
    sp_rbs_tag_fail(v, wantname);
  return v;
}
#define SP_RBS_CHECK_TAG(v, want, slot, wantname) sp_rbs_need_tag((v), (want), (wantname))
#define SP_RBS_CHECK_ARY(v) sp_rbs_need_ary(v)
/* A box narrowed into a slot a seed types as a builtin class with no
   subclass (Time, Thread, Fiber, Random, IO) is checked in every build, as
   a container's is: a value of another class raises TypeError rather than
   be read as that class's object (#10154). nil passes, as above. */
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_rbs_need_cls(sp_RbVal v, int cls, const char *wantname) {
  if (SP_LIKELY(v.tag == SP_TAG_NIL || (v.tag == SP_TAG_OBJ && v.cls_id == cls))) return v;
  /* ("a Time" names the class as "Time") */
  if (wantname[0] == 'a' && wantname[1] == ' ') wantname += 2;
  else if (wantname[0] == 'a' && wantname[1] == 'n' && wantname[2] == ' ') wantname += 3;
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected %s)", sp_poly_class_name(v), wantname));
  return v;
}
#define SP_RBS_CHECK_CLS(v, cls, slot, wantname) sp_rbs_need_cls((v), (cls), (wantname))
#define SP_RBS_CHECK_CLS_NN(v, cls, slot, wantname) sp_rbs_need_cls_nn((v), (cls), (wantname))
#endif
/* The same into a slot whose seed is not nilable, where the slot's own
   representation of nil (a NULL handle, or none at all for a by-value Time)
   is no value its methods take: nil raises TypeError too, in every build,
   where it was read as the struct. */
static SP_UNUSED sp_RbVal sp_rbs_need_cls_nn(sp_RbVal v, int cls, const char *wantname) {
  if (SP_LIKELY(v.tag == SP_TAG_OBJ && v.cls_id == cls)) return v;
  if (wantname[0] == 'a' && wantname[1] == ' ') wantname += 2;
  else if (wantname[0] == 'a' && wantname[1] == 'n' && wantname[2] == ' ') wantname += 3;
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected %s)",
                                       v.tag == SP_TAG_NIL ? "nil" : sp_poly_class_name(v), wantname));
  return v;
}

/* Defined in lib/sp_proc.c, for the archive's callers and wherever a unit does
   not inline it; the body here is that one, kept so that `pr.call(x)` still
   inlines into the program (SP_ARCHIVE_INLINE writes out no copy). */
#if !defined(SPINEL_EXT_HOST) && SP_HAVE_ARCHIVE_INLINE
SP_ARCHIVE_INLINE sp_int sp_proc_call(sp_Proc *p, sp_int argc, sp_int *args) { if (!p || !p->fn) return 0; _sp_proc_blk = NULL; if (!args) { sp_int noargs[16] = {0}; return ((sp_int (*)(void *, sp_int, sp_int *))p->fn)(p->cap, 0, noargs); } return ((sp_int (*)(void *, sp_int, sp_int *))p->fn)(p->cap, argc, args); }
#else
sp_int sp_proc_call(sp_Proc *p, sp_int argc, sp_int *args);
#endif
/* Enumerator#each on Array#bsearch runs the saved search with the consumer's
   block as its predicate, returning the selected element (or nil). */
/* One step of a bsearch Enumerator's walk, as CRuby's rb_ary_bsearch_index
   takes it: the block answered `r` for the element at `mid` of [lo, hi)
   (hi exclusive). A true answer is a candidate (*sat), and the search goes
   left, as it does for a negative number; false, nil or a positive number
   send it right. A number that is zero ends it at mid: answers 1. A NaN
   raises ArgumentError, as its <=> 0 is nil. */
static SP_O0_INLINE SP_UNUSED int sp_enum_bsearch_narrow(sp_int *lo, sp_int *hi, sp_int mid, sp_RbVal r, sp_bool *sat) {
  /* (the answer read as Array#bsearch reads it, sp_bsearch_answer; a true
     answer stays a candidate for the rest of the walk) */
  int smaller = 0, s = 0;
  if (sp_bsearch_answer(r, &smaller, &s)) return 1;
  if (s) *sat = TRUE;
  if (smaller) *hi = mid;
  else *lo = mid + 1;
  return 0;
}
/* `e.each { }` on a bsearch Enumerator, its block a proc: the element the
   search ends at, or nil */
sp_RbVal sp_enum_bsearch_each_proc(sp_Enumerator *e, sp_Proc *blk);
/* sp_proc_call with a block: `pr.call(x) { }` or `pr.call(x, &b)` */
static inline sp_int sp_proc_call_blk(sp_Proc *p, sp_Proc *blk, sp_int argc, sp_int *args) {
  if (!p || !p->fn) return 0;
  _sp_proc_blk = blk;
  return ((sp_int (*)(void *, sp_int, sp_int *))p->fn)(p->cap, argc, args);
}
/* The receiver of a written `<proc>.call` / `.()` / `[]` / `.yield`. A nil
   Proc slot is NULL, and sp_proc_call answers 0 for NULL because the runtime
   passes an absent block that way on purpose; a call the program wrote on
   nil is CRuby's NoMethodError instead (`def m(&b) = b.call(1)` called with
   no block silently did nothing). */
static inline sp_Proc *sp_proc_recv(sp_Proc *p, const char *meth) {
  if (!p) sp_raise_nomethod(sp_nomethod_msg(meth, sp_box_nil()));
  return p;
}
/* `yield` through a block that arrived as a proc parameter (a proc form, a
   lowered yielder, a forwarded &blk): no block is LocalJumpError, as the
   static yield-without-block emitter already raises, not a silent nil. */
static inline sp_int sp_proc_yield(sp_Proc *p, sp_int argc, sp_int *args) {
  if (!p) {
    sp_exc_stage_key(sp_box_sym(sp_sym_intern("noreason")));
    sp_raise_cls("LocalJumpError", "no block given (yield)");
  }
  return sp_proc_call(p, argc, args);
}

/* A hook or END block starts with `$!` as the exception ending the program */
static SP_O0_INLINE void sp_at_exit_begin(void) {
  sp_rescue_sp = 0; sp_at_exit_inherited = 0;
  if (sp_at_exit_errinfo) {
    sp_Exception *xe = (sp_Exception *)sp_at_exit_errinfo;
    sp_rescue_push(xe);
    sp_at_exit_inherited = 1;
    sp_exc_take_backtrace(xe);
  }
}
/* Run the at_exit hooks (sp_at_exit_drain, lib/sp_exc.c, which documents
   the drain) and answer the status the process should end with. The table is
   this TU's own, so the drain takes its hooks through sp_at_exit_pop: the
   most recently registered one, popped under the table's lock, or 0 once the
   table is empty. Each hook is started by sp_at_exit_begin above. */
static SP_O0_INLINE int sp_at_exit_pop(sp_Proc **h) {
  SP_AT_EXIT_LOCK();
  sp_int n = sp_at_exit_count;
  *h = n > 0 ? sp_at_exit_hooks[--sp_at_exit_count] : NULL;
  SP_AT_EXIT_UNLOCK();
  return n > 0;
}
int sp_at_exit_drain(int status, int (*pop)(sp_Proc **), void (*begin)(void));   /* lib/sp_exc.c */
SP_COLD static SP_O0_INLINE int sp_at_exit_run(int status) {
  return sp_at_exit_drain(status, sp_at_exit_pop, sp_at_exit_begin);
}
/* fork(2) for both forms, after flushing both output streams: on EAGAIN
   it sleeps a second and flushes and forks again, and on the first ENOMEM
   it collects and forks again, as CRuby's rb_fork_ruby does; another
   failure raises the errno's class, "<strerror> - fork(2)" */
SP_COLD int sp_kernel_fork_pid(void);
/* Kernel#fork with a block: the block runs in the child, and the child ends
   after it through the at_exit hooks, as CRuby's does (rb_f_fork yields
   under a protect and calls ruby_stop): falling off the block's end exits 0,
   an `exit` in it names the status, and an uncaught raise is printed and
   exits 1, each as the program's own end would. The child starts with the
   exception and jump stacks empty, as a hook does: the frames of the
   parent's code around the call are not the child's to return into, so what
   the block leaves unhandled ends the child by the program's own paths, and
   a `break` or `return` out of it misses, a LocalJumpError. Both output
   streams are flushed first, as CRuby flushes them before every fork, or
   the child would write the parent's buffered lines again at its end. The
   parent is handed the child's pid. */
SP_COLD static void sp_kernel_fork_child(sp_Proc *h) {
  sp_exc_top = 0; sp_proc_ret_head = NULL; sp_brk_top = 0; sp_catch_top = 0;
  sp_int args[16] = {0};   /* sp_proc_call's fixed slot convention */
  sp_proc_call(h, 0, args);
  exit(sp_at_exit_run(0));
}
SP_COLD static sp_int sp_kernel_fork_blk(sp_Proc *h) {
  SP_GC_ROOT(h);
  int pid = sp_kernel_fork_pid();
  if (pid == 0) sp_kernel_fork_child(h);
  return (sp_int)pid;
}
SP_COLD static sp_RbVal sp_kernel_fork_result(sp_RbVal result, sp_Proc *h) {
  SP_GC_ROOT(h);
  SP_GC_ROOT_RBVAL(result);
  sp_int pid = sp_num2int(result);
  if (pid != 0) return sp_box_int(pid);
  if (h) sp_kernel_fork_child(h);
  return sp_box_nil();
}
/* Kernel#fork without a block: both processes return from the call, the
   parent with the child's pid and the child with nil, each keeping the
   frames it was in, as CRuby's does. Both output streams are flushed first,
   as for the block form. */
SP_COLD static sp_RbVal sp_kernel_fork_plain(void) {
  int pid = sp_kernel_fork_pid();
  return pid == 0 ? sp_box_nil() : sp_box_int((sp_int)pid);
}
/* lib/sp_exc.c's raise drains the hooks through this */
#ifndef SPINEL_EXT_HOST
SP_CONSTRUCTOR static void sp_exc_install_at_exit(void) { sp_at_exit_run_fn = sp_at_exit_run; }
#endif
/* ---- Kernel#Integer / Kernel#Float on a user object ----
   CRuby's rb_convert_to_integer / rb_convert_to_float for an object of a
   user class: its #to_int, #to_str and #to_i (Integer) or its #to_f
   (Float), reached through the generated bridge (sp_obj_conv_fn) whatever
   each method's static type, every answer judged here. One path for a
   statically typed object and for one read out of a container, for the
   strict and the `exception: false` forms; the typed entry points at the
   end unbox for the slot the call site has. */
enum { SP_CONV_TO_INT, SP_CONV_TO_I, SP_CONV_TO_F, SP_CONV_TO_STR };

/* rb_protect: run fn(ctx) under a frame of its own and answer 1 when it
   did not return -- the at_exit drain's frame shape. A raise lands here with
   the exception discarded; so does a `throw`, a `break` or a proc `return`
   started inside fn, which CRuby's rb_protect catches the same way and
   rb_convert_to_integer discards. Their initiators cut the catch and break
   stacks down to the target and leave the unwind in flight for the ensures
   on the way, so the landing puts every handler stack back to what it was
   when the frame was armed and takes the unwind out of flight; otherwise
   the next ensure epilogue would resume it into a frame that has returned.
   Kernel#Integer probes #to_int this way, and the `exception: false` forms
   probe every conversion this way. */
/* Not static: the exception stack it arms is this unit's, and lib/sp_poly_cold.c
   (which reaches it through sp_obj_conv) must run it in the unit that owns that
   stack rather than in a private copy. */
int sp_exc_protect(void (*fn)(void *), void *ctx);   /* lib/sp_exc.c */
/* ---- Mutex#synchronize on a boxed receiver ----
   The receiver of `LOCKS[i].synchronize { ... }` is a poly value: the static
   arm in codegen (a TY_MUTEX receiver) cannot see it, and the generated
   critical section used to run with NO lock at all when the value turned out
   to be a Mutex (campfire's fragment cache shards, corrupted under load).
   sp_poly_mutex_recv answers the mutex behind the value, or raises the
   NoMethodError CRuby raises for a receiver without #synchronize; the
   generated lock/ensure code then follows the static shape.
   sp_Mutex_synchronize_proc is the dispatch-side arm for the same call when
   a user class also defines synchronize (the block is then a materialized
   proc shared by every arm): lock, run the proc, unlock on every exit --
   normal completion, an exception (re-raised with its object), and a
   non-local unwind passing through (then resumed). */
static SP_O0_INLINE sp_mutex *sp_poly_mutex_recv(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MUTEX && v.v.p) return (sp_mutex *)v.v.p;
  sp_raise_nomethod(sp_nomethod_msg("synchronize", v));
  return NULL;
}
/* ---- A required file's load (#9898, CRuby's load model) ----
   The first `require` of a file runs its top level; a later one answers
   false. The file counts as loaded before its top level runs, so a require
   of it from inside its own load answers false too, and no longer once its
   top level raises (or a throw or break leaves it), so a later require runs
   it again, as CRuby drops a feature whose load failed. A require that names
   no file (top NULL) raises CRuby's LoadError for the feature it was given.
   Answers whether this call ran the file. */
#ifdef SPINEL_EXT_HOST
int sp_Kernel_require(const char *feature, int *loaded, void (*top)(void));
int sp_Kernel_require_relative(const char *feature, int *loaded, void (*top)(void));
#else
int sp_load_file(const char *feature, int *loaded, void (*top)(void));
/* The two methods by their Ruby names, so a backtrace (lib/sp_cold.c,
   sp_bt_format) names the frame of each load `Kernel#require` or
   `Kernel#require_relative`, as CRuby does. External, as the frames of
   methods are in a --debug build: a static function has no symbol in an ELF
   backtrace. A release link drops them from a program that loads no file. */
int sp_Kernel_require(const char *feature, int *loaded, void (*top)(void)) {
  return sp_load_file(feature, loaded, top);
}
int sp_Kernel_require_relative(const char *feature, int *loaded, void (*top)(void)) {
  return sp_load_file(feature, loaded, top);
}
#endif
sp_RbVal sp_Mutex_synchronize_proc(sp_mutex *m, sp_Proc *blk);
/* Fiber.blocking { |fiber| }: the running fiber is blocking while the block
   runs and goes back to what it was after, also when the block raises or
   unwinds (the frame is Mutex#synchronize's above). */
sp_RbVal sp_Fiber_blocking_proc(sp_Proc *blk);
/* Thread.handle_interrupt(mask) { } and Thread.pending_interrupt?(err)
   (lib/sp_poly_cold.c): the mask holds the running thread's #raise and #kill
   while the block runs, with the frame above */
sp_RbVal sp_Thread_handle_interrupt(sp_RbVal mask, sp_RbVal (*body)(void *), void *ctx);
sp_RbVal sp_Thread_handle_interrupt_proc(sp_RbVal mask, sp_Proc *blk);
sp_bool sp_Thread_pending_interrupt_p(int has_err, sp_RbVal err);
/* ---- Signal.trap proc call ----
   sp_sig_c_handler (lib/sp_cold.c) runs the trap proc inside the signal
   handler, with the signal blocked, so a second delivery waits for the proc
   instead of nesting on it. A proc that raises or unwinds leaves the handler
   by a jump rather than a return, and the kernel would keep the signal
   blocked for good: land here first, unblock it, then pass the raise or
   unwind on. The frame is armed before anything is rooted, so its root mark
   is the interrupted code's. */
void sp_trap_call(sp_Proc *p, int no);   /* lib/sp_exc.c */
/* The threaded runtime runs the trap procs on a green thread of its own
   (sp_sig_thread_body, lib/sp_cold.c). A raise out of one is the main
   thread's, where CRuby runs every trap: it is handed there as Thread#raise
   hands one, and the trap thread goes back to waiting. A throw or a break
   has no frame of the main thread to land in from here, and is dropped. */
#if defined(SP_THREADS) && !defined(SPINEL_EXT_HOST)
void sp_sig_run_pending(void);
void sp_sig_thread_dispatch(void) {
  int catch_top = sp_catch_top, brk_top = sp_brk_top;
  sp_proc_home *ret_head = sp_proc_ret_head;
  sp_exc_check_depth();
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
  sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) { sp_sig_run_pending(); sp_exc_top--; return; }
  sp_exc_top--;
  sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
  sp_catch_top = catch_top; sp_brk_top = brk_top; sp_proc_ret_head = ret_head;
  int unwound = sp_unwind_kind != SP_UNWIND_NONE;
  sp_unwind_kind = SP_UNWIND_NONE;
  sp_explicit_cause = NULL; sp_explicit_cause_set = 0;
  if (!unwound)
    sp_Thread_raise(sp_Thread_main(), sp_exc_cls[sp_exc_top], sp_exc_msg[sp_exc_top], sp_exc_obj[sp_exc_top]);
}
#endif
/* The default of SIGINT and SIGTERM, as CRuby's: an Interrupt (a SignalException
   "SIGTERM", #signo 15) raised where the signal arrived, so rescue and ensure
   run. The handler is left by a jump, so its signal is unblocked first (as
   sp_trap_call does). A trap the program sets replaces it (sp_signal_trap). Armed
   by a program that starts no thread: the signal may arrive on any OS thread of a
   scheduler, and the raise has to land in the main Ruby thread (#7202). */
#ifndef SPINEL_EXT_HOST
extern volatile int sp_sig_pending_flag;
extern volatile int sp_sig_default_pending[2];
extern void (*sp_sig_default_raiser)(int);
void sp_sig_poll_raise(void);   /* returns while sp_sig_default_pending[0] and sp_sig_default_pending[1] are 0, as after a collection a safe point was asked to run (sp_gc_poll_due) */
static SP_O0_INLINE SP_UNUSED SP_NORETURN void sp_sig_default_raise(int no) {
  sp_sig_async_ok = 0;
  if (no == SIGINT) sp_raise_cls("Interrupt", sp_exc_no_msg);   /* the message is empty, as the interrupt CRuby raises for the signal */
  sp_pending_exc_obj = sp_signal_exc_new(sp_box_int((sp_int)no));
  sp_raise_cls("SignalException", "SIGTERM");
}
/* Raised at once only inside a blocking call (SP_SIG_BLOCKING): anywhere
   else the program may be inside malloc, the collector or stdio, whose state
   a raise would leave half-updated (#9222), so the signal is recorded for
   the next safe point (sp_sig_poll_raise, sp_sig_run_pending).
   sp_sig_default_pending has a slot for SIGINT and a slot for SIGTERM
   (sp_sig_default_take). */
static SP_O0_INLINE SP_UNUSED void sp_sig_default_handler(int no) {
  if (!sp_sig_async_ok || SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST)) {
    sp_sig_default_pending[no == SIGTERM] = 1;
    SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_RELEASE);
    return;
  }
  sp_sig_unblock(no, 0);
  sp_sig_default_raise(no);
}
/* A program that starts threads: the same two raises, taken as a trap is
   and raised in the main thread (lib/sp_cold.c: sp_sig_threads_default). */
void sp_sig_threads_default(void (*raiser)(int));
static SP_UNUSED void sp_sig_install_thread_defaults(void) {
#ifndef SP_NO_SIGNALS
  sp_sig_threads_default(sp_sig_default_raise);
#endif
}
extern void (*sp_sig_default_handler_fn)(int);
static SP_O0_INLINE SP_UNUSED void sp_sig_install_defaults(void) {
#ifndef SP_NO_SIGNALS   /* a target with no signals (bare metal): nothing to install, and
                           no handler reference keeps Interrupt / SignalException linked */
  static const int sigs[] = { SIGINT, SIGTERM };
  sp_sig_default_raiser = sp_sig_default_raise;
  sp_sig_default_handler_fn = sp_sig_default_handler;
  for (int i = 0; i < 2; i++) {
    int no = sigs[i];
    if (sp_trap_proc[no] || sp_trap_state[no]) continue;
    /* a signal the process started with ignored (nohup, a job a shell
       runs in the background) stays ignored, as CRuby's does */
    struct sigaction sa;
    if (sigaction(no, NULL, &sa) == 0 && sa.sa_handler == SIG_IGN) continue;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = sp_sig_default_handler;
    sigemptyset(&sa.sa_mask);
    sigaction(no, &sa, NULL);
  }
#endif
}
#endif
typedef struct { sp_RbVal obj; int which; int had; sp_RbVal ans; } sp_obj_conv_probe;
static SP_O0_INLINE void sp_obj_conv_probe_run(void *p) {
  sp_obj_conv_probe *c = (sp_obj_conv_probe *)p;
  c->had = sp_obj_conv_fn((int)c->obj.cls_id, c->obj.v.p, c->which, &c->ans);
}
/* One conversion method of the object: 0 when its class has none (asked of
   the bridge first, so no frame is armed for nothing), 1 with the boxed
   answer in *ans, -1 when the call did not return (only under `protect`;
   *ans is left alone). The caller roots the object across the call and the
   answer after it. */
static SP_O0_INLINE int sp_obj_conv(sp_RbVal obj, int which, int protect, sp_RbVal *ans) {
  sp_obj_conv_probe c;
  if (!sp_obj_conv_fn || !sp_obj_conv_fn((int)obj.cls_id, obj.v.p, which, NULL)) return 0;
  c.obj = obj; c.which = which; c.had = 0; c.ans = sp_box_nil();
  if (!protect) sp_obj_conv_probe_run(&c);
  else if (sp_exc_protect(sp_obj_conv_probe_run, &c)) return -1;
  *ans = c.ans;
  return c.had;
}
static SP_O0_INLINE int sp_obj_conv_is_integer(sp_RbVal a) { return a.tag == SP_TAG_INT || a.tag == SP_TAG_BIGINT; }
/* The bytes of a String answer, or NULL for an answer of any other kind. */
static SP_O0_INLINE const char *sp_obj_conv_str_of(sp_RbVal a) {
  if (sp_rbval_is_string(a)) return sp_rbval_string_bytes(a) ? sp_rbval_string_bytes(a) : sp_str_empty;
  return NULL;
}
/* promote mode's String#to_i and Integer(s[, base]): a value past sp_int is
   a Bignum, as CRuby's is, rather than the RangeError raise mode answers.
   `mode` 0 is #to_i (reads a leading integer, 0 when there is none; `base`
   -1 is the call with no base), 1 is
   Integer() (the whole string, ArgumentError otherwise), 2 is Integer()
   with `exception: false` (nil otherwise). */
sp_Bigint *sp_bigint_new_str(const char *s, int base);   /* sp_bigint.c */
sp_RbVal sp_str_to_i_promote(const char *s, sp_int base, int mode);
/* promote mode's String#oct: CRuby reads it as to_i with radix -8, where a
   prefix picks the base and the radix is 8 otherwise -- the negative radix
   Integer() reads. #hex is #to_i(16). */
static SP_O0_INLINE sp_RbVal sp_str_oct_promote(const char *s) {
  if (SP_UNLIKELY(!s)) sp_nil_recv("oct");
  return sp_str_to_i_promote(s, sp_int_negative_base(s, -8), 0);
}
/* Integer("...") on a String: strict, or nil-answering for the
   `exception: false` form. `base` 0 is the bare form. */
static SP_O0_INLINE sp_RbVal sp_obj_conv_str_Integer(const char *s, sp_int base, int raise) {
  /* the answer is boxed, so a value past sp_int is the Bignum CRuby's is */
  return sp_str_to_i_promote(s, base, raise ? 1 : 2);
}
sp_RbVal sp_obj_Integer_val(sp_RbVal v, sp_int base, int raise);
sp_RbVal sp_obj_Float_val(sp_RbVal v, int raise);
/* Kernel#Integer's answer, boxed: a user object through its conversions; a
   plain value through the strict arms (sp_poly_Integer), or, under
   `exception: false`, nil for everything those arms raise for. */
sp_RbVal sp_kernel_Integer_val(sp_RbVal v, sp_int base, int raise);
/* The entry points the Kernel#Integer / Kernel#Float emits call, one per
   slot kind: the Integer slot, the Bignum slot the analysis types a call as
   when the object's #to_int or #to_i answers one (or answers a boxed value
   that may be one), and the Float slot. An Integer slot cannot carry a
   Bignum: the one a boxed object's conversion answers is the value when it
   fits, and a loud RangeError otherwise (nil under `exception: false`) --
   never a truncated number in silence. */
sp_oint sp_poly_Integer_ex(sp_RbVal v, sp_int base, int raise);
static SP_O0_INLINE sp_Bigint *sp_poly_Integer_big(sp_RbVal v, sp_int base, int raise) {
  sp_RbVal r = sp_kernel_Integer_val(v, base, raise);
  return r.tag == SP_TAG_NIL ? NULL : sp_poly_as_bigint(r);
}
sp_ofloat sp_poly_Float_ex(sp_RbVal v, int raise);


/* ---- Enumerable on a builtin Array receiver, driven by a real sp_Proc ----

   A poly dispatch normally serves a builtin receiver from a pre-arm that
   splices the block inline. It cannot when a user class defines a YIELDING
   method of the same name: the block is then materialized once as a proc and
   shared by every arm, and a second, spliced copy of the body would both
   duplicate the code and disagree with the arm that ran. These drive the same
   materialized proc over the elements instead, so an Array receiver reaching a
   dispatch built for `Relation#map` still runs Array#map (#3409).

   Only the one-value-per-element family lives here; a name whose block takes a
   second argument (each_with_object, inject) is not dispatched this way. */
enum {
  SP_PENUM_EACH, SP_PENUM_MAP, SP_PENUM_SELECT, SP_PENUM_REJECT,
  SP_PENUM_FIND, SP_PENUM_SORT_BY, SP_PENUM_COUNT, SP_PENUM_SUM,
  SP_PENUM_ANY, SP_PENUM_ALL, SP_PENUM_NONE,
  SP_PENUM_FIND_INDEX,
  SP_PENUM_EACH_WITH_INDEX,
  /* the Hash-only walks and the reversed one: a user class owning one of
     these names as a yielding method makes the call a dispatch, and a Hash
     (or Array) reaching it is served here */
  SP_PENUM_EACH_PAIR, SP_PENUM_EACH_KEY, SP_PENUM_EACH_VALUE,
  SP_PENUM_REVERSE_EACH, SP_PENUM_UNIQ,
  /* to_h with a block: the block's pairs, as a Hash */
  SP_PENUM_TO_H,
  /* a Hash's keys or values through the block, into a new Hash or (bang)
     back into the receiver */
  SP_PENUM_TRANSFORM_KEYS, SP_PENUM_TRANSFORM_VALUES,
  SP_PENUM_TRANSFORM_KEYS_BANG, SP_PENUM_TRANSFORM_VALUES_BANG,
  /* the in-place filters of a Hash or an Array: select!/filter! and reject!
     answer nil when nothing went, keep_if and delete_if the receiver */
  SP_PENUM_SELECT_BANG, SP_PENUM_REJECT_BANG, SP_PENUM_KEEP_IF, SP_PENUM_DELETE_IF,
  SP_PENUM_FILTER_BANG,  /* select! by its other name, for the error */
  /* min/max with a comparing block (two elements in), min_by/max_by with a
     key block: the first winner is kept, as CRuby keeps it */
  SP_PENUM_MIN, SP_PENUM_MAX, SP_PENUM_MIN_BY, SP_PENUM_MAX_BY,
  /* the collectors a blockless call's Enumerator runs with the block its
     each is given (sp_enum_collector_op): rindex walks from the last
     element; flat_map, filter_map, group_by, partition and minmax_by answer
     as their block forms do */
  SP_PENUM_RINDEX, SP_PENUM_FLAT_MAP, SP_PENUM_FILTER_MAP, SP_PENUM_GROUP_BY,
  SP_PENUM_PARTITION, SP_PENUM_MINMAX_BY,
  /* an Array's map! / collect! and sort_by!: the receiver changed in place
     and answered */
  SP_PENUM_MAP_BANG, SP_PENUM_SORT_BY_BANG,
  /* find_all: select's walk, whose Hash answer stays the pair array */
  SP_PENUM_FIND_ALL,
  /* a blockless bsearch_index's and chunk's Enumerator, run with the block
     its each is given: the index the search ends at, and an Enumerator of
     the [key, run] pairs */
  SP_PENUM_BSEARCH_INDEX, SP_PENUM_CHUNK
};
/* Call `blk` with one element. Both channels are filled, as every other
   proc-driving site does: a poly parameter reads the boxed side-channel, a
   concrete-typed one reads the sp_int slot -- as a pointer for a heap value,
   since its truncated int projection would be garbage (#2650). A Float's slot
   is dead (its parameter reads the boxed side channel), so a Float past the
   word does not raise here (sp_poly_slot_arg, #9298). */
static sp_RbVal sp_penum_call2(sp_Proc *blk, sp_RbVal v, sp_RbVal w);
static SP_O0_INLINE sp_RbVal sp_penum_call1(sp_Proc *blk, sp_RbVal v) { v = sp_arr_res(v);
  /* Autosplat, as a block (never a lambda) does: a 2-parameter block over a
     pair element -- a Hash entry, or an array of pairs -- binds |k, v|. */
  if (blk && blk->arity == 2 && !blk->lambda_p &&
      v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id) && sp_poly_arr_len(v) == 2)
    return sp_penum_call2(blk, sp_poly_arr_get(v, 0), sp_poly_arr_get(v, 1));
  sp_int a[16] = {0};
  a[0] = (v.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)v.v.p
                                                      : sp_poly_slot_arg(v);
  _sp_proc_poly_args[0] = v;
  _sp_proc_poly_ret = sp_box_nil();
  sp_proc_call(blk, 1, a);
  return _sp_proc_poly_ret;
}
static SP_O0_INLINE sp_RbVal sp_penum_call2(sp_Proc *blk, sp_RbVal v, sp_RbVal w) {
  sp_int a[16] = {0};
  a[0] = (v.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)v.v.p
                                                      : sp_poly_slot_arg(v);
  a[1] = (w.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)w.v.p
                                                      : sp_poly_slot_arg(w);
  _sp_proc_poly_args[0] = v;
  _sp_proc_poly_args[1] = w;
  _sp_proc_poly_ret = sp_box_nil();
  sp_proc_call(blk, 2, a);
  return _sp_proc_poly_ret;
}

SP_COLD sp_Enumerator *sp_adjacent_enumerator(sp_RbVal source, sp_Proc *predicate, const char *meth);
/* What chunk does with an element, given the key its block answers (CRuby's
   chunk_ii): nil and :_separator drop the element and end the run, :_alone
   makes a run of the one element, and any other Symbol beginning with an
   underscore is reserved. */
typedef enum { SP_CHUNK_KEY, SP_CHUNK_DROP, SP_CHUNK_ALONE } sp_ChunkKeyRole;
static inline sp_ChunkKeyRole sp_chunk_key_role(sp_RbVal key) {
  if (key.tag == SP_TAG_NIL) return SP_CHUNK_DROP;
  if (key.tag != SP_TAG_SYM) return SP_CHUNK_KEY;
  sp_sym id = (sp_sym)key.v.i;
  const char *name = sp_sym_to_s(id);
  if (!name || name[0] != '_') return SP_CHUNK_KEY;
  /* By id, not by spelling: :"_alone\0x" is reserved too. */
  if (id == sp_sym_intern("_separator")) return SP_CHUNK_DROP;
  if (id == sp_sym_intern("_alone")) return SP_CHUNK_ALONE;
  sp_raise_cls("RuntimeError", "symbols beginning with an underscore are reserved");
}
static sp_RbVal sp_penum_call1(sp_Proc *blk, sp_RbVal v);
/* any?, all? and none? test what the block answers, or, given no block
   (a send handing on a method's `&b` that holds nil), the item itself */
#define SP_PENUM_TEST(blk, v) ((blk) ? sp_penum_call1((blk), (v)) : (v))
/* delete(key) { |k| } on a boxed Hash or Array: the block answers a key
   that was not there. Any other value's delete leaves the block unused
   (a String's, which makes a new String, a Set's) */
#define SP_POLY_DELETE_CALLS_BLK(v) \
  ((v).tag == SP_TAG_OBJ && (sp_poly_is_hash_kind((v).cls_id) || sp_poly_is_array_kind((v).cls_id)))
static SP_O0_INLINE sp_RbVal sp_poly_delete_key_blk(sp_RbVal recv, sp_RbVal key, sp_Proc *blk) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(key); SP_GC_ROOT(blk);
  sp_int before = SP_POLY_DELETE_CALLS_BLK(recv) ? sp_poly_length(recv) : 0;
  sp_RbVal r = sp_poly_delete_key(recv, key);
  if (!SP_POLY_DELETE_CALLS_BLK(recv) || sp_poly_length(recv) < before || !blk) return r;
  return sp_penum_call1(blk, key);
}
static SP_O0_INLINE sp_RbVal sp_poly_delete_key_blk_bytes(sp_RbVal recv, sp_RbVal key, sp_Proc *blk) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(key); SP_GC_ROOT(blk);
  sp_int before = SP_POLY_DELETE_CALLS_BLK(recv) ? sp_poly_length(recv) : 0;
  sp_RbVal r = sp_poly_delete_key_bytes(recv, key);
  if (!SP_POLY_DELETE_CALLS_BLK(recv) || sp_poly_length(recv) < before || !blk) return r;
  return sp_penum_call1(blk, key);
}
static sp_RbVal sp_poly_enum_proc(sp_RbVal recv, int op, sp_Proc *blk);
/* fetch(key) { |k| } on a boxed Hash or Array: the block answers a key (or
   an index) that is not there; anything else raises as fetch does */
sp_RbVal sp_poly_fetch(sp_RbVal recv, sp_RbVal key, int has_dflt, sp_RbVal dflt);
sp_RbVal sp_poly_fetch_blk(sp_RbVal recv, sp_RbVal key, sp_Proc *blk);
/* merge!/update(other) { |k, old, new| } on a boxed Hash */
sp_RbVal sp_poly_set_poly(sp_RbVal v, sp_RbVal key, sp_RbVal val);
/* A merge compares each incoming key before yielding. Keep the actual
   stored key rooted across the block so a shifted slot can be found
   without calling hash or eql? again. */
typedef struct { sp_int slot, hash; sp_RbVal key; } sp_hash_match;
int sp_hash_merge_entry(sp_PolyPolyHash *h, sp_RbVal k, sp_RbVal v, sp_hash_match *match, sp_RbVal *old);
void sp_hash_merge_commit(sp_PolyPolyHash *h, sp_hash_match match, sp_RbVal value);
void sp_hash_transform_remove(sp_RbVal recv, sp_RbVal key);
void sp_hash_transform_store(sp_RbVal h, sp_RbVal key, sp_RbVal value, sp_int hash);
sp_RbVal sp_poly_hash_merge_source(sp_RbVal recv, sp_RbVal other, sp_Proc *blk, const char *name);
sp_RbVal sp_poly_hash_merge_blk(sp_RbVal recv, sp_RbVal other, sp_Proc *blk, const char *name);
/* A blockless collector's Enumerator (`[1, 2, 3].map`, `a.index`) answers
   what the collector answers when `each` is given a block
   (`[1, 2].map.each { |v| v * 10 }` is [10, 20]). The walk a boxed
   receiver's `each` runs inline does not compute that, so for one of these
   it hands its block on as a proc: the collector's op run on the
   Enumerator's source (SP_ENUM_GSUB_OP for gsub's and gsub!'s), or -1
   for any other value. */
#define SP_ENUM_GSUB_OP (-2)   /* a gsub or gsub! Enumerator: sp_enum_gsub_each */
#define SP_ENUM_GEN_OP (-4)    /* a generator's: sp_enum_gen_each, which hands the block's
                                  value back to the generator's y.yield */
#define SP_ENUM_EWO_OP (-3)    /* an each_with_object Enumerator: the block takes each
                                  item and the memo, and each answers the memo */
int sp_enum_collector_op(sp_RbVal v);
sp_RbVal sp_enum_resume_collect(sp_RbVal source, const char *method);
/* A gsub or gsub! Enumerator's each with a block (sp_enum_collector_op's
   SP_ENUM_GSUB_OP): the substitution, each match replaced by what the block
   answers for it. gsub answers the new String; gsub! changes the receiver
   (the Enumerator's source) and answers it, or nil when nothing matched. */
sp_RbVal sp_enum_gsub_each(sp_Enumerator *e, sp_Proc *blk);
/* A generator Enumerator's each with a block (SP_ENUM_GEN_OP): the run the
   typed each makes, each step's value handed to the block and the block's
   value back to the step; it answers the body's value */
sp_RbVal sp_enum_gen_each(sp_Enumerator *e, sp_Proc *blk);
/* A blockless map!, collect!, select!, filter!, reject!, keep_if, delete_if
   or sort_by! (an Array's, or the selecting ones a Hash's), or a Hash's
   transform_values or transform_keys: an Enumerator over the receiver's
   items as they are now, with the receiver itself as its source, so its
   each with a block runs the method on the receiver (sp_enum_collector_op) */
sp_Enumerator *sp_enum_bang_new(sp_RbVal recv, const char *meth);
void sp_poly_bang_recv_check(sp_RbVal recv, const char *meth);
static SP_O0_INLINE SP_UNUSED sp_RbVal sp_enum_collector_each(sp_RbVal v, int op, sp_Proc *blk) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT(blk);
  if (op == SP_ENUM_GSUB_OP) return sp_enum_gsub_each((sp_Enumerator *)v.v.p, blk);
  if (op == SP_ENUM_GEN_OP) return sp_enum_gen_each((sp_Enumerator *)v.v.p, blk);
  if (op == SP_ENUM_EWO_OP) {
    /* the memo is the value the walk answers (sp_enum_pairs_ewo); each
       item is the [element, memo] pair a step yields */
    sp_Enumerator *e = (sp_Enumerator *)v.v.p;
    /* an Array's reads the Array at each step (sp_enum_ewo_live) */
    if (e->gen) return sp_enum_gen_each(e, blk);
    sp_RbVal memo = e->gen_result; SP_GC_ROOT_RBVAL(memo);
    sp_PolyArray *items = sp_Enumerator_to_a(e); SP_GC_ROOT(items);
    for (sp_int i = 0; i < items->len; i++) sp_penum_call2(blk, sp_poly_arr_get(items->data[i], 0), memo);
    return memo;
  }
  return sp_poly_enum_proc(((sp_Enumerator *)v.v.p)->source, op, blk);
}
/* sum(init) { } on a boxed Array, Hash or Range: init plus each answer.
   A String Range walks its members; a Float Range raises the TypeError of
   its walk in sp_poly_enum_proc, as sum { } without init does. */
sp_RbVal sp_poly_sum_init_proc_m(sp_RbVal recv, sp_RbVal init, sp_Proc *blk, const sp_PolyModeOps *ops, sp_RbVal (*bsub_add)(sp_RbVal, sp_RbVal));
static inline sp_RbVal sp_poly_sum_init_proc(sp_RbVal recv, sp_RbVal init, sp_Proc *blk) { return sp_poly_sum_init_proc_m(recv, init, blk, sp_poly_mode_ops(), sp_poly_bsub_add); }
/* `new` on a Class value that turns out at run time to be String, Array,
   Hash or Object (`kind` 'S', 'A', 'H', 'O'), with the call's arguments
   boxed: what the constant spelling constructs, boxed. */
static SP_O0_INLINE void sp_dyn_new_arity(sp_int given, sp_int max) {
  sp_arity_check(given, 0, max, NULL);
}
sp_String *sp_string_new_kw(sp_int npos, sp_RbVal src, sp_RbVal opts);
sp_RbVal sp_builtin_class_new(int kind, sp_int argc, const sp_RbVal *av, sp_Proc *blk);
/* `[]` on a Class value that turns out at run time to be Array or Hash
   (`kind` 'A', 'H'), with the call's arguments boxed: what `Array[..]` and
   `Hash[..]` build, boxed. (In the header, not sp_poly_cold.c: the Hash
   stores compare keys through the program's hooks, writable statics the
   generated unit owns, poly-cold-test.) */
sp_RbVal sp_builtin_class_aref(int kind, sp_int argc, const sp_RbVal *av);
/* The class `exception` is sent to as a value: a class of Exception, and
   NoMethodError for any other. A class of the program can come by its name
   alone, from a boxed exception's #class, and takes its id here: the id is
   what the dispatch of its `new` arms on. */
sp_Class sp_exc_class(sp_Class k);
/* The default arm of those dispatches: `cls` (named `cn`) is a builtin
   exception class, constructed as `RuntimeError.new(msg)` is, or a class
   the program cannot construct through a class value. */
sp_RbVal sp_class_value_new_fallback(sp_RbVal cls, const char *cn, sp_int argc, const sp_RbVal *av);
/* UncaughtThrowError.new(tag, value, mesg) on its arguments: CRuby's initialize takes the tag and the value and
   hands the rest to Exception's (2+, then that one's 0..1); the tag and the value its accessors answer, and the
   message the format mesg makes of the tag (the class name where none is given) */
sp_Exception *sp_uncaught_throw_new(sp_int argc, const sp_RbVal *av);
/* ...and with the call's block, which Proc.new and Enumerator.new take */
sp_RbVal sp_class_value_new_fallback_blk(sp_RbVal cls, const char *cn, sp_int argc, const sp_RbVal *av, sp_Proc *blk);
/* A boxed yielder's yield (the step of argc values) and its to_proc, for a
   generator built from a Class value's `new` */
sp_RbVal sp_yielder_yield_v(sp_int argc, const sp_RbVal *av);
sp_RbVal sp_yielder_to_proc(sp_RbVal y);
/* ...and with literal keywords, the Hash of them the last of av */
sp_RbVal sp_class_value_new_fallback_kw(sp_RbVal cls, const char *cn, sp_int argc, const sp_RbVal *av, sp_Proc *blk);
static void sp_proc_call_spread(sp_Proc *p, sp_RbVal arr, int kwpos);
void sp_proc_call_spread_blk(sp_Proc *p, sp_Proc *blk, sp_RbVal arr, int kwpos);
sp_RbVal sp_poly_to_h_val(sp_RbVal v);
sp_RbVal sp_poly_hash_replace(sp_RbVal recv, sp_RbVal src, int keep_default);
sp_RbVal sp_poly_delete_key(sp_RbVal recv, sp_RbVal key);
sp_RbVal sp_poly_delete_at(sp_RbVal v, sp_int i);
/* The walk is compiled once (lib/sp_poly_cold.c). Integer addition depends on
   the program's overflow mode, so sum { } adds through the sp_poly_add of the
   unit that asks. */
sp_RbVal sp_poly_enum_proc_add(sp_RbVal recv, int op, sp_Proc *blk, sp_RbVal (*add)(sp_RbVal, sp_RbVal));
sp_RbVal sp_poly_transform_keys_mapping(sp_RbVal recv, sp_RbVal arg, sp_Proc *blk);

static SP_O0_INLINE sp_RbVal sp_poly_enum_proc(sp_RbVal recv, int op, sp_Proc *blk) {
  return sp_poly_enum_proc_add(recv, op, blk, sp_poly_add);
}
/* The walk of a Struct's members, each read at its turn. select and filter
   keep the member's value once the block has run, as CRuby's do. */
static SP_UNUSED sp_RbVal sp_poly_struct_enum_proc(sp_RbVal recv, int op, sp_Proc *blk) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT(blk);
  sp_RbVal values = sp_poly_struct_values(recv); SP_GC_ROOT_RBVAL(values);
  if (!blk) return sp_poly_enum_proc(values, op, blk);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  sp_PolyArray *keys = sp_PolyArray_new(); SP_GC_ROOT(keys);
  sp_int n = sp_poly_arr_len(values);
  for (sp_int i = 0; i < n; i++) {
    values = sp_poly_struct_values(recv);
    sp_RbVal e = sp_poly_arr_get(values, i); SP_GC_ROOT_RBVAL(e);
    sp_RbVal k = sp_penum_call1(blk, e); SP_GC_ROOT_RBVAL(k);
    if (op == SP_PENUM_MAP) sp_PolyArray_push(out, k);
    else if (op == SP_PENUM_SORT_BY) { sp_PolyArray_push(out, e); sp_PolyArray_push(keys, k); }
    else if (sp_poly_truthy(k) == (op != SP_PENUM_REJECT)) {
      if (op == SP_PENUM_SELECT) { values = sp_poly_struct_values(recv); e = sp_poly_arr_get(values, i); }
      sp_PolyArray_push(out, e);
    }
  }
  return sp_box_poly_array(op == SP_PENUM_SORT_BY ? sp_PolyArray_by_keys_ck(out, keys) : out);
}
/* <proc>.call(*arr): spread a runtime array into the sp_int[16] / boxed
   side-channel ABI. Each element rides the side-channel (a poly parameter reads
   it there) and its unboxed projection fills the sp_int slot (a concrete-typed
   parameter reads that -- a pointer for a heap value, the int otherwise). The
   proc publishes its result through _sp_proc_poly_ret. #2691 */
/* ---- Signal (#2735-#2738, #2749, #2750) ---- */
sp_StrIntHash *sp_signal_list(void);
void sp_sig_c_handler(int no);
/* a delivered trap waits for one of these (lib/sp_cold.c): the compiler's safe
   points poll the flag in a program that traps */
extern volatile int sp_sig_pending_flag;
void sp_sig_run_pending(void);
void sp_sig_after_wait(void);   /* after a child wait stored $? */
void sp_sig_exit_dispatch(void);
sp_RbVal sp_signal_trap(sp_RbVal sig, sp_RbVal handler);
/* Process.kill: send `sig` to one pid; raises the errno family on failure and
   counts 1 on success (the emitter sums per-pid calls). Signal 0 probes. */
sp_int sp_process_kill1(sp_RbVal sig, sp_int pid);
/* SignalException.new(sig) / Interrupt.new(msg?): the message is the SIG-name
   and #signo rides the xkey slot (#2762, #2763). */

/* ENV.delete_if/keep_if/select!/reject!/filter!: the proc judges each
   snapshot pair; `keep` selects which verdict survives (#2832). */
sp_int sp_env_filter_core(sp_Proc *p, int keep);
static SP_O0_INLINE sp_StrStrHash *sp_env_filter_bang(sp_Proc *p, int keep) {
  sp_env_filter_core(p, keep);
  return sp_env_to_h();
}
/* ENV.update/merge!/replace(hash) on a hash of another variant, boxed: a String
   value sets its String key, nil deletes it, and anything else raises CRuby's
   TypeError. The pairs are stored in order, so the ones before a bad pair stay
   set; replace then deletes every variable the hash does not name. */
sp_StrStrHash *sp_env_update_v(sp_RbVal hv, int replace);
/* ENV.update/merge!(hash) { |key, old, new| } -- the block resolves a key that
   is already set; its (stringified) result becomes the value (#2998). */
sp_StrStrHash *sp_env_update_h_blk(sp_StrStrHash *h, sp_Proc *p);
/* ENV.update/merge!(hash) { |key, old, new| } on a hash of another variant,
   boxed, as sp_env_update_v takes it: a key that is already set takes the
   block's answer. CRuby checks the key before it yields and the value after,
   so a value the block replaces need not be a String; the one stored must be
   a String, or nil, which deletes. */
sp_StrStrHash *sp_env_update_v_blk(sp_RbVal hv, sp_Proc *p);
/* reject!/select!/filter!: nil when nothing changed (#2844) */
static SP_O0_INLINE sp_RbVal sp_env_filter_bang_opt(sp_Proc *p, int keep) {
  if (sp_env_filter_core(p, keep) == 0) return sp_box_nil();
  return sp_box_obj(sp_env_to_h(), SP_BUILTIN_STR_STR_HASH);
}
/* A splat of more than 16 values: the callee is handed the true count and
   reads that many arguments, from the sp_int slots or, for a boxed
   parameter, the boxed channel and past its slots the call's wide store
   (sp_proc_arg), so the slots are on the heap for the call's length. 16 of
   each let the 17th argument of a 17-parameter Method read the stack past
   the slots, and a plain proc saw nil from its 17th parameter on. The
   generic bound-Method trampoline still raises its own NoMethodError past
   its legacy 16 slots, and sees the true count to do so. Kept apart so the
   common call pushes no root of its own. */
void sp_proc_call_spread_wide(sp_Proc *p, sp_Proc *blk, sp_RbVal arr, sp_int n, int kwpos);
static SP_O0_INLINE void sp_proc_call_spread(sp_Proc *p, sp_RbVal arr, int kwpos) {
  sp_proc_call_spread_blk(p, NULL, arr, kwpos);
}
/* sp_proc_yield with an argument list whose length is known only at run
   time (a splat, or a `**h` that passes nothing when empty) */
static SP_O0_INLINE void sp_proc_yield_spread(sp_Proc *p, sp_RbVal arr, int kwpos) {
  if (!p) {
    sp_exc_stage_key(sp_box_sym(sp_sym_intern("noreason")));
    sp_raise_cls("LocalJumpError", "no block given (yield)");
  }
  sp_proc_call_spread(p, arr, kwpos);
}
/* Enumerator#size (CRuby's ary2sv-independent size protocol): a materialized
   enumerator reports its snapshot length; a generator reports its stored size --
   calling it (no args) when it is a Proc and publishing through the boxed-return
   channel, else returning the stored value (nil when none was supplied). */
sp_RbVal sp_Enumerator_size(sp_Enumerator *e);

/* Proc#<< / Proc#>> composition. The composed proc captures the two
   operands and, on call, threads its single argument through inner
   then outer: `(f << g).call(x)` == f(g(x)). For `>>` the codegen
   swaps the operands so `(f >> g).call(x)` == g(f(x)). */
typedef struct { sp_Proc *outer; sp_Proc *inner; } sp_ProcCompose;
/* Also marks the capture itself: sp_Proc_scan calls a proc's cap_scan on the
   capture WITHOUT marking it first, so a cap_scan that only walks the fields
   leaves the capture to be swept out from under the proc that holds it. Every
   other cap_scan (generated closures, bound methods, hash procs) opens with
   the same mark; when this one runs as the capture's OWN scan hook the mark
   is already set and the call returns at once. */
void sp_proc_compose_scan(void *p);
sp_int sp_proc_compose_fn(void *cap, sp_int argc, sp_int *args);
sp_Proc *sp_proc_compose(sp_Proc *outer, sp_Proc *inner);
static SP_O0_INLINE void *sp_poly_to_proc_v(sp_RbVal v) { return sp_poly_to_proc(v); }
static SP_O0_INLINE void *sp_proc_compose_v(void *outer, void *inner) {
  return (void *)sp_proc_compose((sp_Proc *)outer, (sp_Proc *)inner);
}
/* Proc#curry: an immutable argument accumulator over an sp_Proc target.
   `proc.curry` makes an empty accumulator; each `[arg]` returns a fresh
   accumulator with `arg` appended; the fully-applied value is realized
   by calling the target with the collected (sp_int) arguments. Spinel
   defers the call to the point of use (sp_curry_to_int), so a partial
   curry behaves as a deferred call rather than auto-invoking at arity. */
/* Realize a full accumulator: call the target with every collected
   argument. The int slots feed a target with scalar-int params, which reads
   them directly; the boxed values go on the side channel, and past its
   slots into the call's wide store, for a poly-param target to read back
   with each arg's real type. A curry of more than 16 arguments takes its
   slots off the heap for the call's length. */
sp_RbVal sp_curry_call_target(sp_Curry *c, sp_Proc *blk);
static SP_O0_INLINE sp_int sp_curry_to_int(sp_Curry *c) {
  if (!c || !c->target) return 0;
  return sp_poly_to_i(sp_curry_call_target(c, NULL));
}
/* Realization for a target whose return is not statically int: the boxed
   result flows through unchanged. */
static SP_O0_INLINE sp_RbVal sp_curry_realize_poly(sp_Curry *c) {
  return sp_curry_call_target(c, NULL);
}

/* `curry.call(a, ...)` where the base proc's arity is NOT statically known --
   the curry arrived through a parameter, a container, an untyped slot. Whether
   this application saturates the curry is then a run-time property of the
   accumulator, so decide it here: apply each argument, realize when the count
   reaches the target's arity, and answer the new curry boxed otherwise. The
   static paths kept answering a Curry for a saturating call, so a method taking
   a curried Proc returned a Proc where CRuby returns the value (#4068). */
/* The most arguments curry(n) may name for a Proc, read off the kinds its
   parameter list carries, as curry_count_max reads a visible definition: its
   req and opt parameters, and one more for any keywords, or -1 (no most)
   where it has a rest or carries no kinds. The kind ids are the generated
   program's. */
sp_int sp_proc_curry_max(sp_Proc *p, sp_sym req_id, sp_sym opt_id, sp_sym rest_id,
                                sp_sym key_id, sp_sym keyreq_id, sp_sym keyrest_id);
/* Proc#curry with a count that arrives BOXED (an untyped slot, a container
   read): nil is no count, everything else converts through the Integer
   argument protocol -- CRuby's to_int, the user-object bridge and its exact
   TypeErrors included. */
static SP_O0_INLINE sp_Curry *sp_curry_new_v(sp_Proc *p, sp_RbVal n, sp_int max) {
  if (n.tag == SP_TAG_NIL)
    return sp_curry_new(p);
  return sp_curry_new_n(p, sp_poly_arg_int_chk(n), max);
}
/* the accumulator carries its own completion count -- curry(n)'s n, else
   the target's required count, stamped at creation */
static SP_O0_INLINE sp_RbVal sp_curry_settle(sp_Curry *c, sp_Proc *blk) {
  if (c->nargs >= c->arity) return sp_curry_call_target(c, blk);
  return sp_box_obj((void *)c, SP_BUILTIN_CURRY);
}
static SP_O0_INLINE sp_RbVal sp_curry_call_poly(sp_Curry *c, sp_int argc, const sp_RbVal *args) {
  if (!c) return sp_box_nil();
  SP_GC_ROOT(c);
  for (sp_int i = 0; i < argc; i++) c = sp_curry_apply(c, args[i]);
  return sp_curry_settle(c, NULL);
}
/* The same with the call's block, which the application that completes the
   arguments hands the base */
static SP_O0_INLINE sp_RbVal sp_curry_call_poly_blk(sp_Curry *c, sp_int argc, const sp_RbVal *args, sp_Proc *blk) {
  if (!c) return sp_box_nil();
  SP_GC_ROOT(c); SP_GC_ROOT(blk);
  for (sp_int i = 0; i < argc; i++) c = sp_curry_apply(c, args[i]);
  return sp_curry_settle(c, blk);
}
/* The same over the arguments a call with a splat gathered; blk is NULL
   where it has no block */
static SP_O0_INLINE sp_RbVal sp_curry_call_ary(sp_Curry *c, sp_PolyArray *args, sp_Proc *blk) {
  if (!c) return sp_box_nil();
  SP_GC_ROOT(blk);
  c = sp_curry_apply_ary(c, args);
  SP_GC_ROOT(c);
  return sp_curry_settle(c, blk);
}
/* The same over the call that entered: its n boxed arguments on the side
   channel, and past its slots in the call's wide store. */
static SP_O0_INLINE sp_RbVal sp_curry_call_channel(sp_Curry *c, sp_int n, sp_Proc *blk) {
  if (!c) return sp_box_nil();
  SP_GC_ROOT(c); SP_GC_ROOT(blk);
  for (sp_int i = 0; i < n; i++) c = sp_curry_apply(c, sp_proc_arg(i));
  return sp_curry_settle(c, blk);
}

/* Proc#>> / #<< over a curried Proc: composition threads sp_Proc values, and a
   curry is an argument accumulator rather than one. Wrap it in a Proc whose
   trampoline applies the call's arguments and realizes the result, so a curry
   composes exactly like the proc it stands for (#3864). */
sp_int sp_curry_proc_fn(void *cap, sp_int argc, sp_int *args);
/* sp_Proc_scan calls cap_scan WITHOUT marking the capture first, so this hook
   marks the curry itself before walking it (see sp_proc_compose_scan). */
void sp_curry_proc_scan(void *p);
static SP_O0_INLINE sp_Proc *sp_curry_to_proc(sp_Curry *cy) {
  if (!cy) return NULL;
  SP_GC_ROOT(cy);
  return sp_proc_new_meta((void *)sp_curry_proc_fn, cy, sp_curry_proc_scan, -1,
                          cy->target ? cy->target->lambda_p : TRUE, 1, NULL, NULL);
}

/* The Method a Method#to_proc lambda wraps, when its bind site synthesized
   a thunk for it; NULL for any other Proc. The lambda's own trampoline binds
   each argument from the raw register the site laundered, by the type the
   program's visible calls gave the parameter, which a boxed call site cannot
   vouch for: a String handed to an Integer parameter was read as its
   pointer's bits. The thunk reads the boxed side channel the site publishes
   and checks each argument's kind, as for the Method itself read out of the
   same slot. */
static SP_INLINE sp_BoundMethod *sp_method_proc_thunk_of(sp_Proc *p) {
  if (!p || p->cap_scan != sp_method_proc_scan || !p->cap) return NULL;
  sp_BoundMethod *m = (sp_BoundMethod *)p->cap;
  return m->fn && m->thunk && !m->unbound ? m : NULL;
}
/* Call a boxed callable. A Proc runs; a curried Proc (which a poly slot now
   carries, #3885) takes the arguments and realizes once it has them, the way
   the typed `curry[x]` path does. */
/* kwpos: what the call site's trailing argument is, for a Proc's keyword
   parameters (_sp_proc_kwpos); 0 when the caller does not say */
static SP_O0_INLINE sp_RbVal sp_poly_callable_call_kw(sp_RbVal v, sp_int n, const sp_int *args, int kwpos) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_CURRY)
    return sp_curry_call_channel((sp_Curry *)v.v.p, n, NULL);
  /* A bound Method that fell through a call arm's own gate still has the
     generic trampoline, whose poly-ABI and legacy gates read the published
     boxed side-channel -- a typed-array adapter or an int-parameter target
     promote left un-widened rides its stamped legacy ABI here, where the
     call site's static classification could only see boxed operands. The
     trampoline raises the NoMethodError itself for a target neither stamp
     accepts. */
  /* (a call of more than 16 arguments hands on the site's own slots, one
     for each: 16 copied left the 17th past them, or dropped) */
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_METHOD) {
    sp_int slots_s[16], *slots = n > 16 ? (sp_int *)args : slots_s;
    for (sp_int i = 0; i < n && i < 16; i++) slots[i] = args[i];
    _sp_proc_blk = NULL;
    sp_method_proc_tramp((void *)v.v.p, n, slots);
    return _sp_proc_poly_ret;
  }
  /* anything else that is not a Proc is CRuby's NoMethodError -- the raw
     cast below read a boxed Integer as a proc pointer and crashed (a
     realized curry applied once more used to reach it) */
  if (v.tag != SP_TAG_OBJ || !v.v.p || v.cls_id != SP_BUILTIN_PROC)
    sp_raise_cls("NoMethodError", sp_nomethod_msg("call", v));
  sp_int slots_s[16], *slots = n > 16 ? (sp_int *)args : slots_s;
  for (sp_int i = 0; i < n && i < 16; i++) slots[i] = args[i];
  _sp_proc_kwpos = kwpos;
  sp_BoundMethod *mt = sp_method_proc_thunk_of((sp_Proc *)v.v.p);
  if (mt) {
    _sp_proc_blk = NULL;
    ((sp_int (*)(void *, sp_int, sp_int *))(uintptr_t)mt->thunk)((void *)mt, n, slots);
  }
  else sp_proc_call((sp_Proc *)v.v.p, n, slots);
  return _sp_proc_poly_ret;
}
static SP_O0_INLINE sp_RbVal sp_poly_callable_call(sp_RbVal v, sp_int n, const sp_int *args) {
  return sp_poly_callable_call_kw(v, n, args, 0);
}
/* Proc#===, Method#=== of boxed values: the call with the one argument */
static sp_RbVal sp_poly_case_eq_callable(sp_RbVal pat, sp_RbVal e) {
  sp_int a[16] = {0};
  a[0] = (e.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)e.v.p : sp_poly_slot_arg(e);
  _sp_proc_poly_args[0] = e;
  _sp_proc_poly_ret = sp_box_nil();
  return sp_poly_callable_call(pat, 1, a);
}

/* Enter a bound Method's trampoline with the call's keyword flag (kwpos,
   as for a proc: 2 the trailing argument is keywords, 1 a positional) and
   block. Only the Method's thunk reads them, and it takes both off their
   channels first thing (emit_method_tramp_fn); the stamped lanes never
   look. So they are set only when sp_method_proc_tramp is about to take
   the thunk, and cleared otherwise: a flag or block set for a lane that
   does not consume it stayed behind -- through a raise, too -- for the next
   body entered without one of its own. */
static SP_O0_INLINE void sp_bm_enter(sp_BoundMethod *m, sp_int n, sp_int *slots, int kwpos, sp_Proc *blk) {
  int thunk = m && m->fn && m->thunk && !m->unbound;
  _sp_proc_kwpos = thunk ? kwpos : 0;
  _sp_proc_blk = thunk ? blk : NULL;
  sp_method_proc_tramp((void *)m, n, slots);
}
/* A boxed callable called with a block (`slot.call(x) { }`): a bound
   Method enters its thunk with the block, a Proc takes it on the block
   channel as sp_proc_call_blk hands it, and a curried Proc takes it only
   when the application reaches its required argument count. */
static sp_RbVal sp_poly_callable_call_blk(sp_RbVal v, sp_int n, const sp_int *args, int kwpos, sp_Proc *blk) SP_UNUSED;
static SP_O0_INLINE sp_RbVal sp_poly_callable_call_blk(sp_RbVal v, sp_int n, const sp_int *args, int kwpos, sp_Proc *blk) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_CURRY)
    return sp_curry_call_channel((sp_Curry *)v.v.p, n, blk);
  if (v.tag == SP_TAG_OBJ && v.v.p && (v.cls_id == SP_BUILTIN_METHOD || v.cls_id == SP_BUILTIN_PROC)) {
    sp_int slots_s[16], *slots = n > 16 ? (sp_int *)args : slots_s;
    for (sp_int i = 0; i < n && i < 16; i++) slots[i] = args[i];
    if (v.cls_id == SP_BUILTIN_METHOD) sp_bm_enter((sp_BoundMethod *)v.v.p, n, slots, kwpos, blk);
    else if (sp_method_proc_thunk_of((sp_Proc *)v.v.p))
      sp_bm_enter(sp_method_proc_thunk_of((sp_Proc *)v.v.p), n, slots, kwpos, blk);
    else { _sp_proc_kwpos = kwpos; sp_proc_call_blk((sp_Proc *)v.v.p, blk, n, slots); }
    return _sp_proc_poly_ret;
  }
  return sp_poly_callable_call_kw(v, n, args, kwpos);
}
/* sp_bm_call_boxed for a site that says what its trailing argument is: a
   Method call of plain positionals passes a Hash as a positional, which the
   thunk, told nothing, took as keywords past the required count. */
static SP_O0_INLINE sp_RbVal sp_bm_call_boxed_kw(sp_BoundMethod *m, sp_int n, int kwpos) {
  sp_int slots[16];
  for (sp_int i = 0; i < n && i < 16; i++) slots[i] = _sp_proc_poly_args[i].v.i;
  sp_bm_enter(m, n < 16 ? n : 16, slots, kwpos, NULL);
  return _sp_proc_poly_ret;
}
/* Call a bound Method with a dynamic argument list, as the site laid it
   out: every positional, each splat spread, the keywords last (kwpos says
   whether the trailing element is keywords, as for a proc), and the block.
   The generic trampoline picks the lane; the Method's thunk binds the list
   by the target's parameters -- a rest and its posts, omitted optionals,
   the keywords, `**nil`'s refusal, the `&blk` -- which the stamped fixed
   casts cannot. A Method whose target the site cannot name (a local
   written to more than one method, one read out of a slot) is called this
   way whenever the call has more than plain positionals. */
sp_RbVal sp_bm_call_spread(sp_BoundMethod *m, sp_Proc *blk, sp_RbVal arr, int kwpos);
/* Call a boxed callable with a dynamic (spread) argument list. Unlike the
   fixed-arity sp_poly_callable_call this cannot be selected at the call site
   by a stamped signature: the value may be a Proc, a Curry, or a bound Method,
   and a bound Method in particular was read as an sp_Proc and segfaulted
   (#4395). Dispatch on the value's class, building the raw sp_int slots from
   the boxed array (pointers laundered, values through sp_poly_to_i) for a
   Method and applying the boxed elements through the accumulator for a Curry.
   A Method with more than 16 arguments has no slot to land in and declines --
   the trampoline's own `argc > 16` guard never sees the overlong count if this
   helper clamps first. */
sp_RbVal sp_poly_callable_spread_blk(sp_RbVal v, sp_RbVal arr, int kwpos, sp_Proc *blk);

static SP_O0_INLINE sp_RbVal sp_poly_callable_spread(sp_RbVal v, sp_RbVal arr, int kwpos) {
  return sp_poly_callable_spread_blk(v, arr, kwpos, NULL);
}

/* Fiber.new(&x) / Thread.new(&x): x lives in the fiber (user_data, one
   sp_RbVal cell), read once when the fiber was made. The body calls it with
   what the first resume passed; pass_argc says how many (-1: not known). */
void sp_fiber_callable_body(sp_Fiber *f);
sp_Fiber *sp_Fiber_new_callable(sp_RbVal callable);

/* Fiber#storage and #storage= work only on the running fiber (CRuby). */
static SP_O0_INLINE void sp_fiber_storage_own(sp_Fiber *f) {
  if (f != sp_fiber_current)
    sp_raise_cls("ArgumentError", "Fiber storage can only be accessed from the Fiber it belongs to");
}
/* Preserve the typed callback's receiver layout as well as its defaults. */
sp_RbVal sp_fiber_storage_copy_hash(sp_RbVal v);
static const sp_FiberStorageHashOps sp_fiber_storage_hash_ops = {
  sp_fiber_storage_copy_hash, sp_poly_get_sym, sp_poly_set_sym, sp_poly_delete_key
};
/* Fiber#storage: a copy of the store as a Hash, or nil when there is none */
sp_RbVal sp_Fiber_storage_hash(sp_Fiber *f);
/* Fiber.new(storage:) and #storage=: the store becomes the Hash's entries,
   or empty for nil. Every key must be a Symbol; nothing changes otherwise. */
void sp_Fiber_storage_replace(sp_Fiber *f, sp_RbVal v);
/* Fiber#storage=: the running fiber only */
static SP_O0_INLINE void sp_Fiber_storage_assign(sp_Fiber *f, sp_RbVal v) {
  sp_fiber_storage_own(f);
  sp_Fiber_storage_replace(f, v);
}
/* Fiber.new(storage: x): true keeps the copy of the parent's it was made with */
static SP_O0_INLINE sp_Fiber *sp_Fiber_with_storage(sp_Fiber *f, sp_RbVal v) {
  if (!(v.tag == SP_TAG_BOOL && v.v.i)) sp_Fiber_storage_replace(f, v);
  return f;
}
/* A prepended Fiber#initialize's `super(**opts)` (#9384): the keywords
   Fiber.new takes, applied to the fiber already made from the block; any
   other raises CRuby's `unknown keyword: :k` */
void sp_Fiber_init_opts(sp_Fiber *f, sp_RbVal kw);

/* Hash#to_proc cap-scan: the proc's `cap` field IS the source hash
   (a single GC pointer), so marking it keeps the hash alive for the
   proc's lifetime. The per-variant lookup fn is emitted by codegen
   alongside the hash type it closes over. */
void sp_hashproc_cap_scan(void *p);

/* Random instance methods + Kernel#srand moved to lib/sp_random.c
   (see sp_random.h for the sp_Random type and prototypes). */

/* StringIO is a native-bound spin package (packages/stringio). */

/* (the unused sp_Val lambda-closure runtime was removed: it was dead code   and its `sp_Val` typedef collided with a user class named Val -- issue #1774) */


/* Bigint (linked from sp_bigint.o) */
typedef struct sp_Bigint sp_Bigint;
sp_Bigint *sp_bigint_new_int(int64_t v);
sp_Bigint *sp_bigint_new_str(const char *s, int base);
sp_Bigint *sp_bigint_add(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_sub(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_mul(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_gcd(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_lcm(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_div(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_mod(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_remainder(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_powmod(sp_Bigint *base, sp_int exp, sp_Bigint *mod);
sp_Bigint *sp_bigint_powmod_big(sp_Bigint *base, sp_Bigint *exp, sp_Bigint *mod);
sp_Bigint *sp_bigint_pow(sp_Bigint *base, int64_t exp);
sp_Bigint *sp_bigint_round_prec(sp_Bigint *b, int64_t ndigits, int mode);
int sp_bigint_cmp(sp_Bigint *a, sp_Bigint *b);
int64_t sp_bigint_to_int(sp_Bigint *b);
const char *sp_bigint_to_s(sp_Bigint *b);
void sp_bigint_free(sp_Bigint *b);

/* Bitwise ops on bigint operands. Used by --int-overflow=promote
   mode where all int slots widen to sp_Bigint *. Implemented via
   int64 round-trip: bigint values produced by promotion are
   almost always derived from small ints (counters, masks, bit-
   width-sized values <= 64 bits), so the int64 path preserves
   the full Ruby-side semantics for any value that fits. Values
   exceeding int64 lose precision through these helpers -- those
   are extremely rare in practice (Ruby bitops on integers >
   2^63), and proper mpz_and / mpz_or / mpz_xor support can be
   added later in lib/sp_bigint.c if a real workload needs it. */
sp_Bigint *sp_bigint_and(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_or(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_xor(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_shl(sp_Bigint *a, int64_t n);
sp_Bigint *sp_bigint_shr(sp_Bigint *a, int64_t n);
sp_Bigint *sp_bigint_not(sp_Bigint *a);


/* Bigint (linked from libspinel_rt.a) */
typedef struct sp_Bigint sp_Bigint;
sp_Bigint *sp_bigint_new_int(int64_t v);
sp_Bigint *sp_bigint_new_str(const char *s, int base);
/* Bignum == Float, exactly. A double carrying an integral value is turned
   into the bignum it names -- "%.0f" prints every finite double's integral
   value exactly -- so `1.0e100 == 10 ** 100` answers false the way CRuby's
   own exact comparison does, rather than true from a lossy double round-trip.
   Ordering is exact too (sp_bigint_cmp_f below). */
static SP_O0_INLINE int sp_bigint_eq_f(sp_Bigint *a, double d) {
  if (!isfinite(d) || d != floor(d)) return 0;   /* inf/nan/fraction is no integer */
  SP_GC_ROOT(a);
  char buf[400];
  snprintf(buf, sizeof buf, "%.0f", d);
  sp_Bigint *bd = sp_bigint_new_str(buf, 10);
  return bd && a && sp_bigint_cmp(a, bd) == 0;
}
/* Bignum <=> Float, exactly, as mruby's mrb_bint_cmp does: -1, 0 or 1, and 2
   for a NaN, which orders nothing. An infinity is decided by its sign;
   otherwise the Float's integer part, which trunc() takes exactly, is
   compared as an integer, and its fraction breaks a tie. Compared as doubles,
   every bignum within half an ulp of the Float came out equal to it:
   `2**64 + 1 > 2.0**64` answered false. */
int sp_bigint_cmp_f(sp_Bigint *a, sp_float d);
sp_Bigint *sp_bigint_add(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_sub(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_mul(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_gcd(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_lcm(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_div(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_mod(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_remainder(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_powmod(sp_Bigint *base, sp_int exp, sp_Bigint *mod);
sp_Bigint *sp_bigint_powmod_big(sp_Bigint *base, sp_Bigint *exp, sp_Bigint *mod);
sp_Bigint *sp_bigint_pow(sp_Bigint *base, int64_t exp);
sp_Bigint *sp_bigint_round_prec(sp_Bigint *b, int64_t ndigits, int mode);
int sp_bigint_cmp(sp_Bigint *a, sp_Bigint *b);
int64_t sp_bigint_to_int(sp_Bigint *b);
const char *sp_bigint_to_s(sp_Bigint *b);
void sp_bigint_free(sp_Bigint *b);
sp_Bigint *sp_bigint_and(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_or(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_xor(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_shl(sp_Bigint *a, int64_t n);
sp_Bigint *sp_bigint_shr(sp_Bigint *a, int64_t n);
sp_Bigint *sp_bigint_not(sp_Bigint *a);

/* ---- Pack / Unpack (linked from sp_pack.o) ----
   Implementation lives in libspinel_rt.a; the entry points
   below call into the static GC helpers in this header via the
   sp_ext_* shims defined further down. */
const char *sp_IntArray_pack(sp_IntArray *arr, const char *fmt);
const char *sp_FloatArray_pack(sp_FloatArray *arr, const char *fmt);
const char *sp_PolyArray_pack(sp_PolyArray *arr, const char *fmt);
const char *sp_PolyArray_pack_buffer(sp_PolyArray *arr, const char *fmt, const char *initial);
const char *sp_StrArray_pack(sp_StrArray *arr, const char *fmt);
sp_PolyArray *sp_str_unpack(const char *str, const char *fmt);
sp_PolyArray *sp_str_unpack_off(const char *str, const char *fmt, sp_int byteoff);
sp_RbVal sp_str_unpack1(const char *str, const char *fmt);
sp_RbVal sp_str_unpack1_off(const char *str, const char *fmt, sp_int byteoff);
sp_IntArray *sp_str_unpack_ints(const char *str, const char *fmt);

/* Does a pack format address bytes it did not write? `@` moves the cursor
   to an offset from the buffer's start and `X` backs it up, so with a buffer
   they can reach the bytes already in it; every other directive only
   appends. A `@` or `X` inside a `#` comment is counted too, which only
   sends that format the longer way. */
static inline int sp_pack_fmt_seeks(const char *fmt) {
  for (const char *p = fmt; *p; p++) if (*p == '@' || *p == 'X') return 1;
  return 0;
}

/* The keyword form starts its cursor after the buffer's existing bytes.
   A nil buffer asks for a fresh String; every other buffer must be a String. */
sp_RbVal sp_poly_pack_buffer(sp_RbVal recv, sp_RbVal format, sp_RbVal buffer);

/* Array#pack on a poly (nullable-array) receiver: dispatch on the runtime tag.
   A nil/non-array recv packs to the empty string. */
const char *sp_poly_pack(sp_RbVal recv, const char *fmt);

/* StringScanner is a native-bound spin package (packages/strscan). */

/* The sp_ext_* shim wrappers are gone: string/object allocation, sp_box_*, and
   sp_PolyArray now live in the shared headers (sp_alloc.h / sp_gc.h), so lib C
   files (sp_pack.c, sp_strscan.c, sp_marshal.c, ...) allocate directly. */

/* A generated TU that contains no poly-renderable value defines
   SP_TU_NO_POLY_RENDER and omits the symbol runtime and the class-name table.
   The header's render helpers still reference sp_sym_to_s / sp_class_to_s
   syntactically (they are unreachable in such a program), and GCC warns on a
   referenced-but-undefined static even when the referring function is dead --
   so supply inert fallbacks that the optimizer prunes with everything else.
   An --ext-init kernel declares the four with external linkage (a host TU
   resolves them to the kernel), so its fallbacks are the kernel's
   definitions, not statics; a host TU takes the kernel's. */
#if defined(SP_TU_NO_POLY_RENDER) && !defined(SPINEL_EXT_HOST)
#ifdef SPINEL_EXT_KERNEL
#define SP_NO_POLY_FALLBACK
#else
#define SP_NO_POLY_FALLBACK static
#endif
SP_NO_POLY_FALLBACK const char *sp_sym_to_s(sp_sym id) { (void)id; return sp_str_empty; }
SP_NO_POLY_FALLBACK const char *sp_class_to_s(sp_Class c) { return c.name ? c.name : sp_str_empty; }
SP_NO_POLY_FALLBACK sp_sym sp_sym_intern(const char *s) { (void)s; return (sp_sym)0; }
SP_NO_POLY_FALLBACK sp_sym sp_sym_intern_n(const char *s, size_t n) { (void)s; (void)n; return (sp_sym)0; }
#undef SP_NO_POLY_FALLBACK
#endif

/* One representation (string-one-repr-design.md): under the mode a String
   slot is the handle and a builtin's answer is bytes, and an emitter does
   not always know which face an expression has (an element read answers
   the handle, a fresh String bytes). The C compiler does: these resolve the
   face on the expression's type, so the generated C names one conversion
   and gets the right one. A handle asked for as a handle is itself, which
   keeps its identity; bytes asked for as a handle get a new one (a frozen
   literal its own site's). The runtime's own files do not see these (they
   spell the element macros of sp_types.h); the generated TU does. */
/* Bytes asked for as a handle are most often a String just made (an
   interpolation, a builtin's answer, marker 0xfe): its handle is the one it
   was born in, which the slot adopts here, ahead of sp_String_new_shared's
   other cases; at -Oz that call and the adoption were not inlined, and an
   interpolated String paid both calls (#10651) */
static SP_O0_INLINE SP_ALWAYS_INLINE inline sp_String *sp_strface_h_bytes(const char *s) {
  if (s && ((const unsigned char *)s)[-1] == SP_STR_MARKER_HEAP) {
    sp_str_hdr *h = ((sp_str_hdr *)(void *)(s - 1)) - 1;
    sp_String *o = (sp_String *)(void *)h->next;
    if (o && (const char *)(o + 1) == (const char *)h) {
      o->len = (int64_t)h->len;
      o->binary = (h->size & SP_STR_SIZE_BINARY) != 0;
#ifdef SP_THREADS
      SP_ATOMIC_FENCE(__ATOMIC_RELEASE);
#endif
      ((unsigned char *)s)[-1] = SP_STR_MARKER_PAYLOAD;
      return o;
    }
  }
  return sp_String_new_shared(s);
}
/* Handle-face String#+ against a C byte operand: preserves nil-receiver
   NoMethodError, nil-operand TypeError, and O(1) 0xfe handle adoption (#11391). */
static SP_ALWAYS_INLINE inline sp_String *sp_String_plus_cstr(sp_String *a, const char *b) {
  return sp_strface_h_bytes(sp_str_plus(sp_strbuf_read(a), b));
}
/* bytes held across a block that are a live payload's (a view a bound read
   answered, marker 0xfd, of a handle that is not frozen) are copied: the
   handle can change under the hold (`s.concat(s, s)` reads s after the first
   append grew it) */
static inline const char *sp_strface_bc_bytes(const char *s) {
  if (s && ((const unsigned char *)s)[-1] == SP_STR_MARKER_PAYLOAD && !sp_str_is_frozen_val(s)) return sp_str_concat(s, (&("\xff")[1]));
  return s;
}
static inline sp_RbVal sp_strface_box_h(sp_String *h) { return h ? sp_box_obj(h, SP_BUILTIN_STRBUF) : sp_box_nil(); }
static inline sp_String *sp_strface_h_box(sp_RbVal v) { return sp_poly_nil_p(v) ? NULL : sp_poly_as_strbuf(v); }
/* A mutator whose receiver is no variable (`String(a[0]) << "!"`): when
   the receiver's bytes are a live payload's view the String is the
   payload's owner, which takes the new bytes, and the answer is its view
   (the receiver, as CRuby's mutator answers); other bytes were a String no
   one holds, and the new bytes are the answer (emit_str_mut_writeback) */
static inline const char *sp_strface_write_through(const char *recv, const char *nb) {
  if (recv && nb && ((const unsigned char *)recv)[-1] == SP_STR_MARKER_PAYLOAD) {
    sp_String *o = (sp_String *)(void *)((sp_str_hdr *)sp_fd_base(recv))->next;
    if (o) { SP_GC_ROOT_STR(nb); sp_String_set_bin_enc(o, nb); return o->data; }
  }
  return nb;
}

sp_Time sp_timev_add_sub_unit(sp_Time t, sp_RbVal sub, int64_t per);   /* t + sub / per seconds, exactly */
static SP_O0_INLINE SP_UNUSED sp_Time *sp_time_add_sub_unit(const sp_Time *t, sp_RbVal sub, int64_t per) {
  return sp_time_ref(sp_timev_add_sub_unit(*t, sub, per));
}
static SP_O0_INLINE SP_UNUSED sp_Time *sp_time_add_r(const sp_Time *t, sp_Rational offset) {
  return sp_time_ref(sp_timev_add_rat(*t, (int64_t)offset.num, (int64_t)offset.den, 0));   /* exact, below the nanosecond too */
}

static SP_O0_INLINE SP_UNUSED sp_Time *sp_time_add_boxed(sp_Time *t, sp_RbVal offset) {
  if (sp_poly_is_rational(offset)) return sp_time_add_r(t, sp_poly_as_rational(offset));
  SP_GC_ROOT_RBVAL(offset);
  sp_RbVal boxed = sp_box_time(t);
  return sp_poly_as_time_chk(sp_poly_add(boxed, offset));
}

static SP_O0_INLINE SP_UNUSED sp_mutex *sp_monitor_check(sp_mutex *m, const char *name) {
  if (m && m->reentrant) return m;
  sp_raise_nomethod(sp_nomethod_msg(name, sp_box_nullable_obj(m, SP_BUILTIN_MUTEX)));
  return NULL;
}

static SP_O0_INLINE SP_UNUSED sp_bool sp_poly_mutex_mon_owned(sp_RbVal value) {
  return sp_Mutex_owned(sp_monitor_check(sp_poly_as_mutex(value, "mon_owned?"), "mon_owned?"));
}

sp_StrPolyHash *sp_StrPolyHash_from_poly_hash(sp_PolyPolyHash *src);

#define SP_LIT_INT(v) { SP_TAG_INT, 0, { .i = (v) } }
#define SP_LIT_FLT(v) { SP_TAG_FLT, 0, { .f = (v) } }
#define SP_LIT_BOOL(v) { SP_TAG_BOOL, 0, { .i = (v) } }
#define SP_LIT_SYM(v) { SP_TAG_SYM, 0, { .i = (sp_int)(v) } }
#define SP_LIT_NIL { SP_TAG_NIL, 0, { .i = 0 } }
#define SP_LIT_STR(hd) { SP_TAG_OBJ, SP_BUILTIN_STRBUF, { .p = (hd) } }
#define SP_LIT_ARRAY(n) { SP_TAG_OBJ, SP_BUILTIN_POLY_ARRAY, { .i = (n) } }
#define SP_LIT_HASH(n) { SP_TAG_OBJ, 0, { .i = (n) } }
static sp_PolyArray *sp_lit_build_array(const sp_RbVal *t, sp_int *at, sp_int n);
static SP_O0_INLINE sp_RbVal sp_lit_build(const sp_RbVal *t, sp_int *at) {
  sp_RbVal v = t[(*at)++];
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY)
    return sp_box_nullable_obj(sp_lit_build_array(t, at, v.v.i), SP_BUILTIN_POLY_ARRAY);
  return v;
}
static SP_O0_INLINE sp_PolyArray *sp_lit_build_array(const sp_RbVal *t, sp_int *at, sp_int n) {
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  for (sp_int i = 0; i < n; i++) { sp_RbVal e = sp_lit_build(t, at); sp_PolyArray_push(a, e); }
  return a;
}
static SP_O0_INLINE SP_UNUSED sp_PolyArray *sp_lit_poly_array(const sp_RbVal *t) {
  sp_int at = 1;
  return sp_lit_build_array(t, &at, t[0].v.i);
}
sp_PolyPolyHash *sp_lit_poly_hash(const sp_RbVal *t);

#endif /* SP_RUNTIME_H */
