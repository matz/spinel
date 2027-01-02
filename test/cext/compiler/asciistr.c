#include <ruby.h>

#include <ruby/encoding.h>

static VALUE describe(VALUE s) {
    return rb_ary_new_from_args(3, s, rb_str_new_cstr(rb_enc_name(rb_enc_get(s))),
                                INT2FIX(rb_enc_get_index(s)));
}
static VALUE make(VALUE self) {
    (void)self;
    VALUE out = rb_ary_new();
    rb_ary_push(out, describe(rb_usascii_str_new("a\0b", 3)));
    rb_ary_push(out, describe(rb_usascii_str_new_cstr("abc")));
    rb_ary_push(out, describe(rb_usascii_str_new_static("xyz", 3)));
    rb_ary_push(out, describe(rb_usascii_str_new2("")));
    rb_ary_push(out, describe(rb_usascii_str_new("\xff", 1)));
    rb_encoding *enc = rb_usascii_encoding();
    VALUE text = rb_enc_str_new("text", 4, enc);
    rb_ary_push(out, describe(text));
    rb_ary_push(out, describe(rb_str_new_frozen(text)));
    rb_ary_push(out, describe(rb_enc_interned_str_cstr("name", enc)));
    rb_ary_push(out, describe(rb_enc_associate(rb_str_new_cstr("bin"), enc)));
    return out;
}
void Init_asciistr(void) {
    VALUE m = rb_define_module("AsciiStr");
    rb_define_module_function(m, "make", make, 0);
}
