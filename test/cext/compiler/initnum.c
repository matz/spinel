#include <ruby.h>

#include <limits.h>

void Init_initnum(void) {
    VALUE mod = rb_define_module("InitNum");
    rb_define_const(mod, "SIZE", LONG2NUM(19));
    rb_define_const(mod, "NEG", LL2NUM(-5));
    rb_define_const(mod, "MIN", LL2NUM(LLONG_MIN));
    rb_define_const(mod, "MAX", LL2NUM(LLONG_MAX));
    rb_define_const(mod, "SMALL", UINT2NUM(7));
    rb_define_const(mod, "HUGE", ULL2NUM(ULLONG_MAX));
}
