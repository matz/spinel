# `self.class[...]` in a class without subclasses builds an instance as the
# class's own name does: of an Array, a Hash, a Struct or a Data subclass.
class Options < Hash
  def without(*keys) = self.class[except(*keys)]
  def copy = self.class[to_h]
  def pairs = [1, 2].map { |i| self.class[[[i, i * i]]] }
  def value(key) = self.class[to_h][key]
  def odd = self.class[1, 2, 3]
end

opts = Options[a: 1, b: 2]
p opts.without(:a), opts.without(:a).class
p opts.copy, opts.copy.class, opts.copy.equal?(opts)
p opts.pairs, opts.pairs.map(&:class)
p opts.value(:b)
begin
  opts.odd
rescue ArgumentError => e
  puts e.message
end

class Items < Array
  def copy = self.class[self[0], self[1], self[2]]
  def pair = self.class[first, last]
end

items = Items[1, 2, 3]
p items.copy, items.copy.class, items.pair, items.pair.class

class Point < Struct.new(:x, :y)
  def initialize(x, y = 9) = super
  def +(other) = self.class[x + other.x, y + other.y]
  def one = self.class[1]
end

p Point.new(1, 2) + Point.new(3, 4), Point.new(0).one

class Pair < Data.define(:left, :right)
  def flip = self.class[right, left]
end

p Pair.new(1, 2).flip

# The class's own [] answers where it has one, and a class without one raises.
class Own < Hash
  def self.[](value) = [:own, value]
  def copy = self.class[3]
end

p Own.new.copy

class Plain
  def [](i) = i * 2
  def copy = self.class[1]
end

p Plain.new[4]
begin
  Plain.new.copy
rescue NoMethodError => e
  puts e.message
end
