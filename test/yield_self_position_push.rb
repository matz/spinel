# A method of a reopened Object that yields its self beside another value,
# or yields its self on one branch only: a push through the block parameter
# at the position self is passed widens and fills the receiver.
class Object
  def ys2 = yield(self, self)
  def ys3 = yield(self, 1)
  def ys4 = yield(1, self)
  def br(f) = f ? yield(self) : yield([])
end

b = [1]
b.ys2 { |x, y| x.push(:b) }
p b
b2 = [1]
b2.ys2 { |x, y| y.push(:b2) }
p b2
c = [1]
c.ys3 { |x, n| x.push(:c) }
p c
d = [1]
d.ys4 { |n, x| x.push(:d) }
p d
e = [1]
p(e.br(true) { |x| x.push(:t) })
p e

u = [1]
u.ys2 { |x, y| x.size }
u.ys3 { |x, n| n }
u.ys4 { |n, x| x.first }
p u
w = [1]
p(w.br(true) { |x| x.size })
p w.sum
