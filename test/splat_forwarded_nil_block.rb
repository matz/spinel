# A splat call that forwards a block parameter, `t.m(*a, &b)`, where the
# method was called with no block: `b` is nil, and the builtin runs as with
# none. The class with a rest parameter keeps the call whole.
class Fwd
  def initialize(t) = @t = t
  def method_missing(m, *a, &b) = @t.__send__(m, *a, &b)
  def respond_to_missing?(m, p = false) = true
end

class Bag
  def sum(*r) = [:bag, r]
  def min(*r) = [:bag, r]
  def max(*r) = [:bag, r]
  def sort(*r) = [:bag, r]
  def minmax(*r) = [:bag, r]
  def uniq(*r) = [:bag, r]
  def to_h(*r) = [:bag, r]
  def count(*r) = [:bag, r]
  def find_index(*r) = [:bag, r]
  def group_by(*r) = [:bag, r]
  def partition(*r) = [:bag, r]
end

bag = Bag.new
p bag.sum(1), bag.min, bag.max(2), bag.sort, bag.minmax, bag.uniq, bag.to_h, bag.count(3), bag.find_index(4)
p bag.group_by, bag.partition

f = Fwd.new(bag)
p f.sum(1), f.min, f.uniq, f.count(3) { 1 }, f.partition { 1 }

a = Fwd.new([3, 4, 3])

puts "no block"
p a.sum, a.min, a.max, a.sort, a.minmax, a.uniq, a.count
p Fwd.new([[3, 4]]).to_h
p a.group_by.class, a.partition.class

puts "an argument, no block"
p a.sum(10), a.min(1), a.max(2), a.count(3), a.find_index(4)

puts "a block"
p a.sum { |x| x * 2 }, a.min { |x, y| y <=> x }, a.max { |x, y| y <=> x }
p a.sort { |x, y| y <=> x }, a.minmax { |x, y| y <=> x }, a.uniq { |x| x % 1 }
p a.count { |x| x == 3 }, a.find_index { |x| x == 4 }
p a.to_h { |x| [x, x * 2] }, a.group_by { |x| x > 3 }, a.partition { |x| x > 3 }

puts "an argument and a block"
p a.sum(10) { |x| x * 2 }

puts "a named method"
def total(t, *a, &b) = t.sum(*a, &b)
def differ(t, *a, &b) = t.uniq(*a, &b)
[[3, 4, 3], bag].each { |t| p total(t), total(t, 10), differ(t) }
p total([3, 4]) { |x| x * 2 }, total([3, 4], 10) { |x| x * 2 }, differ([3, 4]) { 1 }
