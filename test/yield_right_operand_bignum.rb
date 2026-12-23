# spinel: int64
# A Bignum block beside an Integer one, with a yield on both sides of an operator.
def scaled(x) = yield(x) + 2 * yield(x)
p scaled(1) { |x| 2**65 + x }
p scaled(3) { |x| x * 2 }
