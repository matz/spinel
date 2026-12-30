#include <ruby.h>

static VALUE resize(VALUE self, VALUE ary, VALUE size) {
    return rb_ary_resize(ary, NUM2LONG(size));
}
static VALUE delete_at(VALUE self, VALUE ary, VALUE index) {
    return rb_ary_delete_at(ary, NUM2LONG(index));
}
void Init_arysize(void) {
    VALUE m = rb_define_module("ArySize");
    rb_define_module_function(m, "resize", resize, 2);
    rb_define_module_function(m, "delete_at", delete_at, 2);
}
