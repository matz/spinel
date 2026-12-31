#include <ruby.h>
#include <ruby/io.h>

static VALUE eof(VALUE self) {
    rb_eof_error();
    return Qnil;
}
static VALUE missing(VALUE self) {
    rb_loaderror("cannot load %s (%d)", "feature", 7);
    return Qnil;
}
static VALUE load_class(VALUE self) { return rb_eLoadError; }
static VALUE cond_a(VALUE self) { return INT2NUM(11); }
static VALUE cond_b(VALUE self) { return INT2NUM(22); }

void Init_errraise(void) {
    VALUE m = rb_define_module("ReadErrors");
    rb_define_module_function(m, "eof", eof, 0);
    rb_define_module_function(m, "missing", missing, 0);
    rb_define_module_function(m, "load_class", load_class, 0);
    if (rb_const_defined(rb_cObject, rb_intern("LoadError")))
        rb_define_module_function(m, "cond_a", cond_a, 0);
    rb_define_module_function(m, "cond_b", cond_b, 0);
}
