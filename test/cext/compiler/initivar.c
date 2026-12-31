#include <ruby.h>

void Init_initivar(void) {
    VALUE mod = rb_define_module("InitIvar");
    VALUE klass = rb_define_class_under(mod, "Thing", rb_cObject);
    VALUE count = rb_ivar_set(klass, rb_intern("@count"), INT2FIX(3));
    rb_define_const(mod, "COUNT", count);
    VALUE label = rb_str_new_cstr("label");
    rb_iv_set(mod, "@label", label);
}
