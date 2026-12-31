#include <ruby.h>
#include <ruby/encoding.h>
#include <ruby/thread.h>
#include <ruby/io.h>
#include <assert.h>

static VALUE once(int *calls) { ++*calls; return Qnil; }
int main(void) {
    SIGNED_VALUE numbers[] = {RUBY_FIXNUM_MIN, -100, -1, 0, 1, 100, RUBY_FIXNUM_MAX};
    const rb_data_type_t owned = {.function = {.dfree = RUBY_DEFAULT_FREE}};
    const rb_data_type_t borrowed = {.function = {.dfree = RUBY_NEVER_FREE}};
    assert(owned.function.dfree == RUBY_TYPED_DEFAULT_FREE);
    assert(borrowed.function.dfree == RUBY_TYPED_NEVER_FREE);
    assert(owned.function.dfree != borrowed.function.dfree);
    assert(sizeof(VALUE) == sizeof(void *));
    assert(FIXABLE(FIXNUM_MIN) && RB_FIXABLE(FIXNUM_MAX));
    assert(!FIXABLE(FIXNUM_MIN - 1) && !RB_FIXABLE(FIXNUM_MAX + 1));
    assert(NEGFIXABLE(FIXNUM_MIN) && !RB_NEGFIXABLE(FIXNUM_MIN - 1));
    assert(POSFIXABLE((VALUE)FIXNUM_MAX) && !RB_POSFIXABLE((VALUE)FIXNUM_MAX + 1));
    assert(!FIXABLE((double)(FIXNUM_MAX + 1)));
    for (size_t i = 0; i < sizeof(numbers) / sizeof(*numbers); ++i) {
        VALUE v = LONG2FIX(numbers[i]);
        assert(FIXNUM_P(v));
        assert(FIX2LONG(v) == numbers[i]);
        assert(RTEST(v));
        assert(!NIL_P(v));
        assert(!SYMBOL_P(v));
    }
    signed char byte = -1;
    assert(FIX2INT(CHR2FIX(byte)) == 255);
    assert(FIX2INT(RB_CHR2FIX(++byte)) == 0 && byte == 0);
    assert(!RTEST(Qfalse) && !RTEST(Qnil));
    assert(RTEST(Qtrue) && RTEST(Qundef));
    assert(NIL_P(Qnil) && !NIL_P(Qfalse));
    for (ID id = 0; id < 10000; ++id) {
        VALUE v = ID2SYM(id);
        assert(SYMBOL_P(v) && !FIXNUM_P(v) && RTEST(v));
        assert(SYM2ID(v) == id);
    }
    VALUE aligned_handle = (VALUE)0x1000;
    assert(!SPECIAL_CONST_P(aligned_handle) && RTEST(aligned_handle));
    assert(!FLONUM_P(aligned_handle));
    int calls = 0;
    assert(!RTEST(once(&calls)) && calls == 1);
    calls = 0;
    assert(SPECIAL_CONST_P(once(&calls)) && calls == 1);
    calls = 0;
    assert(!FLONUM_P(once(&calls)) && calls == 1);
    int n = -1;
    switch (INT2FIX(n++)) {
    case INT2FIX(-1): break;
    case INT2FIX(0): assert(0); break;
    default: assert(0);
    }
    assert(n == 0);
    rb_io_t io = {42, 0};
    assert(FPTR_TO_FD(&io) == 42);
    return 0;
}
