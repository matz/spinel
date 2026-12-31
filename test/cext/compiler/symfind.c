#include <ruby.h>

#include <ruby/encoding.h>

static VALUE lookup(VALUE self, VALUE text) {
    return rb_check_symbol_cstr(RSTRING_PTR(text), RSTRING_LEN(text), rb_enc_get(text));
}

/* (no name is spelled in UTF-16, whose bytes for "puts" are not these) */
static VALUE lookup16(VALUE self, VALUE text) {
    return rb_check_symbol_cstr(RSTRING_PTR(text), RSTRING_LEN(text), rb_enc_find("UTF-16LE"));
}

void Init_symfind(void) {
    VALUE m = rb_define_module("SymFind");
    rb_define_module_function(m, "lookup", lookup, 1);
    rb_define_module_function(m, "lookup16", lookup16, 1);
}
