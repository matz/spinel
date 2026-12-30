#include <ruby.h>

static VALUE path(VALUE self, VALUE v) { return rb_get_path(v); }
static VALUE convert(VALUE self, VALUE v) { FilePathValue(v); return v; }

void Init_getpath(void) {
    VALUE m = rb_define_module("GetPath");
    rb_define_module_function(m, "path", path, 1);
    rb_define_module_function(m, "convert", convert, 1);
}
