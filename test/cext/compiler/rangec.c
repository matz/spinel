#include <ruby.h>

static VALUE make(VALUE self, VALUE first, VALUE last, VALUE excl) {
    return rb_range_new(first, last, RTEST(excl));
}
static VALUE parts(VALUE self, VALUE range) {
    VALUE first, last;
    int excl;
    if (!rb_range_values(range, &first, &last, &excl)) return Qfalse;
    return rb_ary_new_from_args(3, first, last, excl ? Qtrue : Qfalse);
}
void Init_rangec(void) {
    VALUE m = rb_define_module("RangeC");
    rb_define_module_function(m, "make", make, 3);
    rb_define_module_function(m, "parts", parts, 1);
}
