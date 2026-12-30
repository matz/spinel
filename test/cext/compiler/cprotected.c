#include <ruby.h>

static VALUE kept(VALUE self) {
    return INT2FIX(42);
}

void Init_cprotected(void) {
    VALUE klass = rb_define_class("ProtectedCell", rb_cObject);
    rb_define_protected_method(klass, "kept", kept, 0);
}
