# A reader's empty ivar handed to a method a subclass overrides: the base
# pushes an Integer, the override keeps the Array in a global, and a
# String pushed through the global reaches the ivar.
class C
  attr_reader :items
  def initialize
    @items = []
  end
end
class Taker
  def take(a)
    a << 1
    nil
  end
end
class Keeper < Taker
  def take(a)
    $g = a
    nil
  end
end
def pick(n) = n == 0 ? Taker.new : Keeper.new
o = C.new
pick(0).take(o.items)
pick(1).take(o.items)
$g << "s"
p o.items
