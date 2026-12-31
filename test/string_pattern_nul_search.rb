# slice! checks the full byte spans before it copies and removes the key.
["b", "\0", "a\0b", "\0x", ""].each do |needle|
  copy = +"a\0b\0b"
  p copy.slice!(needle), copy.bytes
end
s = +"é\0b"
p s.slice!("b"), s.bytes
s = +"a\0b"
p s.slice!(s), s.bytes

# Incompatible keys raise before searching or changing the receiver.
# The key can be a full match, a single UTF-8 continuation byte or a miss.
[[+"é", "\xc3\xa9".b], [+"é", "\xa9".b], [+"é", "\xff".b], ["\xff".b, "é"]].each do |text, key|
  begin
    p text.slice!(key)
  rescue Encoding::CompatibilityError => error
    p error.class
  end
  p text.bytes, text.valid_encoding?
end
s = +"a\0b"
p s.slice!("b".b).encoding.name, s.encoding.name
