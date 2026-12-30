#include <ruby.h>

static VALUE enumerate(int argc, VALUE *argv, VALUE self) {
    if (argc < 2) rb_raise(rb_eArgError, "expected object and method");
    return rb_enumeratorize(argv[0], argv[1], argc - 2, argv + 2);
}

static VALUE each(VALUE self, VALUE value) {
    if (!rb_block_given_p())
        return rb_enumeratorize(self, ID2SYM(rb_intern("each")), 1, &value);
    rb_yield(value);
    return self;
}

void Init_enumcall(void) {
    VALUE klass = rb_define_class("EnumSource", rb_cObject);
    rb_define_method(klass, "each", each, 1);
    VALUE mod = rb_define_module("EnumCall");
    rb_define_module_function(mod, "enumerate", enumerate, -1);
}
