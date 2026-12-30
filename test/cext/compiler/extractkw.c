#include <ruby.h>

static VALUE split(VALUE self, VALUE hash) {
    (void)self;
    VALUE rest = hash;
    VALUE keywords = rb_extract_keywords(&rest);
    return rb_ary_new_from_args(4, keywords, rest, keywords == hash ? Qtrue : Qfalse,
                                rest == hash ? Qtrue : Qfalse);
}
void Init_extractkw(void) {
    VALUE m = rb_define_module("ExtractKw");
    rb_define_module_function(m, "split", split, 1);
}
