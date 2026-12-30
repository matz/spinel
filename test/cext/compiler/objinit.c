#include <ruby.h>

static VALUE build(VALUE self, VALUE klass, VALUE arg) {
    VALUE obj = rb_obj_alloc(klass);
    rb_obj_call_init(obj, 1, &arg);
    return obj;
}

static VALUE blank(VALUE self, VALUE klass) {
    VALUE obj = rb_obj_alloc(klass);
    rb_obj_call_init(obj, 0, NULL);
    return obj;
}

void Init_objinit(void) {
    VALUE m = rb_define_module("ObjectInit");
    rb_define_module_function(m, "blank", blank, 1);
    rb_define_module_function(m, "build", build, 2);
}
