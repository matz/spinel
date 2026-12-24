# `v&.map(&expr)` on a nil v is nil, and neither expr nor an argument runs.
module Enumerable
  alias collect2 map
end
class Bag
  include Enumerable
  def initialize(*items) = @items = items
  def each
    @items.each { |x| yield x }
    self
  end
end
class Holder
  attr_accessor :bag
  def pairs = bag&.map(&pair(:pairs))
  def sizes = [current&.each_slice(count, &note(:sizes)).nil?]
  def current
    puts "current"
    @bag
  end
end
def pair(name)
  puts "pair #{name}"
  proc { |x| [x, 1] }
end
def note(name)
  puts "note #{name}"
  proc { |a, b| p [a, b] }
end
def sum
  puts "sum"
  proc { |a, b| a + b }
end
def count
  puts "count"
  2
end
def direct(v) = v&.map(&pair(:direct))
def by_alias(v) = v&.collect2(&pair(:by_alias))
def total(v) = v&.inject(count, &sum)
def list(v) = v&.map(&pair(:list))&.size

p direct(nil), by_alias(nil), total(nil), list(nil)
p direct(Bag.new(1, 2)), by_alias(Bag.new(3)), total(Bag.new(4))
p list([1, 2, 3])
h = Holder.new
p h.pairs, h.sizes
h.bag = Bag.new(5, 6, 7)
p h.pairs, h.sizes
