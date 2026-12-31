# spinel: share
# What Array#include? and its like look for, held by nothing else, lives until
# the answer of the <=> is read: a Rational is boxed, and an object asked its >
# and <, once the <=> has returned, here with a collection in between.
class Gap
  def initialize(by, of)
    @by = by
    @of = of
  end

  # what is freed too early is written over
  def >(o)
    GC.start
    Array.new(200) { |i| @of.new(-i) }
    @by > o
  end
  def <(o) = @by < o
end

class Item
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = Gap.new(@n - o.n, Item)
end

# an Integer for an equal one
class Mixed
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = @n == o.n ? 0 : Gap.new(@n - o.n, Mixed)
end

class Ratio
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = Rational(@n - o.n, 3)
end

[Item, Mixed, Ratio].each do |k|
  xs = [k.new(1), k.new(2), k.new(3)]
  p [k, xs.include?(k.new(3)), xs.include?(k.new(4)), xs.index(k.new(2)), xs.count(k.new(3)), xs.delete(k.new(3)).n, xs.size]
end
