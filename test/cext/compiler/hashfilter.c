#include <ruby.h>

static VALUE delete_if(VALUE self, VALUE hash) {
    (void)self;
    return rb_hash_delete_if(hash);
}

void Init_hashfilter(void) {
    rb_define_module_function(rb_define_module("HashFilter"), "delete_if", delete_if, 1);
}
