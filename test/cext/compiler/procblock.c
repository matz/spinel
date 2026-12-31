#include <ruby.h>

static VALUE invoke(int argc, VALUE *argv, VALUE self) {
    if (argc < 2) rb_raise(rb_eArgError, "expected Proc and block");
    return rb_proc_call_with_block(argv[0], argc - 2, argv + 1, argv[argc - 1]);
}

void Init_procblock(void) {
    VALUE mod = rb_define_module("ProcBlock");
    rb_define_module_function(mod, "invoke", invoke, -1);
}
