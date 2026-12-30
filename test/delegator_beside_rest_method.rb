# A SimpleDelegator forwards with `target.__send__(m, *args, &block)`. A class
# with a method of the name that takes a rest (extend Enumerable makes many)
# kept that call whole, so a target of any other class had no arm for the name:
# NoMethodError, or C that did not build. The class is told apart first.
require "delegate"

class List < SimpleDelegator; end

class Own
  extend Enumerable
  def self.each
    yield 7
  end
end

class Bag
  def any?(*r) = [:bag, r]
  def first(*r, **k) = [:bag_first, r, k]
end

class Child < Bag
  def any? = :child
end

t = List.new([3, 4])
p t.any? { |x| x == 4 }, t.count { |x| x == 4 }
p t.any?, t.count, t.include?(4)
p t.first, t.first(1), t.min, t.max, t.sum, t.to_a
p t.inject(:+), t.inject(1) { |a, b| a * b }
p t.sort_by { |x| -x }, t.partition { |x| x > 3 }
p t.each_slice(1).to_a, t.each_cons(2).to_a, t.zip([5, 6])
p t.each_with_index.map { |x, i| x * i }

p List.new({ a: 1 }).any? { |k, v| v == 1 }
p List.new(1..3).first(2), List.new(1..3).each_with_index.to_a

b = List.new(Bag.new)
p b.any?, b.any?(1), b.any?(1, 2), b.first(1, 2), b.first(1, k: 2)
p List.new(Child.new).any?, List.new(Child.new).first(3)

o = List.new(Own)
p o.count, o.sum, o.inject(:+), o.each_with_index.to_a

begin
  t.first(1, 2)
rescue ArgumentError => e
  puts e.message
end
