#include <ruby.h>

static VALUE allocate_class(VALUE self, VALUE klass) {
    (void)self;
    return rb_obj_alloc(klass);
}

void Init_allocclass(void) {
    VALUE m = rb_define_module("AllocClass");
    rb_define_module_function(m, "make", allocate_class, 1);
}
