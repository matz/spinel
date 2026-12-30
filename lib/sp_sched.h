/* sp_sched.h -- cooperative M:N thread scheduler, Phase 0 (N=1).
 *
 * A Ruby Thread is a green thread (sp_thread) wrapping an sp_Fiber that the
 * codegen builds exactly like a Fiber.new block (so all the capture/self/cell
 * machinery is shared); the block's result lands in fiber->yielded_value. The
 * main program runs on the root fiber and IS the scheduler hub: it executes
 * top-level code directly and, whenever it blocks (#join / #value /
 * Thread.pass) or at program exit (drain), it pumps a FIFO run queue of
 * runnable green threads. A spawned thread yields by transferring back to the
 * root fiber, where the pump loop -- or the fiber trampoline, on termination --
 * resumes.
 *
 * With a single OS worker there is no concurrent heap mutation, so the GC and
 * allocator are untouched. This is the Phase 0 cooperative core of
 * docs/thread-mn-design.md; N>1 parallelism, preemption, and the
 * Mutex/Queue/ConditionVariable primitives build on this scaffolding later.
 */
#ifndef SP_SCHED_H
#define SP_SCHED_H

#include <poll.h>
#include "sp_fiber.h"

typedef enum { SP_TH_RUNNABLE, SP_TH_RUNNING, SP_TH_BLOCKED, SP_TH_DEAD } sp_thread_state;

/* A thread's membership in one descriptor's waiter list. idx -1 names the
   thread's own io_fd / io_events; idx >= 0 names io_set[idx]. */
typedef struct sp_ev_waiter {
  struct sp_thread     *t;
  int                   idx;
  struct sp_ev_waiter  *next;
} sp_ev_waiter;

/* (#8702) a one-word spin lock guarding one object's waiter list. */
typedef int sp_wlock;

/* Doubly-linked FIFO waiter queue (Mutex, ConditionVariable, Queue, Thread#join).
   Push back/front, pop front, arbitrary unlink, and count are all O(1) under
   the owning object's wait lock. */
typedef struct sp_waitq {
  struct sp_thread *head;
  struct sp_thread *tail;
  sp_int            count;
} sp_waitq;

typedef struct sp_thread {
#ifdef SP_CEXT
  void (*cext_unblock)(void *);
  void *cext_unblock_data;
  int cext_repeat_unblock;
#endif
  sp_Fiber         *fiber;       /* the green thread's coroutine; NULL for the main thread (root) */
  sp_Fiber         *slot_fiber;  /* the Fiber whose Thread#[] slots it uses now, or NULL for its own */
  sp_Fiber         *at;          /* the Fiber it resumed and stopped inside, or NULL when it
                                    stopped in its own: run_thread_once switches back there */
  sp_RbVal          arg;         /* Thread.new(arg) -> the block's first param, on first run */
  sp_RbVal          retval;      /* block result (copied from fiber->yielded_value at death) */
  sp_RbVal          name;        /* #name / #name= (a string or nil) */
  struct sp_mutex **held;        /* the Mutexes it holds, released at its death as CRuby's are */
  int               nheld, held_cap;
  int               priority;    /* #priority: -3..3, a hint as in CRuby; inherited at spawn */
  const char       *birth_file;  /* creation site for #inspect (#3126); rodata */
  sp_int           birth_line;
  sp_thread_state   state;
  int               has_exc;     /* body left an unhandled exception (re-raised at #join/#value) */
  unsigned char lock_wait;       /* Fluxpinel: takes the walker lock, so it waits for its turn to run */
  int               aborting;    /* a #kill unwinds it: #status is "aborting" */
  const char       *exc_cls, *exc_msg;
  void             *exc_obj;
  unsigned char     report_on_exception;
  unsigned char     abort_on_exception;
  unsigned char     off_cpu;     /* set by the worker once this thread has fully switched off its
                                    stack; a waker may only enqueue it once off_cpu, otherwise it
                                    could be run on a second worker mid-context-switch */
  unsigned char     wake_pending; /* a wake arrived while still on-cpu; the worker enqueues it */
  unsigned char     wait_span;   /* inside a wait Ruby sees as one sleep that the runtime
                                    makes of several parks (sp_sched_wait_span: a FIFO's
                                    open), so #status answers "sleep" between them too */
  unsigned char     internal;    /* the runtime's own (the trap thread, lib/sp_cold.c): left out
                                    of Thread.list, as CRuby has no such Ruby thread */
  unsigned char     repark_front;  /* next sp_sched_block puts this thread at the HEAD of the wait
                                      list: a mutex waiter woken but beaten to the exchange keeps
                                      its place in the arrival order */
  unsigned char     preempt_request; /* sysmon set this thread over its timeslice; it yields at its
                                        next safepoint poll (cooperative preemption, §5) */
  unsigned char     in_trap;     /* the depth of trap procs this thread runs (sp_trap_call):
                                    Mutex#lock raises ThreadError inside one, as CRuby's does */
  unsigned short    exit_spins;  /* the yields (Thread.pass, a preemption) it made while main's
                                    exit drain waited for it: past SP_EXIT_SPIN_LIMIT the drain
                                    stops waiting for it (sp_sched.c, sched_exit_spin) */
  short             home_wid;      /* worker this thread is pinned to: the one it first ran on,
                                      or the one sched_place_unstarted queued it on (`placed`);
                                      -1 while it may run anywhere.
                                      A started green thread is pinned there: its live C frames
                                      hold compiler-cached addresses of that worker's __thread
                                      data (GC shadow stack, exception stack, ...), so resuming
                                      it on another worker corrupts both workers' TLS. */
  unsigned char     placed;        /* queued on home_wid by placement and not yet run: a worker
                                      going into a blocking call gives it back (sched_unplace_locked) */
  double            readied_at;  /* SPINEL_SCHED_STATS=2: when it was last put on a run queue */
  struct sp_thread *rq_next;     /* run-queue link while RUNNABLE */
  sp_waitq          joiners;     /* threads parked in #join/#value on this one */
  sp_wlock          join_wl;     /* guards joiners: its death drains them under it (#8702) */
  sp_ev_waiter      ev0;         /* its entry in the per-DESCRIPTOR waiter list for io_fd: a
                                    readiness event names an fd, and every thread parked on
                                    that fd is woken from it (#4306) */
  sp_ev_waiter     *ev_set;      /* one entry per descriptor of a SET wait (IO.select over
                                    several handles), heap-allocated for the wait's duration */
  struct pollfd    *io_set;      /* that set: fd + events per entry, the caller's array; io_fd
                                    is -1 while it is in use (#4528) */
  int               io_nset;
  struct sp_thread *wait_next;   /* link within the wait list it is parked on */
  struct sp_thread *wait_prev;   /* predecessor in wait_q, for O(1) arbitrary unlink */
  sp_waitq         *wait_q;      /* primitive waiter queue it is parked on, or NULL */
  struct sp_thread **wait_head;  /* head of an I/O or sleep wait list, so #kill/#raise can unpark it */
  struct sp_thread *io_prev;     /* the waiter before it on the I/O waiter list, for an O(1) unlink */
  struct sp_thread *all_next, *all_prev;  /* registry of live threads (GC roots) */
  void             *tls;         /* fiber-local storage (Thread#[] / #[]=); lazily allocated */
  void             *tvars;       /* thread-local variables (Thread#thread_variable_*); lazily allocated */
  /* (the two words read and written atomically are aligned to their size: a
     32-bit target aligns a uint64_t to 4, where clang makes each access a
     call into libatomic, which the runtime does not link) */
  _Alignas(8) uint64_t tm_armed; /* (#8702) the generation of the timer armed for this wait,
                                    0 when none: a cancel exchanges it for 0 and a firing
                                    compares and swaps it, so exactly one of them gets it */
  uint64_t          tm_seq;      /* the last generation armed; the thread's own */
  sp_wlock          sleep_wl;    /* (#8702) a sleep is a list of one, under this lock: no list
                                    of sleepers is shared, so sleeping threads contend on none */
  struct sp_thread *sleep_slot;  /* that list's head: the thread itself while it sleeps */
  _Alignas(8) uint64_t wait_timer; /* the timer the wait it is parked in was published with,
                                    set under that wait's list lock and cleared when it runs
                                    again: a timer that fires late ends only its own wait */
  unsigned char     timer_expired; /* set when a generic timed wait reaches its deadline */
  unsigned char     woken;         /* Thread#wakeup ended its sleep early */
  int               io_fd;       /* fd this thread is parked on for I/O (-1 = none, scheduler-aware I/O) */
  short             io_events;   /* poll events it is waiting for (POLLIN/POLLOUT) */
  short             io_revents;  /* poll result the monitor delivered when the fd became ready */
  unsigned          id;
  int               park;        /* SP_PK_RUN / PARKING / PARKED / WOKEN (sp_sched.c), atomic */
  sp_wlock         *wait_lock;   /* the lock of the object whose waiter list holds it, or NULL
                                    when that list is under the scheduler lock */
} sp_thread;

/* Called once from main()'s prologue (on the root fiber, after sp_tu_init) when
   the program uses threads. Adopts the running context as the main thread and
   chains a GC mark hook that roots every live green thread. */
void       sp_sched_init(void);

/* Thread.new { ... }: wrap a fiber (built by the codegen via emit_fiber_new) in
   a green thread and enqueue it RUNNABLE. It runs the next time the current
   thread yields, or at drain. Returns the thread (boxed SP_BUILTIN_THREAD). */
sp_thread *sp_Thread_spawn_fiber(sp_Fiber *f, sp_RbVal arg);
/* A thread of the runtime's own (sp_thread.internal), enqueued RUNNABLE. */
sp_thread *sp_Thread_spawn_internal(sp_Fiber *f);
sp_thread *sp_Thread_spawn_fiber_at(sp_Fiber *f, sp_RbVal arg, const char *file, sp_int line);

/* #join: block until the thread has finished, re-raise its unhandled exception
   in the caller, then return the thread. #value: same, but return its result. */
sp_thread *sp_Thread_join(sp_thread *t);
sp_RbVal   sp_Thread_value(sp_thread *t);

sp_thread *sp_Thread_kill(sp_thread *t);  /* #kill / #exit / #terminate */
sp_thread *sp_Thread_raise(sp_thread *t, const char *cls, const char *msg, void *obj);  /* #raise */
void       sp_Thread_pass(void);          /* Thread.pass: cooperative yield */
void       sp_Thread_stop(void);          /* Thread.stop: sleep until #wakeup */
sp_thread *sp_Thread_wakeup(sp_thread *t);  /* #wakeup */
sp_thread *sp_Thread_run(sp_thread *t);     /* #run: #wakeup, then pass */
sp_bool    sp_Thread_stop_p(sp_thread *t);  /* #stop?: dead or asleep */
void       sp_sched_sleep_forever(void);  /* a bare Kernel#sleep */
/* Kernel#sleep(seconds): park the calling thread and free its OS worker for other
   green threads; a monitor thread wakes it after the duration. Falls back to a
   plain blocking sleep only in the single-threaded build (spinel_rt.h). */
void       sp_sched_sleep(double seconds);
int        sp_sched_other_threads_live(void);
int        sp_sched_fork(void);   /* fork(2) that leaves the child a sound scheduler (#10516) */
int        sp_sched_threads_started(void);   /* the worker pool is up: Process.daemon refuses to fork */
int        sp_sched_wait_child(int pid, int *status);
int        sp_sched_wait_child_flags(int pid, int *status, int flags);   /* the same with waitpid(2) flags (WNOHANG: no wait, 0 for a running child) */
void       sp_sleep(sp_float s);   /* Kernel#sleep; relocated from spinel_rt.h to lib/sp_cold.c */
void       sp_sleep_forever(void);  /* a bare Kernel#sleep, until Thread#wakeup */
/* Scheduler-aware blocking I/O: park the calling green thread until `fd` is ready
   for `events` (POLLIN/POLLOUT), freeing its OS worker for other threads; the
   monitor polls the fd and wakes it. Returns 1 to retry the syscall (fd ready or
   errored), 0 to give up (shutdown). Falls back to a plain blocking poll in the
   single-threaded build / before the monitor starts. */
int        sp_sched_wait_io(int fd, short events);
/* The same over a SET of descriptors (IO.select over several handles): park
   until any entry is ready or the timeout passes (negative: none). Returns 1
   when something is ready -- the caller polls the set with a zero timeout to
   learn which -- and 0 on the timeout. A blocking poll here held the OS
   worker for the wait, and a worker in a syscall never reaches a safepoint,
   so a collection waited on it (#4528). */
int        sp_sched_wait_io_set(struct pollfd *set, int n, double timeout_s);
/* A handle is closing: drop any persistent readiness registration for `fd`
   while the descriptor still names the right thing. Safe to call for a
   descriptor that was never registered, and on a build with no event set. */
void       sp_sched_ev_forget(int fd);
/* The same park with a deadline: wake when `fd` is ready for `events` OR when
   `timeout_s` seconds have passed, whichever comes first (a negative timeout
   is no deadline, i.e. sp_sched_wait_io). Returns 1 when the fd is ready or
   errored, 0 on the deadline (or shutdown). The monitor watches the fd and the
   clock together, so a timed readiness wait -- IO#wait_readable(t),
   IO.select([io], nil, nil, t) -- costs the calling green thread, not its OS
   worker; a blocking select(2) here pins the worker for the whole timeout,
   and with every worker pinned the peer that would make the fd ready never
   gets to run. */
int        sp_sched_wait_io_timeout(int fd, short events, double timeout_s);
/* sp_sched_wait_io for a handle another thread may close meanwhile: `cancel`
   is the handle's closed flag, read under the scheduler lock before the park
   registers. A close that landed after the caller's own readiness probe is
   then answered at once (returns 1; the caller finds the handle closed),
   where the registration would otherwise go in after the close's
   sp_sched_ev_forget and never be readied. */
int        sp_sched_wait_io_unless(int fd, short events, const unsigned char *cancel);
int        sp_sched_wait_io_timeout_unless(int fd, short events, double timeout_s, const unsigned char *cancel);
sp_thread *sp_Thread_current(void);       /* Thread.current */
/* Mark the current thread as inside one wait (on != 0) or out of it: a wait
   the runtime makes of several timed parks and re-polls answers #status
   "sleep" even while the thread is awake between them, as CRuby's thread is
   asleep for the whole blocking call. */
void sp_sched_wait_span(int on);
sp_bool   sp_Thread_alive(sp_thread *t); /* #alive? */
sp_bool   sp_Thread_set_report_default(sp_bool v);  /* Thread.report_on_exception= */
sp_bool   sp_Thread_get_report_default(void);        /* Thread.report_on_exception */
sp_bool   sp_Thread_set_report(sp_thread *t, sp_bool v); /* #report_on_exception= */
sp_bool   sp_Thread_get_report(sp_thread *t);            /* #report_on_exception */
sp_bool   sp_Thread_set_abort_default(sp_bool v);   /* Thread.abort_on_exception= */
sp_bool   sp_Thread_get_abort_default(void);         /* Thread.abort_on_exception */
sp_bool   sp_Thread_set_abort(sp_thread *t, sp_bool v);  /* #abort_on_exception= */
sp_bool   sp_Thread_get_abort(sp_thread *t);             /* #abort_on_exception */
sp_thread *sp_Thread_main(void);          /* Thread.main */
sp_int    sp_Thread_list_count(void);     /* Thread.list (built by the TU) */
sp_thread *sp_Thread_list_at(sp_int i);
sp_RbVal   sp_Thread_get_name(sp_thread *t);                       /* #name */
sp_RbVal   sp_Thread_set_name(sp_thread *t, sp_RbVal v);           /* #name= */
sp_int     sp_Thread_get_priority(sp_thread *t);                   /* #priority */
void       sp_Thread_set_priority(sp_thread *t, sp_int p);         /* #priority= */
sp_RbVal   sp_Thread_status(sp_thread *t); /* #status: "run"/"sleep"/false/nil */
const char *sp_Thread_inspect(sp_thread *t); /* #inspect / #to_s */
sp_RbVal   sp_Thread_tls_get(sp_thread *t, sp_sym k);              /* Thread#[] */
sp_RbVal   sp_Thread_tls_set(sp_thread *t, sp_sym k, sp_RbVal v);  /* Thread#[]= */
sp_bool   sp_Thread_tls_find(sp_thread *t, sp_sym k, sp_RbVal *out);   /* key? and #[] in one look */
sp_bool   sp_Thread_tls_key(sp_thread *t, sp_sym k);             /* Thread#key? */
sp_RbVal   sp_Thread_tvar_get(sp_thread *t, sp_sym k);             /* Thread#thread_variable_get */
sp_RbVal   sp_Thread_tvar_set(sp_thread *t, sp_sym k, sp_RbVal v); /* Thread#thread_variable_set */
sp_bool   sp_Thread_tvar_key(sp_thread *t, sp_sym k);            /* Thread#thread_variable? */

/* Run any remaining runnable threads to completion. Emitted at the end of
   main() so a fire-and-forget Thread still runs its body. */
void       sp_sched_drain_runnable(void);
void       sp_sched_drain(void);

/* Safepoint (design 5.1). codegen emits, at loop back-edges of a threaded
   program, `if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint();` so a worker
   in a long-running loop periodically checks whether a stop-the-world (GC)
   wants it to park. The flag is set only in the threaded runtime while a
   collector has requested STW; at N=1 it is never set, so the poll is a single
   predicted-not-taken load. Declared unconditionally (not under SP_THREADS) so
   the emitted poll also compiles when a threaded program's generated C is built
   against the single-threaded archive (e.g. the test harness's manual cc path),
   where it is an inert no-op. sp_safepoint() parks the worker at the GC barrier
   (the real body lands with the workers + STW).

   The flag is written by the collector (and the preempt signal handler) and
   read bare by every mutator; under SP_THREADS both sides go through relaxed
   atomics so the cross-thread poll is defined behavior (and TSan-clean).
   Relaxed is enough: a mutator that misses one update just polls again next
   back-edge, and sp_safepoint() itself acquires the sched lock, which orders
   everything that matters. */
extern volatile int sp_safepoint_flag;
#ifdef SP_THREADS
#define SP_SAFEPOINT_POLL() SP_ATOMIC_LOAD(&sp_safepoint_flag, __ATOMIC_RELAXED)
#define SP_SAFEPOINT_SET(v) SP_ATOMIC_STORE(&sp_safepoint_flag, (v), __ATOMIC_RELAXED)
#else
#define SP_SAFEPOINT_POLL() (sp_safepoint_flag)
#define SP_SAFEPOINT_SET(v) (sp_safepoint_flag = (v))
#endif
void sp_safepoint(void);
/* --poll-hook: in a program with no threads, codegen emits SP_POLL_TICK()
   at loop back-edges, where a signal poll goes (pure loops too, once per
   1024-pass chunk): a
   decrement of sp_poll_budget and a predicted-not-taken branch. Every
   SPINEL_POLL_EVERY ticks (default 4096) sp_poll() refills the budget and
   calls sp_poll_hook, when the program has set it. The hook runs where Ruby
   code may (no runtime lock held, the frame's roots live), so it may switch
   the program's own coroutine there, as a park point does. */
extern int sp_poll_budget;
extern void (*sp_poll_hook)(void);
void sp_poll(void);
/* (an expression: a poll site may join it to a region mark with a comma) */
#define SP_POLL_TICK() ((void)(SP_UNLIKELY(--sp_poll_budget <= 0) ? (sp_poll(), 0) : 0))
void sp_stack_ask(size_t frames);   /* lib/sp_fiber.c; see SP_STACK_ASK */
int sp_stack_lacks(size_t frames);   /* whether sp_stack_ask would raise */
/* A blocking native call (an ffi_func declared `blocking: true`) is bracketed
   by these: the worker leaves the world, so a collection raised while the
   call runs does not wait for it, and a collection in progress is waited out
   on the way back. The call must touch no Ruby object. No-ops without the
   threaded runtime or before the worker pool exists. */
#ifdef SP_THREADS
/* What takes a use of a handle, opens a descriptor or holds back a #raise and
   then waits, or leaves the world, asks for the stack here before the first
   of these, and raises SystemStackError with nothing to undo. `frames` is what
   the frames from here down to the wait take, so the check of the wait itself
   finds its margin. */
#define SP_STACK_ASK(frames) sp_stack_ask(frames)
#define SP_STACK_TOUCH() ((void)*(volatile char *)((char *)__builtin_frame_address(0) - 4096))   /* the least sp_sched_finish needs */
/* Runs what may not stop halfway, a close, on the alternate signal stack
   where little of this one is left. fn neither raises, parks nor collects. */
void sp_sched_finish(void (*fn)(void *), void *arg);
void sp_native_enter(void);
#ifdef SP_CEXT
int sp_cext_native_register(void (*)(void *), void *, int);
void sp_cext_native_unregister(void);
#endif
void sp_native_leave(void);
/* An ffi_callback's trampoline around the method: back in the world for it, if
   the callback came from inside a blocking call, and out again after it. */
int sp_native_callback_enter(void);
void sp_native_callback_leave(int depth);
#else
#define SP_STACK_ASK(frames) ((void)0)
#define SP_STACK_TOUCH() ((void)0)
static inline void sp_sched_finish(void (*fn)(void *), void *arg) { fn(arg); }
static inline void sp_native_enter(void) {}
static inline void sp_native_leave(void) {}
static inline int sp_native_callback_enter(void) { return 0; }
static inline void sp_native_callback_leave(int depth) { (void)depth; }
#endif

/* An ffi_func declared `offload: true` (spinel's own, #11804): fn(arg) runs
   on an offload OS thread, and the calling green thread waits for it as for
   I/O, its worker free for its other threads; a #raise or #kill sent to it is
   held until the call is back. Without the threaded runtime (or where it has
   no offload threads) fn runs in place. */
#if defined(SP_THREADS) && !defined(_WIN32)
void sp_offload_call(void (*fn)(void *), void *arg);
void sp_offload_ask(void);   /* SP_STACK_ASK for a caller of sp_offload_call, whose own check then passes */
#else
static inline void sp_offload_call(void (*fn)(void *), void *arg) { fn(arg); }
static inline void sp_offload_ask(void) {}
#endif

/* Hook called when a worker parks at a safepoint to publish its per-worker
   in-flight GC roots (pending exception objects, proc-return home values,
   poly proc channels) onto its shadow stack for the stop-the-world collector.
   Initialized to sp_publish_worker_roots (lib/sp_exc.c) under SP_THREADS,
   and NULL in the single-threaded build. */
extern void (*sp_safepoint_publish_hook)(void);

/* ---- Queue (thread-safe FIFO) ----
 * A producer/consumer hand-off. #pop on an empty queue blocks the calling green
 * thread (parking it, yielding to the scheduler) until a #push wakes it; this is
 * the coordination the lazy Thread model could not express. */
typedef struct sp_queue {
  sp_RbVal         *buf;          /* ring buffer of queued values */
  sp_int           head, len, cap;
  sp_int           max;          /* SizedQueue capacity; 0 = unbounded Queue */
  sp_waitq          pop_waiters;  /* threads blocked in #pop on an empty queue */
  sp_waitq          push_waiters; /* threads blocked in #push on a full SizedQueue */
  int               closed;
  sp_wlock          wl;           /* (#8702) guards all of the above */
} sp_queue;

sp_queue  *sp_Queue_new(void);
sp_queue  *sp_SizedQueue_new(sp_int max);          /* SizedQueue.new(max) */
void       sp_Queue_push(sp_queue *q, sp_RbVal v);  /* #push / #<< / #enq (blocks when full) */
void       sp_Queue_push_nb(sp_queue *q, sp_RbVal v); /* SizedQueue#push(non_block: true) */
void       sp_Queue_push_options_check(sp_queue *q, int has_non_block, int has_timeout);
sp_bool    sp_Queue_push_timeout(sp_queue *q, sp_RbVal v, double seconds); /* false on timeout */
sp_RbVal   sp_Queue_pop(sp_queue *q);               /* #pop / #shift / #deq (blocks when empty) */
sp_RbVal   sp_Queue_pop_nb(sp_queue *q);            /* #pop(truthy): no_wait, raises ThreadError on empty */
sp_RbVal   sp_Queue_pop_timeout(sp_queue *q, double seconds); /* nil on timeout */
sp_int    sp_Queue_size(sp_queue *q);              /* #size / #length */
sp_bool   sp_Queue_empty(sp_queue *q);             /* #empty? */
sp_int    sp_Queue_max(sp_queue *q);               /* SizedQueue#max */
sp_int    sp_Queue_set_max(sp_queue *q, sp_int max);   /* SizedQueue#max= */
void      sp_Queue_max_writable(sp_queue *q);   /* raises for a plain Queue */
void       sp_Queue_close(sp_queue *q);             /* #close */
sp_bool   sp_Queue_closed(sp_queue *q);            /* #closed? */
sp_int    sp_Queue_num_waiting(sp_queue *q);       /* #num_waiting */
void       sp_Queue_clear(sp_queue *q);             /* #clear */

/* ---- Mutex (non-recursive lock; owner + wait list) ----
 * Threads are kept alive by the scheduler registry, so neither struct needs a
 * GC scan over its owner/waiter pointers. */
typedef struct sp_mutex {
  struct sp_thread *owner;     /* NULL = unlocked */
  _Alignas(8) unsigned long long owner_fiber; /* the uid of owner's Fiber that holds it: owned? is per Fiber, as CRuby's */
  sp_waitq          waiters;   /* threads blocked in #lock */
  /* Monitor is a REENTRANT mutex, and that is the whole reason it exists:
     `m.synchronize { m.synchronize { } }` is the ordinary way to write a
     method that is safe to call from another synchronized method of the same
     object. A Mutex must still raise ThreadError there, so reentrancy is a
     per-object flag rather than the lock's behaviour. `depth` counts the
     re-acquisitions the owner holds beyond the first. */
  int reentrant;
  int depth;
  /* Threads parked in #lock, counted so an uncontended #unlock can see that
     there is nobody to hand off to without taking the global scheduler lock
     (#4346). Mutated only under that lock; read atomically outside it. */
  int nwaiters;
  sp_wlock wl;   /* guards `waiters` (#8702) */
} sp_mutex;

sp_mutex  *sp_Mutex_new(void);
sp_mutex  *sp_Monitor_new(void);              /* a Mutex with reentrancy on */
const char *sp_Mutex_class_name(sp_mutex *m); /* "Monitor" or "Thread::Mutex" */
const char *sp_Queue_class_name(sp_queue *q);  /* "Thread::SizedQueue" or "Thread::Queue" */
void       sp_Mutex_lock(sp_mutex *m);
void       sp_Mutex_reserve(void);
void       sp_Mutex_lock_with_room(sp_mutex *m);   /* after sp_Mutex_reserve, with the stack of a wait */
void       sp_sched_trap_enter(void);   /* sp_trap_call runs a trap proc */
void       sp_sched_trap_leave(void);
void       sp_Mutex_unlock(sp_mutex *m);
void       sp_Monitor_exit(sp_mutex *m);   /* Monitor#exit: raises for a non-owner Fiber */
sp_RbVal   sp_Mutex_sleep(sp_mutex *m, int has_timeout, double timeout);  /* #sleep / #sleep(t) */
sp_bool   sp_Mutex_try_lock(sp_mutex *m);   /* #try_lock: true if acquired */
sp_bool   sp_Mutex_locked(sp_mutex *m);     /* #locked? */
sp_bool   sp_Mutex_owned(sp_mutex *m);      /* #owned? */

/* ---- ConditionVariable (wait/signal/broadcast over a Mutex) ---- */
typedef struct sp_condvar {
  sp_waitq          waiters;   /* threads blocked in #wait */
  sp_wlock wl;                 /* guards `waiters` (#8702) */
} sp_condvar;

sp_condvar *sp_CondVar_new(void);
/* #wait answers what CRuby's Mutex#sleep answers: nil when a timeout ran out,
   otherwise the whole seconds slept (time(2) after less time(2) before). */
sp_RbVal    sp_CondVar_wait(sp_condvar *cv, sp_mutex *m);  /* release m, park, re-acquire m */
sp_RbVal    sp_CondVar_wait_nb(sp_condvar *cv, sp_mutex *m);  /* release m, do not park, re-acquire m */
sp_RbVal    sp_CondVar_wait_timeout(sp_condvar *cv, sp_mutex *m, double seconds); /* timed #wait */
void        sp_CondVar_signal(sp_condvar *cv);             /* #signal */
void        sp_CondVar_broadcast(sp_condvar *cv);          /* #broadcast */

#endif /* SP_SCHED_H */
