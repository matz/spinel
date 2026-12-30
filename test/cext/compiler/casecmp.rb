require_relative "casecmp"

p AsciiCompare.compare("SpinEL", "spinel", 6)
p AsciiCompare.compare("Aan", "AAZ", 2)
p AsciiCompare.compare("A", "abc", 2)
p AsciiCompare.compare("a\0z", "A\0x", 3)
p AsciiCompare.compare("\xFF".b, "\x80".b, 1)
p AsciiCompare.compare("Z", "a", 0)
p AsciiCompare.compare("A", "Z", 1)
