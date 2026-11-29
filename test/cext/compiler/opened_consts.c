#include <ruby.h>

void Init_opened_consts(void) {
    VALUE mod = rb_define_module("Opened");
    VALUE inner = rb_define_module_under(mod, "Inner");
    rb_define_class_under(mod, "Error", rb_eStandardError);
    rb_define_const(mod, "LIMIT", INT2FIX(3));
    rb_define_const(inner, "DEPTH", INT2FIX(2));
    VALUE parent = rb_define_class_under(mod, "Parent", rb_cObject);
    rb_define_const(parent, "WIDTH", INT2FIX(7));
    rb_define_class_under(mod, "Child", parent);
    VALUE mixin = rb_define_module_under(mod, "Mixin");
    rb_define_const(mixin, "TONE", INT2FIX(4));
    VALUE holder = rb_define_class_under(mod, "Holder", rb_cObject);
    rb_include_module(holder, mixin);
    VALUE global = rb_define_module("OpenedGlobal");
    rb_define_const(global, "OPENED_TOKEN", INT2FIX(9));
    rb_include_module(rb_cObject, global);
}
