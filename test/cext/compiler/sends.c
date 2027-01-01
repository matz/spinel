/* The four-letter names share a dispatch hash. */
#include <ruby.h>
static VALUE four(VALUE self, VALUE o) {
    VALUE a = rb_ary_new();
    rb_ary_push(a, rb_funcall(o, rb_intern("abcd"), 0));
    rb_ary_push(a, rb_funcall(o, rb_intern("axcd"), 0));
    rb_ary_push(a, rb_funcall(o, rb_intern("aycd"), 1, INT2FIX(7)));
    rb_ary_push(a, rb_funcall(o, rb_intern("azcd"), 1, INT2FIX(8)));
    rb_ary_push(a, rb_funcall(o, rb_intern("azcd"), 2, INT2FIX(8), INT2FIX(9)));
    rb_ary_push(a, rb_funcall(o, rb_intern("a"), 0));
    rb_ary_push(a, rb_funcall(o, rb_intern("+"), 1, INT2FIX(1)));
    rb_ary_push(a, rb_funcall(o, rb_intern("[]"), 1, INT2FIX(2)));
    return a;
}
static int spread(VALUE args, VALUE *out) {
    int n = (int)RARRAY_LEN(args);
    if (n > 8) rb_raise(rb_eArgError, "too many arguments");
    for (int i = 0; i < n; i++) out[i] = rb_ary_entry(args, i);
    return n;
}
static VALUE computed(VALUE self, VALUE o, VALUE name, VALUE args) {
    VALUE all[8];
    int n = spread(args, all);
    return rb_funcallv(o, SYM2ID(name), n, all);
}
static VALUE total(VALUE self, VALUE o, VALUE args) {
    VALUE all[8];
    int n = spread(args, all);
    return rb_funcallv(o, rb_intern("total"), n, all);
}
static VALUE applied(VALUE self, VALUE o, VALUE args) { return rb_apply(o, rb_intern("total"), args); }
void Init_sends(void) {
    VALUE m = rb_define_module("CextSends");
    rb_define_singleton_method(m, "four", four, 1);
    rb_define_singleton_method(m, "computed", computed, 3);
    rb_define_singleton_method(m, "total", total, 2);
    rb_define_singleton_method(m, "applied", applied, 2);
}
