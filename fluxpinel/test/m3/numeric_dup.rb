# dup and clone of a Rational and a Complex, and Complex::I
r = Rational(1, 2)
c = Complex(1, 2)
p r.dup, r.clone, c.dup, c.clone, r.dup.equal?(r), c.clone.equal?(c), r.dup.frozen?
p Complex::I, Complex::I * Complex::I, [1, Complex::I].sum
p [r, c, 1, 2.5].map(&:dup)
