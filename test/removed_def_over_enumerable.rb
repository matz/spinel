# A remove_method uncovers the method of Enumerable or Comparable that the class's own def stood over.
class S
  include Enumerable
  def each; yield 1; yield 2; end
  def sum = 9
  def to_a = [7]
  def map = 5
  def include?(x) = :own
  def first = 0
  def inject = 4
end
s = S.new
p s.sum, s.to_a, s.map, s.include?(1), s.first, s.inject
class S
  remove_method :sum, :to_a, :map, :include?, :first, :inject
end
p s.sum, s.to_a, s.map { |x| x * 2 }, s.include?(1), s.map.class, s.sum { |x| x * 3 }, s.first, s.first(1), s.inject(:+), s.inject { |a, b| a * b }, s.inject(5) { |a, b| a * b }
class C
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def clamp(a, b) = :own
  def ==(o) = false
end
c = C.new(3)
p c.clamp(C.new(1), C.new(2)), c == C.new(3)
class C
  remove_method :clamp, :==
end
p c.clamp(C.new(1), C.new(2)).v, c == C.new(3)
