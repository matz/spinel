# SizedQueue#max= used as a value answers its argument, as an assignment
# does: a Float, an object with to_int and an Integer that may be nil, on a
# typed and on a boxed SizedQueue.
class TI
  def to_int = 3
end

sq = SizedQueue.new(1)
v = (sq.max = 2.7)
p [v, sq.max]
u = (sq.max = TI.new)
p [u.class, sq.max]
r = (sq.max = (5 rescue nil))
p [r, sq.max]
x = (sq.max = [6, nil][0])
p [x, sq.max]
i = (sq.max = 7)
p [i, sq.max]

b = [SizedQueue.new(1), 1][0]
w = (b.max = 4.5)
p [w, b.max]
t = (b.max = TI.new)
p [t.class, b.max]
