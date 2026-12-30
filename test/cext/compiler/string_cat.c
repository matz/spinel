#include <ruby.h>

static VALUE start(VALUE kind) {
    if (kind == Qnil) return rb_str_buf_new(1);
    return rb_str_dup(kind);
}
static VALUE cat(VALUE self, VALUE kind, VALUE text) {
    VALUE s = start(kind);
    return rb_str_cat(s, RSTRING_PTR(text), RSTRING_LEN(text));
}
/* bytes with other bytes ahead of them, none of which may be read */
static VALUE cat_inner(VALUE self, VALUE kind) {
    static const char raw[] = "\xfe\xfd\x01\xff\x00zz";
    VALUE s = start(kind);
    for (int i = 1; i < 6; i++) rb_str_buf_cat(s, raw + i, 1);
    return s;
}
static VALUE cat_self(VALUE self, VALUE s) { return rb_str_cat(s, RSTRING_PTR(s), RSTRING_LEN(s)); }
static VALUE negative(VALUE self) { return rb_str_cat(rb_str_buf_new(1), "a", -1); }
void Init_string_cat(void) {
    VALUE m = rb_define_module("StringCat");
    rb_define_singleton_method(m, "cat", cat, 2);
    rb_define_singleton_method(m, "cat_inner", cat_inner, 1);
    rb_define_singleton_method(m, "cat_self", cat_self, 1);
    rb_define_singleton_method(m, "negative", negative, 0);
}
