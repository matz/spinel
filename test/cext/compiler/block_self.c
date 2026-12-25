#include <ruby.h>

/* Calls its block with 1 and 2: the block runs with its own self. */
static VALUE each_twice(VALUE self) {
    (void)self;
    VALUE a = rb_yield(LONG2FIX(1));
    VALUE b = rb_yield(LONG2FIX(2));
    return rb_ary_new_from_args(2, a, b);
}
void Init_block_self(void) {
    VALUE mod = rb_define_module("CextBlockSelf");
    rb_define_module_function(mod, "each_twice", each_twice, 0);
}
