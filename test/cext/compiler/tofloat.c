#include <ruby.h>

static VALUE convert(VALUE self, VALUE value) { return rb_to_float(value); }
static VALUE check(VALUE self, VALUE value) { return rb_check_to_float(value); }

void Init_tofloat(void) {
    VALUE m = rb_define_module("FloatCoercion");
    rb_define_module_function(m, "convert", convert, 1);
    rb_define_module_function(m, "check", check, 1);
}
