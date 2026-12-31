#include <ruby.h>

static VALUE ahead(VALUE self, VALUE text) {
    (void)self;
    return rb_str_plus(rb_str_new_cstr("ahead of "), text);
}

void Init_cprepend(void) {
    VALUE front = rb_define_module("NativeFront");
    VALUE plain = rb_define_class("NativePlain", rb_cObject);
    rb_define_method(front, "greet", ahead, 1);
    rb_define_const(front, "LIMIT", INT2FIX(17));
    rb_prepend_module(plain, front);
    rb_prepend_module(rb_define_module("PlainMixin"), front);
}
