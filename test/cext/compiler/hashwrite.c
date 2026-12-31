#include <ruby.h>

static VALUE put(VALUE self, VALUE key, VALUE value) {
    (void)self;
    VALUE hash = rb_yield(Qnil);
    return rb_hash_aset(hash, key, value);
}

static VALUE clear(VALUE self) {
    (void)self;
    return rb_hash_clear(rb_yield(Qnil));
}

void Init_hashwrite(void) {
    VALUE m = rb_define_module("HashWrite");
    rb_define_module_function(m, "put", put, 2);
    rb_define_module_function(m, "clear", clear, 0);
}
