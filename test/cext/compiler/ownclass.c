#include <ruby.h>

static VALUE saved;
static VALUE retained(VALUE self) { return saved; }
static VALUE made(VALUE self) { return self; }
static VALUE own(VALUE self) { return rb_singleton_class(self); }

static void install(VALUE klass) {
    VALUE singleton = rb_singleton_class(klass);
    rb_define_method(singleton, "made", made, 0);
    rb_define_method(singleton, "own", own, 0);
}

void Init_ownclass(void) {
    VALUE klass = rb_define_class("Builder", rb_cObject);
    install(klass);
    saved = rb_singleton_class(klass);
    rb_define_method(saved, "retained", retained, 0);
    install(rb_define_module("Factory"));
}
