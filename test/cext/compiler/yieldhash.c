#include <ruby.h>

static VALUE one(VALUE self, VALUE hash) {
    (void)self;
    return rb_yield(hash);
}
static VALUE two(VALUE self, VALUE hash) {
    (void)self;
    return rb_yield_values(2, INT2FIX(1), hash);
}
void Init_yieldhash(void) {
    VALUE m = rb_define_module("YieldHash");
    rb_define_module_function(m, "one", one, 1);
    rb_define_module_function(m, "two", two, 1);
}
