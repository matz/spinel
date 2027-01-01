#include <ruby.h>

static VALUE write_value(VALUE self, VALUE io, VALUE value) {
    return rb_io_write(io, value);
}
static VALUE append(VALUE self, VALUE io, VALUE value) {
    return rb_io_addstr(io, value);
}
void Init_iowrite(void) {
    VALUE m = rb_define_module("WriteValue");
    rb_define_module_function(m, "write", write_value, 2);
    rb_define_module_function(m, "append", append, 2);
    VALUE k = rb_define_class("Appendable", rb_cObject);
    rb_define_method(k, "<<", rb_io_addstr, 1);
}
