# spinel: int64
Row = Struct.new(:x)
p Row.new(7).dig(4294967295), Row.new(8).dig(4294967296)
