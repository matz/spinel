#include <ruby.h>

static VALUE set_default(VALUE self, VALUE hash, VALUE value) {
    return rb_hash_set_ifnone(hash, value);
}
static VALUE set_macro(VALUE self, VALUE hash, VALUE value) {
    return RHASH_SET_IFNONE(hash, value);
}
void Init_ifnone(void) {
    VALUE m = rb_define_module("HashDefault");
    rb_define_module_function(m, "set", set_default, 2);
    rb_define_module_function(m, "macro", set_macro, 2);
}
