#include <ruby.h>

static VALUE classify(VALUE self) {
    VALUE rows = rb_ary_new();
    for (int c = -1; c <= 256; c++) {
        int flags = ISALPHA(c) | (ISDIGIT(c) << 1) | (ISALNUM(c) << 2) | (ISXDIGIT(c) << 3)
            | (ISUPPER(c) << 4) | (ISLOWER(c) << 5) | (ISSPACE(c) << 6);
        rb_ary_push(rows, INT2FIX(flags));
        rb_ary_push(rows, INT2FIX(TOLOWER(c)));
        rb_ary_push(rows, INT2FIX(TOUPPER(c)));
    }
    return rows;
}

void Init_asciitest(void) {
    VALUE mod = rb_define_module("AsciiTest");
    rb_define_module_function(mod, "classify", classify, 0);
}
