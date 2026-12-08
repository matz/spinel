# spinel: int64
# %c converts a value that is no String as NUM2INT does: nil, a Symbol or
# true is the TypeError, a Float is truncated, a value past a C int the
# RangeError, and a codepoint UTF-8 has no character for (a negative one,
# one past U+10FFFF) is "invalid character".
def t; p yield; rescue => e; p [e.class, e.message]; end
def id(x) = x
id(1); id(nil); id("s"); id(2.5)
t { "%c" % id(-1) }
t { "%c" % id(nil) }
t { "%c" % id(2.5) }
t { "%c" % id(-0.5) }
t { "%c" % id(0x110000) }
t { "%c" % id(0xD800) }
t { "%c" % id(:s) }
t { "%c" % id(1.0e20) }
t { "%c" % id(2**64) }
t { "%c" % id(2**31) }
t { "%c" % id(-2**31) }
t { "%c" % id(2**40) }
t { "%c" % id(Float::NAN) }
t { "%c" % [[1]] }
t { "%c" % id(true) }
t { "%c" % id("é") }
t { "%c" % id("") }
t { "%3c|" % id("ab") }
t { "%-3c|" % id(0x1F600) }
t { "%c" % id(0x7F) }
t { "%c" % id(0x10FFFF) }
t { format("%c", -1) }
t { format("%c", nil) }
t { format("%c", 2.5) }
t { format("%c%c", 65, 66) }
t { "%c" % -1 }
t { "%c" % 66.9 }
