# An Integer annotation on a parameter that one call hands a Bignum and
# another call hands a boxed value: the parameter takes the box, as it does
# with no Bignum call, so a boxed String is not read as an Integer.
# @rbs (Integer) -> Integer
def dbl(n) = n * 2

class K
  #: (Integer, Integer) -> Integer
  def add(a, b) = a + b
end

mixed = ["12", 3, "x"]
v = mixed[0]
w = 2**70
p dbl(v), dbl(w), dbl(mixed[1])

k = K.new
p k.add(w, 1), k.add(v, mixed[2]), k.add(2, 3)
