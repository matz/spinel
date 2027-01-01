#include <ruby.h>

static VALUE as_uint(VALUE self, VALUE value) {
    (void)self;
    return UINT2NUM(NUM2UINT(value));
}
static VALUE as_size(VALUE self, VALUE value) {
    (void)self;
    return SIZET2NUM(NUM2SIZET(value));
}
void Init_uint(void) {
    VALUE mod = rb_define_module("Unsigned");
    rb_define_module_function(mod, "uint", as_uint, 1);
    rb_define_module_function(mod, "size", as_size, 1);
}
