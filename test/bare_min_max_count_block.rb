# min and max with a count and a block, called without a receiver in an
# instance method of a class that has Enumerable's methods.
class Row < Array
  def low(n, &b) = min(n, &b)
  def high(n) = max(n) { |x, y| x.size <=> y.size }
  def any_high(*a, &b) = max(*a, &b)
  def each_low(n) = [1].map { min(n) { |x, y| y <=> x } }
end
class SubRow < Row; end
class OwnRow < Row
  def min(n) = [:own, n]
end
class Table < Hash
  def low(n, &b) = min(n, &b)
  def high(n) = max(n) { |x, y| x[1] <=> y[1] }
end
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
  def low(n) = min(n) { |x, y| y <=> x }
end
Trio = Struct.new(:a, :b, :c) do
  def low(n) = min(n) { |x, y| y <=> x }
end
Made = Class.new(Array) do
  def low(n) = min(n) { |x, y| y <=> x }
end
module Lows
  def lowest(n) = max(n) { |x, y| y <=> x }
end
class Mixed < Array
  include Lows
end

r = Row.new([3, 1, 2])
x = r.low(2) { |a, b| b <=> a }
p x, r.low(2), r.each_low(1)
x = r.any_high(2) { |a, b| b <=> a }
p x, r.any_high(2), r.any_high
p Row.new(%w[a ccc bb]).high(2)
x = SubRow.new([5, 6]).low(1) { |a, b| b <=> a }
p x, OwnRow.new([5, 6]).low(1)
x = r.low(0) { raise "not called" }
p x
begin
  r.low(-1) { |a, b| a <=> b }
rescue ArgumentError => e
  puts e.message
end
t = Table.new
t[:a] = 3
t[:b] = 1
t[:c] = 2
x = t.low(2) { |a, b| a[1] <=> b[1] }
p x, t.low(1), t.high(2)
p Bag.new(3, 1, 2).low(2), Trio.new(3, 1, 2).low(2), Made.new([3, 1, 2]).low(2)
p Mixed.new([3, 1, 2]).lowest(2)
