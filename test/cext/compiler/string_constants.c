#include <ruby.h>
#include <ruby/encoding.h>

void Init_string_constants(void) {
    VALUE m = rb_define_module("CextStringConstants");
    rb_define_const(m, "PREFIX", rb_utf8_str_new_cstr("xn--"));
    rb_define_const(m, "ACCENTED", rb_utf8_str_new("caf\xc3\xa9!", 5));
    rb_define_const(m, "BYTES", rb_str_new_cstr("raw"));
}
