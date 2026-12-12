# `k.new(..., &pr)` on a class value, in a program that also has a Struct
# whose initialize yields (and so cannot take a proc): the object built for
# the classes the receiver holds is the call's value. The call was left
# untyped, and the object read as nil.
Point = Struct.new(:x, :y) do
  def initialize(*a)
    super(*a)
    yield self if block_given?
  end
end
class Plain
  attr_reader :v
  def initialize(v = 0, w = 0, &blk) = (@v = blk ? blk.call(v + w) : v + w)
end
class Other
  attr_reader :v
  def initialize(v = 0, w = 0, &blk) = (@v = blk ? blk.call(v + w) * 2 : v + w)
end
pr = proc { |o| o * 10 }
[Plain, Other].each do |k|
  o = k.new(1, 2, &pr)
  p o.class, o.v
  p k.new(1, 2, &pr).v
  args = [3, 4]
  p k.new(*args, &pr).v
  p k.new(1, 2).v
end
p Point.new(1, 2) { |pt| pt.x += 100 }
