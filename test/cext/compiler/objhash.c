#include <ruby.h>

static VALUE code(VALUE self, VALUE obj) {
    return rb_hash(obj);
}

void Init_objhash(void) {
    VALUE m = rb_define_module("ObjHash");
    rb_define_module_function(m, "code", code, 1);
}
