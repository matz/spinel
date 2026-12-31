#include <ruby.h>

static VALUE emit(VALUE self, VALUE number) {
    (void)self;
    int n = NUM2INT(number);
    rb_category_warn(RB_WARN_CATEGORY_DEPRECATED, "old %d", n);
    rb_category_warn(RB_WARN_CATEGORY_EXPERIMENTAL, "new %d", n);
    rb_category_warn(RB_WARN_CATEGORY_PERFORMANCE, "slow %d", n);
    rb_category_warning(RB_WARN_CATEGORY_EXPERIMENTAL, "verbose %d", n);
    return Qnil;
}

void Init_categories(void) {
    rb_define_module_function(rb_define_module("Categories"), "emit", emit, 1);
}
