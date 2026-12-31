#include <ruby.h>

static VALUE binary(VALUE self, VALUE io) { return rb_io_binmode(io); }
static VALUE raw(VALUE self, VALUE io) { return rb_io_ascii8bit_binmode(io); }

void Init_iomode(void) {
    VALUE m = rb_define_module("StreamMode");
    rb_define_module_function(m, "binary", binary, 1);
    rb_define_module_function(m, "raw", raw, 1);
}
