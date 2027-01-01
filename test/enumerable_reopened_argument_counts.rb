# A reopened Enumerable method on receivers known by class or only at run time:
# an Enumerator's find is the reopening's (detect stays the builtin's),
# Range#to_a keeps its own argument check, and a Symbol block gets every value
# the program's method yields.
class Bag
  include Enumerable
  def each
    yield 3
    yield 1
    self
  end
  def inspect = "bag"
end

def show
  p yield
rescue ArgumentError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

def pick(i) = [Bag.new, [3, 1], (1..2)][i]

show { [3, 1].each.find { |x| x } }
show { [3, 1].each.find(&:odd?) }
show { (1..2).to_a(1) }
show { (1..2).to_a }
3.times do |i|
  show { pick(i).each_slice(3) }
  show { pick(i).find(3) { |x| x } }
end

module Enumerable
  def find(d = nil) = [:f, d, yield(9)]
  def take_while = [:tw, yield(1)]
  def to_a(*) = [:toa]
  def select = [:sel, yield(1, 2)]
  def each_slice(n) = [:s, n]
end

show { [3, 1].each.find { |x| x } }
show { [3, 1].each.find(&:odd?) }
show { [3, 1].each.detect { |x| x } }
show { [3, 1].each.take_while { |x| x } }
show { (1..2).to_a(1) }
show { (1..2).to_a }
show { [1].each.to_a(1) }
show { [1].to_a(1) }
show { (1..2).select(&:odd?) }
show { [3, 1].each.select(&:odd?) }
show { (1..2).select { |x| x } }
3.times do |i|
  show { pick(i).each_slice(3) }
  show { pick(i).find(3) { |x| x } }
end
