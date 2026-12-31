#include <ruby.h>

static VALUE lengths(VALUE self, VALUE text) {
    return rb_ary_new_from_args(3, rb_str_length(text), LONG2NUM(rb_str_strlen(text)), LONG2NUM(RSTRING_LEN(text)));
}
static VALUE offset(VALUE self, VALUE text, VALUE pos) {
    return LONG2NUM(rb_str_offset(text, NUM2LONG(pos)));
}
void Init_strlength(void) {
    VALUE m = rb_define_module("StrLength");
    rb_define_module_function(m, "lengths", lengths, 1);
    rb_define_module_function(m, "offset", offset, 2);
}
