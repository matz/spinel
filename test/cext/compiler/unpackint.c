#include <ruby.h>

static VALUE unpack(VALUE self, VALUE bytes, VALUE size, VALUE skip, VALUE names) {
    (void)self;
    int flags = 0;
    for (const char *s = StringValueCStr(names); *s; s++) switch (*s) {
    case 'M': flags |= INTEGER_PACK_MSWORD_FIRST; break;
    case 'L': flags |= INTEGER_PACK_LSWORD_FIRST; break;
    case 'm': flags |= INTEGER_PACK_MSBYTE_FIRST; break;
    case 'l': flags |= INTEGER_PACK_LSBYTE_FIRST; break;
    case 'n': flags |= INTEGER_PACK_NATIVE_BYTE_ORDER; break;
    case '2': flags |= INTEGER_PACK_2COMP; break;
    case '-': flags |= INTEGER_PACK_NEGATIVE; break;
    case 'b': flags |= INTEGER_PACK_FORCE_BIGNUM; break;
    case 'g': flags |= INTEGER_PACK_FORCE_GENERIC_IMPLEMENTATION; break;
    }
    size_t width = NUM2LONG(size);
    size_t count = width ? RSTRING_LEN(bytes) / width : 0;
    return rb_integer_unpack(RSTRING_PTR(bytes), count, width, NUM2LONG(skip), flags);
}

void Init_unpackint(void) {
    VALUE m = rb_define_module("UnpackInt");
    rb_define_module_function(m, "unpack", unpack, 4);
}
