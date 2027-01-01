#include <ruby.h>

static VALUE export_string(VALUE self, VALUE text) {
    return rb_str_export(text);
}

void Init_strexport(void) {
    VALUE m = rb_define_module("StrExport");
    rb_define_module_function(m, "export", export_string, 1);
}
