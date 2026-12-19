# A reader's empty ivar a helper pushes an Integer into, where a module
# the class includes hands the ivar to a global: a String pushed through
# the global reaches the ivar.
module Keep
  def keep = $g = @items
end

class B
  attr_reader :items

  def initialize
    @items = []
  end
end

class C < B
  include Keep
end

def fill(a) = a << 1

c = C.new
fill(c.items)
c.keep
$g << "s"
p c.items
