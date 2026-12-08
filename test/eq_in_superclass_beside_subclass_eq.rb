# == and eql? written in a superclass, where a subclass defines == and
# aliases eql? to it: the subclass's method answers for its instances,
# Object's for the others, also through send with a name known at run time.
class Base
  def same(other)
    self == other
  end

  def strict(other)
    eql?(other)
  end

  def eq(other)
    [:eq, other]
  end

  def sent(method_id, other)
    send(method_id, other)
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
  alias eql? ==
end

class Other < Base
end

b = Base.new
l = Leaf.new(3)
p b.same(1), b.same(3), l.same(1), l.same(3)
p b.strict(3), l.strict(3), l.strict(4)
p Other.new.same(3), Other.new.strict(3)
p b.same("s"), l.same("s"), l.same(2.5), l.same(nil)
p l.same(Leaf.new(3)), l.same(Leaf.new(4)), b.same(b), b.same(Base.new)
p l.strict(Leaf.new(3)), b.strict(b), b.strict(Base.new)
p b.sent(:eq, 1), l.sent(:eq, 2)
p b.sent(:==, 3), l.sent(:==, 3), l.sent(:eql?, 3), b.sent(:eql?, 3)
