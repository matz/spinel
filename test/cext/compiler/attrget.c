#include <ruby.h>

static ID data;

static VALUE read_data(VALUE self, VALUE object) {
    return rb_attr_get(object, data);
}

void Init_attrget(void) {
    VALUE mod = rb_define_module("AttrGet");
    data = rb_intern("@data");
    rb_define_module_function(mod, "read", read_data, 1);
}
