#include <ruby.h>

#include <ruby/io.h>

static VALUE flush(VALUE self, VALUE io) { return rb_io_flush(io); }
static VALUE close_io(VALUE self, VALUE io) { return rb_io_close(io); }
static VALUE closed(VALUE self, VALUE io) { return rb_io_closed_p(io); }
static VALUE flush_body(VALUE io) { return rb_io_flush(io); }
static VALUE guarded_flush(VALUE self, VALUE io) {
    int state = 0;
    rb_protect(flush_body, io, &state);
    if (state) rb_set_errinfo(Qnil);
    return Qnil;
}
void Init_iostate(void) {
    VALUE m = rb_define_module("StreamState");
    rb_define_module_function(m, "flush", flush, 1);
    rb_define_module_function(m, "close", close_io, 1);
    rb_define_module_function(m, "closed?", closed, 1);
    rb_define_module_function(m, "guarded_flush", guarded_flush, 1);
}
