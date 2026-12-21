# `alias eql? ==` names Comparable's ==, so Hash keys, Set, uniq and a direct
# call all compare by <=>, whatever == the class or a subclass has later.
class Span
  include Comparable
  attr_reader :b, :e
  def initialize(b, e); @b = b; @e = e; end
  def <=>(o) = o.is_a?(Span) ? [b, e] <=> [o.b, o.e] : nil
  alias_method :eql?, :==
  def hash = [b, e].hash
end

class Seen
  def initialize = @s = Set.new
  def add(r) = @s.add?(r) ? true : false
end
seen = Seen.new
p seen.add(Span.new(1, 1)), seen.add(Span.new(1, 1)), seen.add(Span.new(1, 2))
h = {}
h[Span.new(3, 4)] = 1
p h[Span.new(3, 4)], h.key?(Span.new(3, 4)), h[Span.new(3, 5)]
p [Span.new(1, 2), Span.new(1, 2), Span.new(2, 2)].uniq.size
p ([Span.new(1, 2), Span.new(3, 4)] & [Span.new(1, 2)]).size
p ([Span.new(1, 2)] - [Span.new(1, 2)]).size
p [Span.new(1, 2), Span.new(1, 2), Span.new(2, 2)].tally.values
p Span.new(1, 2).eql?(Span.new(1, 2)), Span.new(1, 2).eql?(Span.new(1, 3)), Span.new(1, 2).eql?(5)

# keys of several classes in one Hash
class Tag
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o.is_a?(Tag) && n == o.n
  def eql?(o) = self == o
  def hash = 7
end
mixed = { Span.new(1, 2) => :span, Tag.new(3) => :tag, 5 => :int }
p mixed[Span.new(1, 2)], mixed[Tag.new(3)], mixed[Tag.new(4)], mixed[5]

# an == defined after the alias is not what it names
class Later
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def hash = v.hash
  alias eql? ==
  def ==(o) = false
end
p Later.new(1).eql?(Later.new(1)), Later.new(1) == Later.new(1), { Later.new(1) => 1 }[Later.new(1)]

# Comparable from a superclass, and a subclass with an == of its own
class Base
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(Base) ? v <=> o.v : nil
  def hash = v.hash
end
class Kid < Base
  alias eql? ==
end
class Loud < Kid
  def ==(o) = false
end
p({ Kid.new(1) => 1 }[Kid.new(1)], { Loud.new(1) => 1 }[Loud.new(1)], { Base.new(1) => 1 }[Base.new(1)])

# the receiver itself is eql? without a call of <=>
class Loudly
  include Comparable
  def <=>(o)
    puts "<=>"
    0
  end
  alias eql? ==
end
x = Loudly.new
p x.eql?(x), x.eql?(Loudly.new)

# the class's own ==, ahead of the alias
class Own
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def ==(o) = v % 10 == o.v % 10
  alias eql? ==
  def hash = 1
end
p({ Own.new(1) => 1 }[Own.new(11)])

# a superclass that includes Comparable only after the alias: it names Object's ==
class LateParent; end
class LateKid < LateParent
  def <=>(o) = 0
  def hash = 0
  alias eql? ==
end
class LateParent
  include Comparable
end
p({ LateKid.new => 1 }[LateKid.new])

# included by an earlier body of the superclass, or of the class itself
class EarlyParent; end
class EarlyParent
  include Comparable
end
class EarlyKid < EarlyParent
  def <=>(o) = 0
  def hash = 0
end
class EarlyKid
  alias eql? ==
end
p({ EarlyKid.new => 1 }[EarlyKid.new])
class Reopened
  include Comparable
  def <=>(o) = 0
  def hash = 0
end
class Reopened
  alias eql? ==
end
p({ Reopened.new => 1 }[Reopened.new])
