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
