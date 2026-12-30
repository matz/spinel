#include <ruby.h>

#include <ruby/thread.h>

static VALUE held(const rb_fdset_t *set) {
    VALUE out = rb_ary_new();
    for (int i = 0; i < 256; i++)
        if (rb_fd_isset(i, set)) rb_ary_push(out, INT2FIX(i));
    return out;
}
static VALUE sets(VALUE self) {
    (void)self;
    rb_fdset_t a, b;
    rb_fd_init(&a);
    rb_fd_init(&b);
    VALUE out = rb_ary_new();
    rb_fd_set(200, &b);
    rb_fd_dup(&b, &a);
    rb_ary_push(out, held(&b));
    rb_fd_set(0, &a);
    rb_fd_set(3, &a);
    rb_fd_set(64, &a);
    rb_fd_dup(&b, &a);
    rb_fd_clr(3, &a);
    rb_fd_clr(65, &a);
    rb_ary_push(out, held(&a));
    rb_ary_push(out, held(&b));
    rb_fd_zero(&b);
    rb_ary_push(out, held(&b));
    rb_fd_set(201, &b);
    rb_fd_dup(&a, &b);
    rb_ary_push(out, held(&a));
    rb_fd_term(&a);
    rb_fd_term(&b);
    return out;
}
void Init_fdsets(void) {
    VALUE m = rb_define_module("FdSets");
    rb_define_module_function(m, "sets", sets, 0);
}
