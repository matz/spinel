#include <ruby.h>

static VALUE lock(VALUE self, VALUE str) {
    return rb_str_locktmp(str);
}
static VALUE unlock(VALUE self, VALUE str) {
    return rb_str_unlocktmp(str);
}
static VALUE change(VALUE self, VALUE str) {
    rb_str_modify(str);
    return rb_str_cat_cstr(str, "!");
}

void Init_locktmp(void) {
    VALUE m = rb_define_module("StringLock");
    rb_define_module_function(m, "lock", lock, 1);
    rb_define_module_function(m, "unlock", unlock, 1);
    rb_define_module_function(m, "change", change, 1);
}
