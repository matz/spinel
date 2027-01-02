#include <ruby.h>

static VALUE kind(VALUE self, VALUE symbol) {
    (void)self;
    ID id = SYM2ID(symbol);
    if (rb_is_const_id(id)) return ID2SYM(rb_intern("const"));
    if (rb_is_global_id(id)) return ID2SYM(rb_intern("global"));
    if (rb_is_instance_id(id)) return ID2SYM(rb_intern("instance"));
    if (rb_is_class_id(id)) return ID2SYM(rb_intern("class"));
    if (rb_is_local_id(id)) return ID2SYM(rb_intern("local"));
    if (rb_is_attrset_id(id)) return ID2SYM(rb_intern("attrset"));
    return Qnil;
}

void Init_idkind(void) {
    rb_define_module_function(rb_define_module("IdKind"), "of", kind, 1);
}
