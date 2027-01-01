#include <ruby.h>

static VALUE copy(VALUE self, VALUE ary) {
    return rb_ary_dup(ary);
}
static VALUE pair(VALUE self, VALUE key, VALUE value) {
    return rb_ary_freeze(rb_assoc_new(key, value));
}
void Init_arycopy(void) {
    VALUE m = rb_define_module("AryCopy");
    rb_define_module_function(m, "copy", copy, 1);
    rb_define_module_function(m, "pair", pair, 2);
}
