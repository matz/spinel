#include <ruby.h>

static VALUE open_text(VALUE self, VALUE path, VALUE mode) {
    return rb_file_open_str(path, StringValueCStr(mode));
}
static VALUE open_bytes(VALUE self, VALUE path) {
    return rb_file_open(StringValueCStr(path), "rb");
}
void Init_fileopen(void) {
    VALUE m = rb_define_module("FileHandles");
    rb_define_module_function(m, "open", open_text, 2);
    rb_define_module_function(m, "bytes", open_bytes, 1);
}
