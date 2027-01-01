#include <ruby.h>

static VALUE build(VALUE self, VALUE overflow) {
    size_t count = RTEST(overflow) ? SIZE_MAX : 3;
    int *items = ALLOCA_N(int, count++);
    for (int i = 0; i < 3; i++) items[i] = i + 1;
    return INT2NUM(items[0] + items[2] + (int)count);
}

void Init_stackbuf(void) {
    VALUE m = rb_define_module("StackBuf");
    rb_define_module_function(m, "build", build, 1);
}
