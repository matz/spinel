#include <ruby.h>

static VALUE secret(VALUE self, VALUE obj) { (void)self; return rb_funcall(obj, rb_intern("secret"), 0); }
static VALUE guarded(VALUE self, VALUE obj, VALUE n) { (void)self; return rb_funcall(obj, rb_intern("guarded"), 1, n); }
static VALUE open_one(VALUE self, VALUE obj) { (void)self; return rb_funcall(obj, rb_intern("open_one"), 0); }

void Init_private_sends(void) {
    VALUE mod = rb_define_module("PrivateSends");
    rb_define_module_function(mod, "secret", secret, 1);
    rb_define_module_function(mod, "guarded", guarded, 2);
    rb_define_module_function(mod, "open_one", open_one, 1);
}
