/* fx_tu.c -- the definitions a spinel-generated translation unit supplies.

   libspinel_rt.a leaves some symbols to the generated TU: the symbol table,
   the class-name table, the user exception table and the init hooks. Fluxpinel
   alone has no generated TU, so this file supplies a generic version of
   them. It knows only the builtin classes.

   The host build (FX_KERNEL) puts a kernel into the same TU: a program
   that spinel emits as a library (docs/design.md, section 3.6). The kernel
   supplies the symbol table, the class names and the user exception
   table, and sets the hooks of the runtime for its classes. Fluxpinel keeps
   those hooks (fx_kernel_hooks) and sets its own, which call them for a
   class of the kernel. FX_KERNEL names the init function of the kernel
   (spinel --ext-init NAME).

   spinel_rt.h declares these hooks static. Include this file into the one
   TU that uses the runtime; do not compile it on its own. */

#include "fx_tu.h"

/* A class of the kernel, in the host build. */
static int fx_kernel_cls(sp_int cls_id) { return cls_id >= 0 && cls_id < FX_CLS_BASE; }

/* The hooks that the kernel sets for its classes. All are NULL in a build
   with no kernel. */
static struct {
  const char *(*class_name)(sp_Class c);
  const char *(*class_display)(sp_Class c);   /* set in a kernel that has a class with no name (Class.new) */
  void (*mark)(void);
  const char *(*obj_cls_name)(int cls_id);
  int (*bsub_cls)(sp_RbVal v);
  sp_RbVal (*obj_to_s)(int cls_id, void *p, int *found);
  sp_RbVal (*obj_inspect)(int cls_id, void *p, int *found);
  int (*class_is_module)(sp_Class c);
  int (*class_kind_of_name)(int cls_id, const char *name);
  sp_RbVal (*class_cmp)(sp_RbVal a, sp_RbVal b);
  const char *(*exc_parent)(const char *name);
  sp_RbVal (*to_ary)(sp_RbVal v);
  int (*has_to_ary)(sp_RbVal v);
  sp_RbVal (*to_a)(sp_RbVal v);
  sp_int (*to_int)(int cls_id, void *p, int *ok);
  sp_RbVal (*to_str)(int cls_id, void *p, int *found);
  const char *(*to_path)(int cls_id, void *p);
  sp_user_binop_fn binop;
  sp_user_coerce_fn coerce;
  sp_obj_cmp_fn cmp;
  int (*builtin_cmp)(sp_RbVal a, sp_RbVal b, sp_int *c, sp_bool *ok);
  sp_obj_hash_fn hash;
  sp_obj_eql_fn eql;
} fx_kernel_hooks;

/* The class of the kernel of an instance of its subclass of Array, Hash,
   String, Range or Time, which is boxed as that builtin; -1 for any other
   value. */
static int fx_kernel_bsub(sp_RbVal v) {
  return fx_kernel_hooks.bsub_cls && v.tag == SP_TAG_OBJ && v.cls_id < 0 ? fx_kernel_hooks.bsub_cls(v) : -1;
}

#ifndef FX_KERNEL
/* ---- symbols: dynamic interning only (no symbols known at build time) ---- */

static const char *sp_dyn_syms0[SP_DYN_SYMS_MAX];
static const char **sp_dyn_syms = sp_dyn_syms0;
static int sp_dyn_cap = SP_DYN_SYMS_MAX;
static int sp_ndyn = 0;

static SP_NOINLINE SP_COLD void sp_dyn_syms_grow(void) {
  int nc = sp_dyn_cap > 0 ? sp_dyn_cap * 2 : 64;
  const char **np = (const char **)malloc(sizeof(*np) * (size_t)nc);
  if (!np) sp_raise_cls("NoMemoryError", "failed to grow the symbol table");
  memcpy(np, sp_dyn_syms, sizeof(*np) * (size_t)sp_ndyn);
  sp_dyn_syms = np;
  sp_dyn_cap = nc;
}

/* Symbol names live for the process. Only a name with an embedded NUL
   needs an aligned header to record the length. */
static const char *fx_sym_text(const char *s, size_t n) {
  static char *at;
  static size_t room;
  const size_t hdr = n && memchr(s, 0, n) ? sizeof(sp_str_hdr) : 0;
  if (n > SIZE_MAX - hdr - 2 || (hdr && n > UINT32_MAX >> 3))
    sp_raise_cls("NoMemoryError", "failed to grow the symbol table");
  const size_t need = hdr + n + 2, pad = hdr ? (-(uintptr_t)at & (_Alignof(sp_str_hdr) - 1)) : 0;
  char *p;
  if (need >= 1024) {
    p = (char *)malloc(need);
  } else if (need + pad <= room) {
    p = at + pad;
    at += pad + need;
    room -= pad + need;
  } else {
    enum { BLOCK = 32 * 1024 };
    if ((p = (char *)malloc(BLOCK))) { at = p + need; room = BLOCK - need; }
  }
  if (!p) sp_raise_cls("NoMemoryError", "failed to grow the symbol table");
  if (hdr) {
    *(sp_str_hdr *)(void *)p = (sp_str_hdr){ .size = (uint32_t)n + 1, .len = (uint32_t)n };
    p += hdr;
  }
  *p++ = (char)(hdr ? SP_STR_MARKER_STATIC_HDR : SP_STR_MARKER_STATIC);
  if (n) memcpy(p, s, n);
  p[n] = 0;
  return p;
}

static const char *sp_sym_to_s(sp_sym id) {
  if (id >= 0 && id < sp_ndyn) return sp_dyn_syms[id];
  return sp_str_empty;
}

/* The index of the names: an open-addressed table of symbol + 1 (0: an
   empty slot). It holds at most half its slots, and doubles past that. */
static int *sp_sym_index;
static uint32_t sp_sym_index_mask;

static uint32_t sp_sym_hash(const char *s, size_t n) {
  uint32_t h = 2166136261u;   /* FNV-1a */
  for (size_t i = 0; i < n; i++) h = (h ^ (uint8_t)s[i]) * 16777619u;
  return h;
}

static void sp_sym_index_put(int id) {
  const char *c = sp_dyn_syms[id];
  uint32_t i = sp_sym_hash(c, sp_str_byte_len(c)) & sp_sym_index_mask;
  while (sp_sym_index[i]) i = (i + 1) & sp_sym_index_mask;
  sp_sym_index[i] = id + 1;
}

static SP_NOINLINE SP_COLD void sp_sym_index_grow(void) {
  uint32_t cap = sp_sym_index ? (sp_sym_index_mask + 1) * 2 : 1024;
  free(sp_sym_index);
  sp_sym_index = (int *)calloc(cap, sizeof *sp_sym_index);
  if (!sp_sym_index) sp_raise_cls("NoMemoryError", "failed to grow the symbol table");
  sp_sym_index_mask = cap - 1;
  for (int i = 0; i < sp_ndyn; i++) sp_sym_index_put(i);
}

/* s may be NULL when n is 0: prism gives no bytes for the empty symbol. */
static sp_sym sp_sym_intern_n(const char *s, size_t n) {
  if ((uint32_t)sp_ndyn * 2 >= sp_sym_index_mask) sp_sym_index_grow();
  uint32_t i = sp_sym_hash(s, n) & sp_sym_index_mask;
  for (int e; (e = sp_sym_index[i]); i = (i + 1) & sp_sym_index_mask) {
    const char *c = sp_dyn_syms[e - 1];
    if (sp_str_byte_len(c) == n && (n == 0 || memcmp(c, s, n) == 0)) return (sp_sym)(e - 1);
  }
  if (sp_ndyn >= sp_dyn_cap) sp_dyn_syms_grow();
  sp_dyn_syms[sp_ndyn] = fx_sym_text(s, n);
  sp_sym_index[i] = sp_ndyn + 1;
  return (sp_sym)sp_ndyn++;
}

static sp_sym sp_sym_intern(const char *s) { return sp_sym_intern_n(s, s ? strlen(s) : 0); }
#endif

/* prism gives no bytes for the empty symbol, so s is NULL when n is 0. The
   intern of a kernel reads s[0], so the walker interns through this. */
static sp_sym fx_sym_intern_n(const char *s, size_t n) { return sp_sym_intern_n(n ? s : "", n); }

/* ---- classes: Spinel builtins (SP_BUILTIN_CLASS_ID_LO / SPAN) via
   lib/sp_exc.c, plus the 7 Fluxpinel-only builtins without a numeric id in
   SP_BUILTIN_CLASSES(X) at FX_EXTRA_BUILTIN_BASE, clear of Spinel's span. ---- */

static const char *const fx_extra_builtin_names[] = {
  SPL("Monitor"), SPL("Random"), SPL("Addrinfo"), SPL("Socket::Option"),
  SPL("OpenStruct"), SPL("ARGF.class"), SPL("File::Stat"),
};
#define FX_NEXTRA_BUILTINS ((int)(sizeof fx_extra_builtin_names / sizeof fx_extra_builtin_names[0]))
_Static_assert(FX_EXTRA_BUILTIN_BASE <= -SP_BUILTIN_CLASS_ID_LO - SP_BUILTIN_CLASS_ID_SPAN &&
               FX_EXTRA_BUILTIN_BASE - FX_NEXTRA_BUILTINS > SP_CLASS_NIL_ID,
               "FX_EXTRA_BUILTIN_BASE overlaps Spinel builtin span or SP_CLASS_NIL_ID");
#define FX_BUILTIN_NAME_SLOTS (SP_BUILTIN_CLASS_ID_SPAN + FX_NEXTRA_BUILTINS)

/* The i-th slot across Spinel's numeric builtin ids and Fluxpinel's extras,
   or NULL for an unused Spinel id slot. */
static const char *fx_builtin_name_at(int i) {
  if (i >= 0 && i < SP_BUILTIN_CLASS_ID_SPAN) {
    const char *n = sp_builtin_class_to_s(-SP_BUILTIN_CLASS_ID_LO - i);
    return (n && n[0]) ? n : NULL;
  }
  int ei = i - SP_BUILTIN_CLASS_ID_SPAN;
  return (ei >= 0 && ei < FX_NEXTRA_BUILTINS) ? fx_extra_builtin_names[ei] : NULL;
}

/* The printed name of builtin class id (with SPL marker byte), or NULL. */
static const char *fx_builtin_name_of_id(sp_int id) {
  const char *n = sp_builtin_class_to_s(id);
  if (n && n[0]) return n;
  if (id <= FX_EXTRA_BUILTIN_BASE && id > FX_EXTRA_BUILTIN_BASE - FX_NEXTRA_BUILTINS)
    return fx_extra_builtin_names[FX_EXTRA_BUILTIN_BASE - id];
  return NULL;
}

/* The runtime id of a builtin class name, or 0. */
static sp_int fx_builtin_id(const char *name) {
  sp_int id = sp_builtin_id_of_name(name);
  if (id != SP_CLASS_NIL_ID) return id;
  for (int i = 0; i < FX_NEXTRA_BUILTINS; i++)
    if (!strcmp(fx_extra_builtin_names[i], name)) return FX_EXTRA_BUILTIN_BASE - i;
  return 0;
}

/* The walker names its own classes (ids >= FX_CLS_BASE) through this
   hook. */
static const char *(*fx_class_name_hook)(sp_int cls_id);

static const char *fx_class_to_s(sp_Class c) {
  if (sp_class_nil_p(c)) return SPL("nil");
  if (c.name) return c.name;
  if (fx_kernel_cls(c.cls_id) && fx_kernel_hooks.class_name) return fx_kernel_hooks.class_name(c);
  if (c.cls_id >= 0 && fx_class_name_hook) return fx_class_name_hook(c.cls_id);
  if (sp_class_sclass_p(c)) {
    sp_Class b = { sp_sclass_base_id(c.cls_id), NULL };
    return sp_sprintf(SPL("#<Class:%s>"), sp_class_display_fn ? sp_class_display_fn(b) : fx_class_to_s(b));
  }
  const char *bn = fx_builtin_name_of_id(c.cls_id);
  if (bn) return bn;
  /* an exception class that only the runtime names (LoadError): the walker
     gave it an id below the table */
  if (fx_class_name_hook) return fx_class_name_hook(c.cls_id);
  return sp_str_empty;
}

#ifdef FX_KERNEL
/* the name that the runtime asks for (kernel_prelude.h) */
const char *fx_class_to_s_any(sp_Class c) { return fx_class_to_s(c); }
#else
static const char *sp_class_to_s(sp_Class c) { return fx_class_to_s(c); }

/* ---- exceptions: no user exception classes ---- */

const sp_int sp_exc_subclass_count = 0;
const sp_int sp_exc_subclass_ids[] = { 0 };
#endif

/* ---- the walker lock ----

   The state of the walker (L) is not shared between OS threads. A green
   thread holds this lock while it runs walker code: the body of a Thread
   of the program (fx_fiber_body), a call of the kernel into Fluxpinel
   (fx_api_*), and a hook that the runtime calls on a value of the program.
   A wait in the runtime (I/O, sleep, a Queue) gives the lock up for its
   time (FX_UNLOCKED), as a call of an entry of the kernel does, so that
   the other sessions and threads run.

   The lock is a Monitor of the runtime: a waiter parks in the scheduler
   and frees its worker, and the owner takes the lock again at a nested
   entry (a hook called from walker code). FX_TRY_PUSH records the depth,
   and FX_TRY_LANDED puts it back: a raise from an unlocked wait lands in
   a frame that holds the lock. */

#ifdef SP_THREADS
static sp_mutex *fx_walker_lock;

/* The runtime owns a Mutex per Fiber, and the walker lock is the thread's:
   a Fiber of the program runs walker code under the lock that the Fiber
   that resumed it took. The running Fiber of the owner thread takes the
   name of the owner before a lock or an unlock. Only the owner thread
   writes owner_fiber. */
static void fx_lock_adopt(void) {
  if (SP_ATOMIC_LOAD(&fx_walker_lock->owner, __ATOMIC_RELAXED) == sp_Thread_current())
    SP_ATOMIC_STORE(&fx_walker_lock->owner_fiber, sp_fiber_current_uid(), __ATOMIC_RELAXED);
}

/* Mutex#lock raises ThreadError in a trap proc, as CRuby's does. That rule
   is for a Mutex of the program. A trap proc is walker code, and it takes
   the walker lock again after a wait, so the lock is taken with the trap
   depth of the thread put aside. */
/* The threads that wait for the lock another thread holds. The holder gives
   the lock up for a turn at a poll once per quantum while one waits
   (fx_lock_slice): the host build has several workers, and nothing else
   makes a computing main let go, so a thread that woke, or the trap thread
   with a proc to run, waited for main's next wait. At one worker the
   monitor's preemption of main gives the turns already (sp_safepoint), and
   the count stays at zero for a program whose threads wait on their own. */
static volatile int fx_lock_waiters;
static double fx_lock_slice_at;
/* For the watch of a host build (walk.c): main waits for the lock, and how
   many times a thread that waited has got it */
static volatile int fx_lock_main_waits;
static volatile unsigned fx_lock_turns;
#define FX_LOCK_SLICE_SEC 0.01
static double fx_mono_now(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
#ifdef FX_KERNEL
static int fx_load_path_used;          /* global.c: the program has read $LOAD_PATH */
static SP_COLD SP_NOINLINE void fx_load_path_enter(void);
static SP_COLD SP_NOINLINE void fx_load_path_leave(void);
static int fx_lock_depth(void);
#endif
/* The stack of a wait for the lock. An overflow in the wait left the thread
   counted among the waiters and the lock's own lock taken, and one on the way
   back from a Mutex#lock left the Mutex locked: who gives the lock up has
   touched more than who takes it back. */
static void fx_lock_room(size_t n) { for (size_t at = 4096; at <= n; at += 4096) sp_stack_touch(at); }
static void fx_lock(void) {
  if (!fx_walker_lock) return;
  fx_lock_adopt();
  sp_thread *const t = sp_Thread_current();
  sp_thread *const owner = SP_ATOMIC_LOAD(&fx_walker_lock->owner, __ATOMIC_RELAXED);
  const int is_main = t == sp_Thread_main();
  if (owner != t) {
    fx_lock_room(8192);
    if (t && !is_main && t->nheld == t->held_cap) sp_Mutex_reserve();
    if (!owner && sp_Mutex_try_lock(fx_walker_lock)) {
#ifdef FX_KERNEL
      if (SP_UNLIKELY(fx_load_path_used) && fx_lock_depth() == 1) fx_load_path_enter();
#endif
      return;
    }
  }
  const unsigned char in_trap = t ? t->in_trap : 0;
  const int waits = owner != t;
  if (waits || in_trap) {
    sp_exc_check_depth();
    sp_exc_rootmark[sp_exc_top] = sp_gc_nroots;
    sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
    sp_exc_msg[sp_exc_top] = 0;
    sp_exc_obj[sp_exc_top] = 0;
    sp_exc_top++;
    if (in_trap) t->in_trap = 0;
    if (waits) SP_ATOMIC_FETCH_ADD(&fx_lock_waiters, 1, __ATOMIC_RELAXED);
    if (waits && is_main) SP_ATOMIC_STORE(&fx_lock_main_waits, 1, __ATOMIC_RELEASE);
    if (t && waits) SP_ATOMIC_STORE(&t->lock_wait, 1, __ATOMIC_SEQ_CST);
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      sp_Mutex_lock_with_room(fx_walker_lock);
      sp_exc_top--;
    } else {
      sp_exc_top--;
      sp_gc_nroots = sp_exc_rootmark[sp_exc_top];
      sp_rescue_sp = sp_rescue_mark[sp_exc_top];
      if (t && waits) SP_ATOMIC_STORE(&t->lock_wait, 0, __ATOMIC_SEQ_CST);
      if (waits && is_main) SP_ATOMIC_STORE(&fx_lock_main_waits, 0, __ATOMIC_RELEASE);
      if (waits) SP_ATOMIC_FETCH_SUB(&fx_lock_waiters, 1, __ATOMIC_RELAXED);
      if (in_trap) t->in_trap = in_trap;
      if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
      const char *ecls = (const char *)sp_last_exc_cls, *emsg = sp_exc_msg[sp_exc_top];
      void *eobj = sp_exc_obj[sp_exc_top];
      SP_GC_ROOT_STR(emsg);
      SP_GC_ROOT(eobj);
      sp_pending_exc_obj = eobj;
      sp_bt_keep = 1;
      sp_reraise_continues = 1;
      sp_raise_cls(ecls, emsg);
    }
  } else {
    sp_Mutex_lock_with_room(fx_walker_lock);
  }
  if (t && waits) SP_ATOMIC_STORE(&t->lock_wait, 0, __ATOMIC_SEQ_CST);
  if (waits && is_main) SP_ATOMIC_STORE(&fx_lock_main_waits, 0, __ATOMIC_RELEASE);
  if (waits) {
    SP_ATOMIC_FETCH_ADD(&fx_lock_turns, 1, __ATOMIC_RELEASE);
    SP_ATOMIC_FETCH_SUB(&fx_lock_waiters, 1, __ATOMIC_RELAXED);
    fx_lock_slice_at = fx_mono_now();   /* the new holder's quantum starts */
  }
  if (in_trap) t->in_trap = in_trap;
#ifdef FX_KERNEL
  if (SP_UNLIKELY(fx_load_path_used) && fx_lock_depth() == 1) fx_load_path_enter();
#endif
}
static void fx_unlock(void) {
  if (!fx_walker_lock) return;
  fx_lock_adopt();
#ifdef FX_KERNEL
  if (SP_UNLIKELY(fx_load_path_used) && fx_lock_depth() == 1) fx_load_path_leave();
#endif
  sp_Mutex_unlock(fx_walker_lock);
}

/* How many times the running thread holds the lock; 0 when it does not. */
static int fx_lock_depth(void) {
  if (!fx_walker_lock) return 0;
  if (SP_ATOMIC_LOAD(&fx_walker_lock->owner, __ATOMIC_RELAXED) != sp_Thread_current()) return 0;
  return fx_walker_lock->depth + 1;
}

/* Whether t waits for the lock: from before it parks to after it has it, so
   that the caller, who holds the lock, sees no moment between. */
static int fx_lock_waits(sp_thread *t) {
  return SP_ATOMIC_LOAD(&t->lock_wait, __ATOMIC_SEQ_CST) && SP_ATOMIC_LOAD(&t->state, __ATOMIC_ACQUIRE) != SP_TH_DEAD;
}
static void fx_lock_wait_mark(int on) {
  sp_thread *t = sp_Thread_current();
  if (t) SP_ATOMIC_STORE(&t->lock_wait, on, __ATOMIC_SEQ_CST);
}

/* Takes or gives up the lock until the running thread holds it n times. */
static void fx_lock_set_depth(int n) {
  fx_lock_wait_mark(0);   /* a raise can have ended the wait (FX_TRY_LANDED comes here) */
  if (fx_lock_depth() > n) fx_lock_room(12288);
  for (int d = fx_lock_depth(); d > n; d--) fx_unlock();
  for (int d = fx_lock_depth(); d < n; d++) fx_lock();
}

static void fx_lock_init(void) { fx_walker_lock = sp_Monitor_new(); }
#else
static void fx_lock(void) {}
static void fx_unlock(void) {}
static int fx_lock_depth(void) { return 0; }
static int fx_lock_waits(sp_thread *t) { (void)t; return 0; }
static void fx_lock_set_depth(int n) { (void)n; }
static void fx_lock_init(void) {}
#endif

/* The state of a call in progress that the walker keeps in globals: the
   keyword Hash and the bare-name flag that a caller leaves for its callee,
   and the reason of the miss that a method_missing hook runs for
   (fluxpinel.h). Another thread of the walker writes them while this one
   waits, so a wait saves them and puts them back. */
typedef struct {
  const void *kwhash;
  const void *kwnone;
  const void *flagged_kw;   /* its mark, fx_flagged_kw */
  int vcall;
} FxPark;
static void fx_park_save(FxPark *p);
static void fx_park_restore(const FxPark *p);

/* A wait in the runtime, with the lock given up for its time. */
#define FX_UNLOCKED(stmt)                                                              \
  do {                                                                                 \
    int _fx_n = fx_lock_depth();                                                       \
    FxPark _fx_park;                                                                   \
    fx_park_save(&_fx_park);                                                           \
    fx_lock_set_depth(0);                                                              \
    stmt;                                                                              \
    fx_lock_set_depth(_fx_n);                                                          \
    fx_park_restore(&_fx_park);                                                        \
  } while (0)

/* Whether the fiber of this uid is the running one, or the one that walks an
   Enumerator there (each, map): CRuby runs that walk on the fiber itself.
   Out of line: a caller would look up the thread-local fiber at its entry. */
static __attribute__((noinline)) int fx_load_mine(unsigned long long uid) {
  const sp_Fiber *f = sp_fiber_current;
  while (f && f->uid != uid && f->walk) f = f->resumer;
  return (f ? f->uid : 0) == uid;
}

/* The same, for a wait whose result is a value of the heap (a String, a
   handle, an Array): the lock can park on its way back, and a collection in
   that park frees what no root names. root is the SP_GC_ROOT* of the result,
   which lives until the lock is back. */
#define FX_UNLOCKED_ROOT(stmt, root)                                                   \
  do {                                                                                 \
    int _fx_n = fx_lock_depth();                                                       \
    FxPark _fx_park;                                                                   \
    fx_park_save(&_fx_park);                                                           \
    fx_lock_set_depth(0);                                                              \
    stmt;                                                                              \
    root;                                                                              \
    fx_lock_set_depth(_fx_n);                                                          \
    fx_park_restore(&_fx_park);                                                        \
  } while (0)

/* Waits until the fiber that loads a file, which holds m, is done with it */
static void fx_load_wait(sp_mutex *m) {
  SP_GC_SAVE();
  SP_GC_ROOT(m);
  FX_UNLOCKED((sp_Mutex_lock(m), sp_Mutex_unlock(m)));
}

/* A safepoint poll of the walker: a collection or a preemption parks the
   thread, and another thread of the walker may run meanwhile. */
static void fx_safepoint(void) {
  FX_UNLOCKED(sp_safepoint());
}

/* The polls of a loop's back-edge and of a method's or a block's entry, as
   AOT code has them: the safepoint, and the finalizers of what a collection
   freed (ObjectSpace.define_finalizer), which run between two statements
   and never inside the allocation that collected. */
/* A thread waits for the lock (fx_lock_waiters): once per quantum the holder
   gives it up and sleeps until a waiter has it, which is when the count
   drops (fx_lock), or for a few sleeps when none is scheduled by then. The
   sleep is what lets the scheduler run the waiter, on this worker at one
   worker and on another with more; a pass alone came back before the woken
   waiter ran, and the holder took the lock again ahead of it. The holder
   takes it back after the waiter's own quantum. */
#ifdef SP_THREADS
static void fx_lock_slice(void) {
  double now = fx_mono_now();
  if (now - fx_lock_slice_at < FX_LOCK_SLICE_SEC) return;
  fx_lock_slice_at = now;
  int w = SP_ATOMIC_LOAD(&fx_lock_waiters, __ATOMIC_RELAXED);
  /* the short sleeps are a wait for the lock too (fx_lock_waits) */
  FX_UNLOCKED(fx_lock_wait_mark(1);
              for (int i = 0; i < 20 && SP_ATOMIC_LOAD(&fx_lock_waiters, __ATOMIC_RELAXED) >= w; i++) sp_sleep(0.0001));
}
#endif
static void fx_poll(void) {
  if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) fx_safepoint();
#ifdef SP_THREADS
  if (SP_UNLIKELY(SP_ATOMIC_LOAD(&fx_lock_waiters, __ATOMIC_RELAXED))) fx_lock_slice();
#endif
  if (SP_UNLIKELY(SP_ATOMIC_LOAD(&sp_fin_pending_flag, __ATOMIC_RELAXED))) FX_UNLOCKED(sp_fin_run_pending());
  /* a signal that came outside a wait of the runtime: the Proc of its trap
     runs here, and SIGINT or SIGTERM with no trap raises here (main.c) */
  if (SP_UNLIKELY(SP_ATOMIC_LOAD(&sp_sig_pending_flag, __ATOMIC_RELAXED))) FX_UNLOCKED(sp_sig_run_pending());
}

/* ---- init ---- */

/* The walker marks its own globals (constants, class ivars) here. */
static void (*fx_mark_hook)(void);

/* The kernel marks the symbols and the regexp globals in the host build. */
static void fx_mark_globals(void) {
  if (fx_kernel_hooks.mark) fx_kernel_hooks.mark();
#ifdef SP_THREADS
  if (fx_walker_lock) sp_gc_mark(fx_walker_lock);
#endif
#ifndef FX_KERNEL
  sp_re_mark_globals();
#endif
  /* The objects of a Marshal.load in progress are in a table of the
     reader, which only this call shows to the collector. The code that
     spinel emits calls it for a program that names Marshal. A kernel that
     names it marks the table too, and a second mark changes nothing. */
  sp_marshal_mark_active();
  if (fx_mark_hook) fx_mark_hook();
}

static sp_RbVal fx_json_new_hash(void) {
  return sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH);
}

static void fx_json_hash_set(sp_RbVal h, const char *k, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(h);
  SP_GC_ROOT_STR(k);
  SP_GC_ROOT_RBVAL(v);
  if (h.cls_id != SP_BUILTIN_POLY_POLY_HASH) {
    sp_StrPolyHash_set((sp_StrPolyHash *)h.v.p, k, v);
    return;
  }
  sp_RbVal ks = sp_box_str_new(k);
  SP_GC_ROOT_RBVAL(ks);
  sp_PolyPolyHash_set((sp_PolyPolyHash *)h.v.p, ks, v);
}

#ifdef FX_KERNEL
/* How a class prints: the kernel prints its own, and knows no other. */
static const char *fx_class_display(sp_Class c) {
  return !c.name && fx_kernel_cls(c.cls_id) ? fx_kernel_hooks.class_display(c) : fx_class_to_s(c);
}
#endif

/* The hooks of the runtime: Fluxpinel keeps those of the kernel and sets
   its own. Only fx_start calls it, so it runs once and no two threads run
   it: a second run would keep the hooks of Fluxpinel as those of the
   kernel, and each would call itself. */
void fx_tu_hooks(void) {
#ifdef FX_KERNEL
  fx_kernel_hooks.class_name = sp_class_name_fn;
  fx_kernel_hooks.class_display = sp_class_display_fn;
  if (sp_class_display_fn) sp_class_display_fn = fx_class_display;
  fx_kernel_hooks.mark = sp_gc_mark_globals_hook;
  fx_kernel_hooks.obj_cls_name = sp_obj_cls_name_fn;
  fx_kernel_hooks.bsub_cls = sp_bsub_cls_fn;
  fx_kernel_hooks.obj_to_s = sp_obj_to_s_fn;
  fx_kernel_hooks.obj_inspect = sp_obj_inspect_fn;
  fx_kernel_hooks.class_is_module = sp_class_is_module_fn;
  fx_kernel_hooks.class_kind_of_name = sp_class_kind_of_name_fn;
  fx_kernel_hooks.class_cmp = sp_class_cmp_fn;
  fx_kernel_hooks.exc_parent = sp_user_exc_parent_fn;
  fx_kernel_hooks.to_ary = sp_obj_to_ary_fn;
  fx_kernel_hooks.has_to_ary = sp_obj_has_to_ary_fn;
  fx_kernel_hooks.to_a = sp_obj_to_a_fn;
  fx_kernel_hooks.to_int = sp_obj_to_int_fn;
  fx_kernel_hooks.to_str = sp_obj_to_str_fn;
  fx_kernel_hooks.to_path = sp_obj_to_path_fn;
  fx_kernel_hooks.binop = sp_user_binop_hook;
  fx_kernel_hooks.coerce = sp_user_coerce_hook;
  fx_kernel_hooks.cmp = sp_obj_cmp_hook;
  fx_kernel_hooks.builtin_cmp = sp_builtin_cmp_fn;
  fx_kernel_hooks.hash = sp_obj_hash_hook;
  fx_kernel_hooks.eql = sp_obj_eql_hook;
#else
  sp_sym_name_fn = sp_sym_to_s;
  sp_stack_overflow_raise_fn = sp_raise_stack_overflow;
  sp_stack_guard_init();
  sp_json_sym_intern_fn = sp_sym_intern;
  sp_sym_intern_n_fn = sp_sym_intern_n;
#endif
  sp_json_mk_hash_fn = fx_json_new_hash;
  sp_json_hash_set_fn = fx_json_hash_set;
  sp_class_name_fn = fx_class_to_s;
  sp_gc_mark_globals_hook = fx_mark_globals;
}

void fx_tu_init(void) {
#ifdef FX_KERNEL
  /* the kernel sets the symbol table, the stack guard and its hooks, and
     runs its top level: a call of Fluxpinel from there starts Fluxpinel
     (fx_start), which takes the hooks then */
  FX_KERNEL();
#endif
}
