# A copy of a known size gets about its size, not twice it: String#b, and the
# first append to an empty String (`+"" << s`). Each kept copy below is a
# 9,114-byte String; the copies must still grow and read back correctly.
src = ("<p>" + ("z" * 90) + "</p>\n") * 93

a = +""
a << src
b = src.b
p a == src
p b == src.b
p a.bytesize
p b.encoding

# They grow as any String does.
a << "tail"
b << "tail".b
p a.bytesize
p b.bytesize
p a.end_with?("tail")
p b.end_with?("tail")

# A String built by appending many pieces still reads back whole.
c = +""
93.times { c << "<p>" << ("z" * 90) << "</p>\n" }
p c == src

# Small copies (inside their handle) behave the same.
d = +""
d << "abc"
d << "def"
p d
p "xyz".b << "w"
