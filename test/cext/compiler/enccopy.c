#include <ruby.h>

#include <ruby/encoding.h>

static VALUE copy(VALUE self, VALUE dst, VALUE src) {
    (void)self;
    rb_enc_copy(dst, src);
    return dst;
}

void Init_enccopy(void) {
    VALUE m = rb_define_module("EncCopy");
    rb_define_module_function(m, "copy", copy, 2);
}
