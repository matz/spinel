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

/* a walk whose callback inserts until the table rebuilds, and deletes */
static st_table *walked;
static int visit(st_data_t key, st_data_t value, st_data_t out) {
    (void)value;
    rb_ary_push((VALUE)out, LONG2NUM((long)key));
    if (key == 0) {
        for (st_data_t k = 100; k < 120; k++) st_insert(walked, k, k);
        return ST_DELETE;
    }
    return key == 105 ? ST_STOP : ST_CONTINUE;
}
static VALUE walk(VALUE self) {
    VALUE out = rb_ary_new();
    walked = st_init_numtable();
    for (st_data_t i = 0; i < 8; i++) st_insert(walked, i, i);
    st_foreach(walked, visit, (st_data_t)out);
    rb_ary_push(out, LONG2NUM((long)walked->num_entries));
    rb_ary_push(out, INT2NUM(st_is_member(walked, 0)));
    st_free_table(walked);
    return out;
}

void Init_numtable(void) {
    VALUE m = rb_define_module("NumberTable");
    rb_define_module_function(m, "numbers", numbers, 0);
    rb_define_module_function(m, "growth", growth, 0);
    rb_define_module_function(m, "walk", walk, 0);
}
