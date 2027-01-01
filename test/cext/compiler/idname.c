#include <ruby.h>

static VALUE unknown(VALUE self) {
    return rb_id2name((ID)0x7fffffff) == NULL ? Qtrue : Qfalse;
}

static VALUE known(VALUE self, VALUE sym) {
    const char *name = rb_id2name(SYM2ID(sym));
    return name ? rb_str_new_cstr(name) : Qnil;
}

void Init_idname(void) {
    VALUE mod = rb_define_module("CextIdName");
    rb_define_const(mod, "UNKNOWN", INT2FIX(rb_id2name((ID)0x7fffffff) == NULL));
    rb_define_module_function(mod, "unknown", unknown, 0);
    rb_define_module_function(mod, "known", known, 1);
}
