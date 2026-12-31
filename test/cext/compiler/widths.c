#include <ruby.h>

static VALUE render(VALUE self, VALUE v) {
    return rb_sprintf("[%6.3"PRIsVALUE"][%-6.3"PRIsVALUE"][%+8"PRIsVALUE"][%05"PRIsVALUE"]", v, v, v, v);
}

static VALUE stars(VALUE self, VALUE v) {
    return rb_sprintf("[%*.*"PRIsVALUE"][%.*"PRIsVALUE"][%*"PRIsVALUE"]", -6, 2, v, -1, v, 5, v);
}

static VALUE wide(VALUE self, VALUE v) {
    return rb_sprintf("%300.0"PRIsVALUE"%.*"PRIsVALUE, v, 1, v);
}

void Init_widths(void) {
    VALUE mod = rb_define_module("CextWidths");
    rb_define_module_function(mod, "wide", wide, 1);
    rb_define_module_function(mod, "render", render, 1);
    rb_define_module_function(mod, "stars", stars, 1);
}
