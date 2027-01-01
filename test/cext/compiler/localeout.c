#include <ruby.h>

static VALUE locale(VALUE self, VALUE text) {
    return rb_str_export_locale(text);
}

static VALUE path(VALUE self, VALUE text) {
    return rb_str_encode_ospath(text);
}

void Init_localeout(void) {
    VALUE m = rb_define_module("LocaleOut");
    rb_define_module_function(m, "locale", locale, 1);
    rb_define_module_function(m, "path", path, 1);
}
