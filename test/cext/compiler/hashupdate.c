#include <ruby.h>

static VALUE combine(VALUE key, VALUE old, VALUE incoming) {
    rb_gc_start();
    return rb_ary_new_from_args(3, key, old, incoming);
}

static VALUE update(VALUE self, VALUE target, VALUE source) {
    (void)self;
    return rb_hash_update_by(target, source, combine);
}

static VALUE replace(VALUE self, VALUE target, VALUE source) {
    (void)self;
    return rb_hash_update_by(target, source, NULL);
}

void Init_hashupdate(void) {
    VALUE m = rb_define_module("HashUpdate");
    rb_define_module_function(m, "update", update, 2);
    rb_define_module_function(m, "replace", replace, 2);
}
