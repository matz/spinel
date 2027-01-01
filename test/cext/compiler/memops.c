#include <ruby.h>

static VALUE check(VALUE self) {
    uint32_t a[3] = {1, 2, 3}, b[3] = {1, 0, 3};
    int different = MEMCMP(a, b, uint32_t, 2);
    MEMZERO(a + 1, uint32_t, 1);
    return different && !MEMCMP(a, b, uint32_t, 3) ? Qtrue : Qfalse;
}

static VALUE overflow(VALUE self, VALUE op) {
    uint32_t a = 1, b = 2;
    volatile size_t count = SIZE_MAX / sizeof(a) + 1;
    switch (NUM2INT(op)) {
      case 0: MEMZERO(&a, uint32_t, count); break;
      case 1: return INT2NUM(MEMCMP(&a, &b, uint32_t, count));
      case 2: MEMCPY(&a, &b, uint32_t, count); break;
      case 3: MEMMOVE(&a, &b, uint32_t, count); break;
    }
    return Qnil;
}

void Init_memops(void) {
    VALUE mod = rb_define_module("MemOps");
    rb_define_module_function(mod, "check", check, 0);
    rb_define_module_function(mod, "overflow", overflow, 1);
}
