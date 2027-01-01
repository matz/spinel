#include <ruby.h>

static VALUE call0(VALUE self, VALUE receiver, VALUE name) {
    (void)self;
    return rb_funcall(receiver, RB_SYM2ID(name), 0);
}
static VALUE call2(VALUE self, VALUE receiver, VALUE name, VALUE a, VALUE b) {
    (void)self;
    return rb_funcall(receiver, RB_SYM2ID(name), 2, a, b);
}
static VALUE collect(RB_BLOCK_CALL_FUNC_ARGLIST(item, seen)) {
    rb_ary_push(seen, item);
    return Qnil;
}
static VALUE iterate(VALUE self, VALUE receiver, VALUE name) {
    (void)self;
    VALUE seen = rb_ary_new();
    rb_block_call(receiver, RB_SYM2ID(name), 0, NULL, collect, seen);
    return seen;
}
static VALUE name_of(VALUE self, VALUE name) {
    (void)self;
    return rb_str_new_cstr(rb_id2name(RB_SYM2ID(name)));
}
static VALUE literal(VALUE self, VALUE receiver) {
    (void)self;
    ID id, other, full, cached;
    CONST_ID(id, "area");
    CONST_ID_CACHE(other =, "area");
    RUBY_CONST_ID(full, "area");
    RUBY_CONST_ID_CACHE(cached =, "area");
    if (id != other || id != full || id != cached) return Qnil;
    return rb_funcall(receiver, id, 0);
}
static VALUE by_id(VALUE self, VALUE receiver, VALUE name) {
    (void)self;
    ID id = rb_sym2id(name);
    return rb_ary_new_from_args(3, rb_id2sym(id), rb_id2str(id), rb_funcall(receiver, id, 0));
}
/* names the C code has at run time */
static const char *kind(int n) {
    static const char *const names[] = { "area", "scale", "not a method" };
    return names[n % 3];
}
static VALUE kinds(VALUE self) {
    (void)self;
    VALUE seen = rb_ary_new();
    for (int i = 0; i < 3; i++) rb_ary_push(seen, ID2SYM(rb_intern(kind(i))));
    return seen;
}
static VALUE by_kind(VALUE self, VALUE receiver, VALUE n) {
    (void)self;
    return rb_funcall(receiver, rb_intern(kind(NUM2INT(n))), 0);
}
static VALUE by_text(VALUE self, VALUE receiver, VALUE text) {
    (void)self;
    return rb_funcall(receiver, rb_intern2(RSTRING_PTR(text), RSTRING_LEN(text)), 0);
}
void Init_symbol_ids(void) {
    VALUE mod = rb_define_module("CextSymbolIds");
    rb_define_module_function(mod, "call0", call0, 2);
    rb_define_module_function(mod, "call2", call2, 4);
    rb_define_module_function(mod, "iterate", iterate, 2);
    rb_define_module_function(mod, "name_of", name_of, 1);
    rb_define_module_function(mod, "by_id", by_id, 2);
    rb_define_module_function(mod, "literal", literal, 1);
    rb_define_module_function(mod, "kinds", kinds, 0);
    rb_define_module_function(mod, "by_kind", by_kind, 2);
    rb_define_module_function(mod, "by_text", by_text, 2);
}
