#include <ruby.h>

static VALUE options(int argc, VALUE *argv, VALUE self) {
    VALUE first, opts;
    int n = rb_scan_args_kw(RB_SCAN_ARGS_LAST_HASH_KEYWORDS, argc, argv, "1:", &first, &opts);
    return rb_ary_new_from_args(3, INT2FIX(n), first, opts);
}

static VALUE called(int argc, VALUE *argv, VALUE self) {
    VALUE first, opts;
    rb_scan_args_kw(RB_SCAN_ARGS_PASS_CALLED_KEYWORDS, argc, argv, "1:", &first, &opts);
    return rb_ary_new_from_args(2, first, opts);
}

static VALUE clear(int argc, VALUE *argv, VALUE self) {
    VALUE opts;
    rb_scan_args_kw(RB_SCAN_ARGS_KEYWORDS, argc, argv, ":", &opts);
    return rb_hash_clear(opts);
}

void Init_scankw(void) {
    VALUE mod = rb_define_module("ScanKw");
    rb_define_module_function(mod, "options", options, -1);
    rb_define_module_function(mod, "called", called, -1);
    rb_define_module_function(mod, "clear", clear, -1);
}
