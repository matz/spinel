class Odd < String
  def eql?(other) = false
end
a = Odd.new("k")
b = Odd.new("k")
def a.eql?(other) = true
def b.eql?(other) = true
p({ a => 1 }.key?(b), [a, b].uniq.size, ([a] & [b]).size)

class Item
  def name = :item
end
x = Item.new
y = Item.new
def names(x, y) = [x.name, y.name]
p names(x, y)
def x.name = :special
GC.start
p names(x, y)
class List < Array
end
list = List.new
def list.[](i) = :special
p list[0], List.new[0]
