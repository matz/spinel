# sub, gsub and gsub! with a block keep what follows a NUL byte after the last
# match, as the replacement-String forms do. The tail was appended as a C
# string and cut at the NUL.
s = "a1\0b"
p s.gsub(/\d/) { "x" }
p s.sub(/\d/) { "x" }
p s.gsub("1") { "x" }
t = +"a1\0b"
t.gsub!(/\d/) { "x" }
p t
p s.gsub(/\d/, "x")
p "no\0match".gsub(/\d/) { "x" }
p "a1\0b".gsub(/\d/) { |m| m * 2 }.bytesize
