Point = Data.define(:x)
def by_data(z)
  a = [3, 1, 2, 2]
  c = Point.new(x: a).x
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

by_data(nil)
by_data(1)

Pair = Struct.new(:x, :y)
def float_by_struct(z)
  a = [3.5, 1.5, 2.5, 2.5]
  c = Pair.new(a, 1).x
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

float_by_struct(nil)
float_by_struct(1)
