# String#ord of a BINARY String is its first byte; of a UTF-8 String whose
# first bytes are no character, CRuby's ArgumentError.
def t; p yield; rescue => e; p [e.class, e.message]; end
def id(x) = x
id("s"); id(1)
t { id("é".b).ord }
t { "é".b.ord }
t { "\xFF".ord }
t { "\xE3\x81".ord }
t { id("\xC3").ord }
t { "é".ord }
t { "a\xFF".ord }
t { "".ord }
t { "\xFF".b.ord }
