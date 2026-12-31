#include <ruby.h>

static VALUE iterate(VALUE self, VALUE object) {
    return rb_each(object);
}
void Init_calleach(void) {
    rb_define_module_function(rb_define_module("CallEach"), "iterate", iterate, 1);
}
