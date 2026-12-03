# spinel: gc-stress
# Rational, Complex and Range locals passed to parameters (or Struct
# members, or the argument of a call on a boxed receiver) that take more
# than one kind: each is boxed into a new cell, and the box is rooted where
# it is built. Two such boxes were sibling C arguments, and the second
# box's allocation collected the first.
def add(x, y) = x + y
def pair(x, y) = [x, y]
def mul(x, y) = x * y
def half(n) = n.even? ? n / 2 : Rational(n, 2)
add(1, 2)
pair(1, 2)
mul(2, 3)
a = Rational(1, 3)
b = Rational(1, 2)
c = Complex(1, 2)
d = Complex(3, 4)
r1 = (1..2)
r2 = (3..4)
p add(a, b)
p add(c, d)
p pair(a, c)
p pair(r1, r2)
p half(3) * b
p half(4)
t = Rational(0)
3000.times { t += mul(a, b) }
p t
class P
  def initialize(a, b)
    @a = a
    @b = b
  end
  attr_reader :a, :b
end
P.new("x", 1)
q = P.new(a, b)
p [q.a, q.b]
S = Struct.new(:x, :y)
S.new("a", 1)
p S.new(a, b)
p S.new(r1, c)
