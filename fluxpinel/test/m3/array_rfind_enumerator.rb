# Array#rfind and find blockless Enumerators: reverse order, nil size, live array, ifnone.
a = [1, 2, 3, 4]
p a.rfind.to_a
p a.rfind.size
p a.rfind.inspect
p a.rfind.each { |x| x < 3 }
p a.rfind.each { |x| x > 9 }

e = a.rfind
p e.size
p e.inspect
p e.to_a
p e.each { |x| x.odd? }
p e.with_index { |x, i| i == 1 }

# live array reads
b = [10, 20, 30]
eb = b.rfind
b << 40
p eb.to_a

# string and poly arrays
p %w[a bb cc].rfind.to_a
p %w[a bb cc].rfind.size
m = [[1, 2, 3], :x][0]
p m.rfind.to_a
p m.rfind.size
p m.rfind.inspect
p m.rfind(-> { :miss }) { |x| x > 9 }
p m.rfind(-> { :miss }) { |x| x < 3 }

# ifnone
fp = -> { :miss }
p [1, 3, 5].rfind(fp) { |x| x.even? }
p [1, 3, 5].rfind(fp).each { |x| x.even? }
p [1, 2, 3].rfind(fp).each { |x| x < 3 }
p [1, 2, 3].rfind(fp).to_a

# find / detect blockless on Array, Hash, Range
p [1, 2, 3].find.to_a
p [1, 2, 3].find.size
p [1, 2, 3].find.inspect
p [1, 2, 3].find.each { |x| x > 1 }
p [1, 3, 5].find(fp).each { |x| x.even? }
p [1, 2, 3].detect.to_a
p [1, 2, 3].detect.size
p({ a: 1, b: 2 }.find.to_a)
p({ a: 1, b: 2 }.find.size)
p({ a: 1, b: 2 }.find(fp).each { |k, v| v > 9 })
p((1..4).find.to_a)
p((1..4).find.size)
p((1..4).find(fp).each { |x| x > 9 })

# the ifnone Enumerator has no size, as the blockless one has none
p [1, 2, 3, 4].rfind(fp).size
p [1, 2, 3, 4].rfind(fp).each { |x| x > 9 }

# a chained find over Struct elements is the block form: rfind.each { } is rfind { }
rs = Struct.new(:x)
p [rs.new(1), rs.new(2)].rfind.each { |v| v.x == 1 }
p [rs.new(1), rs.new(2)].find.each { |v| v.x == 2 }

# the chained shapes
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

p (1..4).find.each { |x| x > 2 }

items = [Item.new(1), Item.new(3)]
p items.rfind(-> { :none }).each { |x| x.v == 3 }
p items.rfind(nil).each { |x| x.v == 9 }
p [Item.new(1), Item.new(3)].rfind(-> { :none }).each { |x| x.v == 9 }

# a stored ifnone Enumerator walked with an index
e = [3, 1, 2, 4].rfind(-> { :none })
p e.each_with_index { |x, i| x > 2 }
p e.with_index { |x, i| x > 9 }
