#include <ruby.h>

#include <ruby/io.h>

static VALUE path(VALUE self, VALUE io) {
    return rb_io_path(io);
}

void Init_iopath(void) {
    VALUE mod = rb_define_module("IOPath");
    rb_define_singleton_method(mod, "path", path, 1);
}
