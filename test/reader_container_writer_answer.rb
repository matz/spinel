# An Array stored in a container that is reached as the value of an attribute's assignment.
class Box
  attr_accessor :rows
  def add(k, a) = @rows[k] = a
end
b = Box.new
h = {}
b.rows = h
a = [1]
b.add(:x, a)
(b.rows = h)[:x] << "s"
p a

class Sink
  attr_writer :lines
  def put(k, a) = @lines[k] = a
end
s = Sink.new
g = {}
s.lines = g
c = [2]
s.put(:x, c)
r = (s.lines = g)
r[:x] << "t"
p c

Row = Struct.new(:cells) do
  def set(k, a) = cells[k] = a
end
w = Row.new({})
i = {}
w.cells = i
d = [3]
w.set(:x, d)
(w.cells = i)[:x] << "u"
p d
