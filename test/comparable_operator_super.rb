# super in a class's own ==, <, <=, > or >= reaches Comparable's, wherever the
# include stands: in the class, a superclass, a module or beside a superclass
# that defines the operator itself.
class V
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(V) ? v <=> o.v : nil
  def ==(o) = o.is_a?(V) && super
  def <(o) = super
  def <=(o) = super(o)
  def >(o) = !!super(o.itself)
  def >=(*a) = super
end

class Sub < V
  def ==(o) = o.is_a?(Sub) && super
  def <(o)
    r = super
    r ? :less : :not_less
  end
end

class Plain
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(Plain) ? v <=> o.v : nil
end
class PlainSub < Plain
  def ==(o) = [1].all? { super(o) }
  def <(o) = super
end

# Comparable's == stands ahead of the superclass's
class Base
  def ==(o) = :base
  def <(o) = :base
end
class Under < Base
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(Under) ? v <=> o.v : nil
  def ==(o) = super
  def <(o) = super
end

module Checked
  include Comparable
  def ==(o) = o.is_a?(Checked) && super
  def <(o) = super
end
class ByModule
  include Checked
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(ByModule) ? v <=> o.v : nil
end

Point = Struct.new(:v) do
  include Comparable
  def <=>(o) = o.is_a?(Point) ? v.abs <=> o.v.abs : nil
  def ==(o) = super
  def <(o) = super
end

def t = (p yield) rescue puts("#{$!.class}: #{$!.message}")

def try(a, b, c)
  t { [a == b, a == c, a == a, a == 5, a != b] }
  t { [a < b, b < a] }
  t { a < 5 }
  t { a < nil }
  t { [b, a].min.v }
end

try(V.new(1), V.new(2), V.new(1))
try(Sub.new(1), Sub.new(2), Sub.new(1))
try(PlainSub.new(1), PlainSub.new(2), PlainSub.new(1))
try(Under.new(1), Under.new(2), Under.new(1))
try(ByModule.new(1), ByModule.new(2), ByModule.new(1))
try(Point.new(1), Point.new(2), Point.new(-1))

a, b = V.new(1), V.new(2)
t { [a <= b, a > b, a >= b, a >= a] }
t { a.>=(b, a) }
t { [a, b].include?(V.new(2)) }
t { V.new(1) == Sub.new(1) }

# a <=> that asks == back
class Asks
  include Comparable
  def <=>(o) = self == o ? 0 : 1
  def ==(o) = super
end
t { Asks.new == Asks.new }

# a <=> whose answer is no Integer
class Odd
  include Comparable
  def initialize(r) = @r = r
  def <=>(_) = @r
  def <(o) = super
end
t { Odd.new(-1.5) < 1 }
t { Odd.new(2**70) < 1 }
t { Odd.new(nil) < 1 }
