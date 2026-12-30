#include <ruby.h>

static VALUE sum(VALUE self, VALUE count) {
    (void)self;
    volatile VALUE one, two, bytes;
    int n = NUM2INT(count);
    if (n < 0 || n > 1024) rb_raise(rb_eArgError, "count out of range");
    long *a = rb_alloc_tmp_buffer(&one, (long)sizeof(long) * n);
    long *b = rb_alloc_tmp_buffer_with_count(&two, sizeof(long) * n, n);
    for (int i = 0; i < n; i++) {
        a[i] = i;
        b[i] = 2 * i;
    }
    unsigned char *scratch = RB_ALLOCV(bytes, 8192);
    scratch[8191] = 7;
    rb_gc_start();
    long total = 0;
    for (int i = 0; i < n; i++) total += a[i] + b[i];
    int last = scratch[8191];
    RB_ALLOCV_END(bytes);
    rb_free_tmp_buffer(&one);
    rb_free_tmp_buffer(&two);
    return rb_ary_new_from_args(5, LONG2NUM(total), INT2FIX(last),
                                one == Qfalse ? Qtrue : Qfalse,
                                two == Qfalse ? Qtrue : Qfalse,
                                bytes == Qfalse ? Qtrue : Qfalse);
}

void Init_tmpbuf(void) {
    rb_define_module_function(rb_define_module("TmpBuf"), "sum", sum, 1);
}
