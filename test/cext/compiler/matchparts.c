#include <ruby.h>

#include <ruby/re.h>

static VALUE capture(VALUE self, VALUE match, VALUE index) {
    (void)self;
    return rb_reg_nth_match(NUM2INT(index), match);
}
static VALUE parts(VALUE self, VALUE match) {
    (void)self;
    VALUE out = rb_ary_new();
    rb_ary_push(out, rb_reg_match_pre(match));
    rb_ary_push(out, rb_reg_last_match(match));
    rb_ary_push(out, rb_reg_match_post(match));
    rb_ary_push(out, rb_reg_match_last(match));
    return out;
}
void Init_matchparts(void) {
    VALUE m = rb_define_module("MatchParts");
    rb_define_module_function(m, "capture", capture, 2);
    rb_define_module_function(m, "parts", parts, 1);
}
