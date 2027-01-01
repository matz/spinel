#include <ruby.h>

static VALUE same(VALUE self, VALUE klass, VALUE object) {
    (void)self;
    return klass == rb_obj_class(object) ? Qtrue : Qfalse;
}
static VALUE known(VALUE self, VALUE klass) {
    (void)self;
    return klass == rb_cString || klass == rb_cArray || klass == rb_cInteger ||
           klass == rb_eStandardError ? Qtrue : Qfalse;
}

void Init_classid(void) {
    VALUE mod = rb_define_module("ClassId");
    rb_define_module_function(mod, "same", same, 2);
    rb_define_module_function(mod, "known", known, 1);
}
