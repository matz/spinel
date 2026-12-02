# spinel: gc-stress
# The box of an operator's receiver (`t += mul(a, b)`, `half(3) * b`) is a
# new cell beside an operand that allocates, a call or another Rational,
# Complex or Range box: it is rooted first. The arguments of a call and of
# an initialize are rooted too. The 3000-iteration sum gave (272/3) in a
# plain run.
def f2(x, y) = [x, y]
def f3(x, y, z) = [x, y, z]
f2(1, 2); f3(1, 2, 3)
class P
  def initialize(a, b); @a = a; @b = b; end
  def pair = [@a, @b]
end
P.new("a", 1)
def half(n) = n.even? ? n / 2 : Rational(n, 2)
def maybe(n) = n > 0 ? Rational(n, 3) : nil
def mul(x, y) = x * y
mul(2, 3)
r = Rational(1, 3); q = Rational(1, 2); w = Rational(2, 5)
c = Complex(1, 2); d = Complex(3, -1)
g = (1..2); h = (3..4)
sg = ("a".."b"); sh = ("c".."d")
t = Rational(0)
u = Complex(0, 0)
i = 0
out = []
while i < 30
  out = [f2(c, d), f2(r, c), f2(g, h), f2(sg, sh), f3(r, q, w),
         P.new(r, q).pair, half(3) * q, maybe(2) * q]
  t += mul(r, q)
  u += mul(c, d)
  i += 1
end
out.each { |v| p v }
p t, u
a = Rational(1, 3)
b = Rational(1, 2)
s = Rational(0)
3000.times { s += mul(a, b) }
p s
