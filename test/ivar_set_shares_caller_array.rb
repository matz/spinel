# instance_variable_set stores the caller's Array itself: a push of another
# type through the instance variable is seen by the caller.
class Box
  attr_reader :items

  def take(list) = instance_variable_set(:@items, list)
  def add(value) = @items << value
end

class Mixed
  attr_reader :items

  def initialize = @items = [1, "s"]
end

class Holder
  attr_reader :list

  def initialize = @list = [1, 2]
  def give(box) = box.instance_variable_set(:@items, @list)
end

ints = [1, 2, 3]
box = Box.new
box.instance_variable_set(:@items, ints)
box.items << nil
p ints, ints.equal?(box.items)

floats = [0.5, 1.5]
box = Box.new
box.instance_variable_set("@items", floats)
box.add("s")
p floats, floats[0] * 2

own = [4, 5]
box = Box.new
box.take(own)
box.items << nil
p own

strings = ["x"]
mixed = Mixed.new
mixed.instance_variable_set(:@items, strings)
mixed.items << 1
p strings

holder = Holder.new
box = Box.new
holder.give(box)
box.items << nil
p holder.list

copied = [7, 8]
box = Box.new
box.instance_variable_set(:@items, copied.dup)
box.items << nil
p copied, copied.sum, box.items
