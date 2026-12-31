#include <ruby.h>

#include <ruby/encoding.h>

static rb_encoding *encoding(VALUE binary) {
    return RTEST(binary) ? rb_ascii8bit_encoding() : rb_utf8_encoding();
}
static VALUE format_text(VALUE self, VALUE binary) {
    return rb_enc_sprintf(encoding(binary), "caf\xc3\xa9 %d%c%s", 2, 0, "three");
}
static VALUE fail(VALUE self, VALUE binary) {
    rb_enc_raise(encoding(binary), rb_eArgError, "caf\xc3\xa9 %d%c%s", 2, 0, "three");
}
void Init_encraise(void) {
    VALUE m = rb_define_module("EncodedText");
    rb_define_module_function(m, "text", format_text, 1);
    rb_define_module_function(m, "fail", fail, 1);
}
