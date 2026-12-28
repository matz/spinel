# `alias old m` of a method Enumerable, Comparable or Struct gives, ahead of
# the class's own def of m: old stays the module's.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)

  alias old_map map
  def map(&b) = [:mine, old_map(&b)]
  alias_method :old_select, :select
  def select(*) = :mine
  alias old_first first
  def first(n = 1) = old_first(n)
  alias has include?
  def include?(x) = x == 0 || has(x)
  alias old_sort sort
  def sort = old_sort.reverse
  alias old_inject inject
  def inject(*a, &b) = [old_inject(*a, &b)]
  alias old_count count
  def count(*) = 7
end

b = Bag.new(3, 1, 2)
p b.map { |x| x + 1 }, b.old_map { |x| x * 2 }, b.old_map.to_a
p b.select, b.old_select { |x| x > 1 }
p b.first, b.first(2), b.old_first
p b.include?(0), b.include?(2), b.has(0)
p b.sort, b.old_sort, b.old_sort { |x, y| y <=> x }
p b.inject(:+), b.inject(10) { |s, x| s + x }
p b.count, b.old_count, b.old_count(3), b.old_count { |x| x > 1 }

# below the class that includes it
class Base
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
class Sub < Base
  alias old_map map
  def map(&b) = [:sub, old_map(&b)]
end
p Sub.new.map { |x| x + 1 }, Base.new.map { |x| x }

class Size
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  alias old_clamp clamp
  def clamp(a, b) = [:c, old_clamp(a, b).v]
  alias old_between between?
  def between?(a, b) = old_between(a, b) ? :in : :out
  alias lt <
  def <(o) = o.nil? || lt(o)
end
s = Size.new(5)
p s.clamp(Size.new(1), Size.new(3)), s.between?(Size.new(1), Size.new(9))
p s < nil, s < Size.new(6), s < Size.new(4)

class Pair < Struct.new(:a, :b)
  alias old_map map
  def map(&b) = old_map(&b).reverse
  alias has include?
  def include?(x) = x == 0 || has(x)
end
p Pair.new(1, 2).map { |x| x + 1 }, Pair.new(1, 2).include?(0), Pair.new(1, 2).has(0)
Twice = Struct.new(:a, :b) do
  alias old_each each
  def each(&b) = old_each { |x| b.call(x * 2) }
end
t = Twice.new(1, 2)
t.each { |x| p x }
p t.old_each { |x| p x }
