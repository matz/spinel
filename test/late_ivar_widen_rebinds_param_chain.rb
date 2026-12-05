# A parameter handed on from one bound to an ivar made the general Array
# after the fixpoint widens in turn, and the literal another caller passes
# is built as the general Array for it.
class F
  def initialize = (@buf = Array.new(2, 0.0))
  def foreign(use)
    @other = use && @buf
    @other << "str"
  end
  def outer(a) = inner(a)
  def inner(b) = (b << 7.5; b.each_with_index { |x, i| p [x, i] })
  def go = (outer(@buf); outer([0.5]))
end
f = F.new
f.foreign(true)
f.go
