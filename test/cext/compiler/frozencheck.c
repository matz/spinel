#include <ruby.h>
#include <ruby/io.h>

static VALUE io_check(VALUE self, VALUE value) { return rb_io_taint_check(value); }

static VALUE check(VALUE self, VALUE value) {
    rb_check_frozen(value);
    return Qtrue;
}
static VALUE fail_object(VALUE self, VALUE value) {
    rb_error_frozen_object(value);
    return Qnil;
}
static VALUE fail_name(VALUE self) {
    rb_error_frozen("thing");
    return Qnil;
}
void Init_frozencheck(void) {
    VALUE m = rb_define_module("FrozenCheck");
    rb_define_module_function(m, "check", check, 1);
    rb_define_module_function(m, "io_check", io_check, 1);
    rb_define_module_function(m, "fail_object", fail_object, 1);
    rb_define_module_function(m, "fail_name", fail_name, 0);
}
