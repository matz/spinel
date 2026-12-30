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

static VALUE reset(VALUE self, VALUE obj) {
    rb_obj_call_init(obj, 0, NULL);
    return obj;
}

static VALUE octal(VALUE self, VALUE klass, VALUE arg) {
    VALUE args[8] = {arg, arg, arg, arg, arg, arg, arg, arg};
    VALUE obj = rb_obj_alloc(klass);
    rb_obj_call_init(obj, 010, args);
    return obj;
}

void Init_callinit(void) {
    VALUE m = rb_define_module("InitCalls");
    rb_define_module_function(m, "blank", blank, 1);
    rb_define_module_function(m, "build", build, 2);
    rb_define_module_function(m, "reset", reset, 1);
    rb_define_module_function(m, "octal", octal, 2);
}
