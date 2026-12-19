# A reader's ivar a helper pushes an Integer into, whose reader value
# is a proc's answer: a String pushed through that value reaches the ivar.
class C
  attr_reader :items

  def initialize
    @items = []
  end
end

def fill(a) = a << 1

o = C.new
fill(o.items)
pr = proc { o.items }
pr.call << "s"
p o.items
