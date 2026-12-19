# spinel: int64
# Kernel#Rational of a Time is its exact value, as Time#to_r: the seconds
# and the fraction of a second, typed or boxed, as either operand.
t = Time.at(3.5)
p Rational(t)
p Rational(t, exception: false)
p Rational(t, 2)
p Rational(1, t)
p Rational(t, 2.0)
p Rational(t, 1r/3)
p Rational(Time.at(1700000000, 123456789, :nsec))
x = ARGV.empty? ? t : 1
p Rational(x)
p Rational(x, 2)
p Rational(3, x)
p Rational(x, exception: false)
