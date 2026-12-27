#include <ruby.h>

static VALUE kept = Qnil;

static VALUE add(VALUE self, VALUE ary, VALUE x) { (void)self; return rb_ary_push(ary, x); }
static VALUE add_all(VALUE self, VALUE ary, VALUE more) {
  (void)self;
  for (long i = 0; i < RARRAY_LEN(more); i++) rb_ary_push(ary, rb_ary_entry(more, i));
  return ary;
}
static VALUE put(VALUE self, VALUE hash, VALUE k, VALUE x) { (void)self; return rb_hash_aset(hash, k, x); }
static VALUE keep(VALUE self, VALUE ary) { (void)self; kept = ary; return Qnil; }
static VALUE kept_ary(VALUE self) { (void)self; return kept; }
static VALUE keep_more(VALUE self, VALUE x) { (void)self; rb_ary_push(kept, x); return Qnil; }
static VALUE hand(VALUE self, VALUE ary) { (void)self; return rb_yield(ary); }
static VALUE each(VALUE self, VALUE ary) {
  (void)self;
  for (long i = 0; i < RARRAY_LEN(ary); i++) rb_yield(rb_ary_entry(ary, i));
  return Qnil;
}
static VALUE hand_kept(VALUE self) { (void)self; return rb_yield(kept); }
static VALUE rest_each(int argc, VALUE *argv, VALUE self) {
  (void)self;
  for (int i = 0; i < argc; i++) rb_yield_values(2, argv[i], INT2FIX(i));
  return Qnil;
}
void Init_kept_arrays(void) {
  rb_global_variable(&kept);
  VALUE m = rb_define_module("CextKept");
  rb_define_module_function(m, "add", add, 2);
  rb_define_module_function(m, "add_all", add_all, 2);
  rb_define_module_function(m, "put", put, 3);
  rb_define_module_function(m, "keep", keep, 1);
  rb_define_module_function(m, "kept_ary", kept_ary, 0);
  rb_define_module_function(m, "keep_more", keep_more, 1);
  rb_define_module_function(m, "hand", hand, 1);
  rb_define_module_function(m, "each", each, 1);
  rb_define_module_function(m, "hand_kept", hand_kept, 0);
  rb_define_module_function(m, "rest_each", rest_each, -1);
}
