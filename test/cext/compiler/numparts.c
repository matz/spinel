#include <ruby.h>

static VALUE fraction(VALUE self, VALUE rat) {
    return rb_ary_new_from_args(2, rb_rational_num(rat), rb_rational_den(rat));
}
static VALUE parts(VALUE self, VALUE z) {
    return rb_ary_new_from_args(2, rb_complex_real(z), rb_complex_imag(z));
}
void Init_numparts(void) {
    VALUE m = rb_define_module("NumParts");
    rb_define_module_function(m, "fraction", fraction, 1);
    rb_define_module_function(m, "parts", parts, 1);
}
