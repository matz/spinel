#include <ruby.h>

#include <ruby/io.h>

static VALUE descriptor(VALUE self, VALUE v) { return INT2NUM(rb_io_descriptor(v)); }
static VALUE check(VALUE self, VALUE v) { return rb_io_check_io(v); }
static VALUE required(VALUE self, VALUE v) { return rb_io_get_io(v); }
void Init_iodesc(void) {
    VALUE m = rb_define_module("IOAccess");
    rb_define_module_function(m, "descriptor", descriptor, 1);
    rb_define_module_function(m, "check", check, 1);
    rb_define_module_function(m, "required", required, 1);
}
