#ifndef SPINEL_RUBY_UTIL_H
#define SPINEL_RUBY_UTIL_H
#include <ruby.h>
#include <sys/types.h>
#include <limits.h>
char *ruby_strdup(const char *);
/* Not libc's strdup: CRuby's ruby/util.h redirects it, so an extension xfree's the copy. */
#undef strdup
#define strdup(s) ruby_strdup(s)

static const char ruby_hexdigits[] = "0123456789abcdef0123456789ABCDEF";
static const signed char ruby_digit36_to_number_table[256] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
     0,  1,  2,  3,  4,  5,  6,  7,  8,  9, -1, -1, -1, -1, -1, -1,
    -1, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
    25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, -1, -1, -1, -1, -1,
    -1, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
    25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static inline unsigned long sp_cext_scan_digits(const char *s, size_t len, int base, size_t *used, int *overflow) {
    unsigned long n = 0;
    size_t i = 0;
    *overflow = 0;
    while (i < len) {
        int d = ruby_digit36_to_number_table[(unsigned char)s[i]];
        if (d < 0 || d >= base) break;
        if (n > (ULONG_MAX - d) / base) *overflow = 1;
        n = n * base + d;
        i++;
    }
    *used = i;
    return n;
}
static inline unsigned long ruby_scan_digits(const char *s, ssize_t len, int base, size_t *used, int *overflow) {
    return sp_cext_scan_digits(s, len < 0 ? SIZE_MAX : (size_t)len, base, used, overflow);
}
static inline unsigned long ruby_scan_oct(const char *s, size_t len, size_t *used) {
    int overflow;
    return sp_cext_scan_digits(s, len, 8, used, &overflow);
}
static inline unsigned long ruby_scan_hex(const char *s, size_t len, size_t *used) {
    int overflow;
    return sp_cext_scan_digits(s, len, 16, used, &overflow);
}
#define scan_oct(s, l, e) ((int)ruby_scan_oct((s), (l), (e)))
#define scan_hex(s, l, e) ((int)ruby_scan_hex((s), (l), (e)))
double ruby_strtod(const char *, char **);
#undef strtod
#define strtod(s, e) ruby_strtod((s), (e))
#endif
