# Integer#[] on a Bignum with a Bignum bit index a local holds beside a
# value of another class: past every limb, the bit is the sign's (0 for a
# positive receiver, 1 for a negative one), 0 below bit 0.
q = 9223372036854775808
q = "s" if ARGV.size > 99
p 18446744073709551616[q]
p (-18446744073709551616)[q]
p 18446744073709551616[-q]
p (-18446744073709551616)[-q]
r = 64
r = "s" if ARGV.size > 99
p 18446744073709551616[r]
p 18446744073709551615[r]
def at = 9223372036854775808
(def at(a0) = [1, 2]) if ARGV.size > 99
p 18446744073709551616[at]
s = "s"
s = 3 if ARGV.size > 99
begin
  p 18446744073709551616[s]
rescue TypeError => e
  p e.message
end
