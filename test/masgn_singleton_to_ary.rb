# A multiple assignment (and a block of several parameters) takes an object
# apart through a #to_ary given to that object alone (`def obj.to_ary`).

o = Object.new
def o.to_ary = [3, 4]
a, b = o
p [a, b]
x, *y = o
p [x, y]
c, (d, e) = 1, o
p [c, d, e]
r = (m, n = o)
p [m, n, r.equal?(o)]
[o].each { |i, j| p [i, j] }

class Foo; end
f = Foo.new
def f.to_ary = [5, 6]
g, h = f
p [g, h]
[f].each { |i, j| p [i, j] }
p Array.try_convert(o)
p Array.try_convert(f)
