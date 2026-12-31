# spinel: share
# As comparable_eq_reentry_method.rb, where the <=> that asks == again is a
# class's below the one a signature types: that one is Comparable itself, and its
# own <=> asks nothing.
class Counted
  include Comparable
  attr_reader :n
  #: (Integer) -> void
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
end

class Recounted < Counted
  def <=>(o)
    return 0 if self == o
    n <=> o.n
  end
end

class Pairs
  #: (Counted, Counted) -> bool
  def same(a, b) = a == b
  #: (Counted, Counted) -> bool
  def other(a, b) = a != b
  #: (Counted, untyped) -> bool
  def same_any(a, b) = a == b
end

pairs = Pairs.new
c = Counted.new(1)
r = Recounted.new(1)
p pairs.same(c, Counted.new(1)), pairs.other(c, Counted.new(2)), pairs.same_any(c, Counted.new(1)), pairs.same(c, r)
p pairs.same(r, Recounted.new(1)), pairs.other(r, Recounted.new(1)), pairs.same_any(r, Recounted.new(1)), pairs.same(r, c)
p pairs.same(r, r), pairs.other(r, r), pairs.same_any(r, r), pairs.same(r, Recounted.new(2))
