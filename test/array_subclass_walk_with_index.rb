# The block of with_index (and each_with_index) over a blockless walk of an
# Array subclass instance, `l.map.with_index { |x, i| }`: the walk runs the
# block with the element and its index, and answers as the walk itself does,
# the ones that change the receiver answering the instance.
class L < Array
  def indexed = map.with_index { |x, i| x * i }
  def odd_places = self.select.with_index { |x, i| i.odd? }
  def each_numbered(from)
    map.with_index(from) { |x, i| yield x, i }
  end
end

class M < L; end

class Own < Array
  def map
    return [:own].each unless block_given?
    super
  end
end

l = L.new([3, 4])
p l.map.with_index { |x, i| x * i }
p l.map.with_index(1).to_a
p l.each_with_index.map { |x, i| x + i }
p l.map.each_with_index { |x, i| x * i }
p l.collect.with_index(1) { |x, i| x * i }
from = 5
p l.map.with_index(from) { |x, i| [x, i] }
p l.map.with_index(nil) { |x, i| i }
p l.indexed, l.odd_places, l.each_numbered(2) { |x, i| x - i }
p M.new([5, 6, 7]).odd_places, M.new([5, 6]).map.with_index { |x, i| x + i }

# the block's parameters
p l.map.with_index { |x| x }, l.map.with_index { |x, i| }, l.map.with_index { _1 * _2 }
rows = L.new([[1, 2], [3, 4]])
p rows.map.with_index { |(a, b), i| a * b + i }
p rows.map.with_index(1) { |(a, *b), i| [a, b, i] }
p rows.map.with_index { |r, i| r[i] }
blk = proc { |x, i| x - i }
p l.map.with_index(&blk)

# the walks that answer something else than the block's values
n = L.new([5, 6, 7, 8])
p n.select.with_index { |x, i| i > 1 }, n.filter.with_index(1) { |x, i| i == 1 }
p n.reject.with_index { |x, i| i.even? }, n.find_all.with_index { |x, i| i < 2 }.class
p n.partition.with_index { |x, i| i == 2 }, n.group_by.with_index { |x, i| i % 2 }[1]
p n.flat_map.with_index { |x, i| [x] * i }, n.filter_map.with_index { |x, i| x if i.odd? }
p n.min_by.with_index { |x, i| -i }, n.max_by.with_index { |x, i| -i }
p n.find.with_index { |x, i| i == 2 }, n.find_index.with_index { |x, i| x + i == 8 }
p n.take_while.with_index { |x, i| i < 1 }, n.drop_while.with_index { |x, i| i < 3 }
p n.each_index.with_index(1) { |x, i| x * i }.class
p n.sort_by.with_index { |x, i| -i }

# next, break, an element pushed by the block, and a closure over the index
p n.map.with_index { |x, i| next 0 if i == 1; x }
p n.map.with_index { |x, i| break i if x == 7; x }
g = L.new([1, 2])
p g.map.with_index { |x, i| g << 9 if i == 0; [x, i] }
p l.map.with_index { |x, i| -> { i } }.map(&:call)
p l.map.with_index { |x, i| l.map.with_index(1) { |y, j| [i, j] } }

# the walks that change the receiver
p n.map!.with_index { |x, i| x * i }.equal?(n), n
p n.reject!.with_index { |x, i| i == 0 }.class, n
p n.select!.with_index { |x, i| i > 5 }.class, n

# elements of several classes, none, a nil receiver skipped
p L.new([3, "a", nil, 2.5]).map.with_index { |x, i| "#{x}#{i}" }
p L.new.map.with_index { |x, i| x }
none = ARGV.empty? ? nil : l
p none&.map&.with_index { |x, i| x * i }

# a map of the class's own is called with no block
p Own.new([1, 2]).map.with_index { |x, i| [x, i] }
