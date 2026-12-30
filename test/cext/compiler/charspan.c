#include <ruby.h>

#include <ruby/encoding.h>

static VALUE put(VALUE self, VALUE code) {
    char out[8];
    int n = rb_enc_mbcput((OnigCodePoint)NUM2UINT(code), out, rb_utf8_encoding());
    if (n < 0) return INT2NUM(n);
    return rb_utf8_str_new(out, n);
}

static VALUE widths(VALUE self, VALUE code) {
    char out[8];
    unsigned int c = NUM2UINT(code);
    int utf = rb_enc_mbcput(c, out, rb_utf8_encoding());
    int binary = rb_enc_mbcput(c, out, rb_ascii8bit_encoding());
    int ascii = rb_enc_mbcput(c, out, rb_usascii_encoding());
    return rb_ary_new_from_args(3, INT2NUM(utf), INT2NUM(binary), INT2NUM(ascii));
}

static VALUE count(VALUE self, VALUE str) {
    const char *p = RSTRING_PTR(str), *end = p + RSTRING_LEN(str);
    return rb_ary_new_from_args(3, LONG2NUM(rb_enc_strlen(p, end, rb_utf8_encoding())),
                                LONG2NUM(rb_enc_strlen(p, end, rb_ascii8bit_encoding())),
                                LONG2NUM(rb_enc_strlen(p, end, rb_usascii_encoding())));
}

void Init_charspan(void) {
    VALUE m = rb_define_module("CharSpan");
    rb_define_module_function(m, "widths", widths, 1);
    rb_define_module_function(m, "put", put, 1);
    rb_define_module_function(m, "count", count, 1);
}
