class Pair
  def to_ary
    p $rest
    [1, 2]
  end
end
class Other
  def to_ary
    p :second
    [3, 4]
  end
end
$rest = [9]
x = Pair.new
(a, b), c = x, p(:rhs)
p a, b, c
(a, b), (c, d) = x, Other.new
p a, b, c, d
((a, b), c), d = [x, 3], 4
p [a, b, c, d]
*r, head, (a, b) = [x]
p head.equal?(x), a, b
*$rest, (a, b), tail = [x]
p a, b, tail
result = (bag, (a, b) = [], x)
bag << 42
p result[1].equal?(x), result[0].equal?(bag), result[0], a, b
result = (bag, *, (a, b), tail = [], x)
bag << 42
p result[0].equal?(bag), result[1].equal?(x), result[0], a, b, tail
class Pair
  def to_ary(v) = [v, v]
end
