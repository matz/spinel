#include <ruby.h>

static VALUE emit_warning(VALUE self, VALUE text) {
    rb_warn("value %s", StringValueCStr(text));
    return Qtrue;
}

void Init_warnio(void) {
    VALUE m = rb_define_module("WarnIO");
    rb_define_module_function(m, "emit", emit_warning, 1);
}
