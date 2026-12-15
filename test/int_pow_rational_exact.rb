# spinel: int64
# Integer ** Rational: an exponent with denominator 1 gives the exact
# Rational, any other a Float, and a negative base's fractional power a Complex.
p 2 ** Rational(2), (2 ** Rational(2)).class
p 2 ** Rational(1, 2)
p 3 ** 2r, 4 ** Rational(-1), 0 ** Rational(0), 1 ** Rational(5)
r = Rational(3)
p 5 ** r
x = ARGV.empty? ? Rational(2) : Rational(1, 2)
y = ARGV.empty? ? Rational(1, 2) : Rational(2)
n = ARGV.size + 3
p n ** x, n ** y, (n ** x).class, (n ** y).class
p((n ** x) + 1, (n ** x) * Rational(1, 3), (n ** y).round(3))
def pw(b, e) = b ** e
p pw(2, 3r), pw(2, Rational(1, 2)), pw(2, 3), pw(2.0, 3r)
a = [2, 3r, 1.5]
p a[0] ** a[1], a[1] ** a[1], a[2] ** a[1]
# (rounded: the last digit of the real part is the C library's, 1.0 on macOS)
z = (-8) ** Rational(1, 3)
p z.class, z.real.round(9), z.imaginary.round(9)
p((-2) ** Rational(3), (-2) ** Rational(-3))
begin
  p 0 ** Rational(-1)
rescue ZeroDivisionError => e
  p e.class
end
p 2.0 ** Rational(2), 2.5 ** Rational(1, 2)
p 10 ** Rational(18), 7 ** Rational(-2)
h = { k: 3 ** 2r }
p h, [2 ** 3r, 2 ** Rational(3, 2)]
puts "#{2 ** 2r} #{(2 ** 2r).to_i} #{(9 ** Rational(1, 2)).to_i}"
p((2 ** 2r) == 4, (2 ** 2r).eql?(4), (2 ** 2r).numerator)
