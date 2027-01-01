#include <ruby.h>

static VALUE parent(VALUE self, VALUE klass) { return rb_class_superclass(klass); }
static VALUE ancestors(VALUE self, VALUE klass) { return rb_mod_ancestors(klass); }
static VALUE same_parent(VALUE self, VALUE klass, VALUE want) {
    return rb_class_superclass(klass) == want ? Qtrue : Qfalse;
}
static VALUE same_head(VALUE self, VALUE klass) {
    return rb_ary_entry(rb_mod_ancestors(klass), 0) == klass ? Qtrue : Qfalse;
}
static VALUE builtins(VALUE self) {
    VALUE list = rb_ary_new();
    rb_ary_push(list, rb_class_superclass(rb_cInteger) == rb_cNumeric ? Qtrue : Qfalse);
    rb_ary_push(list, rb_ary_entry(rb_mod_ancestors(rb_cInteger), 0) == rb_cInteger ? Qtrue : Qfalse);
    rb_ary_push(list, rb_class_superclass(rb_cString) == rb_cObject ? Qtrue : Qfalse);
    rb_ary_push(list, rb_class_superclass(rb_cObject) == rb_cBasicObject ? Qtrue : Qfalse);
    rb_ary_push(list, rb_class_superclass(rb_cClass) == rb_cModule ? Qtrue : Qfalse);
    rb_ary_push(list, rb_class_superclass(rb_eArgError) == rb_eStandardError ? Qtrue : Qfalse);
    rb_ary_push(list, rb_class_superclass(rb_eStandardError) == rb_eException ? Qtrue : Qfalse);
    return list;
}
static VALUE kind(VALUE self, VALUE object, VALUE klass) { return rb_obj_is_kind_of(object, klass); }
static VALUE same(VALUE self, VALUE klass) { return klass; }
static VALUE allocate(VALUE self, VALUE klass) { return rb_obj_alloc(klass); }

void Init_ancestry(void) {
    VALUE m = rb_define_module("Ancestry");
    rb_define_module_function(m, "parent", parent, 1);
    rb_define_module_function(m, "ancestors", ancestors, 1);
    rb_define_module_function(m, "same_parent", same_parent, 2);
    rb_define_module_function(m, "same_head", same_head, 1);
    rb_define_module_function(m, "builtins", builtins, 0);
    rb_define_module_function(m, "kind", kind, 2);
    rb_define_module_function(m, "same", same, 1);
    rb_define_module_function(m, "allocate", allocate, 1);
}
