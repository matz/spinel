# An object made by `allocate` runs no initialize, so an ivar initialize
# writes reads nil on it until a write: K.allocate, an allocate in a class
# method (for its subclass too), self.class.allocate and a Class value's.

class Base
  attr_reader :n, :f
  def initialize = (@n = 1; @f = 2.5)
  def self.blank = allocate
  def twin = self.class.allocate
end
class Kid < Base
  def initialize = (super; @k = 3)
  def k = @k
end
class Other
  attr_reader :m
  def initialize = @m = 7
end
b = Base.blank
p b.n, b.f
k = Kid.blank
p k.n, k.k
p Base.new.twin.n
c = [Other, Base].first.allocate
p c.m
p Other.new.m, Kid.new.k, Base.new.n + 1
x = Base.blank
p (x.n || 0) + 5
class Foo
  def initialize(x) = @x = x
  def x = @x
  def set_x(v) = @x = v
end
o = Foo.allocate
p o.x
o.set_x(4)
p o.x
p Foo.new(9).x
