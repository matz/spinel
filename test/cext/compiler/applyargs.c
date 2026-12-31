#include <ruby.h>

static VALUE invoke(VALUE self, VALUE receiver) {
    (void)self;
    return rb_apply(receiver, rb_intern("collect_args"), rb_yield(Qnil));
}

void Init_applyargs(void) {
    VALUE m = rb_define_module("ApplyArgs");
    rb_define_module_function(m, "invoke", invoke, 1);
}
