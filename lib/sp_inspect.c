/* sp_inspect.c -- generic container #inspect (see sp_inspect.h).

   Walks a boxed array / hash via the hooks the generated TU installs
   (sp_json_kind/len/aref/hpair classify and iterate; sp_poly_inspect_fn recurses
   into elements/keys/values; sp_sym_name_fn renders a symbol key shorthand). No
   typed-container accessors are touched, so this stays clear of the hot hash
   probe path. The result is built with the shared sp_String builder. */
#include "sp_inspect.h"
#include "sp_string.h"   /* sp_String, sp_alloc.h, SP_GC_ROOT via sp_gc.h */
#include "sp_str.h"      /* sp_sym_inspect_key for the symbol hash-key short form */
#include "sp_array.h"    /* sp_PtrArray_to_poly / sp_PtrArray_inspect for sp_PtrArray_inspect_k */
#include <stdlib.h>   /* realloc for the growing path below */

/* The walk guard's per-worker path (see sp_inspect.h). It lives here because
   this archive unit is the one every side of the runtime already links for
   #inspect, and the guard has to be one set of frames shared by the generated
   translation unit, the archive and the carried packages -- a per-TU copy would
   let a walk that crosses the boundary forget where it had been. */
#ifndef SP_TLS_GROUP
SP_TLS sp_poly_recur_frame *sp_poly_recur_stack = NULL;
SP_TLS int sp_poly_recur_top = 0;
#endif
SP_TLS int sp_poly_recur_cap = 0;
SP_TLS unsigned sp_poly_recur_hash_cycles = 0;
/* Make room for at least `want` frames, doubling from 64. Off the hot path:
   a walk deep enough to reach the end of the buffer has already paid far more
   in its own recursion than this call costs. */
#define SP_POLY_RECUR_FIRST_CAP 64   /* frames; 1.5 KB, more than any real walk */
SP_COLD void sp_poly_recur_grow(int want) {
  int cap = sp_poly_recur_cap ? sp_poly_recur_cap : SP_POLY_RECUR_FIRST_CAP;
  while (cap < want) cap *= 2;
  sp_poly_recur_frame *f = (sp_poly_recur_frame *)
      realloc(sp_poly_recur_stack, sizeof(sp_poly_recur_frame) * (size_t)cap);
  if (!f) sp_oom_die();
  sp_poly_recur_stack = f;
  sp_poly_recur_cap = cap;
}

/* ---- the deep-walk index (SP_POLY_RECUR_SCAN, sp_inspect.h) ----
   Open addressing over the frames themselves: a slot names a frame by index
   and repeats its key, and is live only while that frame is still on the path
   with that key. A pop lowers sp_poly_recur_top and sp_poly_recur_ixtop and
   leaves the slots to go stale on their own; a lookup checks the frame, an
   insert may take a stale slot, and once the slots in use (live or stale) pass
   half the table it is rebuilt from the live frames at a quarter load. Nothing
   here runs until a walk is deeper than the scan budget. */
typedef struct { const void *a, *b; int kind, b_tag, frame; } sp_poly_recur_slot;
static SP_TLS sp_poly_recur_slot *sp_poly_recur_ix = NULL;
static SP_TLS int sp_poly_recur_ixcap = 0;    /* a power of two, or 0 before first use */
static SP_TLS int sp_poly_recur_ixused = 0;   /* slots holding a frame, live or stale */
SP_TLS int sp_poly_recur_ixtop = 0;

/* Multipliers for the slot hash: 2^64 / phi and two more odd constants of the
   same shape (xxHash's), so a pointer's bits spread across the word before the
   fold and the mask. Any odd multipliers would do; these are the usual ones. */
#define SP_POLY_RECUR_HASH_M1 0x9E3779B97F4A7C15ull
#define SP_POLY_RECUR_HASH_M2 0xC2B2AE3D27D4EB4Full
#define SP_POLY_RECUR_HASH_M3 0x165667B19E3779F9ull
#define SP_POLY_RECUR_IX_MIN  256   /* slots; an eighth full at the scan budget */
/* Callers guarantee a built table: sp_poly_recur_index rebuilds before any probe. */
static inline int sp_poly_recur_slot_of(int kind, const void *a, const void *b, int b_tag) {
  uint64_t h = ((uint64_t)(uintptr_t)a >> 4) * SP_POLY_RECUR_HASH_M1
             ^ (uint64_t)(uintptr_t)b * SP_POLY_RECUR_HASH_M2
             ^ (((uint64_t)(uint32_t)kind << 32) | (uint32_t)b_tag) * SP_POLY_RECUR_HASH_M3;
  h ^= h >> 32;
  return (int)(h & (uint64_t)(sp_poly_recur_ixcap - 1));
}
static inline int sp_poly_recur_slot_live(const sp_poly_recur_slot *s) {
  if (s->frame >= sp_poly_recur_top) return 0;
  const sp_poly_recur_frame *f = &sp_poly_recur_stack[s->frame];
  return f->a == s->a && f->b == s->b && f->b_tag == s->b_tag && f->kind == s->kind;
}
static void sp_poly_recur_ix_insert(int frame) {
  const sp_poly_recur_frame *f = &sp_poly_recur_stack[frame];
  int mask = sp_poly_recur_ixcap - 1;
  int i = sp_poly_recur_slot_of(f->kind, f->a, f->b, f->b_tag);
  for (;;) {
    sp_poly_recur_slot *s = &sp_poly_recur_ix[i];
    if (s->frame < 0) { sp_poly_recur_ixused++; break; }
    if (!sp_poly_recur_slot_live(s)) break;   /* a stale slot is free */
    i = (i + 1) & mask;
  }
  sp_poly_recur_ix[i].a = f->a;
  sp_poly_recur_ix[i].b = f->b;
  sp_poly_recur_ix[i].kind = f->kind;
  sp_poly_recur_ix[i].b_tag = f->b_tag;
  sp_poly_recur_ix[i].frame = frame;
}
SP_COLD static void sp_poly_recur_ix_rebuild(int frames) {
  int cap = SP_POLY_RECUR_IX_MIN;
  while (cap < frames * 4) cap *= 2;
  if (cap != sp_poly_recur_ixcap) {
    free(sp_poly_recur_ix);
    sp_poly_recur_ix = (sp_poly_recur_slot *)malloc(sizeof(sp_poly_recur_slot) * (size_t)cap);
    if (!sp_poly_recur_ix) sp_oom_die();
    sp_poly_recur_ixcap = cap;
  }
  for (int i = 0; i < cap; i++) sp_poly_recur_ix[i].frame = -1;
  sp_poly_recur_ixused = 0;
  sp_poly_recur_ixtop = 0;
}
void sp_poly_recur_index(void) {
  int top = sp_poly_recur_top;
  if (sp_poly_recur_ixused + (top - sp_poly_recur_ixtop) > sp_poly_recur_ixcap / 2)
    sp_poly_recur_ix_rebuild(top);
  for (int i = sp_poly_recur_ixtop; i < top; i++) sp_poly_recur_ix_insert(i);
  sp_poly_recur_ixtop = top;
}
int sp_poly_recur_seen_deep_tagged(int kind, const void *a, const void *b, int b_tag) {
  /* a fiber switch (sp_exc_ctx_load) puts other frames under the index, and
     the first deep lookup of a worker finds no table at all */
  if (sp_poly_recur_ixcap == 0 || sp_poly_recur_ixtop < sp_poly_recur_top) sp_poly_recur_index();
  int mask = sp_poly_recur_ixcap - 1;
  int i = sp_poly_recur_slot_of(kind, a, b, b_tag);
  for (;;) {
    const sp_poly_recur_slot *s = &sp_poly_recur_ix[i];
    if (s->frame < 0) return 0;
    if (s->a == a && s->b == b && s->b_tag == b_tag && s->kind == kind && sp_poly_recur_slot_live(s)) return 1;
    i = (i + 1) & mask;
  }
}
int sp_poly_recur_seen_deep(int kind, const void *a, const void *b) {
  return sp_poly_recur_seen_deep_tagged(kind, a, b, SP_TAG_OBJ);
}

/* ---- the Set package's walks (prototypes and kinds in sp_inspect.h) ---- */
static sp_int sp_poly_recur_enter(int kind, const void *a, const void *b) {
  if (sp_poly_recur_seen(kind, a, b)) return -1;
  return sp_poly_recur_push(kind, a, b);
}
sp_int sp_poly_recur_enter_inspect(sp_RbVal set) {
  return sp_poly_recur_enter(SP_POLY_RECUR_SET_INSPECT, set.v.p, NULL);
}
sp_int sp_poly_recur_enter_eq(sp_RbVal set, sp_RbVal other) {
  return sp_poly_recur_enter(SP_POLY_RECUR_SET_EQ, set.v.p, other.v.p);
}
sp_int sp_poly_recur_enter_flatten(sp_RbVal set) {
  /* the Ruby raises on -1; as in the runtime's flatten, the walk's own frames
     go before the raise (sp_poly_recur_drop_kind) */
  if (sp_poly_recur_seen(SP_POLY_RECUR_SET_FLATTEN, set.v.p, NULL)) {
    sp_poly_recur_drop_kind(SP_POLY_RECUR_SET_FLATTEN);
    return -1;
  }
  return sp_poly_recur_push(SP_POLY_RECUR_SET_FLATTEN, set.v.p, NULL);
}
sp_int sp_poly_recur_enter_hash(sp_RbVal set) {
  if (sp_poly_recur_seen(SP_POLY_RECUR_SET_HASH, set.v.p, NULL)) {
    sp_poly_recur_hash_cycles++;
    return -1;
  }
  return sp_poly_recur_push(SP_POLY_RECUR_SET_HASH, set.v.p, NULL);
}
/* The mark comes back from Ruby, where anyone can spell the module's name. One
   this path never handed out to a Set walk -- outside the frames, or naming a
   frame of the runtime's own -- is ignored rather than moving the depth under
   a walk that is still running. A Set walk's own mark whose frame a handler
   has already dropped is beyond top, and ignored the same way. */
void sp_poly_recur_leave(sp_int mark) {
  if (mark < 0 || mark >= sp_poly_recur_top) return;
  int kind = sp_poly_recur_stack[mark].kind;
  if (kind != SP_POLY_RECUR_SET_INSPECT && kind != SP_POLY_RECUR_SET_EQ &&
      kind != SP_POLY_RECUR_SET_FLATTEN && kind != SP_POLY_RECUR_SET_HASH) return;
  sp_poly_recur_pop((int)mark);
}

/* Stack-backed, GC-rooted scratch buffer for sp_inspect_container:
   stays on the stack for short outputs (<= 256 bytes) and spills on demand to
   a GC-allocated string (zero malloc, zero finalizer, 100% unwind-safe if a
   nested #inspect raises). */
typedef struct {
  char *buf;
  size_t len;
  size_t cap;
  char *gbuf;
  char sb[256];
} sp_ibuf;

static SP_NOINLINE void sp_ibuf_grow(sp_ibuf *b, size_t need) {
  if (need > SIZE_MAX - b->len) sp_oom_die();
  size_t min_cap = b->len + need;
  size_t nc = b->cap;
  while (nc < min_cap) {
    if (nc > SIZE_MAX / 2) { nc = min_cap; break; }
    nc *= 2;
  }
  char *nb = sp_str_alloc(nc);
  if (b->len) memcpy(nb, b->buf, b->len);
  b->buf = nb;
  b->gbuf = nb;
  b->cap = nc;
}

static inline void sp_ibuf_ensure(sp_ibuf *b, size_t need) {
  if (SP_UNLIKELY(need > b->cap - b->len)) sp_ibuf_grow(b, need);
}

static inline void sp_ibuf_append_mem(sp_ibuf *b, const char *p, size_t n) {
  sp_ibuf_ensure(b, n);
  if (n) { memcpy(b->buf + b->len, p, n); b->len += n; }
}

static inline void sp_ibuf_append_str(sp_ibuf *b, const char *s) {
  if (!s) return;
  size_t n = sp_str_byte_len(s);
  sp_ibuf_ensure(b, n);
  if (n) { memcpy(b->buf + b->len, s, n); b->len += n; }
}

/* Matches sp_sym_inspect_key's label rule in a single byte-exact pass:
   identifier (ASCII letter/_/high byte, followed by ASCII alnum/_/high byte)
   with optional trailing ? or !, and no embedded NULs. */
static inline int sp_sym_label_p(const char *p, size_t len) {
  if (!p || len == 0) return 0;
  unsigned char c = (unsigned char)p[0];
  if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80)) return 0;
  size_t end = len;
  unsigned char last = (unsigned char)p[len - 1];
  if (last == '?' || last == '!') end--;
  for (size_t i = 1; i < end; i++) {
    c = (unsigned char)p[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_' || c >= 0x80)) return 0;
  }
  return 1;
}

/* Format a single element/value into b. Scalars (Int/Nil/Bool/Symbol) format
   inline with zero temporary GC allocations; Objects/Strings/etc. dispatch
   through sp_poly_inspect_fn so reopened String#inspect and custom #inspect
   work identically. `tmp_root` keeps any returned GC string rooted across a
   buffer growth. */
static inline void sp_ibuf_append_val(sp_ibuf *b, sp_RbVal val, const char **tmp_root) {
  /* (a program that reopens a builtin's #inspect renders even a scalar through sp_poly_inspect) */
  switch (sp_builtin_display_fn ? -1 : val.tag) {
    case SP_TAG_INT: {
      sp_ibuf_ensure(b, SP_W_INT_MAX);
      char *end = sp_w_int(b->buf + b->len, val.v.i);
      b->len = (size_t)(end - b->buf);
      return;
    }
    case SP_TAG_NIL:
      sp_ibuf_append_mem(b, "nil", 3);
      return;
    case SP_TAG_BOOL:
      if (val.v.b) sp_ibuf_append_mem(b, "true", 4);
      else         sp_ibuf_append_mem(b, "false", 5);
      return;
    case SP_TAG_SYM: {
      sp_sym sid = (sp_sym)val.v.i;
      if (sid == (sp_sym)-1) {
        sp_ibuf_append_mem(b, "nil", 3);
        return;
      }
      const char *name = sp_sym_name_fn ? sp_sym_name_fn(sid) : sp_str_empty;
      size_t nl = sp_str_byte_len(name);
      if (sp_sym_label_p(name, nl) || sp_sym_simple_p(name)) {
        *tmp_root = name;
        sp_ibuf_ensure(b, 1 + nl);
        b->buf[b->len++] = ':';
        if (nl) { memcpy(b->buf + b->len, name, nl); b->len += nl; }
      } else {
        const char *ins = sp_sym_inspect_name(name);
        *tmp_root = ins;
        sp_ibuf_append_str(b, ins);
      }
      return;
    }
    default: {
      const char *ins = sp_poly_inspect_fn(val);
      *tmp_root = ins;
      sp_ibuf_append_str(b, ins);
      return;
    }
  }
}

const char *sp_inspect_container(sp_RbVal v) {
  /* The container is live across allocations below; root it so a GC
     mid-inspect can't free it -- otherwise inspecting a freshly built,
     otherwise-unrooted collection (e.g. `p hash.flat_map { ... }`) is a
     use-after-free under GC pressure. */
  SP_GC_ROOT_RBVAL(v);
  int kind = sp_json_kind_fn ? sp_json_kind_fn(v) : 0;
  sp_int n = sp_json_len_fn ? sp_json_len_fn(v) : 0;
  /* A container reached from inside itself renders as the ellipsis and stops:
     CRuby prints [[...]] for `a << a` and {h: {...}} for `h[:h] = h`. The mark
     covers the loop below, so a SIBLING copy of the same object still renders
     in full -- only the one the walk is standing inside is elided. */
  if (sp_poly_recur_seen(SP_POLY_RECUR_INSPECT, v.v.p, NULL))
    return kind == 1 ? SPL("[...]") : SPL("{...}");
  if (n == 0) {
    char *r = sp_str_alloc(2);
    if (kind == 1) { r[0] = '['; r[1] = ']'; }
    else           { r[0] = '{'; r[1] = '}'; }
    sp_str_mark_ascii7(r);
    return kind == 1 ? r : sp_str_apply_encoding(r, SP_STR_US_ASCII);
  }
  sp_ibuf b;
  b.buf = b.sb;
  b.len = 0;
  b.cap = sizeof(b.sb);
  b.gbuf = NULL;
  SP_GC_ROOT_STR(b.gbuf);
  const char *tmp = NULL;
  SP_GC_ROOT_STR(tmp);
  int rmark = sp_poly_recur_push(SP_POLY_RECUR_INSPECT, v.v.p, NULL);
  int key_mode = SP_STR_US_ASCII;
  if (kind == 1) {  /* array: [e0, e1, ...] */
    sp_RbVal elem = sp_box_nil();
    SP_GC_ROOT_RBVAL(elem);
    b.buf[b.len++] = '[';
    for (sp_int i = 0; i < n; i++) {
      if (i) sp_ibuf_append_mem(&b, ", ", 2);
      elem = sp_json_aref_fn(v, i);
      sp_ibuf_append_val(&b, elem, &tmp);
    }
    sp_ibuf_append_mem(&b, "]", 1);
  } else {
    /* hash: {k => v, ...}, with the `sym: v` shorthand for a Symbol key. */
    sp_RbVal k = sp_box_nil(), val = sp_box_nil();
    SP_GC_ROOT_RBVAL(k);
    SP_GC_ROOT_RBVAL(val);
    b.buf[b.len++] = '{';
    for (sp_int i = 0; i < n; i++) {
      if (i) sp_ibuf_append_mem(&b, ", ", 2);
      sp_json_hpair_fn(v, i, &k, &val);
      if (k.tag == SP_TAG_SYM) {
        sp_sym sid = (sp_sym)k.v.i;
        if (sid == (sp_sym)-1) {
          sp_ibuf_append_mem(&b, "nil => ", 7);
        } else {
          const char *name = sp_sym_name_fn ? sp_sym_name_fn(sid) : sp_str_empty;
          size_t nl = sp_str_byte_len(name);
          if (sp_sym_label_p(name, nl)) {
            tmp = name;
            sp_ibuf_ensure(&b, nl + 2);
            memcpy(b.buf + b.len, name, nl);
            b.buf[b.len + nl] = ':';
            b.buf[b.len + nl + 1] = ' ';
            b.len += nl + 2;
          } else {
            tmp = sp_sym_inspect_key(name);
            sp_ibuf_append_str(&b, tmp);
            sp_ibuf_append_mem(&b, ": ", 2);
          }
        }
      } else {
        sp_ibuf_append_val(&b, k, &tmp);
        /* The first inspected key sets the encoding of an ASCII-only
           Hash rendering. Inline scalars have no temporary String. */
        if (i == 0 && tmp) key_mode = sp_str_encoding_mode_of(tmp);
        sp_ibuf_append_mem(&b, " => ", 4);
      }
      sp_ibuf_append_val(&b, val, &tmp);
    }
    sp_ibuf_append_mem(&b, "}", 1);
  }
  sp_poly_recur_pop(rmark);
  char *r = sp_str_alloc(b.len);
  memcpy(r, b.buf, b.len);
  if (kind != 1 && sp_bytes_all_ascii(r, b.len)) return sp_str_apply_encoding(r, key_mode);
  return r;
}

/* Array#inspect for heterogeneous poly arrays. Each element dispatches
   through sp_poly_inspect, so a mixed `[1, "x", :y]` renders
   `[1, "x", :y]` byte-for-byte identical to CRuby. NULL renders
   "nil" so callers that store a nil-returning slot (assoc/rassoc
   miss, etc.) round-trip cleanly through `.inspect`. */
const char *sp_PolyArray_inspect(sp_PolyArray *a) {
  if (!a) { char *r = sp_str_alloc(3); r[0] = 'n'; r[1] = 'i'; r[2] = 'l'; r[3] = 0; sp_str_set_len(r, 3); return r; }
  return sp_inspect_container(sp_box_poly_array(a));
}
/* a pointer array by what it holds (#4486) */
const char *sp_PtrArray_inspect_k(sp_PtrArray *a) {
  if (!a) return SPL("nil");
  if (a->elem_kind == SP_PTR_ELEM_UNKNOWN) return sp_PtrArray_inspect(a);   /* opaque, as the erased id always was */
  return sp_PolyArray_inspect(sp_PtrArray_to_poly(a));
}
