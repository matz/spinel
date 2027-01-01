#include <ruby.h>

_Static_assert(RUBY_T_MASK == 0x1f, "Ruby type mask");
_Static_assert(T_MASK == RUBY_T_MASK, "type mask alias");

static VALUE type_of(VALUE self, VALUE value) {
    (void)self;
    int type = TYPE(value);
    if (!SPECIAL_CONST_P(value) && ((int)RB_BUILTIN_TYPE(value) != type || (int)BUILTIN_TYPE(value) != type))
        return Qnil;
    return INT2FIX(type);
}
static VALUE hash_p(VALUE self, VALUE value) {
    (void)self;
    return RB_TYPE_P(value, RUBY_T_HASH) ? Qtrue : Qfalse;
}
static VALUE check_hash(VALUE self, VALUE value) {
    (void)self;
    Check_Type(value, T_HASH);
    return value;
}
static VALUE check_array(VALUE self, VALUE value) {
    (void)self;
    Check_Type(value, RUBY_T_ARRAY);
    return value;
}
void Init_types(void) {
    VALUE mod = rb_define_module("CextTypes");
    rb_define_module_function(mod, "type_of", type_of, 1);
    rb_define_module_function(mod, "hash?", hash_p, 1);
    rb_define_module_function(mod, "check_hash", check_hash, 1);
    rb_define_module_function(mod, "check_array", check_array, 1);
}
