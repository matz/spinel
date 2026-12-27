# A String made by Rational#to_s, Complex#to_s and their inspect is an ordinary
# String: a change in place starts from its text.
r = Rational(1, 2).to_s
r << "c"
p r
z = Complex(1, 2).to_s
z << "c"
p z
r = Rational(-3, 4).inspect
r.insert(1, "x")
p r
z = Complex(1.5, -2).inspect
z[0] = "<"
p z

def text(x) = x.to_s
b = text(Rational(1, 2))
b.concat("c", "d")
p b
p text(3)
