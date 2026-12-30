#include "ruby.h"

typedef struct { int n; } Box;
static const rb_data_type_t box_type = { "cext/Box", { 0, RUBY_TYPED_DEFAULT_FREE, 0 }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY };
static const rb_data_type_t special_type = { "cext/Special", { 0, RUBY_TYPED_DEFAULT_FREE, 0 }, &box_type, 0, RUBY_TYPED_FREE_IMMEDIATELY };
static const rb_data_type_t lid_type = { "cext/Lid", { 0, RUBY_TYPED_DEFAULT_FREE, 0 }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY };

static VALUE make(VALUE klass, const rb_data_type_t *type) {
    Box *box;
    VALUE obj = TypedData_Make_Struct(klass, Box, type, box);
    box->n = 7;
    return obj;
}
static VALUE box_alloc(VALUE klass) { return make(klass, &box_type); }
static VALUE special_alloc(VALUE klass) { return make(klass, &special_type); }
static VALUE lid_alloc(VALUE klass) { return make(klass, &lid_type); }
static VALUE typed_get(VALUE self, VALUE obj) {
    Box *box;
    TypedData_Get_Struct(obj, Box, &box_type, box);
    return INT2NUM(box->n);
}
static VALUE typed_special(VALUE self, VALUE obj) {
    return INT2NUM(((Box *)rb_check_typeddata(obj, &special_type))->n);
}

void Init_typed_errors(void) {
    VALUE mod = rb_define_module("CextTypedErrors");
    rb_define_alloc_func(rb_define_class_under(mod, "Box", rb_cObject), box_alloc);
    rb_define_alloc_func(rb_define_class_under(mod, "Special", rb_cObject), special_alloc);
    rb_define_alloc_func(rb_define_class_under(mod, "Lid", rb_cObject), lid_alloc);
    rb_define_singleton_method(mod, "get", typed_get, 1);
    rb_define_singleton_method(mod, "special", typed_special, 1);
}
