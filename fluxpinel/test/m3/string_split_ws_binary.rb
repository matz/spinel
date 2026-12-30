# split on whitespace gives the fields the encoding of the String
s = "a \xFF  b ".b
[s.split(" "), s.split(" ", -1), s.split(" ", 2), s.split(nil), s.split(nil, -1), s.split].each do |parts|
  p parts.map { |x| [x.bytes, x.encoding == Encoding::BINARY, x.valid_encoding?] }
end
p "a b ".split(" ", -1).map { |x| x.encoding == Encoding::UTF_8 }
p "".encoding == Encoding::UTF_8
p "\x00a \tb".b.split(" ").map { |x| [x.bytes, x.encoding == Encoding::BINARY] }
p " a ".b.split(" ", 1).first.encoding == Encoding::BINARY
