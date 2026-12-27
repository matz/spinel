# spinel: int64
# A blockless Enumerable method on a boxed object of the program's
class Pair
  include Enumerable
  def initialize(*l) = @l = l
  def each
    @l.each { |x| yield x }
    self
  end
  def inspect = "pair"
end
class Handed < Pair
  def each(&b)
    @l.each(&b)
    self
  end
end
class Lazy
  include Enumerable
  def each
    return to_enum(:each) unless block_given?
    n = 0
    loop { yield n += 1 }
  end
end

[Pair.new(1, 2), Handed.new(1, 2), Pair.new, [1, 2]].each do |x|
  p [x.group_by.size, x.flat_map.size, x.collect_concat.size, x.filter_map.size, x.partition.size]
  p [x.min_by.size, x.max_by.size, x.minmax_by.size, x.find.size, x.detect.size]
  p [x.each_entry.size, x.reverse_each.size, x.map.size]
  p x.group_by.to_a, x.partition.with_index.to_a
  p x.group_by.each { |v| v.odd? }, x.min_by.with_index { |v, i| -i }
end
[Pair.new(1), [1]].each { |x| p x.group_by, x.detect, x.filter_map.next }
[Lazy.new, [1]].each { |x| p x.group_by.next }

# an each that never ends is not walked ahead
class Endless
  include Enumerable
  def each
    loop { yield 1 }
  end
end
[[1], Endless.new].each do |x|
  p x.first(2)
end

# take_while's and drop_while's helpers are not the class's to miss
class Missing < Pair
  def method_missing(name, *args) = [:missing, name]
  def respond_to_missing?(name, all = false) = true
end
[Missing.new(1, 2, 3), [1, 5]].each do |x|
  p x.take_while.size, x.drop_while.size, x.take_while { |v| v < 3 }
end
p Missing.new(1).other

# an each that ends far away, or whose Array grows as it is walked: made, or
# refused with NotImplementedError where the values are walked ahead
class Far
  include Enumerable
  def each
    (1..1_000_000_000_000).each { |x| yield x }
  end
end
class Grows
  include Enumerable
  def initialize
    @a = [1, 2]
    @h = Hash.new { |_, _| @a.push(3); 1 }
  end
  def each
    @a.each { |x| @h[x]; yield x }
  end
end
def made
  yield
  :made
rescue NotImplementedError
  :made
end
[[1], Far.new, Grows.new].each do |x|
  p made { x.group_by }, made { x.find }
  p made { x.flat_map.size }
end
