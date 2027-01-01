require_relative "charspan"
p CharSpan.widths(255)
begin
  CharSpan.widths(256)
rescue RangeError => e
  p e.message
end
p CharSpan.put(0x110000)
p CharSpan.put(65)
p CharSpan.put(0xe9)
p CharSpan.put(0x3042)
p CharSpan.put(0x1f600)
p CharSpan.count("")
p CharSpan.count("a\0éあ😀")
p CharSpan.count("\xe2\x82".b)
p CharSpan.count("\xffa\x80".b)
