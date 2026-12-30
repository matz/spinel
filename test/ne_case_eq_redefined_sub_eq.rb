# spinel: share
# Delegated === and != in a base class must read every subclass's live ==
# return type consistently across emit_dispatch_in, emit_case_eq_identity,
# emit_call_object_override_arms, and dispatch_ret_over, including when a
# subclass redefines == with a different answer type or when the base class
# later defines != or === (making earlier calls pinned for !=/=== only).
class Shape
  def ==(o) = true
  def matches(o) = self === o
  def pick(arr) = arr.grep(self).size
end
class Square < Shape
  def ==(o) = nil
end
s = Shape.new
q = Square.new
p [q.matches(s), q.pick([s])]
class Square
  def ==(o) = true
end
p [q.matches(s), q.pick([s])]

class BaseNe
  def ==(o) = true
  def differs(o) = self != o
end
class SubNe < BaseNe
  def ==(o) = 0
end
class SubNeOpt < BaseNe
  def ==(o) = o == 1 ? 0 : nil
end
p [SubNe.new.differs(1), SubNeOpt.new.differs(1), SubNeOpt.new.differs(2)]
class BaseNe
  def !=(o) = :late
end
p [SubNe.new.differs(1), SubNeOpt.new.differs(1)]

class BaseEq3
  def ==(o) = true
  def matches(o) = self === o
end
class SubEq3 < BaseEq3
  def ==(o) = 0
end
b3 = BaseEq3.new
s3 = SubEq3.new
p [s3.matches(b3), s3.matches(1)]
class BaseEq3
  def ===(o) = :late3
end
p [s3.matches(b3), s3.matches(1)]

# A receiver that may be nil: nil === o runs no ==, whatever kind the classes
# below answer.
class Node
  def ==(o) = true
  def link(k) = (@up = k == 0 ? nil : self)
  def up?(o) = @up === o
  def near?(k, o)
    x = k == 0 ? nil : self
    x === o
  end
  def hits(list) = list.grep(@up).size
end
class Leaf < Node
  def ==(o) = nil
end
leaf = Leaf.new
other = Node.new
leaf.link(0)
p [leaf.up?(other), leaf.near?(0, other), leaf.hits([other])]
leaf.link(1)
p [leaf.up?(other), leaf.near?(1, other), leaf.hits([other])]
class Leaf
  def ==(o) = true
end
p [leaf.up?(other), leaf.near?(1, other), leaf.hits([other])]
leaf.link(0)
p [leaf.up?(other), leaf.near?(0, other), leaf.hits([other])]
