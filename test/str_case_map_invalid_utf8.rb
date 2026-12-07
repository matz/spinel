# upcase, downcase, swapcase and capitalize of a UTF-8 String holding bytes
# that are no character raise CRuby's ArgumentError; the :ascii option and
# a BINARY String map bytes and do not.
def t; p yield; rescue => e; p [e.class, e.message]; end
def id(x) = x
id("s"); id(1)
s = id("a\xFFb")
t { s.upcase }
t { s.downcase }
t { s.swapcase }
t { s.capitalize }
t { s.downcase(:fold) }
t { s.upcase(:ascii) }
t { s.downcase(:ascii) }
t { "a\xFFb".upcase }
t { "A\xFFB".downcase }
t { s.dup.upcase! }
t { s.dup.swapcase! }
t { "é".b.upcase }
t { "abc".b.upcase }
t { "\xFF".b.capitalize }
t { "éa".upcase }
