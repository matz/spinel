# A reader's empty ivar a helper pushes an Integer into, walked with
# each_slice whose block pushes a String into each slice.
class C
  attr_reader :items

  def initialize
    @items = []
  end
end

def fill(a) = a << 1

o = C.new
fill(o.items)
o.items.each_slice(1) { |s| s << "x"; p s }
p o.items
