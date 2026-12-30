#include <ruby.h>

static VALUE as_string(VALUE self, VALUE value) {
    (void)self;
    return rb_obj_as_string(value);
}

static VALUE inspect_value(VALUE self, VALUE value) {
    (void)self;
    return rb_inspect(value);
}
static VALUE generic(VALUE self, VALUE value) {
    (void)self;
    return rb_any_to_s(value);
}

void Init_obj_as_string(void) {
    VALUE m = rb_define_module("CextObjAsString");
    rb_define_module_function(m, "inspect_value", inspect_value, 1);
    rb_define_module_function(m, "generic", generic, 1);
    rb_define_module_function(m, "as_string", as_string, 1);
}
