#include <ruby.h>

static VALUE build(int argc, VALUE *argv, VALUE self) {
    return rb_make_exception(argc, argv);
}

void Init_makeexc(void) {
    VALUE mod = rb_define_module("MakeException");
    rb_define_module_function(mod, "build", build, -1);
}
