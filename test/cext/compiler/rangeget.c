#include <ruby.h>

static VALUE fields(VALUE self, VALUE range) {
    return rb_ary_new_from_args(3, RSTRUCT_GET(range, 0), RSTRUCT_GET(range, 1), RSTRUCT_GET(range, 2));
}

static VALUE field(VALUE self, VALUE range, VALUE offset) {
    return RSTRUCT_GET(range, NUM2INT(offset));
}

void Init_rangeget(void) {
    VALUE mod = rb_define_module("RangeGet");
    rb_define_module_function(mod, "field", field, 2);
    rb_define_module_function(mod, "fields", fields, 1);
}
