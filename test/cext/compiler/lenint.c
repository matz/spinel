#include <ruby.h>

static VALUE lengths(VALUE self, VALUE str, VALUE ary) {
    return rb_ary_new_from_args(3, INT2NUM(RSTRING_LENINT(str)),
                                INT2NUM(RARRAY_LENINT(ary)), LONG2NUM(rb_array_len(ary)));
}

static VALUE narrow(VALUE self, VALUE number) {
    return INT2NUM(rb_long2int(NUM2LONG(number)));
}

void Init_lenint(void) {
    VALUE mod = rb_define_module("LenInt");
    rb_define_module_function(mod, "lengths", lengths, 2);
    rb_define_module_function(mod, "narrow", narrow, 1);
}
