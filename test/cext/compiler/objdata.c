#include <ruby.h>

struct holder { VALUE last; int slot; };
static VALUE shared = Qnil;
static int freed, twice, made;
static char done[8192];
static void mark_holder(void *p) { rb_gc_mark(((struct holder *)p)->last); }
static void free_holder(void *p) {
    /* (kept, for a second free of one holder to be counted) */
    int slot = ((struct holder *)p)->slot;
    if (done[slot]++) twice++;
    freed++;
}
static const rb_data_type_t type = {
    "holder", {mark_holder, free_holder, NULL}, NULL, NULL, RUBY_TYPED_FREE_IMMEDIATELY
};

static VALUE make_holder(VALUE klass) {
    struct holder *h;
    VALUE v = TypedData_Make_Struct(klass, struct holder, &type, h);
    h->last = Qnil;
    h->slot = made++;
    return v;
}
static VALUE make(VALUE self) { return make_holder(rb_cObject); }
static VALUE swap(VALUE self, VALUE object, VALUE note) {
    if (NIL_P(object)) {
        if (NIL_P(shared)) shared = make_holder(0);
        object = shared;
    }
    struct holder *h;
    TypedData_Get_Struct(object, struct holder, &type, h);
    VALUE before = h->last;
    h->last = note;
    return before;
}
static VALUE data_p(VALUE self, VALUE v) { return RB_TYPE_P(v, T_DATA) ? Qtrue : Qfalse; }
static VALUE count_twice(VALUE self) { return INT2NUM(twice); }
static VALUE freed_p(VALUE self) { return freed ? Qtrue : Qfalse; }
void Init_objdata(void) {
    VALUE m = rb_define_module("ObjData");
    rb_gc_register_address(&shared);
    rb_define_singleton_method(m, "make", make, 0);
    rb_define_singleton_method(m, "swap", swap, 2);
    rb_define_singleton_method(m, "data?", data_p, 1);
    rb_define_singleton_method(m, "freed?", freed_p, 0);
    rb_define_singleton_method(m, "count_twice", count_twice, 0);
}
