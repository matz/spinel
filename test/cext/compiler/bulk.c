#include <ruby.h>

static VALUE append(VALUE self, VALUE ary, VALUE item) {
    const VALUE more[] = { item, Qnil, ID2SYM(rb_intern("x")) };
    return rb_ary_cat(ary, more, 3);
}
static VALUE insert(VALUE self, VALUE hash, VALUE item) {
    const VALUE items[] = { INT2FIX(1), Qtrue, INT2FIX(2), item, INT2FIX(1), Qnil };
    rb_hash_bulk_insert(6, items, hash);
    return hash;
}
static VALUE empty(VALUE self, VALUE ary, VALUE hash) {
    rb_hash_bulk_insert(0, NULL, hash);
    return rb_ary_cat(ary, NULL, 0);
}
void Init_bulk(void) {
    VALUE m = rb_define_module("Bulk");
    rb_define_module_function(m, "append", append, 2);
    rb_define_module_function(m, "insert", insert, 2);
    rb_define_module_function(m, "empty", empty, 2);
}
