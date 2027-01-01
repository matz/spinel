# spinel: int64
# spinel: gc-stress
# Bignum#fdiv by a Rational makes a Rational of the receiver, then a box of
# the argument: the first is held while the second is made.
def big(n) = 2**70 + n
p 7.fdiv(2**70), (2**70).fdiv(Rational(1, 3))
3.times { |i| p big(i).fdiv(Rational(i + 1, 3)) }
p [big(0).fdiv(Rational(1, 3)), (-big(1)).fdiv(Rational(2**65, 7))]
