#include <ruby.h>

static VALUE answer(VALUE self) { return INT2NUM(42); }

void Init_modinit(void) {
    VALUE outer = rb_const_get(rb_cObject, rb_intern("Outer"));
    VALUE inner = rb_const_get(outer, rb_intern("Inner"));
    VALUE deep = rb_const_get(outer, rb_intern("Deep"));
    VALUE top = rb_const_get(rb_cObject, rb_intern("Deep"));
    rb_define_method(top, "value", answer, 0);
    rb_define_singleton_method(outer, "answer", answer, 0);
    rb_define_method(inner, "answer", answer, 0);
    rb_define_method(deep, "answer", answer, 0);
}
