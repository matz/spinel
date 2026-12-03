# Rational#remainder by a Float is CRuby's num_remainder over Numeric#%:
# a NaN divisor is the floor's FloatDomainError, 0.0 ZeroDivisionError, and
# a finite one the remainder with the receiver's sign; typed and boxed.
def t
  p yield
rescue => e
  p [e.class, e.message]
end
n = Float::NAN
t { Rational(1, 2).remainder(n) }
t { Rational(-1, 2).remainder(Float::NAN) }
t { Rational(0).remainder(n) }
t { Rational(1, 2).remainder(0.0) }
t { Rational(7, 3).remainder(-2.5) }
t { Rational(-7, 3).remainder(2.5) }
t { Rational(5, 2).remainder(2.0) }
xs = [Rational(1, 2), Rational(-1, 2), Rational(0), Rational(7, 3)]
[Float::INFINITY, -Float::INFINITY, n, 2.5, -2.5, 0.0].each do |y|
  xs.each { |x| t { x.remainder(y) } }
end
b = [Rational(1, 2), "s"][ARGV.size]
d = [n, "s"][ARGV.size]
t { b.remainder(d) }
t { b.remainder(-2.5) }
