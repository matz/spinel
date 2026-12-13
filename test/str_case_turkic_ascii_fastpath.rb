# spinel: gc-stress
# Turkic case mapping of pure-ASCII strings takes a byte-wise fast path
# (i -> U+0130, I -> U+0131 expand to two bytes); non-ASCII input still
# runs the Unicode path, and invalid UTF-8 still raises.
words = ["iI", "IIi", "istanbul", "Istanbul", "DIYARBAKIR", "i", "I", "iiII", "aIb", "0123 iI!", ""]
words.each do |w|
  p [w.upcase(:turkic), w.downcase(:turkic), w.swapcase(:turkic), w.capitalize(:turkic)]
  p [w.upcase, w.downcase, w.swapcase, w.capitalize]
end
long = "iI" * 5000
p [long.upcase(:turkic).length, long.downcase(:turkic).length, long.swapcase(:turkic).length]
p long.capitalize(:turkic).codepoints.first(4)
p ("x" * 100 + "i").upcase(:turkic).codepoints.last(2)
# a result of one mapping (ASCII7-cached) feeds the next
p "HELLO".downcase.upcase(:turkic)
p "hello".upcase.downcase(:turkic)
p "Hello World".swapcase.swapcase(:turkic)
# non-ASCII still goes through the Unicode mappings
p ["ß i".upcase(:turkic), "İI".downcase(:turkic), "ıI".swapcase(:turkic), "ǆi".capitalize(:turkic)]
p "İstanbul".downcase(:turkic)
# embedded NUL is a byte of the string, mapped past it
n = "a\x00iI"
p [n.upcase(:turkic).bytes, n.downcase(:turkic).bytes]
# invalid UTF-8 raises as before, on both the default and Turkic paths
bad = "a\xFFi".dup.force_encoding(Encoding::UTF_8)
begin
  p bad.upcase(:turkic)
rescue ArgumentError => e
  p e.message
end
begin
  p bad.downcase
rescue ArgumentError => e
  p e.message
end
# binary strings keep the byte-wise binary mapping (no Turkic expansion)
p ["iI".b.upcase(:turkic).bytes, "iI".b.downcase(:turkic).bytes]
# mutating an ASCII7-cached string to non-ASCII must not serve stale ASCII
m = +"abc"
m.upcase
m << "ß"
p m.upcase(:turkic)
p m.downcase(:turkic)

# An expansion byte followed by 0x01-xor bytes (h after i, H after I) inside
# an 8-byte SWAR chunk: the expansion count must stay exact, or the result
# gains unwritten tail bytes
["ih", "IH", "ihxxxxxx", "IHxxxxxx", "ihhhhhhh", "IHHHHHHH", "xIHHHHHHH",
 "prohibit", "nihilist", "IH" * 20, "ih" * 20].each do |s|
  [s.upcase(:turkic), s.downcase(:turkic), s.swapcase(:turkic), s.capitalize(:turkic)].each do |r|
    p [r, r.bytesize, r.length, r.bytes]
  end
end
128.times do |b|
  row = [b]
  ["i" + b.chr + "aaaaaa", "I" + b.chr + "AAAAAA", "xI" + b.chr + "AAAAAA"].each do |s|
    row << s.upcase(:turkic).bytes << s.downcase(:turkic).bytes << s.swapcase(:turkic).bytes << s.capitalize(:turkic).bytes
  end
  p row
end
