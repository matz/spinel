# != written in a superclass, where a subclass defines ==: the subclass's
# == answers for its instances, Object's for the others.
class Base
  def differs(other)
    self != other
  end

  def differs_int(n)
    self != n
  end

  def differs_str(s)
    self != s
  end
end

class Leaf < Base
  attr_reader :n

  def initialize(n = 0)
    @n = n
  end

  def ==(other)
    other.is_a?(Integer) ? other == @n : other.is_a?(Leaf) && other.n == @n
  end
end

class Other < Base
end

class Deep < Leaf
end

b = Base.new
l = Leaf.new(3)
p Leaf.new(1) == Leaf.new(1)
p b.differs(3), l.differs(3), l.differs(4)
p Other.new.differs(3), Deep.new(5).differs(5), Deep.new(5).differs(6)
p b.differs("s"), l.differs("s"), l.differs(2.5), l.differs(:y)
p l.differs(Leaf.new(3)), l.differs(Leaf.new(4)), b.differs(b), b.differs(Base.new)
p b.differs_int(3), l.differs_int(3), l.differs_int(4), Deep.new(5).differs_int(5), Other.new.differs_int(3)
p b.differs_str("s"), l.differs_str("s")

# ... also where the subclass's == has a caller of its own with another class
# of argument
class Shape
  def differs(other)
    self != other
  end
end

class Any < Shape
  def ==(other) = true
end

p Any.new == Any.new
p Shape.new.differs(3), Any.new.differs(3)
