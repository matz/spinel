# gsub and sub with a block copy what follows the last match as the
# subject's bytes: the tail of a binary subject is binary, whatever byte
# stands before it (it was read for a tag of its own, and a high byte in
# the tail beside one already copied raised Encoding::CompatibilityError).
a = "qu\xD5ck b\xFF".b
r = a.gsub("b".b) { |m| m + m }
p r, r.encoding
r = a.gsub(/b/) { |m| m.upcase }
p r, r.encoding
r = a.sub("b".b) { |m| m + m }
p r, r.encoding
r = a.sub(/c/) { |m| "C" }
p r, r.encoding
r = a.gsub("b".b) { |m| "x" }
p r, r.encoding
r = a.gsub("b") { |m| m }
p r, r.encoding
r = a.gsub(/k/) { "K" }
p r, r.encoding
c = a.dup
p(c.gsub!("b".b) { |m| m + m })
p c, c.encoding
c = a.dup
p(c.sub!(/u/) { |m| "U" })
p c, c.encoding

# several matches, a high byte between each
b = "\xD5b\xD6b\xD7".b
r = b.gsub("b".b) { |m| "-" }
p r, r.encoding
r = b.gsub(/b/) { |m| m * 2 }
p r, r.encoding

# the block's value brings its own encoding to an ASCII-only subject
t = "abc".b
r = t.gsub("b".b) { |m| "é" }
p r, r.encoding
# and cannot be joined to a binary one with a high byte
begin
  a.gsub("b".b) { |m| "é" }
rescue => e
  p e.class
end

# text subjects are as before
u = "naïve café"
p(u.gsub("a") { |m| m.upcase })
p(u.sub("é") { |m| "e" })
p(u.gsub(/[ïé]/) { |m| "<" + m + ">" })
