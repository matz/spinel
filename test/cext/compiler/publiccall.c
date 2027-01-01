#include <ruby.h>

static VALUE invoke(int argc, VALUE *argv, VALUE self) {
    if (argc < 2) rb_raise(rb_eArgError, "expected receiver and name");
    return rb_funcallv_public(argv[0], SYM2ID(argv[1]), argc - 2, argv + 2);
}

static VALUE mapped(VALUE self, VALUE obj, VALUE block) {
    return rb_funcall_with_block(obj, rb_intern("map"), 0, NULL, block);
}

static VALUE selected(VALUE self, VALUE obj) {
    return rb_funcall_passing_block(obj, rb_intern("select"), 0, NULL);
}

void Init_publiccall(void) {
    VALUE mod = rb_define_module("PublicCall");
    rb_define_module_function(mod, "invoke", invoke, -1);
    rb_define_module_function(mod, "mapped", mapped, 2);
    rb_define_module_function(mod, "selected", selected, 1);
}
