# A String built with its length left for strlen (Rational#to_s, #inspect,
# Complex#to_s, #inspect) keeps that length when a poly slot takes it as
# a handle: join reads the whole of it and << appends past it.
p [1, Rational(1, 2).to_s].join(",")
p [1, Rational(-3, 4).inspect].join(",")
p [1, Complex(1, 2).to_s].join(",")
p [1, Complex(1, -2).inspect].join(",")

t = [Rational(1, 2).to_s, 0][0]
t << "X"
p t
p t.size

u = [Complex(3, 4).inspect, :a][0]
u << "Y"
p u
