#include <ruby.h>

static VALUE answer(VALUE self) { return INT2FIX(42); }

void Init_kernelref(void) {
    VALUE klass = rb_const_get(rb_mKernel, rb_intern("CextTop"));
    rb_define_singleton_method(klass, "answer", answer, 0);
    rb_define_const(rb_mKernel, "CextLocal", INT2FIX(12));
    rb_define_const(klass, "LOCAL", rb_const_get(rb_mKernel, rb_intern("CextLocal")));
    rb_define_const(klass, "DIRECT", rb_const_get_at(rb_mKernel, rb_intern("CextLocal")));
    rb_define_const(rb_cObject, "CextGlobal", INT2FIX(8));
    rb_define_const(klass, "GLOBAL", rb_const_get(rb_mKernel, rb_intern("CextGlobal")));
}
