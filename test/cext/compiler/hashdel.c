#include <ruby.h>

static VALUE fetch(VALUE self, VALUE hash, VALUE key) {
    return rb_hash_fetch(hash, key);
}
static VALUE remove_key(VALUE self, VALUE hash, VALUE key) {
    return rb_hash_delete(hash, key);
}
void Init_hashdel(void) {
    VALUE m = rb_define_module("HashOps");
    rb_define_module_function(m, "fetch", fetch, 2);
    rb_define_module_function(m, "delete", remove_key, 2);
}
