#include <ruby.h>

static VALUE shared(VALUE self, VALUE text) {
    return rb_str_new_shared(text);
}
static VALUE slice(VALUE self, VALUE text, VALUE start, VALUE len) {
    return rb_str_subseq(text, NUM2LONG(start), NUM2LONG(len));
}
static VALUE bytes(VALUE self) {
    return rb_str_new_static("a\0bcd", 3);
}
void Init_strcopy(void) {
    VALUE m = rb_define_module("StrCopy");
    rb_define_module_function(m, "shared", shared, 1);
    rb_define_module_function(m, "slice", slice, 3);
    rb_define_module_function(m, "bytes", bytes, 0);
    rb_define_const(m, "LABEL", rb_str_freeze(rb_str_new_static("static bytes", 6)));
}
