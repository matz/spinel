# A Range read out of a mixed Array or Hash and handed through an object's
# reader, used as an Array or String index: the span, read and stored.
class Box
  def initialize(v) = @v = v
  def v = @v
end
x = [0..1, 2][0]
a = [1, 2, 3]
a[Box.new(x).v] = 9
p a
b = [1, 2, 3]
b[Box.new({ k: x }).v[:k]] = 8
p b
c = [1.5, 2.5, 3.5]
c[Box.new(x).v] = 0.5
p c
p [1, 2, 3][Box.new({ k: x }).v[:k]]
s = "abc"
p s[Box.new({ k: x }).v[:k]]
y = [1..2, 2][0]
p s[Box.new(y).v]
z = [5, 1..2][0]
p [1, 2, 3, 4, 5, 6][Box.new(z).v]
d = [1, 2, 3, 4, 5, 6]
d[Box.new(z).v] = 0
p d
