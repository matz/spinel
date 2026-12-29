module Shelf
  def items = @items
end

module IntShelf
  def items(n)
    n + 0
    @items
  end
end

class C
  extend Shelf
  include IntShelf

  def initialize
    @items = [1, 2]
  end

  def self.set_items
    @items = [3]
  end
end

class D
  extend Shelf

  def self.set_items
    @items = ["a"]
  end
end

C.set_items
D.set_items
box = [1, "x"]
p [C.new.items(box[0]), C.items, D.items]
