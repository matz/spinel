#include <ruby.h>

void Init_inittables(void) {
    VALUE mod = rb_define_module("InitTables");
    VALUE names = rb_ary_new();
    rb_ary_push(names, rb_obj_freeze(rb_str_new_cstr("one")));
    rb_ary_store(names, 2, ID2SYM(rb_intern("two")));
    VALUE table = rb_hash_new_capa(1);
    VALUE saved = rb_hash_aset(table, INT2FIX(1), rb_obj_freeze(names));
    VALUE pair = rb_ary_new_from_args(2, saved, names);
    VALUE list = rb_ary_new_capa(1);
    rb_ary_push(list, rb_ary_new_from_values(1, &pair));
    rb_define_const(mod, "LIST", list);
    rb_define_const(mod, "TABLE", rb_hash_freeze(table));
}
