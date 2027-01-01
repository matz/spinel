#include <ruby.h>

static VALUE fail(VALUE arg) {
    rb_raise(rb_eRuntimeError, "inner");
    return Qnil;
}

static VALUE handler(VALUE arg, VALUE error) {
    rb_raise(rb_eRuntimeError, "outer");
    return Qnil;
}

static VALUE nested(VALUE arg) {
    return rb_rescue(fail, arg, handler, Qnil);
}

static VALUE run(VALUE self) {
    int state;
    VALUE saved = rb_errinfo();
    rb_protect(nested, Qnil, &state);
    rb_set_errinfo(saved);
    return state ? Qtrue : Qfalse;
}

static VALUE call(VALUE body) {
    return rb_funcall(body, rb_intern("call"), 0);
}

static VALUE protect(VALUE self, VALUE body) {
    int state;
    rb_protect(call, body, &state);
    rb_set_errinfo(Qnil);
    return state ? Qtrue : Qfalse;
}

void Init_rescues(void) {
    VALUE mod = rb_define_module("CextRescues");
    rb_define_module_function(mod, "run", run, 0);
    rb_define_module_function(mod, "protect", protect, 1);
}
