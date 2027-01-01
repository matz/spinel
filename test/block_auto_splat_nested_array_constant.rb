# an Array spread over a block's parameters, in a module with a constant Array of its own
module Nested
  class Array; end
  def self.pair(v) = v.then { |x, y| [x, y] }
  def self.rest(v) = v.tap { |x, (y, z), *r| p [x, y, z, r] }
  def self.numbered(v) = v.then { [_1, _2] }
  def self.default(v) = v.yield_self { |x, y = 4| [x, y] }
  def self.each_pair(v) = v.map { |x, y = 5, *z| [x, y, z] }
  def self.empty = [].then { |x, y| [x, y] }
end
module Assigned
  Array = Struct.new(:a)
  def self.pair(v) = v.then { |x, y| [x, y] }
end
class Derived
  class Array < ::Array; end
  def pair(v) = v.then { |x, y| [x, y] }
end

p Nested.empty
[[1, 2, 3], 5, nil, "s", [], [[6, 7]], Derived::Array.new([1, 2])].each do |v|
  p Nested.pair(v), Nested.numbered(v), Nested.default(v)
  Nested.rest(v)
  p Assigned.pair(v), Derived.new.pair(v)
end
p Nested.pair(Nested::Array.new).map(&:class)
p Nested.each_pair([[1, 2, 3], 4, [5]])
