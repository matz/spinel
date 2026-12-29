# A `module Enumerable` reopening defines a method that Array and Range have
# of their own and Hash has not: a Hash, an Enumerator or an object that
# includes Enumerable runs the reopening's, whatever holds it.
module Enumerable
  def first = 5
  def sum = map { |x| x }.size
  def min = self.class.name
  def include?(x) = :enumerable
end
class Object
  def first = 4
  def min = :object
end
class E
  include Enumerable
  def each = yield(1)
end
class H < Hash; end
class Own < Hash
  def first = :own
end
S = Struct.new(:a)

p [{a: 1}, [3], 1..2, E.new, [1].each, S.new(1), nil, 7].map { |v| v.first }
p [H.new, Own.new].map { |v| v.first }
p [{"b" => 2}, {1 => 2}, {1 => "a"}, {"a" => "b"}, {"a" => :b}].map { |v| v.first }
p [{a: 1, b: 2}, [3], 1..2].map { |v| v.sum }
p [{a: 1}, [3], nil].map { |v| v.min }
p [{a: 1}, [3], [7]].map { |v| v&.first }
p [E.new, [3], 1..2].map { |v| v.include?(3) }
p({a: 1}.first, [3].first, (1..2).first)
