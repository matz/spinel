# A reader's empty ivar a helper pushes Integers into, printed by an each
# walk over the reader's value, whose answer nothing keeps.
class C
  attr_reader :items

  def initialize
    @items = []
  end
end

def fill(a) = a << 1

o = C.new
fill(o.items)
fill(o.items)
o.items.each { |x| p x }
o.items.each_with_index { |x, i| p [x, i] }
p o.items.sum
