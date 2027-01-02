#include <ruby.h>

static VALUE clean(VALUE self, VALUE str, VALUE replacement) {
    return rb_str_scrub(str, replacement);
}
void Init_scrub(void) {
    VALUE m = rb_define_module("CleanBytes");
    rb_define_module_function(m, "clean", clean, 2);
}
