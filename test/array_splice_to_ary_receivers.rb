class Typed
  def pair = [__callee__ == :to_ary ? 1 : -1, 2]
  alias to_ary pair
end
x = Typed.new
a = [0]
a[1, 0] = x
p a
def put(a, x)
  p (a[0..0] = x).equal?(x)
  a[1, 0] = x
  p a
end
put([0, "x"], x)
put([8, 9], x)
class Typed
  def to_ary = [3, 4]
end
a[0..1] = x
p a

# A failed alias call must leave the next __callee__ alone.
class NeedsArg
  def pair(v) = [__callee__ == :to_ary ? 1 : -1]
  alias to_ary pair
end
other = NeedsArg.new
target = [0]
begin
  target[1, 0] = other
rescue ArgumentError
  p other.pair(0)
end
class NeedsArg
  def to_ary(v) = [2]
end
