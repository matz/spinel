# An exception class that gets Comparable or Enumerable through a module,
# and one that includes Comparable and defines <=>.

module MyC; include Comparable; end
class E3 < StandardError; include MyC; end
e = E3.new
p Comparable === e, e.is_a?(Comparable), (case e when Comparable then :y else :n end)
class P3; include MyC; end
p Comparable === P3.new

module MyE; include Enumerable; end
class E4 < StandardError; include MyE; def each; yield 1; end; end
p Enumerable === E4.new, E4.new.is_a?(Enumerable), E4.new.map { |x| x + 1 }

class E1 < StandardError
  include Comparable
  def <=>(o) = 0
end
a = E1.new
b = E1.new("m")
p a.between?(a, a), a.clamp(a, a).equal?(a), a < a, a <= a
p a == b, a != b, a == a, a.between?(b, b), a.clamp(b, b).equal?(b)
x = [a, 1][0]
p x == b, x.between?(b, b)
p [a].include?(b)

class E2 < StandardError
  include Comparable
  attr_reader :v
  def initialize(v) = (super("x"); @v = v)
  def <=>(o) = v <=> o.v
end
p E2.new(1) < E2.new(2), E2.new(2).between?(E2.new(1), E2.new(3)), E2.new(2) == E2.new(2)
p [E2.new(3), E2.new(1)].min.v
