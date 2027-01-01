#include <ruby.h>

static VALUE convert(VALUE self, VALUE value) {
    return rb_ary_to_ary(value);
}
static VALUE once(VALUE self, VALUE list) {
    int index = 0;
    VALUE array = rb_ary_to_ary(rb_ary_entry(list, index++));
    return rb_ary_new3(2, array, INT2FIX(index));
}
void Init_toary(void) {
    VALUE m = rb_define_module("ArrayConvert");
    rb_define_module_function(m, "convert", convert, 1);
    rb_define_module_function(m, "once", once, 1);
}
