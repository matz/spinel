# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# Under --int-overflow=promote, Integer.sqrt of a boxed Integer answers a
# Bignum when the root is past the machine word, as CRuby does, where it
# raised NotImplementedError; a root that fits is a plain Integer.
s = ARGV[0] || "100000000000000000000000000000000000000000"
y = Integer(s)
p Integer.sqrt(y)
p Integer.sqrt(y) + 1
p Integer.sqrt(y).class
p Integer.sqrt(Integer("18446744073709551616"))
p Integer.sqrt(Integer("99"))
h = {a: 10 ** 40, b: 1}
p Integer.sqrt(h[:a]), Integer.sqrt(h[:b])
p((Integer.sqrt(-y) rescue $!))
p Integer.sqrt(2 ** 100)
