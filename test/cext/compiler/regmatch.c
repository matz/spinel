#include <ruby.h>

static VALUE match(VALUE self, VALUE re, VALUE text) {
    return rb_reg_match(re, text);
}

void Init_regmatch(void) {
    VALUE m = rb_define_module("RegMatch");
    rb_define_module_function(m, "match", match, 2);
    rb_define_module_function(m, "search", match, 2);
}
