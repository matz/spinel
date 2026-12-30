# A block replaces an ASCII placeholder in binary data. Both sides
# keep the subject's encoding, even across an embedded NUL.
s = "\xffX\0\xfe".b
p s.gsub(/X/) { "a" }.bytes
p s.sub("X") { "a" }.bytes
p s.gsub(/X/).each { "a" }.bytes
p s.gsub(/X/) { "a" }.encoding
t = s.dup
p t.gsub!("X") { "a" }.bytes
p t.sub!(/a/) { "b" }.bytes
p "X\xff".b.gsub(/X/) { "a" }.encoding
p "X\xff".b.sub(/X/) { "a" }.encoding
# A real conflict between the replacement and the tail still raises.
begin
  "X\xff".b.gsub(/X/) { "é" }
rescue Encoding::CompatibilityError => e
  p e.class
end
# An ASCII-only subject can take the replacement's encoding.
p "aXb".b.gsub(/X/) { "é" }.encoding
p "aXb".b.sub("X") { "é" }.encoding
enum = s.gsub(/X/)
p enum.with_index { |_, i| i.to_s }.bytes
empty = "".b.gsub(/X/)
p empty.with_index { "a" }.encoding
