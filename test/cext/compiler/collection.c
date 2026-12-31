#include <ruby.h>

static VALUE summary(VALUE self, VALUE hash) {
    VALUE out = rb_ary_new_from_args(2, Qnil, Qnil);
    RARRAY_ASET(out, 0, RHASH_EMPTY_P(hash) ? Qtrue : Qfalse);
    rb_gc_start();
    RARRAY_ASET(out, 1, rb_str_new_cstr("done"));
    rb_gc_start();
    return out;
}

void Init_collection(void) {
    VALUE mod = rb_define_module("Collection");
    rb_define_module_function(mod, "summary", summary, 1);
}
