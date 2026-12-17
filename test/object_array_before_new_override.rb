# Only the second call passes its array to the replacement new. The first
# one passes it to initialize and reads it back through an instance field.
class Item
  def value = 42
end

class Holder
  def initialize(items)
    @items = items
  end

  def first = @items.first.value
end

a = [Item.new]
p Holder.new(a).first

def Holder.new(items)
  items.push(1)
end

b = [Item.new]
p Holder.new(b).size
