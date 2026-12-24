# `==`, `!=`, `===` and `<=>` of a Time subclass's object that may be nil.
class Stamp < Time; end
def f(t, o) = p(t == o, t != o, t === o, t <=> o)
f(Stamp.at(1), Stamp.at(1))
f(Stamp.at(1), nil)
f(nil, nil)
f(nil, Stamp.at(1))
f(Stamp.at(1), 1)
def g(t)
  p(t&.===(Time.at(1)))
  p(t&.==(nil))
  p(t&.!=(nil))
  p(t&.<=>(Time.at(1)))
end
g(Stamp.at(1))
g(nil)
def h(t)
  case t
  when Time.at(1) then :hit
  else :miss
  end
end
p h(Stamp.at(1)), h(nil), Time.at(1) === Stamp.at(1)
