s = (+"é").force_encoding("US-ASCII")
s.each_char { |ch| p [ch.bytes, ch.encoding.name] }
"abc".each_char { |ch| p (ch << "!") }
