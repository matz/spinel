#include <ruby.h>

static VALUE classes(VALUE self) {
    (void)self;
    return rb_ary_new_from_args(9, rb_cTime, rb_cFile, rb_cDir, rb_cRandom, rb_cRegexp,
                                rb_cRange, rb_cProc, rb_cStruct, rb_cThread);
}

static VALUE same(VALUE self, VALUE object) {
    (void)self;
    return rb_obj_class(object) == rb_cTime && rb_path2class("Time") == rb_cTime ? Qtrue : Qfalse;
}

void Init_cbuiltins(void) {
    VALUE mod = rb_define_module("BuiltinClasses");
    rb_define_module_function(mod, "classes", classes, 0);
    if (rb_const_defined(rb_cObject, rb_intern("Time")))
        rb_define_module_function(mod, "same", same, 1);
}
