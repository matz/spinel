#include <ruby.h>

static VALUE sign(VALUE self, VALUE result, VALUE a, VALUE b) {
    return INT2NUM(rb_cmpint(result, a, b));
}
static VALUE failed(VALUE self, VALUE a, VALUE b) {
    rb_cmperr(a, b);
    return Qnil;
}
void Init_cmpint(void) {
    VALUE m = rb_define_module("CmpInt");
    rb_define_module_function(m, "sign", sign, 3);
    rb_define_module_function(m, "failed", failed, 2);
}
