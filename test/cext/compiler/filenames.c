#include <ruby.h>

static VALUE filename(VALUE self) {
    (void)self;
    return rb_str_new_cstr(__FILE__);
}
void Init_filenames(void) {
    VALUE mod = rb_define_module("Filenames");
    rb_define_const(mod, "SOURCE", rb_str_new_cstr(__FILE__));
    rb_define_singleton_method(mod, "source", filename, 0);
}
