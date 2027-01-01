#include <ruby.h>

static VALUE evaluate(VALUE self) {
    int state = -1;
    VALUE result = rb_eval_string_protect("6 * 7", &state);
    return rb_ary_new_from_args(2, result, INT2FIX(state));
}

static VALUE failed(VALUE self) {
    int state = 0;
    VALUE result = rb_eval_string_protect("raise 'bad eval'", &state);
    VALUE error = rb_errinfo();
    rb_set_errinfo(Qnil);
    return rb_ary_new_from_args(3, result, state ? Qtrue : Qfalse, rb_obj_class(error));
}

void Init_safeval(void) {
    VALUE mod = rb_define_module("SafeEval");
    rb_define_module_function(mod, "evaluate", evaluate, 0);
    rb_define_module_function(mod, "failed", failed, 0);
}
