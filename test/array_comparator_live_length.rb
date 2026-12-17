# The comparator can shrink the array or append another candidate.
a = [1, 2, 3, 4, 5]
p a.max { |x, y| a.delete(y); x <=> y }
p a

b = ["z", "m"]
p b.min { |x, y| b << "a" if b.size == 2; x <=> y }

class Item
  attr_reader :n
  def initialize(n) = @n = n
end

# A mixed array keeps the boxed path. The winner must survive removal.
values = [Item.new(2), Item.new(1), :unused]
winner = values.max do |x, y|
  values.clear
  GC.start
  x.n <=> y.n
end
p winner.n
