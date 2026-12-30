#include <ruby.h>

static VALUE duplicate(VALUE self, VALUE v) { return rb_obj_dup(v); }
static VALUE copy(VALUE self, VALUE v) { return rb_obj_clone(v); }
void Init_objcopy(void) {
    VALUE m = rb_define_module("ObjCopy");
    rb_define_module_function(m, "duplicate", duplicate, 1);
    rb_define_module_function(m, "copy", copy, 1);
}
