# A reader's ivar a helper pushes an Integer into, where the class object
# has an ivar of the same name with a reader of its own: the class's
# Array takes a String, and neither reaches the other.
class C
  @items = []

  class << self
    attr_reader :items
  end

  attr_reader :items

  def initialize
    @items = []
  end
end

def fill(x) = x << 1

c = C.new
fill(c.items)
C.items.concat(["t"])
p c.items, C.items
