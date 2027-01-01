#include <ruby.h>

static VALUE copy(VALUE self, VALUE a) { return rb_ary_sort(a); }
static VALUE sort(VALUE self, VALUE a) { return rb_ary_sort_bang(a); }
static VALUE reverse(VALUE self, VALUE a) { return rb_ary_reverse(a); }
/* a block's value and a call's result reach C as typed Arrays */
static VALUE yielded_copy(VALUE self) { return rb_ary_sort(rb_yield(Qnil)); }
static VALUE yielded_sort(VALUE self) { return rb_ary_sort_bang(rb_yield(Qnil)); }
static VALUE yielded_reverse(VALUE self) { return rb_ary_reverse(rb_yield(Qnil)); }
static VALUE called_copy(VALUE self, VALUE o) { return rb_ary_sort(rb_funcall(o, rb_intern("list"), 0)); }
static VALUE called_sort(VALUE self, VALUE o) { return rb_ary_sort_bang(rb_funcall(o, rb_intern("list"), 0)); }

void Init_arysort(void) {
    VALUE m = rb_define_module("ArySort");
    rb_define_module_function(m, "copy", copy, 1);
    rb_define_module_function(m, "sort", sort, 1);
    rb_define_module_function(m, "reverse", reverse, 1);
    rb_define_module_function(m, "yielded_copy", yielded_copy, 0);
    rb_define_module_function(m, "yielded_sort", yielded_sort, 0);
    rb_define_module_function(m, "yielded_reverse", yielded_reverse, 0);
    rb_define_module_function(m, "called_copy", called_copy, 1);
    rb_define_module_function(m, "called_sort", called_sort, 1);
}
