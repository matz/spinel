#include <ruby.h>

static VALUE is_module(VALUE self, VALUE object) {
    (void)self;
    return RB_TYPE_P(object, T_MODULE) ? Qtrue : Qfalse;
}
void Init_modtype(void) {
    VALUE m = rb_define_module("ModType");
    rb_define_module_function(m, "module?", is_module, 1);
}
