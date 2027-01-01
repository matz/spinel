#include <ruby.h>

static VALUE numbers(VALUE self) {
    st_table *t = st_init_numtable();
    VALUE out = rb_ary_new();
    st_data_t v = 77, k = 2;
    rb_ary_push(out, INT2NUM(st_insert(t, 0, 10)));
    rb_ary_push(out, INT2NUM(st_insert(t, 0, 11)));
    rb_ary_push(out, INT2NUM(st_lookup(t, 0, &v)));
    rb_ary_push(out, LONG2NUM((long)v));
    rb_ary_push(out, INT2NUM(st_lookup(t, 9, &v)));
    rb_ary_push(out, LONG2NUM((long)v));
    st_add_direct(t, k, 42);
    rb_ary_push(out, INT2NUM(st_is_member(t, k)));
    rb_ary_push(out, INT2NUM(st_delete(t, &k, &v)));
    rb_ary_push(out, LONG2NUM((long)v));
    rb_ary_push(out, INT2NUM(st_delete(t, &k, &v)));
    rb_ary_push(out, LONG2NUM((long)v));
    rb_ary_push(out, LONG2NUM((long)t->num_entries));
    st_clear(t);
    rb_ary_push(out, INT2NUM(st_lookup(t, 0, 0)));
    st_insert(t, (st_data_t)-1, 0);
    rb_ary_push(out, INT2NUM(st_is_member(t, (st_data_t)-1)));
    st_free_table(t);
    return out;
}

static VALUE growth(VALUE self) {
    st_table *t = st_init_numtable_with_size(4);
    long sum = 0;
    for (st_data_t i = 0; i < 1024; i++) st_insert(t, 8 * i, i);
    for (st_data_t i = 0; i < 1024; i += 2) {
        st_data_t key = 8 * i;
        st_delete(t, &key, 0);
    }
    for (st_data_t i = 0; i < 1024; i += 2) st_insert(t, 8 * i, 2 * i);
    for (st_data_t i = 0, v; i < 1024; i++)
        if (st_lookup(t, 8 * i, &v)) sum += (long)v;
    long count = (long)t->num_entries;
    st_free_table(t);
    return rb_ary_new_from_args(2, LONG2NUM(count), LONG2NUM(sum));
}

void Init_numtable(void) {
    VALUE m = rb_define_module("NumberTable");
    rb_define_module_function(m, "numbers", numbers, 0);
    rb_define_module_function(m, "growth", growth, 0);
}
