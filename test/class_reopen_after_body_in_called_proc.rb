# A class a module opens inside a lambda's or a block's body, whatever calls the
# body, is the class a later header of its path or of a constant naming it reopens.
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new(-> { module Shop
  class Item
  end
end }).v.call
Goods = Shop::Item
class Goods
  LIMIT = 3
end
p Shop::Item::LIMIT
p Goods::LIMIT
class Shop::Item
  SIZE = 5
  def hi = :hi
end
p Goods::SIZE
p Goods.new.hi
p Goods.equal?(Shop::Item)

def run(&b) = b.call
run { module Yard
  class Gate
    def a = 1
  end
end }
class Yard::Gate
  WIDE = 4
  def b = 2
end
p Yard::Gate::WIDE, Yard::Gate.new.a + Yard::Gate.new.b

# two such bodies open the one class
def call_it(l) = l.call
call_it(-> { module Mill
  class Wheel
    LOW = 1
  end
end; nil })
call_it(-> { module Mill
  class Wheel
    HIGH = 2
  end
end; nil })
p Mill::Wheel::LOW, Mill::Wheel::HIGH

# a body that never ran: the constant's write raises, and the header after it
# opens a class of its own
later = -> { module Dock
  class Crane
  end
end; nil }
begin
  Hoist = Dock::Crane
rescue NameError => e
  puts e.message
end
class Hoist
  REACH = 9
end
p Hoist::REACH, Hoist.name
later.call
p Dock::Crane.const_defined?(:REACH)

# a body that never runs opens nothing: the later header's superclass is the class's
class Left; def side = :left; end
class Right; def side = :right; end
module Depot; end
unused = lambda do
  module Depot
    class Box < Left; end
  end
end
class Depot::Box < Right; end
p Depot::Box.superclass, Depot::Box.new.side, unused.lambda?
