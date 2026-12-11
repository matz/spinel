# A method that forwards its `&blk` to `k.new` on a class value, called
# with a proc (`build(k, &pr)`): the initialize that keeps a `&blk` gets
# that proc, and one that yields runs it, as with a literal block.
class Plain
  attr_reader :v
  def initialize(v = 0, w = 0, &blk) = (@v = blk ? blk.call(v + w) : v + w)
end
class Other
  attr_reader :v
  def initialize(v = 0, w = 0, &blk) = (@v = blk ? blk.call(v + w) * 2 : v + w)
end
class Yielder
  attr_reader :v
  def initialize(v = 0, w = 0) = (@v = block_given? ? yield(v + w) : v + w)
end
def build(k, a, b, &blk) = k.new(a, b, &blk)
def build_all(k, *args, &blk) = k.new(*args, &blk)
pr = proc { |o| o * 10 }
[Plain, Other, Yielder].each do |k|
  p build(k, 1, 2, &pr).v
  p build(k, 1, 2).v
  p build_all(k, 3, 4, &pr).v
  p build(k, 1, 2) { |o| o + 100 }.v
end
