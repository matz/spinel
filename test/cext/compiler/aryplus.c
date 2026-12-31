#include <ruby.h>

static VALUE plus(VALUE self, VALUE a, VALUE b) {
    return rb_ary_plus(a, b);
}
static VALUE concat(VALUE self, VALUE a, VALUE b) {
    return rb_ary_concat(a, b);
}
static VALUE replace(VALUE self, VALUE a, VALUE b) {
    return rb_ary_replace(a, b);
}
void Init_aryplus(void) {
    VALUE m = rb_define_module("AryPlus");
    rb_define_module_function(m, "plus", plus, 2);
    rb_define_module_function(m, "concat", concat, 2);
    rb_define_module_function(m, "replace", replace, 2);
}
