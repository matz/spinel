#include <ruby.h>

static VALUE arity(VALUE self, VALUE given, VALUE min, VALUE max) {
    rb_check_arity(NUM2INT(given), NUM2INT(min), NUM2INT(max));
    return Qtrue;
}
static VALUE require_block(VALUE self) {
    rb_need_block();
    return rb_yield(INT2FIX(5));
}

void Init_argcheck(void) {
    VALUE m = rb_define_module("ArgCheck");
    rb_define_module_function(m, "arity", arity, 3);
    rb_define_module_function(m, "require_block", require_block, 0);
}
