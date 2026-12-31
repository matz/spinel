# gsub and sub with a block search a String pattern by its byte count: a
# NUL in the pattern does not end it (it matched as the empty pattern, at
# every character), and one in the subject does not end the search.
z = "\x00".b
a = "abc".b
p(a.gsub(z) { |m| m + m })
p(a.sub(z) { |m| "Y" })
c = a.dup
p(c.gsub!(z) { |m| m + m })
p c
p(c.sub!(z) { |m| "Y" })
p c

b = "a\x00c\x00"
p(b.gsub("\x00") { |m| "<" + m.size.to_s + ">" })
p(b.sub("\x00") { |m| "<" + m.size.to_s + ">" })
p(b.gsub("\x00c") { |m| m.bytes.inspect })
p(b.gsub("c\x00") { |m| m.size.to_s })

# a match after the subject's NUL
s = "a\x00bXcX"
p(s.gsub("X") { |m| "y" })
p(s.sub("X") { |m| "y" })
p(s.gsub("bX") { |m| m.upcase })
d = s.dup
p(d.gsub!("X") { |m| "<" + m + ">" })
p d

# a pattern the compiler does not see the class of
def sub_all(s, pat)
  s.gsub(pat) { |m| "[" + m.size.to_s + "]" }
end
p sub_all("a\x00b\x00", "\x00")
p sub_all("a\x00b\x00", /b/)
p sub_all("abc", "\x00")

u = "abc"
p(u.gsub("\x00") { |m| m + m })
p(u.gsub("") { |m| "-" })
