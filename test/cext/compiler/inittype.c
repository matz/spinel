#include <ruby.h>

void Init_inittype(void) {
    VALUE mod = rb_define_module("InitType");
    VALUE klass = rb_define_class_under(mod, "Box", rb_cObject);
    VALUE str = rb_str_new_cstr("text");
    if (TYPE(mod) == T_MODULE && rb_type(klass) == T_CLASS && TYPE(rb_cHash) == T_CLASS)
        rb_define_const(mod, "KINDS", Qtrue);
    if (TYPE(str) == T_STRING && TYPE(INT2FIX(-5)) == T_FIXNUM && TYPE(ID2SYM(rb_intern("key"))) == T_SYMBOL)
        rb_define_const(mod, "VALUES", Qtrue);
    if (TYPE(Qtrue) == T_TRUE && TYPE(Qfalse) == T_FALSE && TYPE(Qnil) == T_NIL)
        rb_define_const(mod, "FLAGS", Qtrue);
}
