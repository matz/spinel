#include <ruby.h>

static VALUE concat(VALUE self, VALUE text, VALUE item) {
    (void)self;
    return rb_str_concat(text, item);
}
void Init_string_concat(void) {
    VALUE mod = rb_define_module("StringConcat");
    rb_define_module_function(mod, "add", concat, 2);
}
