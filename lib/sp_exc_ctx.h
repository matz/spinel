#ifndef SP_EXC_CTX_H
#define SP_EXC_CTX_H
/* sp_exc_ctx.h -- the per-fiber exception/catch handler context (#1474) and
 * the proc-return home node whose chain it carries.
 *
 * Types only, plus the three context operations that touch nothing else
 * (sp_exc_ctx_new/free/mark, lib/sp_exc.c). The handler stacks themselves are
 * defined in lib/sp_exc.c and declared in spinel_rt.h. */
#include "sp_setjmp.h"
#include "sp_types.h"   /* sp_int */
#include "sp_gc.h"      /* sp_RbVal */
#include "sp_inspect.h" /* sp_poly_recur_frame */
#ifdef SP_CEXT
#include "sp_cext.h"
#endif

/* Depth of the begin/rescue/ensure handler stack and of the catch/throw
   stack. The stacks themselves are defined in lib/sp_exc.c, so the depth is
   the one the runtime archive was built with: -DSP_EXC_STACK_MAX=<n> (or
   SP_CATCH_STACK_MAX) goes to the archive's build, and a program compiled
   with another value fails to link (sp_exc_stacks_<exc>_<catch>). */
#ifndef SP_EXC_STACK_MAX
#define SP_EXC_STACK_MAX 1024
#endif
#ifndef SP_CATCH_STACK_MAX
#define SP_CATCH_STACK_MAX 1024
#endif
#define SP_EXC_DEPTHS_SYM_(e, c) sp_exc_stacks_##e##_##c
#define SP_EXC_DEPTHS_SYM(e, c) SP_EXC_DEPTHS_SYM_(e, c)
extern const int SP_EXC_DEPTHS_SYM(SP_EXC_STACK_MAX, SP_CATCH_STACK_MAX);
/* What an ensure body runs for while the unwind it interrupts is held */
enum { SP_UNWIND_NONE, SP_UNWIND_PROCRET, SP_UNWIND_THROW, SP_UNWIND_BREAK, SP_UNWIND_EXIT,
       SP_UNWIND_WALK /* a throw that leaves the fiber of an Enumerator's walk (sp_throw) */ };

/* A non-lambda proc's home method: a node on that method's C stack, linked
   onto the per-fiber chain sp_proc_ret_head (see the proc-return machinery in
   spinel_rt.h). */
typedef struct sp_proc_home {
  jmp_buf jb;                 /* the home method's setjmp target (on its C stack) */
  sp_RbVal val;               /* the in-flight return value (nil until delivered) */
  int exc_top;                /* sp_exc_top at the method's entry */
  int catch_top;              /* sp_catch_top at the method's entry */
  int brk_top;                /* sp_brk_top at the method's entry: the break scopes a
                                 return longjmps past are dropped at the landing */
  int recur_mark;             /* walk-path depth at the method's entry (see sp_poly_recur_mark) */
  void *re_top;               /* the $~ frame live at the method's entry (sp_re_frame_top) */
  sp_int id;                 /* fresh id captured by the home's returning procs */
  struct sp_proc_home *prev;  /* enclosing home, forming the per-fiber chain */
} sp_proc_home;

/* An ensure can run another transfer to the same destination. Keep the
   suspended break or return value in the ensure's own rooted stack slot. */
typedef struct {
  int kind, target, exc_top;
  sp_proc_home *home;
  sp_RbVal value;
} sp_unwind_state;

sp_unwind_state sp_unwind_pause(void);
void sp_unwind_restore(const sp_unwind_state *state);
#ifdef SP_CEXT
/* the same with the value its target's slot holds */
void sp_unwind_restore_jump(const sp_cext_jump *jump);
#endif

/* Per-frame snapshots stored contiguously in sp_exc_ctx_t so each handler
   stack grows and frees with a single allocation instead of parallel arrays. */
typedef struct {
  jmp_buf jb;
  const char *msg;
  const char *cls;
  void *obj;
  int recur_mark;                    /* walk-path depth (sp_poly_recur_mark) */
  int root_mark;                     /* GC-root watermark (sp_exc_rootmark) */
  int rescue_mark;                   /* rescue-stack watermark (sp_rescue_mark) */
#ifdef SP_CEXT
  sp_cext_arena_mark cext_mark;      /* C-ext arena mark (sp_exc_cextmark) */
#endif
} sp_exc_saved_frame;

typedef struct {
  jmp_buf jb;
  const char *tag;
  sp_RbVal val;
  int exc_top;
  int recur_mark;                    /* walk-path depth (sp_catch_recur_mark) */
  int root_mark;                     /* GC-root watermark (sp_catch_rootmark) */
  int brk_top;                       /* break scopes at catch entry */
  unsigned char tag_kind;
} sp_catch_saved_frame;

typedef struct {
  jmp_buf jb;
  sp_RbVal val;
  sp_int serial;
  int exc_top;
  int recur_mark;                    /* walk-path depth (sp_brk_recur_mark) */
  void *re_top;                      /* $~ frame live at entry (sp_brk_re_top) */
} sp_brk_saved_frame;

/* The live prefix of every handler array, saved into the outgoing fiber's
   context and loaded from the incoming one's at each switch. The GC-root and
   rescue-stack watermarks travel in each saved frame: without travelling with
   the context a green thread that parked inside a begin and resumed after
   another fiber's arm sat at the same index restored the OTHER fiber's
   watermark, leaving a raise's dead root on the list (#4546). */
typedef struct sp_exc_ctx {
#ifdef SP_CEXT
  sp_cext_arena_context cext_arena;
#endif
  sp_exc_saved_frame *ef;   int en, ecap;
  sp_catch_saved_frame *cf; int cn, ccap;
  sp_brk_saved_frame *bf;   int bn, bcap;  /* break scopes */
  sp_proc_home *prhead;  /* this fiber's proc-return chain head (nodes on its C stack) */
  int uk, ut, ue; sp_proc_home *uh;  /* transient unwind state (in flight only while running ensures) */
  void **shand; int rn, rcap;        /* sp_exc_handling prefix [0..sp_rescue_sp) */
  int hooked;                        /* sp_at_exit_inherited */
  void *pcause;                      /* sp_pending_cause */
  void *icause;                      /* sp_inflight_cause: the exception an ensure body runs for */
  int mmw;                           /* sp_exc_mm_why */
  void *retop;                       /* sp_re_frame_top */
  void (*reunwind)(int, int);        /* sp_re_unwind_hook (thread-local, as the top is) */
  void (*reunwind_to)(void *);       /* sp_re_unwind_to_hook */
  struct sp_exc_ctx *hash_next;
  int hash_linked;
  sp_poly_recur_frame *rrf; int rrn, rrcap;  /* sp_poly_recur_stack prefix [0..sp_poly_recur_top) */
  int live;                          /* 1 from sp_exc_ctx_load until the next sp_exc_ctx_save:
                                        the fiber is running and its handler state lives in
                                        the worker's globals, so what is here is a stale copy
                                        of its last switch-out. A worker parked at a safepoint
                                        or out in a blocking native call publishes the live
                                        state itself (sp_safepoint_publish_hook); the stale
                                        copy's proc-return chain names nodes on C frames that
                                        have since returned, and a collection that walked it
                                        read whatever the stack holds there now */
} sp_exc_ctx_t;

void *sp_exc_ctx_new(void);
void sp_exc_ctx_free(void *p);
void sp_exc_ctx_free_loaded(void *p);
void sp_exc_ctx_mark(void *p);   /* GC: a suspended fiber's carried exc objects */

/* The stacks the two helpers below read, declared (and documented) with the
   rest in spinel_rt.h and defined in lib/sp_exc.c */
#ifndef SP_TLS_GROUP
extern SP_TLS volatile int sp_exc_top;
#endif
/* A nil faults by a signal, which gcc does not know of, so it moves plain stores across the faulting access and
   across the volatile pop of a rescue frame, and the fault lands in the wrong rescue or after a later store.
   SP_EXC_POP leaves n frames at the end of a protected body, by falling off it or by a return, next or break,
   between two fences. In a protected body SP_NIL_PROBE reads through the base of `p->iv_x`, so a nil faults
   there, after the stores before it and ahead of the stores after it; SP_NIL_STORE takes a value that is more than
   a name or number first, so that it runs before the probe; and SP_FENCED holds the caller's stores on
   their side of a call of the program's own, inlined or not; a store that faults inside the callee is ordered
   only against the call. Plain in wrap mode, where the fences let gcc move a faulting store above the store to a
   local that the rescue arm reads, and under clang, which keeps the order without them. */
#if defined(__GNUC__) && !defined(__clang__) && !defined(SP_INT_OVERFLOW_MODE_WRAP)
#define SP_ORDER_FENCE() __atomic_signal_fence(__ATOMIC_SEQ_CST)
#define SP_EXC_POP(n) (SP_ORDER_FENCE(), sp_exc_top -= (n), SP_ORDER_FENCE())
#define SP_NIL_PROBE(p) \
  ({ __typeof__(p) sp_probe_ = (p); SP_ORDER_FENCE(); (void)*(const volatile char *)sp_probe_; SP_ORDER_FENCE(); sp_probe_; })
#define SP_NIL_STORE(p, f, ...) \
  ({ __typeof__((p)->f) sp_value_ = (__VA_ARGS__); SP_NIL_PROBE(p)->f = sp_value_; })
#define SP_FENCED(...) ({ SP_ORDER_FENCE(); __auto_type sp_call_ = (__VA_ARGS__); SP_ORDER_FENCE(); sp_call_; })
#define SP_FENCED_VOID(...) ({ SP_ORDER_FENCE(); (__VA_ARGS__); SP_ORDER_FENCE(); })
#else
#define SP_EXC_POP(n) (sp_exc_top -= (n))
#define SP_NIL_PROBE(p) (p)
#define SP_NIL_STORE(p, f, ...) ((p)->f = (__VA_ARGS__))
#define SP_FENCED(...) (__VA_ARGS__)
#define SP_FENCED_VOID(...) (__VA_ARGS__)
#endif
#ifndef SP_TLS_GROUP
extern SP_TLS int sp_poly_recur_mark[SP_EXC_STACK_MAX];
extern SP_TLS void *sp_exc_handling[SP_EXC_STACK_MAX];
extern SP_TLS int sp_rescue_sp;
extern SP_TLS int sp_at_exit_inherited;
#endif
/* Why the running code last called a method_missing for a call that found
   no method, as CRuby's execution context keeps it (method_missing_reason):
   0 none was found, 1 a variable-like call's (`f`), 2 a super's, with 4
   set until the hook it is for starts. The compiled code sets it where it
   makes that call, each hook takes it at its start (0 where no call set it
   for that hook), and the error a method_missing's super into
   BasicObject's raises reads it (NameError for 1). Per fiber, as the
   handlers are: it travels with the context. */
extern SP_TLS int sp_exc_mm_why;
/* The innermost live $~ frame of the running fiber (lib/sp_re.h's
   sp_re_frame, opaque here) and what pops the ones a raise or a throw jumps
   over, installed by the first frame a thread pushes: defined in lib/sp_exc.c, so a
   program without a Regexp links no regexp code for them. */
#ifndef SP_TLS_GROUP
extern SP_TLS void *sp_re_frame_top;
extern SP_TLS void (*sp_re_unwind_hook)(int to_catch, int idx);
#endif
/* ...and what pops them down to a given one, for a break or a proc's return:
   their landings record the frame live where they were armed */
#ifndef SP_TLS_GROUP
extern SP_TLS void (*sp_re_unwind_to_hook)(void *top);
#endif
static inline void sp_re_unwind_to(void *top) {
  if (sp_re_frame_top != top) sp_re_unwind_to_hook(top);
}
#ifdef SP_CEXT
extern SP_TLS sp_cext_arena_mark sp_exc_cextmark[SP_EXC_STACK_MAX];
#endif
/* Called immediately before every longjmp into sp_exc_stack: the landing frame
   is the one on top, and the walk frames pushed since it armed are about to be
   jumped over, so give the path back the depth that frame recorded. */
static inline void sp_poly_recur_unwind(void) {
#ifdef SP_CEXT
  if (sp_exc_top > 0) sp_cext_arena_restore(sp_exc_cextmark[sp_exc_top - 1]);
#endif
  if (sp_exc_top > 0) sp_poly_recur_pop(sp_poly_recur_mark[sp_exc_top - 1]);
  /* and the methods' $~ frames it jumps over (sp_re_frames_unwind) */
  if (sp_re_frame_top && sp_exc_top > 0) sp_re_unwind_hook(0, sp_exc_top - 1);
}
#define sp_cur_handled() (sp_rescue_sp > 0 ? sp_exc_handling[sp_rescue_sp-1] : NULL)
/* Pushes the frame of a protected region, right ahead of its setjmp: the depth
   check, the marks its landing goes back to, and no exception yet. Compiled
   once in the archive (lib/sp_exc.c); it also reads the volatile depth once,
   where the same stores in the program read it at each one. The setjmp itself
   stays in the function that holds the region. */
void sp_exc_enter(void);
/* A begin/rescue's exception landing, compiled once in the archive rather than
   at every site (lib/sp_exc.c); src/codegen_stmt.c emits the calls.
   sp_exc_landed pops the frame the landing is in and gives the root and
   handled-exception stacks back their depths: 1 for an exception, 0 for a
   non-local unwind passing through. sp_exc_rescue_land is that for a begin
   with rescue clauses and no ensure: it returns for an exception the clauses
   may take, and hands an unwind or a Fiber#kill on.
   A clause whose classes are known by name asks sp_exc_rescue. `names` lists
   them, each ended by a NUL and the list by an empty one ("KeyError\0Err\0"):
   a class or a module by its Ruby name, "=Name" for one that matches an
   exception of that very name alone, "*" for any exception; NULL is a clause
   that names none (StandardError). It answers the exception, made the one
   being handled ($!), or NULL where the clause does not take it; with `last`
   it passes such an exception on instead (sp_exc_pass) and never answers
   NULL. sp_exc_rescue_as is the same for a clause that binds the exception
   as a class of the program whose struct has `size` bytes; an exception that
   is no `only` (where given) is bound as an empty one. */
int sp_exc_landed(void);
void sp_exc_rescue_land(void);
int sp_exc_matches_names(const char *raised, const char *names);
struct sp_Exception_s *sp_exc_rescue(const char *names, int last);
struct sp_Exception_s *sp_exc_rescue_as(const char *names, int last, size_t size, const char *only);
SP_NORETURN void sp_exc_pass(void);
/* The clauses of a begin with an ensure run in a frame of their own.
   sp_exc_rescue_rearm pushes it, ahead of its setjmp: 1, or 0 for a
   Fiber#kill, which goes to the ensure at once. sp_exc_rescue_left is the
   landing of an exception that leaves a clause: 1 with it held for the
   raise after the ensure, 0 for an unwind. */
int sp_exc_rescue_rearm(const char **msg, const char **cls);
int sp_exc_rescue_left(const char **msg, const char **cls, void **obj);
SP_NORETURN SP_COLD void sp_stack_too_deep(void);   /* lib/sp_exc.c */
/* Guard an exception-frame arm. Every arm stores into sp_exc_rootmark
   [sp_exc_top] (or sp_exc_msg[sp_exc_top]) before it bumps sp_exc_top, so what
   the check must precede is that first indexed store, not the ++; it opens the
   frame-arming sequence at every arm the codegen emits. The depth is not a
   lexical property: a method whose body is a begin/rescue keeps its frame armed
   across the calls that body makes, so ordinary recursion as deep as the array
   reaches its end just as that many nested begins do, and raises
   SystemStackError there (sp_stack_too_deep). Inside a fiber body, and inside
   a thread's, one slot is already spent on the frame the runtime arms around it
   (sp_exc_arm below). */
/* The bound alone, for an arm that changes state the raise would leave
   behind (a mutex taken, a flag set) before its check: the raise comes
   first, and the arm's own check follows the change with the marks. */
static inline void sp_exc_check_room(void) {
  if (SP_UNLIKELY(sp_exc_top >= SP_EXC_STACK_MAX)) sp_stack_too_deep();
}
static inline void sp_exc_check_depth(void) {
  sp_exc_check_room();
#ifdef SP_CEXT
  sp_exc_cextmark[sp_exc_top] = sp_cext_arena_snapshot();
#endif
  sp_poly_recur_mark[sp_exc_top] = sp_poly_recur_top;
}
#endif
