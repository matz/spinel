#include <ruby.h>

#include <ruby/io.h>

static VALUE wait_for(VALUE self, VALUE fd, VALUE events, VALUE milliseconds) {
    (void)self;
    struct timeval timeout = {0, 0};
    if (!NIL_P(milliseconds)) {
        int ms = NUM2INT(milliseconds);
        timeout.tv_sec = ms / 1000;
        timeout.tv_usec = ms % 1000 * 1000;
    }
    int result = rb_wait_for_single_fd(NUM2INT(fd), NUM2INT(events), NIL_P(milliseconds) ? NULL : &timeout);
    if (result < 0) rb_sys_fail("wait");
    return INT2NUM(result);
}
static VALUE wait_plain(VALUE self, VALUE reader, VALUE writer) {
    (void)self;
    return rb_ary_new_from_args(2, INT2NUM(rb_thread_wait_fd(NUM2INT(reader))),
                                INT2NUM(rb_thread_fd_writable(NUM2INT(writer))));
}
void Init_waitfd(void) {
    VALUE m = rb_define_module("WaitFd");
    rb_define_module_function(m, "wait_for", wait_for, 3);
    rb_define_module_function(m, "plain", wait_plain, 2);
    rb_define_const(m, "READ", INT2FIX(RB_WAITFD_IN));
    rb_define_const(m, "WRITE", INT2FIX(RUBY_IO_WRITABLE));
    rb_define_const(m, "PRIORITY", INT2FIX(RB_WAITFD_PRI));
}
