# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# downto on a boxed receiver that holds a Bignum (a dead write makes the slot
# boxed) walks the Bignums down, blockless as an Enumerator and with a
# block; an Integer in the same kind of slot keeps its walk. The boxed
# Bignum was converted to a word first and raised RangeError.
big = 2 ** 100
big = [] if ARGV.size > 99
small = 5
small = [] if ARGV.size > 99
p big.downto(big - 2).to_a
p big.downto(big - 2).size
big.downto(big - 2) { |x| p x }
e = big.downto(big - 1)
p e.class, e.to_a
p big.downto(2 ** 100 - 2).to_a
p big.downto(big + 1).to_a
p [2 ** 64, "s"][ARGV.size].downto(2 ** 64 - 1).to_a
p small.downto(small - 2).to_a
small.downto(small - 1) { |x| p x }
p small.downto(2.5).to_a
p big.upto(big + 2).to_a
