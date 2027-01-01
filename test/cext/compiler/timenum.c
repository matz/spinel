#include <ruby.h>

static VALUE build(VALUE self, VALUE seconds, VALUE offset) {
    return rb_time_num_new(seconds, offset);
}
void Init_timenum(void) {
    rb_define_module_function(rb_define_module("TimeNum"), "build", build, 2);
}
