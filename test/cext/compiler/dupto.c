#include <ruby.h>

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

static VALUE check(VALUE self) {
    int source = open("/dev/null", O_RDONLY);
    int target = open("/dev/null", O_WRONLY);
    if (source < 0 || target < 0) rb_sys_fail("open");
    fcntl(source, F_SETFD, 0);
    int same = rb_cloexec_dup2(source, source);
    int fixed = fcntl(source, F_GETFD) == FD_CLOEXEC;
    int result = rb_cloexec_dup2(source, target);
    int marked = fcntl(target, F_GETFD) == FD_CLOEXEC;
    int bad = rb_cloexec_dup2(-1, target);
    int failed = bad == -1 && errno == EBADF;
    int readable = (fcntl(target, F_GETFL) & O_ACCMODE) == O_RDONLY;
    close(source);
    close(target);
    return rb_ary_new_from_args(5, same == source ? Qtrue : Qfalse, fixed ? Qtrue : Qfalse,
                                result == target && marked ? Qtrue : Qfalse,
                                failed ? Qtrue : Qfalse, readable ? Qtrue : Qfalse);
}

void Init_dupto(void) {
    VALUE mod = rb_define_module("DupTo");
    rb_define_module_function(mod, "check", check, 0);
}
