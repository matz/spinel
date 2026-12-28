# A super from a Struct class's own method of a name Enumerable has
P = Struct.new(:a, :b) do
  def include?(x) = super
  def map(&b) = super
  def select(&b) = super
  def sum(init = 0, &b) = super
  def first(*n) = super
  def sort_by(&b) = super
  def reduce(*a, &b) = super
  def count(*a, &b) = super
  def filter_map = super
  def min = super + 100
  def each_slice(n, &b) = super
  def each_with_object(memo, &b) = super
  def any?(&b) = super
  def group_by(&b) = super
end
s = P.new(1, 2)
p s.include?(2), s.include?(5)
p s.map { |x| x + 1 }, s.map(&:to_s), s.map.with_index { |x, i| [x, i] }
p s.select { |x| x > 1 }
p s.sum, s.sum(5) { |x| x * 2 }
p s.first, s.first(1), s.first(9)
p s.sort_by { |x| -x }
p s.reduce(:+), s.reduce(10) { |a, x| a - x }
p s.count, s.count(1), s.count { |x| x > 0 }
p s.filter_map { |x| x * 2 if x > 1 }
p s.min
s.each_slice(2) { |x| p x }
p s.each_with_object([]) { |x, m| m << x }
p s.any?, P.new(nil, nil).any?, s.any? { |x| x > 5 }
p s.group_by(&:odd?)
p P.new("x", nil).include?("x"), P.new([1], 2.5).include?(2.5)

# a class under the Struct, and one under that
class Base < Struct.new(:a, :b)
  def map(&b) = super.map { |x| x * 10 }
end
class Kid < Base
  def map(&b) = super + [0]
  def include?(x) = x.nil? ? :none : super(x + 1)
end
p Kid.new(1, 2).map { |x| x + 1 }, Kid.new(1, 2).include?(1), Kid.new(1, 2).include?(nil)

# from a module
module Extra
  def include?(x) = super || x == 100
  def sort = super + [5]
end
Q = Struct.new(:a, :b) { include Extra }
R = Struct.new(:a, :b) { prepend Extra }
p Q.new(2, 1).include?(100), Q.new(2, 1).include?(7), Q.new(2, 1).sort
p R.new(2, 1).include?(100), R.new(2, 1).include?(1), R.new(2, 1).sort

# the class's own each is the one walked
Own = Struct.new(:a, :b) do
  def each
    yield 9
    yield 8
  end
  def sort = super
  def include?(x) = super
end
p Own.new(1, 2).sort, Own.new(1, 2).include?(9), Own.new(1, 2).include?(1)
