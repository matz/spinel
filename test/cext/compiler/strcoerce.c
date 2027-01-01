#include <ruby.h>

static VALUE convert(VALUE self, VALUE v) { return rb_String(v); }
static VALUE implicit(VALUE self, VALUE v) { return rb_str_to_str(v); }
void Init_strcoerce(void) {
    VALUE m = rb_define_module("StrCoerce");
    rb_define_module_function(m, "convert", convert, 1);
    rb_define_module_function(m, "implicit", implicit, 1);
}
