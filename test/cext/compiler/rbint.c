#include <ruby.h>

static VALUE convert(VALUE self, VALUE input) {
    return rb_Integer(input);
}

void Init_rbint(void) {
    VALUE m = rb_define_module("RbInt");
    rb_define_module_function(m, "convert", convert, 1);
}
