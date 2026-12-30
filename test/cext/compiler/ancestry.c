#include <ruby.h>

static VALUE parent(VALUE self, VALUE klass) { return rb_class_superclass(klass); }
static VALUE ancestors(VALUE self, VALUE klass) { return rb_mod_ancestors(klass); }

void Init_ancestry(void) {
    VALUE m = rb_define_module("Ancestry");
    rb_define_module_function(m, "parent", parent, 1);
    rb_define_module_function(m, "ancestors", ancestors, 1);
}
