[(+"a\0b").force_encoding("US-ASCII"), (+"é").force_encoding("US-ASCII"), "é".b, "é"].each do |text|
  p text.chars.map { |ch| [ch.bytes, ch.encoding.name] }
  text.each_char { |ch| p [ch.bytes, ch.encoding.name] }
  p [text.reverse.bytes, text.reverse.encoding.name]
end
