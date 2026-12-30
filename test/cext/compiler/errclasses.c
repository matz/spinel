#include <ruby.h>

static VALUE classes(VALUE self) {
    (void)self;
    return rb_ary_new_from_args(11, rb_eIndexError, rb_eKeyError, rb_eIOError, rb_eNoMethodError,
                                rb_eZeroDivError, rb_eFloatDomainError, rb_eThreadError,
                                rb_eEncodingError, rb_eStopIteration, rb_eRegexpError, rb_eLocalJumpError);
}
static VALUE fail_key(VALUE self) {
    (void)self;
    rb_raise(rb_eKeyError, "missing key");
    return Qnil;
}

void Init_errclasses(void) {
    VALUE mod = rb_define_module("ErrorClasses");
    rb_define_module_function(mod, "classes", classes, 0);
    if (rb_const_defined(rb_cObject, rb_intern("KeyError")))
        rb_define_module_function(mod, "fail_key", fail_key, 0);
}
