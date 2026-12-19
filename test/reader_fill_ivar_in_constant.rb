# A reader's ivar a helper pushes an Integer into, which initialize also
# keeps in a constant's Array: a String pushed through the constant
# reaches it.
REG = []

def fill(x) = x << 1

class A
  attr_reader :items

  def initialize
    @items = []
    REG << @items
  end
end

a = A.new
fill(a.items)
REG[0] << "s"
p a.items
