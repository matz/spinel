#include <ruby.h>

static VALUE name_of(VALUE self, VALUE klass) {
    return rb_mod_name(klass);
}
void Init_modname(void) {
    VALUE m = rb_define_module("ModuleNames");
    rb_define_module_function(m, "of", name_of, 1);
}
