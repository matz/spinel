# spinel: int64
p Complex(2**60, 0).real.class
big = Complex(Rational(2**53 - 1, 1), 0)
p big, big.real.class, (big - 1).real
a = Complex(Rational(2**53 - 1, 1), Rational(2, 1))
q = a / Complex(1, 1)
p q.real.integer?, q.imaginary.integer?
p (Complex(Rational(2**53 - 1, 1), 0) / 2).real.integer?

f1 = (Complex(2**53 - 1, 2) / Complex(2, 0)) / Complex(Rational(1, 1), 1)
p f1.real.integer?, f1.imaginary.integer?

r_big_box = Complex(Rational(2**53 - 1, 1), 0) / [Rational(2, 1), 3][0]
p r_big_box.imaginary, r_big_box.imaginary.class, r_big_box.to_f
r_big_typ = Complex(Rational(2**53 - 1, 1), 0) / Rational(2, 1)
p r_big_typ.imaginary, r_big_typ.imaginary.class, r_big_typ.to_f
r_big_c = Complex(Rational(2**53 - 1, 1), 0) / Complex(Rational(2, 1), 0)
p r_big_c.imaginary, r_big_c.imaginary.class, r_big_c.to_f

r_half = [Rational(2**53 + 1, 2), "s"].first
s_half = Complex(Rational(1, 1), 0) + r_half
p s_half.real.is_a?(Rational) && s_half.real.denominator == 1

s_rnd = Rational(1, 1).to_c + Complex(-9007199254740993, 0)
p s_rnd.real.eql?(Rational(-9007199254740991, 1))
p (Rational(1, 1).to_c + Complex(3, 0))
p (Complex(2**60, 0) + Complex(1, 0)).real.class
