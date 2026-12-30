#include <ruby.h>

static VALUE join(VALUE self, VALUE list, VALUE sep) {
    return rb_ary_join(list, sep);
}
static VALUE text(VALUE self, VALUE list) {
    return rb_ary_to_s(list);
}
void Init_arytext(void) {
    VALUE m = rb_define_module("AryText");
    rb_define_module_function(m, "join", join, 2);
    rb_define_module_function(m, "text", text, 1);
}
