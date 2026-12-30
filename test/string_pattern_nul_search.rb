# slice! checks the full byte spans before it copies and removes the key.
["b", "\0", "a\0b", "\0x", ""].each do |needle|
  copy = +"a\0b\0b"
  p copy.slice!(needle), copy.bytes
end
s = +"é\0b"
p s.slice!("b"), s.bytes
s = +"a\0b"
p s.slice!(s), s.bytes
