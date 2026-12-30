#include <ruby.h>

#include <ruby/encoding.h>

static VALUE strings(VALUE self, VALUE input) {
    (void)self;
    const char *bytes = RSTRING_PTR(input);
    VALUE text = rb_enc_str_new_cstr(bytes, rb_utf8_encoding());
    VALUE binary = rb_enc_str_new_cstr(bytes, rb_ascii8bit_encoding());
    return rb_ary_new_from_args(2, text, binary);
}

void Init_encstr(void) {
    rb_define_module_function(rb_define_module("EncStr"), "strings", strings, 1);
}
