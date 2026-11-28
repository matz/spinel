#ifndef SPINEL_RUBY_ST_H
#define SPINEL_RUBY_ST_H
#include <ruby.h>
#include <string.h>
/* CRuby's st hash functions, not its tables: an extension that buckets by
 * st_hash (jaro_winkler's adjacency matrix) gets CRuby's values, so its
 * collisions, and what it answers, are the same. Ported from CRuby's st.c
 * (public domain; Peter Moore, Vladimir Makarov) for a 64-bit st_index_t,
 * reading words in the host's byte order as CRuby does. No st_table API is
 * provided: a call to it fails the build and names it. */
typedef uintptr_t st_data_t;
typedef st_data_t st_index_t;

#define SP_ST_C1 (((st_index_t)0x87c37b91 << 32) | (st_index_t)0x114253d5)
#define SP_ST_C2 (((st_index_t)0x4cf5ad43 << 32) | (st_index_t)0x2745937f)
#define SP_ST_ROTL(x, n) ((x) << (n) | (x) >> (64 - (n)))

static inline st_index_t sp_st_murmur_step(st_index_t h, st_index_t k) {
    k *= SP_ST_C1;
    h ^= SP_ST_ROTL(k, 33);
    h *= SP_ST_C2;
    return SP_ST_ROTL(h, 24);
}
static inline st_index_t sp_st_murmur_finish(st_index_t h) {
    h ^= h >> 30;
    h *= ((st_index_t)0xbf58476d << 32) | (st_index_t)0x1ce4e5b9;
    h ^= h >> 27;
    h *= ((st_index_t)0x94d049bb << 32) | (st_index_t)0x133111eb;
    h ^= h >> 31;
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
        if (len >= 4) {
            uint32_t w;
            memcpy(&w, data, sizeof w);
            t = w;
            for (size_t i = 4; i < len; i++) t |= (st_index_t)data[i] << (8 * i);
        }
        else for (size_t i = 0; i < len; i++) t |= (st_index_t)data[i] << (8 * i);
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
#endif
