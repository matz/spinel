# Even a discarded query can change the receiver's element types.
module Head
  def first
    self << "from first"
  end
end
class Array
  prepend Head
  def at(index)
    self << index
  end
  def clear
    self << :kept
  end
end

class Item
end
class Shelf
  def initialize
    @items = [Item.new]
  end
  def grow
    @items.at(7)
    p @items.size, @items.last
  end
end

items = [Item.new]
items.first
p items.size, items.last
Shelf.new.grow

def reset(items)
  items.clear
  p items.size, items.last
end
reset([Item.new])

class Rows
  def initialize
    @values = [[1, 2], [3, 4]]
  end
  def grow
    @values.at(7)
    p @values.size, @values.last
  end
end
Rows.new.grow
