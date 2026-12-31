#include <ruby.h>

static VALUE data_p(VALUE self, VALUE v) {
    return rb_type(v) == T_DATA ? Qtrue : Qfalse;
}

void Init_datatypes(void) {
    VALUE mod = rb_define_module("CextDataTypes");
    rb_define_module_function(mod, "data?", data_p, 1);
}
