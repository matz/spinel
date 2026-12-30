#include <ruby.h>

#include <ruby/io.h>

static VALUE bits(VALUE self, VALUE io) {
    int mask = FMODE_READWRITE | FMODE_BINMODE | FMODE_SYNC | FMODE_APPEND |
                FMODE_CREATE | FMODE_TRUNC | FMODE_EXCL | FMODE_DUPLEX;
    return INT2NUM(rb_io_mode(io) & mask);
}

void Init_modebits(void) {
    VALUE m = rb_define_module("ModeBits");
    rb_define_module_function(m, "bits", bits, 1);
}
