#include <ruby.h>

void Init_opened_consts(void) {
    VALUE mod = rb_define_module("Opened");
    VALUE inner = rb_define_module_under(mod, "Inner");
    rb_define_class_under(mod, "Error", rb_eStandardError);
    rb_define_const(mod, "LIMIT", INT2FIX(3));
    rb_define_const(inner, "DEPTH", INT2FIX(2));
}
