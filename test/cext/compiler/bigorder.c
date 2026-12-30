#include <ruby.h>

static VALUE compare(VALUE self, VALUE left, VALUE right) {
    (void)self;
    return rb_big_cmp(left, right);
}

void Init_bigorder(void) {
    rb_define_module_function(rb_define_module("BigOrder"), "compare", compare, 2);
}
