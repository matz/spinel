/* The Hash functions msgpack uses. */
#include <ruby.h>

static int collect(VALUE key, VALUE value, VALUE out) {
    if (NIL_P(value)) return ST_STOP;
    rb_ary_push(out, rb_ary_new_from_args(2, key, value));
    return ST_CONTINUE;
}
/* the pairs up to the first nil value */
static VALUE pairs(VALUE self, VALUE hash) {
    VALUE out = rb_ary_new();
    rb_hash_foreach(hash, collect, out);
    return out;
}
static VALUE size_of(VALUE self, VALUE hash) { return SIZET2NUM(RHASH_SIZE(hash)); }
static VALUE sizes(VALUE self, VALUE hash) {
    return rb_ary_new_from_args(2, rb_hash_size(hash), SIZET2NUM(rb_hash_size_num(hash)));
}
static VALUE lookup(VALUE self, VALUE hash, VALUE key) { return rb_hash_lookup(hash, key); }
static VALUE lookup2(VALUE self, VALUE hash, VALUE key, VALUE fallback) { return rb_hash_lookup2(hash, key, fallback); }
static VALUE built(VALUE self) {
    VALUE hash = rb_hash_new();
    rb_hash_aset(hash, rb_str_new_cstr("a"), INT2FIX(1));
    rb_hash_aset(hash, RB_ID2SYM(rb_intern("b")), INT2FIX(2));
    VALUE copy = rb_hash_dup(hash);
    rb_hash_aset(copy, INT2FIX(3), Qnil);
    VALUE cleared = rb_hash_dup(hash);
    rb_hash_clear(cleared);
    rb_hash_freeze(hash);
    return rb_ary_new_from_args(4, hash, copy, cleared, rb_funcall(hash, rb_intern("frozen?"), 0));
}

void Init_hash_queries(void) {
    VALUE m = rb_define_module("HashQueries");
    rb_define_module_function(m, "pairs", pairs, 1);
    rb_define_module_function(m, "size_of", size_of, 1);
    rb_define_module_function(m, "sizes", sizes, 1);
    rb_define_module_function(m, "lookup", lookup, 2);
    rb_define_module_function(m, "lookup2", lookup2, 3);
    rb_define_module_function(m, "built", built, 0);
}
