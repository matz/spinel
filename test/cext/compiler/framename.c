#include <ruby.h>

static VALUE name(VALUE self) { return ID2SYM(rb_frame_this_func()); }
static VALUE boom(VALUE self) { rb_raise(rb_eRuntimeError, "boom"); }
static VALUE call_boom(VALUE obj) { return rb_funcall(obj, rb_intern("boom"), 0); }
static VALUE nested(VALUE self, VALUE obj) {
    VALUE inner = rb_funcall(obj, rb_intern("who"), 0);
    VALUE yielded = rb_block_given_p() ? rb_yield(obj) : Qnil;
    int state = 0;
    rb_protect(call_boom, obj, &state);
    rb_set_errinfo(Qnil);
    return rb_ary_new3(4, inner, yielded, INT2FIX(state != 0), name(self));
}
static VALUE callback(RB_BLOCK_CALL_FUNC_ARGLIST(x, data)) {
    return name(data);
}
static VALUE visit(VALUE self) { return rb_yield(Qnil); }
static VALUE forward(VALUE self, VALUE other) { return rb_funcall(other, rb_frame_this_func(), 0); }
static VALUE from_block(VALUE self) {
    return rb_block_call(self, rb_intern("visit"), 0, NULL, callback, Qnil);
}

void Init_framename(void) {
    VALUE k = rb_define_class("FrameName", rb_cObject);
    rb_define_method(k, "who", name, 0);
    rb_define_method(k, "what?", name, 0);
    rb_define_method(k, "boom", boom, 0);
    rb_define_method(k, "visit", visit, 0);
    rb_define_method(k, "from_block", from_block, 0);
    rb_define_method(k, "forward", forward, 1);
    rb_define_singleton_method(k, "nested", nested, 1);
}
