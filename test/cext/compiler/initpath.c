#include <ruby.h>

static VALUE answer(VALUE self) { return INT2NUM(42); }

void Init_initpath(void) {
    VALUE klass = rb_path2class("Shop::Stock::Item");
    rb_define_method(klass, "answer", answer, 0);
    rb_define_singleton_method(rb_path2class("Shop::Stock::Item"), "value", answer, 0);
}
