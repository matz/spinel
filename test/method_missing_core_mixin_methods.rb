# A class with a method_missing answers the methods of the core modules it includes (Comparable's
# >, between? and clamp, Enumerable's) itself: method_missing takes only the names none of them has.
class Q
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def method_missing(m, *a) = m == :zzz ? :mm : super
  def respond_to_missing?(m, p = false) = m == :zzz || super
end
a, b, c = Q.new(1), Q.new(2), Q.new(3)
p [a < b, a <= b, a > b, a >= b, a == b, b.between?(a, c), c.clamp(a, b).v, a.clamp(b..c).v]
p [a.respond_to?(:>), a.respond_to?(:zzz), a.zzz]
p((a.nope rescue $!.class))
class R < Q
end
p R.new(5) > R.new(4)
class E
  include Enumerable
  def each = yield(3)
  def method_missing(m, *a) = super
end
p [E.new.to_a, E.new.sort, E.new.min]
p((E.new.foo rescue $!.class))
