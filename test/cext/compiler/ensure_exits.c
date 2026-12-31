#include <ruby.h>

static VALUE go(VALUE receiver) { return rb_funcall(receiver, rb_intern("go"), 0); }
static VALUE yield(VALUE value) { return rb_yield(value); }
static VALUE cleanup(VALUE receiver) { return rb_funcall(receiver, rb_intern("cleanup"), 0); }
static VALUE ensured(VALUE self, VALUE receiver) { return rb_ensure(go, receiver, cleanup, receiver); }
static VALUE ensured_yield(VALUE self, VALUE receiver) { return rb_ensure(yield, INT2FIX(1), cleanup, receiver); }
static VALUE inner(VALUE receiver) { return rb_ensure(go, receiver, cleanup, receiver); }
static VALUE inner_yield(VALUE receiver) { return rb_ensure(yield, INT2FIX(1), cleanup, receiver); }
static VALUE nested(VALUE self, VALUE receiver) {
    return rb_ensure(rb_block_given_p() ? inner_yield : inner, receiver, cleanup, receiver);
}
static VALUE rescued(VALUE receiver, VALUE error) { return rb_obj_class(error); }
static VALUE rescue(VALUE self, VALUE receiver) {
    return rb_rescue2(inner, receiver, rescued, receiver, rb_eStandardError, (VALUE)0);
}
/* passes the exit on after a call of Ruby */
static VALUE protected(VALUE self, VALUE receiver) {
    int state;
    VALUE result = rb_protect(rb_block_given_p() ? inner_yield : inner, receiver, &state);
    rb_funcall(receiver, rb_intern("protected"), 1, INT2FIX(state));
    if (state) rb_jump_tag(state);
    return result;
}
/* ends the exit */
static VALUE stopped(VALUE self, VALUE receiver) {
    int state;
    rb_protect(rb_block_given_p() ? inner_yield : inner, receiver, &state);
    rb_set_errinfo(Qnil);
    return INT2FIX(state);
}
void Init_ensure_exits(void) {
    VALUE m = rb_define_module("EnsureExits");
    rb_define_module_function(m, "ensured", ensured, 1);
    rb_define_module_function(m, "ensured_yield", ensured_yield, 1);
    rb_define_module_function(m, "nested", nested, 1);
    rb_define_module_function(m, "rescue", rescue, 1);
    rb_define_module_function(m, "protected", protected, 1);
    rb_define_module_function(m, "stopped", stopped, 1);
}
