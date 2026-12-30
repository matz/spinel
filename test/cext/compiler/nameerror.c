#include <ruby.h>

static VALUE fail(VALUE self, VALUE binary) {
    if (RTEST(binary)) rb_name_error(rb_intern("item"), "a%cb", 0);
    rb_name_error(rb_intern("missing"), "no %s at %d", "entry", 3);
}
static VALUE error_class(VALUE self) { return rb_eNameError; }

void Init_nameerror(void) {
    VALUE m = rb_define_module("NameFailure");
    rb_define_module_function(m, "fail", fail, 1);
    rb_define_module_function(m, "error_class", error_class, 0);
}
