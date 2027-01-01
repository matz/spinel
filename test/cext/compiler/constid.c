#include <ruby.h>

void Init_constid(void) {
    VALUE mod = rb_define_module("ConstId");
    VALUE text = rb_str_new_cstr("shared");
    ID name = rb_intern("TEXT");
    rb_const_set(mod, name, text);
    rb_define_const(mod, "SAME", text);
    rb_const_set(mod, rb_intern("PRESENT"), rb_const_defined(mod, name) ? Qtrue : Qfalse);
}
