#ifndef SPINEL_RUBY_ST_H
#define SPINEL_RUBY_ST_H
#include <ruby.h>
#include <string.h>
/* CRuby's st hash functions: an extension that buckets by
 * st_hash (jaro_winkler's adjacency matrix) gets CRuby's values, so its
 * collisions, and what it answers, are the same. Ported from CRuby's st.c
 * (public domain; Peter Moore, Vladimir Makarov) for a 64-bit st_index_t,
 * reading words in the host's byte order as CRuby does. */
typedef uintptr_t st_data_t;
typedef st_data_t st_index_t;
/* what an rb_hash_foreach callback answers */
enum st_retval { ST_CONTINUE, ST_STOP, ST_DELETE, ST_CHECK, ST_REPLACE };

/* The constants and rotations of CRuby's st.c for the width of st_index_t:
 * its 64-bit set, and its 32-bit set on a 32-bit target (ST_INDEX_BITS <=
 * 32 there), where the 64-bit shifts did not compile (-m32). */
#if UINTPTR_MAX > 0xffffffffu
#define SP_ST_BITS 64
#define SP_ST_C1 (((st_index_t)0x87c37b91 << 32) | (st_index_t)0x114253d5)
#define SP_ST_C2 (((st_index_t)0x4cf5ad43 << 32) | (st_index_t)0x2745937f)
#define SP_ST_R1 33
#define SP_ST_R2 24
#define SP_ST_F1 30
#define SP_ST_F2 27
#define SP_ST_F3 31
#define SP_ST_FC1 (((st_index_t)0xbf58476d << 32) | (st_index_t)0x1ce4e5b9)
#define SP_ST_FC2 (((st_index_t)0x94d049bb << 32) | (st_index_t)0x133111eb)
#else
#define SP_ST_BITS 32
#define SP_ST_C1 ((st_index_t)0xcc9e2d51)
#define SP_ST_C2 ((st_index_t)0x1b873593)
#define SP_ST_R1 17
#define SP_ST_R2 11
#define SP_ST_F1 16
#define SP_ST_F2 13
#define SP_ST_F3 16
#define SP_ST_FC1 ((st_index_t)0x85ebca6b)
#define SP_ST_FC2 ((st_index_t)0xc2b2ae35)
#endif
#define SP_ST_ROTL(x, n) ((x) << (n) | (x) >> (SP_ST_BITS - (n)))

static inline st_index_t sp_st_murmur_step(st_index_t h, st_index_t k) {
    k *= SP_ST_C1;
    h ^= SP_ST_ROTL(k, SP_ST_R1);
    h *= SP_ST_C2;
    return SP_ST_ROTL(h, SP_ST_R2);
}
static inline st_index_t sp_st_murmur_finish(st_index_t h) {
    h ^= h >> SP_ST_F1;
    h *= SP_ST_FC1;
    h ^= h >> SP_ST_F2;
    h *= SP_ST_FC2;
    h ^= h >> SP_ST_F3;
    return h;
}
static inline st_index_t st_hash(const void *ptr, size_t len, st_index_t h) {
    const unsigned char *data = (const unsigned char *)ptr;
    size_t l = len;
    while (len >= sizeof(st_index_t)) {
        st_index_t w;
        memcpy(&w, data, sizeof w);
        h = sp_st_murmur_step(h, w);
        data += sizeof(st_index_t);
        len -= sizeof(st_index_t);
    }
    if (len) {
        st_index_t t = 0;
#if SP_ST_BITS > 32
        if (len >= 4) {
            uint32_t w;
            memcpy(&w, data, sizeof w);
            t = w;
            for (size_t i = 4; i < len; i++) t |= (st_index_t)data[i] << (8 * i);
        }
        else
#endif
        for (size_t i = 0; i < len; i++) t |= (st_index_t)data[i] << (8 * i);
        h ^= t;
        h -= SP_ST_ROTL(t, 7);
        h *= SP_ST_C2;
    }
    h ^= l;
    return sp_st_murmur_finish(h);
}
static inline st_index_t st_hash_uint32(st_index_t h, uint32_t i) { return sp_st_murmur_step(h, i); }
static inline st_index_t st_hash_uint(st_index_t h, st_index_t i) { return sp_st_murmur_step(h, i + h); }
static inline st_index_t st_hash_end(st_index_t h) { return sp_st_murmur_finish(h); }
#define st_hash_start(h) ((st_index_t)(h))

/* Numeric tables keep the entries in insertion order. Buckets hold an
 * entry index plus one, with zero for an unused bucket. */
struct sp_st_entry {
    st_data_t key, value;
    int live;
};
typedef struct st_table {
    st_index_t num_entries, used, capacity;
    struct sp_st_entry *entries;
    st_index_t *buckets;
} st_table;

static inline st_index_t sp_st_bucket(const st_table *t, st_data_t key) {
    st_index_t mask = 2 * t->capacity - 1;
    st_index_t i = st_hash_uint(0, key) & mask;
    while (t->buckets[i]) {
        const struct sp_st_entry *e = &t->entries[t->buckets[i] - 1];
        if (e->live && e->key == key) break;
        i = (i + 1) & mask;
    }
    return i;
}

/* Deletion leaves a bucket in the probe chain until the next rebuild. */
static inline void sp_st_rebuild(st_table *t, st_index_t need) {
    size_t stride = sizeof(struct sp_st_entry) + 2 * sizeof(st_index_t);
    st_index_t cap = 8;
    while (cap < need) {
        if (cap > SIZE_MAX / stride / 2) rb_raise(rb_eArgError, "st_table too large");
        cap *= 2;
    }
    struct sp_st_entry *old = t->entries;
    st_index_t used = t->used;
    t->entries = (struct sp_st_entry *)ruby_xcalloc(cap, stride);
    t->buckets = (st_index_t *)(t->entries + cap);
    t->capacity = cap;
    t->used = 0;
    for (st_index_t i = 0; i < used; i++) {
        if (!old[i].live) continue;
        st_index_t b = sp_st_bucket(t, old[i].key);
        t->entries[t->used] = old[i];
        t->buckets[b] = ++t->used;
    }
    ruby_xfree(old);
}

static inline st_table *st_init_numtable_with_size(st_index_t n) {
    st_table *t = (st_table *)ruby_xcalloc(1, sizeof *t);
    sp_st_rebuild(t, n);
    return t;
}
static inline st_table *st_init_numtable(void) { return st_init_numtable_with_size(0); }

static inline int st_insert(st_table *t, st_data_t key, st_data_t value) {
    st_index_t b = sp_st_bucket(t, key);
    if (t->buckets[b]) {
        t->entries[t->buckets[b] - 1].value = value;
        return 1;
    }
    if (t->used == t->capacity) {
        sp_st_rebuild(t, t->num_entries < t->capacity / 2 ? t->capacity : t->capacity * 2);
        b = sp_st_bucket(t, key);
    }
    struct sp_st_entry *e = &t->entries[t->used];
    e->key = key;
    e->value = value;
    e->live = 1;
    t->buckets[b] = ++t->used;
    t->num_entries++;
    return 0;
}
static inline void st_add_direct(st_table *t, st_data_t key, st_data_t value) {
    (void)st_insert(t, key, value);
}
static inline int st_lookup(st_table *t, st_data_t key, st_data_t *value) {
    st_index_t i = t->buckets[sp_st_bucket(t, key)];
    if (!i) return 0;
    if (value) *value = t->entries[i - 1].value;
    return 1;
}
#define st_is_member(t, key) st_lookup((t), (key), (st_data_t *)0)

static inline int st_delete(st_table *t, st_data_t *key, st_data_t *value) {
    st_index_t i = t->buckets[sp_st_bucket(t, *key)];
    if (!i) {
        if (value) *value = 0;
        return 0;
    }
    struct sp_st_entry *e = &t->entries[i - 1];
    *key = e->key;
    if (value) *value = e->value;
    e->live = 0;
    t->num_entries--;
    return 1;
}
static inline void st_clear(st_table *t) {
    memset(t->buckets, 0, 2 * t->capacity * sizeof *t->buckets);
    t->used = t->num_entries = 0;
}
static inline void st_free_table(st_table *t) {
    ruby_xfree(t->entries);
    ruby_xfree(t);
}
/* each live entry in insertion order, as CRuby's st_foreach visits them
   (nokogiri frees a document's unlinked nodes so); the callback answers
   ST_CONTINUE, ST_STOP or ST_DELETE. It may insert: a rebuild moves the
   entries, so the walk reads them by index and finds its place again by
   the key it visited (or, when the callback deleted that key, by the
   count of live entries before it, which a rebuild keeps in order) */
typedef int st_foreach_callback_func(st_data_t, st_data_t, st_data_t);
static inline int st_foreach(st_table *t, st_foreach_callback_func *func, st_data_t arg) {
    st_index_t before = 0;
    for (st_index_t i = 0; i < t->used; i++) {
        if (!t->entries[i].live) continue;
        st_data_t key = t->entries[i].key;
        struct sp_st_entry *entries = t->entries;
        int r = func(key, t->entries[i].value, arg);
        if (t->entries != entries) {
            st_index_t found = t->buckets[sp_st_bucket(t, key)];
            if (!found) {
                if (r == ST_STOP) break;
                i = before - 1;   /* (wraps to the start when before is 0; the loop's i++ unwraps it) */
                continue;
            }
            i = found - 1;
        }
        if (r == ST_STOP) break;
        if (r == ST_DELETE) { st_data_t k = key; st_delete(t, &k, 0); }
        else before++;
    }
    return 0;
}
/* CRuby's locale-independent ASCII comparisons */
static inline int st_locale_insensitive_strncasecmp(const char *s1, const char *s2, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int c1 = (unsigned char)s1[i], c2 = (unsigned char)s2[i];
        if ('A' <= c1 && c1 <= 'Z') c1 += 'a' - 'A';
        if ('A' <= c2 && c2 <= 'Z') c2 += 'a' - 'A';
        if (c1 != c2) return c1 < c2 ? -1 : 1;
        if (!c1) return 0;
    }
    return 0;
}
static inline int st_locale_insensitive_strcasecmp(const char *s1, const char *s2) {
    return st_locale_insensitive_strncasecmp(s1, s2, (size_t)-1);
}
#define st_strcasecmp st_locale_insensitive_strcasecmp
#define st_strncasecmp st_locale_insensitive_strncasecmp
#endif
