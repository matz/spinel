#include <ruby.h>

static st_index_t saved;

static VALUE matches(VALUE self, VALUE bytes) {
    st_index_t h = rb_memhash(RSTRING_PTR(bytes), RSTRING_LEN(bytes));
    return h == saved ? Qtrue : Qfalse;
}

void Init_memhash(void) {
    saved = rb_memhash(&"xkey\0tail"[1], 8);
    rb_define_module_function(rb_define_module("MemHash"), "matches", matches, 1);
}
