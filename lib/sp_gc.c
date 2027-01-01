/* sp_gc.c -- the mark/sweep collector's non-inline machinery.
 * See sp_gc.h. The generated TU supplies sp_gc_mark_globals_hook. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
/* malloc_trim is glibc's (returns freed arena pages to the OS); no other libc
   has it, so elsewhere the trim below is a no-op and RSS is whatever the
   allocator keeps. An interposed allocator (jemalloc) makes it a no-op on
   glibc too: the symbol walks glibc's own, then empty, arena. */
#if defined(__GLIBC__)
#include <malloc.h>
#else
#define malloc_trim(x) ((void)0)
#endif
#include <unistd.h>
#include <time.h>
#include "sp_gc.h"
#include "sp_str.h"    /* sp_bytes_all_ascii */
#include "sp_alloc.h"  /* sp_str_hash_word_store (retirement publication) */
#include <signal.h>
#include <unistd.h>
#include "sp_marshal.h"   /* sp_marshal_vt -- the instance lives here (always linked) */
SP_TLS int sp_sig_fault_unsafe = 0;
void sp_str_lcache_clear(void);   /* lib/sp_alloc.c: this thread's string-length cache */
/* ---- Globals shared with the generated TU (declared extern in sp_gc.h) ---- */
#ifdef SP_TLS_GROUP
SP_TLS struct sp_tls_group sp_tls_group;   /* sp_types.h */
#else
SP_TLS_BIG void **sp_gc_roots[SP_GC_STACK_MAX];   /* per-worker (SP_TLS); see sp_gc.h */
#endif
/* The overflow segment: roots SP_GC_STACK_MAX and up, grown on demand and
   kept for the worker's life. A push the array cannot take used to be dropped
   on the floor, and a deep enough recursion then had the collector free
   strings its live frames still named. */
SP_TLS void ***sp_gc_roots_ext = NULL;
static SP_TLS int sp_gc_roots_ext_cap = 0;
int sp_gc_roots_ext_reserve(int n) {
  int need = n - SP_GC_STACK_MAX;
  if (need <= sp_gc_roots_ext_cap) return 1;
  int nc = sp_gc_roots_ext_cap ? sp_gc_roots_ext_cap : 4096;
  while (nc < need) nc *= 2;
  void ***nx = (void ***)realloc(sp_gc_roots_ext, sizeof(void **) * (size_t)nc);
  if (!nx) return 0;
  sp_gc_roots_ext = nx; sp_gc_roots_ext_cap = nc;
  return 1;
}
int sp_gc_root_push_slow(void **p) {
  if (!sp_gc_roots_ext_reserve(sp_gc_nroots + 1)) return 0;
  sp_gc_roots_ext[sp_gc_nroots - SP_GC_STACK_MAX] = p;
  sp_gc_nroots++;
  return 1;
}
#ifndef SP_TLS_GROUP
SP_TLS int sp_gc_nroots = 0;
#endif
#ifdef SP_THREADS
sp_gc_wslot_t sp_gc_wslot[SP_MAX_WORKERS];   /* per-worker young head + flush delta, cache-line padded */
#else
sp_gc_hdr *sp_gc_heap = NULL;
#endif
size_t sp_gc_bytes = 0;
size_t sp_gc_old_bytes = 0;
int sp_gc_cycle = 0;
void (*sp_gc_mark_suspended_fibers_hook)(void) = NULL;
void (*sp_gc_mark_globals_hook)(void) = NULL;
void (*sp_gc_mark_static_streams_hook)(void) = NULL;
#ifdef SP_CEXT
size_t sp_gc_cext_bytes = 0;
void (*sp_gc_mark_cext_hook)(void) = NULL;
void (*sp_gc_sweep_cext_hook)(int full) = NULL;
#endif

int sp_gc_root_phase = 0;   /* the mark is walking the C roots (see sp_gc_mark_all) */
const char *(*sp_sym_name_fn)(sp_sym) = NULL;
int (*sp_json_kind_fn)(sp_RbVal) = NULL;
sp_int (*sp_json_len_fn)(sp_RbVal) = NULL;
sp_RbVal (*sp_json_aref_fn)(sp_RbVal, sp_int) = NULL;
void (*sp_json_hpair_fn)(sp_RbVal, sp_int, sp_RbVal *, sp_RbVal *) = NULL;
sp_RbVal (*sp_json_mk_hash_fn)(void) = NULL;
sp_RbVal (*sp_json_symbolize_fn)(sp_RbVal) = NULL;
sp_sym (*sp_json_sym_intern_fn)(const char *) = NULL;
sp_sym (*sp_sym_intern_n_fn)(const char *, size_t) = NULL;
void (*sp_json_hash_set_fn)(sp_RbVal, const char *, sp_RbVal) = NULL;
const char *(*sp_poly_inspect_fn)(sp_RbVal) = NULL;
const char *(*sp_poly_to_s_fn)(sp_RbVal) = NULL;
sp_RbVal (*sp_obj_to_hash_fn)(sp_RbVal) = NULL;
/* A user class's own #to_json, keyed by cls_id: the json package asks for it
   before falling back to the generic field reflection. */
const char *(*sp_obj_to_json_fn)(sp_RbVal, void *) = NULL;
sp_RbVal (*sp_obj_to_h_fn)(sp_RbVal) = NULL;
sp_RbVal (*sp_obj_struct_values_fn)(sp_RbVal) = NULL;
const char *const *sp_poly_root_lacks_names = NULL;
const char *const *sp_poly_enum_lacks_names = NULL;
sp_RbVal (*sp_obj_to_a_fn)(sp_RbVal) = NULL;
sp_RbVal (*sp_obj_each_a_fn)(sp_RbVal) = NULL;
sp_RbVal (*sp_obj_elems_fn)(sp_RbVal) = NULL;
sp_RbVal (*sp_obj_each_gen_fn)(sp_RbVal) = NULL;
int (*sp_obj_yields_pair_fn)(sp_RbVal) = NULL;
sp_RbVal (*sp_obj_to_ary_fn)(sp_RbVal) = NULL;
int (*sp_obj_has_to_ary_fn)(sp_RbVal) = NULL;
sp_RbVal (*sp_ostruct_sub_fn)(int, void *) = NULL;
sp_RbVal (*sp_obj_missing_to_str_fn)(sp_RbVal) = NULL;
sp_RbVal (*sp_obj_dig_fn)(sp_RbVal, sp_int, const sp_RbVal *, int *) = NULL;
sp_RbVal (*sp_obj_size_fn)(sp_RbVal, int *) = NULL;
sp_RbVal (*sp_obj_deconstruct_fn)(sp_RbVal) = NULL;
int (*sp_obj_is_data_fn)(int) = NULL;
sp_RbVal (*sp_obj_with_fn)(sp_RbVal, sp_RbVal) = NULL;
sp_RbVal (*sp_obj_inspect_fn)(int cls_id, void *p, int *found) = NULL;
sp_RbVal (*sp_obj_to_s_fn)(int cls_id, void *p, int *found) = NULL;
sp_RbVal (*sp_builtin_display_fn)(sp_RbVal v, int inspect, int *found) = NULL;
/* set when each to_s the program reopens in a builtin is made ahead of all of its code: then
   StringIO's writes and Range#to_s convert by sp_builtin_display_fn at each run time */
sp_bool sp_display_to_s_first = 0;
sp_int (*sp_obj_to_int_fn)(int cls_id, void *p, int *ok) = NULL;
sp_RbVal (*sp_obj_to_str_fn)(int cls_id, void *p, int *found) = NULL;
sp_RbVal (*sp_join_asked_fn)(int cls_id, void *p, int *found) = NULL;
int sp_join_has_to_str = 0;
const char *(*sp_bm_desc_fn)(void *bm) = NULL;
const char *(*sp_obj_to_path_fn)(int cls_id, void *p) = NULL;
sp_RbVal (*sp_root_conv_fn)(int which, sp_RbVal self, int *found) = NULL;
int (*sp_obj_conv_fn)(int cls_id, void *p, int which, sp_RbVal *out) = NULL;
const char *(*sp_obj_cls_name_fn)(int cls_id) = NULL;
int (*sp_bsub_cls_fn)(sp_RbVal v) = NULL;
int sp_ext_sub_live = 0;
void (*sp_ext_sub_check_fn)(sp_RbVal v, const char *name, int typed) = NULL;
void (*sp_ext_sub_isa_fn)(sp_RbVal v, sp_RbVal k, const char *at) = NULL;
sp_RbVal (*sp_ext_sub_pass_fn)(sp_RbVal v, sp_RbVal copy, const char *at, const char *const *names, int kept) = NULL;
sp_RbVal (*sp_ext_sub_back_fn)(sp_RbVal v, sp_RbVal was, sp_RbVal r) = NULL;
const char *(*sp_ext_cls_name_fn)(sp_int cls) = NULL;
sp_Class (*sp_ext_cls_super_fn)(sp_Class c) = NULL;
/* An element of a String Array that is a host's object (sp_ext_sub_live) runs its own method of the name in CRuby. (Here and not with
   the Strings: the key compare of each Hash probe needs it, also in an extension that links none of them) */
void sp_ext_sub_elem(const char *s, const char *name) {
  struct sp_String_s *o = s ? sp_str_fd_owner(s) : NULL;
  if (o) sp_ext_sub_check_fn(sp_box_obj(o, SP_BUILTIN_STRBUF), name, 1);
}
int sp_str_key_eq_rare(const char *a, const char *k, size_t len) {
  const sp_str_hdr *ha = ((const sp_str_hdr *)(a - 1)) - 1, *hk = ((const sp_str_hdr *)(k - 1)) - 1;
  if (((sp_str_hdr_size_load(ha) ^ sp_str_hdr_size_load(hk)) & SP_STR_SIZE_BINARY) != 0 && !sp_str_comparable_bytes(a, k, len)) return 0;
  if (SP_UNLIKELY(sp_ext_sub_live)) sp_ext_sub_elem(k, "eql?");
  return 1;
}
int (*sp_ext_cls_le_fn)(sp_Class a, sp_Class b) = NULL;
sp_RbVal (*sp_ext_object_fn)(sp_RbVal v, const char *name, int argc, sp_RbVal *argv, sp_bool *ok) = NULL;
int sp_enum_sub_edited = 0;   /* the program changes Enumerator's or its subclasses' methods */
int (*sp_builtin_cmp_fn)(sp_RbVal a, sp_RbVal b, sp_int *c, sp_bool *ok) = NULL;
sp_bool (*sp_time_hash_fn)(sp_RbVal v, sp_int *h) = NULL;
void (*sp_time_cmp_check_fn)(sp_RbVal a, sp_RbVal b) = NULL;
sp_bool (*sp_time_user_eq_fn)(void *a, void *b) = NULL;
int (*sp_blank_slate_fn)(int cls_id, const char *m) = NULL;
int (*sp_cls_visible_fn)(int cls_id) = NULL;
uint32_t *(*sp_obj_sg_bits_fn)(void *o, int cls_id) = NULL;
int (*sp_cls_reopen_fn)(int bid) = NULL;
int (*sp_class_le_id_fn)(int sub, int super) = NULL;
sp_RbVal (*sp_class_cmp_fn)(sp_RbVal a, sp_RbVal b) = NULL;
int (*sp_class_kind_of_name_fn)(int cls, const char *name) = NULL;
int (*sp_class_is_module_fn)(sp_Class c) = NULL;
int (*sp_class_eq_fn)(sp_RbVal a, sp_RbVal b, sp_bool *eq) = NULL;
SP_TLS int sp_poly_bsub_ran = 0;
sp_marshal_vt sp_marshal_v = {0};   /* filled by the generated TU (sp_tu_init) */

/* The concurrent sweep (sp_sched.c): start takes the lists the barrier
   detached and sweeps them beside the mutators; wait, at the next barrier,
   finishes the previous one -- joins the sweepers, splices the survivors,
   recycles the pooled dead, retunes the string budget. NULL: sweep under the
   barrier as before. */
void (*sp_gc_conc_sweep_hook)(int full) = NULL;
void (*sp_gc_conc_wait_hook)(void) = NULL;
int sp_gc_conc_on = -1;          /* SPINEL_GC_CONC=0 turns the concurrent sweep off */
int sp_gc_conc_promote = 0;      /* this cycle's mark promotes what it marks (the sweep is concurrent) */
size_t sp_gc_mk_bytes = 0, sp_gc_mk_young_bytes = 0;   /* bytes the mark reached, and of those the young ones */
#ifndef SP_TLS_GROUP
SP_TLS int sp_gc_in_sweeper = 0; /* a sweeper thread: finalizers skip the per-worker byte accounting */
#endif
/* ---- Collector-private globals ---- */
/* -DSP_NO_GC_VERIFY: no SPINEL_GC_VERIFY / SPINEL_GC_VERIFY_GEN (a part with
   no environment can never turn them on): the flags stay 0, the compiler
   folds them, and the verifier, its heap snapshot (and qsort) and the
   generational check leave the link. */
#ifdef SP_NO_GC_VERIFY
#define SP_GC_VERIFY_GEN 0
#else
#define SP_GC_VERIFY_GEN sp_gc_verify_gen
#endif
static int sp_gc_verify = 0;      /* 1: SPINEL_GC_VERIFY; 2: only its membership test on the mark path (SPINEL_GC_STRESS=2) */
static int sp_gc_mark_special = 0; /* non-zero when verify, a probe, or root_phase is active */
static inline void sp_gc_mark_special_sync(void) {
  sp_gc_mark_special = (sp_gc_verify != 0) | (sp_gc_verify_probe_on != 0) |
                       (sp_gc_young_probe_on != 0) | (sp_gc_root_phase != 0);
}
static sp_gc_hdr *sp_gc_old_heap = NULL;
/* The mark stack grows on demand: overflowing it used to drop the walk into
   recursive scanning, and a live set of a few hundred thousand containers
   (an A* frontier of [vertex, priority] pairs) then overflowed the C stack
   and crashed the process mid-collection. SP_GC_MARK_STACK_MAX is its
   initial capacity, allocated as one block on the first mark (512 KB on
   LP64). A build can set it with -DSP_GC_MARK_STACK_MAX=<n>, as it can
   SP_GC_STACK_MAX; the stack still grows from there on demand. */
#ifndef SP_GC_MARK_STACK_MAX
#define SP_GC_MARK_STACK_MAX (1024*64)
#endif
/* Per thread: the collector's, and under the parallel mark each helper's
   own; a scan pushes onto the stack of the thread running it. */
static SP_TLS void **sp_gc_mark_stack = NULL;
static SP_TLS int sp_gc_mark_bot = 0;
static SP_TLS int sp_gc_mark_top = 0;
static SP_TLS int sp_gc_mark_cap = 0;
/* What this thread's marking counted, folded into the totals when its
   drain ends (a shared counter per marked object would bounce a line
   between the markers on every object). */
static SP_TLS size_t sp_gc_mkl_marked = 0, sp_gc_mkl_bytes = 0, sp_gc_mkl_young = 0;
static int sp_gc_par_mark = 0;   /* the drain is running on several threads */
static SP_TLS int sp_gc_mk_is_collector=0;
unsigned long long sp_gc_ph_mk_by_helpers=0, sp_gc_ph_mk_spills=0, sp_gc_ph_mk_takes=0;
double sp_gc_ph_mk_drain=0, sp_gc_ph_mk_join=0, sp_gc_ph_mk_idle=0;
int sp_gc_par_mark_on = -1;      /* SPINEL_GC_PAR_MARK=0 turns it off */
static void sp_gc_mkl_fold(void);
static sp_gc_hdr **sp_gc_vsnap = NULL;
static size_t sp_gc_vsnap_n = 0, sp_gc_vsnap_cap = 0;
static size_t sp_gc_max_bytes = 0;
static int sp_gc_max_bytes_init = 0;
#define SP_GC_FULL_INTERVAL 8
#define SP_GC_FULL_INTERVAL_MIN 1   /* the adaptive floor under the minor mark: every cycle full */
#define SP_GC_PROMOTED_DEAD_CUT (1024/16)   /* dead-at-full per minor, as a share of the live set, in 1/1024ths
                                             (fixed point: no soft-float on FPU-less parts) */
static int sp_gc_minors_since_full = 0;
/* A full cycle the cadence scheduled and GC.start(full_mark: false) turned
   into a minor one: the next collection is full instead (sp_gc_collect). */
static int sp_gc_full_owed = 0;
static unsigned long long sp_gc_last_per_minor = 0;   /* 1/1024ths */
static int sp_gc_fulls_at_min = 0;

/* Major-collection cadence. A compile-time constant until the measurements in
   docs/internals/gc-string-minor-design.md showed it is where essentially all
   of a minor mark's remaining cost lives (231 ms at 8 against 46 at 64 on a
   retained-heavy array workload). Runtime state, in this file, so the header
   every generated TU includes does not change. */
#define SP_GC_FULL_INTERVAL_MAX 128
static int sp_gc_full_interval = SP_GC_FULL_INTERVAL;
/* What the last full sweep found LIVE in the old generation, and the slack a
   heap may grow past it before a full is forced. The adaptive interval bounds
   the TIME between full sweeps and nothing bounded the SPACE: a phase that
   promotes heavily piles garbage onto a list nothing walks, sp_gc_old_bytes
   counts it as live, the object threshold retunes off that inflated total, and
   the interval's own correction is gated behind the full cycle it is
   postponing (#4076). A heap that really is live never trips this, because old
   stays where the last sweep left it. */
size_t sp_gc_old_live = 0;   /* what the last full found live in the old generation */
#define SP_GC_OLD_GROWTH_SLACK (4u * 1024u * 1024u)
#define SP_GC_OLD_DEAD_SLACK (16u * 1024u * 1024u)
#define SP_GC_OLD_SAMPLE_MIN (1u * 1024u * 1024u)
static int sp_gc_old_dies = 0;
/* Promoted garbage the default cadence may carry before the reading below
   takes the cadence under the default: the same slack, by the same reasoning,
   that an old generation is allowed past what is live in it. */
#define SP_GC_PROMOTED_DEAD_FLOOR SP_GC_OLD_GROWTH_SLACK
static int sp_gc_full_interval_fixed = 0;   /* SPINEL_GC_FULL_INTERVAL pins it */
int sp_gc_full_runs = 0;    /* read by GC.stat (lib/sp_cold.c) */
int sp_gc_trim_wanted = 0;  /* a full cycle asks the trimmer thread for a malloc_trim (sp_sched.c) */
int sp_gc_trimmer_on = 0;   /* the trimmer thread is running */
/* High-water mark of the remembered set, for GC.stat. A minor collection
   walks every entry and runs its scan, so a workload that stores into most
   of its old heap makes the minor do the full mark's work plus the
   bookkeeping -- which is the shape to check when a minor mark is SLOWER
   than the whole-heap one on some route. */
int sp_gc_rem_peak = 0;

/* Issue #755: bail out cleanly on OOM rather than returning NULL into a
   caller that would deref it next. */
void sp_oom_die(void){fputs("unhandled exception: out of memory\n",stderr);exit(1);}

/* The objects the heap holds, for GC.stat's heap_live_slots: the young
   lists (per worker in the threaded runtime), the old list and the slab's
   objects of either generation. Right after a collection it is the live
   set; between collections it counts the garbage not swept yet too, as
   CRuby's does. An O(n) walk, asked only by GC.stat. */
static void sp_gc_count_obj_cb(void *hdr, void *arg){ (void)hdr; (*(long long *)arg)++; }
long long sp_gc_live_objects(void){
  long long n=0;
#ifdef SP_THREADS
  { int nw=sp_active_workers; if(nw<1)nw=1; if(nw>SP_MAX_WORKERS)nw=SP_MAX_WORKERS; for(int i=0;i<nw;i++)for(sp_gc_hdr*p=sp_gc_wslot[i].young;p;p=p->next)n++; }
#else
  for(sp_gc_hdr*p=sp_gc_heap;p;p=p->next)n++;
#endif
  for(sp_gc_hdr*p=sp_gc_old_heap;p;p=p->next)n++;
  sp_slab_each_object(1,1,sp_gc_count_obj_cb,&n);
  return n;
}

/* ---- GC verify (SPINEL_GC_VERIFY=1): a sorted snapshot of every
 * registered header, so the scan-time membership test is O(log n). ---- */
static int sp_gc_vsnap_cmp(const void *a, const void *b){ uintptr_t x=(uintptr_t)*(sp_gc_hdr*const*)a, y=(uintptr_t)*(sp_gc_hdr*const*)b; return x<y?-1:x>y?1:0; }
static void sp_gc_vsnap_push(sp_gc_hdr *h){ if(sp_gc_vsnap_n==sp_gc_vsnap_cap){ size_t c=sp_gc_vsnap_cap?sp_gc_vsnap_cap*2:1024; sp_gc_hdr**n=(sp_gc_hdr**)realloc(sp_gc_vsnap,c*sizeof(sp_gc_hdr*)); if(!n)sp_oom_die(); sp_gc_vsnap=n; sp_gc_vsnap_cap=c; } sp_gc_vsnap[sp_gc_vsnap_n++]=h; }
static void sp_gc_verify_snapshot(void){ sp_gc_vsnap_n=0;
#ifdef SP_THREADS
  { int n=sp_active_workers; if(n<1)n=1; if(n>SP_MAX_WORKERS)n=SP_MAX_WORKERS; for(int i=0;i<n;i++)for(sp_gc_hdr*p=sp_gc_wslot[i].young;p;p=p->next)sp_gc_vsnap_push(p); }
#else
  for(sp_gc_hdr*p=sp_gc_heap;p;p=p->next)sp_gc_vsnap_push(p);
#endif
  for(sp_gc_hdr*p=sp_gc_old_heap;p;p=p->next)sp_gc_vsnap_push(p); if(sp_gc_vsnap_n>1)qsort(sp_gc_vsnap,sp_gc_vsnap_n,sizeof(sp_gc_hdr*),sp_gc_vsnap_cmp); }
/* A static object the GC never allocated, a frozen literal's String
   (sp_StringLiteral): its header links to itself, where a listed header
   links to the next one or to nothing. */
static int sp_gc_hdr_is_static(const sp_gc_hdr *h){ return h->next == h; }
static int sp_gc_obj_registered(sp_gc_hdr *h){ if(sp_slab_owns(h))return sp_slab_is_live(h); if(sp_gc_hdr_is_static(h))return 1; uintptr_t hv=(uintptr_t)h; size_t lo=0,hi=sp_gc_vsnap_n; while(lo<hi){ size_t m=lo+(hi-lo)/2; uintptr_t x=(uintptr_t)sp_gc_vsnap[m]; if(x==hv)return 1; if(x<hv)lo=m+1; else hi=m; } return 0; }
/* Verify diagnostics: which phase/slot the bad pointer came from. */
int sp_gc_verify_on(void) { return sp_gc_verify; }
const char *sp_gc_dbg_phase = "?";
void *sp_gc_dbg_ctx = NULL;
static void sp_gc_verify_fail(void *obj, sp_gc_hdr *h){
  /* SPINEL_GC_STRESS=2: the slot was freed and the quarantine still holds
     it, so the reference outlived a collection that could not see it. ctx is
     the root-stack entry in the root phase, and the object whose scan found
     the reference in the scan, remembered and pinned phases. */
  if (sp_slab_is_quarantined(h)) {
    const char *ph = sp_gc_dbg_phase;
    fprintf(stderr, "\n*** SPINEL_GC_STRESS: the mark reached a freed slot ***\n"
      "  obj = %p   phase = %s   ctx = %p\n", obj, ph, sp_gc_dbg_ctx);
    sp_slab_describe(h);
    if (sp_gc_verify == 1) sp_slab_history(h);
    fprintf(stderr, "  freed: scan=%p size=%zu\n", (void *)(uintptr_t)h->scan, (size_t)h->size);
    if (sp_gc_dbg_ctx && (ph[0] == 's' || ph[0] == 'p' || (ph[0] == 'r' && ph[1] == 'e'))) {
      sp_gc_hdr *hc = (sp_gc_hdr *)((char *)sp_gc_dbg_ctx - sizeof(sp_gc_hdr));
      fprintf(stderr, "  holder: scan=%p size=%zu old=%d\n", (void *)(uintptr_t)hc->scan, (size_t)hc->size, (int)hc->old);
    }
    fflush(stderr);
    abort();
  }
  fprintf(stderr, "  [phase=%s ctx=%p]\n", sp_gc_dbg_phase, sp_gc_dbg_ctx);
  sp_slab_describe(h);
  if (sp_gc_dbg_ctx) sp_slab_describe((char*)sp_gc_dbg_ctx - sizeof(sp_gc_hdr));
  if (sp_gc_dbg_ctx && sp_gc_dbg_phase && sp_gc_dbg_phase[0] == 's') {
    sp_gc_hdr *hc = (sp_gc_hdr *)((char *)sp_gc_dbg_ctx - sizeof(sp_gc_hdr));
    fprintf(stderr, "  holder scan=%p size=%u old=%d\n", (void *)hc->scan, (unsigned)hc->size, (int)hc->old);
  }
  fprintf(stderr,
    "\n*** SPINEL_GC_VERIFY: collector reached a non-heap/corrupt object ***\n"
    "  obj    = %p\n  header = %p\n"
    "  This pointer is on the GC mark path but is not a registered live GC\n"
    "  allocation -- most likely a raw/aliased pointer (e.g. into a string or\n"
    "  builder buffer) reachable from a root or a scanned field. Invoking its\n"
    "  scan hook would jump through a bogus function pointer.\n",
    obj, (void*)h);
  fflush(stderr);
  fprintf(stderr, "  ->scan = %p   ->size = %zu\n\n",
    (void*)(uintptr_t)h->scan, (size_t)h->size);
  abort();
}
/* Under verify, a fault ON the mark path is the interesting case and the one
   the existing check cannot reach: sp_gc_mark reads the marker byte BEFORE it
   can ask whether the object is registered, so a pointer whose [-1] is
   unreadable (a bare literal at the start of a rodata page, an interior
   pointer into an unmapped neighbour) takes the process down with nothing said.
   Name the root slot the collector was walking, which is what turns an
   unreproducible crash into a variable. Re-raises so the core dump is still
   produced. */
#ifndef SP_NO_SIGNALS
void sp_gc_fault_report(int sig) {
  static const char hex[] = "0123456789abcdef";
  char buf[256]; size_t o = 0;
  const char *m1 = "\n*** SPINEL_GC_VERIFY: fault on the GC mark path (signal ";
  for (const char *p = m1; *p; p++) buf[o++] = *p;
  buf[o++] = (char)('0' + (sig / 10) % 10); buf[o++] = (char)('0' + sig % 10);
  const char *m2 = ")\n  phase = ";
  for (const char *p = m2; *p; p++) buf[o++] = *p;
  for (const char *p = sp_gc_dbg_phase ? sp_gc_dbg_phase : "?"; *p && o < 200; p++) buf[o++] = *p;
  const char *m3 = "\n  root slot = 0x";
  for (const char *p = m3; *p; p++) buf[o++] = *p;
  uintptr_t v = (uintptr_t)sp_gc_dbg_ctx;
  for (int i = (int)(sizeof(v) * 2) - 1; i >= 0; i--) buf[o++] = hex[(v >> (i * 4)) & 0xf];
  const char *m4 = "\n  The slot's value is the pointer the collector could not read.\n";
  for (const char *p = m4; *p; p++) buf[o++] = *p;
  ssize_t wr = write(2, buf, o); (void)wr;
  if (sp_slab_quar_on) {
    static const char q[] = "  SPINEL_GC_STRESS=2: with phase = ? the fault is the program's own, and a\n"
                            "  pointer read out of a freed slot is all 0xdb bytes.\n";
    wr = write(2, q, sizeof q - 1); (void)wr;
  }
  signal(sig, SIG_DFL);
  raise(sig);
}
#endif
/* The collector's boot-time modes, read from the environment once, before
   main. */
#ifndef SP_GC_NONE   /* (--gc=none: no collector to set the modes of; #10699) */
SP_CONSTRUCTOR static void sp_gc_debug_env(void){
#ifndef SP_NO_GC_VERIFY
  const char *v=getenv("SPINEL_GC_VERIFY"); sp_gc_verify=(v&&*v&&*v!='0');
#endif
  /* SPINEL_GC_STRESS=2 keeps what a sweep frees poisoned and out of reuse
     (lib/sp_slab.c), and what stops a mark that reaches such a slot is the
     verifier's membership test. Only that: the verifier's walks of the whole
     heap (the bitmaps, the remembered set) are per collection, and here a
     collection is per allocation; SPINEL_GC_VERIFY=1 beside it adds them.
     The thresholds are sp_alloc.c's to set. */
  { const char *st=getenv("SPINEL_GC_STRESS"); if(st&&atoi(st)>=2){
#ifndef SP_NO_GC_VERIFY
    if(!sp_gc_verify)sp_gc_verify=2;
#endif
    sp_slab_quar_on=1; } }
  sp_gc_mark_special_sync();
#ifndef SP_NO_GC_PHASES
  { const char *ph=getenv("SPINEL_GC_PHASES"); sp_gc_ph_on=(ph&&*ph&&*ph!='0'); }
#endif
  { const char *fi=getenv("SPINEL_GC_FULL_INTERVAL");
    if(fi&&*fi){ int n=atoi(fi); if(n>0&&n<=4096){ sp_gc_full_interval=n; sp_gc_full_interval_fixed=1; } } }
  {
#ifndef SP_NO_GC_VERIFY
    const char *g=getenv("SPINEL_GC_VERIFY_GEN"); sp_gc_verify_gen=(g&&*g&&*g!='0');
#endif
    /* The default since 2026-09-12. What made it one: every test program
       clean under the generational verifier with stress on (every allocation
       collects, so every survivor promotes and any holder the barrier missed
       is named), the LangArena suite at 0.94x wall and 0.7x peak RSS end to
       end, and the Rails-shaped application (#4311) green on its minor leg.
       SPINEL_GC_MINOR=0 is the way back: the collector then marks the whole
       heap on every cycle, as it did before the barrier landed. */
    const char *mn=getenv("SPINEL_GC_MINOR"); sp_gc_minor_on=!(mn&&*mn&&*mn=='0');
    const char *ag=getenv("SPINEL_GC_AGE"); if(ag&&*ag) sp_gc_age_on=(*ag!='0');
    if(SP_GC_VERIFY_GEN) sp_gc_minor_on=1; }
  /* Read here rather than in sp_alloc_worker_tune, which a single-threaded
     program never calls: the budget policy is not a threads-only question. */
  { const char *ob = getenv("SPINEL_GC_OBJ_BUDGET");
    /* The default reports the measured mark share. */
    sp_gc_obj_budget_mode = (ob && strcmp(ob, "obj") == 0)  ? 0
                          : (ob && strcmp(ob, "walk") == 0) ? 1
                          : 2;
    /* The fixed setting holds every collection to the configured floor. */
    sp_gc_obj_budget_fixed = (ob && strcmp(ob, "fixed") == 0); }
#ifndef SP_NO_SIGNALS
  if (sp_gc_verify) { signal(SIGSEGV, sp_gc_fault_report); signal(SIGBUS, sp_gc_fault_report); }
#endif
}
#endif

static double sp_gc_stat_now(void);
#ifdef SP_THREADS
#include <pthread.h>
#define SP_GC_CPU_RELAX() SP_CPU_RELAX()   /* sp_compat.h */
/* ---- The parallel mark ----
   The roots are walked by the collector alone (they are few, and the root
   phase has state of its own); the DRAIN, which is the mark's time, runs on
   the collector plus the parked workers the scheduler lends it
   (sp_gc_par_mark_hook). Work moves between markers in chunks: a marker whose
   stack is full spills half of it onto a shared chunk list, and one whose
   stack is empty takes a chunk from it. The drain is over when the list is
   empty and no marker holds work. */
#define SP_GC_MK_CHUNK 64
/* Serial prefix before waking parallel mark helpers: a small minor GC finishes
   in a few microseconds without waking parked workers or taking atomic CAS
   claims, while a larger heap expands its initial roots into chunks so helpers
   find work immediately instead of spinning. */
#define SP_GC_PAR_MARK_PREFIX 64
typedef struct sp_gc_mk_chunk { struct sp_gc_mk_chunk *next; int n; void *obj[SP_GC_MK_CHUNK]; } sp_gc_mk_chunk;
static pthread_mutex_t sp_gc_mk_lock = PTHREAD_MUTEX_INITIALIZER;
static sp_gc_mk_chunk *sp_gc_mk_work = NULL, *sp_gc_mk_free = NULL;
static int sp_gc_mk_nwork = 0;    /* chunks on the work list (read without the lock to avoid taking it for nothing) */
static int sp_gc_mk_busy = 0;     /* markers holding work */
static int sp_gc_mk_idle = 0;     /* markers currently waiting in the idle loop */
static void sp_gc_mark_spill_n(int out) {
  int i = 0, added = 0;
  int bot = sp_gc_mark_bot;
  sp_gc_mk_chunk *head = NULL, *tail = NULL;
  sp_mutex_rt_lock(&sp_gc_mk_lock);
  while (i < out) {
    sp_gc_mk_chunk *c = sp_gc_mk_free;
    if (c) sp_gc_mk_free = c->next;
    else { sp_mutex_rt_unlock(&sp_gc_mk_lock); c = (sp_gc_mk_chunk *)malloc(sizeof *c); if (!c) sp_oom_die(); sp_mutex_rt_lock(&sp_gc_mk_lock); }
    int n = out - i; if (n > SP_GC_MK_CHUNK) n = SP_GC_MK_CHUNK;
    memcpy(c->obj, sp_gc_mark_stack + bot + i, (size_t)n * sizeof(void *)); c->n = n; i += n;
    c->next = head; head = c;
    if (!tail) tail = c;
    added++;
  }
  if (added) {
    tail->next = sp_gc_mk_work; sp_gc_mk_work = head;
    sp_gc_ph_mk_spills += (unsigned long long)added;
    SP_ATOMIC_FETCH_ADD(&sp_gc_mk_nwork, added, __ATOMIC_RELEASE);
  }
  sp_mutex_rt_unlock(&sp_gc_mk_lock);
  sp_gc_mark_bot = bot + out;
  if (sp_gc_mark_bot == sp_gc_mark_top) sp_gc_mark_bot = sp_gc_mark_top = 0;
}
/* The OLDER half of the stack goes out: what is left on top is what the
   scan that pushed it is about to need, and stays hot on this thread.
   Called on stack overflow, so compact any remaining tail to index 0. */
static void sp_gc_mark_spill(void) {
  int avail = sp_gc_mark_top - sp_gc_mark_bot;
  if (avail > 1) sp_gc_mark_spill_n(avail / 2);
  if (sp_gc_mark_bot > 0) {
    int rem = sp_gc_mark_top - sp_gc_mark_bot;
    if (rem > 0) memmove(sp_gc_mark_stack, sp_gc_mark_stack + sp_gc_mark_bot, (size_t)rem * sizeof(void *));
    sp_gc_mark_bot = 0; sp_gc_mark_top = rem;
  }
}
static int sp_gc_mk_markers = 1;   /* seats the scheduler hands out, plus the collector */
void sp_gc_mark_par_markers(int n) { sp_gc_mk_markers = n > 0 ? n : 1; }
/* Before the helpers are woken: mark the collector busy while it still holds
   its local share so an early helper cannot see busy==0 and exit, and spill
   excess roots out as chunks so helpers find work immediately. */
void sp_gc_mark_par_begin(void) {
  SP_ATOMIC_STORE(&sp_gc_mk_busy, 1, __ATOMIC_RELEASE);
  SP_ATOMIC_STORE(&sp_gc_mk_idle, 0, __ATOMIC_RELAXED);
  int n = sp_gc_mark_top - sp_gc_mark_bot;
  if (n <= 1) return;
  int keep = n / sp_gc_mk_markers;
  if (keep < 1) keep = 1;
  if (keep > SP_GC_MK_CHUNK) keep = SP_GC_MK_CHUNK;
  if (n > keep) sp_gc_mark_spill_n(n - keep);
}
static void sp_gc_mark_stack_reserve(int need) {
  if (sp_gc_mark_stack && sp_gc_mark_cap >= need) return;
  int nc = sp_gc_mark_cap > 0 ? sp_gc_mark_cap : (SP_GC_MARK_STACK_MAX > 0 ? SP_GC_MARK_STACK_MAX : 1);
  while (nc < need) nc = nc < (1 << 28) ? nc * 2 : need;
  void **ns = (void **)realloc(sp_gc_mark_stack, sizeof(void *) * (size_t)nc);
  if (!ns) sp_oom_die();
  sp_gc_mark_stack = ns;
  sp_gc_mark_cap = nc;
}
static int sp_gc_mark_take(void) {
  if (SP_ATOMIC_LOAD(&sp_gc_mk_nwork, __ATOMIC_RELAXED) == 0) return 0;
  if (SP_UNLIKELY(sp_gc_mark_top + SP_GC_MK_CHUNK > sp_gc_mark_cap))
    sp_gc_mark_stack_reserve(sp_gc_mark_top + SP_GC_MK_CHUNK);
  sp_mutex_rt_lock(&sp_gc_mk_lock);
  sp_gc_mk_chunk *c = sp_gc_mk_work;
  if (!c) { sp_mutex_rt_unlock(&sp_gc_mk_lock); return 0; }
  sp_gc_mk_work = c->next;
  SP_ATOMIC_FETCH_SUB(&sp_gc_mk_nwork, 1, __ATOMIC_RELAXED);
  sp_gc_ph_mk_takes++;
  int n = c->n;
  memcpy(sp_gc_mark_stack + sp_gc_mark_top, c->obj, (size_t)n * sizeof(void *));
  c->next = sp_gc_mk_free; sp_gc_mk_free = c;
  sp_mutex_rt_unlock(&sp_gc_mk_lock);
  sp_gc_mark_top += n;
  return 1;
}
/* One marker's drain, run by the collector and by every helper. Returns when
   the whole mark is done: no chunk to take and nobody holding work. */
void sp_gc_mark_par_run(void) {
  if (!sp_gc_mark_stack) sp_gc_mark_bot = sp_gc_mark_top = 0;
  sp_gc_mark_stack_reserve(SP_GC_MK_CHUNK);
  if (!sp_gc_mk_is_collector) SP_ATOMIC_FETCH_ADD(&sp_gc_mk_busy, 1, __ATOMIC_ACQ_REL);
  for (;;) {
    while (sp_gc_mark_top > sp_gc_mark_bot) {
      /* share while there is little on the list and a lot here, or when
         another marker is already idle with no chunks left to take */
      int avail = sp_gc_mark_top - sp_gc_mark_bot;
      int nwork = SP_ATOMIC_LOAD(&sp_gc_mk_nwork, __ATOMIC_RELAXED);
      if ((avail > 2 * SP_GC_MK_CHUNK && nwork < sp_gc_mk_markers) ||
          (avail >= 4 && nwork == 0 && SP_ATOMIC_LOAD(&sp_gc_mk_idle, __ATOMIC_RELAXED) > 0)) {
        int out = avail / 2;
        int cap = sp_gc_mk_markers * SP_GC_MK_CHUNK;
        if (out > cap) out = cap;
        if (out > 0) sp_gc_mark_spill_n(out);
      }
      void *obj = sp_gc_mark_stack[--sp_gc_mark_top];
      if (sp_gc_mark_top > sp_gc_mark_bot) {
        SP_PREFETCH((const char *)sp_gc_mark_stack[sp_gc_mark_top - 1] - sizeof(sp_gc_hdr));
      } else {
        sp_gc_mark_bot = sp_gc_mark_top = 0;
      }
      sp_gc_hdr *h = (sp_gc_hdr *)((char *)obj - sizeof(sp_gc_hdr));
      if (h->scan) h->scan(obj);
    }
    sp_gc_mark_bot = sp_gc_mark_top = 0;
    if (sp_gc_mark_take()) continue;
    SP_ATOMIC_FETCH_SUB(&sp_gc_mk_busy, 1, __ATOMIC_ACQ_REL);
    SP_ATOMIC_FETCH_ADD(&sp_gc_mk_idle, 1, __ATOMIC_RELAXED);
    double i0 = (sp_gc_ph_on && sp_gc_mk_is_collector) ? sp_gc_stat_now() : 0;
    for (;;) {
      if (SP_ATOMIC_LOAD(&sp_gc_mk_nwork, __ATOMIC_ACQUIRE) > 0) break;
      if (SP_ATOMIC_LOAD(&sp_gc_mk_busy, __ATOMIC_ACQUIRE) == 0) {
        SP_ATOMIC_FETCH_SUB(&sp_gc_mk_idle, 1, __ATOMIC_RELAXED);
        if (i0) sp_gc_ph_mk_idle += sp_gc_stat_now() - i0;
        sp_gc_mkl_fold();
        return;
      }
      SP_GC_CPU_RELAX();
    }
    SP_ATOMIC_FETCH_SUB(&sp_gc_mk_idle, 1, __ATOMIC_RELAXED);
    if (i0) sp_gc_ph_mk_idle += sp_gc_stat_now() - i0;
    SP_ATOMIC_FETCH_ADD(&sp_gc_mk_busy, 1, __ATOMIC_ACQ_REL);
  }
}
void (*sp_gc_par_mark_hook)(void) = NULL;
void sp_gc_hdr_flags_check(void) {
  sp_gc_hdr h; memset(&h, 0, sizeof h);
  h.marked = 0x5a5a5a5; h.old = 1; h.aged = 1;
  unsigned w = *sp_gc_hdr_flags(&h);
  /* six words on either pointer width: four pointers, the size, the flags */
  if (w != (0x5a5a5a5u | SP_GC_FL_OLD | SP_GC_FL_AGED) || sizeof(sp_gc_hdr) != 6 * sizeof(void *)) {
    fprintf(stderr, "spinel: sp_gc_hdr flag layout is not the one the parallel mark assumes (word %08x)\n", w);
    abort();
  }
}
#endif
/* The drain: on the collector alone, or on the collector and the helpers the
   scheduler lends it. The verifiers and probes read state the helpers do not
   keep, so they drain serially. */
static void sp_gc_mark_drain_all(void) {
  if (sp_gc_mark_top <= sp_gc_mark_bot) {
    sp_gc_mark_bot = sp_gc_mark_top = 0;
    return;
  }
#ifdef SP_THREADS
  if (sp_gc_par_mark_hook && sp_gc_par_mark_on && !sp_gc_verify && !SP_GC_VERIFY_GEN && !sp_gc_verify_probe_on && !sp_gc_young_probe_on && !sp_gc_age_on) {
    /* Drain a small serial prefix before paying for condvar wakeups, atomic
       CAS mark claims, and chunk-lock coordination. Tiny minor GCs finish
       here; large heaps expand roots into chunks before waking helpers. */
    for (int budget = SP_GC_PAR_MARK_PREFIX; budget > 0 && sp_gc_mark_top > sp_gc_mark_bot; budget--) {
      void *obj = sp_gc_mark_stack[--sp_gc_mark_top];
      if (sp_gc_mark_top > sp_gc_mark_bot) {
        SP_PREFETCH((const char *)sp_gc_mark_stack[sp_gc_mark_top - 1] - sizeof(sp_gc_hdr));
      } else {
        sp_gc_mark_bot = sp_gc_mark_top = 0;
      }
      sp_gc_hdr *h = (sp_gc_hdr *)((char *)obj - sizeof(sp_gc_hdr));
      if (h->scan) h->scan(obj);
    }
    if (sp_gc_mark_top <= sp_gc_mark_bot) {
      sp_gc_mark_bot = sp_gc_mark_top = 0;
      return;
    }
    sp_gc_par_mark = 1; sp_gc_mk_is_collector = 1;
    sp_gc_par_mark_hook();   /* lends helpers, runs sp_gc_mark_par_run itself, joins them */
    sp_gc_mkl_fold();        /* the collector's share, while par_mark still says which it is */
    sp_gc_par_mark = 0; sp_gc_mk_is_collector = 0;
    return;
  }
#endif
  sp_gc_mark_drain();
}
/* The slab objects the mark promoted (their bytes; the list sweep counts
   its own promotions as it splices them) */
static SP_TLS size_t sp_gc_mkl_promo = 0;
size_t sp_gc_mk_promo_bytes = 0;
#ifndef SP_GC_NONE   /* (--gc=none: both are inline and mark nothing, lib/sp_gc.h; #10699) */
void sp_gc_mark_str(const char *s) {
  const sp_str_hdr *h = ((const sp_str_hdr *)(s - 1)) - 1;
  void *owner = SP_STR_BORN_LINK(h);
  if (owner && (const char *)owner + sizeof(struct sp_String_s) == (const char *)h)
    sp_gc_mark(owner);
}
/* Only String views and static byte operands need marker-specific work. */
static SP_COLD SP_NOINLINE int sp_gc_mark_string_view(void *obj, unsigned char marker) {
  switch (marker) {
  case SP_STR_MARKER_HEAP_FROZEN:
  case SP_STR_MARKER_HEAP:
    sp_gc_mark_str(obj);
    return 1;
  case SP_STR_MARKER_RETIRED:
  case SP_STR_MARKER_PAYLOAD: {
    sp_str_hdr *view = ((sp_str_hdr *)((char *)obj - 1)) - 1;
    /* (a 64-bit field is only 4-aligned in an i386 struct, so its atomic
       store is a libatomic call the runtime does not link: a 32-bit target
       writes it plainly, as the readers in sp_str.h read it) */
    if (marker == SP_STR_MARKER_RETIRED) {
#if UINTPTR_MAX > 0xffffffffu
      SP_ATOMIC_STORE(&view->hash, (uint64_t)sp_gc_mark_gen, __ATOMIC_RELAXED);
#else
      view->hash = (uint64_t)sp_gc_mark_gen;
#endif
    }
    if (view->next) sp_gc_mark(view->next);
    return 1;
  }
  case SP_STR_MARKER_FROZEN:
  case SP_STR_MARKER_STATIC_HDR:
  case SP_STR_MARKER_STATIC:
    return 1;
  default:
    return 0;
  }
}

void sp_gc_mark(void *obj) {
  if (!obj) return;
  unsigned char marker = ((const unsigned char *)obj)[-1];
  if (SP_UNLIKELY(marker >= SP_STR_MARKER_FROZEN) && sp_gc_mark_string_view(obj, marker)) return;
  sp_gc_hdr *h = (sp_gc_hdr *)obj - 1;
  if (SP_UNLIKELY(sp_gc_mark_special)) {
    if (sp_gc_verify && !sp_gc_obj_registered(h)) sp_gc_verify_fail(obj, h);
    if (sp_gc_verify_probe_on) {
      if (!h->old && h->marked == sp_gc_verify_probe) sp_gc_verify_probe_hit = 1;
      return;
    }
    if (sp_gc_young_probe_on) {
      if (!h->old) sp_gc_young_probe_hit = 1;
      return;
    }
    if (sp_gc_root_phase && !h->old) h->aged = 1;
  }
  int was_young=0;
  int is_slab=0;
#ifdef SP_THREADS
  if(sp_gc_par_mark){
    /* Several threads mark at once: the stamp is claimed with an exchange
       on the flag word, so an object is counted and scanned by exactly one
       of them. Nothing else writes the word under the barrier. */
    unsigned *w=sp_gc_hdr_flags(h);unsigned o=SP_ATOMIC_LOAD(w,__ATOMIC_RELAXED);
    if((o&SP_GC_FL_MARK_MASK)==sp_gc_mark_gen)return;
    if(sp_gc_minor&&(o&SP_GC_FL_OLD))return;
    if(SP_UNLIKELY(sp_gc_hdr_is_static(h)))return;
    is_slab=sp_slab_owns(h);
    for(;;){
      unsigned nw=(o&~SP_GC_FL_MARK_MASK)|sp_gc_mark_gen;
      if(!(o&SP_GC_FL_OLD)&&(sp_gc_conc_promote||is_slab))nw|=SP_GC_FL_OLD;
      if(SP_ATOMIC_CAS(w,&o,nw,0,__ATOMIC_ACQ_REL,__ATOMIC_RELAXED))break;
      if((o&SP_GC_FL_MARK_MASK)==sp_gc_mark_gen)return;
      if(sp_gc_minor&&(o&SP_GC_FL_OLD))return;
    }
    sp_gc_mkl_marked++;sp_gc_mkl_bytes+=h->size;if(!(o&SP_GC_FL_OLD)){sp_gc_mkl_young+=h->size;was_young=1;}
  }
  else
#endif
  {if(h->marked==sp_gc_mark_gen)return;if(sp_gc_minor&&h->old)return;if(SP_UNLIKELY(sp_gc_hdr_is_static(h)))return;h->marked=sp_gc_mark_gen;sp_gc_mkl_marked++;sp_gc_mkl_bytes+=h->size;is_slab=sp_slab_owns(h);if(!h->old){sp_gc_mkl_young+=h->size;was_young=1;if(sp_gc_conc_promote||is_slab)h->old=1;/* promoted here, under the barrier: concurrent sweep and slab sweeps never write this bit */}}
  /* A slab object: its generation is a bit in its chunk, and the mark is what
     promotes it -- the sweep reads the bitmaps and never this header. The
     header's `old` bit was already set above along with the mark stamp. */
  if(is_slab){
    if(was_young) sp_gc_mkl_promo+=h->size;
#ifdef SP_THREADS
    sp_slab_mark_claimed(h, was_young, sp_gc_par_mark);
#else
    sp_slab_mark_claimed(h, was_young, 0);
#endif
  }
  if(h->scan){if(sp_gc_mark_stack&&sp_gc_mark_top>=sp_gc_mark_cap){
#ifdef SP_THREADS
    if(sp_gc_par_mark){sp_gc_mark_spill();}
    else
#endif
    { if(sp_gc_mark_bot>0){int rem=sp_gc_mark_top-sp_gc_mark_bot;if(rem>0)memmove(sp_gc_mark_stack,sp_gc_mark_stack+sp_gc_mark_bot,(size_t)rem*sizeof(void*));sp_gc_mark_bot=0;sp_gc_mark_top=rem;}
      if(sp_gc_mark_top>=sp_gc_mark_cap&&sp_gc_mark_cap<(1<<28)){int nc=sp_gc_mark_cap*2;void**ns=(void**)realloc(sp_gc_mark_stack,sizeof(void*)*(size_t)nc);if(ns){sp_gc_mark_stack=ns;sp_gc_mark_cap=nc;}} }}
if(sp_gc_mark_stack&&sp_gc_mark_top<sp_gc_mark_cap){sp_gc_mark_stack[sp_gc_mark_top++]=obj;}
else{h->scan(obj);}}}
#endif
/* The thread's counts, folded in. The collector folds its own at the end of
   the mark; a helper folds when its drain ends. */
static void sp_gc_mkl_fold(void){
#ifdef SP_THREADS
  if(sp_gc_par_mark&&!sp_gc_mk_is_collector)SP_ATOMIC_FETCH_ADD(&sp_gc_ph_mk_by_helpers,sp_gc_mkl_marked,__ATOMIC_RELAXED);
  SP_ATOMIC_FETCH_ADD(&sp_gc_ct_marked,sp_gc_mkl_marked,__ATOMIC_RELAXED);
  SP_ATOMIC_FETCH_ADD(&sp_gc_mk_bytes,sp_gc_mkl_bytes,__ATOMIC_RELAXED);
  SP_ATOMIC_FETCH_ADD(&sp_gc_mk_young_bytes,sp_gc_mkl_young,__ATOMIC_RELAXED);
  SP_ATOMIC_FETCH_ADD(&sp_gc_mk_promo_bytes,sp_gc_mkl_promo,__ATOMIC_RELAXED);
#else
  sp_gc_ct_marked+=sp_gc_mkl_marked;sp_gc_mk_bytes+=sp_gc_mkl_bytes;sp_gc_mk_young_bytes+=sp_gc_mkl_young;
  sp_gc_mk_promo_bytes+=sp_gc_mkl_promo;
#endif
  sp_gc_mkl_marked=0;sp_gc_mkl_bytes=0;sp_gc_mkl_young=0;sp_gc_mkl_promo=0;
}

void sp_gc_mark_drain(void){
  while(sp_gc_mark_top>sp_gc_mark_bot){void*obj=sp_gc_mark_stack[--sp_gc_mark_top];
    if(sp_gc_mark_top>sp_gc_mark_bot)SP_PREFETCH((const char*)sp_gc_mark_stack[sp_gc_mark_top-1]-sizeof(sp_gc_hdr));
    else sp_gc_mark_bot=sp_gc_mark_top=0;
    sp_gc_hdr*h=(sp_gc_hdr*)((char*)obj-sizeof(sp_gc_hdr));
    /* Name the object being scanned, not the root group it came from: a bad
       reference found here is a field of THIS object, and the group label on
       its own says nothing about which. */
    if(sp_gc_verify){sp_gc_dbg_phase="scan";sp_gc_dbg_ctx=obj;}
    if(h->scan)h->scan(obj);}
  sp_gc_mark_bot=sp_gc_mark_top=0;
}
/* sp_gc_stat_now is defined with the rest of the phase clock, below: the split
   here is the same measurement, taken one level down. */
static double sp_gc_stat_now(void);
/* Close the mark sub-phase that ended here. Same shape and same cost as
   SP_GC_PH in sp_gc_collect: off by default, one not-taken branch per
   boundary, four of them per collection. */
#define SP_GC_MK_PH(bucket)   do { if (sp_gc_ph_on) { double _t = sp_gc_stat_now(); (bucket) += _t - mk_t; mk_t = _t; } } while (0)

void sp_gc_mark_all(void){if(!sp_gc_mark_stack){sp_gc_mark_stack=(void**)malloc(sizeof(void*)*SP_GC_MARK_STACK_MAX);if(sp_gc_mark_stack)sp_gc_mark_cap=SP_GC_MARK_STACK_MAX;}sp_gc_mark_bot=sp_gc_mark_top=0;if(sp_gc_verify)sp_gc_verify_snapshot();int vd=sp_gc_verify;
  double mk_t = sp_gc_ph_on ? sp_gc_stat_now() : 0.0;
  /* An object a C root names directly is one some runtime function holds in
     a local across this collection, and such a function may have recorded
     its holder BEFORE the allocation that collected (the barrier-then-store
     shape #4376 describes): the record is cleared by this cycle, and the
     store that follows would go unrecorded. Promoting every survivor covered
     that: an old value into an old holder needs no record. Aging survivors
     reopens it, so what a root names directly is promoted on this survival
     (aged is set before the mark); the rest of the graph ages. The same for
     a suspended fiber's roots, which are runtime locals too. */
  sp_gc_root_phase=1; sp_gc_mark_special_sync();
  for(int i=0;i<sp_gc_nroots;i++){void**e=sp_gc_root_at(i);if(vd){sp_gc_dbg_phase="root";sp_gc_dbg_ctx=(void*)e;}if((uintptr_t)e&(uintptr_t)3){sp_gc_mark_root_entry(e);}
else{void*obj=*e;if(obj)sp_gc_mark(obj);}}
  SP_GC_MK_PH(sp_gc_ph_mk_roots);
  if(vd)sp_gc_dbg_phase="fibers";if(sp_gc_mark_suspended_fibers_hook)sp_gc_mark_suspended_fibers_hook();
  sp_gc_root_phase=0; sp_gc_mark_special_sync();
  SP_GC_MK_PH(sp_gc_ph_mk_fibers);
  if(vd)sp_gc_dbg_phase="globals";if(sp_gc_mark_globals_hook)sp_gc_mark_globals_hook();
  void (*mark_static_streams)(void) = SP_ATOMIC_LOAD(&sp_gc_mark_static_streams_hook, __ATOMIC_ACQUIRE);
  if(mark_static_streams)mark_static_streams();
  sp_slab_mark_pinned();   /* frozen heap Strings outside the slab, which no bitmap pins */
#ifdef SP_CEXT
  if(sp_gc_mark_cext_hook)sp_gc_mark_cext_hook();
#endif
  SP_GC_MK_PH(sp_gc_ph_mk_globals);
  if(sp_gc_minor){
    /* Walk remembered + pinned old holders before the single drain so a minor
       cycle does not wake and join parallel mark helpers twice. */
    for(int ri=0;ri<sp_gc_nremembered;ri++){
      sp_gc_hdr *rh=(sp_gc_hdr*)sp_gc_remembered[ri]-1;
      if(vd){sp_gc_dbg_phase="remembered";sp_gc_dbg_ctx=sp_gc_remembered[ri];}
      if(rh->scan) rh->scan(sp_gc_remembered[ri]);
    }
    for(int pi=0;pi<sp_gc_npinned;pi++){
      sp_gc_hdr *ph=(sp_gc_hdr*)sp_gc_pinned[pi]-1;
      if(vd){sp_gc_dbg_phase="pinned";sp_gc_dbg_ctx=sp_gc_pinned[pi];}
      if(ph->scan) ph->scan(sp_gc_pinned[pi]);
    }
    if(vd){sp_gc_dbg_phase="minor-drain";sp_gc_dbg_ctx=NULL;}
  }
  sp_gc_mark_drain_all();
  sp_gc_mkl_fold();
  SP_GC_MK_PH(sp_gc_ph_mk_scan);
  if(vd){sp_gc_dbg_phase="?";sp_gc_dbg_ctx=NULL;}}

unsigned sp_gc_mark_gen = 0;
/* Set for the duration of a minor mark: an object already promoted is not
   walked, because the sweep does not free the old list on a minor cycle and
   the remembered set carries the old->young references the walk would miss. */
int sp_gc_minor = 0;
int sp_gc_minor_on = 1;   /* the constructor above reads SPINEL_GC_MINOR=0 */
int sp_gc_verify_gen = 0;

int sp_gc_verify_gen_fail = 0;
int sp_gc_verify_probe_on = 0, sp_gc_verify_probe_hit = 0;
/* Armed after a minor's sweep to ask each remembered holder whether it still
   reaches a young object (one the sweep kept young for a second look): with the
   probe on, sp_gc_mark records the answer and marks nothing. */
int sp_gc_young_probe_on = 0, sp_gc_young_probe_hit = 0;
/* This cycle's sweeps age survivors instead of promoting every one: a minor
   whose remembered set is intact. SPINEL_GC_AGE=0 turns aging off. */
int sp_gc_age_survivors = 0;
int sp_gc_age_on = 0;
size_t sp_gc_young_kept_bytes = 0;
size_t sp_gc_npromoted = 0;
unsigned sp_gc_verify_probe = 0;
SP_BIG_BSS void *sp_gc_remembered[SP_GC_REMEMBERED_MAX];
int sp_gc_nremembered = 0;
int sp_gc_rem_overflow = 0;
SP_BIG_BSS void *sp_gc_pinned[SP_GC_PINNED_MAX];
int sp_gc_npinned = 0;
int sp_gc_pin_overflow = 0;

/* Sticky remembered entry; see the comment on sp_gc_pin_remembered in sp_gc.h
   for why the by-reference String ABI needs one. Same tag protocol as
   sp_gc_wb_slow: the byte in front says whether there is a header at all, so
   a literal, a frozen string or the static root fiber is refused rather than
   dereferenced. The caller only ever passes a heap cell or an object it
   named, so this is a guard and not a filter.

   `pinned` makes it once per object rather than once per lending call: the
   set is one entry per distinct holder, not per call, which is what keeps it
   small enough to walk on every minor cycle. Overflow degrades the same way
   the barrier's does -- to a full mark, which needs no remembered set at
   all -- rather than silently dropping a holder. */
void sp_gc_pin_remembered_slow(void *obj) {
  if (!obj) return;
  if (sp_gc_is_non_hdr_marker(((const unsigned char *)obj)[-1])) return;
  sp_gc_hdr *h = (sp_gc_hdr *)obj - 1;
  if (h->pinned) return;
  /* The slot is claimed BEFORE the bit goes up, which is the opposite order to
     sp_gc_wb_slow's, and for the opposite reason. There the bit is the record
     and the array is the index, so a bit with no entry is self-healing. Here
     the ARRAY is the record and the bit is only a dedupe, so a bit with no
     entry would refuse the object forever -- it would never be pinned and
     every young string it later holds would be invisible to a minor mark. A
     refused push therefore leaves the bit down and the object is offered
     again on its next lending, by which time a compaction may have made
     room. Two threads racing here can both win a slot; a duplicate entry is
     scanned twice and costs nothing. */
#ifdef SP_THREADS
  { int idx = SP_ATOMIC_FETCH_ADD(&sp_gc_npinned, 1, __ATOMIC_RELAXED);
    if (idx < SP_GC_PINNED_MAX) { sp_gc_pinned[idx] = obj; h->pinned = 1; }
    else { SP_ATOMIC_STORE(&sp_gc_pin_overflow, 1, __ATOMIC_RELAXED);
           SP_ATOMIC_STORE(&sp_gc_npinned, SP_GC_PINNED_MAX, __ATOMIC_RELAXED); } }
#else
  if (sp_gc_npinned < SP_GC_PINNED_MAX) { sp_gc_pinned[sp_gc_npinned++] = obj; h->pinned = 1; }
  else sp_gc_pin_overflow = 1;
#endif
}

void sp_gc_wb_slow(void *obj) {
  if (!obj) return;
  /* Same tag-byte protocol sp_gc_mark uses: the byte in front says whether
     there is a header to read at all. The root fiber is a static whose guard
     byte is SP_STATIC_GUARD, so reaching past it for `old` walks off the end of a global
     (ASAN: global-buffer-overflow, and a wandering segfault without it), and a
     literal or a frozen string is not a GC allocation either. */
  if (sp_gc_is_non_hdr_marker(((const unsigned char *)obj)[-1])) return;
  sp_gc_hdr *h = (sp_gc_hdr *)obj - 1;
  if (!h->old || h->dirty) return;
  /* The bit goes up before the entry goes in, so between here and the push an
     object carries it with nothing naming it, and the collector's clear reads
     the array. Two things keep that safe, and the second is the one that
     actually covers every case:

     - No collection reaches this window from another thread. Nothing below
       allocates or polls a safepoint, so a worker cannot park inside this
       function, and a collection waits for every other worker to park.
     - A collection that begins ON THIS THREAD, mid-window, is harmless because
       the bit goes up FIRST. That collection leaves the bit set with no entry;
       the push we are about to make lands in the next epoch's array, and the
       clear after that finds it. It is self-healing, where pushing first would
       not be. This is not hypothetical: an async `Signal.trap` handler runs
       Ruby in signal context (sp_sig_c_handler -> sp_proc_call), on whatever
       worker the OS picks, and the allocation it makes can collect right here
       -- on a thread that does not park, because the collector never parks
       itself. The single-threaded build has always cleared through the array
       and has always had that same path.

     Add an allocation or a safepoint poll below and the first argument goes;
     reverse the two writes and the second one goes with it. */
  h->dirty = 1;
#ifdef SP_THREADS
  /* Mutators run this concurrently, so the slot has to be claimed atomically:
     a plain `n++` lets two workers take the same index and one of the two
     holders is silently dropped from the set -- a missing barrier with all the
     barriers in place. The dirty bit needs no such care: only a mutator writes
     it, only ever to 1, and the collector reads and clears it under
     stop-the-world. */
  { int idx = SP_ATOMIC_FETCH_ADD(&sp_gc_nremembered, 1, __ATOMIC_RELAXED);
    if (idx < SP_GC_REMEMBERED_MAX) sp_gc_remembered[idx] = obj;
    else { SP_ATOMIC_STORE(&sp_gc_rem_overflow, 1, __ATOMIC_RELAXED);
           SP_ATOMIC_STORE(&sp_gc_nremembered, SP_GC_REMEMBERED_MAX, __ATOMIC_RELAXED); } }
#else
  if (sp_gc_nremembered < SP_GC_REMEMBERED_MAX) sp_gc_remembered[sp_gc_nremembered++] = obj;
  else sp_gc_rem_overflow = 1;
#endif
}
/* Object-threshold retune, installed by sp_alloc.c. Running it INSIDE every
   collection (not only on the object-triggered wrapper) keeps the trigger
   tracking the live size whichever heap initiated the collect; the old
   split retunes left one threshold stale and re-triggered immediately. */
void (*sp_gc_obj_retune_hook)(size_t before) = NULL;
/* Minor sweep of one young list (under stop-the-world): free/recycle the dead,
   promote survivors into the shared old heap, accumulating survivor bytes into
   sp_gc_bytes and sp_gc_old_bytes (both pre-seeded by the caller). */
/* Counts, not bytes. The sweep's cost is per SLOT -- a header touch and a
   free -- and the mark's is per LIVE OBJECT. Sized in bytes the two are not
   comparable across programs: a cache of large strings and a churn of small
   arrays can hold the same megabytes with slot counts orders of magnitude
   apart, which is why a per-byte cost ratio measured on one workload did not
   carry to another (#4384). Counted, the coefficients are properties of this
   code rather than of a program's allocation sizes. */
size_t sp_gc_ct_swept = 0, sp_gc_ct_marked = 0;
static void sp_gc_sweep_young(sp_gc_hdr **pp){
  size_t swept=0, kept=0, promoted=0;
  while(*pp){sp_gc_hdr*h=*pp;SP_PREFETCH(h->next);swept++;if(h->marked!=sp_gc_mark_gen){*pp=h->next;if(h->recycle){h->recycle(h);}
  else{if(h->finalize)h->finalize((char*)h+sizeof(sp_gc_hdr));sp_slab_free(h);}}
  else if(sp_gc_age_survivors&&!h->aged){h->aged=1;kept+=h->size;pp=&h->next;}   /* first survival: stays young */
  else{*pp=h->next;h->next=sp_gc_old_heap;sp_gc_old_heap=h;h->old=1;sp_gc_old_bytes+=h->size;sp_gc_bytes+=h->size;promoted++;}}
  SP_GC_CTR_ADD(sp_gc_ct_swept, swept);
  sp_gc_young_kept_bytes+=kept;
  sp_gc_npromoted+=promoted;
}
#ifdef SP_THREADS
/* One worker's young list, swept BY THAT WORKER while it is parked at the
   stop-the-world barrier. Two things make this worth the barrier phase it
   needs. It is parallel -- the sweep was 93% of the stopped time and every
   other worker idled through it. And the frees go back to the arena the
   allocation came from: a single collector thread freeing eight workers'
   objects takes eight different arena locks and touches eight cold sets of
   metadata, which is why the serial sweep got MORE expensive as workers were
   added (51 ms at one worker, 188 ms at eight, for the same allocations).

   Survivors are collected into a caller-owned local list rather than pushed
   straight onto the shared old heap: that is the one part that cannot be
   concurrent, so it becomes an O(workers) splice the collector does after. */
/* The list form, which the concurrent sweep (sp_sched.c) runs beside the
   mutators on a young list detached from its worker at the barrier. What
   differs from the stop-the-world form: the survivor's `old` bit is not
   written, since the mark set it (sp_gc_mark, under the barrier), so a store
   into the survivor after the world resumed was already recorded, and the
   bit shares a word with the one the barrier writes. A pooled object IS
   pushed onto its pool here, beside the mutators popping from it: the pools
   are Treiber stacks, and the ABA a push could hand a popper needs the
   popped object to die and come back between the popper's load and its
   exchange -- a whole collection, which cannot complete while that popper
   has not parked. Chaining the dead for the collector to push at the next
   barrier instead cost the barrier more than the sweep it had shed (8.8s of
   13.3s on a server run). */
void sp_gc_sweep_list(sp_gc_hdr **pp, int conc, sp_gc_hdr **out_head, sp_gc_hdr **out_tail, size_t *out_bytes) {
  sp_gc_hdr *head = NULL, *tail = NULL;
  size_t live = 0;
  /* Counted into a LOCAL and published once. Every worker runs this at the
     same time, so incrementing the global per slot was a data race (found by
     scripts/tsan-run.sh) -- and the atomic that would fix it in place is a
     locked add per slot on one shared cache line, which is the same
     ping-pong the parallel sweep exists to avoid. */
  size_t swept = 0, kept = 0, promoted = 0;
  while (*pp) {
    sp_gc_hdr *h = *pp;
    SP_PREFETCH(h->next);
    swept++;
    if (h->marked != sp_gc_mark_gen) {
      *pp = h->next;
      if (h->recycle) h->recycle(h);
      else { if (h->finalize) h->finalize((char *)h + sizeof(sp_gc_hdr)); sp_slab_free(h); }
    }
    else if (!conc && sp_gc_age_survivors && !h->aged) {
      h->aged = 1; kept += h->size; pp = &h->next;   /* first survival: stays young */
    }
    else {
      *pp = h->next;
      h->next = head; head = h;
      if (!tail) tail = h;
      if (!conc) h->old = 1;      /* survivor: joins the old list (see sp_gc_wb) */
      live += h->size; promoted++;
    }
  }
  SP_GC_CTR_ADD(sp_gc_ct_swept, swept);
  SP_GC_CTR_ADD(sp_gc_young_kept_bytes, kept);
  SP_GC_CTR_ADD(sp_gc_npromoted, promoted);
  *out_head = head; *out_tail = tail; *out_bytes = live;
}
void sp_gc_sweep_slot(int wid, sp_gc_hdr **out_head, sp_gc_hdr **out_tail, size_t *out_bytes) {
  sp_gc_sweep_list(&sp_gc_wslot[wid].young, 0, out_head, out_tail, out_bytes);
}
/* The old list's full-cycle sweep in list form, for the concurrent driver:
   frees the unmarked and answers the bytes that stayed. The dirty bits are
   left alone (the barrier writes that word from the mutators; the collector
   clears the recorded ones under the barrier instead). */
void sp_gc_sweep_old_list(sp_gc_hdr **pp, size_t *out_live, sp_gc_hdr **out_tail) {
  size_t live = 0, swept = 0; sp_gc_hdr *tail = NULL;
  while (*pp) {
    sp_gc_hdr *h = *pp;
    SP_PREFETCH(h->next);
    swept++;
    if (h->marked != sp_gc_mark_gen) {
      *pp = h->next;
      if (h->recycle) h->recycle(h);
      else { if (h->finalize) h->finalize((char *)h + sizeof(sp_gc_hdr)); sp_slab_free(h); }
    }
    else { live += h->size; tail = h; pp = &h->next; }
  }
  SP_GC_CTR_ADD(sp_gc_ct_swept, swept);
  *out_live = live; *out_tail = tail;   /* the tail, so the reattach is a splice and not a walk */
}
/* Installed by the scheduler when it can drive the parked workers; NULL means
   nobody is parked to help and the collector sweeps every slot itself. */
void (*sp_gc_par_sweep_hook)(void) = NULL;

void sp_gc_promote_slot(sp_gc_hdr *head, sp_gc_hdr *tail, size_t bytes) {
  if (!head) return;
  tail->next = sp_gc_old_heap;
  sp_gc_old_heap = head;
  sp_gc_old_bytes += bytes;
  sp_gc_bytes += bytes;
}
sp_gc_hdr *sp_gc_old_detach(void) { sp_gc_hdr *h = sp_gc_old_heap; sp_gc_old_heap = NULL; return h; }
void sp_gc_old_attach(sp_gc_hdr *head, sp_gc_hdr *tail) {
  if (!head) return;
  if (!tail) { tail = head; while (tail->next) tail = tail->next; }
  tail->next = sp_gc_old_heap;
  sp_gc_old_heap = head;
}
#endif
/* ---- the slab's sweep: one worker's chunks, by their bitmaps ---- */
/* a dead object with a finalizer or a recycler (lib/sp_slab.c calls this for
   each): 1 when the slot is freed, 0 when the recycler kept the header
   (parked on its pool; the pool frees it itself when over the cap, and the
   slot's bits say which happened) */
static int sp_gc_die_cb(void *hp){
  sp_gc_hdr *h=(sp_gc_hdr*)hp;
  if(sp_gc_verify&&(h->size<sizeof(sp_gc_hdr)||h->size>(1u<<30)||((uintptr_t)h->recycle&&(uintptr_t)h->recycle<4096)||((uintptr_t)h->finalize&&(uintptr_t)h->finalize<4096))){
    fprintf(stderr,"*** SPINEL_GC_VERIFY: a dead slot with a finalizer bit is no object: hdr=%p size=%zu recycle=%p finalize=%p scan=%p\n",(void*)h,(size_t)h->size,(void*)h->recycle,(void*)h->finalize,(void*)h->scan);
    sp_slab_describe(h); abort();
  }
  if(h->recycle){
    /* parked before the pool sees it: another thread may pop and relive it
       the moment it is pushed, and parking after that would undo the relive.
       An over-cap header the recycler frees itself, which this thread's
       free count shows. */
    unsigned long f0=sp_slab_frees;
    h->recycle(h);   /* the sweep pinned the slot before calling (sp_slab_sweep_worker) */
    return sp_slab_frees!=f0;
  }
  if(h->finalize)h->finalize((char*)h+sizeof(sp_gc_hdr));
  return 1;
}
static void sp_gc_clear_dirty_cb(void *hp,void *arg){(void)arg;((sp_gc_hdr*)hp)->dirty=0;}
static void sp_gc_stamp_reset_cb(void *hp,void *arg){(void)arg;((sp_gc_hdr*)hp)->marked=0;}
static void sp_gc_rem_invariant_cb(void *hp,void *arg){
  sp_gc_hdr *h=(sp_gc_hdr*)hp; void *o=(char*)h+sizeof(sp_gc_hdr); int listed=0;
  for(int ri=0;ri<sp_gc_nremembered;ri++) if(sp_gc_remembered[ri]==o){listed=1;break;}
  if(!!h->dirty!=listed){
    fprintf(stderr,"spinel: GC remembered-set invariant broken: obj=%p scan=%p dirty=%d listed=%d full=%d age=%d cycle=%d\n",
            o,(void*)h->scan,(int)h->dirty,listed,*(int*)arg,sp_gc_age_survivors,sp_gc_cycle);
    fprintf(stderr,"  size=%zu old=%d marked=%u gen=%u fin=%p\n",h->size,(int)h->old,(unsigned)h->marked,(unsigned)sp_gc_mark_gen,(void*)h->finalize);
    sp_slab_describe(hp); sp_slab_history(hp);
    abort();
  }
}
static int sp_gc_sweep_full_now=0;   /* the cycle the stop-the-world sweep tasks are for */
/* bytes of headers the pools hold, summed over the sweep of one cycle and
   folded into the live total the budget is sized from (sp_gc_parked_take) */
static size_t sp_gc_parked_acc=0;
size_t sp_gc_parked_take(void){ size_t v; 
#ifdef SP_THREADS
  v=SP_ATOMIC_EXCHANGE(&sp_gc_parked_acc,0,__ATOMIC_RELAXED);
#else
  v=sp_gc_parked_acc; sp_gc_parked_acc=0;
#endif
  return v; }
void sp_gc_sweep_chunks(int wid,int full){
  sp_slab_sweep_stats st;
  sp_slab_sweep_worker(wid,full,0,sp_gc_die_cb,&st);
  SP_GC_CTR_ADD(sp_gc_ct_swept,st.swept);
#ifdef SP_THREADS
  SP_ATOMIC_FETCH_ADD(&sp_gc_parked_acc,st.parked,__ATOMIC_RELAXED);
#else
  sp_gc_parked_acc+=st.parked;
#endif
}
/* the form the stop-the-world parallel sweep (sp_sched.c) runs per slot */
void sp_gc_sweep_chunks_slot(int wid){ sp_gc_sweep_chunks(wid,sp_gc_sweep_full_now); }
static int sp_ivt_n;   /* the ivar tables of builtin values (sp_ivtbl_put, below) */
static void sp_ivt_mark(int full, void (*drain)(void));
static sp_gc_hdr **sp_gc_vg_cand; static size_t sp_gc_vg_n, sp_gc_vg_cap; static unsigned sp_gc_vg_gen;
static void sp_gc_vg_cand_cb(void *hp,void *arg){
  (void)arg; sp_gc_hdr *h=(sp_gc_hdr*)hp;
  if(!sp_gc_vg_cand||h->old||h->marked==sp_gc_vg_gen)return;
  if(sp_gc_vg_n==sp_gc_vg_cap){sp_gc_vg_cap*=2;sp_gc_vg_cand=(sp_gc_hdr**)realloc(sp_gc_vg_cand,sizeof(sp_gc_hdr*)*sp_gc_vg_cap);if(!sp_gc_vg_cand)return;}
  sp_gc_vg_cand[sp_gc_vg_n++]=h;
}
/* The generational check, out of line: it is off unless SPINEL_GC_VERIFY_GEN
   is set, and inline it added 1.8KB to the middle of the collector -- code
   the common cycle walks past on its way to the sweep. */
static unsigned sp_gc_vg_from, sp_gc_vg_to;
static void sp_gc_vg_restamp_cb(void *hp, void *arg) {
  (void)arg;
  sp_gc_hdr *h = (sp_gc_hdr *)hp;
  if (!h->old && h->marked == sp_gc_vg_from) h->marked = sp_gc_vg_to;
}
static void sp_gc_vg_restamp_all(unsigned from, unsigned to) {
  sp_gc_vg_from = from; sp_gc_vg_to = to;
  sp_slab_each_object(1,0,sp_gc_vg_restamp_cb,NULL);
#ifdef SP_THREADS
  { int w=sp_active_workers; if(w<1)w=1; if(w>SP_MAX_WORKERS)w=SP_MAX_WORKERS;
    for(int i=0;i<w;i++) for(sp_gc_hdr*h=sp_gc_wslot[i].young;h;h=h->next) sp_gc_vg_restamp_cb(h,NULL); }
#endif
}
static void sp_gc_vg_holder_cb(void *hp, void *arg) {
  (void)arg;
  sp_gc_hdr *h = (sp_gc_hdr *)hp;
  if (h->dirty || h->pinned || !h->scan) return;
  sp_gc_verify_probe_hit=0; sp_gc_verify_probe=sp_gc_mark_gen; sp_gc_verify_probe_on=1; sp_gc_mark_special_sync();
  h->scan((char*)h+sizeof(sp_gc_hdr));
  sp_gc_verify_probe_on=0; sp_gc_mark_special_sync();
  if(sp_gc_verify_probe_hit) fprintf(stderr,"spinel:   slab holder scan=%p size=%zu\n",(void*)h->scan,h->size);
}
static SP_NOINLINE void sp_gc_verify_gen_run(void) {
    /* Snapshot the young objects the minor did NOT reach, then mark whole-heap
       and see which of them the full mark does: each one is held only through
       an old object the barrier failed to record. Without the snapshot the
       full mark's own stamps make the two indistinguishable. */
    unsigned minor_gen = sp_gc_mark_gen;
    size_t cap = 4096, n = 0;
    sp_gc_hdr **cand = (sp_gc_hdr **)malloc(sizeof(sp_gc_hdr *) * cap);
    if (cand) {
      /* the slab's young objects first, then the lists' */
      sp_gc_vg_cand=cand; sp_gc_vg_n=0; sp_gc_vg_cap=cap; sp_gc_vg_gen=minor_gen;
      sp_slab_each_object(1,0,sp_gc_vg_cand_cb,NULL);
      cand=sp_gc_vg_cand; n=sp_gc_vg_n; cap=sp_gc_vg_cap;
#ifdef SP_THREADS
      { int w=sp_active_workers; if(w<1)w=1; if(w>SP_MAX_WORKERS)w=SP_MAX_WORKERS;
        for(int i=0;i<w;i++)
          for(sp_gc_hdr*h=sp_gc_wslot[i].young;h;h=h->next)
            if(!h->old && h->marked!=minor_gen){
              if(n==cap){cap*=2;cand=(sp_gc_hdr**)realloc(cand,sizeof(sp_gc_hdr*)*cap);if(!cand)break;}
              cand[n++]=h; } }
#else
      for(sp_gc_hdr*h=sp_gc_heap;h;h=h->next)
        if(!h->old && h->marked!=minor_gen){
          if(n==cap){cap*=2;cand=(sp_gc_hdr**)realloc(cand,sizeof(sp_gc_hdr*)*cap);if(!cand)break;}
          cand[n++]=h; }
#endif
    }
    sp_gc_mark_gen = (sp_gc_mark_gen + 1) & 0x7ffffffu;
    if(!sp_gc_mark_gen) sp_gc_mark_gen = 1;
    sp_gc_mark_all();
    /* The sweep that follows uses THIS mark, so it has to keep everything the
       minor's would have kept, or the check changes what the program sees. A
       minor takes every recorded holder as a root -- a dead old object on the
       set still keeps its young referents alive until a full cycle -- and the
       whole-heap walk above does not. With survivors now aged rather than
       promoted, a referent the precise walk dropped stayed reachable from its
       (dead, still recorded) holder, which the next minor walked into freed
       memory. Walking the set here keeps the two marks equivalent; it hides
       no miss, since a candidate reached through a RECORDED holder was reached
       by the minor and is not a candidate. */
    for(int ri=0;ri<sp_gc_nremembered;ri++){
      sp_gc_hdr *rh=(sp_gc_hdr*)sp_gc_remembered[ri]-1;
      if(rh->scan) rh->scan(sp_gc_remembered[ri]);
    }
    for(int pi=0;pi<sp_gc_npinned;pi++){
      sp_gc_hdr *ph=(sp_gc_hdr*)sp_gc_pinned[pi]-1;
      if(ph->scan) ph->scan(sp_gc_pinned[pi]);
    }
    sp_gc_mark_drain();
    /* the sweep keeps what this mark reached: the ivar tables too */
    if (sp_ivt_n) sp_ivt_mark(0, sp_gc_mark_drain);
    size_t leaked = 0;
    for(size_t i=0;cand&&i<n;i++) if(cand[i]->marked==sp_gc_mark_gen) leaked++;
    if(leaked){
      fprintf(stderr,"spinel: GC generational check: %zu young object(s) reachable only "
                     "through an old one the barrier did not record\n", leaked);
      /* Name the holders: an old object reaching one of the LEAKED objects is
         where the missing barrier is, and its scan function names the type.

         The probe has to test membership of the leaked set, not "young and
         marked". Every live young object carries the full mark's stamp by the
         time this runs, so the looser test named every old object that holds
         any young one at all -- which, in a program whose long-lived objects
         point at fresh ones, is all of them, on every collection. The count
         above was always right; the names were noise. */
      /* Leave the full mark's stamp on the leaked objects ALONE and take it
         off every other young one, so the probe's "young and stamped" test
         means "leaked" for the duration. A spare bit cannot do this: marked is
         a wrapping generation counter that takes every value in its range. */
      unsigned other = sp_gc_mark_gen ^ 1u;
      char *leaked_flag = (char *)calloc(n ? n : 1, 1);
      for(size_t i=0;i<n;i++) leaked_flag[i] = (cand[i]->marked==sp_gc_mark_gen);
#ifndef SP_THREADS
      for(sp_gc_hdr*h=sp_gc_heap;h;h=h->next) if(h->marked==sp_gc_mark_gen) h->marked=other;
#else
      sp_gc_vg_restamp_all(sp_gc_mark_gen, other);
#endif
      for(size_t i=0;i<n;i++) if(leaked_flag[i]) cand[i]->marked = sp_gc_mark_gen;
      for(sp_gc_hdr*h=sp_gc_old_heap;h;h=h->next){
        if(h->dirty||!h->scan) continue;
        sp_gc_verify_probe_hit=0; sp_gc_verify_probe=sp_gc_mark_gen; sp_gc_verify_probe_on=1; sp_gc_mark_special_sync();
        h->scan((char*)h+sizeof(sp_gc_hdr));
        sp_gc_verify_probe_on=0; sp_gc_mark_special_sync();
        if(sp_gc_verify_probe_hit) fprintf(stderr,"spinel:   holder scan=%p\n",(void*)h->scan);
      }
      sp_slab_each_object(0,1,sp_gc_vg_holder_cb,NULL);
#ifndef SP_THREADS
      for(sp_gc_hdr*h=sp_gc_heap;h;h=h->next) if(h->marked==other) h->marked=sp_gc_mark_gen;
#else
      sp_gc_vg_restamp_all(other, sp_gc_mark_gen);
#endif
      free(leaked_flag);
      sp_gc_verify_gen_fail = 1;
    }
    free(cand);
}

/* Phase accounting (SPINEL_GC_PHASES=1). sp_gc_stat_seconds says how much time
   a collection cost; it never said which part of one, so "GC is half of wall"
   gave no way to choose between the mark and the sweep. Each figure below had
   been measured by patching this file by hand, more than once; this keeps the
   measurement instead of redoing it.

   The remembered-set clear gets a bucket of its own rather than being folded
   into a sweep, and earned it: the threaded clear used to walk the WHOLE old
   heap on every non-full cycle, O(live) per collection, and nothing attributed
   it -- 5.7s of 13.1s of collector time on a server workload, invisible in the
   total. That is what this found, and #4380 then removed; it reads ~0 now. */
double sp_gc_ph_wait_top = 0;   /* joining the previous sweep at the top of the collection */
double sp_gc_ph_park_sweeping = 0; unsigned long long sp_gc_ph_park_sweeping_n = 0;   /* the park wait spent while an owner sweep of the previous cycle was still running (sp_sched.c) */
double sp_gc_ph_mark = 0, sp_gc_ph_oldsweep = 0, sp_gc_ph_slotsweep = 0,
       sp_gc_ph_rembclear = 0, sp_gc_ph_trim = 0;
double sp_gc_ph_slot_max = 0, sp_gc_ph_task_sum = 0, sp_gc_ph_task_obj = 0;   /* filled by the threaded sweep driver */
unsigned long long sp_gc_ph_mk_helpers = 0, sp_gc_ph_mk_drains = 0;
double sp_gc_ph_conc_wait = 0, sp_gc_ph_conc_wall = 0, sp_gc_ph_barrier = 0, sp_gc_ph_park = 0, sp_gc_ph_apply_obj = 0, sp_gc_ph_apply_release = 0; unsigned long long sp_gc_ph_conc_waits = 0;   /* joining the previous sweep under the barrier */
double sp_gc_ph_mk_roots = 0, sp_gc_ph_mk_fibers = 0,
       sp_gc_ph_mk_globals = 0, sp_gc_ph_mk_scan = 0;
#ifndef SP_NO_GC_PHASES
int sp_gc_ph_on = 0;
#endif
unsigned long long sp_gc_stat_collections=0;
unsigned long long sp_gc_stat_fulls=0;
double sp_gc_stat_seconds=0;
static double sp_gc_stat_now(void){
#if defined(CLOCK_MONOTONIC) && !defined(SP_NO_GC_PHASES)
  struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts);
  return (double)ts.tv_sec+(double)ts.tv_nsec*1e-9;
#else
  return 0.0;
#endif
}
/* Close the phase that ended here. Off by default, so a build that does not ask
   for the breakdown pays one not-taken branch per boundary, against a
   collection measured in microseconds. */
#define SP_GC_PH(bucket) \
  do { if (sp_gc_ph_on) { double _t = sp_gc_stat_now(); (bucket) += _t - ph_t; ph_t = _t; } } while (0)


/* What malloc still holds is container buffers; the objects and strings
   are the slab's. A trim is still a 60 ms walk of every arena on a
   32-worker box, so once a second is the cadence (SPINEL_GC_TRIM_SEC). */
unsigned long long sp_gc_ph_trim_req = 0, sp_gc_ph_trim_inline = 0; double sp_gc_ph_trim_inline_t = 0;
static void sp_gc_trim_request(void){
#ifdef SP_NO_GC_PHASES
  /* MCU builds: no clock to pace it by, and nothing for malloc_trim to hand
     back to an OS. */
  return;
#endif
  static double last_trim=0, trim_every=-1;
  if(trim_every<0){ const char*e=getenv("SPINEL_GC_TRIM_SEC"); trim_every=(e&&*e)?atof(e):1.0; }
  double now=sp_gc_stat_now();
  if(trim_every>0&&now-last_trim>=trim_every){
    last_trim=now;
    if (sp_gc_ph_on) sp_gc_ph_trim_req++;
#ifdef SP_THREADS
    /* Not here: a trim walks every arena, 60 ms on a 32-worker box, and
       under stop-the-world that was the longest pause the server had (p99
       147 ms against 105 without it). The trimmer thread (sp_sched.c) does
       it beside the running program, where a mutator that lands on the
       arena being walked waits a few milliseconds for that arena alone. */
    if (sp_gc_trimmer_on) SP_ATOMIC_STORE(&sp_gc_trim_wanted, 1, __ATOMIC_RELEASE);
    else { double t0 = sp_gc_ph_on ? sp_gc_stat_now() : 0; malloc_trim(0); if (sp_gc_ph_on) { sp_gc_ph_trim_inline++; sp_gc_ph_trim_inline_t += sp_gc_stat_now() - t0; } }   /* no worker pool yet, so no trimmer: a single-threaded program on the mt archive */
#else
    malloc_trim(0);
#endif
  }
}
/* ---- ObjectSpace.define_finalizer ----
 * A finalizer is a Ruby callable run after its object dies. The callable is
 * kept (and marked) on the Ruby side, in ObjectSpace's table, under an index;
 * this registry holds only the object's identity and that index, and so does
 * not keep the object alive. After a cycle's mark, an entry whose object the
 * cycle will free moves to the pending list, and the pending finalizers run
 * at the program's next safe point (SP_FIN_POLL in sp_gc.h) -- never inside
 * the collection, nor inside the allocation that set it off -- through the
 * runner the Ruby side installed. What is still registered at exit runs then, as in
 * CRuby. A threaded build guards the lists with a lock (never held across a
 * callback); the mark-time scan runs with the world stopped, and no mutator
 * stops inside a locked region, which allocates nothing. */
typedef struct { void *obj; int tag; uint64_t bits; sp_int idx; } sp_fin_ent;
static sp_fin_ent *sp_fin_tab; static int sp_fin_n, sp_fin_cap;
static sp_int *sp_fin_pend; static int sp_fin_pn, sp_fin_pcap;
static void (*sp_fin_runner)(int64_t);
volatile int sp_fin_pending_flag;   /* sp_gc.h: SP_FIN_POLL */
static int sp_fin_running, sp_fin_exit_armed;
#ifdef SP_THREADS
static pthread_mutex_t sp_fin_lock = PTHREAD_MUTEX_INITIALIZER;
#define SP_FIN_LOCK() sp_mutex_rt_lock(&sp_fin_lock)
#define SP_FIN_UNLOCK() sp_mutex_rt_unlock(&sp_fin_lock)
#else
#define SP_FIN_LOCK() ((void)0)
#define SP_FIN_UNLOCK() ((void)0)
#endif

static void sp_fin_push_pending(sp_int idx) {
  if (sp_fin_pn == sp_fin_pcap) {
    sp_fin_pcap = sp_fin_pcap ? sp_fin_pcap * 2 : 16;
    sp_fin_pend = realloc(sp_fin_pend, sizeof(sp_int) * (size_t)sp_fin_pcap);
    if (!sp_fin_pend) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  }
  sp_fin_pend[sp_fin_pn++] = idx;
  SP_ATOMIC_STORE(&sp_fin_pending_flag, 1, __ATOMIC_RELAXED);
}

void sp_fin_run_pending(void) {
  SP_FIN_LOCK();
  if (sp_fin_running || !sp_fin_runner || sp_fin_pn == 0) { SP_FIN_UNLOCK(); return; }
  sp_fin_running = 1;
  /* in the order the objects were registered, as CRuby runs them; a
     finalizer that frees more (or registers more) lands in the next batch */
  while (sp_fin_pn > 0) {
    int n = sp_fin_pn;
    sp_int *batch = malloc(sizeof(sp_int) * (size_t)n);
    if (!batch) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    memcpy(batch, sp_fin_pend, sizeof(sp_int) * (size_t)n);
    sp_fin_pn = 0;
    SP_ATOMIC_STORE(&sp_fin_pending_flag, 0, __ATOMIC_RELAXED);
    SP_FIN_UNLOCK();
    for (int i = 0; i < n; i++) sp_fin_runner((int64_t)batch[i]);
    free(batch);
    SP_FIN_LOCK();
  }
  sp_fin_running = 0;
  SP_FIN_UNLOCK();
}

static void sp_fin_at_exit(void) {
  SP_FIN_LOCK();
  for (int i = 0; i < sp_fin_n; i++) sp_fin_push_pending(sp_fin_tab[i].idx);
  sp_fin_n = 0;
  SP_FIN_UNLOCK();
  sp_fin_run_pending();
}

/* The program is ending: run what is still registered. Called where the
   program ends in Ruby terms (main's return, exit, an uncaught raise) --
   before the C exit handlers run, which is where a library's own teardown
   happens. The atexit registration is only the fallback for a path that
   leaves some other way. */
void sp_fin_run_exit(void) {
  if (sp_fin_n || sp_fin_pn) sp_fin_at_exit();
}

void sp_fin_set_runner(void (*f)(int64_t)) {
  sp_fin_runner = f;
  if (!sp_fin_exit_armed) { sp_fin_exit_armed = 1; atexit(sp_fin_at_exit); }
}

/* An object with a collector header is watched by address; any other value
   (an immediate or a borrowed byte view) is matched by its bits and
   keeps its finalizer until exit, which is when its storage goes too. */
static void sp_fin_ident(sp_RbVal obj, void **p, int *tag, uint64_t *bits) {
  int header = obj.tag == SP_TAG_OBJ && obj.cls_id != SP_BUILTIN_FOREIGN_PTR && obj.cls_id != SP_BUILTIN_REGEX &&
               obj.cls_id != SP_BUILTIN_ARGF && obj.cls_id != SP_BUILTIN_ENV;   /* (as sp_mark_rbval has it) */
  *p = header ? obj.v.p : NULL;
  *tag = (int)obj.tag;
  *bits = 0;
  memcpy(bits, &obj.v, sizeof obj.v < sizeof *bits ? sizeof obj.v : sizeof *bits);
}

void sp_fin_register(sp_RbVal obj, sp_int idx) {
  void *p; int tag; uint64_t bits;
  sp_fin_ident(obj, &p, &tag, &bits);
  SP_FIN_LOCK();
  if (sp_fin_n == sp_fin_cap) {
    sp_fin_cap = sp_fin_cap ? sp_fin_cap * 2 : 16;
    sp_fin_tab = realloc(sp_fin_tab, sizeof(sp_fin_ent) * (size_t)sp_fin_cap);
    if (!sp_fin_tab) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  }
  sp_fin_tab[sp_fin_n].obj = p;
  sp_fin_tab[sp_fin_n].tag = tag;
  sp_fin_tab[sp_fin_n].bits = bits;
  sp_fin_tab[sp_fin_n].idx = idx;
  sp_fin_n++;
  SP_FIN_UNLOCK();
}

/* Drops one registration of `obj` and answers its index (the Ruby side then
   releases the callable), or -1 when none is left. */
sp_int sp_fin_unregister_one(sp_RbVal obj) {
  void *p; int tag; uint64_t bits;
  sp_fin_ident(obj, &p, &tag, &bits);
  sp_int r = -1;
  SP_FIN_LOCK();
  for (int i = 0; i < sp_fin_n; i++) {
    sp_fin_ent *e = &sp_fin_tab[i];
    if (p ? e->obj == p : (!e->obj && e->tag == tag && e->bits == bits)) {
      r = e->idx;
      memmove(e, e + 1, sizeof(sp_fin_ent) * (size_t)(sp_fin_n - i - 1));
      sp_fin_n--;
      break;
    }
  }
  SP_FIN_UNLOCK();
  return r;
}

/* After the mark, before any sweep: which watched objects does this cycle
   free? A full cycle frees anything unmarked; a minor one only the young. */
static int sp_ivt_key_live(const void *obj, int full);   /* below */
static void sp_fin_after_mark(int full) {
  int keep = 0;
  for (int i = 0; i < sp_fin_n; i++) {
    void *p = sp_fin_tab[i].obj;
    int live = !p || sp_ivt_key_live(p, full);   /* (the main thread and its first Fiber are static) */
    if (live) sp_fin_tab[keep++] = sp_fin_tab[i];
    else sp_fin_push_pending(sp_fin_tab[i].idx);
  }
  sp_fin_n = keep;
}

/* ---- the ivar tables of builtin values ----
 * CRuby keeps an ivar of an Array, a Hash or a Random in a table keyed by
 * the object, which does not keep the object alive. This is that table: a
 * dense array of (object, ivar table) entries and an open-addressing index
 * into it, both malloc'd. An ivar table is an ordinary GC object, made and
 * written by the TU (sp_bivar_set). After the mark, the tables of the
 * objects the cycle keeps are marked, again until nothing new is reached
 * (a table can hold another keyed object); then, with the marks final, the
 * entries of objects the cycle frees are dropped, where the finalizer
 * registry drops its own. The lock is the finalizer registry's rule: never
 * held across an allocation, so no collection stops a mutator inside it. */
/* (hid, in a runtime built for C extensions: the table of the names an
   extension sets without the @, which no Ruby code reads; sp_ivtbl_hidden_put)
   (ext: the module a Hash or an Array is extended with, 0 for none; sp_ivtbl_ext_put) */
#ifdef SP_CEXT
typedef struct { const void *obj; void *tbl; void *hid; int ext; } sp_ivt_ent;
#else
typedef struct { const void *obj; void *tbl; int ext; } sp_ivt_ent;
#endif
static sp_ivt_ent *sp_ivt; static int sp_ivt_cap;   /* and sp_ivt_n, declared above sp_gc_verify_gen_run */
static int *sp_ivt_ix; static int sp_ivt_icap;   /* entry index + 1; 0 empty; icap a power of two */
#ifdef SP_THREADS
static pthread_mutex_t sp_ivt_lock = PTHREAD_MUTEX_INITIALIZER;
/* Room for the frames under it, as sp_ivtbl_tables_lock has below: a stack
   that runs out does so here, before the lock is held. A holder of the
   tables' lock (SP_IVT_HELD) has that room already. */
#define SP_IVT_HELD 0x10000
static SP_NOINLINE SP_NO_CANARY void sp_ivt_room(void) {
  char room[1024];
  __asm__ volatile("" : : "r"(room) : "memory");
  *(volatile char *)room = 0;
}
#define SP_IVT_LOCK() do { if (sp_sig_fault_unsafe < SP_IVT_HELD) sp_ivt_room(); sp_mutex_rt_lock(&sp_ivt_lock); } while (0)
#define SP_IVT_UNLOCK() sp_mutex_rt_unlock(&sp_ivt_lock)
extern int (*sp_stack_headroom_low_fn)(void);   /* lib/sp_slab.c, set by sp_fiber_fault_arm */
extern void (*sp_stack_too_deep_fn)(void);
#define SP_IVT_STACK_LOW() SP_UNLIKELY(sp_stack_headroom_low_fn && sp_stack_headroom_low_fn())
#else
#define SP_IVT_LOCK() ((void)0)
#define SP_IVT_UNLOCK() ((void)0)
#endif

static size_t sp_ivt_hash(const void *p) {
  uint64_t x = (uint64_t)(uintptr_t)p;
  x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33;
  return (size_t)x;
}
/* the index slot holding obj's entry, or the empty slot where it would go */
static int sp_ivt_slot(const void *obj) {
  size_t m = (size_t)sp_ivt_icap - 1, i = sp_ivt_hash(obj) & m;
  while (sp_ivt_ix[i] && sp_ivt[sp_ivt_ix[i] - 1].obj != obj) i = (i + 1) & m;
  return (int)i;
}
static void sp_ivt_reindex(int icap) {
  free(sp_ivt_ix);
  sp_ivt_ix = (int *)calloc((size_t)icap, sizeof(int));
  if (!sp_ivt_ix) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  sp_ivt_icap = icap;
  for (int e = 0; e < sp_ivt_n; e++) sp_ivt_ix[sp_ivt_slot(sp_ivt[e].obj)] = e + 1;
}

const char *(*sp_ivtbl_inspect_fn)(void *tbl) = NULL;
int64_t (*sp_bivar_nstatic_fn)(const void *p, int cls_id) = NULL;

/* One lock for the contents of every table (sp_ivtbl_tables_lock): the
   registry's own lock above covers which object has which table, and a
   table is a plain Hash, so two threads setting two names on one object
   lost one of them or left a slot of its order half written (#12254).
   A holder allocates (the Hash grows), so a waiter is out of the world
   while it waits: a collection the holder starts does not wait for it.
   Nothing that runs the program's code holds it. */
#ifdef SP_THREADS
static pthread_mutex_t sp_ivt_tables_mu = PTHREAD_MUTEX_INITIALIZER;
extern void sp_native_enter(void);
extern void sp_native_leave(void);
/* A stack that runs out raises by a jump, which would leave the lock held.
   A holder's frames that do not allocate are smaller than the room here, so
   an overflow comes in the call that takes the lock. What allocates raises
   from a call (sp_stack_too_deep, sp_raise_cls), and the raise gives the
   lock up: a holder is known by SP_IVT_HELD in its sp_sig_fault_unsafe. */
SP_NO_CANARY void sp_ivtbl_tables_lock(void) {
  char room[3072];
  __asm__ volatile("" : : "r"(room) : "memory");   /* (keeps the room in the frame) */
  *(volatile char *)room = 0;   /* (its far end: a stack without the room faults here, less than a page past the frames above) */
  if (pthread_mutex_trylock(&sp_ivt_tables_mu) == 0) { sp_sig_fault_unsafe += SP_IVT_HELD; return; }
  if (SP_IVT_STACK_LOW()) sp_stack_too_deep_fn();   /* (a wait has frames of its own) */
  sp_native_enter();
  sp_mutex_rt_lock(&sp_ivt_tables_mu);
  sp_native_leave();
  sp_sig_fault_unsafe += SP_IVT_HELD - 1;
}
void sp_ivtbl_tables_unlock(void) { pthread_mutex_unlock(&sp_ivt_tables_mu); sp_sig_fault_unsafe -= SP_IVT_HELD; }
void sp_ivtbl_tables_abandon(void) { if (sp_sig_fault_unsafe >= SP_IVT_HELD) sp_ivtbl_tables_unlock(); }
#else
void sp_ivtbl_tables_lock(void) {}
void sp_ivtbl_tables_unlock(void) {}
#endif

void *sp_ivtbl_get(const void *obj) {
  void *t = NULL;
  SP_IVT_LOCK();
  if (sp_ivt_n && obj) { int s = sp_ivt_slot(obj); if (sp_ivt_ix[s]) t = sp_ivt[sp_ivt_ix[s] - 1].tbl; }
  SP_IVT_UNLOCK();
  return t;
}

/* the entry of obj, made when it has none (under the lock) */
static sp_ivt_ent *sp_ivt_entry(const void *obj) {
  if (sp_ivt_icap && sp_ivt_n) {
    int s = sp_ivt_slot(obj);
    if (sp_ivt_ix[s]) return &sp_ivt[sp_ivt_ix[s] - 1];
  }
#ifdef SP_THREADS
  /* (raised ahead of the malloc of a growth, with the lock given up) */
  if ((sp_ivt_n == sp_ivt_cap || (size_t)(sp_ivt_n + 1) * 2 > (size_t)sp_ivt_icap) && SP_IVT_STACK_LOW()) {
    SP_IVT_UNLOCK();
    sp_stack_too_deep_fn();
  }
#endif
  if (sp_ivt_n == sp_ivt_cap) {
    sp_ivt_cap = sp_ivt_cap ? sp_ivt_cap * 2 : 16;
    sp_ivt = (sp_ivt_ent *)realloc(sp_ivt, sizeof(sp_ivt_ent) * (size_t)sp_ivt_cap);
    if (!sp_ivt) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  }
  memset(&sp_ivt[sp_ivt_n], 0, sizeof(sp_ivt_ent));
  sp_ivt[sp_ivt_n].obj = obj; sp_ivt_n++;
  if ((size_t)sp_ivt_n * 2 > (size_t)sp_ivt_icap) sp_ivt_reindex(sp_ivt_icap ? sp_ivt_icap * 2 : 32);
  else sp_ivt_ix[sp_ivt_slot(obj)] = sp_ivt_n;
  return &sp_ivt[sp_ivt_n - 1];
}

void sp_ivtbl_put(const void *obj, void *tbl) {
  if (!obj) return;
  SP_IVT_LOCK();
  sp_ivt_entry(obj)->tbl = tbl;
  SP_IVT_UNLOCK();
}

int sp_ivtbl_ext_get(const void *obj) {
  int ext = 0;
  SP_IVT_LOCK();
  if (sp_ivt_n && obj) { int s = sp_ivt_slot(obj); if (sp_ivt_ix[s]) ext = sp_ivt[sp_ivt_ix[s] - 1].ext; }
  SP_IVT_UNLOCK();
  return ext;
}

void sp_ivtbl_ext_put(const void *obj, int ext) {
  if (!obj) return;
  SP_IVT_LOCK();
  sp_ivt_entry(obj)->ext = ext;
  SP_IVT_UNLOCK();
}

#ifdef SP_CEXT
void *sp_ivtbl_hidden_get(const void *obj) {
  void *t = NULL;
  SP_IVT_LOCK();
  if (sp_ivt_n && obj) { int s = sp_ivt_slot(obj); if (sp_ivt_ix[s]) t = sp_ivt[sp_ivt_ix[s] - 1].hid; }
  SP_IVT_UNLOCK();
  return t;
}

void sp_ivtbl_hidden_put(const void *obj, void *tbl) {
  if (!obj) return;
  SP_IVT_LOCK();
  sp_ivt_entry(obj)->hid = tbl;
  SP_IVT_UNLOCK();
}
#endif

/* Whether this cycle keeps obj: the finalizer registry's test. A value with
   one of the markers sp_gc_mark passes over (a static or a non-heap object)
   is never freed, so it always lives, and so does an unaligned key, which
   names a class rather than an object. */
static int sp_ivt_key_live(const void *obj, int full) {
  if ((uintptr_t)obj & 7) return 1;   /* a class's key (sp_bivar_key): no object behind it */
  unsigned char pm = ((const unsigned char *)obj)[-1];
  if (pm == SP_STR_MARKER_STATIC || pm == SP_STR_MARKER_PAYLOAD || pm == SP_STR_MARKER_RETIRED || pm == SP_STR_MARKER_FROZEN || pm == SP_STR_MARKER_STATIC_HDR) return 1;
  const sp_gc_hdr *h = (const sp_gc_hdr *)obj - 1;
  if (sp_gc_hdr_is_static(h)) return 1;   /* a static literal: never stamped, never freed */
  return full ? h->marked == sp_gc_mark_gen : (h->old || h->marked == sp_gc_mark_gen);
}

/* After the mark's drain: the tables of the live objects, as ephemerons. */
static void sp_ivt_mark(int full, void (*drain)(void)) {
  if (!sp_ivt_n) return;
  unsigned char stack_done[256];
  unsigned char *done;
  if (sp_ivt_n <= (int)sizeof(stack_done)) {
    memset(stack_done, 0, (size_t)sp_ivt_n);
    done = stack_done;
  } else {
    done = (unsigned char *)calloc((size_t)sp_ivt_n, 1);
    if (!done) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  }
  for (int more = 1; more; ) {
    more = 0;
    for (int e = 0; e < sp_ivt_n; e++)
      if (!done[e] && sp_ivt_key_live(sp_ivt[e].obj, full)) {
        done[e] = 1; more = 1;
        if (sp_ivt[e].tbl) sp_gc_mark(sp_ivt[e].tbl);
#ifdef SP_CEXT
        if (sp_ivt[e].hid) sp_gc_mark(sp_ivt[e].hid);
#endif
      }
    if (more) drain();
  }
  if (done != stack_done) free(done);
}

/* With the marks final, before any sweep: the entries of the objects this
   cycle frees go. */
static void sp_ivt_after_mark(int full) {
  int keep = 0;
  for (int e = 0; e < sp_ivt_n; e++)
    if (sp_ivt_key_live(sp_ivt[e].obj, full)) sp_ivt[keep++] = sp_ivt[e];
  if (keep != sp_ivt_n) { sp_ivt_n = keep; sp_ivt_reindex(sp_ivt_icap); }
}
static void sp_ivt_drain(void) { sp_gc_mark_drain_all(); sp_gc_mkl_fold(); }

/* The outside payloads a String's growth moved (sp_fd_grow, lib/sp_string.h).
   A view of the old bytes may still be held -- a temp a frame roots, a Hash
   key, a box -- and the mark reads the payload's owner link through it, so
   freeing it at the move sent a later mark into freed (or unmapped) memory.
   Each is kept, marked 0xf9, until a full cycle's mark reaches no view of it:
   the mark stamps the payload with its cycle (sp_gc_mark), and the full
   cycle frees every one it did not stamp. A minor cycle frees none, as its
   mark does not walk the old objects a view may sit in. */
/* One list per OS worker, which only that worker appends to, so a growth
   takes no lock (a shared one under contention cost bm_threaded_render a
   fifth more instructions); the collector reads them all with the world
   stopped. */
typedef struct { char **v; size_t *sz; int n, cap; char _pad[64 - sizeof(char **) - sizeof(size_t *) - 2 * sizeof(int)]; } sp_fd_retired_t;
#ifdef SP_THREADS
static sp_fd_retired_t sp_fd_retired[SP_MAX_WORKERS];
#define SP_FD_RETIRED_MINE (&sp_fd_retired[sp_worker_id])
#define SP_FD_RETIRED_LISTS SP_MAX_WORKERS
#else
static sp_fd_retired_t sp_fd_retired[1];
#define SP_FD_RETIRED_MINE (&sp_fd_retired[0])
#define SP_FD_RETIRED_LISTS 1
#endif
static int sp_fd_nretired;   /* any list non-empty since the last full sweep */
/* The bytes the lists hold. Past a budget a full cycle is due: no minor one
   frees a retired block, and the growth that made it moved the live count by
   the difference alone (sp_fd_grow), so the blocks of a String grown and
   dropped once per request piled up to the next scheduled full cycle,
   gigabytes at a large live heap. The count is pushed past the trigger once,
   so the cycle comes where nothing else allocates too.
   The budget is twice what the old generation held live at the last full
   cycle (a full cycle's cost grows with what it marks), and at least
   SP_FD_RETIRED_BUDGET or the object heap's trigger, whichever is smaller.
   The floor was SP_FD_RETIRED_BUDGET alone: a program with a few MB live,
   building each page by appending, held 16 MB of retired blocks on top of its
   trigger between two full cycles, uncounted, and on a heap that small a
   full cycle costs little more than a minor one. A larger heap keeps the
   budget it had. */
#define SP_FD_RETIRED_BUDGET ((size_t)16 << 20)
static size_t sp_fd_retired_bytes;
static int sp_fd_retired_kicked;
size_t sp_fd_retired_held(void) { return SP_GC_CTR_GET(sp_fd_retired_bytes); }
void sp_fd_retire(char *base, size_t bytes) {
  sp_str_hdr *fh = (sp_str_hdr *)base;
  sp_str_hash_word_store(fh, 0);
#ifdef SP_THREADS
  SP_ATOMIC_STORE(&base[sizeof(sp_str_hdr)], (char)SP_STR_MARKER_RETIRED, __ATOMIC_RELEASE);
#else
  base[sizeof(sp_str_hdr)] = (char)SP_STR_MARKER_RETIRED;
#endif
#ifndef SP_GC_NONE   /* (--gc=none: no sweep frees it, so no list holds it; #10699) */
  sp_fd_retired_t *r = SP_FD_RETIRED_MINE;
  if (r->n == r->cap) {
    int nc = r->cap ? r->cap * 2 : 64;
    char **nv = (char **)realloc(r->v, sizeof(char *) * (size_t)nc);
    size_t *ns = (size_t *)realloc(r->sz, sizeof(size_t) * (size_t)nc);
    if (!nv || !ns) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    r->v = nv; r->sz = ns; r->cap = nc;
  }
  r->sz[r->n] = bytes;
  r->v[r->n++] = base;
  if (!sp_fd_nretired) sp_fd_nretired = 1;
  SP_GC_CTR_ADD(sp_fd_retired_bytes, bytes);
  size_t total = SP_GC_CTR_GET(sp_fd_retired_bytes);
  size_t trigger = SP_GC_CTR_GET(sp_gc_threshold);
  size_t floor = trigger < SP_FD_RETIRED_BUDGET ? trigger : SP_FD_RETIRED_BUDGET;
  size_t budget = 2 * sp_gc_old_live > floor ? 2 * sp_gc_old_live : floor;
  /* (workers retire at once: one of them takes the latch and adds the bytes) */
  if (total > budget && !SP_ATOMIC_LOAD(&sp_fd_retired_kicked, __ATOMIC_RELAXED) &&
      !SP_ATOMIC_EXCHANGE(&sp_fd_retired_kicked, 1, __ATOMIC_RELAXED)) {
    sp_gc_full_next = 1;
    sp_gc_bytes_add(total);
  }
#else
  (void)bytes;
#endif
}
static void sp_fd_retired_sweep(void) {
  for (int w = 0; w < SP_FD_RETIRED_LISTS; w++) {
    sp_fd_retired_t *r = &sp_fd_retired[w];
    int keep = 0;
    for (int i = 0; i < r->n; i++) {
      sp_str_hdr *fh = (sp_str_hdr *)r->v[i];
      if (fh->hash == (uint64_t)sp_gc_mark_gen) { r->sz[keep] = r->sz[i]; r->v[keep++] = r->v[i]; }
#ifdef SP_BIG_MAP_MIN
      else if (r->sz[i] < SP_BIG_MAP_MIN || !sp_big_unmap(r->v[i])) free(r->v[i]);   /* (sp_fd_free) */
#else
      else free(r->v[i]);
#endif
    }
    r->n = keep;
    /* (a burst doubled the list; give the room back once it is mostly empty) */
    if (r->cap > 64 && r->n < r->cap / 4) {
      int nc = r->n * 2 > 64 ? r->n * 2 : 64;
      char **nv = (char **)realloc(r->v, sizeof(char *) * (size_t)nc);
      if (nv) r->v = nv;
      size_t *ns = (size_t *)realloc(r->sz, sizeof(size_t) * (size_t)nc);
      if (ns) r->sz = ns;
      r->cap = nc;   /* (a shrink that fails leaves the larger block: room for nc either way) */
    }
  }
  /* (what a view still reaches is kept, and counts toward the next budget) */
  size_t held = 0;
  for (int w = 0; w < SP_FD_RETIRED_LISTS; w++)
    for (int i = 0; i < sp_fd_retired[w].n; i++) held += sp_fd_retired[w].sz[i];
  SP_GC_CTR_SET(sp_fd_retired_bytes, held);
  SP_ATOMIC_STORE(&sp_fd_retired_kicked, 0, __ATOMIC_RELAXED);
  sp_fd_nretired = 0;
  for (int w = 0; w < SP_FD_RETIRED_LISTS && !sp_fd_nretired; w++) sp_fd_nretired = sp_fd_retired[w].n > 0;
}

static void sp_gc_collect_body(void);
void sp_gc_collect(void){
  sp_sig_fault_unsafe++;
  sp_gc_collect_body();
  sp_sig_fault_unsafe--;
}
static void sp_gc_collect_body(void){
  /* The previous cycle's sweep may still be running beside the mutators:
     finish it before anything here walks a list or reads a live total. */
  double ph_top0 = sp_gc_ph_on ? sp_gc_stat_now() : 0;
  if(sp_gc_conc_wait_hook) sp_gc_conc_wait_hook();
  /* the slab's workers hold slots claimed ahead of use: unclaimed before
     anything here reads the young bits (they would name garbage) */
  sp_slab_runs_release();
  sp_slab_quarantine_trim();
  size_t ob_before = sp_gc_bytes;
  double stat_t0 = sp_gc_stat_now();
  double ph_t = stat_t0;
  if (sp_gc_ph_on) sp_gc_ph_wait_top += stat_t0 - ph_top0;
  /* SPINEL_GC_AGE keeps a young survivor young for a second look and repairs
     the remembered set by probing what the cycle promoted, which it finds at
     the head of the old LIST. A slab object's promotion is a bit in its chunk
     and nothing walks those, so with the slab on an aged list object held by
     a slab object promoted this cycle would go unrecorded: aging is off then. */
  if(sp_gc_age_on&&sp_slab_on>0)sp_gc_age_on=0;
  int full=(sp_gc_cycle%sp_gc_full_interval==0)||sp_gc_full_owed;sp_gc_cycle++;
  /* GC.start(full_mark: false) asks for a minor collection. Where only the
     cadence made this cycle full, the full one moves to the next collection
     rather than being skipped: a program that calls it often still gets its
     old generation swept. The reasons below for a full cycle still win. */
  if(SP_ATOMIC_EXCHANGE(&sp_gc_minor_next, 0, __ATOMIC_RELAXED)&&full&&sp_gc_minor_on){ full=0; sp_gc_full_owed=1; }
  /* GC.start without full_mark: false asks for a full collection, as CRuby's does: an object promoted
     while it was live, then dropped, is old, and a minor cycle keeps it */
  if(SP_ATOMIC_EXCHANGE(&sp_gc_full_next, 0, __ATOMIC_RELAXED)) full=1;
  /* Forced by growth rather than by the schedule: the old generation has
     outgrown what the last full found live in it. */
  int forced_full=0, early_full=0;
  if(!full&&!sp_gc_full_interval_fixed&&sp_gc_old_bytes>sp_gc_old_live){
    size_t growth=sp_gc_old_bytes-sp_gc_old_live;
    if(growth>sp_gc_old_live+SP_GC_OLD_GROWTH_SLACK) full=forced_full=1;
    else if(sp_gc_old_dies&&growth>sp_gc_old_live/4+SP_GC_OLD_DEAD_SLACK) full=early_full=1;
  }
  if(full){ sp_gc_full_runs++; sp_gc_full_owed=0; }
  if(!full)sp_gc_minors_since_full++;
  /* new mark generation: every object becomes unmarked without touching it.
     On the (30-bit) wrap, clear the whole heap once so no stale stamp can
     alias the reused generation value. */
  sp_gc_mark_gen=(sp_gc_mark_gen+1)&0x7ffffffu;   /* marked is 27 bits (see sp_gc_hdr) */
  if(!sp_gc_mark_gen){
    sp_gc_mark_gen=1;
    sp_slab_each_object(1,1,sp_gc_stamp_reset_cb,NULL);
    for(sp_gc_hdr*hh=sp_gc_old_heap;hh;hh=hh->next)hh->marked=0;
#ifdef SP_THREADS
    { int n=sp_active_workers; if(n<1)n=1; if(n>SP_MAX_WORKERS)n=SP_MAX_WORKERS; for(int i=0;i<n;i++)for(sp_gc_hdr*hh=sp_gc_wslot[i].young;hh;hh=hh->next)hh->marked=0; }
#else
    for(sp_gc_hdr*hh=sp_gc_heap;hh;hh=hh->next)hh->marked=0;
#endif
  }
  /* SPINEL_GC_MINOR=0 turns this off and the collector behaves exactly as it
     did before the barrier landed. SPINEL_GC_VERIFY_GEN is what proves the
     coverage: it re-marks whole-heap after every minor and names the holder of
     anything the minor missed. */
  if (sp_gc_nremembered > sp_gc_rem_peak) sp_gc_rem_peak = sp_gc_nremembered;
  sp_gc_minor = sp_gc_minor_on && !full && !sp_gc_rem_overflow && !sp_gc_pin_overflow;
  /* Sweep beside the mutators rather than under the barrier? Only with a
     driver, and not under the diagnostic modes that read the lists between
     mark and sweep (verify, the generational verifier, aging's young probe). */
  if(sp_gc_conc_on<0){ const char*e=getenv("SPINEL_GC_CONC"); sp_gc_conc_on=!(e&&*e=='0'); }
  if(sp_gc_par_mark_on<0){ const char*e=getenv("SPINEL_GC_PAR_MARK"); sp_gc_par_mark_on=!(e&&*e=='0'); }
  int conc = sp_gc_conc_on && sp_gc_conc_sweep_hook && !sp_gc_verify && !SP_GC_VERIFY_GEN &&
             !sp_gc_age_on;
#ifdef SP_CEXT
  /* TypedData mark/free callbacks are extension code. Run them on the
     collector under CXL, rather than on parallel marker/sweeper threads. */
  conc = 0;
  sp_gc_par_mark_on = 0;

#ifdef SP_THREADS
  sp_gc_par_sweep_hook = NULL;
#endif
#endif
  sp_gc_conc_promote = conc;
  sp_gc_mk_bytes = 0; sp_gc_mk_young_bytes = 0;
  sp_gc_mk_promo_bytes = 0;
  /* the closed epoch is what the sweep frees from; everything allocated from
     here on is in the other parity and untouched by it (lib/sp_slab.c) */
  if(sp_gc_verify==1)sp_slab_verify_all();
  sp_slab_epoch_flip();
  /* This thread's string-length cache: the list sweep dropped each freed
     string from it one by one, and the bitmap sweep touches no string. Every
     parked worker cleared its own on the way in; the collector's (and the
     single thread's) goes here, before anything is freed. */
  sp_str_lcache_clear();
  sp_gc_mark_all();
  /* the ivar tables of the builtin values the cycle keeps (sp_ivt_mark) */
  if (sp_ivt_n) sp_ivt_mark(full, sp_ivt_drain);
  sp_gc_minor = 0;
  sp_gc_conc_promote = 0;
  /* Verification: re-run the mark whole-heap and compare. Anything the full
     mark reaches that the minor did not is a reference the barrier failed to
     record -- the one failure mode of this design, silent until it is a use
     after free. Off unless SPINEL_GC_VERIFY_GEN is set. */
  if(!full && SP_GC_VERIFY_GEN) sp_gc_verify_gen_run();
  /* Drop pinned holders that are about to be freed, while the marks are final
     and before any sweep runs -- an entry naming freed memory would be
     dereferenced on the next minor cycle. What a cycle can free decides the
     test: a full one frees anything unmarked, and a minor one frees only from
     the young lists, so an old holder survives it whatever its stamp says.
     Clearing the bit on the way out is what lets the object be pinned again
     if it turns out to be alive after all -- it cannot, since it is being
     freed, but the bit and the array must not disagree. */
  { int keep = 0;
    for (int pi = 0; pi < sp_gc_npinned; pi++) {
      sp_gc_hdr *ph = (sp_gc_hdr *)sp_gc_pinned[pi] - 1;
      int live = sp_gc_hdr_is_static(ph) || (full ? (ph->marked == sp_gc_mark_gen)
                                                 : (ph->old || ph->marked == sp_gc_mark_gen));
      if (live) sp_gc_pinned[keep++] = sp_gc_pinned[pi];
      else ph->pinned = 0;
    }
    sp_gc_npinned = keep;
    /* The overflow degradation lasts exactly as long as the array is full.
       While it is set every mark is whole-heap, so nothing is missed; once
       compaction has made room the set is authoritative again. */
    if (sp_gc_pin_overflow && keep < SP_GC_PINNED_MAX) sp_gc_pin_overflow = 0; }
  if (sp_fin_n) sp_fin_after_mark(full);
  if (sp_ivt_n) sp_ivt_after_mark(full);
#ifdef SP_CEXT
  if (sp_gc_sweep_cext_hook) sp_gc_sweep_cext_hook(full);
#endif
  /* Weak handles can inspect retired views until this reclamation. */
  if (full && sp_fd_nretired) sp_fd_retired_sweep();
  SP_GC_PH(sp_gc_ph_mark);
  if(full){
    size_t old_before=sp_gc_old_bytes;
    if(conc){
      /* the old list is swept beside the mutators; what stays is what the
         mark reached of it, and that is known now */
      sp_gc_old_bytes=sp_gc_mk_bytes-sp_gc_mk_young_bytes;
    }
    else{
    /* the old LIST: the objects too large for the slab. The slab's old
       generation is swept with each worker's chunks below, and what stays of
       both is what the mark reached, known now. */
    /* the remembered set's bits, cleared through the array while it still
       names live memory (the sweep below frees some of what it names), as
       the concurrent form does; only an overflowed set costs the walk of
       every old object, which on a list benchmark was a tenth of the run */
    if(sp_gc_rem_overflow){ for(sp_gc_hdr*h=sp_gc_old_heap;h;h=h->next)h->dirty=0; sp_slab_each_object(0,1,sp_gc_clear_dirty_cb,NULL); }
    else for(int ri=0;ri<sp_gc_nremembered;ri++)((sp_gc_hdr*)sp_gc_remembered[ri]-1)->dirty=0;
    size_t old_swept=0;
    sp_gc_hdr**pp=&sp_gc_old_heap;
    while(*pp){sp_gc_hdr*h=*pp;SP_PREFETCH(h->next);old_swept++;if(h->marked!=sp_gc_mark_gen){*pp=h->next;if(h->recycle){h->recycle(h);}
    else{if(h->finalize)h->finalize((char*)h+sizeof(sp_gc_hdr));sp_slab_free(h);}}
    else{pp=&h->next;}}
    SP_GC_CTR_ADD(sp_gc_ct_swept, old_swept);
    sp_gc_old_bytes=sp_gc_mk_bytes-sp_gc_mk_young_bytes;
    }
    /* Retune the cadence on what this sweep actually reclaimed. A heap the
       full cycle barely touches is one the minor mark was re-walking for
       nothing, and the interval can grow; a heap it empties is one where
       promoted objects are dying, and every cycle the interval adds is memory
       held past its death. The second case is not hypothetical: at a fixed
       interval of 128 a workload that promotes and then drops 20k arrays per
       round peaked at 285 MB against 26 at 8, and ran slower for it. */
    /* When a full sweep reclaimed half the recent growth, limit the next
       buildup to a quarter of the live set plus slack. Ignore tiny samples. */
    if(old_before>sp_gc_old_live&&old_before-sp_gc_old_live>=SP_GC_OLD_SAMPLE_MIN){
      size_t growth=old_before-sp_gc_old_live;
      size_t dead=old_before>sp_gc_old_bytes?old_before-sp_gc_old_bytes:0;
      sp_gc_old_dies=dead>=growth/2;
    }
    sp_gc_old_live=sp_gc_old_bytes;   /* re-baseline the space bound */

    /* The survival ratio is a statement about a sample taken ON SCHEDULE. A
       full forced by growth is not that sample -- it is evidence the cadence
       was already too long for this phase, and reading survival there gets the
       answer backwards: growth that is still live reads as ~100% survival and
       DOUBLES the interval. Shorten on the doubling bound. A full
       triggered by recent reclamation leaves the interval unchanged. */
    if(!sp_gc_full_interval_fixed&&forced_full){
      if(sp_gc_full_interval>SP_GC_FULL_INTERVAL) sp_gc_full_interval/=2;
    }
    else if(old_before>0&&!sp_gc_full_interval_fixed&&!early_full){
      size_t kept=sp_gc_old_bytes;
      if(kept>old_before-(old_before>>2)){            /* >75% survived */
        /* ...unless the minors between were promoting garbage (below): a
           high survival at a SHORT cadence is what the short cadence bought */
        if(sp_gc_full_interval<SP_GC_FULL_INTERVAL_MAX&&sp_gc_last_per_minor<SP_GC_PROMOTED_DEAD_CUT/2) sp_gc_full_interval*=2;
      }
      else if(kept<(old_before>>1)){                  /* <50% survived */
        if(sp_gc_full_interval>SP_GC_FULL_INTERVAL) sp_gc_full_interval/=2;
      }
      /* Under the minor mark a second reading of the same sample: what the
         minors between two fulls PROMOTED and this full then freed, per minor,
         against the live set. A minor is worth its skipped old walk only if
         what it promotes mostly survives; an interpreter's evaluation frames
         promoted 13% of the live set per minor and died at the next full,
         and carrying them was a third of its wall (most of it outside the
         collector: the heap the mutator ran on had that much dead in it).
         Above the cut the cadence shortens toward every cycle full, where the
         minor never runs; below it the survival rule above governs. */
      if(sp_gc_minor_on&&kept>0&&sp_gc_minors_since_full>0){
        size_t dead=old_before>kept?old_before-kept:0;
        unsigned long long per_minor=(unsigned long long)dead*1024/((unsigned long long)kept*(unsigned long long)sp_gc_minors_since_full);
        sp_gc_last_per_minor=per_minor;
        if(per_minor>SP_GC_PROMOTED_DEAD_CUT){
          /* ...but toward every cycle full only when that garbage is large
             in bytes, not only against the live set. A full every cycle
             walks the whole live set on every collection to free what the
             default cadence would hold; when that is a few MB, as for a
             server's in-flight requests against a live set of one or two,
             the walk costs more than the garbage (a blog served by one
             worker: 80% of collections full and 0.79 ms of CPU a request,
             against 12.5% and 0.60 ms at a fixed interval of 8, which this
             rule now matches). What is carried is counted per
             COLLECTION since the last full, not per minor: a full promotes
             its survivors too, and at a short cadence what the previous full
             promoted and this one frees would read as the minors' doing.
             The floor is divided by the default cadence rather than the
             rate multiplied by it, so that a large death on a 32-bit size_t
             cannot wrap to a small reading. */
          size_t per_collection=dead/(size_t)(sp_gc_minors_since_full+1);
          if(per_collection>SP_GC_PROMOTED_DEAD_FLOOR/SP_GC_FULL_INTERVAL){
            if(sp_gc_full_interval>SP_GC_FULL_INTERVAL_MIN) sp_gc_full_interval/=2;
          }
          else if(sp_gc_full_interval>SP_GC_FULL_INTERVAL) sp_gc_full_interval/=2;
          else if(sp_gc_full_interval<SP_GC_FULL_INTERVAL) sp_gc_full_interval*=2;
        }
        sp_gc_fulls_at_min=0;
      }
      else if(sp_gc_minor_on&&sp_gc_full_interval==SP_GC_FULL_INTERVAL_MIN){
        /* every cycle full measures nothing about minors; try one again now
           and then, and let the reading above decide */
        if(++sp_gc_fulls_at_min>=8){ sp_gc_fulls_at_min=0; sp_gc_last_per_minor=0; sp_gc_full_interval=2; }
      }
    }
    sp_gc_minors_since_full=0;
  }
  /* minor: the old list is not walked at all -- an old object's stale stamp
     simply reads as unmarked next generation, which is what a fresh unmark
     pass used to produce. */
  SP_GC_PH(sp_gc_ph_oldsweep);
  /* Age survivors only on a minor whose remembered set is intact: a full
     cycle's old sweep clears every dirty bit and discards the array, so a
     holder of an object kept young would be forgotten; an overflowed set is
     cleared by a whole-heap walk for the same reason. On those cycles every
     survivor promotes, as before. */
  sp_gc_age_survivors = sp_gc_age_on && sp_gc_minor_on && !full &&
                        !sp_gc_rem_overflow && !sp_gc_pin_overflow;
  sp_gc_young_kept_bytes = 0; sp_gc_npromoted = 0;
#ifdef SP_THREADS
  if(conc){
    /* Every survivor is promoted by the mark (sp_gc_conc_promote), so the
       old generation grows by the young bytes it reached, and the live total
       is the old total. The lists themselves go to the driver, which detaches
       them from their workers and sweeps them once the world is running. */
    sp_gc_old_bytes+=sp_gc_mk_young_bytes;
    sp_gc_bytes=sp_gc_old_bytes+sp_gc_parked_take();   /* the pooled headers the previous sweep counted */
    /* the remembered set: what it recorded led the mark to young objects
       that are old now, so the record is spent; a full cycle cannot lean on
       the old sweep to clear the bits the way the barrier form does. Cleared
       before the sweepers start: they read the flag word of every old object
       and nobody else may be writing it then */
    if(sp_gc_rem_overflow){ for(sp_gc_hdr*h=sp_gc_old_heap;h;h=h->next)h->dirty=0; sp_slab_each_object(0,1,sp_gc_clear_dirty_cb,NULL); }
    else for(int ri=0;ri<sp_gc_nremembered;ri++)((sp_gc_hdr*)sp_gc_remembered[ri]-1)->dirty=0;
    sp_gc_nremembered=0; sp_gc_rem_overflow=0;
    SP_GC_PH(sp_gc_ph_rembclear);
    sp_gc_conc_sweep_hook(full);
    { int n=sp_active_workers; if(n<1)n=1; if(n>SP_MAX_WORKERS)n=SP_MAX_WORKERS;
      for(int i=0;i<n;i++)sp_gc_wslot[i].flush_delta=0; }
    SP_GC_PH(sp_gc_ph_slotsweep);
    if(full) sp_gc_trim_request();   /* the slab's own release waits for the sweep (the driver runs it) */
    SP_GC_PH(sp_gc_ph_trim);
    sp_gc_stat_collections++;
    if(full)sp_gc_stat_fulls++;
#ifndef SP_NO_GC_PHASES
    sp_gc_stat_seconds+=sp_gc_stat_now()-stat_t0;
#endif
    if(sp_gc_obj_retune_hook)sp_gc_obj_retune_hook(ob_before);
    return;
  }
  { int n=sp_active_workers; if(n<1)n=1; if(n>SP_MAX_WORKERS)n=SP_MAX_WORKERS;
    /* Hand each parked worker its own slot. Only with a pool worth the barrier
       round trip: below that the serial walk the collector has always done is
       cheaper than waking everyone. */
    sp_gc_sweep_full_now=full;
    if (sp_gc_par_sweep_hook && n > 1) sp_gc_par_sweep_hook();   /* every slot's chunks too */
    else {
      for(int i=0;i<n;i++)sp_gc_sweep_young(&sp_gc_wslot[i].young);
      /* every slot's chunks, the ones no worker runs included (the sweeper
         threads', a worker that left); a chunk is swept exactly once a cycle */
      for(int i=0;i<SP_MAX_WORKERS;i++)sp_gc_sweep_chunks(i,full);
    }
    /* The recompute above set sp_gc_bytes from every live object's size, so the
       workers' unflushed per-worker deltas are now subsumed -- clear them (all
       mutators are parked, so this is race-free). */
    for(int i=0;i<n;i++)sp_gc_wslot[i].flush_delta=0; }
#else
  sp_gc_sweep_young(&sp_gc_heap);
  sp_gc_sweep_chunks(0,full);
#endif
  /* the slab's promotions were counted by the mark; the list sweeps above
     spliced theirs into the old total as they went */
  sp_gc_old_bytes+=sp_gc_mk_promo_bytes;
  /* Take the live total AFTER the sweep, not before it. The sweep accumulates
     each survivor's size into sp_gc_old_bytes as it promotes, so this reads the
     same number either way -- but a dead object's finalizer subtracts the
     buffer it accounted for on the way up, and against a total already reset to
     the live set those bytes were never there. Churning large arrays walked the
     counter below zero; the retune read the wrapped value and set a threshold
     near SIZE_MAX, which never fires again (#4073). */
  SP_GC_PH(sp_gc_ph_slotsweep);
  sp_gc_bytes=sp_gc_old_bytes+SP_GC_CTR_GET(sp_gc_young_kept_bytes)+sp_gc_parked_take();   /* the kept young and the pooled headers still occupy the heap */
#ifdef SP_CEXT
  /* Native allocations have no object header for the sweep to count. */
  sp_gc_bytes += sp_gc_cext_bytes;
#endif
  /* The remembered set has done its job and starts over after EVERY cycle, not
     only a full one. Every young object it led the mark to has just been
     promoted by the sweep above, so a holder that is not written to again has
     nothing left to record; one that is gets recorded afresh by sp_gc_wb.
     Keeping entries until the next full cycle instead made the array grow
     monotonically and overflow on any real workload.

     The clear cannot go through the array alone. Once it has overflowed,
     objects carry dirty=1 with no entry in it, and clearing only what the
     array holds leaves them permanently dirty -- so sp_gc_wb's `!h->dirty`
     test rejects them forever and every young object they later point at is
     invisible to the minor mark. That is a silent use-after-free, and it is
     why the overflow path has to pay for the whole-heap walk. */
  if(full){
    /* the old sweep above cleared every survivor; the array may name objects it
       just freed, so it must not be walked here */
    sp_gc_nremembered=0; sp_gc_rem_overflow=0;
  }
  /* Clear the bits the barrier set, not every bit in the old heap. An object can
     carry the bit with no entry naming it in exactly one case -- sp_gc_wb was
     refused a slot -- and it sets sp_gc_rem_overflow when it is, so the overflow
     branch covers precisely the state the array cannot describe. Same reasoning
     in both builds.

     This reads the array, so it needs the array consistent: see the note in
     sp_gc_wb_slow on why no collection can observe it mid-update.

     The threaded path walked the whole old list here instead, on every non-full
     cycle -- O(live) per collection for work proportional to the stores. On a
     server it was the largest phase of the stopped window (5.7s of 13.1s of
     collector time, collector at 65% of wall; campfire from matz/spinel#4352). */
  else if(sp_gc_rem_overflow){
    for(sp_gc_hdr*h=sp_gc_old_heap;h;h=h->next)h->dirty=0;
    sp_slab_each_object(0,1,sp_gc_clear_dirty_cb,NULL);
    sp_gc_nremembered=0; sp_gc_rem_overflow=0;
  }
  else if(sp_gc_age_survivors){
    /* The premise of the clear -- every young object the set led the mark to
       has just been promoted -- no longer holds for the survivors the sweep
       kept young for a second look. Two kinds of holder reach those now, and
       both have to be on the set the next minor walks, or it never walks them
       and frees what they hold.

       An object promoted THIS cycle holding one: the store was young-into-
       young when it happened, so no barrier saw it, and promotion made it an
       old-into-young edge nobody recorded. The promotions sit at the head of
       the old list (every sweep prepends), so those are walked with the young
       probe armed -- the scan marks nothing and answers only whether a young
       object is reached -- and recorded when it is. A refused slot sets the
       overflow flag, which makes the next mark whole-heap.

       A holder already on the set: it stays recorded while it still reaches a
       young object, and is cleared when it does not. The holders are old and a
       minor frees no old object, so the array names nothing freed. */
    sp_gc_rem_overflow=0;
    sp_gc_young_probe_on=1; sp_gc_mark_special_sync();
    { size_t np=sp_gc_npromoted; sp_gc_hdr *h=sp_gc_old_heap;
      for(size_t k=0;k<np&&h;k++,h=h->next){
        if(h->dirty||!h->scan) continue;
        sp_gc_young_probe_hit=0;
        h->scan((char*)h+sizeof(sp_gc_hdr));
        if(!sp_gc_young_probe_hit) continue;
        h->dirty=1;
        if(sp_gc_nremembered<SP_GC_REMEMBERED_MAX) sp_gc_remembered[sp_gc_nremembered++]=(char*)h+sizeof(sp_gc_hdr);
        else sp_gc_rem_overflow=1;
      } }
    int keep=0;
    for(int ri=0;ri<sp_gc_nremembered;ri++){
      void *obj=sp_gc_remembered[ri];
      sp_gc_hdr *rh=(sp_gc_hdr*)obj-1;
      sp_gc_young_probe_hit=0;
      if(rh->scan) rh->scan(obj);
      if(sp_gc_young_probe_hit) sp_gc_remembered[keep++]=obj;
      else rh->dirty=0;
    }
    sp_gc_young_probe_on=0; sp_gc_mark_special_sync();
    sp_gc_nremembered=keep;
  }
  else{
    for(int ri=0;ri<sp_gc_nremembered;ri++)((sp_gc_hdr*)sp_gc_remembered[ri]-1)->dirty=0;
    sp_gc_nremembered=0;
    sp_gc_rem_overflow=0;
  }
  /* Under SPINEL_GC_VERIFY: the remembered set's invariant, dirty <=> listed,
     holds for every old object once the array is not overflowed. */
  if(sp_gc_verify==1&&!sp_gc_rem_overflow){
    sp_slab_each_object(0,1,sp_gc_rem_invariant_cb,&full);
    for(sp_gc_hdr*h=sp_gc_old_heap;h;h=h->next){
      void *o=(char*)h+sizeof(sp_gc_hdr); int listed=0;
      for(int ri=0;ri<sp_gc_nremembered;ri++) if(sp_gc_remembered[ri]==o){listed=1;break;}
      if(!!h->dirty!=listed){
        fprintf(stderr,"spinel: GC remembered-set invariant broken: obj=%p scan=%p dirty=%d listed=%d full=%d age=%d cycle=%d\n",
                o,(void*)h->scan,(int)h->dirty,listed,full,sp_gc_age_survivors,sp_gc_cycle);
        abort();
      }
    }
  }
  SP_GC_PH(sp_gc_ph_rembclear);
  /* malloc_trim walks the allocator arena; once per full cycle was ~10% of
     collection time on allocation-heavy runs, and "every 4th full" was a
     fraction of that only while a full was one cycle in eight. Under the
     generational mark a small-heap server runs nearly every cycle full (the
     cadence rule's floor), and every 4th of THOSE was 2.4 s of a 6.3 s
     collector budget on campfire, against 0.46 s with the mark off. The
     arena does not need walking more than about once a second: the RSS it
     returns is what the last second freed. */
  if(full){
    /* the object heap's own chunks first: what the slab hands back here is
       what malloc_trim used to find in the arena */
    sp_slab_release();
#ifdef SP_BIG_MAP_MIN
    sp_big_release();
#endif
    sp_gc_trim_request();
  }
  SP_GC_PH(sp_gc_ph_trim);
  /* Bump BEFORE the retune hook: the hook is where the stats line is printed
     (in sp_alloc.c), and it must read
     this collection, not the previous one. */
  sp_gc_stat_collections++;
  if(full)sp_gc_stat_fulls++;
#ifndef SP_NO_GC_PHASES
  sp_gc_stat_seconds+=sp_gc_stat_now()-stat_t0;
#endif
  if(sp_gc_obj_retune_hook)sp_gc_obj_retune_hook(ob_before);
  /* the finalizers of what this collection freed wait for the program's
     next safe point (SP_FIN_POLL): the allocation that brought us here may
     be in the middle of an operation one of them can reach */
}

/* Issue #1302: optional RSS ceiling via SPINEL_MAX_HEAP_MB; checked only
 * at GC-trigger points against real /proc/self/statm RSS. Default off. */
void sp_gc_enforce_mem_limit(void){
  if(!sp_gc_max_bytes_init){const char*e=getenv("SPINEL_MAX_HEAP_MB");long v=(e&&*e)?atol(e):0;sp_gc_max_bytes=(v>0)?(size_t)v*1024*1024:0;sp_gc_max_bytes_init=1;}
  if(!sp_gc_max_bytes)return;
#if defined(__linux__)
  FILE*sf=fopen("/proc/self/statm","r");if(!sf)return;long tot=0,res=0;int n=fscanf(sf,"%ld %ld",&tot,&res);fclose(sf);if(n!=2||res<=0)return;
  size_t rss=(size_t)res*(size_t)sysconf(_SC_PAGESIZE);
  if(rss>sp_gc_max_bytes){fprintf(stderr,"unhandled exception: out of memory (RSS %zu MB exceeded SPINEL_MAX_HEAP_MB=%zu MB)\n",rss/(1024*1024),sp_gc_max_bytes/(1024*1024));exit(1);}
#endif
}
