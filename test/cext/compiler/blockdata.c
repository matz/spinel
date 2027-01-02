#include <ruby.h>

typedef struct { long count; VALUE first; } Memo;
static Memo *expected;
static VALUE remember(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) {
    (void)argc; (void)argv; (void)blockarg;
    if ((Memo *)data != expected) rb_raise(rb_eRuntimeError, "missing callback data");
    Memo *memo = (Memo *)data;
    if (!memo->count++) memo->first = rb_str_plus(item, rb_str_new_cstr("!"));
    rb_gc_start();
    return Qnil;
}
static VALUE walk(VALUE self, VALUE list) {
    (void)self;
    Memo memo = {0, Qnil};
    expected = &memo;
    rb_block_call(list, rb_intern("each"), 0, NULL, remember, (VALUE)&memo);
    expected = NULL;
    rb_gc_start();
    return rb_ary_new_from_args(2, LONG2FIX(memo.count), memo.first);
}
static VALUE remember_any(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) {
    (void)argc; (void)argv; (void)blockarg;
    Memo *memo = (Memo *)data;
    if (!memo->count++) memo->first = rb_str_plus(item, rb_str_new_cstr("."));
    return Qnil;
}
/* the saved String outlives a callback left by rb_iter_break, whatever
   frames the unwind crosses, and an outer callback that returns */
static VALUE find(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) {
    (void)argc; (void)argv; (void)blockarg;
    Memo *memo = (Memo *)data;
    memo->first = rb_str_plus(item, rb_str_new_cstr("?"));
    rb_iter_break();
}
static VALUE first_of(VALUE list, Memo *memo) {
    rb_block_call(list, rb_intern("each"), 0, NULL, find, (VALUE)memo);
    rb_gc_start();
    return Qnil;
}
static VALUE broken(VALUE self, VALUE list) {
    (void)self;
    Memo memo = {0, Qnil};
    first_of(list, &memo);
    for (int i = 0; i < 100; i++) rb_str_new_cstr("garbage garbage garbage");
    rb_gc_start();
    return memo.first;
}
static VALUE inner(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) {
    (void)argc; (void)argv; (void)blockarg;
    VALUE pair = rb_ary_new_from_args(1, item);
    Memo *memo = (Memo *)rb_num2ulong(data);
    rb_block_call(pair, rb_intern("each"), 0, NULL, remember_any, (VALUE)memo);
    return Qnil;
}
static VALUE nested(VALUE self, VALUE list) {
    (void)self;
    Memo memo = {0, Qnil};
    rb_block_call(list, rb_intern("each"), 0, NULL, inner, rb_ull2inum((uintptr_t)&memo));
    for (int i = 0; i < 100; i++) rb_str_new_cstr("garbage garbage garbage");
    rb_gc_start();
    return memo.first;
}
/* the iterating method is a C method too: its return gives back none of the
   pins of the method that owns the memo */
static VALUE each_of(VALUE self, VALUE list) {
    (void)self;
    for (long i = 0; i < RARRAY_LEN(list); i++) rb_yield(rb_ary_entry(list, i));
    return Qnil;
}
static VALUE through(VALUE self, VALUE list) {
    Memo memo = {0, Qnil};
    rb_block_call(self, rb_intern("each_of"), 1, &list, remember_any, (VALUE)&memo);
    for (int i = 0; i < 100; i++) rb_str_new_cstr("garbage garbage garbage");
    rb_gc_start();
    return memo.first;
}
/* a proc with C data outlives the method that made it; it saves into the
     memo of whoever calls it next */
  static Memo *target;
  static VALUE save_target(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) {
      (void)argc; (void)argv; (void)blockarg; (void)data;
      if (target) target->first = rb_str_plus(item, rb_str_new_cstr("."));
      return Qnil;
  }
  static VALUE lasting(VALUE self) {
      (void)self;
      static int anchor;
      return rb_proc_new(save_target, (VALUE)&anchor);
  }
  static VALUE replay(VALUE self, VALUE block, VALUE item) {
      (void)self;
      Memo memo = {0, Qnil};
      target = &memo;
      rb_funcall(block, rb_intern("call"), 1, item);
      target = NULL;
      for (int i = 0; i < 100; i++) rb_str_new_cstr("garbage garbage garbage");
      rb_gc_start();
      return memo.first;
  }
/* the callback hands each item to Ruby, which may leave it in any way */
static VALUE hand_on(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) {
    (void)argc; (void)argv; (void)blockarg;
    Memo *memo = (Memo *)data;
    memo->first = rb_str_plus(item, rb_str_new_cstr("*"));
    rb_yield(item);
    return Qnil;
}
static VALUE pause_each(VALUE self, VALUE list) {
    (void)self;
    Memo memo = {0, Qnil};
    rb_block_call(list, rb_intern("each"), 0, NULL, hand_on, (VALUE)&memo);
    for (int i = 0; i < 100; i++) rb_str_new_cstr("garbage garbage garbage");
    rb_gc_start();
    return memo.first;
}
/* two calls under way at once run one proc, each for its own memo */
static VALUE overlap(VALUE self, VALUE block, VALUE item) {
    (void)self;
    Memo memo = {0, Qnil};
    target = &memo;
    rb_funcall(block, rb_intern("call"), 1, item);
    rb_yield(Qnil);
    for (int i = 0; i < 100; i++) rb_str_new_cstr("garbage garbage garbage");
    rb_gc_start();
    return memo.first;
}
/* the proc runs in a C method under the one that owns the memo */
static VALUE run_block(VALUE self, VALUE block, VALUE item) {
    (void)self;
    return rb_funcall(block, rb_intern("call"), 1, item);
}
static VALUE under(VALUE self, VALUE block, VALUE item) {
    Memo memo = {0, Qnil};
    target = &memo;
    rb_funcall(self, rb_intern("run_block"), 2, block, item);
    target = NULL;
    for (int i = 0; i < 100; i++) rb_str_new_cstr("garbage garbage garbage");
    rb_gc_start();
    return memo.first;
}
void Init_blockdata(void) {
    VALUE m = rb_define_module("BlockData");
    rb_define_module_function(m, "walk", walk, 1);
    rb_define_module_function(m, "overlap", overlap, 2);
    rb_define_module_function(m, "run_block", run_block, 2);
    rb_define_module_function(m, "under", under, 2);
    rb_define_module_function(m, "lasting", lasting, 0);
    rb_define_module_function(m, "replay", replay, 2);
    rb_define_module_function(m, "pause", pause_each, 1);
    rb_define_module_function(m, "each_of", each_of, 1);
    rb_define_module_function(m, "through", through, 1);
    rb_define_module_function(m, "broken", broken, 1);
    rb_define_module_function(m, "nested", nested, 1);
}
