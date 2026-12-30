#include <ruby.h>

#include <ruby/encoding.h>

static VALUE check(VALUE self, VALUE text) {
    (void)self;
    const char *s = StringValueCStr(text);
    return rb_ary_new_from_args(3, INT2FIX(rb_enc_symname_p(s, rb_utf8_encoding())),
                                INT2FIX(rb_enc_symname_p(s, rb_ascii8bit_encoding())),
                                INT2FIX(rb_enc_symname_p(s, rb_usascii_encoding())));
}

void Init_symcheck(void) {
    rb_define_module_function(rb_define_module("SymCheck"), "check", check, 1);
}
