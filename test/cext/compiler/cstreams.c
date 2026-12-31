#include <ruby.h>

static VALUE streams(VALUE self) {
    return rb_ary_new_from_args(3, rb_stdin, rb_stdout, rb_stderr);
}

void Init_cstreams(void) {
    VALUE m = rb_define_module("CStreams");
    rb_define_module_function(m, "streams", streams, 0);
}
