# A bare `new` in a class method that a subclass's own reaches by super makes the subclass's object, for a Struct, a Data
# and an exception class as for any other.
B1 = Struct.new(:a) do
  def self.mk(x) = new(x + 1)
end
class R1 < B1
  def self.mk(x) = super(x)
end
p R1.mk(1)
class B2 < Struct.new(:a)
  def self.mk(x) = new(x + 1)
end
class R2 < B2
  def self.mk(x) = super(x)
end
p R2.mk(1)
B3 = Struct.new(:a) do
  def self.mk(x) = [self, new(x)]
  def self.ot = self
end
class R3 < B3
  def self.mk(x) = [super(x), super]
 def self.ot = super
end
p R3.mk(1), R3.ot
class E4 < StandardError
  def self.mk(m) = new(m)
  def self.ra(m) = raise(new(m))
end
class F4 < E4
  def self.mk(m) = super
  def self.ra(m) = super
end
p F4.mk("x")
begin; F4.ra("y"); rescue F4 => e; p e; end
E5 = Data.define(:a) do
  def self.mk(m) = new(a: m)
  def self.m2(m) = new(m)
end
class F5 < E5
  def self.mk(m) = super
  def self.m2(m) = super
end
p F5.mk(2), F5.m2(3)
E6 = Struct.new(:a) do
  def self.mk(m) = new(m)
end
class F6 < E6
  def initialize(x) = super(x * 2)
  def self.mk(m) = super
end
class G6 < E6
  def self.mk(m) = super(m + 1)
end
p F6.mk(2), E6.mk(2), G6.mk(3)
class E7 < StandardError
  def initialize(m, k: 0) = (super(m); @k = k)
  attr_reader :k
  def self.mk(m) = new(m, k: 3)
end
class F7 < E7
  def self.mk(m) = super
end
class G7 < E7
  def initialize(m, k: 1) = super(m + "g", k: k + 1)
  def self.mk(m) = super(m + "!")
end
p F7.mk("x"), G7.mk("x"), E7.mk("x"), G7.mk("x").k
class P8 < Struct.new(:x, :y)
  def self.at(x, y) = new(x, y)
  def self.origin = new(0, 0)
  def self.parse(s) = new(*s.split(",").map(&:to_i))
  def self.kw(**o) = new(o[:x], o[:y])
  def self.each_at(l) = l.map { |v| new(v, v) }
  def self.wrap = [new(yield, 1)]
end
class Q8 < P8
  def self.at(x, y) = super(x + 1, y)
  def self.origin = super
  def self.parse(s) = super
  def self.kw(**o) = super
  def self.each_at(l) = super
  def self.wrap = super
end
p Q8.at(1, 2), P8.at(1, 2), Q8.origin, Q8.kw(x: 1, y: 2), Q8.each_at([1, 2])
p Q8.origin.is_a?(Q8), P8.origin.is_a?(Q8), Q8.origin == Q8.new(0, 0), Q8.origin == P8.origin
class P9 < Struct.new(:x, :y)
  def self.parse(s) = new(*s.split(",").map(&:to_i))
  def self.wrap = [new(yield, 1)]
end
class Q9 < P9
  def self.parse(s) = super
  def self.wrap = super
end
p Q9.parse("3,4")
p Q9.wrap { 5 }
n9 = 0
P9.define_singleton_method(:inc) { n9 += 1 }
class P9
  def self.eff = new(inc, inc)
end
class Q9
  def self.eff = super
end
p Q9.eff, P9.eff, n9
