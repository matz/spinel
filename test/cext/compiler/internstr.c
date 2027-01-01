#include <ruby.h>

static VALUE intern(VALUE self, VALUE text) {
    return rb_str_to_interned_str(text);
}

static VALUE same(VALUE self, VALUE left, VALUE right) {
    VALUE a = rb_str_to_interned_str(left);
    VALUE b = rb_str_to_interned_str(right);
    return a == b ? Qtrue : Qfalse;
}

void Init_internstr(void) {
    VALUE m = rb_define_module("InternStr");
    rb_define_module_function(m, "intern", intern, 1);
    rb_define_module_function(m, "same", same, 2);
}
