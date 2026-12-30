#include <ruby.h>

static VALUE cstr(VALUE self, VALUE str, VALUE strict) {
    return DBL2NUM(rb_cstr_to_dbl(StringValueCStr(str), RTEST(strict)));
}
static VALUE string(VALUE self, VALUE str, VALUE strict) {
    return DBL2NUM(rb_str_to_dbl(str, RTEST(strict)));
}

void Init_strdbl(void) {
    VALUE m = rb_define_module("DoubleReader");
    rb_define_module_function(m, "cstr", cstr, 2);
    rb_define_module_function(m, "string", string, 2);
}
