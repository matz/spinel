#include <ruby.h>

static VALUE limits(VALUE self) {
    return rb_ary_new_from_args(4, rb_int2inum(INTPTR_MIN), rb_int2inum(INTPTR_MAX),
                                rb_uint2inum((uintptr_t)INTPTR_MAX + 1), rb_uint2inum(UINTPTR_MAX));
}
static VALUE number(VALUE self, VALUE n) {
    return rb_int2inum((intptr_t)NUM2LL(n));
}
static VALUE positive(VALUE self, VALUE n) {
    return rb_uint2inum((uintptr_t)NUM2ULL(n));
}
void Init_ptrnum(void) {
    VALUE m = rb_define_module("PtrNum");
    rb_define_module_function(m, "limits", limits, 0);
    rb_define_module_function(m, "number", number, 1);
    rb_define_module_function(m, "positive", positive, 1);
}
