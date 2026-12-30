#include <ruby.h>

static VALUE change(VALUE self, VALUE item) {
    (void)self;
    VALUE ary = rb_yield(Qnil);
    rb_ary_push(ary, item);
    rb_ary_store(ary, 0, item);
    rb_ary_store(ary, -1, item);
    VALUE last = rb_ary_pop(ary);
    return rb_ary_new_from_args(2, ary, last);
}
static VALUE pop(VALUE self) {
    (void)self;
    return rb_ary_pop(rb_yield(Qnil));
}
static VALUE store(VALUE self, VALUE index, VALUE item) {
    (void)self;
    VALUE ary = rb_yield(Qnil);
    rb_ary_store(ary, FIX2LONG(index), item);
    return ary;
}
static VALUE push(VALUE self, VALUE item) {
    (void)self;
    VALUE ary = rb_yield(Qnil);
    rb_ary_push(ary, item);
    return ary;
}
void Init_arywrite(void) {
    VALUE m = rb_define_module("AryWrite");
    rb_define_module_function(m, "change", change, 1);
    rb_define_module_function(m, "pop", pop, 0);
    rb_define_module_function(m, "store", store, 2);
    rb_define_module_function(m, "push", push, 1);
}
