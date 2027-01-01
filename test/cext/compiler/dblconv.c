#include <ruby.h>

static VALUE convert(VALUE self, VALUE v) { return rb_Float(v); }
static VALUE extract(VALUE self, VALUE v) {
    return rb_ary_new_from_args(2, DBL2NUM(rb_float_value(v)), DBL2NUM(RFLOAT_VALUE(v)));
}
static VALUE from_big(VALUE self, VALUE v) { return DBL2NUM(rb_big2dbl(v)); }

void Init_dblconv(void) {
    VALUE m = rb_define_module("DblConv");
    rb_define_module_function(m, "convert", convert, 1);
    rb_define_module_function(m, "extract", extract, 1);
    rb_define_module_function(m, "from_big", from_big, 1);
}
