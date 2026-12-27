# An Array that a pattern binds to a name takes a store of another kind,
# and the names it had before see it.
a = [1]
case [a, 2]
in [x, y]
  x << "elem"
end
p a
b = [1.5]
case {list: b, n: 1}
in {list:, n: Integer}
  list << :hash
end
p b
c = [1]
case c
in whole
  whole << "whole"
end
p c
d = [1]
case d
in [Integer] => got if got.size == 1
  got << nil
end
p d
e = [1]
[0, e] => [Integer, Array => right]
right << "right"
p e
f = [1]
f.push("in") if f.empty?
if {k: f} in {k: Array => v}
  v << 2.5
end
p f
rows = [[1], [2]]
case rows
in [first, *]
  first << "row"
end
p rows
g = [1]
case [1, 2, g]
in [*, last]
  last << "last"
end
p g
def store(v)
  case v
  in [x, _] then x << "s"
  in {k: x} then x << :h
  end
end
h = [1]
i = [2.5]
store([h, 1])
store({k: i})
p h, i
class Holder
  def initialize = @list = [1]
  def go
    case @list
    in list then list << "ivar"
    end
    @list
  end
end
p Holder.new.go
# a store of the Array's own kind
j = [1, 2]
case j
in same
  same << 3
end
p j, j.sum
