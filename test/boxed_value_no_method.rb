# `value` on a receiver whose class is not known: a thread's, an object's own or
# a reader, and NoMethodError for a value that has none.
def value_of(o)
  o.value
rescue NoMethodError => e
  e.message
end
class Leaf
  attr_reader :value
  def initialize(v) = @value = v
end
class Sum
  def initialize(*a) = @a = a
  def value = @a.sum(&:value)
end
Pair = Struct.new(:key, :value)
p [Leaf.new(3), Sum.new(Leaf.new(1), Leaf.new(2)), Pair.new(:a, 7), Thread.new { 9 }].map { |o| value_of(o) }
puts [[1, 2], 3, "ab", { a: 1 }, nil, :q, 1.5, true, 1..2].map { |o| value_of(o) }
def splatted(o, *r)
  o.value(*r)
rescue NoMethodError => e
  e.message
end
p splatted(Leaf.new(4)), splatted([1])
p [1, Leaf.new(2)].sum { |x| x.respond_to?(:value) ? x.value : x }
begin
  throw :gone, 5
rescue UncaughtThrowError => e
  p value_of(e)
end
