# spinel: int64
# Calls on a Bignum that the typed emission refused, or answered wrongly:
# Numeric's Complex readers, a rationalize with an epsilon, and arithmetic
# with a Rational.
b = 2**70
q = Rational(1, 3)
p b.finite?, b.infinite?, b.real?, b.real, b.imaginary, b.conj
p b.arg, b.polar, b.rect, (-b).polar[0]
p b.rationalize(Rational(1, 100)), b.equal?(3)
p b + q, b - q, b * q, b / q, b % q, b.modulo(q), b.remainder(q), b.divmod(q)
p b**Rational(1, 2), b.pow(Rational(1, 2))

def pick(n)
  return b_or_one(n) if n > 0
  nil
end

def b_or_one(n) = n == 1 ? 1 : 2**70
p pick(1).finite?, pick(2).rationalize(q)
begin
  pick(0).finite?
rescue NoMethodError => e
  puts e.message
end
