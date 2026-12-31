#include <ruby.h>

static VALUE compare(VALUE self, VALUE a, VALUE b) {
    return INT2NUM(rb_str_cmp(a, b));
}
static VALUE equal(VALUE self, VALUE a, VALUE b) {
    return rb_str_equal(a, b);
}
void Init_strcmp(void) {
    VALUE m = rb_define_module("StringCmp");
    rb_define_module_function(m, "compare", compare, 2);
    rb_define_module_function(m, "equal", equal, 2);
}
