/* The object and class queries msgpack uses. */
#include <ruby.h>
#include <ruby/encoding.h>

static VALUE flag(int b) { return b ? Qtrue : Qfalse; }

static VALUE identity(VALUE self, VALUE v) { return rb_obj_id(v); }
static VALUE frozen_p(VALUE self, VALUE v) {
    return rb_ary_new_from_args(3, flag(OBJ_FROZEN(v) != 0), flag(SPECIAL_CONST_P(v) || RB_OBJ_FROZEN_RAW(v)), rb_obj_frozen_p(v));
}
static VALUE class_names(VALUE self, VALUE v) {
    return rb_ary_new_from_args(3, rb_class_of(v), rb_str_new_cstr(rb_obj_classname(v)), flag(rb_class_of(v) == rb_cString));
}
static VALUE inherited(VALUE self, VALUE a, VALUE b) { return rb_class_inherited_p(a, b); }
static VALUE instance(VALUE self, VALUE v, VALUE klass) { return rb_obj_is_instance_of(v, klass); }
static VALUE is_proc(VALUE self, VALUE v) { return rb_obj_is_proc(v); }
static VALUE kind_of(VALUE self, VALUE v, VALUE klass) { return rb_obj_is_kind_of(v, klass); }
static VALUE string_type(VALUE self, VALUE v) { return rb_check_string_type(v); }
static VALUE interned(VALUE self, VALUE empty) {
    if (RB_UNLIKELY(RTEST(empty))) return ID2SYM(rb_intern3("", 0, rb_utf8_encoding()));
    return ID2SYM(rb_intern3("abc", 3, rb_utf8_encoding()));
}
static VALUE constants(VALUE self) {
    return rb_ary_new_from_args(4, rb_cSymbol, rb_cNumeric, rb_eEOFError, rb_eFrozenError);
}
static VALUE end_of_file(VALUE self) { rb_raise(rb_eEOFError, "no more"); return Qnil; }
static VALUE is_frozen(VALUE self) { rb_raise(rb_eFrozenError, "it is frozen"); return Qnil; }

void Init_object_queries(void) {
    VALUE m = rb_define_module("ObjectQueries");
    rb_define_module_function(m, "identity", identity, 1);
    rb_define_module_function(m, "frozen_p", frozen_p, 1);
    rb_define_module_function(m, "class_names", class_names, 1);
    rb_define_module_function(m, "inherited", inherited, 2);
    rb_define_module_function(m, "instance", instance, 2);
    rb_define_module_function(m, "is_proc", is_proc, 1);
    rb_define_module_function(m, "kind_of", kind_of, 2);
    rb_define_module_function(m, "string_type", string_type, 1);
    rb_define_module_function(m, "interned", interned, 1);
    rb_define_module_function(m, "constants", constants, 0);
    rb_define_module_function(m, "end_of_file", end_of_file, 0);
    rb_define_module_function(m, "is_frozen", is_frozen, 0);
}
