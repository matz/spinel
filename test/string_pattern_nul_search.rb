# A literal search sees the same bytes as an escaped regexp, even at or
# beyond a NUL. Empty and absent needles are distinct.
["b", "\0", "a\0b", "\0x", ""].each do |needle|
  text = "a\0b\0b"
  p text.gsub(needle) { "X" }.bytes
  p text.sub(needle) { "X" }.bytes
  copy = text.dup
  p copy.slice!(needle), copy.bytes
end
def replace(text, pattern)
  text.gsub(pattern) { "X" }
end
["b", /b/, "\0"].each { |pat| p replace("é\0b", pat) }
s = +"a\0b"
p s.gsub!("b") { "c" }
p s.sub!("\0") { "d" }
