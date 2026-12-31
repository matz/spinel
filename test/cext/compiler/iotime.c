#include <ruby.h>

#include <ruby/io.h>

static VALUE timeout(VALUE self, VALUE io) { return rb_io_timeout(io); }
static VALUE set_timeout(VALUE self, VALUE io, VALUE value) {
    return rb_io_set_timeout(io, value);
}
void Init_iotime(void) {
    VALUE m = rb_define_module("IOTimeout");
    rb_define_module_function(m, "read", timeout, 1);
    rb_define_module_function(m, "set", set_timeout, 2);
}
