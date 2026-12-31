#include <ruby.h>

static VALUE repeat(VALUE self, VALUE text, VALUE count) {
    return rb_str_times(text, count);
}
static VALUE split(VALUE self, VALUE text, VALUE sep) {
    return rb_str_split(text, StringValueCStr(sep));
}
void Init_strtimes(void) {
    VALUE m = rb_define_module("StrParts");
    rb_define_module_function(m, "repeat", repeat, 2);
    rb_define_module_function(m, "split", split, 2);
}
