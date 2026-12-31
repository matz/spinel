#include <ruby.h>

static VALUE cPoint;

#if RUBY_INTEGER_UNIFICATION
static VALUE integer_class(VALUE self) { return rb_cInteger; }
#else
static VALUE integer_class(VALUE self) { return rb_cFixnum; }
#endif

static VALUE utf8(VALUE self) { return rb_utf8_str_new_cstr("\xc5\xbc"); }
static VALUE format_int(VALUE self, VALUE n) { return rb_sprintf("%d", NUM2INT(n)); }
static VALUE kernel(VALUE self) { return rb_mKernel; }
static VALUE frozen(VALUE self, VALUE s) { OBJ_FREEZE(s); return s; }
static VALUE point(VALUE self, VALUE options) {
  return rb_class_new_instance_kw(1, &options, cPoint, RB_PASS_KEYWORDS);
}

static VALUE format_value(VALUE self, VALUE v) {
  return rb_sprintf("%"PRIsVALUE" / %+"PRIsVALUE" %%", v, v);
}
static VALUE sized(VALUE self) { return rb_utf8_str_new("abc", 2); }
#if defined(SP_CEXT) || defined(SP_CEXT_RECORDER)
static VALUE invalid(VALUE self) { return rb_sprintf("%ls", L"x"); }
#endif

void Init_sample(void) {
  VALUE m = rb_define_module("Sample");
  rb_define_module_function(m, "integer_class", integer_class, 0);
  rb_define_module_function(m, "format_value", format_value, 1);
  rb_define_module_function(m, "sized", sized, 0);
#if defined(SP_CEXT) || defined(SP_CEXT_RECORDER)
  rb_define_module_function(m, "invalid", invalid, 0);
#endif
  cPoint = rb_define_class_under(m, "Point", rb_cObject);
  rb_define_module_function(m, "utf8", utf8, 0);
  rb_define_module_function(m, "format_int", format_int, 1);
  rb_define_module_function(m, "kernel", kernel, 0);
  rb_define_module_function(m, "frozen", frozen, 1);
  rb_define_module_function(m, "point", point, 1);
}
