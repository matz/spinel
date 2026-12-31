#include <ruby.h>

#include <ruby/encoding.h>

static VALUE defaults(VALUE self) {
    return rb_ary_new_from_args(6,
        rb_enc_default_external(), rb_enc_default_internal(),
        rb_enc_from_encoding(rb_default_external_encoding()),
        rb_enc_from_encoding(rb_default_internal_encoding()),
        rb_enc_from_encoding(rb_filesystem_encoding()),
        rb_enc_from_encoding(rb_locale_encoding()));
}
void Init_encdefault(void) {
    rb_define_module_function(rb_define_module("DefaultEncodings"), "values", defaults, 0);
}
