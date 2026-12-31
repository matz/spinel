#include <ruby.h>

#include <math.h>

void Init_initfloat(void) {
    VALUE mod = rb_define_module("InitFloat");
    rb_define_const(mod, "HALF", DBL2NUM(0.5));
    rb_define_const(mod, "ZERO", rb_float_new(-0.0));
    rb_define_const(mod, "INF", DBL2NUM(INFINITY));
    rb_define_const(mod, "NAN_VALUE", DBL2NUM(NAN));
}
