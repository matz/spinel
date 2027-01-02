#ifndef SP_ALLOC_H
#define SP_ALLOC_H
/* Object allocation and String byte views shared by generated code and the
   runtime. Allocator and collector state is defined in sp_alloc.c and
   sp_gc.c. */
#include "sp_types.h"   /* sp_str_hdr, sp_int, sp_float */
#include "sp_gc.h"      /* sp_gc_collect, sp_oom_die */
#include "sp_time.h"    /* sp_Time for sp_box_timev */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>      /* snprintf for the int/float formatters below */
#include <math.h>       /* HUGE_VAL / signbit for sp_float_to_s */

const char *sp_sprintf(const char *fmt, ...) SP_PRINTF_FORMAT(1, 2);  /* defined in the generated TU */

/* Serialize shared heap bookkeeping across workers. The collector also
   parks workers at safepoints so it can read their roots. */
#ifdef SP_THREADS
#include <pthread.h>
extern pthread_mutex_t sp_heap_lock;
#define SP_HEAP_LOCK()   sp_mutex_rt_lock(&sp_heap_lock)
#define SP_HEAP_UNLOCK() sp_mutex_rt_unlock(&sp_heap_lock)
#else
#define SP_HEAP_LOCK()   ((void)0)
#define SP_HEAP_UNLOCK() ((void)0)
#endif

extern int    sp_gc_stress_pin;          /* stress caps the retunes at the 2048 base (#3513) */
#ifdef SP_THREADS
void sp_alloc_stress_init(void);         /* race-free one-shot stress check (pre-helpers) */
void sp_alloc_floors_from_env(void);
void sp_alloc_worker_tune(int workers); /* size the collection budget for N workers (pre-helpers) */
#endif

extern const char sp_str_empty_data[];
#define sp_str_empty (sp_str_empty_data + 1)
/* nil.to_s / true.to_s / false.to_s: frozen, as in CRuby (lib/sp_alloc.c) */
extern const char *const sp_str_frozen_empty;
extern const char *const sp_str_frozen_true;
extern const char *const sp_str_frozen_false;
/* The cached Symbol spelling (sp_sym_to_s_frozen): frozen static storage with a
   header, 0xf1, whose `next` link names sp_sym_str_tag. The link is free to
   carry the mark: the String is on no sweep list and is no literal (an
   even link names no literal's handle). A Hash compared by identity asks
   it, as CRuby answers a new String at each to_s. */
extern const sp_str_hdr sp_sym_str_tag;
static inline int sp_str_is_sym_name(const char *s) {
  return s && ((const unsigned char *)s)[-1] == SP_STR_MARKER_FROZEN &&
         (((const sp_str_hdr *)(s - 1)) - 1)->next == &sp_sym_str_tag;
}
/* a nullable string (NULL) as the empty string, the standard C spelling of
   GNU's `s ?: sp_str_empty` */
static inline const char *sp_str_or_empty(const char *s) { return s ? s : sp_str_empty; }

#if defined(_WIN32)
/* The length of a path's root on Windows, 0 for a relative path: "/", a
   drive's "C:/" (or "C:\\"), or a share's "//server/share/" (or with
   backslashes), the roots CRuby there answers paths under. A share's root
   is the separator after the share too when the path has one, and is as
   much of "//server/share" as the path has: "//" and "//server" are roots
   in CRuby too. "\\\\?\\C:\\x" is the share "C:" of the server "?", as
   CRuby takes it. The lexical path helpers (File.expand_path, Dir.glob,
   File.absolute_path?, File.dirname, the tmpdir package) keep a root as it
   is and work on what follows; on POSIX they test for "/" as they always
   have. */
#define SP_FILE_PATH_SEP(c) ((c) == '/' || (c) == '\\')
static inline size_t sp_file_path_root_len(const char *p) {
  if (!p) return 0;
  if (((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')) && p[1] == ':' && SP_FILE_PATH_SEP(p[2]))
    return 3;
  if (SP_FILE_PATH_SEP(p[0]) && SP_FILE_PATH_SEP(p[1])) {
    size_t n = 2;
    for (int part = 0; part < 2 && p[n] && !SP_FILE_PATH_SEP(p[n]); part++) {
      while (p[n] && !SP_FILE_PATH_SEP(p[n])) n++;   /* the server, then the share */
      if (SP_FILE_PATH_SEP(p[n])) n++;
    }
    return n;
  }
  return p[0] == '/' ? 1 : 0;
}
/* The length of a root (rootn, from sp_file_path_root_len) as a path that
   is only the root spells it: a share's drops the separator after it
   ("//server/share"), as CRuby's File.expand_path and File.dirname do; a
   drive's keeps it ("C:/"). */
static inline size_t sp_file_path_root_shown(const char *p, size_t rootn) {
  return rootn > 2 && SP_FILE_PATH_SEP(p[0]) && SP_FILE_PATH_SEP(p[1]) && SP_FILE_PATH_SEP(p[rootn - 1]) ? rootn - 1 : rootn;
}
/* A drive's path with no root, "C:x" (or "C:"): it starts at the working
   directory of the drive. */
static inline int sp_file_path_drive_rel(const char *p) {
  return p && ((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')) && p[1] == ':' && !SP_FILE_PATH_SEP(p[2]);
}
#endif

/* UTF-8 char-length cache shared by the runtime and the generated unit. */
#ifdef SP_THREADS
/* Monotonic counter bumped only on rare in-place mutations of 0xfe strings
   (setbyte). Stays read-only in normal traffic so cross-worker 0xfe lcache
   hits never contend on a shared cache line. */
extern uintptr_t sp_str_fe_mut_epoch;
static inline void sp_str_fe_mut_bump(void) {
  SP_ATOMIC_FETCH_ADD(&sp_str_fe_mut_epoch, 1, __ATOMIC_RELEASE);
}
#else
static inline void sp_str_fe_mut_bump(void) {}
#endif
/* Per-worker (SP_TLS) in the threaded build: this string-length cache is keyed
   by string pointer and written without the heap lock (sp_str_byte_len is on the
   hot path), so a shared copy would be a data race across workers -- a torn read
   yields a wrong length and sp_str_concat's memcpy overruns. Each worker keeps
   its own; it is cleared at every safepoint park (before a sweep can recycle a
   cached String's address) and before the collector sweeps. */
#ifndef SP_TLS_GROUP
extern SP_TLS struct sp_str_lcache_entry sp_str_lcache[SP_STR_LCACHE_SIZE];
#endif
static inline unsigned sp_str_lcache_slot(const char *s) {
  uintptr_t k = (uintptr_t)s;
  return (unsigned)((k ^ (k >> 4) ^ (k >> 12)) & ((1u << SP_STR_LCACHE_BITS) - 1))
         * SP_STR_LCACHE_WAYS;
}
/* The markers that carry a real sp_str_hdr in front of the bytes; a raw C
   string (a bare literal, a getenv result) has none and answers "not binary". */
/* 0xfb = STATIC storage that nonetheless carries a header. The 1-byte
   substring tables live in a static array, so their bytes are never allocated
   and never freed; 0xff already says that, but it says it by having no header
   at all, which leaves nowhere to put the BINARY tag or a NUL-safe length.
   0xfb is 0xff plus a header: it joins the "has a header" group below and
   stays OUT of the "is a mutable heap string" group used by setbyte and append_grow. */
static inline int sp_str_marker_has_hdr(unsigned char m) {
  return m == SP_STR_MARKER_HEAP || m == SP_STR_MARKER_PAYLOAD || m == SP_STR_MARKER_FROZEN || m == SP_STR_MARKER_STATIC_HDR || m == SP_STR_MARKER_HEAP_FROZEN || m == SP_STR_MARKER_RETIRED;
}
static inline int sp_str_has_hdr(const char *s) {
  return sp_str_marker_has_hdr(((const unsigned char *)s)[-1]);
}
/* Every byte is ASCII. A scan can remember this proof so #length and
   indexing can use the byte length directly. A mutation clears it unless
   the result is still known to contain only ASCII. The flag is independent
   of the String's encoding, and malformed UTF-8 never sets it. */
#define SP_STR_SIZE_ASCII7 0x40000000u
static inline uint32_t sp_str_hdr_size_load(const sp_str_hdr *h) {
#ifdef SP_THREADS
  return SP_ATOMIC_LOAD(&h->size, __ATOMIC_RELAXED);
#else
  return h->size;
#endif
}
static inline uint32_t sp_str_hdr_size_load_acq(const sp_str_hdr *h) {
#ifdef SP_THREADS
  return SP_ATOMIC_LOAD(&h->size, __ATOMIC_ACQUIRE);
#else
  return h->size;
#endif
}
static inline void sp_str_hdr_size_or(sp_str_hdr *h, uint32_t mask) {
#ifdef SP_THREADS
  SP_ATOMIC_FETCH_OR(&h->size, mask, __ATOMIC_RELAXED);
#else
  h->size |= mask;
#endif
}
static inline void sp_str_hdr_size_and(sp_str_hdr *h, uint32_t mask) {
#ifdef SP_THREADS
  SP_ATOMIC_FETCH_AND(&h->size, mask, __ATOMIC_RELAXED);
#else
  h->size &= mask;
#endif
}
static inline void sp_str_ascii7_clear(const char *s) {
  if (!s || !sp_str_has_hdr(s)) return;
  sp_str_hdr *h = ((sp_str_hdr *)(s - 1)) - 1;
  if (sp_str_hdr_size_load(h) & SP_STR_SIZE_ASCII7)
    sp_str_hdr_size_and(h, ~SP_STR_SIZE_ASCII7);
}
static inline void sp_str_lcache_drop_only(const char *s) {
  if (!s) return;
  unsigned h = sp_str_lcache_slot(s);
  for (unsigned w = 0; w < SP_STR_LCACHE_WAYS; w++)
    if (sp_str_lcache[h + w].s == s) sp_str_lcache[h + w].s = NULL;
}
/* Forget what we know about `s`: its bytes are about to change, or its buffer
   is about to be freed and the address handed to something else. */
static inline void sp_str_lcache_drop(const char *s) {
  if (!s) return;
  sp_str_ascii7_clear(s);
  sp_str_lcache_drop_only(s);
}
void sp_str_lcache_clear(void);
int  sp_gc_collection_wanted(void);
extern int sp_gc_disabled;             /* GC.disable: no collection but one the program asks for */
int  sp_gc_set_disabled(int off);       /* GC.disable / GC.enable: was it disabled before? */
void sp_stw_collect(void);   /* lib/sp_sched.c: stop-the-world collect (threaded) */
void sp_gc_collect_request(void);   /* explicit GC.start: same barrier, forced */
void sp_gc_start(int full_mark);    /* GC.start(full_mark:): a full collection, or a minor one when 0 */
void sp_gc_join_collection(void);   /* park for a collection another thread asked */

/* SPINEL_ALLOC_REPORT counters (#1336): defined in sp_alloc.c. The `on` flag
   is set once by a constructor from the env var; the hot entry points guard
   their count call on it (one predictable branch when off).
   SP_NO_ALLOC_REPORT compiles the feature out: the flag is the constant 0, so
   every guarded call folds away, and sp_alloc.c drops the counters, the type
   name table and the constructor that installs the report signal handler --
   which, being a constructor, is otherwise linked into every program. For
   targets that count static RAM and flash (32-bit MCUs); define it for both
   the runtime build and the generated TU. The tags sp_tu_init registers
   become no-ops that drop their arguments, so the scan function each one
   names stops holding that kind's code in the link, with the generated C
   unchanged. */
#ifdef SP_NO_ALLOC_REPORT
#define sp_alloc_report_on 0
#define sp_alloc_report_tag(scan, name) ((void)0)
#else
extern int sp_alloc_report_on;
void sp_alloc_report_tag(void *scan, const char *name);
#endif
void sp_alloc_report_count(void *scan, size_t bytes);
void sp_alloc_report_str(size_t bytes);

/* A binary (ASCII-8BIT) String indexes and counts each byte separately.
   UTF-8 text counts valid sequences as single characters and malformed
   bytes individually. The binary marker occupies the top bit of the
   payload allocation size. */
#define SP_STR_SIZE_BINARY 0x80000000u
/* bit 30 is SP_STR_SIZE_ASCII7 (declared above, with the length cache it
   short-circuits); the allocation total keeps the low 30, so a single string
   is bounded at 1GB rather than 2. Every reader of `size` masks. */
#define SP_STR_SIZE_MASK   0x3FFFFFFFu

/* One representation, U2 (string-u2-design.md): a heap String is born inside
   the handle that will hold it, one GC object laid out as an inline handle
   ([sp_gc_hdr][sp_String][sp_str_hdr][0xfe][bytes][NUL]). To the builtins
   it is an ordinary fresh heap string (marker 0xfe, the length in the
   header); its header's link names the handle in front of it, the mark
   follows that link (sp_gc_mark_str), and a slot that takes the String
   adopts the handle (sp_String_adopt) instead of copying the bytes. */
void *sp_gc_alloc(size_t sz, void (*fin)(void *), void (*scn)(void *));
void *sp_gc_alloc_nogc(size_t sz, void (*fin)(void *), void (*scn)(void *));
void *sp_gc_alloc_born(size_t sz);
static SP_ALWAYS_INLINE inline char *sp_str_alloc_born(size_t len, int nogc) {
  size_t total = sizeof(sp_str_hdr) + 1 + len + 1;
  struct sp_String_s *r = (struct sp_String_s *)(nogc ? sp_gc_alloc_nogc(sizeof(struct sp_String_s) + total, NULL, NULL) : sp_gc_alloc_born(sizeof(struct sp_String_s) + total));
  sp_str_hdr *h = (sp_str_hdr *)(void *)(r + 1);
  h->next = (sp_str_hdr *)(void *)r;
  h->size = (uint32_t)total;
  h->len = (uint32_t)len;
  h->hash = 0;
  char *body = (char *)(h + 1);
  body[0] = (char)SP_STR_MARKER_HEAP;
  body[1 + len] = 0;
  r->data = body + 1; r->len = (int64_t)len; r->cap = (int64_t)len; r->binary = 0;
  r->temporarily_locked = 0; r->copy_on_intern = 0; r->ascii_name = 0; r->coderange_unknown = 0; r->valid_nonascii = 0;
  if (sp_alloc_report_on) sp_alloc_report_str(len);
  return body + 1;
}
/* A heap String the runtime keeps and answers again (`$1`, MatchData#string,
   File#path, an exception's stored message, ...): a slot that takes it must
   copy it, as every slot did before U2, or a change through the slot's
   handle would show in what the runtime keeps. Bit 1 of the header's link
   to the handle it was born in says so; sp_str_born_owner then answers no
   handle, and the mark masks it (SP_STR_BORN_LINK). */
static inline const char *sp_str_retained(const char *s) {
  if (s && (((const unsigned char *)s)[-1] | 0x04) == SP_STR_MARKER_HEAP) {
    sp_str_hdr *h = ((sp_str_hdr *)(void *)(s - 1)) - 1;
    char *o = (char *)SP_STR_BORN_LINK(h);
    if (o && o + sizeof(struct sp_String_s) == (char *)h) h->next = (sp_str_hdr *)(void *)((uintptr_t)o | SP_STR_BORN_KEPT);
  }
  return s;
}
static inline char *sp_str_alloc(size_t len) {
  return sp_str_alloc_born(len, 0);
}

/* Allocate a string WITHOUT giving the collector a chance to run first.
   sp_str_alloc collects before allocating, which is right for every ordinary
   build-a-string operation: its operands are rooted. It is wrong for copying a
   pointer that CANNOT be rooted -- a bare C literal has no marker byte for
   sp_mark_string to read, and an unrooted heap string would be swept out from
   under the copy. The raise path takes one or the other on every call, so it
   copies through here. The heap simply runs a little past the threshold; the
   next ordinary allocation collects. */
static inline char *sp_str_alloc_nogc(size_t len) {
  return sp_str_alloc_born(len, 1);
}

/* Copy a message into a String object so it can be held by a string root.
   The source is a bare literal (every raise the runtime and the generated
   code issue passes one) or an unrooted heap string; neither can be rooted
   across an allocation, so the copy runs with no collection in between.
   The length is strlen's, not sp_str_byte_len's: a bare literal or a static
   buffer (Process.spawn's sp_err_buf) has no header, and sp_str_byte_len reads
   the byte before it for one, which for some neighbouring byte looks like a
   header's marker and answers a made-up length (#7556 did, and a copied
   message gained NUL bytes in some builds). */
/* A "counted" message: a raise message that is a Spinel String with a NUL inside it
   (sp_exc_msg_given builds it, #7556). The one place a message's length survives the
   const char * the exception path carries it as, and only for a message the generated
   code gave: it starts with six bytes no C string of ours starts with (a raw buffer's
   neighbour bytes are never read; these are compared from the pointer on, stopping
   at the first mismatch, and a NUL ends any shorter string), then the payload's
   length, then the payload. A bare C string, whose length is strlen's, never matches.
   The sixth byte is 0x02 for a frozen String's message (a literal's), so the
   exception's copy is frozen too and `e.message << x` raises FrozenError, as
   CRuby's message is the literal itself (sp_cmsg_frozen). */
#define SP_CMSG_HDR 10
static inline int sp_cmsg_p(const char *m) {
  return m && (unsigned char)m[0] == 0xff && (unsigned char)m[1] == 0xfe && m[2] == 'C' &&
         m[3] == 'M' && (unsigned char)m[4] == 0xfd && ((unsigned char)m[5] == 0x01 || (unsigned char)m[5] == 0x02);
}
static inline int sp_cmsg_frozen(const char *m) { return (unsigned char)m[5] == 0x02; }
static inline size_t sp_cmsg_len(const char *m) { uint32_t n; memcpy(&n, m + 6, sizeof n); return n; }
static inline const char *sp_msg_heapify(const char *m) {
  if (!m) return NULL;
  if (sp_cmsg_p(m)) {   /* stays counted: a later stage decodes it */
    size_t total = SP_CMSG_HDR + sp_cmsg_len(m);
    char *c = sp_str_alloc_nogc(total);
    memcpy(c, m, total);
    return c;
  }
  size_t n = strlen(m);
  char *r = sp_str_alloc_nogc(n);
  memcpy(r, m, n);
  return r;
}

/* Raw variant: the caller writes a NUL-terminated payload whose final
   length it doesn't know yet (worst-case sized transforms: dump, gsub,
   tr, ...). Leave the header length unset so sp_str_byte_len answers
   strlen until sp_str_set_len records the real (possibly NUL-embedded)
   length; a capacity left in the header would over-read on concat and
   break byte-exact equality. */
#define SP_STR_LEN_UNSET 0xFFFFFFFFu
static inline char *sp_str_alloc_raw(size_t total_with_null) {
  char *s = sp_str_alloc(total_with_null > 0 ? total_with_null - 1 : 0);
  (((sp_str_hdr *)(s - 1)) - 1)->len = SP_STR_LEN_UNSET;
  return s;
}

/* A 0xfd payload's size word carries only the two flag bits above, so its
   low 30 bits hold a write generation: every write of the payload's bytes
   or encoding tag bumps it (the same places that zero the header hash).
   The gsub and scan walks compare it across a block call to tell a write
   from no write, which the hash word no longer can now that a lookup may
   repopulate it. A retired view (0xf9) keeps its generation bits unused;
   a 0xfe header's low bits are its allocation size, so only 0xfd payloads
   are bumped or read. */
#define SP_STR_SIZE_EXT_WRITABLE 0x20000000u
#define SP_STR_SIZE_GEN_MASK 0x1fffffffu
static inline uint32_t sp_str_fd_gen(const sp_str_hdr *h) {
  return sp_str_hdr_size_load(h) & SP_STR_SIZE_GEN_MASK;
}
/* The header hash word, read and written atomically in the threaded
   build (a 32-bit target writes it plainly, as the retired-view mark
   store in sp_gc.c does: its atomic store is a libatomic call the
   runtime does not link). The marker byte loads with acquire so a
   retirement published with a release store is observed before the
   hash word is trusted or written. */
static inline uint64_t sp_str_hash_word_load(const sp_str_hdr *h) {
#if defined(SP_THREADS) && UINTPTR_MAX > 0xffffffffu
  return SP_ATOMIC_LOAD(&h->hash, __ATOMIC_RELAXED);
#else
  return h->hash;
#endif
}
static inline void sp_str_hash_word_store(sp_str_hdr *h, uint64_t v) {
#if defined(SP_THREADS) && UINTPTR_MAX > 0xffffffffu
  SP_ATOMIC_STORE(&h->hash, v, __ATOMIC_RELAXED);
#else
  h->hash = v;
#endif
}
static inline unsigned char sp_str_marker_load(const char *s) {
#ifdef SP_THREADS
  return SP_ATOMIC_LOAD(&((const unsigned char *)s)[-1], __ATOMIC_ACQUIRE);
#else
  return ((const unsigned char *)s)[-1];
#endif
}
static inline void sp_str_fd_gen_bump(sp_str_hdr *h) {
#ifdef SP_THREADS
  uint32_t old = SP_ATOMIC_LOAD(&h->size, __ATOMIC_RELAXED);
  for (;;) {
    uint32_t nv = (old & ~SP_STR_SIZE_GEN_MASK) | ((old + 1) & SP_STR_SIZE_GEN_MASK);
    if (SP_ATOMIC_CAS(&h->size, &old, nv, 1, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) return;
  }
#else
  h->size = (h->size & ~SP_STR_SIZE_GEN_MASK) | ((h->size + 1) & SP_STR_SIZE_GEN_MASK);
#endif
}
/* Independent of the adjacent handle bits: a thread can inspect the
   coderange while a writer clears it on a payload change. */
static inline void sp_str_set_valid_nonascii(struct sp_String_s *owner, int value) {
  SP_ATOMIC_STORE(&owner->valid_nonascii, (unsigned char)value, __ATOMIC_RELAXED);
}
/* Single-CAS publish for 0xfd headers: bump generation, clear ASCII7, and
   optionally set BINARY in one atomic operation under SP_THREADS. */
static inline void sp_str_fd_publish_flags(sp_str_hdr *h, int binary) {
  struct sp_String_s *owner = (struct sp_String_s *)(void *)h->next;
  if (owner) sp_str_set_valid_nonascii(owner, 0);
#ifdef SP_THREADS
  uint32_t old = SP_ATOMIC_LOAD(&h->size, __ATOMIC_RELAXED);
  for (;;) {
    uint32_t nv = (old & ~(SP_STR_SIZE_GEN_MASK | SP_STR_SIZE_ASCII7)) |
                  ((old + 1) & SP_STR_SIZE_GEN_MASK);
    if (binary) nv |= SP_STR_SIZE_BINARY;
    if (SP_ATOMIC_CAS(&h->size, &old, nv, 1, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) return;
  }
#else
  uint32_t nv = (h->size & ~(SP_STR_SIZE_GEN_MASK | SP_STR_SIZE_ASCII7)) |
                ((h->size + 1) & SP_STR_SIZE_GEN_MASK);
  if (binary) nv |= SP_STR_SIZE_BINARY;
  h->size = nv;
#endif
}

static inline int sp_str_is_binary(const char *s) {
  if (!s || !sp_str_has_hdr(s)) return 0;
  return sp_str_hdr_size_load(((const sp_str_hdr *)(s - 1)) - 1) & SP_STR_SIZE_BINARY ? 1 : 0;
}
static inline void sp_str_mark_binary(char *s) {
  if (!s || !sp_str_has_hdr(s)) return;
  sp_str_hdr *h = ((sp_str_hdr *)(s - 1)) - 1;
  sp_str_hdr_size_or(h, SP_STR_SIZE_BINARY);
  /* the BINARY tag feeds the hash of a non-ASCII String; a retired
     view (0xf9) keeps its mark generation in the hash word instead */
  if (((const unsigned char *)s)[-1] != SP_STR_MARKER_RETIRED) sp_str_hash_word_store(h, 0);
  if (((const unsigned char *)s)[-1] == SP_STR_MARKER_PAYLOAD) sp_str_fd_gen_bump(h);
}
/* For a fixed-width String, read the byte length and the flags from
   one header. The encoding flag tells a character slice which bytes to
   return, even when both encodings index one byte at a time. */
static inline uint32_t sp_str_fixed_width_flags(const char *s, size_t *out) {
  if (s && sp_str_has_hdr(s)) {
    const sp_str_hdr *h = ((const sp_str_hdr *)(s - 1)) - 1;
    uint32_t flags = sp_str_hdr_size_load_acq(h) & (SP_STR_SIZE_BINARY | SP_STR_SIZE_ASCII7);
    if (flags && h->len != SP_STR_LEN_UNSET) {
      *out = h->len;
      return flags;
    }
  }
  *out = 0;
  return 0;
}

static inline int sp_str_fixed_width(const char *s, size_t *out) {
  return sp_str_fixed_width_flags(s, out) != 0;
}
/* Mark and hand back, so an emitter can wrap an expression in it. */
static inline const char *sp_str_as_binary(const char *s) {
  sp_str_mark_binary((char *)s);
  return s;
}
/* The inverse, for force_encoding back to the text side. */
static inline const char *sp_str_as_text(const char *s) {
  if (s && sp_str_has_hdr(s)) {
    sp_str_hdr *h = ((sp_str_hdr *)(s - 1)) - 1;
    sp_str_hdr_size_and(h, ~SP_STR_SIZE_BINARY);
    if (((const unsigned char *)s)[-1] != SP_STR_MARKER_RETIRED) sp_str_hash_word_store(h, 0);
    if (((const unsigned char *)s)[-1] == SP_STR_MARKER_PAYLOAD) sp_str_fd_gen_bump(h);
  }
  return s;
}
static inline int sp_str_is_ascii7(const char *s) {
  if (!s || !sp_str_has_hdr(s)) return 0;
  return sp_str_hdr_size_load(((const sp_str_hdr *)(s - 1)) - 1) & SP_STR_SIZE_ASCII7 ? 1 : 0;
}
static inline void sp_str_mark_ascii7(const char *s) {
  if (!s || !sp_str_has_hdr(s)) return;
  sp_str_hdr *h = ((sp_str_hdr *)(s - 1)) - 1;
  unsigned char mk = sp_str_marker_load(s);
  /* a frozen literal's header is read-only (fzl_emit_defs): a 7-bit one has
     the bit from the start. Non-ASCII literals are left unmarked. The test, the
     marker and the link sp_String_of_literal reads, also passes over a
     frozen slab String whose stale link is odd: that one is walked again. */
  if (mk == SP_STR_MARKER_FROZEN && ((uintptr_t)h->next & 1)) return;
#ifdef SP_THREADS
  if (mk == SP_STR_MARKER_PAYLOAD) {
    uint32_t old = SP_ATOMIC_LOAD(&h->size, __ATOMIC_RELAXED);
    for (;;) {
      /* An externally writable 0xfd payload can be mutated directly via
         RSTRING_PTR without clearing ASCII7. */
      if (old & (SP_STR_SIZE_ASCII7 | SP_STR_SIZE_EXT_WRITABLE)) return;
      if (SP_ATOMIC_CAS(&h->size, &old, old | SP_STR_SIZE_ASCII7, 1, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) return;
    }
  }
  if (sp_str_hdr_size_load(h) & SP_STR_SIZE_ASCII7) return;
  SP_ATOMIC_FETCH_OR(&h->size, SP_STR_SIZE_ASCII7, __ATOMIC_RELAXED);
#else
  uint32_t sz = sp_str_hdr_size_load(h);
  if (sz & SP_STR_SIZE_ASCII7) return;
  if (mk == SP_STR_MARKER_PAYLOAD && (sz & SP_STR_SIZE_EXT_WRITABLE)) return;
  h->size |= SP_STR_SIZE_ASCII7;
#endif
}

static inline size_t sp_str_byte_len(const char *s) {
  if (!s) return 0;
  /* Frozen literals and retired views retain their recorded byte length. */
  if (sp_str_has_hdr(s)) {
    uint32_t l = (((const sp_str_hdr *)(s - 1)) - 1)->len;
    if (l != SP_STR_LEN_UNSET) return l;
  }
  return strlen(s);
}

static inline void sp_str_set_len(char *s, size_t len) {
  if (!s) return;
  unsigned char marker = ((unsigned char *)s)[-1];
  if (marker == SP_STR_MARKER_HEAP || marker == SP_STR_MARKER_PAYLOAD || marker == SP_STR_MARKER_FROZEN || marker == SP_STR_MARKER_STATIC_HDR || marker == SP_STR_MARKER_HEAP_FROZEN) {
    sp_str_hdr *hd = ((sp_str_hdr *)(s - 1)) - 1;
    hd->len = (uint32_t)len;
    sp_str_hash_word_store(hd, 0);  /* length change implies content change: invalidate cached hash */
    if (marker == SP_STR_MARKER_PAYLOAD) {
      sp_str_fd_publish_flags(hd, 0);
    } else if (sp_str_hdr_size_load(hd) & SP_STR_SIZE_ASCII7) {
      sp_str_hdr_size_and(hd, ~SP_STR_SIZE_ASCII7);   /* ...and the verified-7-bit answer */
    }
  }
}

/* The handle that owns a String's own bytes (marker 0xfd, whose header
   names it), or NULL for any other bytes or a payload nothing owns. */
static inline struct sp_String_s *sp_str_fd_owner(const char *s) {
  if (!s || ((const unsigned char *)s)[-1] != SP_STR_MARKER_PAYLOAD) return NULL;
  return (struct sp_String_s *)(void *)(((const sp_str_hdr *)(s - 1)) - 1)->next;
}
/* U2 (string-u2-design.md): the handle a heap String was born inside
   (sp_str_alloc_born), or NULL for one that was not: the header's link names
   the handle right in front of it */
static inline struct sp_String_s*sp_str_born_owner(const char*s){
  const sp_str_hdr*h=((const sp_str_hdr*)(s-1))-1;
  struct sp_String_s*o=(struct sp_String_s*)(void*)h->next;
  return o&&(const char*)(o+1)==(const char*)h?o:NULL;
}
/* A copy can be interned before a slot adopts its bytes. Read the
   name encoding from either form, independently of the ASCII7 cache. */
static inline struct sp_String_s *sp_str_encoding_owner(const char *s) {
  if (!s) return NULL;
  unsigned char mk = sp_str_marker_load(s);
  if (mk == SP_STR_MARKER_PAYLOAD) return sp_str_fd_owner(s);
  if (mk != SP_STR_MARKER_HEAP && mk != SP_STR_MARKER_HEAP_FROZEN && mk != SP_STR_MARKER_FROZEN) return NULL;
  /* Retained bytes keep the tag, though a slot cannot adopt their handle. */
  const sp_str_hdr *h = ((const sp_str_hdr *)(s - 1)) - 1;
  struct sp_String_s *owner = (struct sp_String_s *)SP_STR_BORN_LINK(h);
  return owner && (const char *)(owner + 1) == (const char *)h ? owner : NULL;
}
static inline int sp_str_valid_nonascii(const char *s) {
  struct sp_String_s *owner = sp_str_encoding_owner(s);
  return owner && SP_ATOMIC_LOAD(&owner->valid_nonascii, __ATOMIC_RELAXED);
}
static inline int sp_str_ascii_name(const char *s) {
  struct sp_String_s *owner = sp_str_encoding_owner(s);
  return owner && owner->ascii_name;
}
/* A change of encoding can leave the coderange unknown. This affects
   scrub even if the bytes happen to be valid. Unlike the length cache,
   the distinction must survive eviction and follow a copy. */
static inline int sp_str_coderange_unknown(const char *s) {
  struct sp_String_s *owner = sp_str_encoding_owner(s);
  return owner && SP_ATOMIC_LOAD(&owner->coderange_unknown, __ATOMIC_RELAXED);
}
static inline void sp_str_coderange_checked(const char *s) {
  struct sp_String_s *owner = sp_str_encoding_owner(s);
  if (owner && SP_ATOMIC_LOAD(&owner->coderange_unknown, __ATOMIC_RELAXED))
    SP_ATOMIC_STORE(&owner->coderange_unknown, 0, __ATOMIC_RELAXED);
}
static inline int sp_str_high_bytes(const char *s) {
  for (size_t i = 0, n = sp_str_byte_len(s); i < n; i++)
    if ((unsigned char)s[i] >= 0x80) return 1;
  return 0;
}
/* (a US-ASCII source of ASCII alone whose result has bytes above it took them
   from elsewhere, a replacement or a pad: that result is not US-ASCII) */
static inline char *sp_str_bin_like(const char *s, char *r) {
  if (sp_str_is_binary(s)) sp_str_mark_binary(r);
  else if (SP_UNLIKELY(sp_str_ascii_name(s)) && r && sp_str_marker_load(r) == SP_STR_MARKER_HEAP &&
           (!sp_str_high_bytes(r) || sp_str_high_bytes(s))) {
    struct sp_String_s *owner = sp_str_born_owner(r);
    if (owner) owner->ascii_name = 1;
  }
  return r;
}

/* A fresh BINARY-tagged empty string, for the zero-length results whose source
   was binary: CRuby gives `bin[0, 0]`, `bin.byteslice(0, 0)`, `bin * 0` and
   `io.read(0)` the binary encoding, and the shared empty string cannot carry
   it -- marking that would tag it for every other holder of the same pointer.
   So these allocate, and only on that path. */
static inline char *sp_str_empty_binary(void) {
  char *r = sp_str_alloc_raw(1);
  r[0] = 0;
  sp_str_set_len(r, 0);
  sp_str_mark_binary(r);
  return r;
}
/* A new empty String in the encoding of s: the empty fields of a partition
   that found nothing */
static inline char *sp_str_empty_like(const char *s) {
  char *r = sp_str_alloc_raw(1);
  r[0] = 0;
  sp_str_set_len(r, 0);
  return sp_str_bin_like(s, r);
}

/* Byte count for the binary-safe return modes (FFI `:binstr`, native binding
   `:cbinstr`). A C function returning bytes rather than a NUL-terminated
   string publishes the exact length here just before it returns; the call site
   reads it instead of calling strlen, which would truncate at an embedded NUL.
   Lives here rather than in any one provider because both sp_net (socket
   reads) and sp_crypto (raw digests) write it.

   Per-worker in the threaded build, for the same reason the buffers it
   describes are: the value is written by the provider and read by the call
   site an expression later, so two workers in the same provider would
   otherwise hand each other the wrong length. The generated TU is compiled
   with the matching -DSP_THREADS, so both sides agree on the storage class. */
extern SP_TLS int sp_ffi_bin_len;

static inline const char *sp_str_from_bytes(const char *data, size_t len) {
  char *s = sp_str_alloc(len);
  if (data) memcpy(s, data, len);
  s[len] = 0;
  return s;
}
static inline const char *sp_str_dup_external(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *r = sp_str_alloc(n);
  memcpy(r, s, n);
  return r;
}

/* ENV copies are frozen but remain collectible, like frozen Hash keys. */
static inline const char *sp_env_str(const char *s) {
  char *r = (char *)sp_str_dup_external(s);
  if (r) ((unsigned char *)r)[-1] = SP_STR_MARKER_HEAP_FROZEN;
  return r;
}
/* The environment, which every thread shares: each read and write of it goes
   through these, under one lock (lib/sp_cold.c). */
const char *sp_env_get(const char *name);      /* a copy, as ENV[] answers it, or NULL */
const char *sp_env_delete(const char *name);   /* the same, and the variable unset */
int sp_env_has(const char *name);
int sp_env_put(const char *name, const char *value);   /* setenv's answer and errno; value NULL unsets */
char *sp_env_dup(const char *name);            /* malloc'd, or NULL */
char **sp_env_snapshot(void);                  /* every entry, one malloc'd block */
void sp_env_lock(void);                        /* nothing under it allocates from the heap, raises or polls */
void sp_env_unlock(void);

/* Integer / Float -> decimal string. Shared here so cold
   readers such as lib/sp_json.c can format numbers without spinel_rt.h. */
/* Interpolation writers: append one part into a caller-provided buffer and
   return the new tail. emit_interp sizes the buffer from static bounds
   (SP_W_INT_MAX digits per int, literal lengths) plus strlen of the
   pre-evaluated dynamic parts, so one sp_str_alloc_raw serves the whole
   string (previously: one heap string per part + an sp_sprintf pass). */
#define SP_W_INT_MAX 21  /* -9223372036854775808 */
/* Decimal digits of u, counted up front so the digits can be written in place
   at their final position -- no scratch buffer and no second copy. */
static inline int sp_u64_ndigits(uint64_t u) {
  int d = 1;
  for (;;) {
    if (u < 10) return d;
    if (u < 100) return d + 1;
    if (u < 1000) return d + 2;
    if (u < 10000) return d + 3;
    u /= 10000; d += 4;
  }
}
/* Write u's digits so the last one lands just before `end`, two at a time from
   a pair table: half the divisions of the digit-at-a-time loop. */
static inline void sp_u64_write_back(char *end, uint64_t u) {
  static const char d2[] =
    "00010203040506070809101112131415161718192021222324252627282930313233343536373839"
    "40414243444546474849505152535455565758596061626364656667686970717273747576777879"
    "8081828384858687888990919293949596979899";
  while (u >= 100) {
    unsigned r = (unsigned)(u % 100); u /= 100;
    end -= 2; end[0] = d2[2 * r]; end[1] = d2[2 * r + 1];
  }
  if (u >= 10) { end -= 2; end[0] = d2[2 * u]; end[1] = d2[2 * u + 1]; }
  else *--end = (char)('0' + u);
}
/* An Integer the program knows is never nil (the analysis says no nil
   reaches it). A nil is written through sp_w_oint, so this is sp_w_int:
   INTPTR_MIN is that number here, not "" (#7612). */
static inline char *sp_w_int_plain(char *p, sp_int n) {
  uint64_t u;
  if (n < 0) { *p++ = '-'; u = (uint64_t)(-(n + 1)) + 1; }
  else u = (uint64_t)n;
  p += sp_u64_ndigits(u);
  sp_u64_write_back(p, u);
  return p;
}
static inline char *sp_w_int(char *p, sp_int n) {
  uint64_t u;
  if (n < 0) { *p++ = '-'; u = (uint64_t)(-(n + 1)) + 1; }
  else u = (uint64_t)n;
  p += sp_u64_ndigits(u);
  sp_u64_write_back(p, u);
  return p;
}
/* NOTE: s must be a marked spinel string (heap or codegen literal) --
   sp_str_byte_len reads the marker byte at s[-1], which is out of bounds on
   a foreign C literal. emit_interp therefore uses strlen + memcpy for
   dynamic string parts instead of this helper. */
static inline char *sp_w_str(char *p, const char *s) {
  if (!s) return p;
  size_t l = sp_str_byte_len(s);
  memcpy(p, s, l);
  return p + l;
}
static inline char *sp_w_bool(char *p, sp_bool v) {
  if (v) { memcpy(p, "true", 4); return p + 4; }
  memcpy(p, "false", 5); return p + 5;
}

/* Integer#to_s. This is one of the hottest allocating calls in the runtime --
   every interpolation of a number, every inspect of an integer array, every
   `j.to_s` in a loop -- and it went through snprintf: __printf_buffer and its
   friends were a fifth of an allocating benchmark's profile. Writing the digits
   by hand also lets the string be allocated at its real length instead of a
   fixed 32, which means fewer allocated bytes per call and fewer
   collections. */
static inline const char *sp_int_to_s(sp_int n) {
  uint64_t u;
  /* negate in unsigned space: -INT64_MIN does not fit in sp_int */
  if (n < 0) u = (uint64_t)(-(n + 1)) + 1; else u = (uint64_t)n;
  size_t len = (size_t)sp_u64_ndigits(u) + (n < 0);
  /* sp_str_alloc records the exact length and terminates it, so the digits go
     straight into the result. */
  char *b = sp_str_alloc(len);
  sp_u64_write_back(b + len, u);
  if (n < 0) b[0] = '-';
  /* digits and the sign are 7-bit by construction: the length and index paths
     then answer without scanning. The header is a fresh heap one. */
  (((sp_str_hdr *)(b - 1)) - 1)->size |= SP_STR_SIZE_ASCII7;
  return b;
}
/* Float#to_s (Ruby semantics): the shortest decimal that round-trips, fixed
   point for a decimal exponent in [-4, 15], scientific otherwise; NaN, ±Infinity
   and -0.0 match CRuby's spelling. */
/* Float#to_s / #inspect: shortest round-trip decimal. Cold (display only) and
   large, so it lives out-of-line in sp_alloc.c rather than inlining into every
   TU that formats a float. */
const char *sp_float_to_s(sp_float f);
/* Format f into caller-provided out[64] (NUL-terminated) with Ruby's exact
   Float#to_s rules; returns byte length (never allocates). */
size_t sp_float_format(sp_float f, char out[64]);

/* ---- container payloads: a hash's tables, an array's data ----
   The blocks a container keeps beside its object (bucket arrays, an
   element buffer) came from malloc, and a request on campfire made 3,600 of
   them: a keyword hash is three 128-byte tables, and glibc's arena lock and
   coalescing were a sixth of the CPU. A block up to the slab's largest
   class comes from the calling worker's slab instead, lock-free; anything
   larger, or the slab off, is malloc as before, and sp_slab_free tells the
   two apart by address. A payload freed by the program (a grow, a rehash)
   goes into the thread's batched free list like a sweep's would. */
static inline void *sp_pl_alloc(size_t n) { return sp_slab_alloc_raw(n); }
static inline void *sp_pl_zalloc(size_t n) { return sp_slab_zalloc_raw(n); }
static inline void sp_pl_free(void *p) { if (p) sp_slab_free_raw(p); }
void *sp_pl_realloc(void *p, size_t newn);   /* lib/sp_slab.c: a slab block knows its size class, a malloc block is realloc'd */

/* ---- object construction (shared so lib C files can build values) ----
   The built-in cls_id sentinels, the core sp_box_* constructors, the object
   allocator, and sp_PolyArray. Moved here from spinel_rt.h so a standalone TU
   (sp_pack.c, sp_strscan.c, ...) can allocate and box without the per-TU heap
   state. SP_BUILTIN_FOREIGN_PTR/COMPLEX/RATIONAL are in sp_gc.h. */
#define SP_BUILTIN_ARRAY_OF(tag) (-(tag) - 1)
#define SP_BUILTIN_INT_ARRAY SP_BUILTIN_ARRAY_OF(SP_TAG_INT) /* -1 */
#define SP_BUILTIN_STR_ARRAY (-2)
#define SP_BUILTIN_FLT_ARRAY SP_BUILTIN_ARRAY_OF(SP_TAG_FLT) /* -3 */
#define SP_BUILTIN_PTR_ARRAY SP_BUILTIN_ARRAY_OF(SP_TAG_OBJ) /* -6 */
#define SP_BUILTIN_SYM_ARRAY SP_BUILTIN_ARRAY_OF(SP_TAG_SYM) /* -7 */
#define SP_BUILTIN_PROC (-9)
#define SP_BUILTIN_RANGE (-10)
#define SP_BUILTIN_TIME (-11)
#define SP_BUILTIN_POLY_ARRAY (-12)
#define SP_BUILTIN_STR_INT_HASH (-13)
#define SP_BUILTIN_STR_STR_HASH (-14)
#define SP_BUILTIN_INT_STR_HASH (-15)
/* (-16) and (-17) are unused slots inside the [-20, -13] hash cls_id block. */
#define SP_BUILTIN_STR_POLY_HASH (-18)
#define SP_BUILTIN_SYM_POLY_HASH (-19)
#define SP_BUILTIN_POLY_POLY_HASH (-20)
#define SP_BUILTIN_OBJECT        (-21)
#define SP_BUILTIN_FIBER         (-22)
#define SP_BUILTIN_IO            (-23)
#define SP_BUILTIN_METHOD        (-24)
/* -45, not the -25 this once held: sp_gc.h had already given -25 to
   SP_BUILTIN_FOREIGN_PTR, and the two blocks cannot see each other. An
   Enumerator in a poly slot therefore read as a foreign pointer, which the
   collector deliberately does NOT trace (#4158). */
#define SP_BUILTIN_ENUMERATOR    (-45)
/* Exception lived at -13, aliasing SP_BUILTIN_STR_INT_HASH, which both put
   exceptions inside the hash cls_id block [-20,-13] (breaking is_a?(Hash) /
   poly .class for exceptions) and made a str_int_hash arriving as a poly value
   misdispatch through the Exception inspect path. Give it a distinct id below
   the hash block so the two no longer collide. */
#define SP_BUILTIN_EXCEPTION     (-28)
#define SP_BUILTIN_THREAD        (-29)
#define SP_BUILTIN_QUEUE         (-30)
#define SP_BUILTIN_MUTEX         (-31)
#define SP_BUILTIN_CONDVAR       (-32)
/* Integer-keyed Integer-valued hash. It sits BELOW the contiguous hash block
   [-20,-13] (which was full), so the "is this a hash" range checks that test
   that block must also test for this id explicitly. */
#define SP_BUILTIN_INT_INT_HASH  (-34)
#define SP_BUILTIN_BASIC_OBJECT  (-37)  /* a bare BasicObject.new instance */
#define SP_BUILTIN_STRBUF        (-40)  /* boxed sp_String* handle: a shared-
                                           mutable string stored in a container
                                           (#3227 phase 3); reads deref the live
                                           buffer, identity is the handle */
#define SP_BUILTIN_DIR           (-38)  /* an open directory handle (sp_Dir *) */
#define SP_BUILTIN_TMS           (-39)  /* Process.times -> Process::Tms */
#define SP_BUILTIN_ADDRINFO      (-46)  /* Addrinfo (sp_Addrinfo *). -46, not
                                           the -40 this once held: STRBUF above
                                           had it, so a boxed Addrinfo answered
                                           String and lost every method (#4158) */
#define SP_BUILTIN_SOCKOPT       (-47)  /* Socket::Option (sp_SockOpt *). -47,
                                           not the -41 this once held: sp_gc.h
                                           had given -41 to OPENSTRUCT (#4158) */
#define SP_BUILTIN_CURRY         (-44)  /* Proc#curry accumulator (sp_Curry *):
                                           boxed so a curried proc survives a
                                           poly slot, where it read as nil (#3885) */
#define SP_BUILTIN_MATCHDATA     (-43)  /* MatchData (sp_MatchData *): boxed so
                                           a match can live in a container */
#define SP_BUILTIN_PROCESS_STATUS (-48) /* Process::Status (sp_ProcessStatus *):
                                           boxed so waitpid2's status carries the
                                           cls_id for .signaled? dispatch. -48,
                                           not the -45 first chosen: the upstream
                                           cls_id-distinctness fix moved
                                           SP_BUILTIN_ENUMERATOR to -45 (#4158),
                                           so PROCESS_STATUS had to take the next
                                           free slot. The switch in spinel_rt.h
                                           that asserts every id is distinct will
                                           flag any future collision at compile
                                           time. */
#define SP_BUILTIN_RANDOM        (-50)  /* Random (sp_Random *): boxed so a
                                           generator in an Array or a poly slot
                                           keeps its identity; it read as nil */
/* SP_BUILTIN_ARGF (-51) is in sp_gc.h: the collector must not trace it */
/* SP_BUILTIN_ENV (-54) too */
#define SP_BUILTIN_TIME_RANGE    (-52)  /* a Range of Times (sp_TimeRange *) */
#define SP_BUILTIN_OBJ_RANGE     (-53)  /* a Range of the program's objects (sp_ObjRange *) */
/* Not the id of any value: what the compiler names for an instance of a
   program's subclass of Range, whose Range is of the kind its ends made it.
   sp_box_obj puts the id of that kind (sp_rangesub_kind) in the box, so a
   boxed instance is a Range of one of the five kinds above. */
#define SP_BUILTIN_RANGE_SUB     (-55)
int sp_rangesub_kind(void *p);
#define SP_BUILTIN_YIELDER       (-49)  /* Enumerator::Yielder: the generator's
                                          block parameter as a VALUE, for a
                                          proc inside the body that captures
                                          it. v.p is the generator's own sp_Fiber;
                                          `y << v` on it is Fiber.yield (the
                                          proc runs on that fiber). */

static inline sp_RbVal sp_box_int(sp_int v)    { sp_RbVal r; r.tag = SP_TAG_INT;  r.cls_id = 0; r.v.i = v; return r; }
/* A String value is boxed as its handle. Borrow its payload for byte reads. */
static inline sp_bool sp_rbval_is_string(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF && v.v.p;
}

static inline const char *sp_rbval_string_bytes(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF && v.v.p) {
    const struct sp_String_s *s = v.v.p;
    return s->data;
  }
  return NULL;
}

static inline sp_RbVal sp_box_float(sp_float v){ sp_RbVal r; r.tag = SP_TAG_FLT;  r.cls_id = 0; r.v.f = v; return r; }
/* Write the full union word, not just the narrow `b` member: hash keys and
   poly equality compare bool values through `v.i`, so bytes left
   uninitialized here make two `true`s unequal (a garbage-dependent hash). */
static inline sp_RbVal sp_box_bool(sp_bool v)  { sp_RbVal r; r.tag = SP_TAG_BOOL; r.cls_id = 0; r.v.i = (v != 0); return r; }
static inline sp_RbVal sp_box_nil(void)         { sp_RbVal r; r.tag = SP_TAG_NIL;  r.cls_id = 0; r.v.i = 0; return r; }
static inline sp_RbVal sp_box_obj(void *p, int cls_id) {
  sp_RbVal r; r.tag = SP_TAG_OBJ; r.cls_id = cls_id; r.v.p = p;
  if (SP_UNLIKELY(cls_id == SP_BUILTIN_RANGE_SUB)) r.cls_id = sp_rangesub_kind(p);
  return r;
}
static inline sp_RbVal sp_box_sym(sp_sym v)     { if (v == (sp_sym)-1) { sp_RbVal n; n.tag = SP_TAG_NIL; n.cls_id = 0; n.v.i = 0; return n; } sp_RbVal r; r.tag = SP_TAG_SYM;  r.cls_id = 0; r.v.i = (sp_int)v; return r; }  /* (sp_sym)-1 is the nilable-symbol sentinel: box it as nil, never as :"" */
static inline sp_RbVal sp_box_poly_array(void *p) { return sp_box_obj(p, SP_BUILTIN_POLY_ARRAY); }

/* ---- Nullable Integer / Float in flight (sp_oint / sp_ofloat, sp_types.h) ---- */
/* A boxed value into a nullable slot, unchecked: the nil tag is the slot's
   nil, any other tag reads its payload as the slot's kind (the caller has
   settled the tag). Reading `.v.i` straight off a nil-tagged value would
   yield the payload underneath the tag -- 0, an ordinary Integer. */
static inline sp_oint sp_poly_as_int_or_nil(sp_RbVal v) {
  return v.tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(v.v.i);
}
static inline sp_ofloat sp_poly_as_float_or_nil(sp_RbVal v) {
  return v.tag == SP_TAG_NIL ? sp_ofloat_nil() : sp_ofloat_of(v.v.f);
}
/* ... and out: nil boxes as nil, a value as itself. Inline because every
   boxed element read goes through here. */
static inline sp_RbVal sp_box_oint(sp_oint o)     { return o.nil ? sp_box_nil() : sp_box_int(o.v); }
static inline sp_RbVal sp_box_ofloat(sp_ofloat o) { return o.nil ? sp_box_nil() : sp_box_float(o.v); }
/* A generic builtin entry's arm whose answer the analysis types boxed but
   whose emitter writes it unboxed (Integer#gcd on a boxed receiver): boxed
   by the C type the arm's value has. The arm is written out once: it can hold
   a label (an ensure's), which a function defines once. Expanded only in a
   program's own C, after every type it names is declared. */
static inline sp_RbVal sp_bi_box_id(sp_RbVal v) { return v; }
#define SP_BI_BOX(...) ({ __auto_type sp_bi_ = (__VA_ARGS__); _Generic(sp_bi_, sp_RbVal: sp_bi_box_id, sp_int: sp_box_int, sp_float: sp_box_float, \
  sp_bool: sp_box_bool, const char *: sp_box_str_new, char *: sp_box_str_new, sp_oint: sp_box_oint, \
  sp_ofloat: sp_box_ofloat, sp_PolyArray *: sp_box_poly_array, \
  sp_FloatArray *: sp_box_float_array, sp_StrArray *: sp_box_str_array)(sp_bi_); })
/* The value of a nullable slot used where CRuby's nil would raise. The three
   raisers live in lib/sp_str.c and lib/sp_cold.c; SP_COLD, so a check in a
   hot function keeps its raise path out of the way (optcarrot's CPU#fetch
   lost 40% of its frame rate to a warm one). */
SP_NORETURN SP_COLD void sp_nil_recv(const char *meth);          /* NoMethodError "undefined method 'meth' for nil" */
SP_NORETURN SP_COLD void sp_raise_nil_to_int(int of_wording);    /* TypeError "no implicit conversion from nil to integer" (1: "of nil into Integer") */
/* a boxed Integer argument converted as compiled code converts one
   (sp_poly_arg_int_chk: a Float truncated, #to_int, Rational, Complex, a
   Bignum's RangeError, CRuby's TypeErrors), for a runtime unit or a
   package that cannot reach spinel_rt.h (lib/sp_poly_cold.c) */
sp_int sp_poly_arg_int(sp_RbVal v);
SP_NORETURN SP_COLD void sp_raise_nil_opnd(const char *cls);     /* TypeError "nil can't be coerced into <cls>" */
SP_NORETURN SP_COLD void sp_raise_nil_cmp(int left_nil, const char *op, const char *cls);  /* ArgumentError "comparison of <cls> with nil failed" (left_nil: NoMethodError) */
SP_NORETURN SP_COLD void sp_raise_float_cmp(sp_float with);          /* ArgumentError "comparison of Float with <with> failed" (a NaN) */
/* The test of a call written under a name its function does not carry (size
   and count over a length, first over an element read): the receiver, or the
   NoMethodError for nil under that name. Passed through so the call reads it
   in place (#9347). */
static inline void *sp_nil_recv_named(const void *p, const char *meth) { if (SP_UNLIKELY(!p)) sp_nil_recv(meth); return (void *)p; }
/* the RECEIVER of `op` (`x + 1`, `x.abs`, `x < y`): NoMethodError for nil */
static inline sp_int    sp_oint_val(sp_oint o, const char *op)     { if (SP_UNLIKELY(o.nil)) sp_nil_recv(op); return o.v; }
static inline sp_float  sp_ofloat_val(sp_ofloat o, const char *op) { if (SP_UNLIKELY(o.nil)) sp_nil_recv(op); return o.v; }
/* the receiver of & | ^, which NilClass answers true or false: no Integer
   slot holds that, so the nil is a TypeError naming the operator */
SP_NORETURN SP_COLD void sp_raise_nil_bitop(const char *op);
static inline sp_int    sp_oint_bitrecv(sp_oint o, const char *op) { if (SP_UNLIKELY(o.nil)) sp_raise_nil_bitop(op); return o.v; }
/* a strict Integer ARGUMENT (an index, a count, a width): the conversion TypeError */
static inline sp_int    sp_oint_arg(sp_oint o)                     { if (SP_UNLIKELY(o.nil)) sp_raise_nil_to_int(0); return o.v; }
static inline sp_int    sp_oint_arg_of(sp_oint o)                  { if (SP_UNLIKELY(o.nil)) sp_raise_nil_to_int(1); return o.v; }
static inline sp_int    sp_oint_arg_offt(sp_oint o)                { if (SP_UNLIKELY(o.nil)) sp_raise_nil_to_int(2); return o.v; }   /* an off_t argument's wording */
/* a strict Float argument: TypeError "can't convert nil into Float" */
SP_NORETURN SP_COLD void sp_raise_nil_to_float(void);
static inline sp_float  sp_ofloat_arg(sp_ofloat o)                 { if (SP_UNLIKELY(o.nil)) sp_raise_nil_to_float(); return o.v; }
/* the RIGHT operand of an arithmetic operator (`1 + x`): the coercion TypeError */
static inline sp_int    sp_oint_opnd(sp_oint o)                    { if (SP_UNLIKELY(o.nil)) sp_raise_nil_opnd("Integer"); return o.v; }
static inline sp_float  sp_ofloat_opnd(sp_ofloat o)                { if (SP_UNLIKELY(o.nil)) sp_raise_nil_opnd("Float"); return o.v; }
/* ...whose LEFT operand is of class lcls (`1 + f`: "nil can't be coerced into Integer") */
static inline sp_float  sp_ofloat_opnd_in(sp_ofloat o, const char *lcls) { if (SP_UNLIKELY(o.nil)) sp_raise_nil_opnd(lcls); return o.v; }
static inline sp_int    sp_oint_opnd_in(sp_oint o, const char *lcls)     { if (SP_UNLIKELY(o.nil)) sp_raise_nil_opnd(lcls); return o.v; }   /* `1.0 * b`: "into Float" */
/* the RIGHT operand of a comparison (`1 < x`, `x.clamp(0, y)`): Comparable's
   ArgumentError, naming the LEFT operand's class */
static inline sp_int    sp_oint_cmp_opnd(sp_oint o, const char *op, const char *lcls)     { if (SP_UNLIKELY(o.nil)) sp_raise_nil_cmp(0, op, lcls); return o.v; }
static inline sp_float  sp_ofloat_cmp_opnd(sp_ofloat o, const char *op, const char *lcls) { if (SP_UNLIKELY(o.nil)) sp_raise_nil_cmp(0, op, lcls); return o.v; }
/* `x == y` / `x.eql?(y)` / `x <=> y` with a nullable side: nil equals only
   nil, and <=> against nil is nil */
static inline sp_bool sp_oint_eq(sp_oint a, sp_oint b)     { return a.nil ? b.nil : (!b.nil && a.v == b.v); }
static inline sp_bool sp_ofloat_eq(sp_ofloat a, sp_ofloat b) { return a.nil ? b.nil : (!b.nil && a.v == b.v); }
/* interpolation: nil is "" */
static inline char *sp_w_oint(char *p, sp_oint o) { return o.nil ? p : sp_w_int(p, o.v); }

/* GC object allocator. The threshold/stress state is extern (defined in
   sp_alloc.c) so every TU shares it -- the same model as sp_gc_heap/bytes.
   sp_gc_alloc itself is an external function (defined in sp_alloc.c) so the
   cold lib C files that already link it (sp_fiber.c, sp_io.c, sp_bigint.c)
   keep resolving the same symbol. */
/* The object-budget diagnostics can report the mark share as measured or
   pinned to either endpoint. */
extern int sp_gc_obj_budget_mode;
extern size_t sp_gc_obj_alpha1024;
extern int sp_gc_obj_budget_fixed;
extern size_t sp_gc_threshold;
extern size_t sp_gc_threshold_init;
extern int sp_gc_stress_checked;
void *sp_gc_alloc(size_t sz, void (*fin)(void *), void (*scn)(void *));
/* sp_gc_alloc(sz, NULL, scn) for a size that is a constant where it is
   called: the switch folds to one call, of the front lib/sp_slab.c keeps for
   that size class (16 bytes apart from 32 to 256, the header included). */
void *sp_gc_alloc_32(size_t need, void (*scn)(void *));
void *sp_gc_alloc_48(size_t need, void (*scn)(void *));
void *sp_gc_alloc_64(size_t need, void (*scn)(void *));
void *sp_gc_alloc_80(size_t need, void (*scn)(void *));
void *sp_gc_alloc_96(size_t need, void (*scn)(void *));
void *sp_gc_alloc_112(size_t need, void (*scn)(void *));
void *sp_gc_alloc_128(size_t need, void (*scn)(void *));
void *sp_gc_alloc_144(size_t need, void (*scn)(void *));
void *sp_gc_alloc_160(size_t need, void (*scn)(void *));
void *sp_gc_alloc_176(size_t need, void (*scn)(void *));
void *sp_gc_alloc_192(size_t need, void (*scn)(void *));
void *sp_gc_alloc_208(size_t need, void (*scn)(void *));
void *sp_gc_alloc_224(size_t need, void (*scn)(void *));
void *sp_gc_alloc_240(size_t need, void (*scn)(void *));
void *sp_gc_alloc_256(size_t need, void (*scn)(void *));
static inline void *sp_gc_alloc_sized(size_t sz, void (*scn)(void *)) {
  size_t need = sizeof(sp_gc_hdr) + sz;
  switch (need <= 32 ? 0 : need > 256 ? -1 : (int)((need + 15) >> 4) - 2) {
  case 0: return sp_gc_alloc_32(need, scn);
  case 1: return sp_gc_alloc_48(need, scn);
  case 2: return sp_gc_alloc_64(need, scn);
  case 3: return sp_gc_alloc_80(need, scn);
  case 4: return sp_gc_alloc_96(need, scn);
  case 5: return sp_gc_alloc_112(need, scn);
  case 6: return sp_gc_alloc_128(need, scn);
  case 7: return sp_gc_alloc_144(need, scn);
  case 8: return sp_gc_alloc_160(need, scn);
  case 9: return sp_gc_alloc_176(need, scn);
  case 10: return sp_gc_alloc_192(need, scn);
  case 11: return sp_gc_alloc_208(need, scn);
  case 12: return sp_gc_alloc_224(need, scn);
  case 13: return sp_gc_alloc_240(need, scn);
  case 14: return sp_gc_alloc_256(need, scn);
  default: return sp_gc_alloc(sz, NULL, scn);
  }
}
void *sp_gc_alloc_nogc(size_t sz, void (*fin)(void *), void (*scn)(void *));

/* A class's free-list pool, which serves the malloc fallback (the slab off:
   SPINEL_GC_SLAB=0, MCU targets). A pooled object's header carries the
   recycle hook, and the sweep calls it on the dead object instead of
   finalize+free: it pushes the storage onto the class's list, or frees it
   where the list is full. An allocation pops the list first.
   SP_POOL_DEFAULT_MAX caps each class's list; what a sweep frees past it
   goes back to the allocator. A build that cannot spare the memory (every
   object a malloc, a small heap) sets it lower. */
#ifndef SP_POOL_DEFAULT_MAX
#define SP_POOL_DEFAULT_MAX 1048576L
#endif
typedef struct {
  sp_gc_hdr *head;
  long count, max, pushes, pops, freed, hwm;
  void (*recycle)(sp_gc_hdr *);   /* the class's hook: sp_pool_push onto this pool */
} sp_pool;
void *sp_pool_new(sp_pool *q, size_t sz, void (*scn)(void *));   /* lib/sp_alloc.c */
SP_NOINLINE void *sp_pool_new_fresh(sp_pool *q, size_t sz, void (*scn)(void *));   /* ...with the list empty */
void sp_pool_push(sp_pool *q, sp_gc_hdr *h);
/* SP_POOL_NEW for a caller that knows the class only at run time (the
   Marshal loader's table). */
typedef struct { sp_pool *pool; size_t size; void (*scan)(void *); } sp_pool_ref;
void *sp_pool_new_at(const sp_pool_ref *r);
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
   Single-threaded: plain loads and stores. */
#ifdef SP_THREADS
static inline sp_gc_hdr *sp_pool_try_pop(sp_pool *q) {
  sp_gc_hdr *old = SP_ATOMIC_LOAD(&q->head, __ATOMIC_ACQUIRE);
  while (old) {
    /* A stale `old` may already belong to another worker, which is
       concurrently rewriting old->next (its relink push). The atomic load
       keeps that defined; the CAS below then fails and retries with a
       fresh head, discarding the stale next. */
    sp_gc_hdr *nxt = SP_ATOMIC_LOAD(&old->next, __ATOMIC_RELAXED);
    if (SP_ATOMIC_CAS(&q->head, &old, nxt, 1,
                                    __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) break;
  }
  if (old) {
    SP_ATOMIC_FETCH_SUB(&q->count, 1, __ATOMIC_RELAXED);
    SP_ATOMIC_FETCH_ADD(&q->pops, 1, __ATOMIC_RELAXED);
  }
  return old;
}
/* The cap is reserved before the push, not checked beside it: a load-then-add
   lets every concurrent sweeper see room and all of them push, overshooting
   the cap by up to their number. Add first; over the cap, give the slot back
   and free the storage. The count rises and falls by one per over-cap sweeper
   in between, which nothing reads for anything but the same cap. */
static inline SP_ALWAYS_INLINE void sp_pool_push_inline(sp_pool *q, sp_gc_hdr *h) {
  long c = SP_ATOMIC_ADD_FETCH(&q->count, 1, __ATOMIC_RELAXED);
  if (c > q->max) {
    SP_ATOMIC_FETCH_SUB(&q->count, 1, __ATOMIC_RELAXED);
    sp_slab_free(h); SP_ATOMIC_FETCH_ADD(&q->freed, 1, __ATOMIC_RELAXED); return;
  }
  sp_gc_hdr *old;
  do { old = SP_ATOMIC_LOAD(&q->head, __ATOMIC_ACQUIRE); h->next = old;
  } while (!SP_ATOMIC_CAS(&q->head, &old, h, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
  SP_ATOMIC_FETCH_ADD(&q->pushes, 1, __ATOMIC_RELAXED);
  long hwm = SP_ATOMIC_LOAD(&q->hwm, __ATOMIC_RELAXED);
  while (c > hwm && !SP_ATOMIC_CAS(&q->hwm, &hwm, c, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}
#else
static inline sp_gc_hdr *sp_pool_try_pop(sp_pool *q) {
  sp_gc_hdr *old = q->head;
  if (old) { q->head = old->next; q->count--; q->pops++; }
  return old;
}
static inline SP_ALWAYS_INLINE void sp_pool_push_inline(sp_pool *q, sp_gc_hdr *h) {
  if (q->count >= q->max) { sp_slab_free(h); q->freed++; return; }
  h->next = q->head;
  q->head = h;
  q->count++;
  q->pushes++;
  if (q->count > q->hwm) q->hwm = q->count;
}
#endif
/* Re-link a previously-pooled slot back into sp_gc_heap so the next
   GC cycle visits it. The storage was kept alive by the pool
   free-list since the last sweep unlinked it from sp_gc_heap. */
/* The heap list is shared across workers; a pooled re-link used to push onto
   it bare, racing sp_gc_alloc's push at N>1 (a lost link is a leaked-then-UAF
   header). SP_GC_HEAP_PUSH is a lock-free CAS push in the threaded build --
   the pool hit stays off the heap mutex -- and the exact plain push in the
   single-threaded one (see sp_gc.h). */
static inline void sp_gc_pool_relink(sp_gc_hdr *h) {
  /* every bit a fresh header starts with: the dead object's `frozen` (and
     `aged`) carried over made the next object of the class frozen, which is
     what the malloc fallback (the slab off: SPINEL_GC_SLAB=0, MCU targets)
     reuses pooled headers for */
  h->marked = 0; h->old = 0; h->dirty = 0; h->frozen = 0; h->aged = 0;
  if (sp_slab_owns(h)) sp_slab_relive(h);
  else SP_GC_HEAP_PUSH(h);
  SP_GC_CTR_ADD(sp_gc_alloc_full_count, 1);
  sp_gc_bytes_add(h->size);
}
static inline SP_ALWAYS_INLINE void *sp_pool_new_inline(sp_pool *q, size_t sz, void (*scn)(void *)) {
  sp_gc_hdr *h = sp_pool_try_pop(q);
  if (SP_EXPECT(!h, 0)) return sp_pool_new_fresh(q, sz, scn);
  h->recycle = q->recycle;
  sp_gc_pool_relink(h);
  if (SP_EXPECT(sp_alloc_report_on, 0)) sp_alloc_report_count((void *)scn, sz);
  /* a recycled slot is not zeroed; a fresh one is, by the allocator */
  return memset((char *)h + sizeof(sp_gc_hdr), 0, sz);
}

SP_NORETURN void sp_raise_cls(const char *cls, const char *msg);  /* lib/sp_core.c */
void sp_enc_stage_info(const char *sn, const char *dn, const char *bytes, size_t n, int binary, const char *again, int incomplete);  /* lib/sp_cold.c */
/* The frame a release build names for a raise: the file, the line and the
   label (`Object#foo`, `block in <main>`, `Integer#/`) of the raise point,
   as static data. The raise point stores it just before it raises, and the
   raise takes it (sp_raise_last_site, lib/sp_exc.c), so nothing is kept
   for a call that does not raise. SP_RS makes one at the point it is
   written. A rescued exception keeps the pointer (sp_Exception.raise_site)
   and formats its backtrace only when it is read (sp_exc_backtrace). */
typedef struct sp_raise_site_s { const char *file; int line; const char *label; } sp_raise_site_t;
#ifndef SP_TLS_GROUP
extern SP_TLS const sp_raise_site_t *sp_raise_site;
extern SP_TLS const sp_raise_site_t *sp_raise_last_site;
#endif
/* the site of a raise whose point stored none: its backtrace is [] */
extern const sp_raise_site_t sp_raise_site_none;
#define SP_RS(file, line, label) ({ static const sp_raise_site_t _sp_rs = { file, line, label }; &_sp_rs; })
/* ZeroDivisionError "divided by 0" from the raise point s: one call out of
   line, so a division whose divisor may be 0 adds no more to its own code */
SP_NORETURN SP_COLD void sp_raise_zerodiv_at(const sp_raise_site_t *s);   /* lib/sp_exc.c */
/* ...with the line and column its #line / #column answer (lib/sp_exc.c) */
SP_NORETURN void sp_raise_parse_error(const char *cls, const char *msg, sp_int line, sp_int column);
/* Non-local exit barrier for C library callbacks (lib/sp_exc.c):
   sp_exc_call_guarded invokes fn(ctx) under an exception/unwind frame so
   raise, throw, break, proc-return, and exit never longjmp across foreign C
   frames. When sp_exc_call_guarded returns 1, the caller finishes unwinding
   its own C state and replays the saved exit via sp_exc_replay. */
typedef struct {
  int has_exit;
  int stack_overflow;
  const char *cls;
  const char *msg;
  void *obj;
  void *cause;
  const void *raise_site;
  int uw_kind;
  int uw_target;
  int uw_exc_top;
  void *uw_home;
  sp_RbVal uw_value;
} sp_exc_guard_state;
int sp_exc_call_guarded(void (*fn)(void *), void *ctx, sp_exc_guard_state *out);
SP_NORETURN void sp_exc_replay(const sp_exc_guard_state *st);
SP_NORETURN void sp_raise_frozen_str(const char *s);              /* lib/sp_str.c */
/* The message carries the rodata marker byte: an in-flight exception's msg is
   marked by the GC (sp_mark_string reads s[-1]), so a bare literal -- whose
   [-1] is out of bounds -- would be UB when it lands at a section edge. */
static SP_O0_INLINE SP_NOINLINE SP_COLD void sp_raise_frozen_array(void) { sp_raise_cls("FrozenError", (&("\xff" "can't modify frozen Array")[1])); }
/* An ENV name or value (value != 0) with an embedded NUL cannot reach the
   C environment: CRuby raises ArgumentError rather than cut it short. */
static inline const char *sp_env_chk(const char *s, int value) {
  if (s && memchr(s, 0, sp_str_byte_len(s)))
    sp_raise_cls("ArgumentError", value ? (&("\xff" "bad environment variable value: contains null byte")[1])
                                        : (&("\xff" "bad environment variable name: contains null byte")[1]));
  return s;
}
/* Same, but stages the receiver so FrozenError#receiver answers the frozen
   object itself (identity-preserving boxing of the mutation target) (#3002).
   sp_exc_stage_recv lives in lib/sp_exc.c; the ctor transfers the staged
   value onto the raised exception's xrecv slot. */
void sp_exc_stage_recv(sp_RbVal v);
/* LoadError#path, KeyError#key and the other carried values (sp_exc_apply_staged) */
void sp_exc_stage_key(sp_RbVal v);
/* the raise itself, in lib/sp_cold.c: the message carries the receiver's
   inspect, as CRuby's does ("can't modify frozen Array: [1, 2]") */
SP_NORETURN void sp_raise_frozen_array_rv(sp_RbVal v);
/* the prefix naming a frozen value's class, a program's subclass of Array, Hash or String by its own name (lib/sp_cold.c) */
const char *sp_frozen_what(sp_RbVal v, const char *what);
SP_NOINLINE SP_COLD void sp_raise_frozen_array_at(void *a, int cls_id);
/* boxed-receiver variant (the mutator holds an sp_RbVal, not the raw ptr) */
SP_NOINLINE SP_COLD void sp_raise_frozen_array_v(sp_RbVal v);

/* Top-level self (#4926): an Object allocated on first use whose to_s and
   inspect answer "main". The runtime global roots mark sp_main_obj, and
   the ordinary Object scan marks its instance variable table. */
extern void *sp_main_obj;
sp_RbVal sp_main_self(void);

/* sp_PolyArray: a growable array of boxed values. The first
   SP_POLYARR_INLINE elements live in the object itself: an array that never
   outgrows them has no payload, so no finalizer, so the sweep never touches
   it dead (lib/sp_slab.c) -- and most arrays never do. Growing past them
   moves the elements to a payload and installs the finalizer that frees it.
   A shift steps `data` past the first element (head, SP_ARR_BUF in
   sp_types.h); the next growth takes the slots back. frozen is a flag; head
   shares its word, so the array keeps its size. */
#define SP_POLYARR_INLINE 8
typedef struct { sp_RbVal *data; sp_int len; sp_int cap; int32_t frozen; int32_t head; sp_RbVal inl[SP_POLYARR_INLINE]; } sp_PolyArray;
void sp_PolyArray_scan(void *p);
void sp_PolyArray_fin(void *p);
/* Free-list pool for PolyArray, header AND data buffer kept together. The
   allocation-heaviest programs (per-point tuple building: BabyStark's
   constraint evaluation) churn millions of short-lived PolyArrays; recycling
   them turns the calloc+malloc pair and the sweep-side free into list ops.
   Pool state lives in sp_alloc.c; the recycle hook runs inside the sweep.
   With the slab on there is no pool: the slab's own allocation is as cheap
   as a pop, and a pooled header is one the sweep has to touch dead (to run
   its recycler) where an unpooled one dies in its chunk's bitmap. */
/* The pool is per thread (sp_alloc.c says why), so the pop is a plain
   list operation on both builds. */
#ifndef SP_TLS_GROUP
extern SP_TLS sp_gc_hdr *sp_polyarr_pool_head;
extern SP_TLS long sp_polyarr_pool_count;
#endif
void sp_PolyArray_pool_recycle(sp_gc_hdr *h);
/* An Array subclass instance's embedded Array (#7449, see
   sp_IntArray_init_embedded): its elements start inline, and the first growth
   installs the finalizer that frees the payload, as an unpooled one's does. */
static inline void sp_PolyArray_init_embedded(sp_PolyArray *a) {
  a->data = a->inl; a->cap = SP_POLYARR_INLINE; a->len = 0;
}
static inline sp_PolyArray *sp_PolyArray_new(void) {
  if (sp_slab_on > 0) {
    sp_PolyArray *a;
    /* Skip zeroing the 128-byte inl[8] payload: every scanner/reader bounds
       strictly by a->len. Keep sp_gc_alloc when alloc reporting is active so
       PolyArray attributes to sp_PolyArray_scan ("Array"). */
    if (SP_EXPECT(!sp_alloc_report_on, 1)) {
      a = (sp_PolyArray *)sp_gc_alloc_born(sizeof(sp_PolyArray));
      ((sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr)))->scan = sp_PolyArray_scan;
    } else {
      a = (sp_PolyArray *)sp_gc_alloc(sizeof(sp_PolyArray), NULL, sp_PolyArray_scan);
    }
    a->data = a->inl; a->len = 0; a->cap = SP_POLYARR_INLINE; a->frozen = 0; a->head = 0;
    return a;
  }
  sp_gc_hdr *ph = sp_polyarr_pool_head;
  if (ph) { sp_polyarr_pool_head = ph->next; sp_polyarr_pool_count--; }
  if (ph) {
    /* back into the live heap (the sweep parked it); size still counts
       header + retained data buffer, so the byte accounting stays exact */
    ph->marked = 0; ph->old = 0; ph->dirty = 0;
    ph->recycle = sp_PolyArray_pool_recycle;
    if (sp_slab_owns(ph)) sp_slab_relive(ph);
    else SP_GC_HEAP_PUSH(ph);
    SP_GC_CTR_ADD(sp_gc_alloc_full_count, 1);
    sp_gc_bytes_add(ph->size);
    sp_PolyArray *a = (sp_PolyArray *)((char *)ph + sizeof(sp_gc_hdr));
    a->len = 0;
    a->frozen = 0;
    return a;
  }
  sp_PolyArray *a = (sp_PolyArray *)sp_gc_alloc(sizeof(sp_PolyArray), sp_PolyArray_fin, sp_PolyArray_scan);
  a->data = a->inl; a->cap = SP_POLYARR_INLINE; a->len = 0;
  { sp_gc_hdr *h = (sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr)); h->recycle = sp_PolyArray_pool_recycle; sp_slab_set_fin(h); }
  return a;
}
/* past the inline elements: the first growth moves them to a payload and
   gives the object the finalizer that will free it; later growths resize */
/* The buffer reallocated to nc slots, past the inline ones on the first */
SP_NOINLINE void sp_PolyArray_grow_to(sp_PolyArray *a, sp_int nc);
SP_NOINLINE void sp_PolyArray_grow(sp_PolyArray *a);
/* see sp_IntArray_new_cap: a new (or recycled) array, its buffer grown
   once when n is past what it holds */
static inline sp_PolyArray *sp_PolyArray_new_cap(sp_int n) {
  sp_PolyArray *a = sp_PolyArray_new();
  if (n > a->cap) sp_PolyArray_grow_to(a, n);
  return a;
}
static inline void sp_PolyArray_push(sp_PolyArray *a, sp_RbVal v) { if (!a) return; sp_gc_wb((void*)a); if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return; } sp_int l = SP_ARR_LEN_ONCE(a); if (l >= a->cap) sp_PolyArray_grow(a); a->data[l] = v; a->len = l + 1; }
static inline sp_RbVal sp_PolyArray_get(sp_PolyArray *a, sp_int i) { if (!a) return sp_box_nil(); if ((unsigned long long)i < (unsigned long long)a->len) return a->data[i]; if (i < 0) i += a->len; if (i < 0 || i >= a->len) return sp_box_nil(); return a->data[i]; }
static inline sp_RbVal sp_PolyArray_get_m(sp_PolyArray *a, sp_int i) { if (SP_UNLIKELY(!a)) sp_nil_recv("[]"); return sp_PolyArray_get(a, i); }
/* ---- relocated from spinel_rt.h: frozen-string check primitives used
   by lib/sp_cold.c's sp_str_setbyte_cow, and the SPL frozen-literal macro
   used by lib/sp_cold.c's sp_gc_stat. Pure textual move (still static
   inline / object-like macro), no codegen change. ---- */
#define SPL(s) (&("\xff" s)[1])
/* `$/`, the default line separator of gets, readline(s), each_line, lines
   and chomp. Only a program that assigns $/ writes these (spinel_rt.h holds
   them): sp_rs_set stays 0 until then, and sp_rs is the assigned String,
   or NULL for nil (read to the end, chomp nothing). */
extern const char *sp_rs;
extern int sp_rs_set;
/* `$\`: what print writes after its arguments, or NULL for nil; the
   program holds it (spinel_rt.h) */
extern const char *sp_ors;
static inline const char *sp_rs_default(void) { return sp_rs_set ? sp_rs : SPL("\n"); }
/* A String handle's payload (0xfd) is frozen when its owning handle is: the
   header's `next` is that handle (sp_fd_own), whose GC header has the bit.
   A Hash keeps a frozen handle's payload as its key (sp_hash_key_str). */
static inline sp_bool sp_str_fd_owner_frozen(const char *s) {
  void *owner = (void *)(((const sp_str_hdr *)(s - 1)) - 1)->next;
  if (!owner || !((sp_gc_hdr *)((char *)owner - sizeof(sp_gc_hdr)))->frozen) return FALSE;
#ifdef SP_THREADS
  /* pairs with the release fence in sp_String_freeze: a frozen payload's
     bytes and header are the ones its owner last wrote */
  SP_ATOMIC_FENCE(__ATOMIC_ACQUIRE);
#endif
  return TRUE;
}
/* 0xf1 = heap string frozen by an explicit .freeze call.
   Unlike 0xff (rodata literal) this marker lives in a malloc'd buffer
   so sp_str_freeze_val can set it.  The frozen? predicate and mutation
   guards check for 0xf1; plain rodata 0xff literals are NOT reported
   as frozen (they behave as immutable value-semantics objects).
   0xfa is a frozen view inside a collectible String object. */
static inline sp_bool sp_str_is_frozen_val(const char *s) {
  if (!s) return TRUE;
  unsigned char m = ((const unsigned char *)s)[-1];
  /* One test for 0xf1, 0xfa and 0xfd, using bits of m - 0xf1. */
  unsigned d = (unsigned)m - SP_STR_MARKER_FROZEN;
  if (d > 12u || !((0x1201u >> d) & 1u)) return FALSE;
  if (SP_UNLIKELY(m == SP_STR_MARKER_PAYLOAD)) return sp_str_fd_owner_frozen(s);
  return TRUE;
}
static inline sp_bool sp_str_is_locked(const char *s) {
  const struct sp_String_s *owner = sp_str_fd_owner(s);
  return owner && owner->temporarily_locked;
}
SP_NORETURN void sp_raise_locked_str(void);
static inline void sp_str_check_mutable(const char *s) {
  if (sp_str_is_locked(s)) sp_raise_locked_str();
  if (sp_str_is_frozen_val(s)) sp_raise_frozen_str(s);
}
/* A String a runtime object keeps past the call (a File's path, a
   MatchData's target): under the one representation, bytes that are a live
   payload's view (0xfd, of a handle that is not frozen) are copied, since
   the handle changes under the hold, where CRuby's object keeps what it was
   given then. Any other bytes are kept as they are. */
const char *sp_str_keep_copy(const char *s);
static inline const char *sp_str_keep(const char *s) {
  return s && ((const unsigned char *)s)[-1] == SP_STR_MARKER_PAYLOAD && !sp_str_fd_owner_frozen(s) ? sp_str_keep_copy(s) : sp_str_retained(s);
}
/* A String key as a Hash stores it: an unfrozen String is copied into a frozen
   handle, so a later `<<` or setbyte on the caller's string cannot move the key
   (CRuby's rb_hash_key_str). A frozen or literal key is stored as is, and so
   is the payload of a frozen String handle (0xfd, whose header's `next` is
   the owning handle, sp_fd_own): nothing can change or move it any more,
   the mark of the key reaches the handle, and the key is that String itself,
   as CRuby keys a frozen String. The copy can collect, which clears the
   write barrier's record of the hash: the caller issues its barrier again
   before storing. */
/* The frozen key that copy is, made from `len` bytes at `data` (binary when
   `bin`): a String key the Hash stores as is. The data must stay put while
   it allocates. (one representation: the copy is a frozen handle's payload,
   so the key's handle, sp_String_key_handle, is that one String each time) */
const char *sp_hash_key_from_bytes(const char *data, size_t len, int bin);
/* The same frozen key made from a marked Spinel String: the source is
   rooted across the copy and a verified cached hash is carried to it. */
const char *sp_hash_key_from_str(const char *s);
/* Hash keys and MatchData subjects both retain a frozen snapshot.
   Reuse a frozen owner only if this view is still its live payload. */
static inline const char *sp_str_frozen_snapshot(const char *s) {
  /* Static byte results are unfrozen too; storage that cannot be modified
     is not itself the frozen String object a Hash key must be. A 0xfd
     payload a concurrent replace has swapped out of its owner (retired
     to 0xf9, or a stale inline payload after a grow) also reads frozen
     through that owner, but its bytes are the pre-replace snapshot while
     its handle answers the new bytes: copy it, as a mutable key. */
  if (!s) return s;
  if (sp_str_is_frozen_val(s)) {
    unsigned char m = sp_str_marker_load(s);
    if (m == SP_STR_MARKER_RETIRED) return sp_hash_key_from_str(s);
    if (m == SP_STR_MARKER_PAYLOAD) {
      const struct sp_String_s *o = sp_str_fd_owner(s);
      if (!o || o->data != s) return sp_hash_key_from_str(s);
    }
    return s;
  }
  return sp_hash_key_from_str(s);
}
static inline const char *sp_hash_key_str(const char *s) { return sp_str_frozen_snapshot(s); }

/* ---- relocated from spinel_rt.h: integer add/sub/mul overflow-check
   helpers (still static inline, pure textual move) used by lib/sp_cold.c's
   sp_int_pow. ---- */
/* the builtin, C23 <stdckdint.h> or a range check, per sp_compat.h */
static inline sp_bool sp_int_add_overflow_p(sp_int a, sp_int b, sp_int *r) {
  return sp_ckd_add_iptr(a, b, r);
}
static inline sp_bool sp_int_sub_overflow_p(sp_int a, sp_int b, sp_int *r) {
  return sp_ckd_sub_iptr(a, b, r);
}
static inline sp_bool sp_int_mul_overflow_p(sp_int a, sp_int b, sp_int *r) {
  return sp_ckd_mul_iptr(a, b, r);
}

/* ---- Integer leaf-op prototypes (bodies relocated to lib/sp_cold.c):
   chr/digits/bit_length/bit_range/to_s_base/opt variants/pow. ---- */
const char *sp_int_chr(sp_int n);
const char *sp_int_chr_utf8(sp_int n);
const char *sp_int_chr_ascii(sp_int n);
const char *sp_int_chr_binary(sp_int n);
const char *sp_int_chr_enc(sp_int n, sp_RbVal enc);
/* Integer#chr validates the codepoint before an encoding conversion can run Ruby. */
sp_int sp_int_chr_code(sp_int n);
const char *sp_int_chr_encode(sp_int checked, sp_RbVal enc);
const char *sp_int_codepoint_to_str(sp_int n);
const char *sp_int_codepoint_to_str_in(const char *recv, sp_int n);
sp_IntArray *sp_int_digits(sp_int n, sp_int base);
sp_int sp_int_bit_length(sp_int n);
sp_int sp_int_bit_range(sp_int n, sp_int start, sp_int len);
const char *sp_int_interp(sp_oint n);   /* interpolation: nil is "" */
const char *sp_int_to_s_base(sp_int n, sp_int base);
const char *sp_int_opt_inspect(sp_oint v);   /* "nil" for nil */
const char *sp_int_opt_to_s(sp_oint v);      /* "" for nil */
sp_int sp_int_pow(sp_int base, sp_int exp);

/* ---- Float leaf-op prototypes (bodies relocated to lib/sp_cold.c). ---- */
const char *sp_float_opt_inspect(sp_ofloat v);
const char *sp_float_opt_to_s(sp_ofloat v);
sp_int sp_float_denominator(sp_float f);
sp_RbVal sp_float_numerator(sp_float f);
/* Float#to_i: an in-range, non-NaN value is a C truncation, done inline;
   NaN (which fails both tests), Infinity and an out-of-range value go to the
   raising body in sp_cold.c. The range is exactly the one that body checks. */
sp_int sp_float_to_i_checked_slow(sp_float f);
static inline sp_int sp_float_to_i_checked(sp_float f) {
  if (SP_LIKELY(f >= (sp_float)INTPTR_MIN && f < -(sp_float)INTPTR_MIN)) return (sp_int)f;
  return sp_float_to_i_checked_slow(f);
}

/* Machine-integer arguments use NUM2LONG's RangeError, unlike Float#to_i. */
SP_NORETURN SP_COLD void sp_float_arg_range_error(sp_float f);
static inline void sp_float_arg_check(sp_float f) {
  if (SP_UNLIKELY(!(f >= (sp_float)INTPTR_MIN && f < -(sp_float)INTPTR_MIN)))
    sp_float_arg_range_error(f);
}
static inline sp_int sp_float_arg_i(sp_float f) {
  sp_float_arg_check(f);
  return (sp_int)f;
}

/* ---- forward declarations for pointer-only box params (full types stay
   opaque to lib/sp_alloc.h -- these box functions only store the pointer). ---- */
typedef struct sp_Bigint sp_Bigint;               /* full def: spinel_rt.h bigint block */
typedef struct sp_OpenStruct_s sp_OpenStruct;      /* full def: spinel_rt.h (SymPolyHash-backed) */
typedef struct { sp_float utime, stime, cutime, cstime; } sp_Tms;
/* Addrinfo: one resolved endpoint. Immutable; the strings are GC-managed. */
typedef struct {
  const char *ip;        /* numeric address, or the path for AF_UNIX */
  const char *afname;    /* "AF_INET" / "AF_INET6" / "AF_UNIX", for #inspect */
  sp_int afamily;       /* the AF_* value, which is what #afamily answers */
  sp_int pfamily;       /* the PF_* value (#pfamily): the address's family, or
                           the one Addrinfo.new was given, PF_UNSPEC for none */
  sp_int port;
  sp_int socktype;      /* SOCK_STREAM / SOCK_DGRAM */
  sp_int protocol;
  const char *canon;     /* the host name it was resolved from, which #inspect
                            shows in parentheses; NULL for a numeric address */
  const char *raw;       /* a family with no IP or path (an interface's
                            AF_PACKET or AF_LINK address): its sockaddr's
                            bytes, with ip the text #inspect_sockaddr shows;
                            NULL for any other */
  const char *canonname; /* the name getaddrinfo(3) answered for AI_CANONNAME;
                            NULL without it */
} sp_Addrinfo;
/* Socket::Option: what #getsockopt answers. Spinel carries the integer-valued
   options only, so the payload is the int itself rather than a byte string. */
/* data: the option's bytes (a BINARY String), as getsockopt(2) answers them */
typedef struct { sp_int family, level, optname; const char *data; } sp_SockOpt;

/* ---- Box/Encoding helpers relocated from spinel_rt.h: hot-ish ones
   (sp_box_class 7x / sp_box_nullable_obj 64x / sp_box_int_array 24x /
   sp_box_float_array 12x / sp_box_str_array 5x / sp_box_range 4x in
   optcarrot) stay static inline (pure textual move, no codegen change);
   sp_encoding_name/_inspect/_eq (0 uses) ride along since sp_box_encoding
   needs sp_encoding_name. ---- */
static inline sp_RbVal sp_box_class_name(const char *name) { sp_RbVal r; r.tag = SP_TAG_CLASS; r.cls_id = SP_CLASS_BY_NAME; r.v.s = name; return r; }
/* box a sp_Class into a poly slot (a name-backed class boxes by name). */
static inline sp_RbVal sp_box_class(sp_Class c) { if (sp_class_nil_p(c)) return sp_box_nil(); if (c.name) return sp_box_class_name(c.name); sp_RbVal r; r.tag = SP_TAG_CLASS; r.cls_id = (int)c.cls_id; r.v.i = c.cls_id; return r; }
/* Regexp.escape(s) / Regexp.quote(s) -- prefix every regex metachar
   and whitespace byte with a single backslash, returning a heap
   string that callers can feed into `Regexp.new(...)` to match the
   original bytes literally. Matches CRuby's rb_reg_quote for the
   ASCII range (the only range Spinel's regex engine indexes today,
   so multibyte passes through unchanged).

   The metachars covered: \\ . ? * + ^ $ | ( ) [ ] { } # -
   The whitespace covered: ' ' \t \n \r \f \v
   Everything else copies byte-for-byte. */
static inline sp_RbVal sp_box_nullable_obj(void *p, int cls_id) { return p ? sp_box_obj(p, cls_id) : sp_box_nil(); }
/* Same, for a class that has subclasses: the id the object itself carries (its
   first field) beats the static one, so an inherited method boxing `self`
   publishes the actual class rather than the one that defined the method. */
static inline sp_RbVal sp_box_nullable_obj_dyn(void *p, int cls_id) {
  (void)cls_id;
  return p ? sp_box_obj(p, (int)*(sp_int *)p) : sp_box_nil();
}
/* Built-in pointer boxes -- share SP_TAG_OBJ with a reserved negative
   cls_id so the dispatch path is uniform. */
static inline sp_RbVal sp_box_int_array(void *p)   { return sp_box_obj(p, SP_BUILTIN_INT_ARRAY); }
static inline sp_RbVal sp_box_float_array(void *p) { return sp_box_obj(p, SP_BUILTIN_FLT_ARRAY); }
static inline sp_RbVal sp_box_str_array(void *p)   { return sp_box_obj(p, SP_BUILTIN_STR_ARRAY); }
/* A boxed typed array that became a general one (sp_types.h) as the general
   Array's box; any other value as it is (sp_arr_res). A boxed reader of an
   array takes a typed one's elements after it. */
sp_RbVal sp_arr_forward(sp_RbVal v);                        /* a boxed typed array becomes a general one in place */
sp_RbVal sp_arr_for_store(sp_RbVal v, sp_RbVal val);        /* ...when it cannot hold val */
sp_RbVal sp_arr_widen_for_store(sp_RbVal v, sp_RbVal val);
sp_RbVal sp_arr_for_store_all(sp_RbVal v, sp_PolyArray *xs);
void sp_typed_fwd_scan(void *p);            /* lib/sp_array.c */
void *sp_typed_fwd_get(void *p);
void sp_typed_fwd_put(void *p, void *pa);
/* Has any typed array forwarded yet (sp_typed_fwd_put sets it, and nothing
   clears it)? A program whose arrays never do asks this one word at each
   boxed read, not the array's header. */
extern int sp_arr_fwd_any;
static SP_INLINE int sp_typed_fwds(void *p) {
  return SP_EXPECT(sp_arr_fwd_any, 0) && ((sp_gc_hdr *)((char *)p - sizeof(sp_gc_hdr)))->scan == sp_typed_fwd_scan;
}
sp_RbVal sp_arr_res_slow(sp_RbVal v);   /* lib/sp_array.c */
/* A boxed value as its reader takes it: the general Array of a typed array
   that forwards, else the value. Only the flag's test is inline, so a reader
   inlined into a program's hot loop stays the size it was. */
static SP_INLINE sp_RbVal sp_arr_res(sp_RbVal v) {
  if (SP_EXPECT(sp_arr_fwd_any, 0)) return sp_arr_res_slow(v);
  return v;
}
/* sp_Range is a 16-byte value type that doesn't fit in sp_RbVal's union
   (max 8 bytes). When a Range crosses into a poly slot (heterogeneous
   hash / array / param / ivar), copy it onto the GC heap and box the
   pointer via SP_BUILTIN_RANGE. The Range has no internal pointer fields
   so no scanner is needed. */
static inline sp_RbVal sp_box_range(sp_Range v) {
  sp_Range *p = (sp_Range *)sp_gc_alloc(sizeof(sp_Range), NULL, NULL);
  *p = v;
  return sp_box_obj(p, SP_BUILTIN_RANGE);
}
static inline const char*sp_encoding_name(sp_Encoding e){return e.name?e.name:sp_str_empty;}
int sp_enc_dummy(const char *name);          /* Encoding#dummy? by canonical name (lib/sp_cold.c) */
/* Encoding#inspect: the binary encoding reads "BINARY (ASCII-8BIT)" since Ruby 3.4 */
/* (CRuby marks an encoding not yet loaded "#<Encoding:Shift_JIS (autoload)>"
   until it is used; every encoding here is one table row, none loaded later,
   so no inspect carries the mark) */
static inline const char *sp_encoding_inspect_name(const char *n) {
  if (!strcmp(n, "ASCII-8BIT")) return sp_sprintf("#<Encoding:BINARY (ASCII-8BIT)>");
  return sp_sprintf(sp_enc_dummy(n) ? "#<Encoding:%s (dummy)>" : "#<Encoding:%s>", n);
}
static inline const char*sp_encoding_inspect(sp_Encoding e){return sp_encoding_inspect_name(sp_encoding_name(e));}
static inline sp_bool sp_encoding_eq(sp_Encoding a,sp_Encoding b){const char*an=sp_encoding_name(a);const char*bn=sp_encoding_name(b);return strcmp(an,bn)==0;}

/* ---- Box helper prototypes (0 optcarrot uses; bodies in lib/sp_cold.c). ---- */
/* An element of an Integer or Float array boxed for a poly container: the
   element, or nil where the array's bitmap says so. `nf` is the array's
   nilbits pointer read once ahead of the loop (SP_MAY_NIL), so an array that
   never held a nil boxes its elements as they are; `pi` is the PHYSICAL slot
   (start + i for an IntArray). */
#define sp_box_int_nf(nf, pi, v) ((nf) && sp_nilbit_get((nf), (pi)) ? sp_box_nil() : sp_box_int(v))
#define sp_box_float_nf(nf, pi, v) ((nf) && sp_nilbit_get((nf), (pi)) ? sp_box_nil() : sp_box_float(v))
sp_RbVal sp_box_bigint(sp_Bigint *b);
/* A bigint slot's nil is NULL (the compiler's nil_value for TY_BIGINT), so a
   nilable bigint boxes as nil rather than as a truthy Integer printing 0. */
static inline sp_RbVal sp_box_bigint_or_nil(sp_Bigint *b) { return b ? sp_box_bigint(b) : sp_box_nil(); }
/* A 64-bit value as a Ruby Integer: the sp_int when it fits, a Bignum when
   it does not (a checksum, an unpacked quad, a parsed literal on a 32-bit
   sp_int). What a package answers as :any for a value that may be wide. */
sp_RbVal sp_box_i64(int64_t v);
/* The same for an unsigned one: past 2**63-1 it is a Bignum on every
   target, where its bits read as int64 were a negative number. */
sp_RbVal sp_box_u64(uint64_t v);
/* A proven Integer: its own box. A nil is out of band (sp_oint), so no word
   of an sp_int is reserved for it and the minimum word boxes as any other. */
static inline sp_RbVal sp_box_int_nn(sp_int v) { return sp_box_int(v); }
/* the inverse: a boxed Integer (or Float) as a 64-bit value, a Bignum through
   its low 64 bits, for a package parameter that may be wider than sp_int */
int64_t sp_unbox_i64(sp_RbVal v);
sp_RbVal sp_box_encoding(sp_Encoding e);
sp_RbVal sp_encoding_find(sp_RbVal v);
int sp_enc_ascii_compat(const char *name);   /* Encoding#ascii_compatible? by canonical name (lib/sp_cold.c) */
sp_RbVal sp_encoding_default_external(void);
sp_RbVal sp_File_external_encoding(void *f);   /* IO#external_encoding (lib/sp_cold.c) */
sp_RbVal sp_encoding_default_internal(void);
sp_RbVal sp_encoding_set_default_external(sp_RbVal v);
sp_RbVal sp_encoding_set_default_internal(sp_RbVal v);
sp_PolyArray *sp_encoding_list(void);
sp_StrArray *sp_encoding_names_of(sp_RbVal e);   /* Encoding#names */
sp_StrArray *sp_encoding_name_list(void);
sp_StrStrHash *sp_encoding_aliases(void);
/* force_encoding's tag for an Encoding or a name known at run time */
int sp_force_encoding_mode(sp_RbVal enc);
sp_RbVal sp_box_nullable_str(const char *v);
sp_RbVal sp_box_foreign_ptr(void *p);
sp_RbVal sp_box_regexp(void *p);
sp_RbVal sp_box_sym_array(void *p);
sp_RbVal sp_box_ptr_array(void *p);
/* Box a pointer array by reference, stamping what its elements are so the poly
   paths can read, render and refuse stores faithfully (#4486). */
static inline sp_RbVal sp_box_ptr_array_k(void *p, int kind, int cls) {
  if (!p) return sp_box_nil();
  sp_PtrArray *a = (sp_PtrArray *)p;
  if (a->elem_kind == SP_PTR_ELEM_UNKNOWN) { a->elem_kind = kind; a->elem_cls = cls; }
  return sp_box_obj(p, SP_BUILTIN_PTR_ARRAY);
}
sp_RbVal sp_box_method(void *p);
sp_RbVal sp_box_complex(sp_Complex v);
sp_RbVal sp_box_rational(sp_Rational v);
sp_RbVal sp_box_timev(sp_Time v);
sp_RbVal sp_box_time(sp_Time *p);   /* a Time is boxed as itself */
/* A Range of Times: a heap object holding its two Times, either NULL for an
   open end. It is never iterated (CRuby's TypeError); its readers and its
   membership tests compare the endpoints. */
typedef struct { sp_Time *first; sp_Time *last; sp_int excl; sp_int unfrozen; } sp_TimeRange;
sp_TimeRange *sp_trange_new(sp_Time *first, sp_Time *last, sp_int excl);
sp_RbVal sp_box_trange(sp_TimeRange *r);
sp_RbVal sp_trange_begin_v(const sp_TimeRange *r);
sp_RbVal sp_trange_end_v(const sp_TimeRange *r);
sp_RbVal sp_trange_first_v(const sp_TimeRange *r);
sp_RbVal sp_trange_last_v(const sp_TimeRange *r);
sp_TimeRange *sp_trange_copy(const sp_TimeRange *r, int keep_frozen);
sp_bool sp_trange_cover_any(const sp_TimeRange *r, sp_RbVal v);
sp_RbVal sp_trange_to_a(const sp_TimeRange *r);
sp_RbVal sp_trange_count(const sp_TimeRange *r);
sp_RbVal sp_trange_min_v(const sp_TimeRange *r);
sp_RbVal sp_trange_max_v(const sp_TimeRange *r);
sp_bool sp_trange_cover(const sp_TimeRange *r, const sp_Time *t);
sp_bool sp_trange_cover_poly(const sp_TimeRange *r, sp_RbVal v);
sp_bool sp_trange_cover_range(const sp_TimeRange *r, const sp_TimeRange *o);
sp_bool sp_trange_eq(const sp_TimeRange *a, const sp_TimeRange *b);
sp_bool sp_trange_overlap(const sp_TimeRange *a, const sp_TimeRange *b);
sp_bool sp_trange_overlap_poly(const sp_TimeRange *a, sp_RbVal b);
sp_int sp_trange_hash(const sp_TimeRange *r);
const char *sp_trange_to_s(const sp_TimeRange *r);
const char *sp_trange_inspect(const sp_TimeRange *r);
void sp_trange_iterate_raise(void);
/* Range#step(n) over Times: n seconds a step; nothing for n <= 0, CRuby's
   ArgumentError from a beginless Range. The blockless form answers the Times
   it walks, so an endless one is refused there */
void sp_trange_step_check(const sp_TimeRange *r);
void sp_trange_step_check_blk(const sp_TimeRange *r);
sp_bool sp_trange_step_more(const sp_TimeRange *r, const sp_Time *t);
sp_bool sp_trange_step_on(const sp_TimeRange *r, const sp_Time *t, double secs);
sp_Time *sp_trange_step_next(const sp_TimeRange *r, const sp_Time *t, double secs);
/* A Range of the program's objects whose class defines <=> (a Date): a heap
   object holding its two ends boxed, nil for an open end. Its comparisons
   run through sp_poly_cmp in the generated TU (spinel_rt.h), which reaches
   the class's own <=>; it is not iterated here (no succ walk). */
/* wbuf/wcur/wnext/wdone: a walker's members pulled so far (sp_orange_walker), NULL on a Range itself */
typedef struct { sp_RbVal first; sp_RbVal last; sp_int excl; sp_int unfrozen;
                 sp_PolyArray *wbuf; sp_RbVal wcur; sp_int wnext; sp_int wdone; } sp_ObjRange;
sp_ObjRange *sp_orange_new(sp_RbVal first, sp_RbVal last, sp_int excl);
/* What an instance of a program's subclass of Range starts with: its Range,
   of the kind its ends made it (`kind`, the SP_BUILTIN_*RANGE id the
   instance is boxed with), so a pointer to the instance is a pointer to
   that Range and the runtime's boxed Range paths take it as one. Before its
   `initialize` gives it its ends (`set`) it is `nil..nil`, as CRuby's
   allocated Range is. It is not frozen, as CRuby's is not. */
typedef struct {
  union { sp_Range i; sp_FloatRange f; sp_StrRange s; sp_TimeRange t; sp_ObjRange o; } u;
  sp_int kind;
  sp_int set;     /* SP_RANGESUB_* */
} sp_RangeSub;
#define SP_RANGESUB_SET   1   /* its initialize has given it its ends */
#define SP_RANGESUB_BOXED 2   /* it was boxed before that, as the Integer Range `nil..nil` is */
void sp_RangeSub_init_embedded(sp_RangeSub *r);
void sp_RangeSub_scan(void *p);
void *sp_rangesub_set(void *p, sp_RbVal rng);
sp_RbVal sp_rangesub_plain(void *p);
sp_RbVal sp_range_allocate(void);
const char *sp_RangeSub_to_s(sp_RangeSub *r);
const char *sp_RangeSub_inspect(sp_RangeSub *r);
void sp_rangesub_copy(sp_RangeSub *d, const sp_RangeSub *o, int mode);
void sp_rangesub_set_frozen(sp_RangeSub *d, int fz);   /* a new copy's frozen state */
sp_RbVal sp_box_orange(sp_ObjRange *r);
sp_RbVal sp_orange_first(const sp_ObjRange *r);
sp_RbVal sp_orange_last(const sp_ObjRange *r);
sp_ObjRange *sp_orange_copy(const sp_ObjRange *r, int keep_frozen);
const char *sp_orange_to_s(const sp_ObjRange *r);
const char *sp_orange_inspect(const sp_ObjRange *r);
/* a boxed Range of Times asked one of its methods by name (the poly dispatch) */
sp_RbVal sp_trange_send(sp_TimeRange *r, const char *name, int argc, sp_RbVal a0);
sp_RbVal sp_box_tms(sp_Tms v);
struct sp_ProcessStatus_s;   /* forward decl for the box helper */
sp_RbVal sp_box_process_status(struct sp_ProcessStatus_s *v);
sp_RbVal sp_box_addrinfo(sp_Addrinfo *v);
sp_RbVal sp_box_sockopt(sp_SockOpt *v);
void sp_addrinfo_scan(void *p);
sp_RbVal sp_box_openstruct(sp_OpenStruct *o);

/* Class#freeze and #frozen? share process-wide state by class id. */
#include "sp_rtclass.h"
void sp_class_freeze_id(sp_int cls_id);
sp_bool sp_class_frozen_id(sp_int cls_id);
/* The slot a builtin class value's class-level instance variables live in
   (a `class Class` reopening's methods run on every one), among nb +
   SP_CIV_NAMED_SLOTS: its id's for a class with one below zero, a slot
   given at first use for a class the value names, 0 for any other. */
#define SP_CIV_NAMED_SLOTS 256
sp_int sp_class_civ_slot(sp_Class k, sp_int nb);

/* ---- rounding helpers relocated from spinel_rt.h (0 optcarrot uses). ---- */
sp_float sp_round_half_even(sp_float x);
sp_float sp_round_half_down(sp_float x);

/* ---- BigRational (Bignum-denominator Rational, #2469): 0 optcarrot
   uses. sp_Bigint is forward-declared above (box_bigint); the specific
   sp_bigint_* ops below are resolved at the final link against the
   generated TU, same as sp_sprintf. ---- */
typedef struct { sp_Bigint *num, *den; } sp_BigRational;
int sp_bigint_sign(sp_Bigint *b);
sp_Bigint *sp_bigint_sub(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_new_int(int64_t v);
sp_Bigint *sp_bigint_new_double(double d);
int64_t sp_bigint_to_int(sp_Bigint *b);
intptr_t sp_bigint_bit_length(sp_Bigint *b);
int sp_bigint_even_p(sp_Bigint *b);
sp_Bigint *sp_bigint_gcd(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_div(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_add(sp_Bigint *a, sp_Bigint *b);
sp_Bigint *sp_bigint_mul(sp_Bigint *a, sp_Bigint *b);
int sp_bigint_cmp(sp_Bigint *a, sp_Bigint *b);
/* Bignum <=> where a NULL is nil: 2 for nil against a number, 0 for nil against nil */
static inline int sp_bigint_cmp_nilable(sp_Bigint *a, sp_Bigint *b) { if (!a || !b) return a == b ? 0 : 2; int c = sp_bigint_cmp(a, b); return (c > 0) - (c < 0); }
char *sp_str_alloc_ext(size_t len);   /* non-inline sp_str_alloc; see sp_alloc.c */
const char *sp_bigint_to_s(sp_Bigint *b);
double sp_bigint_to_double(sp_Bigint *b);
void sp_brat_scan(void *p);
sp_RbVal sp_box_brat(sp_Bigint *num, sp_Bigint *den);
sp_RbVal sp_box_brat_norm(sp_Bigint *num, sp_Bigint *den);   /* promote: small when it fits */
sp_RbVal sp_brat_from_bigint(sp_Bigint *n);
const char *sp_brat_to_s(sp_BigRational *r);
const char *sp_brat_inspect(sp_BigRational *r);
sp_float sp_brat_to_f(sp_BigRational *r);
#if SP_USE_FLOAT32
double sp_brat_to_d(sp_BigRational *r);   /* the double sp_brat_to_f rounds to a float */
#else
#define sp_brat_to_d sp_brat_to_f                  /* (a double already) */
#endif
/* the exact integer quotients, each rounding the way its method does */
sp_Bigint *sp_brat_trunc_b(sp_BigRational *r);
sp_Bigint *sp_brat_floor_b(sp_BigRational *r);
sp_Bigint *sp_brat_ceil_b(sp_BigRational *r);
sp_Bigint *sp_brat_round_b(sp_BigRational *r);

/* ---- Marshal.dump/load helpers (lib/sp_marshal.c calls these): 0
   optcarrot uses. sp_marv_hash_new/set stay in spinel_rt.h instead of
   moving here -- they need sp_PolyPolyHash_new/set, which are hot
   (called there dozens of times) and
   whose home is the struct's own definition deep in spinel_rt.h, not
   this early header; de-static'ing them in place to reach two
   one-line marv wrappers would grow spinel_rt.h's non-static-body
   count for no real gain, so those two stay put instead. */
sp_RbVal sp_marv_arr_new(void);
void sp_marv_arr_push(sp_RbVal a, sp_RbVal v);
sp_RbVal sp_marv_box_complex(sp_RbVal re, sp_RbVal im);
sp_RbVal sp_marv_box_rational(sp_int n, sp_int d);
void sp_marv_raise(const char *cls, const char *msg);

/* ---- FFI array data pointers, array-kind length probe, sp_Class
   unboxing: relocated from spinel_rt.h (0 optcarrot uses). ---- */
const int64_t *sp_ffi_int_array_data(sp_RbVal v);
const double *sp_ffi_float_array_data(sp_RbVal v);
const int64_t *sp_PolyArray_ffi_int_data(sp_PolyArray *a);
const double *sp_PolyArray_ffi_float_data(sp_PolyArray *a);
sp_int sp_array_kind_len(sp_RbVal el);
sp_Class sp_unbox_class(sp_RbVal v);

#endif /* SP_ALLOC_H */
