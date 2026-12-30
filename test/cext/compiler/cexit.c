#include <ruby.h>

static VALUE leave(VALUE self, VALUE status) {
    rb_exit(NUM2INT(status));
    return Qnil;
}

void Init_cexit(void) {
    VALUE mod = rb_define_module("CExit");
    rb_define_module_function(mod, "leave", leave, 1);
}
