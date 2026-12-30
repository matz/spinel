# a Struct's to_a is not what a pattern reads
T = Struct.new(:a, :b) do
  def to_a = [9]
end
U = Struct.new(:a) do
  def each = yield(7)
end
V = Struct.new(:a, :b) do
  undef deconstruct
end
W2 = Struct.new(:a, :b) do
  undef to_a
end
class Sub < T; end
Dt = Data.define(:q)
def show(o)
  case o
  in [x, y] then [:two, x, y]
  in [x] then [:one, x]
  else :none
  end
end
[T.new(1, 2), U.new(3), V.new(1, 2), W2.new(5, 6), Sub.new(7, 8), [4], nil].each { |o| p show(o) }
p [[T.new(1, 2)], [U.new(3)]].map { |o| case o; in [[x, *r]] then [x, r]; else :none; end }
