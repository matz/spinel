#include <ruby.h>

void Init_nestedid(void) {
    VALUE root = rb_define_module("NestedId");
    ID space = rb_intern("Space");
    VALUE mod = rb_define_module_id_under(root, space);
    VALUE base = rb_define_class_under(mod, "Base", rb_cObject);
    ID box = rb_intern("Box");
    VALUE klass = rb_define_class_id_under(mod, box, base);
    VALUE again = rb_define_module_id_under(root, space);
    VALUE same = rb_define_class_id_under(again, box, base);
    rb_define_const(klass, "SAME", mod == again && klass == same ? Qtrue : Qfalse);
}
