#include <ruby.h>

static VALUE read_keys(VALUE self, VALUE hash, VALUE rest, VALUE extract) {
    ID keys[] = {rb_intern("a"), rb_intern("b"), rb_intern("c"), rb_intern("d")};
    VALUE values[4];
    int n = rb_get_kwargs(hash, keys, 2, RTEST(rest) ? -3 : 2, RTEST(extract) ? values : NULL);
    VALUE out = rb_ary_new();
    rb_ary_push(out, INT2FIX(n));
    if (RTEST(extract)) {
        for (int i = 0; i < 4; i++)
            rb_ary_push(out, values[i] == Qundef ? ID2SYM(rb_intern("absent")) : values[i]);
    }
    return out;
}

static VALUE options(VALUE self, VALUE hash) {
    ID keys[] = {rb_intern("a"), rb_intern("b")};
    VALUE values[2] = {Qnil, Qnil};
    int n = rb_get_kwargs(hash, keys, 0, 2, values);
    return rb_ary_new_from_args(3, INT2FIX(n), values[0] == Qundef ? Qtrue : Qfalse,
                                values[1] == Qundef ? Qtrue : Qfalse);
}

void Init_getkw(void) {
    VALUE mod = rb_define_module("GetKw");
    rb_define_module_function(mod, "options", options, 1);
    rb_define_module_function(mod, "read", read_keys, 3);
}
