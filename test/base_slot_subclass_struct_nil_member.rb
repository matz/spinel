# A Struct member a subclass re-declares with attr_accessor reads through a
# switch on the object's class; its other arm, the member itself, boxed nil
# as 0 where the member held nil (an Integer member with a nil bit), also
# behind `||=`.
Point = Struct.new(:x, :y)

class P4 < Point
  attr_accessor :y
  def fill = (self.y ||= 9; y)
end

class Point
  def fill2 = (self.y ||= 8; y)
end

q = Point.new(5, nil)
p q.y
q.y ||= 4
p q.y
p Point.new(1, nil).fill2
p P4.new(1, nil).fill
p P4.new(1, nil).fill2

class Pt < Struct.new(:a, :b)
  def getb = self.b
  def bump = (self.b ||= 9; self)
end

class Pt2 < Pt
  attr_accessor :b
end

x = Pt.new(1, nil)
p x.getb
x.b = 3
p x.getb
p Pt2.new(1, 2).getb
p Pt.new(1, nil).bump.b
