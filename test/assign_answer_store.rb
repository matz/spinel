# An Array stored in a container that is reached as the value of an attribute's assignment.
class Box
  attr_accessor :rows
end
b = Box.new
h = {}
a = [1]
(b.rows = h)[:x] = a
b.rows[:x] << "s"
p a

class Sink
  attr_writer :lines
  def put(k, v) = @lines[k] << v
end
class Sub < Sink; end
s = Sub.new
g = {}
c = [2]
t = (s.lines = g)
t[:x] = c
s.put(:x, "t")
p c

Row = Struct.new(:cells)
w = Row.new({})
i = {}
d = [3]
(w.cells = i)[:x] = d
w.cells[:x] << "u"
p d

class Nest
  attr_accessor :parts
end
n = Nest.new
e = [4]
(n.parts = [])[0] = { x: e }
n.parts[0][:x] << "v"
p e, n.parts
