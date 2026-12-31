#include <ruby.h>

static VALUE as_array(VALUE self, VALUE value) {
    return rb_check_array_type(value);
}
static VALUE as_hash(VALUE self, VALUE value) {
    return rb_check_hash_type(value);
}
void Init_arycheck(void) {
    VALUE m = rb_define_module("AryCheck");
    rb_define_module_function(m, "as_array", as_array, 1);
    rb_define_module_function(m, "as_hash", as_hash, 1);
}
