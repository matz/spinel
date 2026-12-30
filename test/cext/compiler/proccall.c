#include <ruby.h>

static VALUE invoke(VALUE self, VALUE proc, VALUE args) {
    return rb_proc_call(proc, args);
}

void Init_proccall(void) {
    VALUE m = rb_define_module("ProcCall");
    rb_define_module_function(m, "invoke", invoke, 2);
}
