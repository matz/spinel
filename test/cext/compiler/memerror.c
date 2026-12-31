#include <ruby.h>

static VALUE memory(VALUE self) {
    rb_memerror();
}
static VALUE overflow(VALUE self) {
    ruby_malloc_size_overflow(SIZE_MAX, 2);
}
static VALUE product(VALUE self, VALUE operation) {
    size_t count = SIZE_MAX;
    void *p;
    switch (NUM2INT(operation)) {
    case 0: p = ruby_xmalloc2(count, 2); break;
    case 1: p = ruby_xrealloc2(NULL, count, 2); break;
    default: p = ruby_xcalloc(count, 2); break;
    }
    ruby_xfree(p);
    return Qnil;
}
void Init_memerror(void) {
    VALUE m = rb_define_module("MemoryFailure");
    rb_define_module_function(m, "memory", memory, 0);
    rb_define_module_function(m, "product", product, 1);
    rb_define_module_function(m, "overflow", overflow, 0);
}
