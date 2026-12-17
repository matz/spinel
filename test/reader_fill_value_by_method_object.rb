# A reader's ivar a helper pushes an Integer into, whose reader value
# is read through a Method of the reader: a String pushed through that value reaches the ivar.
class C
  attr_reader :items

  def initialize
    @items = []
  end
end

def fill(a) = a << 1

o = C.new
fill(o.items)
m = o.method(:items)
m.call << "s"
p o.items
