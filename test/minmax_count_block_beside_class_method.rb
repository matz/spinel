# max(n) / min(n) with a block keep running Enumerable's on a builtin
# receiver when the program has a class (or a module) with a method of
# that name, one nothing calls or one defined after the call.

def top2(a) = a.max(2) { |x, y| x <=> y }
p top2([3, 1, 2])
a = [3, 1, 2]
p a.min(2) { |x, y| x <=> y }

class Stats
  def initialize(v) = (@v = v)
  def max(*) = @v.max
  def min(*) = @v.min
end

Tally = Class.new do
  def max(*) = 9
end

module Outer
  class Bag
    include Enumerable
    def initialize(v) = (@v = v)
    def each(&b) = @v.each(&b)
    def max(*) = "own max"
  end
end

class Plain
  include Enumerable
  def each
    yield 5
    yield 7
    yield 6
  end
end

p (1..3).max(2) { |x, y| x <=> y }
p (1..3).min(2) { |x, y| x <=> y }
p({a: 1, b: 2}.max(1) { |x, y| x[1] <=> y[1] })
require "set"
p Set[3, 1, 2].max(2) { |x, y| x <=> y }
p [3, 1, 2].each_slice(1).max(2) { |x, y| x <=> y }
p [3, 1, 2].each_slice(1).min(2) { |x, y| x <=> y }
p [3, 1, 2].max(2) { |x, y| x <=> y }
p top2(1..4)
p top2({a: 1, b: 2})
p top2(Plain.new)
p top2(Outer::Bag.new([1, 2]))
p Stats.new([4, 8]).max(1) { |x, y| x <=> y }
p Tally.new.max(1) { |x, y| x <=> y }
begin
  top2(3)
rescue NoMethodError => e
  p e.class
end
