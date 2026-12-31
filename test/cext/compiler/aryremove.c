#include <ruby.h>

static VALUE drop(VALUE self, VALUE item) {
    VALUE ary = rb_yield(Qnil);
    VALUE removed = rb_ary_delete(ary, item);
    return rb_ary_new_from_args(2, removed, ary);
}

void Init_aryremove(void) {
    VALUE m = rb_define_module("AryRemove");
    rb_define_module_function(m, "drop", drop, 1);
}
