#include <ruby.h>

#include <ruby/io.h>

static VALUE reserved(VALUE self, VALUE number) {
    return rb_reserved_fd_p(NUM2INT(number)) ? Qtrue : Qfalse;
}

static VALUE via_macro(VALUE self, VALUE number) {
    return RB_RESERVED_FD_P(NUM2INT(number)) ? Qtrue : Qfalse;
}

void Init_reserved(void) {
    VALUE m = rb_define_module("Reserved");
    rb_define_module_function(m, "reserved", reserved, 1);
    rb_define_module_function(m, "via_macro", via_macro, 1);
}
