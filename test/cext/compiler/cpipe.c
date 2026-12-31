#include <ruby.h>

#include <fcntl.h>
#include <unistd.h>

static VALUE check(VALUE self, VALUE plain) {
    int fds[2];
    if ((RTEST(plain) ? rb_pipe(fds) : rb_cloexec_pipe(fds)) < 0) rb_sys_fail("pipe");
    int r = fcntl(fds[0], F_GETFD);
    int w = fcntl(fds[1], F_GETFD);
    char byte;
    int ok = r >= 0 && w >= 0 && (r & w & FD_CLOEXEC) &&
             write(fds[1], "x", 1) == 1 && read(fds[0], &byte, 1) == 1 && byte == 'x';
    close(fds[0]);
    close(fds[1]);
    return ok ? Qtrue : Qfalse;
}

void Init_cpipe(void) {
    VALUE mod = rb_define_module("Cpipe");
    rb_define_module_function(mod, "check", check, 1);
}
