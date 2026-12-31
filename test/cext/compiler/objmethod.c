#include <ruby.h>

static VALUE capture(VALUE self, VALUE obj, VALUE name) {
    return rb_obj_method(obj, name);
}

void Init_objmethod(void) {
    VALUE mod = rb_define_module("CaptureMethod");
    rb_define_module_function(mod, "capture", capture, 2);
}
