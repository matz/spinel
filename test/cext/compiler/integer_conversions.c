#include <ruby.h>
static VALUE to_int(VALUE self, VALUE v) { (void)self; return INT2NUM(NUM2INT(v)); }
static VALUE to_long(VALUE self, VALUE v) { (void)self; return LL2NUM((long long)NUM2LONG(v)); }
static VALUE to_ll(VALUE self, VALUE v) { (void)self; return LL2NUM(NUM2LL(v)); }
static VALUE to_ulong(VALUE self, VALUE v) { (void)self; return ULL2NUM((unsigned long long)NUM2ULONG(v)); }
static VALUE to_ull(VALUE self, VALUE v) { (void)self; return ULL2NUM(NUM2ULL(v)); }
void Init_integer_conversions(void) {
    VALUE m = rb_define_module("IntConv");
    rb_define_module_function(m, "int", to_int, 1);
    rb_define_module_function(m, "long", to_long, 1);
    rb_define_module_function(m, "ll", to_ll, 1);
    rb_define_module_function(m, "ulong", to_ulong, 1);
    rb_define_module_function(m, "ull", to_ull, 1);
}
