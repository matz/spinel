#include <ruby.h>

static VALUE define_value(VALUE mod) {
    rb_define_const(mod, "BODY", INT2FIX(1));
    return INT2FIX(2);
}

static VALUE cleanup(VALUE mod) {
    rb_define_const(mod, "CLEANUP", INT2FIX(3));
    return Qnil;
}

static VALUE identity(VALUE value) {
    return value;
}

static VALUE failed(VALUE mod, VALUE error) {
    rb_define_const(mod, "FAILED", Qtrue);
    return Qnil;
}

void Init_initguard(void) {
    VALUE mod = rb_define_module("InitGuard");
    int state = -1;
    VALUE value = rb_protect(define_value, mod, &state);
    if (state) rb_jump_tag(state);
    value = rb_ensure(identity, value, cleanup, mod);
    value = rb_rescue(identity, value, failed, mod);
    value = rb_rescue2(identity, value, failed, mod, rb_eStandardError, (VALUE)0);
    rb_define_const(mod, "RESULT", value);
}
