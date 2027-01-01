#include <ruby.h>

#include <string.h>

static VALUE buffer;

static VALUE text(VALUE self) {
    return buffer;
}

void Init_initbuf(void) {
    VALUE mod = rb_define_module("InitBuf");
    buffer = rb_str_new(NULL, 19);
    rb_gc_register_mark_object(buffer);
    memset(RSTRING_PTR(buffer), 'x', RSTRING_LEN(buffer));
    rb_define_const(mod, "LENGTH", LONG2FIX(RSTRING_LEN(buffer)));
    rb_define_module_function(mod, "text", text, 0);
}
