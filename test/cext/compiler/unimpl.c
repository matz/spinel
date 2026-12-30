#include <ruby.h>

static VALUE unavailable(VALUE self) {
    rb_notimplement();
}

void Init_unimpl(void) {
    VALUE m = rb_define_module("Unimpl");
    rb_define_module_function(m, "unavailable", unavailable, 0);
}
