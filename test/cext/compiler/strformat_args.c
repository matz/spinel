#include <ruby.h>

static VALUE format_values(int argc, VALUE *argv, VALUE self) {
    if (!argc) rb_raise(rb_eArgError, "missing format");
    return rb_str_format(argc - 1, argv + 1, argv[0]);
}

void Init_strformat_args(void) {
    VALUE m = rb_define_module("FormatValues");
    rb_define_module_function(m, "render", format_values, -1);
}
