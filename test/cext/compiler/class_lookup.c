#include <ruby.h>

/* a class C finds by a name: one the program hands it, and one only C spells */
static VALUE by_path(VALUE self, VALUE name) { (void)self; return rb_path2class(StringValueCStr(name)); }
static VALUE spelled(VALUE self) { (void)self; return rb_path2class("Spelled"); }
void Init_class_lookup(void) {
    VALUE m = rb_define_module("ClassLookup");
    rb_define_singleton_method(m, "by_path", by_path, 1);
    rb_define_singleton_method(m, "spelled", spelled, 0);
}
