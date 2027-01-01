#include <ruby.h>

static VALUE format_number(VALUE self, VALUE number) {
    (void)self;
#if HAVE_LONG_LONG
    LONG_LONG n = NUM2LL(number);
    return rb_sprintf("%" PRI_LL_PREFIX "d", n);
#else
    return Qnil;
#endif
}

void Init_longlong(void) {
    VALUE mod = rb_define_module("WideNumbers");
    rb_define_module_function(mod, "format", format_number, 1);
}
