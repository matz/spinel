# Rational#i -> Complex(0, self): the imaginary part is the Rational
# itself, as CRuby keeps it.
p(Rational(3, 4).i)      # (0+(3/4)*i)
p(Rational(-1, 2).i)     # (0-(1/2)*i)
p(Rational(2, 1).i)      # (0+(2/1)*i)

r = Rational(3, 4)
c = r.i
p c.class                # Complex
p c.real                 # 0
p c.imaginary            # (3/4)
p c.imaginary == 0.75
p c.abs2 == 0.5625
