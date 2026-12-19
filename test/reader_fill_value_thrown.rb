# A reader's ivar a helper pushes an Integer into, whose reader value
# is thrown and caught: a String pushed through that value reaches the ivar.
class C
  attr_reader :items

  def initialize
    @items = []
  end
end

def fill(a) = a << 1

o = C.new
fill(o.items)
b = catch(:t) { throw :t, o.items }
b << "s"
p o.items
