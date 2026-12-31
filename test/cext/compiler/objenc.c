#include <ruby.h>

#include <ruby/encoding.h>

static VALUE encoding(VALUE self, VALUE input) {
    (void)self;
    return rb_obj_encoding(input);
}

void Init_objenc(void) {
    rb_define_module_function(rb_define_module("ObjEnc"), "of", encoding, 1);
}
