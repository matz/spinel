# max(n) { } and min(n) { } answer the n extremes by the block on an Array,
# and a class of the program that defines max or min keeps its own method:
# the call is not turned into a sort for every receiver.
class Foo
  def max(n) = [:foo, n, yield(1, 2)]
  def min(n) = [:foo_min, n, yield(2, 1)]
end
class Own < Array
  def max(n, &blk) = [:own, n]
end
class Plain < Array
end
def f(v) = v.max(2) { |a, b| b <=> a }
def g(v, pr) = v.max(2, &pr)
def h(v) = v.min(2) { |a, b| a <=> b }
pr = proc { |a, b| a <=> b }
[Foo.new, Own.new([1, 2]), Plain.new([5, 3, 4]), [3, 1, 2]].each do |v|
  p f(v)
  p g(v, pr)
end
p h(Foo.new)
p h([9, 7, 8])
p [7, 9, 8].min(2) { |a, b| a <=> b }
p [7, 9, 8].max(1) { |a, b| a <=> b }
def pick(v) = v
p pick([4, 6, 5]).max(2) { |a, b| a <=> b }
p pick(Foo.new).max(3) { |a, b| a <=> b }
