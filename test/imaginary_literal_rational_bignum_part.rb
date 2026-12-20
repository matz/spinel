# spinel: int64
p 1ri.class
x = 3ri
p x == 3r.i
p 1.5ri == Rational(3, 2).i
p (2ri + 1).real
p (4ri * 1i).real == -4
y = 1000000000000000000000000000000ri
p y.class, y.imaginary > 1.0e29
z = 12345678901234567890123i
p z.class, z.imaginary > 1.0e22
