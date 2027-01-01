#include <ruby.h>

RUBY_EXTERN int sample_number;

static VALUE number(VALUE self) {
    return INT2NUM(sample_number);
}

void Init_initvm(void) {
    InitVM(initvm);
}

int sample_number = 7;

void InitVM_initvm(void) {
    VALUE mod = rb_define_module("SplitInit");
    rb_define_module_function(mod, "number", number, 0);
}
