# A blockless find or rfind chained with a block.
class Item
  attr_reader :v
  def initialize(v) = @v = v
  def inspect = "Item#{v}"
end
V = [5, 6, 7]

p [1, 2, 3, 4].rfind.with_index { |x, i| x == 2 }
a = ["b", "a"]
p a.rfind.with_index(1) { |x, i| x == "b" }
p [].rfind.with_index { |x, i| true }
p [1, 2, 3].rfind.each_with_index { |x, i| x > 5 }
p V.rfind.with_index { |x, i| x == 6 }

p ("a".."d").find.each { |x| x > "b" }
p ("a".."d").find.each { |x| x > "z" }
p ("a".."d").detect.each { |x| x > "b" }
p (1..4).find.each { |x| x > 2 }
p(("a".."d").find.each { |x| break x + "!" if x == "b" })

items = [Item.new(1), Item.new(3)]
p items.rfind(-> { :none }).each { |x| x.v == 3 }
p items.rfind(nil).each { |x| x.v == 9 }
p [Item.new(1), Item.new(3)].rfind(-> { :none }).each { |x| x.v == 9 }
