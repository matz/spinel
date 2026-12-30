#include <ruby.h>

static VALUE shift(VALUE self, VALUE ary) {
    return rb_ary_shift(ary);
}
static VALUE unshift(VALUE self, VALUE ary, VALUE item) {
    return rb_ary_unshift(ary, item);
}
static VALUE clear(VALUE self, VALUE ary) {
    return rb_ary_clear(ary);
}
void Init_aryends(void) {
    VALUE m = rb_define_module("AryEnds");
    rb_define_module_function(m, "shift", shift, 1);
    rb_define_module_function(m, "unshift", unshift, 2);
    rb_define_module_function(m, "clear", clear, 1);
}
