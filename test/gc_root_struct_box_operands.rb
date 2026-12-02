# Regression test for GC rooting when boxing Rational/Complex/Range values
# alongside another allocating operand (poly operators, op-assign, Struct/Data
# constructors, and Rational comparisons/clamp).

def mul(x, y) = x * y
mul(2, 3)
a = Rational(1, 3)
b = Rational(1, 2)
t = Rational(0)
3000.times { t += mul(a, b) }
p t

def half(n) = n.even? ? n / 2 : Rational(n, 2)
p half(3) * b

def maybe(f) = f ? Rational(3, 2) : nil
p maybe(true) * b

S = Struct.new(:x, :y)
S.new("a", 1)
s = S.new(a, b)
p [s.x, s.y]

D = Data.define(:x, :y)
D.new("a", 1)
d = D.new(a, b)
p [d.x, d.y]

r = Rational(3, 2)
p [r == half(3), r != half(3), r.eql?(half(3))]

def box(x) = [x, "s"][0]
p Rational(1, 2).clamp(box(Rational(1, 3)), box(Rational(2, 3)))

c1 = Complex(1, 2)
c2 = Complex(3, 4)
ct = Complex(0, 0)
10.times { ct += mul(c1, c2) }
p ct

def pair(x, y) = [x, y]
pair(1, 2)
r1 = (1..2)
r2 = (3..4)
sr1 = ("a".."b")
sr2 = ("c".."d")
p pair(r1, r2)
p pair(sr1, sr2)
