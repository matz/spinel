def encoding_name(v) = v.encoding.name

a = "a".encode("US-ASCII")
b = "b".dup.force_encoding(Encoding::US_ASCII)
p a.encoding.name, b.encoding.name
p encoding_name(a), encoding_name(b), encoding_name("x"), encoding_name("x".b), encoding_name(:x)
p a.encoding == Encoding::US_ASCII
p b.dup.encoding.name
b.force_encoding("UTF-8")
p b.encoding.name

p Encoding.compatible?(a,a)
p Encoding.compatible?(a,"")
p Encoding.compatible?(a,"x")
p Encoding.compatible?(a,"é")
p Encoding.compatible?(a,Encoding::BINARY)
p Encoding.compatible?(a,"x".b)
