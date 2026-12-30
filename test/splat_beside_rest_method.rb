# `t.m(*a, **k, &b)` in a program where another class's `m` takes a rest: the
# receivers that have no such method, that answer it from method_missing, or
# whose builtin counts its arguments, each as if that class were not there.
class Fwd
  def initialize(t) = @t = t
  def method_missing(m, *a, **k, &b) = @t.__send__(m, *a, **k, &b)
  def respond_to_missing?(m, p = false) = true
end

class Bag
  def first(*r) = [:bag, r]
  def sum(*r) = [:bag, r]
  def count(*r) = [:bag, r]
  def min(*r) = [:bag, r]
  def sort(*r) = [:bag, r]
  def minmax(*r) = [:bag, r]
  def group_by(*r) = [:bag, r]
  def partition(*r) = [:bag, r]
  def find_index(*r) = [:bag, r]
  def flat_map(*r) = [:bag, r]
end

class Pair
  def first(a, b) = [:pair, a, b]
end

class Miss; end

class Any
  def method_missing(m, *a, **k, &b) = [m, a, k, b ? b.call(5) : nil]
  def respond_to_missing?(m, p = false) = true
end

def try
  p(yield)
rescue NoMethodError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

puts "the class itself"
b = Fwd.new(Bag.new)
p b.first, b.first(1, 2), b.sum(1), b.count(1) { 2 }, b.min, b.sort, b.minmax
p b.group_by, b.partition, b.find_index(3), b.flat_map

puts "no such method"
m = Fwd.new(Miss.new)
try { m.first(1, 2, 3) }
try { m.first }
try { m.sum(1, 2) }
try { m.count(1, 2) { 1 } }
try { m.min }

puts "method_missing"
a = Fwd.new(Any.new)
try { a.first(1, 2, 3) }
try { a.first }
try { a.sum(1, 2) }
try { a.count(1, 2) { |x| x } }
try { a.sum(1, k: 4) }
try { a.sum(k: 4) }
try { a.min(1, 2, 3, k: 4) }
try { a.min(1, k: 4) { |x| x + 1 } }

puts "a method of fixed counts"
f = Fwd.new(Pair.new)
try { f.first(1, 2) }
try { f.sum(1) }

puts "a builtin"
l = Fwd.new([3, 4, 3])
try { l.first(1, 2, 3) }
try { l.first(2) }
try { l.sum }
try { l.sum(10) }
try { l.sum(10) { |x| x * 2 } }
try { l.count { |x| x == 3 } }
try { l.count(3) }
try { l.sort { |x, y| y <=> x } }
try { l.minmax { |x, y| y <=> x } }
try { l.group_by { |x| x > 3 } }
try { l.partition { |x| x > 3 } }
try { l.find_index(4) }
try { l.find_index { |x| x == 4 } }
try { l.flat_map { |x| [x, x] } }
