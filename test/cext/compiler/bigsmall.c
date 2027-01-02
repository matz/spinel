#include <ruby.h>

static VALUE kept;

static VALUE forced(long n) {
    unsigned long word = n < 0 ? 0UL - (unsigned long)n : (unsigned long)n;
    int flags = INTEGER_PACK_LSWORD_FIRST | INTEGER_PACK_NATIVE_BYTE_ORDER | INTEGER_PACK_FORCE_BIGNUM;
    return rb_integer_unpack(&word, 1, sizeof word, 0, flags | (n < 0 ? INTEGER_PACK_NEGATIVE : 0));
}
static VALUE small(VALUE n) { return forced(NUM2LONG(n)); }
static VALUE converted(VALUE self, VALUE n) { return rb_int2big(NUM2LONG(n)); }
static VALUE types(VALUE self, VALUE how, VALUE n) {
    VALUE big = RTEST(how) ? small(n) : rb_int2big(NUM2LONG(n));
    return rb_ary_new_from_args(4, RB_TYPE_P(big, T_BIGNUM) ? Qtrue : Qfalse, FIXNUM_P(big) ? Qtrue : Qfalse,
                                FIXNUM_P(rb_big_norm(big)) ? Qtrue : Qfalse, LONG2NUM(NUM2LONG(big)));
}
static VALUE make(VALUE self, VALUE n) { return small(n); }
static VALUE send_to(VALUE self, VALUE n, VALUE object) {
    return rb_funcall(object, rb_intern("take"), 1, small(n));
}
static VALUE receive(VALUE self, VALUE n) {
    return rb_funcall(small(n), rb_intern("+"), 1, INT2FIX(1));
}
static VALUE yield(VALUE self, VALUE n) { return rb_yield(small(n)); }
static VALUE set_ivar(VALUE self, VALUE n, VALUE object) {
    return rb_iv_set(object, "@count", small(n));
}
static VALUE array(VALUE self, VALUE n) {
    VALUE items = rb_ary_new();
    rb_ary_push(items, small(n));
    rb_ary_store(items, 1, small(n));
    return items;
}
static VALUE hash(VALUE self, VALUE n) {
    VALUE table = rb_hash_new();
    rb_hash_aset(table, ID2SYM(rb_intern("count")), small(n));
    return table;
}
static VALUE keep(VALUE self, VALUE n) {
    kept = small(n);
    return Qnil;
}
static VALUE kept_type(VALUE self) {
    return rb_ary_new_from_args(2, RB_TYPE_P(kept, T_BIGNUM) ? Qtrue : Qfalse, kept);
}
void Init_bigsmall(void) {
    VALUE m = rb_define_module("BigSmall");
    kept = Qnil;
    rb_global_variable(&kept);
    rb_define_module_function(m, "types", types, 2);
    rb_define_module_function(m, "converted", converted, 1);
    rb_define_module_function(m, "make", make, 1);
    rb_define_module_function(m, "send_to", send_to, 2);
    rb_define_module_function(m, "receive", receive, 1);
    rb_define_module_function(m, "yield", yield, 1);
    rb_define_module_function(m, "set_ivar", set_ivar, 2);
    rb_define_module_function(m, "array", array, 1);
    rb_define_module_function(m, "hash", hash, 1);
    rb_define_module_function(m, "keep", keep, 1);
    rb_define_module_function(m, "kept_type", kept_type, 0);
}
