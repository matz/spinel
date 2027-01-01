#include <ruby.h>

static int visit(VALUE key, VALUE value, VALUE seen) {
    rb_ary_push(seen, key);
    return FIX2INT(rb_yield(value));
}

static VALUE walk(VALUE self, VALUE hash) {
    (void)self;
    VALUE seen = rb_ary_new();
    rb_hash_foreach(hash, visit, seen);
    return seen;
}

void Init_hashstep(void) {
    VALUE m = rb_define_module("HashStep");
    rb_define_module_function(m, "walk", walk, 1);
    rb_define_const(m, "KEEP", INT2FIX(ST_CONTINUE));
    rb_define_const(m, "DROP", INT2FIX(ST_DELETE));
    rb_define_const(m, "STOP", INT2FIX(ST_STOP));
}
