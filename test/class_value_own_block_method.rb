# A call with a block on a value that is an Array or a class: the class's own
# `self.map` answers for the class (it was NoMethodError, "undefined method
# 'map' for class Q"), its name being one a builtin class walks.
module Reg
  @items = [3, 1, 2]
  def self.map = @items.map { |i| yield i }
  def self.select(&b) = @items.select(&b)
  def self.sort_by(&b) = @items.sort_by(&b)
end
class Base
  def self.all = [name, 1]
  def self.map(&b) = all.map(&b)
end
class Sub < Base; end
class Own < Base
  def self.map(&b) = super.reverse
end
class Holder
  attr_reader :src
  def initialize(s) = @src = s
  def names(&b) = src.map(&b)
  def total = @src.map { |x| return :early if x == 99; x.to_s + "!" }
  def nested = @src.map { |x| [1, 2].map { |y| "#{x}#{y}" } }
end
def pick(n) = (puts "pick #{n}"; [[1, 2], Reg, Sub, Own, { a: 1 }, [99]][n])
6.times do |n|
  h = Holder.new(pick(n))
  p h.names { |x| x }
  p h.total, h.nested
  p pick(n).map { |x| next 0 if x == 1; x }
end
sum = 0
[[1, 2], Reg].each { |t| t.map { |x| sum += x } }
p sum
[[1, 2, 3], Reg].each do |t|
  p t.select { |x| x > 1 }
  p t.select(&:odd?)
  p t.sort_by { |x| -x }
  p(t.map { |x| break x if x > 1; 0 })
  r = t.map do |x|
    y = x * 2
    y + 1
  end
  p r
end
def each_map(t) = t.map
p each_map([1]).class
begin
  Holder.new(Class).names { }
rescue NoMethodError => e
  puts e.message
end

# a splat beside the block
class Many
  def self.any?(*a, &b) = [5, 6].any?(*a, &b)
  def self.map(*a, &b) = [a.size, *[5, 6].map(&b)]
  def self.max(n = 1, &b) = [n, 2].max(&b)
  def self.each_slice(n) = yield([n, :own])
end
def any(t, *a, &b) = t.any?(*a, &b)
def map(t, *a, &b) = t.map(*a, &b)
def max(t, *a, &b) = t.max(*a, &b)
[[3, 5], Many].each do |t|
  p any(t) { |x| x == 5 }, any(t) { |x| x == 9 }
  p map(t) { |x| x + 1 }
  p max(t) { |x, y| y <=> x }
  p(t.each_slice(2) { |x| break x })
end
p map(Many, 1, 2) { |x| x }

# ...and Enumerable's, on the class itself
class Walk
  class << self
    include Enumerable
    def each = (yield 1; yield 2; self)
  end
end
class Below < Walk
  def self.each = (yield 7; yield 8; self)
end
[Walk, Below, [1, 2]].each do |x|
  p x.map { |v| v + 1 }, x.select { |v| v > 1 }, x.sort_by { |v| -v }
  p any(x) { |v| v == 8 }
end
