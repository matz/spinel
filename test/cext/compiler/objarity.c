#include <ruby.h>

static VALUE arity(VALUE self, VALUE obj, VALUE name) {
    return INT2NUM(rb_obj_method_arity(obj, SYM2ID(name)));
}

/* arguments may have any name, the old locals of the macro too */
static VALUE arity_of(VALUE self, VALUE sp_ma_obj_, VALUE name) {
    ID sp_ma_id_ = SYM2ID(name);
    return INT2NUM(rb_obj_method_arity(sp_ma_obj_, sp_ma_id_));
}

static VALUE arity_named(VALUE self, VALUE spinel_record_ma_obj, VALUE name) {
    ID spinel_record_ma_id = SYM2ID(name);
    return INT2NUM(rb_obj_method_arity(spinel_record_ma_obj, spinel_record_ma_id));
}

static VALUE arity_held(VALUE self, VALUE spinel_record_held_obj, VALUE name) {
    ID spinel_record_held_id = SYM2ID(name);
    return INT2NUM(rb_obj_method_arity(spinel_record_held_obj, spinel_record_held_id));
}

void Init_objarity(void) {
    VALUE mod = rb_define_module("ObjectArity");
    rb_define_module_function(mod, "arity", arity, 2);
    rb_define_module_function(mod, "arity_of", arity_of, 2);
    rb_define_module_function(mod, "arity_named", arity_named, 2);
    rb_define_module_function(mod, "arity_held", arity_held, 2);
}
