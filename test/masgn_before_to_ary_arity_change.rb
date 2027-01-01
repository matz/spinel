# The later arity does not prevent the earlier multiple assignment
# from entering to_ary. The assignment still returns the source.
class Pair
  def to_ary = [1, 2]
end
x = Pair.new
a, b = x
p a, b
result = (c, d = x)
p c, d, result.equal?(x)
class Pair
  def to_ary(v) = [v, v]
end
