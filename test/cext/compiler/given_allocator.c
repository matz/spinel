#include <ruby.h>

/* A class the program wrote before the extension loads: Init reads it from its
   constant and gives it the allocator and the methods of a TypedData. */
struct ledger {
  long total;
  VALUE last;
};

static void ledger_mark(void *p) { rb_gc_mark(((struct ledger *)p)->last); }

static const rb_data_type_t ledger_type = {
  "ledger", {ledger_mark, RUBY_TYPED_DEFAULT_FREE, NULL}, NULL, NULL, RUBY_TYPED_FREE_IMMEDIATELY
};

static struct ledger *ledger_of(VALUE self) {
  struct ledger *l;
  TypedData_Get_Struct(self, struct ledger, &ledger_type, l);
  return l;
}

static VALUE ledger_alloc(VALUE klass) {
  struct ledger *l;
  VALUE self = TypedData_Make_Struct(klass, struct ledger, &ledger_type, l);
  l->last = Qnil;
  return self;
}

static VALUE ledger_add(VALUE self, VALUE amount) {
  struct ledger *l = ledger_of(self);
  l->total += NUM2LONG(amount);
  l->last = rb_sprintf("added %ld", NUM2LONG(amount));
  return self;
}

static VALUE ledger_total(VALUE self) { return LONG2NUM(ledger_of(self)->total); }
static VALUE ledger_last(VALUE self) { return ledger_of(self)->last; }

void Init_given_allocator(void) {
  VALUE ledger = rb_const_get(rb_cObject, rb_intern("Ledger"));
  rb_define_alloc_func(ledger, ledger_alloc);
  rb_define_method(ledger, "add", ledger_add, 1);
  rb_define_method(ledger, "total", ledger_total, 0);
  rb_define_method(ledger, "last", ledger_last, 0);
}
