#include <ruby.h>

static VALUE string(VALUE self, VALUE v) {
    return rb_convert_type(v, T_STRING, "String", "to_str");
}

static VALUE array(VALUE self, VALUE v) {
    return rb_convert_type(v, T_ARRAY, "Array", "to_a");
}

void Init_musttype(void) {
    VALUE mod = rb_define_module("MustType");
    rb_define_module_function(mod, "string", string, 1);
    rb_define_module_function(mod, "array", array, 1);
}
