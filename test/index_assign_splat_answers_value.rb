# An index assignment with a splat among its keys answers the assigned
# value, whatever the program's []= returns.
class Foo
  def []=(a, b, c, d); $got = [a, b, c, d]; :ret; end
end
x = (Foo.new[1, *a = [2, 3]] = 4)
p x, $got, a
def keys = [2, 3]
y = (Foo.new[1, *keys] = "v")
p y, $got
z = (Foo.new[*[1, 2, 3]] = 5)
p z
w = (Foo.new[1, 2, 3] = 6)
p w
s = Foo.new.send(:[]=, 1, 2, 3, 7)
p s

class Box
  attr_reader :v
  def initialize; @v = 10; end
  def []=(*k, val); @v = val * 2; :ignored; end
  def put(ks) = (self[*ks] = @v)
end
b = Box.new
p b.put([1, 2]), b.v
p((b[*[1].map { |i| i + 1 }] = [8, 9]))

arr = [0, 0, 0]
p((arr[*[1]] = 5), arr)
h = {}
p((h[*[:k]] = 1), h)

def t(x) = (puts "t#{x}"; x)
q = (Foo.new[t(1), *[t(2), t(3)]] = t(4))
p q, $got
r = (Foo.new[*[t(1)], t(2), t(3)] = t(5))
p r
