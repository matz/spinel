# spinel: gc-stress
# The == of an Array or Hash subclass runs once for a compare, also where it calls super.
class Integer; def ==(o) = o.to_s == to_s; end
class Sub < Array
  def ==(o)
    $n += 1
    super
  end
end
class HS < Hash
  def ==(o)
    $n += 1
    super
  end
end
def n
  $n = 0
  r = yield
  p [r, $n]
end
a = Sub.new([1, 5]); b = Sub.new([1, "x"]); c = Sub.new(["1", 5]); d = [1, 5]
n { a == b }
n { b == a }
n { a == c }
n { c == a }
n { a == d }
n { d == a }
n { a == a }
n { a != b }
n { [a] == [c] }
n { [c, a].count(a) }
n { [a, a].count(a) }
n { [b, c].index(a) }
i = Sub.new([1, 2]); j = Sub.new([1, 2])
n { i == j }
n { j == i }
n { i == [1, 2] }
h = HS.new; h[1] = 2; h[3] = "x"
g = HS.new; g[1] = "2"; g[3] = "x"
n { h == g }
n { g == h }
n { h == { 1 => 2, 3 => "x" } }
n { h != g }
n { [h] == [g] }
n { [g, h].count(h) }
