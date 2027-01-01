#include <ruby.h>

#include <ruby/thread.h>

static VALUE limits(VALUE self) {
    rb_fdset_t set;
    VALUE out = rb_ary_new();
    rb_fd_init(&set);
    rb_ary_push(out, INT2FIX(rb_fd_max(&set)));
    struct timeval tv = {0, 0};
    rb_fd_set(0, &set);
    rb_ary_push(out, INT2FIX(rb_fd_max(&set)));
    rb_fd_set(6, &set);
    rb_ary_push(out, INT2FIX(rb_fd_max(&set)));
    rb_fd_set(64, &set);
    rb_fd_set(3, &set);
    rb_ary_push(out, INT2FIX(rb_fd_max(&set)));
    rb_fd_term(&set);
    rb_fd_init(&set);
    rb_thread_fd_select(100, &set, NULL, NULL, &tv);
    rb_ary_push(out, INT2FIX(rb_fd_max(&set)));
    rb_fd_term(&set);
    return out;
}

void Init_fdmax(void) {
    VALUE mod = rb_define_module("FdMax");
    rb_define_module_function(mod, "limits", limits, 0);
}
