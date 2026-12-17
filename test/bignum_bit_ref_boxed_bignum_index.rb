# spinel: int64
# Integer#[] of a Bignum with a bit index held in a value of more than one
# type: a Bignum index past the word reads the sign bit, or 0 below bit 0.
class Idx
  def to_int = 64
end
q = 9223372036854775808
q = "s" if ARGV.size > 99
p 18446744073709551616[q]
p (-18446744073709551616)[q]
p 5[q]
p (-5)[q]
n = -q
p 18446744073709551616[n]
p (-18446744073709551616)[n]
r = 3
r = "s" if ARGV.size > 99
p 18446744073709551616[r]
[64, 64.5, Idx.new, 2**70, "s", nil].each do |i|
  begin
    p 18446744073709551616[i]
  rescue TypeError => e
    p e
  end
end
