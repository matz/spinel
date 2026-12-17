# A local written inside an Array or Hash literal (or a splat or keyword
# argument) is set for the statements after it: a Rational or Complex
# there keeps its own slot.
module Comparable
  def mark = "m"
end
a = [r = 1r]
p r.mark
b = [c = 1i]
p c.real
h = {k: (q = 2r)}
p q.mark, h
def kw(**o) = o
p kw(x: (w = 3r))
p w.mark
e = [*(f = [1r])]
p f.first.mark, e
p a, b
g = [1, (u = 1..2)]
p u.sum, g
if ARGV.size > 99
  t = [(v = 5r)]
end
p v
