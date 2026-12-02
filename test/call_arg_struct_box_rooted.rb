# spinel: gc-stress
# A variable's Rational, Complex or Range passed to a poly parameter is boxed
# into a new cell. Beside a later argument that allocates, or to a
# constructor, whose `new` allocates the object before initialize holds its
# parameters, the cell is rooted: the next allocation collected it.
def f(a, b) = [a, b]
def g(a, b, d) = [a, b, d]
class P
  def initialize(a, b)
    @a = a
    @b = b
  end
  def pair = [@a, @b]
  def m(a, b) = [a, b]
end
r = Rational(-1, 4)
s = Rational(3, 7)
c = Complex(1, 2)
rg = (1..4)
o = P.new(1, 2)
i = 0
x1 = x2 = x3 = x4 = x5 = x6 = nil
while i < 30
  x1 = f(r, s)
  x2 = f(r, c)
  x3 = g(r, s, rg)
  x4 = P.new(r, s).pair
  x5 = o.m(c, s)
  x6 = P.new(1, rg).pair
  f(1, "a")
  P.new("a", 1)
  i += 1
end
p x1, x2, x3, x4, x5, x6
