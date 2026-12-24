/* msgpack keeps the encoding indexes it compares Strings by, asked in Init. */
#include <ruby.h>
#include <ruby/encoding.h>

static int utf8, usascii, ascii8bit;

static VALUE indexes(VALUE self) {
    return rb_ary_new_from_args(3, INT2FIX(utf8), INT2FIX(usascii), INT2FIX(ascii8bit));
}

void Init_encoding_indexes(void) {
    utf8 = rb_utf8_encindex();
    usascii = rb_usascii_encindex();
    ascii8bit = rb_ascii8bit_encindex();
    rb_define_module_function(rb_define_module("EncodingIndexes"), "indexes", indexes, 0);
}
