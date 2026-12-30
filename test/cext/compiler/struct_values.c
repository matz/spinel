/* The Struct functions msgpack makes and reads its ExtensionValue with. */
#include <ruby.h>

static VALUE cPair;

static VALUE make(VALUE self, VALUE type, VALUE payload) { return rb_struct_new(cPair, type, payload); }
static VALUE parts(VALUE self, VALUE pair) {
    return rb_ary_new_from_args(2, RSTRUCT_GET(pair, 0), RSTRUCT_GET(pair, 1));
}

static VALUE read_at(VALUE self, VALUE s, VALUE key) { return rb_struct_aref(s, key); }
static VALUE write_at(VALUE self, VALUE s, VALUE key, VALUE value) { return rb_struct_aset(s, key, value); }
static VALUE member(VALUE self, VALUE s, VALUE name) { return rb_struct_getmember(s, SYM2ID(name)); }

static VALUE describe(VALUE self, VALUE s) {
    VALUE members = rb_struct_members(s), names = rb_struct_s_members(rb_obj_class(s));
    return rb_ary_new_from_args(3, rb_struct_size(s), rb_ary_subseq(members, 0, RARRAY_LEN(members)),
                                rb_ary_subseq(names, 0, RARRAY_LEN(names)));
}

static VALUE alloc(VALUE self, VALUE klass, VALUE values) {
    (void)self;
    return rb_struct_alloc(klass, values);
}

static VALUE alloc_from(VALUE self, VALUE klass, VALUE holder) {
    (void)self;
    return rb_struct_alloc(klass, rb_funcall(holder, rb_intern("list"), 0));
}

void Init_struct_values(void) {
    VALUE m = rb_define_module("StructValues");
    cPair = rb_struct_define(NULL, "type", "payload", NULL);
    rb_define_const(m, "Pair", cPair);
    rb_define_const(m, "VERSION", rb_str_new_cstr("1"));
    rb_define_module_function(m, "make", make, 2);
    rb_define_module_function(m, "read_at", read_at, 2);
    rb_define_module_function(m, "write_at", write_at, 3);
    rb_define_module_function(m, "member", member, 2);
    rb_define_module_function(m, "describe", describe, 1);
    rb_define_module_function(m, "parts", parts, 1);
    rb_define_module_function(m, "alloc", alloc, 2);
    rb_define_module_function(m, "alloc_from", alloc_from, 2);
}
