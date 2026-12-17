Row = Struct.new(:x)
class << Row
  alias saved []
  def send(name, value) = value
end

class Left
  def label = :left
end
class Right
  def label = :right
end
def label(left)
  (left ? Row.send(:saved, Left.new) : Right.new).label
end
p label(true)
p label(false)

Base = Struct.new(:x)
class << Base
  alias saved []
  def wrap = send(:saved, 3)
  def [](n) = Child.new(n + 1)
end
Parent = Base
class Child < Parent
end
p Child.wrap.class
p Child.wrap.x
p Base.wrap.class, Base.wrap.x
