#include <ruby.h>

static VALUE echo(VALUE self, VALUE value) {
    return value;
}

void Init_globaldef(void) {
    rb_define_global_const("CEXT_GLOBAL_VALUE", INT2FIX(42));
    rb_define_global_function("cext_global_echo", echo, 1);
}
