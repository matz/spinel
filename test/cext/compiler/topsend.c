#include <ruby.h>

static VALUE by_symbol(VALUE self, VALUE receiver, VALUE name) {
    (void)self;
    return rb_funcall(receiver, SYM2ID(name), 0);
}
static VALUE with_argument(VALUE self, VALUE receiver, VALUE name, VALUE value) {
    (void)self;
    return rb_funcall(receiver, SYM2ID(name), 1, value);
}
static VALUE literal(VALUE self, VALUE receiver, VALUE value) {
    (void)self;
    return rb_funcall(receiver, rb_intern("twice"), 1, value);
}
static VALUE item(RB_BLOCK_CALL_FUNC_ARGLIST(value, data)) {
    (void)data;
    return value;
}
static VALUE with_block(VALUE self, VALUE receiver, VALUE name) {
    (void)self;
    return rb_block_call(receiver, SYM2ID(name), 0, NULL, item, Qnil);
}
void Init_topsend(void) {
    VALUE mod = rb_define_module("TopSend");
    rb_define_module_function(mod, "by_symbol", by_symbol, 2);
    rb_define_module_function(mod, "with_argument", with_argument, 3);
    rb_define_module_function(mod, "literal", literal, 2);
    rb_define_module_function(mod, "with_block", with_block, 2);
}
