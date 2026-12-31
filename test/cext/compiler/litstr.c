#include <ruby.h>

#include <ruby/encoding.h>

#define TEXT "a\0" "\xc3\xa9"

static VALUE strings(VALUE self) {
    VALUE a = rb_str_new_lit(TEXT);
    VALUE b = rb_utf8_str_new_lit(TEXT);
    VALUE c = rb_enc_str_new_lit(TEXT, rb_ascii8bit_encoding());
    VALUE d = rb_enc_str_new_static(TEXT, rb_strlen_lit(TEXT), rb_utf8_encoding());
    return rb_ary_new_from_args(4, a, b, c, d);
}

void Init_litstr(void) {
    VALUE mod = rb_define_module("LitStr");
    rb_define_const(mod, "SIZE", INT2FIX(rb_strlen_lit(TEXT)));
    rb_define_const(mod, "EMPTY", rb_str_new_lit(""));
    rb_define_module_function(mod, "strings", strings, 0);
}
