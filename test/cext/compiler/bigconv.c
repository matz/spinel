#include <ruby.h>

static VALUE signed_big(VALUE self, VALUE n) {
    VALUE big = rb_int2big((intptr_t)NUM2LL(n));
    VALUE type = RB_TYPE_P(big, T_BIGNUM) ? Qtrue : Qfalse;
    VALUE value = rb_big_norm(big);
    return rb_ary_new_from_args(3, type, FIXNUM_P(value) ? Qtrue : Qfalse, value);
}
static VALUE unsigned_big(VALUE self, VALUE n) {
    VALUE big = rb_uint2big((uintptr_t)NUM2ULL(n));
    VALUE type = RB_TYPE_P(big, T_BIGNUM) ? Qtrue : Qfalse;
    return rb_ary_new_from_args(2, type, rb_big_norm(big));
}
static VALUE digits(VALUE self, VALUE n, VALUE base) {
    return rb_big2str(n, NUM2INT(base));
}
static VALUE from_double(VALUE self, VALUE d) {
    return rb_dbl2big(NUM2DBL(d));
}
void Init_bigconv(void) {
    VALUE m = rb_define_module("BigConv");
    rb_define_module_function(m, "signed", signed_big, 1);
    rb_define_module_function(m, "unsigned", unsigned_big, 1);
    rb_define_module_function(m, "digits", digits, 2);
    rb_define_module_function(m, "from_double", from_double, 1);
}
