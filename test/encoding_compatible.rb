# Encoding.compatible?(a, b): the encoding a concatenation of the two would
# take, or nil; Strings, Symbols, Regexps and Encodings as operands, by
# CRuby's rule (an empty String yields, a 7-bit String yields to the other
# side, US-ASCII yields, two encodings of content agree or not). It was
# refused as a class method no class defines.
u = Encoding::UTF_8
b = Encoding::BINARY
a = Encoding::US_ASCII
def c(x, y) = p(Encoding.compatible?(x, y))
c("a", "b".b)
c("é", "b".b)
c("é", "\xff".b)
c(u, b)
c(u, u)
c("a", b)
c(b, "a")
c(u, "a".b)
c("a".b, u)
c(a, "é")
c("é", a)
c(b, "é")
c(u, a)
c(a, b)
c("a", :sym)
c(:ab, "é")
c(:"é", "a".b)
c(:a, :b)
c(/a/, "b".b)
c(/a/, b)
c("a", 1)
c(nil, "a")
c("", "\xff".b)
c("\xff".b, "")
c("".b, "é")
c("é", "".b)
c("", b)
c(b, "")
s = ["x", "é".b][ARGV.size]
c(s, "y")
c(s.encoding, "z".encoding)

# ...a non-ASCII-compatible encoding concatenates with nothing, and a
# Symbol's whole name decides its encoding, a NUL inside it ending nothing
c("a", Encoding.find("UTF-16LE"))
c(Encoding.find("UTF-32BE"), "a")
c(Encoding.find("UTF-16LE"), Encoding.find("UTF-16LE"))
c(:"a\0é", Encoding::BINARY)
c(:"a\0b", "x".b)

# ...every encoding Encoding#ascii_compatible? answers false for, not only the
# UTF-16 and UTF-32 families; and that predicate itself knows them
c("a", Encoding.find("ISO-2022-JP"))
c("a", Encoding.find("UTF-7"))
p Encoding.compatible?(Encoding.find("ISO-2022-JP"), Encoding.find("ISO-2022-JP"))&.name
p Encoding.find("ISO-2022-JP").ascii_compatible?, Encoding.find("UTF-7").ascii_compatible?, Encoding.find("UTF-16LE").ascii_compatible?, Encoding::UTF_8.ascii_compatible?
p Encoding.find("ISO-2022-JP").dummy?, Encoding.find("UTF-16").dummy?, Encoding.find("UTF-16LE").dummy?, Encoding.find("IBM037").dummy?, Encoding::UTF_8.dummy?
