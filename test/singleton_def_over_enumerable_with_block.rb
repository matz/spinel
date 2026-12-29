# An object's own def that takes no block, over Enumerable's called with one: Enumerable's has the block for a dup.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
end
o = Bag.new(3, 1, 2)
def o.map = :map
def o.select = :sel
def o.min_by = :mb
def o.each_with_index = :ewi
def o.inject = :inj
def o.group_by = :gb
def o.first = :f
class << o
  def sum = :sum
  def count = :cnt
end
c = o.dup
p o.map, o.map { |x| x }, o.select { |x| x > 1 }, o.min_by { |x| x }, o.each_with_index { |x, i| x }, o.inject { |a, b| a }
p o.group_by { |x| x }, o.first, o.sum { |x| x }, o.count { |x| x }
p c.map { |x| x + 1 }, c.select { |x| x > 1 }, c.min_by { |x| x }, c.inject { |a, b| a + b }
c.each_with_index { |x, i| p [x, i] }
p c.group_by { |x| x.odd? }, c.first, c.sum { |x| x * 2 }, c.count { |x| x > 1 }
# (the block is no parameter of the def's)
m = o.method(:map)
p m.parameters, m.arity, m.unbind.parameters, m.to_proc.parameters, m.to_proc.lambda?, m.inspect.include?("map()")
begin
  o.map(1) { 3 }
rescue ArgumentError => e
  puts e.message
end
