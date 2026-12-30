#include <ruby.h>

static int flags_of(VALUE names) {
    int flags = 0;
    const char *s = StringValueCStr(names);
    for (; *s; s++) switch (*s) {
    case 'M': flags |= INTEGER_PACK_MSWORD_FIRST; break;
    case 'L': flags |= INTEGER_PACK_LSWORD_FIRST; break;
    case 'm': flags |= INTEGER_PACK_MSBYTE_FIRST; break;
    case 'l': flags |= INTEGER_PACK_LSBYTE_FIRST; break;
    case 'n': flags |= INTEGER_PACK_NATIVE_BYTE_ORDER; break;
    case '2': flags |= INTEGER_PACK_2COMP; break;
    }
    return flags;
}
static VALUE pack(VALUE self, VALUE value, VALUE words, VALUE size, VALUE names) {
    unsigned char buf[32];
    size_t count = NUM2SIZET(words), width = NUM2SIZET(size);
    if (width && count > sizeof buf / width) rb_raise(rb_eArgError, "too many bytes");
    int sign = rb_integer_pack(value, buf, count, width, 0, flags_of(names));
    return rb_ary_new_from_args(2, INT2NUM(sign), rb_str_new((char *)buf, count * width));
}

void Init_packing(void) {
    VALUE mod = rb_define_module("Packing");
    rb_define_module_function(mod, "pack", pack, 4);
}
