s = 3 + 5.quo(1) + Complex(7)
p s, s.real, s.real.class
p Complex(5.quo(1), 0).real.class
c = Complex(Rational(15, 1), 0)
p c, c.real, c.imaginary, c.rectangular
puts c
p c == Complex(15, 0)
p c.eql?(Complex(15, 0))
p c.eql?(Complex(Rational(15, 1), 0))
p c.hash == Complex(15, 0).hash
p c.hash == Complex(Rational(15, 1), 0).hash
d = Complex(1, Rational(2, 1))
p d, d.imaginary.class
puts d
puts Complex(Rational(3, 1), Rational(-2, 1))
p c + 1, (c + 1).real.class
p c - Rational(1, 1), c + Complex(Rational(1, 1), 2)
p c - 15, (c - 15).real.class
p c + 1.5, (c + 1.5).real.class
p c * 2, (c * 2).real.class
p Complex(Rational(3, 1), 1) * Complex(2, 0)
p c * 1.5
p -c
p c.conjugate
p Rational(4, 1).to_c, Rational(4, 1).to_c.real.class
a = Complex(Rational(15, 1), 0)
p a / 3, (a / 3).real.class
p a / Complex(3, 0)
p a / Rational(3, 1)
p Complex(4, 6) / Rational(2, 1)
p Complex(Rational(4, 1), Rational(6, 1)) / 2
p Complex(4, 0) / Rational(2, 1)
p 3ri, 3ri.imaginary.class, 3ri == 3r.i, 3ri.hash == 3r.i.hash
p 2 + 3ri, [4ri, 1].first
