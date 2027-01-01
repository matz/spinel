#include <ruby.h>

#include <ruby/encoding.h>

void Init_initenc(void) {
    VALUE mod = rb_define_module("InitEnc");
    rb_encoding *utf8 = rb_utf8_encoding();
    int binary = rb_enc_find_index("binary");
    rb_define_const(mod, "TEXT", rb_enc_str_new("pr\xc3\xa9", 4, utf8));
    rb_define_const(mod, "BYTES", rb_enc_str_new("x\0\xff", 3, rb_enc_from_index(binary)));
    rb_define_const(mod, "MATCH", rb_enc_to_index(utf8) == rb_enc_find_index("UTF-8") &&
                    rb_enc_from_index(binary) == rb_ascii8bit_encoding() &&
                    rb_enc_from_index(rb_usascii_encindex()) == rb_usascii_encoding() ? Qtrue : Qfalse);
}
