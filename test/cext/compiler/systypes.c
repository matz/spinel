#include <ruby.h>

static VALUE roundtrip(VALUE self, VALUE v) {
    return rb_ary_new_from_args(8, PIDT2NUM(NUM2PIDT(v)), UIDT2NUM(NUM2UIDT(v)),
        GIDT2NUM(NUM2GIDT(v)), MODET2NUM(NUM2MODET(v)), TIMET2NUM(NUM2TIMET(v)),
        OFFT2NUM(NUM2OFFT(v)), SSIZET2NUM(NUM2SSIZET(v)), DEVT2NUM(NUM2DEVT(v)));
}
static VALUE offset(VALUE self, VALUE v) { return OFFT2NUM(NUM2OFFT(v)); }
void Init_systypes(void) {
    VALUE m = rb_define_module("SysTypes");
    rb_define_module_function(m, "roundtrip", roundtrip, 1);
    rb_define_module_function(m, "offset", offset, 1);
}
