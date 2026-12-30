#include <ruby.h>
#include <ruby/encoding.h>

static VALUE strings(VALUE self) {
    const char *bytes = "a\0b";
    const char *text = "caf\xc3\xa9";
    return rb_ary_new_from_args(8,
        rb_external_str_new(bytes, 3), rb_external_str_new_cstr(text),
        rb_locale_str_new(bytes, 3), rb_locale_str_new_cstr(text),
        rb_filesystem_str_new(bytes, 3), rb_filesystem_str_new_cstr(text),
        rb_external_str_new_with_enc(text, 5, rb_usascii_encoding()),
        rb_external_str_new_with_enc(bytes, 3, rb_usascii_encoding()));
}
static VALUE c_encoding(VALUE self, VALUE str) {
    return rb_ary_new_from_args(2, rb_str_new_cstr(rb_enc_name(rb_enc_get(str))), INT2FIX(rb_enc_get_index(str)));
}
void Init_extstr(void) {
    VALUE mod = rb_define_module("ExtStr");
    rb_define_module_function(mod, "strings", strings, 0);
    rb_define_module_function(mod, "c_encoding", c_encoding, 1);
}
