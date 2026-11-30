#include <ruby.h>

int assembly_answer(void);

static VALUE answer(VALUE self) {
    (void)self;
    return INT2FIX(assembly_answer());
}

void Init_assembly_sources(void) {
    VALUE m = rb_define_module("CextAssemblySources");
    rb_define_module_function(m, "answer", answer, 0);
}
