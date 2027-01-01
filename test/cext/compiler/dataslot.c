#include <ruby.h>

struct counter { long n; };
static const rb_data_type_t type = {"Counter", {0, RUBY_TYPED_DEFAULT_FREE, 0}, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY};

static VALUE allocate(VALUE klass) {
    struct counter *p;
    VALUE obj = TypedData_Make_Struct(klass, struct counter, &type, p);
    p->n = 17;
    return obj;
}

static VALUE detach(VALUE self) {
    struct counter *p = RTYPEDDATA_DATA(self);
    DATA_PTR(self) = NULL;
    int empty = RTYPEDDATA_GET_DATA(self) == NULL;
    RTYPEDDATA_DATA(self) = p;
    return rb_ary_new_from_args(3, LONG2NUM(p->n), empty ? Qtrue : Qfalse,
                                rb_check_typeddata(self, &type) == p ? Qtrue : Qfalse);
}

void Init_dataslot(void) {
    VALUE klass = rb_define_class("DataSlot", rb_cObject);
    rb_define_alloc_func(klass, allocate);
    rb_define_method(klass, "detach", detach, 0);
}
