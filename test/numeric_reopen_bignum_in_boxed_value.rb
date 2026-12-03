# A method the program's Numeric reopening defines answers for a Bignum
# held in a boxed value as it does for a machine Integer and a Float.
class Numeric
  def twice = self * 2
  def half_of(n) = n / 2 + self
end

p [2**100, "s"][0].twice
p [21, "s"][0].twice
p [2.5, "s"][0].twice
p({ k: -(2**80) }[:k].twice)
p [2**90, :sym][0].half_of(10)
p [7, :sym][0].half_of(10)
