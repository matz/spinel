# spinel: gc-stress
# A method only the subclasses define, called on an object held as their
# base, dispatches on the object's class through a box. When the receiver
# is an attribute read off a local, the box is held in a rooted temp, which
# keeps the object alive while an arm replaces the attribute and collects;
# the dispatch's own copy of the box needs no second root.

class Shape
  def initialize(w) = @w = w
end
class Circle < Shape
  def area(x)
    $cur.refill(Square.new(99))
    GC.start
    junk = (1..20).map { |i| "c#{i}" * 2 }
    x * @w + junk.size
  end
end
class Square < Shape
  def area(x)
    $cur.refill(Square.new(99))
    GC.start
    junk = Array.new(20) { |i| [i, "s#{i}"] }
    x - @w + junk.size
  end
end
class Slot
  def initialize(shape) = @shape = shape
  attr_reader :shape
  def refill(s) = @shape = s
end
def make_shape(i) = i.even? ? Circle.new(i) : Square.new(i)
def reset(slot, i) = slot.refill(make_shape(i))

# two receivers in one statement, each the only reference left once its arm
# replaces the attribute
a = Slot.new(make_shape(0))
b = Slot.new(make_shape(1))
total = 0
6.times do |i|
  reset(a, i)
  reset(b, i + 1)
  $cur = a
  total += a.shape.area(i) + (($cur = b) && b.shape.area(i))
end
p total
