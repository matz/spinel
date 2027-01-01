#include <ruby.h>

#include <ruby/encoding.h>

static VALUE convert(VALUE self, VALUE text, VALUE source, VALUE target) {
    rb_encoding *from = NIL_P(source) ? NULL : rb_enc_from_index(NUM2INT(source));
    rb_encoding *to = NIL_P(target) ? NULL : rb_enc_from_index(NUM2INT(target));
    return rb_str_conv_enc(text, from, to);
}

static VALUE export_string(VALUE self, VALUE text, VALUE target) {
    return rb_str_export_to_enc(text, rb_enc_from_index(NUM2INT(target)));
}

void Init_convenc(void) {
    VALUE m = rb_define_module("ConvEnc");
    rb_define_module_function(m, "convert", convert, 3);
    rb_define_module_function(m, "export", export_string, 2);
}
