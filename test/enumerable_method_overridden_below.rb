# A method of a class that includes Enumerable calls one of its names with no
# receiver, and a class further down has its own method of the name: the object's
# class picks, as `self.map` does.
class Bag
  include Enumerable
  def initialize(*items) = @items = items
  def each(&b)
    @items.each(&b)
    self
  end
  def doubled = map { |x| x * 2 }
  def big = select { |x| x > 1 }
  def total = sum
  def least = [min, max, sort, first]
  def any_one = include?(1)
  def pairs = each_slice(2) { |x| x }
  def folded = reduce { |a, b| a + b }
  def found = detect { |x| x > 1 }
  def told = tally
  def split = partition { |x| x > 1 }
  def back = reverse_each { |x| x }.class
end
class Loud < Bag
  def map = [:map, super]
  def select = :select
  def sum = nil
  def min = :min
  def sort = super.reverse
  def include?(x) = "maybe"
  def each_slice(n) = [n, yield(9)]
  def reduce = yield(20, 30)
  def tally = {}
end
module Quiet
  def max = :max
  def first = :first
  def partition = [yield(0), yield(5)]
end
class Still < Loud
  include Quiet
  def detect = yield(1)
  private def sum = :hidden
end
[Bag.new(1, 2, 3), Loud.new(1, 2, 3), Still.new(1, 2, 3)].each do |b|
  p b.doubled, b.big, b.total, b.least, b.any_one, b.folded, b.found, b.told, b.split, b.back
  r = b.pairs
  p r.equal?(b) ? :self : r
end
p Bag.new(4).total, Loud.new(4).total
