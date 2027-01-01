#include <ruby.h>

static VALUE copy(VALUE self, VALUE ary) {
    (void)self;
    long n = RARRAY_LEN(ary);
    const VALUE *items = RARRAY_CONST_PTR(ary);
    return rb_ary_new_from_values(n, items);
}

static VALUE replace(VALUE self, VALUE ary, VALUE value) {
    (void)self;
    VALUE first = RARRAY_CONST_PTR(ary)[0];
    rb_ary_store(ary, 0, value);
    rb_gc_start();
    const VALUE *items = rb_array_const_ptr(ary);
    return rb_ary_new_from_args(2, first, items[0]);
}

void Init_aryview(void) {
    VALUE m = rb_define_module("AryView");
    rb_define_module_function(m, "copy", copy, 1);
    rb_define_module_function(m, "replace", replace, 2);
}
