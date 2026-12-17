# `k.new(...)`, with or without a block, on a Struct class held in a value
# (a method's answer, a local that may be a String) whose own initialize
# calls super and yields: the yielding initialize runs, as at Point.new.
def emi_id(v) = v
Point = Struct.new(:x, :y) do
  def initialize(*a)
    super(*a)
    yield self if block_given?
  end
end
Vec = Struct.new(:x, :z, :w) do
  def initialize(*a)
    super(*a)
    yield self if block_given?
  end
end
[Point, Vec].each do |k|
  p emi_id(k).new(1, 2) { |pt| pt.x += 100 }
end
class Plain
  attr_accessor :x
  def initialize(a, b)
    @x = a
    yield self if block_given?
  end
end
[Point, Plain].each do |k|
  o = emi_id(k).new(5, 6) { |pt| pt.x *= 2 }
  p o.x
end
k = Point
k = "s" if ARGV.size > 99
p k.new(1, 2) { |pt| pt.x += 100 }
p k.new(3, 4)
p emi_id(Point).new(7, 8)
