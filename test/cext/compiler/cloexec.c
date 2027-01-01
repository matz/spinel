#include <ruby.h>

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

static int marked(int fd) {
    int flags = fcntl(fd, F_GETFD);
    return flags >= 0 && (flags & FD_CLOEXEC);
}

static VALUE check(VALUE self) {
    int fd = rb_cloexec_open("/dev/null", O_RDONLY, 0);
    int copy = rb_cloexec_dup(fd);
    int high = rb_cloexec_fcntl_dupfd(fd, 32);
    int ok = marked(fd) && marked(copy) && high >= 32 && marked(high);
    if (copy >= 3) {
        fcntl(copy, F_SETFD, 0);
        rb_fd_fix_cloexec(copy);
        ok = ok && marked(copy);
    }
    if (fd >= 0) close(fd);
    if (copy >= 0) close(copy);
    if (high >= 0) close(high);
    return ok && rb_cloexec_dup(-1) == -1 && errno == EBADF ? Qtrue : Qfalse;
}

void Init_cloexec(void) {
    VALUE mod = rb_define_module("Cloexec");
    rb_define_module_function(mod, "check", check, 0);
}
