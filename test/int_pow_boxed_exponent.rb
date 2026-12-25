# Integer#pow by an exponent the compiler holds boxed answers as ** does:
# a Float for a Rational that is not whole, a Rational for a whole one.
r = Rational(3, 2)
v = [r, []][0]
p 9 ** v
p 9.pow(v)
p 9.pow([2, []][0])
p 4.pow([Rational(2, 1), "s"][0])
p 2.pow([2.5, []][0])
p 2.pow([-1, []][0])
p((2.pow([nil, 1][0]) rescue $!.class))
