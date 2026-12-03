# An index op-assign whose receiver is in parentheses, a read or an
# assignment of a variable, stores a result of another kind as the bare
# receiver does: the Array widens.
a = [1, 2]
(a)[1] += 0.5
p a
b = [1, 2]
(r = b)[1] += 0.5
p b
p r
c = [1, 2]
c[1] += 0.5
p c
d = [1, 2]
(0; s = d)[0] -= 0.25
p d
e = [[1, 2], [3, 4]]
(w = e[1])[1] -= Rational(1, 2)
p e
p w
f = [1, 2]
((f))[0] *= 1.5
p f
g = [1, 2]
(h = g)[1] = 0.5
p g
k = [1, 2]
(m = k) << 0.5
p k
class Box
  def initialize = @xs = [1, 2]
  def bump
    (@xs)[0] += 0.5
    (@ys = @xs)[1] += 0.5
    @xs
  end
end
p Box.new.bump
