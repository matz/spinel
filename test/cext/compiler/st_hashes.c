#include <ruby.h>
#include <ruby/st.h>

/* st_hash over every length the word loop and the tail take, at an odd
   offset too, and the integer mixers: CRuby's values */
static VALUE hashes(VALUE self, VALUE bytes, VALUE seed) {
    (void)self;
    VALUE out = rb_ary_new();
    const char *p = RSTRING_PTR(bytes);
    long n = RSTRING_LEN(bytes);
    for (long len = 0; len <= n; len++) {
        rb_ary_push(out, ULL2NUM((unsigned long long)st_hash(p, (size_t)len, (st_index_t)NUM2ULONG(seed))));
    }
    if (n > 1) {
        rb_ary_push(out, ULL2NUM((unsigned long long)st_hash(p + 1, (size_t)(n - 1), 7)));
    }
    st_index_t h = st_hash_start(42);
    h = st_hash_uint32(h, 0xdeadbeefu);
    h = st_hash_uint(h, (st_index_t)n);
    rb_ary_push(out, ULL2NUM((unsigned long long)st_hash_end(h)));
    return out;
}

void Init_st_hashes(void) {
    VALUE mod = rb_define_module("StHashes");
    rb_define_module_function(mod, "hashes", hashes, 2);
}
