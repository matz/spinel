# `frozen?`, `clamp` with subclass bounds and `Array()` of a Time subclass's object.
class Stamp < Time; end
def f(t) = p(t.frozen?)
f(Stamp.at(1))
f(Stamp.at(1).freeze)
f(nil)
def g(t) = p(t&.frozen?)
g(Stamp.at(1))
g(nil)
p Time.at(4).clamp(Stamp.at(1), Stamp.at(2)).to_i
p Stamp.at(4).clamp(Stamp.at(1), Stamp.at(2)).to_i
p Stamp.at(0).clamp(Time.at(1), Time.at(2)).to_i
p Array(Stamp.at(1)).size
p Array(Time.at(1)).size
x = [Time.at(1), 2][0]
p Array(x).size
def h(t) = p(Array(t).size)
h(Stamp.at(1))
h(nil)
