#include <ruby.h>

static VALUE print_values(int argc, VALUE *argv, VALUE self) {
    if (!argc) rb_raise(rb_eArgError, "expected a writer");
    return rb_io_print(argc - 1, argv + 1, argv[0]);
}

void Init_ioprint(void) {
    VALUE m = rb_define_module("PrintValues");
    rb_define_module_function(m, "send_to", print_values, -1);
    VALUE k = rb_define_class("PrintSink", rb_cObject);
    rb_define_method(k, "print", rb_io_print, -1);
}
