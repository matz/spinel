# encoding: US-ASCII
# A high \x escape of a US-ASCII source makes a BINARY String.
p __ENCODING__, __ENCODING__.name, defined?(__ENCODING__)
s = "caf\xC3\xA9"
p s.encoding, s, s.bytesize, s.frozen?, s.valid_encoding?
p "\xFC".encoding, "\377".encoding, "\u00e9".encoding, "\u00e9".length
p "a\xFC#{1}".encoding, "\xFC".equal?("\xFC")
p %w[a \xFC].map(&:valid_encoding?)
p s.dup.force_encoding("UTF-8") == "caf\u00e9"
2.times { p "\xFF".b == "\xFF" }
p eval("[__ENCODING__, '\u00e9'.encoding]")
