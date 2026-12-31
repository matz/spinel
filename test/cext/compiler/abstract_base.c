#include <ruby.h>

/* a base class without an allocator, as Numo::NArray, whose subclasses have one each */
typedef struct { long value; int kind; } Cell;
static const rb_data_type_t cell_type = {"cell", {0, RUBY_TYPED_DEFAULT_FREE, 0,}, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY};
static Cell *cell(VALUE v) { Cell *c; TypedData_Get_Struct(v, Cell, &cell_type, c); return c; }

static VALUE make(VALUE klass, int kind) {
    Cell *c;
    VALUE v = TypedData_Make_Struct(klass, Cell, &cell_type, c);
    c->kind = kind;
    return v;
}
static VALUE long_alloc(VALUE klass) { return make(klass, 1); }
static VALUE short_alloc(VALUE klass) { return make(klass, 2); }
static VALUE base_initialize(VALUE self, VALUE value) { cell(self)->value = NUM2LONG(value); return self; }
static VALUE base_copy(VALUE self, VALUE other) { cell(self)->value = cell(other)->value + 100; return self; }
static VALUE base_read(VALUE self) { return rb_ary_new_from_args(2, LONG2NUM(cell(self)->value), INT2FIX(cell(self)->kind)); }
static VALUE base_of(VALUE klass, VALUE value) { return rb_class_new_instance(1, &value, klass); }

void Init_abstract_base(void) {
    VALUE base = rb_define_class("AbstractBase", rb_cObject);
    rb_undef_alloc_func(base);
    rb_define_method(base, "initialize", base_initialize, 1);
    rb_define_method(base, "initialize_copy", base_copy, 1);
    rb_define_method(base, "read", base_read, 0);
    rb_define_singleton_method(base, "of", base_of, 1);
    rb_define_class("AbstractBare", base);
    VALUE lo = rb_define_class("LongCell", base), sh = rb_define_class("ShortCell", base);
    rb_define_alloc_func(lo, long_alloc);
    rb_define_alloc_func(sh, short_alloc);
}
