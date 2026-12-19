# spinel: int64
# rationalize(eps) starts from the ceiling of self.abs - eps, as CRuby does:
# an interval that reaches 0 answers that ceiling, equal ends answer the
# exact value (Rational#rationalize answers self), and an end that is not
# finite raises FloatDomainError.
p 1.5.rationalize(10)               # (-8/1)
p(-1.5.rationalize(10))             # (8/1)
p 2.5.rationalize(3)                # (0/1)
p 0.3.rationalize(0.0)              # (5404319552844595/18014398509481984)
p Rational(1, 3).rationalize(0.0)   # (1/3)
p Rational(3, 2).rationalize(10)    # (-8/1)
p [Rational(1, 3), 1][0].rationalize(0.0)  # (1/3)
p Rational(10**18 + 1, 3 * 10**18).rationalize(Rational(1, 2**61))  # (1/3)
p((-2.0**63).rationalize(0.0))       # (-9223372036854775808/1)
p Rational(-2**63, 1).rationalize(Rational(1, 2))  # (-9223372036854775808/1)
p [Rational(1, 3), 1][0].rationalize(Rational(-2**63, 2**63 - 1))  # (0/1)
[Float::INFINITY, Float::NAN].each do |e|
  p((1.5.rationalize(e) rescue [$!.class, $!.message]))
end
