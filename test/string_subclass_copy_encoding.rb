class Label < String
end

["US-ASCII", "ASCII-8BIT", "UTF-8"].each do |name|
  s = Label.new("a\0b")
  s.force_encoding(name)
  s.freeze
  p [s.encoding.name, s.dup.freeze.encoding.name, s.clone.encoding.name]
  p [s.dup.bytes, s.clone.bytes]
end
