# Rational#remainder by an infinite Float answers the Rational itself where
# the signs differ, as CRuby's num_remainder does, and NaN where they do not
# (or the Rational is 0); a finite Float divisor is still the Float fmod.
i = Float::INFINITY
[Rational(1, 2), Rational(-1, 2), Rational(0), Rational(3), Rational(-7, 3)].each do |x|
  p [x.remainder(i), x.remainder(-i)]
end
p Rational(1, 2).remainder(-Float::INFINITY), Rational(-1, 2).remainder(Float::INFINITY)
p Rational(1, 2).remainder(Float::INFINITY)
p Rational(5, 2).remainder(2.0), Rational(-5, 2).remainder(2.0), Rational(7, 2).remainder(-1.5)
q = Rational(5, 2).remainder(1.5)
p q, q.class
b = [Rational(1, 2), "s"][ARGV.size]
p b.remainder(-i), b.remainder(i)
y = Rational(-3, 4)
y = "s" if ARGV.size > 99
p y.remainder(i), y.remainder(-i)
z = Rational(2**70, 3)
p z.remainder(-i), z.remainder(i)
