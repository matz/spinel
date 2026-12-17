# A push through a tap or then block parameter wrapped in a sequence,
# (0; x).push(v), widens the receiver's Array as x.push(v) does.
b = [1]
b.tap { |x| (0; x).push(:b) }
p b
c = [1]
c.then { |x| (0; x) << :c }
p c
d = [1.5]
d.tap { |x| (0; x).push(:d) }
p d
e = [1]
e.tap { |x| (0; x).push(true) }
p e
b = [1]
b.tap { |x| (x; x).push(:b) }
p b
c = [1]
c.tap { |x| (c; x).push(:b, 3) }
p c
d = [1]
d.tap { |x| (0; x).push("s") }
p d
e = [1]
e.then { |x| (0; x).push(2) }
p e
class Object
  def ys = yield(self)
end
f = [1]
f.ys { |x| (0; x).push(:b) }
p f
