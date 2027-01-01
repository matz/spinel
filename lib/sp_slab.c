/* sp_slab.c -- size-class slab allocation for GC objects and raw payloads,
 * with the generations and the mark kept in bitmaps beside the chunks.
 *
 * Every object and every heap string used to be one malloc and, when it
 * died, one free. On a server that allocates nine thousand of them per
 * request from thirty workers, that was 40% of the CPU: glibc's arena locks
 * and consolidation on the way in, and a sweep that handed every dead block
 * back through free() on the way out, cold, from whichever thread ran the
 * collection. Nothing a faster general allocator fixes -- tcmalloc measured
 * the same -- because the cost is the per-block call and the cross-thread
 * free, not the arithmetic.
 *
 * Here a block is a slot in a 16 KB chunk of one size class, and what the
 * collector knows about a slot lives in six bitmaps kept in the arena's
 * metadata chunks, one bit per slot each, never in the slot itself:
 *
 *   young[0], young[1]  allocated in the epoch of that parity (see below)
 *   old                 promoted
 *   mark                reached by this cycle's mark
 *   fin                 an object whose death runs a finalizer or recycler
 *   pin                 never freed by a sweep: a frozen heap string, a
 *                       container payload, a dead header parked on its
 *                       pool (the last two are in no generation at all and
 *                       die by an explicit free, or come back by a relive)
 *
 * A slot is free when it is in no generation and not pinned (young[0],
 * young[1], old, pin all clear), and allocation is a find-first-zero over
 * those four words and one or into the current epoch's young word (atomic
 * when threaded; single-threaded the words are plain). That replaced the
 * per-chunk free list linked through the blocks, and the reason is the
 * sweep: with the list, a sweep touched the header of every dead object to
 * unlink it and to thread the free list through it, and on a server that
 * churns a hundred megabytes of small blocks between two collections that
 * was a stream of cache misses worth a fifth of the process. A sweep here
 * reads the bitmaps of a chunk -- a few cache lines for sixteen kilobytes of
 * slots -- and never the slots, except the dead ones whose `fin` bit says a
 * finalizer has to run.
 *
 * The EPOCH is what tells the generation a concurrent sweep is reclaiming
 * from what the running program has allocated since the barrier: the
 * collector flips the parity under the barrier, so everything allocated
 * from then on goes into the other young bitmap, and the sweep frees from
 * the one that stopped growing. The mark promotes what it reaches -- it
 * sets `old` on a young survivor, as the header's `old` bit is set there
 * too -- so after the mark the swept young word is exactly the dead plus
 * the promoted, and clearing it whole is the sweep's write.
 *
 * Every chunk lives inside one address range reserved at startup (16 GB of
 * untouched, uncommitted pages; smaller where the system refuses), so a free
 * tells a slab block from a malloc'd one by a range check, and a slot finds
 * its chunk by masking its address. The range is handed out in 4 MB arenas
 * whose first chunk holds the arena's chunk headers and whose next six
 * hold the bitmaps, so a released chunk keeps no resident page at all. At
 * the end of a full cycle every chunk that is entirely free, beyond a small
 * reserve per worker, is given back to the OS with madvise and re-carved
 * from scratch when next used; that is what malloc_trim did for these
 * blocks, at a syscall per idle chunk instead of a walk of thirty arenas.
 *
 * A chunk belongs to one worker for allocation and no other worker
 * allocates from it, and every chunk a worker owns is on its owned list,
 * which is what its sweep walks. Frees come from anywhere -- a sweeper
 * thread, a finalizer on another worker, the explicit free of a payload --
 * and are atomic bit clears; the one structure they share with the owner
 * beyond the bitmaps is the owner's available list, pushed with the same
 * compare-and-swap the owner pops with.
 *
 * SPINEL_GC_SLAB=0 turns this off and every block is a malloc again, which
 * is the configuration ASAN wants: a slab hides a use-after-free from it.
 * It is on by default whatever the process's malloc (it used to default off
 * under jemalloc; see sp_slab_jemalloc_present for why that changed). */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
#if defined(__APPLE__)
#include <malloc/malloc.h>   /* malloc_size: a malloc block moving to a mapping (sp_pl_realloc) */
#include <unistd.h>          /* getpagesize */
#endif
#include <time.h>
#define SP_SLAB_IMPL   /* keeps the real sp_slab_on here under SP_NO_SLAB (sp_gc.h) */
#include "sp_gc.h"
#include "sp_alloc.h"   /* sp_gc_alloc is here: the collector's bookkeeping around the claim */

/* the slow paths raise SystemStackError with SP_STACK_MARGIN of stack left
   (sp_stack_headroom_low, lib/sp_fiber.c): an overflow inside malloc or a
   collection could not be raised out of */
/* Reached through pointers that arming the fault handler sets
   (sp_fiber_fault_arm): a link that takes the slab alone, a C extension's
   test fixture, draws neither sp_fiber.o nor sp_exc.o, and with them the
   symbols only a generated unit defines. Unset, there is no check. */
int (*sp_stack_headroom_low_fn)(void);
void (*sp_stack_too_deep_fn)(void);
#define SP_SLAB_STACK_CHECK() do { if (SP_EXPECT(sp_stack_headroom_low_fn && sp_stack_headroom_low_fn(), 0)) sp_stack_too_deep_fn(); } while (0)
/* SP_NO_SLAB (sp_gc.h): the allocation front below stays (it is the
   program's sp_gc_alloc), but never takes the slab path, so the chunks,
   bitmaps and per-worker tables leave the link with the rest. */
#ifdef SP_NO_SLAB
#define SP_SLAB_LIVE 0
#else
#define SP_SLAB_LIVE (sp_slab_on > 0)
#endif
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif
#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif

#define SP_SLAB_ARENA   ((size_t)4 << 20)
#define SP_SLAB_CHUNK   ((size_t)16 << 10)
#define SP_SLAB_NCHUNK  (SP_SLAB_ARENA / SP_SLAB_CHUNK)   /* 256 */
#define SP_SLAB_NCLS    27
#define SP_SLAB_MAX     2048
/* chunk 0 is the header table (256 x 64 B); chunks 1..SP_SLAB_META hold the
   bitmaps (256 x 384 B = 96 KB = 6 chunks); the rest are carved */
#define SP_SLAB_META    6
#define SP_SLAB_FIRST   (1 + SP_SLAB_META)
/* fully free chunks a worker keeps resident across a full cycle per class, at least (64 KB) */
#define SP_SLAB_RESERVE 4
/* the most slots a chunk holds (16 KB / 32 B), in 64-bit words */
#define SP_SLAB_NW      8

#ifdef SP_THREADS
#define SP_SLAB_NWK SP_MAX_WORKERS
#define SP_SLAB_WID() (sp_worker_id)
static inline int sp_worker_id_shadow(void) { return sp_worker_id; }
#else
#define SP_SLAB_NWK 1
#define SP_SLAB_WID() 0
static inline int sp_worker_id_shadow(void) { return 0; }
#endif
void sp_slab_note(const void *p, int what);
extern int sp_slab_verify_on;

/* 16-byte steps to 256, then coarser: an object header is 48 bytes and a
   string header 24, and most blocks are a header plus a few words, so the
   fine steps are where the population is. Past SP_SLAB_MAX a block is
   malloc'd as before. */
static const uint16_t sp_slab_csize[SP_SLAB_NCLS] = {
  32, 48, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224, 240, 256,
  320, 384, 448, 512, 640, 768, 896, 1024, 1280, 1536, 1792, 2048 };
static uint8_t sp_slab_cls_of[SP_SLAB_MAX / 16 + 1];   /* (need+15)/16 -> class */
/* On macOS a page is 16 KB, so a class a program hardly uses has a whole
   page of the footprint for a few blocks: 26 Structs of 26 sizes, 5 KB of
   them, took 16 chunks. There the sizes start out in a few shared classes (a
   power of two each, from SP_SLAB_SHARED_MIN), and a size gets the class it
   fits when a block of it would have its shared class carve one chunk more
   (sp_slab_own_class). A block of a shared class is a slot like any other;
   it is only larger than it need be, and the chunk knows its class, so what
   was handed out before the change is not touched by it. The table is one
   for all workers, and a worker may read an entry while another changes it:
   either answer is a class the block fits in. Elsewhere a page is 4 KB and
   an arena may stand on huge ones, so sharing would save nothing. */
#if defined(__APPLE__) && defined(__MACH__)
#define SP_SLAB_SHARED_MIN 128
#define SP_SLAB_CLS(need) SP_ATOMIC_LOAD(&sp_slab_cls_of[((need) + 15) >> 4], __ATOMIC_RELAXED)
#else
#define SP_SLAB_CLS(need) sp_slab_cls_of[((need) + 15) >> 4]
#endif
/* offset-in-chunk / csize as a multiply: (off * recip) >> 32 is exact for
   every off < 16 KB, checked at init */
static uint32_t sp_slab_recip[SP_SLAB_NCLS];
static uint16_t sp_slab_nslots_of[SP_SLAB_NCLS];

typedef struct sp_slab_chunk {
  struct sp_slab_chunk *next_avail;   /* the owner's available list, per class */
  struct sp_slab_chunk *own_next, *own_prev;   /* the owner's owned list, every chunk it carved */
  uint32_t nslots;
  uint16_t hint;                      /* the word the last allocation came from */
  uint16_t cls, wid;
  uint8_t on_avail;                   /* listed on the owner's available list */
  uint8_t in_use;                     /* holds a class; 0 = empty, on the global pool */
  uint8_t touched;                    /* has resident pages since the last release */
  uint8_t reusable;                   /* released as MADV_FREE_REUSABLE (macOS): reuse it first */
  uint8_t has_young[2];               /* chunk may have young slots in epoch 0/1 */
  uint8_t has_mark;                   /* chunk may have mark bits set */
  uint8_t has_old;                    /* chunk may have old slots */
  uint8_t has_parked;                 /* chunk may have parked (pooled) headers */
  uint8_t _pad[64 - sizeof(void *) * 3 - 4 - 2 * 3 - 9];   /* a 64-byte header on any pointer width */
} sp_slab_chunk;
typedef char sp_slab_chunk_is_one_line[sizeof(sp_slab_chunk) == 64 ? 1 : -1];

/* one slot's worth of state per chunk: six bitmaps of SP_SLAB_NW words */
typedef struct sp_slab_bm {
  uint64_t young[2][SP_SLAB_NW];
  uint64_t old[SP_SLAB_NW];
  uint64_t mark[SP_SLAB_NW];
  uint64_t fin[SP_SLAB_NW];
  uint64_t pin[SP_SLAB_NW];
} sp_slab_bm;
typedef char sp_slab_bm_is_384[sizeof(sp_slab_bm) == 384 ? 1 : -1];
typedef char sp_slab_meta_fits[SP_SLAB_NCHUNK * sizeof(sp_slab_bm) <= SP_SLAB_META * SP_SLAB_CHUNK ? 1 : -1];

typedef struct sp_slab_arena {
  sp_slab_chunk ch[SP_SLAB_NCHUNK];   /* ch[0] is this table itself, never carved */
} sp_slab_arena;

/* The allocation count of a worker (GC.stat's total_allocated_objects),
   8-aligned for the threaded build's 64-bit atomics: on 32-bit x86 the ABI
   aligns a uint64_t in a struct to 4, as for sp_bm_aword below. */
#if defined(SP_THREADS) && SP_ATOMICS_BUILTIN
typedef uint64_t sp_slab_count __attribute__((aligned(8)));
#else
typedef uint64_t sp_slab_count;
#endif

typedef struct {
  sp_slab_count alloc_count;   /* objects this worker allocated, since start-up (first, so 8-aligned) */
  sp_slab_chunk *cur[SP_SLAB_NCLS];
  sp_slab_chunk *avail[SP_SLAB_NCLS];
  /* The allocation cache, per class: a word of the current chunk with its
     free bits (wmask, not claimed yet), and per kind (0: objects, claimed
     in the epoch's young word; 1: payloads, claimed in
     pin) a RUN of consecutive slots cut from that word, claimed in the
     bitmap all at once and handed out by a bump of rnext up to rend. The
     two kinds keep their runs through each other's refills: dropping a
     run on a kind switch orphaned its claimed rest until the next
     collection, and a server alternating hash tables with objects of the
     same class orphaned gigabytes that way. A slot claimed and not yet
     handed out is in the bitmap and garbage in memory; nothing reads it,
     and the collector unclaims every worker's remainders under the barrier
     (sp_slab_runs_release) before it walks or sweeps anything. */
  uint64_t wmask[SP_SLAB_NCLS];     /* free bits of the cached word not claimed yet */
  uint64_t *wyoung[SP_SLAB_NCLS];   /* the cached word in this epoch's young bitmap */
  uint64_t *wpin[SP_SLAB_NCLS];     /* the same word of the pin bitmap */
  uint64_t *wfin[SP_SLAB_NCLS];     /* the same word of the fin bitmap */
  char *wbase[SP_SLAB_NCLS];        /* slot 0 of that word */
  char *rnext[2][SP_SLAB_NCLS];     /* the run's next slot, per kind */
  char *rend[2][SP_SLAB_NCLS];      /* one past the run's last slot */
  char *rbase[2][SP_SLAB_NCLS];     /* slot 0 of the run's word (the fin bit is computed from it) */
  uint64_t *rclaim[2][SP_SLAB_NCLS];   /* the word the run was claimed in (unclaimed from there at a release) */
  uint64_t *rfin[2][SP_SLAB_NCLS];     /* the run's word in the fin bitmap */
  sp_slab_chunk *owned;              /* every chunk this worker carved, doubly linked */
  long taken;        /* chunks this worker started allocating into since the last release */
  int taken_cls[SP_SLAB_NCLS];   /* the same, per class: what each class will need again next cycle */
  int kept_cls[SP_SLAB_NCLS];    /* reserve allowed at the last release */
  int released;      /* cycle of this worker's last release */
  int sweeping;      /* a sweep of this worker's chunks is running (the release waits it out) */
  char _pad[64 - ((16 * SP_SLAB_NCLS * sizeof(void *) + SP_SLAB_NCLS * (sizeof(uint64_t) + 2 * sizeof(int)) + sizeof(void *) + sizeof(long) + 2 * sizeof(int) + sizeof(sp_slab_count)) % 64)];
} sp_slab_worker;
_Static_assert(offsetof(sp_slab_worker, alloc_count) == 0, "alloc_count must be first in sp_slab_worker");
_Static_assert(sizeof(sp_slab_worker) % 64 == 0, "sp_slab_worker must be a multiple of 64 bytes");

static sp_slab_worker sp_slab_wk[SP_SLAB_NWK];
/* the workers that cut a run since the last sp_slab_runs_release, the only
   ones it walks: under SPINEL_GC_STRESS=1 a collection runs at every
   allocation, and walking every class of all SP_SLAB_NWK workers was most
   of its cost (gc_minor_thread_local_slot, 410k collections) */
static uint64_t sp_slab_cut[(SP_SLAB_NWK + 63) / 64];
/* the highest worker that has carved a chunk: only a worker that carved
   one owns chunks (ch->wid), so no other has an avail list to release,
   and a full collection's release walks no further (#10210: under
   SP_THREADS it walked all SP_SLAB_NWK workers of a program that ran one) */
static int sp_slab_wk_hi = -1;
uintptr_t sp_slab_base = 0;  /* the reservation (read inline by sp_slab_owns) */
static uintptr_t sp_slab_brk = 0;   /* how much of it is in use */
size_t sp_slab_cap = 0;
static sp_slab_chunk *sp_slab_empty = NULL;   /* chunks holding no class */
int sp_slab_on = -1;                          /* decided once from the environment */
/* The parity of the epoch new allocations join. The collector flips it under
   the barrier (sp_slab_epoch_flip), where no mutator runs. */
unsigned sp_slab_epoch = 0;
#ifdef SP_THREADS
#include <pthread.h>
static pthread_mutex_t sp_slab_lock = PTHREAD_MUTEX_INITIALIZER;
#define SP_SLAB_LOCK()   sp_mutex_rt_lock(&sp_slab_lock)
#define SP_SLAB_UNLOCK() sp_mutex_rt_unlock(&sp_slab_lock)
#else
#define SP_SLAB_LOCK()   ((void)0)
#define SP_SLAB_UNLOCK() ((void)0)
#endif
/* The bitmap operations. Threaded, every one is atomic: a sweeper clears
   bits of a chunk its owner allocates from, a pool hands a header back on
   another thread, a finalizer frees a payload from anywhere. Single-
   threaded nothing runs beside the program, and a locked instruction per
   allocation and per death was a fifth of an allocation-bound benchmark. */
#ifdef SP_THREADS
/* A bitmap word as the atomics see it: 8-aligned. On 32-bit x86 the ABI
   aligns a uint64_t in a struct to 4, and clang then turns a 64-bit atomic
   into a libatomic call (__atomic_load_8), which nothing links; gcc inlines
   it either way. The words are 8-aligned in fact: the bitmaps sit in a page-
   aligned arena, in 384-byte records of nothing but uint64_t. */
#if SP_ATOMICS_BUILTIN
typedef uint64_t sp_bm_aword __attribute__((aligned(8)));
#else
typedef uint64_t sp_bm_aword;
#endif
static inline uint64_t bm_or(uint64_t *p, uint64_t v) { return SP_ATOMIC_FETCH_OR((sp_bm_aword *)p, v, __ATOMIC_ACQ_REL); }
static inline uint64_t bm_or_rlx(uint64_t *p, uint64_t v) { return SP_ATOMIC_FETCH_OR((sp_bm_aword *)p, v, __ATOMIC_RELAXED); }
static inline uint64_t bm_and(uint64_t *p, uint64_t v) { return SP_ATOMIC_FETCH_AND((sp_bm_aword *)p, v, __ATOMIC_ACQ_REL); }
static inline uint64_t bm_load(const uint64_t *p) { return SP_ATOMIC_LOAD((const sp_bm_aword *)p, __ATOMIC_ACQUIRE); }
static inline void bm_store(uint64_t *p, uint64_t v) { SP_ATOMIC_STORE((sp_bm_aword *)p, v, __ATOMIC_RELEASE); }
#endif
/* The claim of an object slot writes the current epoch's young word, which
   has one writer: the chunk's owner, on its own thread. Nothing else sets or
   clears a bit there -- the sweep works the epoch that closed, the mark
   writes the old and mark words, the pools that used to hand a slot back
   (sp_slab_relive) are bypassed with the slab on -- so the claim is a plain
   read-modify-write on both builds. A payload's claim word is pin, which a
   freeze or a sweep on another thread writes too, and stays atomic. */
#ifdef SP_THREADS
/* atomic load and store, not a locked instruction: the sweeper reads this
   word (a parked header is one in no generation), and the model wants the
   two sides atomic; with one writer the read-modify-write loses nothing.
   Aging's carry into the current epoch would be a second writer, which is
   one more reason it stays off with the slab on. */
static inline uint64_t bm_or_owned(uint64_t *p, uint64_t v) { uint64_t o = SP_ATOMIC_LOAD((sp_bm_aword *)p, __ATOMIC_RELAXED); SP_ATOMIC_STORE((sp_bm_aword *)p, o | v, __ATOMIC_RELEASE); return o; }
static inline uint8_t sf_load(const uint8_t *p) { return SP_ATOMIC_LOAD(p, __ATOMIC_ACQUIRE); }
static inline uint8_t sf_load_rlx(const uint8_t *p) { return SP_ATOMIC_LOAD(p, __ATOMIC_RELAXED); }
static inline void sf_store(uint8_t *p, uint8_t v) { SP_ATOMIC_STORE(p, v, __ATOMIC_RELEASE); }
static inline void sf_store_rlx(uint8_t *p, uint8_t v) { SP_ATOMIC_STORE(p, v, __ATOMIC_RELAXED); }
#else
static inline uint64_t bm_or_owned(uint64_t *p, uint64_t v) { uint64_t o = *p; *p = o | v; return o; }
static inline uint8_t sf_load(const uint8_t *p) { return *p; }
static inline uint8_t sf_load_rlx(const uint8_t *p) { return *p; }
static inline void sf_store(uint8_t *p, uint8_t v) { *p = v; }
static inline void sf_store_rlx(uint8_t *p, uint8_t v) { *p = v; }
#endif
#ifndef SP_THREADS
static inline uint64_t bm_or(uint64_t *p, uint64_t v) { uint64_t o = *p; *p = o | v; return o; }
static inline uint64_t bm_and(uint64_t *p, uint64_t v) { uint64_t o = *p; *p = o & v; return o; }
static inline uint64_t bm_load(const uint64_t *p) { return *p; }
static inline void bm_store(uint64_t *p, uint64_t v) { *p = v; }
#endif

/* One reservation, aligned to the arena size so a slot's arena and chunk are
   address arithmetic. Mapped twice the size and trimmed to the aligned
   middle; the pages are untouched until a chunk is carved, so the size costs
   nothing but address space. */
static void sp_slab_reserve(void) {
#if defined(__wasi__) || defined(__EMSCRIPTEN__)
  /* wasm has one linear memory that only grows: nothing to reserve, trim or
     give back. 64 MB is taken as one aligned block (an engine commits its
     pages as they are touched); past it every block is a malloc.
     SPINEL_GC_SLAB_MB=N takes N MB instead, rounded down to the 4 MB arena:
     a host may count the whole memory, touched or not, against a limit, and
     a small program needs little of the 64. Below one arena, or a value
     that is not a number, the slab is off, as with SPINEL_GC_SLAB=0. A size
     the memory cannot hold is halved until it fits, as on a native host. */
  { size_t want = (size_t)64 << 20; void *m = NULL;
    const char *e = getenv("SPINEL_GC_SLAB_MB");
    if (e && *e) {
      /* strtol, not atol: long is 32 bits here, and atol's overflow is
         undefined (4294967304 came out as 8); strtol saturates */
      char *end;
      long mb = strtol(e, &end, 10);
      if (*end != '\0' || mb < 0) mb = 0;   /* "8MB", "0x40": not a number */
      if (mb > 2048) mb = 2048;   /* half the 4 GB a wasm32 memory can reach */
      want = ((size_t)mb << 20) & ~(SP_SLAB_ARENA - 1);
    }
    for (; want >= SP_SLAB_ARENA; want = (want >> 1) & ~(SP_SLAB_ARENA - 1))
      if (posix_memalign(&m, SP_SLAB_ARENA, want) == 0) { sp_slab_base = sp_slab_brk = (uintptr_t)m; sp_slab_cap = want; return; }
    sp_slab_on = 0;
    return; }
#endif
  /* 16 GB of address space on a 64-bit host; a 32-bit one has 2 to 3 GB
     for everything, so it asks for 512 MB and settles for what it gets
     (16 << 30 is 0 in its size_t, which asked for nothing and turned the
     slab off) */
  size_t want = sizeof(void *) >= 8 ? (size_t)16 << 30 : (size_t)512 << 20;
  while (want >= ((size_t)64 << 20)) {
    size_t len = want + SP_SLAB_ARENA;
    void *m = mmap(NULL, len, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (m != MAP_FAILED) {
      uintptr_t lo = (uintptr_t)m, base = (lo + SP_SLAB_ARENA - 1) & ~(SP_SLAB_ARENA - 1);
      if (base > lo) munmap((void *)lo, base - lo);
      uintptr_t hi = lo + len, top = base + want;
      if (hi > top) munmap((void *)top, hi - top);
      sp_slab_base = sp_slab_brk = base;
      sp_slab_cap = want;
      /* Keep the untouched reservation out of a core dump: the kernel writes a
         mapping's every page, zero or not, and 16 GB of them took a crashing
         program 20 s to die (a minute and more on CI). The arenas actually
         carved are put back in, one at a time, as they are handed out. */
#ifdef MADV_DONTDUMP
      madvise((void *)base, want, MADV_DONTDUMP);
#endif
      return;
    }
    want >>= 2;
  }
  sp_slab_on = 0;   /* no range at all: every block is a malloc */
}

/* Is jemalloc the process's malloc? Its thread caches did what the free
   list did, and measured beside them the free-list slab was a loss
   (campfire's room page 2,680 req/s with jemalloc alone against 2,470 with
   the slab on top: the per-free atomics landed on caches that were already
   free-list pops), so the slab used to default off when jemalloc was
   present. The bitmap sweep changed the comparison: with it the slab under
   jemalloc answers the same requests a second as jemalloc alone (5,570
   against 5,560) on 17% less CPU and 13% less memory, the part jemalloc's
   caches cannot do being the sweep that never touches the dead. So the slab
   is on regardless now; the detection stays for the report and for
   SPINEL_GC_SLAB=0. Detection is jemalloc's own mallctl symbol, resolved by
   the dynamic linker from a linked or preloaded jemalloc; nothing else
   defines it. */
#if defined(__APPLE__)
#include <dlfcn.h>
static int sp_slab_jemalloc_present(void) { return dlsym(RTLD_DEFAULT, "mallctl") != NULL; }
#elif SP_HAVE_WEAK
extern int mallctl(const char *, void *, size_t *, void *, size_t) SP_WEAK;
static int sp_slab_jemalloc_present(void) { return mallctl != NULL; }
#else
/* no weak symbols (sp_compat.h): jemalloc goes unreported */
static int sp_slab_jemalloc_present(void) { return 0; }
#endif

#if defined(__GLIBC__)
#include <malloc.h>
#endif
static void sp_slab_init(void) {
  const char *e = getenv("SPINEL_GC_SLAB");
#if defined(__GLIBC__)
  /* The blocks past the slab's largest class are malloc's, and glibc trims
     the top of its heap whenever a free leaves 128 KB there: a program
     churning arrays of a few tens of kilobytes had the heap's top shrink
     and grow again on every one (900 brk calls and 6,000 page faults on a
     20 ms benchmark). The collector returns memory itself, with a
     malloc_trim after every full cycle, so the automatic trim can wait
     for a larger top. Setting any of these switches off glibc's dynamic
     mmap threshold (which climbs as large blocks are freed), so it is set
     here too: left at its 128 KB start, every page a server rendered
     (400 KB) was an mmap and a munmap, 140 page faults a request, and a
     test building a megabyte string 4,800 times faulted 760,000 pages.
     A megabyte of top and a 4 MB mmap threshold: a server's arenas keep
     at most a megabyte of free top each (32 MB kept 100 MB more resident
     across 33 workers, and 4 MB 60 MB more), and its 400 KB pages stay
     on the heap. */
  mallopt(M_TRIM_THRESHOLD, 1 << 20);
  mallopt(M_TOP_PAD, 1 << 20);
  mallopt(M_MMAP_THRESHOLD, 4 << 20);
#endif
  /* whether the slab is on, and its reservation, come first: with it off
     (SPINEL_GC_SLAB=0, or SPINEL_GC_SLAB_MB below an arena on wasm) no
     allocation reads the tables below, every use being behind sp_slab_on,
     and building them was most of a small program's run there: the
     reciprocal check walks every offset of a chunk for every class, some
     640,000 instructions (#8401) */
  if (e && *e) sp_slab_on = (*e != '0');
  else sp_slab_on = 1;
  (void)sp_slab_jemalloc_present;
  if (sp_slab_on) sp_slab_reserve();
  if (!sp_slab_on) return;
  int c = 0;
  for (unsigned i = 0; i <= SP_SLAB_MAX / 16; i++) {
    while (c < SP_SLAB_NCLS - 1 && sp_slab_csize[c] < i * 16) c++;
    sp_slab_cls_of[i] = (uint8_t)c;
  }
  /* sp_gc_alloc_sized (sp_alloc.h) and the fronts it picks take a block of
     256 bytes or less to be in the class of its size rounded up to 16, the
     first of them 32: the table has to say the same */
  for (unsigned i = 0; i <= 16; i++) {
    unsigned k = i <= 2 ? 0 : i - 2;
    if (sp_slab_cls_of[i] != k || sp_slab_csize[k] != 32 + 16 * k) { fputs("spinel: the slab's size classes moved; sp_gc_alloc_sized follows them by arithmetic\n", stderr); abort(); }
  }
#ifdef SP_SLAB_SHARED_MIN
  /* the shared classes to start with */
  for (unsigned i = 0, k = 0; i <= SP_SLAB_MAX / 16; i++) {
    while (sp_slab_csize[k] < i * 16 || (sp_slab_csize[k] & (sp_slab_csize[k] - 1)) || sp_slab_csize[k] < SP_SLAB_SHARED_MIN) k++;
    sp_slab_cls_of[i] = (uint8_t)k;
  }
#endif
  for (int k = 0; k < SP_SLAB_NCLS; k++) {
    unsigned cs = sp_slab_csize[k];
    sp_slab_nslots_of[k] = (uint16_t)(SP_SLAB_CHUNK / cs);
    /* the smallest reciprocal that divides every in-chunk offset exactly.
       r * cs is 2^32 + e with e < cs, so off * r >> 32 is off / cs plus
       (rem + off * e / 2^32) / cs, exact while off * e < 2^32: true of the
       chunk's last offset is true of all. Only a class it fails for walks
       the offsets, which for every class was most of a small program's
       run (a third of a million instructions at startup) */
    uint32_t r = (uint32_t)((((uint64_t)1 << 32) + cs - 1) / cs);
    uint64_t e = (uint64_t)r * cs - ((uint64_t)1 << 32);
    if ((uint64_t)(SP_SLAB_CHUNK - 16) * e >= ((uint64_t)1 << 32))
      for (unsigned off = 0; off < SP_SLAB_CHUNK; off += 16)
        if ((unsigned)(((uint64_t)off * r) >> 32) != off / cs) { r = 0; break; }
    sp_slab_recip[k] = r;   /* 0: divide (never, checked here) */
  }
}

static inline sp_slab_chunk *sp_slab_chunk_of(const void *p) {
  uintptr_t a = (uintptr_t)p;
  sp_slab_arena *ar = (sp_slab_arena *)(a & ~(SP_SLAB_ARENA - 1));
  return &ar->ch[(a & (SP_SLAB_ARENA - 1)) / SP_SLAB_CHUNK];
}
static inline char *sp_slab_chunk_base(sp_slab_chunk *ch) {
  sp_slab_arena *ar = (sp_slab_arena *)((uintptr_t)ch & ~(SP_SLAB_ARENA - 1));
  return (char *)ar + (size_t)(ch - ar->ch) * SP_SLAB_CHUNK;
}
static inline sp_slab_bm *sp_slab_bm_of(sp_slab_chunk *ch) {
  sp_slab_arena *ar = (sp_slab_arena *)((uintptr_t)ch & ~(SP_SLAB_ARENA - 1));
  return (sp_slab_bm *)((char *)ar + SP_SLAB_CHUNK) + (ch - ar->ch);
}
/* a pointer anywhere inside a slot names it: the chunk, its bitmaps, and the
   slot's word and bit */
typedef struct { sp_slab_chunk *ch; sp_slab_bm *bm; unsigned w; uint64_t bit; unsigned idx; } sp_slab_loc;
static inline void sp_slab_locate(const void *p, sp_slab_loc *l) {
  uintptr_t a = (uintptr_t)p;
  l->ch = sp_slab_chunk_of(p);
  l->bm = sp_slab_bm_of(l->ch);
  unsigned off = (unsigned)(a & (SP_SLAB_CHUNK - 1));
  unsigned cls = l->ch->cls;
  unsigned idx = sp_slab_recip[cls] ? (unsigned)(((uint64_t)off * sp_slab_recip[cls]) >> 32) : off / sp_slab_csize[cls];
  l->idx = idx;
  l->w = idx >> 6;
  l->bit = (uint64_t)1 << (idx & 63);
}

/* Handing a chunk's pages back to the kernel, and taking them again. Linux's
   MADV_DONTNEED drops the pages at once. macOS's keeps them resident and
   counted in the footprint -- and so does MADV_FREE -- until the system
   needs the memory, so a process that came down from a peak still showed
   it; MADV_FREE_REUSABLE takes the pages out of the footprint at once, and
   the chunk is then marked reusable to the kernel again (MADV_FREE_REUSE)
   when it is carved, before any slot of it is written, which is what keeps
   the footprint's account of it right. A give-back the kernel refuses
   answers 0: the pages are still resident, so the chunk stays touched (the
   next release tries again) and is not reusable. A refused MADV_FREE_REUSE
   leaves nothing to undo: the pages are the process's either way. The pages read as before or as
   zero either way, which the carve does not depend on: each block is
   zeroed as it is handed out. */
#if defined(__APPLE__) && defined(MADV_FREE_REUSABLE) && defined(MADV_FREE_REUSE)
#define SP_SLAB_REUSABLE 1
static int sp_slab_give_back(char *lo, size_t len) { return madvise(lo, len, MADV_FREE_REUSABLE) == 0; }
static void sp_slab_take_back(sp_slab_chunk *ch) {
  madvise(sp_slab_chunk_base(ch), SP_SLAB_CHUNK, MADV_FREE_REUSE);
  ch->reusable = 0;
}
#else
#define SP_SLAB_REUSABLE 0
static int sp_slab_give_back(char *lo, size_t len) { return madvise(lo, len, MADV_DONTNEED) == 0; }
static void sp_slab_take_back(sp_slab_chunk *ch) { ch->reusable = 0; }
#endif

/* The next arena of the reservation: its header table and bitmaps are zero
   already (an untouched page of the mapping reads as zero), so only the empty
   list needs writing. On wasm the reservation is malloc'd memory
   (sp_slab_reserve), which may be memory the program freed: the metadata
   chunks are cleared there, and only they -- the rest is zeroed block by
   block as it is handed out, and clearing it would touch every page. */
static int sp_slab_next_arena(void) {
  if (sp_slab_brk + SP_SLAB_ARENA > sp_slab_base + sp_slab_cap) return 0;
  sp_slab_arena *ar = (sp_slab_arena *)sp_slab_brk;
  sp_slab_brk += SP_SLAB_ARENA;
#if defined(__wasi__) || defined(__EMSCRIPTEN__)
  memset((void *)ar, 0, (size_t)SP_SLAB_FIRST * SP_SLAB_CHUNK);
#endif
#ifdef MADV_DODUMP
  madvise((void *)ar, SP_SLAB_ARENA, MADV_DODUMP);   /* this arena holds objects: dump it */
#endif
#ifdef MADV_HUGEPAGE
  /* An arena is 4 MB, aligned: two huge pages where the kernel offers them
     (transparent_hugepage=madvise, the common setting). The program then
     faults an arena in twice instead of a thousand times, and walks it on
     two TLB entries; a list benchmark spent a third of its time in those
     faults. */
  { static int huge = -1;
    if (huge < 0) { const char *e = getenv("SPINEL_SLAB_HUGE"); huge = e ? atoi(e) : 1; }   /* SPINEL_SLAB_HUGE=0 turns it off */
    if (huge) madvise((void *)ar, SP_SLAB_ARENA, MADV_HUGEPAGE); }
#endif
  for (int i = (int)SP_SLAB_NCHUNK - 1; i >= SP_SLAB_FIRST; i--) {   /* pops then ascend in address */
    ar->ch[i].next_avail = sp_slab_empty;
    sp_slab_empty = &ar->ch[i];
  }
  return 1;
}

/* A free slot of the chunk, claimed into the current epoch's young word
   (or, for a payload, into old and pin). The owner is the only claimer, so
   the search reads the three generation words plainly: a bit a sweeper
   clears meanwhile is a slot it may find next time, and no bit it reads as
   clear can be set by anyone but itself. The claim is an atomic or all the
   same, because a sweep carrying an aged survivor into the current epoch
   writes the same word. NULL when the chunk has no free slot. */
/* The lowest run of consecutive free bits of the cached word, claimed
   whole for one kind and installed as its bump range. 0 when the word
   has none left. */
static int sp_slab_run(sp_slab_worker *wk, int cls, int payload) {
  uint64_t m = wk->wmask[cls];
  unsigned csize = sp_slab_csize[cls];
  uint64_t *claim = payload ? wk->wpin[cls] : wk->wyoung[cls];
  while (m) {
    uint64_t low = m & -m;
    uint64_t run = m & ~(m + low);   /* the carry from the lowest bit stops at the run's end */
    wk->wmask[cls] = m & ~run;
    uint64_t was = payload ? bm_or(claim, run) : bm_or_owned(claim, run);
    if (SP_EXPECT(was & run, 0)) {
      /* a bit of it was taken meanwhile (a pin on a slot the sweep is
         finalizing: only the pin word has other writers); keep what came
         before the first such bit, unclaim the rest */
      uint64_t bad = was & run;
      uint64_t keep = run & ((bad & -bad) - 1);
      bm_and(claim, ~(run & ~keep));
      run = keep;
      if (!run) { m = wk->wmask[cls]; continue; }
    }
    if (!payload) {
      sp_slab_chunk *ch = sp_slab_chunk_of(wk->wbase[cls]);
      unsigned e = sp_slab_epoch & 1;
      if (!sf_load_rlx(&ch->has_young[e])) sf_store(&ch->has_young[e], 1);
    }
    /* (the bits are consecutive: the carry from the lowest one lands past the last, or falls off the word. No popcount,
       which is a library call on a plain x86-64) */
    uint64_t past = run + (run & -run);
    unsigned i = (unsigned)SP_CTZ64(run), n = (past ? (unsigned)SP_CTZ64(past) : 64) - i;
    wk->rnext[payload][cls] = wk->wbase[cls] + (size_t)i * csize;
    wk->rend[payload][cls] = wk->rnext[payload][cls] + (size_t)n * csize;
    wk->rbase[payload][cls] = wk->wbase[cls];
    wk->rclaim[payload][cls] = claim;
    wk->rfin[payload][cls] = wk->wfin[cls];
    return 1;
  }
  return 0;
}
static inline void *sp_slab_take(sp_slab_worker *wk, int cls, sp_slab_chunk *ch, unsigned csize, int payload) {
  sp_slab_bm *bm = sp_slab_bm_of(ch);
  unsigned nw = (ch->nslots + 63) >> 6;
  unsigned w = ch->hint;
  unsigned e = sp_slab_epoch & 1;
  wk->wmask[cls] = 0;
  for (unsigned n = 0; n < nw; n++, w = (w + 1 == nw) ? 0 : w + 1) {
    uint64_t tail = (w == nw - 1 && (ch->nslots & 63)) ? ~(uint64_t)0 << (ch->nslots & 63) : 0;
    /* The four words are not one snapshot. The one writer that moves a
       slot from used to used on another thread is a pool handing a parked
       header back (sp_slab_relive): it sets the young bit and THEN clears
       the pin, so reading pin first and young after cannot see the slot
       in neither -- the pin is either still set, or young already is. A
       free (sp_slab_free) only ever turns used into free. The claim's own
       result is still checked (sp_slab_run). */
    uint64_t used = bm_load(&bm->old[w]) | bm_load(&bm->pin[w]);
    used |= bm_load(&bm->young[0][w]) | bm_load(&bm->young[1][w]) | tail;
    if (used == ~(uint64_t)0) continue;
    ch->hint = (uint16_t)w;
    /* the word, for the fast path: its claim word (this epoch's parity,
       or pin for a payload), its free bits, its first slot */
    wk->wmask[cls] = ~used;
    {
      unsigned wi = (unsigned)(wk - sp_slab_wk);
      uint64_t bit = (uint64_t)1 << (wi & 63);
      if (!(bm_load(&sp_slab_cut[wi >> 6]) & bit)) bm_or(&sp_slab_cut[wi >> 6], bit);
    }
    wk->wyoung[cls] = &bm->young[e][w];
    wk->wpin[cls] = &bm->pin[w];
    wk->wfin[cls] = &bm->fin[w];
    wk->wbase[cls] = sp_slab_chunk_base(ch) + (size_t)(w << 6) * csize;
    if (sp_slab_run(wk, cls, payload)) {
      char *p = wk->rnext[payload][cls];
      wk->rnext[payload][cls] = p + csize;
      if (sp_slab_verify_on) sp_slab_note(p, 40 + (int)e + (payload ? 2 : 0));
      return p;
    }
  }
  return NULL;
}

/* The slow path: the worker's current chunk for this class has no slot. NULL
   when the reservation is exhausted, and the caller mallocs. */
static SP_NOINLINE void *sp_slab_refill(sp_slab_worker *wk, int cls, unsigned csize, int payload) {
  sp_slab_chunk *ch;
  void *p = NULL;
  for (;;) {
#ifdef SP_THREADS
    /* pushed by a sweeper beside the running program (a compare-and-swap),
       popped only by the owner: the same exchange, with no ABA to lose to */
    ch = SP_ATOMIC_LOAD(&wk->avail[cls], __ATOMIC_ACQUIRE);
    while (ch) {
      sp_slab_chunk *nx = ch->next_avail;
      if (SP_ATOMIC_CAS(&wk->avail[cls], &ch, nx, 1, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) break;
    }
#else
    ch = wk->avail[cls];
    if (ch) wk->avail[cls] = ch->next_avail;
#endif
    if (!ch) break;
    ch->next_avail = NULL;
    SP_ATOMIC_STORE(&ch->on_avail, 0, __ATOMIC_RELEASE);
    /* A sweeper decides "not the current chunk" from a read that races with
       this function installing exactly that chunk, so the chunk we are
       allocating from can land on the list too. It has already been used up
       from the front by then: take a slot if one is left, else drop it and
       move on. */
    ch->hint = 0;
    p = sp_slab_take(wk, cls, ch, csize, payload);
    if (p) break;
  }
  if (!ch) {
    SP_SLAB_LOCK();
    if (!sp_slab_empty && !sp_slab_next_arena()) { SP_SLAB_UNLOCK(); return NULL; }
    ch = sp_slab_empty;
    sp_slab_empty = ch->next_avail;
    SP_SLAB_UNLOCK();
    ch->next_avail = NULL;
    if (ch->reusable) sp_slab_take_back(ch);
    ch->nslots = sp_slab_nslots_of[cls];
    ch->hint = 0;
    ch->cls = (uint16_t)cls;
    ch->wid = (uint16_t)(wk - sp_slab_wk);
    { int wi = (int)(wk - sp_slab_wk), hi = SP_ATOMIC_LOAD(&sp_slab_wk_hi, __ATOMIC_RELAXED);
      while (wi > hi && !SP_ATOMIC_CAS(&sp_slab_wk_hi, &hi, wi, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {} }
    ch->on_avail = 0;
    ch->in_use = 1;
    ch->has_young[0] = 0; ch->has_young[1] = 0;
    ch->has_mark = 0; ch->has_old = 0; ch->has_parked = 0;
    /* onto the owner's owned list: the sweep of this worker walks it */
    ch->own_prev = NULL;
    ch->own_next = wk->owned;
    if (wk->owned) wk->owned->own_prev = ch;
    SP_ATOMIC_STORE(&wk->owned, ch, __ATOMIC_RELEASE);
    p = sp_slab_take(wk, cls, ch, csize, payload);
  }
  SP_ATOMIC_STORE(&wk->cur[cls], ch, __ATOMIC_RELEASE);
  wk->taken++; wk->taken_cls[cls]++;
  ch->touched = 1;
  return p;
}

/* Zero a block of a class's size: 16 bytes a store, the count from the
   size, entered at the store that leaves exactly the block. Sizes above
   256 go to memset, which earns its call there. */
typedef struct { uint64_t a, b; } sp_slab_u16;
static SP_INLINE void sp_slab_zero(void *p, unsigned csize) {
  sp_slab_u16 *q = (sp_slab_u16 *)p;
  const sp_slab_u16 z = { 0, 0 };
  switch (csize >> 4) {
  case 16: q[15] = z; /* fallthrough */
  case 15: q[14] = z; /* fallthrough */
  case 14: q[13] = z; /* fallthrough */
  case 13: q[12] = z; /* fallthrough */
  case 12: q[11] = z; /* fallthrough */
  case 11: q[10] = z; /* fallthrough */
  case 10: q[9] = z; /* fallthrough */
  case 9: q[8] = z; /* fallthrough */
  case 8: q[7] = z; /* fallthrough */
  case 7: q[6] = z; /* fallthrough */
  case 6: q[5] = z; /* fallthrough */
  case 5: q[4] = z; /* fallthrough */
  case 4: q[3] = z; /* fallthrough */
  case 3: q[2] = z; /* fallthrough */
  case 2: q[1] = z; /* fallthrough */
  case 1: q[0] = z; return;
  default: memset(p, 0, csize); return;
  }
}
/* the same for a block known to be 256 bytes or less: no call on any path,
   which is what lets sp_gc_alloc's front run without a frame */
static SP_INLINE void sp_slab_zero_small(void *p, unsigned csize) {
  sp_slab_u16 *q = (sp_slab_u16 *)p;
  const sp_slab_u16 z = { 0, 0 };
  switch (csize >> 4) {
  case 16: q[15] = z; /* fallthrough */
  case 15: q[14] = z; /* fallthrough */
  case 14: q[13] = z; /* fallthrough */
  case 13: q[12] = z; /* fallthrough */
  case 12: q[11] = z; /* fallthrough */
  case 11: q[10] = z; /* fallthrough */
  case 10: q[9] = z; /* fallthrough */
  case 9: q[8] = z; /* fallthrough */
  case 8: q[7] = z; /* fallthrough */
  case 7: q[6] = z; /* fallthrough */
  case 6: q[5] = z; /* fallthrough */
  case 5: q[4] = z; /* fallthrough */
  case 4: q[3] = z; /* fallthrough */
  case 3: q[2] = z; /* fallthrough */
  case 2: q[1] = z; /* fallthrough */
  case 1: q[0] = z; return;
  default: SP_UNREACHABLE();
  }
}
#if defined(SP_BIG_MAP_MIN)
/* The mappings sp_big_map made: an open-addressing table from a mapping's
   address to its length, under its own lock. A mapping starts on a page, so
   only a page-aligned block is looked up, and a malloc'd block of any size is
   told apart without reading outside it.
   A mapping's length is a power of two up to SP_BIG_CLASS_MAX, so a freed one
   serves the next request of its size: it goes on its size's free list
   (linked through its first word) and is handed out again with its pages
   still in place. At the end of a full cycle (sp_big_release, beside
   sp_slab_release) each list keeps as many mappings as its size was asked
   for in either of the last two intervals between full cycles, and the rest
   are unmapped: a program that makes and drops large blocks keeps the ones
   it reuses (full cycles come at uneven intervals, hence two), and what a
   burst left leaves the footprint two full collections after it, or at once
   on an explicit GC.start (sp_big_release_all). */
#define SP_BIG_CLASS_MAX ((size_t)64 << 20)
#define SP_BIG_NCLASS    32
typedef struct { uintptr_t a; size_t len; } sp_big_ent;
static sp_big_ent *sp_big_tab; static size_t sp_big_cap, sp_big_n;
static size_t sp_big_page;
static void *sp_big_free_head[SP_BIG_NCLASS]; static size_t sp_big_cached;
static size_t sp_big_asked[SP_BIG_NCLASS], sp_big_asked_prev[SP_BIG_NCLASS];   /* requests of each size since the last full cycle, and in the interval before */
#ifdef SP_THREADS
static pthread_mutex_t sp_big_lock = PTHREAD_MUTEX_INITIALIZER;
#define SP_BIG_LOCK()   sp_mutex_rt_lock(&sp_big_lock)
#define SP_BIG_UNLOCK() sp_mutex_rt_unlock(&sp_big_lock)
#else
#define SP_BIG_LOCK()   ((void)0)
#define SP_BIG_UNLOCK() ((void)0)
#endif
static size_t sp_big_slot(uintptr_t a) { return (size_t)((a >> 14) * 0x9E3779B97F4A7C15ull >> 20) & (sp_big_cap - 1); }
static size_t sp_big_find(uintptr_t a) {   /* PRE: lock held, sp_big_cap > 0 */
  size_t i = sp_big_slot(a);
  while (sp_big_tab[i].a && sp_big_tab[i].a != a) i = (i + 1) & (sp_big_cap - 1);
  return i;
}
static int sp_big_grow(void) {   /* PRE: lock held */
  size_t oc = sp_big_cap, nc = oc ? oc * 2 : 256;
  sp_big_ent *ot = sp_big_tab, *nt = (sp_big_ent *)calloc(nc, sizeof *nt);
  if (!nt) return 0;
  sp_big_tab = nt; sp_big_cap = nc;
  for (size_t i = 0; i < oc; i++) if (ot[i].a) sp_big_tab[sp_big_find(ot[i].a)] = ot[i];
  free(ot);
  return 1;
}
static void sp_big_forget(size_t i) {   /* PRE: lock held; backward-shift delete */
  size_t j = i;
  for (;;) {
    sp_big_tab[i].a = 0; sp_big_tab[i].len = 0;
    for (;;) {
      j = (j + 1) & (sp_big_cap - 1);
      if (!sp_big_tab[j].a) { sp_big_n--; return; }
      size_t k = sp_big_slot(sp_big_tab[j].a);
      if (i <= j ? (i < k && k <= j) : (i < k || k <= j)) continue;
      break;
    }
    sp_big_tab[i] = sp_big_tab[j]; i = j;
  }
}
/* the size class of a request: its power of two, or -1 past the largest */
static int sp_big_class(size_t need, size_t *len) {
  if (need > SP_BIG_CLASS_MAX) { *len = (need + sp_big_page - 1) & ~(sp_big_page - 1); return -1; }
  int c = 0; size_t l = SP_BIG_MAP_MIN;
  while (l < need) { l <<= 1; c++; }
  *len = l; return c;
}
void *sp_big_map(size_t need, int zero) {
  if (!sp_big_page) sp_big_page = (size_t)getpagesize();
  size_t len; int c = sp_big_class(need, &len);
  if (c >= 0) {
    SP_BIG_LOCK();
    sp_big_asked[c]++;
    void *m = sp_big_free_head[c];
    if (m) { sp_big_free_head[c] = *(void **)m; sp_big_cached -= len; }
    SP_BIG_UNLOCK();
    if (m) { if (zero) memset(m, 0, need); return m; }
  }
  void *m = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (m == MAP_FAILED) return NULL;
  SP_BIG_LOCK();
  if ((sp_big_n + 1) * 2 > sp_big_cap && !sp_big_grow()) { SP_BIG_UNLOCK(); munmap(m, len); return NULL; }
  size_t i = sp_big_find((uintptr_t)m);
  sp_big_tab[i].a = (uintptr_t)m; sp_big_tab[i].len = len; sp_big_n++;
  SP_BIG_UNLOCK();
  return m;
}
size_t sp_big_len(const void *p) {
  if (!sp_big_page || ((uintptr_t)p & (sp_big_page - 1))) return 0;
  SP_BIG_LOCK();
  size_t len = sp_big_cap ? sp_big_tab[sp_big_find((uintptr_t)p)].len : 0;
  SP_BIG_UNLOCK();
  return len;
}
int sp_big_unmap(void *p) {
  if (!sp_big_page || ((uintptr_t)p & (sp_big_page - 1))) return 0;
  SP_BIG_LOCK();
  if (!sp_big_cap) { SP_BIG_UNLOCK(); return 0; }
  size_t i = sp_big_find((uintptr_t)p);
  if (!sp_big_tab[i].a) { SP_BIG_UNLOCK(); return 0; }
  size_t len = sp_big_tab[i].len, cl;
  int c = len <= SP_BIG_CLASS_MAX ? sp_big_class(len, &cl) : -1;
  if (c >= 0) {
    *(void **)p = sp_big_free_head[c];
    sp_big_free_head[c] = p; sp_big_cached += len;
    SP_BIG_UNLOCK();
    return 1;
  }
  sp_big_forget(i);
  SP_BIG_UNLOCK();
  munmap(p, len);
  return 1;
}
/* The end of a full cycle: each list keeps as many cached mappings as its
   size was asked for in either of the last two intervals (the most recently
   freed first), and the rest leave the process; all of them, for an explicit
   collection. */
static void sp_big_trim(int all) {
  SP_BIG_LOCK();
  for (int c = 0; c < SP_BIG_NCLASS; c++) {
    size_t keep = sp_big_asked[c] > sp_big_asked_prev[c] ? sp_big_asked[c] : sp_big_asked_prev[c];
    if (all) keep = 0;
    sp_big_asked_prev[c] = sp_big_asked[c];
    sp_big_asked[c] = 0;
    void **link = &sp_big_free_head[c];
    while (*link && keep) { link = (void **)*link; keep--; }
    void *m = *link;
    *link = NULL;
    while (m) {
      void *next = *(void **)m;
      size_t i = sp_big_find((uintptr_t)m), len = sp_big_tab[i].len;
      sp_big_forget(i);
      sp_big_cached -= len;
      munmap(m, len);
      m = next;
    }
  }
  SP_BIG_UNLOCK();
}
void sp_big_release(void) { sp_big_trim(0); }
void sp_big_release_all(void) { sp_big_trim(1); }
#endif
#ifdef SP_SLAB_SHARED_MIN
/* The class that blocks of `need` bytes fit, and theirs from here on. */
static int sp_slab_own_class(size_t need) {
  unsigned k = 0, lo;
  while (sp_slab_csize[k] < need) k++;
  lo = k ? sp_slab_csize[k - 1] / 16 + 1 : 0;
  for (unsigned i = lo; i <= sp_slab_csize[k] / 16; i++) SP_ATOMIC_STORE(&sp_slab_cls_of[i], (uint8_t)k, __ATOMIC_RELAXED);
  return (int)k;
}
#endif
/* The slow half of an allocation: the cached word is empty, so search the
   current chunk, else refill; past the largest class, or with the slab
   off, malloc (on macOS, a mapping from SP_BIG_MAP_MIN up). A failed malloc
   ends the program, or answers NULL when the caller can collect and try
   again (may_fail). */
static SP_NOINLINE void *sp_slab_alloc_slow(size_t need, int payload, int zero, int may_fail) {
#ifndef SP_NO_SLAB
  /* the next run of the cached word, if the word has one: as short a way as
     there is, since each block of a chunk whose free slots stand one by one
     takes it. The stack is asked about where a word is used up. */
  if (SP_SLAB_LIVE && need <= SP_SLAB_MAX) {
    int cls = SP_SLAB_CLS(need);
    sp_slab_worker *wk = &sp_slab_wk[SP_SLAB_WID()];
    if (wk->wmask[cls] && sp_slab_run(wk, cls, payload)) {
      char *p = wk->rnext[payload][cls];
      wk->rnext[payload][cls] = p + sp_slab_csize[cls];
      if (sp_slab_verify_on) sp_slab_note(p, 40 + (int)(sp_slab_epoch & 1) + (payload ? 2 : 0));
      if (zero) memset(p, 0, need);
      return p;
    }
  }
#endif
  SP_SLAB_STACK_CHECK();
#ifndef SP_NO_SLAB
  if (SP_EXPECT(sp_slab_on < 0, 0)) sp_slab_init();
#endif
  if (SP_SLAB_LIVE && need <= SP_SLAB_MAX) {
    int cls = SP_SLAB_CLS(need);
    unsigned csize = sp_slab_csize[cls];
    sp_slab_worker *wk = &sp_slab_wk[SP_SLAB_WID()];
    sp_slab_chunk *ch = wk->cur[cls];
    void *p = NULL;
    if (ch) p = sp_slab_take(wk, cls, ch, csize, payload);
#ifdef SP_SLAB_SHARED_MIN
    /* its shared class is full: on to the class of its own size */
    if (!p && ch && !SP_ATOMIC_LOAD(&wk->avail[cls], __ATOMIC_ACQUIRE) && sp_slab_own_class(need) != cls)
      return sp_slab_alloc_slow(need, payload, zero, may_fail);
#endif
    if (!p) p = sp_slab_refill(wk, cls, csize, payload);
    if (p) {
      if (zero) memset(p, 0, need);
      return p;
    }
  }
#ifdef SP_BIG_MAP_MIN
  if (need >= SP_BIG_MAP_MIN) { void *m = sp_big_map(need, zero); if (m) return m; }
#endif
  void *p = zero ? calloc(1, need) : malloc(need);
  if (!p && !may_fail) sp_oom_die();
  return p;
}
/* The fast half, inlined into the entry points: the next slot of the
   claimed run, a bump. The claim was made for the whole run when it was
   cut (sp_slab_run), so the bitmap is not touched here; an object with a
   finalizer sets its fin bit, in the word cached beside the claim word.
   A failed malloc answers NULL when may_fail is set (the caller can
   collect and try again); the entry points below take sp_slab_alloc_in,
   which ends the program instead. */
static SP_INLINE void *sp_slab_alloc_body(size_t need, int payload, int fin, int zero, int may_fail) {
  if (SP_EXPECT(SP_SLAB_LIVE && need <= SP_SLAB_MAX, 1)) {
    int cls = SP_SLAB_CLS(need);
    sp_slab_worker *wk = &sp_slab_wk[SP_SLAB_WID()];
    char *p = wk->rnext[payload][cls];
    if (SP_EXPECT(p != wk->rend[payload][cls], 1)) {
      unsigned csize = sp_slab_csize[cls];
      wk->rnext[payload][cls] = p + csize;
      if (fin) {
        unsigned i = (unsigned)(((uint64_t)(size_t)(p - wk->rbase[payload][cls]) * sp_slab_recip[cls]) >> 32);
        bm_or(wk->rfin[payload][cls], (uint64_t)1 << i);
      }
      /* zeroed slot by slot, the class size in 16-byte stores entered
         mid-run (a memset call, or a counted loop, costs more than the
         bytes at these sizes). Zeroing a whole free word in one memset at
         the refill measured worse: the string stores miss the cache on
         purpose, and the demand fills quintupled. */
      if (zero) sp_slab_zero(p, csize);
      if (SP_EXPECT(sp_slab_verify_on, 0)) sp_slab_note(p, 40 + (int)(sp_slab_epoch & 1) + (payload ? 2 : 0));
      return p;
    }
  }
  void *p = sp_slab_alloc_slow(need, payload, zero, may_fail);
  if (fin && p && SP_SLAB_LIVE && sp_slab_owns(p)) {
    sp_slab_loc l; sp_slab_locate(p, &l);
    bm_or(&l.bm->fin[l.w], l.bit);
  }
  return p;
}
static SP_INLINE void *sp_slab_alloc_in(size_t need, int payload, int fin, int zero) {
  return sp_slab_alloc_body(need, payload, fin, zero, 0);
}
/* GC.stat's total_allocated_objects: the objects of sp_gc_alloc_full,
   pool hits and SP_NO_SLAB sp_slab_alloc_obj_off in sp_gc_alloc_full_count,
   and those of the fast paths and slab sp_slab_alloc_obj counted per worker. A
   worker stores its own count, relaxed, and the sum reads each one. */
size_t sp_gc_alloc_full_count = 0;

static SP_INLINE void sp_slab_wk_count_alloc(sp_slab_worker *wk) {
#ifdef SP_THREADS
  SP_ATOMIC_STORE(&wk->alloc_count, wk->alloc_count + 1, __ATOMIC_RELAXED);
#else
  wk->alloc_count++;
#endif
}

long long sp_gc_total_allocated_objects(void) {
  unsigned long long n = (unsigned long long)SP_GC_CTR_GET(sp_gc_alloc_full_count);
#ifndef SP_NO_SLAB
  for (int i = 0; i < SP_SLAB_NWK; i++) {
#ifdef SP_THREADS
    n += (unsigned long long)SP_ATOMIC_LOAD(&sp_slab_wk[i].alloc_count, __ATOMIC_RELAXED);
#else
    n += (unsigned long long)sp_slab_wk[i].alloc_count;
#endif
  }
#endif
  return (long long)n;
}

/* An object with its header written, in one call: the fast path above, the
   zeroing, and the three header fields the collector reads (the flags are
   zero already). What sp_gc_alloc used to do in two calls and a memset. */
void *sp_slab_alloc_obj(size_t need, void (*fin)(void *), void (*scn)(void *)) {
  void *p = sp_slab_alloc_in(need, 0, fin != NULL, 1);
  sp_gc_hdr *h = (sp_gc_hdr *)p;
  h->finalize = fin; h->scan = scn; h->size = need;
#ifdef SP_NO_SLAB
  SP_GC_CTR_ADD(sp_gc_alloc_full_count, 1);
#else
  sp_slab_wk_count_alloc(&sp_slab_wk[SP_SLAB_WID()]);
#endif
  if (SP_EXPECT(sp_slab_verify_on, 0)) sp_slab_note(p, 1);
  return p;
}
/* The object allocation of the program, moved here from lib/sp_alloc.c so
   that the claim above, the header, and the collector's bookkeeping (the
   trigger, the byte count, the report) are one frame: what was two calls
   deep is inlined into one. The semantics are sp_alloc.c's. */
/* The lean front of sp_gc_alloc: no call on its path, so the compiler
   keeps it in caller-saved registers with no frame to build (every other
   case tail-calls the full form below). It runs when the slab is on and
   nothing wants a look at each allocation (the verifier, the report, the
   stress switch not yet read): sp_gc_alloc_fast_ok, recomputed by the full
   form and dropped by whoever turns one of those on. Every allocation that
   takes the full form stores it, beside the others reading it here, so it is
   stored and read through SP_GC_CTR_SET/GET, atomic in the threaded build:
   plainly it was a data race (ThreadSanitizer: sp_gc_alloc against
   sp_gc_alloc_full, and sp_gc_alloc_full against itself). Relaxed is enough:
   the stores all write the same value until one of the switches changes, and
   a switch turns on once, at start-up or in the first SPINEL_GC_VERIFY cycle. */
int sp_gc_alloc_fast_ok = 0;
static void *sp_gc_alloc_full(size_t sz, void (*fin)(void *), void (*scn)(void *));
/* Where a lean front finds its run used up: the next run of the cached word,
   and the object in its first slot. The front has seen that nothing wants a
   look at the allocation and that no collection is due, so a chunk whose
   survivors leave its free slots one by one costs a cut for each of them, and
   not the whole full form. A tail call, as the full form's is, so the front
   keeps no frame for it. */
static SP_NOINLINE void *sp_gc_alloc_next_run(size_t sz, void (*fin)(void *), void (*scn)(void *)) {
#ifndef SP_NO_SLAB
  size_t need = sizeof(sp_gc_hdr) + sz;
  int cls = SP_SLAB_CLS(need);
  sp_slab_worker *wk = &sp_slab_wk[SP_SLAB_WID()];
  if (wk->wmask[cls] && sp_slab_run(wk, cls, 0)) {
    unsigned csize = sp_slab_csize[cls];
    char *p = wk->rnext[0][cls];
    wk->rnext[0][cls] = p + csize;
    if (fin) {
      unsigned i = (unsigned)(((uint64_t)(size_t)(p - wk->rbase[0][cls]) * sp_slab_recip[cls]) >> 32);
      bm_or(wk->rfin[0][cls], (uint64_t)1 << i);
    }
    sp_slab_zero_small(p, csize);
    sp_gc_hdr *h = (sp_gc_hdr *)p;
    h->finalize = fin; h->scan = scn; h->size = need;
    sp_slab_wk_count_alloc(wk);
    sp_gc_bytes_add(need);
    return p + sizeof(sp_gc_hdr);
  }
#endif
  return sp_gc_alloc_full(sz, fin, scn);
}
void *sp_gc_alloc(size_t sz, void (*fin)(void *), void (*scn)(void *)) {
  size_t need = sizeof(sp_gc_hdr) + sz;
#ifdef SP_NO_SLAB
  (void)need; return sp_gc_alloc_full(sz, fin, scn);   /* no slab: the lean front never applies */
#endif
  if (SP_EXPECT(!SP_GC_CTR_GET(sp_gc_alloc_fast_ok) || need > 256, 0)) return sp_gc_alloc_full(sz, fin, scn);
  if (SP_EXPECT(SP_GC_CTR_GET(sp_gc_bytes) > SP_GC_CTR_GET(sp_gc_threshold), 0)) return sp_gc_alloc_full(sz, fin, scn);
  int cls = SP_SLAB_CLS(need);
  sp_slab_worker *wk = &sp_slab_wk[SP_SLAB_WID()];
  char *p = wk->rnext[0][cls];
  if (SP_EXPECT(p == wk->rend[0][cls], 0)) return sp_gc_alloc_next_run(sz, fin, scn);
  unsigned csize = sp_slab_csize[cls];
  wk->rnext[0][cls] = p + csize;
  if (fin) {
    unsigned i = (unsigned)(((uint64_t)(size_t)(p - wk->rbase[0][cls]) * sp_slab_recip[cls]) >> 32);
    bm_or(wk->rfin[0][cls], (uint64_t)1 << i);
  }
  sp_slab_zero_small(p, csize);
  sp_gc_hdr *h = (sp_gc_hdr *)p;
  h->finalize = fin; h->scan = scn; h->size = need;
  sp_slab_wk_count_alloc(wk);
  sp_gc_bytes_add(need);
  return p + sizeof(sp_gc_hdr);
}
/* The lean front for a String born in its handle (sp_str_alloc_born): the
   caller writes every field of the handle and of the bytes' header, and the
   bytes are written before anything reads them, so only the collector's
   header is cleared, not the whole slot with the bytes' capacity in it:
   that clearing made an interpolated String cost more than the string
   slab's had (#10651). */
void *sp_gc_alloc_born(size_t sz) {
  size_t need = sizeof(sp_gc_hdr) + sz;
#ifdef SP_NO_SLAB
  (void)need; return sp_gc_alloc_full(sz, NULL, NULL);
#endif
  if (SP_EXPECT(!SP_GC_CTR_GET(sp_gc_alloc_fast_ok) || need > 256, 0)) return sp_gc_alloc_full(sz, NULL, NULL);
  if (SP_EXPECT(SP_GC_CTR_GET(sp_gc_bytes) > SP_GC_CTR_GET(sp_gc_threshold), 0)) return sp_gc_alloc_full(sz, NULL, NULL);
  int cls = SP_SLAB_CLS(need);
  sp_slab_worker *wk = &sp_slab_wk[SP_SLAB_WID()];
  char *p = wk->rnext[0][cls];
  if (SP_EXPECT(p == wk->rend[0][cls], 0)) return sp_gc_alloc_next_run(sz, NULL, NULL);
  wk->rnext[0][cls] = p + sp_slab_csize[cls];
  memset(p, 0, sizeof(sp_gc_hdr));
  ((sp_gc_hdr *)p)->size = need;
  sp_slab_wk_count_alloc(wk);
  sp_gc_bytes_add(need);
  return p + sizeof(sp_gc_hdr);
}
/* The lean front once more, for a caller that knows the size at compile time
   and has no finalizer, which a constructor does: sizeof its class. One
   function per size class (sp_gc_alloc_sized, sp_alloc.h, picks it), so the
   class and the slot size are constants where sp_gc_alloc reads two tables,
   the finalizer test goes, and the zeroing is that many stores with no jump
   into them. Whatever sp_gc_alloc hands to the full form, this does too. */
static SP_INLINE void *sp_gc_alloc_lean(size_t need, void (*scn)(void *), unsigned csize) {
#ifdef SP_NO_SLAB
  (void)csize; return sp_gc_alloc_full(need - sizeof(sp_gc_hdr), NULL, scn);
#endif
  int cls = (int)(csize - 32) >> 4;
  if (SP_EXPECT(!SP_GC_CTR_GET(sp_gc_alloc_fast_ok), 0)) return sp_gc_alloc_full(need - sizeof(sp_gc_hdr), NULL, scn);
  if (SP_EXPECT(SP_GC_CTR_GET(sp_gc_bytes) > SP_GC_CTR_GET(sp_gc_threshold), 0)) return sp_gc_alloc_full(need - sizeof(sp_gc_hdr), NULL, scn);
  sp_slab_worker *wk = &sp_slab_wk[SP_SLAB_WID()];
  char *p = wk->rnext[0][cls];
  if (SP_EXPECT(p == wk->rend[0][cls], 0)) return sp_gc_alloc_next_run(need - sizeof(sp_gc_hdr), NULL, scn);
  wk->rnext[0][cls] = p + csize;
  sp_slab_zero_small(p, csize);
  sp_gc_hdr *h = (sp_gc_hdr *)p;
  h->scan = scn; h->size = need;
  sp_slab_wk_count_alloc(wk);
  sp_gc_bytes_add(need);
  return p + sizeof(sp_gc_hdr);
}
void *sp_gc_alloc_32(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 32); }
void *sp_gc_alloc_48(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 48); }
void *sp_gc_alloc_64(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 64); }
void *sp_gc_alloc_80(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 80); }
void *sp_gc_alloc_96(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 96); }
void *sp_gc_alloc_112(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 112); }
void *sp_gc_alloc_128(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 128); }
void *sp_gc_alloc_144(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 144); }
void *sp_gc_alloc_160(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 160); }
void *sp_gc_alloc_176(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 176); }
void *sp_gc_alloc_192(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 192); }
void *sp_gc_alloc_208(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 208); }
void *sp_gc_alloc_224(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 224); }
void *sp_gc_alloc_240(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 240); }
void *sp_gc_alloc_256(size_t need, void (*scn)(void *)) { return sp_gc_alloc_lean(need, scn, 256); }
/* An object's memory, at a point where a collection may run. When the
   heap has no room, the garbage of every generation may hold it: the
   allocation collects in full and tries once more before it ends the
   program. Where memory is short (a fixed heap, no overcommit, a
   ulimit), a collection that only the threshold would have run came too
   late. */
static void *sp_gc_alloc_or_collect(size_t need, void (*fin)(void *)) {
  void *p = sp_slab_alloc_body(need, 0, fin != NULL, 1, 1);
  if (SP_EXPECT(p != NULL, 1)) return p;
#ifndef SP_GC_NONE
  SP_ATOMIC_STORE(&sp_gc_full_next, 1, __ATOMIC_RELAXED);
#ifdef SP_THREADS
  sp_gc_collect_request();
#else
  sp_gc_collect_retune();
#endif
#endif
  return sp_slab_alloc_in(need, 0, fin != NULL, 1);
}
static SP_NOINLINE void *sp_gc_alloc_full(size_t sz, void (*fin)(void *), void (*scn)(void *)) {
  SP_SLAB_STACK_CHECK();
#ifdef SP_THREADS
  /* Lock-free fast path: the list push is a CAS (SP_GC_HEAP_PUSH) and the live-
     byte counter is atomic, so concurrent allocations need no mutex -- the old
     sp_heap_lock only serialized them and the string sweep, and both string
     allocation (per-worker heap) and every collection (stop-the-world) have
     moved off it. Removals happen only under stop-the-world with every mutator
     parked, so a push never races the sweep. The stress-threshold one-shot is
     idempotent under a race. */
  if (!sp_gc_stress_checked) { sp_gc_stress_checked = 1; const char *e = getenv("SPINEL_GC_STRESS"); if (e && *e && *e != '0') { SP_GC_CTR_SET(sp_gc_threshold, 2048); sp_gc_threshold_init = 2048; sp_gc_stress_pin = 1; } }
#ifndef SP_GC_NONE   /* (--gc=none: nothing collects, so nothing asks; #10699) */
  if (sp_gc_collection_wanted()) sp_stw_collect();
#endif
  size_t need = sizeof(sp_gc_hdr) + sz;
  sp_gc_hdr *h = sp_gc_alloc_or_collect(need, fin);
  h->finalize = fin; h->scan = scn; h->size = need;
  if (SP_EXPECT(sp_alloc_report_on, 0)) sp_alloc_report_count((void *)scn, sz);
  SP_GC_HEAP_PUSH(h); SP_GC_CTR_ADD(sp_gc_alloc_full_count, 1); sp_gc_bytes_add(need);
  if (SP_EXPECT(sp_slab_verify_on, 0)) sp_slab_note(h, 1);
  /* Stored only when it changes, which is once. Every lean allocation on
     every worker reads the flag, and the line it sits on holds the slab's other
     switches the allocation paths read (sp_slab_verify_on, sp_slab_epoch), so
     an unconditional store here took that line away from all of them on each
     allocation that came this way -- one past 256 bytes, a run that ran dry,
     a collection due -- and their next allocations missed on it. The byte
     count was made per-worker for the same reason (sp_gc_bytes_add). */
  { int ok = sp_gc_stress_checked && SP_SLAB_LIVE && !sp_slab_verify_on && !sp_alloc_report_on;
    if (SP_GC_CTR_GET(sp_gc_alloc_fast_ok) != ok) SP_GC_CTR_SET(sp_gc_alloc_fast_ok, ok); }
  return (char *)h + sizeof(sp_gc_hdr);
#else
  SP_HEAP_LOCK();
  /* The threshold store is atomic: sp_gc_collection_wanted reads it without
     the heap lock. threshold_init stays plain -- only retune reads it, under
     stop-the-world, ordered after this by the writer's park. */
  if (!sp_gc_stress_checked) { sp_gc_stress_checked = 1; const char *e = getenv("SPINEL_GC_STRESS"); if (e && *e && *e != '0') { SP_GC_CTR_SET(sp_gc_threshold, 2048); sp_gc_threshold_init = 2048; sp_gc_stress_pin = 1; } }
#ifndef SP_GC_NONE   /* (--gc=none: nothing collects, so nothing asks; #10699) */
  if (sp_gc_collection_wanted()) {
    sp_gc_collect_retune();
  }
#endif
  size_t need = sizeof(sp_gc_hdr) + sz;
  sp_gc_hdr *h = sp_gc_alloc_or_collect(need, fin);
  h->finalize = fin; h->scan = scn; h->size = need;
  if (SP_EXPECT(sp_alloc_report_on, 0)) sp_alloc_report_count((void *)scn, sz);
  SP_GC_HEAP_PUSH(h); SP_GC_CTR_ADD(sp_gc_alloc_full_count, 1); sp_gc_bytes_add(need);
  if (SP_EXPECT(sp_slab_verify_on, 0)) sp_slab_note(h, 1);
  SP_GC_CTR_SET(sp_gc_alloc_fast_ok, sp_gc_stress_checked && SP_SLAB_LIVE && !sp_slab_verify_on && !sp_alloc_report_on);
  SP_HEAP_UNLOCK();
  return (char *)h + sizeof(sp_gc_hdr);
#endif
}
/* A zeroed object slot the collector will sweep. */
void *sp_slab_alloc(size_t need) {
  void *p = sp_slab_alloc_in(need, 0, 0, 1);
  if (SP_EXPECT(sp_slab_verify_on, 0)) sp_slab_note(p, 1);
  return p;
}
/* A block no sweep frees: a container's payload, dying by an explicit free */
void *sp_slab_alloc_raw(size_t need) {
  void *p = sp_slab_alloc_in(need, 1, 0, 0);
  if (SP_EXPECT(sp_slab_verify_on, 0)) sp_slab_note(p, 3);
  return p;
}
void *sp_slab_zalloc_raw(size_t need) {
  void *p = sp_slab_alloc_in(need, 1, 0, 1);
  if (SP_EXPECT(sp_slab_verify_on, 0)) sp_slab_note(p, 3);
  return p;
}
/* the header gained a finalizer or a recycler after its allocation */
void sp_slab_set_fin(void *h) {
  if (sp_slab_on <= 0 || !sp_slab_owns(h)) return;
  sp_slab_loc l; sp_slab_locate(h, &l);
  bm_or(&l.bm->fin[l.w], l.bit);
  if (sp_slab_verify_on) sp_slab_note(h, 4);
}
/* sp_slab_pin's promise (below) for a frozen heap String in a block the
   slab does not own: one past the largest class, or any with the slab off
   (SPINEL_GC_SLAB=0, a reservation that failed). No bitmap pins such a
   block. The String is the GC object it was born in (sp_str_alloc_born), on
   the collector's lists, whose sweep frees what the mark did not reach, and
   the holders that count on the promise are no roots: the intern table of
   String#-@ and #dedup, and Module#name's cache through it, answered a
   freed String, or the mutable one allocated in its place. So the object
   is recorded here and marked with the roots of every collection
   (sp_slab_mark_pinned), which keeps it as the pin bit keeps a slot. It is
   recorded under the heap lock, as the intern table is, and read by the
   collector under the barrier, where no mutator is inside that lock. */
static void **sp_slab_pinned = NULL;
static size_t sp_slab_npinned = 0, sp_slab_pinned_cap = 0;
static void sp_slab_pin_outside(const void *p) {
  sp_str_hdr *h = ((sp_str_hdr *)(void *)((char *)p - 1)) - 1;
  char *o = (char *)SP_STR_BORN_LINK(h);
  /* not born in a handle: on the string lists, whose sweep keeps a frozen one */
  if (!o || o + sizeof(struct sp_String_s) != (char *)h) return;
  SP_HEAP_LOCK();
  if (sp_slab_npinned == sp_slab_pinned_cap) {
    size_t nc = sp_slab_pinned_cap ? sp_slab_pinned_cap * 2 : 64;
    void **nt = (void **)realloc(sp_slab_pinned, nc * sizeof(void *));
    if (!nt) sp_oom_die();
    sp_slab_pinned = nt; sp_slab_pinned_cap = nc;
  }
  sp_slab_pinned[sp_slab_npinned++] = o;
  SP_HEAP_UNLOCK();
}
void sp_slab_mark_pinned(void) {
  for (size_t i = 0; i < sp_slab_npinned; i++) sp_gc_mark(sp_slab_pinned[i]);
}
/* a frozen heap string: kept until the program ends, as a static literal is */
void sp_slab_pin(const void *p) {
  if (sp_slab_on <= 0 || !sp_slab_owns(p)) { sp_slab_pin_outside(p); return; }
  sp_slab_loc l; sp_slab_locate(p, &l);
  bm_or(&l.bm->pin[l.w], l.bit);
  if (sp_slab_verify_on) sp_slab_note(p, 9);
}
/* A dead header about to be handed to its pool: pinned, out of every
   sweep's reach, until the pool hands it out again or frees it. Its
   finalizer bit stays: a pinned slot is never dead, and the bit is what
   makes its next death run the recycler again. */
void sp_slab_park(void *h) {
  if (sp_slab_on <= 0 || !sp_slab_owns(h)) return;
  sp_slab_loc l; sp_slab_locate(h, &l);
  bm_or(&l.bm->pin[l.w], l.bit);
  if (!sf_load_rlx(&l.ch->has_parked)) sf_store(&l.ch->has_parked, 1);
}
/* A pooled header handed out again: into the current epoch, and unpinned
   -- in that order, since the owner's search reads pin before young
   (sp_slab_take) and must never find the slot in neither. */
void sp_slab_relive(void *h) {
  if (sp_slab_on <= 0 || !sp_slab_owns(h)) return;
  sp_slab_loc l; sp_slab_locate(h, &l);
  unsigned e = sp_slab_epoch & 1;
  bm_or(&l.bm->young[e][l.w], l.bit);
  if (!sf_load_rlx(&l.ch->has_young[e])) sf_store(&l.ch->has_young[e], 1);
  bm_and(&l.bm->pin[l.w], ~l.bit);
  if (sp_slab_verify_on) sp_slab_note(h, 5 + 10 * (int)e);
}
/* ---- SPINEL_GC_STRESS=2: the quarantine ----
   A slot a sweep frees is the next slot its class hands out, and until then
   it keeps the dead object's bytes: the sweep reads the bitmaps and never
   the slot. So a reference the collector was never told about reads the
   object it lost, intact, or a live object of the same size in its place,
   and the program answers right by luck. Here a freed slot is filled with
   0xdb and kept out of reuse: pinned, so no sweep and no allocation touches
   it, and named in a bitmap of its own, which is what tells it from a
   payload. An object keeps its header, so a report can say what the slot
   was; the bytes after are poison. sp_slab_is_live answers no for such a slot, so the verifier's
   membership test (sp_gc_mark) stops a mark that reaches one and names the
   root or the holder, and a read by the program gets 0xdb: an Integer field
   is -2604246222170760229, a pointer field faults, a String (an object slot
   whole: its length and terminator are poison too) reads as \xDB up to the
   slot's end.
   The quarantine holds SP_SLAB_QUAR_MAX bytes and is then let go whole, at
   the next barrier: every chunk with a slot in it is one more for each
   sweep to walk, and with a collection at every allocation that walk is the
   run's cost. A slot let go keeps its poison until a claim zeroes it.
   Blocks past the largest class are malloc's, as before. */
int sp_slab_quar_on = 0;                 /* asked for, before main (lib/sp_gc.c) */
static uint64_t *sp_slab_quar = NULL;    /* SP_SLAB_NW words a chunk, over the reservation; mapped at the first barrier */
static size_t sp_slab_quar_bytes = 0;
#ifndef SP_SLAB_QUAR_MAX
#define SP_SLAB_QUAR_MAX ((size_t)1 << 20)
#endif
#define SP_SLAB_POISON 0xdb
static inline uint64_t *sp_slab_quar_of(sp_slab_chunk *ch) {
  return sp_slab_quar + ((uintptr_t)sp_slab_chunk_base(ch) - sp_slab_base) / SP_SLAB_CHUNK * SP_SLAB_NW;
}
/* Poison a swept object's body, or all of an explicitly freed slot. */
static SP_NOINLINE void sp_slab_quarantine(sp_slab_chunk *ch, sp_slab_bm *bm, unsigned w, uint64_t dead, int whole) {
  unsigned csize = sp_slab_csize[ch->cls];
  bm_or(&bm->pin[w], dead);
  bm_or(&sp_slab_quar_of(ch)[w], dead);
  for (uint64_t v = dead; v; v &= v - 1) {
    unsigned b = (unsigned)SP_CTZ64(v);
    char *slot = sp_slab_chunk_base(ch) + (size_t)((w << 6) + b) * csize;
    if (whole) memset(slot, SP_SLAB_POISON, csize);
    else memset(slot + sizeof(sp_gc_hdr), SP_SLAB_POISON, csize - sizeof(sp_gc_hdr));
  }
#ifdef SP_THREADS
  SP_ATOMIC_FETCH_ADD(&sp_slab_quar_bytes, (size_t)SP_POPCOUNT64(dead) * csize, __ATOMIC_RELAXED);
#else
  sp_slab_quar_bytes += (size_t)SP_POPCOUNT64(dead) * csize;
#endif
}
int sp_slab_is_quarantined(const void *p) {
  if (!sp_slab_quar || !sp_slab_owns(p)) return 0;
  sp_slab_loc l; sp_slab_locate(p, &l);
  return (bm_load(&sp_slab_quar_of(l.ch)[l.w]) & l.bit) != 0;
}

/* the verifiers' report: what the bitmaps say about a slot */
void sp_slab_describe(const void *p) {
  if (sp_slab_on <= 0 || !sp_slab_owns(p)) { fprintf(stderr, "  slab: not a slab block\n"); return; }
  sp_slab_loc l; sp_slab_locate(p, &l);
  fprintf(stderr, "  slab: chunk wid=%u cls=%u (%u B) in_use=%d slot=%u epoch=%u young0=%d young1=%d old=%d mark=%d fin=%d pin=%d\n",
          l.ch->wid, l.ch->cls, sp_slab_csize[l.ch->cls], l.ch->in_use, l.idx, sp_slab_epoch,
          !!(l.bm->young[0][l.w] & l.bit), !!(l.bm->young[1][l.w] & l.bit), !!(l.bm->old[l.w] & l.bit),
          !!(l.bm->mark[l.w] & l.bit), !!(l.bm->fin[l.w] & l.bit), !!(l.bm->pin[l.w] & l.bit));
}
/* SPINEL_GC_VERIFY: every chunk's bitmaps against their invariants -- a
   mark or finalizer bit on an unallocated slot is a stale bit. */
int sp_slab_verify_on = 0;   /* declared above */
/* under the verifier: who last set a slot's bits (a byte per 32-byte slot
   over the whole reservation, touched only where slots are) */
typedef struct { unsigned char what, wid; unsigned short cycle; } sp_slab_shadow_ev;
typedef struct { unsigned char n; sp_slab_shadow_ev ev[8]; } sp_slab_shadow_rec;
static sp_slab_shadow_rec *sp_slab_shadow = NULL;
extern int sp_gc_cycle;
#define SP_SHADOW(p) (sp_slab_shadow ? &sp_slab_shadow[((uintptr_t)(p) - sp_slab_base) >> 5] : NULL)
void sp_slab_note(const void *p, int what) {
  if (!sp_slab_verify_on || !sp_slab_owns(p)) return;
  if (!sp_slab_shadow) {
    void *m = mmap(NULL, (sp_slab_cap >> 5) * sizeof(sp_slab_shadow_rec), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (m == MAP_FAILED) return;
    sp_slab_shadow = (sp_slab_shadow_rec *)m;
  }
  sp_slab_shadow_rec *sh = SP_SHADOW(p);
  if (!sh) return;
  sp_slab_shadow_ev *e = &sh->ev[sh->n++ & 7];
  e->what = (unsigned char)what; e->wid = (unsigned char)sp_worker_id_shadow(); e->cycle = (unsigned short)sp_gc_cycle;
}
static void sp_slab_verify_chunk(sp_slab_chunk *ch, const char *when) {
  sp_slab_bm *bm = sp_slab_bm_of(ch);
  unsigned nw = (ch->nslots + 63) >> 6, csize = sp_slab_csize[ch->cls];
  for (unsigned w = 0; w < nw; w++) {
    uint64_t gen = bm->young[0][w] | bm->young[1][w] | bm->old[w] | bm->pin[w];
    uint64_t stray = (bm->fin[w] | bm->mark[w]) & ~gen;
    uint64_t both = bm->young[0][w] & bm->young[1][w];
    uint64_t ymark = (bm->young[0][w] | bm->young[1][w]) & bm->mark[w] & (when[0] == 'a' && when[1] == 't' ? ~(uint64_t)0 : 0);   /* at the barrier: no young slot carries a mark */
    uint64_t bad = stray | both | ymark;
    while (bad) {
      unsigned b = (unsigned)SP_CTZ64(bad); bad &= bad - 1;
      void *slot = sp_slab_chunk_base(ch) + (size_t)((w << 6) + b) * csize;
      fprintf(stderr, "*** SPINEL_GC_VERIFY: slab invariant broken at %p (%s), %s:\n", slot,
              (stray >> b) & 1 ? "bits on a free slot" : (both >> b) & 1 ? "in both epochs" : "a mark on a young slot", when);
      sp_slab_describe(slot);
      { const uint64_t *q = (const uint64_t *)slot;
        fprintf(stderr, "  slot words: %016llx %016llx %016llx %016llx %016llx %016llx\n",
                (unsigned long long)q[0], (unsigned long long)q[1], (unsigned long long)q[2],
                (unsigned long long)q[3], (unsigned long long)q[4], (unsigned long long)q[5]);
        sp_slab_shadow_rec *sh = SP_SHADOW(slot);
        fprintf(stderr, "  history (1 obj alloc, 3 raw alloc, 4 set_fin, 5/15 relive into y0/y1, 6 free, 7 swept dead, 8/18 parked sweeping y0/y1, 9 pin, 30/31 survived sweep of y0/y1, 40-43 take into y0/y1/(+2 payload)), oldest first; now cycle %d:\n", sp_gc_cycle);
        if (sh) for (unsigned k = 0; k < 8; k++) { sp_slab_shadow_ev *e = &sh->ev[(sh->n + k) & 7]; if (e->what) fprintf(stderr, "    what=%d worker=%d cycle=%d\n", e->what, e->wid, e->cycle); } }
      abort();
    }
  }
}
/* the verifiers' report of a slot's recorded history (SPINEL_GC_VERIFY) */
void sp_slab_history(const void *p) {
  if (sp_slab_on <= 0 || !sp_slab_owns(p)) return;
  sp_slab_shadow_rec *sh = SP_SHADOW(p);
  fprintf(stderr, "  history (1 obj alloc, 3 raw alloc, 4 set_fin, 5/15 relive, 6 free, 7 swept dead, 8/18 parked, 9 pin, 30/31 survived sweep, 40-43 take), oldest first; now cycle %d:\n", sp_gc_cycle);
  if (sh) for (unsigned k = 0; k < 8; k++) { sp_slab_shadow_ev *e = &sh->ev[(sh->n + k) & 7]; if (e->what) fprintf(stderr, "    what=%d worker=%d cycle=%d\n", e->what, e->wid, e->cycle); }
}
void sp_slab_verify_all(void) {
  if (sp_slab_on <= 0) return;
  sp_slab_verify_on = 1; SP_GC_CTR_SET(sp_gc_alloc_fast_ok, 0);
  for (uintptr_t a = sp_slab_base; a < sp_slab_brk; a += SP_SLAB_ARENA) {
    sp_slab_arena *ar = (sp_slab_arena *)a;
    for (int i = SP_SLAB_FIRST; i < (int)SP_SLAB_NCHUNK; i++) {
      sp_slab_chunk *ch = &ar->ch[i];
      if (!ch->in_use) continue;
      sp_slab_verify_chunk(ch, "at the barrier");
    }
  }
}
/* allocated at all: in some generation (a verifier's membership test) */
int sp_slab_is_live(const void *p) {
  if (sp_slab_on <= 0 || !sp_slab_owns(p)) return 0;
  sp_slab_loc l; sp_slab_locate(p, &l);
  if (SP_EXPECT(sp_slab_quar != NULL, 0) && (sp_slab_quar_of(l.ch)[l.w] & l.bit)) return 0;   /* pinned, and freed */
  return ((l.bm->young[0][l.w] | l.bm->young[1][l.w] | l.bm->old[l.w] | l.bm->pin[l.w]) & l.bit) != 0;
}
/* A chunk a free put a slot back into rejoins its owner's available list,
   unless it is there already or is the chunk the owner allocates from. The
   owner's current chunk is read racily: when it is mid-refill the chunk it
   is installing can be pushed here too, and refill drops it again when it
   finds it empty. */
static void sp_slab_avail_push(sp_slab_chunk *ch) {
#ifdef SP_THREADS
  if (!SP_ATOMIC_LOAD(&ch->on_avail, __ATOMIC_RELAXED) &&
      SP_ATOMIC_LOAD(&sp_slab_wk[ch->wid].cur[ch->cls], __ATOMIC_RELAXED) != ch) {
    unsigned char was = SP_ATOMIC_EXCHANGE(&ch->on_avail, 1, __ATOMIC_ACQ_REL);
    if (!was) {
      sp_slab_chunk **head = &sp_slab_wk[ch->wid].avail[ch->cls];
      sp_slab_chunk *oh;
      do { oh = SP_ATOMIC_LOAD(head, __ATOMIC_ACQUIRE); ch->next_avail = oh;
      } while (!SP_ATOMIC_CAS(head, &oh, ch, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    }
  }
#else
  if (!ch->on_avail && sp_slab_wk[0].cur[ch->cls] != ch) {
    ch->on_avail = 1;
    ch->next_avail = sp_slab_wk[0].avail[ch->cls];
    sp_slab_wk[0].avail[ch->cls] = ch;
  }
#endif
}

/* An explicit free, from anywhere: a payload its container dropped, a pooled
   header over the pool's cap, a malloc'd block. The slot leaves every
   generation and loses its marks; the chunk goes back on the owner's list. */
#ifndef SP_TLS_GROUP
SP_TLS unsigned long sp_slab_frees = 0;   /* this thread's explicit frees, counted (sp_gc_die_cb reads it around a recycler) */
#endif
#ifdef SP_BIG_MAP_MIN
#define SP_SLAB_FREE_OUTSIDE(p) do { if (!sp_big_unmap(p)) free(p); } while (0)
#else
#define SP_SLAB_FREE_OUTSIDE(p) free(p)
#endif
void sp_slab_free(void *p) {
  if (!sp_slab_owns(p)) { SP_SLAB_FREE_OUTSIDE(p); return; }
  sp_slab_loc l; sp_slab_locate(p, &l);
  uint64_t nb = ~l.bit;
  /* only the words that hold the bit: a payload is pinned and nothing else,
     and (threaded) each clear is a locked instruction */
#define SP_SLAB_CLEAR(word) do { if (bm_load(&(word)) & l.bit) bm_and(&(word), nb); } while (0)
  SP_SLAB_CLEAR(l.bm->young[0][l.w]);
  SP_SLAB_CLEAR(l.bm->young[1][l.w]);
  SP_SLAB_CLEAR(l.bm->fin[l.w]);
  SP_SLAB_CLEAR(l.bm->mark[l.w]);
  SP_SLAB_CLEAR(l.bm->old[l.w]);
  if (SP_EXPECT(sp_slab_quar != NULL, 0)) { sp_slab_frees++; if (sp_slab_verify_on) sp_slab_note(p, 6); sp_slab_quarantine(l.ch, l.bm, l.w, l.bit, 1); return; }
  SP_SLAB_CLEAR(l.bm->pin[l.w]);
#undef SP_SLAB_CLEAR
  sp_slab_frees++;
  if (sp_slab_verify_on) sp_slab_note(p, 6);
  sp_slab_avail_push(l.ch);
}

/* Dedicated free for raw payloads (kind 1): only the pin bitmap is ever set,
   so clearing it touches one bitmap cache line instead of all six. */
void sp_slab_free_raw(void *p) {
  if (!sp_slab_owns(p)) { SP_SLAB_FREE_OUTSIDE(p); return; }
  sp_slab_loc l; sp_slab_locate(p, &l);
  if (SP_EXPECT(sp_slab_verify_on, 0)) {
    uint64_t other = (bm_load(&l.bm->young[0][l.w]) | bm_load(&l.bm->young[1][l.w]) |
                      bm_load(&l.bm->old[l.w]) | bm_load(&l.bm->mark[l.w]) |
                      bm_load(&l.bm->fin[l.w])) & l.bit;
    if (other) {
      fprintf(stderr, "*** SPINEL_GC_VERIFY: sp_slab_free_raw on non-raw slot %p:\n", p);
      sp_slab_describe(p);
      sp_slab_history(p);
      abort();
    }
  }
  if (SP_EXPECT(sp_slab_quar != NULL, 0)) { sp_slab_frees++; if (sp_slab_verify_on) sp_slab_note(p, 6); sp_slab_quarantine(l.ch, l.bm, l.w, l.bit, 1); return; }
  bm_and(&l.bm->pin[l.w], ~l.bit);
  sp_slab_frees++;
  if (SP_EXPECT(sp_slab_verify_on, 0)) sp_slab_note(p, 6);
  sp_slab_avail_push(l.ch);
}

/* A container payload resized: a slab block's capacity is its size class,
   so a smaller or equal request keeps the block, a larger one moves to a
   fresh block (slab or malloc, by size) and frees the old; a malloc block
   is realloc'd, which for the largest is an mremap with no copy. */
void *sp_pl_realloc(void *p, size_t newn) {
  if (!p) return sp_slab_alloc_raw(newn);
  if (!SP_SLAB_LIVE || !sp_slab_owns(p)) {   /* SP_NO_SLAB: every block is a malloc */
#ifdef SP_BIG_MAP_MIN
    /* a mapping moves to a larger one; a malloc block that grows past the
       bound moves to a mapping, so a growing buffer ends up in one */
    size_t mlen = sp_big_len(p);
    if (mlen || (SP_SLAB_LIVE && newn >= SP_BIG_MAP_MIN)) {
      if (mlen && newn <= mlen) return p;
      void *m = newn >= SP_BIG_MAP_MIN ? sp_big_map(newn, 0) : NULL;
      if (!m) m = malloc(newn);
      if (!m) sp_oom_die();
      size_t have = mlen ? mlen : malloc_size(p);
      memcpy(m, p, have < newn ? have : newn);
      if (mlen) sp_big_unmap(p); else free(p);
      return m;
    }
#endif
    void *q = realloc(p, newn);
    if (!q) sp_oom_die();
    return q;
  }
  sp_slab_chunk *ch = sp_slab_chunk_of(p);
  size_t have = sp_slab_csize[ch->cls];
  if (newn <= have) return p;
  void *q = sp_slab_alloc_raw(newn);
  memcpy(q, p, have);
  sp_slab_free_raw(p);
  return q;
}

/* ---- the mark ----
   The caller (sp_gc_mark) has already claimed the object's header mark stamp
   and determined whether it was young (`promote`). Because only the winning
   marker reaches here for a given slot, neither `mark[w]` nor `old[w]` needs
   to be pre-loaded; under serial STW mark (`par == 0`) plain writes suffice
   with zero locked instructions, while parallel mark (`par != 0`) uses
   relaxed atomic fetch-or so markers hitting distinct bits in the same word
   stay race-free. */
void sp_slab_mark_claimed(const void *p, int promote, int par) {
  sp_slab_loc l; sp_slab_locate(p, &l);
#ifdef SP_THREADS
  if (par) {
    bm_or_rlx(&l.bm->mark[l.w], l.bit);
    if (!sf_load_rlx(&l.ch->has_mark)) sf_store_rlx(&l.ch->has_mark, 1);
    if (promote) {
      bm_or_rlx(&l.bm->old[l.w], l.bit);
      if (!sf_load_rlx(&l.ch->has_old)) sf_store_rlx(&l.ch->has_old, 1);
    }
    return;
  }
#else
  (void)par;
#endif
  l.bm->mark[l.w] |= l.bit;
  if (!l.ch->has_mark) l.ch->has_mark = 1;
  if (promote) {
    l.bm->old[l.w] |= l.bit;
    if (!l.ch->has_old) l.ch->has_old = 1;
  }
}
/* ---- the sweep ----
   Under the barrier, before the sweep of the epoch that just closed starts:
   new allocations go to the other parity from here. */
/* Under the barrier: every worker's claimed-and-not-handed-out run is
   unclaimed, and its cache dropped. Before the collector walks the young
   bits (they would name slots holding garbage) and before the epoch flips
   (the claim words name the parity that is about to close). A worker that
   cut no run since the last release has none, and no cached word: only a
   cut (sp_slab_take) gives it either. */
static void sp_slab_runs_release_worker(sp_slab_worker *wk) {
  for (int c = 0; c < SP_SLAB_NCLS; c++) {
    for (int k = 0; k < 2; k++) {
      char *p = wk->rnext[k][c], *end = wk->rend[k][c];
      if (p && p < end) {
        unsigned i = (unsigned)(((uint64_t)(size_t)(p - wk->rbase[k][c]) * sp_slab_recip[c]) >> 32);
        unsigned n = (unsigned)(((uint64_t)(size_t)(end - p) * sp_slab_recip[c]) >> 32);
        uint64_t mask = (n >= 64 ? ~(uint64_t)0 : (((uint64_t)1 << n) - 1)) << i;
        bm_and(wk->rclaim[k][c], ~mask);
      }
      wk->rnext[k][c] = wk->rend[k][c] = NULL;
    }
    wk->wmask[c] = 0;
  }
}
void sp_slab_runs_release(void) {
#ifdef SP_NO_SLAB
  return;
#endif
  if (sp_slab_on <= 0) return;
  for (int g = 0; g < (SP_SLAB_NWK + 63) / 64; g++) {
    if (!bm_load(&sp_slab_cut[g])) continue;
    for (uint64_t cut = bm_and(&sp_slab_cut[g], 0); cut; cut &= cut - 1)
      sp_slab_runs_release_worker(&sp_slab_wk[g * 64 + (int)SP_CTZ64(cut)]);
  }
}
/* Under the barrier, at the start of a collection, before any sweep or free
   can race it: the map is made at the first one, and a quarantine past its
   size is let go whole. */
void sp_slab_quarantine_trim(void) {
  if (!sp_slab_quar) {
    if (!sp_slab_quar_on || sp_slab_on <= 0) return;
    void *m = mmap(NULL, sp_slab_cap / SP_SLAB_CHUNK * SP_SLAB_NW * sizeof(uint64_t), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (m == MAP_FAILED) { sp_slab_quar_on = 0; return; }
    sp_slab_quar = (uint64_t *)m;
  }
  if (sp_slab_quar_bytes <= SP_SLAB_QUAR_MAX) return;
  for (uintptr_t a = sp_slab_base; a < sp_slab_brk; a += SP_SLAB_ARENA) {
    sp_slab_arena *ar = (sp_slab_arena *)a;
    for (int i = SP_SLAB_FIRST; i < (int)SP_SLAB_NCHUNK; i++) {
      sp_slab_chunk *ch = &ar->ch[i];
      if (!ch->in_use) continue;
      sp_slab_bm *bm = sp_slab_bm_of(ch);
      uint64_t *q = sp_slab_quar_of(ch), any = 0;
      for (unsigned w = 0; w < (ch->nslots + 63u) >> 6; w++) {
        if (!q[w]) continue;
        bm_and(&bm->pin[w], ~q[w]); any |= q[w]; q[w] = 0;
      }
      if (any) sp_slab_avail_push(ch);
    }
  }
  sp_slab_quar_bytes = 0;
}
#define SP_SLAB_IDLE_LOOK 64   /* chunks sp_slab_sweep_idle reads before it says "sweep" */
void sp_slab_epoch_flip(void) {
  sp_slab_runs_release();
  sp_slab_epoch = sp_slab_epoch + 1;   /* under the barrier: nobody allocates or sweeps meanwhile */
}
/* Would sp_slab_sweep_worker find nothing in this worker's chunks? Read under
   the barrier after the epoch flip, when no one else writes the flags. A full
   cycle looks at every chunk with an old object, and its owner hands the empty
   ones back afterwards, so there only a worker with no chunk is idle. A worker
   with many chunks is left to the sweep: this walk is the collector's time. */
int sp_slab_sweep_idle(int wid, int full) {
  if (sp_slab_on <= 0 || wid < 0 || wid >= SP_SLAB_NWK) return 1;
  if (sp_slab_verify_on) return 0;
  unsigned pe = (sp_slab_epoch & 1) ^ 1;
  int look = SP_SLAB_IDLE_LOOK;
  for (sp_slab_chunk *ch = SP_ATOMIC_LOAD(&sp_slab_wk[wid].owned, __ATOMIC_ACQUIRE); ch; ch = ch->own_next) {
    if (full || look-- == 0) return 0;
    if (!ch->in_use) continue;
    if (sf_load(&ch->has_young[pe]) || sf_load(&ch->has_mark) || sf_load(&ch->has_parked)) return 0;
  }
  return 1;
}
/* Every chunk one worker owns, in one pass over the bitmaps. The epoch to
   reclaim from is the one before the current; `full` frees the old
   generation too; `aging` carries young survivors the mark did not promote
   into the current epoch. What dies with a finalizer bit set has its
   finalizer (or recycler) run, from this thread. The caller says which
   thread is sweeping: an owner beside the program, a sweeper thread, or the
   collector under the barrier -- the bit operations are the same. */
void sp_slab_sweep_worker(int wid, int full, int aging, int (*die)(void *hdr), sp_slab_sweep_stats *st) {
  sp_slab_sweep_stats acc; memset(&acc, 0, sizeof acc);
  if (sp_slab_on <= 0 || wid < 0 || wid >= SP_SLAB_NWK) { if (st) *st = acc; return; }
  sp_slab_worker *wk = &sp_slab_wk[wid];
  unsigned e = sp_slab_epoch & 1, pe = e ^ 1;
  SP_ATOMIC_STORE(&wk->sweeping, 1, __ATOMIC_RELEASE);
  for (sp_slab_chunk *ch = SP_ATOMIC_LOAD(&wk->owned, __ATOMIC_ACQUIRE); ch; ch = ch->own_next) {
    if (!ch->in_use) continue;
    int hy = sf_load(&ch->has_young[pe]);
    int hm = sf_load(&ch->has_mark);
    int ho = sf_load(&ch->has_old);
    int hp = sf_load(&ch->has_parked);
    if (!sp_slab_verify_on && !hy && !hm && !hp && !(full && ho)) {
      acc.slots += ch->nslots;
      continue;
    }
    sp_slab_bm *bm = sp_slab_bm_of(ch);
    unsigned nw = (ch->nslots + 63) >> 6;
    unsigned csize = sp_slab_csize[ch->cls];
    size_t freed = 0;
    uint64_t any_old = 0;
    int still_parked = 0;
    for (unsigned w = 0; w < nw; w++) {
      uint64_t yv = (hy || sp_slab_verify_on) ? bm_load(&bm->young[pe][w]) : 0;
      uint64_t ov = (ho || sp_slab_verify_on) ? bm_load(&bm->old[w]) : 0;
      uint64_t mv = (hm || sp_slab_verify_on) ? bm_load(&bm->mark[w]) : 0;
      uint64_t pv = 0;
      if (SP_EXPECT(sp_slab_verify_on, 0)) {
        if ((!hy && yv) || (!hm && mv) || (!ho && ov)) {
          fprintf(stderr, "*** SPINEL_GC_VERIFY: slab summary flag clear with live bits: wid=%u cls=%u w=%u hy=%d yv=%016llx hm=%d mv=%016llx ho=%d ov=%016llx\n",
                  ch->wid, ch->cls, w, hy, (unsigned long long)yv, hm, (unsigned long long)mv, ho, (unsigned long long)ov);
          abort();
        }
      }
      /* the headers a pool holds (pinned, in no generation, with their
         finalizer bit) are resident like any live object: the object budget
         is sized from them too, as it was when the lists counted them */
      if (hp || sp_slab_verify_on) {
        pv = bm_load(&bm->pin[w]);
        if (pv) {
          uint64_t parked_now = pv & bm_load(&bm->fin[w]) & ~(yv | ov | bm_load(&bm->young[e][w]));
          if (parked_now) {
            if (SP_EXPECT(sp_slab_verify_on && !hp, 0)) {
              fprintf(stderr, "*** SPINEL_GC_VERIFY: slab has_parked clear with parked bits: wid=%u cls=%u w=%u parked=%016llx\n",
                      ch->wid, ch->cls, w, (unsigned long long)parked_now);
              abort();
            }
            acc.parked += (size_t)SP_POPCOUNT64(parked_now) * csize;
            still_parked = 1;
          }
        }
      }
      /* A word with nothing to reclaim can still have marks to clear. */
      if (!yv && !mv && !(full && ov)) continue;
      if (!hp && !sp_slab_verify_on) pv = bm_load(&bm->pin[w]);
      uint64_t dead = yv & ~mv & ~ov & ~pv;
      if (full) dead |= ov & ~mv & ~pv;
      if (aging) {
        uint64_t carry = yv & mv & ~ov;
        if (carry) {
          bm_or(&bm->young[e][w], carry);
          if (!sf_load_rlx(&ch->has_young[e])) sf_store(&ch->has_young[e], 1);
          acc.kept_young += (size_t)SP_POPCOUNT64(carry) * csize;
        }
      }
      /* a dead object with a finalizer or a recycler: the callback runs it
         and says whether the slot is freed or kept. A pooled header stays
         allocated: the callback pins it (sp_slab_park) BEFORE handing it to
         its pool, since the pool may hand it out again on another thread at
         once, and that thread's relive undoes the pin. So nothing here
         writes a kept slot's bits after the callback: it is either still
         pinned or already alive again, and either way it is not dead. */
      uint64_t fdead = 0, freed_now = 0, parked = 0;
      if (dead) {
        fdead = dead & bm_load(&bm->fin[w]);
        if (fdead) {
          /* what the pass costs per slot is the finalizers it runs: the rest is
             a few words per chunk (the object budget's mark-share gate reads
             `swept` as the sweep's per-slot work, sp_gc_retune_object) */
          acc.swept += (size_t)SP_POPCOUNT64(fdead);
          /* pinned as a word before any callback runs, unpinned as a word for
             those the callbacks freed: a slot the recycler kept is pinned by
             then, whatever its pool did with the header meanwhile */
          bm_or(&bm->pin[w], fdead);
          uint64_t left = fdead;
          while (left) {
            unsigned i = (unsigned)SP_CTZ64(left);
            left &= left - 1;
            if (die(sp_slab_chunk_base(ch) + (size_t)((w << 6) + i) * csize)) freed_now |= (uint64_t)1 << i;
          }
          if (freed_now) bm_and(&bm->pin[w], ~freed_now);
          parked = fdead & ~freed_now;
        }
        if (parked) {
          dead &= ~parked;
          still_parked = 1;
          acc.parked += (size_t)SP_POPCOUNT64(parked) * csize;   /* this cycle's, beside the ones counted above */
          if (sp_slab_verify_on) { uint64_t v = parked; while (v) { unsigned b = (unsigned)SP_CTZ64(v); v &= v - 1; sp_slab_note(sp_slab_chunk_base(ch) + (size_t)((w << 6) + b) * csize, 8 + 10 * (int)pe); } }
        }
      }
      if (sp_slab_verify_on) { uint64_t v = yv & ~dead; while (v) { unsigned b = (unsigned)SP_CTZ64(v); v &= v - 1; sp_slab_note(sp_slab_chunk_base(ch) + (size_t)((w << 6) + b) * csize, 30 + (int)pe); } }
      if (dead) {
        if (freed_now) bm_and(&bm->fin[w], ~freed_now);
        if (full && (ov & dead)) bm_and(&bm->old[w], ~dead);
        freed += (size_t)SP_POPCOUNT64(dead);
        if (sp_slab_verify_on) { uint64_t v = dead; while (v) { unsigned b = (unsigned)SP_CTZ64(v); v &= v - 1; sp_slab_note(sp_slab_chunk_base(ch) + (size_t)((w << 6) + b) * csize, 7); } }
        if (SP_EXPECT(sp_slab_quar != NULL, 0)) sp_slab_quarantine(ch, bm, w, dead, 0);
      }
      if (full) any_old |= ov & ~dead;
      /* the epoch's word is spent: dead, promoted or carried, every bit is
         accounted for. So are the marks: the next cycle starts clean. */
      if (yv) bm_store(&bm->young[pe][w], 0);
      if (mv) bm_store(&bm->mark[w], 0);
    }
    if (hy) sf_store(&ch->has_young[pe], 0);
    if (hm) sf_store(&ch->has_mark, 0);
    if (full && ho && !any_old) sf_store(&ch->has_old, 0);
    if (still_parked) { if (!hp) sf_store(&ch->has_parked, 1); }
    else if (hp) sf_store(&ch->has_parked, 0);
    acc.slots += ch->nslots;
    if (freed) { acc.freed_slots += freed; sp_slab_avail_push(ch); }
    if (sp_slab_verify_on) sp_slab_verify_chunk(ch, "after its sweep");
  }
  SP_ATOMIC_STORE(&wk->sweeping, 0, __ATOMIC_RELEASE);
  if (st) *st = acc;
}
/* Walk the allocated object slots in the selected generations. */
void sp_slab_each_object(int young, int old, void (*fn)(void *hdr, void *arg), void *arg) {
  if (sp_slab_on <= 0) return;
  for (uintptr_t a = sp_slab_base; a < sp_slab_brk; a += SP_SLAB_ARENA) {
    sp_slab_arena *ar = (sp_slab_arena *)a;
    for (int i = SP_SLAB_FIRST; i < (int)SP_SLAB_NCHUNK; i++) {
      sp_slab_chunk *ch = &ar->ch[i];
      if (!ch->in_use) continue;
      sp_slab_bm *bm = sp_slab_bm_of(ch);
      unsigned nw = (ch->nslots + 63) >> 6, csize = sp_slab_csize[ch->cls];
      for (unsigned w = 0; w < nw; w++) {
        uint64_t v = 0;
        if (young) v |= bm->young[0][w] | bm->young[1][w];
        if (old) v |= bm->old[w];
        while (v) {
          unsigned b = (unsigned)SP_CTZ64(v); v &= v - 1;
          fn(sp_slab_chunk_base(ch) + (size_t)((w << 6) + b) * csize, arg);
        }
      }
    }
  }
}
/* ---- release: fully free chunks back to the OS ---- */
/* The available lists are rebuilt in ADDRESS order. A chunk joins the list
   whenever a sweep frees its first slot, in whatever order the sweep meets
   them, and after a few cycles consecutive refills of one class hopped
   across the heap: a 72 MB tree benchmark (gcbench) ran 30% slower on
   16 KB chunks than on glibc, whose coalescing hands back one run of
   addresses, and 15% faster once the refills walked the chunks in order. */
static int sp_slab_chunk_cmp(const void *a, const void *b) {
  uintptr_t x = (uintptr_t)*(sp_slab_chunk *const *)a, y = (uintptr_t)*(sp_slab_chunk *const *)b;
  return x < y ? -1 : x > y;
}
/* The sort buffer is per thread: the owners release their own lists beside
   the program, at the same time, and a shared buffer would need a lock every
   one of them queued on. */
static SP_TLS sp_slab_chunk **sp_slab_sortbuf = NULL;
static SP_TLS size_t sp_slab_sortcap = 0;
static sp_slab_chunk *sp_slab_sort_avail(sp_slab_chunk *head) {
  size_t n = 0;
  for (sp_slab_chunk *ch = head; ch; ch = ch->next_avail) {
    if (n == sp_slab_sortcap) {
      size_t c = sp_slab_sortcap ? sp_slab_sortcap * 2 : 256;
      sp_slab_chunk **nb = (sp_slab_chunk **)realloc(sp_slab_sortbuf, c * sizeof *nb);
      if (!nb) return head;   /* unsorted is still correct */
      sp_slab_sortbuf = nb; sp_slab_sortcap = c;
    }
    sp_slab_sortbuf[n++] = ch;
  }
  if (n < 2) return head;
  qsort(sp_slab_sortbuf, n, sizeof *sp_slab_sortbuf, sp_slab_chunk_cmp);
  for (size_t i = 0; i + 1 < n; i++) sp_slab_sortbuf[i]->next_avail = sp_slab_sortbuf[i + 1];
  sp_slab_sortbuf[n - 1]->next_avail = NULL;
  return sp_slab_sortbuf[0];
}
static inline int sp_slab_chunk_empty(sp_slab_chunk *ch) {
  sp_slab_bm *bm = sp_slab_bm_of(ch);
  unsigned nw = (ch->nslots + 63) >> 6;
  for (unsigned w = 0; w < nw; w++)
    if (bm_load(&bm->young[0][w]) | bm_load(&bm->young[1][w]) | bm_load(&bm->old[w]) | bm_load(&bm->pin[w])) return 0;
  return 1;
}

/* SPINEL_GC_PHASES: what a release spends its time on -- chunks walked,
   chunks handed back (each one an madvise), and the madvise time itself. */
unsigned long long sp_slab_rel_calls = 0, sp_slab_rel_walked = 0, sp_slab_rel_madv = 0;
double sp_slab_rel_madv_t = 0, sp_slab_rel_sort_t = 0;
static double sp_slab_now(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9; }
/* A worker may return from a native call many times after one full sweep. */
int sp_slab_release_due(int wid) {
  return sp_slab_on > 0 && wid >= 0 && wid < SP_SLAB_NWK && sp_slab_wk[wid].released != sp_gc_cycle;
}
/* One worker's lists, released by their OWNER (or, for a slot no worker
   runs, by the collector under the barrier), right after its own sweep: the
   walk, the sort and the madvise calls that the collector used to do for
   every worker in turn under the barrier are spread over the workers
   instead, each on its own lists, while the others run. Only the owner pops
   its available lists, so detaching a list whole (an exchange with NULL)
   makes it private for the walk; a sweeper thread pushing a chunk meanwhile
   lands it on the fresh head, and the kept chunks are merged back under it
   with the same compare-and-swap the sweepers push with. A fully free chunk
   is stable once seen: every slot is out of every generation, so nothing can
   free into it, and only its owner could allocate from it. Never the chunk
   the class allocates from, and never while a sweep of this worker's chunks
   is still running on another thread: that sweep clears bits of the very
   chunks the pool would carve for someone else. The empty pool is shared,
   so it takes the slab lock. */
void sp_slab_release_worker(int wid) {
  if (!sp_slab_release_due(wid)) return;
  sp_slab_worker *wk = &sp_slab_wk[wid];
  if (SP_ATOMIC_LOAD(&wk->sweeping, __ATOMIC_ACQUIRE)) return;
  wk->released = sp_gc_cycle;
  wk->taken = 0;
  if (sp_gc_ph_on) sp_slab_rel_calls++;
  sp_slab_chunk *give = NULL;
  for (int cls = 0; cls < SP_SLAB_NCLS; cls++) {
    /* The reserve is per class: what the class took this cycle it will
       take again next cycle, and a reserve shared across the classes was
       spent by the first few, so the rest handed their empties back and
       carved fresh ones every cycle -- 37,000 chunks a second on a server,
       each handed to the kernel and faulted in again. */
    long reserve = wk->taken_cls[cls];
    /* Let a short cycle give back a quarter of the previous reserve.
       A long cycle that follows can reuse the remaining chunks. */
    long carry = wk->kept_cls[cls] * 3L / 4;
    if (reserve < carry) reserve = carry;
    wk->kept_cls[cls] = (int)reserve;
    wk->taken_cls[cls] = 0;
    if (reserve < SP_SLAB_RESERVE) reserve = SP_SLAB_RESERVE;
    sp_slab_chunk *ch = (sp_slab_chunk *)(uintptr_t)SP_ATOMIC_EXCHANGE(&wk->avail[cls], NULL, __ATOMIC_ACQ_REL);
    if (!ch) continue;
    sp_slab_chunk *keep = NULL;
    while (ch) {
      sp_slab_chunk *nx = ch->next_avail;
      if (sp_gc_ph_on) sp_slab_rel_walked++;
      int empty = sp_slab_chunk_empty(ch);
      if (empty && reserve <= 0 && ch != SP_ATOMIC_LOAD(&wk->cur[cls], __ATOMIC_RELAXED)) {
        ch->next_avail = give; give = ch;   /* handed back below, in address order */
      }
      else {
        if (empty) reserve--;
        ch->next_avail = keep; keep = ch;
      }
      ch = nx;
    }
    if (keep) {
      double st0 = sp_gc_ph_on ? sp_slab_now() : 0;
      keep = sp_slab_sort_avail(keep);
      if (sp_gc_ph_on) sp_slab_rel_sort_t += sp_slab_now() - st0;
      sp_slab_chunk *kt = keep; while (kt->next_avail) kt = kt->next_avail;
#ifdef SP_THREADS
      sp_slab_chunk *oh;
      do { oh = SP_ATOMIC_LOAD(&wk->avail[cls], __ATOMIC_ACQUIRE); kt->next_avail = oh;
      } while (!SP_ATOMIC_CAS(&wk->avail[cls], &oh, keep, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
#else
      kt->next_avail = wk->avail[cls]; wk->avail[cls] = keep;
#endif
    }
  }
  if (give) {
    /* Coalesce adjacent chunks across size classes before madvise. */
    give = sp_slab_sort_avail(give);
    sp_slab_chunk *gt = give;
    while (gt) {
      char *lo = sp_slab_chunk_base(gt), *hi = lo + SP_SLAB_CHUNK;
      int touched = gt->touched;
      sp_slab_chunk *run_end = gt;
      while (run_end->next_avail && sp_slab_chunk_base(run_end->next_avail) == hi &&
             run_end->next_avail->touched == touched) {
        run_end = run_end->next_avail; hi += SP_SLAB_CHUNK;
      }
      int released = 0;
      if (touched) {
        double mt0 = sp_gc_ph_on ? sp_slab_now() : 0;
        released = sp_slab_give_back(lo, (size_t)(hi - lo));
        if (sp_gc_ph_on) { sp_slab_rel_madv++; sp_slab_rel_madv_t += sp_slab_now() - mt0; }
      }
      sp_slab_chunk *nx = run_end->next_avail;
      /* on_avail stays SET on a chunk handed back: a sweeper whose free
         landed before the walk read the chunk as empty can still be short
         of its own "put it on the list" step, and that step's exchange
         must find the chunk spoken for, or the owner would pop a chunk the
         pool has since carved for someone else. The carve (sp_slab_refill)
         is what clears it. Off the owned list here, before the pool can
         hand it to a worker that links it into its own. */
      for (sp_slab_chunk *c2 = gt;; c2 = c2->next_avail) {
        if (c2->own_prev) c2->own_prev->own_next = c2->own_next;
        else wk->owned = c2->own_next;
        if (c2->own_next) c2->own_next->own_prev = c2->own_prev;
        c2->own_next = c2->own_prev = NULL;
        memset(sp_slab_bm_of(c2), 0, sizeof(sp_slab_bm));
        c2->in_use = 0; c2->on_avail = 1; c2->reusable = (uint8_t)(released && SP_SLAB_REUSABLE);
        c2->touched = (uint8_t)(touched && !released);
        c2->has_young[0] = 0; c2->has_young[1] = 0;
        c2->has_mark = 0; c2->has_old = 0; c2->has_parked = 0;
        c2->nslots = 0; c2->hint = 0;
        if (c2 == run_end) break;
      }
      gt = nx;
    }
    gt = give; while (gt->next_avail) gt = gt->next_avail;
    SP_SLAB_LOCK();
    gt->next_avail = sp_slab_empty; sp_slab_empty = give;
    SP_SLAB_UNLOCK();
  }
}
/* The collector's part once the owners release their own: the slots no
   active worker owns (a worker that has exited, the sweeper slot), which
   nobody else will walk. Under the barrier. */
void sp_slab_release_from(int first) {
  if (sp_slab_on <= 0) return;
  int hi = SP_ATOMIC_LOAD(&sp_slab_wk_hi, __ATOMIC_ACQUIRE);
  if (hi >= SP_SLAB_NWK) hi = SP_SLAB_NWK - 1;
  for (int w = first; w <= hi; w++) {
    sp_slab_worker *wk = &sp_slab_wk[w];
    for (int cls = 0; cls < SP_SLAB_NCLS; cls++) {
      if (!wk->avail[cls]) continue;
      sp_slab_release_worker(w);
      break;
    }
  }
}
/* every worker's, from one thread with nothing else running (the
   single-threaded build, or a stop-the-world sweep) */
void sp_slab_release(void) {
  if (sp_slab_on <= 0) return;
  /* SPINEL_GC_PHASES: the slab's footprint every 64th release -- chunks in
     use, of which fully free (the reserve), and the bytes their live slots
     hold -- so the resident set can be read against what is live. */
  if (sp_gc_ph_on) {
    static int tick = 0;
    if ((++tick & 63) == 0) {
      size_t nuse = 0, nempty = 0, live = 0, untouched = 0;
      for (uintptr_t a = sp_slab_base; a < sp_slab_brk; a += SP_SLAB_ARENA) {
        sp_slab_arena *ar = (sp_slab_arena *)a;
        for (int i = SP_SLAB_FIRST; i < (int)SP_SLAB_NCHUNK; i++) {
          sp_slab_chunk *ch = &ar->ch[i];
          if (!ch->in_use) { if (!ch->touched) untouched++; continue; }
          nuse++;
          sp_slab_bm *bm = sp_slab_bm_of(ch);
          size_t used = 0;
          for (unsigned w = 0; w < (ch->nslots + 63u) / 64u; w++)
            used += (size_t)SP_POPCOUNT64(bm->young[0][w] | bm->young[1][w] | bm->old[w] | bm->pin[w]);
          if (!used) nempty++;
          live += used * sp_slab_csize[ch->cls];
        }
      }
      fprintf(stderr, "[slab] arenas %zu  chunks in use %zu (fully free %zu)  live in slots %.1f MB  resident chunks %.1f MB\n",
              (size_t)((sp_slab_brk - sp_slab_base) / SP_SLAB_ARENA), nuse, nempty,
              live / 1048576.0, nuse * (SP_SLAB_CHUNK / 1048576.0));
    }
  }
  int hi = SP_ATOMIC_LOAD(&sp_slab_wk_hi, __ATOMIC_ACQUIRE);
  for (int w = 0; w <= hi && w < SP_SLAB_NWK; w++) sp_slab_release_worker(w);
}
