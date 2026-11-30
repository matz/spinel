# --emit-rbs writes RBS that --rbs reads back: a class two modules share by
# its leaf (A::Item, B::Item) by its path, a method defined again as one def
# of overloads, and none of the compiler's own helper methods.
module A
  class Item
    def v = 1
  end
end
module B
  class Item
    def v = "b"
  end
end
class Bag
  def add(x) = x + 1
  p Bag.new.add(1)
  def add(x, y) = "#{x}#{y}"
  p Bag.new.add(:a, :b)
end
p [1, 2].any? { |x| x > 1 }
p A::Item.new.v, B::Item.new.v
# ...nor a class the compiler makes for itself: a singleton class, a
# reopened builtin's, an anonymous Struct.
class Lone
  def tag = "lone"
end
o = Lone.new
def o.tag = "special"
p o.tag
class Class
  def note = :c
end
q = Struct.new(:b) { def half = b / 2 }
p q.new(8).half
# ...and an instance variable the class body sets is the class object's.
class Origin
  @origin = "class"
  def self.origin = @origin
  def initialize(x) = @x = x
end
p Origin.new(1).instance_variables, Origin.origin
