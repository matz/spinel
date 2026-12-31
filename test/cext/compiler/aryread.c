#include <ruby.h>

static VALUE read_array(VALUE self, VALUE ary) {
    (void)self;
    long n = RARRAY_LEN(ary);
    VALUE result = rb_ary_new();
    rb_ary_push(result, LONG2NUM(n));
    rb_ary_push(result, n ? RARRAY_AREF(ary, 0) : Qnil);
    rb_ary_push(result, rb_ary_entry(ary, -1));
    rb_ary_push(result, rb_ary_entry(ary, -n-1));
    rb_ary_push(result, rb_ary_entry(ary, n));
    rb_ary_push(result, rb_ary_subseq(ary, 1, 5));
    rb_ary_push(result, rb_ary_subseq(ary, n + 1, 1));
    return result;
}

void Init_aryread(void) {
    VALUE m = rb_define_module("AryRead");
    rb_define_module_function(m, "read", read_array, 1);
}
