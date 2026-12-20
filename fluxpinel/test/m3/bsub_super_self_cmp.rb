class Item
  def <=>(other)
    raise "compared element"
  end

  def ==(other)
    raise "equated element"
  end

  def eql?(other)
    raise "eql element"
  end
end

class Items < Array
  def <=>(other) = super
  def ==(other) = super
  def eql?(other) = super
end

class Entries < Hash
  def ==(other) = super
  def eql?(other) = super
end

item = Item.new
items = Items.new([item])
p items <=> items
p items == items
p items.eql?(items)

items2 = Items.new
items2 << item
p items2 <=> items2

other = Items.new([item])
begin
  p items <=> other
rescue RuntimeError => e
  p e.message
end

h = Entries.new
h[:k] = item
p h == h
p h.eql?(h)
