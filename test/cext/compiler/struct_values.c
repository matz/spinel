/* The Struct functions msgpack makes and reads its ExtensionValue with. */
#include <ruby.h>

static VALUE cPair;

static VALUE make(VALUE self, VALUE type, VALUE payload) { return rb_struct_new(cPair, type, payload); }
static VALUE parts(VALUE self, VALUE pair) {
    return rb_ary_new_from_args(2, RSTRUCT_GET(pair, 0), RSTRUCT_GET(pair, 1));
}

void Init_struct_values(void) {
    VALUE m = rb_define_module("StructValues");
    cPair = rb_struct_define(NULL, "type", "payload", NULL);
    rb_define_const(m, "Pair", cPair);
    rb_define_const(m, "VERSION", rb_str_new_cstr("1"));
    rb_define_module_function(m, "make", make, 2);
    rb_define_module_function(m, "parts", parts, 1);
}
