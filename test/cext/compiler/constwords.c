#include <ruby.h>

void Init_constwords(void) {
    VALUE m = rb_define_module("ConstWords");
    rb_define_const(m, "BEGIN", INT2FIX(1));
    rb_define_const(m, "END", INT2FIX(2));
    rb_define_const(rb_cObject, "END", INT2FIX(4));
    rb_define_const(m, "Cext_constant", INT2FIX(3));
}
