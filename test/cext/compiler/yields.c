#include <ruby.h>

static VALUE splat(VALUE self, VALUE list) {
    return rb_yield_splat(list);
}
static VALUE forward(VALUE self, VALUE receiver) {
    return rb_block_call(receiver, rb_intern("each"), 0, NULL, rb_yield_block, Qnil);
}
void Init_yields(void) {
    VALUE m = rb_define_module("Yields");
    rb_define_module_function(m, "splat", splat, 1);
    rb_define_module_function(m, "forward", forward, 1);
}
