# A yielding method whose default reads self keeps its proc form: a splice declines it where the receiver has no
# handle, and the call then runs the clone.
class W
  def initialize(xs) = (@xs = xs; @x = 5)
  def walk(x = @x, &b)
    yield x if x < 0
    @xs.each { |v| b.call(v * x) }
    x
  end
end
w = W.new([1, 2])
p w.walk { |v| p v }
p(w.walk(3) { |v| p v } + 1)
class V < W; end
p V.new([3]).walk { |v| p v }
