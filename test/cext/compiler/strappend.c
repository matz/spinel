#include <ruby.h>

static VALUE append(VALUE self, VALUE dst, VALUE src) {
    return rb_str_append(dst, src);
}
static VALUE buffer(VALUE self, VALUE dst, VALUE src) {
    return rb_str_buf_append(dst, src);
}
void Init_strappend(void) {
    VALUE m = rb_define_module("StrAppend");
    rb_define_module_function(m, "append", append, 2);
    rb_define_module_function(m, "buffer", buffer, 2);
}
