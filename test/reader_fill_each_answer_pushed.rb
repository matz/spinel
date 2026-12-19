# A reader's empty ivar a helper pushes an Integer into, walked with each
# whose answer is pushed a String into: the String reaches the ivar.
class C
  attr_reader :items

  def initialize
    @items = []
  end
end

def fill(a) = a << 1

o = C.new
fill(o.items)
o.items.each { |x| x }.push("s")
p o.items
