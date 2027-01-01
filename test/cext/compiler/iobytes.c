#include <ruby.h>

static VALUE line(VALUE self, VALUE io) { return rb_io_gets(io); }
static VALUE byte(VALUE self, VALUE io) { return rb_io_getbyte(io); }
static VALUE eof(VALUE self, VALUE io) { return rb_io_eof(io); }
static VALUE push_byte(VALUE self, VALUE io, VALUE v) { return rb_io_ungetbyte(io, v); }
static VALUE push_char(VALUE self, VALUE io, VALUE v) { return rb_io_ungetc(io, v); }
static VALUE big(VALUE self, VALUE n) { return rb_int2big(NUM2LONG(n)); }
void Init_iobytes(void) {
    VALUE m = rb_define_module("IOBytes");
    rb_define_module_function(m, "line", line, 1);
    rb_define_module_function(m, "byte", byte, 1);
    rb_define_module_function(m, "eof?", eof, 1);
    rb_define_module_function(m, "push_byte", push_byte, 2);
    rb_define_module_function(m, "push_char", push_char, 2);
    rb_define_module_function(m, "big", big, 1);
}
