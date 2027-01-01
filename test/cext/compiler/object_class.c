#include <ruby.h>

static VALUE real_class(VALUE self, VALUE klass) {
    (void)self;
    return rb_class_real(klass);
}
static VALUE object_class(VALUE self, VALUE object) {
    (void)self;
    return rb_obj_class(object);
}
static VALUE class_name(VALUE self, VALUE klass) {
    (void)self;
    return rb_str_new_cstr(rb_class2name(klass));
}
static VALUE path(VALUE self, VALUE klass) { return rb_class_path(klass); }
static VALUE name(VALUE self, VALUE klass) { return rb_class_name(klass); }
void Init_object_class(void) {
    VALUE mod = rb_define_module("CextObjectClass");
    rb_define_module_function(mod, "real", real_class, 1);
    rb_define_module_function(mod, "of", object_class, 1);
    rb_define_module_function(mod, "path", path, 1);
    rb_define_module_function(mod, "name", name, 1);
    rb_define_module_function(mod, "name_of", class_name, 1);
}
