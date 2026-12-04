# An operator method of the program that yields, called with a block on a
# value of more than one type, runs with that block; an Integer beside it
# answers its own operator and leaves the block alone.
class V
  def initialize(n) = @n = n
  def %(o)
    yield @n + o
  end
  def +(o)
    block_given? ? yield(@n, o) : @n + o
  end
  def -(o) = yield(@n - o)
  def *(o) = yield(@n * o)
  def <=>(o) = yield(o)
  def <(o) = yield(o)
  def &(o) = yield(o)
  def >>(o) = yield(o)
  def **(o) = yield(o)
  def [](i) = yield(i)
  def []=(i, v)
    yield i, v
  end
end

2.times do |i|
  v = [V.new(3), 6][i]
  p(v.%(4) { |s| s * 2 })
  p(v.+(5) { |a, b| a * b })
  p(v + 5)
  p(v.-(1) { |x| [:minus, x] })
  p(v.*(2) { |x| [:times, x] })
  p(v.<=>(2) { |x| [:cmp, x] })
  p(v.<(2) { |x| [:lt, x] })
  p(v.&(2) { |x| [:and, x] })
  p(v.>>(1) { |x| [:shr, x] })
  p(v.**(2) { |x| [:pow, x] })
  p(v.[](1) { |x| [:at, x] })
end
w = [V.new(1), {}][0]
w.[]=(1, 2) { |a, b| p [:set, a, b] }
