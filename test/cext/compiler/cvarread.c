#include <ruby.h>

static VALUE read_var(VALUE self, VALUE klass, VALUE name) {
    return rb_cvar_get(klass, SYM2ID(name));
}
static VALUE defined_var(VALUE self, VALUE klass, VALUE name) {
    return rb_cvar_defined(klass, SYM2ID(name));
}
static VALUE count(VALUE self, VALUE klass) {
    return rb_cv_get(klass, "@@count");
}
static VALUE named(VALUE self, VALUE klass) {
    ID id = rb_intern2("@@counts", 7);
    if (!RTEST(rb_cvar_defined(klass, id))) return Qnil;
    return rb_cvar_get(klass, rb_intern("@@count"));
}
void Init_cvarread(void) {
    VALUE m = rb_define_module("ReadVars");
    rb_define_module_function(m, "get", read_var, 2);
    rb_define_module_function(m, "known", defined_var, 2);
    rb_define_module_function(m, "count", count, 1);
    rb_define_module_function(m, "named", named, 1);
}
