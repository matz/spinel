#include <ruby.h>

static VALUE rational(VALUE self, VALUE a, VALUE b) { return rb_Rational(a, b); }
static VALUE complex_value(VALUE self, VALUE a, VALUE b) { return rb_complex_new(a, b); }

void Init_numnew(void) {
    VALUE m = rb_define_module("NumNew");
    rb_define_module_function(m, "rational", rational, 2);
    rb_define_module_function(m, "complex_value", complex_value, 2);
}
