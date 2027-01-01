#include <ruby.h>

static VALUE deep(VALUE self, VALUE obj, VALUE n) {
    if (NUM2INT(n) == 0) return rb_funcall(obj, rb_intern("leave"), 0);
    return rb_funcall(obj, rb_intern("again"), 1, INT2NUM(NUM2INT(n) - 1));
}

static VALUE caught(VALUE self, VALUE arg) {
    int state = 0;
    VALUE result = rb_protect(rb_yield, arg, &state);
    if (!state) return result;
    VALUE error = rb_errinfo();
    rb_set_errinfo(Qnil);
    return rb_funcall(error, rb_intern("message"), 0);
}

static VALUE pass(VALUE self, VALUE arg) { return rb_yield(arg); }

void Init_callbacks(void) {
    VALUE m = rb_define_module("Callbacks");
    rb_define_module_function(m, "deep", deep, 2);
    rb_define_module_function(m, "pass", pass, 1);
    rb_define_module_function(m, "caught", caught, 1);
}
