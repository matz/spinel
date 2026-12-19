# A reader's empty ivar a helper pushes an Integer into, also handed to a
# method that keeps its first rest argument in a global: a String pushed
# through the global reaches the ivar.
class C
  attr_reader :items
  def initialize
    @items = []
  end
end
def fill(a) = a << 1
def keep(*xs)
  $g = xs[0]
  nil
end
o = C.new
fill(o.items)
keep(o.items)
$g << "s"
p o.items
