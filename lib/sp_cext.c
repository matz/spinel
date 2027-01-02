/* Canonical extension handles. The table is weak; arenas and registered
 * VALUE addresses provide the roots. Collection runs under the GC barrier.
 * Extension access will be serialized by the CXL in the threading stage. */
#ifdef SP_CEXT
#include "sp_cext.h"
#include "sp_alloc.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct sp_cext_handle {
    union {
        sp_RbVal value;
        struct sp_cext_handle *next_free;
    } u;
    size_t pins;
    unsigned marked;
    unsigned char in_pinned, allocated;
    /* a handle's address is its VALUE: on a 32-bit target the struct is 28 bytes, and a handle
       inside a chunk at an address ending in 0x0c read as a Symbol (SYMBOL_P); 16-byte alignment
       keeps every handle clear of the immediate tags, as malloc's alignment did */
} __attribute__((aligned(16))) sp_cext_handle;

static void *allocate(size_t bytes) {
    void *p = malloc(bytes);
    if (!p) { fputs("spinel: C extension handle allocation failed\n", stderr); abort(); }
    return p;
}

#define HANDLE_CHUNK_SIZE 256
typedef struct sp_cext_handle_chunk {
    struct sp_cext_handle_chunk *next;
    sp_cext_handle items[HANDLE_CHUNK_SIZE];
} sp_cext_handle_chunk;
static sp_cext_handle_chunk *handle_chunks;
static size_t handle_chunk_used = HANDLE_CHUNK_SIZE;
static sp_cext_handle *handle_freelist;

/* Callback data may point to an extension's own storage. */
int sp_cext_handle_p(VALUE value) {
    for (sp_cext_handle_chunk *c = handle_chunks; c; c = c->next) {
        uintptr_t offset = (uintptr_t)value - (uintptr_t)c->items;
        if (offset < sizeof(c->items)) return offset % sizeof(sp_cext_handle) == 0;
    }
    return 0;
}

static sp_cext_handle *handle_alloc(void) {
    if (handle_freelist) {
        sp_cext_handle *h = handle_freelist;
        handle_freelist = h->u.next_free;
        return h;
    }
    if (handle_chunk_used == HANDLE_CHUNK_SIZE) {
        sp_cext_handle_chunk *c = allocate(sizeof(*c));
        c->next = handle_chunks;
        handle_chunks = c;
        handle_chunk_used = 0;
    }
    return &handle_chunks->items[handle_chunk_used++];
}
static void handle_free(sp_cext_handle *h) {
    h->allocated = 0;
    h->u.next_free = handle_freelist;
    handle_freelist = h;
}

static sp_cext_handle **pinned;
static size_t pinned_n, pinned_cap;
static void handle_pin(sp_cext_handle *h) {
    SP_ATOMIC_FETCH_ADD(&h->pins, (size_t)1, __ATOMIC_RELAXED);
    if (!h->in_pinned) {
        if (pinned_n == pinned_cap) {
            size_t n = pinned_cap ? pinned_cap * 2 : 32;
            sp_cext_handle **next = allocate(n * sizeof(*next));
            if (pinned_n) memcpy(next, pinned, pinned_n * sizeof(*next));
            free(pinned); pinned = next; pinned_cap = n;
        }
        h->in_pinned = 1;
        pinned[pinned_n++] = h;
    }
}
static void handle_unpin(sp_cext_handle *h) {
    SP_ATOMIC_FETCH_SUB(&h->pins, (size_t)1, __ATOMIC_RELAXED);
}
static void pinned_remove_slow(sp_cext_handle *h) {
    for (size_t k = 0; k < pinned_n; ++k) {
        if (pinned[k] == h) {
            pinned[k] = pinned[--pinned_n];
            break;
        }
    }
    h->in_pinned = 0;
}
SP_TLS sp_cext_frame sp_cext_current_frame;
SP_TLS VALUE sp_cext_errinfo = Qnil;
SP_TLS sp_cext_jump sp_cext_jumped;
void sp_cext_set_errinfo(VALUE value) {
    if (!SPECIAL_CONST_P(value)) handle_pin((sp_cext_handle *)(uintptr_t)value);
    if (!SPECIAL_CONST_P(sp_cext_errinfo)) handle_unpin((sp_cext_handle *)(uintptr_t)sp_cext_errinfo);
    sp_cext_errinfo = value;
}
int (*sp_cext_data_class_fn)(int);
/* set by the bridge: a call of sp_exc.o from here would link the bridge
 * into a test that has no program */
sp_int (*sp_cext_builtin_id_fn)(const char *);
int (*sp_cext_package_data_fn)(int);
static sp_cext_handle **table;
static size_t capacity, count;
static SP_TLS sp_cext_handle **arena;
static SP_TLS size_t arena_n, arena_cap, arena_depth;
/* One per call of C that a callback was made in: its handles, each once, in
   an open-addressed set. The call and its callbacks each hold a reference. */
struct sp_cext_kept {
    size_t refs, level, n, cap;
    int closed;
    sp_cext_handle **set;
    sp_cext_kept *next;   /* the calls around this one */
};
static SP_TLS sp_cext_kept *kept_calls;
static SP_TLS size_t call_level;
/* calls of C under way on any Fiber or Thread, and the handles held until
   there is none (sp_cext_keep) */
static size_t open_calls;
static sp_cext_kept strays;
static VALUE **globals;
static size_t globals_n, globals_cap;
static void install_hooks(void) {
    sp_gc_mark_cext_hook = sp_cext_mark_roots;
    sp_gc_sweep_cext_hook = sp_cext_sweep_handles;
}
static inline void ensure_hooks(void) {
    if (SP_UNLIKELY(!sp_gc_mark_cext_hook)) install_hooks();
}

/* The runtime and program can hold separate literals for the same encoding
 * or builtin class name. Compare the characters across translation units. */
static int keyed_by_name(sp_RbVal v) {
    return v.tag == SP_TAG_ENCODING || (v.tag == SP_TAG_CLASS && v.cls_id == SP_CLASS_BY_NAME);
}
static uint64_t name_bits(const char *s) {
    uint64_t bits = UINT64_C(0xcbf29ce484222325);
    for (; s && *s; ++s) bits = (bits ^ (unsigned char)*s) * UINT64_C(0x100000001b3);
    return bits;
}
static uint64_t payload(sp_RbVal v) {
    uint64_t bits = 0;
    if (keyed_by_name(v)) bits = name_bits(v.v.s);
    else if (v.tag == SP_TAG_FLT) memcpy(&bits, &v.v.f, sizeof(v.v.f));
    else if (v.tag == SP_TAG_INT || v.tag == SP_TAG_SYM ||
             (v.tag == SP_TAG_CLASS && v.cls_id != SP_CLASS_BY_NAME)) bits = (uint64_t)v.v.i;
    else bits = (uintptr_t)v.v.p;
    return bits;
}
static int name_immortal(const char *s) {
    unsigned char tag = s ? (unsigned char)s[-1] : SP_STR_MARKER_STATIC;
    return tag == SP_STR_MARKER_STATIC || tag == SP_STR_MARKER_STATIC_HDR || tag == SP_STR_MARKER_FROZEN;
}
static int same_key(sp_RbVal a, sp_RbVal b, uint64_t bp) {
    if (a.tag != b.tag || a.cls_id != b.cls_id || payload(a) != bp) return 0;
    if (keyed_by_name(a))
        return a.v.s == b.v.s || (a.v.s && b.v.s && !strcmp(a.v.s, b.v.s));
    return 1;
}
static size_t hash_with_payload(sp_RbVal v, uint64_t vp) {
    uint64_t x = vp ^ ((uint64_t)(unsigned)v.tag << 32) ^ (unsigned)v.cls_id;
    x ^= x >> 30; x *= UINT64_C(0xbf58476d1ce4e5b9);
    x ^= x >> 27; x *= UINT64_C(0x94d049bb133111eb);
    return (size_t)(x ^ (x >> 31));
}
static size_t hash(sp_RbVal v) {
    return hash_with_payload(v, payload(v));
}
static size_t slot(sp_RbVal v) {
    uint64_t vp = payload(v);
    size_t mask = capacity - 1;
    size_t i = hash_with_payload(v, vp) & mask;
    while (table[i] && !same_key(table[i]->u.value, v, vp))
        i = (i + 1) & mask;
    return i;
}
static void rehash(size_t n) {
    sp_cext_handle **old = table;
    size_t old_cap = capacity;
    table = allocate(n * sizeof(*table)); memset(table, 0, n * sizeof(*table));
    capacity = n;
    for (size_t i = 0; i < old_cap; ++i)
        if (old[i]) table[slot(old[i]->u.value)] = old[i];
    free(old);
}
static void delete_at(size_t hole) {
    size_t mask = capacity - 1;
    table[hole] = NULL;
    size_t j = (hole + 1) & mask;
    while (table[j]) {
        size_t home = hash(table[j]->u.value) & mask;
        if (((hole - home) & mask) < ((j - home) & mask)) {
            table[hole] = table[j];
            table[j] = NULL;
            hole = j;
        }
        j = (j + 1) & mask;
    }
}
static void pin(sp_cext_handle *h) {
    if (!arena_depth) return;
    if (arena_n == arena_cap) {
        size_t n = arena_cap ? arena_cap * 2 : 32;
        sp_cext_handle **next = allocate(n * sizeof(*next));
        if (arena_n) memcpy(next, arena, arena_n * sizeof(*next));
        free(arena); arena = next; arena_cap = n;
    }
    arena[arena_n++] = h; handle_pin(h);
}
static VALUE handle_of(sp_RbVal);
VALUE sp_cext_value(sp_RbVal v) {
    if (v.tag == SP_TAG_NIL) return Qnil;
    if (v.tag == SP_TAG_BOOL) return v.v.b ? Qtrue : Qfalse;
    if (v.tag == SP_TAG_INT && v.v.i >= RUBY_FIXNUM_MIN && v.v.i <= RUBY_FIXNUM_MAX)
        return LONG2FIX(v.v.i);
    if (v.tag == SP_TAG_SYM) return ID2SYM(v.v.i);
    ensure_hooks();
    /* A builtin class is one VALUE, in the form Ruby has it, its id: rb_cInteger
     * and rb_path2class look it up by name. */
    if (v.tag == SP_TAG_CLASS && v.cls_id == SP_CLASS_BY_NAME && sp_cext_builtin_id_fn) {
        sp_int id = sp_cext_builtin_id_fn(v.v.s);
        if (id != SP_CLASS_NIL_ID) { v.cls_id = (int)id; v.v.i = id; }
    }
    if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id >= 0 && sp_cext_data_class_fn && sp_cext_data_class_fn(v.cls_id))
        v.cls_id = (int)((sp_cext_data *)v.v.p)->cls_id;
    return handle_of(v);
}
/* INTEGER_PACK_FORCE_BIGNUM with a value that fits an sp_int: an Integer's
 * handle with a class id, which rb_type reads and sp_cext_rbval takes off. */
VALUE sp_cext_small_bignum(sp_int n) {
    ensure_hooks();
    sp_RbVal v = sp_box_int(n); v.cls_id = 1;
    return handle_of(v);
}
static VALUE handle_of(sp_RbVal v) {
    if (!capacity) rehash(32);
    if ((count + 1) * 2 >= capacity) rehash(capacity * 2);
    size_t i = slot(v);
    if (!table[i]) {
        sp_cext_handle *h = handle_alloc();
        h->u.value = v; h->pins = 0; h->marked = 0; h->in_pinned = 0; h->allocated = 1;
        table[i] = h; ++count;
    } else if (v.tag == SP_TAG_CLASS && v.cls_id == SP_CLASS_BY_NAME && !name_immortal(table[i]->u.value.v.s) && name_immortal(v.v.s)) {
        /* the handle outlives a heap copy of the name once an immortal one names it */
        table[i]->u.value.v.s = v.v.s;
    }
    pin(table[i]);
    return (VALUE)(uintptr_t)table[i];
}
sp_RbVal sp_cext_held_value(VALUE v) {
    sp_RbVal r = {0};
    if (v == Qnil) r.tag = SP_TAG_NIL;
    else if (v == Qtrue || v == Qfalse) { r.tag = SP_TAG_BOOL; r.v.b = v == Qtrue; }
    else if (FIXNUM_P(v)) { r.tag = SP_TAG_INT; r.v.i = FIX2LONG(v); }
    else if (SYMBOL_P(v)) { r.tag = SP_TAG_SYM; r.v.i = SYM2ID(v); }
    else if (v == Qundef) { fputs("spinel: Qundef is not a Ruby value\n", stderr); abort(); }
    else r = ((sp_cext_handle *)(uintptr_t)v)->u.value;
    return r;
}
sp_RbVal sp_cext_rbval(VALUE v) {
    sp_RbVal r = sp_cext_held_value(v);
    if (r.tag == SP_TAG_INT) r.cls_id = 0;
    return r;
}
void sp_cext_kept_release(sp_cext_kept *kept) {
    if (kept && SP_ATOMIC_FETCH_SUB(&kept->refs, (size_t)1, __ATOMIC_ACQ_REL) == 1) free(kept);
}
static void kept_unpin(sp_cext_kept *k);
static void kept_close_from(sp_cext_kept **calls, size_t level) {
    while (*calls && (*calls)->level >= level) {
        sp_cext_kept *k = *calls;
        *calls = k->next;
        kept_unpin(k); k->closed = 1;
        sp_cext_kept_release(k);
    }
}
static void kept_unpin(sp_cext_kept *k) {
    for (size_t i = 0; i < k->cap; i++) if (k->set[i]) handle_unpin(k->set[i]);
    free(k->set); k->set = NULL; k->n = k->cap = 0;
}
size_t sp_cext_call_enter(void) {
    SP_ATOMIC_FETCH_ADD(&open_calls, (size_t)1, __ATOMIC_RELAXED);
    return ++call_level;
}
void sp_cext_call_leave(size_t level) {
    kept_close_from(&kept_calls, level);
    size_t left = call_level - (level - 1);
    call_level = level - 1;
    if (SP_ATOMIC_FETCH_SUB(&open_calls, left, __ATOMIC_RELAXED) == left && strays.n) kept_unpin(&strays);
}
/* The running call's list, with a reference for the caller; NULL outside a call. */
sp_cext_kept *sp_cext_kept_current(void) {
    if (!call_level) return NULL;
    if (!kept_calls || kept_calls->level != call_level) {
        sp_cext_kept *k = allocate(sizeof(*k));
        memset(k, 0, sizeof(*k));
        k->refs = 1; k->level = call_level; k->next = kept_calls;
        kept_calls = k;
    }
    SP_ATOMIC_FETCH_ADD(&kept_calls->refs, (size_t)1, __ATOMIC_RELAXED);
    return kept_calls;
}
static size_t kept_slot(sp_cext_handle **set, size_t cap, sp_cext_handle *h) {
    size_t i = (size_t)(((uintptr_t)h >> 4) * (uintptr_t)0x9E3779B97F4A7C15ULL >> 16) & (cap - 1);
    while (set[i] && set[i] != h) i = (i + 1) & (cap - 1);
    return i;
}
static void kept_add(sp_cext_kept *k, sp_cext_handle *h) {
    if ((k->n + 1) * 2 > k->cap) {
        size_t cap = k->cap ? k->cap * 2 : 16;
        sp_cext_handle **set = allocate(cap * sizeof(*set));
        memset(set, 0, cap * sizeof(*set));
        for (size_t i = 0; i < k->cap; i++) if (k->set[i]) set[kept_slot(set, cap, k->set[i])] = k->set[i];
        free(k->set); k->set = set; k->cap = cap;
    }
    size_t i = kept_slot(k->set, k->cap, h);
    if (k->set[i]) return;
    handle_pin(h); k->set[i] = h; k->n++;
}
static void kept_add_above(sp_cext_kept *k, sp_cext_arena_mark mark) {
    for (size_t i = mark.handles; i < arena_n; i++) kept_add(k, arena[i]);
}
/* Pins the handles above the mark into the owner's list, before the restore
   that drops the arena's own pins. 1 where that is enough: the owner of an
   rb_block_call callback, whose data is its own, or an owner under way on
   this Fiber. 0 for a callback whose owner has returned or runs elsewhere:
   it may have saved for any call it runs under. */
int sp_cext_keep(sp_cext_kept *owner, sp_cext_arena_mark mark, int direct) {
    if (owner && !owner->closed) {
        kept_add_above(owner, mark);
        if (direct) return 1;
    }
    for (sp_cext_kept *k = kept_calls; k; k = k->next)
        if (k == owner) return 1;
    return 0;
}
/* Holds them until the outermost call of C of the running Fiber (ctx NULL),
   or of a suspended one, returns; 0 where it has none. */
int sp_cext_keep_calls(sp_cext_arena_context *ctx, sp_cext_arena_mark mark) {
    if (!(ctx ? ctx->calls : call_level)) return 0;
    sp_cext_kept *head = ctx ? ctx->kept : kept_calls, *last = head;
    while (last && last->next) last = last->next;
    if (!last || last->level > 1) {
        sp_cext_kept *k = allocate(sizeof(*k));
        memset(k, 0, sizeof(*k));
        k->refs = 1; k->level = 1;
        if (last) last->next = k;
        else if (ctx) ctx->kept = k;
        else kept_calls = k;
        last = k;
    }
    kept_add_above(last, mark);
    return 1;
}
/* For a Thread with no call of C to follow: until there is none anywhere. */
void sp_cext_keep_strays(sp_cext_arena_mark mark) {
    if (SP_ATOMIC_LOAD(&open_calls, __ATOMIC_RELAXED)) kept_add_above(&strays, mark);
}
sp_cext_arena_mark sp_cext_arena_enter(void) {
    ensure_hooks();
    sp_cext_arena_mark mark = {arena_n, arena_depth};
    ++arena_depth;
    return mark;
}
sp_cext_arena_mark sp_cext_arena_snapshot(void) {
    sp_cext_arena_mark mark = {arena_n, arena_depth}; return mark;
}
void sp_cext_arena_restore(sp_cext_arena_mark mark) {
    if (mark.depth > arena_depth || (mark.handles != SP_CEXT_KEEP_PINS && mark.handles > arena_n)) abort();
    while (arena_n > mark.handles) handle_unpin(arena[--arena_n]);
    arena_depth = mark.depth;
}
size_t sp_cext_handle_count(void) { return count; }
size_t sp_cext_handle_capacity(void) { return capacity; }

/* The extension lock serializes reports. Update the shared counter directly
 * so a release on another worker can offset the allocation. */
void rb_gc_adjust_memory_usage(ssize_t diff) {
    if (diff > 0) {
        size_t n = (size_t)diff;
        if (n > SIZE_MAX / 2 - sp_gc_cext_bytes) n = SIZE_MAX / 2 - sp_gc_cext_bytes;
        sp_gc_cext_bytes += n;
        SP_GC_CTR_ADD(sp_gc_bytes, n);
    } else if (diff < 0) {
        size_t n = 0 - (size_t)diff;
        if (n > sp_gc_cext_bytes) n = sp_gc_cext_bytes;
        sp_gc_cext_bytes -= n;
        SP_GC_CTR_SUB(sp_gc_bytes, n);
    }
}

void rb_gc_mark(VALUE v) {
    if (SPECIAL_CONST_P(v)) return;
    sp_cext_handle *h = (sp_cext_handle *)(uintptr_t)v;
    h->marked = sp_gc_mark_gen;
    sp_mark_rbval(h->u.value);
}
void rb_gc_mark_maybe(VALUE v) {
    if (SPECIAL_CONST_P(v)) return;
    for (sp_cext_handle_chunk *c = handle_chunks; c; c = c->next) {
        uintptr_t offset = (uintptr_t)v - (uintptr_t)c->items;
        if (offset >= sizeof c->items) continue;
        size_t i = offset / sizeof(sp_cext_handle);
        if (offset % sizeof(sp_cext_handle) || (c == handle_chunks && i >= handle_chunk_used)) return;
        if (c->items[i].allocated) rb_gc_mark(v);
        return;
    }
}
void rb_gc_mark_movable(VALUE v) { rb_gc_mark(v); }
VALUE rb_gc_location(VALUE v) { return v; }
int sp_cext_register_address(VALUE *address) {
    ensure_hooks();
    for (size_t i = 0; i < globals_n; ++i) if (globals[i] == address) return 0;
    if (globals_n == globals_cap) {
        size_t n = globals_cap ? globals_cap * 2 : 16;
        VALUE **next = allocate(n * sizeof(*next));
        if (globals_n) memcpy(next, globals, globals_n * sizeof(*next));
        free(globals); globals = next; globals_cap = n;
    }
    globals[globals_n++] = address;
    return 1;
}
void rb_gc_register_address(VALUE *address) { (void)sp_cext_register_address(address); }
void rb_global_variable(VALUE *address) { rb_gc_register_address(address); }
void rb_gc_unregister_address(VALUE *address) {
    for (size_t i = 0; i < globals_n; ++i) if (globals[i] == address) {
        globals[i] = globals[--globals_n]; return;
    }
}
void sp_cext_mark_roots(void) {
    /* Pins belong to active AND suspended fiber arenas. */
    size_t i = 0;
    while (i < pinned_n) {
        sp_cext_handle *h = pinned[i];
        if (SP_ATOMIC_LOAD(&h->pins, __ATOMIC_RELAXED)) {
            rb_gc_mark((VALUE)(uintptr_t)h);
            ++i;
        } else {
            h->in_pinned = 0;
            pinned[i] = pinned[--pinned_n];
        }
    }
    for (size_t j = 0; j < globals_n; ++j) rb_gc_mark(*globals[j]);
}
void sp_cext_arena_context_save(sp_cext_arena_context *ctx) {
    ctx->entries = arena; ctx->length = arena_n;
    ctx->capacity = arena_cap; ctx->depth = arena_depth; ctx->calls = call_level; ctx->kept = kept_calls;ctx->frame=sp_cext_current_frame;ctx->errinfo=sp_cext_errinfo;ctx->jumped=sp_cext_jumped;
}
void sp_cext_arena_context_load(const sp_cext_arena_context *ctx) {
    arena = ctx->entries; arena_n = ctx->length;
    arena_cap = ctx->capacity; arena_depth = ctx->depth; call_level = ctx->calls; kept_calls = ctx->kept;sp_cext_current_frame=ctx->frame;sp_cext_errinfo=ctx->errinfo?ctx->errinfo:Qnil;sp_cext_jumped=ctx->jumped;
}
void sp_cext_arena_context_dispose(sp_cext_arena_context *ctx) {
    sp_cext_handle **entries = ctx->entries;
    for (size_t i = 0; i < ctx->length; ++i) handle_unpin(entries[i]);
    if (ctx->errinfo && !SPECIAL_CONST_P(ctx->errinfo)) handle_unpin((sp_cext_handle *)(uintptr_t)ctx->errinfo);
    sp_cext_kept *kept = ctx->kept;
    kept_close_from(&kept, 0);
    /* a Fiber left inside a call never leaves it */
    SP_ATOMIC_FETCH_SUB(&open_calls, ctx->calls, __ATOMIC_RELAXED);
    free(entries); memset(ctx, 0, sizeof(*ctx));
}
/* Called after the mark drains, before the sweep can recycle an address.
 * Canonical handles of live objects survive even without
 * a C root; the table itself must never keep those objects alive. */
static int live(sp_cext_handle *h, int full) {
    sp_RbVal v = h->u.value;
    if (SP_ATOMIC_LOAD(&h->pins, __ATOMIC_RELAXED) || (v.tag == SP_TAG_CLASS && v.cls_id != SP_CLASS_BY_NAME)) return 1;
    if ((v.tag == SP_TAG_OBJ && v.cls_id != SP_BUILTIN_FOREIGN_PTR &&
        v.cls_id != SP_BUILTIN_REGEX && v.cls_id != SP_BUILTIN_ARGF && v.cls_id != SP_BUILTIN_ENV) || v.tag == SP_TAG_BIGINT) {
        if (!v.v.p) return 0;
        const sp_gc_hdr *hdr = (const sp_gc_hdr *)v.v.p - 1;
        return hdr->next == hdr || hdr->marked == sp_gc_mark_gen || (!full && hdr->old);   /* (a static header: never stamped, never freed) */
    }
    if (v.tag == SP_TAG_CLASS && v.cls_id == SP_CLASS_BY_NAME) {
        const char *s = v.v.s;
        if (!s) return 0;
        unsigned char tag = (unsigned char)s[-1];
        if (tag == SP_STR_MARKER_STATIC || tag == SP_STR_MARKER_STATIC_HDR || tag == SP_STR_MARKER_FROZEN) return 1; /* immortal */
        const sp_str_hdr *view = ((const sp_str_hdr *)(s - 1)) - 1;
        if (tag == SP_STR_MARKER_RETIRED) return !full || view->hash == (uint64_t)sp_gc_mark_gen;
        const void *owner;
        if (tag == SP_STR_MARKER_PAYLOAD) {
            owner = view->next;
            if (!owner) return 1;
        } else if ((tag | 0x04) == SP_STR_MARKER_HEAP) {
            owner = SP_STR_BORN_LINK(view);
            if (!owner || (const char *)owner + sizeof(struct sp_String_s) != (const char *)view)
                return !full;
        } else {
            return !full;
        }
        const sp_gc_hdr *hdr = (const sp_gc_hdr *)owner - 1;
        return hdr->next == hdr || hdr->marked == sp_gc_mark_gen || (!full && hdr->old);   /* (a static header: never stamped, never freed) */
    }
    /* Heap liveness above is authoritative even on a GC generation wrap;
       an old handle stamp must never retain a pointer the sweep will free. */
    /* These values have no collected object to check. Minor collections
       skip old write-barrier-protected holders, so keep a marked handle
       until a full collection can visit its holder again. */
    return h->marked == sp_gc_mark_gen || (!full && h->marked);
}
void sp_cext_sweep_handles(int full) {
    if (!capacity) return;
    size_t before = count;
    /* Wait for a full collection that starts sparse: a large result just
       released may be replaced by another. Size for the starting count to
       leave headroom for the handles allocated between collections. */
    size_t target = capacity;
    if (full)
        while (target > 32 && before <= target / 8) target /= 2;
    if (!before && target == capacity) return;
    if (target != capacity) {
        for (size_t i = 0; i < capacity; ++i) if (table[i]) {
            sp_cext_handle *h = table[i];
            if (!live(h, full)) {
                if (SP_UNLIKELY(h->in_pinned)) pinned_remove_slow(h);
                handle_free(h);
                table[i] = NULL;
                --count;
            }
        }
        rehash(target);
        return;
    }
    /* In-place backward-shift deletion (Knuth Algorithm R). Start from an empty
     * slot so no probe cluster wraps across the sweep boundary and every live
     * handle is visited exactly once. */
    size_t mask = capacity - 1;
    size_t start = 0;
    while (table[start]) ++start;
    for (size_t step = 1; step < capacity; ) {
        size_t i = (start + step) & mask;
        sp_cext_handle *h = table[i];
        if (!h) { ++step; continue; }
        if (!live(h, full)) {
            if (SP_UNLIKELY(h->in_pinned)) pinned_remove_slow(h);
            handle_free(h);
            --count;
            delete_at(i);
        } else {
            ++step;
        }
    }
}

static SP_TLS int gc_callback_depth;
int rb_during_gc(void) { return gc_callback_depth != 0; }
static void gc_callback(RUBY_DATA_FUNC fn, void *data) {
    ++gc_callback_depth;
    fn(data);
    --gc_callback_depth;
}
void sp_cext_data_scan(void *object) {
    sp_cext_data *wrapper = object;
    if (wrapper->cext_data && wrapper->cext_type && wrapper->cext_type->function.dmark)
        gc_callback(wrapper->cext_type->function.dmark, wrapper->cext_data);
}
void sp_cext_data_finalize(void *object) {
    sp_cext_data *wrapper = object;
    if (!wrapper->cext_data || !wrapper->cext_type) return;
    RUBY_DATA_FUNC fn = wrapper->cext_type->function.dfree;
    if (fn == RUBY_TYPED_DEFAULT_FREE) free(wrapper->cext_data);
    else if (fn) gc_callback(fn, wrapper->cext_data);
    wrapper->cext_data = NULL;
}
sp_cext_data *sp_cext_data_new(int cls_id, void *data, const rb_data_type_t *type) {
    /* No GC allocation is permitted between allocation and publication into
       the caller's arena/root. GC allocations may collect before allocating. */
    sp_cext_data *wrapper = sp_gc_alloc(sizeof(*wrapper), sp_cext_data_finalize, sp_cext_data_scan);
    wrapper->cls_id = cls_id; wrapper->cext_data = data; wrapper->cext_type = type;
    if (!type || !(type->flags & RUBY_TYPED_WB_PROTECTED)) sp_gc_pin_remembered(wrapper);
    return wrapper;
}
int sp_cext_data_is_kind_of(const sp_cext_data *object, const rb_data_type_t *type) {
    for (const rb_data_type_t *t = object->cext_type; t; t = t->parent)
        if (t == type) return 1;
    return 0;
}
#endif /* SP_CEXT: wildcard runtime/export builds compile an empty TU. */
