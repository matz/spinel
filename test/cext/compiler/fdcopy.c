#include <ruby.h>

#include <ruby/thread.h>
#include <string.h>
#include <sys/select.h>

static VALUE copy(VALUE self) {
    fd_set src;
    rb_fdset_t dst;
    VALUE out = rb_ary_new();
    FD_ZERO(&src);
    FD_SET(0, &src);
    FD_SET(65, &src);
    FD_SET(200, &src);
    rb_fd_init(&dst);
    rb_fd_set(300, &dst);
    rb_fd_copy(&dst, &src, 201);
    FD_ZERO(&src);
    for (int i = 0; i <= 300; i++)
        if (rb_fd_isset(i, &dst)) rb_ary_push(out, INT2FIX(i));
    rb_fd_copy(&dst, &src, 201);
    rb_ary_push(out, rb_fd_isset(65, &dst) ? Qtrue : Qfalse);
    rb_fd_term(&dst);
    return out;
}

static VALUE ready(VALUE self, VALUE reader, VALUE writer) {
    int r = NUM2INT(reader), w = NUM2INT(writer);
    rb_fdset_t reading, writing, except;
    struct timeval timeout = {0, 0};
    rb_fd_init(&reading);
    rb_fd_init(&writing);
    rb_fd_init(&except);
    rb_fd_set(r, &reading);
    rb_fd_set(w, &writing);
    rb_fd_set(r, &except);
    int n = rb_fd_select((r > w ? r : w) + 1, &reading, &writing, &except, &timeout);
    VALUE out = rb_ary_new_from_args(4, INT2NUM(n), rb_fd_isset(r, &reading) ? Qtrue : Qfalse,
                                     rb_fd_isset(w, &writing) ? Qtrue : Qfalse,
                                     rb_fd_isset(r, &except) ? Qtrue : Qfalse);
    rb_fd_term(&reading);
    rb_fd_term(&writing);
    rb_fd_term(&except);
    return out;
}

/* More descriptors than FD_SETSIZE: 1088 to 1151 are set in the source. */
static VALUE wide(VALUE self) {
    unsigned char *src = calloc(1, 256);
    rb_fdset_t dst;
    VALUE out = rb_ary_new();
    memset(src + 1088 / 8, 0xff, 8);
    rb_fd_init(&dst);
    rb_fd_set(1500, &dst);
    rb_fd_copy(&dst, (const fd_set *)src, 1091);
    for (int i = 0; i < 2000; i++)
        if (rb_fd_isset(i, &dst)) rb_ary_push(out, INT2FIX(i));
    rb_ary_push(out, INT2FIX(rb_fd_max(&dst)));
    rb_fd_term(&dst);
    free(src);
    return out;
}

/* Descriptors past the ones select reads stay in the set. */
static VALUE partial(VALUE self, VALUE writer, VALUE max) {
    int w = NUM2INT(writer);
    rb_fdset_t set;
    struct timeval timeout = {0, 0};
    rb_fd_init(&set);
    rb_fd_set(w, &set);
    rb_fd_set(2000, &set);
    int n = rb_fd_select(NUM2INT(max), NULL, &set, NULL, &timeout);
    VALUE out = rb_ary_new_from_args(4, INT2NUM(n), rb_fd_isset(w, &set) ? Qtrue : Qfalse,
                                     rb_fd_isset(2000, &set) ? Qtrue : Qfalse, INT2NUM(rb_fd_max(&set)));
    rb_fd_term(&set);
    return out;
}

void Init_fdcopy(void) {
    VALUE m = rb_define_module("FdCopy");
    rb_define_module_function(m, "copy", copy, 0);
    rb_define_module_function(m, "ready", ready, 2);
    rb_define_module_function(m, "wide", wide, 0);
    rb_define_module_function(m, "partial", partial, 2);
}
