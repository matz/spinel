# A method that answers the helper's call answers the caller's Array: one
# stored in a global and pushed a String through holds the String too.
def add_to(list, v) = list << v

class Box
  def initialize
    @items = []
  end

  def add(v) = add_to(@items, v)

  def items = @items
end

b = Box.new
$kept = b.add(1)
$kept << "s"
p b.items
