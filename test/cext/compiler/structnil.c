#include <ruby.h>

static VALUE pair;

static VALUE blank(VALUE self) {
    return rb_struct_alloc_noinit(pair);
}

void Init_structnil(void) {
    VALUE m = rb_define_module("StructNil");
    pair = rb_struct_define(NULL, "key", "value", NULL);
    rb_define_const(m, "Pair", pair);
    rb_define_module_function(m, "blank", blank, 0);
}
