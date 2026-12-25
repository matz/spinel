# encoding: BINARY
p __ENCODING__, "a".encoding, "é".encoding, "é".bytesize, "é", "\u00e9".encoding, "\xFF".encoding
x = "é#{1}"
p x.encoding, x
p "ab".frozen?, "ab".equal?("ab"), 'q'.encoding
