# A break-wrapped reverse_each, each_with_index or each_entry on an object
# whose class includes Enumerable answers the object when no break is
# taken, not the Array its elements were walked from.
class Coll
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
  def inspect = "Coll#{@a}"
end
class Pairs
  include Enumerable
  def each
    yield 1, :a
    yield 2, :b
  end
  def inspect = "Pairs"
end
$n = 0
def mk = ($n += 1; Coll.new(1, 2))
p(Coll.new(1, 2).reverse_each { |x| break [:brk, x] if x == 5; x })
p(Coll.new(1, 2).reverse_each { |x| break [:brk, x] if x == 1; x })
p(Coll.new(1, 2).each_with_index { |x, i| break [:brk, x] if x == 5; x })
p(Coll.new(1, 2).each_entry { |x| break [:brk, x] if x == 5; x })
p(Pairs.new.reverse_each { |x| break [:brk, x] if x == 2; x })
p(mk.reverse_each { |x| break 0 if x == 7 })
p $n
p((1..3).each_entry { |x| break 0 if x == 7 })
