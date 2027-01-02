# spinel: share
# As comparable_eq_reentry_method.rb, where a class above has the text that asks
# == again and the <=> is a class's below: a method that names the ==, which
# finds the superclass's there, and a call on what a signature types as one.
class Value
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = @n == o.n
  def same?(o) = self == o
  def eq(o) = [self == o, self != o, self === o]
end

class Ordered < Value
  include Comparable
  def <=>(o) = same?(o) ? 0 : @n <=> o.n
end

a = Ordered.new(1)
b = Ordered.new(1)
p a.eq(b), a.eq(a), a.eq(Ordered.new(2)), a == b, a != b, a.same?(b), a.same?(a), [a].include?(b)
p Value.new(1).eq(Value.new(1)), Value.new(1).same?(Value.new(2)), a <=> b, a <=> Ordered.new(0)

# the class above is Comparable itself, and its own <=> asks nothing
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
