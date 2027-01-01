#include <ruby.h>

static VALUE frames(VALUE self) {
    return rb_make_backtrace();
}

void Init_makebt(void) {
    VALUE mod = rb_define_module("TraceFrames");
    rb_define_module_function(mod, "frames", frames, 0);
}
