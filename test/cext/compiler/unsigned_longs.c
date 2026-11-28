#include <ruby.h>
static VALUE to_ulong(VALUE self, VALUE v) { (void)self; return ULL2NUM((unsigned long long)NUM2ULONG(v)); }
static VALUE to_ull(VALUE self, VALUE v) { (void)self; return ULL2NUM(NUM2ULL(v)); }
void Init_unsigned_longs(void) {
    VALUE m = rb_define_module("Ulongs");
    rb_define_module_function(m, "ulong", to_ulong, 1);
    rb_define_module_function(m, "ull", to_ull, 1);
}
