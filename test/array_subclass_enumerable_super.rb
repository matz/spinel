# A super of an Array subclass into a method Array has from Enumerable, or has
# itself in the same words (take_while): the walk of the object, with the block
# the method was given, or one of the super's own.
class Row < Array
  def group_by(&b) = super
  def partition = super
  def each_with_object(memo) = super
  def filter_map(&b) = super(&b)
  def flat_map = super
  def min_by(&b) = super
  def max_by(&b) = super.to_s
  def minmax_by(&b) = super
  def tally = super.transform_values { |n| n * 10 }
  def take_while(&b) = super + [:more]
  def drop_while(&b) = super
  def cycle(n) = super
  def each_with_index(&b)
    super { |x, i| yield i, x }
  end
end
def walk(o)
  p o.group_by { |x| x.to_s.size }, o.partition { |x| x == o[0] }
  p o.each_with_object([]) { |x, a| a << x << 0 }, o.filter_map { |x| x if x != o[1] }, o.flat_map { |x| [x, x] }
  p o.min_by { |x| x.to_s }, o.max_by { |x| x.to_s }, o.minmax_by { |x| x.to_s }, o.tally
  p o.take_while { |x| x != o[2] }, o.drop_while { |x| x != o[2] }
  seen = []
  p o.cycle(2) { |x| seen << x }, seen
  o.each_with_index { |a, b| print a.inspect, b.inspect, " " }
  puts
end
walk(Row.new([3, 10, 200]))
walk(Row.new(["b", "ccc", "aa"]))
walk(Row.new([1.5, nil, :s]))

class Own < Array
  def each
    yield 7
    yield 80
    self
  end
  def group_by(&b) = super
  def filter_map(&b) = super
end
o = Own.new([1, 2, 3])
p o.group_by { |x| x > 9 }, o.filter_map { |x| x + 1 }
by = proc { |x| x.odd? }
p Row.new([1, 2, 3]).group_by(&by), Row.new([1, 2, 3]).partition(&by)
