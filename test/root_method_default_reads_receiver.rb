# An omitted default of a method of Object's, or of a top-level def, reads
# the receiver of the call where a subclass overrides the method.
class Object
  def part(x = self)
    yield x
    :part
  end

  def field(x = @v, y: twice)
    [x, y]
  end
end

public def top(x = @v, y = x + twice)
  yield x, y
  :top
end

class Base
  def initialize(v) = @v = v
  def twice = @v * 2

  def typed(other)
    p other.part { |v| p v.equal?(other), v.equal?(self) }
    p other.field, other.field(0), other.field(y: 0), field
    p other.top { |a, b| p [a, b] }
  end
end

class Sub < Base
  def part(x = self) = yield(x) || :sub_part
  def field(x = @v, y: twice) = [:sub, x, y]
  def top(x = @v, y = x + twice) = yield(-x, -y)
end

class Root < Object
  def initialize(v) = @v = v
  def twice = @v * 2

  def typed(other)
    p other.part { |v| p v.equal?(other), v.equal?(self) }
    p other.field, other.field(0), other.field(y: 0), field
  end

  def boxed(other)
    p other.part { |v| p v.equal?(other), v.equal?(self) }
    p other.field, other.field(0), other.field(y: 0)
  end
end

class Leaf < Root
  def part(x = self) = yield(x) || :leaf_part
  def field(x = @v, y: twice) = [:leaf, x, y]
end

Base.new(1).typed(Base.new(2))
Sub.new(3).typed(Base.new(4))
Root.new(1).typed(Root.new(2))
Leaf.new(3).typed(Root.new(4))
[Root.new(5), Leaf.new(6)].each { |o| Root.new(7).boxed(o) }
