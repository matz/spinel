#include <ruby.h>

static VALUE show(VALUE self, VALUE value) {
    (void)self;
    rb_p(value);
    return Qnil;
}

/* rb_p leaves the roots of the frames below as they were */
static VALUE repeat(VALUE self, VALUE n) {
    (void)self;
    for (int i = 0; i < NUM2INT(n); i++) rb_p(INT2FIX(i));
    for (int i = 0; i < 4000; i++) rb_str_new_cstr("churn churn churn");
    return Qnil;
}

void Init_kernel_p(void) {
    VALUE mod = rb_define_module("KernelP");
    rb_define_module_function(mod, "show", show, 1);
    rb_define_module_function(mod, "repeat", repeat, 1);
}
