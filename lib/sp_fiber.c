/* sp_fiber.c -- Fiber runtime bodies (POSIX ucontext).
 * See sp_fiber.h. The collector roots, sp_gc_alloc, and sp_raise_cls live
 * in the generated TU and are reached by name; fiber-local storage is
 * self-contained here. */
/* pthread_getattr_np (sp_thread_stack_bounds, below) is a GNU extension:
   glibc declares it only under _GNU_SOURCE, and clang 16+ (and gcc 14+)
   make the implicit declaration an error rather than a warning. Before
   the first include, as sp_cold.c does for statx. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "sp_fiber.h"
#if defined(__FreeBSD__)
#include <pthread_np.h>
#include <sys/sysctl.h>
#endif
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <signal.h>

/* OpenBSD requires the stack a coroutine runs on to be MAP_STACK, else the
   first push faults. Linux defines MAP_STACK as a (currently) no-op; keep it
   portable. */
#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0   /* macOS, the BSDs: no overcommit accounting to opt out of */
#endif
#ifndef MAP_STACK
#define MAP_STACK 0
#endif
/* FreeBSD's MAP_STACK is a grow-down region with its own guard inside the
   mapping, above the PROT_NONE one put below it, so the overflow faulted
   in the usable stack where the handler did not look for it */
#if defined(__FreeBSD__)
#define SP_MAP_STACK 0
#else
#define SP_MAP_STACK MAP_STACK
#endif

/* A PROT_NONE guard page below the usable stack: the coroutine stack grows down
   from base+size toward base (see sp_ctx_make), so an overflow runs into the
   guard and faults cleanly instead of silently corrupting whatever mapping sits
   below. f->stack points at the mmap base (guard + stack); the usable region the
   context switch runs on starts sp_fiber_guard() bytes in. Sized to one page
   (queried so 16K/64K-page arm64 hosts stay aligned). */
size_t sp_fiber_stack_size = 0;   /* 0: not decided yet (see sp_fiber_stack_bytes) */
static int sp_fiber_stack_from_env = 0;
static size_t sp_fiber_stack_cached = 0;
static size_t sp_fiber_page_size(void) {
  static size_t page = 0;
  size_t p = SP_ATOMIC_LOAD(&page, __ATOMIC_RELAXED);
  if (!p) {
    long v = sysconf(_SC_PAGESIZE);
    p = v > 0 ? (size_t)v : 4096;
    SP_ATOMIC_STORE(&page, p, __ATOMIC_RELAXED);
  }
  return p;
}
static size_t sp_fiber_stack_parse(const char *e) {
  char *end = NULL;
  unsigned long long v = strtoull(e, &end, 10);
  if (end == e) return 0;
  if (*end == 'k' || *end == 'K') v <<= 10;
  else if (*end == 'm' || *end == 'M') v <<= 20;
  return (size_t)v;
}
/* the size the next fiber's stack is mapped with, decided once */
static size_t sp_fiber_stack_bytes(void) {
  size_t c = SP_ATOMIC_LOAD(&sp_fiber_stack_cached, __ATOMIC_RELAXED);
  if (c) return c;
  size_t raw = SP_ATOMIC_LOAD(&sp_fiber_stack_size, __ATOMIC_RELAXED);
  if (!raw) {
    const char *e = getenv("SPINEL_FIBER_STACK");
    size_t v = e && *e ? sp_fiber_stack_parse(e) : 0;
    if (v) sp_fiber_stack_from_env = 1;
    raw = v ? v : (size_t)SP_FIBER_STACK_SIZE;
    SP_ATOMIC_STORE(&sp_fiber_stack_size, raw, __ATOMIC_RELAXED);
  }
  /* whole pages, at least one */
  size_t page = sp_fiber_page_size();
  size_t sz = (raw + page - 1) / page * page;
  if (sz < page) sz = page;
  SP_ATOMIC_STORE(&sp_fiber_stack_cached, sz, __ATOMIC_RELAXED);
  return sz;
}
void sp_fiber_stack_hint(size_t bytes) {
  (void)sp_fiber_stack_bytes();   /* reads the environment first */
  if (!sp_fiber_stack_from_env && bytes) {
    SP_ATOMIC_STORE(&sp_fiber_stack_size, bytes, __ATOMIC_RELAXED);
    SP_ATOMIC_STORE(&sp_fiber_stack_cached, 0, __ATOMIC_RELAXED);
  }
}

size_t sp_fiber_guard(void) {
  static size_t g = 0;
  size_t v = SP_ATOMIC_LOAD(&g, __ATOMIC_RELAXED);
  if (!v) {
    size_t page = sp_fiber_page_size();
    /* SP_FIBER_GUARD_SIZE rounded up to whole pages (see sp_fiber.h) */
    v = ((size_t)SP_FIBER_GUARD_SIZE + page - 1) / page * page;
    if (v < page) v = page;
    SP_ATOMIC_STORE(&g, v, __ATOMIC_RELAXED);
  }
  return v;
}


/* ---- Portable coroutine context switch (replaces swapcontext) ----
   sp_ctx_swap saves the callee-saved registers onto the *current* stack, stows
   the resulting stack pointer in *from, loads *to's stack pointer, and pops the
   callee-saved registers (the very first switch into a coroutine pops the zeroed
   slots sp_ctx_make laid out and `ret`s into the trampoline). It lives in .text
   (W^X-safe) and issues no syscall. See sp_fiber_ctx.h for sp_ctx_make and the
   stack layout it must mirror. */
#if SP_FIBER_ASM
/* Under AddressSanitizer the asm is sp_ctx_swap_raw, and sp_ctx_swap (below)
   wraps it in the sanitizer's announcements. */
#ifdef SP_ASAN
  #define SP_CTX_NAME "sp_ctx_swap_raw"
#else
  #define SP_CTX_NAME "sp_ctx_swap"
#endif
#if defined(__APPLE__)
  #define SP_CTX_SYM "_" SP_CTX_NAME
  #define SP_CTX_START_SYM "_sp_ctx_start"
#else
  #define SP_CTX_SYM SP_CTX_NAME
  #define SP_CTX_START_SYM "sp_ctx_start"
#endif
#if defined(__x86_64__)
__asm__(
  ".text\n"
  ".globl " SP_CTX_SYM "\n"
  SP_CTX_SYM ":\n"
  "  pushq %rbp\n  pushq %rbx\n  pushq %r12\n  pushq %r13\n  pushq %r14\n  pushq %r15\n"
  "  movq %rsp, (%rdi)\n"        /* from->sp = rsp                      */
  "  movq (%rsi), %rsp\n"        /* rsp = to->sp                        */
  "  popq %r15\n  popq %r14\n  popq %r13\n  popq %r12\n  popq %rbx\n  popq %rbp\n"
  "  ret\n"
);
#elif defined(__aarch64__)
__asm__(
  ".text\n"
  ".globl " SP_CTX_SYM "\n"
  SP_CTX_SYM ":\n"
  /* bti c, a landing pad for a call through a PLT (a shared object's) where
     BTI is enforced (OpenBSD), and a nop elsewhere */
  "  hint #34\n"
  /* save x19..x30 (12*8) + d8..d15 (8*8) = 160 bytes onto the current stack */
  "  stp x19, x20, [sp, #-160]!\n"
  "  stp x21, x22, [sp, #16]\n"
  "  stp x23, x24, [sp, #32]\n"
  "  stp x25, x26, [sp, #48]\n"
  "  stp x27, x28, [sp, #64]\n"
  "  stp x29, x30, [sp, #80]\n"
  "  stp d8,  d9,  [sp, #96]\n"
  "  stp d10, d11, [sp, #112]\n"
  "  stp d12, d13, [sp, #128]\n"
  "  stp d14, d15, [sp, #144]\n"
  "  mov x2, sp\n"
  "  str x2, [x0]\n"             /* from->sp = sp */
  "  ldr x2, [x1]\n"            /* sp = to->sp   */
  "  mov sp, x2\n"
  "  ldp d14, d15, [sp, #144]\n"
  "  ldp d12, d13, [sp, #128]\n"
  "  ldp d10, d11, [sp, #112]\n"
  "  ldp d8,  d9,  [sp, #96]\n"
  "  ldp x29, x30, [sp, #80]\n"
  "  ldp x27, x28, [sp, #64]\n"
  "  ldp x25, x26, [sp, #48]\n"
  "  ldp x23, x24, [sp, #32]\n"
  "  ldp x21, x22, [sp, #16]\n"
  "  ldp x19, x20, [sp], #160\n"
  "  ret\n"
  /* A fresh context's first swap returns here (sp_ctx_make): the entry is in
     x19, and it is branched to with lr and fp zero, so its frame records a
     return address of 0 and an unwinder (backtrace() under --debug) stops
     at it. Returning into the entry with lr holding the entry itself made
     the frame's caller the entry's address less one, the function before
     it, whose unwind rules walked off the stack (#10839). The branch goes
     through x16: under BTI (OpenBSD arm64 enforces it) the entry's landing
     pad takes an indirect br only from x16 or x17. */
  ".p2align 2\n"
  ".globl " SP_CTX_START_SYM "\n"
  SP_CTX_START_SYM ":\n"
  "  mov x29, xzr\n"
  "  mov x30, xzr\n"
  "  mov x16, x19\n"
  "  br x16\n"
);
#endif
#ifdef SP_ASAN
/* The switch, announced: the sanitizer is told the stack it goes to before
   it, and the code that runs after it -- here, once this context is resumed,
   or sp_ctx_entered in a fresh one -- finishes the switch and learns the
   bounds of the stack it came from, which are written into the context that
   was left, the one a later switch back reads. A context sp_ctx_make primed
   has them from the start; one saved from a stack the sanitizer already
   knew (the thread's own) has them before anything can switch back to it.
   `from` is a thread's own, for the threaded build's workers. */
extern void __sanitizer_start_switch_fiber(void **fake_stack_save, const void *bottom, size_t size);
extern void __sanitizer_finish_switch_fiber(void *fake_stack_save, const void **bottom_old, size_t *size_old);
void sp_ctx_swap_raw(sp_fiber_ctx *from, sp_fiber_ctx *to);
static SP_TLS sp_fiber_ctx *sp_ctx_left;
static void sp_ctx_arrived(void *fake) {
  const void *lo; size_t size;
  __sanitizer_finish_switch_fiber(fake, &lo, &size);
  if (sp_ctx_left) { sp_ctx_left->asan_lo = lo; sp_ctx_left->asan_size = size; }
}
void sp_ctx_entered(void) { sp_ctx_arrived(NULL); }
void sp_ctx_swap(sp_fiber_ctx *from, sp_fiber_ctx *to) {
  void *fake = NULL;
  sp_ctx_left = from;
  __sanitizer_start_switch_fiber(&fake, to->asan_lo, to->asan_size);
  sp_ctx_swap_raw(from, to);
  sp_ctx_arrived(fake);
}
#define SP_CTX_ENTERED() sp_ctx_entered()
#else
#define SP_CTX_ENTERED() ((void)0)
#endif
#else  /* ucontext fallback */
void sp_ctx_swap(sp_fiber_ctx *from, sp_fiber_ctx *to) { swapcontext(&from->uc, &to->uc); }
#define SP_CTX_ENTERED() ((void)0)
#endif

/* ---- Reached by name in the generated TU ---- */
void *sp_gc_alloc(size_t sz, void (*fin)(void *), void (*scn)(void *));
SP_NORETURN void sp_raise_cls(const char *cls, const char *msg);

/* Per-fiber exception/catch handler context (#1474): defined in the generated
   TU (spinel_rt.h), reached here by name. A fiber's begin/rescue handlers and
   catch tags are saved/restored around each context switch so a raise/throw
   can't longjmp into a suspended fiber's stack frame, and an unhandled fiber
   raise is re-raised in the resumer's context rather than crossing stacks. */
#include "sp_setjmp.h"
void *sp_exc_ctx_new(void);
void sp_exc_ctx_free(void *p);
void sp_exc_ctx_save(void *p);
void sp_exc_ctx_load(void *p);
void sp_exc_ctx_keep_cext(void *p);
void *sp_re_slot_new(void);   /* sp_re.c: a fiber's own `$~` */
int sp_re_slot_needed(void);  /* sp_re.c: do the registers hold a match to keep */
void sp_re_slot_free(void *p);
void sp_re_slot_save(void *p);
void sp_re_slot_load(const void *p);
void sp_re_slot_mark(const void *p);
static void sp_fiber_re_switch(sp_Fiber*from,sp_Fiber*to,int enter);
void sp_exc_ctx_mark(void *p);
void sp_exc_arm(jmp_buf b);
void sp_exc_disarm(void);
const char *sp_exc_cur_cls(void);
int sp_throw_left_walk(void);
SP_NORETURN void sp_throw(const char *tag, int kind, sp_RbVal val);
const char *sp_exc_cur_msg(void);
void *sp_exc_cur_obj(void);
void sp_fiber_reraise(const char *cls, const char *msg, void *obj);
void sp_fiber_reraise_inject(const char *cls, const char *msg, void *obj);
int sp_exc_cls_matches(const char *raised, const char *target);   /* lib/sp_exc.c */

static inline sp_RbVal sp_box_nil(void) { sp_RbVal r; r.tag = SP_TAG_NIL; r.cls_id = 0; r.v.i = 0; return r; }
static void sp_raise(const char *msg) {SP_GC_ROOT_STR(msg); sp_raise_cls("RuntimeError", msg); }

/* Fiber-local variable storage (Fiber#[] / Fiber#[]=). A small sym->RbVal
   map, GC-allocated so the collector marks its values via the scan hook;
   self-contained here rather than borrowing the runtime's sym_poly_hash so
   the runtime sym_poly_hash stays collector-private to the generated TU. */
typedef struct { sp_sym *keys; sp_RbVal *vals; sp_int len, cap; } sp_FiberStore;
/* cap == -1 identifies the extended store. No extra fields or allocations
   are needed by ordinary storage or Fiber attributes. */
typedef struct {
  sp_FiberStore base;
  sp_RbVal hash;
  const sp_FiberStorageHashOps *ops;
} sp_FiberHashStore;
static void sp_FiberHashStore_scan(void *p) {
  sp_mark_rbval(((sp_FiberHashStore *)p)->hash);
}
static sp_FiberStore *sp_FiberHashStore_new(sp_RbVal hash, const sp_FiberStorageHashOps *ops) {
  SP_GC_ROOT_RBVAL(hash);
  sp_FiberHashStore *s = sp_gc_alloc(sizeof(*s), NULL, sp_FiberHashStore_scan);
  s->base = (sp_FiberStore){ .cap = -1 };
  s->hash = hash;
  s->ops = ops;
  return &s->base;
}
static void sp_FiberStore_scan(void *p) { sp_FiberStore *s = (sp_FiberStore *)p; for (sp_int i = 0; i < s->len; i++) sp_mark_rbval(s->vals[i]); }
static void sp_FiberStore_fin(void *p) { sp_FiberStore *s = (sp_FiberStore *)p; free(s->keys); free(s->vals); }
static sp_FiberStore *sp_FiberStore_new_cap(sp_int cap) {
  if (cap < 8) cap = 8;
  sp_FiberStore *s = (sp_FiberStore *)sp_gc_alloc(sizeof(sp_FiberStore), sp_FiberStore_fin, sp_FiberStore_scan);
  s->cap = cap; s->len = 0;
  s->keys = (sp_sym *)malloc(sizeof(sp_sym) * (size_t)cap);
  s->vals = (sp_RbVal *)malloc(sizeof(sp_RbVal) * (size_t)cap);
  if (!s->keys || !s->vals) {
    /* If one side succeeded, release it now rather than waiting for the
       finalizer -- and NULL both so that finalizer's free stays a no-op. */
    free(s->keys); free(s->vals);
    s->keys = NULL; s->vals = NULL;
    sp_raise_cls("NoMemoryError", "failed to allocate fiber storage");
  }
  return s;
}
static sp_FiberStore *sp_FiberStore_new(void) { return sp_FiberStore_new_cap(8); }
static sp_RbVal sp_FiberStore_get(sp_FiberStore *s, sp_sym k) {
  for (sp_int i = 0; i < s->len; i++) if (s->keys[i] == k) return s->vals[i];
  return sp_box_nil();
}
static void sp_FiberStore_set(sp_FiberStore *s, sp_sym k, sp_RbVal v) {SP_GC_ROOT_RBVAL(v);SP_GC_ROOT(s); sp_gc_wb((void*)s);
  for (sp_int i = 0; i < s->len; i++) if (s->keys[i] == k) { s->vals[i] = v; return; }
  if (s->len == s->cap) {
    /* Grow each array into a temp and commit only on success, so a failed
       realloc leaves the store intact (the old buffer survives) instead of
       NULL-deref'ing on the write below or double-freeing a moved buffer. */
    sp_int nc = s->cap * 2;
    sp_sym *nk = (sp_sym *)realloc(s->keys, sizeof(sp_sym) * nc);
    if (!nk) sp_raise_cls("NoMemoryError", "failed to grow fiber storage");
    s->keys = nk;
    sp_RbVal *nv = (sp_RbVal *)realloc(s->vals, sizeof(sp_RbVal) * nc);
    if (!nv) sp_raise_cls("NoMemoryError", "failed to grow fiber storage");
    s->vals = nv; s->cap = nc;
  }
  s->keys[s->len] = k; s->vals[s->len] = v; s->len++;
}
/* drop key k, keeping the order of the rest */
static void sp_FiberStore_delete(sp_FiberStore *s, sp_sym k) {
  for (sp_int i = 0; i < s->len; i++) {
    if (s->keys[i] != k) continue;
    for (sp_int j = i + 1; j < s->len; j++) {
      s->keys[j - 1] = s->keys[j];
      s->vals[j - 1] = s->vals[j];
    }
    s->len--;
    return;
  }
}
static sp_FiberStore *sp_FiberStore_dup(sp_FiberStore *o) {SP_GC_ROOT(o);
  if (o->cap == -1) {
    sp_FiberHashStore *h = (sp_FiberHashStore *)o;
    return sp_FiberHashStore_new(h->ops->copy(h->hash), h->ops);
  }
  sp_int n = o->len;
  sp_FiberStore *s = sp_FiberStore_new_cap(n);
  if (n > 0) {
    sp_gc_wb((void *)s);
    memcpy(s->keys, o->keys, sizeof(sp_sym) * (size_t)n);
    memcpy(s->vals, o->vals, sizeof(sp_RbVal) * (size_t)n);
    s->len = n;
  }
  return s;
}

/* ThreadSanitizer fiber instrumentation (see sp_fiber.h SP_TSAN). Each fiber
   gets a __tsan fiber handle; before every context switch we tell TSan which
   fiber will run next so its happens-before tracking follows the cooperative
   switch instead of choking on the asm stack swap. No-ops when not building
   under -fsanitize=thread. */
#ifdef SP_TSAN
extern void *__tsan_get_current_fiber(void);
extern void *__tsan_create_fiber(unsigned flags);
extern void  __tsan_destroy_fiber(void *fiber);
extern void  __tsan_switch_to_fiber(void *fiber, unsigned flags);
#define SP_TSAN_SET_CALLER(f, who) ((f)->caller_fiber = (who))
#define SP_TSAN_SWITCH(to)         do { sp_Fiber *_st = (to); if (_st && _st->tsan_fiber) __tsan_switch_to_fiber(_st->tsan_fiber, 0); } while (0)
#else
#define SP_TSAN_SET_CALLER(f, who) ((void)0)
#define SP_TSAN_SWITCH(to)         ((void)0)
#endif

/* Fiber.current can be frozen even on the root fiber. Each worker has
   its own root on its native stack and sets sp_fiber_current at startup
   since a TLS address is not a constant initializer. */
typedef struct { sp_static_gc_hdr guard; sp_Fiber root; } sp_root_fiber_box;
_Static_assert(offsetof(sp_root_fiber_box, root) == sizeof(sp_gc_hdr), "padding before the root fiber");
static SP_TLS sp_root_fiber_box sp_fiber_root_box = { .guard = SP_STATIC_GC_HDR_INIT };
#define sp_fiber_root (sp_fiber_root_box.root)
#if defined(SP_TLS_GROUP)
/* sp_fiber_current is a member of sp_tls_group (sp_types.h) */
#elif defined(SP_THREADS)
SP_TLS sp_Fiber *sp_fiber_current = NULL;              /* set by sp_fiber_worker_init */
#else
SP_TLS sp_Fiber *sp_fiber_current = &sp_fiber_root;    /* extern: read by the generated TU */
#endif
SP_TLS unsigned char sp_main_asking_name;

/* Adopt the calling OS thread's root fiber as its current coroutine. Called once
   per worker before it runs any green thread (worker 0 from sp_sched_init; helper
   workers from their startup). A no-op-shaped reset in the single-threaded build
   (sp_fiber_current already equals &sp_fiber_root). */
/* A fault inside the current fiber's guard is a stack overflow, and it is
   raised as one: without this the program died in ___chkstk_darwin on macOS
   or in a corrupted neighbour mapping on Linux, and nothing named the fiber
   stack (#4496). The handler runs on a per-thread alternate stack, since the
   fiber's own is what just ran out. With no raise to make, it writes the line
   with write(2) only, then restores the default disposition and returns so
   the faulting instruction re-executes and the process dies the ordinary way
   (a core, the signal in the exit status). Any other fault is left to the
   default just the same.
   Installed once, only when nothing else has claimed the signal (the GC
   verifier's fault reporter, for one). */
#include <signal.h>
#include <stdio.h>
#include <sys/resource.h>
#ifdef SP_THREADS
#include <pthread.h>    /* only where the build has it: see sp_thread_stack_bounds */
#if defined(__OpenBSD__)
#include <pthread_np.h> /* pthread_stackseg_np */
#endif
#endif
/* Unblock signal a (and b, when nonzero) for the calling thread: a handler
   that leaves by a jump instead of a return has to, or the signal stays
   blocked (see sp_trap_call in spinel_rt.h). */
void sp_sig_unblock(int a, int b) {
  sigset_t m; sigemptyset(&m); sigaddset(&m, a); if (b) sigaddset(&m, b);
#ifdef SP_THREADS
  pthread_sigmask(SIG_UNBLOCK, &m, 0);
#elif !defined(SP_NO_SIGNALS)
  sigprocmask(SIG_UNBLOCK, &m, 0);   /* one thread: the same mask */
#endif
}
#ifndef SP_NO_SIGNALS
static void sp_fiber_fault_write(const char *s) { size_t n = strlen(s); while (n) { ssize_t w = write(2, s, n); if (w <= 0) break; s += w; n -= (size_t)w; } }
static void sp_fiber_fault_write_num(size_t v) { char b[24]; int i = (int)sizeof b; b[--i] = 0; do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v); sp_fiber_fault_write(b + i); }
/* The handler this one stands in front of: the GC verifier's fault report,
   which SPINEL_GC_VERIFY and SPINEL_GC_STRESS=2 install before main. Taking
   its place only when it is that one keeps any other handler a host put
   there; standing in front of it keeps a stack overflow SystemStackError
   under the verifier, where the report, which runs on the stack that just
   ran out, died of SIGILL. */
static void (*sp_fiber_fault_chain)(int) = 0;
/* What the program already printed is still in stdout's buffer, and neither
   _exit nor death by a signal flushes it: a run that printed a hundred lines
   and then overflowed would otherwise show none of them. fflush is not on
   POSIX's async-signal-safe list, and this is a deliberate exception: the
   buffer is stdio's, already allocated, so the flush allocates nothing and
   is the write(2) of what is there. Only if the lock is free, though: another
   worker holding stdout (the threaded build) would otherwise hang the dying
   process on it. The case left is an overflow inside a stdout call on this
   very thread, whose recursive lock this takes again: that flush can write
   garbled output, on a path that is about to die anyway. The at_exit
   hooks do NOT run -- they are Ruby code, and the stack they would run on is
   the one that just ran out. */
static void sp_fiber_fault_flush(void) {
  if (ftrylockfile(stdout) == 0) { fflush(stdout); funlockfile(stdout); }
}
/* ---- a call on nil that faulted (sp_sig_null_raise_fn) ---------------
   A release build does not test a receiver it typed as an object, a Hash or
   a Struct before using it, and nil is the NULL there: an @ivar read before
   the method that assigns it has run faults on the first load or store
   through it. CRuby raises NoMethodError, and so does this, from the fault,
   under all of these:
     - the address is within SP_NULL_WINDOW of NULL, above it (a field) or
       below it (the GC header in front of an object): not a wild pointer;
     - the kernel reports a fault of the address (SEGV_MAPERR / ACCERR,
       BUS_ADRERR), not a protection trap: an x86-64 non-canonical address
       comes as SI_KERNEL with si_addr 0;
     - the faulting instruction is in the program's code or the runtime's
       (sp_fiber_null_bounds): not libc (malloc, stdio and their locks),
       a shared library, a C extension or a --link object;
     - the runtime is not in a region a jump would leave half done
       (sp_sig_fault_unsafe: a collection, a held runtime lock). The
       allocator's slow path is not counted: its malloc is libc's, which
       the text test leaves out, and counting it cost every refill.
   The raise is the stack overflow's: plain stores and a longjmp, nothing
   that allocates or locks, so it is safe from the handler. A fault in the
   handler itself is not re-entered: SIGSEGV is blocked while it runs, and
   the kernel ends the process. */
#define SP_NULL_WINDOW ((uintptr_t)64 << 10)
static uintptr_t sp_fiber_text_lo, sp_fiber_text_hi, sp_fiber_ext_lo, sp_fiber_ext_hi;
static int sp_fiber_null_ok = 0;
#if defined(__APPLE__)
#include <mach-o/getsect.h>
#include <mach-o/dyld.h>
#endif
#if (defined(__linux__) || defined(__FreeBSD__)) && (defined(__x86_64__) || defined(__aarch64__) || defined(__i386__))
/* (the C runtime's entry, first in the main text, after the cold, startup
   and hot sections the linker gathers from every input) */
extern char _start[] __attribute__((weak));
#endif
/* The code a fault on nil is raised out of: the program's and the
   runtime's, [start of the main text, sp_fiber_text_end) less
   [sp_fiber_ext_begin, sp_fiber_ext_end), the C from outside the program
   (lib/textmark/sp_fiber_text_end.c has the link order). The start is
   _start on ELF, below which lie every input's cold, startup and hot
   sections, libc's and an extension's among them; on Mach-O it is the
   start of __TEXT,__text. Each of the program's and the runtime's own
   cold or startup functions falls below it too, and a fault there stays a
   crash. A link without the three markers, with them out of that order,
   or with malloc inside the range (libc linked in ahead of the end),
   converts nothing. */
static void sp_fiber_null_bounds(void) {
  uintptr_t lo = 0;
#if defined(__APPLE__) && (defined(__x86_64__) || defined(__arm64__) || defined(__aarch64__))
  unsigned long sz = 0;
  /* (the executable's header, asked of dyld: its symbol is none a shared library, an extension's, links against.
     There the markers are the library's, out of the executable's text, and nothing is converted) */
  const void *mh = _dyld_get_image_header(0);
  if (mh) lo = (uintptr_t)getsectiondata(mh, "__TEXT", "__text", &sz);
  if (sp_fiber_text_marks[2] < lo || sp_fiber_text_marks[2] > lo + sz) return;
#elif (defined(__linux__) || defined(__FreeBSD__)) && (defined(__x86_64__) || defined(__aarch64__) || defined(__i386__))
  lo = (uintptr_t)_start;
#endif
  uintptr_t xb = sp_fiber_text_marks[0], xe = sp_fiber_text_marks[1], hi = sp_fiber_text_marks[2];
  uintptr_t m = (uintptr_t)(void *)&malloc;
  if (!lo || !(lo < xb && xb < xe && xe < hi) || (m >= lo && m < hi)) return;
  sp_fiber_text_lo = lo; sp_fiber_text_hi = hi;
  sp_fiber_ext_lo = xb; sp_fiber_ext_hi = xe;
  sp_fiber_null_ok = 1;
}
static uintptr_t sp_fiber_fault_pc(void *uctx) {
  if (!uctx) return 0;
  ucontext_t *uc = (ucontext_t *)uctx;
  (void)uc;
#if defined(__APPLE__) && defined(__x86_64__)
  return (uintptr_t)uc->uc_mcontext->__ss.__rip;
#elif defined(__APPLE__) && (defined(__arm64__) || defined(__aarch64__))
  return (uintptr_t)__darwin_arm_thread_state64_get_pc(uc->uc_mcontext->__ss);
#elif defined(__linux__) && defined(__x86_64__)
  return (uintptr_t)uc->uc_mcontext.gregs[REG_RIP];
#elif defined(__linux__) && defined(__aarch64__)
  return (uintptr_t)uc->uc_mcontext.pc;
#elif defined(__FreeBSD__) && defined(__x86_64__)
  return (uintptr_t)uc->uc_mcontext.mc_rip;
#elif defined(__FreeBSD__) && defined(__aarch64__)
  return (uintptr_t)uc->uc_mcontext.mc_gpregs.gp_elr;
#elif defined(__linux__) && defined(__i386__)
  return (uintptr_t)uc->uc_mcontext.gregs[REG_EIP];
#elif defined(__FreeBSD__) && defined(__i386__)
  return (uintptr_t)uc->uc_mcontext.mc_eip;
#else
  return 0;
#endif
}
static int sp_fiber_null_fault_here(int sig, siginfo_t *si, void *uctx) {
  if (!sp_sig_null_raise_fn || !sp_fiber_null_ok || !si || sp_sig_fault_unsafe) return 0;
  if (sig == SIGSEGV) {
#if defined(SEGV_MAPERR) && defined(SEGV_ACCERR)
    if (si->si_code != SEGV_MAPERR && si->si_code != SEGV_ACCERR) return 0;
#else
    return 0;   /* (the wasi-libc shim has no fault codes) */
#endif
  } else {
#ifdef BUS_ADRERR
    if (si->si_code != BUS_ADRERR) return 0;
#else
    return 0;
#endif
  }
  uintptr_t a = (uintptr_t)si->si_addr;
  if (!(a < SP_NULL_WINDOW || a >= (uintptr_t)0 - SP_NULL_WINDOW)) return 0;
  uintptr_t pc = sp_fiber_fault_pc(uctx);
  return pc >= sp_fiber_text_lo && pc < sp_fiber_text_hi && !(pc >= sp_fiber_ext_lo && pc < sp_fiber_ext_hi);
}
/* A SIGSEGV or SIGBUS a process sent (kill(1), Process.kill, sigqueue), as
   si_code says on Linux and the BSDs: no fault, neither a stack overflow nor
   a call on nil, whatever si_addr holds. macOS gives a sent SIGSEGV a fault's
   code (SEGV_ACCERR); the handler's last resort below ends it there. */
static int sp_fiber_sig_sent(const siginfo_t *si) {
  if (!si) return 0;
#ifdef SI_USER
  if (si->si_code == SI_USER) return 1;
#endif
#ifdef SI_QUEUE
  if (si->si_code == SI_QUEUE) return 1;
#endif
#ifdef SI_TKILL
  if (si->si_code == SI_TKILL) return 1;
#endif
  return 0;
}
static void sp_fiber_fault_handler(int sig, siginfo_t *si, void *uctx) {
  if (sp_fiber_sig_sent(si)) { signal(sig, SIG_DFL); raise(sig); return; }
  sp_Fiber *f = sp_fiber_current;
  char *a = si ? (char *)si->si_addr : NULL;
  /* The thread's own stack ran past its end: the fault lands in the OS guard
     just below it. Read as an ordinary segfault this killed the process where
     CRuby raises SystemStackError and lets a rescue continue. */
  int thread_overflow = a && sp_thread_stack_lo &&
      a < sp_thread_stack_lo && a >= sp_thread_stack_lo - (ptrdiff_t)(1 << 20) &&
      (!f || f == &sp_fiber_root || !f->stack);
  /* A green thread, Fiber or Enumerator body ran into the guard below its own
     stack. It is the same SystemStackError, raised in that fiber: every
     handler the exception slots hold while it runs was armed on its own stack
     (sp_exc_ctx_load gave it its own set, and the trampoline arms the lowest
     one), so the jump lands in one of the frames that filled it, and one the
     body does not rescue ends the fiber the way any other raise does -- a
     Thread's surfaces at #join / #value, a Fiber's at #resume. */
  int fiber_overflow = f && f != &sp_fiber_root && f->stack &&
      a >= f->stack && a < f->stack + sp_fiber_guard();
  /* The raise is the generated TU's (it owns the exception stack). */
  if (sp_stack_overflow_raise_fn && (thread_overflow || fiber_overflow)) {
    /* unblock the signal first: this raise does not return, and the mask it
       was entered with would otherwise stay blocked in the frame we jump to
       (on Linux longjmp does not restore it) */
    sp_sig_unblock(SIGSEGV, SIGBUS);
#ifdef __APPLE__
    /* _longjmp (sp_types.h) also leaves the kernel's on-alt-stack flag set,
       so the next overflow's signal has nowhere to go and the process dies
       of SIGILL. Clear it the way Darwin's longjmp does. */
    { extern int __sigreturn(void *, int, uintptr_t);
      __sigreturn(NULL, 0x80000000 /* UC_RESET_ALT_STACK */, 0); }
#endif
    sp_stack_overflow_raise_fn();   /* returns only if no handler is armed */
  }
  if (!thread_overflow && !fiber_overflow && sp_fiber_null_fault_here(sig, si, uctx)) {
    sp_sig_unblock(SIGSEGV, SIGBUS);
#ifdef __APPLE__
    { extern int __sigreturn(void *, int, uintptr_t);
      __sigreturn(NULL, 0x80000000 /* UC_RESET_ALT_STACK */, 0); }
#endif
    sp_sig_null_raise_fn();   /* returns only if no handler is armed */
    /* uncaught: CRuby's report of it, and its status */
    sp_fiber_fault_flush();
    sp_fiber_fault_write(SP_NULL_FAULT_MSG " (NoMethodError)\n");
    _exit(1);
  }
  if (thread_overflow) {
    /* Nothing to rescue it: report it as the uncaught exception it is and
       leave, rather than letting the default disposition kill the process on
       a signal with nothing said. Writing a fixed string and _exit are all
       this handler may do -- the allocator is not safe to re-enter from a
       signal, and the stack a formatter would want is the one that just ran
       out. */
    sp_fiber_fault_flush();
    sp_fiber_fault_write("stack level too deep (SystemStackError)\n");
    _exit(1);
  }
  if (fiber_overflow) {
    sp_fiber_fault_flush();
    sp_fiber_fault_write("spinel: fiber stack overflow: a green thread, Fiber or Enumerator body ran past the ");
    sp_fiber_fault_write_num(f->stack_size / 1024);
    sp_fiber_fault_write(" KB C stack the fiber runs on (a deep call chain, a large local, or an unoptimised build "
                         "whose frames are far larger than -O2's); SPINEL_FIBER_STACK=<bytes> in the environment gives it more\n");
  }
  if (sp_fiber_fault_chain) { sp_fiber_fault_chain(sig); return; }   /* the verifier's report */
  /* The default disposition, raised: a fault's instruction would fault
     again when this returns, but a sent signal would not, and the process
     went on running. Blocked while this runs, the signal ends the process
     as it returns, in the context it interrupted. */
  signal(sig, SIG_DFL);
  raise(sig);
}
#endif
void (*sp_stack_overflow_raise_fn)(void) = 0;
void (*sp_sig_null_raise_fn)(void) = 0;   /* (see sp_fiber_null_fault_here) */
/* the addresses of the link's three markers (sp_fiber_ext_begin,
   sp_fiber_ext_end, sp_fiber_text_end), each set by its own object's
   constructor: 0 for one the link left out (lib/textmark/) */
uintptr_t sp_fiber_text_marks[3];
#ifndef SP_TLS_GROUP
SP_TLS char *sp_thread_stack_lo = 0;
SP_TLS char *sp_thread_stack_hi = 0;
#endif
SP_TLS size_t sp_thread_stack_margin = 0;

/* The running thread's stack bounds. A fault just below the low end is this
   stack growing past it -- the OS puts its own guard page there, which is
   what the fault is.

   With threads, pthread answers for every stack including the main one (on
   macOS the address it returns is the HIGH end; on Linux the attr pair gives
   base and size). A program built without them has one stack, the process's
   own: arming happens at startup, so a local here is within a frame or two of
   its high end, and the soft RLIMIT_STACK is its size. That is asked of
   <sys/resource.h> rather than of pthread, because a target may have no
   pthread at all -- a pack of an unthreaded program is built with whatever
   compiler its recipient has, and <pthread.h> there may not even compile. */
static void sp_thread_stack_bounds(char *here) {
#ifdef SP_THREADS
  (void)here;
  pthread_t self = pthread_self();
#if defined(__APPLE__)
  char *hi = (char *)pthread_get_stackaddr_np(self);
  size_t sz = pthread_get_stacksize_np(self);
  sp_thread_stack_hi = hi;
  sp_thread_stack_lo = hi - sz;
#elif defined(__OpenBSD__)
  /* no pthread_getattr_np; ss_sp is the HIGH end, as on macOS */
  stack_t ss;
  if (pthread_stackseg_np(self, &ss) == 0) {
    sp_thread_stack_hi = (char *)ss.ss_sp;
    sp_thread_stack_lo = (char *)ss.ss_sp - ss.ss_size;
  }
#else
  pthread_attr_t at;
  void *base = 0; size_t sz = 0;
#if defined(__FreeBSD__)
  if (pthread_attr_init(&at) == 0) {
    if (pthread_attr_get_np(self, &at) == 0 &&
        pthread_attr_getstack(&at, &base, &sz) != 0) { base = 0; sz = 0; }
    pthread_attr_destroy(&at);
  }
  /* FreeBSD's MAP_STACK keeps its guard inside the range reported: the
     lowest security.bsd.stack_guard_page pages, where the overflow faults */
  if (base) {
    int gp = 1; size_t gl = sizeof gp;
    if (sysctlbyname("security.bsd.stack_guard_page", &gp, &gl, NULL, 0) != 0 || gp < 0) gp = 1;
    size_t g = (size_t)gp * (size_t)getpagesize();
    if (g < sz) { base = (char *)base + g; sz -= g; }
  }
#else
  if (pthread_getattr_np(self, &at) == 0) {
    if (pthread_attr_getstack(&at, &base, &sz) != 0) { base = 0; sz = 0; }
    pthread_attr_destroy(&at);
  }
#endif
  sp_thread_stack_lo = (char *)base;
  sp_thread_stack_hi = (char *)base + sz;
#endif
#else
  struct rlimit rl;
  size_t sz = 8u << 20;   /* the common default, when the limit says nothing */
  if (getrlimit(RLIMIT_STACK, &rl) == 0 && rl.rlim_cur != RLIM_INFINITY &&
      rl.rlim_cur > (rlim_t)(64u << 10))
    sz = (size_t)rl.rlim_cur;
  /* `here` is a frame or two below the true top, not at it, and the low end is
     derived by subtracting the size -- so under-estimating the top would put
     the computed low end BELOW the real one, and the real guard page would sit
     above the band the handler tests rather than in it. Over-estimate instead:
     64 KB of startup frames is far more than the few hundred bytes actually
     used, and the computed low end then sits just inside the stack, which is
     where the handler's window wants it. */
  sp_thread_stack_hi = here + (64u << 10);
  sp_thread_stack_lo = sp_thread_stack_hi - sz;
#endif
}

static SP_TLS int sp_fiber_fault_armed = 0;
/* this thread's sigaltstack buffer; external, so the store is not optimized away */
SP_TLS void *sp_fiber_altstack;
#define SP_ALTSTACK_SIZE ((size_t)64 * 1024)
extern int (*sp_stack_headroom_low_fn)(void);   /* lib/sp_slab.c */
extern void (*sp_stack_too_deep_fn)(void);
extern void sp_stack_too_deep(void);            /* lib/sp_exc.c */
static void sp_fiber_fault_arm(void) {
  if (sp_fiber_fault_armed) return;
  sp_fiber_fault_armed = 1;
#ifdef SP_NO_SIGNALS
  /* Targets with no signals (ESP32: newlib+FreeRTOS): no handler can be
     installed, and the per-thread 64 KB sigaltstack buffer would be charged
     against a ~400 KB DRAM budget for a handler that can never fire. Mark
     armed so callers' once-semantics hold, and leave stack overflow to the
     platform (FreeRTOS canary check / panic handler). */
  sp_stack_headroom_low_fn = sp_stack_headroom_low;
  sp_stack_too_deep_fn = sp_stack_too_deep;
#else
  { char here; sp_thread_stack_bounds(&here); }
  /* the alternate stack is per OS thread; workers live as long as the process.
     Its only other reference is the kernel's, so it is kept here too: a leak
     checker (valgrind) reported the buffer as definitely lost. */
  size_t asz = SP_ALTSTACK_SIZE;
  void *as = malloc(asz);
  sp_fiber_altstack = as;
  if (as) { stack_t ss; ss.ss_sp = as; ss.ss_size = asz; ss.ss_flags = 0; sigaltstack(&ss, NULL); }
  static int installed = 0;
  if (SP_ATOMIC_LOAD(&installed, __ATOMIC_ACQUIRE)) return;
  /* the allocator's slow paths check the stack left through these */
  SP_ATOMIC_STORE(&sp_stack_headroom_low_fn, sp_stack_headroom_low, __ATOMIC_RELAXED);
  SP_ATOMIC_STORE(&sp_stack_too_deep_fn, sp_stack_too_deep, __ATOMIC_RELAXED);
  sp_fiber_null_bounds();
  int sigs[2] = { SIGSEGV, SIGBUS };
  for (int i = 0; i < 2; i++) {
    struct sigaction cur;
    if (sigaction(sigs[i], NULL, &cur) != 0) continue;
    if (!(cur.sa_flags & SA_SIGINFO) && cur.sa_handler == sp_gc_fault_report) sp_fiber_fault_chain = sp_gc_fault_report;
    else if (!(cur.sa_flags & SA_SIGINFO) && cur.sa_handler != SIG_DFL) continue;
    if ((cur.sa_flags & SA_SIGINFO) && cur.sa_sigaction) continue;
    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = sp_fiber_fault_handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(sigs[i], &sa, NULL);
  }
  SP_ATOMIC_STORE(&installed, 1, __ATOMIC_RELEASE);
#endif /* SP_NO_SIGNALS */
}
/* Arm the fault handler for a program that never creates a fiber: the C
   stack it overflows is the thread's own, and the handler is what turns that
   into SystemStackError. Fiber creation and worker startup arm it too, so
   this is a no-op once either has run. */
void sp_stack_guard_init(void) { sp_fiber_fault_arm(); }

/* Whether the running stack has less than SP_STACK_MARGIN left above its
   guard: a fiber's own stack, or the thread's (sp_thread_stack_lo); a
   fiber's margin is at most a quarter of its stack. The fault handler above
   raises an overflow by a longjmp out of the frame that faulted, which is
   safe in the program's frames and in the runtime's, but not inside libc:
   an overflow in malloc left its lock held, and the next malloc, from the
   rescue clause, aborted the process. So the allocator's slow paths, which
   take malloc and start a collection, ask this first and raise the
   SystemStackError themselves, from a frame of their own, with the margin
   for malloc and for the collector's frames (sp_slab.c, sp_alloc.c). */
static int sp_stack_left_under(size_t want, size_t over) {   /* want 0: the margin */
  char *here = (char *)__builtin_frame_address(0);   /* (a local can lie below the last word written) */
  sp_Fiber *f = sp_fiber_current;
  char *lo, *hi;
  size_t margin = SP_STACK_MARGIN;
  if (f && f != &sp_fiber_root && f->stack) {
    lo = f->stack + sp_fiber_guard();
    hi = lo + f->stack_size;
    if (margin > f->stack_size / 4) margin = f->stack_size / 4;
  } else if (sp_thread_stack_lo && sp_thread_stack_hi) {
    lo = sp_thread_stack_lo;
    hi = sp_thread_stack_hi;
    if (sp_thread_stack_margin) margin = sp_thread_stack_margin;
  } else {
    return 0;
  }
  /* a frame outside the stack these bounds are of runs on another one (a
     host's thread calling into a C extension, where the bounds are the
     thread that armed the handler's): nothing is known of its room */
  if (here < lo || here >= hi) return 0;
  return (size_t)(here - lo) < (want ? want : margin) + over;
}
int sp_stack_headroom_low(void) { return sp_stack_left_under(0, 0); }
int sp_stack_short(size_t n) { return sp_stack_left_under(n, 0); }
int sp_stack_lacks(size_t frames) { return sp_stack_left_under(0, frames); }
void sp_stack_ask(size_t frames) { if (sp_stack_lacks(frames)) sp_stack_too_deep(); }

/* Run fn on this thread's alternate signal stack: what a release still has to
   do where its own stack is too short for it. fn neither raises, parks nor
   collects. It takes the lower half, since a signal's handler starts at the
   top where the kernel does not see that the stack is in use. */
static SP_TLS struct { sp_fiber_ctx back, ctx; void (*fn)(void *); void *arg; } sp_spare;
static void sp_spare_entry(void) {
  SP_CTX_ENTERED();
  sp_spare.fn(sp_spare.arg);
  sp_ctx_swap(&sp_spare.ctx, &sp_spare.back);
}
SP_NOINLINE void sp_on_spare_stack(void (*fn)(void *), void *arg) {
  if (!sp_fiber_altstack) { fn(arg); return; }
  sp_spare.fn = fn; sp_spare.arg = arg;
  sp_ctx_make(&sp_spare.ctx, sp_fiber_altstack, SP_ALTSTACK_SIZE / 2, sp_spare_entry);
  sp_ctx_swap(&sp_spare.back, &sp_spare.ctx);
}

/* ---- the stack the program body runs on -------------------------------
   The OS gives a process one stack and decides how big: 8 MB on macOS, and
   a recursion that is merely deep -- generated code reaches depths written
   code does not -- runs out of it long before it has done anything wrong.
   The body runs on a stack mapped here instead, so its depth is this
   compiler's choice rather than the loader's.

   This deliberately does NOT go through sp_Fiber. A fiber would bring its
   bookkeeping -- state, roots, exception context, a resumer to hand back to
   -- and an overflow raised past all that leaves it mid-flight. The body
   needs none of it: it is entered once, it returns once, and nothing
   transfers to it. So it takes the context primitives on their own, and the
   root fiber stays what it already is, the implicit running coroutine with
   no mmap'd stack of its own.

   The guard is the same PROT_NONE page a fiber's stack gets, and the raise
   that reads it is the one already in this file: sp_thread_stack_lo/hi are
   pointed at the new stack, so the handler's own test needs no change. */
static size_t sp_main_stack_size = 0;
static int sp_main_stack_from_env = 0;
static size_t sp_main_stack_bytes(void) {
  if (!sp_main_stack_size) {
    const char *e = getenv("SPINEL_MAIN_STACK");
    size_t v = e && *e ? sp_fiber_stack_parse(e) : 0;
    if (v) sp_main_stack_from_env = 1;
    /* A 64-bit address space is wide, but the reservation is not free
       everywhere: with overcommit disabled the mapping is charged against
       commit even though MAP_NORESERVE asks otherwise, so the default is a
       size that is defensible to pay for outright rather than the largest
       one the address space would hold. 32-bit space is scarcer still. */
    sp_main_stack_size = v ? v
                          : (sizeof(void *) < 8 ? (size_t)24 << 20
                                                : (size_t)64 << 20);
  }
  size_t page = sp_fiber_page_size();
  size_t sz = (sp_main_stack_size + page - 1) / page * page;
  /* a stack too small to hold the startup frames is worse than none: floor it
     at a size that certainly works, whatever the environment asked for */
  if (sz < (size_t)(1u << 20)) sz = (size_t)1u << 20;
  return sz;
}
void sp_main_stack_hint(size_t bytes) {
  (void)sp_main_stack_bytes();   /* reads SPINEL_MAIN_STACK first so the env wins */
  if (!sp_main_stack_from_env && bytes) {
    /* 32-bit virtual space cannot spare a 1 GB unoptimised-build stack hint */
    if (sizeof(void *) < 8 && bytes > ((size_t)64 << 20))
      bytes = (size_t)64 << 20;
    sp_main_stack_size = bytes;
  }
}

#ifdef SIGPIPE
static void sp_sigpipe_nothing(int sig) { (void)sig; }
#endif

/* SIGPIPE does nothing to the program: a write to a pipe or a socket whose
   reader is gone fails with EPIPE, and the program raises Errno::EPIPE, as
   CRuby's does (sig_do_nothing in its signal.c). A handler and not SIG_IGN:
   a child process that exec starts gets the default disposition back, and
   SIG_IGN would stay with it. The runtime installs it at the start of the
   program (sp_main_stack_run), and trap("PIPE", "DEFAULT") puts it back.
   The socket code (sp_net.c) relies on it and sets nothing of its own. */
void sp_sigpipe_default(void) {
#ifdef SIGPIPE
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = sp_sigpipe_nothing;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;
#ifdef SA_ONSTACK
  sa.sa_flags |= SA_ONSTACK;
#endif
  sigaction(SIGPIPE, &sa, NULL);
#endif
}

static char *sp_main_stack_base = 0;   /* mmap base (guard + stack), or NULL */
static size_t sp_main_stack_map = 0;
static void (*sp_main_stack_body)(void) = 0;
static sp_fiber_ctx sp_main_stack_caller;
static sp_fiber_ctx sp_main_stack_ctx;

static void sp_main_stack_entry(void) {
  SP_CTX_ENTERED();
  sp_main_stack_body();
  /* back to main, on the stack the loader gave it, to return from there */
  sp_ctx_swap(&sp_main_stack_ctx, &sp_main_stack_caller);
}

/* A toolchain with no OS (bare metal, an RTOS SDK: the test sp_io.h makes
   for SP_NO_NONBLOCK_STDOUT) has no mmap to map a stack with, so the body
   always ran where it was called from, while the mapping and context-switch
   code stayed linked. SP_MAIN_STACK_IN_PLACE (defined by itself there, or
   -DSP_MAIN_STACK_IN_PLACE for another target with no OS) leaves it out. */
#if !defined(SP_MAIN_STACK_IN_PLACE) && !defined(__unix__) && !defined(__APPLE__) && \
    !defined(_WIN32) && !defined(__wasi__) && !defined(__EMSCRIPTEN__)
#define SP_MAIN_STACK_IN_PLACE 1
#endif

/* Run `body` on a stack of this compiler's choosing. If one cannot be had --
   any size, down to the floor -- run it where we are: a program must not fail
   to start because it could not reserve a big stack. */
void sp_main_stack_run(void (*body)(void)) {
#ifdef SP_MAIN_STACK_IN_PLACE
  /* no OS: no SIGPIPE to answer, no parent that closed fd 0, and a stdout
     that is never O_NONBLOCK (SP_NO_NONBLOCK_STDOUT). Of the start-up below
     only the terminal's write-through is left, and the body runs on the
     stack the board's start-up code set. */
  if (isatty(1)) setvbuf(stdout, NULL, _IONBF, 0);
  body();
  return;
#endif
  /* (not over a SIGPIPE the process started with ignored, which stays
     ignored, as CRuby's does) */
#ifdef SIGPIPE
  { struct sigaction o;
    if (sigaction(SIGPIPE, NULL, &o) != 0 || o.sa_handler != SIG_IGN) sp_sigpipe_default(); }
#else
  sp_sigpipe_default();
#endif
  /* STDOUT on a terminal is written through, as CRuby's is (its FMODE_TTY):
     what a write call wrote is on the terminal when the call returns, though
     STDOUT.sync answers false. stdio's line buffering kept a partial line
     back until its newline, so a prompt was not shown while the program
     waited in STDIN.gets, or slept. Every write to STDOUT is a stdio call on
     this stream, the ones generated code makes itself as well, so the stream
     is what is set, once, before the program's first write and its first
     thread. A file or a pipe keeps the buffer stdio gives it. */
  if (isatty(1)) setvbuf(stdout, NULL, _IONBF, 0);
  /* ... and so is STDOUT on a descriptor that came O_NONBLOCK */
  { extern void sp_io_stdout_nb_note(void);
    sp_io_stdout_nb_note(); }
  /* a closed fd 0 reads as the end of an empty pipe, as CRuby's
     fill_standard_fds makes it, and the program's first open does not take it */
  {
    struct stat st;
    int p[2];
    if (fstat(0, &st) == -1 && errno == EBADF && pipe(p) == 0) {
      close(p[1]);
      if (p[0] != 0) { dup2(p[0], 0); close(p[0]); }
    }
  }
#ifdef __EMSCRIPTEN__
  /* Emscripten maps the stack (wasi-libc's mmap fails, so wasm32-wasi falls
     through to the same) but has no context to switch to it with
     (lib/emscripten/sp_em.c): the body runs on the stack the link gave main,
     -sSTACK_SIZE's */
  body();
  return;
#endif
  size_t guard = sp_fiber_guard();
  size_t want = sp_main_stack_bytes();
  char *base = MAP_FAILED;
  for (;;) {
    base = (char *)mmap(NULL, guard + want, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | SP_MAP_STACK | MAP_NORESERVE, -1, 0);
    if (base != MAP_FAILED) break;
    if (want <= (size_t)(1u << 20)) break;    /* the floor: give up on mapping */
    want /= 2;                                 /* halve and ask again */
  }
  if (base == MAP_FAILED) { body(); return; }
  mprotect(base, guard, PROT_NONE);
  sp_main_stack_base = base; sp_main_stack_map = guard + want;
  sp_main_stack_body = body;
  /* Arm FIRST: arming reads the running thread's own bounds, and would
     overwrite the ones set here if it ran after them. Then say where the
     stack really is -- the handler reads these to tell a stack that ran out
     from a bad pointer, and the guard page below `lo` is the mprotect'd one
     above. */
  sp_stack_guard_init();
  sp_thread_stack_lo = base + guard;
  sp_thread_stack_hi = base + guard + want;
  sp_ctx_make(&sp_main_stack_ctx, base + guard, want, sp_main_stack_entry);
  sp_ctx_swap(&sp_main_stack_caller, &sp_main_stack_ctx);
  /* the body returned; nothing runs on that stack any more */
  sp_thread_stack_lo = 0; sp_thread_stack_hi = 0;
  munmap(sp_main_stack_base, sp_main_stack_map);
  sp_main_stack_base = 0; sp_main_stack_map = 0;
}

void sp_fiber_worker_init(void) {
  sp_fiber_current = &sp_fiber_root;
  sp_fiber_fault_arm();
#ifdef SP_TSAN
  /* Register this worker's root fiber on its own OS thread, so every worker --
     including a helper spawned mid-run that only ever runs fibers created by
     another thread -- has a valid tsan handle to switch back to. Without this,
     switching to the root (SP_TSAN_SWITCH) is a silent no-op and TSan loses the
     thread's current-fiber tracking, faulting on the next real switch. */
  if (!sp_fiber_root.tsan_fiber) sp_fiber_root.tsan_fiber = __tsan_get_current_fiber();
#endif
}
sp_Fiber *sp_fiber_worker_root(void) { return &sp_fiber_root; }

static void sp_fiber_save_roots(sp_Fiber *f) {
  if (f->stack) sp_gc_wb((void *)f); /* the snapshot may name young objects, and only a scanned fiber follows it now: an old fiber has to be remembered (#4525) */
  if (f->saved_roots_cap < sp_gc_nroots) {
    int nc = sp_gc_nroots > 64 ? (sp_gc_nroots <= INT_MAX / 2 ? sp_gc_nroots * 2 : sp_gc_nroots) : 64;
    void ***nx = (void ***)realloc(f->saved_roots, sizeof(void **) * (size_t)nc);
    if (!nx) { fputs("spinel: out of memory\n", stderr); _exit(1); }
    f->saved_roots = nx;
    f->saved_roots_cap = nc;
  }
  /* both segments: the array, then whatever spilled past it (sp_gc.h) */
  int n1 = sp_gc_nroots < SP_GC_STACK_MAX ? sp_gc_nroots : SP_GC_STACK_MAX;
  if (n1 > 0) memcpy(f->saved_roots, sp_gc_roots, sizeof(void **) * (size_t)n1);
  if (sp_gc_nroots > n1) memcpy(f->saved_roots + n1, sp_gc_roots_ext, sizeof(void **) * (size_t)(sp_gc_nroots - n1));
  f->saved_nroots = sp_gc_nroots;
}
static void sp_fiber_restore_roots(sp_Fiber*f){int n=f->saved_nroots;int n1=n<SP_GC_STACK_MAX?n:SP_GC_STACK_MAX;if(n1>0)memcpy(sp_gc_roots,f->saved_roots,sizeof(void**)*n1);if(n>n1){if(!sp_gc_roots_ext_reserve(n))sp_oom_die();memcpy(sp_gc_roots_ext,f->saved_roots+n1,sizeof(void**)*(n-n1));}sp_gc_nroots=n;}
/* Snapshot the calling worker's live shadow-stack roots into the green thread it
   is running, so a stop-the-world collector can mark them while this worker is
   parked at a safepoint. The collector reaches them via the suspended-fibers GC
   hook (every fiber but the collector's own current is marked from saved_roots). */
void sp_fiber_publish_current_roots(void){if(sp_fiber_current)sp_fiber_save_roots(sp_fiber_current);}
/* Mark a fiber's published (saved) roots and pending-exception objects. Public
   so the thread scheduler can mark a parked worker's per-worker root fiber and
   live fiber chains when a *different* worker is the stop-the-world collector. */
void sp_fiber_mark_roots(sp_Fiber *f) {
  SP_GC_ROOT(f);
  for (int i = 0; i < f->saved_nroots; i++) {
    void **e = f->saved_roots[i];
    if ((uintptr_t)e & (uintptr_t)3) {
      sp_gc_mark_root_entry(e);
    } else {
      void *obj = *e;
      if (obj) sp_gc_mark(obj);
    }
  }
  if (f->exc_ctx) sp_exc_ctx_mark(f->exc_ctx);
  /* (its saved `$~`: a worker's root fiber is no heap object that
     sp_Fiber_scan reaches) */
  sp_re_slot_mark(f->re_slot);
  if (f->raised) {
    if (f->raised_obj) sp_gc_mark(f->raised_obj);
    if (f->raised_msg) sp_mark_string(f->raised_msg);
  }
  if (f->inj_obj) sp_gc_mark(f->inj_obj);
  if (f->inj_msg) sp_mark_string(f->inj_msg);
  for (struct sp_fiber_inj *n = f->inj_qh; n; n = n->next) {
    if (n->obj) sp_gc_mark(n->obj);
    if (n->msg) sp_mark_string(n->msg);
  }
}
/* The fibers whose C stacks are live: the running one (its roots are the
   collector's own) and the chain of resumers waiting for it, each suspended
   inside #resume with a frame that continues when the resumed fiber yields.
   Those are roots. Every other suspended fiber is an object like any other:
   it lives while something refers to it, and its saved roots are marked when
   it is (sp_Fiber_scan). Rooting the whole fiber list kept an object alive
   through the fiber it owned (`@loop = Fiber.new { loop { tick } }`, whose
   block captures self), so neither was ever collected (#4525). */
/* The fiber the collection runs on: its saved roots are stale (the live ones
   are the root array) and no scanner may read them -- a parallel mark helper
   on another worker has its own sp_fiber_current, so the test cannot be TLS.
   Set by the fibers hook, which runs before any object is scanned. */
static sp_Fiber *sp_fiber_collecting = NULL;
void sp_fiber_mark_chain(sp_Fiber*f){for(sp_Fiber*g=f;g;g=g->resumer){if(g==sp_fiber_current||g==sp_fiber_collecting)continue;if(g->stack)sp_gc_mark(g);/* a root fiber is a worker's native stack, not a heap object */sp_fiber_mark_roots(g);}}
static void sp_mark_suspended_fibers(void){sp_fiber_collecting=sp_fiber_current;if(sp_fiber_current!=&sp_fiber_root)sp_fiber_mark_roots(&sp_fiber_root);if(sp_fiber_current)sp_fiber_mark_chain(sp_fiber_current->resumer);
  /* and the fiber a transferred one returns to, suspended in its transfer */
  if(sp_fiber_current&&sp_fiber_current->return_to)sp_fiber_mark_chain(sp_fiber_current->return_to);}
static void sp_fiber_install_gc_hook(void){if(!sp_gc_mark_suspended_fibers_hook)sp_gc_mark_suspended_fibers_hook=sp_mark_suspended_fibers;}
/* ---- the fiber stack cache ----
 * A fiber's stack is a mapping of its own with a guard page below it, and
 * making one is three system calls (mmap, then mprotect for the guard) and
 * freeing it a fourth (munmap). A program that runs its work in short-lived
 * threads paid them for every Thread.new; an empty fork-join round of eight
 * threads spent a quarter of the spawning thread's time there, and the
 * munmaps ran in the sweep -- inside a collection's stopped window when the
 * collection ran there.
 *
 * Stacks go into a small cache instead, and the next fiber of the same size
 * takes one with its guard page still in place. A finished fiber's stack goes
 * back as soon as its body has returned and its caller or worker has switched
 * off it (sp_fiber_release_stack); left to the collector, thousands of dead
 * Fiber or Enumerator stacks stayed mapped between sweeps, wasting syscalls
 * and exhausting 32-bit virtual address space. A cached stack keeps the pages
 * its last fiber touched, so the cache holds at most that many stacks' worth of
 * memory; handing the pages back (madvise) saved none on short-lived threads
 * and cost a system call per thread under the scheduler lock, and the stacks
 * the cache replaces stayed mapped until a sweep, all of them, so the
 * process is smaller with it than without (an 8-thread spawn loop peaked at
 * 25 MB instead of 99).
 *
 * SPINEL_FIBER_STACK_CACHE is how many stacks it keeps (default 32, 0 turns
 * it off). It is off under AddressSanitizer, where a reused stack could hide
 * a use of a dead fiber's frames. A spin lock guards it: the finalizer runs
 * on whichever thread sweeps, a sweeper thread included, and each critical
 * section is a few loads and stores. */
#ifndef SP_FIBER_STACK_CACHE
#define SP_FIBER_STACK_CACHE 32
#endif
/* The table is sized for the largest SPINEL_FIBER_STACK_CACHE the
   environment may ask for: two words per slot, 16 KB on a 64-bit target and 8
   KB on a 32-bit one, all of it static. A target that counts static RAM sets
   both: -DSP_FIBER_STACK_CACHE=2 -DSP_FIBER_STACK_CACHE_MAX=2. */
#ifndef SP_FIBER_STACK_CACHE_MAX
#define SP_FIBER_STACK_CACHE_MAX 1024
#endif
#if SP_FIBER_STACK_CACHE > SP_FIBER_STACK_CACHE_MAX
#error "SP_FIBER_STACK_CACHE exceeds SP_FIBER_STACK_CACHE_MAX"
#endif
static char  *sp_stk_cache[SP_FIBER_STACK_CACHE_MAX];
static size_t sp_stk_cache_sz[SP_FIBER_STACK_CACHE_MAX];
static int    sp_stk_n = 0;
static int    sp_stk_lock = 0;
static int    sp_stk_cap = -1;   /* -1: not read yet */
static int sp_stack_cache_cap(void) {
  int cap = SP_ATOMIC_LOAD(&sp_stk_cap, __ATOMIC_RELAXED);
  if (cap >= 0) return cap;
#ifdef SP_ASAN
  cap = 0;
#else
  const char *e = getenv("SPINEL_FIBER_STACK_CACHE");
  cap = (e && *e) ? atoi(e) : SP_FIBER_STACK_CACHE;
  if (cap < 0) cap = 0;
  if (cap > SP_FIBER_STACK_CACHE_MAX) cap = SP_FIBER_STACK_CACHE_MAX;
#endif
  SP_ATOMIC_STORE(&sp_stk_cap, cap, __ATOMIC_RELAXED);
  return cap;
}
static void sp_stack_cache_lock(void) {
  while (SP_ATOMIC_EXCHANGE(&sp_stk_lock, 1, __ATOMIC_ACQUIRE)) {}
}
static void sp_stack_cache_unlock(void) { SP_ATOMIC_STORE(&sp_stk_lock, 0, __ATOMIC_RELEASE); }
/* A cached stack of `sz` usable bytes, guard in place, or NULL. */
static char *sp_stack_cache_take(size_t sz) {
  if (sp_stack_cache_cap() == 0) return NULL;
  char *st = NULL;
  sp_stack_cache_lock();
  for (int i = sp_stk_n - 1; i >= 0; i--)
    if (sp_stk_cache_sz[i] == sz) {
      st = sp_stk_cache[i];
      sp_stk_cache[i] = sp_stk_cache[sp_stk_n - 1];
      sp_stk_cache_sz[i] = sp_stk_cache_sz[sp_stk_n - 1];
      sp_stk_n--;
      break;
    }
  sp_stack_cache_unlock();
  return st;
}
/* Keep the stack at `st` (guard included) for a later fiber, or unmap it
   when the cache is full. */
static void sp_stack_cache_give(char *st, size_t sz) {
  size_t g = sp_fiber_guard();
  int cap = sp_stack_cache_cap(), kept = 0;
  if (cap > 0) {
    sp_stack_cache_lock();
    if (sp_stk_n < cap) { sp_stk_cache[sp_stk_n] = st; sp_stk_cache_sz[sp_stk_n] = sz; sp_stk_n++; kept = 1; }
    sp_stack_cache_unlock();
  }
  if (!kept) munmap(st, g + sz);
}
void sp_fiber_release_stack(sp_Fiber *f) {
  if (!f || !f->stack || f->stack_released) return;
  f->stack_released = 1;   /* the pointer stays: a NULL stack means the root fiber elsewhere */
  sp_stack_cache_give(f->stack, f->stack_size);
}
void sp_sig_fiber_gone(sp_Fiber *f);   /* lib/sp_cold.c: the trap procs left open on f */
static void sp_Fiber_fin(void *p) {
  sp_Fiber *f = (sp_Fiber *)p;
  sp_sig_fiber_gone(f);
  if (f->stack && !f->stack_released) sp_stack_cache_give(f->stack, f->stack_size);
  if (f->saved_roots) free(f->saved_roots);
  if (f->exc_ctx) sp_exc_ctx_free(f->exc_ctx);
  if (f->re_slot) sp_re_slot_free(f->re_slot);
  for (struct sp_fiber_inj *n = f->inj_qh; n; ) {
    struct sp_fiber_inj *nx = n->next;
    free(n);
    n = nx;
  }
  f->inj_qh = NULL;
  f->inj_qt = NULL;
#ifdef SP_TSAN
  if (f->tsan_fiber) __tsan_destroy_fiber(f->tsan_fiber);
#endif
}
static void sp_Fiber_scan(void*p){sp_Fiber*f=(sp_Fiber*)p;sp_mark_rbval(f->thrown);if(f->user_data)sp_gc_mark(f->user_data);if(f->storage)sp_gc_mark(f->storage);if(f->attrs)sp_gc_mark(f->attrs);if(f->tls)sp_gc_mark(f->tls);if(f->consumer)sp_gc_mark(f->consumer);if(f->return_to)sp_gc_mark(f->return_to);if(f->re_owner)sp_gc_mark(f->re_owner);sp_re_slot_mark(f->re_slot);
  /* a reachable suspended fiber keeps what its stack holds (its published
     roots); the running one's roots are live, a dead one's are gone */
  if(f!=sp_fiber_collecting&&f!=sp_fiber_current&&f->state!=3)sp_fiber_mark_roots(f);}
static _Alignas(8) unsigned long long sp_fiber_uid_next;
int sp_sig_trap_ctx(void);   /* lib/sp_cold.c */
sp_Fiber*sp_Fiber_new(void(*body)(sp_Fiber*)){sp_fiber_fault_arm();sp_Fiber*f=(sp_Fiber*)sp_gc_alloc(sizeof(sp_Fiber),sp_Fiber_fin,sp_Fiber_scan);f->uid=SP_ATOMIC_ADD_FETCH(&sp_fiber_uid_next,1,__ATOMIC_RELAXED);f->trap_ctx=(unsigned char)sp_sig_trap_ctx();{size_t _g=sp_fiber_guard();f->stack_size=sp_fiber_stack_bytes();
/* MAP_NORESERVE: the stack is virtual space until touched, and a strict-overcommit host must not charge every fiber the whole of it (#4496) */
/* A fiber's stack. wasm32-emscripten maps one but has no context to switch to
   it with (lib/emscripten/sp_em.c), so it is refused there as wasi-libc's mmap
   refuses it on wasm32-wasi: Fiber.new raises FiberError, rather than a resume
   that swaps into nothing and skips the body. */
#ifdef __EMSCRIPTEN__
#define SP_FIBER_STACK_MAP(sz) ((void)(sz), MAP_FAILED)
#else
#define SP_FIBER_STACK_MAP(sz) mmap(NULL, (sz), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | SP_MAP_STACK | MAP_NORESERVE, -1, 0)
#endif
f->stack=sp_stack_cache_take(f->stack_size);if(!f->stack){f->stack=(char*)SP_FIBER_STACK_MAP(_g+f->stack_size);if(f->stack==MAP_FAILED){f->stack=NULL;sp_raise_cls("FiberError","failed to allocate fiber stack");}mprotect(f->stack,_g,PROT_NONE);}}f->state=0;f->transferred=0;f->body=body;f->yielded_value=sp_box_nil();f->resumed_value=sp_box_nil();f->user_data=NULL;f->saved_exc_top=0;f->saved_catch_top=0;f->exc_ctx=sp_exc_ctx_new();f->raised=0;f->raised_cls=NULL;f->raised_msg=NULL;f->raised_obj=NULL;f->thrown=sp_box_nil();f->thrown_tag=NULL;f->threw=0;f->inject=0;f->inject_defer=0;f->imask=NULL;f->inj_cls=NULL;f->inj_msg=NULL;f->inj_obj=NULL;f->inj_qh=NULL;f->inj_qt=NULL;f->storage=NULL;f->attrs=NULL;f->birth_file=NULL;f->birth_line=0;f->pass_argc=-1;f->pass_kw=0;f->owner=sp_thread_owner_id();f->return_to=NULL;f->thread_main=0;f->blocking=0;f->stack_released=0;f->saved_roots=NULL;f->saved_nroots=0;f->saved_roots_cap=0;sp_fiber_install_gc_hook();if(sp_fiber_current&&sp_fiber_current->storage){SP_GC_ROOT(f);sp_FiberStore*_fst=sp_FiberStore_dup((sp_FiberStore*)sp_fiber_current->storage);sp_gc_wb((void*)f);f->storage=_fst;}
#ifdef SP_TSAN
  if(!sp_fiber_root.tsan_fiber)sp_fiber_root.tsan_fiber=__tsan_get_current_fiber();
  f->tsan_fiber=__tsan_create_fiber(0);f->caller_fiber=NULL;
#endif
  return f;}
sp_RbVal sp_Fiber_storage_get(sp_Fiber *f, sp_sym k) {
  if (!f->storage) return sp_box_nil();
  sp_FiberStore *s = f->storage;
  if (s->cap == -1) {
    sp_FiberHashStore *h = (sp_FiberHashStore *)s;
    return h->ops->get(h->hash, k);
  }
  return sp_FiberStore_get(s, k);
}
/* store v under k as it is, nil included */
void sp_Fiber_storage_put(sp_Fiber *f, sp_sym k, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT(f);
  sp_gc_wb(f);
  if (!f->storage) {
    f->storage = sp_FiberStore_new();
    sp_gc_wb(f);
  }
  sp_FiberStore *s = f->storage;
  if (s->cap == -1) {
    sp_FiberHashStore *h = (sp_FiberHashStore *)s;
    h->ops->put(h->hash, k, v);
    return;
  }
  sp_FiberStore_set(s, k, v);
}
/* Fiber[k] = v: nil removes the key (CRuby) */
void sp_Fiber_storage_set(sp_Fiber*f,sp_sym k,sp_RbVal v){
  if(v.tag==SP_TAG_NIL){
    if (f->storage) {
      sp_FiberStore *s = f->storage;
      if (s->cap == -1) {
        sp_FiberHashStore *h = (sp_FiberHashStore *)s;
        sp_RbVal key = { .tag = SP_TAG_SYM, .v.i = k };
        /* parenthesized: lib/win32/stdio.h defines remove(p) as a function-like macro */
        (h->ops->remove)(h->hash, key);
      }
      else sp_FiberStore_delete(s, k);
    }
    return;
  }
  sp_Fiber_storage_put(f,k,v);
}
void sp_Fiber_storage_from_hash(sp_Fiber *f, sp_RbVal hash, const sp_FiberStorageHashOps *ops) {
  SP_GC_ROOT(f);
  sp_FiberStore *s = sp_FiberHashStore_new(hash, ops);
  sp_gc_wb(f);
  f->storage = s;
}
sp_RbVal sp_Fiber_storage_hash_copy(sp_Fiber *f) {
  if (!f->storage || ((sp_FiberStore *)f->storage)->cap != -1) return sp_box_nil();
  sp_FiberHashStore *h = f->storage;
  return h->ops->copy(h->hash);
}
/* the whole store, for Fiber#storage / #storage= (the Hash side is in
   spinel_rt.h) */
sp_int sp_Fiber_storage_len(sp_Fiber*f){
  return f->storage?((sp_FiberStore*)f->storage)->len:0;
}
/* entry i: keep i below sp_Fiber_storage_len, which is 0 when there is no store */
sp_sym sp_Fiber_storage_key(sp_Fiber*f,sp_int i){
  return ((sp_FiberStore*)f->storage)->keys[i];
}
sp_RbVal sp_Fiber_storage_val(sp_Fiber*f,sp_int i){
  return ((sp_FiberStore*)f->storage)->vals[i];
}
/* no store at all (#storage answers nil), or an empty one */
void sp_Fiber_storage_clear(sp_Fiber*f){
  sp_gc_wb((void*)f);
  f->storage=NULL;
}
void sp_Fiber_storage_empty(sp_Fiber*f){
  SP_GC_ROOT(f);
  sp_FiberStore*s=sp_FiberStore_new();
  sp_gc_wb((void*)f);
  f->storage=s;
}
/* A `Fiber.attr_accessor` attribute: the fiber's own table, which -- unlike
   `storage` -- a new fiber does not inherit (an attribute on a fresh fiber is
   nil, as an ivar on a fresh object is). */
sp_RbVal sp_Fiber_attr_get(sp_Fiber*f,sp_sym k){if(!f||!f->attrs)return sp_box_nil();return sp_FiberStore_get((sp_FiberStore*)f->attrs,k);}
void sp_Fiber_attr_set(sp_Fiber*f,sp_sym k,sp_RbVal v){if(!f)return;SP_GC_ROOT_RBVAL(v);SP_GC_ROOT(f); sp_gc_wb((void*)f);if(!f->attrs){f->attrs=sp_FiberStore_new();sp_gc_wb((void*)f);}sp_FiberStore_set((sp_FiberStore*)f->attrs,k,v);}   /* the store, not the head, is what the barrier has to follow: sp_FiberStore_new can collect */
/* Internal class name of the Fiber#kill signal. It is raised to unwind the
   fiber (running ensure blocks) but is excluded from every user rescue clause by
   the codegen (emit_begin), so only ensures run; the trampoline below recognizes
   it and terminates without propagating. Must stay in sync with the literal the
   codegen emits in src/codegen_stmt.c. */
#define SP_FIBER_KILL_CLS "FiberKillSignal"
/* the kill signal's message when it is aimed at a main fiber: fibers pass it
   on up instead of ending there (see sp_Fiber_kill) */
#define SP_FIBER_KILL_MAIN "main"

/* The inject slot is written by another OS thread (Thread#kill/#raise under the
   scheduler lock) but read lock-free by the target's own paths (the trampoline,
   Fiber.yield, sp_fiber_fire_inject_if_pending after a park). The flag alone is
   not enough: a second inject can arrive while the target is mid-consume, so the
   payload fields (inj_cls/inj_msg/inj_obj) would race with the consumer's reads
   and clears. Guard the whole slot with a spinlock folded into the high bit of
   the inject int: publishers and the consumer CAS the bit in, touch the payload,
   and release-store the new kind (which also drops the bit). The critical
   section is a handful of plain stores, so contention is a few spins at worst;
   the lock holder never takes the scheduler lock, so there is no ordering cycle
   with publishers that hold it. In the single-threaded build the atomics
   compile to plain ops on a never-contended slot. */
#define SP_INJECT_LOCK_BIT 0x40000000
#define SP_INJECT_PEEK(f) (SP_ATOMIC_LOAD(&(f)->inject, __ATOMIC_ACQUIRE) & ~SP_INJECT_LOCK_BIT)
/* Acquire the slot; returns the kind bits observed at lock time. */
static int sp_fiber_inject_lock(sp_Fiber*f){
  for(;;){
    int cur=SP_ATOMIC_LOAD(&f->inject,__ATOMIC_RELAXED);
    if(cur&SP_INJECT_LOCK_BIT)continue;   /* holder is mid-publish/consume; spin */
    if(SP_ATOMIC_CAS(&f->inject,&cur,cur|SP_INJECT_LOCK_BIT,0,
                                   __ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return cur;
  }
}
static void sp_fiber_inject_unlock(sp_Fiber*f,int kind){SP_ATOMIC_STORE(&f->inject,kind,__ATOMIC_RELEASE);}
/* Publish kind+payload atomically with respect to a concurrent consume. */
static void sp_fiber_inject_publish(sp_Fiber *f, int kind, const char *cls, const char *msg, void *obj) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_STR(msg);
  sp_fiber_inject_lock(f);
  f->inj_cls = cls; f->inj_msg = msg; f->inj_obj = obj;
  sp_fiber_inject_unlock(f, kind);
}

/* The slot's payload is taken, its lock held: the raise waiting first behind it
   moves into the slot (kind 3, a thread raise) and fires at the fiber's next
   check: a wait, a Thread.pass or a join, as CRuby raises a second pending
   interrupt at the thread's next blocking call and not in a loop that only
   computes, so no safe point is asked for here. With none waiting the slot
   is empty (kind 0). *out is the node to free once the lock is released. */
static int sp_fiber_inject_next(sp_Fiber*f,struct sp_fiber_inj**out){
  struct sp_fiber_inj*n=f->inj_qh;
  *out=n;
  if(!n){f->inj_cls=NULL;f->inj_msg=NULL;f->inj_obj=NULL;return 0;}
  f->inj_qh=n->next;if(!f->inj_qh)f->inj_qt=NULL;
  f->inj_cls=n->cls;f->inj_msg=n->msg;f->inj_obj=n->obj;
  return 3;
}

/* Raise the exception queued by sp_Fiber_raise / sp_Fiber_kill in the fiber's
   own context. Runs at the fiber's suspension point (sp_Fiber_yield) or, for an
   unstarted fiber, at body entry (the trampoline). inject==2 is a kill signal;
   inject==1 is an ordinary raise. Clears the slot (under the inject spinlock)
   first so a rescue/retry does not re-fire it. */
/* (an exception raised into a wait ends it: sp_sched_wait_span's mark) */
void sp_sched_wait_span(int on);
void sp_sched_kill_taken(sp_Fiber*f);
static void sp_fiber_consume_inject(sp_Fiber*f){SP_GC_ROOT(f);sp_sched_wait_span(0);struct sp_fiber_inj*nx=NULL;int kind=sp_fiber_inject_lock(f);const char*cl=f->inj_cls;const char*ms=f->inj_msg;void*ob=f->inj_obj;sp_fiber_inject_unlock(f,sp_fiber_inject_next(f,&nx));free(nx);if(kind==2){sp_sched_kill_taken(f);sp_raise_cls(SP_FIBER_KILL_CLS,(&("\xff")[1]));}else sp_fiber_reraise_inject(cl,ms,ob);/* kind 1 (Fiber#raise) and 3 (Thread#raise) both re-raise */}

/* Thread #kill / #raise support: the scheduler sets a pending inject on a target
   thread's fiber, then fires it (sp_fiber_fire_inject_if_pending) when that
   thread next runs -- in its own context, so its ensure blocks unwind on its own
   stack. sp_fiber_raise_kill_main unwinds a thread that kills itself
   through the fibers it resumed.
   A thread raise is inject==3, NOT 1: the trampoline must not consume it at
   body entry. A Thread#raise that lands before the body has run (the target
   was picked up but not yet started) would otherwise raise ahead of the body's
   own begin/rescue and escape as an unhandled thread exception; deferring it to
   the thread's next suspension point (sp_sched_block / sleep / Thread.pass /
   yield) delivers it inside the body, where its rescue/ensure can see it. */
void sp_fiber_set_raise_inject(sp_Fiber*f,const char*cls,const char*msg,void*obj){SP_GC_ROOT(f);SP_GC_ROOT_STR(msg);sp_fiber_inject_publish(f,3,cls,msg,obj);}
/* A raise into f from another thread's end (abort_on_exception, an exit, a
   #raise on main). With a raise or an exit in the slot it waits behind that
   one, first in first out, and each is raised at a check of f's after the one
   before it (sp_fiber_inject_next), as CRuby queues a thread's pending
   interrupts: an exit is never replaced by a raise that could be rescued, and
   a raise ahead of an exit is raised first. Read under the slot's lock, which
   the consumer takes too, so one it has just taken leaves room for this.
   Returns 0, with the slot and the queue as they were, where no node could be
   made for a raise that has to wait: the caller ends the program. */
int sp_fiber_set_raise_inject_behind_exit(sp_Fiber *f, const char *cls, const char *msg, void *obj) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_STR(msg);
  struct sp_fiber_inj *n = (struct sp_fiber_inj *)malloc(sizeof *n); /* (made ahead of the lock) */
  int kind = sp_fiber_inject_lock(f);
  if(!kind||!f->inj_cls){
    f->inj_cls=cls;f->inj_msg=msg;f->inj_obj=obj;
    sp_fiber_inject_unlock(f,3);free(n);return 1;
  }
  if(!n){sp_fiber_inject_unlock(f,kind);return 0;}
  n->next=NULL;n->cls=cls;n->msg=msg;n->obj=obj;
  if(f->inj_qt)f->inj_qt->next=n;else f->inj_qh=n;
  f->inj_qt=n;
  sp_fiber_inject_unlock(f,kind);
  return 1;
}
/* (#8702) The slot held across a step of the scheduler's own. A thread that
   parks under a lock other than the scheduler's checks for a pending inject
   and publishes itself BLOCKED with its slot held. sp_thread_deliver publishes
   the inject under the same lock and reads the target's state after it, so a
   delivery lands wholly before the check, and the thread raises, or after the
   park is published, and it is unparked. Hold answers the kind pending;
   release with that kind leaves the slot as it was. The holder takes no lock
   while it holds the slot. */
int sp_fiber_inject_hold(sp_Fiber*f){return sp_fiber_inject_lock(f);}
void sp_fiber_inject_release(sp_Fiber*f,int kind){sp_fiber_inject_unlock(f,kind);}
void sp_fiber_set_kill_inject(sp_Fiber*f){SP_GC_ROOT(f);sp_fiber_inject_publish(f,2,NULL,NULL,NULL);}
void sp_fiber_defer_inject(void){sp_Fiber*f=sp_fiber_current;if(f)f->inject_defer++;}
void sp_fiber_undefer_inject(void){sp_Fiber*f=sp_fiber_current;if(f&&f->inject_defer)f->inject_defer--;}
/* Thread.handle_interrupt's masks. The timing the masks of fiber f give an
   interrupt, as CRuby's pending-interrupt mask check finds it: the innermost
   frame with a key the interrupt is a kind of decides, by the key nearest the
   interrupt's class among its ancestors. A #raise is its exception's class; a
   #kill is no exception, and CRuby takes it for an Integer, so only Integer's
   ancestors (Object, Kernel, BasicObject among them) mask it. */
int sp_exc_nearest_cls(const char *raised, const char *const *targets, int n);   /* lib/sp_exc.c */
int (*sp_fiber_imask_match_fn)(const char *, void *, const char *const *, int);
const char *(*sp_fiber_imask_key_fn)(sp_RbVal);
static const char *const sp_kill_line[6] = { "Integer", "Numeric", "Comparable", "Object", "Kernel", "BasicObject" };
static int sp_imask_timing_of(const sp_imask *m, int is_kill, const char *cls, void *obj) {
  static const char *const root_line[] = { "Object", "Kernel", "BasicObject" };
  for (; m; m = m->prev) {
    if (is_kill) {
      for (int a = 0; a < 6; a++)
        for (int i = 0; i < m->n; i++) if (!strcmp(m->cls[i], sp_kill_line[a])) return m->mode[i];
      continue;
    }
    if (cls && sp_fiber_imask_match_fn) {
      int hit = sp_fiber_imask_match_fn(cls, obj, m->cls, m->n);
      if (hit >= 0) return m->mode[hit];
      if (hit != SP_IMASK_UNKNOWN_CLASS) continue;
    }
    /* (an exception's own line ends at Exception; Object, Kernel and
       BasicObject are above it) */
    const char *keys[64]; int map[64], nk = 0;
    for (int i = 0; i < m->n && nk < 64; i++) {
      int root = 0;
      for (int a = 0; a < 3; a++) if (!strcmp(m->cls[i], root_line[a])) root = 1;
      if (!root) { keys[nk] = m->cls[i]; map[nk++] = i; }
    }
    int hit = cls && nk ? sp_exc_nearest_cls(cls, keys, nk) : -1;
    if (hit >= 0 && (sp_exc_cls_matches(cls, keys[hit]))) return m->mode[map[hit]];
    for (int a = 0; a < 3; a++)
      for (int i = 0; i < m->n; i++) if (!strcmp(m->cls[i], root_line[a])) return m->mode[i];
  }
  return -1;
}
/* The masks of the logical thread, innermost entry first, kept on its home
   fiber: CRuby keeps them per thread, so a Fiber the thread resumes inside a
   mask runs under it, and a mask a Fiber enters stays in force after the
   Fiber yields or transfers away, until its block ends */
static sp_Fiber *sp_imask_home(void) {
  sp_Fiber *h = sp_thread_imask_home();
  return h ? h : &sp_fiber_root;
}
static int sp_imask_timing(int is_kill, const char *cls, void *obj) {
  const sp_Fiber *h = sp_imask_home();
  int t = h->imask ? sp_imask_timing_of(h->imask, is_kill, cls, obj) : -1;
  return t >= 0 ? t : SP_IMASK_IMMEDIATE;
}
static int sp_imask_any(void) { return sp_fiber_current && sp_imask_home()->imask != NULL; }
/* Do f's masks hold the interrupt pending in slot s now: at a blocking wait
   (blocking) only a :never holds it, elsewhere an :on_blocking too. A
   Fiber#raise (kind 1) is no interrupt of the thread's, and no mask holds it. */
static int sp_fiber_masked(sp_Fiber *f, sp_Fiber *s, int blocking) {
  (void)f;
  if (!sp_imask_any() || !s || !SP_INJECT_PEEK(s)) return 0;
  int kind = sp_fiber_inject_lock(s);
  const char *cl = s->inj_cls;
  void *ob = s->inj_obj;
  sp_fiber_inject_unlock(s, kind);
  if (kind != 2 && kind != 3) return 0;
  int t = sp_imask_timing(kind == 2, cl, ob);
  return t == SP_IMASK_NEVER || (t == SP_IMASK_ON_BLOCKING && !blocking);
}
/* The slot an interrupt of the running thread waits in: the fiber's own, or
   for one inside a Fiber the thread resumed, the thread's (below) */
static sp_Fiber *sp_fiber_inj_slot(sp_Fiber *f) {
  if (!f || SP_INJECT_PEEK(f) || f->thread_main || f == &sp_fiber_root) return f;
  return sp_thread_inject_home();
}
/* (a node of its own on the home fiber's list, so a mask a Fiber left
   suspended inside its block never points into that Fiber's stack; the
   block's end unlinks it, wherever it is in the list by then) */
void sp_fiber_imask_push(sp_imask *m) {
  if (!sp_fiber_current) return;
  sp_imask *e = malloc(sizeof *e);
  if (!e) sp_raise_cls("NoMemoryError", "failed to allocate memory");
  *e = *m;
  sp_Fiber *h = sp_imask_home();
  e->prev = h->imask; h->imask = e;
}
void sp_fiber_imask_pop(sp_imask *m) {
  if (!sp_fiber_current) return;
  for (sp_imask **p = &sp_imask_home()->imask; *p; p = &(*p)->prev)
    if ((*p)->cls == m->cls) { sp_imask *e = *p; *p = e->prev; free(e); return; }
}
int sp_fiber_imask_defers(int is_kill, const char *cls, void *obj) {
  if (!sp_imask_any()) return 0;
  int t = sp_imask_timing(is_kill, cls, obj);
  return t == SP_IMASK_NEVER || t == SP_IMASK_ON_BLOCKING;
}
/* Thread.pending_interrupt?(err): an interrupt of the running thread waits,
   one that is a kind of err where err names a class or module (a #kill is an
   Integer's) */
static int sp_inj_is_a(int kind, const char *cls, void *obj, const char *err) {
  if (!err) return 1;
  if (kind == 2) {
    for (int a = 0; a < 6; a++) if (!strcmp(err, sp_kill_line[a])) return 1;
    return 0;
  }
  if (cls && sp_fiber_imask_match_fn) {
    int hit = sp_fiber_imask_match_fn(cls, obj, &err, 1);
    if (hit != SP_IMASK_UNKNOWN_CLASS) return hit >= 0;
  }
  return sp_exc_cls_matches(cls, err);
}
int sp_fiber_pending_interrupt(const char *err) {
  sp_Fiber *s = sp_fiber_inj_slot(sp_fiber_current);
  if (!s || !SP_INJECT_PEEK(s)) return 0;
  /* (the classes are matched with the slot held) */
  if (err && sp_stack_headroom_low()) sp_stack_too_deep();
  int kind = sp_fiber_inject_lock(s), ans = 0;
  if (kind == 2 || kind == 3) {
    ans = sp_inj_is_a(kind, s->inj_cls, s->inj_obj, err);
    for (struct sp_fiber_inj *n = s->inj_qh; n && !ans; n = n->next) ans = sp_inj_is_a(3, n->cls, n->obj, err);
  }
  sp_fiber_inject_unlock(s, kind);
  return ans;
}
int sp_fiber_inject_deferred(void){sp_Fiber*f=sp_fiber_current;return f&&(f->inject_defer||sp_fiber_masked(f,sp_fiber_inj_slot(f),1));}
static void sp_fiber_fire_inject_at(int blocking){sp_Fiber*f=sp_fiber_current;if(!f||f->inject_defer)return;if(SP_INJECT_PEEK(f)){if(sp_fiber_masked(f,f,blocking))return;sp_fiber_consume_inject(f);return;}
  /* A #kill/#raise of a thread that is inside a Fiber it resumed: it is
     delivered in that fiber, and a kill goes on up to the thread's own. */
  if(f->thread_main||f==&sp_fiber_root)return;
  sp_Fiber*m=sp_thread_inject_home();if(!m||!SP_INJECT_PEEK(m)||sp_fiber_masked(f,m,blocking))return;
  SP_GC_ROOT(m);int kind=sp_fiber_inject_lock(m);const char*cl=m->inj_cls;const char*ms=m->inj_msg;void*ob=m->inj_obj;struct sp_fiber_inj*nx=NULL;sp_fiber_inject_unlock(m,sp_fiber_inject_next(m,&nx));free(nx);
  if(kind==2){sp_sched_kill_taken(m);sp_fiber_raise_kill_main();}else sp_fiber_reraise(cl,ms,ob);}
/* at a blocking wait (sleep, a join, a lock, a Queue, I/O) */
void sp_fiber_fire_inject_if_pending(void){sp_fiber_fire_inject_at(1);}
/* anywhere else the thread looks (Thread.pass, a preemption, a
   handle_interrupt block's ends) */
void sp_fiber_fire_inject_at_check(void){sp_fiber_fire_inject_at(0);}
/* Lock-free peek for the scheduler's pre-park checks (sp_sched_block etc.). */
int sp_fiber_inject_pending(sp_Fiber*f){return SP_INJECT_PEEK(f)!=0;}
SP_NORETURN void sp_fiber_raise_kill_main(void){sp_raise_cls(SP_FIBER_KILL_CLS,(&("\xff" SP_FIBER_KILL_MAIN)[1]));}
SP_NORETURN void sp_fiber_raise_kill_self(void){sp_raise_cls(SP_FIBER_KILL_CLS,(&("\xff")[1]));}
/* A fiber that just terminated cannot release its own stack while still running
   on it; park it in this TLS slot across the final sp_ctx_swap and reclaim it
   immediately at every context-switch landing site (sp_fiber_trampoline,
   sp_Fiber_resume, sp_Fiber_yield, sp_fiber_switch) before any Ruby code or GC
   can run, so the pointer never outlives the switch. */
static SP_TLS sp_Fiber *sp_fiber_dead = NULL;
static inline void sp_fiber_reap_dead(void) {
  sp_Fiber *d = sp_fiber_dead;
  if (d) { sp_fiber_dead = NULL; sp_fiber_release_stack(d); }
}
static void sp_fiber_trampoline(void){SP_CTX_ENTERED();sp_fiber_reap_dead();sp_Fiber*f=sp_fiber_current;jmp_buf base;if(setjmp(base)==0){sp_exc_arm(base);{int _inj=SP_INJECT_PEEK(f);if(_inj&&_inj!=3)sp_fiber_consume_inject(f);}/* a thread raise (3) defers to the body's first suspension point */f->body(f);sp_exc_disarm();}
else if((f->threw=sp_throw_left_walk())!=0){}   /* sp_Fiber_resume throws again */
else{const char*_cc=sp_exc_cur_cls();
  int killed=_cc&&!strcmp(_cc,SP_FIBER_KILL_CLS);
  /* a kill aimed at a main fiber goes on up to it, like an exception */
  const char*_km=killed?sp_exc_cur_msg():NULL;
  if(_km&&!strcmp(_km,SP_FIBER_KILL_MAIN)&&f!=sp_thread_main_fiber())killed=0;
  if(killed){
  /* killed: ensures already ran while unwinding; end without propagating,
     and #resume answers nil rather than whatever it last yielded */
  f->yielded_value=sp_box_nil();}
else{f->raised=1;f->raised_cls=_cc;f->raised_msg=sp_exc_cur_msg();f->raised_obj=sp_exc_cur_obj();}}f->state=3;f->saved_nroots=0;/* dead: the snapshot points into unwound frames; never mark it */sp_fiber_dead=f;if(f->transferred){
  /* back to the fiber it returns to, whose transfer answers the block's result */
  sp_Fiber*home=f->return_to&&f->return_to->state!=3?f->return_to:sp_thread_main_fiber();
  if(!home||home==f)home=sp_sched_home_fiber();
  home->resumed_value=f->yielded_value;
  sp_fiber_re_switch(f,home,0);
  if(f->exc_ctx)sp_exc_ctx_keep_cext(f->exc_ctx);
  if(home->exc_ctx)sp_exc_ctx_load(home->exc_ctx);
  sp_fiber_restore_roots(home);
  sp_fiber_current=home;
  SP_TSAN_SWITCH(home);sp_ctx_swap(&f->ctx,&home->ctx);}
else{SP_TSAN_SWITCH(f->caller_fiber);sp_ctx_swap(&f->ctx,&f->caller_ctx);}}
/* `$~` at a switch from one fiber to another: the registers go to the fiber
   whose they are, and the other's come back (sp_re_slot_save/_load). A fiber
   that shares (re_shared) runs in the registers of the one that entered it
   (`enter`: a resume or a transfer into it, not a return to it). */
static sp_Fiber*sp_fiber_re_eff(sp_Fiber*f){return f->re_shared&&f->re_owner?f->re_owner:f;}
/* The fiber whose registers are live: an Enumerator's generator records it
   when it is made (sp_Enumerator_new_gen), and runs in it */
sp_Fiber*sp_fiber_re_home(void){return sp_fiber_current?sp_fiber_re_eff(sp_fiber_current):NULL;}
/* lib/sp_cold.c: the count of trap procs open on fibers, whose signals'
   claims go with their fiber at a switch */
extern int sp_sig_nopen;
void sp_sig_fiber_switch(sp_Fiber*from,sp_Fiber*to);
static void sp_fiber_re_switch(sp_Fiber*from,sp_Fiber*to,int enter){
  /* (not at a switch of the scheduler's, `enter` 2: a trap proc that sleeps
     or waits while another thread runs is still running) */
  if(SP_UNLIKELY(enter!=2&&SP_ATOMIC_LOAD(&sp_sig_nopen,__ATOMIC_RELAXED)))sp_sig_fiber_switch(from,to);
  sp_Fiber*ef=sp_fiber_re_eff(from);
  /* (the trap thread's runs in the one that entered it; an Enumerator's
     bound to no fiber yet, in the first one that enters it) */
  if(enter&&to->re_shared&&(to->re_shared==1||!to->re_owner)&&to!=ef){sp_gc_wb((void*)to);to->re_owner=ef;}
  sp_Fiber*et=sp_fiber_re_eff(to);
  if(ef==et)return;
  /* A fiber that has no slot and no match leaves it NULL: loading NULL is
     loading no match. Made at every first switch, it was a 512-byte calloc
     per fiber in a program that never matched a regexp. */
  if(ef->re_slot||sp_re_slot_needed()){
    if(!ef->re_slot)ef->re_slot=sp_re_slot_new();
    /* (the slot is ef's, whose scan marks its strings: remembered, as ef may
       be neither of the two whose roots the switch saves) */
    sp_gc_wb((void*)ef);
    sp_re_slot_save(ef->re_slot);
  }
  sp_re_slot_load(et->re_slot);
}
/* A fiber belongs to the thread that made it (CRuby's rule). */
static void sp_fiber_check_thread(sp_Fiber*f){
  if(f->owner&&f->owner!=sp_thread_owner_id())
    sp_raise_cls("FiberError","fiber called across threads");
}
/* f is waiting in its #resume of a fiber on the running chain. */
static int sp_fiber_resuming(sp_Fiber*f){
  for(sp_Fiber*g=sp_fiber_current;g;){
    if(g->resumer){if(g->resumer==f)return 1;g=g->resumer;}
    else g=g->return_to;
  }
  return 0;
}
/* CRuby's refusals for a resume target, in its order. A root fiber has no
   stack and is never resumable: it is current, resuming, or transferring.
   That holds for the main thread's root asked from another thread too, which
   is not this worker's root, so the test is the missing stack. */
static void sp_fiber_check_resume(sp_Fiber*f){
  if(f->state==3)sp_raise_cls("FiberError","attempt to resume a terminated fiber");
  if(f==sp_fiber_current)sp_raise_cls("FiberError","attempt to resume the current fiber");
  if(f->resumer)sp_raise_cls("FiberError","attempt to resume a resumed fiber (double resume)");
  if(sp_fiber_resuming(f))sp_raise_cls("FiberError","attempt to resume a resuming fiber");
  if(f->transferred||f==&sp_fiber_root||!f->stack)sp_raise_cls("FiberError","attempt to resume a transferring fiber");
  if(f->state==1)sp_raise_cls("FiberError","attempt to resume a resumed fiber (double resume)");
}
/* f runs next, entered from prev: whose Thread#[] slots it has */
static void sp_fiber_slots_enter(sp_Fiber *f, sp_Fiber *prev) {
  f->slots_in = f == &sp_fiber_root || f->thread_main ? NULL : f->walk ? prev->slots_in : f;
  sp_thread_slots_publish(f->slots_in);
}
sp_RbVal sp_Fiber_resume(sp_Fiber*f,sp_RbVal val){SP_GC_ROOT_RBVAL(val);SP_GC_ROOT(f);sp_fiber_check_thread(f);sp_fiber_check_resume(f);f->resumed_value=val;sp_Fiber*prev=sp_fiber_current;sp_fiber_re_switch(prev,f,1);sp_fiber_save_roots(prev);sp_fiber_restore_roots(f);if(!prev->exc_ctx)prev->exc_ctx=sp_exc_ctx_new();sp_exc_ctx_save(prev->exc_ctx);sp_exc_ctx_load(f->exc_ctx);f->resumer=prev;sp_fiber_slots_enter(f,prev);sp_fiber_current=f;SP_TSAN_SET_CALLER(f,prev);SP_TSAN_SWITCH(f);if(f->state==0){f->state=1;sp_ctx_make(&f->ctx,f->stack+sp_fiber_guard(),f->stack_size,sp_fiber_trampoline);sp_ctx_swap(&f->caller_ctx,&f->ctx);}
else{f->state=1;sp_ctx_swap(&f->caller_ctx,&f->ctx);}f->resumer=NULL;sp_fiber_re_switch(f,prev,0);sp_exc_ctx_save(f->exc_ctx);sp_exc_ctx_load(prev->exc_ctx);if(f->state!=3)sp_fiber_save_roots(f);sp_fiber_restore_roots(prev);sp_fiber_current=prev;sp_thread_slots_publish(prev->slots_in);sp_fiber_reap_dead();
  if(SP_UNLIKELY(f->threw)){int kind=f->threw-1;f->threw=0;sp_throw(f->thrown_tag,kind,f->thrown);}
  if(f->raised){f->raised=0;const char*rc=f->raised_cls;const char*rm=f->raised_msg;void*ro=f->raised_obj;f->raised_cls=NULL;f->raised_msg=NULL;f->raised_obj=NULL;sp_fiber_reraise(rc,rm,ro);}return f->yielded_value;}
/* Fiber.yield is only valid inside a fiber entered via #resume. The root fiber
   was never resumed, and a fiber entered via #transfer has no resumer to return
   to (its caller_ctx is unset) -- yielding from either would swap to a garbage
   context, so raise instead (matching CRuby's FiberError). */
sp_RbVal sp_Fiber_yield(sp_RbVal val){SP_GC_ROOT_RBVAL(val);sp_Fiber*f=sp_fiber_current;if(f==&sp_fiber_root||f->transferred){sp_raise_cls("FiberError","attempt to yield on a not resumed fiber");}f->yielded_value=val;f->state=2;SP_TSAN_SWITCH(f->caller_fiber);sp_ctx_swap(&f->ctx,&f->caller_ctx);sp_fiber_reap_dead();if(!f->inject_defer&&SP_INJECT_PEEK(f)&&!sp_fiber_masked(f,f,0))sp_fiber_consume_inject(f);return f->resumed_value;}
sp_bool sp_Fiber_alive(sp_Fiber*f){return f->state!=3;}
/* A main fiber -- the root (no stack of its own) or a Thread's -- is
   blocking; a Fiber.new one only when asked to be. */
sp_bool sp_Fiber_blocking_p(sp_Fiber*f){
  return f->stack==NULL||f->thread_main||f->blocking;
}
sp_Fiber*sp_Fiber_at(sp_Fiber*f,const char*file,sp_int line){if(f){f->birth_file=file;f->birth_line=line;}return f;}
/* Fiber#inspect: CRuby's #<Fiber:0xADDR file:line (status)>. Only the
   running fiber is "resumed"; one waiting in #resume of another is
   "suspended by resuming". */
const char*sp_Fiber_inspect(sp_Fiber*f){
  extern const char*sp_sprintf(const char*fmt,...);
  if(!f)return "nil";
  const char*st="suspended";
  if(f->state==0&&f!=&sp_fiber_root)st="created";
  else if(f->state==3)st="terminated";
  else if(f==sp_fiber_current)st="resumed";
  else for(sp_Fiber*g=sp_fiber_current->resumer;g;g=g->resumer)if(g==f){st="suspended by resuming";break;}
  if(f->birth_file)
    return sp_sprintf("#<Fiber:0x%016llx %s:%lld (%s)>",(unsigned long long)(uintptr_t)f,f->birth_file,(long long)f->birth_line,st);
  return sp_sprintf("#<Fiber:0x%016llx (%s)>",(unsigned long long)(uintptr_t)f,st);
}
/* Fiber#raise: queue an exception, then resume the fiber so its suspension point
   (or body entry) raises it. An unhandled raise propagates to this caller via
   sp_Fiber_resume's re-raise, exactly like an exception raised by the body. */
sp_RbVal sp_Fiber_raise(sp_Fiber*f,const char*cls,const char*msg,void*obj){SP_GC_ROOT(f);SP_GC_ROOT_STR(msg);
  if(f->state==3){sp_raise_cls("FiberError","dead fiber called");}
  /* Never resumed: there is no fiber context to deliver into, so CRuby refuses
     rather than raising the exception somewhere. Delivering it in the CALLER
     instead -- which is what resuming an unstarted fiber with the injection
     queued did -- made a `rescue FiberError` around fiber setup miss, and
     handed the caller the wrong class (#3468). Note Fiber#kill is different
     and stays a no-op here: an unborn fiber has nothing to unwind. */
  if(f->state==0){sp_raise_cls("FiberError","cannot raise exception on unborn fiber");}
  if(f->stack&&(obj||msg))sp_gc_wb((void*)f);
  sp_fiber_inject_publish(f,1,cls,msg,obj);   /* same-thread, but keep the slot discipline uniform */
  return sp_Fiber_resume(f,sp_box_nil());
}
/* Fiber#kill: terminate the fiber, running its ensure blocks. A suspended fiber
   is resumed with a kill signal that unwinds it (ensures run, user rescues are
   bypassed) until the trampoline terminates it. An unstarted fiber never ran its
   body, so it is just marked dead. Returns the fiber, matching CRuby. */
sp_Fiber*sp_Fiber_kill(sp_Fiber*f){SP_GC_ROOT(f);
  /* A main fiber: the root (no stack of its own) or a Thread's own fiber. */
  int main_fiber=f->stack==NULL||f->thread_main;
  /* the running thread's: the root only counts on the main thread */
  int ours=f->stack==NULL?sp_thread_main_fiber()==NULL:f==sp_thread_main_fiber();
  /* Killing the main fiber of the program or of a Thread ends that program
     or thread, as in CRuby: the signal unwinds every fiber on the way. */
  if(main_fiber&&ours)
    sp_fiber_raise_kill_main();
  /* Another thread's fiber is refused before anything is queued on it,
     with CRuby's messages. */
  if(main_fiber)sp_raise_cls("FiberError","attempt to resume a transferring fiber");
  sp_fiber_check_thread(f);
  /* a fiber killing itself unwinds right here */
  if(f==sp_fiber_current)sp_fiber_raise_kill_self();
  if(f->state==3)return f;             /* already dead: no-op */
  if(f->state==0){f->state=3;sp_fiber_release_stack(f);return f;}/* unstarted: nothing to unwind */
  sp_fiber_inject_publish(f,2,NULL,NULL,NULL);
  sp_Fiber_resume(f,sp_box_nil());     /* runs ensures; the trampoline terminates it */
  return f;
}
/* Core of #transfer: switch to f and do all the save/restore, but leave f's
   unhandled termination exception PENDING in f->raised for the caller to
   consume. sp_Fiber_transfer re-raises it (Fiber semantics); the thread
   scheduler captures it instead (sp_Fiber_transfer_catch). */
/* CRuby's refusals for a transfer target. The root fiber passes, and so does
   a live fiber already entered by transfer (what the scheduler switches to). */
static void sp_fiber_check_transfer(sp_Fiber*f){
  /* the main thread's root, from another thread: it has no owner to check */
  if(!f->stack&&sp_thread_main_fiber())sp_raise_cls("FiberError","fiber called across threads");
  if(f==&sp_fiber_root||f==sp_fiber_current)return;
  if(f->state==3)sp_raise_cls("FiberError","dead fiber called");
  if(f->transferred)return;
  if(f->state==2)sp_raise_cls("FiberError","attempt to transfer to a yielding fiber");
  /* resuming: waiting in #resume of a fiber on the running chain. One that
     is only suspended in its own transfer may be transferred back to. */
  if (sp_fiber_resuming(f)) sp_raise_cls("FiberError", "attempt to transfer to a resuming fiber");
}
/* The switch itself, past CRuby's checks: save prev's (the current fiber's)
   context and run f. Inlined, so a transfer costs what it did before the
   scheduler's switch shared it. enter: 1 for a transfer, 2 for the
   scheduler's. The caller roots f. */
static SP_INLINE sp_RbVal sp_fiber_switch(sp_Fiber*f,sp_Fiber*prev,sp_RbVal val,int enter){f->resumed_value=val;sp_fiber_re_switch(prev,f,enter);
  sp_fiber_save_roots(prev);sp_fiber_restore_roots(f);if(!prev->exc_ctx)prev->exc_ctx=sp_exc_ctx_new();sp_exc_ctx_save(prev->exc_ctx);sp_exc_ctx_load(f->exc_ctx);sp_fiber_current=f;SP_TSAN_SWITCH(f);if(f->state==0&&f!=&sp_fiber_root){f->state=1;f->transferred=1;sp_ctx_make(&f->ctx,f->stack+sp_fiber_guard(),f->stack_size,sp_fiber_trampoline);sp_ctx_swap(&prev->ctx,&f->ctx);}
else{/* the root fiber is the implicit running coroutine: it has no mmap'd
   stack/body, so it must never be ctx_make'd. Its context was already
   saved into root.ctx by the first transfer away from it, so transferring
   back just swaps to that saved context. */f->state=1;sp_ctx_swap(&prev->ctx,&f->ctx);}/* Do NOT re-save f's exception context or roots here, and do NOT reload prev's:
   whoever switched back to prev (sp_fiber_switch or sp_fiber_trampoline) already
   saved its own state (if alive), loaded prev->exc_ctx, restored prev's roots,
   and set sp_fiber_current = prev before swapping to &prev->ctx. */sp_fiber_current=prev;sp_fiber_reap_dead();return prev->resumed_value;}
static sp_RbVal sp_Fiber_transfer_core(sp_Fiber*f,sp_RbVal val){SP_GC_ROOT(f);sp_fiber_check_thread(f);sp_fiber_check_transfer(f);sp_Fiber*prev=sp_fiber_current;
  /* it returns where its transferrer would: to that fiber if it was resumed */
  if (f != &sp_fiber_root && f != prev) {
    if (f->stack) sp_gc_wb((void *)f);
    f->return_to = prev->resumer ? prev : prev->return_to;
  }
  /* TSan's caller is set by the transfer, not by the scheduler's switch back:
     a resumed fiber's caller is its resumer, which its Fiber.yield goes to */
  SP_TSAN_SET_CALLER(f,prev);
  sp_fiber_slots_enter(f,prev);
  sp_RbVal r=sp_fiber_switch(f,prev,val,1);
  sp_thread_slots_publish(prev->slots_in);
  return r;}
/* A green thread's switch back to the fiber that ran it (sp_sched.c). That
   may be a Fiber the main thread resumed, which a transfer would refuse (it
   is the main thread's, and resumed), and it is not the green thread's to
   return to when its body ends, so it leaves return_to alone, and under TSan
   caller_fiber too. */
void sp_fiber_sched_switch(sp_Fiber*f){SP_GC_ROOT(f);sp_fiber_switch(f,sp_fiber_current,sp_box_nil(),2);}
sp_RbVal sp_Fiber_transfer(sp_Fiber*f,sp_RbVal val){SP_GC_ROOT_RBVAL(val);SP_GC_ROOT(f);sp_RbVal r=sp_Fiber_transfer_core(f,val);if(f->raised){f->raised=0;const char*rc=f->raised_cls;const char*rm=f->raised_msg;void*ro=f->raised_obj;f->raised_cls=NULL;f->raised_msg=NULL;f->raised_obj=NULL;sp_fiber_reraise(rc,rm,ro);}return r;}
/* resume / transfer that also tell the body how many values were passed */
sp_RbVal sp_Fiber_resume_n(sp_Fiber*f,sp_RbVal val,int argc){SP_GC_ROOT(f);f->pass_kw=argc>=0&&(argc&SP_PASS_KW);f->pass_argc=argc<0?argc:argc&~SP_PASS_KW;sp_RbVal r=sp_Fiber_resume(f,val);f->pass_argc=-1;f->pass_kw=0;return r;}
sp_RbVal sp_Fiber_transfer_n(sp_Fiber*f,sp_RbVal val,int argc){SP_GC_ROOT(f);f->pass_kw=argc>=0&&(argc&SP_PASS_KW);f->pass_argc=argc<0?argc:argc&~SP_PASS_KW;sp_RbVal r=sp_Fiber_transfer(f,val);f->pass_argc=-1;f->pass_kw=0;return r;}
/* Thread scheduler transfer: on f's unhandled termination exception, hand the
   (cls,msg,obj) back through *out_* and set *out_raised, rather than re-raising
   in the caller (the scheduler stores it on the green thread for #join/#value).
   A non-terminating transfer (f yielded back) leaves *out_raised 0.
   The thread's fiber returns to no fiber: the fibers it transfers to end in
   it, and its own body ends where its yields go, in the fiber that ran it
   (sp_sched_home_fiber). The main thread may run it from inside a Fiber,
   whose chain is not the thread's. When the thread stopped inside a Fiber
   it resumed, `at`, the switch goes there, still with f's bookkeeping. */
sp_RbVal sp_Fiber_transfer_catch(sp_Fiber*f,sp_Fiber*at,sp_RbVal val,int*out_raised,const char**out_cls,const char**out_msg,void**out_obj){SP_GC_ROOT_RBVAL(val);SP_GC_ROOT(f);sp_Fiber*prev=sp_fiber_current;f->return_to=NULL;sp_RbVal r;
  if(at){SP_GC_ROOT(at);r=sp_fiber_switch(at,prev,val,2);}
  else{sp_fiber_check_thread(f);sp_fiber_check_transfer(f);SP_TSAN_SET_CALLER(f,prev);r=sp_fiber_switch(f,prev,val,2);}
  *out_raised=f->raised;if(f->raised){f->raised=0;*out_cls=f->raised_cls;*out_msg=f->raised_msg;*out_obj=f->raised_obj;f->raised_cls=NULL;f->raised_msg=NULL;f->raised_obj=NULL;}return r;}

void sp_mark_fiber_root_storage(void){if(sp_fiber_root.storage)sp_gc_mark(sp_fiber_root.storage);if(sp_fiber_root.attrs)sp_gc_mark(sp_fiber_root.attrs);sp_re_slot_mark(sp_fiber_root.re_slot);}
