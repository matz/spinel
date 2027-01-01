#include <ruby.h>

static VALUE anonymous;
static VALUE answer(VALUE self) { return INT2FIX(42); }
static VALUE build(VALUE self) { return rb_class_new_instance(0, NULL, anonymous); }

void Init_defclass(void) {
    VALUE m = rb_define_module("DefClass");
    VALUE parent = rb_define_class_id_under(m, rb_intern("Parent"), rb_cObject);
    rb_define_method(parent, "answer", answer, 0);
    VALUE child = rb_define_class_id_under(m, rb_intern("Child"), parent);
    rb_define_method(child, "other", answer, 0);
    anonymous = rb_define_class_id(rb_intern("IgnoredName"), parent);
    rb_global_variable(&anonymous);
    rb_define_method(anonymous, "own", answer, 0);
    rb_define_singleton_method(m, "build", build, 0);
}
