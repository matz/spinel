# A reader's ivar a helper pushes an Integer into, whose reader value
# is handed to a Thread: a String pushed through that value reaches the ivar.
class C
  attr_reader :items

  def initialize
    @items = []
  end
end

def fill(a) = a << 1

o = C.new
fill(o.items)
t = Thread.new(o.items) { |z| z << "s" }
t.join
p o.items
