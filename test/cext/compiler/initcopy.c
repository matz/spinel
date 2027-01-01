#include <ruby.h>

static VALUE check(VALUE self, VALUE dst, VALUE src) {
    return rb_obj_init_copy(dst, src);
}
static VALUE needed(VALUE self, VALUE dst, VALUE src) {
    return RB_OBJ_INIT_COPY(dst, src) ? Qtrue : Qfalse;
}
void Init_initcopy(void) {
    VALUE mod = rb_define_module("InitCopy");
    rb_define_module_function(mod, "check", check, 2);
    rb_define_module_function(mod, "needed?", needed, 2);
}
