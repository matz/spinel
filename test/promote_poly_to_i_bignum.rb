# x.to_i on a value that is a user object or a builtin dispatches by class;
# the builtin arm answers a Bignum receiver as itself (it raised RangeError
# "bignum too big to convert into 'long'" -- IPAddr#| with a 128-bit mask).
class Addr
  def initialize(v) = @v = v
  def to_i = @v
end

def int_of(x) = x.to_i

p int_of(Addr.new(7))
p int_of(0x10000000000000000)
p int_of(0xffffffff000000000000000000000000)
p int_of(-0x10000000000000000)
p int_of(42)
p int_of("12")
p int_of(2.5)
