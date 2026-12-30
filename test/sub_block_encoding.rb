# A non-ASCII replacement can select UTF-8 even when the subject is binary.
p "x".b.gsub(/x/) { "é" }.encoding.name
p "x".b.sub(/x/) { "é" }.encoding.name

# The tail starts at a NUL and contains a high byte, as does the prefix.
s = "\xffX\0\xfe".b
p s.gsub(/X/) { "a" }.bytes
p s.sub("X") { "a" }.bytes
p s.gsub(/X/).with_index { "a" }.bytes

# A UTF-8 replacement and a non-ASCII binary tail really are incompatible.
begin
  "X\0\xfe".b.gsub(/X/) { "é" }
rescue Encoding::CompatibilityError => e
  p e.class
end
