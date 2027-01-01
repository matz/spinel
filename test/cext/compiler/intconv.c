#include <ruby.h>

static VALUE convert(VALUE self, VALUE v) { return rb_to_int(v); }
static VALUE check(VALUE self, VALUE v) { return rb_check_to_int(v); }

void Init_intconv(void) {
    VALUE m = rb_define_module("IntConv");
    rb_define_module_function(m, "convert", convert, 1);
    rb_define_module_function(m, "check", check, 1);
}
