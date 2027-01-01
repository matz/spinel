#include <ruby.h>

static VALUE invoke(VALUE self, VALUE obj, VALUE x, VALUE hash, VALUE kw) {
    VALUE args[] = {x, hash};
    return rb_funcallv_kw(obj, rb_intern("take"), 2, args, RTEST(kw) ? RB_PASS_KEYWORDS : RB_NO_KEYWORDS);
}

static VALUE forward(int argc, VALUE *argv, VALUE self) {
    if (argc < 2) rb_raise(rb_eArgError, "expected receiver and method");
    return rb_funcallv_kw(argv[0], SYM2ID(argv[1]), argc - 2, argv + 2, RB_PASS_KEYWORDS);
}

static VALUE call_proc(VALUE self, VALUE proc, VALUE args, VALUE kw) {
    return rb_proc_call_kw(proc, args, RTEST(kw) ? RB_PASS_KEYWORDS : RB_NO_KEYWORDS);
}

void Init_kwcall(void) {
    VALUE mod = rb_define_module("KeyCall");
    rb_define_module_function(mod, "call_proc", call_proc, 3);
    rb_define_module_function(mod, "invoke", invoke, 4);
    rb_define_module_function(mod, "forward", forward, -1);
}
