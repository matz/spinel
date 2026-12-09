/* sp_crypto.c -- SHA-256 / HMAC-SHA256 / PBKDF2 / Base64URL / CSPRNG.
 *
 * See sp_crypto.h for the public surface. Pure C, no spinel-runtime
 * dependency -- archived into libspinel_rt.a alongside sp_bigint.o
 * so spinel programs can ffi_func against it (or, longer term, have
 * codegen pick up `Digest::SHA256.hexdigest`-shaped Ruby calls and
 * lower them to these primitives directly).
 *
 * Implementations
 * ---------------
 * - SHA-256: compact public-domain implementation; the canonical
 *   FIPS-180-4 reference (Wikipedia pseudocode + Go's crypto/sha256
 *   match this byte-for-byte on the standard test vectors). An x86-64
 *   CPU with the SHA extensions runs the same compression on them, asked
 *   at run time. A little-endian AArch64 SHA2 target uses its SHA-256
 *   instructions directly. Other targets use the C implementation.
 * - HMAC-SHA256: RFC 2104 / RFC 4231 on top of the SHA-256 above.
 * - PBKDF2-HMAC-SHA256: RFC 8018, dkLen fixed at 32 (one block).
 * - Base64URL: RFC 4648 §5 (URL/filename-safe alphabet), no padding.
 * - CSPRNG: arc4random_buf on BSD/macOS; getentropy on WASI, Windows and
 *   under -DSP_HAVE_GETENTROPY; getrandom(2) then /dev/urandom on Linux,
 *   failing closed (NULL) with no weak fallback.
 *
 * State buffers
 * -------------
 * Each public function owns a per-function SP_TLS return buffer.
 * The next call to the SAME function on the SAME thread clobbers it.
 * Distinct functions use distinct buffers, so chained calls
 * (b64url_encode then hex) don't trample each other, and distinct
 * threads never share one -- the call site copies out of the buffer
 * after the call has returned, and that window is long enough for
 * another thread to enter the same function and overwrite it.
 */
#include "sp_crypto.h"
#include "sp_alloc.h"   /* sp_str_byte_len: hash/HMAC/PBKDF2 inputs are spinel
                           Strings that can carry embedded NULs (binary keys,
                           salts, digests), so use the header byte length rather
                           than strlen, which truncates at the first NUL (#1779). */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#if defined(__linux__)
#include <unistd.h>       /* syscall */
#include <sys/syscall.h>  /* SYS_getrandom (the CSPRNG's first choice) */
#endif
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
#  include <stdlib.h>  /* arc4random_buf */
#elif defined(SP_HAVE_GETENTROPY) && SP_HAVE_GETENTROPY
#  include <unistd.h>  /* getentropy */
#endif
#if !defined(SP_PORTABLE) && defined(__AARCH64EL__) && defined(__ARM_FEATURE_SHA512) && defined(__ARM_NEON) && defined(__has_include)
# if __has_include(<arm_neon.h>)
#  define SP_HAVE_ARM_SHA512 1
# endif
#endif
#ifndef SP_HAVE_ARM_SHA512
# define SP_HAVE_ARM_SHA512 0
#endif

#if SP_HAVE_ARM_SHA2 || SP_HAVE_ARM_SHA512
#include <arm_neon.h>
#elif SP_HAVE_X86_SHA
#include <immintrin.h>    /* SHA-256 on the x86 SHA extensions */
#include <cpuid.h>        /* ... where the CPU says it has them */
#endif

static SP_INLINE SP_UNUSED uint32_t sp_crypto_rotl32(uint32_t x, int n) {
    return (x << n) | (x >> (32 - n));
}

static SP_INLINE SP_UNUSED uint32_t sp_crypto_bswap32(uint32_t x) {
#if SP_HAS_BUILTIN(__builtin_bswap32) || (!defined(SP_PORTABLE) && SP_GNUC_PREREQ(4, 3))
    return __builtin_bswap32(x);
#else
    return ((x & 0x000000ffu) << 24) |
           ((x & 0x0000ff00u) <<  8) |
           ((x & 0x00ff0000u) >>  8) |
           ((x & 0xff000000u) >> 24);
#endif
}

static SP_INLINE SP_UNUSED uint64_t sp_crypto_bswap64(uint64_t x) {
#if SP_HAS_BUILTIN(__builtin_bswap64) || (!defined(SP_PORTABLE) && SP_GNUC_PREREQ(4, 3))
    return __builtin_bswap64(x);
#else
    return ((x & 0x00000000000000ffULL) << 56) |
           ((x & 0x000000000000ff00ULL) << 40) |
           ((x & 0x0000000000ff0000ULL) << 24) |
           ((x & 0x00000000ff000000ULL) <<  8) |
           ((x & 0x000000ff00000000ULL) >>  8) |
           ((x & 0x0000ff0000000000ULL) >> 24) |
           ((x & 0x00ff000000000000ULL) >> 40) |
           ((x & 0xff00000000000000ULL) >> 56);
#endif
}

static SP_INLINE SP_UNUSED uint32_t sp_crypto_load_be32(const uint8_t *p) {
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return sp_crypto_bswap32(v);
#elif defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return v;
#else
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
#endif
}

static SP_INLINE SP_UNUSED uint64_t sp_crypto_load_be64(const uint8_t *p) {
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    uint64_t v;
    memcpy(&v, p, sizeof(v));
    return sp_crypto_bswap64(v);
#elif defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    uint64_t v;
    memcpy(&v, p, sizeof(v));
    return v;
#else
    return ((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) |
           ((uint64_t)p[2] << 40) | ((uint64_t)p[3] << 32) |
           ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) |
           ((uint64_t)p[6] << 8)  |  (uint64_t)p[7];
#endif
}

/* ---------- SHA-256 ----------
 * FIPS-180-4. Compact reference implementation -- public domain.
 */

static const uint32_t sp_crypto_sha256_k[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

#if SP_HAVE_ARM_SHA2
static SP_INLINE uint32x4_t sp_crypto_load_be32x4(const uint8_t *p) {
    return vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(p)));
}

static void sp_crypto_sha256_blocks(uint32_t H[8], const uint8_t *p, size_t n) {
    uint32x4_t abcd = vld1q_u32(H), efgh = vld1q_u32(H + 4);
    for (; n > 0; n--, p += 64) {
        uint32x4_t initial_abcd = abcd, initial_efgh = efgh;
        uint32x4_t w0 = sp_crypto_load_be32x4(p);
        uint32x4_t w1 = sp_crypto_load_be32x4(p + 16);
        uint32x4_t w2 = sp_crypto_load_be32x4(p + 32);
        uint32x4_t w3 = sp_crypto_load_be32x4(p + 48);
        for (int i = 0; i < 64; i += 4) {
            uint32x4_t wk = vaddq_u32(w0, vld1q_u32(sp_crypto_sha256_k + i));
            uint32x4_t old_abcd = abcd;
            abcd = vsha256hq_u32(abcd, efgh, wk);
            efgh = vsha256h2q_u32(efgh, old_abcd, wk);
            /* Advance the 16-word schedule by the four rounds just consumed. */
            if (i < 48)
                w0 = vsha256su1q_u32(vsha256su0q_u32(w0, w1), w2, w3);
            uint32x4_t next = w0;
            w0 = w1;
            w1 = w2;
            w2 = w3;
            w3 = next;
        }
        abcd = vaddq_u32(initial_abcd, abcd);
        efgh = vaddq_u32(initial_efgh, efgh);
    }
    vst1q_u32(H, abcd);
    vst1q_u32(H + 4, efgh);
}
#else
#define SPC_ROTR(x,n)    (((x) >> (n)) | ((x) << (32 - (n))))
#define SPC_S0(x)  (SPC_ROTR(x, 2) ^ SPC_ROTR(x,13) ^ SPC_ROTR(x,22))
#define SPC_S1(x)  (SPC_ROTR(x, 6) ^ SPC_ROTR(x,11) ^ SPC_ROTR(x,25))
#define SPC_s0(x)  (SPC_ROTR(x, 7) ^ SPC_ROTR(x,18) ^ ((x) >> 3))
#define SPC_s1(x)  (SPC_ROTR(x,17) ^ SPC_ROTR(x,19) ^ ((x) >> 10))
#define SPC_CH(x,y,z)  (((x) & (y)) ^ (~(x) & (z)))
#define SPC_MAJ(x,y,z) (((x) & (y)) ^ ((x) & (z)) ^ ((y) & (z)))

/* One round: t1 into d, the new a into h. The caller passes the eight words
 * in the order the round sees them, so instead of moving every word one place
 * along after each round, eight calls in a row each name them one place on. */
static SP_INLINE void sp_crypto_sha256_round(uint32_t a, uint32_t b, uint32_t c, uint32_t *d,
                                             uint32_t e, uint32_t f, uint32_t g, uint32_t *h,
                                             uint32_t kw) {
    uint32_t t1 = *h + SPC_S1(e) + SPC_CH(e,f,g) + kw;
    *d += t1;
    *h = t1 + SPC_S0(a) + SPC_MAJ(a,b,c);
}

/* Message word i of a block's rounds 16 * j + i: the block's own for the first
 * sixteen, then each computed in place over the sixteen before it. */
static SP_INLINE uint32_t sp_crypto_sha256_word(uint32_t w[16], int j, int i) {
    if (j)
        w[i] += SPC_s1(w[(i + 14) & 15]) + w[(i + 9) & 15] + SPC_s0(w[(i + 1) & 15]);
    return w[i];
}

/* One block in portable C. Kept a function of its own: where the CPU lacks
 * the SHA extensions below, a build runs this as it did before they were
 * here, behind one test a call. Sixteen rounds are written out a pass, over
 * a schedule of sixteen words rather than sixty-four: gcc -O2 keeps a loop
 * of one round, with its eight moves and a 256-byte schedule in memory, two
 * to three times slower. */
static SP_NOINLINE void sp_crypto_sha256_block(uint32_t H[8], const uint8_t p[64]) {
    uint32_t w[16];
    uint32_t a = H[0], b = H[1], c = H[2], d = H[3], e = H[4], f = H[5], g = H[6], h = H[7];
    int i, j;
    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)p[i*4] << 24) | ((uint32_t)p[i*4+1] << 16) |
               ((uint32_t)p[i*4+2] << 8) |  (uint32_t)p[i*4+3];
    }
    for (j = 0; j < 4; j++) {
        const uint32_t *k = sp_crypto_sha256_k + 16 * j;
        sp_crypto_sha256_round(a, b, c, &d, e, f, g, &h, k[0]  + sp_crypto_sha256_word(w, j, 0));
        sp_crypto_sha256_round(h, a, b, &c, d, e, f, &g, k[1]  + sp_crypto_sha256_word(w, j, 1));
        sp_crypto_sha256_round(g, h, a, &b, c, d, e, &f, k[2]  + sp_crypto_sha256_word(w, j, 2));
        sp_crypto_sha256_round(f, g, h, &a, b, c, d, &e, k[3]  + sp_crypto_sha256_word(w, j, 3));
        sp_crypto_sha256_round(e, f, g, &h, a, b, c, &d, k[4]  + sp_crypto_sha256_word(w, j, 4));
        sp_crypto_sha256_round(d, e, f, &g, h, a, b, &c, k[5]  + sp_crypto_sha256_word(w, j, 5));
        sp_crypto_sha256_round(c, d, e, &f, g, h, a, &b, k[6]  + sp_crypto_sha256_word(w, j, 6));
        sp_crypto_sha256_round(b, c, d, &e, f, g, h, &a, k[7]  + sp_crypto_sha256_word(w, j, 7));
        sp_crypto_sha256_round(a, b, c, &d, e, f, g, &h, k[8]  + sp_crypto_sha256_word(w, j, 8));
        sp_crypto_sha256_round(h, a, b, &c, d, e, f, &g, k[9]  + sp_crypto_sha256_word(w, j, 9));
        sp_crypto_sha256_round(g, h, a, &b, c, d, e, &f, k[10] + sp_crypto_sha256_word(w, j, 10));
        sp_crypto_sha256_round(f, g, h, &a, b, c, d, &e, k[11] + sp_crypto_sha256_word(w, j, 11));
        sp_crypto_sha256_round(e, f, g, &h, a, b, c, &d, k[12] + sp_crypto_sha256_word(w, j, 12));
        sp_crypto_sha256_round(d, e, f, &g, h, a, b, &c, k[13] + sp_crypto_sha256_word(w, j, 13));
        sp_crypto_sha256_round(c, d, e, &f, g, h, a, &b, k[14] + sp_crypto_sha256_word(w, j, 14));
        sp_crypto_sha256_round(b, c, d, &e, f, g, h, &a, k[15] + sp_crypto_sha256_word(w, j, 15));
    }
    H[0]+=a; H[1]+=b; H[2]+=c; H[3]+=d;
    H[4]+=e; H[5]+=f; H[6]+=g; H[7]+=h;
}

#if SP_HAVE_X86_SHA
/* The same compression on the x86 SHA extensions (FIPS-180-4 unchanged: one
 * instruction runs two rounds, two more extend the message schedule). The
 * state is kept as the two halves the round instruction takes, ABEF and
 * CDGH, and the schedule as four registers of four words. */

/* Four rounds: words w plus their four constants, two rounds a half. */
SP_TARGET_X86_SHA static SP_INLINE void sp_crypto_sha256_ni_rounds(__m128i *abef, __m128i *cdgh, __m128i w, int i) {
    __m128i k = _mm_add_epi32(w, _mm_loadu_si128((const __m128i *)&sp_crypto_sha256_k[4 * i]));
    *cdgh = _mm_sha256rnds2_epu32(*cdgh, *abef, k);
    *abef = _mm_sha256rnds2_epu32(*abef, *cdgh, _mm_shuffle_epi32(k, 0x0E));
}

/* The next four schedule words from the sixteen before them, oldest first. */
SP_TARGET_X86_SHA static SP_INLINE __m128i sp_crypto_sha256_ni_next(__m128i w4, __m128i w3, __m128i w2, __m128i w1) {
    __m128i w = _mm_add_epi32(_mm_sha256msg1_epu32(w4, w3), _mm_alignr_epi8(w1, w2, 4));
    return _mm_sha256msg2_epu32(w, w1);
}

/* n blocks at p into H. The state stays in its two registers from the first
 * block to the last. */
SP_TARGET_X86_SHA static void sp_crypto_sha256_blocks_ni(uint32_t H[8], const uint8_t *p, size_t n) {
    const __m128i be = _mm_set_epi64x(0x0c0d0e0f08090a0bLL, 0x0405060700010203LL);  /* big-endian words */
    __m128i t = _mm_shuffle_epi32(_mm_loadu_si128((const __m128i *)&H[0]), 0xB1);     /* CDAB */
    __m128i cdgh = _mm_shuffle_epi32(_mm_loadu_si128((const __m128i *)&H[4]), 0x1B);  /* EFGH */
    __m128i abef = _mm_alignr_epi8(t, cdgh, 8);
    cdgh = _mm_blend_epi16(cdgh, t, 0xF0);
    for (; n > 0; n--, p += 64) {
        __m128i abef0 = abef, cdgh0 = cdgh;
        __m128i w0 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)p), be);
        __m128i w1 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(p + 16)), be);
        __m128i w2 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(p + 32)), be);
        __m128i w3 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(p + 48)), be);
        sp_crypto_sha256_ni_rounds(&abef, &cdgh, w0, 0);
        sp_crypto_sha256_ni_rounds(&abef, &cdgh, w1, 1);
        sp_crypto_sha256_ni_rounds(&abef, &cdgh, w2, 2);
        sp_crypto_sha256_ni_rounds(&abef, &cdgh, w3, 3);
        for (int i = 4; i < 16; i += 4) {
            w0 = sp_crypto_sha256_ni_next(w0, w1, w2, w3);
            sp_crypto_sha256_ni_rounds(&abef, &cdgh, w0, i);
            w1 = sp_crypto_sha256_ni_next(w1, w2, w3, w0);
            sp_crypto_sha256_ni_rounds(&abef, &cdgh, w1, i + 1);
            w2 = sp_crypto_sha256_ni_next(w2, w3, w0, w1);
            sp_crypto_sha256_ni_rounds(&abef, &cdgh, w2, i + 2);
            w3 = sp_crypto_sha256_ni_next(w3, w0, w1, w2);
            sp_crypto_sha256_ni_rounds(&abef, &cdgh, w3, i + 3);
        }
        abef = _mm_add_epi32(abef, abef0);
        cdgh = _mm_add_epi32(cdgh, cdgh0);
    }
    t = _mm_shuffle_epi32(abef, 0x1B);        /* FEBA */
    cdgh = _mm_shuffle_epi32(cdgh, 0xB1);     /* DCHG */
    _mm_storeu_si128((__m128i *)&H[0], _mm_blend_epi16(t, cdgh, 0xF0));
    _mm_storeu_si128((__m128i *)&H[4], _mm_alignr_epi8(cdgh, t, 8));
}

/* Whether this CPU has the SHA extensions, and the SSSE3 and SSE4.1 the
 * function above (and SHA-1's below) is compiled with: one CPUID bit covers
 * the SHA-1 and SHA-256 instructions both. Leaf 7 EBX bit 29, leaf 1 ECX bits
 * 9 and 19. They use the SSE registers, which every x86-64 system saves, so
 * there is no operating-system side to ask. */
static SP_NOINLINE SP_COLD int sp_crypto_sha_ni_probe(void) {
    unsigned int a, b, c, d;
    if (__get_cpuid_max(0, 0) < 7) return 0;
    __cpuid(1, a, b, c, d);
    if ((c & (1u << 9)) == 0 || (c & (1u << 19)) == 0) return 0;
    __cpuid_count(7, 0, a, b, c, d);
    return (int)((b >> 29) & 1);
}

/* The answer, asked once a process: 0 not asked yet, 1 yes, -1 no. */
static int sp_crypto_sha_ni_state;

/* Whether to take the SHA-extension functions. Threads that ask at the same
 * moment store the same value. */
static SP_INLINE int sp_crypto_sha_ni(void) {
    int s = SP_ATOMIC_LOAD(&sp_crypto_sha_ni_state, __ATOMIC_RELAXED);
    if (SP_UNLIKELY(s == 0)) {
        s = sp_crypto_sha_ni_probe() ? 1 : -1;
        SP_ATOMIC_STORE(&sp_crypto_sha_ni_state, s, __ATOMIC_RELAXED);
    }
    return s > 0;
}
#endif

/* n whole blocks at p into H: on the SHA extensions where the CPU has them,
 * by the C above everywhere else. */
static void sp_crypto_sha256_blocks(uint32_t H[8], const uint8_t *p, size_t n) {
#if SP_HAVE_X86_SHA
    if (sp_crypto_sha_ni()) {
        sp_crypto_sha256_blocks_ni(H, p, n);
        return;
    }
#endif
    for (; n > 0; n--, p += 64) sp_crypto_sha256_block(H, p);
}

#endif /* SP_HAVE_ARM_SHA2 */

static void sp_crypto_store_be32(uint8_t *out, const uint32_t *H, int n) {
#if SP_HAVE_ARM_SHA2
    if (n == 8) {
        vst1q_u8(out,      vrev32q_u8(vreinterpretq_u8_u32(vld1q_u32(H))));
        vst1q_u8(out + 16, vrev32q_u8(vreinterpretq_u8_u32(vld1q_u32(H + 4))));
        return;
    }
#endif
    for (int i = 0; i < n; i++) {
        out[i*4]   = (uint8_t)(H[i] >> 24);
        out[i*4+1] = (uint8_t)(H[i] >> 16);
        out[i*4+2] = (uint8_t)(H[i] >> 8);
        out[i*4+3] = (uint8_t)(H[i]);
    }
}

/* SHA-256 of len bytes: the whole blocks straight from msg, then the padded
 * tail (one block, or two when the length field does not fit beside it). */
static void sp_crypto_sha256(const uint8_t *msg, size_t len, uint8_t out[32]) {
    uint32_t H[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };
    uint8_t buf[64];
    size_t i, full = len & ~((size_t)63);
    if (full) sp_crypto_sha256_blocks(H, msg, full / 64);
    size_t rem = len - full;
    for (i = 0; i < rem; i++) buf[i] = msg[full + i];
    buf[rem] = 0x80;
    if (rem >= 56) {
        for (i = rem + 1; i < 64; i++) buf[i] = 0;
        sp_crypto_sha256_blocks(H, buf, 1);
        for (i = 0; i < 56; i++) buf[i] = 0;
    }
else {
        for (i = rem + 1; i < 56; i++) buf[i] = 0;
    }
    uint64_t bits = (uint64_t)len * 8;
    for (i = 0; i < 8; i++) buf[56 + i] = (uint8_t)(bits >> (56 - 8*i));
    sp_crypto_sha256_blocks(H, buf, 1);
    sp_crypto_store_be32(out, H, 8);
}

/* ---------- SHA-1 ----------
 * FIPS-180-4 (legacy hash, kept for WebSocket handshake -- RFC 6455
 * requires SHA-1 specifically for Sec-WebSocket-Accept -- and for the
 * HMAC-SHA1 that STUN and SRTP authenticate with). Do not use for new
 * security designs; SHA-256 is the right primitive for those. Compact
 * reference implementation -- public domain. The CPU's SHA instructions
 * run the same compression where SHA-256's do: on a little-endian AArch64
 * SHA2 target always (its feature covers both hashes), on an x86-64 CPU
 * with the SHA extensions when it says so.
 */

#if SP_HAVE_ARM_SHA2
/* Four rounds on words w, round function f of rounds 20f to 20f + 19: one
 * instruction for the rounds, and sha1h for the E of the next four, from
 * this group's A before the rounds change it. */
static SP_INLINE uint32x4_t sp_crypto_sha1_arm_rounds(uint32x4_t abcd, uint32_t *e, uint32x4_t w, int f) {
    static const uint32_t k[4] = { 0x5A827999, 0x6ED9EBA1, 0x8F1BBCDC, 0xCA62C1D6 };
    uint32x4_t wk = vaddq_u32(w, vdupq_n_u32(k[f]));
    uint32_t next = vsha1h_u32(vgetq_lane_u32(abcd, 0));
    if (f == 0)
        abcd = vsha1cq_u32(abcd, *e, wk);
    else if (f == 2)
        abcd = vsha1mq_u32(abcd, *e, wk);
    else
        abcd = vsha1pq_u32(abcd, *e, wk);
    *e = next;
    return abcd;
}

/* The next four schedule words from the sixteen before them, oldest first. */
static SP_INLINE uint32x4_t sp_crypto_sha1_arm_next(uint32x4_t w4, uint32x4_t w3, uint32x4_t w2, uint32x4_t w1) {
    return vsha1su1q_u32(vsha1su0q_u32(w4, w3, w2), w1);
}

/* n blocks at p into H, the twenty groups of four rounds written out so
 * that each names its round function and its register. */
static void sp_crypto_sha1_blocks(uint32_t H[5], const uint8_t *p, size_t n) {
    uint32x4_t abcd = vld1q_u32(H);
    uint32_t e = H[4];
    for (; n > 0; n--, p += 64) {
        uint32x4_t abcd0 = abcd;
        uint32_t e0 = e;
        uint32x4_t w0 = sp_crypto_load_be32x4(p);
        uint32x4_t w1 = sp_crypto_load_be32x4(p + 16);
        uint32x4_t w2 = sp_crypto_load_be32x4(p + 32);
        uint32x4_t w3 = sp_crypto_load_be32x4(p + 48);
        abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w0, 0);                                                /* 0-3 */
        abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w1, 0);
        abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w2, 0);
        abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w3, 0);
        w0 = sp_crypto_sha1_arm_next(w0, w1, w2, w3); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w0, 0);  /* 16-19 */
        w1 = sp_crypto_sha1_arm_next(w1, w2, w3, w0); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w1, 1);  /* 20-23 */
        w2 = sp_crypto_sha1_arm_next(w2, w3, w0, w1); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w2, 1);
        w3 = sp_crypto_sha1_arm_next(w3, w0, w1, w2); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w3, 1);
        w0 = sp_crypto_sha1_arm_next(w0, w1, w2, w3); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w0, 1);
        w1 = sp_crypto_sha1_arm_next(w1, w2, w3, w0); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w1, 1);
        w2 = sp_crypto_sha1_arm_next(w2, w3, w0, w1); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w2, 2);  /* 40-43 */
        w3 = sp_crypto_sha1_arm_next(w3, w0, w1, w2); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w3, 2);
        w0 = sp_crypto_sha1_arm_next(w0, w1, w2, w3); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w0, 2);
        w1 = sp_crypto_sha1_arm_next(w1, w2, w3, w0); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w1, 2);
        w2 = sp_crypto_sha1_arm_next(w2, w3, w0, w1); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w2, 2);
        w3 = sp_crypto_sha1_arm_next(w3, w0, w1, w2); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w3, 3);  /* 60-63 */
        w0 = sp_crypto_sha1_arm_next(w0, w1, w2, w3); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w0, 3);
        w1 = sp_crypto_sha1_arm_next(w1, w2, w3, w0); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w1, 3);
        w2 = sp_crypto_sha1_arm_next(w2, w3, w0, w1); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w2, 3);
        w3 = sp_crypto_sha1_arm_next(w3, w0, w1, w2); abcd = sp_crypto_sha1_arm_rounds(abcd, &e, w3, 3);  /* 76-79 */
        abcd = vaddq_u32(abcd, abcd0);
        e += e0;
    }
    vst1q_u32(H, abcd);
    H[4] = e;
}
#else
/* Unrolled 80-round portable SHA-1 compression over n 64-byte blocks: four
 * branchless 20-round passes with 5-round in-place register rotation, a 16-word
 * ring-buffer message schedule, and H[0..4] kept register-resident across
 * blocks. */
#define SPC_SHA1_W(i) (w[(i) & 15] = sp_crypto_rotl32( \
    w[((i) + 13) & 15] ^ w[((i) + 8) & 15] ^ w[((i) + 2) & 15] ^ w[(i) & 15], 1))
#define SPC_SHA1_STEP(f, a, b, c, d, e, k, wval) do { \
    (e) += sp_crypto_rotl32((a), 5) + (f) + (k) + (wval); \
    (b) = sp_crypto_rotl32((b), 30); \
} while (0)

static SP_NOINLINE void sp_crypto_sha1_blocks_c(uint32_t H[5], const uint8_t *p, size_t n) {
    uint32_t h0 = H[0], h1 = H[1], h2 = H[2], h3 = H[3], h4 = H[4];
    for (; n > 0; n--, p += 64) {
        uint32_t w[16];
        for (int i = 0; i < 16; i++)
            w[i] = sp_crypto_load_be32(p + i * 4);
        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;

        /* Rounds 0..19: Ch(b, c, d) = d ^ (b & (c ^ d)), K = 0x5A827999 */
        SPC_SHA1_STEP(d ^ (b & (c ^ d)), a, b, c, d, e, 0x5A827999u, w[0]);
        SPC_SHA1_STEP(c ^ (a & (b ^ c)), e, a, b, c, d, 0x5A827999u, w[1]);
        SPC_SHA1_STEP(b ^ (e & (a ^ b)), d, e, a, b, c, 0x5A827999u, w[2]);
        SPC_SHA1_STEP(a ^ (d & (e ^ a)), c, d, e, a, b, 0x5A827999u, w[3]);
        SPC_SHA1_STEP(e ^ (c & (d ^ e)), b, c, d, e, a, 0x5A827999u, w[4]);

        SPC_SHA1_STEP(d ^ (b & (c ^ d)), a, b, c, d, e, 0x5A827999u, w[5]);
        SPC_SHA1_STEP(c ^ (a & (b ^ c)), e, a, b, c, d, 0x5A827999u, w[6]);
        SPC_SHA1_STEP(b ^ (e & (a ^ b)), d, e, a, b, c, 0x5A827999u, w[7]);
        SPC_SHA1_STEP(a ^ (d & (e ^ a)), c, d, e, a, b, 0x5A827999u, w[8]);
        SPC_SHA1_STEP(e ^ (c & (d ^ e)), b, c, d, e, a, 0x5A827999u, w[9]);

        SPC_SHA1_STEP(d ^ (b & (c ^ d)), a, b, c, d, e, 0x5A827999u, w[10]);
        SPC_SHA1_STEP(c ^ (a & (b ^ c)), e, a, b, c, d, 0x5A827999u, w[11]);
        SPC_SHA1_STEP(b ^ (e & (a ^ b)), d, e, a, b, c, 0x5A827999u, w[12]);
        SPC_SHA1_STEP(a ^ (d & (e ^ a)), c, d, e, a, b, 0x5A827999u, w[13]);
        SPC_SHA1_STEP(e ^ (c & (d ^ e)), b, c, d, e, a, 0x5A827999u, w[14]);

        SPC_SHA1_STEP(d ^ (b & (c ^ d)), a, b, c, d, e, 0x5A827999u, w[15]);
        SPC_SHA1_STEP(c ^ (a & (b ^ c)), e, a, b, c, d, 0x5A827999u, SPC_SHA1_W(16));
        SPC_SHA1_STEP(b ^ (e & (a ^ b)), d, e, a, b, c, 0x5A827999u, SPC_SHA1_W(17));
        SPC_SHA1_STEP(a ^ (d & (e ^ a)), c, d, e, a, b, 0x5A827999u, SPC_SHA1_W(18));
        SPC_SHA1_STEP(e ^ (c & (d ^ e)), b, c, d, e, a, 0x5A827999u, SPC_SHA1_W(19));

        /* Rounds 20..39: Parity(b, c, d) = b ^ c ^ d, K = 0x6ED9EBA1 */
        SPC_SHA1_STEP(b ^ c ^ d, a, b, c, d, e, 0x6ED9EBA1u, SPC_SHA1_W(20));
        SPC_SHA1_STEP(a ^ b ^ c, e, a, b, c, d, 0x6ED9EBA1u, SPC_SHA1_W(21));
        SPC_SHA1_STEP(e ^ a ^ b, d, e, a, b, c, 0x6ED9EBA1u, SPC_SHA1_W(22));
        SPC_SHA1_STEP(d ^ e ^ a, c, d, e, a, b, 0x6ED9EBA1u, SPC_SHA1_W(23));
        SPC_SHA1_STEP(c ^ d ^ e, b, c, d, e, a, 0x6ED9EBA1u, SPC_SHA1_W(24));

        SPC_SHA1_STEP(b ^ c ^ d, a, b, c, d, e, 0x6ED9EBA1u, SPC_SHA1_W(25));
        SPC_SHA1_STEP(a ^ b ^ c, e, a, b, c, d, 0x6ED9EBA1u, SPC_SHA1_W(26));
        SPC_SHA1_STEP(e ^ a ^ b, d, e, a, b, c, 0x6ED9EBA1u, SPC_SHA1_W(27));
        SPC_SHA1_STEP(d ^ e ^ a, c, d, e, a, b, 0x6ED9EBA1u, SPC_SHA1_W(28));
        SPC_SHA1_STEP(c ^ d ^ e, b, c, d, e, a, 0x6ED9EBA1u, SPC_SHA1_W(29));

        SPC_SHA1_STEP(b ^ c ^ d, a, b, c, d, e, 0x6ED9EBA1u, SPC_SHA1_W(30));
        SPC_SHA1_STEP(a ^ b ^ c, e, a, b, c, d, 0x6ED9EBA1u, SPC_SHA1_W(31));
        SPC_SHA1_STEP(e ^ a ^ b, d, e, a, b, c, 0x6ED9EBA1u, SPC_SHA1_W(32));
        SPC_SHA1_STEP(d ^ e ^ a, c, d, e, a, b, 0x6ED9EBA1u, SPC_SHA1_W(33));
        SPC_SHA1_STEP(c ^ d ^ e, b, c, d, e, a, 0x6ED9EBA1u, SPC_SHA1_W(34));

        SPC_SHA1_STEP(b ^ c ^ d, a, b, c, d, e, 0x6ED9EBA1u, SPC_SHA1_W(35));
        SPC_SHA1_STEP(a ^ b ^ c, e, a, b, c, d, 0x6ED9EBA1u, SPC_SHA1_W(36));
        SPC_SHA1_STEP(e ^ a ^ b, d, e, a, b, c, 0x6ED9EBA1u, SPC_SHA1_W(37));
        SPC_SHA1_STEP(d ^ e ^ a, c, d, e, a, b, 0x6ED9EBA1u, SPC_SHA1_W(38));
        SPC_SHA1_STEP(c ^ d ^ e, b, c, d, e, a, 0x6ED9EBA1u, SPC_SHA1_W(39));

        /* Rounds 40..59: Maj(b, c, d) = ((b | c) & d) | (b & c), K = 0x8F1BBCDC */
        SPC_SHA1_STEP(((b | c) & d) | (b & c), a, b, c, d, e, 0x8F1BBCDCu, SPC_SHA1_W(40));
        SPC_SHA1_STEP(((a | b) & c) | (a & b), e, a, b, c, d, 0x8F1BBCDCu, SPC_SHA1_W(41));
        SPC_SHA1_STEP(((e | a) & b) | (e & a), d, e, a, b, c, 0x8F1BBCDCu, SPC_SHA1_W(42));
        SPC_SHA1_STEP(((d | e) & a) | (d & e), c, d, e, a, b, 0x8F1BBCDCu, SPC_SHA1_W(43));
        SPC_SHA1_STEP(((c | d) & e) | (c & d), b, c, d, e, a, 0x8F1BBCDCu, SPC_SHA1_W(44));

        SPC_SHA1_STEP(((b | c) & d) | (b & c), a, b, c, d, e, 0x8F1BBCDCu, SPC_SHA1_W(45));
        SPC_SHA1_STEP(((a | b) & c) | (a & b), e, a, b, c, d, 0x8F1BBCDCu, SPC_SHA1_W(46));
        SPC_SHA1_STEP(((e | a) & b) | (e & a), d, e, a, b, c, 0x8F1BBCDCu, SPC_SHA1_W(47));
        SPC_SHA1_STEP(((d | e) & a) | (d & e), c, d, e, a, b, 0x8F1BBCDCu, SPC_SHA1_W(48));
        SPC_SHA1_STEP(((c | d) & e) | (c & d), b, c, d, e, a, 0x8F1BBCDCu, SPC_SHA1_W(49));

        SPC_SHA1_STEP(((b | c) & d) | (b & c), a, b, c, d, e, 0x8F1BBCDCu, SPC_SHA1_W(50));
        SPC_SHA1_STEP(((a | b) & c) | (a & b), e, a, b, c, d, 0x8F1BBCDCu, SPC_SHA1_W(51));
        SPC_SHA1_STEP(((e | a) & b) | (e & a), d, e, a, b, c, 0x8F1BBCDCu, SPC_SHA1_W(52));
        SPC_SHA1_STEP(((d | e) & a) | (d & e), c, d, e, a, b, 0x8F1BBCDCu, SPC_SHA1_W(53));
        SPC_SHA1_STEP(((c | d) & e) | (c & d), b, c, d, e, a, 0x8F1BBCDCu, SPC_SHA1_W(54));

        SPC_SHA1_STEP(((b | c) & d) | (b & c), a, b, c, d, e, 0x8F1BBCDCu, SPC_SHA1_W(55));
        SPC_SHA1_STEP(((a | b) & c) | (a & b), e, a, b, c, d, 0x8F1BBCDCu, SPC_SHA1_W(56));
        SPC_SHA1_STEP(((e | a) & b) | (e & a), d, e, a, b, c, 0x8F1BBCDCu, SPC_SHA1_W(57));
        SPC_SHA1_STEP(((d | e) & a) | (d & e), c, d, e, a, b, 0x8F1BBCDCu, SPC_SHA1_W(58));
        SPC_SHA1_STEP(((c | d) & e) | (c & d), b, c, d, e, a, 0x8F1BBCDCu, SPC_SHA1_W(59));

        /* Rounds 60..79: Parity(b, c, d) = b ^ c ^ d, K = 0xCA62C1D6 */
        SPC_SHA1_STEP(b ^ c ^ d, a, b, c, d, e, 0xCA62C1D6u, SPC_SHA1_W(60));
        SPC_SHA1_STEP(a ^ b ^ c, e, a, b, c, d, 0xCA62C1D6u, SPC_SHA1_W(61));
        SPC_SHA1_STEP(e ^ a ^ b, d, e, a, b, c, 0xCA62C1D6u, SPC_SHA1_W(62));
        SPC_SHA1_STEP(d ^ e ^ a, c, d, e, a, b, 0xCA62C1D6u, SPC_SHA1_W(63));
        SPC_SHA1_STEP(c ^ d ^ e, b, c, d, e, a, 0xCA62C1D6u, SPC_SHA1_W(64));

        SPC_SHA1_STEP(b ^ c ^ d, a, b, c, d, e, 0xCA62C1D6u, SPC_SHA1_W(65));
        SPC_SHA1_STEP(a ^ b ^ c, e, a, b, c, d, 0xCA62C1D6u, SPC_SHA1_W(66));
        SPC_SHA1_STEP(e ^ a ^ b, d, e, a, b, c, 0xCA62C1D6u, SPC_SHA1_W(67));
        SPC_SHA1_STEP(d ^ e ^ a, c, d, e, a, b, 0xCA62C1D6u, SPC_SHA1_W(68));
        SPC_SHA1_STEP(c ^ d ^ e, b, c, d, e, a, 0xCA62C1D6u, SPC_SHA1_W(69));

        SPC_SHA1_STEP(b ^ c ^ d, a, b, c, d, e, 0xCA62C1D6u, SPC_SHA1_W(70));
        SPC_SHA1_STEP(a ^ b ^ c, e, a, b, c, d, 0xCA62C1D6u, SPC_SHA1_W(71));
        SPC_SHA1_STEP(e ^ a ^ b, d, e, a, b, c, 0xCA62C1D6u, SPC_SHA1_W(72));
        SPC_SHA1_STEP(d ^ e ^ a, c, d, e, a, b, 0xCA62C1D6u, SPC_SHA1_W(73));
        SPC_SHA1_STEP(c ^ d ^ e, b, c, d, e, a, 0xCA62C1D6u, SPC_SHA1_W(74));

        SPC_SHA1_STEP(b ^ c ^ d, a, b, c, d, e, 0xCA62C1D6u, SPC_SHA1_W(75));
        SPC_SHA1_STEP(a ^ b ^ c, e, a, b, c, d, 0xCA62C1D6u, SPC_SHA1_W(76));
        SPC_SHA1_STEP(e ^ a ^ b, d, e, a, b, c, 0xCA62C1D6u, SPC_SHA1_W(77));
        SPC_SHA1_STEP(d ^ e ^ a, c, d, e, a, b, 0xCA62C1D6u, SPC_SHA1_W(78));
        SPC_SHA1_STEP(c ^ d ^ e, b, c, d, e, a, 0xCA62C1D6u, SPC_SHA1_W(79));

        h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
    }
    H[0] = h0; H[1] = h1; H[2] = h2; H[3] = h3; H[4] = h4;
}
#undef SPC_SHA1_W
#undef SPC_SHA1_STEP

#if SP_HAVE_X86_SHA
/* SHA-1 on the x86 SHA extensions. sha1rnds4 runs four rounds and takes the
 * round function as an immediate, so each one is spelled out. */
SP_TARGET_X86_SHA static SP_INLINE __m128i sp_crypto_sha1_ni_rounds(__m128i abcd, __m128i e, int f) {
    switch (f) {
    case 0:
        return _mm_sha1rnds4_epu32(abcd, e, 0);
    case 1:
        return _mm_sha1rnds4_epu32(abcd, e, 1);
    case 2:
        return _mm_sha1rnds4_epu32(abcd, e, 2);
    default:
        return _mm_sha1rnds4_epu32(abcd, e, 3);
    }
}

/* The next four schedule words from the sixteen before them, oldest first. */
SP_TARGET_X86_SHA static SP_INLINE __m128i sp_crypto_sha1_ni_next(__m128i w4, __m128i w3, __m128i w2, __m128i w1) {
    return _mm_sha1msg2_epu32(_mm_xor_si128(_mm_sha1msg1_epu32(w4, w3), w2), w1);
}

/* Four rounds after the first four: sha1nexte makes their E from the A the
 * group before began with (*a) and adds the words; this group's A is kept
 * for the next. */
SP_TARGET_X86_SHA static SP_INLINE void sp_crypto_sha1_ni_group(__m128i *abcd, __m128i *a, __m128i w, int f) {
    __m128i e = _mm_sha1nexte_epu32(*a, w);
    *a = *abcd;
    *abcd = sp_crypto_sha1_ni_rounds(*abcd, e, f);
}

/* n blocks at p into H. A is the high lane of abcd and E the high lane of e,
 * as the instructions take them, and the words are loaded reversed. */
SP_TARGET_X86_SHA static void sp_crypto_sha1_blocks_ni(uint32_t H[5], const uint8_t *p, size_t n) {
    const __m128i be = _mm_set_epi64x(0x0001020304050607LL, 0x08090a0b0c0d0e0fLL);
    __m128i abcd = _mm_shuffle_epi32(_mm_loadu_si128((const __m128i *)H), 0x1B);
    __m128i e = _mm_set_epi32((int)H[4], 0, 0, 0);
    for (; n > 0; n--, p += 64) {
        __m128i abcd0 = abcd, e0 = e, a = abcd;
        __m128i w0 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)p), be);
        __m128i w1 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(p + 16)), be);
        __m128i w2 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(p + 32)), be);
        __m128i w3 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(p + 48)), be);
        abcd = sp_crypto_sha1_ni_rounds(abcd, _mm_add_epi32(e, w0), 0);                          /* 0-3 */
        sp_crypto_sha1_ni_group(&abcd, &a, w1, 0);
        sp_crypto_sha1_ni_group(&abcd, &a, w2, 0);
        sp_crypto_sha1_ni_group(&abcd, &a, w3, 0);
        w0 = sp_crypto_sha1_ni_next(w0, w1, w2, w3); sp_crypto_sha1_ni_group(&abcd, &a, w0, 0);  /* 16-19 */
        w1 = sp_crypto_sha1_ni_next(w1, w2, w3, w0); sp_crypto_sha1_ni_group(&abcd, &a, w1, 1);  /* 20-23 */
        w2 = sp_crypto_sha1_ni_next(w2, w3, w0, w1); sp_crypto_sha1_ni_group(&abcd, &a, w2, 1);
        w3 = sp_crypto_sha1_ni_next(w3, w0, w1, w2); sp_crypto_sha1_ni_group(&abcd, &a, w3, 1);
        w0 = sp_crypto_sha1_ni_next(w0, w1, w2, w3); sp_crypto_sha1_ni_group(&abcd, &a, w0, 1);
        w1 = sp_crypto_sha1_ni_next(w1, w2, w3, w0); sp_crypto_sha1_ni_group(&abcd, &a, w1, 1);
        w2 = sp_crypto_sha1_ni_next(w2, w3, w0, w1); sp_crypto_sha1_ni_group(&abcd, &a, w2, 2);  /* 40-43 */
        w3 = sp_crypto_sha1_ni_next(w3, w0, w1, w2); sp_crypto_sha1_ni_group(&abcd, &a, w3, 2);
        w0 = sp_crypto_sha1_ni_next(w0, w1, w2, w3); sp_crypto_sha1_ni_group(&abcd, &a, w0, 2);
        w1 = sp_crypto_sha1_ni_next(w1, w2, w3, w0); sp_crypto_sha1_ni_group(&abcd, &a, w1, 2);
        w2 = sp_crypto_sha1_ni_next(w2, w3, w0, w1); sp_crypto_sha1_ni_group(&abcd, &a, w2, 2);
        w3 = sp_crypto_sha1_ni_next(w3, w0, w1, w2); sp_crypto_sha1_ni_group(&abcd, &a, w3, 3);  /* 60-63 */
        w0 = sp_crypto_sha1_ni_next(w0, w1, w2, w3); sp_crypto_sha1_ni_group(&abcd, &a, w0, 3);
        w1 = sp_crypto_sha1_ni_next(w1, w2, w3, w0); sp_crypto_sha1_ni_group(&abcd, &a, w1, 3);
        w2 = sp_crypto_sha1_ni_next(w2, w3, w0, w1); sp_crypto_sha1_ni_group(&abcd, &a, w2, 3);
        w3 = sp_crypto_sha1_ni_next(w3, w0, w1, w2); sp_crypto_sha1_ni_group(&abcd, &a, w3, 3);  /* 76-79 */
        e = _mm_sha1nexte_epu32(a, e0);
        abcd = _mm_add_epi32(abcd, abcd0);
    }
    _mm_storeu_si128((__m128i *)H, _mm_shuffle_epi32(abcd, 0x1B));
    H[4] = (uint32_t)_mm_extract_epi32(e, 3);
}
#endif

/* n whole blocks at p into H: on the SHA extensions where the CPU has them,
 * by the C above everywhere else. */
static void sp_crypto_sha1_blocks(uint32_t H[5], const uint8_t *p, size_t n) {
#if SP_HAVE_X86_SHA
    if (sp_crypto_sha_ni()) {
        sp_crypto_sha1_blocks_ni(H, p, n);
        return;
    }
#endif
    sp_crypto_sha1_blocks_c(H, p, n);
}
#endif /* SP_HAVE_ARM_SHA2 */

static void sp_crypto_sha1(const uint8_t *msg, size_t len, uint8_t out[20]) {
    uint32_t H[5] = {
        0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0
    };
    uint8_t buf[64];
    size_t i, full = len & ~((size_t)63);
    if (full) sp_crypto_sha1_blocks(H, msg, full / 64);
    size_t rem = len - full;
    for (i = 0; i < rem; i++) buf[i] = msg[full + i];
    buf[rem] = 0x80;
    if (rem >= 56) {
        for (i = rem + 1; i < 64; i++) buf[i] = 0;
        sp_crypto_sha1_blocks(H, buf, 1);
        for (i = 0; i < 56; i++) buf[i] = 0;
    }
else {
        for (i = rem + 1; i < 56; i++) buf[i] = 0;
    }
    uint64_t bits = (uint64_t)len * 8;
    for (i = 0; i < 8; i++) buf[56 + i] = (uint8_t)(bits >> (56 - 8*i));
    sp_crypto_sha1_blocks(H, buf, 1);
    sp_crypto_store_be32(out, H, 5);
}

static SP_TLS char sp_crypto_sha256_hex_buf[65];

/* SHA-256(msg) -> 64-char lowercase hex. The `digest` spin package binds
   Digest::SHA256.hexdigest to this. Same static-buffer contract as the
   sibling helpers. */
const char *sp_crypto_sha256_hex(const char *msg) {SP_GC_ROOT_STR(msg);
    uint8_t out[32];
    sp_crypto_sha256((const uint8_t *)msg, sp_str_byte_len(msg), out);
    static const char H[] = "0123456789abcdef";
    int i;
    for (i = 0; i < 32; i++) {
        sp_crypto_sha256_hex_buf[i*2]   = H[(out[i] >> 4) & 0xf];
        sp_crypto_sha256_hex_buf[i*2+1] = H[out[i] & 0xf];
    }
    sp_crypto_sha256_hex_buf[64] = '\0';
    return sp_crypto_sha256_hex_buf;
}

/* SHA-256(msg) -> the raw 32 digest bytes. Digest::SHA256.digest binds here
   through the native binding's `:cbinstr` return mode, which reads the exact
   length from sp_ffi_bin_len rather than calling strlen -- a binary digest
   contains NUL bytes roughly one time in eight. Same static-buffer contract as
   the hex siblings. */
static SP_TLS char sp_crypto_sha256_bin_buf[32];

const char *sp_crypto_sha256_bin(const char *msg) {SP_GC_ROOT_STR(msg);
    sp_crypto_sha256((const uint8_t *)msg, sp_str_byte_len(msg),
                     (uint8_t *)sp_crypto_sha256_bin_buf);
    sp_ffi_bin_len = 32;
    return sp_crypto_sha256_bin_buf;
}

static SP_TLS char sp_crypto_sha1_hex_buf[41];

const char *sp_crypto_sha1_hex(const char *msg) {SP_GC_ROOT_STR(msg);
    uint8_t out[20];
    sp_crypto_sha1((const uint8_t *)msg, sp_str_byte_len(msg), out);
    static const char H[] = "0123456789abcdef";
    int i;
    for (i = 0; i < 20; i++) {
        sp_crypto_sha1_hex_buf[i*2]   = H[(out[i] >> 4) & 0xf];
        sp_crypto_sha1_hex_buf[i*2+1] = H[out[i] & 0xf];
    }
    sp_crypto_sha1_hex_buf[40] = '\0';
    return sp_crypto_sha1_hex_buf;
}

/* SHA-1(msg) -> the raw 20 digest bytes; see sp_crypto_sha256_bin. */
static SP_TLS char sp_crypto_sha1_bin_buf[20];

const char *sp_crypto_sha1_bin(const char *msg) {SP_GC_ROOT_STR(msg);
    sp_crypto_sha1((const uint8_t *)msg, sp_str_byte_len(msg),
                   (uint8_t *)sp_crypto_sha1_bin_buf);
    sp_ffi_bin_len = 20;
    return sp_crypto_sha1_bin_buf;
}

/* ---------- MD5 (RFC 1321) ----------
 * Legacy hash, bound for Digest::MD5: Active Storage's direct-upload
 * protocol checks a blob by the base64 MD5 of its bytes (#4631). Do not use
 * for new security designs. Compact reference implementation, public domain. */

#define SPC_MD5_STEP(f, a, b, c, d, x, k, s) do { \
    (a) += (f) + (x) + (k);                       \
    (a) = (b) + sp_crypto_rotl32((a), (s));       \
} while (0)

/* Unrolled 64-round MD5 compression over n 64-byte blocks with H[0..3] kept
 * register-resident across blocks, compile-time round constants/shifts/word
 * indices, and in-place rotated (a, b, c, d). */
static SP_NOINLINE void sp_crypto_md5_blocks(uint32_t *H, const uint8_t *p, size_t n) {
    uint32_t h0 = H[0], h1 = H[1], h2 = H[2], h3 = H[3];
    for (; n > 0; n--, p += 64) {
        uint32_t w[16];
        for (int i = 0; i < 16; i++) {
            const uint8_t *q = p + i * 4;
            w[i] = (uint32_t)q[0] | ((uint32_t)q[1] << 8) |
                   ((uint32_t)q[2] << 16) | ((uint32_t)q[3] << 24);
        }
        uint32_t a = h0, b = h1, c = h2, d = h3;

        /* Round 1: F(b, c, d) = d ^ (b & (c ^ d)) */
        SPC_MD5_STEP(d ^ (b & (c ^ d)), a, b, c, d, w[0],  0xd76aa478u,  7);
        SPC_MD5_STEP(c ^ (a & (b ^ c)), d, a, b, c, w[1],  0xe8c7b756u, 12);
        SPC_MD5_STEP(b ^ (d & (a ^ b)), c, d, a, b, w[2],  0x242070dbu, 17);
        SPC_MD5_STEP(a ^ (c & (d ^ a)), b, c, d, a, w[3],  0xc1bdceeeu, 22);
        SPC_MD5_STEP(d ^ (b & (c ^ d)), a, b, c, d, w[4],  0xf57c0fafu,  7);
        SPC_MD5_STEP(c ^ (a & (b ^ c)), d, a, b, c, w[5],  0x4787c62au, 12);
        SPC_MD5_STEP(b ^ (d & (a ^ b)), c, d, a, b, w[6],  0xa8304613u, 17);
        SPC_MD5_STEP(a ^ (c & (d ^ a)), b, c, d, a, w[7],  0xfd469501u, 22);
        SPC_MD5_STEP(d ^ (b & (c ^ d)), a, b, c, d, w[8],  0x698098d8u,  7);
        SPC_MD5_STEP(c ^ (a & (b ^ c)), d, a, b, c, w[9],  0x8b44f7afu, 12);
        SPC_MD5_STEP(b ^ (d & (a ^ b)), c, d, a, b, w[10], 0xffff5bb1u, 17);
        SPC_MD5_STEP(a ^ (c & (d ^ a)), b, c, d, a, w[11], 0x895cd7beu, 22);
        SPC_MD5_STEP(d ^ (b & (c ^ d)), a, b, c, d, w[12], 0x6b901122u,  7);
        SPC_MD5_STEP(c ^ (a & (b ^ c)), d, a, b, c, w[13], 0xfd987193u, 12);
        SPC_MD5_STEP(b ^ (d & (a ^ b)), c, d, a, b, w[14], 0xa679438eu, 17);
        SPC_MD5_STEP(a ^ (c & (d ^ a)), b, c, d, a, w[15], 0x49b40821u, 22);

        /* Round 2: G(b, c, d) = c ^ (d & (b ^ c)) */
        SPC_MD5_STEP(c ^ (d & (b ^ c)), a, b, c, d, w[1],  0xf61e2562u,  5);
        SPC_MD5_STEP(b ^ (c & (a ^ b)), d, a, b, c, w[6],  0xc040b340u,  9);
        SPC_MD5_STEP(a ^ (b & (d ^ a)), c, d, a, b, w[11], 0x265e5a51u, 14);
        SPC_MD5_STEP(d ^ (a & (c ^ d)), b, c, d, a, w[0],  0xe9b6c7aau, 20);
        SPC_MD5_STEP(c ^ (d & (b ^ c)), a, b, c, d, w[5],  0xd62f105du,  5);
        SPC_MD5_STEP(b ^ (c & (a ^ b)), d, a, b, c, w[10], 0x02441453u,  9);
        SPC_MD5_STEP(a ^ (b & (d ^ a)), c, d, a, b, w[15], 0xd8a1e681u, 14);
        SPC_MD5_STEP(d ^ (a & (c ^ d)), b, c, d, a, w[4],  0xe7d3fbc8u, 20);
        SPC_MD5_STEP(c ^ (d & (b ^ c)), a, b, c, d, w[9],  0x21e1cde6u,  5);
        SPC_MD5_STEP(b ^ (c & (a ^ b)), d, a, b, c, w[14], 0xc33707d6u,  9);
        SPC_MD5_STEP(a ^ (b & (d ^ a)), c, d, a, b, w[3],  0xf4d50d87u, 14);
        SPC_MD5_STEP(d ^ (a & (c ^ d)), b, c, d, a, w[8],  0x455a14edu, 20);
        SPC_MD5_STEP(c ^ (d & (b ^ c)), a, b, c, d, w[13], 0xa9e3e905u,  5);
        SPC_MD5_STEP(b ^ (c & (a ^ b)), d, a, b, c, w[2],  0xfcefa3f8u,  9);
        SPC_MD5_STEP(a ^ (b & (d ^ a)), c, d, a, b, w[7],  0x676f02d9u, 14);
        SPC_MD5_STEP(d ^ (a & (c ^ d)), b, c, d, a, w[12], 0x8d2a4c8au, 20);

        /* Round 3: H(b, c, d) = b ^ c ^ d */
        SPC_MD5_STEP(b ^ c ^ d,         a, b, c, d, w[5],  0xfffa3942u,  4);
        SPC_MD5_STEP(a ^ b ^ c,         d, a, b, c, w[8],  0x8771f681u, 11);
        SPC_MD5_STEP(d ^ a ^ b,         c, d, a, b, w[11], 0x6d9d6122u, 16);
        SPC_MD5_STEP(c ^ d ^ a,         b, c, d, a, w[14], 0xfde5380cu, 23);
        SPC_MD5_STEP(b ^ c ^ d,         a, b, c, d, w[1],  0xa4beea44u,  4);
        SPC_MD5_STEP(a ^ b ^ c,         d, a, b, c, w[4],  0x4bdecfa9u, 11);
        SPC_MD5_STEP(d ^ a ^ b,         c, d, a, b, w[7],  0xf6bb4b60u, 16);
        SPC_MD5_STEP(c ^ d ^ a,         b, c, d, a, w[10], 0xbebfbc70u, 23);
        SPC_MD5_STEP(b ^ c ^ d,         a, b, c, d, w[13], 0x289b7ec6u,  4);
        SPC_MD5_STEP(a ^ b ^ c,         d, a, b, c, w[0],  0xeaa127fau, 11);
        SPC_MD5_STEP(d ^ a ^ b,         c, d, a, b, w[3],  0xd4ef3085u, 16);
        SPC_MD5_STEP(c ^ d ^ a,         b, c, d, a, w[6],  0x04881d05u, 23);
        SPC_MD5_STEP(b ^ c ^ d,         a, b, c, d, w[9],  0xd9d4d039u,  4);
        SPC_MD5_STEP(a ^ b ^ c,         d, a, b, c, w[12], 0xe6db99e5u, 11);
        SPC_MD5_STEP(d ^ a ^ b,         c, d, a, b, w[15], 0x1fa27cf8u, 16);
        SPC_MD5_STEP(c ^ d ^ a,         b, c, d, a, w[2],  0xc4ac5665u, 23);

        /* Round 4: I(b, c, d) = c ^ (b | ~d) */
        SPC_MD5_STEP(c ^ (b | ~d),      a, b, c, d, w[0],  0xf4292244u,  6);
        SPC_MD5_STEP(b ^ (a | ~c),      d, a, b, c, w[7],  0x432aff97u, 10);
        SPC_MD5_STEP(a ^ (d | ~b),      c, d, a, b, w[14], 0xab9423a7u, 15);
        SPC_MD5_STEP(d ^ (c | ~a),      b, c, d, a, w[5],  0xfc93a039u, 21);
        SPC_MD5_STEP(c ^ (b | ~d),      a, b, c, d, w[12], 0x655b59c3u,  6);
        SPC_MD5_STEP(b ^ (a | ~c),      d, a, b, c, w[3],  0x8f0ccc92u, 10);
        SPC_MD5_STEP(a ^ (d | ~b),      c, d, a, b, w[10], 0xffeff47du, 15);
        SPC_MD5_STEP(d ^ (c | ~a),      b, c, d, a, w[1],  0x85845dd1u, 21);
        SPC_MD5_STEP(c ^ (b | ~d),      a, b, c, d, w[8],  0x6fa87e4fu,  6);
        SPC_MD5_STEP(b ^ (a | ~c),      d, a, b, c, w[15], 0xfe2ce6e0u, 10);
        SPC_MD5_STEP(a ^ (d | ~b),      c, d, a, b, w[6],  0xa3014314u, 15);
        SPC_MD5_STEP(d ^ (c | ~a),      b, c, d, a, w[13], 0x4e0811a1u, 21);
        SPC_MD5_STEP(c ^ (b | ~d),      a, b, c, d, w[4],  0xf7537e82u,  6);
        SPC_MD5_STEP(b ^ (a | ~c),      d, a, b, c, w[11], 0xbd3af235u, 10);
        SPC_MD5_STEP(a ^ (d | ~b),      c, d, a, b, w[2],  0x2ad7d2bbu, 15);
        SPC_MD5_STEP(d ^ (c | ~a),      b, c, d, a, w[9],  0xeb86d391u, 21);

        h0 += a; h1 += b; h2 += c; h3 += d;
    }
    H[0] = h0; H[1] = h1; H[2] = h2; H[3] = h3;
}
#undef SPC_MD5_STEP

static void sp_crypto_md5(const uint8_t *msg, size_t len, uint8_t out[16]) {
    uint32_t H[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
    uint8_t buf[64];
    size_t i, full = len & ~((size_t)63);
    if (full) sp_crypto_md5_blocks(H, msg, full / 64);
    size_t rem = len - full;
    for (i = 0; i < rem; i++) buf[i] = msg[full + i];
    buf[rem] = 0x80;
    if (rem >= 56) {
        for (i = rem + 1; i < 64; i++) buf[i] = 0;
        sp_crypto_md5_blocks(H, buf, 1);
        for (i = 0; i < 56; i++) buf[i] = 0;
    }
    else {
        for (i = rem + 1; i < 56; i++) buf[i] = 0;
    }
    uint64_t bits = (uint64_t)len * 8;   /* little-endian length, unlike SHA */
    for (i = 0; i < 8; i++) buf[56 + i] = (uint8_t)(bits >> (8*i));
    sp_crypto_md5_blocks(H, buf, 1);
    for (i = 0; i < 4; i++) {
        out[i*4]   = (uint8_t)(H[i]);
        out[i*4+1] = (uint8_t)(H[i] >> 8);
        out[i*4+2] = (uint8_t)(H[i] >> 16);
        out[i*4+3] = (uint8_t)(H[i] >> 24);
    }
}

static SP_TLS char sp_crypto_md5_hex_buf[33];

const char *sp_crypto_md5_hex(const char *msg) {SP_GC_ROOT_STR(msg);
    uint8_t out[16];
    sp_crypto_md5((const uint8_t *)msg, sp_str_byte_len(msg), out);
    static const char H[] = "0123456789abcdef";
    int i;
    for (i = 0; i < 16; i++) {
        sp_crypto_md5_hex_buf[i*2]   = H[(out[i] >> 4) & 0xf];
        sp_crypto_md5_hex_buf[i*2+1] = H[out[i] & 0xf];
    }
    sp_crypto_md5_hex_buf[32] = '\0';
    return sp_crypto_md5_hex_buf;
}

/* MD5(msg) -> the raw 16 digest bytes; see sp_crypto_sha256_bin. */
static SP_TLS char sp_crypto_md5_bin_buf[16];

const char *sp_crypto_md5_bin(const char *msg) {SP_GC_ROOT_STR(msg);
    sp_crypto_md5((const uint8_t *)msg, sp_str_byte_len(msg),
                  (uint8_t *)sp_crypto_md5_bin_buf);
    sp_ffi_bin_len = 16;
    return sp_crypto_md5_bin_buf;
}

/* ---------- Incremental hashing ----------
 * The three hashes above, fed in pieces: the Init / Update / Final shape of
 * RFC 1321 (MD5Update) and RFC 6234 (SHA256Input), over the same block
 * functions and the same padding. A state is the chaining value, the byte
 * count (8 bytes) and the partial block (64 bytes), copied in and out of a
 * binary String, so a digest object keeps no more than that between calls.
 */

typedef struct {
    int words;            /* chaining words: 8, 5 or 4 */
    uint32_t iv[8];
    void (*blocks)(uint32_t *H, const uint8_t *p, size_t n);
    int big_endian;       /* SHA writes the length and the digest big-endian */
} sp_crypto_stream_alg;

static const sp_crypto_stream_alg sp_crypto_stream_sha256 = {
    8, { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
         0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 },
    sp_crypto_sha256_blocks, 1
};
static const sp_crypto_stream_alg sp_crypto_stream_sha1 = {
    5, { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 },
    sp_crypto_sha1_blocks, 1
};
static const sp_crypto_stream_alg sp_crypto_stream_md5 = {
    4, { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 },
    sp_crypto_md5_blocks, 0
};

#define SP_CRYPTO_STREAM_MAX (8 * 4 + 8 + 64)

static size_t sp_crypto_stream_size(const sp_crypto_stream_alg *a) {
    return (size_t)a->words * 4 + 8 + 64;
}

/* The state in `state` into H, the byte count and the partial block; a String
 * of any other size (the empty one) is the initial state. */
static void sp_crypto_stream_load(const sp_crypto_stream_alg *a, const char *state,
                                  uint32_t H[8], uint64_t *count, uint8_t pend[64]) {
    size_t hw = (size_t)a->words * 4;
    if (sp_str_byte_len(state) == sp_crypto_stream_size(a)) {
        memcpy(H, state, hw);
        memcpy(count, state + hw, 8);
        memcpy(pend, state + hw + 8, 64);
    }
    else {
        memcpy(H, a->iv, hw);
        *count = 0;
        memset(pend, 0, 64);
    }
}

static void sp_crypto_stream_store(const sp_crypto_stream_alg *a, char *out,
                                   const uint32_t H[8], uint64_t count,
                                   const uint8_t pend[64]) {
    size_t hw = (size_t)a->words * 4;
    memcpy(out, H, hw);
    memcpy(out + hw, &count, 8);
    memcpy(out + hw + 8, pend, 64);
    sp_ffi_bin_len = (int)sp_crypto_stream_size(a);
}

/* `chunk` into the state: the partial block is filled first, the whole blocks
 * are hashed straight from the chunk, and the rest is the new partial block. */
static void sp_crypto_stream_update(const sp_crypto_stream_alg *a, const char *state,
                                    const char *chunk, char *out) {
    uint32_t H[8];
    uint64_t count;
    uint8_t pend[64];
    sp_crypto_stream_load(a, state, H, &count, pend);
    const uint8_t *p = (const uint8_t *)chunk;
    size_t len = sp_str_byte_len(chunk);
    size_t have = (size_t)(count % 64);
    count += len;
    if (have) {
        size_t take = 64 - have < len ? 64 - have : len;
        memcpy(pend + have, p, take);
        p += take;
        len -= take;
        if (have + take < 64) {
            sp_crypto_stream_store(a, out, H, count, pend);
            return;
        }
        a->blocks(H, pend, 1);
    }
    size_t full = len & ~((size_t)63);
    if (full) a->blocks(H, p, full / 64);
    if (len > full) memcpy(pend, p + full, len - full);
    sp_crypto_stream_store(a, out, H, count, pend);
}

/* The digest of what the state has seen, its partial block padded as the
 * one-shot functions pad their tail. The state does not change. */
static void sp_crypto_stream_final(const sp_crypto_stream_alg *a, const char *state,
                                   uint8_t *out) {
    uint32_t H[8];
    uint64_t count;
    uint8_t buf[64];
    sp_crypto_stream_load(a, state, H, &count, buf);
    size_t i, rem = (size_t)(count % 64);
    buf[rem] = 0x80;
    if (rem >= 56) {
        for (i = rem + 1; i < 64; i++) buf[i] = 0;
        a->blocks(H, buf, 1);
        for (i = 0; i < 56; i++) buf[i] = 0;
    }
    else {
        for (i = rem + 1; i < 56; i++) buf[i] = 0;
    }
    uint64_t bits = count * 8;
    for (i = 0; i < 8; i++)
        buf[56 + i] = (uint8_t)(a->big_endian ? bits >> (56 - 8*i) : bits >> (8*i));
    a->blocks(H, buf, 1);
    if (a->big_endian) {
        sp_crypto_store_be32(out, H, a->words);
        return;
    }
    for (i = 0; i < (size_t)a->words; i++) {
        out[i*4]   = (uint8_t)(H[i]);
        out[i*4+1] = (uint8_t)(H[i] >> 8);
        out[i*4+2] = (uint8_t)(H[i] >> 16);
        out[i*4+3] = (uint8_t)(H[i] >> 24);
    }
}

static SP_TLS char sp_crypto_sha256_state_buf[SP_CRYPTO_STREAM_MAX];
static SP_TLS char sp_crypto_sha256_final_buf[32];

const char *sp_crypto_sha256_update(const char *state, const char *chunk) {SP_GC_ROOT_STR(state);SP_GC_ROOT_STR(chunk);
    sp_crypto_stream_update(&sp_crypto_stream_sha256, state, chunk, sp_crypto_sha256_state_buf);
    return sp_crypto_sha256_state_buf;
}

const char *sp_crypto_sha256_final(const char *state) {SP_GC_ROOT_STR(state);
    sp_crypto_stream_final(&sp_crypto_stream_sha256, state, (uint8_t *)sp_crypto_sha256_final_buf);
    sp_ffi_bin_len = 32;
    return sp_crypto_sha256_final_buf;
}

static SP_TLS char sp_crypto_sha1_state_buf[SP_CRYPTO_STREAM_MAX];
static SP_TLS char sp_crypto_sha1_final_buf[20];

const char *sp_crypto_sha1_update(const char *state, const char *chunk) {SP_GC_ROOT_STR(state);SP_GC_ROOT_STR(chunk);
    sp_crypto_stream_update(&sp_crypto_stream_sha1, state, chunk, sp_crypto_sha1_state_buf);
    return sp_crypto_sha1_state_buf;
}

const char *sp_crypto_sha1_final(const char *state) {SP_GC_ROOT_STR(state);
    sp_crypto_stream_final(&sp_crypto_stream_sha1, state, (uint8_t *)sp_crypto_sha1_final_buf);
    sp_ffi_bin_len = 20;
    return sp_crypto_sha1_final_buf;
}

static SP_TLS char sp_crypto_md5_state_buf[SP_CRYPTO_STREAM_MAX];
static SP_TLS char sp_crypto_md5_final_buf[16];

const char *sp_crypto_md5_update(const char *state, const char *chunk) {SP_GC_ROOT_STR(state);SP_GC_ROOT_STR(chunk);
    sp_crypto_stream_update(&sp_crypto_stream_md5, state, chunk, sp_crypto_md5_state_buf);
    return sp_crypto_md5_state_buf;
}

const char *sp_crypto_md5_final(const char *state) {SP_GC_ROOT_STR(state);
    sp_crypto_stream_final(&sp_crypto_stream_md5, state, (uint8_t *)sp_crypto_md5_final_buf);
    sp_ffi_bin_len = 16;
    return sp_crypto_md5_final_buf;
}

/* ---------- SHA-512 / SHA-384 (FIPS 180-4) ----------
 * Shared 64-bit compression core parameterized by initial chaining value and
 * output truncation (48 bytes for SHA-384, 64 bytes for SHA-512). Streaming
 * state is H[8] (64B) + 128-bit byte count (16B) + partial block (128B) = 208B.
 */

static const uint64_t sp_crypto_sha512_k[80] = {
    0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
    0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
    0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
    0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
    0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
    0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
    0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
    0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
    0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
    0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
    0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL
};

typedef struct {
    int out_words;          /* 6 for SHA-384 (48 bytes), 8 for SHA-512 (64 bytes) */
    uint64_t iv[8];
} sp_crypto_sha512_alg;

static const sp_crypto_sha512_alg sp_crypto_alg_sha384 = {
    6, {
        0xcbbb9d5dc1059ed8ULL, 0x629a292a367cd507ULL,
        0x9159015a3070dd17ULL, 0x152fecd8f70e5939ULL,
        0x67332667ffc00b31ULL, 0x8eb44a8768581511ULL,
        0xdb0c2e0d64f98fa7ULL, 0x47b5481dbefa4fa4ULL
    }
};

static const sp_crypto_sha512_alg sp_crypto_alg_sha512 = {
    8, {
        0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL,
        0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
        0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL,
        0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL
    }
};

#if SP_HAVE_ARM_SHA512
static SP_INLINE uint64x2_t sp_crypto_load_be64x2(const uint8_t *p) {
    return vreinterpretq_u64_u8(vrev64q_u8(vld1q_u8(p)));
}

#define SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w, ki) do { \
    uint64x2_t _wk = vaddq_u64((w), vld1q_u64(sp_crypto_sha512_k + (ki))); \
    uint64x2_t _t  = vaddq_u64((gh), vextq_u64(_wk, _wk, 1)); \
    uint64x2_t _t1 = vsha512hq_u64(_t, vextq_u64((ef), (gh), 1), vextq_u64((cd), (ef), 1)); \
    uint64x2_t _nef = vaddq_u64((cd), _t1); \
    uint64x2_t _nab = vsha512h2q_u64(_t1, (cd), (ab)); \
    (gh) = (ef); (ef) = _nef; (cd) = (ab); (ab) = _nab; \
} while (0)

#define SPC_SHA512_ARM_SCHED(w0, w1, w4, w5, w7) \
    ((w0) = vsha512su1q_u64(vsha512su0q_u64((w0), (w1)), (w7), vextq_u64((w4), (w5), 1)))

/* ARMv8.2 SHA-512 hardware block compression: two rounds per step across
 * 128-bit state pairs {a,b}, {c,d}, {e,f}, {g,h}, unrolled by 16 rounds to
 * eliminate schedule register shuffles and the inner branch. Shared by both
 * SHA-512 and SHA-384. */
static void sp_crypto_sha512_blocks(uint64_t H[8], const uint8_t *p, size_t n) {
    uint64x2_t ab = vld1q_u64(H + 0);
    uint64x2_t cd = vld1q_u64(H + 2);
    uint64x2_t ef = vld1q_u64(H + 4);
    uint64x2_t gh = vld1q_u64(H + 6);
    for (; n > 0; n--, p += 128) {
        uint64x2_t ab0 = ab, cd0 = cd, ef0 = ef, gh0 = gh;
        uint64x2_t w0 = sp_crypto_load_be64x2(p + 0);
        uint64x2_t w1 = sp_crypto_load_be64x2(p + 16);
        uint64x2_t w2 = sp_crypto_load_be64x2(p + 32);
        uint64x2_t w3 = sp_crypto_load_be64x2(p + 48);
        uint64x2_t w4 = sp_crypto_load_be64x2(p + 64);
        uint64x2_t w5 = sp_crypto_load_be64x2(p + 80);
        uint64x2_t w6 = sp_crypto_load_be64x2(p + 96);
        uint64x2_t w7 = sp_crypto_load_be64x2(p + 112);

        for (int i = 0; i < 64; i += 16) {
            SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w0, i + 0);  SPC_SHA512_ARM_SCHED(w0, w1, w4, w5, w7);
            SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w1, i + 2);  SPC_SHA512_ARM_SCHED(w1, w2, w5, w6, w0);
            SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w2, i + 4);  SPC_SHA512_ARM_SCHED(w2, w3, w6, w7, w1);
            SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w3, i + 6);  SPC_SHA512_ARM_SCHED(w3, w4, w7, w0, w2);
            SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w4, i + 8);  SPC_SHA512_ARM_SCHED(w4, w5, w0, w1, w3);
            SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w5, i + 10); SPC_SHA512_ARM_SCHED(w5, w6, w1, w2, w4);
            SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w6, i + 12); SPC_SHA512_ARM_SCHED(w6, w7, w2, w3, w5);
            SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w7, i + 14); SPC_SHA512_ARM_SCHED(w7, w0, w3, w4, w6);
        }
        SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w0, 64);
        SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w1, 66);
        SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w2, 68);
        SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w3, 70);
        SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w4, 72);
        SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w5, 74);
        SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w6, 76);
        SPC_SHA512_ARM_STEP(ab, cd, ef, gh, w7, 78);

        ab = vaddq_u64(ab, ab0);
        cd = vaddq_u64(cd, cd0);
        ef = vaddq_u64(ef, ef0);
        gh = vaddq_u64(gh, gh0);
    }
    vst1q_u64(H + 0, ab);
    vst1q_u64(H + 2, cd);
    vst1q_u64(H + 4, ef);
    vst1q_u64(H + 6, gh);
}
#undef SPC_SHA512_ARM_STEP
#undef SPC_SHA512_ARM_SCHED
#else
static SP_INLINE uint64_t sp_crypto_rotr64(uint64_t x, int n) {
    return (x >> n) | (x << (64 - n));
}

static SP_INLINE uint64_t sp_crypto_sha512_S0(uint64_t x) {
    return sp_crypto_rotr64(x, 28) ^ sp_crypto_rotr64(x, 34) ^ sp_crypto_rotr64(x, 39);
}

static SP_INLINE uint64_t sp_crypto_sha512_S1(uint64_t x) {
    return sp_crypto_rotr64(x, 14) ^ sp_crypto_rotr64(x, 18) ^ sp_crypto_rotr64(x, 41);
}

static SP_INLINE uint64_t sp_crypto_sha512_s0(uint64_t x) {
    return sp_crypto_rotr64(x, 1) ^ sp_crypto_rotr64(x, 8) ^ (x >> 7);
}

static SP_INLINE uint64_t sp_crypto_sha512_s1(uint64_t x) {
    return sp_crypto_rotr64(x, 19) ^ sp_crypto_rotr64(x, 61) ^ (x >> 6);
}

static SP_INLINE uint64_t sp_crypto_sha512_ch(uint64_t x, uint64_t y, uint64_t z) {
    return z ^ (x & (y ^ z));
}

static SP_INLINE uint64_t sp_crypto_sha512_maj(uint64_t x, uint64_t y, uint64_t z) {
    return (x & y) | ((x | y) & z);
}

static SP_INLINE void sp_crypto_sha512_round(uint64_t a, uint64_t b, uint64_t c, uint64_t *d,
                                             uint64_t e, uint64_t f, uint64_t g, uint64_t *h,
                                             uint64_t kw) {
    uint64_t t1 = *h + sp_crypto_sha512_S1(e) + sp_crypto_sha512_ch(e, f, g) + kw;
    *d += t1;
    *h = t1 + sp_crypto_sha512_S0(a) + sp_crypto_sha512_maj(a, b, c);
}

static SP_INLINE uint64_t sp_crypto_sha512_next(uint64_t w[16], int i) {
    w[i] += sp_crypto_sha512_s1(w[(i + 14) & 15]) + w[(i + 9) & 15] +
            sp_crypto_sha512_s0(w[(i + 1) & 15]);
    return w[i];
}

/* Portable SHA-512 block compression: single multi-block entry (no per-block
 * call overhead), rounds 0..15 peeled out (no schedule branch), big-endian
 * words loaded via memcpy + bswap64, and H[0..7] accumulated at block end so
 * a..h and w[0..15] stay register-resident without spilling during the 80 rounds. */
static SP_NOINLINE void sp_crypto_sha512_blocks(uint64_t H[8], const uint8_t *p, size_t n) {
    for (; n > 0; n--, p += 128) {
        uint64_t w[16];
        for (int i = 0; i < 16; i++)
            w[i] = sp_crypto_load_be64(p + i * 8);
        uint64_t a = H[0], b = H[1], c = H[2], d = H[3];
        uint64_t e = H[4], f = H[5], g = H[6], h = H[7];

        const uint64_t *k = sp_crypto_sha512_k;
        sp_crypto_sha512_round(a, b, c, &d, e, f, g, &h, k[0]  + w[0]);
        sp_crypto_sha512_round(h, a, b, &c, d, e, f, &g, k[1]  + w[1]);
        sp_crypto_sha512_round(g, h, a, &b, c, d, e, &f, k[2]  + w[2]);
        sp_crypto_sha512_round(f, g, h, &a, b, c, d, &e, k[3]  + w[3]);
        sp_crypto_sha512_round(e, f, g, &h, a, b, c, &d, k[4]  + w[4]);
        sp_crypto_sha512_round(d, e, f, &g, h, a, b, &c, k[5]  + w[5]);
        sp_crypto_sha512_round(c, d, e, &f, g, h, a, &b, k[6]  + w[6]);
        sp_crypto_sha512_round(b, c, d, &e, f, g, h, &a, k[7]  + w[7]);
        sp_crypto_sha512_round(a, b, c, &d, e, f, g, &h, k[8]  + w[8]);
        sp_crypto_sha512_round(h, a, b, &c, d, e, f, &g, k[9]  + w[9]);
        sp_crypto_sha512_round(g, h, a, &b, c, d, e, &f, k[10] + w[10]);
        sp_crypto_sha512_round(f, g, h, &a, b, c, d, &e, k[11] + w[11]);
        sp_crypto_sha512_round(e, f, g, &h, a, b, c, &d, k[12] + w[12]);
        sp_crypto_sha512_round(d, e, f, &g, h, a, b, &c, k[13] + w[13]);
        sp_crypto_sha512_round(c, d, e, &f, g, h, a, &b, k[14] + w[14]);
        sp_crypto_sha512_round(b, c, d, &e, f, g, h, &a, k[15] + w[15]);

        for (int j = 1; j < 5; j++) {
            k = sp_crypto_sha512_k + 16 * j;
            sp_crypto_sha512_round(a, b, c, &d, e, f, g, &h, k[0]  + sp_crypto_sha512_next(w, 0));
            sp_crypto_sha512_round(h, a, b, &c, d, e, f, &g, k[1]  + sp_crypto_sha512_next(w, 1));
            sp_crypto_sha512_round(g, h, a, &b, c, d, e, &f, k[2]  + sp_crypto_sha512_next(w, 2));
            sp_crypto_sha512_round(f, g, h, &a, b, c, d, &e, k[3]  + sp_crypto_sha512_next(w, 3));
            sp_crypto_sha512_round(e, f, g, &h, a, b, c, &d, k[4]  + sp_crypto_sha512_next(w, 4));
            sp_crypto_sha512_round(d, e, f, &g, h, a, b, &c, k[5]  + sp_crypto_sha512_next(w, 5));
            sp_crypto_sha512_round(c, d, e, &f, g, h, a, &b, k[6]  + sp_crypto_sha512_next(w, 6));
            sp_crypto_sha512_round(b, c, d, &e, f, g, h, &a, k[7]  + sp_crypto_sha512_next(w, 7));
            sp_crypto_sha512_round(a, b, c, &d, e, f, g, &h, k[8]  + sp_crypto_sha512_next(w, 8));
            sp_crypto_sha512_round(h, a, b, &c, d, e, f, &g, k[9]  + sp_crypto_sha512_next(w, 9));
            sp_crypto_sha512_round(g, h, a, &b, c, d, e, &f, k[10] + sp_crypto_sha512_next(w, 10));
            sp_crypto_sha512_round(f, g, h, &a, b, c, d, &e, k[11] + sp_crypto_sha512_next(w, 11));
            sp_crypto_sha512_round(e, f, g, &h, a, b, c, &d, k[12] + sp_crypto_sha512_next(w, 12));
            sp_crypto_sha512_round(d, e, f, &g, h, a, b, &c, k[13] + sp_crypto_sha512_next(w, 13));
            sp_crypto_sha512_round(c, d, e, &f, g, h, a, &b, k[14] + sp_crypto_sha512_next(w, 14));
            sp_crypto_sha512_round(b, c, d, &e, f, g, h, &a, k[15] + sp_crypto_sha512_next(w, 15));
        }
        H[0] += a; H[1] += b; H[2] += c; H[3] += d;
        H[4] += e; H[5] += f; H[6] += g; H[7] += h;
    }
}
#endif /* SP_HAVE_ARM_SHA512 */

static void sp_crypto_store_be64(uint8_t *out, const uint64_t *H, int n) {
    for (int i = 0; i < n; i++) {
        out[i*8]     = (uint8_t)(H[i] >> 56);
        out[i*8 + 1] = (uint8_t)(H[i] >> 48);
        out[i*8 + 2] = (uint8_t)(H[i] >> 40);
        out[i*8 + 3] = (uint8_t)(H[i] >> 32);
        out[i*8 + 4] = (uint8_t)(H[i] >> 24);
        out[i*8 + 5] = (uint8_t)(H[i] >> 16);
        out[i*8 + 6] = (uint8_t)(H[i] >> 8);
        out[i*8 + 7] = (uint8_t)(H[i]);
    }
}

/* Pad the partial tail block `buf[0..rem-1]`, append the 128-bit big-endian
 * bit count derived from the 128-bit byte count (count_lo, count_hi), compress,
 * and write out `out_words * 8` digest bytes. */
static void sp_crypto_sha512_finish(uint64_t H[8], uint8_t buf[128],
                                    uint64_t count_lo, uint64_t count_hi,
                                    uint8_t *out, int out_words) {
    size_t i, rem = (size_t)(count_lo & 127);
    buf[rem] = 0x80;
    if (rem >= 112) {
        for (i = rem + 1; i < 128; i++) buf[i] = 0;
        sp_crypto_sha512_blocks(H, buf, 1);
        for (i = 0; i < 112; i++) buf[i] = 0;
    }
    else {
        for (i = rem + 1; i < 112; i++) buf[i] = 0;
    }
    uint64_t bits_lo = count_lo << 3;
    uint64_t bits_hi = (count_hi << 3) | (count_lo >> 61);
    for (i = 0; i < 8; i++) {
        buf[112 + i] = (uint8_t)(bits_hi >> (56 - 8 * i));
        buf[120 + i] = (uint8_t)(bits_lo >> (56 - 8 * i));
    }
    sp_crypto_sha512_blocks(H, buf, 1);
    sp_crypto_store_be64(out, H, out_words);
}

static void sp_crypto_sha512_oneshot(const sp_crypto_sha512_alg *alg,
                                     const uint8_t *msg, size_t len, uint8_t *out) {
    uint64_t H[8];
    uint8_t buf[128];
    memcpy(H, alg->iv, sizeof(H));
    size_t full = len & ~((size_t)127);
    if (full) sp_crypto_sha512_blocks(H, msg, full / 128);
    size_t rem = len - full;
    if (rem) memcpy(buf, msg + full, rem);
    sp_crypto_sha512_finish(H, buf, (uint64_t)len, 0, out, alg->out_words);
}

#define SP_CRYPTO_SHA512_STATE_SIZE (8 * 8 + 16 + 128)

static void sp_crypto_sha512_stream_load(const sp_crypto_sha512_alg *alg, const char *state,
                                         uint64_t H[8], uint64_t *count_lo, uint64_t *count_hi,
                                         uint8_t pend[128]) {
    if (sp_str_byte_len(state) == SP_CRYPTO_SHA512_STATE_SIZE) {
        memcpy(H, state, 64);
        memcpy(count_lo, state + 64, 8);
        memcpy(count_hi, state + 72, 8);
        memcpy(pend, state + 80, 128);
    }
    else {
        memcpy(H, alg->iv, 64);
        *count_lo = 0;
        *count_hi = 0;
        memset(pend, 0, 128);
    }
}

static void sp_crypto_sha512_stream_store(char *out, const uint64_t H[8],
                                          uint64_t count_lo, uint64_t count_hi,
                                          const uint8_t pend[128]) {
    memcpy(out, H, 64);
    memcpy(out + 64, &count_lo, 8);
    memcpy(out + 72, &count_hi, 8);
    memcpy(out + 80, pend, 128);
    sp_ffi_bin_len = SP_CRYPTO_SHA512_STATE_SIZE;
}

static void sp_crypto_sha512_stream_update(const sp_crypto_sha512_alg *alg, const char *state,
                                           const char *chunk, char *out) {
    uint64_t H[8], count_lo, count_hi;
    uint8_t pend[128];
    sp_crypto_sha512_stream_load(alg, state, H, &count_lo, &count_hi, pend);
    const uint8_t *p = (const uint8_t *)chunk;
    size_t len = sp_str_byte_len(chunk);
    size_t have = (size_t)(count_lo & 127);
    uint64_t add = (uint64_t)len;
    count_lo += add;
    if (count_lo < add) count_hi++;
    if (have) {
        size_t take = 128 - have < len ? 128 - have : len;
        memcpy(pend + have, p, take);
        p += take;
        len -= take;
        if (have + take < 128) {
            sp_crypto_sha512_stream_store(out, H, count_lo, count_hi, pend);
            return;
        }
        sp_crypto_sha512_blocks(H, pend, 1);
    }
    size_t full = len & ~((size_t)127);
    if (full) sp_crypto_sha512_blocks(H, p, full / 128);
    size_t tail = len - full;
    if (tail) memcpy(pend, p + full, tail);
    if (tail < 128) memset(pend + tail, 0, 128 - tail);
    sp_crypto_sha512_stream_store(out, H, count_lo, count_hi, pend);
}

static void sp_crypto_sha512_stream_final(const sp_crypto_sha512_alg *alg, const char *state,
                                          uint8_t *out) {
    uint64_t H[8], count_lo, count_hi;
    uint8_t buf[128];
    sp_crypto_sha512_stream_load(alg, state, H, &count_lo, &count_hi, buf);
    sp_crypto_sha512_finish(H, buf, count_lo, count_hi, out, alg->out_words);
}

static void sp_crypto_hex_encode(const uint8_t *raw, size_t n, char *out) {
    static const char H[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[i * 2]     = H[(raw[i] >> 4) & 0xf];
        out[i * 2 + 1] = H[raw[i] & 0xf];
    }
    out[n * 2] = '\0';
}

static SP_TLS char sp_crypto_sha384_hex_buf[97];
static SP_TLS char sp_crypto_sha384_bin_buf[48];
static SP_TLS char sp_crypto_sha384_state_buf[SP_CRYPTO_SHA512_STATE_SIZE];
static SP_TLS char sp_crypto_sha384_final_buf[48];

const char *sp_crypto_sha384_hex(const char *msg) {SP_GC_ROOT_STR(msg);
    uint8_t out[48];
    sp_crypto_sha512_oneshot(&sp_crypto_alg_sha384, (const uint8_t *)msg,
                             sp_str_byte_len(msg), out);
    sp_crypto_hex_encode(out, 48, sp_crypto_sha384_hex_buf);
    return sp_crypto_sha384_hex_buf;
}

const char *sp_crypto_sha384_bin(const char *msg) {SP_GC_ROOT_STR(msg);
    sp_crypto_sha512_oneshot(&sp_crypto_alg_sha384, (const uint8_t *)msg,
                             sp_str_byte_len(msg), (uint8_t *)sp_crypto_sha384_bin_buf);
    sp_ffi_bin_len = 48;
    return sp_crypto_sha384_bin_buf;
}

const char *sp_crypto_sha384_update(const char *state, const char *chunk) {SP_GC_ROOT_STR(state);SP_GC_ROOT_STR(chunk);
    sp_crypto_sha512_stream_update(&sp_crypto_alg_sha384, state, chunk, sp_crypto_sha384_state_buf);
    return sp_crypto_sha384_state_buf;
}

const char *sp_crypto_sha384_final(const char *state) {SP_GC_ROOT_STR(state);
    sp_crypto_sha512_stream_final(&sp_crypto_alg_sha384, state, (uint8_t *)sp_crypto_sha384_final_buf);
    sp_ffi_bin_len = 48;
    return sp_crypto_sha384_final_buf;
}

static SP_TLS char sp_crypto_sha512_hex_buf[129];
static SP_TLS char sp_crypto_sha512_bin_buf[64];
static SP_TLS char sp_crypto_sha512_state_buf[SP_CRYPTO_SHA512_STATE_SIZE];
static SP_TLS char sp_crypto_sha512_final_buf[64];

const char *sp_crypto_sha512_hex(const char *msg) {SP_GC_ROOT_STR(msg);
    uint8_t out[64];
    sp_crypto_sha512_oneshot(&sp_crypto_alg_sha512, (const uint8_t *)msg,
                             sp_str_byte_len(msg), out);
    sp_crypto_hex_encode(out, 64, sp_crypto_sha512_hex_buf);
    return sp_crypto_sha512_hex_buf;
}

const char *sp_crypto_sha512_bin(const char *msg) {SP_GC_ROOT_STR(msg);
    sp_crypto_sha512_oneshot(&sp_crypto_alg_sha512, (const uint8_t *)msg,
                             sp_str_byte_len(msg), (uint8_t *)sp_crypto_sha512_bin_buf);
    sp_ffi_bin_len = 64;
    return sp_crypto_sha512_bin_buf;
}

const char *sp_crypto_sha512_update(const char *state, const char *chunk) {SP_GC_ROOT_STR(state);SP_GC_ROOT_STR(chunk);
    sp_crypto_sha512_stream_update(&sp_crypto_alg_sha512, state, chunk, sp_crypto_sha512_state_buf);
    return sp_crypto_sha512_state_buf;
}

const char *sp_crypto_sha512_final(const char *state) {SP_GC_ROOT_STR(state);
    sp_crypto_sha512_stream_final(&sp_crypto_alg_sha512, state, (uint8_t *)sp_crypto_sha512_final_buf);
    sp_ffi_bin_len = 64;
    return sp_crypto_sha512_final_buf;
}

/* RFC 6455 §1.3 Sec-WebSocket-Accept:
 *     base64(SHA-1(client_key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"))
 * Standard Base64 (RFC 4648 §4, `+/` alphabet, `=` padding) -- NOT
 * the URL-safe variant. 20 bytes of SHA-1 -> 28-char output ("xxx=").
 * The GUID is the WebSocket protocol's fixed magic string.
 */
static const char SPC_B64[64] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static SP_TLS char sp_crypto_websocket_accept_buf[29];
static void sp_crypto_b64_strict(const uint8_t *d, size_t n, char *out);

const char *sp_crypto_websocket_accept(const char *client_key) {
    /* client_key is the 24-char base64 from the request header;
     * GUID is 36 chars. Total <= 60; cap input at 128 for safety. */
    char in[128 + 36 + 1];
    size_t klen = strlen(client_key);
    if (klen > 128) klen = 128;
    size_t i;
    for (i = 0; i < klen; i++) in[i] = client_key[i];
    static const char guid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    for (i = 0; i < 36; i++) in[klen + i] = guid[i];
    uint8_t digest[20];
    sp_crypto_sha1((const uint8_t *)in, klen + 36, digest);
    /* base64(20 bytes) = 28 chars: 6 full triplets + 2 leftover bytes
     * -> 3 chars + 1 padding `=`. */
    sp_crypto_b64_strict(digest, 20, sp_crypto_websocket_accept_buf);
    return sp_crypto_websocket_accept_buf;
}

/* Digest::X.base64digest: strict base64 (RFC 4648 §4, `=` padded) of the
   raw digest, which Ruby's Digest::Class defines for every digest. One
   buffer per digest so the three can be held at once. */
static void sp_crypto_b64_strict(const uint8_t *d, size_t n, char *out) {
    size_t i; int j = 0;
    for (i = 0; i + 3 <= n; i += 3) {
        uint32_t v = ((uint32_t)d[i] << 16) | ((uint32_t)d[i+1] << 8) | (uint32_t)d[i+2];
        out[j++] = SPC_B64[(v >> 18) & 0x3f];
        out[j++] = SPC_B64[(v >> 12) & 0x3f];
        out[j++] = SPC_B64[(v >>  6) & 0x3f];
        out[j++] = SPC_B64[ v        & 0x3f];
    }
    if (n - i == 2) {
        uint32_t v = ((uint32_t)d[i] << 16) | ((uint32_t)d[i+1] << 8);
        out[j++] = SPC_B64[(v >> 18) & 0x3f];
        out[j++] = SPC_B64[(v >> 12) & 0x3f];
        out[j++] = SPC_B64[(v >>  6) & 0x3f];
        out[j++] = '=';
    }
    else if (n - i == 1) {
        uint32_t v = ((uint32_t)d[i] << 16);
        out[j++] = SPC_B64[(v >> 18) & 0x3f];
        out[j++] = SPC_B64[(v >> 12) & 0x3f];
        out[j++] = '=';
        out[j++] = '=';
    }
    out[j] = '\0';
}

static SP_TLS char sp_crypto_md5_b64_buf[25];
static SP_TLS char sp_crypto_sha1_b64_buf[29];
static SP_TLS char sp_crypto_sha256_b64_buf[45];
static SP_TLS char sp_crypto_sha384_b64_buf[65];
static SP_TLS char sp_crypto_sha512_b64_buf[89];

const char *sp_crypto_md5_b64(const char *msg) {SP_GC_ROOT_STR(msg);
    uint8_t out[16];
    sp_crypto_md5((const uint8_t *)msg, sp_str_byte_len(msg), out);
    sp_crypto_b64_strict(out, 16, sp_crypto_md5_b64_buf);
    return sp_crypto_md5_b64_buf;
}
const char *sp_crypto_sha1_b64(const char *msg) {SP_GC_ROOT_STR(msg);
    uint8_t out[20];
    sp_crypto_sha1((const uint8_t *)msg, sp_str_byte_len(msg), out);
    sp_crypto_b64_strict(out, 20, sp_crypto_sha1_b64_buf);
    return sp_crypto_sha1_b64_buf;
}
const char *sp_crypto_sha256_b64(const char *msg) {SP_GC_ROOT_STR(msg);
    uint8_t out[32];
    sp_crypto_sha256((const uint8_t *)msg, sp_str_byte_len(msg), out);
    sp_crypto_b64_strict(out, 32, sp_crypto_sha256_b64_buf);
    return sp_crypto_sha256_b64_buf;
}
const char *sp_crypto_sha384_b64(const char *msg) {SP_GC_ROOT_STR(msg);
    uint8_t out[48];
    sp_crypto_sha512_oneshot(&sp_crypto_alg_sha384, (const uint8_t *)msg,
                             sp_str_byte_len(msg), out);
    sp_crypto_b64_strict(out, 48, sp_crypto_sha384_b64_buf);
    return sp_crypto_sha384_b64_buf;
}
const char *sp_crypto_sha512_b64(const char *msg) {SP_GC_ROOT_STR(msg);
    uint8_t out[64];
    sp_crypto_sha512_oneshot(&sp_crypto_alg_sha512, (const uint8_t *)msg,
                             sp_str_byte_len(msg), out);
    sp_crypto_b64_strict(out, 64, sp_crypto_sha512_b64_buf);
    return sp_crypto_sha512_b64_buf;
}

/* ---------- HMAC-SHA256 (RFC 2104) ---------- */

/* Precompute the inner (ipad) and outer (opad) SHA-256 chaining midstates
 * for key. Both pad blocks are 64 bytes, so each midstate absorbs the first
 * 64 bytes of its hash and can be reused across messages (e.g. PBKDF2). */
static void sp_crypto_hmac_sha256_midstate(const uint8_t *key, size_t klen,
                                           uint32_t H_ipad[8], uint32_t H_opad[8]) {
    static const uint32_t iv[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };
    uint8_t kpad[64], pad[64];
    size_t i;
    if (klen > 64) {
        sp_crypto_sha256(key, klen, kpad);
        for (i = 32; i < 64; i++) kpad[i] = 0;
    } else {
        for (i = 0; i < klen; i++) kpad[i] = key[i];
        for (i = klen; i < 64; i++) kpad[i] = 0;
    }
    memcpy(H_ipad, iv, sizeof(iv));
    for (i = 0; i < 64; i++) pad[i] = kpad[i] ^ 0x36;
    sp_crypto_sha256_blocks(H_ipad, pad, 1);
    memcpy(H_opad, iv, sizeof(iv));
    for (i = 0; i < 64; i++) pad[i] = kpad[i] ^ 0x5c;
    sp_crypto_sha256_blocks(H_opad, pad, 1);
}

/* HMAC-SHA256 of msg using precomputed key midstates; leaves the 8 digest
 * words in H_out (host word order, big-endian via sp_crypto_store_be32). */
static void sp_crypto_hmac_sha256_finish_words(const uint32_t H_ipad[8],
                                               const uint32_t H_opad[8],
                                               const uint8_t *msg, size_t mlen,
                                               uint32_t H_out[8]) {
    uint32_t H[8];
    uint8_t buf[64];
    size_t i;
    /* inner = SHA256(ipad || msg). Stream both segments through the
     * compression to avoid allocating ipad||msg. */
    memcpy(H, H_ipad, sizeof(H));
    size_t full = mlen & ~((size_t)63);
    if (full) sp_crypto_sha256_blocks(H, msg, full / 64);
    size_t rem = mlen - full;
    for (i = 0; i < rem; i++) buf[i] = msg[full + i];
    buf[rem] = 0x80;
    if (rem >= 56) {
        for (i = rem + 1; i < 64; i++) buf[i] = 0;
        sp_crypto_sha256_blocks(H, buf, 1);
        for (i = 0; i < 56; i++) buf[i] = 0;
    } else {
        for (i = rem + 1; i < 56; i++) buf[i] = 0;
    }
    uint64_t bits = (uint64_t)(64 + mlen) * 8;
    for (i = 0; i < 8; i++) buf[56 + i] = (uint8_t)(bits >> (56 - 8*i));
    sp_crypto_sha256_blocks(H, buf, 1);
    /* outer = SHA256(opad || inner), total length (64 + 32) * 8 = 768 bits. */
    sp_crypto_store_be32(buf, H, 8);
    buf[32] = 0x80;
    for (i = 33; i < 56; i++) buf[i] = 0;
    buf[56] = 0; buf[57] = 0; buf[58] = 0; buf[59] = 0;
    buf[60] = 0; buf[61] = 0; buf[62] = 0x03; buf[63] = 0x00;
    memcpy(H_out, H_opad, 8 * sizeof(uint32_t));
    sp_crypto_sha256_blocks(H_out, buf, 1);
}

/* HMAC-SHA256 of msg under key: the inner hash over the padded key and the
 * message, the outer one over the padded key and that digest. */
static void sp_crypto_hmac_sha256(const uint8_t *key, size_t klen,
                                  const uint8_t *msg, size_t mlen,
                                  uint8_t out[32]) {
    uint32_t H_ipad[8], H_opad[8], H_out[8];
    sp_crypto_hmac_sha256_midstate(key, klen, H_ipad, H_opad);
    sp_crypto_hmac_sha256_finish_words(H_ipad, H_opad, msg, mlen, H_out);
    sp_crypto_store_be32(out, H_out, 8);
}

static SP_TLS char sp_crypto_hmac_hex_buf[65];

const char *sp_crypto_hmac_sha256_hex(const char *key, const char *msg) {SP_GC_ROOT_STR(key);SP_GC_ROOT_STR(msg);
    uint8_t out[32];
    sp_crypto_hmac_sha256((const uint8_t *)key, sp_str_byte_len(key),
                          (const uint8_t *)msg, sp_str_byte_len(msg),
                          out);
    static const char H[] = "0123456789abcdef";
    int i;
    for (i = 0; i < 32; i++) {
        sp_crypto_hmac_hex_buf[i*2]   = H[(out[i] >> 4) & 0xf];
        sp_crypto_hmac_hex_buf[i*2+1] = H[out[i] & 0xf];
    }
    sp_crypto_hmac_hex_buf[64] = '\0';
    return sp_crypto_hmac_hex_buf;
}

/* The same MAC as its own bytes rather than as hex. Its own buffer, per
 * the file header's rule: a caller that hexes one MAC and takes the raw
 * bytes of another must not have the second clobber the first. */
static SP_TLS char sp_crypto_hmac_sha256_bin_buf[32];

const char *sp_crypto_hmac_sha256_bin(const char *key, const char *msg) {SP_GC_ROOT_STR(key);SP_GC_ROOT_STR(msg);
    sp_crypto_hmac_sha256((const uint8_t *)key, sp_str_byte_len(key),
                          (const uint8_t *)msg, sp_str_byte_len(msg),
                          (uint8_t *)sp_crypto_hmac_sha256_bin_buf);
    sp_ffi_bin_len = 32;
    return sp_crypto_hmac_sha256_bin_buf;
}

/* HMAC-SHA1 (RFC 2104). SHA-1 is here for the same reason
 * sp_crypto_websocket_accept is: an existing protocol names it, and
 * reproducing that protocol is not a new security design. Rails signs
 * its cookies with HMAC-SHA1 unless the app overrides
 * config.action_dispatch.cookies_digest, so a spinel program that reads
 * one has no choice of digest. Same streaming structure as the SHA-256
 * sibling above -- ipad/opad are compressed straight in rather than
 * concatenated with the message. */
static void sp_crypto_hmac_sha1(const uint8_t *key, size_t klen,
                                const uint8_t *msg, size_t mlen,
                                uint8_t out[20]) {
    uint8_t kpad[64], ipad[64], opad[64], inner[20];
    size_t i;
    if (klen > 64) {
        sp_crypto_sha1(key, klen, kpad);
        for (i = 20; i < 64; i++) kpad[i] = 0;
    }
else {
        for (i = 0; i < klen; i++) kpad[i] = key[i];
        for (i = klen; i < 64; i++) kpad[i] = 0;
    }
    for (i = 0; i < 64; i++) {
        ipad[i] = kpad[i] ^ 0x36;
        opad[i] = kpad[i] ^ 0x5c;
    }
    /* inner = SHA1(ipad || msg) */
    {
        uint32_t H[5] = {
            0x67452301,0xEFCDAB89,0x98BADCFE,0x10325476,0xC3D2E1F0
        };
        sp_crypto_sha1_blocks(H, ipad, 1);
        uint8_t buf[64];
        size_t full = mlen & ~((size_t)63);
        if (full) sp_crypto_sha1_blocks(H, msg, full / 64);
        size_t rem = mlen - full;
        for (i = 0; i < rem; i++) buf[i] = msg[full + i];
        buf[rem] = 0x80;
        if (rem >= 56) {
            for (i = rem + 1; i < 64; i++) buf[i] = 0;
            sp_crypto_sha1_blocks(H, buf, 1);
            for (i = 0; i < 56; i++) buf[i] = 0;
        }
else {
            for (i = rem + 1; i < 56; i++) buf[i] = 0;
        }
        uint64_t bits = (uint64_t)(64 + mlen) * 8;
        for (i = 0; i < 8; i++) buf[56 + i] = (uint8_t)(bits >> (56 - 8*i));
        sp_crypto_sha1_blocks(H, buf, 1);
        for (i = 0; i < 5; i++) {
            inner[i*4]   = (uint8_t)(H[i] >> 24);
            inner[i*4+1] = (uint8_t)(H[i] >> 16);
            inner[i*4+2] = (uint8_t)(H[i] >> 8);
            inner[i*4+3] = (uint8_t)(H[i]);
        }
    }
    /* outer = SHA1(opad || inner) */
    {
        uint32_t H[5] = {
            0x67452301,0xEFCDAB89,0x98BADCFE,0x10325476,0xC3D2E1F0
        };
        sp_crypto_sha1_blocks(H, opad, 1);
        uint8_t buf[64];
        for (i = 0; i < 20; i++) buf[i] = inner[i];
        buf[20] = 0x80;
        for (i = 21; i < 56; i++) buf[i] = 0;
        uint64_t bits = (uint64_t)(64 + 20) * 8;
        for (i = 0; i < 8; i++) buf[56 + i] = (uint8_t)(bits >> (56 - 8*i));
        sp_crypto_sha1_blocks(H, buf, 1);
        sp_crypto_store_be32(out, H, 5);
    }
}

static SP_TLS char sp_crypto_hmac_sha1_hex_buf[41];

const char *sp_crypto_hmac_sha1_hex(const char *key, const char *msg) {SP_GC_ROOT_STR(key);SP_GC_ROOT_STR(msg);
    uint8_t out[20];
    sp_crypto_hmac_sha1((const uint8_t *)key, sp_str_byte_len(key),
                        (const uint8_t *)msg, sp_str_byte_len(msg),
                        out);
    static const char H[] = "0123456789abcdef";
    int i;
    for (i = 0; i < 20; i++) {
        sp_crypto_hmac_sha1_hex_buf[i*2]   = H[(out[i] >> 4) & 0xf];
        sp_crypto_hmac_sha1_hex_buf[i*2+1] = H[out[i] & 0xf];
    }
    sp_crypto_hmac_sha1_hex_buf[40] = '\0';
    return sp_crypto_hmac_sha1_hex_buf;
}

/* HMAC-SHA1 as its own bytes; see the SHA-256 sibling. */
static SP_TLS char sp_crypto_hmac_sha1_bin_buf[20];

const char *sp_crypto_hmac_sha1_bin(const char *key, const char *msg) {SP_GC_ROOT_STR(key);SP_GC_ROOT_STR(msg);
    sp_crypto_hmac_sha1((const uint8_t *)key, sp_str_byte_len(key),
                        (const uint8_t *)msg, sp_str_byte_len(msg),
                        (uint8_t *)sp_crypto_hmac_sha1_bin_buf);
    sp_ffi_bin_len = 20;
    return sp_crypto_hmac_sha1_bin_buf;
}

/* ---------- Base64URL (RFC 4648 §5) ---------- */

static const char SPC_B64U[64] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

static SP_TLS char sp_crypto_hmac_b64url_buf[44];
static void sp_crypto_b64url_bytes(const uint8_t *src, int n, char *out);

const char *sp_crypto_hmac_sha256_b64url(const char *key, const char *msg) {SP_GC_ROOT_STR(key);SP_GC_ROOT_STR(msg);
    uint8_t out[32];
    sp_crypto_hmac_sha256((const uint8_t *)key, sp_str_byte_len(key),
                          (const uint8_t *)msg, sp_str_byte_len(msg),
                          out);
    sp_crypto_b64url_bytes(out, 32, sp_crypto_hmac_b64url_buf);
    return sp_crypto_hmac_b64url_buf;
}

#define SPC_B64U_BUFSIZE (16 * 1024)
static SP_TLS char sp_crypto_b64url_buf[SPC_B64U_BUFSIZE];

const char *sp_crypto_b64url_encode(const char *src) {
    size_t n = sp_str_byte_len(src);
    size_t i = 0, j = 0;
    if (4 * ((n + 2) / 3) + 1 > SPC_B64U_BUFSIZE) {
        sp_crypto_b64url_buf[0] = '\0';
        return sp_crypto_b64url_buf;
    }
    while (i + 3 <= n) {
        uint32_t v = ((uint32_t)(uint8_t)src[i]   << 16)
                   | ((uint32_t)(uint8_t)src[i+1] << 8)
                   |  (uint32_t)(uint8_t)src[i+2];
        sp_crypto_b64url_buf[j++] = SPC_B64U[(v >> 18) & 0x3f];
        sp_crypto_b64url_buf[j++] = SPC_B64U[(v >> 12) & 0x3f];
        sp_crypto_b64url_buf[j++] = SPC_B64U[(v >>  6) & 0x3f];
        sp_crypto_b64url_buf[j++] = SPC_B64U[ v        & 0x3f];
        i += 3;
    }
    size_t rem = n - i;
    if (rem == 1) {
        uint32_t v = (uint32_t)(uint8_t)src[i] << 16;
        sp_crypto_b64url_buf[j++] = SPC_B64U[(v >> 18) & 0x3f];
        sp_crypto_b64url_buf[j++] = SPC_B64U[(v >> 12) & 0x3f];
    }
else if (rem == 2) {
        uint32_t v = ((uint32_t)(uint8_t)src[i]   << 16)
                   | ((uint32_t)(uint8_t)src[i+1] << 8);
        sp_crypto_b64url_buf[j++] = SPC_B64U[(v >> 18) & 0x3f];
        sp_crypto_b64url_buf[j++] = SPC_B64U[(v >> 12) & 0x3f];
        sp_crypto_b64url_buf[j++] = SPC_B64U[(v >>  6) & 0x3f];
    }
    sp_crypto_b64url_buf[j] = '\0';
    return sp_crypto_b64url_buf;
}

static SP_TLS char sp_crypto_b64u_dec_buf[SPC_B64U_BUFSIZE];

/* RFC 4648 §5 Base64URL decode table: 0..63 for valid alphabet chars, -1 otherwise. */
static const int8_t sp_crypto_b64u_lut[256] = {
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,
    52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
    -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
    15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,63,
    -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
    41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
};

const char *sp_crypto_b64url_decode(const char *src) {SP_GC_ROOT_STR(src);
    size_t n = strlen(src);
    while (n > 0 && src[n - 1] == '=') n--;  /* tolerate padded input */
    size_t i = 0, j = 0;
    if (n / 4 * 3 + 3 > SPC_B64U_BUFSIZE) {
        sp_crypto_b64u_dec_buf[0] = '\0'; sp_ffi_bin_len = 0;
        return sp_crypto_b64u_dec_buf;
    }
    while (i + 4 <= n) {
        int a = sp_crypto_b64u_lut[(unsigned char)src[i]];
        int b = sp_crypto_b64u_lut[(unsigned char)src[i+1]];
        int c = sp_crypto_b64u_lut[(unsigned char)src[i+2]];
        int d = sp_crypto_b64u_lut[(unsigned char)src[i+3]];
        if ((a | b | c | d) < 0) {
            sp_crypto_b64u_dec_buf[0] = '\0'; sp_ffi_bin_len = 0;
            return sp_crypto_b64u_dec_buf;
        }
        uint32_t v = (uint32_t)a << 18 | (uint32_t)b << 12
                   | (uint32_t)c <<  6 | (uint32_t)d;
        sp_crypto_b64u_dec_buf[j++] = (char)((v >> 16) & 0xff);
        sp_crypto_b64u_dec_buf[j++] = (char)((v >>  8) & 0xff);
        sp_crypto_b64u_dec_buf[j++] = (char)( v        & 0xff);
        i += 4;
    }
    size_t rem = n - i;
    if (rem == 2) {
        int a = sp_crypto_b64u_lut[(unsigned char)src[i]];
        int b = sp_crypto_b64u_lut[(unsigned char)src[i+1]];
        if ((a | b) < 0) { sp_crypto_b64u_dec_buf[0] = '\0'; sp_ffi_bin_len = 0; return sp_crypto_b64u_dec_buf; }
        sp_crypto_b64u_dec_buf[j++] = (char)((a << 2) | (b >> 4));
    }
    else if (rem == 3) {
        int a = sp_crypto_b64u_lut[(unsigned char)src[i]];
        int b = sp_crypto_b64u_lut[(unsigned char)src[i+1]];
        int c = sp_crypto_b64u_lut[(unsigned char)src[i+2]];
        if ((a | b | c) < 0) { sp_crypto_b64u_dec_buf[0] = '\0'; sp_ffi_bin_len = 0; return sp_crypto_b64u_dec_buf; }
        sp_crypto_b64u_dec_buf[j++] = (char)((a << 2) | (b >> 4));
        sp_crypto_b64u_dec_buf[j++] = (char)(((b & 0xf) << 4) | (c >> 2));
    }
    sp_crypto_b64u_dec_buf[j] = '\0';
    sp_ffi_bin_len = (int)j;   /* the decoded bytes may hold a NUL: bind it `:binstr` */
    return sp_crypto_b64u_dec_buf;
}

/* ---------- PBKDF2-HMAC-SHA256 (RFC 8018) ----------
 * dkLen up to 64 bytes (two HMAC-SHA256 output blocks).
 */

/* 64 derived bytes -> 86 unpadded b64url chars + NUL. */
static SP_TLS char sp_crypto_pbkdf2_b64url_buf[88];

/* Unpadded base64url of `n` bytes into `out` (NUL-terminated). */
static void sp_crypto_b64url_bytes(const uint8_t *src, int n, char *out) {
    int i, j = 0;
    for (i = 0; i + 3 <= n; i += 3) {
        uint32_t v = ((uint32_t)src[i] << 16)
                   | ((uint32_t)src[i+1] << 8)
                   | (uint32_t)src[i+2];
        out[j++] = SPC_B64U[(v >> 18) & 0x3f];
        out[j++] = SPC_B64U[(v >> 12) & 0x3f];
        out[j++] = SPC_B64U[(v >> 6)  & 0x3f];
        out[j++] = SPC_B64U[v & 0x3f];
    }
    if (i < n) {
        uint32_t v = ((uint32_t)src[i] << 16)
                   | (i + 1 < n ? ((uint32_t)src[i+1] << 8) : 0);
        out[j++] = SPC_B64U[(v >> 18) & 0x3f];
        out[j++] = SPC_B64U[(v >> 12) & 0x3f];
        if (i + 1 < n) {
            out[j++] = SPC_B64U[(v >> 6) & 0x3f];
        }
    }
    out[j] = '\0';
}

const char *sp_crypto_pbkdf2_sha256_b64url_len(const char *password, const char *salt,
                                               int iters, int dklen) {SP_GC_ROOT_STR(password);
    if (iters < 1) iters = 1;
    if (dklen < 1) dklen = 32;
    if (dklen > 64) dklen = 64;
    size_t plen = sp_str_byte_len(password);
    size_t slen = sp_str_byte_len(salt);
    uint8_t salted[256];
    if (slen + 4 > sizeof(salted)) {
        sp_crypto_pbkdf2_b64url_buf[0] = '\0';
        return sp_crypto_pbkdf2_b64url_buf;
    }
    if (slen) memcpy(salted, salt, slen);
    /* Precompute the HMAC ipad/opad SHA-256 midstates once for password,
       and pre-pad a 64-byte scratch block for 32-byte inputs (64 + 32 = 96
       bytes = 768 bits). Each inner PBKDF2 iteration then runs 2 SHA-256
       compressions (inner + outer) instead of rebuilding pads and running 4. */
    uint32_t H_ipad[8], H_opad[8];
    sp_crypto_hmac_sha256_midstate((const uint8_t *)password, plen, H_ipad, H_opad);
    uint8_t buf[64];
    memset(buf + 32, 0, 32);
    buf[32] = 0x80;
    buf[62] = 0x03; /* be64((64 + 32) * 8 = 768) */
    /* PBKDF2 (RFC 8018 sec 5.2): DK = T(1) || T(2) || ... , each block
       T(i) = F(password, salt, iters, i) and 32 bytes wide for SHA-256.
       Blocks are independent -- only the INT(i) suffix on the salt
       changes -- so one loop covers any dkLen. */
    uint8_t dk[64];
    int block, done = 0;
    for (block = 1; done < dklen; block++) {
        uint32_t H[8], T[8];
        uint8_t T_bytes[32];
        int k, it, take;
        salted[slen+0] = (uint8_t)((block >> 24) & 0xff);
        salted[slen+1] = (uint8_t)((block >> 16) & 0xff);
        salted[slen+2] = (uint8_t)((block >> 8) & 0xff);
        salted[slen+3] = (uint8_t)(block & 0xff);
        sp_crypto_hmac_sha256_finish_words(H_ipad, H_opad, salted, slen + 4, H);
        memcpy(T, H, sizeof(T));
        for (it = 1; it < iters; it++) {
            sp_crypto_store_be32(buf, H, 8);
            memcpy(H, H_ipad, sizeof(H));
            sp_crypto_sha256_blocks(H, buf, 1);
            sp_crypto_store_be32(buf, H, 8);
            memcpy(H, H_opad, sizeof(H));
            sp_crypto_sha256_blocks(H, buf, 1);
            for (k = 0; k < 8; k++) T[k] ^= H[k];
        }
        sp_crypto_store_be32(T_bytes, T, 8);
        take = (dklen - done < 32) ? (dklen - done) : 32;
        memcpy(dk + done, T_bytes, (size_t)take);
        done += take;
    }
    sp_crypto_b64url_bytes(dk, dklen, sp_crypto_pbkdf2_b64url_buf);
    return sp_crypto_pbkdf2_b64url_buf;
}

const char *sp_crypto_pbkdf2_sha256_b64url(const char *password, const char *salt, int iters) {
    return sp_crypto_pbkdf2_sha256_b64url_len(password, salt, iters, 32);
}

/* ---------- CSPRNG ---------- */

static SP_TLS char sp_crypto_random_b64url_buf[90];

/* Fill `out` with `nbytes` CSPRNG bytes. 1 on success, 0 when no secure
   source is available -- the ONE place the entropy decision is made, so the
   raw-bytes and base64url entry points below cannot drift apart about what
   counts as secure. */
int sp_crypto_entropy(uint8_t *out, int nbytes) {
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    arc4random_buf(out, nbytes);
    return 1;
#elif defined(__wasi__) || defined(_WIN32) || (defined(SP_HAVE_GETENTROPY) && SP_HAVE_GETENTROPY)
    /* the host's entropy, through WASI's random_get or (Windows, lib/win32)
       BCryptGenRandom; there is no device. -DSP_HAVE_GETENTROPY takes this
       path on a C library that has getentropy but no /dev/urandom, such
       as one over a board's hardware RNG. Every caller asks for at most
       256 bytes, getentropy's limit per call. */
    return getentropy(out, (size_t)nbytes) == 0;
#else
    /* getrandom(2) first: kernel-sourced, works where /dev/urandom is not
       even visible (chroot, minimal containers) -- the very environments
       whose old time-based fallback made "CSPRNG" a lie. Then the device;
       then fail CLOSED, never weak randomness. */
#if defined(__linux__) && defined(SYS_getrandom)
    {
        long n = syscall(SYS_getrandom, out, (size_t)nbytes, 0);
        if (n == (long)nbytes) return 1;
    }
#endif
    {
        FILE *f = fopen("/dev/urandom", "rb");
        if (!f) return 0;
        size_t got = fread(out, 1, (size_t)nbytes, f);
        fclose(f);
        if (got != (size_t)nbytes) return 0;
    }
    return 1;
#endif
}

/* nbytes raw CSPRNG bytes. SecureRandom's one primitive: every other method
   in the bundled `securerandom` package is a rendering of these bytes, so
   this is the only place that has to be right about entropy.

   RAISES rather than returning NULL when no secure source is available.
   The b64url sibling below predates it and keeps its NULL contract, but a
   caller reaching for random BYTES is minting a token or a key -- there is
   no answer to give, and a nil flowing into a token is the failure nothing
   notices. Length rides sp_ffi_bin_len for the `:cbinstr` return mode:
   random bytes contain NULs about one time in 256.

   SP_TLS, unlike its siblings in this file. The `:cbinstr` call site copies
   the returned pointer AFTER the call, so under -DSP_THREADS a second worker
   drawing in that window would overwrite the first one's bytes -- and here
   that means two sessions handed the same token, which is the one failure
   mode that never shows up as a crash. sp_ffi_bin_len, which carries this
   buffer's length, is already SP_TLS: a value and its length in different
   storage classes cannot both be right. sp_random.c keeps its generator
   state per-worker for the same reason. Costs SPC_RANDOM_MAX bytes per
   thread. */
static SP_TLS char sp_crypto_random_bin_buf[SPC_RANDOM_MAX];

const char *sp_crypto_random_bin(int nbytes) {
    if (nbytes < 0) sp_raise_cls("ArgumentError", "negative string size");
    if (nbytes > SPC_RANDOM_MAX)
        sp_raise_cls("ArgumentError",
                     "securerandom: request exceeds the bundled maximum draw");
    if (nbytes == 0) { sp_ffi_bin_len = 0; sp_crypto_random_bin_buf[0] = '\0'; return sp_crypto_random_bin_buf; }
    if (!sp_crypto_entropy((uint8_t *)sp_crypto_random_bin_buf, nbytes))
        sp_raise_cls("RuntimeError", "securerandom: no secure random source available");
    sp_ffi_bin_len = nbytes;
    return sp_crypto_random_bin_buf;
}

const char *sp_crypto_random_b64url(int nbytes) {
    if (nbytes < 1) nbytes = 16;
    if (nbytes > 64) nbytes = 64;
    uint8_t r[64];
    if (!sp_crypto_entropy(r, nbytes)) return NULL;
    sp_crypto_b64url_bytes(r, nbytes, sp_crypto_random_b64url_buf);
    return sp_crypto_random_b64url_buf;
}
