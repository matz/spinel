# Float#rationalize returns the SIMPLEST rational that round-trips to the float,
# not the exact power-of-two bit ratio that Float#to_r yields.
p 0.75.rationalize    # (3/4)
p 0.1.rationalize     # (1/10)
p 0.3.rationalize     # (3/10)
p 0.5.rationalize     # (1/2)
p 6.0.rationalize     # (6/1)
p 2.5.rationalize     # (5/2)
p(-0.75.rationalize)  # (-3/4)
p 3.14.rationalize    # (157/50)
p 0.0.rationalize     # (0/1)

# to_r stays the exact ratio (unchanged), and the eps arg form still works.
p 0.75.to_r == Rational(3, 4)       # true
p 0.3.rationalize(0.01)             # (3/10)

# param-routed so it exercises the runtime helper, not a folded literal.
def r(x); x.rationalize; end
p r(0.1)              # (1/10)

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
[Float::INFINITY, Float::NAN].each do |e|
  p((1.5.rationalize(e) rescue [$!.class, $!.message]))
end
