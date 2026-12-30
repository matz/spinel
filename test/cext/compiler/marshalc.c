#include <ruby.h>

static VALUE dump(VALUE self, VALUE obj, VALUE port) {
    return rb_marshal_dump(obj, port);
}
static VALUE load(VALUE self, VALUE src) {
    return rb_marshal_load(src);
}
void Init_marshalc(void) {
    VALUE mod = rb_define_module("MarshalC");
    rb_define_module_function(mod, "dump", dump, 2);
    rb_define_module_function(mod, "load", load, 1);
}
