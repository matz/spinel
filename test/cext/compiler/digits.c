#include <ruby.h>

#include <ruby/util.h>

static VALUE digits(VALUE self, VALUE text) {
    const char *s = StringValueCStr(text);
    size_t hex_used, oct_used, base_used;
    int overflow;
    int hex = scan_hex(s, 4, &hex_used), oct = scan_oct(s, 3, &oct_used);
    unsigned long scanned = ruby_scan_digits(s, -1, 36, &base_used, &overflow);
    return rb_ary_new_from_args(8, INT2NUM(hex), SIZET2NUM(hex_used), INT2NUM(oct), SIZET2NUM(oct_used),
        overflow ? Qtrue : ULONG2NUM(scanned), SIZET2NUM(base_used), rb_str_new_cstr(s + base_used),
        INT2FIX(ruby_digit36_to_number_table[(unsigned char)*s]));
}
static VALUE bounded(VALUE self, VALUE text, VALUE limit) {
    size_t used;
    int overflow;
    unsigned long n = ruby_scan_digits(StringValueCStr(text), NUM2INT(limit), 10, &used, &overflow);
    return rb_ary_new_from_args(3, ULONG2NUM(n), SIZET2NUM(used), overflow ? Qtrue : Qfalse);
}
static VALUE hexes(VALUE self) { return rb_str_new_cstr(ruby_hexdigits); }

void Init_digits(void) {
    VALUE m = rb_define_module("Digits");
    rb_define_module_function(m, "scan", digits, 1);
    rb_define_module_function(m, "bounded", bounded, 2);
    rb_define_module_function(m, "hexes", hexes, 0);
}
