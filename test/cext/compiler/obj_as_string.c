#include <ruby.h>

static VALUE as_string(VALUE self, VALUE value) {
    (void)self;
    return rb_obj_as_string(value);
}

void Init_obj_as_string(void) {
    VALUE m = rb_define_module("CextObjAsString");
    rb_define_module_function(m, "as_string", as_string, 1);
}
