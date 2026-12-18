# A nested find pattern binds from the window its condition matched: a
# matcher in it (a pin's ===, a class's self.===) runs once per element
# tried, as in CRuby, at any depth and inside an array, a hash or a find.

$n = 0
class Two
  def ===(x) = ($n += 1; x == 2)
end
class TwoK
  def self.===(x) = ($n += 1; x == 2)
end
m = Two.new

case [[1, 2, 3]]
in [[*l, ^m, *r]] then p [l, r]
end
p $n
case [[1, 2, 3]]
in [[*l, TwoK, *r]] then p [l, r]
end
p $n
case [[[0, 2, 4]]]
in [[[*a, ^m, *b]]] then p [a, b]
end
p $n
case [[3], [1, 2], 8]
in [*x, [*a, ^m, *b], *y] then p [x, a, b, y]
end
p $n
case({k: [7, 2]})
in {k: [*a, ^m, *b]} then p [a, b]
end
p $n
case [[[[1, 2]]]]
in [[[[*a, TwoK, *b]]]] if a.size == 0 then p [a, b]
in [[[[*a, TwoK]]]] then p [:second, a]
end
p $n
v = (case [[1, 2]]; in [[*a, ^m, *b]] then a.size; else -1; end) +
    (case [[2, 3]]; in [[*c, ^m, *d]] then d.size; else -1; end)
p v, $n

def find_in(v, m)
  case v
  in [[*a, ^m, *b]] then [a, b]
  else :no
  end
end
p find_in([[4, 2]], m), find_in([[1, 3]], m), find_in([0, 1][0], m), $n
