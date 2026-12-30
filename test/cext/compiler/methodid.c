#include <ruby.h>

static VALUE answer(VALUE self) {
    return INT2FIX(42);
}

void Init_methodid(void) {
    VALUE klass = rb_define_class("MethodId", rb_cObject);
    rb_define_method(klass, "answer", answer, 0);
    rb_alias(klass, rb_intern("result"), rb_intern("answer"));
    rb_attr(klass, rb_intern("level"), 1, 1, 0);
    VALUE sealed = rb_define_class_under(klass, "Sealed", rb_cObject);
    rb_undef_alloc_func(sealed);
    rb_undef(sealed, rb_intern("initialize_copy"));
}
