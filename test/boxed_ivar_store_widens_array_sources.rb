# A splice, a fill or a map! through an ivar that is boxed (it also holds
# nil) stores a value of another kind than the Array it holds: the Array is
# built as the general one, as for a boxed local.
class Item
  def initialize(n) = @n = n
  def to_s = "Item(#{@n})"
end

class Holder
  def initialize(full) = @a = full ? "x y z".split : nil
  def store = (@a[0] = :s; @a)
  def splice = (@a[0, 2] = [1, 2]; @a)
  def fill = (@a.fill(1.5, 1); @a)
  def wrap = (@a.map! { |e| [e] }; @a)
  def items = (@a.map! { |e| Item.new(e) }; @a.map(&:to_s))
  def mixed = (@a.map! { |e| e == "x" ? "w" : 1 }; @a)
  def held = @a
end

p Holder.new(true).store
p Holder.new(true).splice
p Holder.new(true).fill
p Holder.new(true).wrap
p Holder.new(true).items
p Holder.new(true).mixed
p Holder.new(false).held
