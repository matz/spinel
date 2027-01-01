#include <ruby.h>

static VALUE name_of(VALUE self, VALUE symbol) {
    (void)self;
    return rb_sym2str(symbol);
}
static VALUE as_symbol(VALUE self, VALUE v) {
    return rb_to_symbol(v);
}
static VALUE by_id(VALUE self, VALUE v) {
    return ID2SYM(rb_to_id(v));
}
static VALUE intern_string(VALUE self, VALUE v) {
    return ID2SYM(rb_intern_str(v));
}
static VALUE call_by_name(VALUE self, VALUE receiver, VALUE name) {
    return rb_funcall(receiver, rb_to_id(name), 0);
}
static VALUE text(VALUE self, VALUE symbol) {
    (void)self;
    return rb_sym_to_s(symbol);
}
void Init_symbol_names(void) {
    VALUE mod = rb_define_module("CextSymbolNames");
    rb_define_module_function(mod, "as_symbol", as_symbol, 1);
    rb_define_module_function(mod, "call_by_name", call_by_name, 2);
    rb_define_module_function(mod, "by_id", by_id, 1);
    rb_define_module_function(mod, "intern_string", intern_string, 1);
    rb_define_module_function(mod, "text", text, 1);
    rb_define_module_function(mod, "name_of", name_of, 1);
}
