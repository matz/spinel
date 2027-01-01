#define RUBY_UNTYPED_DATA_WARNING 0
#include <ruby.h>

typedef struct { VALUE held; int count; } Item;
static int marked, freed;
static void mark_item(void *ptr) {
    marked++;
    rb_gc_mark(((Item *)ptr)->held);
}
static void free_item(void *ptr) {
    freed++;
    xfree(ptr);
}
static VALUE allocate_item(VALUE klass) {
    Item *ptr;
    VALUE obj = Data_Make_Struct(klass, Item, mark_item, free_item, ptr);
    ptr->held = Qnil;
    return obj;
}
static VALUE wrap_item(VALUE klass, VALUE held) {
    Item *ptr = ALLOC(Item);
    ptr->held = held;
    ptr->count = 7;
    return Data_Wrap_Struct(klass, mark_item, free_item, ptr);
}
static VALUE plain_item(VALUE klass) {
    Item *ptr;
    VALUE obj = Data_Make_Struct(klass, Item, NULL, RUBY_DEFAULT_FREE, ptr);
    ptr->held = Qtrue;
    return obj;
}
static VALUE read_item(VALUE self) {
    Item *ptr;
    Data_Get_Struct(self, Item, ptr);
    return rb_ary_new_from_args(2, ptr->held, INT2NUM(ptr->count));
}
static const rb_data_type_t item_type = { "Item", { NULL, RUBY_DEFAULT_FREE, NULL }, NULL, NULL, 0 };
static VALUE check_item(VALUE self) {
    rb_check_typeddata(self, &item_type);
    return Qnil;
}
static VALUE callbacks(VALUE klass) {
    return marked && freed ? Qtrue : Qfalse;
}
void Init_untyped(void) {
    VALUE klass = rb_define_class("DataItem", rb_cObject);
    rb_define_alloc_func(klass, allocate_item);
    rb_define_singleton_method(klass, "plain", plain_item, 0);
    rb_define_singleton_method(klass, "wrap", wrap_item, 1);
    rb_define_singleton_method(klass, "callbacks", callbacks, 0);
    rb_define_method(klass, "read", read_item, 0);
    rb_define_method(klass, "check", check_item, 0);
}
