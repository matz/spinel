# Time#+ and Time#- with a Rational shift by the whole seconds and the
# nanoseconds the fraction falls on, exactly, typed or boxed.
t = Time.at(0)
u = t + Rational(123_456_789, 1_000_000_000)
p u.nsec
p u.subsec
t += Rational(123_456_789, 1_000_000_000)
p t.nsec
v = Time.at(0)
v = nil if ARGV.size > 99
v += Rational(123_456_789, 1_000_000_000)
p v.nsec
w = Time.at(10) - Rational(1, 4)
p w.to_i, w.nsec
x = Time.at(0) + Rational(-3, 2)
p x.to_i, x.nsec
y = Time.at(5)
y = nil if ARGV.size > 99
y -= Rational(7, 2)
p y.to_i, y.nsec
