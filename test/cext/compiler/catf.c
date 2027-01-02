#include <ruby.h>

static VALUE print_args(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    VALUE text = rb_vsprintf(fmt, args);
    va_end(args);
    return text;
}
static VALUE append_args(VALUE dst, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    VALUE text = rb_str_vcatf(dst, fmt, args);
    va_end(args);
    return text;
}
static VALUE render(VALUE self, VALUE value) {
    return print_args("%03d:%c:%" PRIsVALUE, 7, 0, value);
}
static VALUE append(VALUE self, VALUE dst, VALUE value) {
    rb_str_catf(dst, "<%s|%d>", RSTRING_PTR(value), 7);
    return append_args(dst, "%c%+" PRIsVALUE, 0, value);
}
static VALUE pair(VALUE self, VALUE first, VALUE second) {
    return print_args("%" PRIsVALUE "|%" PRIsVALUE, first, second);
}
static VALUE catf(VALUE self, VALUE dst, VALUE value) {
    return rb_str_catf(dst, "%" PRIsVALUE, value);
}
static VALUE catf2(VALUE self, VALUE dst, VALUE first, VALUE second) {
    return rb_str_catf(dst, "%" PRIsVALUE "|%" PRIsVALUE, first, second);
}
static VALUE catf_bytes(VALUE self, VALUE dst, VALUE first, VALUE second) {
    return rb_str_catf(dst, "\xC3\xA9%" PRIsVALUE "|%" PRIsVALUE, first, second);
}
static VALUE format_real(VALUE self, VALUE format, VALUE value) {
    VALUE text = rb_str_catf(rb_sprintf(StringValueCStr(format), NUM2DBL(value)), "|");
    return rb_str_catf(text, StringValueCStr(format), NUM2DBL(value));
}
static VALUE format_int(VALUE self, VALUE format, VALUE value) {
    return rb_sprintf(StringValueCStr(format), NUM2INT(value));
}
static VALUE format_pointer(VALUE self, VALUE format, VALUE value) {
    return rb_sprintf(StringValueCStr(format), (void *)NUM2LONG(value));
}
static VALUE format_text(VALUE self, VALUE format, VALUE value) {
    return rb_sprintf(StringValueCStr(format), StringValueCStr(value));
}
static VALUE format_value(VALUE self, VALUE format, VALUE value) {
    return rb_sprintf(StringValueCStr(format), value);
}
static VALUE vcatf(VALUE self, VALUE dst, VALUE value) {
    return append_args(dst, "%" PRIsVALUE, value);
}
static VALUE wide_value(VALUE self, VALUE value) {
    return rb_sprintf("%1000000d%" PRIsVALUE, 7, value);
}
static VALUE wide_bad(VALUE self) {
    return rb_sprintf("%1000000d%", 7);
}
void Init_catf(void) {
    VALUE m = rb_define_module("Catf");
    rb_define_module_function(m, "render", render, 1);
    rb_define_module_function(m, "append", append, 2);
    rb_define_module_function(m, "pair", pair, 2);
    rb_define_module_function(m, "catf", catf, 2);
    rb_define_module_function(m, "catf2", catf2, 3);
    rb_define_module_function(m, "catf_bytes", catf_bytes, 3);
    rb_define_module_function(m, "format_real", format_real, 2);
    rb_define_module_function(m, "format_int", format_int, 2);
    rb_define_module_function(m, "format_pointer", format_pointer, 2);
    rb_define_module_function(m, "format_text", format_text, 2);
    rb_define_module_function(m, "format_value", format_value, 2);
    rb_define_module_function(m, "vcatf", vcatf, 2);
    rb_define_module_function(m, "wide_value", wide_value, 1);
    rb_define_module_function(m, "wide_bad", wide_bad, 0);
}
