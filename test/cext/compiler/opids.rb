require_relative "opids"

p OpIds.roundtrip(:/)
p OpIds.roundtrip(:ordinary)
p OpIds.roundtrip(:"/\0x")
p OpIds.add(3, 7)
p OpIds.subtract(9, 4)
p OpIds.add("ab", "cd")
p OpIds::STAR
p OpIds.symbols
