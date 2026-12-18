# each_with_index with a block on an Enumerator held boxed (a local that may
# hold another type) answers what the Enumerator's each answers.
g0 = [1, 2].each
g0 = 0 if ARGV.size > 99
p(g0.each_with_index { |x, i| })
g2 = (1..2).each
g2 = 0 if ARGV.size > 99
p(g2.each_with_index { |x, i| })
g3 = 3.times
g3 = 0 if ARGV.size > 99
p(g3.each_with_index { |x, i| })
g4 = "ab".each_char
g4 = 0 if ARGV.size > 99
p(g4.each_with_index { |x, i| })
g5 = [1, 2].each_slice(1)
g5 = 0 if ARGV.size > 99
p(g5.each_with_index { |x, i| })
g6 = Enumerator.new { |y| y << 1; :done }
g6 = 0 if ARGV.size > 99
p(g6.each_with_index { |x, i| })
p([3, 4].each_with_index { |x, i| })
p((1..2).each_with_index { |x, i| })
p({a: 1}.each_with_index { |x, i| })
p([1, 2].each.each_with_index { |x, i| })
class Bag
  include Enumerable
  def each
    yield 1
    yield 2
    :bag_each
  end
end
b = Bag.new
b = 0 if ARGV.size > 99
p(b.each_with_index { |x, i| }.class)
p(Bag.new.each_with_index { |x, i| }.class)
