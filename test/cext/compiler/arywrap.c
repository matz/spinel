#include <ruby.h>

static VALUE as_array(VALUE self, VALUE v) { return rb_Array(v); }
static VALUE as_hash(VALUE self, VALUE v) { return rb_Hash(v); }

void Init_arywrap(void) {
    VALUE m = rb_define_module("AryWrap");
    rb_define_module_function(m, "as_array", as_array, 1);
    rb_define_module_function(m, "as_hash", as_hash, 1);
}
