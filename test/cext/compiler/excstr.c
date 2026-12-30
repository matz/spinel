#include <ruby.h>

static VALUE make(VALUE self, VALUE klass, VALUE message) {
    return rb_exc_new_str(klass, message);
}
static VALUE fail_with(VALUE self, VALUE message) {
    rb_exc_raise(rb_exc_new3(rb_eArgError, message));
    return Qnil;
}
void Init_excstr(void) {
    VALUE m = rb_define_module("ExcStr");
    rb_define_module_function(m, "make", make, 2);
    rb_define_module_function(m, "fail_with", fail_with, 1);
}
