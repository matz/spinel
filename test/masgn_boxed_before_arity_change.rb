# The final definition has neither the arity nor the result of the one
# that runs. Nested conversion waits until the whole RHS has run.
class Parts
  def to_ary
    p :convert
    [1, 2]
  end
end
x = Parts.new
a, b = x
p a, b
tail = 0
p tail
head, *, tail = x
p head, tail
(c, d), e = x, p(:rhs)
p c, d, e
class More
  def to_ary
    p :second
    [3, 4]
  end
end
(a, b), (c, d), e = x, More.new, p(:last)
p a, b, c, d, e
result = (bag, (a, b) = [], x)
bag << 42
p result[1].equal?(x), result[0].equal?(bag), result[0], a, b
class Parts
  def to_ary(v) = 0
end
