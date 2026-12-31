#include <ruby.h>

static VALUE collect(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) {
    return rb_ary_new_from_args(3, item, data, INT2NUM(argc));
}
static VALUE build(VALUE self, VALUE data) {
    return rb_proc_new(collect, data);
}
void Init_procnew(void) {
    VALUE m = rb_define_module("ProcNew");
    rb_define_module_function(m, "build", build, 1);
}
