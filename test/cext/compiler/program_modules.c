#include <ruby.h>

static VALUE own(VALUE self) { return rb_str_new_cstr(rb_class2name(self)); }
static VALUE of_instance(VALUE self) { return rb_str_new_cstr(rb_obj_classname(self)); }

void Init_program_modules(void) {
    VALUE outer = rb_const_get(rb_cObject, rb_intern("CextOuter"));
    rb_define_singleton_method(outer, "own", own, 0);
    VALUE inner = rb_const_get(outer, rb_intern("Inner"));
    rb_define_singleton_method(inner, "own", own, 0);
    rb_define_method(inner, "of_instance", of_instance, 0);
    VALUE klass = rb_const_get(inner, rb_intern("Klass"));
    rb_define_singleton_method(klass, "own", own, 0);
    rb_define_method(klass, "of_instance", of_instance, 0);
    rb_define_singleton_method(rb_const_get(rb_cObject, rb_intern("Deep")), "own", own, 0);
    VALUE pathed = rb_const_get(rb_cObject, rb_intern("CextPathed"));
    rb_define_method(rb_const_get(pathed, rb_intern("Deep")), "of_instance", of_instance, 0);
}
