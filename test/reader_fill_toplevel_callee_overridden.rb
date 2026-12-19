# A reader's empty ivar handed, by a receiverless call in a class's
# method, to a top-level method a subclass's own method of that name
# overrides: it keeps the Array in a global, and a String pushed through
# the global reaches the ivar.
class C
  attr_reader :items
  def initialize
    @items = []
  end
end
def take(a)
  a << 1
  nil
end
class Taker
  def run(o)
    take(o.items)
    nil
  end
end
class Keeper < Taker
  def take(a)
    $g = a
    nil
  end
end
o = C.new
take(o.items)
Keeper.new.run(o)
$g << "s"
p o.items
