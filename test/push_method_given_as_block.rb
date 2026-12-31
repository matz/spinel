# `xs.each(&strs.method(:push))`, where xs holds something else than strs does.
a = ["a"]
["x", nil].each(&a.method(:push))
[1, :b].each(&a.method(:push))
p a
b = ["b"]
f = b.method(:push)
[2].each(&f)
{ k: 1 }.each(&f)
f.call("z")
p b, b.size
n = [1]
["x"].each(&n.method(:push))
p n
[1].each(&["lit"].method(:push))

# a Method assigned inside a condition
c = ["c"]
if (m = c.method(:push))
  m.call(2)
end
p c

# a method of the program's that yields, and an Array in an instance variable
def give = (yield 1, "s"; yield :z)
d = ["d"]
give(&d.method(:push))
p d
class Box
  attr_reader :items
  def initialize = @items = ["i"]
  def add(xs) = xs.each(&@items.method(:push))
end
box = Box.new
box.add([1, nil])
box.add(["q"])
p box.items

# elements of the same kind, by one and with their index
i = [1]
[2, 3].each(&i.method(:push))
(4..5).each(&i.method(:push))
p i
s = ["s"]
["t"].each_with_index(&s.method(:push))
p s

def collect(xs)
  out = ["h"]
  xs.each(&out.method(:push))
  out
end
p collect(["x", nil]), collect([nil]), collect([1.5])
