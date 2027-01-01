#include <ruby.h>
#include <ruby/io.h>
#include <fcntl.h>

static VALUE enable(VALUE self, VALUE fd) {
    rb_io_t io = {0};
    io.fd = NUM2INT(fd);
    rb_io_set_nonblock(&io);
    return Qnil;
}

static VALUE get_flags_cmd(VALUE self) { return INT2NUM(F_GETFL); }

static VALUE set_flags_cmd(VALUE self) { return INT2NUM(F_SETFL); }

static VALUE nonblock_flag(VALUE self) { return INT2NUM(O_NONBLOCK); }

void Init_fdnonblock(void) {
    VALUE m = rb_define_module("FdNonblock");
    rb_define_module_function(m, "get", get_flags_cmd, 0);
    rb_define_module_function(m, "set", set_flags_cmd, 0);
    rb_define_module_function(m, "flag", nonblock_flag, 0);
    rb_define_module_function(m, "enable", enable, 1);
}
