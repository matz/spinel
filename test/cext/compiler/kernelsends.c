#include <ruby.h>

static VALUE convert(VALUE self, VALUE receiver, VALUE value) {
    (void)self;
    return rb_funcall(receiver, rb_intern("Integer"), 1, value);
}

static VALUE render(VALUE self, VALUE receiver, VALUE format, VALUE value) {
    (void)self;
    return rb_funcall(receiver, rb_intern("format"), 2, format, value);
}

static VALUE echo(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) {
    return item;
}

static VALUE with_block(VALUE self, VALUE receiver, VALUE value) {
    (void)self;
    return rb_block_call(receiver, rb_intern("Integer"), 1, &value, echo, Qnil);
}

void Init_kernelsends(void) {
    VALUE m = rb_define_module("KernelSends");
    rb_define_module_function(m, "convert", convert, 2);
    rb_define_module_function(m, "with_block", with_block, 2);
    rb_define_module_function(m, "render", render, 3);
}
