# The superclass sends != to self. A descendant can supply ==,
# or supply both operators with independent answers.
class Base
  def differs(n)
    self != n
  end
end

class Derived < Base
  def ==(n) = n == 1
end

class Explicit < Derived
  def !=(n) = n == 1 ? :explicit : false
end

p Base.new.differs(1)
p Derived.new.differs(1)
p Explicit.new.differs(1)
p Explicit.new.differs(2)
