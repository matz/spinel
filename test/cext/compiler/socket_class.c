#include <ruby.h>

static VALUE socket_class;

static VALUE klass(VALUE self) {
    (void)self;
    return socket_class;
}

void Init_socket_class(void) {
    VALUE mod = rb_define_module("SocketClass");
    socket_class = rb_const_get(rb_cObject, rb_intern("Socket"));
    rb_global_variable(&socket_class);
    rb_define_singleton_method(mod, "klass", klass, 0);
}
