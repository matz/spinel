/* msgpack keeps the encoding indexes it compares Strings by, asked in Init. */
#include <ruby.h>
#include <ruby/encoding.h>

static int utf8, usascii, ascii8bit;

static VALUE indexes(VALUE self) {
    return rb_ary_new_from_args(3, INT2FIX(utf8), INT2FIX(usascii), INT2FIX(ascii8bit));
}

static VALUE compatible(VALUE self, VALUE a, VALUE b) {
    (void)self;
    return rb_enc_from_encoding(rb_enc_compatible(a, b));
}
static VALUE check(VALUE self, VALUE a, VALUE b) {
    (void)self;
    return rb_enc_from_encoding(rb_enc_check(a, b));
}

void Init_encoding_indexes(void) {
    utf8 = rb_utf8_encindex();
    usascii = rb_usascii_encindex();
    ascii8bit = rb_ascii8bit_encindex();
    VALUE m = rb_define_module("EncodingIndexes");
    rb_define_module_function(m, "indexes", indexes, 0);
    rb_define_module_function(m, "compatible", compatible, 2);
    rb_define_module_function(m, "check", check, 2);
}
