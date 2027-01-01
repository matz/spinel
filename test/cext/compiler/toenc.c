#include <ruby.h>

#include <ruby/encoding.h>

static VALUE convert(VALUE self, VALUE value) {
    (void)self;
    return rb_enc_from_encoding(rb_to_encoding(value));
}
static VALUE indexed(VALUE self, VALUE value) {
    (void)self;
    int index = rb_to_encoding_index(value);
    return index < 0 ? Qnil : rb_enc_from_encoding(rb_enc_from_index(index));
}
void Init_toenc(void) {
    VALUE m = rb_define_module("ToEnc");
    rb_define_module_function(m, "convert", convert, 1);
    rb_define_module_function(m, "indexed", indexed, 1);
}
