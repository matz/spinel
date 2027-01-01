class Pair
  def to_ary = [1, 2]
end
x = Pair.new
a = [0, 3]
p (a[1, 0] = x).equal?(x)
p a
class Pair
  def to_ary = ["a", "b"]
end
b = ["c"]
b[0...0] = x
p b

class Yielding
  def to_ary = (yield if block_given?; [1, 2])
end
c = [0]
c[1, 0] = Yielding.new
p c
