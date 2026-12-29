# minmax's comparison block runs in CRuby's order: the elements two at a time, then the lesser with the least so far and
# the greater with the greatest, a last one without a pair with both.
def seen(list)
  log = []
  r = list.minmax { |x, y| log << [x, y]; x <=> y }
  p r, log
end
seen([3, 1, 4, 1, 5])
seen([2, 9, 4, 7])
seen([2, 1])
seen([7])
seen([])
seen(%w[bb a ccc d])
seen([2.5, 1.5, 3])
seen(1..4)
seen({ a: 3, b: 1, c: 2 })

class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
end
seen(Bag.new(3, 1, 4))

# Equal ones, an answer that is no Integer, and leaving the block early.
p(%w[bb aa c d].minmax { |x, y| x.size <=> y.size })
p(%w[a b c d].minmax { |x, y| 0 })
p([3, 1, 4].minmax { |x, y| (x - y) * 0.5 })
p([3, 1, 4].minmax { |x, y| break [x, y] })
def early(a) = a.minmax { |x, y| return [x, y] if x == 4; x <=> y }
p early([3, 1, 4, 2]), early([1, 2])

# No order: the error names the two in the order the block had them.
[[3, "a", 1], ["a", 3], [1, 2, "a"], [1, 2, nil]].each do |a|
  a.minmax { |x, y| x <=> y }
rescue ArgumentError => e
  puts e.message
end

# A receiver the block empties.
a = [3, 1, 4, 1, 5]
n = 0
p(a.minmax { |x, y| n += 1; a.clear if n == 2; x <=> y })
p n
