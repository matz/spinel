#include <ruby.h>

static VALUE exchange(VALUE self, VALUE value) {
    VALUE before = rb_gv_get("$bridge_value");
    VALUE now = rb_gv_set("bridge_value", value);
    return rb_ary_new_from_args(3, before, now, rb_gv_get("bridge_" "value"));
}

void Init_cglobals(void) {
    rb_gv_set("$bridge_value", INT2FIX(7));
    rb_define_module_function(rb_define_module("CGlobals"), "exchange", exchange, 1);
}
